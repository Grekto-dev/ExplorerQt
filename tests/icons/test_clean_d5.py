#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""p7-d5 contract tests: hand-drawn F5 glyphs (window controls, search, checkboxes, sort chevrons, status-bar view
buttons, tree chevrons, nav pin), second capture pass.

Does not depend on the reference captures (they are not in the repository); the numbers below are the measurements
written down in docs/fidelity/icons-clean-d5.md.  Metrics (SSIM/IoU/MAE) live only in that report.
Runs on this branch and on the merged tree (it only assumes its own files plus the shared tooling).
"""
import json
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from hashlib import sha256
from pathlib import Path

from PIL import Image, ImageDraw

REPO = Path(__file__).resolve().parents[2]
TOOLS = REPO / 'tools' / 'icons'
sys.path.insert(0, str(TOOLS))

import build_clean_theme as bct  # noqa: E402
import cleanroom_check as cc  # noqa: E402
import render  # noqa: E402

CLEAN = REPO / 'icons' / 'clean'
FRAG_MAP = CLEAN / 'fragments' / 'd5.mapping.json'
FRAG_PROV = CLEAN / 'fragments' / 'd5.provenance.json'

# name: (ink w, ink h, tolerance) in viewBox units = logical px at 100 %: measured ink box of the reference crop
EXPECTED_INK = {
    'minimize': (10, 1, 0.3), 'maximize': (10, 10, 0.5), 'restore': (10, 10, 0.5), 'close': (10, 10, 0.8),
    'search': (11, 11, 1.0), 'search-clear': (9, 9, 1.0), 'check': (6.9, 5.2, 0.8),
    'checkbox-unchecked': (13, 13, 0.3), 'checkbox-checked': (13, 13, 0.3),
    'header-sort-asc': (8, 5, 1.0), 'header-sort-desc': (7, 4, 1.5),
    'view-details': (12, 10, 0.3), 'view-large-icons': (12, 12, 0.3),
    'tree-expand': (6, 9, 1.0), 'pin-nav': (11, 11, 1.0),
}
NEW_NAMES = {'checkbox-unchecked', 'checkbox-checked', 'header-sort-asc', 'header-sort-desc', 'tree-expand', 'pin-nav'}
COLORED = {'checkbox-unchecked', 'checkbox-checked'}
FOUR_ON_13 = COLORED
FAMILY = {'view-details': 'F4', 'view-large-icons': 'F4'}
LIGHT_BG, DARK_BG = '#FFFFFF', '#202020'
MIN_CONTRAST = 3.0
CONTRAST_EXCEPT = {'pin-nav': 2.5}   # measured ink #95A0A6 (2.7:1 on white); decorative, same as d4 pin
DEFAULTS = {'family': 'F1', 'category': 'action', 'context': 'actions', 'aliases': [], 'colored': False,
            'sizes': [], 'file': '', 'fluent_fallback': False}


def lum(hex_):
    r, g, b = [int(hex_[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    f = lambda c: c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4
    return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b)


def contrast(a, b):
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


class D5Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mapping = json.loads(FRAG_MAP.read_text())
        cls.prov = json.loads(FRAG_PROV.read_text())
        cls.tmpdir = Path(tempfile.mkdtemp(prefix='d5-test-'))
        cls.root = cls.tmpdir / 'clean'
        (cls.root / 'svg').mkdir(parents=True)
        for e in cls.mapping:
            p = CLEAN / 'svg' / (e['name'] + '.svg')
            if p.is_file():
                shutil.copy(p, cls.root / 'svg' / p.name)
        (cls.root / 'provenance.json').write_text(json.dumps({'schema': 1, 'icons': cls.prov}))
        base = json.loads((CLEAN / 'mapping.json').read_text())
        by = {e['name']: e for e in base['icons']}
        for e in cls.mapping:
            merged = dict(by.get(e['name']) or dict(DEFAULTS, name=e['name']))
            merged.update({k: v for k, v in e.items() if k in ('file', 'sizes', 'colored', 'family', 'category', 'fill_light', 'fill_dark')})
            by[e['name']] = merged
        base['icons'] = [by[e['name']] for e in cls.mapping]   # only our names: other families' files are not copied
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
            self.assertFalse((CLEAN / 'svg' / (n + '.dark.svg')).exists(), n)   # mono glyphs follow currentColor
            self.assertEqual(sorted(CLEAN.joinpath('svg').glob(n + '@*.svg')), [], n)
            self.assertEqual(e['sizes'], [])
            self.assertEqual(e['colored'], n in COLORED, n)
            self.assertEqual(bool(e.get('new')), n in NEW_NAMES, n)
            self.assertEqual(e['family'], FAMILY.get(n, 'F5'), n)
        ids = {p['id'] for p in self.prov}
        self.assertEqual(ids, set(names))
        for p in self.prov:
            self.assertRegex(p['ref_sha256'], r'^[0-9a-f]{64}$')
            self.assertEqual(p['method'], 'hand-drawn')
            self.assertEqual(p['author'], 'p7-d5')
            self.assertTrue(p['refs'])
            self.assertIsInstance(p['notes'], str)
            json.loads(p['notes'])

    def test_does_not_touch_other_families(self):
        fragments = CLEAN / 'fragments'
        d4 = {e['name']: e for e in json.loads((fragments / 'd4.mapping.json').read_text())}
        self.assertFalse(d4.keys() & {e['name'] for e in self.mapping})
        self.assertEqual(d4['collapse']['file'], 'collapse.svg')
        self.assertTrue((CLEAN / 'svg' / 'collapse.svg').is_file())
        owners = [(p.name, row['author']) for p in fragments.glob('*.provenance.json')
                  for row in json.loads(p.read_text()) if row['id'] == 'collapse']
        self.assertEqual(owners, [('d4.provenance.json', 'p7-d4')])

    def test_cleanroom_check_on_merged_tmp(self):
        self.assertEqual(cc.check_tree(self.root), [])

    def test_no_image_or_external_refs(self):
        for p in (self.root / 'svg').glob('*.svg'):
            t = p.read_text(encoding='ascii')
            self.assertNotRegex(t, r'<image|href|<text|<style|<script', p.name)
            vb = '0 0 13 13' if p.stem in FOUR_ON_13 else '0 0 16 16'
            self.assertIn(f'viewBox="{vb}"', t, p.name)

    def test_theme_builds(self):
        out = self.tmpdir / 'theme'
        bct.build(out, self.root)
        names = json.loads((out / 'clean-names.json').read_text())
        for e in self.mapping:
            self.assertIn(e['name'], names)
        digest, count = bct.check(self.root)
        self.assertGreater(count, 10)

    def test_bbox_inside_viewbox_and_measured_size(self):
        scale, pad = 32, 4
        for n, (w, h, tol) in EXPECTED_INK.items():
            cell = 13 if n in FOUR_ON_13 else 16
            t = (CLEAN / 'svg' / (n + '.svg')).read_text(encoding='ascii')
            t = t.replace(f'viewBox="0 0 {cell} {cell}"', f'viewBox="{-pad} {-pad} {cell + 2 * pad} {cell + 2 * pad}"')
            im = render.render_svg(t, (cell + 2 * pad) * scale, ink='#000000')
            bbox = im.getchannel('A').point(lambda v: 255 if v > 40 else 0).getbbox()
            self.assertIsNotNone(bbox, n)
            x0, y0, x1, y1 = [v / scale - pad for v in bbox]
            self.assertGreaterEqual(min(x0, y0), -0.02, f'{n}: ink leaves the viewBox')
            self.assertLessEqual(max(x1, y1), cell + 0.02, f'{n}: ink leaves the viewBox')
            self.assertAlmostEqual(x1 - x0, w, delta=tol, msg=f'{n} width')
            self.assertAlmostEqual(y1 - y0, h, delta=tol, msg=f'{n} height')
            # centred in the cell (the Explorer glyphs are centred in their cell; absolute offset is UNMEASURED)
            self.assertAlmostEqual((x0 + x1) / 2, cell / 2, delta=0.7, msg=f'{n} centre x')
            self.assertAlmostEqual((y0 + y1) / 2, cell / 2, delta=0.7, msg=f'{n} centre y')

    def test_stroke_width_budget(self):
        for n in EXPECTED_INK:
            t = (CLEAN / 'svg' / (n + '.svg')).read_text()
            widths = [float(v) for v in re.findall(r'stroke-width="([0-9.]+)"', t)]
            for wv in widths:
                self.assertGreaterEqual(wv, 0.5, n)
                self.assertLessEqual(wv, 1.6, n)
            if n not in COLORED:
                self.assertIn('currentColor', t, n)

    def test_contrast_budget(self):
        for e in self.mapping:
            if 'fill_light' not in e:
                continue
            n = e['name']
            need = CONTRAST_EXCEPT.get(n, MIN_CONTRAST)
            self.assertGreaterEqual(contrast(e['fill_light'], LIGHT_BG), need, f'{n} light ink')
            self.assertGreaterEqual(contrast(e['fill_dark'], DARK_BG), need, f'{n} dark ink')
        # coloured checkbox (measured): border on white; the filled box keeps >= 3:1 against white
        t = (CLEAN / 'svg' / 'checkbox-unchecked.svg').read_text()
        self.assertGreaterEqual(contrast('#626262', LIGHT_BG), MIN_CONTRAST)
        self.assertIn('#626262', t)
        self.assertGreaterEqual(contrast('#005FB8', LIGHT_BG), MIN_CONTRAST)
        self.assertIn('#005FB8', (CLEAN / 'svg' / 'checkbox-checked.svg').read_text())

    def test_every_svg_paints_something(self):
        for p in (self.root / 'svg').glob('*.svg'):
            im = render.render_svg(p.read_text(encoding='ascii'), 64, ink='#000000')
            self.assertGreater(sum(1 for v in im.getchannel('A').getdata() if v > 40), 8, p.name)


class D5CompareCLI(unittest.TestCase):
    def setUp(self):
        self.work = Path(self.enterContext(tempfile.TemporaryDirectory(prefix='d5-cli-')))
        self.refs = self.work / 'ref'
        self.svg = self.work / 'svg'
        self.out = self.work / 'out'
        for directory in (self.refs, self.svg, self.out):
            directory.mkdir()
        self.inventory = []

    def crop(self, iid, theme, state='marcada', box=(4, 4, 12, 12), mode=None):
        path = self.refs / f'{len(self.inventory)}.png'
        im = Image.new('RGB', (21, 21), 'white' if theme == 'light' else '#191919')
        if box:
            ImageDraw.Draw(im).rectangle(box, fill='black' if theme == 'light' else 'white')
        im.save(path)
        uid = f'{iid}|{state}|{theme}|100|fixture-{path.stem}'
        self.inventory.append(dict(id=iid, uid=uid, theme=theme, state=state, scale=100,
                                   file=path.name, sha256=sha256(path.read_bytes()).hexdigest(),
                                   extra={'mode': mode}))
        return uid

    def art(self, *names):
        for name in names:
            filename = name + '.svg'
            shutil.copyfile(CLEAN / 'svg' / filename, self.svg / filename)

    def invoke(self, *args):
        (self.refs / 'inventory.pass2.json').write_text(json.dumps(self.inventory))
        # Isolate only the input paths; use the CLI parser, real rasterizer and on-disk outputs.
        program = ('import sys; from pathlib import Path; from drivers import d5_compare as d; '
                   'd.REF, d.SVG_DIR = map(Path, sys.argv[1:3]); sys.exit(d.main(sys.argv[3:]))')
        return subprocess.run([sys.executable, '-c', program, str(self.refs), str(self.svg),
                               '--out', str(self.out), *args], cwd=TOOLS, capture_output=True,
                              text=True, timeout=60, check=False)

    def assert_failed(self, result, message):
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertIn(message, result.stderr)
        self.assertEqual(list(self.out.iterdir()), [], 'unexpected evidence')

    def test_unknown_filter_fails(self):
        self.assert_failed(self.invoke('--only', 'bogus'), 'bogus')

    def test_nav_unknown_filter_fails(self):
        self.assert_failed(self.invoke('--navpane', '--only', 'bogus'), 'bogus')

    def test_empty_inventory_fails(self):
        self.assert_failed(self.invoke('--only', 'minimize'), 'empty inventory')

    def test_nav_empty_inventory_fails(self):
        self.assert_failed(self.invoke('--navpane'), 'empty inventory')

    def test_selected_target_without_reference_fails(self):
        self.crop('unrelated', 'light')
        self.art('close')
        self.assert_failed(self.invoke('--only', 'close'), 'close')

    def test_missing_svg_fails(self):
        self.crop('caption/fechar/glyph', 'light', 'normal', mode='norm')
        self.crop('caption/fechar/glyph', 'dark', 'normal', mode='norm')
        self.assert_failed(self.invoke('--only', 'close'), 'close.svg')

    def test_partially_measured_target_fails(self):
        self.crop('caption/fechar/glyph', 'light', 'normal', mode='norm')
        self.crop('caption/fechar/glyph', 'dark', 'normal', box=None, mode='norm')
        self.art('close')
        self.assert_failed(self.invoke('--only', 'close'), 'dark')

    def test_nav_missing_svg_fails(self):
        for theme in ('light', 'dark'):
            self.crop('navpane/downloads/icone', theme)
        self.assert_failed(self.invoke('--navpane', '--only', 'downloads@16'), 'downloads@16.svg')

    def test_partially_measured_nav_target_fails(self):
        self.art('downloads@16')
        self.crop('navpane/downloads/icone', 'light')
        self.crop('navpane/downloads/icone', 'dark', box=None)
        self.assert_failed(self.invoke('--navpane', '--only', 'downloads@16'), 'dark')

    def test_nav_missing_expected_theme_fails(self):
        self.art('downloads@16')
        self.crop('navpane/downloads/icone', 'light')
        self.assert_failed(self.invoke('--navpane', '--only', 'downloads@16'), 'dark')

    def check_output(self, result, json_name, uids, *, sheets_per_case):
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        records = json.loads((self.out / json_name).read_text())
        self.assertEqual(len(records), len(uids))
        self.assertEqual(len(list((self.out / 'sheets').glob('*.png'))), len(uids) * sheets_per_case)
        expected = {json_name, 'sheets'} if sheets_per_case else {json_name}
        self.assertEqual({p.name for p in self.out.iterdir()}, expected)
        self.assertCountEqual([r.get('ref_uid') for r in records], uids)

    def checkbox_cases(self):
        self.art('checkbox-checked')
        return [self.crop(f'checkbox/{case}', theme) for case in ('cabecalho', 'detalhes')
                for theme in ('light', 'dark')]

    def test_checkbox_sheets_keep_header_and_row(self):
        uids = self.checkbox_cases()
        self.check_output(self.invoke('--only', 'checkbox-checked'), 'd5_results.json', uids,
                          sheets_per_case=2)

    def test_glyph_no_sheets(self):
        uids = self.checkbox_cases()
        self.check_output(self.invoke('--only', 'checkbox-checked', '--no-sheets'), 'd5_results.json', uids,
                          sheets_per_case=0)

    def test_nav_folder_sheets_keep_each_case(self):
        self.art('folder@16')
        # Perflogs light is a known gap, not an expected measurement.
        uids = [self.crop(f'navpane/{case}/icone', theme)
                for case in ('capturas-de-tela', 'source', 'publico', 'perflogs')
                for theme in ('light', 'dark') if (case, theme) != ('perflogs', 'light')]
        self.check_output(self.invoke('--navpane', '--only', 'folder@16'), 'd5_navpane16.json', uids,
                          sheets_per_case=1)

    def test_nav_no_sheets_filters_real_cases(self):
        self.art('downloads@16', 'desktop@16')
        uids = [self.crop('navpane/downloads/icone', theme) for theme in ('light', 'dark')]
        self.crop('navpane/area-de-trabalho/icone', 'light')
        self.check_output(self.invoke('--navpane', '--only', 'downloads@16', '--no-sheets'),
                          'd5_navpane16.json', uids, sheets_per_case=0)


if __name__ == '__main__':
    unittest.main()
