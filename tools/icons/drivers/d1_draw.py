#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d1 (F1 pastas): writes the hand-drawn clean-room SVGs of the folder family into icons/clean/svg/.

Shapes are drawn here by hand (coordinates typed in; arcs/cubics chosen by eye and tuned against measured boxes);
colours come from d1_styles.json (single-pixel samples / plane fits of the reference crops; numbers only).
Nothing here reads an image or converts pixels to paths.

Art space for the 256 px art: the folder is 224 x 176 "ink" units placed at translate(16 40) in a 256 x 256 viewBox.
"""
import json
import math
from pathlib import Path

HERE = Path(__file__).resolve().parent
OUT = HERE.parents[2] / 'icons' / 'clean' / 'svg'
ST = json.loads((HERE / 'd1_styles.json').read_text())

# ------------------------------------------------------------------------------------------------ outlines (ink units)
BACK = ('M0,10 A10,10 0 0 1 10,0 H74 C80,0 82,5 88,9 C92,13 97,19 100,24 H212 A12,12 0 0 1 224,36 '
        'V167 A9,9 0 0 1 215,176 H9 A9,9 0 0 1 0,167 Z')
FRONT = ('M0,51 A11,11 0 0 1 11,40 H76 C86,40 98,28 102,28 H212 A12,12 0 0 1 224,40 V167 A9,9 0 0 1 215,176 '
         'H9 A9,9 0 0 1 0,167 Z')

BROWN = ('#CF9600', '#9F6A00')

# QtSvg (the renderer of the application) ignores clip-path / clipPath / mask, so no art here uses them: the two shapes that used to be
# a clipped copy of the front outline are written out as explicit paths (hand-computed from the outline above; every number is a
# corner of it, a shifted corner, or the chord of its bottom corner arcs).
def front_shifted(dy):
    """The front panel outline moved down by dy, cut by the original outline: the top edge is the shifted one (y + dy), the sides and the
    bottom (y 176, corner arcs of radius 9) are the original ones.  Same pixels as translate(0 dy) + clip-path of the original outline."""
    return ('M0,%g A11,11 0 0 1 11,%g H76 C86,%g 98,%g 102,%g H212 A12,12 0 0 1 224,%g V167 A9,9 0 0 1 215,176 H9 A9,9 0 0 1 0,167 Z'
            % (51 + dy, 40 + dy, 40 + dy, 28 + dy, 28 + dy, 40 + dy))


def front_band(h):
    """The bottom `h` units (<= 9) of the front outline: the strip y 176-h..176 between the side walls, closed by the corner arcs."""
    y0 = 176 - h
    dx = 9 - math.sqrt(81 - (167 - y0) ** 2) if y0 > 167 else 0.0
    xl, xr = (dx, 224 - dx) if y0 > 167 else (0, 224)
    if y0 <= 167:
        return 'M0,%g H224 V167 A9,9 0 0 1 215,176 H9 A9,9 0 0 1 0,167 Z' % y0
    return 'M%.3f,%g H%.3f A9,9 0 0 1 215,176 H9 A9,9 0 0 1 %.3f,%g Z' % (xl, y0, xr, xl, y0)


def head(vb='0 0 256 256'):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="%s">\n' % vb)


def lin(i, x1, y1, x2, y2, stops):
    s = ''.join('<stop offset="%s" stop-color="%s"%s/>' % (o, c, (' stop-opacity="%s"' % a) if a is not None else '')
                for o, c, a in stops)
    return '<linearGradient id="%s" gradientUnits="userSpaceOnUse" x1="%s" y1="%s" x2="%s" y2="%s">%s</linearGradient>' % (
        i, x1, y1, x2, y2, s)


def folder_body(key, band_h=4, hi_h=4, tab_shade=True, vm_band=False):
    """-> (defs, body) of the coloured folder, in ink units, using style `key`.

    vm_band: use the lip colours measured on the VM crops (`band_vm*`) instead of `band*` (the @32 art: its only evidence)."""
    s = ST[key]
    if vm_band:
        s = {**s, 'band_left': s['band_vm_left'], 'band': s['band_vm'], 'band_far': s['band_vm_far']}
    g = s['grad']
    defs = [
        lin('bk', 0, 0, 205, 0, [(0, s['tab_left'], None), (0.39, s['tab_mid'], None), (0.57, s['rim'], None), (1, s['rim_right'], None)]),
        # shadow of the front panel on the tab: [offset 0..1 over y 24..40, opacity]; the yellow folder has a measured non-linear ramp
        # (d1_styles_hand.json), the coloured ones keep the straight ramp that already fit their crops
        lin('sh', 0, 24, 0, 40, [(o, s['shade'], a) for o, a in s.get('shade_ramp', [[0, 0], [1, 1]])]),
        lin('hi', 20, 0, 205, 0, [(0, s['hi_left'], None), (0.5, s['hi_right'], None), (1, s['hi_far'], None)]),
        # the gradient follows the panel it paints: it used to sit inside translate(0 hi_h), so its y moves down by hi_h as well
        lin('mn', g['x1'], g['y1'] + hi_h, g['x2'], g['y2'] + hi_h, [(0, g['c0'], None), (1, g['c1'], None)]),
        lin('bd', 20, 0, 205, 0, [(0, s['band_left'], None), (0.52, s['band'], None), (1, s['band_far'], None)]),
    ]
    body = ['<path d="%s" fill="url(#bk)"/>' % BACK]
    if tab_shade:
        body.append('<path d="M0,24 H100 V40 H0 Z" fill="url(#sh)"/>')
    body.append('<path d="%s" fill="url(#hi)"/>' % FRONT)
    body.append('<path d="%s" fill="url(#mn)"/>' % front_shifted(hi_h))
    ov = s.get('overlay')
    if ov:
        defs.append('<radialGradient id="ov" gradientUnits="userSpaceOnUse" cx="%s" cy="%s" r="%s">%s</radialGradient>' % (
            ov['cx'], ov['cy'] + hi_h, ov['r'], ''.join('<stop offset="%s" stop-color="%s" stop-opacity="%s"/>' % tuple(t) for t in ov['stops'])))
        body.append('<path d="%s" fill="url(#ov)"/>' % front_shifted(hi_h))
    body.append('<path d="%s" fill="url(#bd)"/>' % front_band(band_h))
    return defs, body


def wrap(defs, body, opacity=None, vb='0 0 256 256', tr='translate(16 40)'):
    o = ' opacity="%s"' % opacity if opacity else ''
    return (head(vb) + '<defs>' + ''.join(defs) + '</defs>\n<g transform="%s"%s>\n' % (tr, o) + '\n'.join(body) + '\n</g>\n</svg>\n')


def emblem_brown_defs():
    return [lin('em', 50, 50, 175, 155, [(0, BROWN[0], None), (1, BROWN[1], None)])]


# ------------------------------------------------------------------------------------------------ emblems (ink units)
def star(cx, cy, R, r, rot=-90):
    pts = []
    for k in range(10):
        a = math.radians(rot + 36 * k)
        rr = R if k % 2 == 0 else r
        pts.append('%.1f,%.1f' % (cx + rr * math.cos(a), cy + rr * math.sin(a)))
    return 'M' + ' L'.join(pts) + ' Z'


def em_contacts():
    return ['<path fill="url(#em)" fill-rule="evenodd" d="M61,103 A51,51 0 1 1 163,103 A51,51 0 1 1 61,103 Z '
            'M93.5,84 A18.5,18 0 1 0 130.5,84 A18.5,18 0 1 0 93.5,84 Z '
            'M80,115 Q80,107 88,107 H136 Q144,107 144,115 V122 Q144,139 126,139 H98 Q80,139 80,122 Z"/>']


def em_favorites():
    return ['<path fill="url(#em)" stroke="url(#em)" stroke-width="7" stroke-linejoin="round" d="%s"/>' % star(112, 104.5, 47, 24)]


def em_games():
    return ['<path fill="url(#em)" fill-rule="evenodd" d="M90,64.5 H134 A35.25,35.25 0 0 1 134,135 H90 A35.25,35.25 0 0 1 90,64.5 Z '
            'M83.5,89.5 H88.5 V98.5 H97.5 V103.5 H88.5 V112.5 H83.5 V103.5 H74.5 V98.5 H83.5 Z '
            'M138.5,81.5 A8.5,8.5 0 1 1 138.5,98.5 A8.5,8.5 0 1 1 138.5,81.5 Z '
            'M128.5,101 A8.5,8.5 0 1 1 128.5,118 A8.5,8.5 0 1 1 128.5,101 Z"/>']


def em_links():
    k = 'fill="none" stroke="url(#em)" stroke-width="13" stroke-linecap="round"'
    return ['<path %s d="M103,76 H86 A27,27 0 0 0 86,130 H103"/>' % k,
            '<path %s d="M121,76 H138 A27,27 0 0 1 138,130 H121"/>' % k,
            '<path fill="none" stroke="url(#em)" stroke-width="11.5" stroke-linecap="round" d="M89.5,103 H135"/>']


def em_search():
    k = 'fill="none" stroke="url(#em)" stroke-width="13" stroke-linecap="round"'
    return ['<circle cx="105" cy="91" r="35.5" %s/>' % k, '<path %s d="M131,117 L162,148"/>' % k]


def em_downloads():
    k = 'fill="none" stroke="#F8FFFF" stroke-width="10" stroke-linecap="round" stroke-linejoin="round"'
    return ['<path %s d="M112,57.5 V133 M82,106 L112,136 L142,106"/>' % k, '<path %s d="M80,151 H144"/>' % k]


def shadow(items, fill, offs=(2, 4, 6), op=0.05):
    """soft drop shadow: stacked low-opacity black copies at growing offsets (cumulative opacity falls off with distance), then the shapes."""
    return ['<g fill="#000000" opacity="%s" transform="translate(0 %s)">%s</g>' % (op, o, ''.join(items)) for o in offs] + \
           ['<g fill="%s">%s</g>' % (fill, ''.join(items))]


def em_documents():
    return shadow(['<rect x="58.5" y="60.5" width="55.5" height="9" rx="4.5"/>',
                   '<rect x="58.5" y="86.5" width="55.5" height="9" rx="4.5"/>',
                   '<rect x="130.5" y="60.5" width="35.5" height="35.5" rx="7"/>',
                   '<rect x="58.5" y="112" width="107.5" height="9" rx="4.5"/>',
                   '<rect x="58.5" y="138" width="107.5" height="9" rx="4.5"/>'], '#FFFFFF')


def em_pictures_defs():
    return [lin('mt', 0, 95, 0, 172, [(0, '#F8FAFF', None), (1, '#D4E2FF', None)])]


def em_pictures():
    return ['<circle cx="141.5" cy="61.5" r="12" fill="#F2F2F2"/>',
            '<path fill="url(#mt)" d="M31,172 L104,95 Q109.5,89.5 115,95 L189,172 Z"/>']


def em_music():
    return shadow(['<circle cx="98" cy="137" r="21"/>', '<rect x="112" y="48" width="7" height="92"/>',
                   '<path d="M112,47.5 L146,55.5 Q153.5,57.5 153.5,65 V84 Q153.5,87.5 149.5,86.3 L118,76.5 V60 Z"/>'], '#FAFAFA', (3, 7, 11), 0.07)


def em_videos_defs():
    return [lin('fs', 0, 53, 0, 162, [(0, '#5E438F', None), (1, '#3A2A60', None)]),
            lin('pl', 87, 64, 150, 148, [(0, '#FFFFFF', None), (1, '#E4D3FA', None)])]


def em_videos():
    out = []
    for x in (11, 189):
        for y in (53, 96, 139):
            out.append('<rect x="%d" y="%d" width="23" height="23" rx="4.5" fill="url(#fs)"/>' % (x, y))
    out.append('<path fill="url(#pl)" stroke="url(#pl)" stroke-width="8" stroke-linejoin="round" d="M91,68 L145,105 L91,143 Z"/>')
    return out


def em_desktop():
    # taskbar strip: rows 160-172 of the 256 art (dark #0A4464 -> #084163 down the strip on the VM crop); the 4 unit bottom lip below it keeps the
    # folder's own lip colour (#0E5299 on the crop). It used to run to y 176 and cover the lip (edge dE 25.6 against the 256 px crop).
    return ['<path d="M0,160 H224 V172 H0 Z" fill="#0A4464"/>',
            '<rect x="11" y="57.5" width="13" height="13" rx="3" fill="#F9FCFF"/>',
            '<rect x="11" y="79" width="13" height="13" rx="3" fill="#F9FCFF"/>',
            '<circle cx="197" cy="166" r="3.2" fill="#FEFFFF"/><circle cx="208" cy="166" r="3.2" fill="#FEFFFF"/>']


# ------------------------------------------------------------------------------------------------ zip emblem
def em_zip_defs():
    return [lin('zt', 0, 100, 0, 112, [(0, '#FBFBFB', None), (1, '#A8A8A8', None)]),
            lin('zu', 0, 106, 0, 118, [(0, '#FBFBFB', None), (1, '#ACACAC', None)]),
            lin('zb', 17, 99, 40, 167, [(0, '#D4D4D4', None), (0.5, '#BEBEBE', None), (1, '#9C9C9C', None)]),
            lin('zh', 0, 93, 36, 126, [(0, '#D8D8D8', None), (1, '#A9A9A9', None)]),
            lin('zr', 0, 105, 0, 113, [(0, '#C8C8C8', None), (1, '#A0A0A0', None)]),
            lin('zc', 208, 0, 221, 0, [(0, '#D3D3D3', None), (1, '#AAAAAA', None)]),
            lin('zk', 0, 97, 0, 121, [(0, '#D6D6D6', None), (1, '#A3A3A3', None)]),
            '<linearGradient id="zs" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#70500D"/><stop offset="0.35" stop-color="#70500D"/>'
            '<stop offset="0.8" stop-color="#966A11"/><stop offset="1" stop-color="#966A11"/></linearGradient>']


def em_zip(pitch=12.4, x0=39.8, tw=5.8):
    """zipper at 256 px: rail 99-119.4, teeth pitch 12.4 (top row 100-112, bottom row 106-118), slider on the left, end cap on the right.
    Coordinates measured in the 300 % crop (ink units)."""
    k = range(14)
    n = int(170 / pitch)
    shade = ''.join('M%.1f,99.2 h%.1f v20.2 h-%.1f Z ' % (x0 + tw - 0.5 + pitch * i, pitch * 0.55, pitch * 0.55) for i in range(n))
    top = ''.join('M%.1f,100 h%.1f v11.8 h-%.1f Z ' % (x0 + pitch * i, tw, tw) for i in range(n))
    bot = ''.join('M%.1f,106 h%.1f v11.8 h-%.1f Z ' % (x0 + pitch / 2 + pitch * i, tw, tw) for i in range(n - 1))
    return ['<rect x="17" y="99.2" width="192" height="20.2" fill="#966A11"/>',
            '<path d="%s" fill="url(#zs)"/>' % shade,
            '<path d="%s" fill="url(#zt)"/>' % top, '<path d="%s" fill="url(#zu)"/>' % bot,
            '<path d="M208,98 H221 V119.8 H208 Z" fill="url(#zc)"/><path d="M208,109 H221" stroke="#F0F0F0" stroke-width="1.2" fill="none"/>',
            '<path d="M221,97 H226 Q227,97 227,98 V120 Q227,121 226,121 H221 Z" fill="url(#zk)"/>',
            '<path d="M7,93.5 L36,96.3 V125.7 H5 Q0.7,125.7 0.7,121 V98 Q0.7,93.5 7,93.5 Z" fill="url(#zh)"/>',
            '<path fill="url(#zb)" fill-rule="evenodd" d="M22,99 H35 Q40,99 40,104 V162 Q40,167 35,167 H22 Q17,167 17,162 V104 Q17,99 22,99 Z '
            'M22.5,150 H35.2 V161.5 H22.5 Z"/>',
            '<rect x="22" y="104.7" width="13.6" height="11" fill="#7E7E7E"/>',
            '<rect x="6.8" y="105.7" width="24.4" height="7" fill="url(#zr)"/>']


# ------------------------------------------------------------------------------------------------ 16 px art
B16 = 'M0,1 Q0,0 1,0 H6.2 Q7,0 7.5,1.2 L7.9,2 H14 Q15,2 15,3 V12 Q15,13 14,13 H1 Q0,13 0,12 Z'
F16 = 'M0,5 Q0,4 1,4 H6.4 Q7.2,4 7.6,3.4 L8,3 H14 Q15,3 15,4 V12 Q15,13 14,13 H1 Q0,13 0,12 Z'
F16_SHIFT1 = 'M0,6 Q0,5 1,5 H6.4 Q7.2,5 7.6,4.4 L8,4 H14 Q15,4 15,5 V12 Q15,13 14,13 H1 Q0,13 0,12 Z'   # F16 down by 1, cut by F16
F16_BAND = 'M0,12 H15 Q15,13 14,13 H1 Q0,13 0,12 Z'                                                       # F16 below y 12


def folder16_parts():
    defs = [lin('b', 0, 0, 15, 0, [(0, '#F5B205', None), (1, '#EDAD13', None)]),
            lin('h', 0, 0, 15, 0, [(0, '#FFEBB0', None), (1, '#FFE090', None)]),
            lin('m', 0, 5, 7.6, 18.3, [(0, '#FFE7A1', None), (1, '#FFC72E', None)]),   # starts 1 px lower: it follows F16_SHIFT1
            lin('d', 0, 0, 15, 0, [(0, '#E7A91D', None), (1, '#E0A42B', None)])]
    body = ['<path d="%s" fill="url(#b)"/>' % B16, '<path d="%s" fill="url(#h)"/>' % F16,
            '<path d="%s" fill="url(#m)"/>' % F16_SHIFT1,
            '<path d="%s" fill="url(#d)"/>' % F16_BAND]
    return defs, body


def zip16():
    """16 px: band rows 7-9 (x 4-14) with 1 px gold/white teeth in a checker, slider x 1-3 rows 7-13 with a hole pixel."""
    gold = ''.join('M%d,7 h1 v1 h-1 Z ' % x for x in (4, 6, 8, 10, 12)) + ''.join('M%d,9 h1 v1 h-1 Z ' % x for x in (5, 7, 9, 11, 13))
    return [lin('sl', 0, 7, 0, 14, [(0, '#F8F8F8', None), (0.35, '#DDDDDD', None), (1, '#A5A5A5', None)]),
            '<rect x="4" y="7" width="11" height="1" fill="#E6E6E6"/><rect x="4" y="8" width="11" height="1" fill="#CECECE"/>'
            '<rect x="4" y="9" width="11" height="1" fill="#CCCCCC"/>', '<path d="%s" fill="#9B8340"/>' % gold,
            '<rect x="14" y="7" width="1" height="3" fill="#C8C8C8"/>',
            '<rect x="0" y="7" width="1" height="3" fill="#B0B0B0"/><rect x="1" y="7" width="3" height="7" fill="url(#sl)"/>',
            '<rect x="2" y="8" width="1" height="1" fill="#747474"/><rect x="2" y="12" width="1" height="1" fill="#74550E"/>']


def zip32():
    """32 px art in px units: 3 px band (rows 12-14) with 2 px teeth, slider x 0-5 rows 11-20 with a 2x2 hole, 3 px end cap."""
    a = ''.join('M%d,13 h2 v1 h-2 Z ' % x for x in range(7, 25, 4))      # AD teeth (row 13)
    b = ''.join('M%d,13 h2 v1 h-2 Z ' % x for x in range(5, 26, 4))      # 99 teeth (row 13)
    c = ''.join('M%d,14 h2 v1 h-2 Z ' % x for x in range(7, 25, 4))      # gold (row 14)
    d = ''.join('M%d,14 h2 v1 h-2 Z ' % x for x in range(5, 26, 4))      # CC (row 14)
    return ['<g transform="scale(8)">',
            lin('s2', 0, 11, 0, 21, [(0, '#D8D8D8', None), (1, '#B2B2B2', None)]).replace('userSpaceOnUse', 'userSpaceOnUse'),
            '<rect x="6" y="12" width="20" height="1" fill="#C2A44D"/><rect x="6" y="13" width="20" height="2" fill="#999999"/>',
            '<path d="%s" fill="#ADADAD"/><path d="%s" fill="#999999"/><path d="%s" fill="#85712F"/><path d="%s" fill="#CCCCCC"/>' % (a, b, c, d),
            '<rect x="26" y="12" width="3" height="3" fill="#B2B2B2"/>',
            '<rect x="0" y="11" width="6" height="5" fill="#C2C2C2"/><rect x="2" y="11" width="4" height="10" fill="url(#s2)"/>',
            '<rect x="3" y="19" width="2" height="2" fill="#D4B35A"/>', '</g>']


def shared_badge(scale=1.0):
    return ['<circle cx="12.2" cy="10.4" r="3.6" fill="#1F7FD6"/>',
            '<circle cx="11" cy="9.3" r="0.9" fill="#FFFFFF"/><circle cx="13.5" cy="9.3" r="0.9" fill="#FFFFFF"/>',
            '<path d="M9.6,12.6 Q9.6,10.9 11,10.9 Q12.2,10.9 12.2,12.6 Z M12.2,12.6 Q12.2,10.9 13.5,10.9 Q14.8,10.9 14.8,12.6 Z" fill="#FFFFFF"/>']


def svg16(defs, body, tr='translate(0 2)', opacity=None):
    o = ' opacity="%s"' % opacity if opacity else ''
    return head('0 0 16 16') + '<defs>' + ''.join(defs) + '</defs>\n<g transform="%s"%s>\n' % (tr, o) + '\n'.join(body) + '\n</g>\n</svg>\n'


def e16_desktop():
    d = [lin('g', 0, 1, 15, 10, [(0, '#3FDDE5', None), (1, '#0E7BC2', None)])]
    b = ['<rect x="0" y="0" width="15" height="12" rx="1" fill="url(#g)"/>', '<rect x="0.6" y="0" width="13.8" height="1" fill="#8CE5EF"/>',
         '<rect x="0" y="11" width="15" height="1" fill="#094363"/>',
         '<rect x="11" y="11" width="1" height="1" fill="#A8BAC7"/><rect x="13" y="11" width="1" height="1" fill="#A8BAC7"/>',
         '<rect x="2" y="4" width="2" height="1" fill="#1F7F9C" opacity="0.85"/><rect x="2" y="7" width="2" height="1" fill="#1F7F9C" opacity="0.85"/>',
         '<rect x="2" y="2" width="2" height="2" fill="#FFFFFF"/><rect x="2" y="5" width="2" height="2" fill="#FFFFFF"/>']
    return svg16(d, b, 'translate(0 2)')


def e16_downloads():
    d = [lin('g', 0, 0, 12, 16, [(0, '#3BD08E', None), (1, '#05898F', None)])]
    k = 'fill="none" stroke="url(#g)" stroke-width="2" stroke-linejoin="round"'
    b = ['<rect x="5" y="0" width="2" height="9" fill="url(#g)"/>', '<path %s d="M1.7,7.7 L6,12 L10.3,7.7"/>' % k,
         '<rect x="0" y="14" width="12" height="1" fill="#37CD90"/><rect x="0" y="15" width="12" height="1" fill="#14AB9D"/>']
    return svg16(d, b, 'translate(2 0)')


def e16_documents():
    d = [lin('g', 0, 0, 12, 16, [(0, '#BCCCDC', None), (1, '#6A86A4', None)])]
    ln = '<rect x="2" y="4" width="4" height="1"/><rect x="2" y="6" width="4" height="1"/><rect x="7" y="4" width="3" height="3"/>' \
         '<rect x="2" y="8" width="8" height="1"/><rect x="2" y="10" width="8" height="1"/>'
    b = ['<rect x="0" y="0" width="12" height="16" rx="1" fill="url(#g)"/>', '<rect x="1" y="0" width="10" height="1" fill="#CBD7E3" opacity="0.8"/>',
         '<rect x="1" y="15" width="10" height="1" fill="#4F6174" opacity="0.8"/>',
         '<g fill="#000000" opacity="0.14" transform="translate(0 1)">%s</g>' % ln, '<g fill="#FFFFFF">%s</g>' % ln]
    return svg16(d, b, 'translate(2 0)')


def e16_pictures():
    d = [lin('g', 0, 1, 0, 13, [(0, '#1896DD', None), (1, '#0567B8', None)]), lin('m', 0, 7, 0, 13, [(0, '#F8FBFF', None), (1, '#E8F5FF', None)])]
    b = ['<rect x="0" y="0" width="14" height="14" rx="1" fill="url(#g)"/>', '<rect x="0.5" y="0" width="13" height="1" fill="#69BCEA"/>',
         '<rect x="0" y="13" width="14" height="1" fill="#134A72"/>',
         '<path d="M0.6,13 L6.85,7 L13.1,13 Z" fill="url(#m)"/>', '<circle cx="10" cy="3" r="1.4" fill="#F4F9FF"/>']
    return svg16(d, b, 'translate(1 1)')


def e16_music():
    d = [lin('g', 0, 0, 15, 16, [(0, '#F8935F', None), (0.55, '#D8786F', None), (1, '#A868A8', None)])]
    note = ('<circle cx="6.7" cy="10.9" r="2.1"/><rect x="8" y="3.6" width="1.1" height="7.8"/><path d="M8,3.3 L11,4.2 V6 L8,5.2 Z"/>')
    b = ['<ellipse cx="7.5" cy="8" rx="7.5" ry="8" fill="url(#g)"/>', '<g fill="#6A2A5A" opacity="0.16" transform="translate(1 1)">%s</g>' % note,
         '<g fill="#FAFAFA">%s</g>' % note]
    return svg16(d, b, 'translate(0 0)')


def e16_videos():
    d = [lin('g', 0, 1, 0, 15, [(0, '#B97CF7', None), (1, '#8E4BEB', None)])]
    b = ['<rect x="0" y="0" width="14" height="16" rx="1" fill="url(#g)"/>', '<rect x="0.5" y="0" width="13" height="1" fill="#D0A9F8"/>',
         '<rect x="0" y="15" width="14" height="1" fill="#653C9D"/>']
    for y in (3, 7, 11):
        b.append('<rect x="1" y="%s" width="2" height="2" rx="0.4" fill="#4A3474"/><rect x="11" y="%s" width="2" height="2" rx="0.4" fill="#4A3474"/>' % (y, y))
    b.append('<path d="M5.2,5.3 L9.5,8 L5.2,10.7 Z" fill="#F3F3F4" stroke="#F3F3F4" stroke-width="0.5" stroke-linejoin="round"/>')
    return svg16(d, b, 'translate(1 0)')


# ------------------------------------------------------------------------------------------------ libraries (224 x ~215 ink)
def plate(pt):
    return [lin('pt', 0, pt, 0, pt + 15, [(0, '#35B8EB', None), (1, '#2EB0E6', None)]),
            lin('pf', 0, pt + 15, 0, pt + 30, [(0, '#0175D0', None), (1, '#095FAF', None)]),
            ], ['<path d="M15,%d H208 L223,%d H0 Z" fill="url(#pt)"/>' % (pt, pt + 15),
                '<path d="M0,%d H223 V%d Q223,%d 219,%d H4 Q0,%d 0,%d Z" fill="url(#pf)"/>' % (pt + 15, pt + 26, pt + 30, pt + 30, pt + 30, pt + 26)]


def lib_documents():
    pd, pb = plate(185)
    d = pd + [lin('sg', 44, 6, 170, 180, [(0, '#B2C4D5', None), (1, '#6A87A5', None)])]
    b = ['<rect x="40" y="0" width="144" height="192" rx="13" fill="url(#sg)"/>'] + pb
    b += shadow(['<rect x="64" y="52" width="48" height="12" rx="6"/>', '<rect x="64" y="76" width="48" height="12" rx="6"/>',
                 '<rect x="124" y="52" width="36" height="36" rx="8"/>', '<rect x="64" y="100" width="96" height="12" rx="6"/>',
                 '<rect x="64" y="124" width="96" height="12" rx="6"/>'], '#FFFFFF')[-1:]
    return d, b


def lib_pictures():
    pd, pb = plate(162)
    d = pd + [lin('rg', 0, 0, 0, 165, [(0, '#1B9BE2', None), (1, '#0567B8', None)]), lin('mt', 0, 89, 0, 165, [(0, '#FFFFFF', None), (1, '#E4EEFF', None)])]
    b = ['<rect x="27" y="0" width="170" height="165" rx="14" fill="url(#rg)"/>', '<circle cx="153" cy="41" r="15" fill="#F2F2F2"/>',
         '<path d="M32,165 L104,92 Q113,84 122,92 L189,165 Z" fill="url(#mt)"/>'] + pb
    return d, b


def lib_music():
    pd, pb = plate(185)
    d = pd + [lin('dg', 30, 10, 190, 190, [(0, '#F58C5A', None), (0.6, '#D4776E', None), (1, '#A868A8', None)])]
    b = ['<circle cx="112" cy="96" r="96" fill="url(#dg)"/>'] + pb
    b += ['<g fill="#FAFAFA"><circle cx="79" cy="143" r="19"/><circle cx="135" cy="120" r="19"/>',
          '<path d="M94,139 V70 L150,54 V116 H132 V82 L112,88 V139 Z"/></g>']
    return d, b


def lib_videos():
    pd, pb = plate(185)
    d = pd + [lin('vg', 0, 0, 0, 192, [(0, '#BF84FE', None), (1, '#843FD9', None)]), lin('hg', 0, 13, 0, 181, [(0, '#5E438F', None), (1, '#3A2A60', None)]),
              lin('pg', 88, 66, 150, 130, [(0, '#FFFFFF', None), (1, '#E4D3FA', None)])]
    b = ['<rect x="27" y="0" width="170" height="192" rx="14" fill="url(#vg)"/>']
    for x in (40, 160):
        for y in (13, 49, 85, 121, 157):
            b.append('<rect x="%d" y="%d" width="24" height="24" rx="4" fill="url(#hg)"/>' % (x, y))
    b.append('<path d="M92,70 L146,98 L92,126 Z" fill="url(#pg)" stroke="url(#pg)" stroke-width="8" stroke-linejoin="round"/>')
    return d, b + pb


# ------------------------------------------------------------------------------------------------ libraries @48 (px units)
CUT48 = 40   # content of the 48 px libraries ends at y 40 (measured on the 48 px crops); no clip-path (QtSvg ignores it): shapes that would
             # cross it are written already cut (rrect_cut)


def rrect_cut(x, w, h, r, cut):
    """Rounded rect x..x+w, y 0..h (radius r) cut flat at y=cut (> h - r): the explicit path of the rect clipped by a rectangle."""
    dx = math.sqrt(r * r - (cut - (h - r)) ** 2)
    return ('M%g,0 H%g A%g,%g 0 0 1 %g,%g V%g A%g,%g 0 0 1 %.3f,%g H%.3f A%g,%g 0 0 1 %g,%g V%g A%g,%g 0 0 1 %g,0 Z'
            % (x + r, x + w - r, r, r, x + w, r, h - r, r, r, x + w - r + dx, cut, x + r - dx, r, r, x, h - r, r, r, r, x + r))


def lib48(content_defs, content, dy=0):
    """48 px library art in pixel units (ink 42 x 44 at translate(3 2)); plate: top face y 38.4-41, front 41-44 (dy shifts it up for Pictures).
    Content is drawn over the plate's top face and ends at the front face (y 40, measured on the 48 px crops)."""
    t, f = 38.4 + dy, 41 + dy
    defs = [lin('pt', 0, t, 0, f, [(0, '#35B8EB', None), (1, '#2EB0E6', None)]),
            lin('pf', 0, f, 0, f + 3, [(0, '#0173CC', None), (0.5, '#0569BD', None), (1, '#0B5AA0', None)]),
            ] + content_defs
    body = ['<path d="M2.2,%s H39.8 L42,%s H0 Z" fill="url(#pt)"/>' % (t, f),
            '<path d="M0,%s H42 V%s Q42,%s 41.2,%s H0.8 Q0,%s 0,%s Z" fill="url(#pf)"/>' % (f, f + 2.2, f + 3, f + 3, f + 3, f + 2.2),
            ] + content
    return defs, body


