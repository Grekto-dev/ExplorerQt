#!/usr/bin/env python3
"""The numbers of the About page were measured on the UNITED tree of wave 27 (the four lots of wave 26 merged), not on one branch.

SPDX-License-Identifier: GPL-2.0-or-later
"""
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
SAVED = json.loads((ROOT / 'docs/origin-stats.json').read_text())
# the tips of the four branches merged by wave 27: name, widths, drag and drop, performance (tools and documents only)
TIPS = {'w26-name': 'f6468864', 'w26-widths': '37141747', 'w26-dnd': '63cc3741', 'w26-perf': 'b162a5c0'}
# files only the united tree has: the rename + migration, the widths store, the drag-and-drop engine, the About, the integration test itself
UNITED_FILES = ('pcmanfm/explorerlegacymigration.cpp', 'pcmanfm/explorerfolderviews.cpp', 'pcmanfm/explorerdragdrop.cpp',
                'pcmanfm/exploreraboutdialog.cpp', 'tests/w27int/tst_w27int.cpp')


def git(*args):
    return subprocess.run(['git', '-C', str(ROOT), *args], capture_output=True, text=True)


def have(rev):
    try:
        return git('cat-file', '-e', rev + '^{commit}').returncode == 0
    except OSError:
        return False


class UnitedOrigin(unittest.TestCase):
    def setUp(self):
        if not have(SAVED['measured_at']):
            self.skipTest('the commit the numbers were measured at is not in this clone')

    def test_measured_after_all_four_lots(self):
        for name, tip in TIPS.items():
            if not have(tip):
                self.skipTest(f'{name} ({tip}) is not in this clone')
            with self.subTest(name):
                r = git('merge-base', '--is-ancestor', tip, SAVED['measured_at'])
                self.assertEqual(r.returncode, 0, f'the numbers were measured at {SAVED["measured_at"]}, which does not contain {name}')

    def test_the_measured_tree_has_the_files_of_every_lot(self):
        listing = set(git('ls-tree', '-r', '--name-only', SAVED['measured_at']).stdout.split('\n'))
        for rel in UNITED_FILES:
            with self.subTest(rel):
                self.assertIn(rel, listing)

    def test_the_numbers_are_those_of_a_tree_with_the_new_code(self):
        self.assertGreater(SAVED['head_files'], 150)      # 150 source files before the wave
        self.assertGreater(SAVED['ctest_entries'], 227)   # 227 CTest entries before the wave
        self.assertGreater(SAVED['test_files'], 119)


if __name__ == '__main__':
    unittest.main()
