#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare a drawn SVG with a reference crop (PNG, RGB or RGBA) and measure how close they are.

  compare.py icon.svg ref.png --bg '#FFFFFF' [--ref-scale 1] [--ink '#202020'] [--sheet out.png] [--json out.json]

Method
  1. The reference is composited on --bg (the known theme background); the ink mask is the alpha channel when the
     reference has transparency, otherwise "max channel difference to --bg" > --ink-threshold (0..255).
  2. The SVG is rendered square (side = longest side of the reference crop, supersampled x4) on transparent, composited
     on the same background and masked the same way.
  3. Alignment (default): both ink bounding boxes are cut out (plus --pad px), and the SVG ink box is resampled with
     Lanczos to the reference ink box.  The position/size mismatch that this hides is reported separately
     (`ink_offset_px`, `ink_size_ratio`).  `--no-align` compares the canvases as they are (SVG viewBox centred).
  4. Metrics: MAE per channel (0..255), SSIM (7x7 uniform window on luma, own implementation; numpy when available,
     otherwise pure Python + PIL), IoU of the ink masks, colour difference of the ink (CIE76 dE of the mean "core" ink
     colour, and mean per-pixel dE over the pixels inked in both).
  5. A side-by-side sheet  reference | svg | diff  (nearest-neighbour zoom) can be written as PNG.
Reference crops are never copied anywhere by this tool; only the sheet you ask for is written.
"""
import argparse
import json
import math
import sys
from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageStat

sys.path.insert(0, str(Path(__file__).resolve().parent))
import render  # noqa: E402

try:
    import numpy as np
except ImportError:   # pure PIL/Python fallback
    np = None

SSIM_WIN = 7


def hex_rgb(value):
    return render.parse_color(value)[:3]


# ---------------------------------------------------------------------------------------------------- image helpers
def load_reference(path, bg):
    """-> (rgb composited on bg, alpha 'L' image or None when the PNG is opaque)"""
    im = Image.open(path)
    im.load()
    has_alpha = im.mode in ('RGBA', 'LA', 'PA') or (im.mode == 'P' and 'transparency' in im.info)
    if has_alpha:
        rgba = im.convert('RGBA')
        alpha = rgba.getchannel('A')
        if alpha.getextrema()[0] >= 255:
            alpha = None
        base = Image.new('RGBA', rgba.size, bg + (255,))
        return Image.alpha_composite(base, rgba).convert('RGB'), alpha
    return im.convert('RGB'), None


def contrast_map(rgb, bg):
    """'L' image: max over channels of |pixel - bg|."""
    diff = ImageChops.difference(rgb, Image.new('RGB', rgb.size, bg))
    r, g, b = diff.split()
    return ImageChops.lighter(ImageChops.lighter(r, g), b)


def ink_mask(rgb, bg, alpha, threshold):
    src = alpha if alpha is not None else contrast_map(rgb, bg)
    return src.point(lambda v: 255 if v > threshold else 0)


def composite(rgba, bg):
    return Image.alpha_composite(Image.new('RGBA', rgba.size, bg + (255,)), rgba).convert('RGB')


def count_on(mask):
    return mask.histogram()[255]


# ---------------------------------------------------------------------------------------------------------- metrics
def srgb_to_lab(rgb):
    def lin(c):
        c /= 255.0
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4
    r, g, b = (lin(c) for c in rgb)
    x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047
    y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b
    z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883

    def f(t):
        return t ** (1 / 3) if t > 216 / 24389 else (24389 / 27 * t + 16) / 116
    fx, fy, fz = f(x), f(y), f(z)
    return 116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)


def delta_e76(a, b):
    la, lb = srgb_to_lab(a), srgb_to_lab(b)
    return math.sqrt(sum((p - q) ** 2 for p, q in zip(la, lb)))


def core_pixels(rgb, mask, bg):
    """Pixels of the ink mask whose contrast is >= 75% of the mask's 90th percentile (anti-aliased edges excluded)."""
    cmap = contrast_map(rgb, bg)
    vals = sorted(v for v, m in zip(cmap.getdata(), mask.getdata()) if m)
    if not vals:
        return []
    p90 = vals[min(len(vals) - 1, int(0.9 * len(vals)))]
    cut = 0.75 * p90
    return [(i, px) for i, (px, m, v) in enumerate(zip(rgb.getdata(), mask.getdata(), cmap.getdata())) if m and v >= cut]


