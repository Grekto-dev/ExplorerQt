#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""p7-d6 contract tests: hand-drawn F6 glyphs (modern context menu, bar menus, special command bars, dialogs).

Does not depend on the reference captures (they are not in the repository); the numbers below are measurements
written down in docs/fidelity/icons-clean-d6.md.  Metrics (SSIM/IoU/dE) live only in that report.
Works on the d6 branch and on the merged tree (the mapping is rebuilt in a temporary directory from the fragment).
"""
import contextlib
import hashlib
import io
import json
import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from PIL import Image, ImageDraw

REPO = Path(__file__).resolve().parents[2]
TOOLS = REPO / 'tools' / 'icons'
sys.path.insert(0, str(TOOLS))

import build_clean_theme as bct  # noqa: E402
import cleanroom_check as cc  # noqa: E402
import render  # noqa: E402
sys.path.insert(0, str(TOOLS / 'drivers'))
import d6_compare as d6  # noqa: E402
import d6_fragments as fragments  # noqa: E402

CLEAN = REPO / 'icons' / 'clean'
FRAG_MAP = CLEAN / 'fragments' / 'd6.mapping.json'
FRAG_PROV = CLEAN / 'fragments' / 'd6.provenance.json'

# measured ink bounding boxes (px at 100 %) of the reference glyphs: crop size minus the 4 px margin, see the report
EXPECTED_INK = {
    'open-in-new-tab': (14, 14), 'open-in-new-window': (14, 14), 'show-more-options': (14, 14), 'pin-to-quick-access': (16, 16),
    'compress-to-zip': (16, 14), 'copy-as-path': (16, 12), 'properties': (16, 16), 'terminal': (16, 12), 'open-with': (15, 15),
    'send-to-phone': (8, 14), 'open-file-location': (16, 14), 'add-to-favorites': (16, 16), 'extract-all': (16, 15),
    'ai-actions': (16, 16), 'set-as-wallpaper': (16, 14), 'rotate-right': (14, 14), 'rotate-left': (14, 14), 'group-by': (14, 14),
    'view-extra-large-icons': (14, 14), 'menu-view-large-icons': (12, 12), 'view-medium-icons': (10, 12), 'view-small-icons': (14, 14),
    'view-list': (16, 10), 'menu-view-details': (16, 10), 'view-tiles': (16, 12), 'view-content': (14, 14), 'panel-preview': (16, 12),
    'panel-nav': (16, 12), 'view-compact': (16, 16), 'show-item-checkboxes': (16, 15), 'show-file-extensions': (12, 16),
    'show-hidden-items': (16, 10), 'select-all': (16, 16), 'select-none': (14, 14), 'invert-selection': (16, 16), 'settings': (16, 16),
    'radio-bullet': (6, 6), 'menu-check': (10, 7), 'menu-chevron-right': (6, 10), 'recycle-restore-all': (14, 16),
    'recycle-restore-selected': (15, 16), 'eject': (14, 14), 'recycle-empty': (16, 16), 'dialog-warning': (28, 28),
    'dialog-file-delete': (32, 36),
}
INK_TOL = 1.0
FIXED = {'terminal', 'dialog-warning', 'dialog-file-delete'}               # fixed hex colours, no theme variant
PHONE = {'send-to-phone'}                                                   # outline #636363 (light) / #8BD3E4 (dark)
MONO = {'properties', 'open-file-location', 'menu-view-large-icons', 'view-extra-large-icons', 'view-medium-icons', 'view-small-icons',
        'view-list', 'menu-view-details', 'view-tiles', 'view-content', 'show-hidden-items', 'select-none', 'radio-bullet',
        'menu-check', 'menu-chevron-right', 'recycle-empty'}
TWO_TONE = set(EXPECTED_INK) - FIXED - PHONE - MONO                         # ink + accent, with a .dark.svg
VIEWBOX = {n: '0 0 16 16' for n in EXPECTED_INK}
VIEWBOX.update({'dialog-warning': '0 0 32 32', 'dialog-file-delete': '0 0 36 36'})
LIGHT_BG, DARK_BG = '#FFFFFF', '#202020'
MIN_CONTRAST = 3.0
ACCENT_ONLY = {'eject', 'add-to-favorites', 'recycle-restore-selected'}   # drawn only in the accent colour
EDGE_TOL = 0.1   # anti-aliasing threshold when measuring the box of round caps against the viewBox


def lum(hex_):
    r, g, b = [int(hex_[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    f = lambda c: c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4
    return 0.2126 * f(r) + 0.7152 * f(g) + 0.0722 * f(b)


def contrast(a, b):
    la, lb = sorted((lum(a), lum(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


def svg_files(n):
    out = [n + '.svg']
    if n in TWO_TONE or n in PHONE:
        out.append(n + '.dark.svg')
    return out


class D6Tests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.mapping = json.loads(FRAG_MAP.read_text())
        cls.prov = json.loads(FRAG_PROV.read_text())
        cls.tmpdir = Path(tempfile.mkdtemp(prefix='d6-test-'))
        cls.root = cls.tmpdir / 'clean'
        (cls.root / 'svg').mkdir(parents=True)
        for e in cls.mapping:
            for fn in svg_files(e['name']):
                shutil.copy(CLEAN / 'svg' / fn, cls.root / 'svg' / fn)
        (cls.root / 'provenance.json').write_text(json.dumps({'schema': 1, 'icons': cls.prov}))
        base = json.loads((CLEAN / 'mapping.json').read_text())
        by = {}
        for e in base['icons']:   # only this agent's files exist in the temporary tree: everything else falls back
            e = dict(e)
            e.update(file='', sizes=[], colored=False)
            by[e['name']] = e
        for e in cls.mapping:
            cur = by.get(e['name'])
            if cur is None:
                cur = {'name': e['name'], 'family': 'F6', 'category': 'action', 'context': 'actions', 'aliases': [], 'colored': False,
                       'sizes': [], 'file': '', 'fluent_fallback': False}
            cur = dict(cur)
            cur.update({k: v for k, v in e.items() if k in ('file', 'sizes', 'colored', 'fill_light', 'fill_dark', 'family', 'category', 'context')})
            cur['aliases'] = sorted(set(cur.get('aliases', [])) | set(e.get('aliases', [])))
            by[e['name']] = cur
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
            self.assertEqual(e['sizes'], [])
            for fn in svg_files(n):
                self.assertTrue((CLEAN / 'svg' / fn).is_file(), fn)
            self.assertEqual((CLEAN / 'svg' / (n + '.dark.svg')).is_file(), n in TWO_TONE or n in PHONE, n)
            self.assertEqual(sorted(CLEAN.joinpath('svg').glob(n + '@*.svg')), [], 'no size variants: the menus use one 16 px art')
            self.assertEqual(e['colored'], n not in MONO, n)
        ids = {p['id'] for p in self.prov}
        want = set(names) | {n + '.dark' for n in TWO_TONE | PHONE}
        self.assertEqual(ids, want)
        for p in self.prov:
            self.assertRegex(p['ref_sha256'], r'^[0-9a-f]{64}$')
            self.assertEqual(p['method'], 'hand-drawn')
            self.assertEqual(p['author'], 'p7-d6')
            self.assertTrue(p['refs'])
            self.assertIsInstance(p['notes'], str)
            json.loads(p['notes'])

    def test_new_names_are_flagged(self):
        for e in self.mapping:
            if e.get('new'):
                self.assertEqual(e['family'], 'F6')
        flagged = {e['name'] for e in self.mapping if e.get('new')}
        for n in ('open-in-new-tab', 'terminal', 'dialog-warning', 'recycle-empty', 'menu-chevron-right'):
            self.assertIn(n, flagged)
        by = {e['name']: e for e in self.mapping}
        self.assertEqual(by['pin-to-quick-access']['aliases'], ['pin-to-start'])
        self.assertEqual(by['dialog-warning']['context'], 'status')

    def test_trademark_omitted_recorded(self):
        notes = {p['id']: json.loads(p['notes']) for p in self.prov}
        self.assertIn('trademark_omitted', notes['terminal'])

    def test_terminal_has_no_segmented_title_bar(self):
        im = render.render_svg(self.root / 'svg' / 'terminal.svg', 160)
        row = [im.getpixel((x, 27)) for x in (35, 80, 125)]
        self.assertEqual(len(set(row)), 1, row)
        self.assertEqual(row[0][3], 255, 'the prompt still has a visible window')

    def test_variant_provenance_declares_its_primary_reference(self):
        by_id = {p['id']: p for p in self.prov}
        for name in sorted(TWO_TONE | PHONE):
            for theme, suffix in [('light', ''), ('dark', '.dark')]:
                with self.subTest(icon=name, theme=theme):
                    entry = by_id[name + suffix]
                    notes = json.loads(entry['notes'])
                    source = 'dark' if theme == 'light' and name in {
                        'eject', 'recycle-restore-all', 'recycle-restore-selected',
                    } else theme
                    self.assertEqual(notes['variant_theme'], theme)
                    self.assertEqual(notes['reference_theme'], source)
                    self.assertEqual(notes['primary_ref_uid'], entry['refs'][0])
                    self.assertEqual(entry['refs'][0].split('|')[2], source)
                    self.assertEqual(notes.get('derived_from_theme'), source if source != theme else None)

    def test_cleanroom_check_on_merged_tmp(self):
        self.assertEqual(cc.check_tree(self.root), [])

    def test_no_image_or_external_refs(self):
        for p in (self.root / 'svg').glob('*.svg'):
            t = p.read_text(encoding='ascii')
            self.assertNotRegex(t, r'<image|href|<text|<style|<script', p.name)
            n = p.name.split('.')[0]
            self.assertIn('viewBox="%s"' % VIEWBOX[n], t, p.name)
            ids = re.findall(r'\bid="([^"]+)"', t)
            self.assertEqual(len(ids), len(set(ids)), p.name)

    def test_theme_builds(self):
        out = self.tmpdir / 'theme'
        bct.build(out, self.root)
        names = json.loads((out / 'clean-names.json').read_text())
        for e in self.mapping:
            self.assertIn(e['name'], names)
        self.assertIn('pin-to-start', names)
        digest, count = bct.check(self.root)
        self.assertGreater(count, 40)

    def test_dark_variant_differs_only_in_the_accent(self):
        for n in TWO_TONE:
            light = (CLEAN / 'svg' / f'{n}.svg').read_text()
            dark = (CLEAN / 'svg' / f'{n}.dark.svg').read_text()
            self.assertIn('#0078D4', light, n)
            self.assertIn('#4CC2FF', dark, n)
            self.assertEqual(light.replace('#0078D4', '#4CC2FF'), dark, n)
        for n in PHONE:
            light = (CLEAN / 'svg' / f'{n}.svg').read_text()
            dark = (CLEAN / 'svg' / f'{n}.dark.svg').read_text()
            self.assertEqual(light.replace('#636363', '#8BD3E4'), dark, n)
        for n in MONO | FIXED:
            self.assertFalse((CLEAN / 'svg' / f'{n}.dark.svg').exists(), n)
            self.assertNotIn('#0078D4', (CLEAN / 'svg' / f'{n}.svg').read_text(), n)

    def test_monochrome_follow_the_theme_ink(self):
        for n in MONO | TWO_TONE | PHONE:
            t = (CLEAN / 'svg' / f'{n}.svg').read_text()
            if n in PHONE or n in ACCENT_ONLY:
                continue
            self.assertIn('currentColor', t, n)

    def test_bbox_inside_viewbox_and_measured_size(self):
        scale, pad = 32, 4
        for n, (w, h) in EXPECTED_INK.items():
            for fn in svg_files(n):
                S = int(VIEWBOX[n].split()[2])
                t = (CLEAN / 'svg' / fn).read_text(encoding='ascii').replace(
                    'viewBox="%s"' % VIEWBOX[n], 'viewBox="%d %d %d %d"' % (-pad, -pad, S + 2 * pad, S + 2 * pad))
                im = render.render_svg(t, (S + 2 * pad) * scale, ink='#000000')
                bbox = im.getchannel('A').point(lambda v: 255 if v > 40 else 0).getbbox()
                self.assertIsNotNone(bbox, fn)
                x0, y0, x1, y1 = [v / scale - pad for v in bbox]
                self.assertGreaterEqual(min(x0, y0), -EDGE_TOL, f'{fn}: ink leaves the viewBox')
                self.assertLessEqual(max(x1, y1), S + EDGE_TOL, f'{fn}: ink leaves the viewBox')
                self.assertAlmostEqual(x1 - x0, w, delta=INK_TOL, msg=f'{fn} width')
                self.assertAlmostEqual(y1 - y0, h, delta=INK_TOL, msg=f'{fn} height')
                # glyphs are centred in their cell (offset inside the Explorer cell itself is UNMEASURED)
                self.assertAlmostEqual((x0 + x1) / 2, S / 2, delta=0.7, msg=f'{fn} centre x')
                self.assertAlmostEqual((y0 + y1) / 2, S / 2, delta=0.7, msg=f'{fn} centre y')

    def test_stroke_width_budget(self):
        for n in EXPECTED_INK:
            t = (CLEAN / 'svg' / f'{n}.svg').read_text()
            widths = [float(v) for v in re.findall(r'stroke-width="([0-9.]+)"', t)]
            for w in widths:
                self.assertGreaterEqual(w, 0.74, n)
                self.assertLessEqual(w, 3.5 if n in FIXED else 1.5, n)

    def test_contrast_budget(self):
        for e in self.mapping:
            if 'fill_light' not in e:
                continue
            n = e['name']
            self.assertGreaterEqual(contrast(e['fill_light'], LIGHT_BG), MIN_CONTRAST, f'{n} light ink')
            self.assertGreaterEqual(contrast(e['fill_dark'], DARK_BG), MIN_CONTRAST, f'{n} dark ink')
        self.assertGreaterEqual(contrast('#0078D4', LIGHT_BG), MIN_CONTRAST)
        self.assertGreaterEqual(contrast('#4CC2FF', DARK_BG), MIN_CONTRAST)
        self.assertGreaterEqual(contrast('#8BD3E4', DARK_BG), MIN_CONTRAST)
        self.assertGreaterEqual(contrast('#636363', LIGHT_BG), MIN_CONTRAST)

    def test_every_svg_paints_something(self):
        for p in (self.root / 'svg').glob('*.svg'):
            im = render.render_svg(p.read_text(encoding='ascii'), 64, ink='#000000')
            self.assertGreater(sum(1 for v in im.getchannel('A').getdata() if v > 40), 20, p.name)


class D6DriverTests(unittest.TestCase):
    def setUp(self):
        base = tempfile.TemporaryDirectory(prefix='d6-driver-')
        self.addCleanup(base.cleanup)
        self.root = Path(base.name)
        self.svg = self.root / 'svg'
        self.svg.mkdir()
        for name in ('open-in-new-tab', 'open-in-new-window', 'group-by'):
            for filename in svg_files(name):
                shutil.copy(CLEAN / 'svg' / filename, self.svg / filename)
        self.specs = {
            'open-in-new-tab': [('tab', 'dark'), ('tab', 'light')],
            'open-in-new-window': [('window', 'dark')],
            'group-by': [('group', 'dark'), ('group', 'light')],
        }
        self.refs = [self.crop('tab', theme) for theme in ('dark', 'light')]
        self.refs += [self.crop('window', 'dark'), self.crop('group', 'dark'), self.crop('group', 'light')]

    def crop(self, rid, theme):
        file = f'{rid}-{theme}.png'
        path = self.root / file
        image = Image.new('RGB', (24, 24), '#222222' if theme == 'dark' else '#ffffff')
        ImageDraw.Draw(image).rectangle((5, 5, 18, 18), outline='#aaaaaa' if theme == 'dark' else '#555555')
        image.save(path)
        return dict(id=rid, uid=f'{rid}|{theme}', theme=theme, file=file, scale=100,
                    sha256=hashlib.sha256(path.read_bytes()).hexdigest(), crop_box_in_full=[0, 0, 24, 24])

    def run_driver(self, selection, specs=None, *flags):
        (self.root / 'inventory.pass2.json').write_text(json.dumps(self.refs))
        out = self.root / 'out'
        log = io.StringIO()
        with patch.multiple(d6, REF=self.root, SVG_DIR=self.svg, _inv=None,
                            SPECS=self.specs if specs is None else specs):
            with contextlib.redirect_stdout(log), contextlib.redirect_stderr(log):
                try:
                    status = d6.main(['--only', selection, '--out', str(out), *flags]) or 0
                except SystemExit as e:
                    status = e.code
        result = out / 'd6_results.json'
        rows = json.loads(result.read_text()) if result.exists() else []
        return status, log.getvalue(), rows

    def assert_failed(self, selection, token, specs=None):
        status, log, rows = self.run_driver(selection, specs)
        self.assertNotEqual(status, 0, log)
        self.assertIn(token, log)
        return rows

    def test_rejects_typo_even_with_a_valid_name(self):
        self.assert_failed('open-in-new-tab,open-in-new-tba', 'open-in-new-tba')

    def test_rejects_missing_required_dark_svg_instead_of_using_light(self):
        (self.svg / 'open-in-new-tab.dark.svg').unlink()
        rows = self.assert_failed('open-in-new-tab', 'open-in-new-tab.dark.svg')
        self.assertTrue(any(r['theme'] == 'dark' and 'error' in r for r in rows))

    def test_rejects_empty_inventory(self):
        self.refs = []
        self.assert_failed('open-in-new-tab', 'inventory')

    def test_rejects_zero_comparisons(self):
        self.assert_failed('open-in-new-tab', 'open-in-new-tab', {'open-in-new-tab': []})

    def test_rejects_all_failed_comparisons(self):
        (self.root / 'tab-dark.png').unlink()
        (self.root / 'tab-light.png').unlink()
        rows = self.assert_failed('open-in-new-tab', 'ERROR')
        self.assertEqual(len(rows), 2)
        self.assertTrue(all('error' in r for r in rows))

    def test_rejects_partial_target_coverage(self):
        (self.root / 'group-dark.png').unlink()
        (self.root / 'group-light.png').unlink()
        rows = self.assert_failed('open-in-new-tab,group-by', 'group-by')
        self.assertTrue(any(r['icon'] == 'open-in-new-tab' and 'aligned' in r for r in rows))

    def test_rejects_partial_theme_coverage(self):
        self.refs = [r for r in self.refs if r['uid'] != 'tab|light']
        rows = self.assert_failed('open-in-new-tab', 'light')
        self.assertTrue(any(r['theme'] == 'dark' and 'aligned' in r for r in rows))

    def test_rejects_undeclared_missing_theme_in_specs(self):
        self.assert_failed('open-in-new-window', 'light')

    def test_rejects_partial_reference_coverage_within_theme(self):
        self.specs['open-in-new-tab'].append(('tab-alternate', 'dark'))
        rows = self.assert_failed('open-in-new-tab', 'tab-alternate')
        self.assertEqual(sum('aligned' in r for r in rows), 2)

    def test_explicitly_derived_theme_without_capture_is_not_an_error(self):
        # Ejetar não foi capturado no claro; a variante existe por derivação.
        shutil.copy(CLEAN / 'svg' / 'eject.svg', self.svg / 'eject.svg')
        shutil.copy(CLEAN / 'svg' / 'eject.dark.svg', self.svg / 'eject.dark.svg')
        status, log, rows = self.run_driver('eject', {'eject': [('window', 'dark')]})
        self.assertEqual(status, 0, log)
        self.assertEqual([(r['theme'], 'aligned' in r) for r in rows], [('dark', True)])

    def test_rejects_missing_base_svg_even_for_derived_light_theme(self):
        shutil.copy(CLEAN / 'svg' / 'eject.dark.svg', self.svg / 'eject.dark.svg')
        self.assert_failed('eject', 'eject.svg', {'eject': [('window', 'dark')]})

    def test_rejects_ref_hash_from_a_different_crop(self):
        self.refs[1]['sha256'] = self.refs[0]['sha256']  # valid hash, wrong UID and bytes
        self.assert_failed('open-in-new-tab', 'SHA-256 mismatch')

    def test_no_sheets_still_measures_both_modes(self):
        status, log, rows = self.run_driver('open-in-new-tab', None, '--no-sheets')
        self.assertEqual(status, 0, log)
        self.assertEqual(len(rows), 2)
        self.assertTrue(all({'aligned', 'placed'} <= row.keys() for row in rows))
        self.assertFalse((self.root / 'out' / 'sheets').exists())

    def provenance_for(self, name, refs):
        (self.root / 'inventory.pass2.json').write_text(json.dumps(self.refs))
        with (patch.multiple(d6, REF=self.root, _inv=None, SPECS={name: refs}),
              patch.object(fragments, 'FRAG', self.root),
              patch.object(fragments.B, 'G', {name: fragments.B.G[name]}),
              contextlib.redirect_stdout(io.StringIO())):
            fragments.main()
        return json.loads((self.root / 'd6.provenance.json').read_text())

    def test_provenance_hash_and_uid_are_selected_together(self):
        name = 'open-in-new-tab'
        entries = self.provenance_for(name, self.specs[name])
        for entry, theme in zip(entries, ('light', 'dark'), strict=True):
            self.assertEqual(entry['ref_sha256'], hashlib.sha256((self.root / f'tab-{theme}.png').read_bytes()).hexdigest())
            self.assertEqual(entry['refs'][0], f'tab|{theme}')

    def test_provenance_prefers_light_capture_over_derivation(self):
        light, _ = self.provenance_for('eject', [('tab', 'dark'), ('tab', 'light')])
        self.assertEqual(light['refs'][0], 'tab|light')
        self.assertNotIn('derived_from_theme', json.loads(light['notes']))


if __name__ == '__main__':
    unittest.main()