def w48(defs, body):
    return head('0 0 48 48') + '<defs>' + ''.join(defs) + '</defs>\n<g transform="translate(3 2)">\n' + '\n'.join(body) + '\n</g>\n</svg>\n'


def l48_documents():
    c = [lin('sg', 6, 3, 35, 37, [(0, '#B3C4D6', None), (1, '#6986A3', None)]),
         '<path d="%s" fill="url(#sg)"/>' % rrect_cut(6, 30, 41, 3, CUT48),
         '<g fill="#FFFFFF"><rect x="11" y="12" width="10" height="2"/><rect x="11" y="17" width="10" height="2"/><rect x="24" y="12" width="7" height="7" rx="1.5"/>'
         '<rect x="11" y="22" width="20" height="2"/><rect x="11" y="27" width="20" height="2"/></g>']
    return lib48([], c)


def l48_pictures():
    d = [lin('rg', 3, 2, 36, 32, [(0, '#1C9EE3', None), (1, '#0568BB', None)]), lin('mt', 0, 19, 0, 36, [(0, '#F8FBFF', None), (1, '#E5F3FF', None)])]
    c = ['<rect x="3" y="0" width="36" height="35.2" rx="3" fill="url(#rg)"/>', '<circle cx="30" cy="9" r="3.1" fill="#F2F2F2"/>',
         '<path d="M21.5,19.3 Q22,19 22.5,19.5 L37.4,35.6 H5.6 Z" fill="url(#mt)"/>']
    return lib48(d, c, dy=-3)


