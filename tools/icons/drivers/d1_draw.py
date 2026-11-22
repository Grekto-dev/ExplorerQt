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


def head(vb='0 0 256 256'):
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="%s">\n' % vb)


def lin(i, x1, y1, x2, y2, stops):
    s = ''.join('<stop offset="%s" stop-color="%s"%s/>' % (o, c, (' stop-opacity="%s"' % a) if a is not None else '')
                for o, c, a in stops)
    return '<linearGradient id="%s" gradientUnits="userSpaceOnUse" x1="%s" y1="%s" x2="%s" y2="%s">%s</linearGradient>' % (
        i, x1, y1, x2, y2, s)


def folder_body(key, band_h=4, hi_h=4, tab_shade=True):
    """-> (defs, body) of the coloured folder, in ink units, using style `key`."""
    s = ST[key]
    g = s['grad']
    defs = [
        lin('bk', 0, 0, 205, 0, [(0, s['tab_left'], None), (0.39, s['tab_mid'], None), (0.57, s['rim'], None), (1, s['rim_right'], None)]),
        lin('sh', 0, 24, 0, 40, [(0, s['shade'], 0), (1, s['shade'], 1)]),
        lin('hi', 20, 0, 205, 0, [(0, s['hi_left'], None), (0.5, s['hi_right'], None), (1, s['hi_far'], None)]),
        lin('mn', g['x1'], g['y1'], g['x2'], g['y2'], [(0, g['c0'], None), (1, g['c1'], None)]),
        lin('bd', 20, 0, 205, 0, [(0, s['band_left'], None), (0.52, s['band'], None), (1, s['band_far'], None)]),
        '<clipPath id="cf"><path d="%s"/></clipPath>' % FRONT,
        '<clipPath id="cb"><rect x="0" y="%d" width="224" height="%d"/></clipPath>' % (176 - band_h, band_h),
    ]
    body = ['<path d="%s" fill="url(#bk)"/>' % BACK]
    if tab_shade:
        body.append('<path d="M0,24 H100 V40 H0 Z" fill="url(#sh)"/>')
    body.append('<path d="%s" fill="url(#hi)"/>' % FRONT)
    body.append('<g clip-path="url(#cf)"><path transform="translate(0 %d)" d="%s" fill="url(#mn)"/></g>' % (hi_h, FRONT))
    ov = s.get('overlay')
    if ov:
        defs.append('<radialGradient id="ov" gradientUnits="userSpaceOnUse" cx="%s" cy="%s" r="%s">%s</radialGradient>' % (
            ov['cx'], ov['cy'], ov['r'], ''.join('<stop offset="%s" stop-color="%s" stop-opacity="%s"/>' % tuple(t) for t in ov['stops'])))
        body.append('<g clip-path="url(#cf)"><path transform="translate(0 %d)" d="%s" fill="url(#ov)"/></g>' % (hi_h, FRONT))
    body.append('<path d="%s" fill="url(#bd)" clip-path="url(#cb)"/>' % FRONT)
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


