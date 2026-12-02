#!/usr/bin/env python3
"""`explorerqt --file-dialog ... --remember-key K` as a REAL process, twice in a row (W31-persist): the widths of the columns and the width of the
navigation pane that were dragged in the first launch come back in the second one under the same key, and only under it; the memory is one 0600 file of
the profile folder (no folder / file names in it); hostile or unwritable memory never breaks the dialog.

The window runs offscreen; the test build's hook EXPLORERQT_FD_TEST_DRAGS sends real press / move / release events to the column dividers and to the pane's
divider, writes what the dialog opened with / ended with to a report and closes it like a Cancel (which remembers).

SPDX-License-Identifier: GPL-2.0-or-later
"""
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import tempfile
import unittest

BINARY = Path(os.environ.get('EXPLORER_BINARY', Path(__file__).resolve().parents[1] / 'build/pcmanfm/explorerqt'))
OFFSCREEN = os.environ.get('FD_REMEMBER_PLATFORM', 'offscreen')
MEMORY = 'file-dialog-windows.json'


class Sandbox:
    """A private HOME / XDG tree with ONE existing profile folder (as the user's explorer made it)."""

    def __init__(self, profile='visual-preview', create_profile=True):
        self.root = Path(tempfile.mkdtemp(prefix='fd-remember-'))
        for n in ('home', 'cfg', 'data', 'cache', 'run', 'tmp', 'work'):
            (self.root / n).mkdir(mode=0o700)
        self.profile = profile
        self.pdir = self.root / 'cfg' / 'explorerqt' / profile
        if create_profile:
            self.pdir.mkdir(parents=True, mode=0o700)
            (self.pdir / 'settings.conf').write_text('[UI]\nLanguage=pt_BR\n')
        (self.root / 'work' / 'pasta-secreta').mkdir()
        (self.root / 'work' / 'arquivo-secreto.txt').write_text('x')
        self.n = 0

    def cleanup(self):
        shutil.rmtree(self.root, ignore_errors=True)

    def memory(self):
        return self.pdir / MEMORY

    def env(self, drags=None, report=None):
        e = {k: v for k, v in os.environ.items() if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'DBUS_SESSION_BUS_ADDRESS', 'EXPLORERQT_LANG')}
        e.update(HOME=str(self.root / 'home'), XDG_CONFIG_HOME=str(self.root / 'cfg'), XDG_DATA_HOME=str(self.root / 'data'),
                 XDG_CACHE_HOME=str(self.root / 'cache'), XDG_RUNTIME_DIR=str(self.root / 'run'), TMPDIR=str(self.root / 'tmp'),
                 QT_QPA_PLATFORM=OFFSCREEN, QT_QPA_PLATFORMTHEME='', LC_ALL='C.UTF-8', LANG='C.UTF-8', QT_SCALE_FACTOR='1',
                 EXPLORERQT_FD_TEST_QMDIR=str(BINARY.parent))
        if drags is not None:
            self.n += 1
            self.report_path = self.root / 'tmp' / ('report%d.json' % self.n) if report is None else report
            e['EXPLORERQT_FD_TEST_DRAGS'] = json.dumps(dict(drags, report=str(self.report_path), wait_ms=1500))
        return e

    def argv(self, key, mode='open', profile=True, extra=()):
        a = [str(BINARY)]
        if profile:
            a += ['--profile', self.profile]
        a += ['--file-dialog', mode, '--dir', str(self.root / 'work'), '--name', 'arquivo-secreto.txt']
        if key is not None:
            a += ['--remember-key', key]
        return a + list(extra)

    def launch(self, key, drags=None, mode='open', profile=True, extra=(), timeout=60):
        r = subprocess.run(self.argv(key, mode, profile, extra), env=self.env(drags), text=True, capture_output=True, timeout=timeout, check=False)
        report = None
        if drags is not None and self.report_path.exists():
            report = json.loads(self.report_path.read_text())
        return r, report


