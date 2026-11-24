#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d7 (addressbar): hand-written SVG sources of the address-bar root silhouettes (clean room).

The Windows 11 Explorer shows a monochrome outline glyph (stroke ~1.1-1.4 px at 100 %) before the first chevron of the
address bar: a house (Inicio), a picture frame (Galeria), a globe with a small solid monitor (Rede) and a monitor for every
other root.  All coordinates below are typed by hand in a 16x16 cell whose origin is the top-left pixel of the reference
glyph's cell (the cell the VM crops put at crop pixel (10, 10)); stroke centre-lines were placed from MEASURED stroke
coverage (a column pair such as 0.87 + 0.25 gives a 1.12 px stroke centred 0.56 px inside its outer edge) and looked at.
Nothing here reads a bitmap and no path was recovered from pixels: the values are numbers written down in
docs/fidelity/icons-clean-d7.md.  Ink = currentColor (the address bar paints it with the theme's text colour).

`python3 d7_build_svgs.py` (re)writes icons/clean/svg/addressbar-<kind>.svg.
"""
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SVG = REPO / 'icons' / 'clean' / 'svg'
INK = 'currentColor'
HEAD = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 16 16">'


def f(v):
    s = ('%.2f' % v).rstrip('0').rstrip('.')
    return s if s != '-0' else '0'


def path(d, w, extra=''):
    return '<path d="%s" fill="none" stroke="%s" stroke-width="%s"%s/>' % (d, INK, f(w), extra)


def fill(d):
    return '<path d="%s" fill="%s"/>' % (d, INK)


def rr(x, y, w, h, r):
    """closed rounded-rect centre-line path"""
    return ('M%s %sH%sA%s %s 0 0 1 %s %sV%sA%s %s 0 0 1 %s %sH%sA%s %s 0 0 1 %s %sV%sA%s %s 0 0 1 %s %sZ' % (
        f(x + r), f(y), f(x + w - r), f(r), f(r), f(x + w), f(y + r), f(y + h - r), f(r), f(r), f(x + w - r), f(y + h),
        f(x + r), f(r), f(r), f(x), f(y + h - r), f(y + r), f(r), f(r), f(x + r), f(y)))


# ----------------------------------------------------------------------------------------------- tunable, measured numbers
P = dict(
    # monitor: centre-line of the screen outline, stroke, corner radius, legs and the foot plate
    mon_stroke=1.25, mon_x=1.28, mon_y=0.62, mon_w=13.46, mon_h=11.07, mon_r=1.8,
    leg_l=6.2, leg_r=9.8, leg_top=12.1, leg_bot=14.1, plate_y=14.12, plate_x0=3.45, plate_x1=12.55,
    # house
    house_stroke=1.15, house_wall_l=1.7, house_wall_top=7.5, house_roof_x=6.95, house_roof_y=2.5, house_ridge=1.2, house_base=15.4,
    house_corner=1.4, house_door_l=6.3, house_door_top=10.3, house_door_r=1.3,
    # gallery
    gal_stroke=1.38, gal_hill=1.2, gal_front_r=2.7,
    gal_back_x0=5.4, gal_back_ystart=3.7, gal_back_right=15.3, gal_back_bottom=15.3, gal_back_rtop=1.7, gal_back_rbot=5.3,
    gal_hill_l=(2.2, 11.35), gal_hill_peak=(5.55, 8.0), gal_hill_r=(7.95, 8.0), gal_hill_end=(11.9, 11.9),
    gal_sun=(9.35, 4.05, 1.2),
    # network globe
    net_stroke=1.0, net_thin=0.9, net_cx=7.45, net_cy=7.5, net_r=6.95, net_rx=3.2, net_lat1=4.7, net_lat2=10.35,
)


def monitor():
    p = P
    return (path(rr(p['mon_x'], p['mon_y'], p['mon_w'], p['mon_h'], p['mon_r']), p['mon_stroke']) +
            path('M%s %sV%sM%s %sV%sM%s %sH%s' % (f(p['leg_l']), f(p['leg_top']), f(p['leg_bot']), f(p['leg_r']), f(p['leg_top']),
                                                  f(p['leg_bot']), f(p['plate_x0']), f(p['plate_y']), f(p['plate_x1'])), p['mon_stroke']))


def house():
    # one closed outline: base segments either side of the door, side walls, two roof slopes (x + y = 9.05) joined by a
    # rounded ridge, arched door; mirrored about x = 8
    p = P
    wl, wt, rx, ry, rg, base = p['house_wall_l'], p['house_wall_top'], p['house_roof_x'], p['house_roof_y'], p['house_ridge'], p['house_base']
    c, dl, dt, dr = p['house_corner'], p['house_door_l'], p['house_door_top'], p['house_door_r']
    wr, rxr, dr_x = 16 - wl, 16 - rx, 16 - dl
    d = ('M%s %sH%sA%s %s 0 0 1 %s %sV%sL%s %sQ8 %s %s %sL%s %sV%sA%s %s 0 0 1 %s %sH%sV%s'
         'A%s %s 0 0 0 %s %sH%sA%s %s 0 0 0 %s %sZ' % (
             f(dl), f(base), f(wl + c), f(c), f(c), f(wl), f(base - c), f(wt), f(rx), f(ry), f(rg), f(rxr), f(ry), f(wr), f(wt),
             f(base - c), f(c), f(c), f(wr - c), f(base), f(dr_x), f(dt + dr),
             f(dr), f(dr), f(dr_x - dr), f(dt), f(dl + dr), f(dr), f(dr), f(dl), f(dt + dr)))
    return path(d, p['house_stroke'], ' stroke-linejoin="round"')


def gallery():
    p = P
    front = rr(0.69, 0.69, 12.0, 12.0, p['gal_front_r'])
    rt, rb, right, bottom = p['gal_back_rtop'], p['gal_back_rbot'], p['gal_back_right'], p['gal_back_bottom']
    ys = p['gal_back_ystart']
    back = 'M12.7 %sA%s %s 0 0 1 %s %sV%sA%s %s 0 0 1 %s %sH%s' % (
        f(ys), f(rt), f(rt), f(right), f(ys + rt), f(bottom - rb), f(rb), f(rb), f(right - rb), f(bottom), f(p['gal_back_x0']))
    (lx, ly), (px, py), (rx, ry), (ex, ey) = p['gal_hill_l'], p['gal_hill_peak'], p['gal_hill_r'], p['gal_hill_end']
    hill = 'M%s %sL%s %sQ%s %s %s %sL%s %s' % (f(lx), f(ly), f(px), f(py), f((px + rx) / 2), f(py - 1.15), f(rx), f(ry), f(ex), f(ey))
    sx, sy, sr = p['gal_sun']
    return (path(front, p['gal_stroke']) + path(back, p['gal_stroke'], ' stroke-linecap="round"') +
            path(hill, p['gal_hill'], ' stroke-linejoin="round" stroke-linecap="round"') +
            '<circle cx="%s" cy="%s" r="%s" fill="%s"/>' % (f(sx), f(sy), f(sr), INK))


def network():
    """Globe (circle + meridian ellipse + two parallels) with the lower-right quadrant x > 6.4, y > 7.4 left open for the monitor.
    The open part is drawn as explicit arcs/lines cut at that quadrant (no clip-path: QtSvg ignores it and would draw the whole globe)."""
    p = P
    cx, cy, r, rx, l1, l2 = p['net_cx'], p['net_cy'], p['net_r'], p['net_rx'], p['net_lat1'], p['net_lat2']
    X0, Y0 = 6.4, 7.4                                   # the quadrant that stays open
    chord = lambda y: (r * r - (y - cy) ** 2) ** 0.5
    circle_end = cy + r * (1 - ((X0 - cx) / r) ** 2) ** 0.5       # circle meets x = X0 (lower half)
    ell_x = cx + rx * (1 - ((Y0 - cy) / r) ** 2) ** 0.5            # meridian ellipse meets y = Y0 (right side)
    ell_end = cy + r * (1 - ((X0 - cx) / rx) ** 2) ** 0.5          # ... and x = X0 (lower half)
    circle_start = cx + chord(Y0)
    globe = (path('M%s %sA%s %s 0 1 0 %s %s' % (f(circle_start), f(Y0), f(r), f(r), f(X0), f(circle_end)), p['net_stroke']) +
             path('M%s %sA%s %s 0 1 0 %s %s' % (f(ell_x), f(Y0), f(rx), f(r), f(X0), f(ell_end)), p['net_thin']) +
             path('M%s %sH%sM%s %sH%s' % (f(cx - chord(l1)), f(l1), f(cx + chord(l1)), f(cx - chord(l2)), f(l2), f(X0)), p['net_thin']))
    solid = fill('M8.3 8.5H15.2A.8 .8 0 0 1 16 9.3V13.2A.8 .8 0 0 1 15.2 14H13.2V15H13.85V16H9.7V15H10.35V14H8.3A.8 .8 0 0 1 7.5 13.2V9.3A.8 .8 0 0 1 8.3 8.5Z')
    return globe + solid


# name -> (body, stroke widths used, kind)
G = {
    'addressbar-home': house,
    'addressbar-gallery': gallery,
    'addressbar-computer': monitor,
    'addressbar-network': network,
}


def svg_text(name):
    return HEAD + G[name]() + '</svg>\n'


def main():
    SVG.mkdir(parents=True, exist_ok=True)
    for name in G:
        (SVG / (name + '.svg')).write_text(svg_text(name), encoding='ascii')
        print('wrote', name + '.svg')


if __name__ == '__main__':
    sys.exit(main())
