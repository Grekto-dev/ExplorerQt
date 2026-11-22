#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""p7-d4 contract tests: hand-drawn F4/F5 glyphs (command bar + frame/navigation, first capture pass).

Does not depend on the reference captures (they are not in the repository); the numbers below are measurements
written down in docs/fidelity/icons-clean-d4.md.  Metrics (SSIM/IoU/dE) live only in that report.
"""
import json
import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TOOLS = REPO / 'tools' / 'icons'
sys.path.insert(0, str(TOOLS))

import build_clean_theme as bct  # noqa: E402
import cleanroom_check as cc  # noqa: E402
import render  # noqa: E402

CLEAN = REPO / 'icons' / 'clean'
FRAG_MAP = CLEAN / 'fragments' / 'd4.mapping.json'
FRAG_PROV = CLEAN / 'fragments' / 'd4.provenance.json'

# measured ink bounding boxes (logical px) of the reference glyphs, see the report
EXPECTED_INK = {
    'new': (15, 15), 'cut': (14, 16), 'copy': (14, 14), 'paste': (14, 16), 'rename': (16, 16), 'share': (14.67, 14),
    'delete': (15.33, 16), 'sort': (16, 12), 'view': (16, 10), 'panel-details': (16, 12), 'more': (16, 3),
    'see-more': (11.33, 2.67), 'back': (12, 11.33), 'forward': (12, 11.33), 'up': (11.33, 12), 'refresh': (12, 12),
    'tab-new': (10, 10), 'plus': (10, 10), 'tab-close': (8.67, 8.67), 'chevron-right': (4.67, 8),
    'chevron-left': (4.67, 8), 'chevron-down': (5.33, 3), 'chevron-up': (5.33, 3), 'expand': (6, 9),
    'sort-asc': (8, 5), 'sort-desc': (7, 4), 'pin': (11, 11), 'collapse': (9, 6),
}
INK_TOL = 0.8
TWO_TONE = {'new', 'cut', 'copy', 'paste', 'rename', 'share', 'sort', 'panel-details'}
LIGHT_BG, DARK_BG = '#FFFFFF', '#202020'
MIN_CONTRAST = 3.0
CONTRAST_EXCEPT = {'pin': 2.5}   # measured ink #959FA6 (2.7:1 on white); decorative


def lum(hex_):
    r, g, b = [int(hex_[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    f = lambda c: c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4
    return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b)


def contrast(a, b):
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


class D4Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mapping = json.loads(FRAG_MAP.read_text())
        cls.prov = json.loads(FRAG_PROV.read_text())
        cls.tmpdir = Path(tempfile.mkdtemp(prefix='d4-test-'))
        cls.root = cls.tmpdir / 'clean'
        (cls.root / 'svg').mkdir(parents=True)
        for e in cls.mapping:
            for suffix in ('.svg', '.dark.svg'):
                p = CLEAN / 'svg' / (e['name'] + suffix)
                if p.is_file():
                    shutil.copy(p, cls.root / 'svg' / p.name)
        (cls.root / 'provenance.json').write_text(json.dumps({'schema': 1, 'icons': cls.prov}))
        # isolated mapping: whatever the real mapping.json looks like (base or merged with d1-d6), only the d4 names
        # keep a file here; every other entry is emptied so that the tmp tree contains d4 files alone
        base = json.loads((CLEAN / 'mapping.json').read_text())
        by = {}
        for e in base['icons']:
            e = dict(e)
            e['file'] = ''
            e['sizes'] = []
            by[e['name']] = e
        defaults = {'family': 'F5', 'category': 'action', 'context': 'actions', 'aliases': [], 'fluent_fallback': False}
        for e in cls.mapping:
            merged = dict(by.get(e['name']) or dict(defaults, name=e['name']))
            merged.update({k: v for k, v in e.items() if k in ('file', 'sizes', 'colored', 'fill_light', 'fill_dark')})
            merged['fluent_fallback'] = merged.get('fluent_fallback', False)
            by[e['name']] = merged
        base['icons'] = list(by.values())
        (cls.root / 'mapping.json').write_text(json.dumps(base))
        shutil.copy(CLEAN / 'palette.json', cls.root / 'palette.json')

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmpdir, ignore_errors=True)

    def test_files_and_fragments(self):
        names = [e['name'] for e in self.mapping]
        self.assertEqual(sorted(names), sorted(EXPECTED_INK))
        for e in self.mapping:
            n = e['name']
            self.assertEqual(e['file'], n + '.svg')
            self.assertTrue((CLEAN / 'svg' / (n + '.svg')).is_file(), n)
            self.assertEqual((CLEAN / 'svg' / (n + '.dark.svg')).is_file(), n in TWO_TONE, n)
            self.assertEqual(e['colored'], n in TWO_TONE, n)
            self.assertEqual(e['sizes'], [])
            self.assertEqual(sorted(CLEAN.joinpath('svg').glob(n + '@*.svg')), [])
        ids = {p['id'] for p in self.prov}
        want = {e['name'] for e in self.mapping} | {n + '.dark' for n in TWO_TONE}
        self.assertEqual(ids, want)
        for p in self.prov:
            self.assertRegex(p['ref_sha256'], r'^[0-9a-f]{64}$')
            self.assertEqual(p['method'], 'hand-drawn')
            self.assertEqual(p['author'], 'p7-d4')
            self.assertTrue(p['refs'])

    def test_cleanroom_check_on_merged_tmp(self):
        self.assertEqual(cc.check_tree(self.root), [])

    def test_no_image_or_external_refs(self):
        for p in (self.root / 'svg').glob('*.svg'):
            t = p.read_text(encoding='ascii')
            self.assertNotRegex(t, r'<image|href|<text|<style|<script', p.name)
            self.assertIn('viewBox="0 0 16 16"', t)

    def test_theme_builds(self):
        out = self.tmpdir / 'theme'
        bct.build(out, self.root)
        names = json.loads((out / 'clean-names.json').read_text())
        for e in self.mapping:
            self.assertIn(e['name'], names)
        digest, count = bct.check(self.root)
        self.assertGreater(count, 20)
        # the files are listed by their stems inside the built theme
        self.assertTrue(any((out / 'win11-clean').rglob('collapse*')))

    def test_dark_variant_differs_only_in_accent(self):
        for n in TWO_TONE:
            light = (CLEAN / 'svg' / f'{n}.svg').read_text()
            dark = (CLEAN / 'svg' / f'{n}.dark.svg').read_text()
            self.assertIn('#0078D4', light)
            self.assertIn('#4CC2FF', dark)
            self.assertEqual(light.replace('#0078D4', '#4CC2FF'), dark, n)
            self.assertIn('currentColor', light, n)   # the ink part follows the theme

    def test_bbox_inside_viewbox_and_measured_size(self):
        scale = 32   # px per logical unit
        pad = 4      # logical units of extra canvas around the 16x16 box
        for n, (w, h) in EXPECTED_INK.items():
            for suffix in ('.svg', '.dark.svg'):
                p = CLEAN / 'svg' / (n + suffix)
                if not p.is_file():
                    continue
                t = p.read_text(encoding='ascii').replace('viewBox="0 0 16 16"', f'viewBox="{-pad} {-pad} {16 + 2 * pad} {16 + 2 * pad}"')
                im = render.render_svg(t, (16 + 2 * pad) * scale, ink='#000000')
                bbox = im.getchannel('A').point(lambda v: 255 if v > 40 else 0).getbbox()
                self.assertIsNotNone(bbox, n)
                x0, y0, x1, y1 = [v / scale - pad for v in bbox]
                self.assertGreaterEqual(min(x0, y0), -0.02, f'{n}: ink leaves the viewBox')
                self.assertLessEqual(max(x1, y1), 16.02, f'{n}: ink leaves the viewBox')
                self.assertAlmostEqual(x1 - x0, w, delta=INK_TOL, msg=f'{n} width')
                self.assertAlmostEqual(y1 - y0, h, delta=INK_TOL, msg=f'{n} height')
                # centred in the 16 grid (Explorer glyphs are centred in their 16 px cell; offset itself is UNMEASURED)
                self.assertAlmostEqual((x0 + x1) / 2, 8, delta=0.6, msg=f'{n} centre x')
                self.assertAlmostEqual((y0 + y1) / 2, 8, delta=0.6, msg=f'{n} centre y')

    def test_stroke_width_budget(self):
        for n in EXPECTED_INK:
            t = (CLEAN / 'svg' / f'{n}.svg').read_text()
            widths = [float(v) for v in re.findall(r'stroke-width="([0-9.]+)"', t)]
            if widths:
                self.assertGreaterEqual(min(widths), 0.74, n)
                self.assertLessEqual(max(widths), 1.5, n)

    def test_contrast_budget(self):
        for e in self.mapping:
            n = e['name']
            need = CONTRAST_EXCEPT.get(n, MIN_CONTRAST)
            self.assertGreaterEqual(contrast(e['fill_light'], LIGHT_BG), need, f'{n} light ink')
            self.assertGreaterEqual(contrast(e['fill_dark'], DARK_BG), need, f'{n} dark ink')
        self.assertGreaterEqual(contrast('#0078D4', LIGHT_BG), MIN_CONTRAST)
        self.assertGreaterEqual(contrast('#4CC2FF', DARK_BG), MIN_CONTRAST)

    def test_every_svg_paints_something(self):
        for p in (self.root / 'svg').glob('*.svg'):
            im = render.render_svg(p.read_text(encoding='ascii'), 64, ink='#000000')
            self.assertGreater(sum(1 for v in im.getchannel('A').getdata() if v > 40), 20, p.name)


if __name__ == '__main__':
    unittest.main()