def mean_rgb(pixels):
    n = len(pixels)
    return tuple(sum(p[1][c] for p in pixels) / n for c in range(3)) if n else None


def _window_sums_np(a, win):
    c = np.cumsum(np.cumsum(np.pad(a, ((1, 0), (1, 0))), axis=0), axis=1)
    return c[win:, win:] - c[:-win, win:] - c[win:, :-win] + c[:-win, :-win]


def _window_sums_py(a, win):
    h, w = len(a), len(a[0])
    ii = [[0.0] * (w + 1) for _ in range(h + 1)]
    for y in range(h):
        run, row, prev = 0.0, a[y], ii[y]
        cur = ii[y + 1]
        for x in range(w):
            run += row[x]
            cur[x + 1] = prev[x + 1] + run
    return [[ii[y + win][x + win] - ii[y][x + win] - ii[y + win][x] + ii[y][x] for x in range(w - win + 1)]
            for y in range(h - win + 1)]


def ssim(img_a, img_b, backend='auto'):
    """Mean SSIM of the luma channels (uniform window, L=255, K1=0.01, K2=0.03); returns (value, backend)."""
    use_np = np is not None and backend in ('auto', 'numpy')
    a, b = img_a.convert('L'), img_b.convert('L')
    w, h = a.size
    win = min(SSIM_WIN, w, h)
    if win % 2 == 0:
        win -= 1
    win = max(win, 1)
    c1, c2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    n = float(win * win)
    if use_np:
        x = np.asarray(a, dtype=np.float64)
        y = np.asarray(b, dtype=np.float64)
        s = _window_sums_np
        mx, my = s(x, win) / n, s(y, win) / n
        vx, vy = s(x * x, win) / n - mx * mx, s(y * y, win) / n - my * my
        cxy = s(x * y, win) / n - mx * my
        m = ((2 * mx * my + c1) * (2 * cxy + c2)) / ((mx * mx + my * my + c1) * (vx + vy + c2))
        return float(m.mean()), 'numpy'
    x = [[float(v) for v in row] for row in zip(*[iter(a.getdata())] * w)]
    y = [[float(v) for v in row] for row in zip(*[iter(b.getdata())] * w)]
    s = _window_sums_py
    sx, sy = s(x, win), s(y, win)
    sxx = s([[v * v for v in r] for r in x], win)
    syy = s([[v * v for v in r] for r in y], win)
    sxy = s([[p * q for p, q in zip(r1, r2)] for r1, r2 in zip(x, y)], win)
    total, count = 0.0, 0
    for yy in range(len(sx)):
        for xx in range(len(sx[0])):
            mx, my = sx[yy][xx] / n, sy[yy][xx] / n
            vx, vy = sxx[yy][xx] / n - mx * mx, syy[yy][xx] / n - my * my
            cxy = sxy[yy][xx] / n - mx * my
            total += ((2 * mx * my + c1) * (2 * cxy + c2)) / ((mx * mx + my * my + c1) * (vx + vy + c2))
            count += 1
    return total / count, 'pil'


def mae_per_channel(a, b):
    return [round(v, 4) for v in ImageStat.Stat(ImageChops.difference(a, b)).mean]


def iou(mask_a, mask_b):
    inter = count_on(ImageChops.multiply(mask_a, mask_b))
    union = count_on(ImageChops.lighter(mask_a, mask_b))
    return (inter / union) if union else 1.0


def pixel_delta_e(a, b, ma, mb):
    both = ImageChops.multiply(ma, mb)
    cache, total, n = {}, 0.0, 0
    for pa, pb, m in zip(a.getdata(), b.getdata(), both.getdata()):
        if not m:
            continue
        key = (pa, pb)
        if key not in cache:
            cache[key] = delta_e76(pa, pb)
        total += cache[key]
        n += 1
    return (total / n) if n else None