def l48_music():
    d = [lin('dg', 3, 3, 36, 36, [(0, '#F58B55', None), (0.5, '#D4776E', None), (1, '#A868A8', None)])]
    c = ['<circle cx="20.5" cy="20" r="20" fill="url(#dg)"/>',
         '<g fill="#FAFAFA"><circle cx="14.5" cy="28.4" r="3.7"/><circle cx="25.4" cy="24.5" r="3.7"/><rect x="16" y="12" width="2" height="16"/>'
         '<rect x="27" y="8" width="2" height="17"/><path d="M16,11.7 L29,6.8 V13.4 L16,18 Z"/></g>']
    return lib48(d, c)


def l48_videos():
    d = [lin('vg', 0, 0, 0, 38, [(0, '#BD81F8', None), (1, '#8E4BEA', None)]), lin('hg', 0, 3, 0, 36, [(0, '#5B418B', None), (1, '#3C2B63', None)]),
         lin('pg', 0, 13, 0, 27, [(0, '#FBFBFB', None), (1, '#E8E8E8', None)])]
    c = ['<path d="%s" fill="url(#vg)"/>' % rrect_cut(4, 34, 41, 2.6, CUT48)]
    for x in (6, 31):
        for y in (3, 10, 17, 24, 31):
            c.append('<rect x="%d" y="%d" width="5" height="5" rx="0.6" fill="url(#hg)"/>' % (x, y))
    c.append('<path d="M16.4,13.3 L28.3,20 L16.4,26.7 Z" fill="url(#pg)" stroke="url(#pg)" stroke-width="1" stroke-linejoin="round"/>')
    return lib48(d, c)


