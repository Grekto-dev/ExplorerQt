#!/usr/bin/env python3
"""The origin numbers shown by the About page (docs/ORIGIN.md, tools/origin_stats.py) are consistent and reproducible.

SPDX-License-Identifier: GPL-2.0-or-later
"""
import importlib.util
import json
from pathlib import Path
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('origin_stats', ROOT / 'tools/origin_stats.py')
stats = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stats)
SAVED = json.loads((ROOT / 'docs/origin-stats.json').read_text())


def have_commit(rev):
    try:
        return subprocess.run(['git', '-C', str(ROOT), 'cat-file', '-e', rev + '^{commit}'], capture_output=True).returncode == 0
    except OSError:
        return False


class OriginStats(unittest.TestCase):
    def test_json_header_and_document_say_the_same(self):
        self.assertEqual((ROOT / 'pcmanfm/explorerorigindata.h').read_text(), stats.header_text(SAVED))
        doc = (ROOT / 'docs/ORIGIN.md').read_text()
        self.assertIn(f'{stats.BEGIN}\n{stats.table_text(SAVED)}\n{stats.END}', doc)

    def test_numbers_are_internally_consistent(self):
        s = SAVED
        self.assertEqual(s['original_lines'] + s['new_lines'], s['head_lines'])
        self.assertAlmostEqual(s['pct_new_lines'] + s['pct_original_of_head'], 100.0, delta=0.11)
        self.assertLessEqual(s['original_lines'], s['base_lines'])   # a surviving line was a base line
        self.assertEqual(s['files_unchanged'] + s['files_modified'] + s['files_removed'], s['base_files'])
        self.assertEqual(s['base_files'] - s['files_removed'] + s['files_new'], s['head_files'])
        self.assertLessEqual(s['files_rewritten'], s['files_modified'])
        self.assertEqual(s['base_tag'], '2.4.1')
        self.assertEqual(len(s['base_commit']), 40)
        self.assertGreater(s['ctest_entries'], 100)

    def test_the_document_states_the_method_and_the_verdict(self):
        doc = (ROOT / 'docs/ORIGIN.md').read_text()
        for needle in ('git blame -w -M -C', 'tools/origin_stats.py', 'Hong Jen Yee', 'libfm-qt', 'LGPL-2.1', 'GPL-2.0-or-later', 'Veredito'):
            self.assertIn(needle, doc)

    def test_the_verdict_text_is_what_the_numbers_say(self):
        s = SAVED
        self.assertGreater(s['pct_new_lines'], 66.7)           # "mais de dois terços ... é nova"
        self.assertGreater(s['pct_base_surviving'], 90.0)      # "mais de 90 % das linhas do PCManFM-Qt ainda estão lá"
        self.assertLessEqual(s['files_removed'], 1)            # "só um arquivo do upstream foi removido"
        self.assertLess(s['files_rewritten'], s['base_files'] / 2)   # "só uma minoria ... menos da metade original"
        self.assertGreater(s['test_lines'], s['head_lines'])   # "o conjunto de testes é maior que o próprio aplicativo"

    def test_reproduced_from_the_git_history(self):
        if not have_commit(SAVED['measured_at']):
            self.skipTest('the commit the numbers were measured at is not in this clone')
        again = stats.measure(SAVED['measured_at'], SAVED['ctest_entries'])
        different = {k: (SAVED[k], again[k]) for k in again if SAVED.get(k) != again[k]}
        self.assertEqual(different, {})


if __name__ == '__main__':
    unittest.main()
