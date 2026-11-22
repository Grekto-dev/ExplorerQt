#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d2, round 3: refined hand-drawn art for the weak F2 icons (shortcut + overlay, pdf, font, url/web, config, archive,
audio/video, executable, bat) and new ps1 / msi sheets.  Builds on d2_build_svgs (round 1) and overrides its files.

All numbers are typed by the author from boxes/colours measured on the VM crops (see docs/fidelity/icons-clean-d2.md);
the @16 art follows the real 16-px captures (list view) pixel structure, drawn as strokes/rects, not converted.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import d2_build_svgs as B  # noqa: E402
from d2_build_svgs import f, svg, lin, gear, page_soft, write  # noqa: E402

SOFT_L = '#9A9B9B'      # soft sheet outline, left/top (measured #A5A5A5 .. #9A9B9B)
SOFT_R = '#898A8B'      # right/bottom


def soft16(l=2, t=0, w=12, h=16, fold=3):
    """16-px soft sheet: 1 px outline (light top/left, darker right/bottom), near-white fill, shaded fold."""
    x0, y0, x1, y1 = l + .5, t + .5, l + w - .5, t + h - .5
    return ('<path d="M%s,%s H%s L%s,%s V%s H%s Z" fill="#FAFBFB" stroke="#A0A1A1" stroke-width="1"/>'
            '<path d="M%s,%s V%s H%s" fill="#EAEAEA" stroke="#A0A1A1" stroke-width="1" stroke-linejoin="miter"/>'
            '<path d="M%s,%s V%s H%s" fill="none" stroke="%s" stroke-width="1"/>'
            % (f(x0), f(y0), f(x1 - fold), f(x1), f(y0 + fold), f(y1), f(x0),
               f(x1 - fold), f(y0), f(y0 + fold), f(x1),
               f(x1), f(y0 + fold), f(y1), f(x0 + .5), SOFT_R))


def lines16(l=2, t=0, rows=6, first_short=True):
    d = ''
    for k in range(rows):
        y = t + 3.5 + 2 * k
        d += 'M%s,%s H%s ' % (f(l + 2), f(y), f(l + (7 if (k == 0 and first_short) else 10)))
    return '<path d="%s" fill="none" stroke="#ADADAD" stroke-width="1"/>' % d.strip()


# ---------------------------------------------------------------------------------------------- overlay
# tile 37 x 37 (256-px scale): white tile, light blue-grey rim, blue arrow (measured #0178D4 .. #1B9DE2)
def overlay_defs(i='ov'):
    return lin(i, '#1B9DE2', '#0984D9', 0, 0, 1, 1)


def overlay256(i='ov'):
    return ('<rect x="1" y="1" width="35" height="35" rx="6" fill="#FFFFFF" stroke="#E4E8EE" stroke-width="2"/>'
            '<path d="M18,2 H31 a4,4 0 0 1 4,4 V30" fill="none" stroke="#C9D1DD" stroke-width="2" opacity="0.0"/>'
            '<path d="M7.5,28.5 L26,10 M15,8.5 H27.5 V21" fill="none" stroke="url(#%s)" stroke-width="5" '
            'stroke-linejoin="miter" stroke-linecap="butt"/>' % i)


def overlay16(x=1, y=8):
    """8 x 8 tile at the real 16-px list capture: soft blue-grey rim, white inside, blue arrow."""
    return ('<g transform="translate(%s,%s)"><rect x="0.5" y="0.5" width="7" height="7" rx="1" fill="#FFFFFF" '
            'stroke="#DCE1E9" stroke-width="1"/>'
            '<path d="M2.4,5.6 L5.2,2.8 M3,2.5 H5.5 V5" fill="none" stroke="#0E8BDB" stroke-width="1.3"/></g>'
            % (f(x), f(y)))


