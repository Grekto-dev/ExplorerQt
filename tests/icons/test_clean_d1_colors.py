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
Light scheme (all sizes): the bottom lip (`edge`) of the yellow folders is a declared product deviation for the 3:1 gate (the reference reaches
1.2-1.5:1 on the light surfaces, docs/fidelity/icons-clean-d1.md): it is darkened, must itself reach 3:1 on the backgrounds it is for, and every
other region must equal the authored art (dE <= 1).  Dark scheme: NO deviation at all (the reference passes 3:1 with 6.4:1; the Folder Options pane
that is always light asks for the light artwork instead), so the shipped dark theme equals the authored art in every region, lip included.
Hidden folders: the measured opacity is 0.50; 0.50 reaches only 2.86:1 on the dark and 1.1:1 on the light surfaces, so the product draws
0.60 (dark) and 0.75 (light): compared with the plain folder composited at that opacity.
Coloured special folders (desktop, downloads, documents, videos, music, pictures): the shipped theme paints the AUTHORED art (the reference passes
3:1; only the bare 16 px emblems of downloads and music in the light scheme are darkened), so tab, tab_shadow, front and lip are compared with the
256 px VM crop in both schemes (the VM has no usable light crop of these at 256 px; dark/light art is identical).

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
HIDDEN_OPACITY = {'dark': 0.60, 'light': 0.75}      # product opacity of the hidden folder per scheme (measured 0.50), see the header
# regions of a coloured special folder that the emblem does not cover (front_c always holds the emblem; the film strip of videos holds front_tl/bl)
SPECIAL_REGIONS = ('tab', 'tab_shadow', 'front_tl', 'front_tr', 'front_bl', 'front_br', 'edge')
WHITE, BLUR_GREY = (255, 255, 255), (0xD9, 0xD9, 0xD9)


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def special_rows(rows):
    """The 256 px VM crops of the coloured special folders, once as measured (dark) and once as the LIGHT scheme's reference: the home views have
    no usable light crop at 256 px and the art is the same in both schemes, so the dark numbers judge the light theme too."""
    out = []
    for r in rows:
        if r['icon'] in SPECIAL and r['P'] == 256 and r['scheme'] == 'dark' and not r.get('proxy'):
            out.append(r)
            out.append({**r, 'scheme': 'light', 'id': r['id'].replace('/dark-', '/as-light-')})
    return out


class Fixture:
    special_rows = None
    special = None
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
    Fixture.special_rows = special_rows(Fixture.rows)
    Fixture.special = {(r['id'], r['source']): r for r in A.audit(Fixture.special_rows, out)}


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

    def test_special_folders_match_the_256_px_crop_in_both_schemes(self):
        """desktop, downloads, documents, videos (and music, pictures): tab, shadow, front corners and lip of the SHIPPED theme against the VM crop."""
        problems, checked = [], 0
        for r in self.FX.special_rows:
            label = shipped_label(r)
            res = self.FX.special.get((r['id'], label))
            self.assertIsNotNone(res, (r['id'], label))
            for region in SPECIAL_REGIONS:
                if region not in res['regions']:
                    continue
                checked += 1
                v = res['regions'][region]
                if v['dE'] > TOL[region]:
                    problems.append('%s %s %s dE %.2f (ours %s, ref %s) > %.1f' % (r['id'], label, region, v['dE'], v['ours'], v['ref'], TOL[region]))
        self.assertGreater(checked, 6 * 2 * 6)
        self.assertEqual(problems, [])

    def test_special_folders_are_not_recoloured_for_the_dark_scheme(self):
        """The dark shipped art IS the authored art (the review of 2026-11-24: product paints had moved them dE 18-51 from the reference)."""
        n = 0
        for r in self.FX.special_rows:
            if r['scheme'] != 'dark':
                continue
            src, shp = self.FX.special[(r['id'], 'source')], self.FX.special[(r['id'], 'shipped-dark')]
            for region, v in shp['regions'].items():
                self.assertLessEqual(A.delta_e(rgb(v['ours']), rgb(src['regions'][region]['ours'])), 1.0, (r['id'], region))
                n += 1
        self.assertGreater(n, 30)

    def test_scalable_edge_follows_the_user_picture(self):
        want = user_edge(self.FX)
        n = 0
        for r in self.FX.rows:
            if r['icon'] in PLAIN and r['scheme'] != 'light' and r['P'] >= 256 and 'edge' in r['regions']:
                for label in ('source', 'shipped-dark'):      # the dark theme keeps the user's lip (no product deviation any more)
                    got = rgb(self.FX.by_id[(r['id'], label)]['regions']['edge']['ours'])
                    self.assertLessEqual(A.delta_e(got, want), TOL['edge'], (r['id'], label))
                n += 1
        self.assertGreaterEqual(n, 6)

    def test_light_scheme_only_darkens_the_bottom_lip_for_the_3_to_1_gate(self):
        seen = 0
        for r in self.FX.rows:
            if r['scheme'] != 'light' or r['icon'] not in PLAIN + EMBLEM_YELLOW + ['shared-folder'] or r['P'] not in (16, 32, 48, 256):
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

    def test_dark_scheme_is_the_authored_art_in_every_region_lip_included(self):
        seen = 0
        for r in self.FX.rows:
            if r['scheme'] == 'light' or r['icon'] not in PLAIN + EMBLEM_YELLOW + ['shared-folder'] or r['P'] < 16:
                continue
            src, shp = self.FX.by_id.get((r['id'], 'source')), self.FX.by_id.get((r['id'], 'shipped-dark'))
            if src is None or shp is None:
                continue
            for region, v in shp['regions'].items():
                if region in src['regions']:
                    self.assertLessEqual(A.delta_e(rgb(v['ours']), rgb(src['regions'][region]['ours'])), 1.0, (r['id'], region))
            seen += 1
        self.assertGreater(seen, 40)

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
                alpha = HIDDEN_OPACITY[r['scheme']]
                for region in ('tab', 'front_tl', 'front_tr', 'front_br'):
                    if region in hid['regions'] and region in plain['regions']:
                        base = rgb(plain['regions'][region]['ours'])
                        want = tuple(round(alpha * c + (1 - alpha) * b) for c, b in zip(base, bg))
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
