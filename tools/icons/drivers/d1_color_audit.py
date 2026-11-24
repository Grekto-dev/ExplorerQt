#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d1 colour audit of the folder family: per-region colour error of the SHIPPED theme (and of the authored SVG) against
the measured references.

The shipped theme is what the application renders (tools/icons/build_clean_theme.py applies the palette's
`product_paint` rules to the authored SVGs); the older d1_compare.py only scores the authored SVGs, so a product paint that
turned the tab brown was never seen by it.

Regions are fractions (u, v) of the ink box (224 x 176 units of the 256 art), identical for the reference and for our
render after the ink box of ours has been resampled to the reference ink box (alignment = ink box; it proves colour and
proportion, not placement).  Colour = per-channel median of the pixels in the region; error = CIE76 dE and RGB difference.

  d1_color_audit.py --measure OUT.json   measure the references -> numbers only (what the test compares against)
  d1_color_audit.py --audit   OUT.json   audit source + shipped light/dark SVGs against the numbers in
                                          d1_color_reference.json (no image needed)
  d1_color_audit.py --sheets  DIR        side-by-side reference | ours (light/dark) sheets at 16/32/48/256 px
The reference images are only read; nothing from them is copied into the repository (only the numbers).
"""
import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools' / 'icons'))
import build_clean_theme  # noqa: E402
import render  # noqa: E402

STATE = ROOT.parents[1] if ROOT.parent.name == 'worktrees' else ROOT / '.state'
REF = Path(__import__('os').environ.get('D1_REF_DIR', STATE / 'p7' / 'ref'))
USER_REF = Path(__import__('os').environ.get('D1_USER_REF', STATE / 'p8' / 'user' / '1-folder-reference.png'))
REF_JSON = HERE / 'd1_color_reference.json'
SVG = ROOT / 'icons' / 'clean' / 'svg'

# name -> (u0, v0, u1, v1) in ink-box fractions; 'thin' regions are skipped below THIN_MIN px of ink height
REGIONS = {
    'tab': (0.06, 0.04, 0.30, 0.12),
    'tab_shadow': (0.06, 0.16, 0.30, 0.21),
    'front_tl': (0.04, 0.30, 0.14, 0.38),
    'front_tr': (0.86, 0.30, 0.96, 0.38),
    'front_c': (0.45, 0.52, 0.55, 0.60),
    'front_bl': (0.04, 0.80, 0.14, 0.90),
    'front_br': (0.86, 0.80, 0.96, 0.90),
    'edge': (0.20, 0.978, 0.80, 0.998),
}
FRONT = ('front_tl', 'front_tr', 'front_bl', 'front_br')

# icon -> (group, item) of the VM crops (same table as d1_compare.py); base folder first
ICONS = {
    'folder': ('folders', 'empty'), 'folder-with-items': ('folders', 'many'), 'folder-hidden': ('folders', 'hidden-folder'),
    'folder-zip': ('folders', 'folder-zip.zip'), 'desktop': ('home', 'area-de-trabalho'), 'downloads': ('home', 'downloads'),
    'documents': ('home', 'documentos'), 'pictures': ('home', 'imagens'), 'music': ('home', 'musicas'), 'videos': ('home', 'videos'),
    'favorites': ('home', 'favorites'), 'folder-contacts': ('home', 'contatos'), 'folder-saved-games': ('home', 'jogos-salvos'),
    'folder-links': ('home', 'links'), 'folder-searches': ('home', 'pesquisas'),
}
KIND = {'folders': 'folder', 'home': 'home'}
VIEW_N = {'small': 16, 'content': 32, 'medium': 48, 'large': 96, 'xl': 256}
THEMES = [('dark', 100), ('light', 100), ('light', 200), ('dark', 300)]
MIN_DIM = {16: 10, 32: 20, 48: 30, 96: 60, 256: 150}
BG = {'dark': (0x19, 0x19, 0x19), 'light': (255, 255, 255), 'user': (0x28, 0x28, 0x28)}
# items shown as bare emblems at 16 px (no folder body) and the items whose light capture is an unloaded placeholder
EMBLEM_ONLY_16 = {'desktop', 'downloads', 'documents', 'pictures', 'music', 'videos'}
LIGHT_PLACEHOLDER = {'favorites', 'folder-contacts', 'folder-saved-games', 'folder-links', 'folder-searches'}
# icons with no capture of their own, compared with the plain folder's numbers (same body; `shared-folder` has a badge over
# the bottom right and pokes out of the ink box, which shifts every region except the tab: only the tab ones are compared)
PROXY = {'folder-empty': ('folder', ()), 'folder-open': ('folder', ()), 'shared-folder': ('folder', ('front_tl', 'front_tr', 'front_c', 'front_bl', 'front_br', 'edge'))}
THIN_MIN = {'tab_shadow': 48, 'edge': 0, 'tab': 0}


# ------------------------------------------------------------------------------------------------------ colour maths
def _lin(c):
    c = np.asarray(c, dtype=float) / 255.0
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def lab(rgb):
    r, g, b = (_lin(rgb[..., i]) for i in range(3))
    x = (0.4124564 * r + 0.3575761 * g + 0.1804375 * b) / 0.95047
    y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b
    z = (0.0193339 * r + 0.1191920 * g + 0.9503041 * b) / 1.08883

    def f(t):
        return np.where(t > 216 / 24389, np.cbrt(t), (24389 / 27 * t + 16) / 116)
    fx, fy, fz = f(x), f(y), f(z)
    return np.stack([116 * fy - 16, 500 * (fx - fy), 200 * (fy - fz)], axis=-1)


def delta_e(a, b):
    return float(np.sqrt(((lab(np.asarray(a, dtype=float)) - lab(np.asarray(b, dtype=float))) ** 2).sum(-1)))


def hexc(rgb):
    return '#%02X%02X%02X' % tuple(int(round(v)) for v in rgb)


def luminance(rgb):
    r, g, b = (float(_lin(np.float64(c))) for c in rgb)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def contrast(a, b):
    la, lb = luminance(a), luminance(b)
    return (max(la, lb) + 0.05) / (min(la, lb) + 0.05)


# ------------------------------------------------------------------------------------------------------ image helpers
def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def ink_bbox(rgb, bg, threshold=60):
    a = np.abs(rgb.astype(int) - np.array(bg)).sum(2) > threshold
    ys, xs = np.where(a.any(1))[0], np.where(a.any(0))[0]
    if not len(xs) or not len(ys):
        return None
    return int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1


def crop_ink(rgb, bg):
    bb = ink_bbox(rgb, bg)
    return None if bb is None else (rgb[bb[1]:bb[3], bb[0]:bb[2]], bb)


def sample(crop, box):
    """Median RGB of the pixel box (u0, v0, u1, v1 as fractions of the crop)."""
    h, w = crop.shape[:2]
    x0, x1 = int(np.floor(box[0] * w)), int(np.ceil(box[2] * w))
    y0, y1 = int(np.floor(box[1] * h)), int(np.ceil(box[3] * h))
    x1, y1 = max(x1, x0 + 1), max(y1, y0 + 1)
    px = crop[y0:min(y1, h), x0:min(x1, w)].reshape(-1, 3)
    return [float(v) for v in np.median(px, axis=0)]


def region_colors(crop, ink_h):
    out = {}
    for name, box in REGIONS.items():
        if ink_h < THIN_MIN.get(name, 0):
            continue
        out[name] = sample(crop, box)
    return out


def mask_of(crop, bg, threshold=60):
    return np.abs(crop.astype(int) - np.array(bg)).sum(2) > threshold


# ------------------------------------------------------------------------------------------------------ renderers
# 'rsvg' (render.py) is what the authored art was drawn and measured with; 'qt' is the renderer of the PRODUCT: QtSvg 6.8 through
# QIcon -> QSvgIconEngine -> pixmap (tools/icons/drivers/qt_svg_raster.cpp, the path of ThemedSvgEngine).  QtSvg ignores or draws
# differently constructs rsvg honours (clip-path, mask, ...), so a colour audit that is not run through it can pass while the
# application shows another picture (the flat brown folder panel of 2026-11-24).
RENDERER = 'rsvg'
QT_IMAGES = {}      # (str(svg path), P) -> RGBA PIL image rendered by QtSvg


def qt_raster_binary():
    exe = os.environ.get('D1_QT_RASTER')
    return exe if exe and Path(exe).is_file() else None


def qt_render(jobs, exe=None):
    """Render [(svg path, P)] with the Qt helper in one process and cache the results in QT_IMAGES. Raises on any failure."""
    exe = exe or qt_raster_binary()
    if not exe:
        raise RuntimeError('D1_QT_RASTER does not name the qt_svg_raster helper')
    todo = sorted({(str(Path(s).resolve()), int(P)) for s, P in jobs if (str(Path(s).resolve()), int(P)) not in QT_IMAGES})
    if not todo:
        return
    with tempfile.TemporaryDirectory(prefix='d1qt-') as tmp:
        lines, outs = [], []
        for i, (s, P) in enumerate(todo):
            png = os.path.join(tmp, '%d.png' % i)
            outs.append(png)
            lines.append('\t'.join([s, png, str(P), str(P)]))
        (Path(tmp) / 'jobs.tsv').write_text('\n'.join(lines) + '\n')
        env = dict(os.environ)
        env.setdefault('QT_QPA_PLATFORM', 'offscreen')
        proc = subprocess.run([exe, str(Path(tmp) / 'jobs.tsv')], env=env, capture_output=True, text=True, timeout=300)
        if proc.returncode != 0:
            raise RuntimeError('qt_svg_raster failed (%d): %s' % (proc.returncode, proc.stderr[-800:]))
        for (s, P), png in zip(todo, outs):
            with Image.open(png) as im:
                QT_IMAGES[(s, P)] = im.convert('RGBA').copy()


def use_renderer(name):
    global RENDERER
    if name not in ('rsvg', 'qt'):
        raise ValueError(name)
    RENDERER = name


def ours_image(svg, P):
    if RENDERER == 'qt':
        key = (str(Path(svg).resolve()), int(P))
        if key not in QT_IMAGES:
            qt_render([(svg, P)])
        return QT_IMAGES[key]
    return render.render_svg(svg, P)


def render_ours(svg, P, bg):
    """-> (ink-box RGB crop on bg, alpha mask crop, ink bbox) for the SVG rendered at P x P (RENDERER: rsvg or the Qt helper)."""
    im = ours_image(svg, P)
    bb = im.getchannel('A').point(lambda v: 255 if v > 64 else 0).getbbox()
    if bb is None:
        return None
    base = Image.new('RGBA', im.size, tuple(bg) + (255,))
    rgb = np.array(Image.alpha_composite(base, im).convert('RGB'))
    return rgb[bb[1]:bb[3], bb[0]:bb[2]], np.array(im.getchannel('A'))[bb[1]:bb[3], bb[0]:bb[2]], bb


def resample_to(arr, size, resample=Image.LANCZOS):
    w, h = size
    if arr.shape[1] == w and arr.shape[0] == h:
        return arr
    return np.array(Image.fromarray(arr).resize((w, h), resample))


def compare_to_ref(ref_crop, ref_bg, svg, P, bg):
    """Region colours of ours resampled to the reference ink box + shape IoU + mean dE over the pixels inked in both."""
    r = render_ours(svg, P, bg)
    if r is None:
        return None
    ours, alpha, bb = r
    h, w = ref_crop.shape[:2]
    ours_n = resample_to(ours, (w, h))
    alpha_n = resample_to(alpha, (w, h))
    m_ref = mask_of(ref_crop, ref_bg)
    m_ours = alpha_n > 128
    inter, union = int((m_ref & m_ours).sum()), int((m_ref | m_ours).sum())
    both = m_ref & m_ours
    # core: drop one pixel of antialiasing around the common mask
    core = both.copy()
    for dy, dx in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        core &= np.roll(both, (dy, dx), (0, 1))
    de = np.sqrt(((lab(ours_n.astype(float)) - lab(ref_crop.astype(float))) ** 2).sum(-1))
    return {'ours_regions': region_colors(ours_n, h), 'iou': inter / union if union else 0.0,
            'mean_dE_core': float(de[core].mean()) if core.any() else None,
            'ink_ours_native': [bb[2] - bb[0], bb[3] - bb[1]], 'ink_ref': [w, h]}


# ------------------------------------------------------------------------------------------------------ references
def vm_refs(only=None):
    """Yield dicts describing every usable VM crop of the folder family."""
    out = []
    for name, (group, item) in ICONS.items():
        if only and name not in only:
            continue
        for theme, scale in THEMES:
            for view, N in VIEW_N.items():
                f = REF / 'F1-pastas' / ('%s-%s-%d-%s' % (group, theme, scale, view)) / ('shell_%s_%s_at_%d.png' % (KIND[group], item, N))
                if not f.is_file():
                    continue
                with Image.open(f) as im:
                    if max(im.size) < MIN_DIM[N] and scale == 100:
                        continue
                if name in LIGHT_PLACEHOLDER and theme == 'light':
                    continue
                out.append({'icon': name, 'scheme': theme, 'scale': scale, 'N': N, 'path': f,
                            'id': 'vm/%s/%s-%d/%d' % (name, theme, scale, N)})
    return out


def measure_ref(entry):
    rgb = np.array(Image.open(entry['path']).convert('RGB'))
    bg = tuple(int(v) for v in rgb[0, 0])
    c = crop_ink(rgb, bg)
    if c is None:
        return None
    crop, bb = c
    h, w = crop.shape[:2]
    if w / h < 0.6 or (entry['icon'] not in EMBLEM_ONLY_16 and not 1.1 <= w / h <= 1.4):
        return None   # not a folder body (a neighbouring item or a placeholder in the crop)
    if entry['icon'] in EMBLEM_ONLY_16 and phys_from_ink(w) == 16:
        return None   # a bare emblem at 16 px, not a folder body
    return {'id': entry['id'], 'icon': entry['icon'], 'scheme': entry['scheme'], 'scale': entry['scale'], 'logical': entry['N'],
            'P': phys_from_ink(w), 'bg': hexc(bg), 'ink_px': [w, h], 'crop_sha256': sha256(entry['path']),
            'regions': {k: hexc(v) for k, v in region_colors(crop, crop.shape[0]).items()}}


def measure_user():
    rgb = np.array(Image.open(USER_REF).convert('RGB'))
    bg = BG['user']
    crop, bb = crop_ink(rgb, bg)
    return {'id': 'user/1-folder-reference', 'icon': 'folder', 'scheme': 'user', 'scale': 0, 'logical': 0,
            'P': phys_from_ink(crop.shape[1]), 'bg': hexc(bg), 'ink_px': [crop.shape[1], crop.shape[0]], 'crop_sha256': sha256(USER_REF),
            'regions': {k: hexc(v) for k, v in region_colors(crop, crop.shape[0]).items()}}


def measure_all():
    rows = [measure_user()]
    for e in vm_refs():
        m = measure_ref(e)
        if m:
            rows.append(m)
    return rows


# ------------------------------------------------------------------------------------------------------------ ours
def shipped_theme(out, root=None):
    root = Path(root) if root else ROOT / 'icons' / 'clean'
    build_clean_theme.build(out, root, check_clean=False)
    return Path(out)


def shipped_svg(out, scheme, name, P):
    theme = 'win11-clean' if scheme == 'light' else 'win11-clean-dark'
    names = json.loads((Path(out) / 'clean-names.json').read_text())
    ctx = names[name].split('/')[0]
    sized = Path(out) / theme / ('%dx%d' % (P, P)) / ctx / (name + '.svg')
    return sized if sized.is_file() else Path(out) / theme / 'scalable' / ctx / (name + '.svg')


def source_svg(name, P):
    sized = SVG / ('%s@%d.svg' % (name, P))
    return sized if sized.is_file() else SVG / (name + '.svg')


def phys_from_ink(ink_w):
    """Physical icon size that produced an ink box of that width. The capture view names lie (a '300 %% 48 px' crop can hold
    the 256 art), so the size comes from the ink: 15/28/42 px are the 16/32/48 art, anything wider is the 256 art scaled."""
    for lim, n in ((17, 16), (30, 32), (45, 48)):
        if ink_w <= lim:
            return n
    p = int(round(ink_w * 256 / 224))
    return next((n for n in (96, 192, 256) if abs(p - n) <= 4), p)


def phys(row):
    return row['P']


def expand_proxies(rows):
    """rows + one derived row per PROXY icon (compared with the plain folder's numbers); ids stay unique."""
    rows = [r for r in rows if not r.get('proxy')]
    out = list(rows)
    for name, (base, skip) in PROXY.items():
        for r in [r for r in rows if r['icon'] == base]:
            out.append({**r, 'icon': name, 'proxy': base, 'regions': {k: v for k, v in r['regions'].items() if k not in skip},
                        'id': 'proxy/%s/%s' % (name, r['id'])})
    return out


def audit(rows, out, only=None):
    """rows: reference numbers (REF_JSON) -> but images are needed for the shape IoU, so this takes the numbers only
    for the colour part; render ours at the same scale and read ink-box-normalised regions."""
    results = []
    rows = expand_proxies(rows)
    if RENDERER == 'qt':   # one helper process for every file this audit renders
        jobs = []
        for r in rows:
            if (only and r['icon'] not in only) or (r['icon'] in EMBLEM_ONLY_16 and r['P'] == 16):
                continue
            sch = 'light' if r['scheme'] == 'light' else 'dark'
            jobs += [(source_svg(r['icon'], phys(r)), phys(r)), (shipped_svg(out, sch, r['icon'], phys(r)), phys(r))]
        qt_render(jobs)
    for r in rows:
        if only and r['icon'] not in only:
            continue
        if r['icon'] in EMBLEM_ONLY_16 and r['P'] == 16:
            continue   # a bare emblem, not a folder body: the regions do not exist
        P = phys(r)
        # the 16 px art of the emblem-only icons is not a folder body: region colours there are not comparable
        sources = [('source', source_svg(r['icon'], P)), ('shipped-' + ('light' if r['scheme'] == 'light' else 'dark'),
                                                          shipped_svg(out, 'light' if r['scheme'] == 'light' else 'dark', r['icon'], P))]
        bg = BG[r['scheme']] if r['scheme'] != 'user' else BG['user']
        ref_regions = {k: tuple(int(v[i:i + 2], 16) for i in (1, 3, 5)) for k, v in r['regions'].items()}
        for label, svg in sources:
            im = render_ours(svg, P, bg)
            if im is None:
                continue
            ours, _, bb = im
            h, w = r['ink_px'][1], r['ink_px'][0]
            ours_n = resample_to(ours, (w, h))
            regs = region_colors(ours_n, h)
            rec = {'id': r['id'], 'icon': r['icon'], 'scheme': r['scheme'], 'scale': r['scale'], 'logical': r['logical'], 'P': P,
                   'source': label, 'svg': svg.name, 'proxy': r.get('proxy'), 'regions': {}}
            for k, ref in ref_regions.items():
                if k in regs:
                    rec['regions'][k] = {'ref': hexc(ref), 'ours': hexc(regs[k]), 'dE': round(delta_e(ref, regs[k]), 2),
                                         'dRGB': [int(round(a - b)) for a, b in zip(regs[k], ref)]}
            results.append(rec)
    return results


def audit_with_images(out, only=None):
    """Same as audit() but reads the images, adding the shape IoU and the mean core dE (needs the capture directories)."""
    results = []
    entries = [(None, e) for e in [{'user': True}]] + [(e, e) for e in vm_refs(only)]
    for _, e in entries:
        if e.get('user'):
            rgb = np.array(Image.open(USER_REF).convert('RGB'))
            bg, row = BG['user'], {'id': 'user/1-folder-reference', 'icon': 'folder', 'scheme': 'user', 'scale': 0, 'logical': 0}
        else:
            rgb = np.array(Image.open(e['path']).convert('RGB'))
            bg = tuple(int(v) for v in rgb[0, 0])
            row = {'id': e['id'], 'icon': e['icon'], 'scheme': e['scheme'], 'scale': e['scale'], 'logical': e['N']}
        c = crop_ink(rgb, bg)
        if c is None:
            continue
        crop = c[0]
        h, w = crop.shape[:2]
        if w / h < 0.6 or (row['icon'] not in EMBLEM_ONLY_16 and not 1.1 <= w / h <= 1.4):
            continue
        row['P'] = phys_from_ink(w)
        if row['icon'] in EMBLEM_ONLY_16 and row['P'] == 16:
            continue
        P = row['P']
        for label, svg in [('source', source_svg(row['icon'], P)),
                           ('shipped-' + ('light' if row['scheme'] == 'light' else 'dark'),
                            shipped_svg(out, 'light' if row['scheme'] == 'light' else 'dark', row['icon'], P))]:
            res = compare_to_ref(crop, bg, svg, P, bg)
            if res:
                results.append({**row, 'P': P, 'source': label, 'svg': svg.name, 'iou': round(res['iou'], 4),
                                'mean_dE_core': None if res['mean_dE_core'] is None else round(res['mean_dE_core'], 2),
                                'ink_ours_native': res['ink_ours_native'], 'ink_ref': res['ink_ref']})
    return results


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--measure', metavar='OUT.json')
    ap.add_argument('--audit', metavar='OUT.json')
    ap.add_argument('--shape', metavar='OUT.json', help='IoU and mean core dE (needs the capture images)')
    ap.add_argument('--icons', help='comma separated filter')
    a = ap.parse_args(argv)
    only = set(a.icons.split(',')) if a.icons else None
    if a.measure:
        Path(a.measure).write_text(json.dumps({'schema': 1, 'rows': measure_all()}, indent=1) + '\n')
    if a.audit or a.shape:
        with tempfile.TemporaryDirectory(prefix='d1audit-') as tmp:
            out = shipped_theme(tmp)
            if a.audit:
                rows = json.loads(REF_JSON.read_text())['rows']
                Path(a.audit).write_text(json.dumps(audit(rows, out, only), indent=1) + '\n')
            if a.shape:
                Path(a.shape).write_text(json.dumps(audit_with_images(out, only), indent=1) + '\n')
    return 0


if __name__ == '__main__':
    sys.exit(main())


# ---------------------------------------------------------------------------------------------- the 3:1 gate, in Python
# Port of RasterContrast::readable()/measure() of tests/icons/tst_cleanapp.cpp (coloured art: >= 4 px in connected parts of >= 2 px
# that reach the ratio, spanning half of the long side) to score a REFERENCE the same way the product is scored.
SURFACES = {
    'dark': [('page', '#191919'), ('page selected (focus)', '#505050'), ('page selected (blur)', '#3A3A3A'), ('nav selected (focus)', '#1D4E7A'),
             ('page hover', '#2E3A48')],
    'light': [('page', '#FFFFFF'), ('page selected (blur)', '#D9D9D9'), ('page selected (focus)', '#CCE8FF'), ('page hover', '#D9EEFF')],
}


def _components(ok):
    h, w = ok.shape
    seen = np.zeros_like(ok, dtype=bool)
    for y in range(h):
        for x in range(w):
            if not ok[y, x] or seen[y, x]:
                continue
            stack, comp = [(y, x)], []
            seen[y, x] = True
            while stack:
                cy, cx = stack.pop()
                comp.append((cy, cx))
                for ny in range(max(0, cy - 1), min(h, cy + 2)):
                    for nx in range(max(0, cx - 1), min(w, cx + 2)):
                        if ok[ny, nx] and not seen[ny, nx]:
                            seen[ny, nx] = True
                            stack.append((ny, nx))
            yield comp


def gate_readable(rgb_on_bg, alpha, bg, ratio, min_pixels=4):
    lum_bg = luminance(bg)
    lin = _lin(rgb_on_bg.astype(float))
    lum = 0.2126 * lin[..., 0] + 0.7152 * lin[..., 1] + 0.0722 * lin[..., 2]
    ratios = (np.maximum(lum, lum_bg) + 0.05) / (np.minimum(lum, lum_bg) + 0.05)
    ys, xs = np.where(alpha >= 32)
    vis_w, vis_h = xs.max() - xs.min() + 1, ys.max() - ys.min() + 1
    count, x0, x1, y0, y1 = 0, 10 ** 9, -1, 10 ** 9, -1
    for comp in _components(ratios >= ratio):
        if len(comp) < 2:
            continue
        count += len(comp)
        for cy, cx in comp:
            x0, x1, y0, y1 = min(x0, cx), max(x1, cx), min(y0, cy), max(y1, cy)
    return count >= min_pixels and 2 * max(x1 - x0 + 1, y1 - y0 + 1) >= max(vis_w, vis_h)


def gate_measure(rgba, bg):
    """rgba: float array HxWx4 (alpha 0..1) -> the 3:1-gate ratio reached on that background (bisection like the C++ test)."""
    a = rgba[..., 3:4]
    rgb = np.round(rgba[..., :3] * a + np.array(bg, float) * (1 - a))
    alpha8 = (rgba[..., 3] * 255).astype(int)
    lo, hi = 1.0, 21.0
    for _ in range(14):
        mid = (lo + hi) / 2
        if gate_readable(rgb, alpha8, bg, mid):
            lo = mid
        else:
            hi = mid
    return lo


def reference_rgba(dark_png, light_png):
    """Foreground + opacity of a reference icon from its dark (#191919) and light (#FFFFFF) captures of the same aligned crop."""
    d = np.array(Image.open(dark_png).convert('RGB')).astype(float)
    l_ = np.array(Image.open(light_png).convert('RGB')).astype(float)
    if d.shape != l_.shape:
        return None
    a = np.clip(1 - (l_ - d).mean(-1) / (255 - 25), 0, 1)
    f = np.where(a[..., None] > 0.02, (d - (1 - a[..., None]) * 25) / np.maximum(a[..., None], 0.02), 0)
    return np.dstack([np.clip(f, 0, 255), a])


def ours_rgba(svg, P):
    im = np.array(ours_image(svg, P)).astype(float)
    return np.dstack([im[..., :3], im[..., 3] / 255.0])