def shortcut_set():
    out = {}
    # 256: ink box 212 x 240 centred in 256 (offset 22, 8); page = soft text sheet at ink x 46..212
    pg, box, d = page_soft(0, l=68, t=8)
    lines = ' '.join('M16,%d.5 H%d' % (20 + 8 * k, 119 if k < 4 else 151) for k in range(24))
    body = ('<g transform="translate(68,8)"><path d="%s" fill="none" stroke="#ADADAD" stroke-width="1"/></g>' % lines)
    out[256] = svg(256, pg + body + '<g transform="translate(22,211)">%s</g>' % overlay256('o1'), d + overlay_defs('o1'))
    # 32: content capture 26 x 30: page 21 x 28 at x 5, tile 12 x 12 at y 18
    pg, box, d = page_soft(1, l=5, t=1, w=21, h=28)
    ls = ' '.join('M%s,%s H%s' % (f(7), f(4.5 + 2 * k), f(13 if k == 0 else 23)) for k in range(11))
    out[32] = svg(32, pg + '<path d="%s" fill="none" stroke="#ADADAD" stroke-width="1" opacity="0.9"/>' % ls
                  + '<g transform="translate(0,18) scale(0.325)">%s</g>' % overlay256('o3'), d + overlay_defs('o3'))
    # 16: real list capture (page 12 x 16 at x 3, tile 8 x 8 at (1, 8))
    out[16] = svg(16, soft16(3, 0, 12, 16) + lines16(3, 0, 6) + overlay16(1, 8))
    return out


def overlay_set():
    """arrow badge alone, as Explorer draws it over file icons (tile 37 px -> 256 canvas centred)."""
    o = {256: svg(256, '<g transform="translate(24,24) scale(5.5)">%s</g>' % overlay256('o4'), overlay_defs('o4')),
         32: svg(32, '<g transform="translate(2,2) scale(0.8)">%s</g>' % overlay256('o5'), overlay_defs('o5')),
         16: svg(16, overlay16(4, 4))}
    return o


# ---------------------------------------------------------------------------------------------- audio / video
def media_emblem(level):
    defs = (lin('rg', '#F88F51', '#8A64C0', 0.1, 0, 0.9, 1) + lin('dg', '#4A4A4A', '#262626', 0, 0, 0, 1) +
            lin('tg', '#FAFAFA', '#E1E1E1', 0, 0, 0, 1))
    b = ('<circle cx="82.5" cy="114.5" r="60" fill="url(#rg)"/>'
         '<circle cx="82.5" cy="114.5" r="48" fill="url(#dg)"/>'
         '<path d="M71,93 L71,136 L106,114.5 Z" fill="url(#tg)" stroke="url(#tg)" stroke-width="8" stroke-linejoin="round"/>')
    return b, defs


def media_set():
    out = {}
    for level, size in ((0, 256), (1, 32)):
        pg, box, d = page_soft(level)
        eb, ed = media_emblem(level)
        out[size] = svg(size, pg + '<g transform="%s">%s</g>' % (B.place(box, level), eb), d + ed)
    # 16 (real list capture: ring ~8 px wide centred at (8, 8.5), sheet x 2..14)
    defs = lin('r16', '#FC914C', '#855CA6', 0.1, 0, 0.9, 1) + lin('d16', '#4D4D4D', '#2A2A2A')
    out[16] = svg(16, soft16() + '<circle cx="7.5" cy="8" r="4.5" fill="url(#r16)"/><circle cx="7.5" cy="8" r="3.4" fill="url(#d16)"/>'
                  '<path d="M6.4,6.5 V9.6 L9.1,8 Z" fill="#F2F2F2" stroke="#F2F2F2" stroke-width="0.6" stroke-linejoin="round"/>', defs)
    return out


# ---------------------------------------------------------------------------------------------- pdf (generic red band)
def pdf_emblem(level):
    defs = lin('rd', '#F10013', '#E50012')
    top = ' '.join('M16,%d.5 H103' % (24 + 16 * k) for k in range(4)) + ' M16,88.5 H151 M16,200.5 H151'
    letters = ('M26.5,162 V125 H38 C43,125 46,129 46,135.5 C46,142 43,147 38,147 H26.5 '
               'M69.5,125 H88 C96,125 99,132 99,143.5 C99,155 96,162 88,162 H69.5 Z '
               'M120.5,162 V125 H139 M120.5,143 H136')
    b = ('<path d="%s" fill="none" stroke="#B3B3B3" stroke-width="1"/>'
         '<rect x="-6" y="103" width="179" height="83" fill="#93000F"/>'
         '<rect x="-6" y="104" width="179" height="81" fill="url(#rd)"/>'
         '<path d="%s" fill="none" stroke="#FFFFFF" stroke-width="6" stroke-linejoin="miter"/>' % (top, letters))
    return b, defs