def shadow(items, fill):
    """soft drop shadow (two offset low-opacity copies) + the shapes themselves in `fill`."""
    return ['<g fill="#000000" opacity="0.08" transform="translate(0 3)">%s</g>' % ''.join(items),
            '<g fill="#000000" opacity="0.06" transform="translate(0 6)">%s</g>' % ''.join(items),
            '<g fill="%s">%s</g>' % (fill, ''.join(items))]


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
    return shadow(['<circle cx="97.5" cy="137" r="20.5"/>', '<rect x="111.5" y="48" width="8.5" height="90"/>',
                   '<path d="M111.5,48 L148,55.5 Q155,57 155,64 V74 Q155,79 149,77.5 L120,70 V58 Z"/>'], '#FAFAFA')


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
    return ['<path d="M0,160 H224 V176 H0 Z" fill="#0A4464" clip-path="url(#cf)"/>',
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


def folder16_parts():
    defs = [lin('b', 0, 0, 15, 0, [(0, '#F5B205', None), (1, '#EDAD13', None)]),
            lin('h', 0, 0, 15, 0, [(0, '#FFEBB0', None), (1, '#FFE090', None)]),
            lin('m', 0, 4, 7.6, 17.3, [(0, '#FFE7A1', None), (1, '#FFC72E', None)]),
            lin('d', 0, 0, 15, 0, [(0, '#E7A91D', None), (1, '#E0A42B', None)]),
            '<clipPath id="cf"><path d="%s"/></clipPath>' % F16, '<clipPath id="cb"><rect x="0" y="12" width="15" height="1"/></clipPath>']
    body = ['<path d="%s" fill="url(#b)"/>' % B16, '<path d="%s" fill="url(#h)"/>' % F16,
            '<g clip-path="url(#cf)"><path transform="translate(0 1)" d="%s" fill="url(#m)"/></g>' % F16,
            '<path d="%s" fill="url(#d)" clip-path="url(#cb)"/>' % F16]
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
    d = [lin('g', 0, 1, 15, 10, [(0, '#3BDBE4', None), (1, '#0D78C1', None)])]
    b = ['<rect x="0" y="0" width="15" height="12" rx="1" fill="url(#g)"/>', '<rect x="0.6" y="0" width="13.8" height="1" fill="#8CE5EF"/>',
         '<rect x="0" y="11" width="15" height="1" fill="#094363"/>',
         '<rect x="11.6" y="11" width="1.2" height="1" fill="#A7B9C7"/><rect x="13.6" y="11" width="1.2" height="1" fill="#A7B9C7"/>',
         '<rect x="2" y="1.4" width="2" height="2" rx="0.4" fill="#F4FBFF"/><rect x="2" y="4.4" width="2" height="2" rx="0.4" fill="#F4FBFF"/>']
    return svg16(d, b, 'translate(0 2)')


def e16_downloads():
    d = [lin('g', 0, 0, 0, 12, [(0, '#39CF8E', None), (1, '#058B92', None)])]
    k = 'fill="none" stroke="url(#g)" stroke-width="2" stroke-linejoin="round"'
    b = ['<path %s d="M6,0.5 V10.6 M1.1,6.1 L6,11 L10.9,6.1"/>' % k,
         '<rect x="0" y="14" width="12" height="1" fill="#37CD90"/><rect x="0" y="15" width="12" height="1" fill="#1CB09B"/>']
    return svg16(d, b, 'translate(2 0)')


def e16_documents():
    d = [lin('g', 0, 1, 12, 15, [(0, '#B7C8DA', None), (1, '#6987A4', None)])]
    b = ['<rect x="0" y="0" width="12" height="16" rx="1" fill="url(#g)"/>', '<rect x="0.5" y="0" width="11" height="1" fill="#CAD6E2"/>',
         '<rect x="0.5" y="15" width="11" height="1" fill="#586A7D"/>',
         '<rect x="2.5" y="3.6" width="4" height="1.3" fill="#FFFFFF"/><rect x="2.5" y="5.8" width="4" height="1.1" fill="#FFFFFF"/>',
         '<rect x="7.6" y="3.4" width="2.4" height="2.6" rx="0.5" fill="#FFFFFF"/>',
         '<rect x="2.5" y="8" width="7.5" height="1.2" fill="#FFFFFF"/><rect x="2.5" y="10.3" width="7.5" height="1.2" fill="#FFFFFF"/>']
    return svg16(d, b, 'translate(2 0)')


def e16_pictures():
    d = [lin('g', 0, 1, 0, 13, [(0, '#1896DD', None), (1, '#0567B8', None)]), lin('m', 0, 7, 0, 13, [(0, '#FFFFFF', None), (1, '#E6F1FF', None)])]
    b = ['<rect x="0" y="0" width="14" height="14" rx="1" fill="url(#g)"/>', '<rect x="0.5" y="0" width="13" height="1" fill="#69BCEA"/>',
         '<rect x="0" y="13" width="14" height="1" fill="#134A72"/>',
         '<path d="M1.5,13 L6.5,7 L11.5,13 Z" fill="url(#m)"/>', '<circle cx="10.6" cy="3.6" r="1.1" fill="#D8ECFB"/>']
    return svg16(d, b, 'translate(1 1)')


def e16_music():
    d = [lin('g', 0, 0, 15, 15, [(0, '#F58C5C', None), (0.65, '#D2776F', None), (1, '#A868A8', None)])]
    b = ['<ellipse cx="7.5" cy="8" rx="7.5" ry="8" fill="url(#g)"/>', '<circle cx="5.2" cy="11.9" r="2.1" fill="#FAFAFA"/>',
         '<rect x="7" y="3.4" width="1.5" height="8.9" fill="#FAFAFA"/>', '<path d="M7,3.4 L11,4.6 V7.4 L7,6.2 Z" fill="#FAFAFA"/>']
    return svg16(d, b, 'translate(0 0)')


def e16_videos():
    d = [lin('g', 0, 1, 0, 15, [(0, '#B97CF7', None), (1, '#8E4BEB', None)])]
    b = ['<rect x="0" y="0" width="14" height="16" rx="1" fill="url(#g)"/>', '<rect x="0.5" y="0" width="13" height="1" fill="#D0A9F8"/>',
         '<rect x="0" y="15" width="14" height="1" fill="#653C9D"/>']
    for y in (2.2, 7, 11.8):
        b.append('<rect x="1" y="%s" width="2" height="2" rx="0.4" fill="#4E377A"/><rect x="11" y="%s" width="2" height="2" rx="0.4" fill="#4E377A"/>' % (y, y))
    b.append('<path d="M5.1,4.8 L10.3,8 L5.1,11.2 Z" fill="#F6F2FF" stroke="#F6F2FF" stroke-width="0.6" stroke-linejoin="round"/>')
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
                 '<rect x="64" y="124" width="96" height="12" rx="6"/>'], '#FFFFFF')[2:]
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


