#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""End to end: the dialog that the REAL backend opens for another application uses the profile of the user's explorer (its icon theme, light/dark).

The chain under test is the real one, nothing is faked but the icons: private dbus-daemon + real xdg-desktop-portal 1.20 + the real explorerqt-portal backend
activated BY THE BUS (clean environment) + the real `explorerqt --file-dialog` child + a Gio portal client. The profile `visual-preview` has
`[Appearance] IconTheme=windows`, the default profile does not; the opt-in record names the profile. The icons are SYNTHETIC (fd_synth_icons: a solid
colour per .ico, the test hooks of the dialog verify them against a matching manifest), so the pixels tell which theme the dialog drew: the dialog
process grabs itself (EXPLORERQT_FD_TEST_GRAB) and answers Cancel.
  with the record   -> the colour of every role (folder, Documents, Downloads, Pictures, Music, Videos, Desktop) is in the picture
  without / hostile -> Fluent: none of them
Run through run_portal_tests.py (private namespace); `PORTAL_SHOTS=<dir>` keeps the pictures.
"""
import json, os, shutil, subprocess, sys, time, unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from test_session import Base, ROOT, BUS_NAME
from portal_harness import REPO

BUILD = os.environ.get('PORTAL_BUILD_DIR') or os.path.join(REPO, '.state', 'build-fluent')
EXPLORERQT = os.environ.get('EXPLORERQT_BIN') or os.path.join(BUILD, 'pcmanfm', 'explorerqt')
SYNTH = os.environ.get('FD_SYNTH_BIN') or os.path.join(BUILD, 'tests', 'filedialog', 'fd_synth_icons')
OFFSCREEN = 'offscreen:configfile=' + os.path.join(BUILD, 'tests', 'textfit', 'offscreen-dpr1.json')
ROLES = ('folder', 'documents', 'downloads', 'pictures', 'music', 'videos', 'desktop')


def count_near(img, hexcolour, tol=8):
    import numpy as np
    c = np.array([int(hexcolour[i:i + 2], 16) for i in (1, 3, 5)], dtype=int)
    a = np.asarray(img.convert('RGB'), dtype=int)
    return int((np.abs(a - c).max(axis=2) <= tol).sum())


@unittest.skipUnless(ROOT, 'run through run_portal_tests.py (private namespace)')
@unittest.skipUnless(os.path.exists(EXPLORERQT) and os.path.exists(SYNTH), 'explorerqt / fd_synth_icons not built (test hooks build)')
class ProfileIconsTests(Base):
    def setup_case(self, default_settings, profile_settings, record_profile=None, raw_record=None, extra_env=None, drop_env=()):
        """Backend activated by the bus with the real dialog program; returns the sandbox."""
        from PIL import Image  # noqa: F401  (fail early when the python has no PIL)
        # the sandbox needs its own names before the service file is written, so build the env of the dialog first
        base = os.path.join(ROOT, 'synth%d' % Base.counter)
        os.makedirs(base, exist_ok=True)
        grab = os.path.join(base, 'grab.png')
        env = {
            'EXPLORERQT_PORTAL_DIALOG': EXPLORERQT, 'QT_QPA_PLATFORM': OFFSCREEN, 'QT_FONT_DPI': '96', 'QT_SCALE_FACTOR': '1', 'QT_QPA_PLATFORMTHEME': '',
            'LD_LIBRARY_PATH': os.environ.get('LD_LIBRARY_PATH', ''), 'EXPLORERQT_FD_TEST_ICONMANIFEST': os.path.join(base, 'manifest.json'),
            'EXPLORERQT_FD_TEST_GRAB': grab, 'EXPLORERQT_FD_TEST_GRAB_MS': '1800', 'QT_LOGGING_RULES': 'qt.qpa.*=false',
        }
        env.update(extra_env or {})
        for k in drop_env:
            env.pop(k, None)
        sb = self.new(backend=None, service_env={k: v for k, v in env.items() if v != ''})
        self.grab = grab
        self.base = base
        # synthetic Windows icon set in the sandbox's own data home (what `Baixar` leaves there), plus the places the nav pane lists
        r = subprocess.run([SYNTH, sb.env['XDG_DATA_HOME'], base], env=dict(os.environ), capture_output=True, text=True, timeout=120)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.colours = json.load(open(os.path.join(base, 'colours.json')))
        home = sb.env['HOME']
        for d in ('Desktop', 'Documents', 'Downloads', 'Music', 'Pictures', 'Videos'):
            os.makedirs(os.path.join(home, d), exist_ok=True)
        os.makedirs(os.path.join(home, 'Documents', 'Fotos'), exist_ok=True)
        os.makedirs(os.path.join(home, 'Documents', 'Projetos'), exist_ok=True)
        for n in ('Relatorio.txt', 'Notas.md'):
            open(os.path.join(home, 'Documents', n), 'w').write('x')
        self.docs = os.path.join(home, 'Documents')
        for name, body in (('default', default_settings), ('visual-preview', profile_settings)):
            if body is None:
                continue
            d = os.path.join(sb.env['XDG_CONFIG_HOME'], 'explorerqt', name)
            os.makedirs(d, exist_ok=True)
            open(os.path.join(d, 'settings.conf'), 'w').write(body)
        if record_profile is not None or raw_record is not None:
            self.write_record(sb, record_profile, raw_record)
        return sb

    def write_record(self, sb, profile=None, raw=None):
        d = os.path.join(sb.env['XDG_STATE_HOME'], 'explorerqt', 'portal-optin')
        os.makedirs(d, exist_ok=True)
        rec = {'version': 1, 'target': os.path.join(sb.env['XDG_CONFIG_HOME'], 'xdg-desktop-portal', 'portals.conf'), 'existedBefore': False,
               'createdDir': False, 'originalSha': '', 'writtenSha': '0' * 64, 'baseSource': '', 'baseSha': '', 'originalPerms': 0}
        if profile is not None:
            rec['profile'] = profile
        if raw is not None:
            rec['profile'] = raw
        json.dump(rec, open(os.path.join(d, 'state.json'), 'w'))

    def picture(self, tag, **kw):
        """One portal OpenFile call; the dialog child grabs itself and cancels. Returns the PIL image."""
        from PIL import Image
        if os.path.exists(self.grab):
            os.remove(self.grab)
        opts = self.opts(current_folder=self.docs.encode() + b'\0')
        c = self.sb.call(method='OpenFile', title='Abrir', options=opts, timeout=60).wait(60)
        self.assertEqual(c.response, 1, 'the dialog child cancels after the grab; backend log:\n' + self.sb.backend_stderr())
        deadline = time.time() + 5
        while not os.path.exists(self.grab) and time.time() < deadline:
            time.sleep(0.1)
        self.assertTrue(os.path.exists(self.grab), 'the dialog did not write its picture; backend log:\n' + self.sb.backend_stderr())
        img = Image.open(self.grab)
        img.load()
        keep = os.environ.get('PORTAL_SHOTS')
        if keep:
            os.makedirs(keep, exist_ok=True)
            shutil.copy(self.grab, os.path.join(keep, tag + '.png'))
        return img

    def hayden(self, img):
        return {r: count_near(img, self.colours[r]) for r in ROLES}

    def assertHayden(self, img, msg=''):
        n = self.hayden(img)
        self.assertTrue(all(v >= 30 for v in n.values()), 'Hayden pixels missing %s: %s' % (msg, n))

    def assertFluent(self, img, msg=''):
        n = self.hayden(img)
        self.assertTrue(all(v < 30 for v in n.values()), 'synthetic Hayden pixels in a dialog that must be Fluent %s: %s' % (msg, n))

    # "Prefer downloaded icons": the synthetic colours of the downloaded files are what tells on screen whose theme the dialog has
    WINDOWS = '[Appearance]\nIconTheme=windows\nPreferDownloadedIcons=true\nTheme=system\n\n[UI]\nLanguage=pt_BR\n'
    PLAIN = '[UI]\nLanguage=en\n'   # the default profile of this user has no IconTheme

    def test_with_the_profile_in_the_record_the_dialog_of_the_other_app_has_the_hayden_icons(self):
        self.setup_case(self.PLAIN, self.WINDOWS, record_profile='visual-preview')
        img = self.picture('record-light')
        self.assertHayden(img, '(record names visual-preview)')


    def test_without_a_record_the_dialog_reads_the_default_profile_and_is_fluent(self):
        self.setup_case(self.PLAIN, self.WINDOWS)
        self.assertFluent(self.picture('norecord-light'), '(no record: default profile)')

    def test_an_opt_in_made_before_the_profile_existed_is_fluent_until_the_profile_is_recorded_and_then_needs_no_restart(self):
        sb = self.setup_case(self.PLAIN, self.WINDOWS, record_profile=None)
        self.write_record(sb)                                   # the record the user has today: no profile
        self.assertFluent(self.picture('old-record'), '(old record)')
        pid = sb.name_pid(BUS_NAME)
        self.write_record(sb, 'visual-preview')                 # "Usar o perfil atual (visual-preview)"
        self.assertHayden(self.picture('migrated'), '(after the migration)')
        self.assertEqual(sb.name_pid(BUS_NAME), pid, 'same backend process: nothing was restarted')

    def test_an_unsafe_profile_in_the_record_is_ignored_and_the_dialog_is_fluent(self):
        sb = self.setup_case(self.PLAIN, self.WINDOWS)
        # `../visual-preview` would name <config>/explorerqt/../visual-preview: put a Windows profile there too, so only the backend's own check stops it
        d = os.path.join(sb.env['XDG_CONFIG_HOME'], 'visual-preview')
        os.makedirs(d, exist_ok=True)
        open(os.path.join(d, 'settings.conf'), 'w').write(self.WINDOWS)
        for bad in ('../visual-preview', 'visual preview', 'visual-preview\n', '--file-dialog'):
            self.write_record(sb, raw=bad)
            self.assertFluent(self.picture('hostile'), repr(bad))

    def test_dark_theme_of_the_profile_comes_along_with_the_icons(self):
        from PIL import ImageStat
        self.setup_case(self.PLAIN, '[Appearance]\nIconTheme=windows\nPreferDownloadedIcons=true\nTheme=dark\n', record_profile='visual-preview')
        img = self.picture('record-dark')
        self.assertHayden(img, '(dark)')
        self.assertLess(ImageStat.Stat(img.convert('L')).mean[0], 115, 'the dialog is not dark')

    def test_the_navigation_pane_is_the_one_of_the_recorded_profile(self):
        """What the user did to the pane of the app (unpinned places, moved / hidden / reordered libraries, pinned folders) in the dialog of another application."""
        sb = self.setup_case(self.PLAIN, self.PLAIN, record_profile='visual-preview')
        home, conf = sb.env['HOME'], sb.env['XDG_CONFIG_HOME']
        moved = os.path.join(home, 'Baixados')
        os.makedirs(moved)
        open(os.path.join(conf, 'explorerqt', 'visual-preview', 'settings.conf'), 'a').write('\n[Places]\nHiddenPlaces=%s\n' % os.path.join(home, 'Music'))
        json.dump({'version': 1, 'order': ['videos', 'downloads', 'pictures', 'documents', 'music', 'desktop'],
                   'libraries': {'downloads': {'path': moved}, 'pictures': {'visible': False}}},
                  open(os.path.join(conf, 'explorerqt', 'visual-preview', 'libraries.json'), 'w'))
        os.makedirs(os.path.join(conf, 'gtk-3.0'), exist_ok=True)
        open(os.path.join(conf, 'gtk-3.0', 'bookmarks'), 'w').write('file://%s Work\n' % os.path.join(self.docs, 'Projetos'))
        self.picture('nav-of-the-profile')
        rows = [os.path.basename(r['opens']) for r in json.load(open(self.grab + '.json'))['nav'] if r['opens'].startswith(home + '/')]
        self.assertEqual(rows, ['Videos', 'Baixados', 'Documents', 'Desktop', 'Projetos'])
        self.write_record(sb)          # the default profile, untouched: only the pinned folders are the desktop's own
        self.picture('nav-of-the-default')
        rows = [os.path.basename(r['opens']) for r in json.load(open(self.grab + '.json'))['nav'] if r['opens'].startswith(home + '/')]
        self.assertEqual(sorted(rows), ['Desktop', 'Documents', 'Downloads', 'Music', 'Pictures', 'Projetos', 'Videos'])


class RememberedWidthsTests(ProfileIconsTests):
    """The dialog the REAL backend opens for another application remembers, per asking application (the app_id of the call), the widths of the columns and
    of the navigation pane the user dragged, in the folder of the recorded profile: real backend (activated by the bus) + real CLI child, offscreen, with
    the test hook that drags the dividers (plan read from a file at each launch)."""

    def start(self):
        base = os.path.join(ROOT, 'plan%d' % Base.counter)
        os.makedirs(base, exist_ok=True)
        self.plan = os.path.join(base, 'plan.json')
        sb = self.setup_case(self.PLAIN, self.WINDOWS, record_profile='visual-preview',
                             extra_env={'EXPLORERQT_FD_TEST_DRAGS': '@' + self.plan}, drop_env=('EXPLORERQT_FD_TEST_GRAB', 'EXPLORERQT_FD_TEST_GRAB_MS'))
        self.pdir = os.path.join(sb.env['XDG_CONFIG_HOME'], 'explorerqt', 'visual-preview')
        os.chmod(self.pdir, 0o700)       # the folder the user's explorer made: private
        self.reports = 0
        return sb

    def ask(self, sb, app_id, drags=None):
        """One OpenFile straight on the backend (the app_id travels as the portal sends it); returns what the dialog reported."""
        GLib, Gio = sb.GLib, sb.Gio
        self.reports += 1
        report = os.path.join(os.path.dirname(self.plan), 'report%d.json' % self.reports)
        json.dump(dict(drags or {}, report=report, wait_ms=1500), open(self.plan, 'w'))
        r = sb.conn.call_sync(BUS_NAME, '/org/freedesktop/portal/desktop', 'org.freedesktop.impl.portal.FileChooser', 'OpenFile',
                              GLib.Variant('(osssa{sv})', ('/org/freedesktop/portal/desktop/request/x/w%d' % self.reports, app_id, '', 'Abrir',
                                                           {'current_folder': GLib.Variant('ay', self.docs.encode() + b'\0')})),
                              GLib.VariantType('(ua{sv})'), Gio.DBusCallFlags.NONE, 90000, None)
        self.assertEqual(r.unpack()[0], 1, 'the dialog child cancels itself; backend log:\n' + sb.backend_stderr())
        deadline = time.time() + 5
        while not os.path.exists(report) and time.time() < deadline:
            time.sleep(0.1)
        self.assertTrue(os.path.exists(report), 'no report from the dialog; backend log:\n' + sb.backend_stderr())
        return json.load(open(report))

    def test_the_widths_of_the_client_come_back_the_next_time_it_asks_and_only_for_it(self):
        sb = self.start()
        first = self.ask(sb, 'com.google.Chrome', {'cols': [-60, 35, 0, 0], 'nav': 45})
        self.assertEqual((first['opened']['w'], first['opened']['h']), (981, 690))
        self.assertEqual(first['opened']['user'], [0, 0, 0, 0])
        self.assertNotEqual(first['final']['cols'], first['opened']['cols'], 'the drag changed nothing')
        memory = os.path.join(self.pdir, 'file-dialog-windows.json')
        self.assertTrue(os.path.exists(memory), 'nothing was remembered in the profile folder; backend log:\n' + sb.backend_stderr())
        again = self.ask(sb, 'com.google.Chrome')
        self.assertEqual(again['opened']['cols'], first['final']['cols'])
        self.assertEqual(again['opened']['nav'], first['final']['nav'])
        self.assertEqual((again['opened']['w'], again['opened']['h']), (first['final']['w'], first['final']['h']))
        other = self.ask(sb, 'org.mozilla.firefox')
        self.assertEqual(other['opened']['cols'], first['opened']['cols'])         # another application: the defaults
        self.assertEqual(other['opened']['nav'], first['opened']['nav'])
        data = open(memory, 'rb').read()
        self.assertEqual(sorted(e['key'] for e in json.loads(data)), ['com.google.Chrome', 'org.mozilla.firefox'])
        for forbidden in (self.docs.encode(), b'Relatorio', b'Notas', b'Projetos', b'/'):
            self.assertNotIn(forbidden, data)
        self.assertEqual(os.stat(memory).st_mode & 0o777, 0o600)

    def test_a_hostile_app_id_shares_the_portal_key_and_writes_nothing_else(self):
        sb = self.start()
        self.ask(sb, '../../x', {'cols': [0, 40, 0, 0]})
        again = self.ask(sb, 'a b\nc')                                              # another hostile id: the same "portal" entry
        self.assertGreater(again['opened']['user'][1], 0)
        memory = os.path.join(self.pdir, 'file-dialog-windows.json')
        self.assertEqual([e['key'] for e in json.load(open(memory))], ['portal'])
        self.assertEqual(sorted(os.listdir(self.pdir)), ['file-dialog-windows.json', 'settings.conf'])


for _inherited in [n for n in dir(ProfileIconsTests) if n.startswith('test_')]:
    setattr(RememberedWidthsTests, _inherited, None)   # only the base's helpers (setup_case ...) are reused, not its tests


if __name__ == '__main__':
    unittest.main()