def pdf_set():
    out = {}
    for level, size in ((0, 256), (1, 32)):
        pg, box, d = page_soft(level, l=44 if level == 0 else None)
        eb, ed = pdf_emblem(level)
        out[size] = svg(size, pg + '<g transform="%s">%s</g>' % (B.place(box, level), eb), d + ed)
    # 16: sheet 12x16, red band rows 5..11 across the sheet, three pale marks for the letters
    out[16] = svg(16, soft16(2, 1, 12, 14) + '<rect x="2" y="6" width="12" height="7" fill="#F00013"/>'
                  '<path d="M2,6.5 H14 M2,12.5 H14" stroke="#B30010" stroke-width="1"/>'
                  '<path d="M4.5,11 V8 H5.6 M4.5,9.4 H5.6 M7.2,11 V8 H8.4 M7.2,11 H8.4 M8.9,8.5 V10.5 '
                  'M10.3,11 V8 H11.6 M10.3,9.5 H11.4" fill="none" stroke="#F9BBC0" stroke-width="0.9"/>')
    return out


# ---------------------------------------------------------------------------------------------- font
def font_set():
    defs = (lin('fa', '#6D86D1', '#1A45B8') + lin('fb', '#FAFAFA', '#E8E8E8', 0, 0, 0, 1) +
            lin('fc', '#8FA3E0', '#1E42BA', 0, 0, 1, 0))
    big = ('<path d="M0.5,0.5 H199 L248.5,49.5 V201.5 H0.5 Z" fill="url(#fb)" stroke="#B9B9BA" stroke-width="1"/>'
           '<path d="M199,0.5 V49.5 H248.5 Z" fill="#E4E4E4" stroke="#B9B9BA" stroke-width="1"/>'
           '<path d="M56,108 H70 L100,178 H110 V184 H78 V178 H84 L77,160 H46 L40,178 H47 V184 H18 V178 H26 Z '
           'M61.5,125 L50,152 H73 Z" fill="url(#fa)" fill-rule="evenodd"/>'
           '<path d="M60,108 H68 L98,178 H88 Z" fill="#1E42BA" opacity="0.55"/>')
    out = {256: svg(256, '<g transform="translate(3.5,27)">%s</g>' % big, defs)}
    out[32] = svg(32, '<g transform="translate(0.5,3.4) scale(0.1245)">%s</g>' % big, defs)
    out[16] = svg(16, '<path d="M0.5,1.5 H11 L14.5,5 V13.5 H0.5 Z" fill="#FAFAFA" stroke="#BFBFBF" stroke-width="1"/>'
                  '<path d="M3.2,12 L5.4,6.2 L7.6,12 M3.6,10.2 H7.2 M2.2,12 H4.4 M6.4,12 H8.6" fill="none" '
                  'stroke="#2F55C0" stroke-width="1.15"/>')
    return out


# ---------------------------------------------------------------------------------------------- config (3D gear)
def config_emblem(level):
    defs = (lin('cg', '#DEE5EA', '#CBD5DB', 0, 0, 1, 1) + lin('cs', '#A0A7AB', '#888D8F', 0, 0, 1, 1))
    cx, cy = 25, 169.5
    b = (gear(cx + 6, cy + 6, 70, 56, 20, 'url(#cs)', teeth=8, rot=-67.5, at=0.20, ar=0.33) +
         gear(cx, cy, 68, 54, 0.1, 'url(#cg)', teeth=8, rot=-67.5, at=0.20, ar=0.33) +
         '<ellipse cx="%s" cy="%s" rx="22" ry="28" fill="#7D8082"/>'
         '<ellipse cx="%s" cy="%s" rx="17" ry="25" fill="#F4F6F7"/>' % (f(cx), f(cy), f(cx + 5), f(cy)))
    return b, defs


def config_set():
    out = {}
    pg, box, d = page_soft(0, l=67, t=8)
    eb, ed = config_emblem(0)
    out[256] = svg(256, pg + '<g transform="translate(67,8)">%s</g>' % eb, d + ed)
    pg, box, d = page_soft(1, l=6, t=1, w=21, h=28)
    out[32] = svg(32, pg + '<g transform="translate(6,1) scale(0.1257,0.1250)">%s</g>' % eb, d + ed)
    out[16] = svg(16, soft16(4, 0, 12, 16) +
                  '<path d="M1.5,9.5 L2.5,8 H4 L5,9 L6.4,9.3 V11 L5.4,12.2 L4.2,13.4 H2.8 L1.4,12.4 Z" fill="#D1D7DA" stroke="#A6A9AC" stroke-width="0.8"/>'
                  '<circle cx="3.6" cy="10.8" r="1" fill="#7E8082"/>')
    return out


