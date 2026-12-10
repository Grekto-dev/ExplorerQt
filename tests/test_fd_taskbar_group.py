#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""The dialog another program gets (`explorerqt --file-dialog ... --parent-xid N`, which the portal backend runs with the `x11:<hex>` parent of
the request) must show on the taskbar as a window of THAT program: grouped under its button, like the Windows common dialog that lives in the
caller's process. Checked on the real window in a PRIVATE Xephyr (never :0 / :1; the host display only hosts Xephyr) with a fake parent made
here (python-Xlib) that looks like Firefox: WM_CLASS firefox/Firefox, its own _NET_WM_PID and _NET_WM_ICON.

What Cinnamon 6.6 (libcinnamon + Muffin 6.6) does with the properties (docs/fidelity/file-dialog-taskbar.md has the sources):
  * a window is listed only if it is not skip-taskbar; Muffin forces skip-taskbar on a DIALOG / MODAL_DIALOG that has a valid
    WM_TRANSIENT_FOR, and reads the type from the FIRST recognised atom of _NET_WM_WINDOW_TYPE;
  * `CinnamonWindowTracker.get_window_app()` (what the window lists call) answers the app of the WM_TRANSIENT_FOR window when there is one;
    the tracker's own window -> app table (app.get_windows(), Alt+Tab) comes from _GTK_APPLICATION_ID, then WM_CLASS.
`cinnamon_view()` below replays those rules on the measured properties, so each test states what the taskbar would show.

Skips (77) without a host display, Xephyr, metacity or python-xlib.
env: EXPLORER_BINARY (the built explorerqt), LD_LIBRARY_PATH (the private libfm), HOST_DISPLAY / XAUTHORITY of the host.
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
from test_fd_xephyr import BINARY, HAVE_XLIB, HOST_DISPLAY, SKIP, Session, tool  # noqa: E402

if HAVE_XLIB:
    from Xlib import X, Xatom

ICON_PIXEL = 0xFFD03020          # opaque ARGB: what the fake parent shows on its taskbar button
ICON_EDGE = 16

# Muffin 6.6.3 src/x11/window-props.c reload_net_wm_window_type: the types it recognises, first match wins
KNOWN_TYPES = ('DESKTOP', 'DOCK', 'TOOLBAR', 'MENU', 'UTILITY', 'SPLASH', 'DIALOG', 'NORMAL', 'DROPDOWN_MENU', 'POPUP_MENU', 'TOOLTIP',
               'NOTIFICATION', 'COMBO', 'DND')


class FakeParent:
    """A mapped top-level window of 'another program' (this test process) with the properties Firefox has on X11."""

    def __init__(self, d, wm_class=('firefox', 'Firefox'), gtk_app_id=None, title='Firefox (parent)'):
        self.d = d
        root = d.screen().root
        self.win = root.create_window(40, 40, 500, 300, 0, X.CopyFromParent, X.InputOutput, X.CopyFromParent,
                                      background_pixel=d.screen().white_pixel, event_mask=X.StructureNotifyMask)
        if wm_class:
            self.win.set_wm_class(*wm_class)
        self.win.set_wm_name(title)
        self.win.change_property(d.intern_atom('_NET_WM_PID'), Xatom.CARDINAL, 32, [os.getpid()])
        self.win.change_property(d.intern_atom('_NET_WM_ICON'), Xatom.CARDINAL, 32, [ICON_EDGE, ICON_EDGE] + [ICON_PIXEL] * (ICON_EDGE * ICON_EDGE))
        if gtk_app_id:
            self.win.change_property(d.intern_atom('_GTK_APPLICATION_ID'), d.intern_atom('UTF8_STRING'), 8, gtk_app_id.encode())
        self.win.map()
        d.sync()
        time.sleep(0.5)

    @property
    def xid(self):
        return self.win.id

    def destroy(self):
        try:
            self.win.destroy()
            self.d.sync()
        except Exception:
            pass


def props_of(d, w):
    """The properties a window manager / taskbar reads, decoded."""
    def atom_names(name):
        p = w.get_full_property(d.intern_atom(name), Xatom.ATOM)
        return [d.get_atom_name(a) for a in p.value] if p else []

    def card(name):
        p = w.get_full_property(d.intern_atom(name), Xatom.CARDINAL)
        return list(p.value) if p else None

    def text(name):
        p = w.get_full_property(d.intern_atom(name), X.AnyPropertyType)
        return bytes(p.value).decode('utf-8', 'replace') if p else None

    transient = w.get_full_property(Xatom.WM_TRANSIENT_FOR, Xatom.WINDOW)
    leader = w.get_full_property(d.intern_atom('WM_CLIENT_LEADER'), Xatom.WINDOW)
    hints = w.get_wm_hints()
    pid = card('_NET_WM_PID')
    return {
        'wm_class': w.get_wm_class(),
        'transient_for': transient.value[0] if transient else None,
        'types': [n.replace('_NET_WM_WINDOW_TYPE_', '') for n in atom_names('_NET_WM_WINDOW_TYPE')],
        'state': [n.replace('_NET_WM_STATE_', '') for n in atom_names('_NET_WM_STATE')],
        'pid': pid[0] if pid else None,
        'icon': card('_NET_WM_ICON'),
        'gtk_app_id': text('_GTK_APPLICATION_ID'),
        'client_leader': leader.value[0] if leader else None,
        'group_leader': hints.window_group.id if hints and (hints.flags & 64) and hasattr(hints.window_group, 'id') else None,
    }


