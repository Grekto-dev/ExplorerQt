#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d6 driver: measured comparison of the hand-drawn F6 / special command-bar / dialog glyphs against VM crops.

Does NOT trace anything: renders our SVGs and compares them (SSIM/IoU/MAE/dE via tools/icons/compare.py) with
reference crops that live outside the repository (.state/p7/ref, inventory.pass2.json).  Writes JSON + side-by-side
sheets to .state/p7/out/d6/ (outside Git).

  /usr/bin/python3 tools/icons/drivers/d6_compare.py [--only name,name] [--out DIR] [--no-sheets]
"""
import argparse
import collections
import hashlib
import io
import json
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'icons'))
import compare  # noqa: E402
from d6_build_svgs import G  # noqa: E402

REF = Path('/home/pedro/win11-explorer-qt/.state/p7/ref')
OUT = Path('/home/pedro/win11-explorer-qt/.state/p7/out/d6')
SVG_DIR = REPO / 'icons' / 'clean' / 'svg'
INK = {'light': '#555555', 'dark': '#E0DFDF'}   # measured ink of the menu / command-bar glyphs (currentColor)
# the menu marks (bullet, check, chevron) are dimmer than the glyph ink (measured peak colours)
INK_OVERRIDE = {'radio-bullet': {'light': '#606060', 'dark': '#CFCFCF'}, 'menu-check': {'light': '#606060', 'dark': '#ABABAB'},
                'menu-chevron-right': {'light': '#7F7F7F', 'dark': '#BCBCBC'}}

CM = 'ctxmenu-moderno/'
# icon -> list of (reference id, theme); the first inventory record of each (id, theme) is used
SPECS = {
    'open-in-new-tab': [(CM + 'folder/row03/icone', 'dark'), (CM + 'zip/row04/icone', 'dark'), (CM + 'zip/row04/icone', 'light')],
    'open-in-new-window': [(CM + 'folder/row04/icone', 'dark'), (CM + 'zip/row05/icone', 'dark'), (CM + 'zip/row05/icone', 'light')],
    'show-more-options': [(CM + 'folder/row11/icone', 'dark'), (CM + 'folder/row11/icone', 'light'), (CM + 'png/row19/icone', 'dark')],
    'pin-to-quick-access': [(CM + 'folder/row05/icone', 'dark'), (CM + 'folder/row05/icone', 'light'), (CM + 'folder/row06/icone', 'dark')],
    'compress-to-zip': [(CM + 'folder/row07/icone', 'dark'), (CM + 'folder/row07/icone', 'light'), (CM + 'zip/row11/icone', 'dark')],
    'copy-as-path': [(CM + 'folder/row08/icone', 'dark'), (CM + 'folder/row08/icone', 'light'), (CM + 'png/row12/icone', 'dark')],
    'properties': [(CM + 'folder/row09/icone', 'dark'), (CM + 'folder/row09/icone', 'light'), (CM + 'fundo/row04/icone', 'dark')],
    'terminal': [(CM + 'folder/row10/icone', 'dark'), (CM + 'folder/row10/icone', 'light'), (CM + 'fundo/row05/icone', 'dark')],
    'open-with': [(CM + 'png/row03/icone', 'dark'), (CM + 'png/row03/icone', 'light'), (CM + 'lnk/row03/icone', 'dark')],
    'send-to-phone': [(CM + 'zip/row06/marcador', 'dark'), (CM + 'zip/row06/marcador', 'light'), (CM + 'lnk/row04/marcador', 'dark')],
    'open-file-location': [(CM + 'lnk/row06/icone', 'dark'), (CM + 'lnk/row06/icone', 'light')],
    'add-to-favorites': [(CM + 'zip/row10/icone', 'dark'), (CM + 'zip/row10/icone', 'light'), (CM + 'png/row10/icone', 'dark')],
    'extract-all': [(CM + 'zip/row08/icone', 'dark'), (CM + 'zip/row08/icone', 'light'), ('cmdbar/S7/extrair-tudo', 'dark'), ('cmdbar/S7/extrair-tudo', 'light')],
    'ai-actions': [(CM + 'png/row04/icone', 'dark'), (CM + 'png/row04/icone', 'light')],
    'set-as-wallpaper': [(CM + 'png/row07/icone', 'dark'), (CM + 'png/row07/icone', 'light'), ('cmdbar/S7/definir-como-fundo-de-tela', 'dark')],
    'rotate-right': [(CM + 'png/row08/icone', 'dark'), (CM + 'png/row08/icone', 'light'), ('cmdbar/S7/girar-para-a-direita', 'dark')],
    'rotate-left': [(CM + 'png/row09/icone', 'dark'), (CM + 'png/row09/icone', 'light'), ('cmdbar/S7/girar-para-a-esquerda', 'dark')],
    'group-by': [(CM + 'fundo/row02/icone', 'dark'), (CM + 'fundo/row02/icone', 'light')],
    'recycle-empty': [('cmdbar/S9/esvaziar-lixeira', 'dark'), (CM + 'zip/row00/icone4', 'dark'), (CM + 'zip/row00/icone4', 'light')],
    'view-extra-large-icons': [('menu/visualizar/icones-extra-grandes/icone', 'dark')],
    'menu-view-large-icons': [('menu/visualizar/icones-grandes/icone', 'dark')],
    'view-medium-icons': [('menu/visualizar/icones-medios/icone', 'dark')],
    'view-small-icons': [('menu/visualizar/icones-pequenos/icone', 'dark')],
    'view-list': [('menu/visualizar/lista/icone', 'dark')],
    'menu-view-details': [('menu/visualizar/detalhes/icone', 'dark')],
    'view-tiles': [('menu/visualizar/blocos/icone', 'dark')],
    'view-content': [('menu/visualizar/conteudo/icone', 'dark')],
    'panel-details': [('menu/visualizar/painel-detalhes/icone', 'dark')],
    'panel-preview': [('menu/visualizar/painel-visualizacao/icone', 'dark')],
    'panel-nav': [('menu/visualizar/mostrar/painel-navegacao/icone', 'dark')],
    'view-compact': [('menu/visualizar/mostrar/exibicao-compacta/icone', 'dark')],
    'show-item-checkboxes': [('menu/visualizar/mostrar/caixas-selecao/icone', 'dark')],
    'show-file-extensions': [('menu/visualizar/mostrar/extensoes-nomes/icone', 'dark')],
    'show-hidden-items': [('menu/visualizar/mostrar/itens-ocultos/icone', 'dark')],
    'select-all': [('menu/mais-opcoes/selecionar-tudo/icone', 'dark')],
    'select-none': [('menu/mais-opcoes/limpar-selecao/icone', 'dark')],
    'invert-selection': [('menu/mais-opcoes/inverter-selecao/icone', 'dark')],
    'settings': [('menu/mais-opcoes/opcoes/icone', 'dark')],
    'radio-bullet': [('menu/classificar/nome/marcador', 'dark'), ('menu/classificar/nome/marcador', 'light')],
    'menu-check': [('menu/visualizar/mostrar/painel-navegacao/marcador', 'dark')],
    'menu-chevron-right': [(CM + 'zip/row03/chevron', 'dark'), (CM + 'zip/row03/chevron', 'light'), ('menu/classificar/mais/chevron', 'dark')],
    'recycle-restore-all': [('cmdbar/S9/restaurar-todos-os-itens', 'dark')],
    'recycle-restore-selected': [('cmdbar/S9/restaurar-os-itens-selecionados', 'dark')],
    'eject': [('cmdbar/S9/ejetar', 'dark')],
    'dialog-warning': [('dialog/rename-ext/icone0', 'dark')],
    'dialog-file-delete': [('dialog/delperm/icone0', 'dark'), ('dialog/empty-confirm/icone0', 'dark')],
    # glyphs drawn by d4 (names reused); compared against the same art in the menus / special bars
    'cut': [(CM + 'zip/row00/icone0', 'dark'), (CM + 'zip/row00/icone0', 'light')],
    'copy': [(CM + 'zip/row00/icone1', 'dark'), (CM + 'zip/row00/icone1', 'light')],
    'rename': [(CM + 'zip/row00/icone2', 'dark'), (CM + 'zip/row00/icone2', 'light')],
    'share': [(CM + 'zip/row00/icone3', 'dark'), (CM + 'zip/row00/icone3', 'light'), (CM + 'zip/row07/icone', 'dark'), (CM + 'png/row06/icone', 'dark')],
    'delete': [(CM + 'zip/row00/icone4', 'dark'), (CM + 'zip/row00/icone4', 'light'), ('cmdbar/S9/esvaziar-lixeira', 'dark')],
    'new': [(CM + 'fundo/row03/icone', 'dark'), (CM + 'fundo/row03/icone', 'light')],
    'view': [('cmdbar/S9/visualizar', 'dark'), ('cmdbar/S7/visualizar', 'light')],
    'sort': [(CM + 'fundo/row01/icone', 'dark'), (CM + 'fundo/row01/icone', 'light')],
}

# The heuristic light crops are shifted or missing IDs. These boxes were checked
# against the visible labels at 100%; coordinates are relative to the panel PNG.
VIS, SHOW, MORE = 'menu/visualizar/panel', 'menu/visualizar/mostrar/panel', 'menu/mais-opcoes/panel'
LIGHT_PANEL_CROPS = {
    'view-extra-large-icons': (VIS, (52, 12, 74, 34)),
    'menu-view-large-icons': (VIS, (53, 44, 73, 64)),
    'view-medium-icons': (VIS, (54, 76, 72, 94)),
    'view-small-icons': (VIS, (52, 108, 74, 130)),
    'view-list': (VIS, (51, 142, 75, 160)),
    'menu-view-details': (VIS, (51, 174, 75, 192)),
    'view-tiles': (VIS, (51, 205, 75, 225)),
    'view-content': (VIS, (52, 236, 74, 258)),
    'panel-details': (VIS, (51, 272, 75, 292)),
    'panel-preview': (VIS, (51, 304, 75, 324)),
    'panel-nav': (SHOW, (44, 15, 68, 35)),
    'view-compact': (SHOW, (44, 48, 68, 72)),
    'show-item-checkboxes': (SHOW, (44, 84, 68, 107)),
    'show-file-extensions': (SHOW, (46, 115, 66, 139)),
    'show-hidden-items': (SHOW, (44, 150, 68, 168)),
    'menu-check': (SHOW, (17, 18, 35, 33)),
    'select-all': (MORE, (20, 54, 44, 78)),
    'select-none': (MORE, (21, 87, 43, 109)),
    'invert-selection': (MORE, (20, 118, 44, 142)),
    'settings': (MORE, (20, 191, 44, 215)),
}
for icon, (rid, _) in LIGHT_PANEL_CROPS.items():
    SPECS[icon].append((rid, 'light'))

# No usable light capture for these contexts, not a waiver for a missing file.
# For the first three, the light SVG is explicitly derived from dark geometry.
DERIVED_LIGHT = {'recycle-restore-all', 'recycle-restore-selected', 'eject'}
NO_LIGHT_CAPTURE = DERIVED_LIGHT | {'dialog-warning', 'dialog-file-delete'}
DARK_VARIANTS = {name for name, (_, _, _, kind, _) in G.items() if kind in ('two', 'phone')} | {
    'cut', 'copy', 'rename', 'share', 'new', 'sort', 'panel-details',
}

_inv = None


def inventory():
    global _inv
    if _inv is None:
        data = json.loads((REF / 'inventory.pass2.json').read_text(encoding='utf-8'))
        if not isinstance(data, list) or not data:
            raise ValueError('inventory.pass2.json must be a non-empty list')
        _inv = data
    return _inv


def find(iid, theme):
    for i in inventory():
        if i['id'] == iid and i['theme'] == theme:
            return i
    raise KeyError((iid, theme))


def read_capture(icon, inv):
    """Return the selected RGB crop and optional panel-local box, after checking the source bytes."""
    if inv['scale'] != 100:
        raise ValueError(f"{inv['uid']}: expected a 100% capture")
    data = (REF / inv['file']).read_bytes()
    if hashlib.sha256(data).hexdigest() != inv['sha256']:
        raise ValueError(f"{inv['uid']}: capture SHA-256 mismatch")
    with Image.open(io.BytesIO(data)) as im:
        src = im.convert('RGB')
    panel = LIGHT_PANEL_CROPS.get(icon)
    if panel and (inv['id'], inv['theme']) == (panel[0], 'light'):
        x0, y0, x1, y1 = box = panel[1]
        if not (0 <= x0 < x1 <= src.width and 0 <= y0 < y1 <= src.height):
            raise ValueError(f"{inv['uid']}: subcrop {box} is outside the panel")
        return src.crop(box), box
    return src, None


def border_bg(im):
    px = im.load()
    w, h = im.size
    cnt = collections.Counter()
    for x in range(w):
        cnt[px[x, 0]] += 1
        cnt[px[x, h - 1]] += 1
    for y in range(h):
        cnt[px[0, y]] += 1
        cnt[px[w - 1, y]] += 1
    c = cnt.most_common(1)[0][0]
    return '#%02X%02X%02X' % c[:3]


def make_svg(src, side):
    """copy of the svg whose viewBox is re-centred so that the canvas side == the crop side (1 logical px = 1 px)"""
    t = src.read_text(encoding='ascii')
    m = re.search(r'viewBox="0 0 (\d+) (\d+)"', t)
    S = int(m.group(1))
    lo = S / 2 - side / 2
    return t.replace(m.group(0), 'viewBox="%.4f %.4f %.4f %.4f"' % (lo, lo, side, side), 1)


def svg_for(icon, theme):
    suffix = '.dark' if theme == 'dark' and icon in DARK_VARIANTS else ''
    return SVG_DIR / f'{icon}{suffix}.svg'


def run_one(icon, rid, theme, outdir, tmp, *, sheets=True):
    inv = find(rid, theme)
    src, box = read_capture(icon, inv)
    bg = border_bg(src)
    side = max(src.size)
    rp = tmp / 'ref.png'
    src.save(rp)
    sp = tmp / 'icon.svg'
    sp.write_text(make_svg(svg_for(icon, theme), side), encoding='ascii')
    ink = INK_OVERRIDE.get(icon, INK)[theme]
    tag = f"{icon}__{re.sub(r'[^a-zA-Z0-9_-]', '_', inv['uid'])}"
    res = {}
    for mode, align in (('aligned', True), ('placed', False)):
        sheet = outdir / 'sheets' / f'{tag}_{mode}.png' if sheets else None
        r = compare.compare(sp, rp, bg=bg, ref_scale=1.0, align=align, ink=ink, sheet=sheet)
        for k in ('ref', 'svg'):
            r.pop(k, None)
        res[mode] = r
    return dict(icon=icon, theme=theme, ref_id=rid, ref_uid=inv['uid'], ref_sha256=inv['sha256'],
                crop=list(src.size), ref_box_in_crop=box, bg=bg, ink=ink, **res)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--only')
    ap.add_argument('--out', default=str(OUT))
    ap.add_argument('--no-sheets', action='store_true')
    a = ap.parse_args(argv)
    only = set(SPECS) if a.only is None else {token.strip() for token in a.only.split(',')}
    if unknown := only - SPECS.keys():
        ap.error(f"unknown --only target(s): {', '.join(map(repr, sorted(unknown)))}")
    if not only:
        ap.error('no targets selected')
    try:
        inventory()
    except (OSError, ValueError) as e:
        ap.error(f'inventory: {e}')
    outdir = Path(a.out)
    outdir.mkdir(parents=True, exist_ok=True)
    results = []
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        for icon, refs in SPECS.items():
            if icon not in only:
                continue
            themes = {theme for _, theme in refs}
            expected = {'dark'} if icon in NO_LIGHT_CAPTURE else {'dark', 'light'}
            for theme in sorted(expected - themes):
                results.append(dict(icon=icon, theme=theme, ref_id='', error='no reference specified for expected theme'))
            if 'light' not in themes and not svg_for(icon, 'light').is_file():
                results.append(dict(icon=icon, theme='light', ref_id='', error=f'missing SVG: {svg_for(icon, "light")}'))
            for rid, theme in refs:
                try:
                    results.append(run_one(icon, rid, theme, outdir, tmp, sheets=not a.no_sheets))
                except Exception as e:   # preserve successful comparisons, but fail the run
                    results.append(dict(icon=icon, theme=theme, ref_id=rid, error=str(e)))
    (outdir / 'd6_results.json').write_text(json.dumps(results, indent=1))
    print(f"{'icon':22s} {'ref':40s} | aligned ssim iou dE | placed ssim iou | size_ratio offset")
    for r in results:
        if 'error' in r:
            print(r['icon'], r['theme'], r['ref_id'], 'ERROR', r['error'], file=sys.stderr)
            continue
        A, P = r['aligned'], r['placed']
        f = lambda m: '%.3f %.3f %5.1f' % (m['metrics']['ssim'], m['metrics']['iou'], m['metrics']['delta_e_ink'] if m['metrics']['delta_e_ink'] is not None else -1)
        print(f"{r['icon']:22s} {r['ref_id'][-38:]:38s}{r['theme'][0]} | {f(A)} | {P['metrics']['ssim']:.3f} {P['metrics']['iou']:.3f} | {A['ink_size_ratio']} {A['ink_offset_px']}")
    measured = sum('error' not in r for r in results)
    errors = len(results) - measured
    print(f'{len(only)} targets, {measured} measurements, {errors} errors')
    return 0 if measured and not errors else 1


if __name__ == '__main__':
    raise SystemExit(main())