# ---------------------------------------------------------------------------------------------- archive (zip folder)
def zip_art():
    defs = (lin('zb', '#FFE494', '#FFCB3C') + lin('zt', '#FDBD18', '#F6B71C') +
            lin('zm', '#EEEEEC', '#A9A9A6', 0, 0, 1, 0) + lin('zp', '#F3F3F1', '#BDBDBA', 0, 0, 0, 1))
    g = ('<path d="M0,12 C0,6 4,1.5 10,1.5 H70 C76,1.5 80,4 84,8 L92,17 H217 C223,17 227,21 227,27 V166 C227,172 223,176 217,176 H10 C4,176 0,172 0,166 Z" fill="url(#zt)"/>'
         '<path d="M0,36 C0,30 4,26 10,26 H217 C223,26 227,30 227,36 V166 C227,172 223,176 217,176 H10 C4,176 0,172 0,166 Z" fill="url(#zb)"/>'
         '<path d="M2,36.5 C2,31 5,28.5 10,28.5 H217" fill="none" stroke="#FFF2C0" stroke-width="2"/>'
         '<rect x="26" y="97" width="190" height="22" fill="#6E5A3C"/>'
         + ''.join('<path d="M%d,97 h6 v11 h-6 Z M%d,108 h6 v11 h-6 Z" fill="#D9D6CE"/>' % (30 + 12 * k, 36 + 12 * k) for k in range(15)) +
         '<rect x="206" y="92" width="21" height="32" rx="3" fill="url(#zm)" stroke="#8D8D8A" stroke-width="1.5"/>'
         '<rect x="0" y="88" width="44" height="40" rx="7" fill="url(#zm)" stroke="#8D8D8A" stroke-width="2"/>'
         '<rect x="13" y="124" width="22" height="46" rx="6" fill="url(#zp)" stroke="#8D8D8A" stroke-width="2"/>'
         '<rect x="19" y="148" width="10" height="12" rx="2" fill="#FFD55F" stroke="#B88A22" stroke-width="1.5"/>')
    return g, defs


def archive_set():
    g, d = zip_art()
    out = {256: svg(256, '<g transform="translate(14.5,40)">%s</g>' % g, d)}
    out[32] = svg(32, '<g transform="translate(1.5,4.4) scale(0.1278)">%s</g>' % g, d)
    # 16: real list capture (15 x 14): tab rows 0..2, body rows 3..12, zipper rows 7..9
    d16 = lin('b16', '#FDE4A1', '#F5C03A') + lin('t16', '#F7BA14', '#F7BA14')
    out[16] = svg(16, '<path d="M0.5,1.5 H6 L7.5,3 H14.5 V13.5 H0.5 Z" fill="url(#b16)" stroke="#E9B02C" stroke-width="0.8"/>'
                  '<path d="M0.5,1.5 H6 L7.5,3 H14.5 V4.5 H0.5 Z" fill="#F7BA14"/>'
                  '<path d="M2,8.5 H15" stroke="#747474" stroke-width="2.2" stroke-dasharray="1,1"/><path d="M2,8.5 H15" stroke="#E9E9E9" stroke-width="0.8" stroke-dasharray="1,1" stroke-dashoffset="1"/>'
                  '<rect x="0.3" y="7" width="3" height="3.2" rx="0.6" fill="#D7D7D7" stroke="#9A9A9A" stroke-width="0.6"/>'
                  '<rect x="1" y="10" width="1.6" height="3" fill="#D7D7D7"/>', d16)
    return out


# ---------------------------------------------------------------------------------------------- windows (exe / bat)
def window_art(inner, defs=''):
    """window 256 x 192: 3 px #797774 frame, 10 px title band, white client; r ~ 12."""
    return ('<path d="M12,0 H244 A12,12 0 0 1 256,12 V180 A12,12 0 0 1 244,192 H12 A12,12 0 0 1 0,180 V12 A12,12 0 0 1 12,0 Z" fill="#797774"/>'
            '<path d="M3,10 H253 V178 A9,9 0 0 1 244,189 H12 A9,9 0 0 1 3,178 Z" fill="#FAFAFA"/>'
            '<path d="M222,5 h6 M234,5 h6 M246,5 h4" stroke="#D8D7D5" stroke-width="4" fill="none"/>' + inner)


BASE16 = ('<rect x="0" y="2" width="15" height="12" fill="#FAFAFA"/><rect x="0" y="2" width="15" height="1" fill="#797774"/>'
          '<rect x="0" y="13" width="1" height="1" fill="#EAEAE9"/>')