# ----------------------------------------------------------------------------------------------------------- sheet
def diff_panel(a, b):
    return ImageChops.difference(a, b).point(lambda v: 255 - min(255, 3 * v))


def make_sheet(ref, svg, caption, zoom=None, labels=('reference', 'svg', 'diff (x3)')):
    w, h = ref.size
    zoom = zoom or max(1, min(16, 256 // max(w, h)))
    panels = [ref, svg, diff_panel(ref, svg)]
    gap, top, bottom = 8, 14, 16
    pw, ph = w * zoom, h * zoom
    sheet = Image.new('RGB', (3 * pw + 4 * gap, ph + top + bottom + 2 * gap), (200, 200, 200))
    draw = ImageDraw.Draw(sheet)
    for i, (p, label) in enumerate(zip(panels, labels)):
        x = gap + i * (pw + gap)
        sheet.paste(p.resize((pw, ph), Image.Resampling.NEAREST), (x, top + gap))
        draw.text((x, gap // 2), label, fill=(0, 0, 0))
    draw.text((gap, top + gap + ph + 3), caption, fill=(0, 0, 0))
    return sheet


# ---------------------------------------------------------------------------------------------------------- driver
def compare(svg, ref_path, bg='#FFFFFF', ref_scale=1.0, align=True, ink='#202020', threshold=32, pad=2,
            supersample=4, backend='auto', sheet=None, zoom=None):
    bgc = hex_rgb(bg)
    ref_rgb, ref_alpha = load_reference(ref_path, bgc)
    rw, rh = ref_rgb.size
    side = max(rw, rh)
    hi = render.render_svg(svg, side * supersample, ink=ink)
    hi_comp = composite(hi, bgc)
    hi_alpha = hi.getchannel('A') if ref_alpha is not None else None
    svg_mask_hi = ink_mask(hi_comp, bgc, hi_alpha, threshold)
    ref_mask = ink_mask(ref_rgb, bgc, ref_alpha, threshold)
    rbox, sbox = ref_mask.getbbox(), svg_mask_hi.getbbox()
    if rbox is None:
        raise ValueError('reference crop has no ink (check --bg / --ink-threshold)')
    if sbox is None:
        raise ValueError('SVG renders no ink (check --ink-threshold)')
    ox, oy = (rw - side) / 2, (rh - side) / 2   # SVG square canvas inside the reference crop
    svg_box_ref = [ox + sbox[0] / supersample, oy + sbox[1] / supersample,
                   ox + sbox[2] / supersample, oy + sbox[3] / supersample]
    ref_center = ((rbox[0] + rbox[2]) / 2, (rbox[1] + rbox[3]) / 2)
    svg_center = ((svg_box_ref[0] + svg_box_ref[2]) / 2, (svg_box_ref[1] + svg_box_ref[3]) / 2)
    bw, bh = rbox[2] - rbox[0], rbox[3] - rbox[1]
    sw, sh = svg_box_ref[2] - svg_box_ref[0], svg_box_ref[3] - svg_box_ref[1]
    # pad the canvases so edges against the background count
    pr = Image.new('RGB', (rw + 2 * pad, rh + 2 * pad), bgc)
    pr.paste(ref_rgb, (pad, pad))
    pa = None
    if ref_alpha is not None:
        pa = Image.new('L', pr.size, 0)
        pa.paste(ref_alpha, (pad, pad))
    layer = Image.new('RGBA', pr.size, (0, 0, 0, 0))
    if align:
        region = (rbox[0], rbox[1], rbox[2] + 2 * pad, rbox[3] + 2 * pad)
        layer.paste(hi.crop(sbox).resize((bw, bh), Image.Resampling.LANCZOS), (rbox[0] + pad, rbox[1] + pad))
    else:
        region = (0, 0, pr.width, pr.height)
        layer.paste(hi.resize((side, side), Image.Resampling.LANCZOS), (pad + round(ox), pad + round(oy)))
    ref_c = pr.crop(region)
    layer_c = layer.crop(region)
    svg_c = composite(layer_c, bgc)
    ref_a = pa.crop(region) if pa is not None else None
    svg_a = layer_c.getchannel('A') if pa is not None else None
    m_ref, m_svg = ink_mask(ref_c, bgc, ref_a, threshold), ink_mask(svg_c, bgc, svg_a, threshold)
    ssim_v, used = ssim(ref_c, svg_c, backend)
    mae = mae_per_channel(ref_c, svg_c)
    mr = mean_rgb(core_pixels(ref_c, m_ref, bgc))
    ms = mean_rgb(core_pixels(svg_c, m_svg, bgc))
    de_ink = delta_e76(mr, ms) if mr and ms else None
    de_px = pixel_delta_e(ref_c, svg_c, m_ref, m_svg)
    result = {
        'ref': str(ref_path), 'svg': str(svg), 'align': align, 'bg': bg, 'ref_scale': ref_scale,
        'ref_size_px': [rw, rh], 'compared_size_px': list(ref_c.size), 'backend': used,
        'ref_ink_bbox_px': list(rbox), 'svg_ink_bbox_px': [round(v, 3) for v in svg_box_ref],
        'ref_ink_size_logical': [round(bw / ref_scale, 3), round(bh / ref_scale, 3)],
        'svg_ink_size_logical': [round(sw / ref_scale, 3), round(sh / ref_scale, 3)],
        'ink_size_ratio': [round(sw / bw, 4), round(sh / bh, 4)],
        'ink_offset_px': [round(svg_center[0] - ref_center[0], 3), round(svg_center[1] - ref_center[1], 3)],
        'metrics': {
            'mae_rgb': mae, 'mae_mean': round(sum(mae) / 3, 4), 'mae_mean_norm': round(sum(mae) / 3 / 255, 5),
            'ssim': round(ssim_v, 5), 'iou': round(iou(m_ref, m_svg), 5),
            'delta_e_ink': None if de_ink is None else round(de_ink, 3),
            'delta_e_pixel_mean': None if de_px is None else round(de_px, 3),
            'ref_ink_rgb': None if mr is None else [round(v, 1) for v in mr],
            'svg_ink_rgb': None if ms is None else [round(v, 1) for v in ms],
            'ref_ink_pixels': count_on(m_ref), 'svg_ink_pixels': count_on(m_svg),
        },
    }
    if sheet:
        m = result['metrics']
        caption = f"ssim {m['ssim']:.3f}  iou {m['iou']:.3f}  mae {m['mae_mean']:.1f}  dE {m['delta_e_ink']}"
        Path(sheet).parent.mkdir(parents=True, exist_ok=True)
        make_sheet(ref_c, svg_c, caption, zoom).save(sheet)
        result['sheet'] = str(sheet)
    return result


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('svg')
    ap.add_argument('ref', help='reference crop PNG (RGB or RGBA)')
    ap.add_argument('--bg', default='#FFFFFF', help='known theme background of the crop')
    ap.add_argument('--ref-scale', type=float, default=1.0, help='reference pixels per logical pixel (1 = 100%%)')
    ap.add_argument('--ink', default='#202020', help='colour for currentColor / {{ink}} in the SVG')
    ap.add_argument('--ink-threshold', type=int, default=32)
    ap.add_argument('--pad', type=int, default=2)
    ap.add_argument('--no-align', action='store_true', help='do not align by ink bounding box')
    ap.add_argument('--backend', choices=('auto', 'numpy', 'pil'), default='auto')
    ap.add_argument('--sheet', default=None, help='write reference | svg | diff to this PNG')
    ap.add_argument('--zoom', type=int, default=None)
    ap.add_argument('--json', default=None, help='also write the result here')
    args = ap.parse_args(argv)
    try:
        res = compare(args.svg, args.ref, args.bg, args.ref_scale, not args.no_align, args.ink, args.ink_threshold,
                      args.pad, backend=args.backend, sheet=args.sheet, zoom=args.zoom)
    except (ValueError, render.RenderError, OSError) as exc:
        print(json.dumps({'error': str(exc)}))
        return 2
    text = json.dumps(res, indent=1, sort_keys=True)
    if args.json:
        Path(args.json).write_text(text + '\n', encoding='utf-8')
    print(text)
    return 0


if __name__ == '__main__':
    sys.exit(main())