def cinnamon_view(p, managed):
    """What Cinnamon 6.6 would list for these properties. `managed`: the XIDs the window manager manages (a WM_TRANSIENT_FOR that is not one of
    them is ignored by Muffin, like Qt's default transient-for-the-client-leader)."""
    transient = p['transient_for'] if p['transient_for'] in managed else None
    wm_type = next((t for t in p['types'] if t in KNOWN_TYPES), None)
    if wm_type is None:
        wm_type = 'DIALOG' if transient else 'NORMAL'
    if wm_type == 'DIALOG' and 'MODAL' in p['state']:
        wm_type = 'MODAL_DIALOG'
    if wm_type in ('DIALOG', 'MODAL_DIALOG'):
        skip = transient is not None           # meta_window_recalc_skip_features: application hints ignored
    elif wm_type == 'NORMAL':
        skip = 'SKIP_TASKBAR' in p['state']
    else:
        skip = True
    return {'type': wm_type, 'skip_taskbar': skip, 'listed': not skip, 'app_from': 'transient-parent' if transient else 'own-wm-class',
            'transient': transient}


@unittest.skipUnless(BINARY and os.path.exists(BINARY), 'EXPLORER_BINARY is not set')
class DialogOnTheCallersTaskbarButton(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not HOST_DISPLAY or not HAVE_XLIB or not tool('Xephyr') or not tool('metacity'):
            raise unittest.SkipTest('needs a host display (to nest a private Xephyr), python-xlib, Xephyr and metacity')
        scratch = os.environ.get('TMPDIR') or tempfile.gettempdir()
        cls.root = tempfile.mkdtemp(prefix='fdtb-', dir=scratch)
        for d in ('h', 'c', 'd', 'k', 's', 'r', 't'):
            os.makedirs(os.path.join(cls.root, d), mode=0o700)
        cls.dir = os.path.join(cls.root, 'fixture')
        os.makedirs(cls.dir)
        with open(os.path.join(cls.dir, 'a.txt'), 'w') as f:
            f.write('a')
        cls.session = Session(cls.root)
        cls.d = cls.session.d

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
        for k in ('DBUS_SESSION_BUS_ADDRESS', 'QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH'):
            if k in os.environ:
                env[k] = os.environ[k]
        return subprocess.Popen([BINARY, '--file-dialog', *args], env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True,
                                start_new_session=True)

    def dialog_window(self, proc, title):
        found = self.session.wait_window(title)
        if found is None:
            os.killpg(proc.pid, signal.SIGKILL)
            _, err = proc.communicate()
            self.fail(f'no window "{title}" in the private display; stderr={err!r}')
        time.sleep(0.6)   # mapped and settled: the properties are those the window manager saw at map time (and kept)
        return found[0]

    def managed(self):
        """XIDs of the mapped client windows the window manager manages (children of its frames + plain top-levels); Qt's hidden client
        leader, an unmapped window, is not one of them."""
        out = set()

        def walk(w, depth):
            try:
                if (w.get_wm_name() is not None or w.get_wm_class() is not None) and w.get_attributes().map_state == X.IsViewable:
                    out.add(w.id)
                if depth < 3:
                    for c in w.query_tree().children:
                        walk(c, depth + 1)
            except Exception:
                pass
        walk(self.session.root_win, 0)
        return out

    def close(self, proc):
        self.session.key('Escape')
        try:
            proc.communicate(timeout=15)
        except subprocess.TimeoutExpired:
            os.killpg(proc.pid, signal.SIGKILL)
            proc.communicate()
            self.fail('the dialog did not close on Escape')
        self.assertEqual(proc.returncode, 1)

    def open_with(self, title, *extra):
        proc = self.start('open', '--dir', self.dir, '--title', title, *extra)
        win = self.dialog_window(proc, title)
        p = props_of(self.d, win)
        if os.environ.get('FDTB_DUMP'):
            print(f'\n[{title}] {dict((k, v if k != "icon" else (v[:2] + [hex(v[2])] if v else None)) for k, v in p.items())}', file=sys.stderr)
        return proc, win, p

    def test_with_a_firefox_parent_the_dialog_is_a_listed_window_of_firefox(self):
        parent = FakeParent(self.d)
        try:
            proc, win, p = self.open_with('Abrir F', '--parent-xid', str(parent.xid))
            try:
                view = cinnamon_view(p, self.managed())
                # the taskbar identity of the caller
                self.assertEqual(p['wm_class'], ('firefox', 'Firefox'), 'WM_CLASS must be the caller\'s, so the tracker files the window under it')
                self.assertEqual(p['transient_for'], parent.xid, 'WM_TRANSIENT_FOR = the caller\'s window (stays over it; get_window_app follows it)')
                self.assertEqual(p['types'][0], 'NORMAL', f'a DIALOG with a transient parent is skip-taskbar in Muffin: {p["types"]}')
                self.assertNotIn('SKIP_TASKBAR', p['state'])
                self.assertTrue(view['listed'], view)
                self.assertEqual(view['app_from'], 'transient-parent', view)
                # never a lie about the process: the PID is the dialog's own (a close/kill of the window must not reach the caller)
                self.assertEqual(p['pid'], proc.pid)
                self.assertNotEqual(p['pid'], os.getpid())
                # the caller's picture on the button and on the title (Windows: the common dialog shows the application's icon)
                self.assertIsNotNone(p['icon'])
                self.assertEqual(p['icon'][:2], [ICON_EDGE, ICON_EDGE], 'the parent\'s 16 px icon, as given')
                self.assertEqual(p['icon'][2] & 0xFFFFFFFF, ICON_PIXEL)
                self.assertIsNone(p['gtk_app_id'], 'the parent has no _GTK_APPLICATION_ID: none is invented')
            finally:
                self.close(proc)
        finally:
            parent.destroy()

    def test_a_gtk_application_id_of_the_parent_is_carried_too(self):
        parent = FakeParent(self.d, wm_class=('gnome-text-editor', 'Gnome-text-editor'), gtk_app_id='org.gnome.TextEditor', title='Editor (parent)')
        try:
            proc, win, p = self.open_with('Salvar G', '--parent-xid', str(parent.xid))
            try:
                self.assertEqual(p['gtk_app_id'], 'org.gnome.TextEditor', 'Cinnamon checks _GTK_APPLICATION_ID before WM_CLASS')
                self.assertEqual(p['wm_class'], ('gnome-text-editor', 'Gnome-text-editor'))
                self.assertEqual(p['transient_for'], parent.xid)
            finally:
                self.close(proc)
        finally:
            parent.destroy()

    def test_without_a_parent_the_dialog_keeps_its_own_identity(self):
        proc, win, p = self.open_with('Abrir S')
        try:
            view = cinnamon_view(p, self.managed())
            self.assertNotEqual(p['wm_class'][1].lower(), 'firefox')
            self.assertIn('explorerqt', p['wm_class'][0].lower())
            self.assertEqual(p['types'][0], 'DIALOG', 'no caller: the old dialog type')
            self.assertEqual(view['app_from'], 'own-wm-class')
            self.assertTrue(view['listed'], 'no caller: it stays on the taskbar as the ExplorerQt window it was')
            self.assertEqual(p['pid'], proc.pid)
        finally:
            self.close(proc)

    def test_a_parent_xid_that_is_not_a_window_changes_nothing(self):
        # an id no client owns (the server's resource ids are far below this one): no transient, no borrowed identity, no crash
        proc, win, p = self.open_with('Abrir X', '--parent-xid', str(0x7ff0fff1))
        try:
            self.assertIn('explorerqt', p['wm_class'][0].lower())
            self.assertNotEqual(p['transient_for'], 0x7ff0fff1)
            self.assertEqual(p['types'][0], 'DIALOG')
        finally:
            self.close(proc)

    def test_a_parent_without_wm_class_still_groups_through_the_transient_parent(self):
        parent = FakeParent(self.d, wm_class=None, title='Sem classe (parent)')
        try:
            proc, win, p = self.open_with('Abrir N', '--parent-xid', str(parent.xid))
            try:
                view = cinnamon_view(p, self.managed())
                self.assertEqual(p['transient_for'], parent.xid)
                self.assertEqual(p['types'][0], 'NORMAL')
                self.assertTrue(view['listed'])
                self.assertEqual(view['app_from'], 'transient-parent')
                self.assertIn('explorerqt', p['wm_class'][0].lower(), 'nothing to copy: the own WM_CLASS stays')
            finally:
                self.close(proc)
        finally:
            parent.destroy()


if __name__ == '__main__':
    program = unittest.main(verbosity=2, exit=False)
    res = program.result
    if res.wasSuccessful() and res.skipped and res.testsRun - len(res.skipped) <= 0:
        sys.exit(SKIP)
    sys.exit(0 if res.wasSuccessful() else 1)
