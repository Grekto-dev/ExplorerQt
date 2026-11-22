#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d6: hand-written SVG sources for the F6 menu / special command-bar / dialog glyphs (clean room).

Every glyph below is typed by hand in ink-relative pixel coordinates (stroke centre-lines at +0.5 so 1 px strokes
land on the pixel grid, like the 16 px bitmaps in the VM captures).  Nothing here reads a bitmap: the captures were only
*measured* (ink box, stroke width, colours) and *looked at*.  Regular shapes (star, gear) use small parametric helpers.

  ink = currentColor        accent = {A}  -> #0078D4 (light) / #4CC2FF (dark)

`python3 d6_build_svgs.py` (re)writes icons/clean/svg/<name>[.dark].svg.
"""
import math
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
SVG = REPO / 'icons' / 'clean' / 'svg'
ACC_L, ACC_D = '#0078D4', '#4CC2FF'
INK = 'currentColor'
HEAD = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %s %s">'


def f(v):
    s = ('%.2f' % v).rstrip('0').rstrip('.')
    return s if s != '-0' else '0'


def st(color, w=1, extra=''):
    return 'fill="none" stroke="%s" stroke-width="%s"%s' % (color, f(w), extra)


def path(d, color=INK, w=1, extra=''):
    return '<path d="%s" %s/>' % (d, st(color, w, extra))


def fillp(d, color, extra=''):
    return '<path d="%s" fill="%s"%s/>' % (d, color, extra)


def rr(x, y, w, h, r):
    """closed rounded-rect centre-line path"""
    return ('M%s %sH%sA%s %s 0 0 1 %s %sV%sA%s %s 0 0 1 %s %sH%sA%s %s 0 0 1 %s %sV%sA%s %s 0 0 1 %s %sZ' % (
        f(x + r), f(y), f(x + w - r), f(r), f(r), f(x + w), f(y + r), f(y + h - r), f(r), f(r), f(x + w - r), f(y + h),
        f(x + r), f(r), f(r), f(x), f(y + h - r), f(y + r), f(r), f(r), f(x + r), f(y)))


def glyph(w, h, body, size=16):
    tx, ty = (size - w) / 2.0, (size - h) / 2.0
    g = '<g transform="translate(%s %s)">%s</g>' % (f(tx), f(ty), body) if (tx or ty) else body
    return (HEAD % (size, size)) + g + '</svg>'


def arrow_ne(x0, y0, x1, y1, hs, color):
    """NE arrow: tail (x0,y0) -> tip (x1,y1); head legs of length hs (axis-aligned L)"""
    return path('M%s %sL%s %sM%s %sH%sV%s' % (f(x0), f(y0), f(x1), f(y1), f(x1 - hs), f(y1), f(x1), f(y1 + hs)), color)


# ---------------------------------------------------------------- glyph bodies; {A} = accent
G = {}   # name -> (w, h, body, kind)   kind: 'two' (ink + accent), 'mono', 'fixed'


def reg(name, w, h, body, kind, size=16):
    G[name] = (w, h, body, kind, size)


# folder with a tab at the top left and a header line (Compactar para / caixas de seleção): 16 x 14
FOLDER_TAB = ('M0.5 3.5V2.5A2 2 0 0 1 2.5 0.5H5L7 2.5H13.5A2 2 0 0 1 15.5 4.5V11.5A2 2 0 0 1 13.5 13.5H2.5A2 2 0 0 1 0.5 11.5Z'
              'M0.5 3.5H7.5')
# open folder (back panel + slanted front panel): Abrir local do arquivo / Extrair tudo
FOLDER_BACK = 'M0.5 11.5V2.5A2 2 0 0 1 2.5 0.5H5.5L7.5 2.5H12.5A1.7 1.7 0 0 1 14.2 4.2'
FOLDER_FRONT = 'M1.5 13.5H12.7A1.8 1.8 0 0 0 14.5 11.9L15.3 6.2A1.5 1.5 0 0 0 13.8 4.5H3.8A1.6 1.6 0 0 0 2.4 5.5L0.5 11.8V12.5A1 1 0 0 0 1.5 13.5Z'


# Abrir em nova guia: two stacked rounded squares (front one upper right) + NE arrow
reg('open-in-new-tab', 14, 14,
    path('M2.5 2.5A2 2 0 0 0 0.5 4.5V11.5A2 2 0 0 0 2.5 13.5H9.5A2 2 0 0 0 11.5 11.5') +
    path(rr(2.5, 0.5, 11, 11, 2)) +
    path('M5.5 8.5L10.5 3.5M6.5 3.5H10.5V7.5', '{A}'), 'two')
# Abrir em nova janela: box open at the top right + NE arrow
reg('open-in-new-window', 14, 14,
    path('M6.5 1.5H2.5A2 2 0 0 0 0.5 3.5V11.5A2 2 0 0 0 2.5 13.5H10.5A2 2 0 0 0 12.5 11.5V8.5') +
    path('M13.5 0.5L6.5 7.5M8 0.5H13.5V6', '{A}'), 'two')
# Mostrar mais opções: box with the corner cross-split + NE arrow
reg('show-more-options', 14, 14,
    path('M6.5 0.5H2.5A2 2 0 0 0 0.5 2.5V11.5A2 2 0 0 0 2.5 13.5H11.5A2 2 0 0 0 13.5 11.5V8.5M0.5 7.5H6.5V13.5') +
    path('M13.5 0.5L8.5 5.5M9 0.5H13.5V5', '{A}'), 'two')


# Fixar (Acesso rápido / Iniciar): push-pin, 45 degrees, needle bottom-left.  axis frame: u along the pin, v across.
def _pin():
    """tilted push-pin: accent head (kite) + neutral needle"""
    head = 'M8.5 0.6L15.4 6.6L10.3 9.3L8.7 12.7L7.7 13L1.6 7.9L6.6 5.6L7.3 1.3Z'
    return fillp(head, 'none', ' stroke="{A}" stroke-width="1" stroke-linejoin="round"') + path('M0.7 15.3L5.3 11.4')


reg('pin-to-quick-access', 16, 16, _pin(), 'two')
# Compactar para: folder outline with an accent zipper; zip teeth drawn as a dashed vertical
reg('compress-to-zip', 16, 14,
    path(FOLDER_TAB) +
    path('M10.5 2.5V4.5L11.5 5.5L12.5 4.5V2.5M11.5 5.5V13.5M10.5 7.5H11.5M11.5 9.5H12.5M10.5 11.5H11.5', '{A}'), 'two')
# Copiar como caminho: a rounded window holding "\\" and an ellipsis (two dots) in the accent colour
reg('copy-as-path', 16, 12,
    path(rr(0.5, 0.5, 15, 11, 2)) +
    path('M2.8 2.3L4.4 9.2M5.6 2.3L7.2 9.2', '{A}') +
    '<circle cx="10.5" cy="9" r="0.9" fill="{A}"/><circle cx="13.2" cy="9" r="0.9" fill="{A}"/>', 'two')


# Propriedades: spanner, 45 degrees (outline); jaw opening at the top right
def _wrench():
    """spanner: head with a 45-degree jaw slot (top right), 45-degree handle with a round end"""
    return path('M13.1 1.1L10.5 3.7L12.3 5.5L14.9 2.9A4.7 4.7 0 0 1 9 9.6L3.7 14.9A1.84 1.84 0 0 1 1.1 12.3L6.4 7A4.7 4.7 0 0 1 13.1 1.1Z')


reg('properties', 16, 16, _wrench(), 'mono')

# Abrir com: three small boxes + one list line; accent disc with a NE arrow (cut out)
reg('open-with', 15, 15,
    path(rr(0.5, 0.5, 3, 3, 1)) + path(rr(0.5, 5.5, 3, 3, 1)) + path(rr(0.5, 10.5, 3, 3, 1)) +
    path('M5.5 1.5H13.5') +
    '<mask id="m"><rect width="15" height="15" fill="#fff"/><path d="M8.6 12.4L12.4 8.6M8.9 8.6H12.4V12.1" fill="none" stroke="#000" stroke-width="1.1"/></mask>'
    '<circle cx="10.5" cy="10.5" r="4.5" fill="{A}" mask="url(#m)"/>', 'two')
# Enviar para o Meu Telefone: handset outline
reg('send-to-phone', 8, 14,
    path(rr(0.5, 0.5, 7, 13, 2), '{P}') + path('M2.7 11.6H5.3', '{P}'), 'phone')
# Abrir local do arquivo: plain folder outline, mono
reg('open-file-location', 16, 14, path(FOLDER_BACK) + path(FOLDER_FRONT), 'mono')
# Adicionar aos Favoritos: five-point outline star (parametric)
def _star():
    cx, cy, R, r = 8.0, 8.7, 7.9, 3.6
    pts = []
    for i in range(10):
        a = math.radians(-90 + 36 * i)
        rad = R if i % 2 == 0 else r
        pts.append('%s %s' % (f(cx + rad * math.cos(a)), f(cy + rad * math.sin(a))))
    return path('M' + 'L'.join(pts) + 'Z', '{A}', 1, ' stroke-linejoin="round"')


reg('add-to-favorites', 16, 16, _star(), 'two')
# Extrair tudo: folder outline + accent disc with a right arrow cut out
reg('extract-all', 16, 15,
    path(FOLDER_BACK) + path('M3.8 4.5H13.8A1.5 1.5 0 0 1 15.3 6V7M2.4 5.5L0.5 11.8V12.5A1 1 0 0 0 1.5 13.5H6.5') +
    '<mask id="m"><rect width="16" height="15" fill="#fff"/><path d="M9.2 10.5H13.8M11.8 8.6L13.8 10.5L11.8 12.4" fill="none" stroke="#000" stroke-width="1.2"/></mask>'
    '<circle cx="11" cy="10.4" r="4.5" fill="{A}" mask="url(#m)"/>', 'two')
# Ações de IA: large four-point sparkle + small sparkle + three ink dashes
def _sparkle(cx, cy, rv, rh, k=0.18):
    return fillp('M%s %sC%s %s %s %s %s %sC%s %s %s %s %s %sC%s %s %s %s %s %sC%s %s %s %s %s %sZ' % (
        f(cx), f(cy - rv), f(cx + rh * k), f(cy - rv * k), f(cx + rh * k), f(cy - rv * k), f(cx + rh), f(cy),
        f(cx + rh * k), f(cy + rv * k), f(cx + rh * k), f(cy + rv * k), f(cx), f(cy + rv),
        f(cx - rh * k), f(cy + rv * k), f(cx - rh * k), f(cy + rv * k), f(cx - rh), f(cy),
        f(cx - rh * k), f(cy - rv * k), f(cx - rh * k), f(cy - rv * k), f(cx), f(cy - rv)), '{A}')


reg('ai-actions', 16, 16,
    _sparkle(8.5, 4.6, 4.5, 4.6, 0.3) + _sparkle(12.6, 10.2, 2.7, 3.1, 0.3) +
    path('M3.8 7.2L0.8 10.2M6.8 10L3.8 13M2.8 13.3L0.8 15.3M6.9 13.4L4.9 15.4', INK, 0.9), 'two')
# Definir como plano de fundo: picture on a desktop base
reg('set-as-wallpaper', 16, 14,
    '<mask id="m"><rect width="9" height="9" fill="#fff"/><path d="M1.5 8.2L4.5 4.2L7.5 8.2" fill="none" stroke="#000" stroke-width="1.1"/></mask>'
    '<path d="%s" fill="{A}" mask="url(#m)"/>' % rr(0, 0, 9, 9, 3.2) +
    path('M10.5 2.5H13.5A2 2 0 0 1 15.5 4.5V10.5') + path(rr(0.5, 10.5, 15, 3, 1.5)), 'two')
# Girar para a direita / esquerda: curved double-bend arrow + right triangle
reg('rotate-right', 14, 14,
    path('M0.5 13.5H13.5V7.5Z') +
    path('M10.5 2.5H3.2A2.7 2.7 0 0 0 0.5 5.2V5.8A2.7 2.7 0 0 0 3.2 8.5H4.8M8.5 0.5L10.5 2.5L8.5 4.5', '{A}'), 'two')
reg('rotate-left', 14, 14,
    path('M13.5 13.5H0.5V7.5Z') +
    path('M3.5 2.5H10.8A2.7 2.7 0 0 1 13.5 5.2V5.8A2.7 2.7 0 0 1 10.8 8.5H9.2M5.5 0.5L3.5 2.5L5.5 4.5', '{A}'), 'two')
# Agrupar por: two groups = accent bracket + two ink lines
reg('group-by', 14, 14,
    path('M3 0.5H1.5A1 1 0 0 0 0.5 1.5V4.5A1 1 0 0 0 1.5 5.5H3', '{A}') +
    path('M3 8.5H1.5A1 1 0 0 0 0.5 9.5V12.5A1 1 0 0 0 1.5 13.5H3', '{A}') +
    path('M5 1.5H13.5M5 4.5H13.5M5 9.5H13.5M5 12.5H13.5'), 'two')
# Classificar por (submenu glyph): ink up arrow, accent down arrow

# View mode glyphs (Visualizar menu): monitor-like cells, all ink
reg('view-extra-large-icons', 14, 14,
    path(rr(0.5, 0.5, 13, 11, 2)) + path('M3 13.5H11'), 'mono')
reg('menu-view-large-icons', 12, 12,
    path(rr(0.5, 0.5, 11, 9, 2)) + path('M0.5 11.5H11.5'), 'mono')
reg('view-medium-icons', 10, 12,
    path(rr(0.5, 0.5, 9, 7, 2)) + path('M1.5 9.5H8.5M1.5 11.5H8.5'), 'mono')
reg('view-small-icons', 14, 14,
    path(rr(0.5, 0.5, 5, 5, 1.8)) + path(rr(8.5, 0.5, 5, 5, 1.8)) + path(rr(0.5, 8.5, 5, 5, 1.8)) + path(rr(8.5, 8.5, 5, 5, 1.8)), 'mono')
reg('view-list', 16, 10,
    path('M0 0.5H7M9 0.5H16M0 3.5H7M9 3.5H16M0 6.5H7M9 6.5H16M0 9.5H7M9 9.5H16'), 'mono')
reg('menu-view-details', 16, 10, path('M0 0.5H16M0 3.5H16M0 6.5H16M0 9.5H16'), 'mono')
reg('view-tiles', 16, 12,
    path(rr(0.5, 0.5, 5, 4, 1.5)) + path(rr(0.5, 7.5, 5, 4, 1.5)) + path('M8 1.5H15.5M8 8.5H15.5'), 'mono')
reg('view-content', 14, 14,
    path(rr(0.5, 0.5, 4, 3, 1)) + path(rr(0.5, 5.5, 4, 3, 1)) + path(rr(0.5, 10.5, 4, 3, 1)) +
    path('M7 1.5H13.5M7 6.5H13.5M7 11.5H13.5'), 'mono')
reg('panel-preview', 16, 12,
    path('M9.5 0.5H3A2.5 2.5 0 0 0 0.5 3V9A2.5 2.5 0 0 0 3 11.5H9.5') +
    path('M9.5 0.5H13A2.5 2.5 0 0 1 15.5 3V9A2.5 2.5 0 0 1 13 11.5H9.5Z', '{A}'), 'two')
reg('panel-nav', 16, 12,
    path('M6.5 0.5H13A2.5 2.5 0 0 1 15.5 3V9A2.5 2.5 0 0 1 13 11.5H6.5') +
    path('M6.5 0.5H3A2.5 2.5 0 0 0 0.5 3V9A2.5 2.5 0 0 0 3 11.5H6.5Z', '{A}'), 'two')
reg('view-compact', 16, 16,
    path('M3.5 0V6.5M3.5 16V9.5M0.4 3.3L3.5 6.5L6.6 3.3M0.4 12.7L3.5 9.5L6.6 12.7', '{A}') +
    path('M9.5 3.5H15.5M9.5 6.5H15.5M9.5 9.5H15.5M9.5 12.5H15.5'), 'two')
reg('show-item-checkboxes', 16, 15,
    path(FOLDER_TAB) +
    fillp(rr(7, 6, 9, 9, 1.8), '{A}') + path('M9.5 10.6L11.4 12.4L14 8.6', '#000000', 1), 'two')
reg('show-file-extensions', 12, 16,
    path('M0.5 13.5V2.5A2 2 0 0 1 2.5 0.5H6.5L11.5 5.5V13.5A2 2 0 0 1 9.5 15.5H2.5A2 2 0 0 1 0.5 13.5ZM6.5 0.7V3.5A2 2 0 0 0 8.5 5.5H11.2') +
    path('M3.5 6.5V13.5M2 6.5H5M2 13.5H5', '{A}'), 'two')
reg('show-hidden-items', 16, 10,
    path('M0.5 6.5C2.5 2.5 5 0.5 8 0.5C11 0.5 13.5 2.5 15.5 6.5M3.7 7.5L5.5 8.6M12.3 7.5L10.5 8.6') +
    '<circle cx="8" cy="6.4" r="2.8" fill="none" stroke="%s" stroke-width="1"/>' % INK, 'mono')
reg('select-all', 16, 16,
    path(rr(0.5, 0.5, 15, 15, 2), INK, 1, ' stroke-dasharray="3 1"') +
    fillp(rr(2, 2, 5, 5, 1.2), '{A}') + fillp(rr(9, 2, 5, 5, 1.2), '{A}') + fillp(rr(2, 9, 5, 5, 1.2), '{A}') + fillp(rr(9, 9, 5, 5, 1.2), '{A}'), 'two')
reg('select-none', 14, 14,
    path(rr(0.5, 0.5, 5, 5, 1.8)) + path(rr(8.5, 0.5, 5, 5, 1.8)) + path(rr(0.5, 8.5, 5, 5, 1.8)) + path(rr(8.5, 8.5, 5, 5, 1.8)), 'mono')
reg('invert-selection', 16, 16,
    path(rr(1.5, 1.5, 4.4, 4, 1.6)) + path(rr(10.5, 10.5, 4.4, 4, 1.6)) +
    fillp(rr(9, 2, 5, 5, 1.2), '{A}') + fillp(rr(2, 9, 5, 5, 1.2), '{A}') +
    path(rr(8.5, 0.5, 7, 7, 1.6), INK, 1, ' stroke-dasharray="3 1"') + path(rr(0.5, 8.5, 7, 7, 1.6), INK, 1, ' stroke-dasharray="3 1"'), 'two')


# Opções: 8-tooth gear (parametric, outline) with an accent ring
def _gear():
    cx = cy = 8.0
    tip, root = 7.4, 5.6                      # tuned against the capture (SSIM scan), not traced
    hw, fl = math.radians(16), math.radians(22)
    pts = []
    for i in range(8):
        a = math.radians(-90 + 45 * i)
        for da, rad in ((-hw - fl, root), (-hw, tip), (hw, tip), (hw + fl, root)):
            pts.append('%s %s' % (f(cx + rad * math.cos(a + da)), f(cy + rad * math.sin(a + da))))
    return path('M' + 'L'.join(pts) + 'Z', INK, 1, ' stroke-linejoin="round"') + \
        '<circle cx="8" cy="8" r="2.5" fill="none" stroke="{A}" stroke-width="1"/>'


reg('settings', 16, 16, _gear(), 'two')
reg('radio-bullet', 6, 6, '<circle cx="3" cy="3" r="3" fill="currentColor"/>', 'mono')
reg('menu-check', 10, 7, path('M0.4 3L3.2 5.9L9.6 0.4'), 'mono')
reg('menu-chevron-right', 6, 10, path('M0.5 0.5L5.5 5L0.5 9.5', INK, 0.85), 'mono')

# Barra de comandos especial: Lixeira / unidades
reg('recycle-restore-all', 14, 16,
    path('M3.5 0.5H9.5A2 2 0 0 1 11.5 2.5V11.5A2 2 0 0 1 9.5 13.5H4.5A2 2 0 0 1 2.5 11.5') +
    path('M13.5 3.5V12.5A3 3 0 0 1 10.5 15.5H4.5') +
    path('M0.5 3.5H4.5A3.6 3.6 0 1 1 0.9 6.9M2 1.5L0.5 3.5L2 5.5', '{A}'), 'two')
reg('recycle-restore-selected', 15, 16,
    path('M0.5 3.5H8A6 6 0 1 1 2 9.5M3 0.5L0.5 3.5L3 6.5', '{A}'), 'two')
reg('eject', 14, 14,
    path('M7 0.5L13.5 9.5V10.5H0.5V9.5Z', '{A}', 1, ' stroke-linejoin="round"') + path('M0 13.5H14', '{A}'), 'two')
# Esvaziar a Lixeira (barra da Lixeira): same bin as Excluir but lid at y=2.5, handle a bit wider (measured separately)
reg('recycle-empty', 16, 16,
    path('M0 2.5H16M5.8 2.5V1.8A1.3 1.3 0 0 1 7.1 0.5H8.9A1.3 1.3 0 0 1 10.2 1.8V2.5') +
    path('M1.5 3L3.2 13.3A2.2 2.2 0 0 0 5.4 15.5H10.6A2.2 2.2 0 0 0 12.8 13.3L14.5 3') +
    path('M6.5 6.5V11.5M9.5 6.5V11.5'), 'mono')

# Terminal (generic prompt in a window; no vendor logo): fixed greys, same in light and dark
reg('terminal', 16, 12,
    '<rect x="0" y="0" width="16" height="12" rx="1.5" fill="#404040"/>'
    '<path d="M1.5 0H5V2H0V1.5A1.5 1.5 0 0 1 1.5 0Z" fill="#CCCCCC"/><rect x="5" y="0" width="6" height="2" fill="#999999"/>'
    '<path d="M11 0H14.5A1.5 1.5 0 0 1 16 1.5V2H11Z" fill="#666666"/>' +
    path('M2.7 4.4L5.3 6.9L2.7 9.4', '#E6E6E6', 1.5, ' stroke-linejoin="round"') + '<rect x="8" y="8.2" width="4" height="1.8" fill="#E6E6E6"/>', 'fixed')
# Diálogos (32 px)
reg('dialog-warning', 28, 28,
    '<defs><linearGradient id="w" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#FFCA00"/><stop offset="1" stop-color="#FFB900"/></linearGradient></defs>'
    '<g transform="translate(14 0) scale(1.02 1.12) translate(-14 -1.2)">'
    '<path d="M14 1.2C14.9 1.2 15.5 1.7 16 2.5L27.1 22.8C27.9 24.3 26.9 26 25.2 26H2.8C1.1 26 0.1 24.3 0.9 22.8L12 2.5C12.5 1.7 13.1 1.2 14 1.2Z" fill="url(#w)"/></g>'
    '<path d="M12.8 8.6H15.2L14.8 18H13.2Z" fill="#000000"/><circle cx="14" cy="21.4" r="1.4" fill="#000000"/>', 'fixed', 32)
reg('dialog-file-delete', 32, 36,
    '<path d="M2 0.5H20L27.5 8V34A1.5 1.5 0 0 1 26 35.5H2A1.5 1.5 0 0 1 0.5 34V2A1.5 1.5 0 0 1 2 0.5Z" fill="#FAFAFA"/>'
    '<path d="M27.5 8V34A1.5 1.5 0 0 1 26 35.5H2A1.5 1.5 0 0 1 0.5 34" fill="none" stroke="#686764" stroke-width="1"/>'
    '<path d="M0.5 34V2A1.5 1.5 0 0 1 2 0.5H20L27.5 8" fill="none" stroke="#C8C7C6" stroke-width="1"/>'
    '<path d="M20 0.5V8H27.5" fill="#EAE9E9" stroke="#C8C7C6" stroke-width="1"/>'
    '<path d="M17 19L31 33M31 19L17 33" fill="none" stroke="#E0572B" stroke-width="3.2"/>', 'fixed', 36)
def render_all():
    SVG.mkdir(parents=True, exist_ok=True)
    out = []
    for name, (w, h, body, kind, size) in G.items():
        def sub(acc):
            b = body.replace('{A}', acc)
            return b
        if kind == 'two':
            light, dark = sub(ACC_L), sub(ACC_D)
            files = {name + '.svg': glyph(w, h, light, size), name + '.dark.svg': glyph(w, h, dark, size)}
        elif kind == 'phone':
            files = {name + '.svg': glyph(w, h, body.replace('{P}', '#636363'), size),
                     name + '.dark.svg': glyph(w, h, body.replace('{P}', '#8BD3E4'), size)}
        else:
            files = {name + '.svg': glyph(w, h, body, size)}
        for fn, txt in files.items():
            (SVG / fn).write_text(txt, encoding='ascii')
            out.append(fn)
    return out


if __name__ == '__main__':
    only = sys.argv[1:]
    names = render_all()
    print(len(G), 'glyphs,', len(names), 'files')
