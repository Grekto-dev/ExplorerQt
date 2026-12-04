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


def pt(x):
    return str(x).replace('.', ',')


def num(n):
    return f'{n:,}'.replace(',', '.')


def section(doc, title):
    """The text of the `## title...` section of docs/ORIGIN.md, up to the next `## `."""
    m = re.search(r'(?ms)^## ' + re.escape(title) + r'[^\n]*\n(.*?)(?=^## |\Z)', doc)
    assert m, title
    return m.group(1)


def derived(s):
    """Percentages the prose may quote besides the stored ones: they are computed from the stored numbers only."""
    kept = sum(x[2] for x in s['base_file_survival'] if x[3] == 'presente')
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
        self.assertEqual(sum(1 for r in rows if r[3] == 'removido'), s['files_removed'])
        self.assertEqual(sum(r[1] for r in rows if r[3] == 'removido'), s['base_lines_in_removed_files'])
        self.assertTrue(all(r[2] <= r[1] for r in rows))
        self.assertLessEqual(sum(r[2] for r in rows), s['original_lines'])
        self.assertEqual(s['pct_base_surviving'], round(100.0 * s['original_lines'] / s['base_lines'], 1))
        self.assertEqual(s['pct_base_in_removed_files'], round(100.0 * s['base_lines_in_removed_files'] / s['base_lines'], 1))

    def test_the_document_states_the_method_and_the_verdict(self):
        doc = (ROOT / 'docs/ORIGIN.md').read_text()
        for needle in ('git blame -w -M -C', 'tools/origin_stats.py', 'Hong Jen Yee', 'libfm-qt', 'LGPL-2.1', 'GPL-2.0-or-later', 'Veredito',
                       'Por que o número caiu', 'Como atualizar', 'A atribuição não mudou'):
            self.assertIn(needle, doc)
        self.assertIn(f"commit `{SAVED['measured_at'][:10]}`", doc)   # the prose names the commit the numbers were measured at

    def test_the_verdict_text_is_what_the_numbers_say(self):
        s = SAVED
        doc = (ROOT / 'docs/ORIGIN.md').read_text()
        verdict = section(doc, 'Veredito')
        d = derived(s)
        # the percentages and counts of the verdict are those of the JSON, one by one (a number typed by hand and wrong fails here)
        m = re.search(r'\*\*([\d,]+) % do código atual\*\* \(([\d.]+) de ([\d.]+) linhas', verdict)
        self.assertTrue(m, 'the verdict must state the share of new code')
        self.assertEqual(m.groups(), (pt(s['pct_new_lines']), num(s['new_lines']), num(s['head_lines'])))
        m = re.search(r'só ([\d,]+) % das linhas de hoje ainda vêm do PCManFM-Qt', verdict)
        self.assertTrue(m)
        self.assertEqual(m.group(1), pt(s['pct_original_of_head']))
        m = re.search(r'\(([\d.]+) linhas, que o upstream não tinha\)', verdict)
        self.assertTrue(m)
        self.assertEqual(m.group(1), num(s['test_lines']))
        m = re.search(r'\*\*([\d,]+) % das ([\d.]+) linhas\*\* do PCManFM-Qt ([\d.]+) ainda estão no código; ([\d,]+) % saíram, a maior parte \(([\d,]+) %\) com (\d+) arquivos '
                      r'removidos por inteiro e o resto \(([\d,]+) %\)', verdict)
        self.assertTrue(m, 'the verdict must state how much of the original code is still present')
        self.assertEqual(m.groups(), (pt(s['pct_base_surviving']), num(s['base_lines']), s['base_tag'], pt(d['lost']), pt(s['pct_base_in_removed_files']),
                                      str(s['files_removed']), pt(d['lost_in_kept_files'])))
        # the adjectives follow the numbers: "a maior parte ... é nova", "cerca de dois terços do código original continuam"
        self.assertGreater(s['pct_new_lines'], 50.0)
        self.assertTrue(60.0 <= s['pct_base_surviving'] <= 75.0, 'the verdict says about two thirds of the original code is still there')
        self.assertGreater(s['test_lines'], s['head_lines'])   # "o conjunto de testes é maior que o próprio aplicativo"
        self.assertLess(s['files_rewritten'], s['base_files'] / 2)

    def test_every_percentage_of_the_prose_is_a_measured_one(self):
        s = SAVED
        doc = (ROOT / 'docs/ORIGIN.md').read_text()
        d = derived(s)
        measured = {pt(s[k]) for k in ('pct_new_lines', 'pct_original_of_head', 'pct_base_surviving', 'pct_base_in_removed_files', 'pct_new_nonblank', 'pct_new_built')}
        measured |= {pt(d['lost']), pt(d['lost_in_kept_files'])}
        # outside the two generated blocks only measured percentages (and the loss of application.cpp, derived from the per-file rows) may appear;
        # the section that explains the drop also names the two figures of the earlier measurement and the per-file ones it quotes
        prose = re.sub(r'(?s)<!-- origin-(stats|files):begin -->.*?<!-- origin-\1:end -->', '', doc)
        why = section(prose, 'Por que o número caiu')
        rest = re.sub(r'(?m)^## Por que o número caiu.*$', '', prose.replace(why, ''))   # the heading names the old figure too
        app = [r for r in s['base_file_survival'] if r[0] == 'pcmanfm/application.cpp'][0]
        why_ok = measured | {'94,6', '75,5', pt(round(100 - 100.0 * app[2] / app[1], 1))} | {pt(x) for x in d['per_file']}
        for label, body, ok in (('outside the drop section', rest, measured), ('drop section', why, why_ok)):
            for token in re.findall(r'(?<![\d,])(\d+,\d) %', body):
                self.assertIn(token, ok, f'{label}: {token} % is not a measured number')
        # figures the old measurement fixed in the text must be gone, unless quoted as the earlier measurement
        for stale in ('imensa maioria', 'mais de 90', 'só um arquivo do upstream foi removido', 'só uma minoria dos arquivos'):
            self.assertNotIn(stale, doc)
        for hit in re.finditer('quase não foi reescrito', doc):
            self.assertEqual(doc[hit.start() - 1], '«')   # only as a quoted claim that the text rejects
        # the numbers of the drop section
        m = re.search(r'\*\*([\d,]+) % \(([\d.]+) linhas\) estavam em (\d+) arquivos', why)
        self.assertTrue(m)
        self.assertEqual(m.groups(), (pt(s['pct_base_in_removed_files']), num(s['base_lines_in_removed_files']), str(s['files_removed'])))
        m = re.search(r'\*\*([\d,]+) % \(([\d.]+) linhas\) foram removidas ou reescritas dentro de arquivos que continuam', why)
        self.assertTrue(m)
        self.assertEqual(m.groups(), (pt(d['lost_in_kept_files']), num(d['lost_kept_lines'])))
        m = re.search(r'Os números de hoje são \*\*([\d,]+) % e ([\d,]+) %\*\*', why)
        self.assertTrue(m)
        self.assertEqual(m.groups(), (pt(s['pct_new_lines']), pt(s['pct_base_surviving'])))
        self.assertIn(f"Esta medição usou {s['ctest_entries']}.", section(doc, 'Como atualizar'))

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
