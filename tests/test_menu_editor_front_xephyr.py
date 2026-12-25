#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Preferences > User Interface > "Customize...": the context-menu editor opens in FRONT of Preferences, which the application opens without modality.
The window manager decides that (WM_TRANSIENT_FOR and the window type), so an offscreen test proves nothing: the real program runs in a PRIVATE Xephyr +
metacity. Never touches :0 / :1 (the host display is only the parent of the Xephyr). Skips (77) without a host display, Xephyr, metacity or python-xlib.

env: EXPLORER_BINARY, LD_LIBRARY_PATH (the private libfm), EXPLORER_XEPHYR_HOST_DISPLAY (default $DISPLAY) + XAUTHORITY.
"""
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import test_fd_xephyr as base  # noqa: E402  (Session: Xephyr + metacity, X helpers)

CUSTOMIZE = (218, 410)   # the button on the page, from the corner of the window


@unittest.skipUnless(base.BINARY and os.path.exists(base.BINARY), 'EXPLORER_BINARY is not set')
class MenuEditorInFront(unittest.TestCase):
    def setUp(self):
        if not base.HOST_DISPLAY or not base.HAVE_XLIB or not base.tool('Xephyr') or not base.tool('metacity'):
            self.skipTest('needs a host display (to nest a private Xephyr), python-xlib, Xephyr and metacity')
        self.root = tempfile.mkdtemp(prefix='mef-', dir=os.environ.get('TMPDIR') or tempfile.gettempdir())
        self.addCleanup(shutil.rmtree, self.root, ignore_errors=True)
        for d in 'hcdksrt':
            os.makedirs(os.path.join(self.root, d), mode=0o700)
        self.session = base.Session(self.root)
        self.addCleanup(self.session.close)
        r = self.root
        env = {'PATH': os.environ.get('PATH', '/usr/bin:/bin'), 'DISPLAY': self.session.disp, 'HOME': r + '/h', 'XDG_CONFIG_HOME': r + '/c', 'XDG_DATA_HOME': r + '/d',
               'XDG_CACHE_HOME': r + '/k', 'XDG_STATE_HOME': r + '/s', 'XDG_RUNTIME_DIR': r + '/r', 'TMPDIR': r + '/t', 'QT_QPA_PLATFORM': 'xcb', 'QT_QPA_PLATFORMTHEME': '',
               'NO_AT_BRIDGE': '1', 'LC_ALL': 'C.UTF-8', 'LANG': 'C.UTF-8', 'EXPLORERQT_LANG': 'system', 'GIO_USE_VOLUME_MONITOR': 'unix',
               'DBUS_SESSION_BUS_ADDRESS': 'unix:path=' + r + '/no-session-bus', 'LD_LIBRARY_PATH': os.environ.get('LD_LIBRARY_PATH', '')}
        self.app = subprocess.Popen([base.BINARY, '--show-pref', 'ui'], env=env, stdout=open(r + '/log', 'w'), stderr=subprocess.STDOUT, start_new_session=True)
        self.addCleanup(self.stop)

    def stop(self):
        try:
            os.killpg(self.app.pid, signal.SIGKILL)
        except OSError:
            pass
        self.app.wait(5)

    def prop(self, window, name):
        value = window.get_full_property(self.session.d.intern_atom(name), base.X.AnyPropertyType)
        return value.value if value else []

    def stack(self):   # bottom to top: (kind, window)
        out = []
        for wid in self.prop(self.session.root_win, '_NET_CLIENT_LIST_STACKING'):
            window = self.session.d.create_resource_object('window', wid)
            title = bytes(self.prop(window, '_NET_WM_NAME')).decode()
            out.append(('editor' if title.startswith('Personalizar menu') else 'preferences' if title.startswith('Prefer') else title, window))
        return out

    def wait_for(self, *kinds):
        end = time.time() + 40
        while time.time() < end:
            found = dict(self.stack())
            if all(k in found for k in kinds):
                time.sleep(1)
                return dict(self.stack())
            time.sleep(0.2)
        self.fail('no window %r in %r; %s' % (kinds, [k for k, _ in self.stack()], open(self.root + '/log').read()[-800:]))

    def customize(self):
        preferences = self.wait_for('preferences')['preferences']
        at = preferences.translate_coords(self.session.root_win, 0, 0)
        self.session.move_pointer(CUSTOMIZE[0] - at.x, CUSTOMIZE[1] - at.y)
        for event in (base.X.ButtonPress, base.X.ButtonRelease):
            base.xtest.fake_input(self.session.d, event, 1)
            self.session.d.sync()
            time.sleep(0.05)
        editor = self.wait_for('preferences', 'editor')['editor']
        order = [k for k, _ in self.stack()]
        self.assertGreater(order.index('editor'), order.index('preferences'), 'the editor is behind Preferences: %r' % order)
        self.assertEqual(list(self.prop(self.session.root_win, '_NET_ACTIVE_WINDOW'))[:1], [editor.id], 'the editor does not have the focus')
        return editor

    def test_the_editor_is_in_front_the_first_time_and_when_asked_for_again(self):
        editor = self.customize()
        editor.configure(x=700, y=500)   # off the button
        self.session.d.sync()
        time.sleep(0.6)
        self.assertEqual(self.customize().id, editor.id)


if __name__ == '__main__':
    program = unittest.main(exit=False)
    sys.exit(1 if not program.result.wasSuccessful() else 77 if program.result.skipped and program.result.testsRun == len(program.result.skipped) else 0)
