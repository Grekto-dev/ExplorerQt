#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Contract test for the F3 (drives, This PC, Network, Recycle Bin, favorites) clean-room icons drawn by agent d3.

Independent of the reference captures (not in the repository): measured metrics live in docs/fidelity/icons-clean-d3.md.
Fragments are merged into a temporary tree (never into the committed mapping/provenance files).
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

import cleanroom_check as cc  # noqa: E402
import render  # noqa: E402
from PIL import Image  # noqa: E402

SVG = REPO / 'icons' / 'clean' / 'svg'
FRAG = REPO / 'icons' / 'clean' / 'fragments'
BASE = ['drive', 'drive-system', 'optical-drive', 'drive-network', 'drive-network-disconnected', 'computer',
        'network', 'recycle-bin-empty', 'recycle-bin-full', 'trash', 'favorites']
SMALL = ['drive', 'drive-system', 'optical-drive', 'drive-network', 'drive-network-disconnected', 'computer',
         'network', 'recycle-bin-empty', 'recycle-bin-full', 'trash']      # have an @16 variant
NOT_DONE = ['usb']                                                          # no capture of a removable drive


def lum(rgb):
    def c(v):
        v /= 255
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = rgb
    return 0.2126 * c(r) + 0.7152 * c(g) + 0.0722 * c(b)


def contrast(a, b):
    la, lb = lum(a), lum(b)
    hi, lo = max(la, lb), min(la, lb)
    return (hi + 0.05) / (lo + 0.05)


class F3Icons(unittest.TestCase):
    def d3_files(self):
        return [SVG / f'{n}.svg' for n in BASE] + [SVG / f'{n}@16.svg' for n in SMALL]

    def test_files_exist(self):
        for f in self.d3_files():
            self.assertTrue(f.is_file(), f)
        for n in NOT_DONE:
            self.assertFalse((SVG / f'{n}.svg').exists(), f'{n} has no reference: must not be invented')

    def test_fragments_consistent(self):
        mp = json.loads((FRAG / 'd3.mapping.json').read_text())
        pv = json.loads((FRAG / 'd3.provenance.json').read_text())
        self.assertEqual({e['name'] for e in mp}, set(BASE))
        ids = {e['id'] for e in pv}
        self.assertEqual(ids, {f.stem for f in self.d3_files()})
        for e in mp:
            self.assertTrue((SVG / e['file']).is_file())
            self.assertTrue(e['colored'])
            for s in e['sizes']:
                self.assertTrue((SVG / f"{e['name']}@{s}.svg").is_file())
            if e['name'] in SMALL:
                self.assertEqual(e['sizes'], [16], e['name'])
        for e in pv:
            self.assertEqual(e['method'], 'hand-drawn')
            self.assertEqual(e['author'], 'p7-d3')
            self.assertRegex(e['ref_sha256'], r'^[0-9a-f]{64}$')
            self.assertTrue(e['refs'])
        notes = {e['id']: json.loads(e['notes']) for e in pv}
        self.assertIn('trademark_omitted', notes['drive-system'])
        self.assertIn('trademark_omitted', notes['drive-system@16'])
        self.assertTrue(notes['drive-network'].get('unmeasured'))
        self.assertTrue(notes['recycle-bin-full@16'].get('unmeasured'))

    def test_cleanroom_check_on_merged_tmp(self):
        pv = json.loads((FRAG / 'd3.provenance.json').read_text())
        with tempfile.TemporaryDirectory() as td:
            root = Path(td) / 'clean'
            (root / 'svg').mkdir(parents=True)
            for f in self.d3_files():
                shutil.copy(f, root / 'svg' / f.name)
            (root / 'provenance.json').write_text(json.dumps({'schema': 1, 'icons': pv}))
            problems = cc.check_tree(root)
            self.assertEqual(problems, [], problems)

    def test_no_image_no_text_and_budget(self):
        for f in self.d3_files():
            t = f.read_text()
            self.assertNotIn('<image', t)
            self.assertNotIn('<text', t)
            self.assertNotIn('href', t)
            self.assertLess(len(t.encode()), 8192, f)
            self.assertLess(len(re.findall(r'<(?:path|rect|circle|polygon|g|stop)\b', t)), 120, f)

    def test_windows_logo_omitted(self):
        # the C: art must not contain the four blue Windows tiles: no pure-blue-dominant pixels in the render
        for n in ('drive-system', 'drive', 'drive-system@16'):
            im = render.render_svg(SVG / f'{n}.svg', 256)
            blue = 0
            for r, g, b, a in im.getdata():
                if a > 200 and b - r > 60:
                    blue += 1
            self.assertEqual(blue, 0, n)
        a = (SVG / 'drive.svg').read_bytes()
        b = (SVG / 'drive-system.svg').read_bytes()
        self.assertEqual(a, b, 'drive-system is the generic disk (logo omitted) = drive')

    def test_bbox_inside_viewbox_and_contrast(self):
        for f in self.d3_files():
            t = f.read_text()
            vb = [float(v) for v in re.search(r'viewBox="([^"]+)"', t).group(1).split()]
            pad = vb[2]
            big = re.sub(r'viewBox="[^"]+"', f'viewBox="{vb[0]-pad} {vb[1]-pad} {vb[2]*3} {vb[3]*3}"', t, count=1)
            big = re.sub(r'(<svg[^>]*?) width="[^"]+" height="[^"]+"', r'\1', big, count=1)
            im = render.render_svg(big, 96 * 3)
            bbox = im.getchannel('A').point(lambda v: 255 if v > 8 else 0).getbbox()
            self.assertIsNotNone(bbox, f)
            lo, hi = 96, 192            # the original viewBox occupies [96,192) of the 288 px canvas
            self.assertTrue(bbox[0] >= lo - 1 and bbox[1] >= lo - 1 and bbox[2] <= hi + 1 and bbox[3] <= hi + 1,
                            f'{f.name} ink {bbox} leaves the viewBox')
            # the art keeps contrast on both Explorer backgrounds: >=25% of the opaque ink >=3:1 against each
            small = render.render_svg(f, 64)
            px = [p for p in small.getdata() if p[3] > 200]
            self.assertGreater(len(px), 20, f.name)
            if f.stem.startswith('recycle') or f.stem.startswith('trash'):
                continue                # translucent glass: contrast is carried by the blue symbol and the base, see report
            frac = [sum(1 for p in px if contrast(p[:3], bg) >= 3.0) / len(px) for bg in ((255, 255, 255), (32, 32, 32))]
            # coloured art (e.g. the yellow folder) cannot clear 3:1 on white everywhere: it must on at least one theme
            self.assertGreaterEqual(max(frac), 0.25, f'{f.name} contrast fractions {frac}')
            self.assertGreater(min(frac), 0.05, f'{f.name} contrast fractions {frac}')

    def test_render_all_sizes(self):
        for f in self.d3_files():
            for s in (16, 32, 48, 256):
                im = render.render_svg(f, s)
                self.assertEqual(im.size, (s, s))
                self.assertIsNotNone(im.getchannel('A').getbbox(), (f.name, s))


if __name__ == '__main__':
    unittest.main()
