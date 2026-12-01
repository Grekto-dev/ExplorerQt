#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stable, rootless install of ExplorerQt that does not depend on any development worktree.

Layout (default root ~/.local/opt/explorerqt):
    <version>-<sha>/      relocatable prefix (bin/ libexec/ lib/ plugins/ share/), SHA256SUMS, STABLE-INSTALL.json
    current  -> <version>-<sha>      previous -> the version that `current` was before
    bin/explorerqt        launcher: execs current/bin/explorerqt (resolved at run time, so a switch needs no .desktop edit)
    backups/              the .desktop files this script replaced
and ~/.local/share/applications/explorerqt.desktop (atomic replace; Exec = the launcher, Icon = the SVG of `current`).
It never touches ~/.local/bin, mimeapps.list, MIME databases or another application's .desktop.
See docs/PACKAGING.md."""
import argparse, fcntl, hashlib, json, os, re, shutil, subprocess, sys, tempfile, time
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
MARKER = '.explorerqt-prefix'
NAME_RE = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._+~-]*$')
PROFILE_RE = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$')


class Fail(Exception):
    pass


def die(msg):
    print(f'install-stable: {msg}', file=sys.stderr)
    sys.exit(1)


def say(msg):
    print(msg, flush=True)


def run(cmd, **kw):
    return subprocess.run(cmd, text=True, capture_output=True, **kw)


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def tree_entries(root):
    """([(sha256, relpath)] of regular files, [(relpath, target)] of symlinks), sorted; the checksum files themselves excluded."""
    files, links = [], []
    root = Path(root)
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames.sort()
        for fn in sorted(filenames):
            p = Path(dirpath) / fn
            rel = p.relative_to(root).as_posix()
            if rel in ('SHA256SUMS', 'SYMLINKS'):
                continue
            if p.is_symlink():
                links.append((rel, os.readlink(p)))
            else:
                files.append((sha256_file(p), rel))
        for dn in dirnames:   # symlinks to directories show up in dirnames
            p = Path(dirpath) / dn
            if p.is_symlink():
                links.append((p.relative_to(root).as_posix(), os.readlink(p)))
    return sorted(files, key=lambda t: t[1]), sorted(links)


def tree_sums(root):
    files, links = tree_entries(root)
    return sorted(files + [(hashlib.sha256(('link:' + t).encode()).hexdigest(), rel) for rel, t in links], key=lambda t: t[1])


def write_sums(root):
    """SHA256SUMS (regular files; `sha256sum -c SHA256SUMS` verifies it) + SYMLINKS ("path -> target")."""
    files, links = tree_entries(root)
    lines = ''.join(f'{h}  {rel}\n' for h, rel in files)
    (Path(root) / 'SHA256SUMS').write_text(lines)
    (Path(root) / 'SYMLINKS').write_text(''.join(f'{rel} -> {t}\n' for rel, t in links))
    return hashlib.sha256(lines.encode()).hexdigest()


def content_digest(root):
    """Digest of the files of an installed version, ignoring the install metadata (it carries the install time)."""
    lines = [f'{h}  {rel}' for h, rel in tree_sums(root) if rel != 'STABLE-INSTALL.json']
    return hashlib.sha256('\n'.join(lines).encode()).hexdigest()


def verify_sums(root):
    root = Path(root)
    sums = root / 'SHA256SUMS'
    if not sums.is_file() or not (root / 'SYMLINKS').is_file():
        raise Fail(f'{root}: no SHA256SUMS / SYMLINKS')
    recorded = {}
    for line in sums.read_text().splitlines():
        h, _, rel = line.partition('  ')
        recorded[rel] = h
    files, links = tree_entries(root)
    actual = {rel: h for h, rel in files}
    bad = sorted(k for k in recorded if actual.get(k) != recorded[k])
    extra = sorted(set(actual) - set(recorded))
    rec_links = sorted(tuple(l.split(' -> ', 1)) for l in (root / 'SYMLINKS').read_text().splitlines())
    if bad or extra or rec_links != links:
        raise Fail(f'{root}: SHA256SUMS/SYMLINKS mismatch (changed/missing: {bad[:3]}, unlisted: {extra[:3]}, links differ: {rec_links != links})')
    return len(recorded)


def check_home():
    home = os.environ.get('HOME', '')
    if not home or not os.path.isabs(home) or home == '/' or '\n' in home or not os.path.isdir(home):
        die(f"HOME must be an existing absolute directory other than / (got '{home}')")
    return Path(home)


def safe_dir(path, what):
    path = Path(os.path.abspath(path))
    if any(ord(c) < 32 for c in str(path)):
        die(f'{what} contains control characters')
    for forbidden in (REPO, REPO / '.state', REPO / '.deps'):
        if path == forbidden or forbidden in path.parents:
            die(f'{what} {path} lies inside the development tree {forbidden}: a stable install must not depend on it')
    if '.state/worktrees' in str(path):
        die(f'{what} {path} lies inside a worktree')
    return path


def cmake_version():
    m = re.search(r'(?m)^set\(EXPLORERQT_VERSION "([^"]+)"\)', (REPO / 'CMakeLists.txt').read_text())
    if not m:
        die('EXPLORERQT_VERSION not found in CMakeLists.txt')
    return m.group(1)


def git_sha():
    r = run(['git', '-C', str(REPO), 'rev-parse', '--short=7', 'HEAD'])
    return r.stdout.strip() if r.returncode == 0 and r.stdout.strip() else ''


def desktop_profile(path):
    """The --profile NAME of the main Exec= line of an existing desktop file, or None."""
    try:
        text = Path(path).read_text(encoding='utf-8')
    except OSError:
        return None
    in_main = False
    for line in text.splitlines():
        if line.startswith('['):
            in_main = line.strip() == '[Desktop Entry]'
        elif in_main and line.startswith('Exec='):
            m = re.search(r'(?:^|\s)--profile[ =]([A-Za-z0-9][A-Za-z0-9._-]*)(?=\s|$)', line)
            return m.group(1) if m else None
    return None


def render_desktop(launcher_dir, icon_path, profile):
    sys.path.insert(0, str(REPO / 'scripts'))
    import render_desktop
    text = render_desktop.render((REPO / 'packaging/explorerqt.desktop.in').read_text(encoding='utf-8'), str(launcher_dir))
    out = []
    for line in text.splitlines():
        if line.startswith('Icon='):
            line = f'Icon={icon_path}'
        elif profile and line.startswith('Exec='):
            # Exec="<launcher>" [args]: insert the profile right after the quoted launcher path
            m = re.match(r'^(Exec="(?:[^"\\]|\\.)*")(.*)$', line)
            line = f'{m.group(1)} --profile {profile}{m.group(2)}'
        out.append(line)
    return '\n'.join(out) + '\n'


def validate_desktop(text, tmp):
    p = Path(tmp) / 'explorerqt.desktop'
    p.write_text(text, encoding='utf-8')
    if shutil.which('desktop-file-validate'):
        r = run(['desktop-file-validate', str(p)])
        if r.returncode:
            raise Fail(f'desktop-file-validate: {r.stdout}{r.stderr}')
        return 'desktop-file-validate ok'
    return 'desktop-file-validate not installed (skipped)'


def atomic_write(path, data, mode=0o644):
    path = Path(path)
    tmp = path.with_name(f'.{path.name}.new.{os.getpid()}')
    tmp.write_text(data, encoding='utf-8')
    os.chmod(tmp, mode)
    os.replace(tmp, path)


def atomic_symlink(target, link):
    link = Path(link)
    tmp = link.with_name(f'.{link.name}.new.{os.getpid()}')
    if tmp.is_symlink() or tmp.exists():
        tmp.unlink()
    os.symlink(target, tmp)
    os.replace(tmp, link)


def private_env(home):
    return {'PATH': '/usr/bin:/bin', 'HOME': str(home), 'XDG_CONFIG_HOME': f'{home}/cfg', 'XDG_CACHE_HOME': f'{home}/cache',
            'XDG_DATA_HOME': f'{home}/data', 'XDG_RUNTIME_DIR': str(home), 'QT_QPA_PLATFORM': 'offscreen', 'LANG': 'C.UTF-8'}


HOST_ROOTS = ('home', 'root', 'mnt', 'media', 'srv', 'Users', 'workspace')   # not 'data': /data/... is a Qt resource path


def host_paths_utf16(artifact, package_root):
    """Host paths held as UTF-16 (QStringLiteral/QLatin1String literals, e.g. a compiled-in data dir) outside `package_root`;
    check-private-libfm-runtime.py only reads the 8-bit encoding."""
    pat = b'|'.join(re.escape(r.encode('utf-16-le')) for r in HOST_ROOTS)
    rx = re.compile(rb'/\x00(?:' + pat + rb')(?:/\x00(?:[\x21-\x7e]\x00)+)+')
    root = str(Path(package_root).resolve())
    out = set()
    for m in rx.finditer(Path(artifact).read_bytes()):
        text = m.group(0).decode('utf-16-le', 'replace')
        if not (text == root or text.startswith(root + '/')):
            out.add(text)
    return sorted(out)


# System libraries the .deb lists in Depends that a machine without the package (and without root) can fetch with `apt-get download`.
FETCHABLE = {'libmenu-cache.so.3': 'libmenu-cache3'}


def missing_system_libs(prefix):
    r = run(['ldd', str(Path(prefix) / 'libexec/explorerqt')], env={'PATH': '/usr/bin:/bin'})
    return sorted(set(re.findall(r'^\s*(\S+)\s+=>\s+not found', r.stdout, re.M)))


def fetch_missing_libs(prefix, tmp):
    """Rootless fallback for a host that lacks a Depends package: `apt-get download` + `dpkg-deb -x` (no dpkg database change,
    no root), then the .so files are copied into <prefix>/lib, which the binaries already search ($ORIGIN/../lib).
    Returns the list of 'package: file' that were bundled."""
    done = []
    for lib in missing_system_libs(prefix):
        pkg = FETCHABLE.get(lib)
        if not pkg:
            raise Fail(f'{lib} is missing on this host and is not one of the libraries this script can fetch: install the package that provides it')
        d = Path(tmp) / f'dl-{pkg}'
        d.mkdir()
        r = run(['apt-get', 'download', pkg], cwd=d)
        debs = sorted(d.glob('*.deb'))
        if r.returncode or not debs:
            raise Fail(f'apt-get download {pkg} failed: {r.stderr.strip()[-300:]}')
        x = d / 'x'
        if run(['dpkg-deb', '-x', str(debs[0]), str(x)]).returncode:
            raise Fail(f'dpkg-deb -x {debs[0].name} failed')
        found = [f for f in x.rglob(lib.split('.so')[0] + '.so*') if f.is_file() or f.is_symlink()]
        if not found:
            raise Fail(f'{pkg} does not contain {lib}')
        for f in found:
            dst = Path(prefix) / 'lib' / f.name
            if f.is_symlink():
                os.symlink(os.readlink(f), dst)
            else:
                shutil.copy2(f, dst)
        lic = x / 'usr/share/doc' / pkg / 'copyright'
        if lic.is_file():
            ddir = Path(prefix) / 'share/doc'
            ddir.mkdir(parents=True, exist_ok=True)
            shutil.copy2(lic, ddir / f'copyright.{pkg}')
        done.append(f'{pkg}: {lib}')
    return done


def validate_prefix(prefix, expect_version):
    """Everything that must hold for an installed copy; raises Fail. Returns report lines."""
    prefix = Path(prefix)
    rep = []
    binary = prefix / 'libexec/explorerqt'
    for need in ('bin/explorerqt', 'libexec/explorerqt', 'libexec/qt.conf', 'plugins/platforms/libqxcb.so',
                 'share/icons/hicolor/scalable/apps/explorerqt.svg', MARKER):
        if not (prefix / need).exists():
            raise Fail(f'prefix lacks {need}')
    fm = sorted((prefix / 'lib').glob('libfm-qt6.so.*.*'))
    if not fm:
        raise Fail('prefix lacks the private libfm-qt6')
    # no host / worktree path inside the app and the private libfm (same rule as scripts/run.sh's check)
    import runpy
    chk = runpy.run_path(str(REPO / 'scripts/fidelity/check-private-libfm-runtime.py'))
    for artifact in [binary] + fm:
        foreign = chk['embedded_foreign_paths'](artifact, prefix.resolve()) + host_paths_utf16(artifact, prefix)
        if foreign:
            raise Fail(f'{artifact.name} embeds paths outside the package: {foreign[:3]}')
    rep.append('no host/worktree path embedded in libexec/explorerqt and libfm-qt6')
    # loader view under a clean environment: nothing unresolved, libfm-qt6 and Qt come from the prefix
    ldd = run(['ldd', str(binary)], env={'PATH': '/usr/bin:/bin'})
    if ldd.returncode or 'not found' in ldd.stdout:
        raise Fail(f'ldd: unresolved libraries:\n{ldd.stdout}{ldd.stderr}')
    real = prefix.resolve()
    for line in ldd.stdout.splitlines():
        m = re.match(r'\s*(libfm-qt6\.so\S*|libQt6\w+\.so\S*)\s+=>\s+(\S+)', line)
        if m and real not in Path(m.group(2)).resolve().parents:
            raise Fail(f'{m.group(1)} resolves outside the prefix: {m.group(2)}')
        if re.search(r'/(\.state|\.deps)/|/worktrees/', line):
            raise Fail(f'loader resolves into a development tree: {line.strip()}')
    rep.append('ldd (env -i): libfm-qt6 and Qt resolve inside the prefix')
    with tempfile.TemporaryDirectory(prefix='explorerqt-stable-') as home:
        r = run([str(prefix / 'bin/explorerqt'), '--version'], env=private_env(home), timeout=60)
        out = (r.stdout + r.stderr).strip()
        if r.returncode or expect_version not in out:
            raise Fail(f'--version failed or wrong (expected {expect_version}): rc={r.returncode} {out[:200]}')
        rep.append(f'--version (offscreen, private HOME): {out.splitlines()[-1]}')
    return rep


class Stable:
    def __init__(self, a):
        self.a = a
        self.home = check_home()
        self.root = safe_dir(a.dest_root or self.home / '.local/opt/explorerqt', 'destination')
        self.apps = safe_dir(a.applications_dir or self.home / '.local/share/applications', 'applications directory')
        self.desktop = self.apps / 'explorerqt.desktop'
        self.dry = a.dry_run
        if a.profile is not None and not PROFILE_RE.match(a.profile):
            die(f'invalid --profile {a.profile!r}')

    # ---- state ----------------------------------------------------------------------------------------------
    def link_target(self, name):
        p = self.root / name
        return os.readlink(p) if p.is_symlink() else None

    def owned(self, d):
        return d.is_dir() and not d.is_symlink() and (d / MARKER).is_file() and (d / 'STABLE-INSTALL.json').is_file()

    def versions(self):
        return sorted((d for d in self.root.iterdir() if self.owned(d)), key=lambda d: d.stat().st_mtime) if self.root.is_dir() else []

    # ---- sources -> a staged prefix ---------------------------------------------------------------------------
    def make_source(self, tmp):
        a = self.a
        if a.from_prefix:
            src = Path(a.from_prefix)
            if not (src / MARKER).is_file():
                raise Fail(f'{src} is not a prefix made by make-portable-prefix.sh (no {MARKER})')
            dst = Path(tmp) / 'prefix'
            shutil.copytree(src, dst, symlinks=True)
            return dst
        if a.from_deb:
            deb = Path(a.from_deb)
            if not deb.is_file():
                raise Fail(f'no such .deb: {deb}')
            ex = Path(tmp) / 'deb'
            r = run(['dpkg-deb', '-x', str(deb), str(ex)])
            if r.returncode:
                raise Fail(f'dpkg-deb -x failed: {r.stderr}')
            dst = ex / 'opt/explorerqt'
            doc = dst / 'share/doc'
            if doc.is_symlink():   # the package links share/doc to /usr/share/doc/explorerqt: make it a real folder here
                doc.unlink()
                shutil.copytree(ex / 'usr/share/doc/explorerqt', doc)
            if (ex / 'usr/share/man').is_dir():
                shutil.copytree(ex / 'usr/share/man', dst / 'share/man', dirs_exist_ok=True)
            if not (dst / MARKER).exists():
                (dst / MARKER).write_text('explorerqt portable prefix (from .deb)\n')
            if not (dst / 'share/explorerqt/portal/portal-system-files.sh').is_file():
                say('note: this .deb has no share/explorerqt/portal/portal-system-files.sh (built before the fix): Preferences > other applications '
                    'will not show the command to turn the portal backend on for this copy; use a newer .deb')
            return dst
        install_dir = Path(a.install_dir or REPO / '.state/install-release')
        overlay = Path(a.overlay or REPO / '.state/libfm-overlay-release')
        dst = Path(tmp) / 'prefix'
        r = run(['bash', str(REPO / 'scripts/make-portable-prefix.sh'), '--prefix', str(dst), '--install-dir', str(install_dir),
                 '--overlay', str(overlay)])
        if r.returncode:
            raise Fail(f'make-portable-prefix.sh failed:\n{r.stdout}{r.stderr}')
        return dst

    def plan_name(self):
        version = self.a.version or cmake_version()
        sha = self.a.git_sha or git_sha() or 'nogit'
        name = f'{version}-{sha}'
        if not NAME_RE.match(name):
            die(f'invalid version label {name!r}')
        return version, sha, name

    # ---- actions --------------------------------------------------------------------------------------------
    def install(self):
        a = self.a
        version, sha, name = self.plan_name()
        profile = a.profile if a.profile is not None else desktop_profile(self.desktop)
        launcher_dir = self.root / 'bin'
        icon = self.root / 'current/share/icons/hicolor/scalable/apps/explorerqt.svg'
        source = ('deb ' + a.from_deb) if a.from_deb else ('prefix ' + a.from_prefix) if a.from_prefix else \
            f'build (install {a.install_dir or ".state/install-release"}, overlay {a.overlay or ".state/libfm-overlay-release"})'
        say(f'plan: install ExplorerQt {version} as {self.root}/{name}  [source: {source}]')
        cur_now = self.link_target('current')
        say(f'plan: current -> {name}; previous -> ' + (f'{cur_now}' if cur_now and cur_now != name else '(unchanged)' if cur_now else '(none)'))
        say(f'plan: launcher {launcher_dir}/explorerqt; desktop {self.desktop} (profile: {profile or "none"}; '
            f'existing profile {"preserved" if a.profile is None and profile else "n/a"})')
        say(f'plan: keep {a.keep} version(s); never touches ~/.local/bin, MIME, other .desktop files')
        if self.dry:
            say('dry-run: nothing written')
            return
        self.root.mkdir(parents=True, exist_ok=True)
        self.apps.mkdir(parents=True, exist_ok=True)
        lock = open(self.root / '.lock', 'w')
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        stage_root = Path(tempfile.mkdtemp(prefix='.stage.', dir=self.root))
        try:
            src = self.make_source(stage_root)
            stage = stage_root / name
            if src.parent != stage_root or src.name != name:
                os.rename(src, stage) if src.parent == stage_root else shutil.move(str(src), str(stage))
            for stale in ('SHA256SUMS', 'SYMLINKS'):
                if (stage / stale).exists():
                    (stage / stale).unlink()
            bundled = []
            miss = missing_system_libs(stage)
            if miss and a.fetch_missing_libs:
                bundled = fetch_missing_libs(stage, stage_root)
                say('bundled system libraries missing on this host (rootless, apt-get download): ' + '; '.join(bundled))
            elif miss:
                raise Fail(f'libraries missing on this host: {", ".join(miss)}. Install the packages named in Depends (sudo apt install ...) '
                           'or re-run with --fetch-missing-libs (rootless: apt-get download + copy into the prefix)')
            bin_sha = sha256_file(stage / 'libexec/explorerqt')
            meta = {'name': name, 'version': version, 'git': sha, 'binary_sha256': bin_sha, 'bundled_system_libs': bundled, 'source': 'deb' if a.from_deb else 'prefix' if a.from_prefix else 'build',
                    'installed_at': time.strftime('%Y-%m-%dT%H:%M:%S%z')}
            (stage / 'STABLE-INSTALL.json').write_text(json.dumps(meta, indent=1) + '\n')
            write_sums(stage)
            verify_sums(stage)
            for line in validate_prefix(stage, version):
                say(f'staged check: {line}')
            final = self.root / name
            if final.exists():
                if self.owned(final) and content_digest(final) == content_digest(stage):
                    verify_sums(final)
                    say(f'{final} already holds this exact build: kept as is (idempotent)')
                else:
                    n = 2
                    while (self.root / f'{name}.{n}').exists():
                        n += 1
                    final = self.root / f'{name}.{n}'
                    say(f'{name} exists with different content: installing as {final.name}')
                    os.rename(stage, final)
            else:
                os.rename(stage, final)
            say(f'installed: {final}')
            self.switch(final.name, keep_old_as_previous=True)
            self.write_launcher()
            self.write_desktop(profile)
            self.prune(a.keep)
            self.final_check(final.name)
        finally:
            shutil.rmtree(stage_root, ignore_errors=True)
            fcntl.flock(lock, fcntl.LOCK_UN)

    def switch(self, new_name, keep_old_as_previous):
        old = self.link_target('current')
        if old == new_name:
            return
        if old and keep_old_as_previous and (self.root / old).is_dir():
            atomic_symlink(old, self.root / 'previous')
        atomic_symlink(new_name, self.root / 'current')
        say(f'current -> {new_name}' + (f' (previous -> {old})' if old else ''))

    def write_launcher(self):
        d = self.root / 'bin'
        d.mkdir(exist_ok=True)
        text = ('#!/bin/sh\n# ExplorerQt stable launcher (scripts/install-stable.sh). Resolves ../current at run time:\n'
                '# switching or rolling back versions needs no change to the .desktop file.\n'
                'self=$(readlink -f -- "$0") || exit 1\nhere=${self%/*}\n'
                'exec "$here/../current/bin/explorerqt" "$@"\n')
        p = d / 'explorerqt'
        if not p.exists() or p.read_text() != text:
            atomic_write(p, text, 0o755)

    def write_desktop(self, profile):
        text = render_desktop(self.root / 'bin', self.root / 'current/share/icons/hicolor/scalable/apps/explorerqt.svg', profile)
        with tempfile.TemporaryDirectory(prefix='explorerqt-desktop-') as t:
            note = validate_desktop(text, t)
        old = self.desktop.read_text(encoding='utf-8') if self.desktop.is_file() else None
        if old == text:
            say(f'{self.desktop}: already up to date ({note})')
            return
        if old is not None:
            bdir = self.root / 'backups'
            bdir.mkdir(exist_ok=True)
            tag = hashlib.sha256(old.encode()).hexdigest()[:8]
            if not list(bdir.glob(f'explorerqt.desktop.*.{tag}')):
                (bdir / f'explorerqt.desktop.{time.strftime("%Y%m%d-%H%M%S")}.{tag}').write_text(old, encoding='utf-8')
                say(f'previous desktop file saved in {bdir}')
        atomic_write(self.desktop, text)
        say(f'{self.desktop}: written atomically ({note})')

    def prune(self, keep):
        cur, prev = self.link_target('current'), self.link_target('previous')
        olds = [d for d in self.versions() if d.name not in (cur, prev)]
        extra = len(self.versions()) - max(keep, 2)
        for d in olds[:max(extra, 0)]:
            shutil.rmtree(d)
            say(f'pruned old version {d.name}')

    def final_check(self, name):
        cur = self.root / 'current'
        n = verify_sums(cur.resolve())
        say(f'sha256: {n} files of {cur.resolve().name} match SHA256SUMS')
        text = self.desktop.read_text(encoding='utf-8')
        if re.search(r'\.state|/worktrees/|\.deps', text):
            raise Fail('the desktop file still refers to a development tree')
        for m in re.finditer(r'^Exec="((?:[^"\\]|\\.)*)"', text, re.M):
            exe = m.group(1).replace('\\\\', '\\')
            if not os.access(exe, os.X_OK):
                raise Fail(f'Exec target is not executable: {exe}')
        with tempfile.TemporaryDirectory(prefix='explorerqt-desktop-') as t:
            say(validate_desktop(text, t) + ' (final file)')
        for line in validate_prefix(cur.resolve(), cmake_version() if not self.a.version else self.a.version):
            say(f'final check: {line}')

    def rollback(self):
        prev, cur = self.link_target('previous'), self.link_target('current')
        if not prev or not (self.root / prev).is_dir():
            die('no previous version to roll back to')
        profile = desktop_profile(self.desktop)
        say(f'plan: rollback current {cur} -> {prev}; previous -> {cur}')
        if self.dry:
            say('dry-run: nothing written')
            return
        lock = open(self.root / '.lock', 'w')
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        verify_sums(self.root / prev)
        atomic_symlink(prev, self.root / 'current')
        if cur:
            atomic_symlink(cur, self.root / 'previous')
        self.write_launcher()
        self.write_desktop(profile)
        n = verify_sums((self.root / 'current').resolve())
        say(f'rolled back: current -> {prev} ({n} files verified)')
        meta = json.loads((self.root / prev / 'STABLE-INSTALL.json').read_text())
        for line in validate_prefix(self.root / prev, meta['version']):
            say(f'final check: {line}')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    g = ap.add_mutually_exclusive_group()
    g.add_argument('--from-deb', metavar='FILE', help='install the contents of an explorerqt .deb (dpkg-deb -x; nothing is run as root)')
    g.add_argument('--from-prefix', metavar='DIR', help='copy a prefix made by make-portable-prefix.sh')
    ap.add_argument('--install-dir', help='(default source) Release install dir of scripts/build.sh --install-dir [.state/install-release]')
    ap.add_argument('--overlay', help='Release libfm-qt overlay of scripts/build.sh --overlay-prefix [.state/libfm-overlay-release]')
    ap.add_argument('--dest-root', help='default ~/.local/opt/explorerqt')
    ap.add_argument('--applications-dir', help='default ~/.local/share/applications')
    ap.add_argument('--profile', help='--profile NAME for the Exec lines (default: keep the one of the existing explorerqt.desktop)')
    ap.add_argument('--version', help='version label (default EXPLORERQT_VERSION of CMakeLists.txt)')
    ap.add_argument('--git-sha', help='commit label (default: git rev-parse --short=7 HEAD of this checkout)')
    ap.add_argument('--keep', type=int, default=3, help='versions kept (>= 2: current and previous are never removed)')
    ap.add_argument('--fetch-missing-libs', action='store_true', help='rootless: fetch (apt-get download) the Depends libraries this host lacks and bundle them in the prefix')
    ap.add_argument('--rollback', action='store_true', help='make `previous` the current version again')
    ap.add_argument('--dry-run', action='store_true', help='print what would be done, write nothing')
    a = ap.parse_args()
    try:
        s = Stable(a)
        s.rollback() if a.rollback else s.install()
    except Fail as e:
        die(str(e))
    except BlockingIOError:
        die('another install-stable is running (lock held)')


if __name__ == '__main__':
    main()
