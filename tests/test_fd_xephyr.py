#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""`explorerqt --file-dialog open --dir D` opens the REAL window (xcb, a window manager, XTEST keys) in a PRIVATE Xephyr, returns the path chosen
by keyboard and exits 0; Escape cancels it and exits 1. Never touches :0 / :1 (the host display is only the parent of the private Xephyr: it is passed
to Xephyr's own environment and nowhere else). Skips (77) when there is no host display, no Xephyr / metacity or no python-xlib.

env: EXPLORER_BINARY (the built explorerqt), LD_LIBRARY_PATH (the private libfm), HOST_DISPLAY (default $DISPLAY) + XAUTHORITY of the host.
"""
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest

SKIP = 77
HOST_DISPLAY = os.environ.get('EXPLORER_XEPHYR_HOST_DISPLAY') or os.environ.get('DISPLAY') or ''
BINARY = os.environ.get('EXPLORER_BINARY', '')
try:
    from Xlib import X, XK, Xutil, display
    from Xlib.ext import xtest
    HAVE_XLIB = True
except Exception:  # pragma: no cover
    HAVE_XLIB = False


def tool(name):
    return shutil.which(name)


class Session:
    """Xephyr + metacity on a free private display; every child is killed by PID (never by name)."""

    def __init__(self, root):
        self.root = root
        self.pids = []
        for n in range(171, 199):
            if not os.path.exists(f'/tmp/.X11-unix/X{n}') and not os.path.exists(f'/tmp/.X{n}-lock'):
                self.disp = f':{n}'
                break
        else:
            raise RuntimeError('no free private display')
        assert self.disp not in (':0', ':1')
        host_env = {'PATH': os.environ.get('PATH', '/usr/bin:/bin'), 'DISPLAY': HOST_DISPLAY,
                    'XAUTHORITY': os.environ.get('XAUTHORITY') or os.path.expanduser('~/.Xauthority')}
        self.xephyr = subprocess.Popen(['Xephyr', self.disp, '-screen', '1280x800', '-dpi', '96', '-ac', '-nolisten', 'tcp'], env=host_env,
                                       stdout=open(os.path.join(root, 'xephyr.log'), 'w'), stderr=subprocess.STDOUT, start_new_session=True)
        self.pids.append(self.xephyr.pid)
        for _ in range(100):
            if os.path.exists(f'/tmp/.X11-unix/X{self.disp[1:]}'):
                break
            time.sleep(0.1)
        else:
            raise RuntimeError('Xephyr did not start (see xephyr.log)')
        wm_home = os.path.join(root, 'wmhome')
        os.makedirs(wm_home, exist_ok=True)
        wm = subprocess.Popen(['metacity', f'--display={self.disp}', '--sm-disable', '--no-composite'],
                              env={'PATH': host_env['PATH'], 'DISPLAY': self.disp, 'HOME': wm_home, 'DBUS_SESSION_BUS_ADDRESS': 'unix:path=/nonexistent'},
                              stdout=open(os.path.join(root, 'wm.log'), 'w'), stderr=subprocess.STDOUT, start_new_session=True)
        self.pids.append(wm.pid)
        time.sleep(1.0)
        self.d = display.Display(self.disp)
        self.root_win = self.d.screen().root

    def close(self):
        try:
            self.d.close()
        except Exception:
            pass
        for sig in (signal.SIGTERM, signal.SIGKILL):
            for pid in reversed(self.pids):
                try:
                    os.killpg(pid, sig)
                except Exception:
                    pass
            time.sleep(0.5)

    # ---- X helpers
    def windows(self):
        out = []

        def walk(w):
            try:
                name = w.get_wm_name()
                if name:
                    a = w.get_attributes()
                    g = w.get_geometry()
                    out.append((name, a.map_state == X.IsViewable, g.width, g.height, w))
                for c in w.query_tree().children:
                    walk(c)
            except Exception:
                pass
        walk(self.root_win)
        return out

    def wait_window(self, title, timeout=25.0):
        end = time.time() + timeout
        while time.time() < end:
            for name, viewable, w, h, win in self.windows():
                if name == title and viewable and w > 300:
                    return win, w, h
            time.sleep(0.2)
        return None

    def key(self, name, shift=False):
        sym = XK.string_to_keysym(name)
        code = self.d.keysym_to_keycode(sym)
        if shift:
            xtest.fake_input(self.d, X.KeyPress, self.d.keysym_to_keycode(XK.string_to_keysym('Shift_L')))
        xtest.fake_input(self.d, X.KeyPress, code)
        xtest.fake_input(self.d, X.KeyRelease, code)
        if shift:
            xtest.fake_input(self.d, X.KeyRelease, self.d.keysym_to_keycode(XK.string_to_keysym('Shift_L')))
        self.d.sync()
        time.sleep(0.05)

    def type(self, text):
        for ch in text:
            if ch == '.':
                self.key('period')
            elif ch == '-':
                self.key('minus')
            elif ch == '_':
                self.key('underscore', shift=True)
            elif ch.isupper():
                self.key(ch.lower(), shift=True)
            else:
                self.key(ch)

    def move_pointer(self, x, y):
        xtest.fake_input(self.d, X.MotionNotify, x=x, y=y)
        self.d.sync()
        time.sleep(0.1)


@unittest.skipUnless(BINARY and os.path.exists(BINARY), 'EXPLORER_BINARY is not set')
class FileDialogCliInXephyr(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not HOST_DISPLAY or not HAVE_XLIB or not tool('Xephyr') or not tool('metacity'):
            raise unittest.SkipTest('needs a host display (to nest a private Xephyr), python-xlib, Xephyr and metacity')
        scratch = os.environ.get('TMPDIR') or tempfile.gettempdir()
        cls.root = tempfile.mkdtemp(prefix='fdx-', dir=scratch)
        for d in ('h', 'c', 'd', 'k', 's', 'r', 't'):
            os.makedirs(os.path.join(cls.root, d), mode=0o700)
        cls.dir = os.path.join(cls.root, 'fixture')
        os.makedirs(os.path.join(cls.dir, 'pasta'))
        for n in ('a.txt', 'b.txt', 'relatorio.txt'):
            with open(os.path.join(cls.dir, n), 'w') as f:
                f.write(n)
        cls.session = Session(cls.root)

    @classmethod
    def tearDownClass(cls):
        if getattr(cls, 'session', None):
            cls.session.close()
        shutil.rmtree(getattr(cls, 'root', ''), ignore_errors=True)

    def start(self, *args):
        r = self.root
        env = {'PATH': os.environ.get('PATH', '/usr/bin:/bin'), 'DISPLAY': self.session.disp, 'HOME': os.path.join(r, 'h'),
               'XDG_CONFIG_HOME': os.path.join(r, 'c'), 'XDG_DATA_HOME': os.path.join(r, 'd'), 'XDG_CACHE_HOME': os.path.join(r, 'k'),
               'XDG_STATE_HOME': os.path.join(r, 's'), 'XDG_RUNTIME_DIR': os.path.join(r, 'r'), 'TMPDIR': os.path.join(r, 't'),
               'QT_QPA_PLATFORM': 'xcb', 'NO_AT_BRIDGE': '1', 'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8', 'EXPLORERQT_LANG': 'pt_BR',
               'LD_LIBRARY_PATH': os.environ.get('LD_LIBRARY_PATH', ''), 'QT_LOGGING_RULES': 'qt.qpa.*=false'}
        for k in ('DBUS_SESSION_BUS_ADDRESS', 'QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH', 'QML2_IMPORT_PATH'):
            if k in os.environ:
                env[k] = os.environ[k]
        return subprocess.Popen([BINARY, '--file-dialog', *args], env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, start_new_session=True)

    def finish(self, proc, timeout=15):
        try:
            out, err = proc.communicate(timeout=timeout)
        except subprocess.TimeoutExpired:
            os.killpg(proc.pid, signal.SIGKILL)
            out, err = proc.communicate()
            self.fail(f'the dialog did not exit; stderr={err!r}')
        return proc.returncode, out, err

    def open_window(self, proc, title='Abrir'):
        found = self.session.wait_window(title)
        if found is None:
            os.killpg(proc.pid, signal.SIGKILL)
            _, err = proc.communicate()
            self.fail(f'no window "{title}" in the private display; stderr={err!r}; windows={[w[0] for w in self.session.windows()]}')
        win, w, h = found
        g = win.get_geometry()
        self.session.move_pointer(max(w // 2, 100), max(h // 2, 100))
        time.sleep(1.0)   # past the 400 ms input shield; the window manager gives it the focus
        return win, w, h

    def test_open_returns_the_path_typed_in_the_name_field(self):
        proc = self.start('open', '--dir', self.dir)
        win, w, h = self.open_window(proc)
        self.assertGreaterEqual(w, 981)                       # the real window: the 981x690 visible frame of the user's capture, + shadow margin
        self.assertGreaterEqual(h, 690)
        self.session.type('b.txt')
        self.session.key('Return')
        rc, out, err = self.finish(proc)
        self.assertEqual(rc, 0, err)
        self.assertEqual(out, os.path.join(self.dir, 'b.txt') + '\n')

    def test_escape_cancels_with_exit_1_and_prints_nothing(self):
        proc = self.start('open', '--dir', self.dir)
        self.open_window(proc)
        self.session.key('Escape')
        rc, out, err = self.finish(proc)
        self.assertEqual(rc, 1, err)
        self.assertEqual(out, '')

    def test_a_name_that_does_not_exist_asks_and_does_not_return(self):
        proc = self.start('open', '--dir', self.dir)
        self.open_window(proc)
        self.session.type('nao-existe.txt')
        self.session.key('Return')
        time.sleep(1.5)
        self.assertIsNone(proc.poll(), 'Open of a missing name must not finish the dialog (a box asks first)')
        self.assertTrue(any(n == 'Abrir' for n, v, _, _, _ in self.session.windows() if v))
        self.session.key('Return')       # the box (its default button) closes it
        time.sleep(0.8)
        self.session.key('Escape')       # then Esc cancels the dialog
        rc, out, err = self.finish(proc)
        self.assertEqual(rc, 1, err)
        self.assertEqual(out, '')

    def test_the_selection_of_the_list_is_returned_with_shift_tab_and_type_ahead(self):
        proc = self.start('open', '--dir', self.dir)
        self.open_window(proc)
        self.session.key('Tab', shift=True)   # the focus starts in Name; Shift+Tab goes back round to the LIST (measured order, tst_filedialog)
        time.sleep(0.4)
        self.session.type('b')                # type-ahead: the first item that starts with "b" (b.txt)
        time.sleep(0.5)
        self.session.key('Return')            # Enter on a file in the list opens (returns) it
        rc, out, err = self.finish(proc)
        self.assertEqual(rc, 0, err)
        self.assertEqual(out, os.path.join(self.dir, 'b.txt') + '\n')


if __name__ == '__main__':
    program = unittest.main(verbosity=2, exit=False)
    res = program.result
    if res.wasSuccessful() and res.skipped and res.testsRun - len(res.skipped) <= 0:   # (a class-level skip counts as 1 skipped and 0 run)
        sys.exit(SKIP)   # ctest SKIP_RETURN_CODE: no host display / no Xephyr
    sys.exit(0 if res.wasSuccessful() else 1)
