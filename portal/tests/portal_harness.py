# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Shared helpers of the portal tests. Everything runs in PRIVATE sandboxes: own HOME/XDG_*, own dbus-daemon (own config, own service
directory: the real backends are never activated), own xdg-desktop-portal, fake reference backend. Nothing of the real session, of ~/.config,
~/.local or /usr is written; the only "system" path that is replaced is /usr/share/xdg-desktop-portal, bind-mounted INSIDE a private user+mount
namespace (`unshare -Urm`, see run_portal_tests.py) so the portal 1.20 (which reads .portal files only there) sees the sandbox's files."""
import json, os, shutil, signal, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, '..', '..'))
FAKE_DIALOG = os.path.join(HERE, 'fake_dialog.py')
FAKE_GTK = os.path.join(REPO, 'tools', 'portal-spike', 'fake_filechooser_backend.py')
SYSTEM_XDP = '/usr/share/xdg-desktop-portal'
BUS_NAME = 'org.freedesktop.impl.portal.desktop.explorerqt'
GTK_NAME = 'org.freedesktop.impl.portal.desktop.gtk'
PYTHON = '/usr/bin/python3'


def portal_bin(hooks=True):
    var = 'PORTAL_BIN' if hooks else 'PORTAL_BIN_NOHOOKS'
    p = os.environ.get(var)
    if p and os.path.exists(p):
        return p
    build = os.environ.get('PORTAL_BUILD_DIR') or os.path.join(REPO, '.state', 'build-fluent')
    return os.path.join(build, 'portal', 'explorerqt-portal' if hooks else 'explorerqt-portal-nohooks')


def free_display(start=120):
    for n in range(start, start + 60):
        if not os.path.exists('/tmp/.X11-unix/X%d' % n) and not os.path.exists('/tmp/.X%d-lock' % n):
            return n
    raise RuntimeError('no free display number')


class Procs:
    """PIDs we started (and only those); killed by PID."""
    def __init__(self):
        self.list = []

    def add(self, p):
        self.list.append(p)
        return p

    def stop(self):
        for p in reversed(self.list):
            if p.poll() is None:
                p.terminate()
        deadline = time.time() + 3
        for p in self.list:
            while p.poll() is None and time.time() < deadline:
                time.sleep(0.05)
            if p.poll() is None:
                p.kill()
                p.wait()
        self.list = []


