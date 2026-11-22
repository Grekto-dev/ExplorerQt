#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d5 driver: measured comparison of the hand-drawn F5 frame/navigation glyphs (second capture pass).

Does NOT trace anything: it renders our SVGs and compares them with reference crops that live outside the
repository (.state/p7/ref, inventory.pass2.json; every crop is 100 % scale = 1 logical px = 1 physical px).
For every icon x theme it reports

  exact    pixel-by-pixel at an assumed crop origin (ox, oy), or with the SVG cell centered on the reference ink box
           for D4 glyphs; 8x supersampling with area averaging -> MAE (0-255), SSIM and ink-mask IoU;
  best     minimum MAE over a +-1.5 px shift search from that origin, in 0.25 px steps;
  aligned  tools/icons/compare.compare (ink boxes aligned and resized, Lanczos) compares shape, not placement.

and writes JSON + side-by-side sheets to .state/p7/out/d5/ (outside Git).

  /usr/bin/python3 tools/icons/drivers/d5_compare.py [--navpane] [--only name,name] [--out DIR] [--no-sheets]
"""
import argparse
import json
import re
import shutil
import sys
import tempfile
from pathlib import Path
from urllib.parse import quote

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'icons'))
import compare  # noqa: E402
import render  # noqa: E402

REF = Path('/home/pedro/win11-explorer-qt/.state/p7/ref')
OUT = Path('/home/pedro/win11-explorer-qt/.state/p7/out/d5')
SVG_DIR = REPO / 'icons' / 'clean' / 'svg'
SS = 8

# ---------------------------------------------------------------------------------------------------------------
# Specs.  ref = (inventory id, state, file-name substring or None, extra.mode or None).
# ox, oy: assumed crop coordinates for the SVG origin (0,0); None centres the SVG cell on the crop's ink box
# for D4 glyphs. Neither defines a measured origin in the actual control.
# ink: colour that currentColor takes (measured / fitted; see the report).
# ---------------------------------------------------------------------------------------------------------------
SPECS = []


def add(icon, theme, ref, ink, ox=None, oy=None, svg=None, note=''):
    SPECS.append(dict(icon=icon, theme=theme, ref=ref, ink=ink, ox=ox, oy=oy, svg=svg or icon, note=note))


for th, k, ink in (('light', 'norm', '#000000'), ('dark', 'norm', '#FFFFFF')):
    add('minimize', th, ('caption/minimizar/glyph', 'normal', None, k), ink, 1, -4)
    add('maximize', th, ('caption/maximizar/glyph', 'normal', None, k), ink, 1, 1)
for th, ink in (('light', '#000000'), ('dark', '#FFFFFF')):
    add('restore', th, ('caption/restaurar/glyph', 'normal', None, 'max'), ink, 1, 1)
    add('close', th, ('caption/fechar/glyph', 'normal', None, 'norm'), ink, 1, 1)
add('search', 'light', ('search/lupa', 'normal', None, None), '#2A2A2A', 2, 2)
add('search', 'dark', ('search/lupa', 'normal', None, None), '#FBFBFB', 2, 2)
add('search-clear', 'light', ('search/limpar', 'foco-texto', None, None), '#585858', .62, .62)
add('search-clear', 'dark', ('search/limpar', 'foco-texto', None, None), '#C9C9C9', .62, .62)
for th in ('light', 'dark'):
    add('checkbox-unchecked', th, ('checkbox/cabecalho', 'nenhuma-marcada', None, None), '#000000', 4, 4)
    add('checkbox-checked', th, ('checkbox/cabecalho', 'marcada', None, None), '#000000', 4, 4)
    add('checkbox-checked', th, ('checkbox/detalhes', 'marcada', None, None), '#000000', 2, 4, note='row crop (selected row bg)')
add('header-sort-asc', 'light', ('header/sort-up', 'crescente', 'hdr-name-1', None), '#303030', -.5, -5.5)
add('header-sort-asc', 'dark', ('header/sort-up', 'crescente', 'hdr-name-1', None), '#D0D0D0', -.5, -5.5)
add('header-sort-desc', 'light', ('header/sort-down', 'decrescente', 'hdr-name-2', None), '#303030', -.5, -5)
add('header-sort-desc', 'dark', ('header/sort-down', 'decrescente', 'hdr-name-2', None), '#D0D0D0', -.5, -5)
add('view-details', 'light', ('statusbar/detalhes', 'selecionado', None, None), '#555555', 2, 1)
add('view-large-icons', 'light', ('statusbar/icones-grandes', 'normal', None, None), '#555555', 2, 2)
# d4 glyphs measured against the new 100 % references (placement = ink centred on the 16 cell, then searched)
for th, ink in (('light', '#1B1B1B'), ('dark', '#FFFFFF')):
    add('collapse', th, ('navpane/este-computador-expandido/chevron', 'este-computador-expandido', None, None),
        ink, note='shared d4 glyph vs pass-2 reference; not owned by d5')
    add('tab-new', th, ('tab/nova', 'normal', None, None), ink, svg='tab-new', note='d4 glyph vs pass-2 reference')
    add('tab-close', th, ('tab/fechar', 'normal', None, None), ink, svg='tab-close', note='d4 glyph vs pass-2 reference')
add('expand', 'light', ('navpane/onedrive/chevron', 'normal-recolhido', None, None), '#8B8B8B', note='d4 glyph vs pass-2 reference')
add('expand', 'dark', ('navpane/onedrive/chevron', 'normal-recolhido', None, None), '#D9D9D9', note='d4 glyph vs pass-2 reference')
add('pin-nav', 'light', ('navpane/documentos/alfinete', 'normal-recolhido', None, None), '#95A0A6', 1.66, 1.28)
add('pin-nav', 'dark', ('navpane/documentos/alfinete', 'normal-recolhido', None, None), '#95A0A6', 1.66, 1.28)
add('tree-expand', 'light', ('navpane/onedrive/chevron', 'normal-recolhido', None, None), '#8B8B8B', -1.25, .5)
add('tree-expand', 'dark', ('navpane/onedrive/chevron', 'normal-recolhido', None, None), '#D9D9D9', -1.25, .5)
add('pin', 'light', ('navpane/documentos/alfinete', 'normal-recolhido', None, None), '#95A0A6', note='d4 glyph vs pass-2 reference')
add('pin', 'dark', ('navpane/documentos/alfinete', 'normal-recolhido', None, None), '#95A0A6', note='d4 glyph vs pass-2 reference')
add('sort-asc', 'light', ('header/sort-up', 'crescente', 'hdr-name-1', None), '#303030', note='d4 glyph vs pass-2 reference')
add('sort-desc', 'light', ('header/sort-down', 'decrescente', 'hdr-name-2', None), '#303030', note='d4 glyph vs pass-2 reference')


def inventory():
    return json.loads((REF / 'inventory.pass2.json').read_text(encoding='utf-8'))


def find(theme, ref, entries=None):
    iid, state, sub, mode = ref
    for i in inventory() if entries is None else entries:
        if (i['id'] == iid and i['theme'] == theme and i['scale'] == 100
                and (state is None or i['state'] == state) and (sub is None or sub in i['file'])
                and (mode is None or (i.get('extra') or {}).get('mode') == mode)):
            return i
    raise ValueError('no matching 100% reference')


def vb_side(text):
    m = re.search(r'viewBox="([-0-9. ]+)"', text)
    return float(m.group(1).split()[2])


def placed_svg(text, w, h, ox, oy):
    return re.sub(r'viewBox="[^"]*"', 'viewBox="%g %g %d %d"' % (-ox, -oy, w, h), text, 1)


def raster(text, w, h, ox, oy, ink, bg):
    im = render.render_svg(placed_svg(text, w, h, ox, oy), (w * SS, h * SS), ink=ink)
    arr = np.array(im).astype(float)
    al = arr[..., 3:4] / 255
    pm = (arr[..., :3] * al).reshape(h, SS, w, SS, 3).mean(axis=(1, 3))
    alm = al.reshape(h, SS, w, SS, 1).mean(axis=(1, 3))
    return pm + np.array(bg, float) * (1 - alm)


def metrics(ref, out, bg):
    mae = float(np.abs(ref - out).mean())
    a = Image.fromarray(np.clip(ref + .5, 0, 255).astype(np.uint8))
    b = Image.fromarray(np.clip(out + .5, 0, 255).astype(np.uint8))
    ssim_v, _ = compare.ssim(a, b)
    bgv = np.array(bg, float)
    ma = np.abs(ref - bgv).max(axis=2) > 32
    mb = np.abs(out - bgv).max(axis=2) > 32
    un = (ma | mb).sum()
    return dict(mae=round(mae, 3), ssim=round(float(ssim_v), 4), iou=round(float((ma & mb).sum() / un), 4) if un else None)


def ink_center(ref, bg):
    m = np.abs(ref - np.array(bg, float)).max(axis=2) > 32
    ys, xs = np.where(m)
    if not xs.size:
        raise ValueError('reference crop has no ink')
    return (xs.min() + xs.max() + 1) / 2, (ys.min() + ys.max() + 1) / 2


def reference_record(inv):
    return dict(ref_id=inv['id'], ref_state=inv['state'], ref_sha256=inv['sha256'], ref_uid=inv['uid'])


def sheet_tag(icon, inv):
    # Percent-encode separators without collapsing distinct UIDs into the same name.
    return f"{icon}__{quote(inv['uid'], safe='')}"


def run_one(spec, inv, src, text, tmp, sheets):
    ref = np.array(src).astype(float)
    h, w, _ = ref.shape
    bg = tuple(int(v) for v in ref[0, 0])
    side = vb_side(text)
    assumed = spec['ox'] is not None
    if assumed:
        ox, oy = spec['ox'], spec['oy']
    else:
        cx, cy = ink_center(ref, bg)
        ox, oy = cx - side / 2, cy - side / 2
    placed = raster(text, w, h, ox, oy, spec['ink'], bg)
    exact = metrics(ref, placed, bg)
    best, bshift = None, (0, 0)
    for dx in np.arange(-1.5, 1.51, .25):
        for dy in np.arange(-1.5, 1.51, .25):
            m = metrics(ref, raster(text, w, h, ox + dx, oy + dy, spec['ink'], bg), bg)
            if best is None or m['mae'] < best['mae']:
                best, bshift = m, (float(dx), float(dy))
    # compare.compare on a re-centred copy (1 unit = 1 reference pixel), aligned and placed
    lo = side / 2 - max(w, h) / 2
    t2 = re.sub(r'viewBox="[^"]*"', 'viewBox="%.4f %.4f %d %d"' % (lo, lo, max(w, h), max(w, h)), text, 1)
    sp, rp = tmp / 'icon.svg', tmp / 'ref.png'
    sp.write_text(t2, encoding='ascii')
    Image.fromarray(ref.astype(np.uint8)).save(rp)
    tag = sheet_tag(spec['icon'], inv)
    bgh = '#%02X%02X%02X' % bg
    al = compare.compare(sp, rp, bg=bgh, ref_scale=1.0, align=True, ink=spec['ink'],
                         sheet=(sheets / f'{tag}_aligned.png') if sheets else None)
    res = dict(icon=spec['icon'], theme=spec['theme'], scale=100, **reference_record(inv),
               bg=bgh, ink=spec['ink'], svg=spec['svg'] + '.svg', note=spec['note'],
               origin_in_crop=[ox, oy], nominal_placement=assumed,
               origin_method='assumed-crop-origin' if assumed else 'reference-ink-box-center', exact=exact,
               best=dict(best, shift_px=[round(bshift[0], 2), round(bshift[1], 2)]),
               aligned=dict(ssim=al['metrics']['ssim'], iou=al['metrics']['iou'], mae=al['metrics']['mae_mean'],
                            delta_e_ink=al['metrics']['delta_e_ink'], ink_size_ratio=al['ink_size_ratio'],
                            ref_ink_size=al['ref_ink_size_logical'], svg_ink_size=al['svg_ink_size_logical']))
    if sheets:   # unshifted comparison: ref | ours | |diff|x3, 10x
        d = np.clip(np.abs(ref - placed) * 3, 0, 255)
        row = np.concatenate([ref, placed, 255 - d], axis=1)
        im = Image.fromarray(np.clip(row + .5, 0, 255).astype(np.uint8)).resize((row.shape[1] * 10, row.shape[0] * 10), Image.NEAREST)
        im.save(sheets / f'{tag}_exact.png')
    return res


# navpane 16 px tree icons already drawn by d1/d3 (NOT redrawn here): checked against the pass-2 crops (ink boxes aligned).
NAV16 = {
    'navpane/area-de-trabalho/icone': 'desktop@16', 'navpane/documentos/icone': 'documents@16',
    'navpane/downloads/icone': 'downloads@16', 'navpane/imagens/icone': 'pictures@16',
    'navpane/musicas/icone': 'music@16', 'navpane/videos/icone': 'videos@16', 'navpane/inicio/icone': 'home@16',
    'navpane/rede/icone': 'network@16', 'navpane/unidade-cd-d/icone': 'optical-drive@16',
    'navpane/este-computador-expandido/icone': 'computer@16', 'navpane/windows-c-expandido/icone': 'drive-system@16',
    'navpane/capturas-de-tela/icone': 'folder@16',
    'navpane/source/icone': 'folder@16', 'navpane/publico/icone': 'folder@16', 'navpane/perflogs/icone': 'folder@16',
}


# Known gaps in pass 2, not silently inferred from an incomplete inventory.
NAV16_UNMEASURED = {
    ('navpane/este-computador-expandido/icone', 'light'): 'crop shows the C: drive row (Windows logo), not This PC',
    ('navpane/windows-c-expandido/icone', 'light'): 'no 100% light crop of the expanded C: drive',
    ('navpane/perflogs/icone', 'light'): 'no 100% light crop of Perflogs',
}
NAV16_NOTE = {('navpane/rede/icone', 'light'): 'light crop shows the offline network (red cross), ours is the connected one',
              ('navpane/windows-c-expandido/icone', 'dark'): 'reference carries the 4-pane OS logo on the drive (trademark_omitted in d3)'}


def border_bg(im):
    import collections
    px = im.load()
    w, h = im.size
    cnt = collections.Counter([px[x, 0] for x in range(w)] + [px[x, h - 1] for x in range(w)]
                              + [px[0, y] for y in range(h)] + [px[w - 1, y] for y in range(h)])
    return '#%02X%02X%02X' % cnt.most_common(1)[0][0][:3]


def nav_specs() -> list[dict]:
    return [dict(icon=name, svg=name, theme=th, ref=(iid, None, None, None), note=NAV16_NOTE.get((iid, th), ''),
                 unmeasured=NAV16_UNMEASURED.get((iid, th)))
            for iid, name in NAV16.items() for th in ('light', 'dark')]


def nav_one(spec, inv, src, text, tmp, sheets):
    bg = border_bg(src)
    side = max(src.size)
    lo = 8 - side / 2
    sp, rp = tmp / 'n.svg', tmp / 'n.png'
    sp.write_text(re.sub(r'viewBox="[^"]*"', 'viewBox="%.3f %.3f %d %d"' % (lo, lo, side, side), text, 1),
                  encoding='ascii')
    src.save(rp)
    tag = sheet_tag(spec['icon'], inv)
    r = compare.compare(sp, rp, bg=bg, ref_scale=1.0, align=True, ink='#202020',
                        sheet=(sheets / f'nav16__{tag}_aligned.png') if sheets else None)
    m = r['metrics']
    return dict(**reference_record(inv), theme=spec['theme'], note=spec['note'], svg=spec['svg'] + '.svg',
                ssim=m['ssim'], iou=m['iou'], mae=m['mae_mean'], delta_e_ink=m['delta_e_ink'],
                ink_size_ratio=r['ink_size_ratio'], ref_ink_size=r['ref_ink_size_logical'],
                svg_ink_size=r['svg_ink_size_logical'])


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', help='comma-separated icon names (including @16 for --navpane)')
    ap.add_argument('--out', default=str(OUT))
    ap.add_argument('--no-sheets', action='store_true')
    ap.add_argument('--navpane', action='store_true', help='only check the d1/d3 16 px icons against the navpane crops')
    a = ap.parse_args(argv)
    outdir = Path(a.out)
    specs = nav_specs() if a.navpane else SPECS
    if a.only is not None:
        only = {name.strip() for name in a.only.split(',')}
        unknown = only - {spec['icon'] for spec in specs}
        if unknown:
            ap.error('unknown --only target(s): ' + ', '.join(map(repr, sorted(unknown))))
        specs = [spec for spec in specs if spec['icon'] in only]
    try:
        entries = inventory()
        if not isinstance(entries, list) or not entries:
            raise ValueError('empty inventory or inventory is not a list')
    except (OSError, ValueError) as exc:
        ap.error(str(exc))

    results, errors = [], []
    filename = 'd5_navpane16.json' if a.navpane else 'd5_results.json'
    run = nav_one if a.navpane else run_one
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        sheets = None if a.no_sheets else tmp / 'sheets'
        for spec in specs:
            case = f"{spec['icon']} {spec['theme']} ({spec['ref'][0]})"
            if spec.get('unmeasured'):
                print(f"{case}: UNMEASURED: {spec['unmeasured']}")
                continue
            try:
                text = (SVG_DIR / (spec['svg'] + '.svg')).read_text(encoding='ascii')
                inv = find(spec['theme'], spec['ref'], entries)
                with Image.open(REF / inv['file']) as image:
                    src = image.convert('RGB')
                results.append(run(spec, inv, src, text, tmp, sheets))
            except (OSError, ValueError, LookupError, render.RenderError) as exc:
                errors.append(f'{case}: {exc}')
        if errors or not results:
            for error in errors or ['no comparable cases selected']:
                print(f'd5_compare: {error}', file=sys.stderr)
            return 1
        # Publish only once every expected case has a valid measurement.
        outdir.mkdir(parents=True, exist_ok=True)
        if sheets is not None:
            shutil.copytree(sheets, outdir / 'sheets', dirs_exist_ok=True)
        (outdir / filename).write_text(json.dumps(results, indent=1) + '\n', encoding='utf-8')

    if a.navpane:
        for r in results:
            print(r)
        return 0
    print(f"{'icon':20s} th  | exact mae ssim iou | best mae ssim shift | aligned ssim iou dE ratio")
    for r in results:
        e, b, al = r['exact'], r['best'], r['aligned']
        print(f"{r['icon']:20s} {r['theme'][0]}   | {e['mae']:6.2f} {e['ssim']:.3f} {e['iou']} | {b['mae']:6.2f} {b['ssim']:.3f} {b['shift_px']} |"
              f" {al['ssim']:.3f} {al['iou']:.3f} {al['delta_e_ink']} {al['ink_size_ratio']}")
    return 0


if __name__ == '__main__':
    sys.exit(main())
