#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The 3:1 gate of tests/icons/tst_cleanapp.cpp (cleanArtworkKeepsAReadableShapeOnItsSurfaces) for the folder family, in Python, on
pictures rendered by QtSvg (the product renderer).  Port of RasterContrast::readable() for coloured art (>= 4 px in connected parts of
>= 2 px that reach the ratio; the union of those parts spans half the long side of the visible bounds), run on the real surfaces of
the list/navigation panes.  Used to choose the smallest product deviation per icon and to report the REFERENCE's own ratio.

  D1_QT_RASTER=<qt_svg_raster> d1_gate.py [--theme DIR] [--icons a,b] [--sizes 16,32,48] [--source]   (--source: authored SVGs, no product_paint)
"""
import argparse
import os
import sys
import tempfile
from pathlib import Path

import numpy as np

import d1_color_audit as A

SURFACES = {
    'light': [('page', '#FFFFFF'), ('page hover', '#D9EEFF'), ('page selected (focus)', '#CCE8FF'), ('page selected (blur)', '#D9D9D9'),
              ('nav hover', '#E5F3FF')],
    'dark': [('page', '#191919'), ('page hover', '#2E3A48'), ('page selected (focus)', '#505050'), ('page selected (blur)', '#3A3A3A'),
             ('nav hover', '#333333'), ('nav selected (focus)', '#1D4E7A')],
}
OPTIONS_PANE = ('Options pane', '#F7F7F7')


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def gate(svg, P, surfaces):
    """-> (min ratio over the surfaces, name of the worst surface)."""
    im = np.array(A.ours_image(svg, P)).astype(float)
    rgba = np.dstack([im[..., :3], im[..., 3] / 255.0])
    worst = (99.0, '')
    for name, hexbg in surfaces:
        r = A.gate_measure(rgba, rgb(hexbg))
        if r < worst[0]:
            worst = (r, name)
    return worst


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--theme')
    ap.add_argument('--icons', default='folder,folder-hidden,folder-zip,favorites,folder-contacts,shared-folder,desktop,downloads,documents,pictures,music,videos')
    ap.add_argument('--sizes', default='16,32,48')
    ap.add_argument('--source', action='store_true')
    a = ap.parse_args(argv)
    A.use_renderer('qt')
    sizes = [int(s) for s in a.sizes.split(',')]
    with tempfile.TemporaryDirectory(prefix='d1gate-') as tmp:
        theme = Path(a.theme) if a.theme else A.shipped_theme(tmp + '/theme')
        icons = a.icons.split(',')
        jobs = []
        for n in icons:
            for sch in ('light', 'dark'):
                for P in sizes:
                    jobs.append((A.source_svg(n, P) if a.source else A.shipped_svg(theme, sch, n, P), P))
        A.qt_render(jobs)
        print('%-20s %-6s %s' % ('icon', 'scheme', '  '.join('%dpx' % s for s in sizes)))
        for n in icons:
            for sch in ('light', 'dark'):
                cells = []
                for P in sizes:
                    svg = A.source_svg(n, P) if a.source else A.shipped_svg(theme, sch, n, P)
                    r, w = gate(svg, P, SURFACES[sch])
                    cells.append('%.2f (%s)' % (r, w))
                print('%-20s %-6s %s' % (n, sch, '  '.join(cells)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
