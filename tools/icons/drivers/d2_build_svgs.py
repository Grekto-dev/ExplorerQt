#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d2 (phase 7, family F2 "arquivos"): writes the hand-authored clean-room SVGs to icons/clean/svg/.

Every coordinate below was chosen by hand from measured boxes/colours of the VM screenshots (see
docs/fidelity/icons-clean-d2.md).  Nothing here reads an image: the script only assembles SVG text from numbers
typed by the author (gears are a parametric polygon: tooth count/radii).  Run:  d2_build_svgs.py [outdir]
"""
import math
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
OUT = ROOT / 'icons' / 'clean' / 'svg'

# measured colours (dark 256 px references, identical in light theme)
BORDER = '#797774'      # page outline (121,119,116)
PAGE = '#FAFAFA'        # page fill (250,250,250)
LINE = '#ADADAD'        # text-line grey (173,173,173)
PW, PH = 167, 222       # 256-px page box (x 44.5..211.5, y 17..239 in the 256 canvas)


def f(v):
    s = ('%.2f' % v).rstrip('0').rstrip('.')
    return s if s not in ('-0', '') else '0'


def svg(size, body, defs=''):
    d = '<defs>%s</defs>' % defs if defs else ''
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d">%s%s</svg>\n'
            % (size, size, size, size, d, body))


def lin(i, c0, c1, x1=0, y1=0, x2=0, y2=1, mid=None):
    st = '<stop offset="0" stop-color="%s"/>' % c0
    if mid:
        st += '<stop offset="%s" stop-color="%s"/>' % (f(mid[0]), mid[1])
    st += '<stop offset="1" stop-color="%s"/>' % c1
    return '<linearGradient id="%s" x1="%s" y1="%s" x2="%s" y2="%s">%s</linearGradient>' % (i, f(x1), f(y1), f(x2), f(y2), st)


# ---------------------------------------------------------------- page ----------------------------------------
def page(level, w=None, h=None, fill=PAGE, stroke=BORDER):
    """Sheet with folded corner.  level 0: 256 art (3 px stroke), 1: 32 px art, 2: 16 px art.
    Returns (svg-snippet, (left, top, width, height)) in the viewBox coordinates."""
    if level == 0:
        l, t, w, h, sw, fold = 44, 17, 167, 222, 3, 49
    elif level == 1:
        w, h = w or 23, h or 30
        l, t, sw, fold = (32 - w) // 2, (32 - h) // 2, 1, 6
    else:
        w, h = w or 12, h or 16
        l, t, sw, fold = (16 - w) // 2, (16 - h) // 2, 1, 3
    i = sw / 2
    x0, y0, x1, y1 = l + i, t + i, l + w - i, t + h - i
    d = 'M%s,%s H%s L%s,%s V%s H%s Z' % (f(x0), f(y0), f(x1 - fold), f(x1), f(y0 + fold), f(y1), f(x0))
    fd = 'M%s,%s V%s H%s' % (f(x1 - fold), f(y0), f(y0 + fold), f(x1))
    s = ('<path d="%s" fill="%s" stroke="%s" stroke-width="%s" stroke-linejoin="miter"/>'
         '<path d="%s" fill="none" stroke="%s" stroke-width="%s" stroke-linejoin="miter"/>'
         % (d, fill, stroke, sw, fd, stroke, sw))
    return s, (l, t, w, h)


def place(box, level):
    """transform string mapping page-relative coords (0..167 x 0..222) into the page box."""
    l, t, w, h = box
    if level == 0:
        return 'translate(%s,%s)' % (f(l), f(t))
    return 'translate(%s,%s) scale(%s,%s)' % (f(l), f(t), f(w / PW), f(h / PH))


def page_soft(level, l=None, t=None, w=None, h=None):
    """Text / shortcut sheet: 1 px grey outline, near-white fill, shaded fold (measured: outline #9B9C9C..#888A8A,
    fill #F8F9FA..#F6F7F8, fold #F1F1F1..#E3E3E3).  Returns (svg, (l, t, w, h))."""
    if level == 0:
        l, t, w, h, fold = 44 if l is None else l, 16 if t is None else t, 167, 224, 49
    elif level == 1:
        w, h = w or 21, h or 28
        l = (32 - w) // 2 if l is None else l
        t = (32 - h) // 2 if t is None else t
        fold = 6
    else:
        w, h = w or 12, h or 16
        l = (16 - w) // 2 if l is None else l
        t = (16 - h) // 2 if t is None else t
        fold = 3
    if level == 0:
        fold = 48
    x0, y0, x1, y1 = l + 0.5, t + 0.5, l + w - 0.5, t + h - 0.5
    d = 'M%s,%s H%s L%s,%s V%s H%s Z' % (f(x0), f(y0), f(x1 - fold), f(x1), f(y0 + fold), f(y1), f(x0))
    fd = 'M%s,%s V%s H%s Z' % (f(x1 - fold), f(y0), f(y0 + fold), f(x1))
    defs = (lin('sp%d' % level, '#F9FAFB', '#F5F6F7') + lin('sf%d' % level, '#F4F4F4', '#E0E0E0', 0, 0, 1, 1) +
            lin('so%d' % level, '#A4A4A4', '#868888'))
    sv = ('<path d="%s" fill="url(#sp%d)" stroke="url(#so%d)" stroke-width="1" stroke-linejoin="miter"/>'
          '<path d="%s" fill="url(#sf%d)" stroke="url(#so%d)" stroke-width="1" stroke-linejoin="miter"/>' % (d, level, level, fd, level, level))
    if level == 0:      # inner highlight along the left/top edge (measured #FCFCFD)
        sv += '<path d="M%s,%s V%s H%s" fill="none" stroke="#FCFCFD" stroke-width="1"/>' % (f(x0 + 1), f(y1 - 1), f(y0 + 1), f(x1 - fold - 1))
    return sv, (l, t, w, h), defs


# ---------------------------------------------------------------- emblems (page-relative, 167x222) --------------
def gear(cx, cy, R, r, hole, fill, teeth=6, rot=-90.0, at=0.30, ar=0.40, stroke_w=0):
    pts = []
    for k in range(teeth):
        th = math.radians(rot + 360.0 / teeth * k)
        for rad, da in ((r, -ar), (R, -at), (R, at), (r, ar)):
            a = th + da
            pts.append((cx + rad * math.cos(a), cy + rad * math.sin(a)))
    d = 'M' + ' L'.join('%s,%s' % (f(x), f(y)) for x, y in pts) + ' Z'
    d += ' M%s,%s a%s,%s 0 1,0 %s,0 a%s,%s 0 1,0 %s,0 Z' % (f(cx - hole), f(cy), f(hole), f(hole), f(2 * hole),
                                                           f(hole), f(hole), f(-2 * hole))
    extra = (' stroke="%s" stroke-width="%s" stroke-linejoin="round"' % (fill if fill.startswith('#') else '#9aa3ab', stroke_w)
             if stroke_w else '')
    return '<path d="%s" fill="%s" fill-rule="evenodd"%s/>' % (d, fill, extra)


def text_lines(level):
    if level == 0:
        d = ' '.join('M16,%d.5 H%d' % (20 + 8 * k, 119 if k < 4 else 151) for k in range(24))
        return '<path d="%s" fill="none" stroke="%s" stroke-width="1"/>' % (d, LINE)
    if level == 1:
        d = ' '.join('M16,%d H151' % (30 + 24 * k) for k in range(8))
        return '<path d="%s" fill="none" stroke="%s" stroke-width="9"/>' % (d, LINE)
    d = ' '.join('M24,%d H143' % (40 + 36 * k) for k in range(5))
    return '<path d="%s" fill="none" stroke="%s" stroke-width="14"/>' % (d, '#B5B5B5')


def media_emblem(level):
    defs = (lin('rg', '#F28B58', '#9465B8', 0.15, 0, 0.85, 1) +
            lin('dg', '#4A4A4A', '#262626', 0, 0, 0, 1))
    b = ('<circle cx="83.5" cy="117" r="60" fill="url(#rg)"/>'
         '<circle cx="83.5" cy="117" r="48" fill="url(#dg)"/>'
         '<path d="M70,92 L70,142 L113,117 Z" fill="#F7F7F7" stroke="#F7F7F7" stroke-width="9" stroke-linejoin="round"/>')
    return b, defs


def image_emblem(level):
    defs = (lin('ig', '#2F6FC1', '#1A8BD8', 1, 0, 0, 1) +
            lin('mg', '#48DBFB', '#1493DF', 0.2, 0, 0.7, 1))
    b = ('<rect x="30" y="60" width="107" height="107" rx="23" fill="url(#ig)"/>'
         '<path d="M30,167 V140 C30,134 34,130 40,125 L72,98 C78,93 86,93 92,98 L137,140 V144 C137,156 128,167 114,167 Z"'
         ' fill="url(#mg)"/>'
         '<circle cx="118" cy="82" r="11" fill="#D7DFE6"/>')
    return b, defs


def gears_emblem(level):
    defs = (lin('gl', '#A8B2BB', '#97A0A8') + lin('gd', '#5A6165', '#4A5155'))
    b = (gear(62, 98, 38, 30, 9, 'url(#gl)', stroke_w=4) + gear(112, 149, 31, 24, 7, 'url(#gd)', stroke_w=3))
    return b, defs


def css_emblem(level):
    defs = lin('gl', '#A9B3BC', '#98A1A9')
    return gear(83, 110, 48, 38, 13, 'url(#gl)', stroke_w=5), defs


def disc_emblem(level):
    defs = ('<radialGradient id="dc" cx="0.5" cy="0.5" r="0.5"><stop offset="0" stop-color="#FAFAFA"/>'
            '<stop offset="0.3" stop-color="#E4EAEA"/><stop offset="0.8" stop-color="#C3C6C6"/>'
            '<stop offset="1" stop-color="#ABADAD"/></radialGradient>')
    b = ('<circle cx="83.5" cy="120" r="56.5" fill="url(#dc)" stroke="#C9CCCC" stroke-width="2"/>'
         '<circle cx="83.5" cy="120" r="22" fill="none" stroke="#D5DADA" stroke-width="3"/>'
         '<circle cx="83.5" cy="120" r="9" fill="#FAFAFA" stroke="#B9BCBC" stroke-width="2"/>')
    return b, defs


def font_emblem(level):
    defs = lin('fa', '#4C6CC8', '#1E42BA')
    # serif capital A built from a polygon: two legs, crossbar, serifs
    b = ('<path d="M18,222 L36,222 L44,208 L62,208 L88,150 L92,160 L68,208 L52,208 L40,222 Z" fill="none"/>'
         '<path d="M14,190 H46 L62,150 L78,110 L96,146 L118,190 H134 V196 H88 V190 H100 L92,168 H66 L56,190 H66 V196 H14 Z" fill="url(#fa)"/>')
    return b, defs


# ---------------------------------------------------------------- composers -----------------------------------
SIZES = {   # level -> page box (w, h) in the 32 / 16 viewBoxes (from the 48/32/16 px reference boxes)
    1: (23, 30), 2: (12, 16),
}


def paged(emblem=None, lines=False, opacity=None, level_boxes=None, soft=False):
    """returns {256|32|16: svg-text} for a page-based icon."""
    out = {}
    for level, size in ((0, 256), (1, 32), (2, 16)):
        w, h = (level_boxes or SIZES).get(level, (None, None)) if level else (None, None)
        if soft:
            pg, box, defs = page_soft(level, w=w, h=h)
        else:
            pg, box = page(level, w, h)
            defs = ''
        body = ''
        em = ''
        if lines:
            em += text_lines(level)
        if emblem:
            eb, edefs = emblem(level)
            defs += edefs
            em += eb
        if level == 2 and emblem:
            pass
        if em:
            body = '<g transform="%s">%s</g>' % (place(box, level), em)
        inner = pg + body
        if opacity:
            inner = '<g opacity="%s">%s</g>' % (opacity, inner)
        out[size] = svg(size, inner, defs)
    return out


def sized(items):
    return items


def zip_folder(level):
    """compressed-folder look (yellow folder with a zipper); canvas 227x176 in the 256 box."""
    defs = (lin('zb', '#FFE494', '#FFD55F') + lin('zt', '#FFC83A', '#F6BA1E') + lin('zz', '#E9E9E6', '#B9B9B6', 0, 0, 1, 0))
    if level == 0:
        l, t, s = 14.5, 40, 1.0
    elif level == 1:
        l, t, s = 1.5, 4.5, 29 / 227
    else:
        l, t, s = 0.5, 1, 15 / 227
    b = ('<g transform="translate(%s,%s) scale(%s)">'
         '<path d="M0,10 C0,4 4,0 10,0 H78 C84,0 88,3 92,7 L98,13 H217 C223,13 227,17 227,23 V166 C227,172 223,176 217,176 H10 C4,176 0,172 0,166 Z" fill="url(#zt)"/>'
         '<path d="M0,40 C0,34 4,30 10,30 H217 C223,30 227,34 227,40 V166 C227,172 223,176 217,176 H10 C4,176 0,172 0,166 Z" fill="url(#zb)"/>'
         '<path d="M16,96 H211 V108 H16 Z" fill="#8E8E86"/>'
         '<path d="M16,99 H211 M16,105 H211" stroke="#D8D8D2" stroke-width="3" stroke-dasharray="5,4" fill="none"/>'
         '<rect x="4" y="82" width="36" height="40" rx="5" fill="url(#zz)"/>'
         '<rect x="14" y="124" width="14" height="22" rx="3" fill="#D4D4D0" stroke="#A9A9A4" stroke-width="2"/>'
         '<rect x="14" y="132" width="14" height="9" fill="#FFD55F" stroke="#C99A24" stroke-width="2"/>'
         '</g>' % (f(l), f(t), f(s)))
    return b, defs


def window(level, inner):
    """window frame (256x192 box) with a title bar: 3 px #797774 frame, white client."""
    return None


def window_icon(inner_body, inner_defs=''):
    out = {}
    for level, size, l, t, s in ((0, 256, 0, 32, 1.0), (1, 32, 0, 4, 32 / 256), (2, 16, 0.5, 2, 15 / 256)):
        sw = 3 if level == 0 else 1 if level == 1 else 0.6
        frame = ('<path d="M10,1.5 H246 C251,1.5 254.5,5 254.5,10 V182 C254.5,187 251,190.5 246,190.5 H10 C5,190.5 1.5,187 1.5,182 V10 C1.5,5 5,1.5 10,1.5 Z"'
                 ' fill="%s" stroke="%s" stroke-width="3"/>' % (PAGE, BORDER) +
                 '<path d="M10,1.5 H246 C251,1.5 254.5,5 254.5,10 V16 H1.5 V10 C1.5,5 5,1.5 10,1.5 Z" fill="%s"/>' % BORDER +
                 '<path d="M221,9 h8 M233,9 h8 M245,9 h6" stroke="#D5D4D2" stroke-width="5" fill="none"/>')
        out[size] = svg(size, '<g transform="translate(%s,%s) scale(%s)">%s%s</g>' % (f(l), f(t), f(s), frame, inner_body), inner_defs)
    return out


def exe_inner():
    defs = lin('pb', '#128DDA', '#086EC0')
    lines = ' '.join('M20,%d H66' % (48 + 16 * k) for k in range(8)) + ' ' + ' '.join('M190,%d H236' % (48 + 16 * k) for k in range(5))
    b = ('<rect x="80" y="36" width="103" height="140" rx="3" fill="url(#pb)"/>'
         '<path d="%s" stroke="#969696" stroke-width="3" fill="none"/>' % lines)
    return b, defs


def bat_inner():
    defs = lin('gl', '#A8B2BB', '#97A0A8') + lin('gd', '#5A6165', '#4A5155')
    b = gear(108, 90, 44, 35, 12, 'url(#gl)', stroke_w=5) + gear(165, 142, 33, 26, 9, 'url(#gd)', stroke_w=4)
    return b, defs


OVERLAY = ('<rect x="0.5" y="0.5" width="31" height="31" rx="6" fill="#FFFFFF" stroke="#D0D0D0" stroke-width="1"/>'
           '<path d="M9,23 L21,11 M13,10.5 H21.5 V19" fill="none" stroke="#0178D4" stroke-width="3.4" stroke-linecap="round" stroke-linejoin="round"/>')


def pdf_emblem(level):
    defs = lin('rd', '#EA0612', '#DE0612')
    # letters P D F drawn as stroked polylines on the red band (band spans the whole page width, y 104..184)
    letters = ('M30,166 V122 H46 C58,122 62,129 62,136 C62,143 58,150 46,150 H30 '
               'M78,166 V122 H92 C108,122 117,131 117,144 C117,157 108,166 92,166 Z '
               'M134,166 V122 H156 M134,144 H152')
    b = (text_lines(level).replace('M16,', 'M16,') if level == 0 else text_lines(level))
    b = ('<path d="%s" fill="none" stroke="%s" stroke-width="1"/>' % (' '.join('M16,%d.5 H151' % (20 + 8 * k) for k in range(11)), LINE)
         if level == 0 else '<path d="M24,40 H143 M24,76 H143" stroke="#B5B5B5" stroke-width="14" fill="none"/>')
    b += '<rect x="-4" y="104" width="177" height="80" fill="url(#rd)"/>'
    b += '<path d="%s" fill="none" stroke="#FFFFFF" stroke-width="%s" stroke-linejoin="round"/>' % (letters, 7 if level == 0 else 11)
    return b, defs


def config_emblem(level):
    defs = lin('gl', '#E6E9EA', '#C3CACB')
    return gear(30, 190, 56, 44, 17, 'url(#gl)', stroke_w=4), defs


def globe_icon(overlay):
    defs = ('<radialGradient id="gb" cx="0.35" cy="0.3" r="0.9"><stop offset="0" stop-color="#4FC3F7"/>'
            '<stop offset="0.55" stop-color="#1F86DA"/><stop offset="1" stop-color="#1C4FA8"/></radialGradient>')
    g = ('<circle cx="128" cy="128" r="120" fill="url(#gb)"/>'
         '<ellipse cx="128" cy="128" rx="52" ry="120" fill="none" stroke="#BFE6FA" stroke-width="5"/>'
         '<path d="M8,128 H248 M24,76 H232 M24,180 H232" stroke="#BFE6FA" stroke-width="5" fill="none"/>'
         '<path d="M128,8 V248" stroke="#BFE6FA" stroke-width="5"/>')
    out = {}
    for size, s, t in ((256, 1, 0), (32, 0.125, 0), (16, 0.0625, 0)):
        o = ''
        if overlay:
            o = '<g transform="translate(%s,%s) scale(%s)">%s</g>' % (f(8 * s), f(216 * s), f(s), OVERLAY.replace('x="0.5"', 'x="0.5"')) \
                if size == 256 else ''
        if size == 256:
            out[size] = svg(256, g + o, defs)
        else:
            k = size / 256.0
            ov = ''
            if overlay:
                ov = '<g transform="translate(%s,%s) scale(%s)">%s</g>' % (f(0), f(size * 0.5), f(size * 0.5 / 32), OVERLAY)
            out[size] = svg(size, '<g transform="translate(%s,%s) scale(%s)">%s</g>' % (f(size * 0.03), f(size * 0.03), f(k * 0.94), g) + ov, defs)
    return out


def shortcut_icon():
    """text-style sheet with the shortcut overlay (white tile + blue arrow) at its lower-left corner."""
    out = {}
    spec = ((0, 256, dict(l=67, t=8), '', 1.0, (25, 213)),
            (1, 32, dict(l=5, t=0, w=22, h=28), '', 12 / 32.0, (1, 17)),
            (2, 16, dict(l=3, t=0, w=11, h=14), '', 6.5 / 32.0, (0, 9)))
    for level, size, kw, _, osc, (ox, oy) in spec:
        pg, box, defs = page_soft(level, **kw)
        body = '<g transform="%s">%s</g>' % (place(box, level), text_lines(level)) if level else \
            '<g transform="%s">%s</g>' % (place(box, 0), text_lines(0))
        ov = '<g transform="translate(%s,%s) scale(%s)">%s</g>' % (f(ox), f(oy), f(osc), OVERLAY)
        out[size] = svg(size, pg + body + ov, defs)
    return out


def overlay_icon():
    return {256: svg(256, '<g transform="translate(40,40) scale(5)">%s</g>' % OVERLAY),
            32: svg(32, OVERLAY), 16: svg(16, '<g transform="scale(0.5)">%s</g>' % OVERLAY)}


def write(name, variants):
    OUT.mkdir(parents=True, exist_ok=True)
    for size, text in variants.items():
        fn = name + ('' if size == 256 else '@%d' % size) + '.svg'
        (OUT / fn).write_text(text)


def build():
    blank = paged()
    for n in ('document-generic', 'unknown', 'file-unknown', 'file-zero', 'document-word', 'spreadsheet', 'presentation',
              'csv', 'code'):
        write(n, blank)
    write('text-document', paged(lines=True, soft=True))
    write('file-hidden', paged(lines=True, opacity='0.5', soft=True))
    media = paged(emblem=media_emblem)
    write('audio', media)
    write('video', media)
    write('image', paged(emblem=image_emblem))
    write('pdf', paged(emblem=pdf_emblem))
    gears = paged(emblem=gears_emblem)
    write('file-dll', gears)
    write('database', gears)
    write('file-css', paged(emblem=css_emblem))
    write('disk-image', paged(emblem=disc_emblem))
    write('font', paged(emblem=font_emblem))
    write('file-config', paged(emblem=config_emblem))
    za = {}
    for level, size in ((0, 256), (1, 32), (2, 16)):
        b, d = zip_folder(level)
        za[size] = svg(size, b, d)
    write('archive', za)
    ex = exe_inner()
    write('executable', window_icon(*ex))
    write('file-bat', window_icon(*bat_inner()))
    write('shortcut', shortcut_icon())
    write('file-lnk-overlay', overlay_icon())
    write('file-url', globe_icon(True))
    write('file-web', globe_icon(False))


if __name__ == '__main__':
    if len(sys.argv) > 1:
        OUT = Path(sys.argv[1])
    build()
    print('written to', OUT)
