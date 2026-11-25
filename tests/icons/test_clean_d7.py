#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""p8-addricon d7 contract tests: hand-drawn address-bar root silhouettes (family F5, monochrome `currentColor` ink).

Does not depend on the reference captures (they are not in the repository); the measurements are written in
docs/fidelity/icons-clean-d7.md (SSIM/IoU live there).  Scope: only the four d7 names; other families do not affect it.
"""
import json
import re
import shutil
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TOOLS = REPO / 'tools' / 'icons'
sys.path.insert(0, str(TOOLS))
import build_clean_theme as bct  # noqa: E402
import cleanroom_check as cc  # noqa: E402
import render  # noqa: E402

CLEAN = REPO / 'icons' / 'clean'
FRAG_MAP = CLEAN / 'fragments' / 'd7.mapping.json'
FRAG_PROV = CLEAN / 'fragments' / 'd7.provenance.json'
# measured ink boxes (px at 100 %) of the reference glyphs, docs/fidelity/icons-clean-d7.md
EXPECTED_INK = {'addressbar-home': (14, 15), 'addressbar-gallery': (16, 16), 'addressbar-computer': (16, 15), 'addressbar-network': (16, 16)}
INK_TOL = 1
STROKE_RANGE = (0.8, 1.5)        # measured stroke widths 1.0-1.4 px (thin grid lines of the globe ~0.9)
LIGHT_BG, DARK_BG = '#FFFFFF', '#202020'
MIN_CONTRAST = 3.0
OTHER_FAMILIES = ('d1', 'd2', 'd3', 'd4', 'd5', 'd6')


def lum(h):
    r, g, b = [int(h[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    f = lambda c: c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4
    return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b)


def contrast(a, b):
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


def ink_box(im, thr=40):
    a = im.getchannel('A').point(lambda v: 255 if v > thr else 0)
    return a.getbbox()


class D7Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mapping = json.loads(FRAG_MAP.read_text())
        cls.prov = json.loads(FRAG_PROV.read_text())

    def test_files_and_fragments(self):
        self.assertEqual(sorted(e['name'] for e in self.mapping), sorted(EXPECTED_INK))
        for e in self.mapping:
            n = e['name']
            self.assertEqual((e['file'], e['sizes'], e['colored'], e['family']), (n + '.svg', [], False, 'F5'))
            self.assertTrue((CLEAN / 'svg' / (n + '.svg')).is_file())
            self.assertFalse((CLEAN / 'svg' / (n + '.dark.svg')).exists(), 'monochrome: one currentColor art for both schemes')
            self.assertEqual(list((CLEAN / 'svg').glob(n + '@*.svg')), [])
        self.assertEqual({p['id'] for p in self.prov}, set(EXPECTED_INK))

    def test_one_owner_per_name(self):
        for fam in OTHER_FAMILIES:
            other = json.loads((CLEAN / 'fragments' / f'{fam}.mapping.json').read_text())
            self.assertFalse({e['name'] for e in other} & set(EXPECTED_INK), fam)
        merged = json.loads((CLEAN / 'mapping.json').read_text())['icons']
        for n in EXPECTED_INK:
            self.assertEqual(sum(e['name'] == n or n in e.get('aliases', []) for e in merged), 1, n)

    def test_provenance_is_bound_to_the_crop_sha(self):
        for p in self.prov:
            self.assertRegex(p['ref_sha256'], r'^[0-9a-f]{64}$')
            self.assertEqual((p['method'], p['author'], p['family']), ('hand-drawn', 'p8-addricon', 'F5'))
            self.assertIsInstance(p['notes'], str)
            notes = json.loads(p['notes'])
            self.assertEqual(p['refs'][0], notes['primary_ref_uid'])
            self.assertEqual(p['refs'][0].split('|')[1], p['ref_sha256'], 'primary uid carries the SHA of the crop')
            for uid in p['refs']:
                self.assertRegex(uid, r'^crops/addr/(dark|light)-[a-z0-9-]+\.png\|[0-9a-f]{64}$')
            for key in ('full_frame_dark', 'full_frame_light'):
                self.assertRegex(notes[key][1], r'^[0-9a-f]{64}$')
                self.assertTrue(notes[key][0].startswith('full/addr-'))
            self.assertEqual(notes['crop_box_in_full'], [212, 46, 276, 82])
        notes = json.loads({p['id']: p for p in self.prov}['addressbar-computer']['notes'])
        self.assertIn('OneDrive', notes['trademark_omitted'])

    def test_svg_is_monochrome_and_clean(self):
        for n in EXPECTED_INK:
            text = (CLEAN / 'svg' / (n + '.svg')).read_text(encoding='ascii')
            self.assertIn('viewBox="0 0 16 16"', text)
            self.assertNotRegex(text, r'<image|href|<text|<style|<script|#[0-9a-fA-F]{3,8}"|rgb\(|gradient', n)
            root = ET.fromstring(text)
            paints = {el.get(k) for el in root.iter() for k in ('fill', 'stroke') if el.get(k)}
            self.assertLessEqual(paints, {'currentColor', 'none'}, n)
            self.assertIn('currentColor', paints)
            widths = [float(el.get('stroke-width')) for el in root.iter() if el.get('stroke-width')]
            self.assertTrue(widths, n)
            for w in widths:
                self.assertTrue(STROKE_RANGE[0] <= w <= STROKE_RANGE[1], (n, w))
            ids = re.findall(r'\bid="([^"]+)"', text)
            self.assertEqual(len(ids), len(set(ids)), n)

    def test_ink_box_matches_the_measured_size_and_stays_inside(self):
        for n, (w, h) in EXPECTED_INK.items():
            big = render.render_svg(CLEAN / 'svg' / (n + '.svg'), 16 * 8, ink='#000000')
            x0, y0, x1, y1 = ink_box(big, 40)
            self.assertGreaterEqual(x0, 0); self.assertGreaterEqual(y0, 0)
            self.assertLessEqual(x1, 128); self.assertLessEqual(y1, 128)
            native = render.render_svg(CLEAN / 'svg' / (n + '.svg'), 16, ink='#000000')
            nx0, ny0, nx1, ny1 = ink_box(native, 40)
            self.assertLessEqual(abs((nx1 - nx0) - w), INK_TOL, (n, nx1 - nx0))
            self.assertLessEqual(abs((ny1 - ny0) - h), INK_TOL, (n, ny1 - ny0))

    def test_contrast_gate_3_to_1_without_lowering_it(self):
        palette = json.loads((CLEAN / 'palette.json').read_text())
        self.assertGreaterEqual(palette['min_contrast'], MIN_CONTRAST)
        for e in self.mapping:
            self.assertGreaterEqual(contrast(e['fill_light'], LIGHT_BG), MIN_CONTRAST, e['name'])
            self.assertGreaterEqual(contrast(e['fill_dark'], DARK_BG), MIN_CONTRAST, e['name'])

    def test_ink_follows_currentcolor(self):
        for n in EXPECTED_INK:
            for ink in ('#202020', '#F0F0F0', '#FF00FF'):
                im = render.render_svg(CLEAN / 'svg' / (n + '.svg'), 64, ink=ink)
                want = tuple(int(ink[i:i + 2], 16) for i in (1, 3, 5))
                strong = [p for p in im.getdata() if p[3] > 250]
                self.assertTrue(strong, n)
                self.assertTrue(all(max(abs(p[c] - want[c]) for c in range(3)) <= 1 for p in strong), (n, ink))

    def test_cleanroom_check_and_theme_build_on_tmp(self):
        tmp = Path(tempfile.mkdtemp(prefix='p8i-d7-'))
        try:
            root = tmp / 'clean'
            (root / 'svg').mkdir(parents=True)
            for n in EXPECTED_INK:
                shutil.copy(CLEAN / 'svg' / (n + '.svg'), root / 'svg')
            (root / 'provenance.json').write_text(json.dumps({'schema': 1, 'icons': self.prov}))
            self.assertEqual(cc.check_tree(root), [])
            base = json.loads((CLEAN / 'mapping.json').read_text())
            base['icons'] = [e for e in base['icons'] if e['name'] in EXPECTED_INK]
            (root / 'mapping.json').write_text(json.dumps(base))
            shutil.copy(CLEAN / 'palette.json', root / 'palette.json')
            bct.build(tmp / 'theme', root)
            names = json.loads((tmp / 'theme' / 'clean-names.json').read_text())
            for n in EXPECTED_INK:
                self.assertIn(n, names)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)

    def test_app_wiring_and_single_revert_constant(self):
        header = (REPO / 'pcmanfm' / 'exploreraddressicon.h').read_text()
        self.assertEqual(len(re.findall(r'constexpr bool kSilhouetteInFluent', header)), 1)
        cmake = (REPO / 'pcmanfm' / 'CMakeLists.txt').read_text()
        for n in EXPECTED_INK:
            self.assertIn(n + '.svg', cmake)
        doc = (REPO / 'docs' / 'fidelity' / 'icons-clean-d7.md').read_text()
        self.assertIn('kSilhouetteInFluent', doc)

    def test_comparison_drivers_are_portable_and_label_the_alignment_honestly(self):
        import os
        import subprocess
        drivers = REPO / 'tools' / 'icons' / 'drivers'
        for name in ('d7_compare.py', 'd7_app_compare.py', 'd7_fragments.py', 'd7_build_svgs.py'):
            src = (drivers / name).read_text()
            self.assertNotIn('/home/', src, f'{name}: absolute path of one machine')
        text = (drivers / 'd7_compare.py').read_text()
        self.assertNotRegex(text, r"(?m)^REF\s*=\s*Path\('/", 'REF must come from --ref / $D7_REF / discovery')
        self.assertIn('D7_REF', text)
        self.assertIn('--ref', text)
        # the score pasted at an origin derived from the compared crop's own ink is a fit, never a "placement" proof
        self.assertIn('ink-centred/fitted', text)
        self.assertNotRegex(text, r"(?m)^def placed\(")
        # --ref is honoured and a missing tree is a clear error (exit 2), not a traceback or a silent fallback to someone's checkout
        with tempfile.TemporaryDirectory() as t:
            env = {k: v for k, v in os.environ.items() if k not in ('D7_REF', 'D7_OUT')}
            r = subprocess.run([sys.executable, str(drivers / 'd7_compare.py'), '--ref', t, '--out', t, '--no-sheets'], capture_output=True, text=True, env=env)
            self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
            self.assertIn('MANIFEST.md', r.stderr)
            self.assertNotIn('Traceback', r.stderr)
            env['D7_REF'] = t
            r = subprocess.run([sys.executable, str(drivers / 'd7_compare.py'), '--out', t, '--no-sheets'], capture_output=True, text=True, env=env)
            self.assertEqual(r.returncode, 2, r.stdout + r.stderr)
            self.assertIn(t, r.stderr)
        doc = (REPO / 'docs' / 'fidelity' / 'icons-clean-d7.md').read_text()
        self.assertNotIn('**placed**', doc)
        self.assertIn('ink-centred/fitted', doc)


if __name__ == '__main__':
    unittest.main()
