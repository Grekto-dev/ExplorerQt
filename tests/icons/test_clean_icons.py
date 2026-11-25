#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Contract tests of the clean-room icon tooling (tools/icons/*) and the generated win11-clean theme.

No Windows reference image is used or stored: every reference crop below is generated here from synthetic SVGs.
"""
import configparser
import hashlib
import json
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TOOLS = REPO / 'tools' / 'icons'
FIXTURE = Path(__file__).resolve().parent / 'fixtures' / 'clean'
sys.path.insert(0, str(TOOLS))

import build_clean_theme as bct  # noqa: E402
import cleanroom_check as cc  # noqa: E402
import compare  # noqa: E402
import inventory_targets  # noqa: E402,F401
import render  # noqa: E402
from PIL import Image  # noqa: E402

HEAD = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24">%s</svg>\n'
OK_BODY = '<rect x="2" y="2" width="20" height="20" rx="3" fill="currentColor"/>'
SHA = hashlib.sha256(b'unit-test-capture').hexdigest()


def image_info(path):
    with Image.open(path) as im:
        return im.size, im.mode


def prov(ident, **kw):
    e = dict(id=ident, family='F1', ref_sha256=SHA, method='hand-drawn', author='unit-test', date='2026-11-21', notes='x')
    e.update(kw)
    return e


def make_tree(root, svgs, provenance=None):
    root = Path(root)
    (root / 'svg').mkdir(parents=True, exist_ok=True)
    for name, text in svgs.items():
        (root / 'svg' / name).write_text(text)
    entries = [prov(n[:-4]) for n in sorted(svgs)] if provenance is None else provenance
    (root / 'provenance.json').write_text(json.dumps({'schema': 1, 'icons': entries}))
    return root


class Tmp(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix='cleanunit-'))
        self.addCleanup(shutil.rmtree, self.tmp, True)


class CleanroomSvgTests(unittest.TestCase):
    def errors(self, svg, **kw):
        return cc.check_svg_bytes(svg.encode('ascii') if isinstance(svg, str) else svg, **kw)

    def test_valid_svgs_pass(self):
        good = [
            HEAD % OK_BODY,
            HEAD % '<defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#fff"/><stop offset="1" stop-color="#FFD561"/></linearGradient></defs>'
                   '<g><path d=\"M2 4h8l2 2h10v14H2z\" fill=\"url(#g)\" stroke=\"#8A5A00\" stroke-width=\"1\" stroke-linejoin=\"round\"/></g>',
            HEAD % '<circle cx="12" cy="12" r="5" fill="{{ink}}"/><ellipse cx="1" cy="1" rx="1" ry="1"/><line x1="0" y1="0" x2="1" y2="1" stroke="none"/>'
                   '<polyline points="0,0 1,1"/><polygon points="0,0 1,1 2,0"/>',
            '<?xml version="1.0" encoding="UTF-8"?>\n' + HEAD % OK_BODY,
        ]
        for svg in good:
            self.assertEqual(self.errors(svg), [], svg)

    def test_forbidden_constructs_fail(self):
        bad = {
            'image': HEAD % '<image width="1" height="1"/>',
            'text': HEAD % '<text x="1" y="1">a</text>',
            'style element': HEAD % '<style>rect{fill:red}</style>',
            'script': HEAD % '<script>alert(1)</script>',
            'use': HEAD % '<use x="1"/>',
            'foreignObject': HEAD % '<foreignObject width="1" height="1"/>',
            'metadata': HEAD % '<metadata>x</metadata>',
            'href': HEAD % '<linearGradient id="a" href="#b"/>',
            'xlink': '<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 1 1"/>',
            'xlink:href': '<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 1 1"><path xlink:href="x" d="M0 0"/></svg>',
            'doctype': '<!DOCTYPE svg PUBLIC "-//W3C//DTD SVG 1.1//EN" "http://www.w3.org/Graphics/SVG/1.1/DTD/svg11.dtd">\n' + HEAD % OK_BODY,
            'entity': '<!DOCTYPE svg [<!ENTITY a "b">]>\n' + HEAD % OK_BODY,
            'entity ref': HEAD % '<path d="M0 0" fill="#fff" id="a&amp;b"/>',
            'cdata': HEAD % '<![CDATA[x]]>',
            'comment': HEAD % '<!-- Generator: Adobe Illustrator -->',
            'processing instruction': '<?xml-stylesheet href="a.css"?>\n' + HEAD % OK_BODY,
            'sodipodi': '<svg xmlns="http://www.w3.org/2000/svg" xmlns:sodipodi="http://sodipodi.sourceforge.net/DTD/sodipodi-0.dtd" viewBox="0 0 1 1"><sodipodi:namedview id="n"/></svg>',
            'inkscape attr': '<svg xmlns="http://www.w3.org/2000/svg" xmlns:inkscape="http://www.inkscape.org/namespaces/inkscape" viewBox="0 0 1 1" inkscape:version="1"/>',
            'foreign namespace': '<svg xmlns="http://www.w3.org/2000/svg" xmlns:d="urn:x" viewBox="0 0 1 1"><d:a/></svg>',
            'no viewBox': '<svg xmlns="http://www.w3.org/2000/svg" width="24" height="24"><path d="M0 0"/></svg>',
            'bad viewBox': '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 0 24"/>',
            'named colour': HEAD % '<rect width="1" height="1" fill="red"/>',
            'style attribute': HEAD % '<rect width="1" height="1" style="fill:#fff"/>',
            'event handler': HEAD % '<rect width="1" height="1" onclick="x()"/>',
            'external url': HEAD % '<rect width="1" height="1" fill="url(http://x/a#b)"/>',
            'missing url target': HEAD % '<rect width="1" height="1" fill="url(#nope)"/>',
            'duplicate id': HEAD % '<g id="a"/><g id="a"/>',
            'path garbage': HEAD % '<path d="M0 0 alert(1)"/>',
            'text content': HEAD % '<g>hello</g>',
            'wrong root': '<html xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1 1"/>',
            'no namespace': '<svg viewBox="0 0 1 1"/>',
            'not ascii': (HEAD % OK_BODY).replace('rect', 'rect').encode('utf-8') + 'é'.encode('utf-8'),
            'not xml': '<svg',
        }
        for label, svg in bad.items():
            with self.subTest(label):
                self.assertTrue(self.errors(svg), f'{label} should be rejected')

    def test_constructs_qtsvg_ignores_are_rejected_with_the_reason(self):
        for svg in (HEAD % '<defs><clipPath id=\"c\"><rect width=\"1\" height=\"1\"/></clipPath></defs><g clip-path=\"url(#c)\"><path d=\"M0 0\"/></g>',
                    HEAD % '<path d=\"M0 0\" filter=\"url(#f)\"/>', HEAD % '<path d=\"M0 0\" mix-blend-mode=\"multiply\"/>'):
            errors = self.errors(svg)
            self.assertTrue(errors and all('QtSvg' in e for e in errors), (svg, errors))

    def test_size_limit(self):
        svg = HEAD % ('<path d="M0 0h1v1z" fill="#000"/>' * 40)
        self.assertEqual(self.errors(svg, max_bytes=100000), [])
        self.assertTrue(any('limit' in e for e in self.errors(svg, max_bytes=500)))

    def test_depth_and_element_limits(self):
        deep = HEAD % ('<g>' * 14 + '</g>' * 14)
        self.assertTrue(any('nesting' in e for e in self.errors(deep)))
        many = HEAD % ('<g/>' * (cc.MAX_ELEMENTS + 1))
        self.assertTrue(any('elements' in e for e in self.errors(many, max_bytes=10**6)))


class CleanroomTreeTests(Tmp):
    def test_valid_tree_passes(self):
        root = make_tree(self.tmp, {'folder.svg': HEAD % OK_BODY, 'folder.dark.svg': HEAD % OK_BODY, 'folder@16.svg': HEAD % OK_BODY})
        self.assertEqual(cc.check_tree(root), [])

    def test_id_without_provenance_fails(self):
        root = make_tree(self.tmp, {'folder.svg': HEAD % OK_BODY, 'file.svg': HEAD % OK_BODY}, [prov('folder')])
        errs = cc.check_tree(root)
        self.assertTrue(any("file.svg" in e and 'no provenance' in e for e in errs), errs)

    def test_provenance_without_file_fails(self):
        root = make_tree(self.tmp, {'folder.svg': HEAD % OK_BODY}, [prov('folder'), prov('ghost')])
        self.assertTrue(any("'ghost'" in e for e in cc.check_tree(root)))

    def test_missing_provenance_file_fails(self):
        root = make_tree(self.tmp, {'folder.svg': HEAD % OK_BODY})
        (root / 'provenance.json').unlink()
        self.assertTrue(cc.check_tree(root))

    def test_unlisted_files_and_dirs_fail(self):
        root = make_tree(self.tmp, {'folder.svg': HEAD % OK_BODY})
        (root / 'svg' / 'notes.txt').write_text('x')
        (root / 'svg' / 'sub').mkdir()
        errs = cc.check_tree(root)
        self.assertTrue(any('notes.txt' in e for e in errs) and any('sub' in e for e in errs), errs)

    def test_bad_file_name_fails(self):
        root = make_tree(self.tmp, {'Folder_Big.svg': HEAD % OK_BODY}, [])
        self.assertTrue(any('bad file name' in e for e in cc.check_tree(root)))

    def test_provenance_fields_are_enforced(self):
        for label, kw in {'method': dict(method='traced'), 'sha': dict(ref_sha256='abc'), 'family': dict(family='F9'),
                          'author': dict(author=' '), 'date': dict(date='yesterday'), 'notes': dict(notes=None)}.items():
            with self.subTest(label):
                root = make_tree(self.tmp / label, {'folder.svg': HEAD % OK_BODY}, [prov('folder', **kw)])
                self.assertTrue(cc.check_tree(root), label)
        root = make_tree(self.tmp / 'missing', {'folder.svg': HEAD % OK_BODY}, [{'id': 'folder'}])
        self.assertTrue(any('missing field' in e for e in cc.check_tree(root)))

    def test_ref_sha_must_match_a_capture_when_dir_given(self):
        root = make_tree(self.tmp / 't', {'folder.svg': HEAD % OK_BODY}, [prov('folder', ref_sha256=hashlib.sha256(b'cap').hexdigest())])
        refs = self.tmp / 'ref'
        refs.mkdir()
        (refs / 'a.png').write_bytes(b'other')
        self.assertTrue(any('matches no capture' in e for e in cc.check_tree(root, ref_dir=refs)))
        (refs / 'b.png').write_bytes(b'cap')
        self.assertEqual(cc.check_tree(root, ref_dir=refs), [])
        self.assertEqual(cc.check_tree(root, ref_dir=self.tmp / 'nonexistent'), [])   # absent dir: not enforced...
        self.assertTrue(cc.check_tree(root, ref_dir=self.tmp / 'nonexistent', require_refs=True))   # ...unless required

    def test_dirty_svg_in_tree_fails(self):
        root = make_tree(self.tmp, {'folder.svg': HEAD % '<image width="1" height="1"/>'})
        self.assertTrue(any('folder.svg' in e and 'image' in e for e in cc.check_tree(root)))

    def test_cli_exit_status(self):
        good = make_tree(self.tmp / 'good', {'folder.svg': HEAD % OK_BODY})
        bad = make_tree(self.tmp / 'bad', {'folder.svg': HEAD % '<image/>'})
        run = lambda root: subprocess.run([sys.executable, str(TOOLS / 'cleanroom_check.py'), '--root', str(root), '--no-scan'], capture_output=True, text=True)
        self.assertEqual(run(good).returncode, 0)
        r = run(bad)
        self.assertEqual(r.returncode, 1)
        self.assertIn('folder.svg', r.stderr)

    def test_real_clean_tree_is_clean(self):
        self.assertEqual(cc.check_tree(REPO / 'icons' / 'clean'), [])


class ForbiddenToolScanTests(Tmp):
    def scan(self, name, text):
        d = self.tmp / name
        d.mkdir(parents=True, exist_ok=True)
        (d / 'run.sh').write_text(text)
        return cc.scan_forbidden_tools([d])

    def test_tracers_are_found(self):
        for text in ('potrace -s in.pbm -o out.svg', 'import vtracer\nvtracer.convert_image_to_svg_py(a, b)', 'autotrace --output-format svg x.png',
                     'img2svg x.png', 'inkscape --trace x.png', 'inkscape in.png --batch-process --actions="object-trace"',
                     'python -m pypotrace', 'subprocess.run(["Potrace", "x"])'):
            with self.subTest(text):
                self.assertTrue(self.scan('t%d' % abs(hash(text)), text), text)

    def test_clean_scripts_pass(self):
        self.assertEqual(self.scan('ok', 'rsvg-convert -w 16 a.svg | inkscape --version\necho trace of the day\n'), [])

    def test_log_files_can_be_scanned(self):
        log = self.tmp / 'history.log'
        log.write_text('$ vtracer --input a.png\n')
        self.assertTrue(cc.scan_forbidden_tools([], [log]))

    def test_repo_tools_and_scripts_are_clean(self):
        self.assertEqual(cc.scan_forbidden_tools([REPO / 'tools', REPO / 'scripts']), [])


class RenderTests(Tmp):
    SVG = HEAD % '<rect x="0" y="0" width="24" height="12" fill="currentColor"/>'

    def test_all_sizes_transparent_background(self):
        for s in render.SIZES:
            img = render.render_svg(self.SVG, s)
            self.assertEqual(img.size, (s, s))
            self.assertEqual(img.getpixel((s // 2, s - 2))[3], 0, f'{s}: bottom half must be transparent')
            self.assertEqual(img.getpixel((s // 2, 1))[3], 255, f'{s}: top half is ink')

    def test_background_and_ink(self):
        img = render.render_svg(self.SVG, 32, bg='#FF8000', ink='#0000FF')
        self.assertEqual(img.getpixel((16, 28)), (255, 128, 0, 255))
        self.assertEqual(img.getpixel((16, 2)), (0, 0, 255, 255))

    def test_ink_token(self):
        img = render.render_svg(HEAD % '<rect width="24" height="24" fill="{{ink}}"/>', 16, ink='#102030')
        self.assertEqual(img.getpixel((8, 8)), (0x10, 0x20, 0x30, 255))

    def test_non_square_is_centred(self):
        wide = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 20 10"><rect width="20" height="10" fill="#000"/></svg>'
        img = render.render_svg(wide, 40)
        self.assertEqual(img.size, (40, 40))
        self.assertEqual(img.getpixel((20, 20))[3], 255)
        self.assertEqual(img.getpixel((20, 2))[3], 0)

    def test_cli_writes_all_sizes_and_sheet(self):
        src = self.tmp / 'a.svg'
        src.write_text(self.SVG)
        out = self.tmp / 'out'
        r = subprocess.run([sys.executable, str(TOOLS / 'render.py'), str(src), '--out-dir', str(out), '--sheet', str(self.tmp / 'sheet.png')],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        for s in render.SIZES:
            self.assertEqual(image_info(out / f'a-{s}.png')[0], (s, s))
        self.assertGreater(image_info(self.tmp / 'sheet.png')[0][0], sum(render.SIZES))


FOLDER = (HEAD % '<path d="M2 6h7l2 2h11v12H2z" fill="{fill}" stroke="#444444" stroke-width="1"/>')


class CompareTests(Tmp):
    def svg(self, fill='#FFD561', name='a.svg', body=None):
        p = self.tmp / name
        p.write_text(body or (FOLDER.replace('{fill}', fill)))
        return p

    def ref_png(self, svg, size=64, bg='#FFFFFF', canvas=None, offset=(0, 0), name='ref.png', transparent=False, ink='#202020'):
        icon = render.render_svg(svg, size, bg=None if transparent else bg, ink=ink)
        if canvas:
            base = Image.new('RGBA', (canvas, canvas), (0, 0, 0, 0) if transparent else render.parse_color(bg))
            base.paste(icon, offset)
            icon = base
        p = self.tmp / name
        (icon if transparent else icon.convert('RGB')).save(p)
        return p

    def test_identical_pair(self):
        s = self.svg()
        r = compare.compare(s, self.ref_png(s), ref_scale=4)
        m = r['metrics']
        self.assertGreater(m['ssim'], 0.93, m)   # same drawing: rsvg at 64 px vs 4x supersample + Lanczos is not bit-identical
        self.assertGreater(m['iou'], 0.97, m)
        self.assertLess(m['mae_mean'], 8.0, m)
        self.assertLess(m['delta_e_ink'], 3.0, m)
        self.assertLess(abs(r['ink_offset_px'][0]) + abs(r['ink_offset_px'][1]), 1.0)
        self.assertAlmostEqual(r['ink_size_ratio'][0], 1.0, delta=0.03)
        self.assertEqual(len(m['mae_rgb']), 3)

    def test_shifted_reference_is_realigned_by_ink_box(self):
        s = self.svg()
        ref = self.ref_png(s, size=48, canvas=80, offset=(22, 6))
        aligned = compare.compare(s, ref, ref_scale=4)
        raw = compare.compare(s, ref, ref_scale=4, align=False)
        self.assertGreater(aligned['metrics']['ssim'], 0.95, aligned['metrics'])
        self.assertGreater(aligned['metrics']['iou'], 0.95, aligned['metrics'])
        self.assertLess(raw['metrics']['iou'], 0.80, raw['metrics'])
        self.assertLess(raw['metrics']['ssim'], aligned['metrics']['ssim'] - 0.1)
        # the shift that alignment hides is still reported: ref ink centre is right of / above the centred SVG
        self.assertGreater(abs(aligned['ink_offset_px'][0]), 5)
        self.assertGreater(abs(aligned['ink_offset_px'][1]), 5)

    def test_other_colour_same_shape(self):
        ref = self.ref_png(self.svg('#FFD561'))
        r = compare.compare(self.svg('#2060C0', 'b.svg'), ref, ref_scale=4)
        m = r['metrics']
        self.assertGreater(m['iou'], 0.95, m)
        self.assertGreater(m['delta_e_ink'], 25.0, m)
        self.assertGreater(m['mae_mean'], 8.0, m)
        self.assertLess(m['ssim'], 0.97, m)

    def test_different_shape_scores_lower_than_same_shape(self):
        s = self.svg()
        ref = self.ref_png(s)
        other = self.svg(name='c.svg', body=HEAD % '<circle cx="12" cy="12" r="10" fill="#FFD561"/>')
        same, diff = compare.compare(s, ref, ref_scale=4)['metrics'], compare.compare(other, ref, ref_scale=4)['metrics']
        self.assertLess(diff['ssim'], same['ssim'] - 0.1)
        self.assertLess(diff['iou'], same['iou'] - 0.1)

    def test_size_mismatch_is_reported_even_when_aligned(self):
        big = self.svg()
        small = self.svg(name='s.svg', body=HEAD % '<path d="M7 9h5l1 1h5v8H7z" fill="#FFD561" stroke="#444444" stroke-width="1"/>')
        ref = self.ref_png(big)
        r = compare.compare(small, ref, ref_scale=4)
        self.assertLess(r['ink_size_ratio'][0], 0.8)
        self.assertLess(r['svg_ink_size_logical'][0], r['ref_ink_size_logical'][0])

    def test_rgba_reference_with_transparent_background(self):
        s = self.svg()
        ref = self.ref_png(s, transparent=True, name='rgba.png')
        self.assertEqual(image_info(ref)[1], 'RGBA')
        r = compare.compare(s, ref, bg='#FFFFFF', ref_scale=4)
        self.assertGreater(r['metrics']['ssim'], 0.95, r['metrics'])
        self.assertGreater(r['metrics']['iou'], 0.95, r['metrics'])

    def test_dark_background_reference(self):
        s = self.svg('#FFD561')
        ref = self.ref_png(s, bg='#202020', ink='#EBEBEB')
        r = compare.compare(s, ref, bg='#202020', ink='#EBEBEB', ref_scale=4)
        self.assertGreater(r['metrics']['iou'], 0.95, r['metrics'])
        self.assertGreater(r['metrics']['ssim'], 0.95, r['metrics'])

    def test_blank_reference_is_an_error(self):
        blank = self.tmp / 'blank.png'
        Image.new('RGB', (32, 32), (255, 255, 255)).save(blank)
        with self.assertRaises(ValueError):
            compare.compare(self.svg(), blank)

    def test_backends_agree(self):
        if compare.np is None:
            self.skipTest('numpy not installed: only the PIL backend exists')
        s = self.svg()
        ref = self.ref_png(s, size=48, canvas=80, offset=(22, 6))
        a = compare.compare(s, ref, ref_scale=4, backend='numpy')
        b = compare.compare(s, ref, ref_scale=4, backend='pil')
        self.assertEqual((a['backend'], b['backend']), ('numpy', 'pil'))
        self.assertAlmostEqual(a['metrics']['ssim'], b['metrics']['ssim'], places=6)

    def test_ssim_identities(self):
        img = Image.new('RGB', (20, 20), (255, 255, 255))
        for x in range(5, 15):
            for y in range(5, 15):
                img.putpixel((x, y), (10, 20, 30))
        inv = Image.eval(img, lambda v: 255 - v)
        for backend in ('pil',) + (('numpy',) if compare.np is not None else ()):
            self.assertAlmostEqual(compare.ssim(img, img, backend)[0], 1.0, places=9)
            self.assertLess(compare.ssim(img, inv, backend)[0], 0.0)
        tiny = Image.new('RGB', (2, 2), (5, 5, 5))
        self.assertAlmostEqual(compare.ssim(tiny, tiny)[0], 1.0, places=9)   # smaller than the window

    def test_cli_json_and_sheet(self):
        s = self.svg()
        ref = self.ref_png(s)
        sheet, js = self.tmp / 'sheet.png', self.tmp / 'r.json'
        r = subprocess.run([sys.executable, str(TOOLS / 'compare.py'), str(s), str(ref), '--ref-scale', '4', '--sheet', str(sheet), '--json', str(js)],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        out = json.loads(r.stdout)
        self.assertEqual(out, json.loads(js.read_text()))
        for key in ('mae_rgb', 'ssim', 'iou', 'delta_e_ink'):
            self.assertIn(key, out['metrics'])
        self.assertGreaterEqual(image_info(sheet)[0][0], 3 * out['compared_size_px'][0])   # ref | svg | diff
        blank = self.tmp / 'blank.png'
        Image.new('RGB', (16, 16), (255, 255, 255)).save(blank)
        bad = subprocess.run([sys.executable, str(TOOLS / 'compare.py'), str(s), str(blank)], capture_output=True, text=True)
        self.assertEqual(bad.returncode, 2)
        self.assertIn('error', json.loads(bad.stdout))


class CleanThemeTests(Tmp):
    def build(self, root=FIXTURE, name='out'):
        return bct.build(self.tmp / name, root)

    def test_fixture_builds_both_themes_with_valid_index(self):
        out = self.build()
        for theme, parent in (('win11-clean', 'win11-fluent'), ('win11-clean-dark', 'win11-fluent-dark')):
            cp = configparser.ConfigParser(interpolation=None, delimiters=('=',))
            cp.optionxform = str
            cp.read(out / theme / 'index.theme', encoding='ascii')
            head = cp['Icon Theme']
            self.assertEqual(head['Name'], theme)
            self.assertEqual(head['Inherits'], parent)
            self.assertIn('X-Win11ExplorerQt-Generated', head)
            dirs = head['Directories'].split(',')
            self.assertEqual(dirs, ['16x16/places', 'scalable/actions', 'scalable/places', 'scalable/status'])   # sized first
            for d in dirs:
                self.assertTrue((out / theme / d).is_dir(), d)
                self.assertIn(d, cp)
                self.assertIn(cp[d]['Context'], ('Actions', 'Places', 'MimeTypes', 'Status'))
                self.assertIn(cp[d]['Type'], ('Fixed', 'Scalable'))
            self.assertEqual((cp['16x16/places']['Type'], cp['16x16/places']['Size']), ('Fixed', '16'))
            self.assertEqual(cp['scalable/actions']['Type'], 'Scalable')
            for p in (out / theme).rglob('*'):   # nothing listed that is not a directory of the index, no stray files
                if p.is_file() and p.name != 'index.theme':
                    self.assertIn(p.parent.relative_to(out / theme).as_posix(), dirs)

    def test_monochrome_icons_take_the_palette_colour_per_scheme(self):
        out = self.build()
        light = (out / 'win11-clean/scalable/actions/synthetic-clean-test.svg').read_text()
        dark = (out / 'win11-clean-dark/scalable/actions/synthetic-clean-test.svg').read_text()
        self.assertIn('fill="#424242"', light)
        self.assertIn('fill="#EBEBEB"', dark)
        for t in (light, dark):
            self.assertNotIn('currentColor', t)
        # explicit fill_light / fill_dark on the entry wins and replaces the {{ink}} token
        self.assertIn('#123456', (out / 'win11-clean/scalable/status/synthetic-clean-overlay.svg').read_text())
        self.assertIn('#ABCDEF', (out / 'win11-clean-dark/scalable/status/synthetic-clean-overlay.svg').read_text())
        self.assertNotIn('{{ink}}', (out / 'win11-clean/scalable/status/synthetic-clean-overlay.svg').read_text())

    def test_colored_icons_keep_colours_and_use_dark_variant(self):
        out = self.build()
        self.assertIn('#FF0000', (out / 'win11-clean/scalable/places/synthetic-clean-colored.svg').read_text())
        self.assertIn('#0000FF', (out / 'win11-clean-dark/scalable/places/synthetic-clean-colored.svg').read_text())
        # no <name>@16.dark.svg: the dark theme reuses the light 16 px file, colours untouched
        self.assertIn('#00FF00', (out / 'win11-clean/16x16/places/synthetic-clean-colored.svg').read_text())
        self.assertIn('#00FF00', (out / 'win11-clean-dark/16x16/places/synthetic-clean-colored.svg').read_text())

    def test_aliases_share_the_artwork_and_names_json(self):
        out = self.build()
        a = (out / 'win11-clean/scalable/actions/synthetic-clean-alias.svg').read_bytes()
        self.assertEqual(a, (out / 'win11-clean/scalable/actions/synthetic-clean-test.svg').read_bytes())
        names = json.loads((out / 'clean-names.json').read_text())
        self.assertEqual(names['synthetic-clean-alias'], 'actions/synthetic-clean-test')
        self.assertEqual(names['synthetic-clean-colored'], 'places/synthetic-clean-colored')
        self.assertNotIn('synthetic-clean-pending', names)   # empty `file`: falls back to Fluent
        self.assertFalse(list(out.rglob('synthetic-clean-pending*')))

    def test_build_is_deterministic(self):
        a, b = self.build(name='a'), self.build(name='b')
        self.assertEqual(bct.tree_digest(a), bct.tree_digest(b))
        self.assertEqual(bct.tree_digest(a)[0], bct.tree_digest(self.build(name='a'))[0])   # rebuild into the same dir
        digest, count = bct.check(FIXTURE)
        self.assertEqual((digest, count), bct.tree_digest(a))
        with self.assertRaises(bct.BuildError):
            bct.check(FIXTURE, expect='0' * 64)

    def test_check_cli_is_offline_and_read_only(self):
        before = sorted(p.as_posix() for p in FIXTURE.rglob('*'))
        r = subprocess.run([sys.executable, str(TOOLS / 'build_clean_theme.py'), '--root', str(FIXTURE), '--check'], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn('check ok', r.stdout)
        self.assertEqual(before, sorted(p.as_posix() for p in FIXTURE.rglob('*')))
        r = subprocess.run([sys.executable, str(TOOLS / 'build_clean_theme.py')], capture_output=True, text=True)
        self.assertNotEqual(r.returncode, 0)

    def test_real_set_builds_the_theme_for_exactly_the_names_with_artwork(self):
        # Merged state: coverage = the entries whose `file` is set. Their names and aliases are in clean-names.json and have
        # a scalable file in both themes; every other name is left to the Fluent parent (Inherits).
        mapping = json.loads((REPO / 'icons' / 'clean' / 'mapping.json').read_text())
        out = self.build(REPO / 'icons' / 'clean')
        drawn = [e for e in mapping['icons'] if e['file']]
        self.assertTrue(drawn, 'no artwork at all: the merged mapping should have names with a file')
        expected = {n for e in drawn for n in [e['name']] + e['aliases']}
        names = json.loads((out / 'clean-names.json').read_text())
        self.assertEqual(set(names), expected)
        aliases = json.loads((out / 'clean-aliases.json').read_text())
        self.assertEqual(aliases, {a: e['name'] for e in mapping['icons'] if not e['file'] for a in e['aliases']})
        self.assertFalse(set(aliases) & set(names), 'an alias is either redrawn (clean-names.json) or a fallback alias, never both')
        for theme, parent in (('win11-clean', 'win11-fluent'), ('win11-clean-dark', 'win11-fluent-dark')):
            text = (out / theme / 'index.theme').read_text()
            self.assertIn(f'Inherits={parent}\n', text)
            missing = [f'{n} -> {names[n]}' for n in sorted(expected) if not (out / theme / 'scalable' / f'{names[n]}.svg').is_file()]
            self.assertEqual(missing[:5], [], f'{len(missing)} names without a scalable file in {theme}')
            not_redrawn = {e['name'] for e in mapping['icons'] if not e['file']}
            leaked = sorted(n for n in not_redrawn if n in names)
            self.assertEqual(leaked[:5], [], f'names without artwork must not be in clean-names.json ({theme})')
            for e in drawn:   # one @N file per declared size, in a Fixed NxN directory of the same context
                for size in e['sizes']:
                    self.assertTrue((out / theme / f'{size}x{size}' / e['context'] / f"{e['name']}.svg").is_file(), f"{e['name']}@{size} ({theme})")

    def test_refuses_to_delete_a_foreign_directory(self):
        (self.tmp / 'out' / 'win11-clean').mkdir(parents=True)
        (self.tmp / 'out' / 'win11-clean' / 'index.theme').write_text('[Icon Theme]\nName=mine\n')
        with self.assertRaises(bct.BuildError):
            self.build()
        self.assertTrue((self.tmp / 'out' / 'win11-clean' / 'index.theme').is_file())

    def test_dirty_svg_blocks_the_build(self):
        root = self.tmp / 'root'
        shutil.copytree(FIXTURE, root)
        (root / 'svg' / 'synthetic-clean-test.svg').write_text(HEAD % '<image width="1" height="1"/>')
        with self.assertRaises(bct.BuildError) as ctx:
            self.build(root)
        self.assertIn('image', str(ctx.exception))

    def test_mapping_validation(self):
        root = self.tmp / 'root'
        shutil.copytree(FIXTURE, root)
        mapping = json.loads((root / 'mapping.json').read_text())
        palette = json.loads((root / 'palette.json').read_text())
        svg_dir = root / 'svg'
        self.assertEqual(bct.validate_mapping(mapping, palette, svg_dir), [])

        def broken(mutate):
            m = json.loads(json.dumps(mapping))
            mutate(m['icons'])
            return bct.validate_mapping(m, palette, svg_dir)
        self.assertTrue(broken(lambda i: i[0]['aliases'].append('synthetic-clean-colored')))          # alias collides
        self.assertTrue(broken(lambda i: i[0].update(file='other.svg')))                              # file != name.svg
        self.assertTrue(broken(lambda i: i[0].update(context='nowhere')))
        self.assertTrue(broken(lambda i: i[0].update(family='F7')))
        self.assertTrue(broken(lambda i: i[0].update(file='', sizes=[16])))                           # sizes without file
        self.assertTrue(broken(lambda i: i[1].update(sizes=[16, 24])))                                # svg/…@24.svg missing
        self.assertTrue(broken(lambda i: i[0].update(fill_light='red')))
        self.assertTrue(broken(lambda i: i[0].update(category='unheard-of')))
        self.assertTrue(broken(lambda i: i[0].update(sizes=[16])))                                    # mono has no @16 file
        (svg_dir / 'orphan.svg').write_text(HEAD % OK_BODY)
        self.assertTrue(any('orphan.svg' in e for e in bct.validate_mapping(mapping, palette, svg_dir)))


class RealMappingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.clean = json.loads((REPO / 'icons' / 'clean' / 'mapping.json').read_text())
        cls.fluent = json.loads((REPO / 'icons' / 'fluent' / 'mapping.json').read_text())
        cls.by_name = {e['name']: e for e in cls.clean['icons']}

    def test_validates_against_its_palette(self):
        palette = json.loads((REPO / 'icons' / 'clean' / 'palette.json').read_text())
        self.assertEqual(bct.validate_mapping(self.clean, palette, REPO / 'icons' / 'clean' / 'svg'), [])

    def test_all_76_fluent_names_and_aliases_are_kept(self):
        # Every Fluent name of the app is still present with its aliases and has either clean artwork (`file`) or the Fluent
        # fallback; nothing may lose its icon.
        self.assertEqual(len(self.fluent['icons']), 76)
        for f in self.fluent['icons']:
            c = self.by_name.get(f['name'])
            self.assertIsNotNone(c, f['name'])
            self.assertEqual((c['category'], c['context']), (f['category'], f['context']), f['name'])
            # every Fluent alias still resolves to exactly one clean entry: the same one, or (merge_fragments.ALIAS_OWNERS) the
            # entry the merge decided should keep it because the redrawn set distinguishes it (user-trash-full -> recycle-bin-full)
            import merge_fragments as mf
            for a in f['aliases']:
                owners = [e['name'] for e in self.clean['icons'] if a in e['aliases'] or e['name'] == a]
                self.assertEqual(len(owners), 1, f'{f["name"]}: alias {a} resolves to {owners}')
                self.assertIn(owners[0], {f['name'], mf.ALIAS_OWNERS.get(a, f['name'])}, f'{f["name"]}: alias {a} moved to {owners[0]}')

    def test_new_names_the_windows_shell_distinguishes(self):
        all_names = {n for e in self.clean['icons'] for n in [e['name']] + e['aliases']}
        for want in ('folder-with-items', 'folder-zip', 'recycle-bin-empty', 'recycle-bin-full', 'drive-system', 'drive-optical',
                     'drive-network', 'drive-removable', 'file-lnk-overlay', 'file-unknown', 'window-minimize', 'window-maximize',
                     'window-restore', 'window-close', 'chevron-left', 'chevron-right', 'chevron-up', 'chevron-down', 'check',
                     'pin', 'search-clear'):
            self.assertIn(want, all_names)
        fluent_names = {n for e in self.fluent['icons'] for n in [e['name']] + e['aliases']}
        for e in self.clean['icons']:
            if not e['file']:   # not redrawn: it falls back to Fluent exactly when Fluent has the name
                self.assertEqual(e['fluent_fallback'], e['name'] in fluent_names, e['name'])

    def test_coverage_is_the_names_with_a_file(self):
        svg = REPO / 'icons' / 'clean' / 'svg'
        drawn = [e for e in self.clean['icons'] if e['file']]
        self.assertEqual(len(self.clean['icons']), len(self.by_name))
        for e in drawn:
            self.assertEqual(e['file'], f"{e['name']}.svg")
            self.assertTrue((svg / e['file']).is_file(), e['name'])
            for s in e['sizes']:
                self.assertTrue((svg / f"{e['name']}@{s}.svg").is_file(), f"{e['name']}@{s}")
        for e in self.clean['icons']:
            if not e['file']:
                self.assertEqual(e['sizes'], [], f"{e['name']}: sizes without a file")
        # every svg belongs to a drawn name (validate_mapping reports orphans too)
        stems = {p.name.split('@')[0].split('.')[0] for p in svg.glob('*.svg')}
        self.assertEqual(stems, {e['name'] for e in drawn})
        # each Fluent name of the app: clean artwork or Fluent fallback
        for f in self.fluent['icons']:
            c = self.by_name[f['name']]
            self.assertTrue(c['file'] or c['fluent_fallback'], f['name'])

    def test_inventory_targets_is_generated_from_the_mapping_and_current(self):
        import inventory_targets as it
        self.assertEqual(it.main(['--check']), 0, 'INVENTORY_TARGETS.md is stale: run tools/icons/inventory_targets.py')
        text = (REPO / 'icons' / 'clean' / 'INVENTORY_TARGETS.md').read_text(encoding='utf-8')
        sections = {}
        for part in re.split(r'^## ', text, flags=re.M)[1:]:
            head, _, body = part.partition('\n')
            sections[head[:2]] = set(re.findall(r'^- `([^`]+)`', body, flags=re.M))
        self.assertEqual(sorted(sections), ['F1', 'F2', 'F3', 'F4', 'F5', 'F6'])
        for e in self.clean['icons']:
            self.assertIn(e['name'], sections[e['family']], e['name'])
        self.assertEqual(sum(len(v) for v in sections.values()), len(self.clean['icons']))

    def test_inventory_targets_check_detects_a_stale_file(self):
        import inventory_targets as it
        mapping = json.loads(json.dumps(self.clean))
        mapping['icons'][0]['aliases'] = mapping['icons'][0]['aliases'] + ['zz-new-alias']
        self.assertNotEqual(it.render(mapping), (REPO / 'icons' / 'clean' / 'INVENTORY_TARGETS.md').read_text(encoding='utf-8'))
        marks = it.render({'schema': 1, 'icons': [dict(name='x', family='F4', context='actions', colored=False, aliases=[], file='', sizes=[])]}, set())
        self.assertIn('- `x` — actions, monocromático, novo, sem arte', marks)
        marks = it.render({'schema': 1, 'icons': [dict(name='y', family='F2', context='mimetypes', colored=True, aliases=['y2'], file='y.svg', sizes=[16, 32])]}, {'y'})
        self.assertIn('- `y` — mimetypes, colorido, arte limpa @16 @32 (alias: y2)', marks)

    def test_cleanroom_prerequisites_stay_out_of_the_repository(self):
        tracked = subprocess.run(['git', '-C', str(REPO), 'ls-files'], capture_output=True, text=True).stdout.split('\n')
        pngs = [f for f in tracked if f.startswith(('icons/clean/', 'tests/icons/')) and f.lower().endswith(('.png', '.ico', '.bmp', '.jpg'))]
        self.assertEqual(pngs, [])


if __name__ == '__main__':
    unittest.main()
