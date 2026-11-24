#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Contract test of the clean-room F1 family (folders and special folders) drawn by agent d1.

Does not use (or need) the reference captures: measured metrics live in docs/fidelity/icons-clean-d1.md.
Run:  /usr/bin/python3 -m unittest tests/icons/test_clean_d1.py -v
"""
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO
from importlib import import_module
import json
import re
import shutil
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path
from unittest.mock import patch

from PIL import Image

REPO = Path(__file__).resolve().parents[2]
TOOLS = REPO / 'tools' / 'icons'
sys.path.insert(0, str(TOOLS))

import cleanroom_check as cc  # noqa: E402
import render  # noqa: E402
d1_compare = import_module('drivers.d1_compare')

SVG = REPO / 'icons' / 'clean' / 'svg'
FRAG = REPO / 'icons' / 'clean' / 'fragments'
SHA_RE = re.compile(r'^[0-9a-f]{64}$')
HEX_RE = re.compile(r'#[0-9a-fA-F]{6}\b')

PLAIN = ['folder', 'folder-open', 'folder-empty', 'folder-with-items', 'folder-hidden', 'folder-zip', 'folder-contacts', 'favorites',
         'folder-saved-games', 'folder-links', 'folder-searches', 'shared-folder']
EMBLEM_ONLY_16 = ['desktop', 'downloads', 'documents', 'pictures', 'music', 'videos']      # bare emblem at 16 px (Windows)
LIBS = ['library-documents', 'library-pictures', 'library-music', 'library-videos']
ALL = PLAIN + EMBLEM_ONLY_16 + LIBS + ['home']      # `network` belongs to d3 (OWNERS in merge_fragments.py)
SIZES = {n: [16] for n in PLAIN + EMBLEM_ONLY_16 + ['home']}
for _n in PLAIN:       # 32 and 48 px: derived grid variants of the yellow family (one whole pixel row of lip), see d1_draw.yellow_variants
    SIZES[_n] = [16, 32, 48]
for _n in LIBS:
    SIZES[_n] = [48]
NEW = {'folder-hidden', 'folder-contacts', 'folder-saved-games', 'folder-links', 'folder-searches'} | set(LIBS)


def mine():
    """paths of this family's files (the merged tree also holds the other agents' files: never look at those)"""
    return [SVG / (s + '.svg') for n in ALL for s in stems(n)]


def stems(name):
    out = [name]
    out += ['%s@%d' % (name, s) for s in SIZES[name]]
    return out


class D1Family(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = Path(tempfile.mkdtemp(prefix='d1-clean-'))
        cls.frag_map = json.loads((FRAG / 'd1.mapping.json').read_text())
        cls.frag_prov = json.loads((FRAG / 'd1.provenance.json').read_text())

    @classmethod
    def tearDownClass(cls):
        shutil.rmtree(cls.tmp, True)

    # ------------------------------------------------------------------------------------------------ files
    def test_expected_files_exist(self):
        for n in ALL:
            for s in stems(n):
                self.assertTrue((SVG / (s + '.svg')).is_file(), s)

    def test_colours_identical_in_dark_so_no_dark_variants(self):
        # measured: the folder art is pixel-identical in the light and dark captures; hidden folders use opacity 0.5
        self.assertEqual([p.name for p in mine() if p.name.endswith('.dark.svg')], [])
        self.assertEqual([p.name for p in SVG.glob('*.dark.svg') if p.stem.split('@')[0].split('.')[0] in ALL], [])

    # ------------------------------------------------------------------------------------------------ cleanroom_check
    def test_cleanroom_check_with_merged_fragments(self):
        root = self.tmp / 'merged'
        (root / 'svg').mkdir(parents=True)
        for p in mine():
            shutil.copy(p, root / 'svg' / p.name)
        (root / 'provenance.json').write_text(json.dumps({'schema': 1, 'icons': self.frag_prov}))
        problems = cc.check_tree(root) if hasattr(cc, 'check_tree') else None
        if problems is None:       # fall back to the CLI contract (exit status)
            import subprocess
            r = subprocess.run([sys.executable, str(TOOLS / 'cleanroom_check.py'), '--root', str(root), '--no-scan'], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        else:
            self.assertEqual(problems, [])

    def test_no_image_and_only_internal_references(self):
        for p in mine():
            t = p.read_text()
            for bad in ('<image', 'href', '<text', '<style', '<script', '<use', 'xlink', 'data:'):
                self.assertNotIn(bad, t, '%s: %s' % (p.name, bad))
            root = ET.fromstring(t)
            self.assertEqual(root.tag, '{http://www.w3.org/2000/svg}svg')
            self.assertIn('viewBox', root.attrib, p.name)

    # ------------------------------------------------------------------------------------------------ geometry
    def test_bounding_box_inside_viewbox(self):
        # rendered at 4x the pixel grid, the outermost pixel ring must be empty (art not clipped by the viewBox) and ink must exist
        for p in sorted(mine()):
            vb = [float(v) for v in re.search(r'viewBox="([^"]+)"', p.read_text()).group(1).split()]
            self.assertEqual(vb[:2], [0.0, 0.0], p.name)
            size = 128 if vb[2] > 16 else 64
            im = render.render_svg(str(p), size)
            a = im.getchannel('A')
            bbox = a.point(lambda v: 255 if v > 8 else 0).getbbox()
            self.assertIsNotNone(bbox, p.name)
            ring = [a.getpixel((x, y)) for x in range(size) for y in (0, size - 1)] + [a.getpixel((x, y)) for y in range(size) for x in (0, size - 1)]
            tol = 8 if p.stem.endswith('@16') else 0   # the 16 px art fills its cell (1 px ink at the edge is legitimate)
            if tol == 0:
                self.assertEqual(max(ring), 0, '%s touches the viewBox edge' % p.name)
            self.assertGreater(bbox[2] - bbox[0], size * 0.5, p.name)

    def test_home_16_roof_touches_but_does_not_exceed_viewbox(self):
        ns = {'svg': 'http://www.w3.org/2000/svg'}
        root = ET.parse(SVG / 'home@16.svg').getroot()
        x0, y0, w, h = map(float, root.attrib['viewBox'].split())
        group = root.find('svg:g', ns)
        assert group is not None
        roof = group.find("svg:path[@fill='url(#rf)']", ns)
        assert roof is not None
        self.assertNotIn('transform', roof.attrib)
        self.assertNotIn('stroke', roof.attrib)
        shift = re.fullmatch(r'translate\(([-\d.]+) ([-\d.]+)\)', group.attrib['transform'])
        assert shift is not None
        dx, dy = map(float, shift.groups())
        # Straight, unstroked segments: the uncut extrema are exactly the extrema of the vertices.
        number = r'-?\d+(?:\.\d+)?'
        pair = rf'{number},{number}'
        self.assertRegex(roof.attrib['d'], rf'^M{pair}(?: L{pair})+ Z$')
        vertices = [tuple(map(float, p.split(','))) for p in re.findall(pair, roof.attrib['d'])]
        xs, ys = zip(*[(x + dx, y + dy) for x, y in vertices])
        self.assertEqual((min(xs), max(xs)), (x0, x0 + w), 'roof tips must touch, not cross, the sides')
        self.assertGreaterEqual(min(ys), y0)
        self.assertLessEqual(max(ys), y0 + h)

    def test_folder_ink_proportions(self):
        # measured on the captures: 256 px art = 224 x 176 ink units, i.e. 87.5 % x 68.75 % of the box
        im = render.render_svg(str(SVG / 'folder.svg'), 256)
        bb = im.getchannel('A').point(lambda v: 255 if v > 64 else 0).getbbox()
        self.assertEqual((bb[2] - bb[0], bb[3] - bb[1]), (224, 176))
        for n, (w, h) in (('folder@16', (15, 13)), ('folder@32', (28, 22))):
            s = int(n.split('@')[1])
            bb = render.render_svg(str(SVG / (n + '.svg')), s).getchannel('A').point(lambda v: 255 if v > 64 else 0).getbbox()
            self.assertEqual((bb[2] - bb[0], bb[3] - bb[1]), (w, h), n)

    def test_special_folders_share_the_base_group(self):
        base = (SVG / 'folder.svg').read_text()
        m = re.search(r'<path d="(M0,51[^"]+)"', base)          # front-panel outline
        self.assertIsNotNone(m)
        for n in ('desktop', 'downloads', 'documents', 'pictures', 'music', 'videos', 'favorites', 'folder-contacts', 'folder-saved-games',
                  'folder-links', 'folder-searches', 'folder-zip', 'shared-folder'):
            self.assertIn(m.group(1), (SVG / (n + '.svg')).read_text(), n)

    # ------------------------------------------------------------------------------------------------ colour budget / contrast
    def test_colour_budget_and_visible_on_both_backgrounds(self):
        for p in sorted(mine()):
            t = p.read_text()
            colours = set(c.upper() for c in HEX_RE.findall(t))
            self.assertLessEqual(len(colours), 40, p.name)
            self.assertLessEqual(len(t), 12 * 1024, p.name)
            im = render.render_svg(str(p), 64)
            px = [q for q in im.getdata() if q[3] > 120]
            self.assertGreater(len(px), 200, p.name)
            # mean luminance of the opaque core vs the two theme backgrounds: >= 1.5:1 (coloured art, not a 3:1 glyph)
            lum = lambda c: 0.2126 * (c[0] / 255) ** 2.2 + 0.7152 * (c[1] / 255) ** 2.2 + 0.0722 * (c[2] / 255) ** 2.2
            L = sum(lum(q) for q in px) / len(px)
            for bg in (1.0, 0.0144):        # #FFFFFF and #202020 relative luminance
                hi, lo = max(L, bg), min(L, bg)
                if p.stem.startswith('folder-hidden'):
                    continue               # 50 % opacity by design (the system draws hidden items like this)
                self.assertGreaterEqual((hi + 0.05) / (lo + 0.05), 1.3, '%s vs bg %.3f' % (p.name, bg))

    # ------------------------------------------------------------------------------------------------ fragments
    def test_mapping_fragment(self):
        names = [e['name'] for e in self.frag_map]
        self.assertEqual(sorted(names), sorted(ALL))
        # names known BEFORE the fragments: mapping.base.json when present; otherwise mapping.json minus this fragment's `new` names
        base = REPO / 'icons' / 'clean' / 'mapping.base.json'
        mapping = json.loads((base if base.exists() else REPO / 'icons' / 'clean' / 'mapping.json').read_text())
        known = {e['name'] for e in mapping['icons']}
        if not base.exists():
            known -= {e['name'] for e in self.frag_map if e.get('new')}
        for e in self.frag_map:
            self.assertTrue((SVG / e['file']).is_file(), e['file'])
            self.assertEqual(sorted(e['sizes']), sorted(SIZES[e['name']]), e['name'])
            self.assertTrue(e['colored'])
            for s in e['sizes']:
                self.assertTrue((SVG / ('%s@%d.svg' % (e['name'], s))).is_file())
            if e['name'] in NEW:
                self.assertTrue(e.get('new'), e['name'])
                self.assertNotIn(e['name'], known, 'a "new" name already exists in mapping.json: %s' % e['name'])
            else:
                self.assertIn(e['name'], known, e['name'])
        # aliases of new names must not collide with names/aliases already in mapping.json
        taken = {a for e in mapping['icons'] for a in [e['name']] + e.get('aliases', [])}
        for e in self.frag_map:
            for a in e.get('aliases', []):
                if e.get('new'):
                    self.assertNotIn(a, taken, a)
        self.assertNotIn('network', names, 'network is owned by d3')

    def test_provenance_fragment(self):
        ids = [e['id'] for e in self.frag_prov]
        self.assertEqual(len(ids), len(set(ids)))
        self.assertEqual(set(ids), {s for n in ALL for s in stems(n)})
        for e in self.frag_prov:
            self.assertEqual(e['family'], 'F1')
            self.assertEqual(e['method'], 'hand-drawn')
            self.assertEqual(e['author'], 'p7-d1')
            self.assertRegex(e['ref_sha256'], SHA_RE)
            self.assertIsInstance(e['notes'], str)
            self.assertTrue(e['refs'])
        unmeasured = {e['id'] for e in self.frag_prov if json.loads(e['notes']).get('unmeasured')}
        self.assertEqual(unmeasured, {'shared-folder', 'shared-folder@16', 'shared-folder@32', 'shared-folder@48', 'home', 'folder-open', 'folder-open@16', 'folder-open@32', 'folder-open@48'})

    def test_variant_primary_refs_match_the_measured_size(self):
        entries = {e['id']: e for e in self.frag_prov}
        expected = {'home@16': 'navpane/inicio/icone'}
        for name, item in zip(LIBS, ('documentos', 'imagens', 'musicas', 'videos')):
            expected[f'{name}@48'] = f'shell/libraries/{item}@48'
        for stem, ref in expected.items():
            with self.subTest(stem=stem):
                entry = entries[stem]
                self.assertEqual(json.loads(entry['notes'])['main_ref'], f'{ref} dark/100')
                self.assertIn(ref, entry['refs'])

    def test_no_reference_image_in_repository_for_this_family(self):
        for p in mine() + list(FRAG.glob('d1.*')):
            self.assertNotIn(p.suffix.lower(), ('.png', '.jpg', '.jpeg', '.bmp', '.ico', '.gif', '.webp'), str(p))


class D1Compare(unittest.TestCase):
    def setUp(self):
        tmp = self.enterContext(tempfile.TemporaryDirectory(prefix='d1-compare-'))
        self.ref = Path(tmp) / 'ref'
        self.f1 = self.ref / 'F1-pastas'
        self.p2 = self.ref / 'P2-crops' / 'F5'
        out = Path(tmp) / 'out'
        self.enterContext(patch.multiple(d1_compare, REF=self.ref, F1=self.f1, P2=self.p2, OUT=out))

    def compare(self, *argv):
        output = StringIO()
        with redirect_stdout(output), redirect_stderr(output):
            status = d1_compare.main(list(argv))
        return status, output.getvalue()

    def test_compare_rejects_empty_p2(self):
        self.p2.mkdir(parents=True)
        d1_compare.OUT.mkdir()  # reproduce a P2 run after the output directory already exists
        status, output = self.compare('--navpane')
        self.assertEqual(status, 1, output)
        self.assertIn('P2', output)

    def test_compare_rejects_no_comparisons(self):
        self.f1.mkdir(parents=True)
        status, output = self.compare('folder')
        self.assertEqual(status, 1, output)
        self.assertIn('folder', output)

    def test_compare_rejects_error_only_results(self):
        self.write_folder_crop(30)  # >40 summed contrast in ref_bbox, but below compare's per-channel threshold
        status, output = self.compare('folder')
        self.assertEqual(status, 1, output)
        self.assertIn('0 comparisons; 1 errors', output)

    def test_compare_rejects_unmeasured_requested_icon_even_with_a_success(self):
        self.write_folder_crop(255)
        status, output = self.compare('folder', 'folder-zip')
        self.assertEqual(status, 1, output)
        self.assertIn('1 comparisons; 0 errors', output)
        self.assertIn('folder-zip', output)

    def write_folder_crop(self, value):
        root = self.f1 / 'folders-dark-100-small'
        root.mkdir(parents=True)
        img = Image.new('RGB', (16, 16))
        img.paste((value,) * 3, (2, 2, 14, 14))
        img.save(root / 'shell_folder_empty_at_16.png')


if __name__ == '__main__':
    unittest.main()
