#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Dragging a file OUT of the application and letting go at once (docs/fidelity/drag-drop.md, "Dropping onto other programs").

The real `explorerqt` in a PRIVATE Xephyr + metacity (never :0 / :1; the host display only hosts Xephyr), XTEST gestures, and another program that
takes XDND drops (xdnd_target.py), made slow the way a web browser is. What is asserted is what that program receives.

Skips (77) without a host display, Xephyr, metacity, dbus-daemon or python-xlib.
env: EXPLORER_BINARY (the built explorerqt), LD_LIBRARY_PATH (the private libfm), HOST_DISPLAY / XAUTHORITY of the host.
"""
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from test_fd_xephyr import BINARY, HAVE_XLIB, HOST_DISPLAY, SKIP, Session, tool  # noqa: E402

if HAVE_XLIB:
    from Xlib import X, XK
    from Xlib.ext import xtest
    from Xlib.protocol import event as xevent

APP = (0, 0, 808, 600)          # where the application window is put
TARGET = (840, 100, 400, 400)   # ... and the other program
OUTSIDE = (824, 300)            # between the two
FILE = 'arquivo.txt'


class DragReleaseInXephyr(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not HOST_DISPLAY or not HAVE_XLIB or not all(tool(t) for t in ('Xephyr', 'metacity', 'dbus-daemon')):
            raise unittest.SkipTest('needs a host display (to nest a private Xephyr), python-xlib, Xephyr, metacity and dbus-daemon')
        if not BINARY or not os.path.exists(BINARY):
            raise AssertionError('EXPLORER_BINARY is not the built application: %r' % BINARY)
        cls.root = tempfile.mkdtemp(prefix='dndx-', dir=os.environ.get('TMPDIR') or tempfile.gettempdir())
        for d in ('h', 'c', 'd', 'k', 's', 'r', 't'):
            os.makedirs(os.path.join(cls.root, d), mode=0o700)
        cls.procs = []
        cls.session = Session(cls.root)
        cls.d = cls.session.d
        bus = subprocess.Popen(['dbus-daemon', '--session', '--nofork', '--print-address=1'], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True,
                               env=cls.env(), start_new_session=True)
        cls.procs.append(bus)
        cls.bus = bus.stdout.readline().strip()

    @classmethod
    def tearDownClass(cls):
        for p in reversed(getattr(cls, 'procs', [])):
            cls.kill(p)
            p.stdout.close()
        if getattr(cls, 'session', None):
            cls.session.close()
        shutil.rmtree(getattr(cls, 'root', ''), ignore_errors=True)

    @staticmethod
    def kill(p):
        for sig in (signal.SIGTERM, signal.SIGKILL):
            try:
                os.killpg(p.pid, sig)   # our own process group (and what it started), never by name
            except ProcessLookupError:
                break
            try:
                p.wait(3)
            except subprocess.TimeoutExpired:
                continue
            time.sleep(0.1)

    @classmethod
    def env(cls, **extra):
        r = cls.root
        e = {'PATH': '/usr/bin:/bin', 'DISPLAY': cls.session.disp, 'HOME': r + '/h', 'XDG_CONFIG_HOME': r + '/c', 'XDG_DATA_HOME': r + '/d',
             'XDG_CACHE_HOME': r + '/k', 'XDG_STATE_HOME': r + '/s', 'XDG_RUNTIME_DIR': r + '/r', 'TMPDIR': r + '/t', 'NO_AT_BRIDGE': '1',
             'GIO_USE_VFS': 'local', 'GIO_USE_VOLUME_MONITOR': 'unix', 'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8'}
        if hasattr(cls, 'bus'):
            e['DBUS_SESSION_BUS_ADDRESS'] = cls.bus
        e.update(extra)
        return e

    def spawn(self, argv, env, log):
        with open(os.path.join(self.case, log), 'w') as out:
            return subprocess.Popen(argv, env=env, stdout=subprocess.DEVNULL, stderr=out, start_new_session=True)

    # ------------------------------------------------------------------------------------------------------------- fixtures
    def setUp(self):
        self.case = tempfile.mkdtemp(prefix='case-', dir=self.root)
        self.fx = os.path.join(self.case, 'fx')
        os.makedirs(os.path.join(self.fx, 'pasta'))
        with open(os.path.join(self.fx, FILE), 'w') as f:
            f.write('drag me\n')
        self.log = None
        self.target = None
        env = self.env(QT_QPA_PLATFORM='xcb', QT_LOGGING_RULES='qt.qpa.*=false', EXPLORERQT_LANG='pt_BR', EXPLORER_ICON_SET='fluent',
                       LD_LIBRARY_PATH=os.environ.get('LD_LIBRARY_PATH', ''))
        for k in ('QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH'):
            if k in os.environ:
                env[k] = os.environ[k]
        self.app = self.spawn([BINARY, '--profile', 'dndtest', self.fx], env, 'app.log')
        self.addCleanup(self.kill, self.app)
        self.addCleanup(self.release_everything)
        win = self.window('fx')
        win.configure(x=APP[0], y=APP[1], width=APP[2], height=APP[3])
        self.d.sync()
        time.sleep(1.2)
        self.click((500, 450))             # empty space of the list: the window has the focus
        self.rows = self.find_rows()

    def release_everything(self):
        for name in ('Shift_L', 'Control_L'):
            self.key(name, down=False)
        self.button(False)

    def window(self, title, timeout=30):
        end = time.time() + timeout
        while time.time() < end:
            for name, viewable, w, _, win in self.session.windows():
                if name == title and viewable and w > 200:
                    return win
            time.sleep(0.2)
        self.fail('no window %r' % title)

    def find_rows(self):
        """Centres of the two rows of the list (the folder sorts first), read from the screen: select all, find the selection plates."""
        self.key('Control_L', down=True)
        self.key('a')
        self.key('Control_L', down=False)
        for _ in range(60):
            time.sleep(0.15)
            column = self.session.root_win.get_image(420, 186, 1, 200, X.ZPixmap, 0xffffffff).data   # BGRX, right of the names
            tinted = [y for y in range(200) if column[y * 4] > 225 and column[y * 4] - column[y * 4 + 2] > 25]
            if tinted and tinted[-1] - tinted[0] > 34:
                top, bottom = 186 + tinted[0], 186 + tinted[-1]
                self.click((500, 450))
                return {'pasta': (260, top + (bottom - top) // 4), 'file': (260, bottom - (bottom - top) // 4)}
        self.fail('the two selected rows of the list were not found on the screen')

    def start_target(self, *options):
        self.log = os.path.join(self.case, 'target.jsonl')
        self.target = self.spawn(['/usr/bin/python3', os.path.join(HERE, 'xdnd_target.py'), '--geometry', *map(str, TARGET), '--log', self.log,
                                  *options], self.env(), 'target.log')
        self.addCleanup(self.kill, self.target)
        win = self.window('xdnd-target')
        time.sleep(0.4)
        at = self.session.root_win.translate_coords(win, 0, 0)   # the client's origin on the screen (the window manager adds its title bar)
        self.origin = (at.x, at.y)

    # ------------------------------------------------------------------------------------------------------------- input
    def move(self, x, y):
        xtest.fake_input(self.d, X.MotionNotify, x=int(x), y=int(y))
        self.d.sync()

    def button(self, down):
        xtest.fake_input(self.d, X.ButtonPress if down else X.ButtonRelease, 1)
        self.d.sync()

    def click(self, at):
        self.move(*at)
        time.sleep(0.1)
        self.button(True)
        self.button(False)
        time.sleep(0.5)   # (past the double-click interval)

    def key(self, name, down=None):
        code = self.d.keysym_to_keycode(XK.string_to_keysym(name))
        if down in (None, True):
            xtest.fake_input(self.d, X.KeyPress, code)
        if down in (None, False):
            xtest.fake_input(self.d, X.KeyRelease, code)
        self.d.sync()

    def start_drag(self, what='file'):
        x, y = self.rows[what]
        self.move(x, y)
        time.sleep(0.15)
        self.button(True)
        time.sleep(0.08)
        for dx in (6, 14, 24):
            self.move(x + dx, y)
            time.sleep(0.03)
        time.sleep(0.3)
        self.move(*OUTSIDE)
        time.sleep(0.3)

    def travel(self, to, start=OUTSIDE, step=12):
        """One motion every 8 ms (a 125 Hz mouse)."""
        n = max(1, int(max(abs(to[0] - start[0]), abs(to[1] - start[1])) / step))
        for i in range(1, n + 1):
            self.move(start[0] + (to[0] - start[0]) * i / n, start[1] + (to[1] - start[1]) * i / n)
            time.sleep(0.008)

    # ------------------------------------------------------------------------------------------------------------- what the target saw
    def events(self):
        with open(self.log) as f:
            return [json.loads(line) for line in f if line.endswith('\n')]

    def wait_for(self, kinds, timeout=6.0):
        end = time.time() + timeout
        while time.time() < end:
            found = [e for e in self.events() if e['ev'] in kinds]
            if found:
                return found[0]
            time.sleep(0.02)
        self.fail('the target never saw %s; it saw %s' % (kinds, [e['ev'] for e in self.events()]))

    def assert_dropped(self, what):
        got = self.events()
        end = time.time() + 6
        while time.time() < end and not any(e['ev'] in ('data', 'leave') for e in got):
            time.sleep(0.05)
            got = self.events()
        uris = [u for e in got if e['ev'] == 'data' for u in e['uris']]
        self.assertTrue(uris and uris[0].endswith('/fx/' + FILE),
                        '%s: the drop did not reach the other program; it saw %s' % (what, [(e['ev'], e.get('will_accept', e.get('accept'))) for e in got]))

    def assert_cancelled(self, released, limit):
        left = self.wait_for(('leave', 'drop'), timeout=limit + 3)
        self.assertEqual(left['ev'], 'leave', 'a place that refuses got a drop')
        self.assertLess(left['t'] - released, limit, 'the drag was not cancelled in time')

    def assert_still_works(self):
        """The next drag behaves (nothing is left held or grabbed)."""
        self.assertIsNone(self.app.poll(), 'the application died')
        self.click((500, 450))
        self.kill(self.target)
        os.unlink(self.log)
        self.start_target()
        self.start_drag()
        self.travel((900, 300))
        time.sleep(0.3)
        self.button(False)
        self.assert_dropped('the drag after that one')

    # ------------------------------------------------------------------------------------------------------------- cases
    def test_a_release_before_the_first_answer_still_drops(self):
        self.start_target('--delay', '150')
        self.start_drag()
        self.travel((880, 300))
        self.button(False)
        self.assert_dropped('flick onto a target that answers after 150 ms')

    def test_a_browser_like_no_followed_by_yes_with_a_still_pointer(self):
        self.start_target('--accept-after', '60')
        self.start_drag()
        self.move(960, 300)        # one motion, then nothing: only the source can ask again
        time.sleep(0.8)
        self.button(False)
        self.assert_dropped('still pointer over a target whose first answer was no')

    def test_a_release_right_after_the_first_no_still_drops(self):
        self.start_target('--accept-after', '150')
        self.start_drag()
        self.travel((880, 300))
        self.button(False)
        self.assert_dropped('flick onto a target that accepts 150 ms after the pointer entered')

    def test_the_drop_lands_where_the_button_was_released(self):
        self.start_target('--delay', '80', '--zone', '150', '150', '100', '100')   # accepts only there (window coordinates)
        self.start_drag()
        self.travel((self.origin[0] + 200, self.origin[1] + 200))
        self.button(False)
        self.assert_dropped('flick into a drop zone')
        last = [e for e in self.events() if e['ev'] == 'position'][-1]
        self.assertTrue(abs(last['x'] - 200) <= 2 and abs(last['y'] - 200) <= 2, 'last position told to the target: %s' % last)

    def test_the_target_is_told_where_the_pointer_came_to_rest(self):
        self.start_target('--delay', '200')
        self.start_drag()
        self.move(self.origin[0] + 100, self.origin[1] + 100)
        time.sleep(0.05)   # before the answer: the source may not speak yet
        self.move(self.origin[0] + 250, self.origin[1] + 220)
        time.sleep(1.0)
        last = [e for e in self.events() if e['ev'] == 'position'][-1]
        self.assertTrue(abs(last['x'] - 250) <= 2 and abs(last['y'] - 220) <= 2, 'the target still believes the pointer is elsewhere: %s' % last)
        self.button(False)
        self.assert_dropped('release after resting')

    def test_the_drag_card_never_takes_the_drag(self):
        self.start_target()
        self.start_drag()
        self.travel((1040, 400))
        time.sleep(0.2)
        for y in (370, 340, 310, 280):   # upwards: into where the card still is
            self.move(1040, y)
            time.sleep(0.12)
        seen = [e['ev'] for e in self.events()]
        self.assertEqual((seen.count('enter'), seen.count('leave')), (1, 0), 'the drag left the target while the pointer was on it')
        self.button(False)
        self.assert_dropped('release after moving upwards')

    def test_a_window_that_takes_no_drops_lying_on_top(self):
        self.start_target('--delay', '150', '--overlay')
        time.sleep(1.0)
        self.start_drag()
        self.travel((880, 300))
        self.button(False)
        self.assert_dropped('flick onto a target with another window over it')

    def test_a_slow_browser_like_no_then_yes(self):
        self.start_target('--delay', '400', '--accept-after', '300')   # the "no" itself arrives near the refusal deadline
        self.start_drag()
        self.move(880, 300)
        self.button(False)
        self.assert_dropped('a slow program whose first answer is no')

    def test_a_place_that_refuses_is_cancelled_in_bounded_time(self):
        self.start_target('--mode', 'refuse')
        self.start_drag()
        self.travel((880, 300))
        self.button(False)
        released = time.monotonic()
        self.assert_cancelled(released, 1.5)
        self.assert_still_works()

    def test_a_long_rest_on_a_place_that_refuses_cancels_at_once(self):
        self.start_target('--mode', 'refuse')
        self.start_drag()
        self.travel((960, 300))
        time.sleep(1.6)
        asked = sum(e['ev'] == 'position' for e in self.events())
        time.sleep(0.7)
        self.assertEqual(sum(e['ev'] == 'position' for e in self.events()), asked, 'the position is still being repeated with a still pointer')
        self.assertLess(asked, 40)
        self.button(False)
        released = time.monotonic()
        self.assert_cancelled(released, 0.3)

    def test_a_program_that_never_answers_is_given_up(self):
        self.start_target('--mode', 'mute')
        self.start_drag()
        self.travel((880, 300))
        self.button(False)
        released = time.monotonic()
        self.assert_cancelled(released, 3.0)
        self.assert_still_works()

    def test_escape_cancels_during_the_drag(self):
        self.start_target()
        self.start_drag()
        self.travel((900, 300))
        time.sleep(0.2)
        self.key('Escape')
        self.wait_for(('leave',))
        self.button(False)
        time.sleep(0.5)
        self.assertNotIn('drop', [e['ev'] for e in self.events()])
        self.assert_still_works()

    def test_escape_cancels_a_held_release(self):
        self.start_target('--mode', 'mute')
        self.start_drag()
        self.travel((880, 300))
        self.button(False)
        time.sleep(0.2)
        self.key('Escape')
        released = time.monotonic()
        self.assert_cancelled(released, 0.5)
        self.assert_still_works()

    def test_shift_and_control_reach_the_target(self):
        for modifier, action in (('Shift_L', 'XdndActionMove'), ('Control_L', 'XdndActionCopy')):
            with self.subTest(modifier):
                if self.target:
                    self.kill(self.target)
                    os.unlink(self.log)
                    self.click((500, 450))
                self.start_target('--delay', '100')
                self.start_drag()
                self.key(modifier, down=True)
                self.travel((880, 300))
                self.button(False)
                self.assert_dropped('flick with %s held' % modifier)
                self.key(modifier, down=False)
                self.assertEqual([e for e in self.events() if e['ev'] == 'position'][-1]['action'], action)

    def close_window(self):
        """What the window manager's close button sends."""
        win = self.window('fx')
        win.send_event(xevent.ClientMessage(window=win, client_type=self.d.intern_atom('WM_PROTOCOLS'),
                                            data=(32, [self.d.intern_atom('WM_DELETE_WINDOW'), X.CurrentTime, 0, 0, 0])))
        self.d.flush()

    def assert_exits_cleanly(self):
        try:
            code = self.app.wait(5)
        except subprocess.TimeoutExpired:
            self.fail('the window was closed and the process is still running')
        self.assertEqual(code, 0, 'the application did not end cleanly')

    def actions(self):
        return [e['action'] for e in self.events() if e['ev'] == 'position']

    def test_closing_the_window_while_a_release_waits_ends_the_process(self):
        self.start_target('--mode', 'mute')
        self.start_drag()
        self.travel((880, 300))
        self.button(False)
        time.sleep(0.25)
        self.close_window()
        self.assert_exits_cleanly()

    def test_closing_the_window_during_the_drag_does_not_crash(self):
        self.start_target()
        self.start_drag()
        self.travel((880, 300))
        time.sleep(0.3)
        self.close_window()
        time.sleep(1.0)
        self.button(False)
        self.assert_exits_cleanly()
        self.assertNotIn('drop', [e['ev'] for e in self.events()])

    def test_a_status_that_names_no_window_is_the_current_targets(self):
        self.start_target('--delay', '100', '--zero-target')
        self.start_drag()
        self.travel((880, 300))
        self.button(False)
        released = time.monotonic()
        self.assertLess(self.wait_for(('drop',))['t'] - released, 1.0, 'the "yes" was not believed until the deadline')
        self.assert_dropped('a status without a window')

    def test_a_refusal_for_the_whole_rectangle_is_cancelled_in_bounded_time(self):
        self.start_target('--mode', 'refuse', '--same-answer', '--delay', '50')
        self.start_drag()
        self.travel((880, 300))
        self.button(False)
        released = time.monotonic()
        self.assert_cancelled(released, 1.2)
        self.assert_still_works()

    def test_modifiers_pressed_or_let_go_after_the_release_change_nothing(self):
        for held, action in ((False, 'XdndActionCopy'), (True, 'XdndActionMove')):
            with self.subTest(shift_at_release=held):
                if self.target:
                    self.kill(self.target)
                    os.unlink(self.log)
                    self.click((500, 450))
                self.start_target('--accept-after', '300')
                self.start_drag()
                if held:
                    self.key('Shift_L', down=True)
                self.travel((880, 300))
                self.button(False)
                time.sleep(0.08)
                before = len(self.actions())
                self.key('Shift_L', down=not held)
                time.sleep(1.0)
                self.key('Shift_L', down=False)
                self.assert_dropped('a drop that waited while Shift changed')
                self.assertEqual(set(self.actions()[before - 1:]), {action}, 'the action changed after the button was released')

    def test_shift_let_go_just_before_the_release_is_not_a_move(self):
        self.start_target('--delay', '300')
        self.start_drag()
        self.travel((880, 300))
        time.sleep(1.2)    # everything said so far is answered
        self.key('Shift_L', down=True)
        time.sleep(0.05)   # the target has not answered the "move" yet
        self.key('Shift_L', down=False)
        time.sleep(0.02)
        self.button(False)
        self.assert_dropped('Shift let go before the button')
        self.assertEqual(self.actions()[-1], 'XdndActionCopy', 'dropped as a move although Shift was up')

    def test_a_quick_drop_inside_the_application_is_unchanged(self):
        self.start_drag()
        x, y = self.rows['pasta']
        self.travel((x, y))
        self.button(False)
        moved = os.path.join(self.fx, 'pasta', FILE)
        end = time.time() + 6
        while time.time() < end and not os.path.exists(moved):
            time.sleep(0.05)
        self.assertTrue(os.path.exists(moved), 'the file was not moved into the folder')


if __name__ == '__main__':
    program = unittest.main(exit=False, verbosity=2)
    result = program.result
    if not result.wasSuccessful():
        sys.exit(1)
    if result.skipped and result.testsRun <= len(result.skipped):   # (the whole class skipped: nothing ran)
        sys.exit(SKIP)
    sys.exit(0)
