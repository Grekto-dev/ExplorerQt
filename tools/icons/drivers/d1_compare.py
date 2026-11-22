#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d1 (F1 pastas): measured comparison of the hand-drawn folder SVGs against the VM reference crops.

For every icon x view/size x theme/scale it renders the SVG (variant @16/@32 chosen by the ink width of the
reference), calls tools/icons/compare.py (SSIM, IoU, MAE, dE, ink-box alignment) and also measures the *native*
ink size of the SVG rendered at the physical icon size (the aligned comparison hides size errors).
Output (outside Git): /home/pedro/win11-explorer-qt/.state/p7/out/d1/{results.json,summary.json,sheets/*.png}.
The reference crops are only read; nothing from them is copied into the repository.
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / 'tools' / 'icons'))
import compare  # noqa: E402
import render  # noqa: E402

REF = Path('/home/pedro/win11-explorer-qt/.state/p7/ref')
F1 = REF / 'F1-pastas'
OUT = Path('/home/pedro/win11-explorer-qt/.state/p7/out/d1')
SVG = ROOT / 'icons' / 'clean' / 'svg'

KIND = {'folders': 'folder', 'home': 'home', 'libraries': 'libraries'}
VIEW_N = {'small': 16, 'details': 16, 'list': 16, 'content': 32, 'medium': 48, 'tiles': 48, 'large': 96, 'xl': 256}
THEMES = [('dark', 100), ('light', 100), ('light', 200), ('dark', 300)]

# icon -> (group, item); several icons can share a reference item
ICONS = {
    'folder': ('folders', 'empty'), 'folder-empty': ('folders', 'empty'), 'folder-with-items': ('folders', 'many'),
    'folder-hidden': ('folders', 'hidden-folder'), 'folder-zip': ('folders', 'folder-zip.zip'),
    'desktop': ('home', 'area-de-trabalho'), 'downloads': ('home', 'downloads'), 'documents': ('home', 'documentos'),
    'pictures': ('home', 'imagens'), 'music': ('home', 'musicas'), 'videos': ('home', 'videos'),
    'favorites': ('home', 'favorites'), 'folder-contacts': ('home', 'contatos'), 'folder-saved-games': ('home', 'jogos-salvos'),
    'folder-links': ('home', 'links'), 'folder-searches': ('home', 'pesquisas'),
    'library-documents': ('libraries', 'documentos'), 'library-pictures': ('libraries', 'imagens'),
    'library-music': ('libraries', 'musicas'), 'library-videos': ('libraries', 'videos'),
}
# icons whose 'xl' crops at 100 % are unusable (the item was still loading its icon: 20-50 px crops)
MIN_DIM = {16: 10, 32: 20, 48: 30, 96: 60, 256: 150}


def variant(name, ink_w, N=None):
    for n, lim in ((16, 20), (32, 34), (48, 46)):
        if (N is None or N == n) and ink_w <= lim and (SVG / ('%s@%d.svg' % (name, n))).exists():
            return SVG / ('%s@%d.svg' % (name, n)), n
    return SVG / ('%s.svg' % name), 0


def ref_bbox(path):
    a = np.array(Image.open(path).convert('RGB')).astype(int)
    bg = a[0, 0]
    d = np.abs(a - bg).sum(2) > 40
    ys, xs = np.where(d.any(1))[0], np.where(d.any(0))[0]
    return (int(xs.min()), int(ys.min()), int(xs.max()) + 1, int(ys.max()) + 1), '#%02X%02X%02X' % tuple(int(v) for v in bg)


def native_ink(svg, P):
    im = render.render_svg(str(svg), P)
    bb = im.getchannel('A').point(lambda v: 255 if v > 64 else 0).getbbox()
    return None if bb is None else [bb[2] - bb[0], bb[3] - bb[1]]


def run(only=None, sheets=True):
    (OUT / 'sheets').mkdir(parents=True, exist_ok=True)
    rows = []
    for name, (group, item) in ICONS.items():
        if only and name not in only:
            continue
        for theme, scale in THEMES:
            for view, N in VIEW_N.items():
                d = F1 / ('%s-%s-%d-%s' % (group, theme, scale, view))
                f = d / ('shell_%s_%s_at_%d.png' % (KIND[group], item, N))
                if not f.exists():
                    continue
                with Image.open(f) as im:
                    if max(im.size) < MIN_DIM[N] and scale == 100:
                        continue
                if view in ('tiles', 'details', 'list'):   # same art as medium/small; keep the table short
                    continue
                bb, bg = ref_bbox(f)
                w, h = bb[2] - bb[0], bb[3] - bb[1]
                svg, vn = variant(name, w, N if scale == 100 else None)
                if not svg.exists():
                    continue
                P = round(N * scale / 100)
                if w > P:
                    P = 256
                tag = '%s__%s%d_%s' % (name, theme[0], scale, view)
                try:
                    r = compare.compare(str(svg), str(f), bg=bg, ref_scale=scale / 100.0,
                                        sheet=str(OUT / 'sheets' / (tag + '.png')) if sheets else None, zoom=2 if w < 120 else 1)
                except ValueError as e:
                    rows.append({'icon': name, 'theme': theme, 'scale': scale, 'view': view, 'error': str(e)})
                    continue
                nat = native_ink(svg, P)
                m = r['metrics']
                rows.append({'icon': name, 'svg': svg.name, 'theme': theme, 'scale': scale, 'view': view, 'logical': N, 'phys_icon_px': P,
                             'ref': str(f.relative_to(REF)), 'ref_ink_px': [w, h], 'svg_native_ink_px': nat,
                             'ssim': m['ssim'], 'iou': m['iou'], 'mae': m['mae_mean'], 'dE_ink': m['delta_e_ink'],
                             'dE_pixel': m['delta_e_pixel_mean'], 'ink_offset_px': r['ink_offset_px']})
    (OUT / 'results.json').write_text(json.dumps(rows, indent=1))
    return rows


def summarize(rows):
    best = {}
    for r in rows:
        if 'error' in r:
            continue
        k = (r['icon'], r['logical'] if r['scale'] == 100 else 0, r['theme'], r['scale'])
        best[k] = r
    out = {}
    for (icon, n, theme, scale), r in best.items():
        out.setdefault(icon, []).append({k: r[k] for k in ('theme', 'scale', 'view', 'svg', 'ssim', 'iou', 'mae', 'dE_ink', 'dE_pixel',
                                                            'ref_ink_px', 'svg_native_ink_px', 'phys_icon_px')})
    (OUT / 'summary.json').write_text(json.dumps(out, indent=1))
    return out


# P2 (second capture pass): 16 px navigation-pane icons, dark and light, 100 %
P2 = REF / 'P2-crops' / 'F5'
NAV = {'home': 'inicio', 'desktop': 'area-de-trabalho', 'downloads': 'downloads', 'documents': 'documentos', 'pictures': 'imagens',
       'music': 'musicas', 'videos': 'videos'}


def run_navpane(only=None):
    rows = []
    for name, item in NAV.items():
        if only and name not in only:
            continue
        for th, t in (('dark', 'd'), ('light', 'l')):
            f = P2 / ('navpane__%s__icone__normal-recolhido__%s100__S3-%s1-base.png' % (item, t, t))
            if not f.exists():
                continue
            bb, bg = ref_bbox(f)
            svg = SVG / ('%s@16.svg' % name)
            r = compare.compare(str(svg), str(f), bg=bg, ref_scale=1.0)
            m = r['metrics']
            rows.append({'icon': name, 'svg': svg.name, 'theme': th, 'scale': 100, 'view': 'navpane16', 'logical': 16, 'ref': str(f.relative_to(REF)),
                         'ref_ink_px': [bb[2] - bb[0], bb[3] - bb[1]], 'svg_native_ink_px': native_ink(svg, 16), 'ssim': m['ssim'], 'iou': m['iou'],
                         'mae': m['mae_mean'], 'dE_ink': m['delta_e_ink'], 'dE_pixel': m['delta_e_pixel_mean'], 'ink_offset_px': r['ink_offset_px']})
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / 'results_navpane.json').write_text(json.dumps(rows, indent=1))
    return rows


def require_comparisons(rows, requested, mode):
    missing = sorted(set(requested) - {r['icon'] for r in rows})
    if missing:
        print(f"ERR {mode}: no successful comparisons for {', '.join(missing)}", file=sys.stderr)
        return 1
    return 0


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if argv[:1] == ['--navpane']:
        only = argv[1:] or None
        rows = run_navpane(only)
        for r in rows:
            print(r['icon'], r['theme'], r['ssim'], r['iou'], r['mae'], r['dE_ink'], r['ref_ink_px'], r['svg_native_ink_px'])
        return require_comparisons(rows, only or NAV, 'P2 navpane')
    only = argv or None
    rows = run(only)
    summarize(rows)
    ok = [r for r in rows if 'error' not in r]
    print(len(ok), 'comparisons;', len(rows) - len(ok), 'errors')
    for r in rows:
        if 'error' in r:
            print('ERR', r)
    return require_comparisons(ok, only or ICONS, 'F1')


if __name__ == '__main__':
    sys.exit(main())
