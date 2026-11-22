#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d5 measurement (read-only): contrast and stroke thickness of the details-header sort arrows.

Measures, in the pass-2 reference crops (`header/sort-up`, `header/sort-down`, 100 %, light + dark; outside Git,
.state/p7/ref) and in OUR header-sort-asc/desc rasterised at 1x, the same things:

  contrast   WCAG contrast of every pixel against the header background, peak, pixels >= 1.3 / >= 3, the largest
             8-connected group >= 3:1 (count, width) and the legibility gate of the app test (group >= 3 px and
             spanning at least half of the arrow's ink width);
  thickness  per-arm perpendicular profile (peak coverage, effective width = ink mass / arm length, FWHM of the
             pixel-integrated profile). Coverage needs an ink hypothesis for the REFERENCE (the Windows glyph colour is
             not observable), so two are reported: the fitted greys of d5 (#303030 / #D0D0D0) and black / white;
  size       ink bounding box at several |delta| thresholds (reference, Qt raster, rsvg raster, documented 7x4);
  variants   stroke 0.58 (shipped) / 0.65 / 0.75 / 0.9 / 1.0 on a scratch copy of the SVG: native MAE / SSIM / IoU by
             the d5_compare.py machinery (rsvg, 8x supersampling; fixed ink and a closed-form fitted ink) and the app
             contrast / gate through the Qt rasteriser (QIcon -> pixmap, same path as the app) at several placements.

It never edits an SVG, fragment, palette or mapping.  Qt build helper: d5_qt_raster.cpp (compiled on demand with the
repo's Qt 6.8.3 under .deps; if that fails, rsvg-convert is used and the report says so).

  /usr/bin/python3 tools/icons/drivers/d5_sort_contrast.py [--out DIR] [--json]
"""
import argparse
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE))
import d5_compare as d5  # noqa: E402

REF = d5.REF
OUT = Path('/home/pedro/win11-explorer-qt/.state/p7/out/d5')
QT = Path('/home/pedro/win11-explorer-qt/.deps/Qt/6.8.3/gcc_64')
SVG_DIR = d5.SVG_DIR
BGS = {'light': 255.0, 'dark': 25.0}
# colours the app really paints (palette.json overrides / mapping fill_*), and the d5 fitted greys
APP_INK = {('desc', 'light'): '#000000', ('desc', 'dark'): '#FFFFFF', ('asc', 'light'): '#303030', ('asc', 'dark'): '#D0D0D0'}
FIT_INK = {'light': '#303030', 'dark': '#D0D0D0'}
BW_INK = {'light': '#000000', 'dark': '#FFFFFF'}
ASSUMED_ORIGIN = {'asc': (-.5, -5.5), 'desc': (-.5, -5.0)}   # as in d5_compare.SPECS
ARROW_ROWS = 6   # arrow rows of the 9-row crops (rows >= 6 only hold stray pixels of the column text)
WIDTHS = (0.50, 0.58, 0.65, 0.70, 0.75, 0.90, 1.00)
OUTLINES = (0.58, 0.75)   # same centre line as a FILLED outline (scratch only), see outline_svg()


# ------------------------------------------------------------------ colour / contrast
def lin(v):
    v = np.asarray(v, float) / 255
    return np.where(v <= 0.04045, v / 12.92, ((v + 0.055) / 1.055) ** 2.4)


def lum(rgb):
    c = lin(rgb)
    return 0.2126 * c[..., 0] + 0.7152 * c[..., 1] + 0.0722 * c[..., 2]


def contrast(rgb, bg):
    a, b = lum(rgb), lum(np.array(bg, float))
    return (np.maximum(a, b) + .05) / (np.minimum(a, b) + .05)


def components(mask):
    """8-connected components of a boolean array -> list of lists of (y, x)."""
    todo = {(int(y), int(x)) for y, x in zip(*np.nonzero(mask))}
    out = []
    while todo:
        stack = [todo.pop()]
        comp = []
        while stack:
            y, x = stack.pop()
            comp.append((y, x))
            for dy in (-1, 0, 1):
                for dx in (-1, 0, 1):
                    n = (y + dy, x + dx)
                    if n in todo:
                        todo.discard(n)
                        stack.append(n)
        out.append(comp)
    return out


def contrast_report(rgb, bg):
    """rgb: HxWx3 float composite; bg: RGB of the header. Mirrors the legibility gate of the app test."""
    c = contrast(rgb, bg)
    ink = c >= 1.3
    strong = c >= 3.0
    best_n, best_span = 0, 0
    for comp in components(strong):
        xs = [x for _, x in comp]
        if len(comp) > best_n:
            best_n, best_span = len(comp), max(xs) - min(xs) + 1
    ix = np.nonzero(ink.any(axis=0))[0]
    ink_w = int(ix.max() - ix.min() + 1) if ix.size else 0
    return dict(peak=round(float(c.max()), 3), ink_px=int(ink.sum()), strong_px=int(strong.sum()),
                largest_group_px=best_n, largest_group_width=best_span, ink_width=ink_w,
                gate_pass=bool(best_span * 2 >= ink_w and best_n >= 3))


# ------------------------------------------------------------------ thickness
def coverage(rgb, bg, ink):
    """Coverage in [0, 1] assuming composite = bg + a * (ink - bg) in encoded sRGB (one channel: the mean)."""
    g = np.asarray(rgb, float).mean(axis=2)
    return np.clip((g - bg) / (ink - bg), 0, None)


# drawn geometry of the shipped arms (from the SVG path coordinates): |dx/dy| and centre-line length of the whole chevron
GEOM = {'desc': dict(slope=2.58 / 2.64, length=2 * float(np.hypot(2.58, 2.64)), left_sign=+1),
        'asc': dict(slope=3.69 / 3.68, length=2 * float(np.hypot(3.69, 3.68)), left_sign=-1)}


def arm_profile(w, kind):
    """Coverage map w (HxW, 1 = full ink) of a chevron -> total mass, mass per drawn length, per-arm peak and FWHM.

    The arm direction is FIXED to the drawn geometry (a handful of pixels cannot give a reliable fitted slope) and only
    the offset is fitted; s is the signed perpendicular distance of each pixel centre to that line.  The apex pixel(s)
    (within 0.25 px of the mass centre column) are left out of the per-arm profile but not of the mass."""
    g = GEOM[kind]
    ys, xs = np.nonzero(w > 0.03)
    xc, yc, m = xs + .5, ys + .5, w[ys, xs]
    cx = float((m * xc).sum() / m.sum())
    res = dict(mass=round(float(w.sum()), 3), mass_per_length_px=round(float(w.sum() / g['length']), 3), arms={})
    k = np.sqrt(1 + g['slope'] ** 2)
    for name, sel, sign in (('left', xc < cx - .25, g['left_sign']), ('right', xc > cx + .25, -g['left_sign'])):
        if sel.sum() < 3:
            continue
        x, y, mm = xc[sel], yc[sel], m[sel]
        b = sign * g['slope']
        a = float((mm * (x - b * y)).sum() / mm.sum())
        s = (x - a - b * y) / k
        order = np.argsort(s)
        s_o, w_o = s[order], mm[order]
        peak = float(w_o.max())
        ip = int(np.argmax(w_o))
        half = peak / 2

        def cross(rng):
            prev = ip
            for j in rng:
                if w_o[j] < half:
                    f = (w_o[prev] - half) / (w_o[prev] - w_o[j])
                    return s_o[prev] + f * (s_o[j] - s_o[prev])
                prev = j
            return s_o[rng[-1]] if len(rng) else s_o[ip]
        hi = cross(list(range(ip + 1, len(s_o))))
        lo = cross(list(range(ip - 1, -1, -1)))
        res['arms'][name] = dict(mass=round(float(mm.sum()), 3), peak_coverage=round(peak, 3), fwhm_px=round(float(hi - lo), 3),
                                 samples=int(sel.sum()))
    return res


def size_report(rgb, bg):
    g = np.abs(np.asarray(rgb, float) - bg).max(axis=2)
    out = {}
    for thr in (1, 8, 32, 64):
        ys, xs = np.nonzero(g >= thr)
        out[f'>={thr}'] = [int(xs.max() - xs.min() + 1), int(ys.max() - ys.min() + 1)] if xs.size else None
    return out


# ------------------------------------------------------------------ rasterisers
def build_qt(workdir):
    exe = workdir / 'd5_qt_raster'
    if exe.exists():
        return exe
    workdir.mkdir(parents=True, exist_ok=True)
    cmd = ['g++', '-fPIC', '-std=c++17', str(HERE / 'd5_qt_raster.cpp'), '-o', str(exe), f'-I{QT}/include',
           f'-I{QT}/include/QtCore', f'-I{QT}/include/QtGui', f'-L{QT}/lib', '-lQt6Gui', '-lQt6Core', f'-Wl,-rpath,{QT}/lib']
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        raise RuntimeError('cannot build the Qt rasteriser: ' + r.stderr[-400:])
    return exe


def qt_alpha(exe, svgs, tmp):
    """svgs: list of svg texts -> list of 16x16 alpha arrays in [0,1] (QIcon -> pixmap(16x16 @ dpr 1))."""
    args = [str(exe), '1']
    for i, t in enumerate(svgs):
        p = tmp / f'q{i}.svg'
        p.write_text(t.replace('currentColor', '#000000'), encoding='ascii')
        args += [str(p), str(tmp / f'q{i}.png')]
    env = dict(QT_QPA_PLATFORM='offscreen', QT_PLUGIN_PATH=str(QT / 'plugins'), PATH='/usr/bin:/bin')
    r = subprocess.run(args, capture_output=True, text=True, env=env)
    if r.returncode:
        raise RuntimeError('Qt raster failed: ' + r.stderr[-300:])
    return [np.array(Image.open(tmp / f'q{i}.png').convert('RGBA'))[..., 3] / 255 for i in range(len(svgs))]


def rsvg_alpha(text, w=16, h=16):
    im = d5.render.render_svg(text, (w * d5.SS, h * d5.SS), ink='#000000')
    a = np.array(im).astype(float)[..., 3] / 255
    return a.reshape(h, d5.SS, w, d5.SS).mean(axis=(1, 3))


def composite(alpha, bg, ink):
    inkv = np.array([int(ink[i:i + 2], 16) for i in (1, 3, 5)], float)
    return np.round(bg + alpha[..., None] * (inkv - bg))   # 8-bit like the app's compositor


def shifted(text, dx, dy):
    """Content moved by (+dx, +dy) px inside the 16 px cell (viewBox origin = -dx, -dy)."""
    return re.sub(r'viewBox="[^"]*"', f'viewBox="{-dx:g} {-dy:g} 16 16"', text, 1)


def with_width(text, w):
    return re.sub(r'stroke-width="[0-9.]+"', f'stroke-width="{w:g}"', text, 1)


# ------------------------------------------------------------------ variants (rsvg, d5 machinery)
def fit_ink(alpha_ref_aligned, ref, bg):
    """closed-form per-channel least squares of (ref - bg) = A * (ink - bg)."""
    A = alpha_ref_aligned[..., None]
    d = ref - bg
    num = (A * d).sum(axis=(0, 1))
    den = (A * A).sum()
    return bg + num / den


def outline_svg(text, width):
    """Scratch only: the shipped 3-point chevron (M a L b L c, round caps) as a FILLED outline of the same geometry
    (mitre at the apex, round caps), so the Qt rasteriser cannot take its thin-pen path."""
    import math
    nums = [float(v) for v in re.search(r'd="M([-0-9. ]+)L([-0-9. ]+)L([-0-9. ]+)"', text).groups() for v in v.split()]
    (x0, y0, x1, y1, x2, y2), h = nums, width / 2

    def nrm(ax, ay, bx, by):
        dx, dy = bx - ax, by - ay
        n = math.hypot(dx, dy)
        return -dy / n, dx / n
    n1, n2 = nrm(x0, y0, x1, y1), nrm(x1, y1, x2, y2)
    d = 1 + n1[0] * n2[0] + n1[1] * n2[1]
    mx, my = (n1[0] + n2[0]) / d * h, (n1[1] + n2[1]) / d * h
    f = lambda x, y: '%.3f %.3f' % (x, y)  # noqa: E731
    path = ('M%s L%s L%s A%.3f %.3f 0 0 0 %s L%s L%s A%.3f %.3f 0 0 0 %s Z'
            % (f(x0 + h * n1[0], y0 + h * n1[1]), f(x1 + mx, y1 + my), f(x2 + h * n2[0], y2 + h * n2[1]), h, h,
               f(x2 - h * n2[0], y2 - h * n2[1]), f(x1 - mx, y1 - my), f(x0 - h * n1[0], y0 - h * n1[1]), h, h,
               f(x0 + h * n1[0], y0 + h * n1[1])))
    return re.sub(r'<path [^>]*/>', '<path d="%s" fill="currentColor"/>' % path, text, 1)


def variants_of(text):
    out = {f'stroke {w:g}': with_width(text, w) for w in WIDTHS}
    out.update({f'outline {w:g}': outline_svg(text, w) for w in OUTLINES})
    return out


def variant_scan(texts, ref, theme, kind):
    bg = np.full(3, BGS[theme])
    h, w, _ = ref.shape
    ox0, oy0 = ASSUMED_ORIGIN[kind]
    res = {}
    for name, t in texts.items():
        row = {}
        for label, ink in (('fit-d5', FIT_INK[theme]), ('app', APP_INK[(kind, theme)])):
            placed = d5.raster(t, w, h, ox0, oy0, ink, tuple(bg))
            row[f'exact_{label}'] = d5.metrics(ref, placed, tuple(bg))
        # best placement (+-1 px, 0.25 steps) with the fixed d5 ink, and with the closed-form fitted ink
        best_fixed = best_fit = None
        for dx in np.arange(-1, 1.01, .25):
            for dy in np.arange(-1, 1.01, .25):
                a = rsvg_alpha(d5.placed_svg(t, w, h, ox0 + dx, oy0 + dy), w, h)
                m = d5.metrics(ref, composite(a, bg, FIT_INK[theme]), tuple(bg))
                if best_fixed is None or m['mae'] < best_fixed['mae']:
                    best_fixed = dict(m, shift=[float(dx), float(dy)])
                ink = fit_ink(a, ref, bg)
                m2 = d5.metrics(ref, bg + a[..., None] * (ink - bg), tuple(bg))
                if best_fit is None or m2['mae'] < best_fit['mae']:
                    best_fit = dict(m2, shift=[float(dx), float(dy)], ink_gray=round(float(ink.mean()), 1))
        row['best_fixed_ink'] = best_fixed
        row['best_fitted_ink'] = best_fit
        res[name] = row
    return res


def qt_fidelity(alpha, ref, theme, kind):
    """Qt raster at INTEGER placement against the reference crop: the best whole-pixel offset (as the app can only place
    whole pixels) for the shipped ink and for the closed-form fitted ink."""
    h, w, _ = ref.shape
    bg = np.full(3, BGS[theme])
    best = {}
    for oy in range(2, 9):
        for ox in range(-2, 3):
            win = np.zeros((h, w))
            for y in range(h):
                for x in range(w):
                    yy, xx = y + oy, x + ox
                    if 0 <= yy < 16 and 0 <= xx < 16:
                        win[y, x] = alpha[yy, xx]
            for label, img in (('app-ink', composite(win, bg, APP_INK[(kind, theme)])),
                               ('fitted-ink', bg + win[..., None] * (fit_ink(win, ref, bg) - bg))):
                m = d5.metrics(ref, img, tuple(bg))
                if label not in best or m['mae'] < best[label]['mae']:
                    best[label] = dict(m, offset_px=[ox, oy])
    return best


def placed_svg_cell(text, w, h, ox, oy):
    return d5.placed_svg(text, w, h, ox, oy)


# ------------------------------------------------------------------ main
def reference_crops():
    inv = d5.inventory()
    out = {}
    for i in inv:
        if i['id'] in ('header/sort-up', 'header/sort-down') and i['scale'] == 100:
            kind = 'asc' if i['id'].endswith('up') else 'desc'
            arr = np.array(Image.open(REF / i['file']).convert('RGB')).astype(float)[:ARROW_ROWS]
            key = (kind, i['theme'])
            out.setdefault(key, [])
            # the 'Tamanho' crops carry stray pixels of the column text in their last row: only the arrow rows count.
            # Crops of the same arrow (Nome / Tamanho columns, base captures) are reported once.
            if all(arr.shape != o['arr'].shape or not np.array_equal(arr, o['arr']) for o in out[key]):
                out[key].append(dict(uid=i['uid'], sha256=i['sha256'], bg=i['bg'], arr=arr, item=i.get('item')))
    for key in out:
        out[key].sort(key=lambda c: ('hdr-name' not in c['uid'] and '-base' not in c['uid'], c['uid']))
    return out


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', default=str(OUT))
    ap.add_argument('--json', action='store_true', help='print the JSON instead of the summary')
    a = ap.parse_args(argv)
    refs = reference_crops()
    expected = {(k, t) for k in ('asc', 'desc') for t in ('light', 'dark')}
    if set(refs) != expected:
        print('d5_sort_contrast: missing reference crops for ' + str(sorted(expected - set(refs))), file=sys.stderr)
        return 1
    outdir = Path(a.out)
    report = dict(qt='Qt 6.8.3 (QIcon -> pixmap 16x16 dpr 1, offscreen)', reference={}, ours={}, variants={})
    with tempfile.TemporaryDirectory() as t:
        tmp = Path(t)
        try:
            exe = build_qt(outdir / 'bin')
            qt_ok = True
        except (RuntimeError, OSError) as exc:
            print('d5_sort_contrast: ' + str(exc) + ' -> rsvg-convert only', file=sys.stderr)
            qt_ok = False
        report['rasteriser_for_app_numbers'] = 'qt' if qt_ok else 'rsvg-convert (differs from Qt: see report)'
        for (kind, theme), crops in sorted(refs.items()):
            for c in crops:
                bg = c['arr'][0, 0]
                assert tuple(bg) == tuple(c['bg']), (c['uid'], bg, c['bg'])
                rec = dict(uid=c['uid'], sha256=c['sha256'], bg=c['bg'], contrast=contrast_report(c['arr'], bg),
                           size=size_report(c['arr'], bg), arms={})
                for hyp, ink in (('fit-d5', FIT_INK[theme]), ('black-white', BW_INK[theme])):
                    inkv = int(ink[1:3], 16)
                    rec['arms'][hyp] = arm_profile(coverage(c['arr'], BGS[theme], inkv), kind)
                report['reference'].setdefault(f'{kind}/{theme}', []).append(rec)

            svg = (SVG_DIR / f'header-sort-{kind}.svg').read_text(encoding='ascii')
            bg = np.full(3, BGS[theme])
            for engine in (['qt'] if qt_ok else []) + ['rsvg']:
                # shipped placement (integer origin) and pixel-centred (x - 0.5) as in the reference
                for label, (dx, dy) in (('shipped', (0, 0)), ('x-0.5', (-.5, 0))):
                    text = shifted(svg, dx, dy)
                    al = qt_alpha(exe, [text], tmp)[0] if engine == 'qt' else rsvg_alpha(text)
                    img = composite(al, bg, APP_INK[(kind, theme)])
                    rec = dict(placement=label, engine=engine, ink=APP_INK[(kind, theme)], contrast=contrast_report(img, bg),
                               size=size_report(img, bg),
                               alpha_mass=round(float(al.sum()), 3), alpha_peak=round(float(al.max()), 3),
                               arms=arm_profile(al, kind))
                    report['ours'].setdefault(f'{kind}/{theme}', {})[f'{engine}:{label}'] = rec
        # ---- variants of the descending arrow (scratch copies; the SVG files are never written)
        kind = 'desc'
        svg = (SVG_DIR / f'header-sort-{kind}.svg').read_text(encoding='ascii')
        texts = variants_of(svg)
        for theme in ('light', 'dark'):
            crop = refs[(kind, theme)][0]
            ref = crop['arr']
            bg = np.full(3, BGS[theme])
            v = dict(ref_uid=crop['uid'], ref_sha256=crop['sha256'], variants=variant_scan(texts, ref, theme, kind))
            for name, t in texts.items():
                entry = v['variants'][name]
                entry['qt'] = {}
                if qt_ok:
                    for lab, (dx, dy) in (('integer', (0, 0)), ('x-0.5', (-.5, 0))):
                        al = qt_alpha(exe, [shifted(t, dx, dy)], tmp)[0]
                        img = composite(al, bg, APP_INK[(kind, theme)])
                        entry['qt'][lab] = dict(alpha_mass=round(float(al.sum()), 3), contrast=contrast_report(img, bg),
                                                contrast_fit_ink=contrast_report(composite(al, bg, FIT_INK[theme]), bg),
                                                size=size_report(img, bg)['>=32'])
                        entry['qt'][lab]['fidelity_vs_ref'] = qt_fidelity(al, ref, theme, kind)
            report['variants'][f'{kind}/{theme}'] = v
        if qt_ok:   # the Qt thin-pen discontinuity (same chevron, widths around 1 px)
            probe = {}
            for w in (0.58, 0.75, 0.9, 0.99, 1.0, 1.01):
                al = qt_alpha(exe, [with_width(svg, w)], tmp)[0]
                ys, xs = np.nonzero(al > 0.03)
                probe[f'{w:g}'] = dict(alpha_mass=round(float(al.sum()), 3), width=int(xs.max() - xs.min() + 1),
                                       rsvg_mass=round(float(rsvg_alpha(with_width(svg, w)).sum()), 3))
            report['qt_pen_probe'] = probe
    outdir.mkdir(parents=True, exist_ok=True)
    (outdir / 'd5_sort_contrast.json').write_text(json.dumps(report, indent=1) + '\n', encoding='utf-8')
    if a.json:
        print(json.dumps(report, indent=1))
        return 0
    for key, recs in report['reference'].items():
        for r in recs:
            print('REF', key, r['uid'], r['contrast'], r['size'])
    for key, d in report['ours'].items():
        for lab, r in d.items():
            print('OURS', key, lab, r['contrast'], r['size'], 'alpha mass', r['alpha_mass'])
    print('wrote', outdir / 'd5_sort_contrast.json')
    return 0


if __name__ == '__main__':
    sys.exit(main())
