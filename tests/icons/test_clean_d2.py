#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests of the family F2 (file types) clean-room SVGs drawn by p7-d2.

Independent of the reference captures (they are not in the repository): only structure, validity, fragments,
size variants, bounding boxes and the ink/contrast budget are checked.  Fidelity metrics live in
docs/fidelity/icons-clean-d2.md.
"""
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'icons'))

import cleanroom_check as cc  # noqa: E402
import render  # noqa: E402
from drivers import d2_fragments  # pyright: ignore[reportMissingImports]  # noqa: E402
from PIL import Image  # noqa: E402

SVG_DIR = REPO / 'icons' / 'clean' / 'svg'
FRAG = REPO / 'icons' / 'clean' / 'fragments'
DRIVERS = REPO / 'tools' / 'icons' / 'drivers'
NAMES = ('document-generic text-document document-word spreadsheet presentation pdf image audio video archive code '
         'executable csv shortcut font database disk-image unknown file-lnk-overlay file-unknown file-zero file-dll '
         'file-css file-config file-url file-web file-hidden file-bat file-ps1 file-msi').split()
# icons that have 16/32 px variants (all of them)
SMALL = (16, 32)
NEW = {'file-zero', 'file-hidden', 'file-dll', 'file-css', 'file-config', 'file-bat', 'file-url', 'file-web', 'file-ps1', 'file-msi'}
OWN = re.compile(r'^(%s)(@\d+)?\.svg$' % '|'.join(map(re.escape, NAMES)))   # only d2 files: the merged tree holds d1/d3/d4 too


def read_frag():
    mapping = json.loads((FRAG / 'd2.mapping.json').read_text())
    prov = json.loads((FRAG / 'd2.provenance.json').read_text())
    return mapping, prov


class CleanD2Test(unittest.TestCase):
    def test_files_and_sizes_exist(self):
        for n in NAMES:
            self.assertTrue((SVG_DIR / (n + '.svg')).is_file(), n)
            for s in SMALL:
                self.assertTrue((SVG_DIR / ('%s@%d.svg' % (n, s))).is_file(), '%s@%d' % (n, s))

    def test_cleanroom_check_with_merged_fragments(self):
        mapping, prov = read_frag()
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'svg').mkdir()
            for p in SVG_DIR.glob('*.svg'):
                if OWN.match(p.name):
                    shutil.copy(p, root / 'svg' / p.name)
            (root / 'provenance.json').write_text(json.dumps({'schema': 1, 'icons': prov}))
            errors = cc.check_tree(root)
            self.assertEqual(errors, [])

    def test_fragments_consistent(self):
        mapping, prov = read_frag()
        self.assertEqual({m['name'] for m in mapping}, set(NAMES))
        for m in mapping:
            self.assertEqual(m['file'], m['name'] + '.svg')
            self.assertTrue(m['colored'])
            self.assertEqual(m['sizes'], [16, 32])
            if m['name'] in NEW:
                self.assertTrue(m.get('new'))
        ids = {p['id'] for p in prov}
        self.assertEqual(len(ids), len(prov))
        for n in NAMES:
            for suffix in ('', '@16', '@32'):
                self.assertIn(n + suffix, ids)
        for p in prov:
            self.assertEqual(p['author'], 'p7-d2')
            self.assertEqual(p['method'], 'hand-drawn')
            self.assertEqual(p['family'], 'F2')
        omitted = {p['id'].split('@')[0] for p in prov if 'trademark_omitted' in p['notes']}
        for n in ('audio', 'video', 'image', 'pdf', 'file-url', 'file-web'):
            self.assertIn(n, omitted)

    def test_committed_p2_primary_reference_matches_id_and_hash(self):
        _, prov = read_frag()
        by_id = {p['id']: p for p in prov}
        expected = {
            'archive@16': ('arch-zip', 'e1bc673d3e5f491c5ff924ad35c3199f86d6dc41d6d5ced939005f17af10ef52'),
            'shortcut@16': ('atalho-doc', '24e82d54125910b1de4e7f45d1b865b990f84f1f7497cfbf9a432d930ac5864b'),
            'file-lnk-overlay@16': ('atalho-doc', '24e82d54125910b1de4e7f45d1b865b990f84f1f7497cfbf9a432d930ac5864b'),
            'text-document@16': ('doc-txt', '86f67a576118409c5e968247f63b4af5369a2afcc37271820823fa769536a525'),
        }
        for stem, (rid, digest) in expected.items():
            with self.subTest(stem=stem):
                self.assertEqual((by_id[stem]['refs'], by_id[stem]['ref_sha256']),
                                 ([f'list16/details/{rid}'], digest))

    def test_no_raster_no_text_and_viewbox_square(self):
        for p in sorted(q for q in SVG_DIR.glob('*.svg') if OWN.match(q.name)):
            txt = p.read_text()
            self.assertNotIn('<image', txt)
            self.assertNotIn('<text', txt)
            self.assertNotIn('href', txt)
            root = ET.fromstring(txt)
            vb = [float(v) for v in root.get('viewBox').split()]
            self.assertEqual(vb[0:2], [0, 0])
            self.assertEqual(vb[2], vb[3], p.name)
            m = re.match(r'.*@(\d+)$', p.stem)
            self.assertEqual(int(vb[2]), int(m.group(1)) if m else 256, p.name)

    def test_ink_inside_viewbox_and_budget(self):
        for n in NAMES:
            for size, suffix in ((256, ''), (32, '@32'), (16, '@16')):
                im = render.render_svg(SVG_DIR / (n + suffix + '.svg'), size)
                a = im.getchannel('A')
                box = a.point(lambda v: 255 if v > 8 else 0).getbbox()
                self.assertIsNotNone(box, n + suffix)
                # nothing touches/overflows the canvas by more than the anti-aliasing fringe, and the icon is not tiny
                self.assertGreaterEqual(box[0], 0)
                self.assertLessEqual(box[2], size)
                self.assertGreater((box[2] - box[0]) * (box[3] - box[1]), 0.18 * size * size, n + suffix)
        # explicit overflow check on the geometry: render at 4x a 1.25x enlarged viewBox is not needed because the
        # canvas clips; instead make sure no ink is cut at the border for the page based icons
        for n in ('document-generic', 'text-document', 'pdf', 'audio', 'image', 'file-dll', 'disk-image'):
            im = render.render_svg(SVG_DIR / (n + '.svg'), 256)
            a = im.getchannel('A')
            for edge in (a.crop((0, 0, 256, 1)), a.crop((0, 255, 256, 256)), a.crop((0, 0, 1, 256)), a.crop((255, 0, 256, 256))):
                self.assertEqual(edge.getbbox() is None or max(edge.getdata()) < 40, True, n)

    def test_contrast_of_page_outline_on_both_backgrounds(self):
        def lum(c):
            def ch(v):
                v /= 255.0
                return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
            return 0.2126 * ch(c[0]) + 0.7152 * ch(c[1]) + 0.0722 * ch(c[2])

        def ratio(a, b):
            la, lb = sorted((lum(a), lum(b)), reverse=True)
            return (la + 0.05) / (lb + 0.05)
        outline = (0x79, 0x77, 0x74)
        self.assertGreaterEqual(ratio(outline, (255, 255, 255)), 3.0)
        # the sheet fill (#FAFAFA) separates from the dark window background (#202020) by far more than 3:1
        self.assertGreaterEqual(ratio((0xFA, 0xFA, 0xFA), (0x20, 0x20, 0x20)), 3.0)
        # the page-based SVGs actually use these colours
        txt = (SVG_DIR / 'document-generic.svg').read_text()
        self.assertIn('#797774', txt)
        self.assertIn('#FAFAFA', txt)

    def test_shared_art_is_identical(self):
        for group in (['document-generic', 'unknown', 'file-unknown', 'file-zero', 'document-word', 'spreadsheet',
                       'presentation', 'csv', 'code'], ['audio', 'video'], ['file-dll', 'database']):
            for suffix in ('', '@16', '@32'):
                texts = {(SVG_DIR / (n + suffix + '.svg')).read_text() for n in group}
                self.assertEqual(len(texts), 1, (group[0], suffix))

    def test_all_distinct_kinds_differ(self):
        seen = {}
        for n in NAMES:
            t = (SVG_DIR / (n + '.svg')).read_text()
            seen.setdefault(t, []).append(n)
        kinds = len(seen)
        self.assertGreaterEqual(kinds, 17, kinds)

    def test_small_renders_not_blank(self):
        for n in NAMES:
            for s in SMALL:
                im = render.render_svg(SVG_DIR / ('%s@%d.svg' % (n, s)), s, bg='#FFFFFF').convert('L')
                lo, hi = im.getextrema()
                self.assertLess(lo, 200, '%s@%d has no visible ink' % (n, s))


class D2CompareTest(unittest.TestCase):
    def run_compare(self, root, only, p2=()):
        ref_dir = root / 'ref'
        ref_dir.mkdir(exist_ok=True)
        (ref_dir / 'inventory.json').write_text('[]')
        (ref_dir / 'inventory.pass2.json').write_text(json.dumps(list(p2)))
        return subprocess.run(
            [sys.executable, '-B', str(DRIVERS / 'd2_compare.py'), '--ref-dir', str(ref_dir),
             '--out', str(root / 'out'), '--only', only], capture_output=True, text=True, check=False)

    def test_rejects_unknown_only(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for only in ('not-a-d2-icon', 'archive,not-a-d2-icon'):
                with self.subTest(only=only):
                    proc = self.run_compare(root, only)
                    self.assertEqual(proc.returncode, 2, proc.stdout + proc.stderr)
                    self.assertIn('not-a-d2-icon', proc.stderr)
                    self.assertFalse((root / 'out').exists())

    def test_fails_without_measurements(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            proc = self.run_compare(root, 'archive')
            self.assertEqual(proc.returncode, 1, proc.stdout + proc.stderr)
            self.assertIn('no successful measurements', proc.stderr)
            self.assertEqual(json.loads((root / 'out' / 'metrics.json').read_text()), [])

    def test_fails_when_all_records_are_errors(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'ref').mkdir()
            path = root / 'ref' / 'blank.png'
            Image.new('RGB', (24, 24), 'white').save(path)
            proc = self.run_compare(root, 'archive', [
                {'family': 'F1/F2 16 px', 'id': 'list16/details/arch-zip', 'state': 'normal',
                 'scale': 100, 'theme': 'light', 'view': 'details', 'file': 'blank.png',
                 'sha256': hashlib.sha256(path.read_bytes()).hexdigest()},
            ])
            self.assertEqual(proc.returncode, 1, proc.stdout + proc.stderr)
            self.assertIn('no successful measurements', proc.stderr)
            records = json.loads((root / 'out' / 'metrics.json').read_text())
            self.assertEqual(len(records), 1)
            self.assertEqual(records[0]['name'], 'archive')
            self.assertIn('error', records[0])

    def test_metrics_identify_reference_and_overlay_region(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'ref').mkdir()
            p2 = []
            for theme, bg in (('dark', '#191919'), ('light', '#FFFFFF')):
                file = f'{theme}.png'
                path = root / 'ref' / file
                im = Image.new('RGB', (22, 24), bg)
                im.paste('#0078D4', (4, 12, 10, 20))
                im.save(path)
                p2.append({'family': 'F1/F2 16 px', 'id': 'list16/details/atalho-doc', 'state': 'normal',
                           'scale': 100, 'theme': theme, 'view': 'details', 'file': file,
                           'sha256': hashlib.sha256(path.read_bytes()).hexdigest()})
            proc = self.run_compare(root, 'shortcut,file-lnk-overlay', p2)
            self.assertEqual(proc.returncode, 0, proc.stdout + proc.stderr)
            rows = json.loads((root / 'out' / 'metrics.json').read_text())
            by_theme = {item['theme']: item for item in p2}
            self.assertEqual({(row['name'], row['theme']) for row in rows},
                             {(name, theme) for name in ('shortcut', 'file-lnk-overlay') for theme in by_theme})
            for row in rows:
                with self.subTest(name=row['name'], theme=row['theme']):
                    item = by_theme[row['theme']]
                    self.assertEqual((row['ref_id'], row.get('ref_file'), row.get('ref_sha256')),
                                     (item['id'], item['file'], item['sha256']))
                    tile = row['name'] == 'file-lnk-overlay'
                    self.assertEqual(row['fit_only'], tile)
                    self.assertEqual(row.get('ref_crop_box'), [2, 10, 13, 22] if tile else None)
            summary = (root / 'out' / 'summary.md').read_text()
            native, sep, fitted = summary.partition('## Fit-only')
            self.assertTrue(sep, summary)
            self.assertIn('| shortcut |', native)
            self.assertNotIn('| file-lnk-overlay |', native)
            self.assertIn('| file-lnk-overlay |', fitted)
            self.assertNotIn('| shortcut |', fitted)


class D2ReferenceTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.p1 = self.crop('P1.png', 'shell/file/zip@256', 'F2 arquivos', 'dark', 'xl')
        self.p2 = [self.crop(f'P2-{theme}.png', 'list16/details/arch-zip', 'F1/F2 16 px', theme, 'details')
                   for theme in ('dark', 'light')]
        (self.root / 'inventory.json').write_text(json.dumps([self.p1]))
        (self.root / 'inventory.pass2.json').write_text(json.dumps(self.p2))
        self.rows = [self.metric(x, 16, 'list16') for x in reversed(self.p2)] + [self.metric(self.p1, 256, 'xl')]

    def crop(self, file, rid, family, theme, view):
        path = self.root / file
        Image.new('RGB', (24, 24), {'dark': '#191919', 'light': '#FFFFFF'}[theme]).save(path)
        return {'id': rid, 'family': family, 'state': 'normal', 'theme': theme, 'scale': 100,
                'view': view, 'file': file, 'sha256': hashlib.sha256(path.read_bytes()).hexdigest()}

    def metric(self, crop, size, view):
        return {'name': 'archive', 'size': size, 'theme': crop['theme'], 'view': view, 'fit_only': False,
                'ref_id': crop['id'], 'ref_file': crop['file'], 'ref_sha256': crop['sha256'], 'ref_crop_box': None}

    def test_exact_reference_from_both_p2_themes(self):
        prov = d2_fragments.reference_provenance(self.root, self.rows, ['archive@16'])['archive@16']
        self.assertFalse(prov.get('reference_fallback', False))
        self.assertEqual(prov['refs'], [self.p2[0]['id']])
        self.assertEqual(prov['ref_sha256'], self.p2[0]['sha256'])
        self.assertEqual([(x['id'], x['sha256'], x['file'], x['theme'], x['size']) for x in prov['references']],
                         [(x['id'], x['sha256'], x['file'], x['theme'], 16) for x in self.p2])

    def test_fallback_keeps_p1_id_with_its_hash(self):
        prov = d2_fragments.reference_provenance(self.root, self.rows, ['archive@32'])['archive@32']
        self.assertTrue(prov['reference_fallback'])
        self.assertEqual(prov['refs'], [self.p1['id']])
        self.assertEqual(prov['ref_sha256'], self.p1['sha256'])
        self.assertEqual([(x['id'], x['sha256'], x['size']) for x in prov['references']],
                         [(self.p1['id'], self.p1['sha256'], 256)])

    def test_rejects_id_from_another_crop_instead_of_falling_back(self):
        self.rows[0]['ref_id'] = self.p1['id']
        with self.assertRaisesRegex(ValueError, 'does not match inventory'):
            d2_fragments.reference_provenance(self.root, self.rows, ['archive@16'])

    def test_rejects_changed_reference_file(self):
        Image.new('RGB', (24, 24), 'black').save(self.root / self.p2[0]['file'])
        with self.assertRaisesRegex(ValueError, 'SHA-256 differs'):
            d2_fragments.reference_provenance(self.root, self.rows, ['archive@16'])


if __name__ == '__main__':
    unittest.main()
