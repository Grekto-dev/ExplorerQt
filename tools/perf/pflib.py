#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""w26 perf harness library: private Xephyr + metacity + private D-Bus session + the real app, plus /proc samplers.

NEVER touches :0/:1: Xephyr gets the host DISPLAY only on its own env (to open its window); everything else runs on the private display.
HOME/XDG_*/bus/trash are private (one scratch root per Session, removed on stop()).
"""
import os, sys, time, subprocess, signal, json, shutil, re, tempfile, zlib, statistics, struct
from pathlib import Path

WT = Path(__file__).resolve().parents[2]
SCR = Path(os.environ.get('W26_SCRATCH', '/home/pedro/.hermes/cache/scratch'))
OUT = WT / '.state/p8/w28-perf'   # (w26 data stays in .state/p8/w26-perf of the p8-w26-perf worktree)
FX = Path('/dev/shm/w28p-fx')
SHIM = WT / '.state/w28p-shim.so'
BINS = {
    'installed': '/home/pedro/win11-explorer-qt/.state/worktrees/p8-int/.state/install/bin/explorerqt',
    'release': str(WT / '.state/build-release/pcmanfm/explorerqt'),
    'relapp': str(WT / '.state/install-release/bin/explorerqt'),     # Release app, Debug libfm-qt (the overlay the installed app uses)
    'relfull': str(WT / '.state/install-release/bin/explorerqt'),    # Release app + Release libfm-qt (what scripts/build.sh --Release yields)
    'asan': str(WT / '.state/build-asan/pcmanfm/explorerqt'),
    # w28: the installed app (BEFORE) and the build of this worktree (AFTER); each runs against ITS OWN libfm-qt overlay (see OVERLAYS)
    'after': str(WT / '.state/build-fluent/pcmanfm/explorerqt'),
    'afterrel': str(WT / '.state/build-release/pcmanfm/explorerqt'),
    'beforerel': str(WT / '.state/build-release/pcmanfm/explorerqt'),   # the SAME Release app against the Release libfm WITHOUT patch 0006 (isolates B1)
}
OVERLAYS = {
    'installed': Path('/home/pedro/win11-explorer-qt/.state/worktrees/p8-int/.state/libfm-overlay-prefix'),   # the overlay the installed app was built with (0001..0005)
    'afterrel': WT / '.state/libfm-overlay-release',      # Release libfm-qt with patch 0006 (built by scripts/build-libfm-overlay.sh, see docs/perf/baseline.md)
    'beforerel': Path('/home/pedro/win11-explorer-qt/.state/worktrees/p8-w26-perf/.state/libfm-overlay-release'),   # Release libfm-qt of w26 (0001..0005)
}
OVERLAY = WT / '.state/libfm-overlay-prefix'
OVERLAY_REL = WT / '.state/libfm-overlay-release'
USER_CFG = Path.home() / '.config/explorerqt'
USER_HAYDEN = Path.home() / '.local/share/explorerqt/icons-windows'
CLEAN_PATH = '/usr/local/bin:/usr/bin:/bin'


def loadavg():
    return open('/proc/loadavg').read().split()[0]


def deps_env():
    """env vars of .deps/env.sh (Qt, plugins) as a dict"""
    out = subprocess.run(['bash', '-c', f'cd {WT}; export UV_OFFLINE=1 UV_CACHE_DIR=/home/pedro/.cache/uv; source .deps/env.sh >/dev/null 2>&1; env -0'], capture_output=True).stdout
    d = {}
    for kv in out.split(b'\0'):
        if b'=' in kv:
            k, v = kv.decode(errors='replace').split('=', 1); d[k] = v
    return d


_DEPS = None
def get_deps():
    global _DEPS
    if _DEPS is None: _DEPS = deps_env()
    return _DEPS


def median(xs): return statistics.median(xs) if xs else float('nan')
def p90(xs):
    if not xs: return float('nan')
    s = sorted(xs); i = min(len(s) - 1, int(round(0.9 * (len(s) - 1)))); return s[i]


def drop_file_cache(paths):
    """evict clean page-cache pages of the given files (cold start without root)"""
    n = 0
    for p in paths:
        try:
            fd = os.open(p, os.O_RDONLY); os.posix_fadvise(fd, 0, 0, os.POSIX_FADV_DONTNEED); os.close(fd); n += 1
        except OSError: pass
    return n


def app_cold_files(binpath):
    """binary + every shared object it maps (via ldd) + .qm/.so under the overlay"""
    env = dict(os.environ); env.update(get_deps()); env['LD_LIBRARY_PATH'] = f'{OVERLAY}/lib:' + env.get('LD_LIBRARY_PATH', '')
    out = subprocess.run(['ldd', binpath], capture_output=True, text=True, env=env).stdout
    fs = set(re.findall(r'=> (/\S+)', out)); fs.add(binpath)
    return sorted(fs)


# ---- /proc samplers -------------------------------------------------------------------------------------------------------------
def smaps_rollup(pid):
    d = {}
    try:
        for l in open(f'/proc/{pid}/smaps_rollup'):
            m = re.match(r'(\w+):\s+(\d+) kB', l)
            if m: d[m.group(1)] = int(m.group(2))
    except OSError: pass
    return d


def status(pid):
    d = {}
    try:
        for l in open(f'/proc/{pid}/status'):
            k, _, v = l.partition(':'); d[k] = v.strip()
    except OSError: pass
    return d


def cpu_seconds(pid):
    try:
        f = open(f'/proc/{pid}/stat').read().rsplit(')', 1)[1].split()
        return (int(f[11]) + int(f[12])) / os.sysconf('SC_CLK_TCK')
    except OSError: return float('nan')


def threads(pid):
    out = {}
    for t in Path(f'/proc/{pid}/task').iterdir():
        try: c = (t / 'comm').read_text().strip()
        except OSError: continue
        out[c] = out.get(c, 0) + 1
    return out


def ctxt(pid):
    """(voluntary, nonvoluntary) context switches summed over threads + per-thread dict"""
    v = nv = 0; per = {}
    for t in Path(f'/proc/{pid}/task').iterdir():
        try:
            s = (t / 'status').read_text()
            c = (t / 'comm').read_text().strip()
            a = int(re.search(r'voluntary_ctxt_switches:\s+(\d+)', s).group(1)); b = int(re.search(r'nonvoluntary_ctxt_switches:\s+(\d+)', s).group(1))
        except (OSError, AttributeError): continue
        v += a; nv += b; per[f'{t.name}:{c}'] = a + b
    return v, nv, per


def fdcount(pid):
    kinds = {}
    try:
        for fd in Path(f'/proc/{pid}/fd').iterdir():
            try: t = os.readlink(fd)
            except OSError: continue
            k = re.sub(r'[:\[].*', '', t) if not t.startswith('/') else 'file'
            if t.startswith('anon_inode:'): k = t
            kinds[k] = kinds.get(k, 0) + 1
    except OSError: pass
    return kinds


# ---- session --------------------------------------------------------------------------------------------------------------------
class Session:
    """one private desktop: Xephyr + WM + dbus + (optionally) the app. use as context manager."""

    def __init__(self, tag='s', size='1280x800', lang='pt', profile='clean', icons='fluent', wm=True, home_files=True, trash_hung=False):
        self.tag, self.size, self.lang, self.profile, self.icons = tag, size, lang, profile, icons
        self.root = Path(tempfile.mkdtemp(prefix=f'w28p-sess-{tag}-', dir=SCR))
        for d in ('h', 'c', 'd', 'k', 's', 'r', 't', 'wmhome'): (self.root / d).mkdir(mode=0o700)
        self.pids = []
        self.app = None
        self.xconn = None
        try:
            self._start_x(wm)
            self._start_bus()
            self._seed_profile(home_files)
        except BaseException:
            self.stop(); raise

    # processes
    def spawn(self, cmd, **kw):
        p = subprocess.Popen(cmd, start_new_session=True, **kw); self.pids.append(p.pid); return p

    def _start_x(self, wm):
        n = next(c for c in range(171, 189) if not os.path.exists(f'/tmp/.X11-unix/X{c}') and not os.path.exists(f'/tmp/.X{c}-lock'))
        self.disp = f':{n}'
        xp = self.spawn(['Xephyr', self.disp, '-screen', self.size, '-ac', '-nolisten', 'tcp'],
                        env={'PATH': CLEAN_PATH, 'DISPLAY': ':0', 'XAUTHORITY': '/home/pedro/.Xauthority'}, stdout=open(self.root / 'xephyr.log', 'w'), stderr=subprocess.STDOUT)
        for _ in range(100):
            if os.path.exists(f'/tmp/.X11-unix/X{n}'): break
            time.sleep(.1)
        ss = subprocess.run(['ss', '-xlp'], capture_output=True, text=True).stdout
        owner = [m for l in ss.splitlines() if re.search(rf'X{n}\b', l) for m in re.findall(r'pid=(\d+)', l)]
        assert owner and xp.pid in [int(o) for o in owner], f'display owner {owner} != {xp.pid}'
        assert self.disp not in (':0', ':1')
        if wm:
            self.spawn(['metacity', f'--display={self.disp}', '--sm-disable', '--no-composite'],
                       env={'PATH': CLEAN_PATH, 'DISPLAY': self.disp, 'HOME': str(self.root / 'wmhome'), 'DBUS_SESSION_BUS_ADDRESS': 'unix:path=/nonexistent'},
                       stdout=open(self.root / 'wm.log', 'w'), stderr=subprocess.STDOUT)

    def _base_env(self):
        r = self.root
        e = {'PATH': CLEAN_PATH, 'HOME': str(r / 'h'), 'XDG_CONFIG_HOME': str(r / 'c'), 'XDG_DATA_HOME': str(r / 'd'), 'XDG_CACHE_HOME': str(r / 'k'),
             'XDG_STATE_HOME': str(r / 's'), 'XDG_RUNTIME_DIR': str(r / 'r'), 'TMPDIR': str(r / 't'), 'NO_AT_BRIDGE': '1', 'GIO_USE_VOLUME_MONITOR': 'unix',
             'LC_ALL': 'pt_BR.UTF-8' if self.lang == 'pt' else 'en_US.UTF-8', 'LANG': 'pt_BR.UTF-8' if self.lang == 'pt' else 'en_US.UTF-8'}
        return e

    def _start_bus(self):
        self.bus = f'unix:path={self.root}/r/bus'
        env = self._base_env()
        self.spawn(['dbus-daemon', '--session', f'--address={self.bus}', '--nofork', '--nopidfile'], env=env, stdout=open(self.root / 'dbus.log', 'w'), stderr=subprocess.STDOUT)
        for _ in range(50):
            if os.path.exists(self.root / 'r/bus'): break
            time.sleep(.1)

    def _seed_profile(self, home_files):
        r = self.root; home = r / 'h'
        for nm in ('Desktop', 'Documents', 'Downloads', 'Pictures', 'Music', 'Videos'): (home / nm).mkdir()
        (r / 'c' / 'user-dirs.dirs').write_text('XDG_DESKTOP_DIR="$HOME/Desktop"\nXDG_DOCUMENTS_DIR="$HOME/Documents"\nXDG_DOWNLOAD_DIR="$HOME/Downloads"\nXDG_PICTURES_DIR="$HOME/Pictures"\nXDG_MUSIC_DIR="$HOME/Music"\nXDG_VIDEOS_DIR="$HOME/Videos"\n')
        cfg = r / 'c' / 'explorerqt'
        if self.profile == 'user' and USER_CFG.exists():
            shutil.copytree(USER_CFG, cfg)       # real settings, copied (never written back)
        if self.icons == 'windows':
            sf = cfg / 'visual-preview'; sf.mkdir(parents=True, exist_ok=True)
            st = sf / 'settings.conf'; txt = st.read_text() if st.exists() else ''
            if 'IconTheme=' in txt: txt = re.sub(r'IconTheme=\w+', 'IconTheme=windows', txt)
            else: txt = '[Appearance]\nIconTheme=windows\n' + txt
            st.write_text(txt)
            if USER_HAYDEN.exists(): shutil.copytree(USER_HAYDEN, r / 'd' / 'explorerqt/icons-windows')
        elif self.profile == 'user':
            st = cfg / 'visual-preview' / 'settings.conf'
            if st.exists(): st.write_text(re.sub(r'IconTheme=\w+', 'IconTheme=fluent', st.read_text()))

    # X
    def x(self):
        if self.xconn is None:
            from Xlib import display
            self.xconn = display.Display(self.disp)
        return self.xconn

    def app_env(self, extra=None, binkey='installed'):
        e = self._base_env()
        d = get_deps()
        for k in ('LD_LIBRARY_PATH', 'QT_PLUGIN_PATH', 'QML2_IMPORT_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH', 'XDG_DATA_DIRS', 'PKG_CONFIG_PATH', 'QT_XKB_CONFIG_ROOT', 'XKB_CONFIG_ROOT', 'LIBGL_DRIVERS_PATH'):
            if k in d: e[k] = d[k]
        ov = OVERLAY_REL if binkey == 'relfull' else OVERLAYS.get(binkey, OVERLAY)
        e['LD_LIBRARY_PATH'] = f'{ov}/lib:' + e.get('LD_LIBRARY_PATH', '')
        e.update({'DISPLAY': self.disp, 'DBUS_SESSION_BUS_ADDRESS': self.bus, 'QT_QPA_PLATFORM': 'xcb', 'QT_STYLE_OVERRIDE': 'Fusion'})
        if extra: e.update(extra)
        return e

    def launch(self, folder, binkey='installed', wrapper=(), extra_env=None, args=(), stdout=None, offscreen=False):
        env = self.app_env(extra_env, binkey)
        if offscreen:
            env['QT_QPA_PLATFORM'] = 'offscreen'; env.pop('DISPLAY', None)
        binp = BINS.get(binkey, binkey)
        cmd = ['nice', '-n', '5'] + list(wrapper) + [binp, '--profile', 'visual-preview'] + list(args) + ([str(folder)] if folder else [])
        self.t_exec = time.monotonic()
        self.app = self.spawn(cmd, env=env, cwd=str(self.root), stdout=stdout or open(self.root / 'app.log', 'w'), stderr=subprocess.STDOUT)
        return self.app

    def app_pid(self):
        """pid of the app proper (child of nice/strace wrappers)"""
        base = os.path.basename(BINS['installed'])
        for p in Path('/proc').iterdir():
            if not p.name.isdigit(): continue
            try:
                if self._belongs(p.name): return int(p.name)
            except OSError: pass
        return None

    def _belongs(self, pid):
        try:
            env = open(f'/proc/{pid}/environ', 'rb').read()
            return f'XDG_CACHE_HOME={self.root}/k'.encode() in env and open(f'/proc/{pid}/comm').read().strip().startswith(('win11-explorer', 'explorerqt'))
        except OSError: return False

    def wait_pid(self, timeout=10):
        t0 = time.time()
        while time.time() - t0 < timeout:
            p = self.app_pid()
            if p: return p
            time.sleep(0.02)

    # window utilities
    def toplevels(self):
        d = self.x(); out = []
        for w in d.screen().root.query_tree().children:
            try:
                a = w.get_attributes()
                if a.map_state != 2: continue          # IsViewable
                nm = w.get_wm_name() or ''
                g = w.get_geometry(); out.append((w, nm, g))
            except Exception: pass
        return out

    def find_app_window(self):
        """top-level (possibly a WM frame parent) whose descendant has WM_CLASS of the app"""
        d = self.x()
        for w in d.screen().root.query_tree().children:
            try:
                if w.get_attributes().map_state != 2: continue
                stack = [w]
                while stack:
                    c = stack.pop()
                    try:
                        cl = c.get_wm_class()
                    except Exception: cl = None
                    if cl and any('explorer' in x.lower() or 'pcmanfm' in x.lower() for x in cl):
                        return w, c
                    stack += list(c.query_tree().children)
            except Exception: pass
        return None, None

    def grab(self, win, x=0, y=0, w=None, h=None):
        from Xlib import X
        g = win.get_geometry()
        w = w or g.width - x; h = h or g.height - y
        img = win.get_image(x, y, w, h, X.ZPixmap, 0xffffffff)
        return img.data

    # input via XTEST
    def key(self, name, mods=()):
        from Xlib import X, XK
        from Xlib.ext import xtest
        d = self.x()
        def kc(n): return d.keysym_to_keycode(XK.string_to_keysym(n))
        for m in mods: xtest.fake_input(d, X.KeyPress, kc(m))
        xtest.fake_input(d, X.KeyPress, kc(name)); xtest.fake_input(d, X.KeyRelease, kc(name))
        for m in reversed(mods): xtest.fake_input(d, X.KeyRelease, kc(m))
        d.sync()

    def type(self, text):
        for ch in text:
            self.key({' ': 'space', '/': 'slash', '.': 'period', '-': 'minus', '_': 'underscore'}.get(ch, ch), ('Shift_L',) if ch.isupper() or ch == '_' else ())
            time.sleep(0.01)

    def move(self, x, y):
        from Xlib import X
        from Xlib.ext import xtest
        d = self.x(); xtest.fake_input(d, X.MotionNotify, x=x, y=y); d.sync()

    def click(self, x, y, button=1, double=False):
        from Xlib import X
        from Xlib.ext import xtest
        d = self.x(); self.move(x, y)
        for _ in range(2 if double else 1):
            xtest.fake_input(d, X.ButtonPress, button); xtest.fake_input(d, X.ButtonRelease, button); d.sync(); time.sleep(0.03)

    def origin(self):
        if getattr(self, '_origin', None) is None:
            top, w = self.find_app_window(); g = top.get_geometry(); self._origin = (g.x, g.y)
        return self._origin

    def wclick(self, x, y, button=1, double=False):
        """click at WINDOW coordinates (the app draws its own caption, so the frame origin is the window origin)"""
        ox, oy = self.origin(); self.click(ox + x, oy + y, button, double)

    def wmove(self, x, y):
        ox, oy = self.origin(); self.move(ox + x, oy + y)

    def thumb_files(self):
        n = 0
        for _, _, fs in os.walk(self.root / 'k' / 'thumbnails'): n += len(fs)
        return n

    def wheel(self, n, up=False):
        from Xlib import X
        from Xlib.ext import xtest
        d = self.x(); b = 4 if up else 5
        for _ in range(n):
            xtest.fake_input(d, X.ButtonPress, b); xtest.fake_input(d, X.ButtonRelease, b)
        d.sync()

    # lifecycle
    def kill_app(self):
        if self.app:
            for sig in (signal.SIGTERM, signal.SIGKILL):
                try: os.killpg(self.app.pid, sig)
                except Exception: pass
                try: self.app.wait(timeout=3); break
                except Exception: pass
            self.pids = [p for p in self.pids if p != self.app.pid]; self.app = None

    def stop(self):
        for sig in (signal.SIGTERM, signal.SIGKILL):
            for p in reversed(self.pids):
                try: os.killpg(p, sig)
                except Exception: pass
            time.sleep(1.0)
        # gvfs daemons activated on OUR private bus survive the bus: kill those whose environ names our root (never match by name alone)
        for p in Path('/proc').iterdir():
            if p.name.isdigit():
                try:
                    if str(self.root).encode() in open(f'/proc/{p.name}/environ', 'rb').read(): os.kill(int(p.name), signal.SIGKILL)
                except Exception: pass
        assert '/w28p-sess-' in str(self.root)
        for q in self.root.rglob('*'):
            try:
                if q.is_dir() and not q.is_symlink(): os.chmod(q, 0o755)
            except Exception: pass
        shutil.rmtree(self.root, ignore_errors=True)

    def __enter__(self): return self
    def __exit__(self, *a): self.stop()


# ---- fixtures -------------------------------------------------------------------------------------------------------------------
def make_fixtures():
    """/dev/shm/w28p-fx: small (Projeto, ~60 entries), big50k (50 000 files+dirs), img2000 (2 000 small PNGs), nav50 (50 folders each with 5 files)"""
    FX.mkdir(exist_ok=True)
    P = FX / 'small'
    if not P.exists():
        P.mkdir()
        for d in ('Alfa', 'Beta', 'Gama', 'Pasta destino'): (P / d).mkdir()
        for i in range(40):
            ext = ['txt', 'pdf', 'png', 'py', 'csv', 'mp3', 'zip', 'sh'][i % 8]
            (P / f'arquivo-{i:02d}.{ext}').write_text('x' * (i * 37 + 1))
        from PIL import Image
        Image.new('RGB', (256, 180), (30, 90, 200)).save(P / 'foto-azul.png')
    B = FX / 'big50k'
    if not B.exists():
        B.mkdir()
        for d in range(50): (B / f'pasta-{d:03d}').mkdir()
        for i in range(49950):
            ext = ['txt', 'pdf', 'png', 'py', 'csv', 'mp3', 'zip', 'sh', 'jpg', 'doc'][i % 10]
            (B / f'documento-{i:05d}.{ext}').touch()
    I = FX / 'img2000'
    if not I.exists():
        I.mkdir()
        from PIL import Image
        for i in range(2000):
            Image.new('RGB', (96, 72), ((i * 7) % 256, (i * 13) % 256, (i * 29) % 256)).save(I / f'img-{i:04d}.png')
    N = FX / 'nav50'
    if not N.exists():
        N.mkdir()
        for d in range(50):
            (N / f'dir-{d:02d}').mkdir()
            for k in range(5): (N / f'dir-{d:02d}' / f'f{k}.txt').write_text('x')
    return FX


def csv_append(path, header, row):
    new = not Path(path).exists()
    with open(path, 'a') as f:
        if new: f.write(','.join(header) + '\n')
        f.write(','.join(str(x) for x in row) + '\n')


def summarize(values):
    v = [x for x in values if x == x]
    return {'n': len(v), 'median': median(v), 'p90': p90(v), 'min': min(v) if v else float('nan'), 'max': max(v) if v else float('nan')}


def settle(s, w, quiet=1.0, limit=90.0, region=(190, 170, 10, 45), pid=None):
    """wait until the content region of window w stops changing AND the app process is CPU-idle (<20 ms CPU per 200 ms) for `quiet` s.
    (a busy GUI thread shows an unchanged frame: a pixel-only test ends too early.)  returns (seconds until the LAST activity, nchanges, timed_out)"""
    pid = pid or getattr(s, 'cur_pid', None) or s.app_pid()
    t0 = time.monotonic(); last = None; lc = t0; n = 0; c0 = cpu_seconds(pid) if pid else 0; tc = t0
    while time.monotonic() - t0 < limit:
        now = time.monotonic()
        try:
            g = w.get_geometry()
            x0, y0 = region[0], region[1]
            data = s.grab(w, x0, y0, g.width - x0 - region[2], g.height - y0 - region[3])
            c = zlib.crc32(data)
            if c != last: last = c; lc = now; n += 1
        except Exception:
            pass
        if pid and now - tc >= 0.2:
            c1 = cpu_seconds(pid)
            if c1 - c0 >= 0.02: lc = now
            c0 = c1; tc = now
        if now - lc > quiet: return lc - t0, n, False
        time.sleep(0.03)
    return lc - t0, n, True


def goto(s, path):
    s.key('l', ('Control_L',)); time.sleep(0.15)
    s.type(str(path)); time.sleep(0.05); s.key('Return')
