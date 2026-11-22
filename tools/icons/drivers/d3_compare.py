#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measured comparison driver for family F3 (drives, This PC, Network, Recycle Bin) -- agent d3, phase 7.

For every (icon x size x theme) it renders the hand-drawn SVG, compares it with the best matching reference crop
(.state/p7/ref, NOT in the repository) using tools/icons/compare.py's primitives and writes JSON + side-by-side
sheets to .state/p7/out/d3/.  Differences from compare.py:
  * reference regions that carry a trademark we deliberately omit (Windows logo on C:) are excluded from BOTH images
    before the metrics (`exclude: logo`), so the omission is not counted as an error (it is reported separately);
  * references may be a box cut out of a larger capture (`box`), with the background sampled from the crop corner.
Nothing here converts pixels into paths: it only renders our SVG and measures.
"""
import argparse
import json
import sys
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import compare as C   # noqa: E402
import render         # noqa: E402

ROOT = Path(__file__).resolve().parents[3]
REF = Path('/home/pedro/win11-explorer-qt/.state/p7/ref')
OUT = Path('/home/pedro/win11-explorer-qt/.state/p7/out/d3')
SVG = ROOT / 'icons/clean/svg'
INV = json.load(open(REF / 'inventory.json'))
BYID = {}
for it in INV:
    BYID.setdefault((it['id'], it['theme'], it['scale'], it['view']), it)


def inv(i, theme, scale, view):
    return REF / BYID[(i, theme, scale, view)]['file']


ID_C = 'shell/thispc/windows-(c-)@%d'
ID_D = 'shell/thispc/unidade-de-cd-(d-)-virtio-win-0.1.302@%d'
ID_Z = 'shell/thispc/data-(-host.lan)-(z-)@%d'
VIEWSZ = {'xl': 256, 'large': 96, 'medium': 48, 'small': 16, 'details': 16, 'tiles': 48}


def entries():
    out = []
    for name, idt, logo in (('drive-system', ID_C, True), ('optical-drive', ID_D, False),
                            ('drive-network-disconnected', ID_Z, False)):
        for theme, scale, views in (('dark', 100, ('xl', 'large', 'medium', 'small', 'details')),
                                    ('light', 100, ('xl', 'medium', 'small')), ('dark', 300, ('xl',))):
            for v in views:
                sz = VIEWSZ[v]
                try:
                    f = inv(idt % sz, theme, scale, v)
                except KeyError:
                    continue
                svg = f'{name}@16' if sz == 16 and (SVG / f'{name}@16.svg').exists() else name
                out.append(dict(name=name, svg=svg, file=str(f), theme=theme, scale=scale, view=v, size=sz,
                                exclude='logo' if logo else None))
    return out


# extra references cut from larger captures (box = left, top, right, bottom in the capture, inclusive of margin)
def extra_entries(path=Path(__file__).with_name('d3_refs.json')):
    if not path.exists():
        return []
    return json.load(open(path))


def sample_bg(img):
    from collections import Counter
    px = [img.getpixel((0, 0)), img.getpixel((img.width - 1, 0)), img.getpixel((0, img.height - 1)),
          img.getpixel((img.width - 1, img.height - 1))]
    return Counter(px).most_common(1)[0][0]


def logo_box(rgb):
    """Bounding box (px) of the blue Windows-logo tiles (b - r > 50), padded 2 px; None if absent."""
    w, h = rgb.size
    px = rgb.load()
    xs, ys = [], []
    for y in range(h):
        for x in range(w):
            r, g, b = px[x, y]
            if b - r > 50 and b > 120:
                xs.append(x)
                ys.append(y)
    if not xs:
        return None
    return (max(0, min(xs) - 2), max(0, min(ys) - 2), max(xs) + 3, max(ys) + 3)


def masked_compare(svg, ref_img, bgc, ref_scale, exclude, ink='#202020', threshold=32, pad=2, supersample=4,
                   sheet=None, zoom=None, extra_excl=None, cell=None):
    cell = cell or max(ref_img.size)
    ref_rgb = ref_img.convert('RGB')
    rw, rh = ref_rgb.size
    boxes = []
    if exclude == 'logo':
        lb = logo_box(ref_rgb)
        if lb:
            boxes.append(lb)
    for b in extra_excl or []:
        boxes.append(tuple(b))
    for b in boxes:
        ref_rgb.paste(bgc, b)
    side = max(rw, rh)
    hi = render.render_svg(svg, side * supersample, ink=ink)
    hi_comp = C.composite(hi, bgc)
    smask = C.ink_mask(hi_comp, bgc, None, threshold)
    rmask = C.ink_mask(ref_rgb, bgc, None, threshold)
    rbox, sbox = rmask.getbbox(), smask.getbbox()
    if rbox is None or sbox is None:
        raise ValueError('no ink')
    ox, oy = (rw - side) / 2, (rh - side) / 2
    sb = [ox + sbox[0] / supersample, oy + sbox[1] / supersample, ox + sbox[2] / supersample,
          oy + sbox[3] / supersample]
    bw, bh = rbox[2] - rbox[0], rbox[3] - rbox[1]
    sw, sh = sb[2] - sb[0], sb[3] - sb[1]
    pr = Image.new('RGB', (rw + 2 * pad, rh + 2 * pad), bgc)
    pr.paste(ref_rgb, (pad, pad))
    layer = Image.new('RGBA', pr.size, (0, 0, 0, 0))
    region = (rbox[0], rbox[1], rbox[2] + 2 * pad, rbox[3] + 2 * pad)
    layer.paste(hi.crop(sbox).resize((bw, bh), Image.Resampling.LANCZOS), (rbox[0] + pad, rbox[1] + pad))
    ref_c, layer_c = pr.crop(region), layer.crop(region)
    svg_c = C.composite(layer_c, bgc)
    # exclusion zones (in region coordinates) are erased from the svg render as well
    for b in boxes:
        rb = (b[0] + pad - region[0], b[1] + pad - region[1], b[2] + pad - region[0], b[3] + pad - region[1])
        svg_c.paste(bgc, rb)
    m_ref, m_svg = C.ink_mask(ref_c, bgc, None, threshold), C.ink_mask(svg_c, bgc, None, threshold)
    ssim_v, used = C.ssim(ref_c, svg_c, 'auto')
    mae = C.mae_per_channel(ref_c, svg_c)
    mr = C.mean_rgb(C.core_pixels(ref_c, m_ref, bgc))
    ms = C.mean_rgb(C.core_pixels(svg_c, m_svg, bgc))
    de_ink = C.delta_e76(mr, ms) if mr and ms else None
    de_px = C.pixel_delta_e(ref_c, svg_c, m_ref, m_svg)
    res = dict(
        ref_size_px=[rw, rh], excluded_boxes_px=[list(b) for b in boxes],
        ink_size_ratio=[round(sw / bw * cell / side, 4), round(sh / bh * cell / side, 4)],
        ink_offset_px=[0, 0],
        metrics=dict(ssim=round(ssim_v, 4), iou=round(C.iou(m_ref, m_svg), 4), mae_mean=round(sum(mae) / 3, 3),
                     delta_e_ink=None if de_ink is None else round(de_ink, 2),
                     delta_e_pixel_mean=None if de_px is None else round(de_px, 2),
                     ref_ink_rgb=None if mr is None else [round(v) for v in mr],
                     svg_ink_rgb=None if ms is None else [round(v) for v in ms]))
    if sheet:
        m = res['metrics']
        cap = f"ssim {m['ssim']:.3f} iou {m['iou']:.3f} mae {m['mae_mean']:.1f} dE {m['delta_e_ink']}"
        Path(sheet).parent.mkdir(parents=True, exist_ok=True)
        C.make_sheet(ref_c, svg_c, cap, zoom).save(sheet)
        res['sheet'] = str(sheet)
    return res


def run_entry(e):
    if 'box' in e:
        full = Image.open(e['file']).convert('RGB')
        ref = full.crop(tuple(e['box']))
    else:
        ref = Image.open(e['file']).convert('RGB')
    bg = tuple(e['bg']) if e.get('bg') else sample_bg(ref)
    sv = SVG / (e['svg'] + '.svg')
    ink = e.get('ink', '#202020' if e['theme'] == 'light' else '#EBEBEB')
    tag = f"{e['svg']}_{e['theme']}_{e['scale']}_{e['view']}"
    r = masked_compare(sv, ref, bg, e['scale'], e.get('exclude'), ink=ink, sheet=OUT / 'sheets' / (tag + '.png'),
                       zoom=e.get('zoom'), extra_excl=e.get('extra_excl'),
                       cell=48 if (e.get('view') == 'xl' and max(ref.size) < 100) else e.get('size'))
    r.update(name=e['name'], svg=e['svg'], theme=e['theme'], scale=e['scale'], view=e['view'], bg=list(bg),
             ref=str(Path(e['file']).relative_to(REF)), **({'box': e['box']} if 'box' in e else {}))
    return r


def main(argv=None):
    global OUT
    ap = argparse.ArgumentParser()
    ap.add_argument('--only', default=None, help='substring filter on svg name')
    ap.add_argument('--out', default=str(OUT))
    a = ap.parse_args(argv)
    OUT = Path(a.out)
    results, errors = [], []
    for e in entries() + extra_entries():
        if a.only and a.only not in e['svg']:
            continue
        if not (SVG / (e['svg'] + '.svg')).exists():
            errors.append(dict(svg=e['svg'], error='svg missing'))
            continue
        try:
            results.append(run_entry(e))
        except Exception as ex:   # keep going; report
            errors.append(dict(svg=e['svg'], view=e.get('view'), theme=e.get('theme'), error=str(ex)))
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / 'results.json').write_text(json.dumps(dict(results=results, errors=errors), indent=1))
    print(f"{'svg':34}{'theme':6}{'sc':>4} {'view':8}{'ssim':>7}{'iou':>7}{'mae':>7}{'dE':>7}{'ratio':>14}")
    for r in results:
        m = r['metrics']
        print(f"{r['svg']:34}{r['theme']:6}{r['scale']:>4} {r['view']:8}{m['ssim']:7.3f}{m['iou']:7.3f}"
              f"{m['mae_mean']:7.1f}{(m['delta_e_ink'] or 0):7.1f}  {r['ink_size_ratio']}")
    for e in errors:
        print('ERR', e)
    return 0


if __name__ == '__main__':
    sys.exit(main())
