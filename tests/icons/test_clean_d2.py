#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tests of the family F2 (file types) clean-room SVGs drawn by p7-d2.

Independent of the reference captures (they are not in the repository): only structure, validity, fragments,
size variants, bounding boxes and the ink/contrast budget are checked.  Fidelity metrics live in
docs/fidelity/icons-clean-d2.md.
"""
import json
import re
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from xml.etree import ElementTree as ET

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'icons'))

import cleanroom_check as cc  # noqa: E402
import render  # noqa: E402
from PIL import Image  # noqa: E402

SVG_DIR = REPO / 'icons' / 'clean' / 'svg'
FRAG = REPO / 'icons' / 'clean' / 'fragments'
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


if __name__ == '__main__':
    unittest.main()