def window_set(inner, defs, small16):
    big = window_art(inner)
    out = {256: svg(256, '<g transform="translate(0,32)">%s</g>' % big, defs)}
    out[32] = svg(32, '<g transform="translate(0,4) scale(0.125)">%s</g>' % big, defs)
    out[16] = svg(16, small16, defs if 'url(' in small16 else '')
    return out


def exe_set():
    defs = lin('pb', '#128DDA', '#086EC0')
    ls = ' '.join('M16,%d H59' % (31 + 16 * k) for k in range(8)) + ' ' + ' '.join('M196,%d H240' % (31 + 16 * k) for k in range(5))
    inner = '<rect x="76" y="30" width="104" height="139" rx="2" fill="url(#pb)"/><path d="%s" stroke="#969696" stroke-width="2" fill="none"/>' % ls
    s16 = (BASE16 + '<rect x="5" y="4" width="6" height="8" fill="url(#pb)"/>'
           '<path d="M2,4.5 H4 M2,8.5 H4 M12,4.5 H14 M12,8.5 H14" stroke="#9A9A9A" stroke-width="1"/>')
    return window_set(inner, defs, s16)


def bat_set():
    defs = lin('bl', '#A8B1B9', '#98A1A9', 0, 0, 1, 1) + lin('bd', '#5C6366', '#474D50', 0, 0, 1, 1)
    inner = (gear(105, 72, 37, 29, 11, 'url(#bl)', teeth=6, rot=-90, at=0.28, ar=0.42) +
             gear(157, 119, 29, 23, 9, 'url(#bd)', teeth=6, rot=-90, at=0.28, ar=0.42))
    s16 = (BASE16 + '<circle cx="6.4" cy="6.4" r="2.6" fill="#9CA5AD"/><circle cx="6.4" cy="6.4" r="0.9" fill="#FAFAFA"/>'
           '<circle cx="10.4" cy="10.2" r="2.1" fill="#565E62"/><circle cx="10.4" cy="10.2" r="0.7" fill="#FAFAFA"/>')
    return window_set(inner, defs, s16)


# ---------------------------------------------------------------------------------------------- url / web (generic globe)
def globe(overlay):
    defs = ('<radialGradient id="gb" cx="0.35" cy="0.3" r="0.9"><stop offset="0" stop-color="#36C6F0"/>'
            '<stop offset="0.55" stop-color="#1F86DA"/><stop offset="1" stop-color="#1B58AE"/></radialGradient>'
            '<linearGradient id="gg" x1="0" y1="0" x2="1" y2="0.5"><stop offset="0.5" stop-color="#2BD4D8" stop-opacity="0"/>'
            '<stop offset="1" stop-color="#6BE070" stop-opacity="0.85"/></linearGradient>' + overlay_defs('o6'))
    g = ('<circle cx="128" cy="128" r="124" fill="url(#gb)"/><circle cx="128" cy="128" r="124" fill="url(#gg)"/>'
         '<ellipse cx="128" cy="128" rx="50" ry="124" fill="none" stroke="#BFE6FA" stroke-width="4" opacity="0.8"/>'
         '<path d="M6,128 H250 M22,72 H234 M22,184 H234" stroke="#BFE6FA" stroke-width="4" fill="none" opacity="0.8"/>')
    out = {}
    ov256 = '<g transform="translate(4,215)">%s</g>' % overlay256('o6') if overlay else ''
    out[256] = svg(256, g + ov256, defs)
    out[32] = svg(32, '<g transform="translate(0,0) scale(0.125)">%s</g>' % g +
                  ('<g transform="translate(0,18) scale(0.325)">%s</g>' % overlay256('o6') if overlay else ''), defs)
    out[16] = svg(16, '<circle cx="8" cy="8" r="7.5" fill="url(#gb)"/><circle cx="8" cy="8" r="7.5" fill="url(#gg)"/>'
                  '<ellipse cx="8" cy="8" rx="3.2" ry="7.5" fill="none" stroke="#BFE6FA" stroke-width="0.8" opacity="0.8"/>'
                  '<path d="M0.8,8 H15.2" stroke="#BFE6FA" stroke-width="0.8" opacity="0.8"/>'
                  + (overlay16(0, 8) if overlay else ''), defs)
    return out


