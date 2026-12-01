#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Click-outside dismissal of the application chooser ("Abrir com" / Properties > Alterar...), with REAL pointer events (XTEST) on the xcb platform
in a PRIVATE Xephyr + metacity. The probe (chooser_dismiss_probe) calls the very `ExplorerChooser::choose()` every call site uses over a window chain
owner -> Propriedades (kind=props) and a second window of the same application. A click on any window behind the chooser, on a window of another
application, or on the empty desktop must close it with nothing chosen; a click inside it (heading, list row, its own links) must not, and the file
picker its link opens must keep it open. Never touches :0 / :1 (the host display is only the parent of the private Xephyr). Skips (77) without a
host display, Xephyr, metacity or python-xlib.

env: CHOOSER_PROBE (the built chooser_dismiss_probe), LD_LIBRARY_PATH (the private libfm), EXPLORER_XEPHYR_HOST_DISPLAY (default $DISPLAY) + XAUTHORITY.
"""
import os
import queue
import shutil
import signal
import subprocess
import sys
import tempfile
import threading
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_fd_xephyr as base  # noqa: E402  (Session: Xephyr + metacity, X helpers)
from test_fd_xephyr import X, Xutil, xtest  # noqa: E402

PROBE = os.environ.get('CHOOSER_PROBE', '')
TITLES = ('Selecione um aplicativo',)


class Probe:
    def __init__(self, test, kind):
        r = test.root
        env = {'PATH': os.environ.get('PATH', '/usr/bin:/bin'), 'DISPLAY': test.session.disp, 'HOME': os.path.join(r, 'h'),
               'XDG_CONFIG_HOME': os.path.join(r, 'c'), 'XDG_DATA_HOME': os.path.join(r, 'd'), 'XDG_CACHE_HOME': os.path.join(r, 'k'),
               'XDG_STATE_HOME': os.path.join(r, 's'), 'XDG_RUNTIME_DIR': os.path.join(r, 'r'), 'TMPDIR': os.path.join(r, 't'),
               'QT_QPA_PLATFORM': 'xcb', 'NO_AT_BRIDGE': '1', 'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8',
               'LD_LIBRARY_PATH': os.environ.get('LD_LIBRARY_PATH', ''), 'QT_LOGGING_RULES': 'qt.qpa.*=false'}
        for k in ('DBUS_SESSION_BUS_ADDRESS', 'QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH', 'CHD_SPY'):
            if k in os.environ:
                env[k] = os.environ[k]
        self.proc = subprocess.Popen([PROBE, '--kind=' + kind], env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                                     start_new_session=True)
        self.lines = []
        self.q = queue.Queue()
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.proc.stdout:
            self.lines.append(line.rstrip('\n'))

    def geoms(self):
        out = {}
        for ln in list(self.lines):
            p = ln.split()
            if p and p[0] == 'GEOM':
                out[p[1]] = tuple(int(v) for v in p[2:6])
        return out

    def results(self):
        return [ln for ln in self.lines if ln.startswith('RESULT')]

    def wait_line(self, prefix, timeout=15.0):
        end = time.time() + timeout
        while time.time() < end:
            if any(ln.startswith(prefix) for ln in self.lines):
                return True
            if self.proc.poll() is not None and not any(ln.startswith(prefix) for ln in self.lines):
                time.sleep(0.2)
            time.sleep(0.1)
        return False

    def kill(self):
        if self.proc.poll() is None:
            try:
                os.killpg(self.proc.pid, signal.SIGKILL)
            except Exception:
                pass
        try:
            self.proc.wait(timeout=5)
        except Exception:
            pass


@unittest.skipUnless(PROBE and os.path.exists(PROBE), 'CHOOSER_PROBE is not set')
class ChooserDismissInXephyr(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not base.HOST_DISPLAY or not base.HAVE_XLIB or not base.tool('Xephyr') or not base.tool('metacity'):
            raise unittest.SkipTest('needs a host display (to nest a private Xephyr), python-xlib, Xephyr and metacity')
        scratch = os.environ.get('TMPDIR') or tempfile.gettempdir()
        cls.root = tempfile.mkdtemp(prefix='chd-', dir=scratch)
        for d in ('h', 'c', 'd', 'k', 's', 'r', 't'):
            os.makedirs(os.path.join(cls.root, d), mode=0o700)
        cls.session = base.Session(cls.root)

    @classmethod
    def tearDownClass(cls):
        if getattr(cls, 'session', None):
            cls.session.close()
        shutil.rmtree(getattr(cls, 'root', ''), ignore_errors=True)

    def setUp(self):
        self.probes = []

    def tearDown(self):
        for p in self.probes:
            p.kill()

    # ---- helpers
    def start(self, kind):
        p = Probe(self, kind)
        self.probes.append(p)
        return p

    def titled(self, prefix):
        return [(n, w, h, win) for n, v, w, h, win in self.session.windows() if v and n.startswith(prefix)]

    def chooser_open(self):
        return bool(self.titled(TITLES[0]))

    def open_chooser(self, kind):
        p = self.start(kind)
        self.assertTrue(p.wait_line('GEOM chooser', 20), 'the chooser did not appear; stdout=%r stderr=%r' % (p.lines, p.proc.stderr.read() if p.proc.poll() is not None else ''))
        time.sleep(0.4)
        self.assertTrue(self.chooser_open(), 'no chooser window in the X server')
        # the window manager gives the new window the focus; park the pointer inside it as a user would
        g = p.geoms()['chooser']
        self.session.move_pointer(g[0] + g[2] // 2, g[1] + g[3] // 2)
        time.sleep(0.5)
        return p

    def click(self, x, y, button=1):
        s = self.session
        xtest.fake_input(s.d, X.MotionNotify, x=x, y=y)
        s.d.sync()
        time.sleep(0.15)
        xtest.fake_input(s.d, X.ButtonPress, button)
        s.d.sync()
        time.sleep(0.08)
        xtest.fake_input(s.d, X.ButtonRelease, button)
        s.d.sync()
        time.sleep(0.15)

    def settle(self, p, closes, timeout=3.0):
        """True when the chooser went away (probe printed RESULT) within the timeout."""
        end = time.time() + timeout
        while time.time() < end:
            if p.results():
                return True
            time.sleep(0.1)
        return False

    def frame_of(self, title):
        """Geometry of the WINDOW MANAGER's frame of the client titled `title` (title bar + borders) in root coordinates."""
        for n, v, w, h, win in self.session.windows():
            if n == title and v:
                c = win
                while True:
                    parent = c.query_tree().parent
                    if parent.id == self.session.root_win.id:
                        break
                    c = parent
                g = c.get_geometry()
                return g.x, g.y, g.width, g.height
        return None

    def assert_dismissed(self, p, what):
        self.assertTrue(self.settle(p, True), '%s: the chooser stayed open (stdout=%r)' % (what, p.lines))
        self.assertEqual(p.results(), ['RESULT none 0'], what)
        self.assertTrue(p.wait_line('ALIVE', 5), what + ': the application did not survive the close')
        self.assertEqual(p.proc.wait(timeout=10), 0, what + ': the probe crashed')
        self.assertEqual(len(p.results()), 1, what + ': closed twice')

    def assert_stays(self, p, what):
        time.sleep(1.2)
        self.assertEqual(p.results(), [], '%s: the chooser closed (stdout=%r)' % (what, p.lines))
        self.assertTrue(self.chooser_open(), what + ': the chooser window is gone')
        self.assertIsNone(p.proc.poll(), what + ': the probe died')

    # ---- clicks that must dismiss
    def _outside(self, kind, target, button):
        p = self.open_chooser(kind)
        g = p.geoms()
        if target == 'owner':       # free strip of the owner (not covered by the chooser)
            x, y = g['owner'][0] + 12, g['owner'][1] + 200
        elif target == 'props':
            x, y = g['props'][0] + 12, g['props'][1] + 12
        elif target == 'second':
            x, y = g['second'][0] + 100, g['second'][1] + 100
        elif target == 'owner-titlebar':
            f = self.frame_of('Dono')
            x, y = f[0] + f[2] // 2 - 120, f[1] + 8
        elif target == 'props-titlebar':
            f = self.frame_of('Propriedades')
            x, y = f[0] + 20, f[1] + 8
        elif target == 'other-app':
            o = self.start('other')
            self.assertTrue(self.session.wait_window('Outro', 15) is not None)
            time.sleep(0.5)
            f = self.frame_of('Outro')
            x, y = f[0] + 100, f[1] + 100
            p = p
        else:
            raise AssertionError(target)
        self.click(x, y, button)
        self.assert_dismissed(p, '%s / %s / button %d' % (kind, target, button))

    def test_left_click_on_the_owner_dismisses(self):
        self._outside('owner', 'owner', 1)

    def test_right_click_on_the_owner_dismisses(self):
        self._outside('owner', 'owner', 3)

    def test_middle_click_on_the_owner_dismisses(self):
        self._outside('owner', 'owner', 2)

    def test_click_on_the_owner_title_bar_dismisses(self):
        self._outside('owner', 'owner-titlebar', 1)

    def test_click_on_another_window_of_the_same_application_dismisses(self):
        self._outside('owner', 'second', 1)

    def test_click_on_a_window_of_another_application_dismisses(self):
        self._outside('owner', 'other-app', 1)

    def desktop_window(self):
        """A window of type DESKTOP (what a desktop shell / the file manager's desktop is): clicking it moves the focus there."""
        s = self.session
        w = s.root_win.create_window(0, 0, 1280, 800, 0, s.d.screen().root_depth, X.InputOutput, X.CopyFromParent,
                                     background_pixel=s.d.screen().black_pixel, event_mask=X.ButtonPressMask | X.ExposureMask)
        w.change_property(s.d.intern_atom('_NET_WM_WINDOW_TYPE'), s.d.intern_atom('ATOM'), 32, [s.d.intern_atom('_NET_WM_WINDOW_TYPE_DESKTOP')])
        w.set_wm_name('DesktopStandIn')
        w.set_wm_hints(flags=Xutil.InputHint, input=1)
        w.map()
        s.d.sync()
        time.sleep(0.8)
        return w

    def test_click_on_the_desktop_window_dismisses(self):
        p = self.open_chooser('owner')
        d = self.desktop_window()
        try:
            self.click(1200, 760)
            self.assert_dismissed(p, 'click on a window of type DESKTOP')
        finally:
            d.destroy()
            self.session.d.sync()

    def test_click_on_bare_root_changes_nothing_with_this_window_manager(self):
        """Documents a limit, not a wish: metacity gives the focus to nobody when the root window is clicked and no desktop window exists,
        so the application receives no event at all (no focus change, no press) and the chooser stays; any real desktop (a window of type
        DESKTOP) takes the focus and closes it (test above)."""
        p = self.open_chooser('owner')
        self.click(1200, 760)
        self.assert_stays(p, 'click on the bare root')
        self.session.key('Escape')
        self.assert_dismissed(p, 'Esc')

    def test_from_properties_click_on_the_properties_window_dismisses(self):
        self._outside('props', 'props', 1)

    def test_from_properties_click_on_the_properties_title_bar_dismisses(self):
        self._outside('props', 'props-titlebar', 1)

    def test_from_properties_click_on_the_grandparent_dismisses(self):
        self._outside('props', 'owner', 1)

    def test_from_properties_right_click_on_the_properties_window_dismisses(self):
        self._outside('props', 'props', 3)

    def test_from_properties_click_on_the_desktop_window_dismisses(self):
        p = self.open_chooser('props')
        d = self.desktop_window()
        try:
            self.click(1200, 760)
            self.assert_dismissed(p, 'props / click on a window of type DESKTOP')
        finally:
            d.destroy()
            self.session.d.sync()

    # ---- clicks that must NOT dismiss
    def test_clicks_inside_do_not_dismiss(self):
        p = self.open_chooser('owner')
        g = p.geoms()
        c, m = g['chooser'], int(next(ln for ln in p.lines if ln.startswith('MARGIN')).split()[1])
        self.click(c[0] + c[2] // 2, c[1] + m + 40)          # on the heading
        self.assert_stays(p, 'click on the heading')
        lst = g['list']
        self.click(lst[0] + 100, lst[1] + 26)                # on the first row (selects it)
        self.assert_stays(p, 'click on a row')
        self.click(c[0] + c[2] // 2, c[1] + m + 40, 3)       # right click inside
        self.assert_stays(p, 'right click inside')
        self.click(c[0] + c[2] // 2, c[1] + m + 40, 2)       # middle click inside
        self.assert_stays(p, 'middle click inside')
        self.session.key('Escape')                           # Esc still closes it, choosing nothing
        self.assert_dismissed(p, 'Esc')

    def test_a_file_picker_opened_from_the_browse_link_keeps_the_chooser_open(self):
        p = self.open_chooser('owner')
        b = p.geoms().get('browse')
        self.assertIsNotNone(b, 'the browse link is missing')
        self.click(b[0] + 30, b[1] + b[3] // 2)
        end = time.time() + 15
        while time.time() < end and not self.titled('Escolher um aplicativo'):
            time.sleep(0.2)
        self.assertTrue(self.titled('Escolher um aplicativo'), 'the file picker did not open; windows=%r' % [w[0] for w in self.session.windows() if w[1]])
        time.sleep(1.5)
        self.assertEqual(p.results(), [], 'the chooser closed when its file picker took the focus')
        self.assertTrue(self.chooser_open(), 'the chooser window is gone')
        self.assertTrue(self.titled('Escolher um aplicativo'), 'the file picker was closed by the chooser')
        self.session.key('Escape')                           # closes the file picker only
        time.sleep(1.0)
        self.assertEqual(p.results(), [], 'Esc of the file picker closed the chooser too')
        self.assertTrue(self.chooser_open())
        self.session.key('Escape')                           # now the chooser
        self.assert_dismissed(p, 'Esc after the picker')


if __name__ == '__main__':
    program = unittest.main(verbosity=2, exit=False)
    res = program.result
    if res.wasSuccessful() and res.skipped and res.testsRun - len(res.skipped) <= 0:
        sys.exit(77)
    sys.exit(0 if res.wasSuccessful() else 1)
