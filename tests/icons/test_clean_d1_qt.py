#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The SHIPPED clean folder icons as QtSvg draws them (RED/GREEN for the 2026-11-24 blocker: in the real app every clean folder had a
flat brown front panel, #986514 light / #B8801C dark, because the authored SVGs drew the lip as the whole panel outline clipped with
`clip-path` and QtSvg 6.8.3 ignores clip-path; rsvg honours it, so tests/icons/test_clean_d1_colors.py was green).

Renderer: tools/icons/drivers/qt_svg_raster.cpp (QIcon -> QSvgIconEngine -> pixmap, the path of ThemedSvgEngine), Qt 6.8.3, built by
tests/icons/CMakeLists.txt as `qt_svg_raster`.  Theme: the one the build generated (D1_THEME_DIR = <build>/clean-theme, the very files
that are compiled into the binary) or, without it, a fresh tools/icons/build_clean_theme.py build.

  1. the colour checks of test_clean_d1_colors.ShippedColours, unchanged, on pictures rendered by QtSvg: region medians of the
     authored art and of the shipped light/dark theme against the numbers measured on the VM crops and on the user's picture;
  2. every folder-family file of the theme (light + dark, 16/32/48/256 where it exists) is a gradient, not a flat panel;
  3. QtSvg and rsvg agree on every SVG of the theme (a construct QtSvg ignores shows up as a picture that differs).

Run (the helper path comes from CTest):  D1_QT_RASTER=<build>/qt_svg_raster D1_REQUIRE_QT=1 /usr/bin/python3 -m unittest tests/icons/test_clean_d1_qt.py -v
Without the helper the suite is skipped, unless D1_REQUIRE_QT=1 (then it fails).
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(REPO / 'tests' / 'icons'))
sys.path.insert(0, str(REPO / 'tools' / 'icons' / 'drivers'))
sys.path.insert(0, str(REPO / 'tools' / 'icons'))

import numpy as np  # noqa: E402
from PIL import Image  # noqa: E402

import d1_color_audit as A  # noqa: E402
import test_clean_d1_colors as C  # noqa: E402

QT_VERSION = '6.8.3'
PARITY_PX = 96
# fraction of pixels whose composited RGB differs by more than PARITY_DIFF between QtSvg and rsvg
PARITY_MAX_FRACTION = 0.012
PARITY_DIFF = 120


class QtFixture:
    rows = None
    audit = None
    by_id = None
    theme = None
    theme_is_build = False
    tmp = None


def helper():
    exe = A.qt_raster_binary()
    return exe


def qt_env():
    env = dict(os.environ, QT_QPA_PLATFORM='offscreen')
    if 'QT_PLUGIN_PATH' not in env:
        plugins = REPO / '.deps' / 'Qt' / QT_VERSION / 'gcc_64' / 'plugins'
        if plugins.is_dir():
            env['QT_PLUGIN_PATH'] = str(plugins)
    return env


def setUpModule():
    if not helper():
        if os.environ.get('D1_REQUIRE_QT'):
            raise AssertionError('D1_REQUIRE_QT=1 but D1_QT_RASTER does not name the qt_svg_raster helper')
        raise unittest.SkipTest('qt_svg_raster helper not available (D1_QT_RASTER)')
    os.environ.update({k: v for k, v in qt_env().items() if k not in os.environ})
    QtFixture.tmp = tempfile.mkdtemp(prefix='d1qt-suite-')
    theme = os.environ.get('D1_THEME_DIR')
    if theme and (Path(theme) / 'clean-names.json').is_file():
        QtFixture.theme, QtFixture.theme_is_build = Path(theme), True
    else:
        QtFixture.theme = A.shipped_theme(QtFixture.tmp + '/theme')
    QtFixture.rows = A.expand_proxies(json.loads(A.REF_JSON.read_text())['rows'])
    A.use_renderer('qt')
    QtFixture.audit = A.audit(QtFixture.rows, QtFixture.theme)
    QtFixture.by_id = {(r['id'], r['source']): r for r in QtFixture.audit}


def tearDownModule():
    A.use_renderer('rsvg')
    if QtFixture.tmp:
        shutil.rmtree(QtFixture.tmp, ignore_errors=True)


class QtRenderer(unittest.TestCase):
    def test_the_helper_is_the_pinned_qtsvg(self):
        jobs = Path(QtFixture.tmp) / 'none.tsv'
        jobs.write_text('')
        proc = subprocess.run([helper(), str(jobs)], env=qt_env(), capture_output=True, text=True, timeout=60)
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertIn('Qt ' + QT_VERSION, proc.stderr)

    def test_the_theme_under_test_is_what_the_build_generates(self):
        with tempfile.TemporaryDirectory(prefix='d1qt-fresh-') as tmp:
            fresh = A.shipped_theme(tmp + '/theme')
            self.assertEqual(A.build_clean_theme.tree_digest(fresh), A.build_clean_theme.tree_digest(QtFixture.theme),
                             'the theme in %s is stale against icons/clean (re-run cmake)' % QtFixture.theme)

    def test_a_construct_qtsvg_ignores_is_caught(self):
        """Mutant: the 2026-11-24 construct (a panel-sized lip clipped to its band) must NOT render the way rsvg draws it."""
        svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32"><defs><clipPath id="c"><rect x="0" y="28" width="32" height="4"/>'
               '</clipPath></defs><rect width="32" height="32" fill="#FFFF00"/><rect width="32" height="32" fill="#FF0000" clip-path="url(#c)"/></svg>')
        path = Path(QtFixture.tmp) / 'mutant.svg'
        path.write_text(svg)
        qt = np.array(A.ours_image(path, 32).convert('RGB'))
        self.assertEqual(tuple(qt[2, 16]), (255, 0, 0), 'QtSvg 6.8.3 no longer ignores clip-path: the rule can be relaxed (update the doc)')


