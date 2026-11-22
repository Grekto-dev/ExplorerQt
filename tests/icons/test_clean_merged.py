#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""State-of-the-merged-tree contract of icons/clean (what the app embeds), independent of which family drew which icon.

It must keep passing when new names/files arrive from further merges (d5/d6, refinements): nothing here lists names.
  * merge_fragments.py --check: mapping.json/provenance.json are exactly a fresh merge of base + fragments;
  * inventory_targets.py --check: INVENTORY_TARGETS.md is current;
  * cleanroom_check (SVG rules, provenance, forbidden tracing tools) reports nothing;
  * build_clean_theme --check: two builds are byte-identical (deterministic), offline;
  * no alias is used twice, and no alias equals another name;
  * every entry with a `file` has svg/<name>.svg (+ @N, + .dark) and a provenance entry for each file;
  * every svg has an entry in the mapping, every provenance id has a file.
"""
import json
import subprocess
import sys
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TOOLS = REPO / 'tools' / 'icons'
CLEAN = REPO / 'icons' / 'clean'
sys.path.insert(0, str(TOOLS))

import cleanroom_check as cc  # noqa: E402


def run(script, *args):
    return subprocess.run([sys.executable, str(TOOLS / script), *args], capture_output=True, text=True, cwd=REPO)


class MergedTreeTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mapping = json.loads((CLEAN / 'mapping.json').read_text(encoding='utf-8'))
        cls.provenance = json.loads((CLEAN / 'provenance.json').read_text(encoding='utf-8'))
        cls.svg_dir = CLEAN / 'svg'

    def test_merge_fragments_check(self):
        r = run('merge_fragments.py', '--check')
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_inventory_targets_check(self):
        r = run('inventory_targets.py', '--check')
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_cleanroom_check_reports_nothing(self):
        r = run('cleanroom_check.py')
        self.assertEqual(r.returncode, 0, (r.stdout + r.stderr)[-3000:])
        self.assertEqual(cc.check_tree(CLEAN), [])

    def test_theme_build_is_deterministic(self):
        r = run('build_clean_theme.py', '--check')
        self.assertEqual(r.returncode, 0, (r.stdout + r.stderr)[-3000:])
        self.assertIn('check ok', r.stdout)

    def test_no_duplicate_alias(self):
        owner = {}
        problems = []
        for e in self.mapping['icons']:
            for n in [e['name']] + e['aliases']:
                if n in owner:
                    problems.append(f"{n!r}: {owner[n]!r} and {e['name']!r}")
                owner[n] = e['name']
            if len(set(e['aliases'])) != len(e['aliases']):
                problems.append(f"{e['name']!r}: repeated alias")
            if e['name'] in e['aliases']:
                problems.append(f"{e['name']!r}: alias equal to its own name")
        self.assertEqual(problems, [])

    def test_every_entry_with_a_file_has_svg_files_and_provenance(self):
        ids = {p['id'] for p in self.provenance['icons']}
        problems = []
        for e in self.mapping['icons']:
            if not e['file']:
                if e['sizes']:
                    problems.append(f"{e['name']}: sizes without file")
                continue
            stems = [e['name']] + [f"{e['name']}@{s}" for s in e['sizes']]
            for stem in stems:
                if not (self.svg_dir / f'{stem}.svg').is_file():
                    problems.append(f'svg/{stem}.svg missing')
                if stem not in ids:
                    problems.append(f'{stem}: no provenance entry')
                dark = self.svg_dir / f'{stem}.dark.svg'
                if dark.is_file() and f'{stem}.dark' not in ids:
                    problems.append(f'{stem}.dark: no provenance entry')
        self.assertEqual(problems, [])

    def test_every_svg_has_a_mapping_entry_and_every_provenance_id_a_file(self):
        drawn = {e['name']: set(e['sizes']) for e in self.mapping['icons'] if e['file']}
        problems = []
        for p in sorted(self.svg_dir.glob('*.svg')):
            stem = p.name[:-4]
            name = stem.split('@')[0].split('.')[0]
            size = stem.split('@')[1].split('.')[0] if '@' in stem else None
            if name not in drawn:
                problems.append(f'{p.name}: no mapping entry with a file')
            elif size is not None and int(size) not in drawn[name]:
                problems.append(f'{p.name}: size {size} not in the entry sizes')
        for entry in self.provenance['icons']:
            if not (self.svg_dir / f"{entry['id']}.svg").is_file():
                problems.append(f"provenance {entry['id']}: no svg file")
        self.assertEqual(problems, [])

    def test_coverage_report(self):
        # Informational + sanity: the merged set must really contain artwork, and the numbers add up.
        drawn = [e for e in self.mapping['icons'] if e['file']]
        self.assertGreater(len(drawn), 0)
        self.assertEqual(len({p.name.split('@')[0].split('.')[0] for p in self.svg_dir.glob('*.svg')}), len(drawn))
        print(f"\nclean coverage: {len(drawn)}/{len(self.mapping['icons'])} names with artwork, {len(list(self.svg_dir.glob('*.svg')))} svg files")


if __name__ == '__main__':
    unittest.main()