# ------------------------------------------------------------------------------------------------ home (16 px based)
def home_art():
    d = [lin('rf', 0, 0, 16, 8, [(0, '#F08A0B', None), (1, '#D44700', None)]), lin('bd', 2, 3, 15, 15, [(0, '#CBCBCB', None), (1, '#A8A8A8', None)])]
    b = ['<path d="M8,3 L14.6,9.6 V14.8 H9.9 V10 H6.1 V14.8 H1.4 V9.6 Z" fill="url(#bd)"/>',
         '<path d="M0.9,8.6 L8,1.4 L15.1,8.6" fill="none" stroke="url(#rf)" stroke-width="2.6" stroke-linecap="round" stroke-linejoin="round"/>']
    return svg16(d, b, 'translate(0 0.5)')


# ------------------------------------------------------------------------------------------------ files
def write(name, text):
    (OUT / name).write_text(text)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    # --- plain folder family (256-art, @32 = 1 px bands)
    d, b = folder_body('folder')
    base = wrap(d, b)
    for n in ('folder', 'folder-empty', 'folder-with-items', 'folder-open'):
        write(n + '.svg', base)
    d32, b32 = folder_body('folder', band_h=8, hi_h=8)
    s32 = wrap(d32, b32)
    for n in ('folder', 'folder-empty', 'folder-with-items', 'folder-open'):
        write(n + '@32.svg', s32)
    write('folder-hidden.svg', wrap(d, b, opacity='0.5'))
    write('folder-hidden@32.svg', wrap(d32, b32, opacity='0.5'))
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
    d, b = folder_body('folder', band_h=8, hi_h=8)
    z = zip32()
    write('folder-zip@32.svg', wrap(d + [z[1]], b + [z[0]] + z[2:]))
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
    for n, f, k in (('library-documents', lib_documents, 1.07), ('library-pictures', lib_pictures, 1.1), ('library-music', lib_music, 1.07),
                    ('library-videos', lib_videos, 1.07)):
        d, b = f()
        write(n + '@48.svg', wrap(d, b, vb='0 0 256 256', tr='translate(16 %.1f) scale(1 %s)' % (20 - 0.5 * 215 * (k - 1), k)))
    write('home@16.svg', home_art())
    # scalable versions: the same vector with a small margin (the 16 px art fills its cell)
    write('home.svg', home_art().replace('translate(0 0.5)', 'translate(1 1.5) scale(0.875)'))


if __name__ == '__main__':
    main()