class Sandbox:
    def __init__(self, base, name, desktop='X-Cinnamon', installed=True, user_env=None, xdp_mount=None, service_exec_env=None, with_service=True):
        self.root = os.path.join(base, name)
        os.makedirs(self.root, exist_ok=True)
        self.procs = Procs()
        self.xdp_mount = xdp_mount           # the directory bind-mounted over /usr/share/xdg-desktop-portal (None: not in a namespace)
        r = self.root
        for d in ('home', 'cfg', 'data', 'cache', 'state', 'rt', 'tmp', 'dd', 'etcxdg', 'fake', 'logs', 'bin'):
            os.makedirs(os.path.join(r, d), exist_ok=True)
        os.chmod(os.path.join(r, 'rt'), 0o700)
        self.fake = os.path.join(r, 'fake')
        self.backend_log = os.path.join(r, 'logs', 'backend.err')
        self.desktop = desktop
        self.sock = os.path.join(r, 'rt', 'bus')
        self.addr = 'unix:path=' + self.sock
        self.display = None
        self.env = {
            'PATH': '/usr/bin:/bin', 'HOME': os.path.join(r, 'home'), 'XDG_CONFIG_HOME': os.path.join(r, 'cfg'),
            'XDG_DATA_HOME': os.path.join(r, 'data'), 'XDG_CACHE_HOME': os.path.join(r, 'cache'), 'XDG_STATE_HOME': os.path.join(r, 'state'),
            'XDG_RUNTIME_DIR': os.path.join(r, 'rt'), 'TMPDIR': os.path.join(r, 'tmp'), 'XDG_CONFIG_DIRS': os.path.join(r, 'etcxdg'),
            'XDG_DATA_DIRS': os.path.join(r, 'dd') + ':/usr/share', 'XDG_CURRENT_DESKTOP': desktop, 'LANG': 'C.UTF-8',
            'DBUS_SESSION_BUS_ADDRESS': self.addr, 'DBUS_SYSTEM_BUS_ADDRESS': 'unix:path=' + os.path.join(r, 'rt', 'no-system-bus'),
            'FAKE_DIALOG_DIR': self.fake,
        }
        if user_env:
            self.env.update(user_env)
        self.service_dir = os.path.join(r, 'dd', 'dbus-1', 'services')
        os.makedirs(self.service_dir, exist_ok=True)
        if xdp_mount:
            self._fill_xdp(installed)
        if with_service:
            self.write_service(installed, service_exec_env or {})
        self._start_bus()

    # ---- system files of the sandbox
    def _fill_xdp(self, installed):
        m = self.xdp_mount
        for name in os.listdir(m):          # empty it in place: the directory itself is the bind-mount source and must stay the same inode
            p = os.path.join(m, name)
            shutil.rmtree(p) if os.path.isdir(p) and not os.path.islink(p) else os.remove(p)
        os.makedirs(os.path.join(m, 'portals'))
        with open(os.path.join(m, 'portals', 'gtk.portal'), 'w') as f:   # the real gtk.portal, reduced to the one interface the fake serves
            f.write('[portal]\nDBusName=%s\nInterfaces=org.freedesktop.impl.portal.FileChooser;\nUseIn=gnome\n' % GTK_NAME)
        with open(os.path.join(m, 'x-cinnamon-portals.conf'), 'w') as f:   # same text as the Mint package ships (read on this machine, 2026-11-30)
            f.write('[preferred]\ndefault=xapp;gtk;\norg.freedesktop.impl.portal.Secret=gnome-keyring;\n')
        if installed:
            shutil.copy(os.path.join(REPO, 'packaging', 'portal', 'explorerqt.portal'), os.path.join(m, 'portals', 'explorerqt.portal'))

    def write_service(self, installed=True, extra_env=None):
        path = os.path.join(self.service_dir, BUS_NAME + '.service')
        if not installed:
            return
        # the daemon has no DISPLAY (measured on the real session): the .service of the sandbox gives one unless a test says None
        env = {'FAKE_DIALOG_DIR': self.fake, 'EXPLORERQT_PORTAL_DIALOG': FAKE_DIALOG, 'DISPLAY': ':99'}
        if os.environ.get('EXPLORERQT_PORTAL_MUTATE'):        # mutation runs: the switch must reach the activated backend too
            env['EXPLORERQT_PORTAL_MUTATE'] = os.environ['EXPLORERQT_PORTAL_MUTATE']
        env.update(extra_env or {})
        env = {k: v for k, v in env.items() if v is not None}
        # the daemon splits Exec at blanks: no shell, `env` sets the variables
        envs = ' '.join('%s=%s' % kv for kv in env.items())
        with open(path, 'w') as f:
            f.write('[D-BUS Service]\nName=%s\nExec=/usr/bin/env %s %s --backend\n' % (BUS_NAME, envs, portal_bin()))

    def _start_bus(self):
        cfg = os.path.join(self.root, 'bus.conf')
        with open(cfg, 'w') as f:
            f.write('<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN" '
                    '"http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">\n<busconfig><type>session</type><keep_umask/>'
                    '<listen>%s</listen><auth>EXTERNAL</auth><servicedir>%s</servicedir>'
                    '<policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy>'
                    '<limit name="service_start_timeout">8000</limit></busconfig>\n' % (self.addr, self.service_dir))
        env = {k: v for k, v in self.env.items() if k not in ('DISPLAY',)}
        log = open(os.path.join(self.root, 'logs', 'dbus.log'), 'w')
        self.bus = self.procs.add(subprocess.Popen(['dbus-daemon', '--config-file=' + cfg, '--nofork'], env=env, stdout=log, stderr=log))
        for _ in range(100):
            if os.path.exists(self.sock):
                break
            time.sleep(0.05)
        else:
            log.flush()
            raise RuntimeError('private dbus-daemon did not start: ' + open(os.path.join(self.root, 'logs', 'dbus.log')).read()[-600:])
        import gi
        gi.require_version('Gio', '2.0')
        from gi.repository import Gio, GLib
        self.Gio, self.GLib = Gio, GLib
        self.conn = Gio.DBusConnection.new_for_address_sync(
            self.addr, Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)

    # ---- processes
    def xephyr(self):
        n = free_display()
        env = dict(os.environ)
        env['DISPLAY'] = os.environ.get('HOST_DISPLAY', ':0')
        env['XAUTHORITY'] = os.environ.get('HOST_XAUTHORITY', os.path.expanduser('~/.Xauthority'))
        log = open(os.path.join(self.root, 'logs', 'xephyr.log'), 'w')
        p = self.procs.add(subprocess.Popen(['Xephyr', ':%d' % n, '-screen', '640x480', '-ac', '-nolisten', 'tcp'], env=env, stdout=log, stderr=log))
        for _ in range(60):
            if os.path.exists('/tmp/.X11-unix/X%d' % n):
                break
            if p.poll() is not None:
                return None
            time.sleep(0.1)
        else:
            return None
        self.display = ':%d' % n
        return self.display

    def start_portal(self, env_extra=None):
        env = dict(self.env)
        env['G_MESSAGES_DEBUG'] = 'all'
        env.update(env_extra or {})
        log = open(os.path.join(self.root, 'logs', 'xdp.log'), 'a')
        self.xdp = self.procs.add(subprocess.Popen(['/usr/libexec/xdg-desktop-portal', '-v', '-r'], env=env, stdout=log, stderr=log))
        self.wait_name('org.freedesktop.portal.Desktop', 10)
        return self.xdp

    def stop_proc(self, p):
        if p.poll() is None:
            p.terminate()
            try:
                p.wait(3)
            except subprocess.TimeoutExpired:
                p.kill()
                p.wait()

    def restart_portal(self):
        self.stop_proc(self.xdp)
        time.sleep(0.3)
        return self.start_portal()

    def start_fake_gtk(self, mode='ok', uri='file:///tmp/gtk-fake/from-gtk.txt', env_extra=None, min_reply_ms=0):
        with open(os.path.join(self.fake, 'gtk-mode'), 'w') as f:
            f.write(mode)
        env = dict(self.env)
        env.update(env_extra or {})
        log = open(os.path.join(self.root, 'logs', 'gtk.out'), 'a')
        self.gtk = self.procs.add(subprocess.Popen(
            [PYTHON, FAKE_GTK, '--name', GTK_NAME, '--log', os.path.join(self.fake, 'gtk.jsonl'), '--mode-file', os.path.join(self.fake, 'gtk-mode'),
             '--uri', uri, '--min-reply-ms', str(min_reply_ms)], env=env, stdout=log, stderr=log))
        self.wait_name(GTK_NAME, 10)
        return self.gtk

    def set_gtk_mode(self, mode):
        with open(os.path.join(self.fake, 'gtk-mode'), 'w') as f:
            f.write(mode)

    def gtk_log(self):
        try:
            return [json.loads(l) for l in open(os.path.join(self.fake, 'gtk.jsonl')) if l.strip()]
        except OSError:
            return []

    def start_backend(self, env_extra=None, hooks=True, display=':99'):
        env = dict(self.env)
        env['EXPLORERQT_PORTAL_DIALOG'] = FAKE_DIALOG
        if os.environ.get('EXPLORERQT_PORTAL_MUTATE'):
            env['EXPLORERQT_PORTAL_MUTATE'] = os.environ['EXPLORERQT_PORTAL_MUTATE']
        if display:
            env['DISPLAY'] = display
        env.update(env_extra or {})
        if hooks is False:
            for k in [k for k in env if k.startswith('EXPLORERQT_PORTAL_') and k != 'EXPLORERQT_PORTAL_DIALOG']:
                pass
        self.backend_log = os.path.join(self.root, 'logs', 'backend.err')
        err = open(self.backend_log, 'a')
        self.backend = self.procs.add(subprocess.Popen([portal_bin(hooks), '--backend'], env=env, stdout=err, stderr=err))
        self.wait_name(BUS_NAME, 10)
        return self.backend

    def backend_stderr(self):
        try:
            return open(self.backend_log).read()
        except OSError:
            return ''

    def wait_name(self, name, timeout):
        end = time.time() + timeout
        while time.time() < end:
            if self.name_owner(name):
                return True
            time.sleep(0.05)
        raise RuntimeError('name %s did not appear on the private bus' % name)

    def name_owner(self, name):
        try:
            r = self.conn.call_sync('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', 'GetNameOwner',
                                    self.GLib.Variant('(s)', (name,)), None, self.Gio.DBusCallFlags.NONE, 2000, None)
            return r.unpack()[0]
        except self.GLib.Error:
            return None

    def name_pid(self, name):
        try:
            r = self.conn.call_sync('org.freedesktop.DBus', '/org/freedesktop/DBus', 'org.freedesktop.DBus', 'GetConnectionUnixProcessID',
                                    self.GLib.Variant('(s)', (name,)), None, self.Gio.DBusCallFlags.NONE, 2000, None)
            return r.unpack()[0]
        except self.GLib.Error:
            return None

    def dialog_calls(self):
        try:
            return [json.loads(l) for l in open(os.path.join(self.fake, 'calls.jsonl')) if l.strip()]
        except OSError:
            return []

    def dialog_pids(self):
        try:
            return [int(x) for x in open(os.path.join(self.fake, 'pids')).read().split()]
        except OSError:
            return []

    def set_dialog(self, mode, files=None, raw=None):
        with open(os.path.join(self.fake, 'mode'), 'w') as f:
            f.write(mode)
        if files is not None:
            with open(os.path.join(self.fake, 'files'), 'w') as f:
                json.dump(files, f)
        if raw is not None:
            with open(os.path.join(self.fake, 'raw'), 'wb') as f:
                f.write(raw)

    def close(self):
        self.procs.stop()
        try:
            self.conn.close_sync(None)
        except Exception:
            pass

    # ---- portal client (the frontend: org.freedesktop.portal.FileChooser)
    def call(self, method='OpenFile', title='Abrir', options=None, parent='', timeout=15):
        return PortalCall(self, method, title, options or {}, parent, timeout).start()


