#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Colour accuracy of the SHIPPED clean folder icons against the measured references (RED/GREEN for the 2026-11-23 report
"as imagens de pasta recriadas ficaram com as cores erradas").

What is compared: the theme that tools/icons/build_clean_theme.py generates from icons/clean (SVG + palette product_paint), i.e. what
the application renders, against the numbers in tools/icons/drivers/d1_color_reference.json (per-region median colours measured on the VM
crops and on the user's reference picture; numbers only, bound to the SHA-256 of each crop).  Region = fraction of the ink box, ours is
resampled to the reference ink box (alignment = ink box; it proves colour and proportion, not placement).

Declared tolerances (CIE76 dE; observed worst case in brackets):
  tab                       <= 2.5   [1.2]      the back panel
  tab_shadow (P >= 96)      <= 4.0   [3.0]      shadow of the front on the tab
  front_tl/tr/bl/br/c       <= 5.0   [4.7]      the diagonal gradient of the front panel (plain folders; folders with an emblem are
                                                compared on tab, tab_shadow, front_tl, front_tr only: the emblem covers the rest)
  edge, 16/32 px            <= 3.0   [0.6]      VM crops
  edge, scalable art        <= 3.0   [0.4]      against the user's picture (the VM crops disagree: dE 10-22; recorded in the doc)
Light scheme (all sizes) and dark scheme (scalable art only): the bottom lip (`edge`) is a declared product deviation for the 3:1 gate (it
is darkened: the light theme on white/greys, the dark theme because the Folder Options pane #F7F7F7 is always light); it is not compared
with the reference, but must itself reach 3:1 on the backgrounds it is for, and every other region must equal the authored art (dE <= 1).
Hidden folders are drawn at 0.75 instead of the measured 0.50 for the same gate: compared with the plain folder composited at 0.75.
Coloured special folders keep the old product paints (the reference does not reach 3:1 there); their tab error is capped at the value
measured on 2026-11-23, so it cannot grow.

The images are optional: without them the committed numbers are used (set D1_REQUIRE_REFS=1 to turn "images missing" into a failure and to
re-measure the captures).  Run:  /usr/bin/python3 -m unittest tests/icons/test_clean_d1_colors.py -v
"""
import json
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'icons' / 'drivers'))
sys.path.insert(0, str(REPO / 'tools' / 'icons'))

import d1_color_audit as A  # noqa: E402

PLAIN = ['folder', 'folder-empty', 'folder-open', 'folder-with-items']
EMBLEM_YELLOW = ['folder-zip', 'favorites', 'folder-contacts', 'folder-saved-games', 'folder-links', 'folder-searches']
SPECIAL = ['desktop', 'downloads', 'documents', 'pictures', 'music', 'videos']
FOUR = ('tab', 'tab_shadow', 'front_tl', 'front_tr')
TOL = {'tab': 2.5, 'tab_shadow': 4.0, 'front_tl': 5.0, 'front_tr': 5.0, 'front_c': 5.0, 'front_bl': 5.0, 'front_br': 5.0, 'edge': 3.0}
# tab error of the coloured special folders in the shipped theme on 2026-11-23 (product paints for 3:1, unchanged by the correction)
SPECIAL_SHIPPED_TAB_CAP = {('desktop', 'dark'): 22.5, ('downloads', 'dark'): 18.0, ('documents', 'dark'): 24.0, ('videos', 'dark'): 24.0}
WHITE, BLUR_GREY = (255, 255, 255), (0xD9, 0xD9, 0xD9)


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


class Fixture:
    rows = None
    audit = None
    theme_dir = None
    by_id = None


def setUpModule():
    Fixture.rows = A.expand_proxies(json.loads(A.REF_JSON.read_text())['rows'])
    Fixture.theme_dir = tempfile.mkdtemp(prefix='d1colors-')
    out = A.shipped_theme(Fixture.theme_dir + '/theme')
    Fixture.audit = A.audit(Fixture.rows, out)
    Fixture.by_id = {(r['id'], r['source']): r for r in Fixture.audit}


def tearDownModule():
    shutil.rmtree(Fixture.theme_dir, ignore_errors=True)


def shipped_label(r):
    return 'shipped-' + ('light' if r['scheme'] == 'light' else 'dark')


def regions_for(icon):
    if icon in PLAIN:
        return tuple(TOL)
    if icon == 'shared-folder':
        return ('tab', 'tab_shadow')
    if icon in EMBLEM_YELLOW:
        return FOUR
    return ('tab', 'tab_shadow')


def user_edge(fx=Fixture):
    row = next(r for r in fx.rows if r['scheme'] == 'user')
    return rgb(row['regions']['edge'])


class ReferenceNumbers(unittest.TestCase):
    def test_reference_table_is_complete_and_bound_to_crops(self):
        self.assertGreaterEqual(len(Fixture.rows), 100)
        for r in [r for r in Fixture.rows if not r.get('proxy')]:
            self.assertRegex(r['crop_sha256'], r'^[0-9a-f]{64}$', r['id'])
            self.assertIn('tab', r['regions'], r['id'])
        user = [r for r in Fixture.rows if r['scheme'] == 'user' and not r.get('proxy')]
        self.assertEqual(len(user), 1)
        self.assertEqual(user[0]['regions']['tab'], '#FCBD1A')
        self.assertEqual(user[0]['regions']['edge'], '#FCBD1A')
        sizes = {(r['icon'], r['scheme'], r['P']) for r in Fixture.rows}
        for scheme, size in (('dark', 16), ('dark', 32), ('dark', 48), ('dark', 96), ('dark', 256), ('light', 16), ('light', 32), ('light', 48),
                             ('light', 96), ('light', 256)):
            self.assertIn(('folder', scheme, size), sizes)
        for icon in ('folder-with-items', 'folder-hidden', 'folder-zip', 'desktop', 'downloads', 'documents', 'pictures', 'music', 'videos'):
            self.assertTrue({s for (i, sc, s) in sizes if i == icon and sc == 'dark'} >= {48, 256} or icon == 'folder-zip', icon)

    @unittest.skipUnless(A.REF.is_dir() and A.USER_REF.is_file(), 'reference captures not available (D1_REF_DIR)')
    def test_committed_numbers_are_what_the_captures_say(self):
        fresh = {r['id']: r for r in A.measure_all()}
        for r in [r for r in Fixture.rows if not r.get('proxy')]:
            self.assertIn(r['id'], fresh)
            self.assertEqual(fresh[r['id']]['crop_sha256'], r['crop_sha256'], r['id'])
            self.assertEqual(fresh[r['id']]['regions'], r['regions'], r['id'])

    def test_images_required_when_asked(self):
        if os.environ.get('D1_REQUIRE_REFS'):
            self.assertTrue(A.REF.is_dir() and A.USER_REF.is_file(), 'D1_REQUIRE_REFS=1 but the captures are missing')


class ShippedColours(unittest.TestCase):
    FX = Fixture    # the Qt suite (test_clean_d1_qt.py) re-runs these checks against pictures rendered by QtSvg

    def check_rows(self, icons, scheme_filter=None):
        problems, checked = [], 0
        for r in self.FX.rows:
            if r['icon'] not in icons or (scheme_filter and r['scheme'] not in scheme_filter):
                continue
            for label in ('source', shipped_label(r)):
                res = self.FX.by_id.get((r['id'], label))
                self.assertIsNotNone(res, (r['id'], label))
                for region in regions_for(r['icon']):
                    if region not in res['regions']:
                        continue
                    if region == 'tab_shadow' and r['P'] < 96:
                        continue
                    if region == 'edge':
                        if label == 'shipped-light' or (label == 'shipped-dark' and r['P'] >= 48):
                            continue        # declared 3:1 deviation, asserted below
                        if r['scheme'] != 'user' and r['P'] >= 48:
                            continue        # VM and user picture disagree here: the scalable art follows the user picture
                    v = res['regions'][region]
                    checked += 1
                    if v['dE'] > TOL[region]:
                        problems.append('%s %s %s dE %.2f (ours %s, ref %s) > %.1f' % (r['id'], label, region, v['dE'], v['ours'], v['ref'], TOL[region]))
        self.assertGreater(checked, 20 * len(icons) // 2, 'too few measurements: ' + ','.join(icons))
        return problems

    def test_plain_folders_match_the_reference_in_every_region(self):
        self.assertEqual(self.check_rows(PLAIN), [])

    def test_yellow_folders_with_an_emblem_match_on_the_uncovered_regions(self):
        self.assertEqual(self.check_rows(EMBLEM_YELLOW), [])

    def test_special_folders_match_on_the_tab_in_the_authored_art(self):
        problems = []
        for r in self.FX.rows:
            if r['icon'] in SPECIAL:
                res = self.FX.by_id[(r['id'], 'source')]
                for region in ('tab', 'tab_shadow'):
                    if region in res['regions'] and not (region == 'tab_shadow' and r['P'] < 96):
                        if res['regions'][region]['dE'] > TOL[region]:
                            problems.append((r['id'], region, res['regions'][region]['dE']))
        self.assertEqual(problems, [])

    def test_special_folder_product_paints_cannot_get_worse(self):
        for r in self.FX.rows:
            if r['icon'] in SPECIAL and r['P'] >= 48 and r['scheme'] != 'user':
                res = self.FX.by_id.get((r['id'], shipped_label(r)))
                cap = SPECIAL_SHIPPED_TAB_CAP.get((r['icon'], r['scheme']), TOL['tab'])
                self.assertLessEqual(res['regions']['tab']['dE'], cap, (r['id'], 'shipped'))

    def test_scalable_edge_follows_the_user_picture(self):
        want = user_edge(self.FX)
        n = 0
        for r in self.FX.rows:
            if r['icon'] in PLAIN and r['scheme'] != 'light' and r['P'] >= 256 and 'edge' in r['regions']:
                got = rgb(self.FX.by_id[(r['id'], 'source')]['regions']['edge']['ours'])
                self.assertLessEqual(A.delta_e(got, want), TOL['edge'], r['id'])
                n += 1
        self.assertGreaterEqual(n, 6)

    def test_light_scheme_only_darkens_the_bottom_lip_for_the_3_to_1_gate(self):
        seen = 0
        for r in self.FX.rows:
            if r['scheme'] != 'light' or r['icon'] not in PLAIN + EMBLEM_YELLOW + ['shared-folder'] or r['P'] not in (16, 32, 256):
                continue
            src, shp = self.FX.by_id[(r['id'], 'source')], self.FX.by_id[(r['id'], 'shipped-light')]
            for region, v in shp['regions'].items():
                if region == 'edge':
                    ours = rgb(v['ours'])
                    for bg in (WHITE, BLUR_GREY):
                        self.assertGreaterEqual(A.contrast(ours, bg), 3.0, (r['id'], 'lip vs', bg))
                    self.assertLess(A.luminance(ours), A.luminance(rgb(src['regions']['edge']['ours'])), r['id'])
                elif region in src['regions']:
                    self.assertLessEqual(A.delta_e(rgb(v['ours']), rgb(src['regions'][region]['ours'])), 1.0, (r['id'], region))
            seen += 1
        self.assertGreater(seen, 10)

    def test_dark_scheme_lip_is_darkened_only_in_the_scalable_art_for_the_light_options_pane(self):
        seen = 0
        for r in self.FX.rows:
            if r['scheme'] == 'light' or r['icon'] not in PLAIN + EMBLEM_YELLOW or r['P'] < 48 or r['icon'] == 'folder-zip':
                continue
            src, shp = self.FX.by_id[(r['id'], 'source')], self.FX.by_id[(r['id'], 'shipped-dark')]
            if 'edge' not in shp['regions'] or r['P'] not in (48, 96, 256, 344):
                continue
            lip = rgb(shp['regions']['edge']['ours'])
            if r['P'] >= 256:   # below that the sampled lip pixel is antialiased with the front panel
                self.assertGreaterEqual(A.contrast(lip, (0xF7, 0xF7, 0xF7)), 3.0, (r['id'], 'lip vs the light Options pane'))
            self.assertLess(A.luminance(lip), A.luminance(rgb(src['regions']['edge']['ours'])), r['id'])
            for region, v in shp['regions'].items():
                if region != 'edge' and region in src['regions']:
                    self.assertLessEqual(A.delta_e(rgb(v['ours']), rgb(src['regions'][region]['ours'])), 1.0, (r['id'], region))
            seen += 1
        self.assertGreater(seen, 6)

    def test_hidden_folder_is_the_plain_folder_at_the_declared_opacity(self):
        seen = 0
        for r in self.FX.rows:
            if r['icon'] != 'folder-hidden' or r['scheme'] == 'user':
                continue
            plain_id = r['id'].replace('/folder-hidden/', '/folder/')
            for label in ('shipped-light' if r['scheme'] == 'light' else 'shipped-dark',):
                hid, plain = self.FX.by_id[(r['id'], label)], self.FX.by_id.get((plain_id, 'source'))
                if plain is None:
                    continue
                bg = A.BG[r['scheme']]
                for region in ('tab', 'front_tl', 'front_tr', 'front_br'):
                    if region in hid['regions'] and region in plain['regions']:
                        base = rgb(plain['regions'][region]['ours'])
                        want = tuple(round(0.75 * c + 0.25 * b) for c, b in zip(base, bg))
                        self.assertLessEqual(A.delta_e(rgb(hid['regions'][region]['ours']), want), 4.0, (r['id'], label, region))
                        seen += 1
        self.assertGreater(seen, 15)


class RedGreen(unittest.TestCase):
    """The audit must reject the product paints that shipped in 36a0bf7 (brown tab, washed-out front)."""

    def test_old_palette_is_rejected(self):
        old = json.loads((Path(__file__).parent / 'fixtures' / 'd1_folder_product_paint_36a0bf7.json').read_text())['rules']
        root = Path(Fixture.theme_dir) / 'mutant'
        root.mkdir()
        src = REPO / 'icons' / 'clean'
        for name in ('mapping.json', 'svg'):
            os.symlink(src / name, root / name)
        palette = json.loads((src / 'palette.json').read_text())
        palette['product_paint'] = [r for r in palette['product_paint'] if not set(r['names']) & {'folder', 'folder-hidden'}] + old
        (root / 'palette.json').write_text(json.dumps(palette))
        out = A.shipped_theme(Fixture.theme_dir + '/mutant-theme', root)
        rows = [r for r in Fixture.rows if r['icon'] == 'folder' and r['P'] >= 48 and r['scheme'] in ('dark', 'light')]
        results = A.audit(rows, out, only={'folder'})
        worst = {}
        for res in results:
            if res['source'].startswith('shipped'):
                for region, v in res['regions'].items():
                    worst[(res['scheme'], region)] = max(worst.get((res['scheme'], region), 0), v['dE'])
        for scheme in ('dark', 'light'):
            self.assertGreater(worst[(scheme, 'tab')], 20 * 1.0, 'brown tab must be far outside the %.1f tolerance' % TOL['tab'])
        self.assertGreater(worst[('dark', 'front_br')], 20, 'washed-out dark front must be rejected')


if __name__ == '__main__':
    unittest.main()