# ------------------------------------------------------------------------------------------------ home (16 px based)
def home_art(scalable=False):
    """house of the navigation pane (16 px; ink 16 x 15): grey wall with a 4 px door opening, orange roof band 2 px thick."""
    d = [lin('rf', 0, 0, 0, 9, [(0, '#EE8308', None), (0.5, '#E56B05', None), (1, '#D44700', None)]), lin('bd', 1, 3, 15, 15, [(0, '#CCCCCC', None), (1, '#A4A4A4', None)])]
    # Keep the scalable (unmeasured) art unchanged; its inset already contains the roof.
    left, right = ('-0.1', '16.1') if scalable else ('0', '16')
    b = ['<path fill="url(#bd)" fill-rule="evenodd" d="M8,2.4 L15,9.4 V15 H10 V9.2 H6 V15 H1 V9.4 Z"/>',
         f'<path d="M{left},8.3 L8,0.1 L{right},8.3 L14.2,9.1 L8,2.9 L1.8,9.1 Z" fill="url(#rf)"/>']
    return svg16(d, b, 'translate(1 1.5) scale(0.875)' if scalable else 'translate(0 0.5)')


# ------------------------------------------------------------------------------------------------ files
def write(name, text):
    (OUT / name).write_text(text)


TR32 = 'translate(16 40)'          # 256 art at 32 px: the ink box starts on pixel (2, 5) and the 4 unit lip is 0.5 px -> 8 units = 1 px
TR48 = 'translate(16 42.667)'      # 256 art at 48 px: pixel-aligned (ink rows 8-41), so the bottom lip is exactly one pixel row: 16/3 units
BAND48 = round(16 / 3, 4)


