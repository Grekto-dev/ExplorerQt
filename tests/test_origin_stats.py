#!/usr/bin/env python3
"""The origin numbers shown by the About page (docs/ORIGIN.md, tools/origin_stats.py) are consistent and reproducible.

SPDX-License-Identifier: GPL-2.0-or-later
"""
import importlib.util
import json
from pathlib import Path
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('origin_stats', ROOT / 'tools/origin_stats.py')
stats = importlib.util.module_from_spec(spec)
spec.loader.exec_module(stats)
SAVED = json.loads((ROOT / 'docs/origin-stats.json').read_text())


def en(x):
    """A percentage as the English document writes it: 69.1."""
    return str(x)


def num(n):
    """A count as the English document writes it: 12,127."""
    return f'{n:,}'


def section(doc, title):
    """The text of the `## title...` section of docs/ORIGIN.md, up to the next `## `."""
    m = re.search(r'(?ms)^## ' + re.escape(title) + r'[^\n]*\n(.*?)(?=^## |\Z)', doc)
    assert m, title
    return m.group(1)


def derived(s):
    """Percentages the prose may quote besides the stored ones: they are computed from the stored numbers only."""
    kept = sum(x[2] for x in s['base_file_survival'] if x[3] == 'present')
    lost_kept = s['base_lines'] - s['base_lines_in_removed_files'] - kept
    per_file = {round(100.0 * x[2] / x[1], 1) for x in s['base_file_survival']}
    return {'lost': round(100 - s['pct_base_surviving'], 1), 'lost_in_kept_files': round(100.0 * lost_kept / s['base_lines'], 1), 'lost_kept_lines': lost_kept,
            'per_file': per_file}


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
        self.assertIn(f'{stats.FBEGIN}\n{stats.files_table_text(SAVED)}\n{stats.FEND}', doc)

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
        # the per-file table adds up to the totals
        rows = s['base_file_survival']
        self.assertEqual(len(rows), s['base_files'])
        self.assertEqual(sum(r[1] for r in rows), s['base_lines'])
        self.assertEqual(sum(1 for r in rows if r[3] == 'removed'), s['files_removed'])
        self.assertEqual(sum(r[1] for r in rows if r[3] == 'removed'), s['base_lines_in_removed_files'])
        self.assertTrue(all(r[2] <= r[1] for r in rows))
        self.assertLessEqual(sum(r[2] for r in rows), s['original_lines'])
        self.assertEqual(s['pct_base_surviving'], round(100.0 * s['original_lines'] / s['base_lines'], 1))
        self.assertEqual(s['pct_base_in_removed_files'], round(100.0 * s['base_lines_in_removed_files'] / s['base_lines'], 1))

    def test_the_document_states_the_method_and_the_verdict(self):
        doc = (ROOT / 'docs/ORIGIN.md').read_text()
        for needle in ('git blame -w -M -C', 'tools/origin_stats.py', 'Hong Jen Yee', 'libfm-qt', 'LGPL-2.1', 'GPL-2.0-or-later', 'Verdict',
                       'Why the number fell', 'How to update', 'Attribution has not changed'):
            self.assertIn(needle, doc)
        self.assertIn(f"commit `{SAVED['measured_at'][:10]}`", doc)   # the prose names the commit the numbers were measured at

    def test_the_verdict_text_is_what_the_numbers_say(self):
        s = SAVED
        doc = (ROOT / 'docs/ORIGIN.md').read_text()
        verdict = section(doc, 'Verdict')
        d = derived(s)
        # the percentages and counts of the verdict are those of the JSON, one by one (a number typed by hand and wrong fails here)
        m = re.search(r'\*\*([\d.]+) % of the current code\*\* \(([\d,]+) of ([\d,]+) lines', verdict)
        self.assertTrue(m, 'the verdict must state the share of new code')
        self.assertEqual(m.groups(), (en(s['pct_new_lines']), num(s['new_lines']), num(s['head_lines'])))
        m = re.search(r"only ([\d.]+) % of today's lines still come from PCManFM-Qt", verdict)
        self.assertTrue(m)
        self.assertEqual(m.group(1), en(s['pct_original_of_head']))
        m = re.search(r'\(([\d,]+) lines, which upstream did not have\)', verdict)
        self.assertTrue(m)
        self.assertEqual(m.group(1), num(s['test_lines']))
        m = re.search(r'\*\*([\d.]+) % of the ([\d,]+) lines\*\* of PCManFM-Qt ([\d.]+) are still in the code; ([\d.]+) % are gone, most of it \(([\d.]+) %\) with (\d+) files '
                      r'removed whole and the rest \(([\d.]+) %\)', verdict)
        self.assertTrue(m, 'the verdict must state how much of the original code is still present')
        self.assertEqual(m.groups(), (en(s['pct_base_surviving']), num(s['base_lines']), s['base_tag'], en(d['lost']), en(s['pct_base_in_removed_files']),
                                      str(s['files_removed']), en(d['lost_in_kept_files'])))
        # the adjectives follow the numbers: "most of today's code is new", "about two thirds of the original code is still there"
        self.assertGreater(s['pct_new_lines'], 50.0)
        self.assertTrue(60.0 <= s['pct_base_surviving'] <= 75.0, 'the verdict says about two thirds of the original code is still there')
        self.assertGreater(s['test_lines'], s['head_lines'])   # \"the test suite is larger than the application itself\"
        self.assertLess(s['files_rewritten'], s['base_files'] / 2)

    def test_every_percentage_of_the_prose_is_a_measured_one(self):
        s = SAVED
        doc = (ROOT / 'docs/ORIGIN.md').read_text()
        d = derived(s)
        measured = {en(s[k]) for k in ('pct_new_lines', 'pct_original_of_head', 'pct_base_surviving', 'pct_base_in_removed_files', 'pct_new_nonblank', 'pct_new_built')}
        measured |= {en(d['lost']), en(d['lost_in_kept_files'])}
        # outside the two generated blocks only measured percentages (and the loss of application.cpp, derived from the per-file rows) may appear;
        # the section that explains the drop also names the two figures of the earlier measurement and the per-file ones it quotes
        prose = re.sub(r'(?s)<!-- origin-(stats|files):begin -->.*?<!-- origin-\1:end -->', '', doc)
        why = section(prose, 'Why the number fell')
        rest = re.sub(r'(?m)^## Why the number fell.*$', '', prose.replace(why, ''))   # the heading names the old figure too
        app = [r for r in s['base_file_survival'] if r[0] == 'pcmanfm/application.cpp'][0]
        why_ok = measured | {'94.6', '75.5', en(round(100 - 100.0 * app[2] / app[1], 1))} | {en(x) for x in d['per_file']}
        for label, body, ok in (('outside the drop section', rest, measured), ('drop section', why, why_ok)):
            for token in re.findall(r'(?<![\d.])(\d+\.\d) %', body):
                self.assertIn(token, ok, f'{label}: {token} % is not a measured number')
        # figures the old measurement fixed in the text must be gone, unless quoted as the earlier measurement
        for stale in ('vast majority', 'more than 90', 'only one upstream file was removed', 'only a minority of the files'):
            self.assertNotIn(stale, doc)
        for hit in re.finditer('barely rewritten', doc):
            self.assertEqual(doc[hit.start() - 1], '“')   # only as a quoted claim that the text rejects
        # the numbers of the drop section
        m = re.search(r'\*\*([\d.]+) % \(([\d,]+) lines\) were in (\d+) upstream files', why)
        self.assertTrue(m)
        self.assertEqual(m.groups(), (en(s['pct_base_in_removed_files']), num(s['base_lines_in_removed_files']), str(s['files_removed'])))
        m = re.search(r'\*\*([\d.]+) % \(([\d,]+) lines\) were removed or rewritten inside files that remain', why)
        self.assertTrue(m)
        self.assertEqual(m.groups(), (en(d['lost_in_kept_files']), num(d['lost_kept_lines'])))
        m = re.search(r"Today's numbers are \*\*([\d.]+) % and ([\d.]+) %\*\*", why)
        self.assertTrue(m)
        self.assertEqual(m.groups(), (en(s['pct_new_lines']), en(s['pct_base_surviving'])))
        self.assertIn(f"This measurement used {s['ctest_entries']}.", section(doc, 'How to update'))

    def test_measured_at_is_an_ancestor_of_the_commit_that_records_it(self):
        if not have_commit(SAVED['measured_at']):
            self.skipTest('the commit the numbers were measured at is not in this clone')
        # the commit that stores the result comes after the measured one (the measurement reads the tree it measures), so it is an ancestor of HEAD
        r = subprocess.run(['git', '-C', str(ROOT), 'merge-base', '--is-ancestor', SAVED['measured_at'], 'HEAD'], capture_output=True)
        self.assertEqual(r.returncode, 0, 'measured_at must be an ancestor of HEAD')

    def test_reproduced_from_the_git_history(self):
        if not have_commit(SAVED['measured_at']):
            self.skipTest('the commit the numbers were measured at is not in this clone')
        again = stats.measure(SAVED['measured_at'], SAVED['ctest_entries'])
        different = {k: (SAVED[k], again[k]) for k in again if SAVED.get(k) != again[k]}
        self.assertEqual(different, {})


if __name__ == '__main__':
    unittest.main()