# ---------------------------------------------------------------------------------------------- ps1 / msi (new)
def ps1_set():
    defs = (lin('pw', '#C6F0FC', '#009ACF', 0, 0, 0.3, 1) + lin('pbar', '#EEEEEF', '#BBBBBB', 0, 0, 0, 1) +
            lin('pp', '#F9FAFB', '#F5F6F7') + lin('po', '#A4A4A4', '#868888'))

    def art(sw):
        pg = ('<path d="M0.5,0.5 H134.5 L189.5,55.5 V244.5 H0.5 Z" fill="url(#pp)" stroke="url(#po)" stroke-width="%s"/>'
              '<path d="M134.5,0.5 V55.5 H189.5 Z" fill="#E4E4E4" stroke="url(#po)" stroke-width="%s"/>' % (sw, sw))
        win = ('<path d="M70,88 H240 L211,221 H47 Z" fill="url(#pw)" stroke="#2A8FB5" stroke-width="2.5" stroke-linejoin="round"/>'
               '<path d="M54,178 H223 L211,221 H47 Z" fill="url(#pbar)"/>'
               '<path d="M96,108 L124,128 L96,148" fill="none" stroke="#EAFBFF" stroke-width="9" stroke-linecap="round" stroke-linejoin="round"/>'
               '<path d="M134,150 H160" stroke="#EAFBFF" stroke-width="8" stroke-linecap="round"/>'
               '<path d="M150,199 H208" stroke="#8B8B8B" stroke-width="7" stroke-linecap="round"/>')
        return pg + win
    out = {256: svg(256, '<g transform="translate(7,5.5)">%s</g>' % art(1), defs)}
    out[32] = svg(32, '<g transform="translate(0.9,0.6) scale(0.125)">%s</g>' % art(8), defs)
    out[16] = svg(16, soft16(0, 0, 12, 16) + '<path d="M4.5,6.5 H15 L13.5,14 H3 Z" fill="#3FB4DB" stroke="#2A8FB5" stroke-width="0.8"/>'
                  '<path d="M3.8,12 H13.7 L13.3,14 H3.3 Z" fill="#CBCACA"/><path d="M5.8,8 L7.4,9.2 L5.8,10.4" fill="none" stroke="#EAFBFF" stroke-width="0.9"/>', defs)
    return out


def msi_set():
    defs = (lin('ms', '#3EE2E7', '#0B75C0', 0, 0, 0.5, 1) +
            '<radialGradient id="cd" cx="0.5" cy="0.5" r="0.5"><stop offset="0" stop-color="#FFFFFF"/><stop offset="0.6" stop-color="#E5EBEB"/>'
            '<stop offset="1" stop-color="#B7BEBE"/></radialGradient>')
    g = ('<rect x="14" y="0" width="222" height="166" rx="9" fill="#4F5558"/>'
         '<rect x="21" y="6" width="208" height="152" rx="3" fill="url(#ms)"/>'
         '<path d="M118,166 H156 V186 H118 Z" fill="#5A6165"/><path d="M92,186 H182 V198 H92 Z" fill="#4F5558"/>'
         '<circle cx="70" cy="136" r="68" fill="url(#cd)" stroke="#AEB5B5" stroke-width="2"/>'
         '<circle cx="70" cy="136" r="22" fill="#2A8FD6" stroke="#E5EBEB" stroke-width="4"/>'
         '<circle cx="70" cy="136" r="8" fill="#FFFFFF"/>')
    out = {256: svg(256, '<g transform="translate(10,25)">%s</g>' % g, defs)}
    out[32] = svg(32, '<g transform="translate(1.3,3.1) scale(0.1235)">%s</g>' % g, defs)
    out[16] = svg(16, '<rect x="1" y="1" width="14" height="9" rx="1" fill="#3EAAD8" stroke="#4F5558" stroke-width="1"/>'
                  '<path d="M6,10 H10 V11.5 H6 Z M4,11.5 H12 V12.6 H4 Z" fill="#5A6165"/>'
                  '<circle cx="5" cy="9.5" r="4.5" fill="#E5EBEB" stroke="#9AA3A3" stroke-width="0.8"/><circle cx="5" cy="9.5" r="1.4" fill="#2A8FD6"/>')
    return out


def build_all():
    B.build()
    for name, fn in (('shortcut', shortcut_set), ('file-lnk-overlay', overlay_set), ('audio', media_set),
                     ('video', media_set), ('pdf', pdf_set), ('font', font_set), ('file-config', config_set),
                     ('archive', archive_set), ('executable', exe_set), ('file-bat', bat_set),
                     ('file-url', lambda: globe(True)), ('file-web', lambda: globe(False)),
                     ('file-ps1', ps1_set), ('file-msi', msi_set)):
        write(name, fn())


if __name__ == '__main__':
    if len(sys.argv) > 1:
        B.OUT = Path(sys.argv[1])
    build_all()
    print('written to', B.OUT)
