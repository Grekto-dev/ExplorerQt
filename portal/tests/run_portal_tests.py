#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Runner of the portal tests (needs /usr/bin/python3 with PyGObject for the Gio client).

Re-executes itself inside a PRIVATE user+mount namespace (`unshare -Urm`), where /usr/share/xdg-desktop-portal is bind-mounted from a scratch
directory: the portal 1.20 only reads *.portal there, and the sandbox must decide what it sees. Nothing outside the namespace changes (the
mount disappears with it). Exit 77 = skipped (no unshare / no gi / no xdg-desktop-portal).
  run_portal_tests.py [unittest args]      e.g.  -k cancel     or   test_session.SessionTests.test_cancel
Environment: PORTAL_BIN / PORTAL_BIN_NOHOOKS (default: .state/build-fluent/portal/...), EXPLORERQT_PORTAL_MUTATE=nodelay|nodelegate|nolimit|noclosekill
(a mutation switches a protection off in the test-hooks build: the tests that guard it must FAIL).
"""
import os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def main():
    if os.environ.get('PORTAL_TEST_IN_NS') != '1':
        if not os.path.exists('/usr/libexec/xdg-desktop-portal') or subprocess.run([sys.executable, '-c', 'import gi'], capture_output=True).returncode:
            print('SKIP: xdg-desktop-portal or PyGObject missing')
            return 77
        if subprocess.run(['unshare', '-Urm', 'true'], capture_output=True).returncode:
            print('SKIP: unshare -Urm is not available here')
            return 77
        root = tempfile.mkdtemp(prefix='w31ns-', dir=os.environ.get('TMPDIR') or None)
        env = dict(os.environ, PORTAL_TEST_IN_NS='1', PORTAL_TEST_ROOT=root)
        try:
            return subprocess.run(['unshare', '-Urm', '--', sys.executable, os.path.abspath(__file__), *sys.argv[1:]], env=env).returncode
        finally:
            if os.environ.get('PORTAL_KEEP') == '1':
                print('kept: ' + root)
            else:
                subprocess.run(['chmod', '-R', 'u+rwX', root])
                shutil.rmtree(root, ignore_errors=True)
    root = os.environ['PORTAL_TEST_ROOT']
    # the test process itself (Gio.File, the Gio client) must never see the real session: its own connections are explicit
    os.environ['DBUS_SESSION_BUS_ADDRESS'] = 'unix:path=' + os.path.join(root, 'no-session-bus')
    os.environ['DBUS_SYSTEM_BUS_ADDRESS'] = 'unix:path=' + os.path.join(root, 'no-system-bus')
    os.environ['GIO_USE_VFS'] = 'local'
    xdp = os.path.join(root, 'xdp')
    os.makedirs(os.path.join(xdp, 'portals'))
    r = subprocess.run(['mount', '--bind', xdp, '/usr/share/xdg-desktop-portal'], capture_output=True, text=True)
    if r.returncode:
        print('SKIP: cannot bind-mount inside the namespace: ' + r.stderr)
        return 77
    sys.path.insert(0, HERE)
    import unittest
    argv = [sys.argv[0]] + (sys.argv[1:] or ['-v', 'test_session'])
    if '-v' not in argv:
        argv.insert(1, '-v')
    prog = unittest.main(module=None, argv=argv, exit=False)
    return 0 if prog.result.wasSuccessful() else 1


if __name__ == '__main__':
    sys.exit(main())