class PortalCall:
    _n = 0

    def __init__(self, sb, method, title, options, parent, timeout):
        self.sb, self.method, self.title, self.options, self.parent, self.timeout = sb, method, title, options, parent, timeout
        PortalCall._n += 1
        self.token = 'pt%d_%d' % (os.getpid(), PortalCall._n)
        sender = sb.conn.get_unique_name()[1:].replace('.', '_')
        self.req_path = '/org/freedesktop/portal/desktop/request/%s/%s' % (sender, self.token)
        self.response = None
        self.results = None
        self.t_response = None
        self.error = None

    def start(self):
        Gio, GLib = self.sb.Gio, self.sb.GLib
        self.sub = self.sb.conn.signal_subscribe('org.freedesktop.portal.Desktop', 'org.freedesktop.portal.Request', 'Response', self.req_path, None,
                                                  Gio.DBusSignalFlags.NONE, self._on_response)
        opts = dict(self.options)
        opts['handle_token'] = GLib.Variant('s', self.token)
        self.t0 = time.monotonic()
        try:
            r = self.sb.conn.call_sync('org.freedesktop.portal.Desktop', '/org/freedesktop/portal/desktop', 'org.freedesktop.portal.FileChooser',
                                       self.method, GLib.Variant('(ssa{sv})', (self.parent, self.title, opts)), GLib.VariantType('(o)'),
                                       Gio.DBusCallFlags.NONE, 10000, None)
            self.handle = r.unpack()[0]
        except GLib.Error as e:
            self.error = e.message
            self.handle = None
        return self

    def _on_response(self, conn, sender, path, iface, sig, params):
        self.response, self.results = params.unpack()
        self.t_response = time.monotonic() - self.t0

    def wait(self, timeout=None):
        end = time.monotonic() + (timeout if timeout is not None else self.timeout)
        ctx = self.sb.GLib.MainContext.default()
        while self.response is None and self.error is None and time.monotonic() < end:
            ctx.iteration(False)
            time.sleep(0.005)
        return self

    def close(self):
        try:
            self.sb.conn.call_sync('org.freedesktop.portal.Desktop', self.req_path, 'org.freedesktop.portal.Request', 'Close', None, None,
                                   self.sb.Gio.DBusCallFlags.NONE, 5000, None)
        except self.sb.GLib.Error as e:
            return e.message
        return None

    @property
    def done(self):
        return self.response is not None


def variant_opts(GLib, **kw):
    """Python values -> {name: GLib.Variant} for the FileChooser options (the caller gives ready Variants for the odd ones)."""
    out = {}
    for k, v in kw.items():
        out[k] = v if isinstance(v, GLib.Variant) else GLib.Variant({bool: 'b', str: 's'}[type(v)], v)
    return out


def process_alive(pid):
    try:
        os.kill(pid, 0)
    except ProcessLookupError:
        return False
    except PermissionError:
        return True
    # a zombie that nobody reaped still answers kill 0: look at the state
    try:
        with open('/proc/%d/stat' % pid) as f:
            return f.read().rsplit(')', 1)[1].split()[0] != 'Z'
    except OSError:
        return False


def wait_dead(pid, timeout):
    end = time.time() + timeout
    while time.time() < end:
        if not process_alive(pid):
            return True
        time.sleep(0.05)
    return not process_alive(pid)