def yellow_variants():
    """-> {file stem: svg text} of the yellow folder family at 32 and 48 px (the 16 px art is separate).

    The scalable art has a 4 unit lip (0.75 px at 48 px: a sub-pixel line); the light scheme needs the lip to reach 3:1 and a sub-pixel line cannot,
    so at 32 and 48 px the lip is one whole pixel row, as the VM shows it at those sizes (lip colour of the VM crops).  Same hand-drawn outlines,
    only the band heights and the vertical offset (pixel alignment) differ: derived grid variants, not new measurements."""
    out = {}
    emblems = {'folder-contacts': em_contacts(), 'favorites': em_favorites(), 'folder-saved-games': em_games(), 'folder-links': em_links(),
               'folder-searches': em_search()}
    for px, band, tr in ((32, 8, TR32), (48, BAND48, TR48)):
        d, b = folder_body('folder', band_h=band, hi_h=band, vm_band=True)
        plain = wrap(d, b, tr=tr)
        for n in ('folder', 'folder-empty', 'folder-with-items', 'folder-open'):
            out['%s@%d' % (n, px)] = plain
        out['folder-hidden@%d' % px] = wrap(d, b, opacity='0.5', tr=tr)
        for n, em in emblems.items():
            out['%s@%d' % (n, px)] = wrap(d + emblem_brown_defs(), b + em, tr=tr)
        if px == 32:
            z = zip32()
            out['folder-zip@32'] = wrap(d + [z[1]], b + [z[0]] + z[2:], tr=tr)
        else:
            out['folder-zip@48'] = wrap(d + em_zip_defs(), b + em_zip(), tr=tr)
        out['shared-folder@%d' % px] = wrap(d, b + ['<g transform="translate(120 100) scale(6.2)">%s</g>' % ''.join(shared_badge())], tr=tr)
    return out


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    # --- plain folder family (256-art; @32/@48 = 1 px lip, see yellow_variants)
    d, b = folder_body('folder')
    base = wrap(d, b)
    for n in ('folder', 'folder-empty', 'folder-with-items', 'folder-open'):
        write(n + '.svg', base)
    write('folder-hidden.svg', wrap(d, b, opacity='0.5'))
    for stem, text in yellow_variants().items():
        write(stem + '.svg', text)
    # --- special folders: folder colours + emblem
    specs = {
        'folder-contacts': ('folder', em_contacts(), emblem_brown_defs()),
        'favorites': ('folder', em_favorites(), emblem_brown_defs()),
        'folder-saved-games': ('folder', em_games(), emblem_brown_defs()),
        'folder-links': ('folder', em_links(), emblem_brown_defs()),
        'folder-searches': ('folder', em_search(), emblem_brown_defs()),
        'downloads': ('downloads', em_downloads(), []),
        'documents': ('documents', em_documents(), []),
        'pictures': ('pictures', em_pictures(), em_pictures_defs()),
        'music': ('music', em_music(), []),
        'videos': ('videos', em_videos(), em_videos_defs()),
        'desktop': ('desktop', em_desktop(), []),
    }
    for n, (key, em, edefs) in specs.items():
        d, b = folder_body(key)
        write(n + '.svg', wrap(d + edefs, b + em))
    # zip
    d, b = folder_body('folder')
    write('folder-zip.svg', wrap(d + em_zip_defs(), b + em_zip()))
    # 16 px: plain folder family
    d, b = folder16_parts()
    plain16 = svg16(d, b)
    for n in ('folder', 'folder-empty', 'folder-with-items', 'folder-open', 'folder-contacts', 'favorites', 'folder-saved-games',
              'folder-links', 'folder-searches'):
        write(n + '@16.svg', plain16)
    write('folder-hidden@16.svg', svg16(d, b, opacity='0.5'))
    write('folder-zip@16.svg', svg16(d, b + zip16()))
    write('shared-folder@16.svg', svg16(d, b + shared_badge()))
    # 16 px: bare emblems (Windows shows the emblem only at 16 px for these)
    for n, f in (('desktop', e16_desktop), ('downloads', e16_downloads), ('documents', e16_documents), ('pictures', e16_pictures),
                 ('music', e16_music), ('videos', e16_videos)):
        write(n + '@16.svg', f())
    # shared folder (not captured: folder + generic sharing badge, approximate)
    d, b = folder_body('folder')
    write('shared-folder.svg', wrap(d, b + ['<g transform="translate(120 100) scale(6.2)">%s</g>' % ''.join(shared_badge())]))
    # libraries
    for n, f in (('library-documents', lib_documents), ('library-pictures', lib_pictures), ('library-music', lib_music), ('library-videos', lib_videos)):
        d, b = f()
        write(n + '.svg', wrap(d, b, vb='0 0 256 256', tr='translate(16 20)'))
    for n, f in (('library-documents', l48_documents), ('library-pictures', l48_pictures), ('library-music', l48_music),
                 ('library-videos', l48_videos)):
        d, b = f()
        write(n + '@48.svg', w48(d, b))
    write('home@16.svg', home_art())
    write('home.svg', home_art(scalable=True))


if __name__ == '__main__':
    main()
