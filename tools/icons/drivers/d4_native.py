#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d4 native-grid driver (leva 3): compares our hand-drawn SVGs with the 100 % crops of the second capture pass
(inventory.pass2.json) WITHOUT ink-box alignment.  The UIA rectangle of the 16x16 glyph cell is known for the command-bar
crops (extra.uia_rect), so the SVG viewBox (0 0 16 16) is rendered 1:1 on that cell and the result is compared pixel by
pixel (SSIM 7x7 on luma, MAE, IoU of the ink mask, ink-box offset).  Where the cell is not known (tab, header, nav-pane
chevrons) the cell is the ink-box centre +- the offset recorded in SPECS (UNMEASURED, reported as such).
Nothing is traced: references are only read and compared; output goes to .state/p7/out/d4/ (outside Git).

  /usr/bin/python3 tools/icons/drivers/d4_native.py [--only a,b] [--svg-dir DIR] [--out DIR]
"""
import argparse
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'icons'))
import compare  # noqa: E402
import render  # noqa: E402

REF = Path('/home/pedro/win11-explorer-qt/.state/p7/ref')
OUT = Path('/home/pedro/win11-explorer-qt/.state/p7/out/d4')
SVG_DIR = REPO / 'icons' / 'clean' / 'svg'
SS = 8   # supersampling of the 16 px cell (box filter = ideal area coverage)

INK = {'cmd': {'light': '#555555', 'dark': '#E0DFDF'}, 'chrome': {'light': '#1B1B1B', 'dark': '#FFFFFF'}}
DISABLED = 0.36

# (icon, pass2 id, ref state or None=best, tone, cell rule, opacity, extra)
# cell rule: 'uia' = extra.uia_rect; ('ink', dx, dy) = cell origin = ink-box centre - (8+dx, 8+dy)  (UNMEASURED offset)
CMD = [('new', 'novo', 1), ('cut', 'recortar', 1), ('copy', 'copiar', 1), ('paste', 'colar', DISABLED),
       ('rename', 'renomear', 1), ('share', 'compartilhar', 1), ('delete', 'excluir', 1), ('sort', 'classificar', 1),
       ('view', 'visualizar', 1), ('panel-details', 'detalhes', 1)]
SPECS = []
for icon, nm, op in CMD:
    sid = 'S7'
    st = 'ctx-pass2-txt'
    if nm == 'colar':
        st = 'ctx-pass2-txt'
    for th in ('light', 'dark'):
        SPECS.append(dict(icon=icon, iid=f'cmdbar/{sid}/{nm}', state=st, theme=th, tone='cmd', cell='uia', opacity=op))
# other pass-2 crops with an ink-centred cell (offset UNMEASURED)
SPECS += [
    dict(icon='tab-close', iid='tab/fechar', state='normal', theme='light', tone='chrome', cell=('ink', 0, 0), opacity=1),
    dict(icon='tab-close', iid='tab/fechar', state='normal', theme='dark', tone='chrome', cell=('ink', 0, 0), opacity=1),
    dict(icon='tab-new', iid='tab/nova', state='normal', theme='light', tone='chrome', cell=('ink', 0, 0), opacity=1),
    dict(icon='tab-new', iid='tab/nova', state='normal', theme='dark', tone='chrome', cell=('ink', 0, 0), opacity=1),
]
for th in ('light', 'dark'):
    SPECS += [
        dict(icon='sort-asc', iid='header/sort-up', state='crescente', theme=th, tone='x', cell=('ink', 0, 0), opacity=1,
             ink={'light': '#595959', 'dark': '#ABABAB'}, crop=(0, 0, 16, 7)),
        dict(icon='sort-desc', iid='header/sort-down', state='decrescente', theme=th, tone='x', cell=('ink', 0, 0),
             opacity=1, ink={'light': '#595959', 'dark': '#ABABAB'}, crop=(0, 0, 15, 7)),
        dict(icon='expand', iid='navpane/onedrive/chevron', state='normal-recolhido', theme=th, tone='x',
             cell=('ink', 0, 0), opacity=1, ink={'light': '#8B8B8B', 'dark': '#D9D9D9'}),
        dict(icon='collapse', iid='navpane/este-computador-expandido/chevron', state='este-computador-expandido', theme=th,
             tone='x', cell=('ink', 0, 0), opacity=1, ink={'light': '#1B1B1B', 'dark': '#FFFFFF'}),
        dict(icon='pin', iid='navpane/downloads/alfinete', state='normal-recolhido', theme=th, tone='x', cell=('ink', 0, 0),
             opacity=1, ink={'light': '#95A0A6', 'dark': '#95A0A6'}),
    ]


SPECS += [dict(icon='chevron-right', iid='menu/classificar/agrupar-por/chevron', state='normal', theme=th, tone='x',
               cell=('ink', 0, 0), opacity=1, ink={'light': '#767676', 'dark': '#C3C3C3'}) for th in ('light', 'dark')]


def inv2():
    return json.load(open(REF / 'inventory.pass2.json'))


def find(items, iid, theme, state):
    for x in items:
        if x['id'] == iid and x['theme'] == theme and (state is None or x['state'] == state):
            return x
    raise KeyError((iid, theme, state))


def bg_of(x):
    return tuple(x.get('bg') or (255, 255, 255))


def render_cell(svg_text, ink, opacity):
    im = render.render_svg(svg_text, 16 * SS, ink=ink)
    if opacity != 1:
        a = im.getchannel('A').point(lambda v: int(v * opacity))
        im.putalpha(a)
    return im


def svg_for(icon, theme, svg_dir):
    d = Path(svg_dir) / f'{icon}.dark.svg'
    return d if theme == 'dark' and d.is_file() else Path(svg_dir) / f'{icon}.svg'


def place(ref_rgb, bgc, cell_xy, cell_im):
    """composite the SS-times supersampled cell on a SS-times canvas of the crop, then box-reduce"""
    w, h = ref_rgb.size
    big = Image.new('RGBA', (w * SS, h * SS), tuple(bgc) + (255,))
    layer = Image.new('RGBA', big.size, (0, 0, 0, 0))
    layer.paste(cell_im, (round(cell_xy[0] * SS), round(cell_xy[1] * SS)))
    big = Image.alpha_composite(big, layer).convert('RGB')
    return big.resize((w, h), Image.Resampling.BOX)


def ink_mask(rgb, bgc, thr=24):
    a = np.abs(np.asarray(rgb).astype(int) - np.array(bgc)).max(2)
    return a > thr


def bbox(mask):
    ys, xs = np.where(mask)
    return [int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1]


def run_spec(items, spec, svg_dir, outdir):
    x = find(items, spec['iid'], spec['theme'], spec['state'])
    ref = Image.open(REF / x['file']).convert('RGB')
    if spec.get('crop'):
        ref = ref.crop(spec['crop'])
    bgc = bg_of(x)
    cb = x['crop_box_in_full']
    rm = ink_mask(ref, bgc)
    rb = bbox(rm)
    if spec['cell'] == 'uia':
        ur = x['extra']['uia_rect']
        cell = (ur[0] - cb[0], ur[1] - cb[1])
    else:
        _, dx, dy = spec['cell']
        cell = ((rb[0] + rb[2]) / 2 - 8 - dx, (rb[1] + rb[3]) / 2 - 8 - dy)
    ink = (spec['ink'] if 'ink' in spec else INK[spec['tone']])[spec['theme']]
    svgp = svg_for(spec['icon'], spec['theme'], svg_dir)
    cim = render_cell(svgp.read_text(encoding='ascii'), ink, spec['opacity'])
    mine = place(ref, bgc, cell, cim)
    sm = ink_mask(mine, bgc)
    sb = bbox(sm) if sm.any() else rb
    ref_c = ref
    ssim_v, _ = compare.ssim(ref_c, mine)
    mae = float(np.abs(np.asarray(ref_c).astype(float) - np.asarray(mine).astype(float)).mean())
    inter = (rm & sm).sum()
    union = (rm | sm).sum()
    tag = f"{spec['icon']}__{spec['theme'][0]}100"
    zoom = 12
    sheet = Image.new('RGB', (ref.width * zoom * 3 + 16, ref.height * zoom), (120, 120, 120))
    diff = np.abs(np.asarray(ref_c).astype(int) - np.asarray(mine).astype(int)).clip(0, 255).astype('uint8')
    diff = 255 - np.minimum(diff.astype(int) * 3, 255).astype('uint8')
    for k, im in enumerate((ref_c, mine, Image.fromarray(diff))):
        sheet.paste(im.resize((ref.width * zoom, ref.height * zoom), Image.Resampling.NEAREST), (k * (ref.width * zoom + 8), 0))
    (outdir / 'sheets').mkdir(parents=True, exist_ok=True)
    sheet.save(outdir / 'sheets' / f'native_{tag}.png')
    return dict(icon=spec['icon'], theme=spec['theme'], ref_id=x['id'], ref_state=x['state'], ref_sha256=x['sha256'],
                cell_xy_in_crop=[round(float(cell[0]), 2), round(float(cell[1]), 2)],
                cell_rule=spec['cell'] if spec['cell'] == 'uia' else 'ink-centre (UNMEASURED offset)',
                ssim=round(float(ssim_v), 4), mae=round(mae, 3), iou=round(float(inter / union), 4),
                ref_ink_box_in_cell=[round(float(rb[0] - cell[0]), 2), round(float(rb[1] - cell[1]), 2),
                                     round(float(rb[2] - cell[0]), 2), round(float(rb[3] - cell[1]), 2)],
                svg_ink_box_in_cell=[round(float(sb[0] - cell[0]), 2), round(float(sb[1] - cell[1]), 2),
                                     round(float(sb[2] - cell[0]), 2), round(float(sb[3] - cell[1]), 2)])


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', default='')
    ap.add_argument('--svg-dir', default=str(SVG_DIR))
    ap.add_argument('--out', default=str(OUT))
    ap.add_argument('--json', default='d4_native.json')
    a = ap.parse_args(argv)
    only = set(filter(None, a.only.split(',')))
    items = inv2()
    res = []
    for sp in SPECS:
        if only and sp['icon'] not in only:
            continue
        try:
            res.append(run_spec(items, sp, a.svg_dir, Path(a.out)))
        except Exception as e:   # report, keep going
            res.append(dict(icon=sp['icon'], theme=sp['theme'], error=repr(e)))
    Path(a.out).mkdir(parents=True, exist_ok=True)
    (Path(a.out) / a.json).write_text(json.dumps(res, indent=1))
    for r in res:
        if 'error' in r:
            print(r)
            continue
        print(f"{r['icon']:14s} {r['theme'][0]}100 ssim {r['ssim']:.3f} iou {r['iou']:.3f} mae {r['mae']:.2f} ref {r['ref_ink_box_in_cell']} svg {r['svg_ink_box_in_cell']}")


if __name__ == '__main__':
    main()