@unittest.skipUnless(BINARY.exists(), 'no explorerqt binary')
class RememberedWidths(unittest.TestCase):
    def setUp(self):
        self.sb = Sandbox()
        self.addCleanup(self.sb.cleanup)

    def opened(self, key, drags=None, **kw):
        r, report = self.sb.launch(key, drags if drags is not None else {}, **kw)
        self.assertIsNotNone(report, 'the dialog wrote no report:\n' + r.stderr[-800:])
        self.assertEqual(r.returncode, 1, r.stderr[-800:])   # closed like a Cancel
        return report

    def test_two_launches_with_the_same_key_give_the_same_widths(self):
        first = self.opened('com.google.Chrome', {'cols': [-60, 35, 0, 0], 'nav': 45})
        self.assertEqual((first['opened']['w'], first['opened']['h']), (981, 690), 'the first opening is the 981x690 default')
        self.assertEqual(first['opened']['user'], [0, 0, 0, 0])
        d_before, d_after = first['opened']['cols'], first['final']['cols']
        self.assertAlmostEqual(d_after[1], d_before[1] + 35, delta=2)
        self.assertAlmostEqual(d_after[0], d_before[0] - 60, delta=2)
        self.assertAlmostEqual(first['final']['nav'], first['opened']['nav'] + 45, delta=2)
        self.assertTrue(self.sb.memory().exists())
        second = self.opened('com.google.Chrome')
        self.assertEqual(second['opened']['cols'], d_after)                     # all four widths, as the user left them
        self.assertEqual(second['opened']['nav'], first['final']['nav'])
        self.assertEqual((second['opened']['w'], second['opened']['h']), (first['final']['w'], first['final']['h']))
        self.assertEqual(second['opened']['user'][2:], [0, 0])
        # a different key and no key: the defaults
        other = self.opened('org.mozilla.firefox')
        self.assertEqual(other['opened']['cols'], d_before)
        self.assertEqual(other['opened']['nav'], first['opened']['nav'])
        self.assertIn(b'org.mozilla.firefox', self.sb.memory().read_bytes())   # a launch under another key stores its own entry too
        before = self.sb.memory().read_bytes()
        nokey = self.opened(None)
        self.assertEqual(nokey['opened']['cols'], d_before)
        self.assertEqual(self.sb.memory().read_bytes(), before)               # no key: nothing read from / written to the memory

    def test_without_the_option_nothing_is_ever_written(self):
        self.opened(None, {'cols': [0, 40, 0, 0], 'nav': 30})
        self.assertFalse(self.sb.memory().exists())
        self.assertEqual(sorted(p.name for p in self.sb.pdir.iterdir()), ['settings.conf'])

    def test_save_and_folder_share_the_same_memory(self):
        a = self.opened('com.example.App', {'cols': [0, 0, 25, 0], 'nav': -20}, mode='save')
        b = self.opened('com.example.App', mode='folder')
        self.assertEqual(b['opened']['nav'], a['final']['nav'])        # the pane is the same in every mode
        c = self.opened('com.example.App', mode='save')
        self.assertEqual(c['opened']['cols'], a['final']['cols'])

    def test_the_file_is_private_and_holds_no_folder_or_file_name(self):
        self.opened('com.example.Priv', {'cols': [-30, 0, 0, 20], 'nav': 25})
        f = self.sb.memory()
        self.assertEqual(stat.S_IMODE(f.stat().st_mode), 0o600)
        data = f.read_bytes()
        for forbidden in (b'pasta-secreta', b'arquivo-secreto', b'/', str(self.sb.root).encode(), b'work', b'home'):
            self.assertNotIn(forbidden, data)
        doc = json.loads(data)
        self.assertEqual(len(doc), 1)
        self.assertEqual(sorted(doc[0]), ['cols', 'h', 'key', 'nav', 'w', 'x', 'y'])
        self.assertEqual(sorted(p.name for p in self.sb.pdir.iterdir()), [MEMORY, 'settings.conf'])   # no temporary file left

    def test_hostile_memory_is_ignored_and_rewritten_with_only_valid_entries(self):
        evil = [{'key': '../x', 'x': 1, 'y': 1, 'w': 800, 'h': 600},
                {'key': 'com.example.Evil', 'x': 1, 'y': 1, 'w': -4, 'h': 600},
                {'key': 'com.example.Cols', 'x': 1, 'y': 1, 'w': 1000, 'h': 700, 'nav': 'wide', 'cols': [1] * 1000},
                {'key': 'com.example.Cols2', 'x': 1, 'y': 1, 'w': 1000, 'h': 700, 'nav': -4, 'cols': [-5, 10 ** 12, 'x', None]},
                7, None, 'text']
        for payload in (json.dumps(evil).encode(), b'\x00\x01 not json', b'[' * 5000, b'{"a":1}'):
            self.sb.memory().write_bytes(payload)
            os.chmod(self.sb.memory(), 0o600)
            rep = self.opened('com.example.Evil')
            self.assertEqual(rep['opened']['user'], [0, 0, 0, 0], payload[:30])
            self.assertEqual((rep['opened']['w'], rep['opened']['h']), (981, 690))
            doc = json.loads(self.sb.memory().read_bytes())          # ours replaced it by a valid file
            self.assertEqual([e['key'] for e in doc if e['key'] == 'com.example.Evil'], ['com.example.Evil'])
            for e in doc:
                self.assertTrue(0 < e['w'] < 100000 and 0 < e['h'] < 100000, e)
                for c in e.get('cols', []):
                    self.assertTrue(c == 0 or 40 <= c <= 4000, e)
        # a file that holds 1000 `cols` in an entry that is otherwise fine keeps the window, drops the field
        self.sb.memory().write_bytes(json.dumps([evil[2]]).encode())
        rep = self.opened('com.example.Cols')
        self.assertEqual((rep['opened']['w'], rep['opened']['h']), (1000, 700))
        self.assertEqual(rep['opened']['user'], [0, 0, 0, 0])

    def test_an_unwritable_memory_does_not_break_the_dialog(self):
        self.opened('com.example.RO', {'cols': [0, 30, 0, 0]})
        data = self.sb.memory().read_bytes()
        os.chmod(self.sb.memory(), 0o400)
        rep = self.opened('com.example.RO', {'cols': [0, 20, 0, 0]})       # still opens with what it can read
        self.assertIsNotNone(rep['opened']['cols'])
        self.assertEqual(self.sb.memory().read_bytes(), data)               # and wrote nothing
        os.chmod(self.sb.memory(), 0o600)
        os.chmod(self.sb.pdir, 0o500)                                       # the folder cannot be written either
        try:
            if os.access(self.sb.pdir, os.W_OK):
                self.skipTest('permissions are not enforced for this user')
            self.opened('com.example.RO')
        finally:
            os.chmod(self.sb.pdir, 0o700)
        self.assertEqual(self.sb.memory().read_bytes(), data)

    def test_a_profile_folder_that_does_not_exist_is_not_created(self):
        sb = Sandbox(profile='never-created', create_profile=False)
        self.addCleanup(sb.cleanup)
        r, rep = sb.launch('com.example.App', {'cols': [0, 30, 0, 0], 'nav': 20})
        self.assertEqual(r.returncode, 1, r.stderr[-500:])
        self.assertIsNotNone(rep)
        self.assertFalse((sb.root / 'cfg' / 'explorerqt').exists())

    def test_a_link_at_the_memory_name_is_not_followed(self):
        victim = self.sb.root / 'work' / 'precious.txt'
        victim.write_text('keep me')
        os.symlink(victim, self.sb.memory())
        self.opened('com.example.Link', {'cols': [0, 30, 0, 0]})
        self.assertEqual(victim.read_text(), 'keep me')
        self.assertTrue(self.sb.memory().is_symlink())

    def test_an_unsafe_profile_folder_is_left_alone(self):
        os.chmod(self.sb.pdir, 0o777)
        self.opened('com.example.Open', {'cols': [0, 30, 0, 0]})
        self.assertFalse(self.sb.memory().exists())
        os.chmod(self.sb.pdir, 0o700)

    def test_two_dialogs_of_different_apps_at_the_same_time_keep_both_keys(self):
        procs = []
        for key, drags in (('com.example.A', {'cols': [0, 30, 0, 0]}), ('com.example.B', {'cols': [0, 0, 40, 0], 'nav': 25})):
            sb = self.sb
            sb.n += 1
            rp = sb.root / 'tmp' / ('par-%s.json' % key)
            env = sb.env(drags, report=rp)
            procs.append((key, rp, subprocess.Popen(sb.argv(key), env=env, text=True, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)))
        for key, rp, p in procs:
            _, err = p.communicate(timeout=90)
            self.assertEqual(p.returncode, 1, err[-500:])
            self.assertTrue(rp.exists())
        keys = sorted(e['key'] for e in json.loads(self.sb.memory().read_bytes()))
        self.assertEqual(keys, ['com.example.A', 'com.example.B'])
        a = self.opened('com.example.A')
        b = self.opened('com.example.B')
        self.assertGreater(a['opened']['user'][1], 0)
        self.assertGreater(b['opened']['user'][2], 0)

    def test_a_bad_key_is_a_usage_error_before_any_window(self):
        for bad in ('../x', 'a b', '-x', 'k' * 81, '', '.dot', 'a\nb'):
            r, _ = self.sb.launch(bad, {})
            self.assertEqual(r.returncode, 2, (bad, r.stderr))
            self.assertIn('--remember-key', r.stderr)
        self.assertFalse(self.sb.memory().exists())


if __name__ == '__main__':
    unittest.main()