class QtShippedColours(C.ShippedColours):
    """Every colour assertion of the rsvg suite, on the pixels QtSvg produces."""
    FX = QtFixture


def folder_family(theme):
    names = json.loads((Path(theme) / 'clean-names.json').read_text())
    return sorted(n for n in names if n.startswith('folder') or n in ('favorites', 'shared-folder', 'desktop', 'downloads', 'documents', 'pictures', 'music', 'videos'))


class FolderFamilyIsNotFlat(unittest.TestCase):
    def test_every_folder_file_is_a_gradient_in_both_schemes_and_all_sizes(self):
        jobs, cases = [], []
        for name in folder_family(QtFixture.theme):
            for scheme in ('light', 'dark'):
                theme = 'win11-clean' if scheme == 'light' else 'win11-clean-dark'
                for P in (16, 32, 48, 256):
                    f = A.shipped_svg(QtFixture.theme, scheme, name, P)
                    if not f.is_file():
                        continue
                    jobs.append((f, P))
                    cases.append((name, scheme, P, f))
        A.qt_render(jobs)
        self.assertGreater(len(cases), 100)
        flat = []
        for name, scheme, P, f in cases:
            if name in ('desktop', 'downloads', 'documents', 'pictures', 'music', 'videos') and P == 16:
                continue    # the 16 px art of these is the bare emblem
            im = A.render_ours(f, P, A.BG[scheme])
            if im is None:
                flat.append((name, scheme, P, 'empty'))
                continue
            crop = im[0]
            h = crop.shape[0]
            tl, tr = np.array(A.sample(crop, A.REGIONS['front_tl'])), np.array(A.sample(crop, A.REGIONS['front_tr']))
            dl = abs(A.lab(tl)[0] - A.lab(tr)[0])
            if dl < 2.0:
                flat.append((name, scheme, P, 'front_tl %s vs front_tr %s: dL %.1f' % (A.hexc(tl), A.hexc(tr), dl)))
        self.assertEqual(flat, [])

    def test_aliases_are_byte_identical_copies_of_their_canonical_file(self):
        names = json.loads((Path(QtFixture.theme) / 'clean-names.json').read_text())
        checked = 0
        for scheme in ('win11-clean', 'win11-clean-dark'):
            for alias, target in names.items():
                ctx, canon = target.split('/')
                if alias == canon:
                    continue
                for d in sorted((Path(QtFixture.theme) / scheme).glob('*/' + ctx)):
                    a, b = d / (alias + '.svg'), d / (canon + '.svg')
                    if a.is_file() and b.is_file():
                        self.assertEqual(a.read_bytes(), b.read_bytes(), (scheme, alias))
                        checked += 1
        self.assertGreater(checked, 50)


@unittest.skipUnless(shutil.which('rsvg-convert'), 'rsvg-convert not available')
class QtSvgAgreesWithRsvg(unittest.TestCase):
    """A construct QtSvg ignores (clip-path, mask, filters, ...) draws a different picture than rsvg: compare every file of the theme."""

    def test_every_generated_svg_renders_alike(self):
        files = sorted({p for p in Path(QtFixture.theme).rglob('*.svg')}, key=lambda p: p.as_posix())
        seen, uniq = set(), []
        for p in files:
            key = (p.relative_to(QtFixture.theme).parts[0], p.parent.parent.name, p.read_bytes())
            if key not in seen:
                seen.add(key)
                uniq.append(p)
        A.qt_render([(p, PARITY_PX) for p in uniq])
        bg = Image.new('RGBA', (PARITY_PX, PARITY_PX), (128, 128, 128, 255))
        bad = []
        from render import render_svg
        for p in uniq:
            qt = np.array(Image.alpha_composite(bg, A.ours_image(p, PARITY_PX)).convert('RGB')).astype(int)
            rs = np.array(Image.alpha_composite(bg, render_svg(p, PARITY_PX)).convert('RGB')).astype(int)
            frac = float((np.abs(qt - rs).sum(-1) > PARITY_DIFF).mean())
            if frac > PARITY_MAX_FRACTION:
                bad.append('%s: %.1f %% of the pixels differ' % (p.relative_to(QtFixture.theme).as_posix(), 100 * frac))
        self.assertGreater(len(uniq), 250)
        self.assertEqual(bad, [])


if __name__ == '__main__':
    unittest.main()
