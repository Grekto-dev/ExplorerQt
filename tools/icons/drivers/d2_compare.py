#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d2 driver: compares every F2 clean-room SVG x size x theme against the best reference crop in .state/p7/ref.

  d2_compare.py [--ref-dir .state/p7/ref] [--out .state/p7/out/d2] [--only name,name]

The references (VM screenshots) are NOT in the repository.  For each icon the reference crops of the listed extension
are classified by their *ink box* into the size class they really show (256/48/32/16; the inventory's `logical_size_px`
is unreliable for several views because some crops include neighbours - those are rejected by aspect ratio) and the
matching SVG (`name.svg` for 256/48, `name@32.svg`, `name@16.svg`) is run through tools/icons/compare.py.
Writes metrics.json + side-by-side sheets (reference | svg | diff) + summary.md into --out.
"""
import argparse
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(HERE.parent))
import compare as cmp  # noqa: E402

# svg name -> reference extension id(s) in inventory.json ("shell/file/<ext>@N")
TARGETS = {
    'file-lnk-overlay': 'lnk-file',
    'document-generic': 'apk', 'unknown': 'qzx9', 'file-unknown': 'noext', 'file-zero': 'zero.qzx9',
    'document-word': 'docx', 'spreadsheet': 'xlsx', 'presentation': 'pptx', 'csv': 'csv', 'code': 'py',
    'text-document': 'txt', 'file-hidden': 'hidden.txt', 'audio': 'mp3', 'video': 'mp4', 'image': 'jpg',
    'pdf': 'pdf', 'file-dll': 'dll', 'database': 'db', 'file-css': 'css', 'disk-image': 'iso', 'font': 'ttf',
    'file-config': 'ini', 'archive': 'zip', 'executable': 'exe', 'file-bat': 'bat', 'shortcut': 'lnk-file',
    'file-url': 'url', 'file-web': 'html', 'file-ps1': 'ps1', 'file-msi': 'msi',
}
# pass-2 real 16-px list captures (inventory.pass2.json 'F1/F2 16 px'): svg name -> item name
LIST16 = {'text-document': 'doc-txt', 'shortcut': 'atalho-doc', 'archive': 'arch-zip'}
# ink-mask threshold (max abs channel difference to the KNOWN theme background): the near-white sheet #FAFAFA on #FFFFFF
# differs by only 5, so the light theme needs a low threshold (dark theme keeps the default-ish 12)
THRESH = {'light': 3, 'dark': 12}
BG = {'light': '#FFFFFF', 'dark': '#191919'}
# size class -> (min ink height, max ink height)
CLASSES = {256: (100, 260), 48: (36, 60), 32: (20, 35), 16: (11, 20)}


def crop_class(path, bg):
    a = np.asarray(Image.open(path).convert('RGB')).astype(int)
    m = np.abs(a - np.array(bg)).max(axis=2) > 20
    ys, xs = np.where(m)
    if not len(xs):
        return None
    w, h = xs.max() - xs.min() + 1, ys.max() - ys.min() + 1
    if w / h > 1.8 or w / h < 0.5:      # contaminated crop (neighbour / row) - reject
        return None
    for cls, (lo, hi) in CLASSES.items():
        if lo <= max(h, w) <= hi and (cls != 256 or h >= 100):
            return cls
    return None


def framed_svg(svg_path, ref_path, bg, size, vbsize=None, thr=12):
    """Copy of the SVG whose viewBox is the reference crop window at the *natural* scale (1 viewBox unit = 1 px of the
    `size`-px icon), centred so that the two ink-box centres coincide.  Only the viewBox/width/height attributes of the
    root element change; no pixel is converted into geometry.  Returns (svg text, svg ink size in px)."""
    import re
    sys.path.insert(0, str(HERE.parent))
    import render
    text = Path(svg_path).read_text()
    ref = Image.open(ref_path).convert('RGB')
    rw, rh = ref.size
    ra = np.asarray(ref).astype(int)
    rm = np.abs(ra - np.array(bg)).max(axis=2) > thr
    ys, xs = np.where(rm)
    rc = ((xs.min() + xs.max() + 1) / 2.0, (ys.min() + ys.max() + 1) / 2.0)
    k = 4
    vbsize = vbsize or size
    u = vbsize / float(size)           # viewBox units per reference pixel
    hi = render.render_svg(text, size * k)
    ys, xs = np.where(np.asarray(hi.getchannel('A')) > 20)
    sc = ((xs.min() + xs.max() + 1) / 2.0 / k * u, (ys.min() + ys.max() + 1) / 2.0 / k * u)
    vb = (sc[0] - rc[0] * u, sc[1] - rc[1] * u, rw * u, rh * u)
    text = re.sub(r'viewBox="[^"]*"', 'viewBox="%.3f %.3f %.3f %.3f"' % vb, text, count=1)
    text = re.sub(r' width="\d+" height="\d+"', ' width="%d" height="%d"' % (rw, rh), text, count=1)
    return text


def hexrgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--ref-dir', default=str(ROOT.parents[2] / '.state' / 'p7' / 'ref') if False else
                    '/home/pedro/win11-explorer-qt/.state/p7/ref')
    ap.add_argument('--out', default='/home/pedro/win11-explorer-qt/.state/p7/out/d2')
    ap.add_argument('--only', default='')
    args = ap.parse_args()
    ref = Path(args.ref_dir)
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    inv = json.loads((ref / 'inventory.json').read_text())
    inv2 = json.loads((ref / 'inventory.pass2.json').read_text())
    items = [x for x in inv if x['family'] == 'F2 arquivos' and x['state'] == 'normal' and x['scale'] == 100]
    svgdir = ROOT / 'icons' / 'clean' / 'svg'
    only = set(filter(None, args.only.split(',')))
    results = []
    for name, ext in TARGETS.items():
        if only and name not in only:
            continue
        found = {}
        for x in items:
            if not x['id'].startswith('shell/file/%s@' % ext):
                continue
            th = x['theme']
            p = ref / x['file']
            cls = crop_class(p, hexrgb(BG[th]))
            if cls is None:
                continue
            found.setdefault((cls, th), (p, x['view'], x['id']))
        for x in inv2:      # pass-2: real 16-px list captures (override the first-pass 16-px crop when present)
            if name in LIST16 and x['family'] == 'F1/F2 16 px' and x['id'] == 'list16/details/%s' % LIST16[name] \
                    and x['state'] == 'normal':
                found[(16, x['theme'])] = (ref / x['file'], 'list16', x['id'])
        if name == 'file-lnk-overlay':       # ref = the tile cut out of the shortcut crops (fit-only comparison)
            found = {}
            for x in items:
                if x['id'] == 'shell/file/lnk-file@256' and x['theme'] == 'dark' and x['view'] == 'xl':
                    im = Image.open(ref / x['file']).convert('RGB')
                    tp = out / '_ov256.png'
                    im.crop((0, 199, 46, im.height)).save(tp)
                    found[(256, 'dark')] = (tp, 'tile-of-lnk', x['id'])
            for x in inv2:
                if x['id'] == 'list16/details/atalho-doc' and x['state'] == 'normal':
                    im = Image.open(ref / x['file']).convert('RGB')
                    tp = out / ('_ov16_%s.png' % x['theme'])
                    im.crop((2, 10, 13, 22)).save(tp)
                    found[(16, x['theme'])] = (tp, 'tile-of-list16', x['id'])
        for (cls, th), (p, view, rid) in sorted(found.items()):
            svg = svgdir / (name + ('' if cls in (256, 48) else '@%d' % cls) + '.svg')
            if not svg.exists():
                continue
            sheet = out / ('%s_%d_%s.png' % (name, cls, th))
            fit_only = name == 'file-lnk-overlay'
            try:
                if fit_only:
                    r = ra_ = cmp.compare(svg, p, bg=BG[th], ref_scale=1.0, threshold=THRESH[th], sheet=str(sheet), zoom=3 if cls < 100 else 1)
                else:
                    natural = framed_svg(svg, p, hexrgb(BG[th]), cls, 256 if cls in (256, 48) else cls, THRESH[th])
                    tmp = out / '_tmp.svg'
                    tmp.write_text(natural)
                    r = cmp.compare(tmp, p, bg=BG[th], ref_scale=1.0, align=False, threshold=THRESH[th], sheet=str(sheet), zoom=3 if cls < 100 else 1)
                    ra_ = cmp.compare(svg, p, bg=BG[th], ref_scale=1.0, threshold=THRESH[th])       # box-fitted (shape only)
            except Exception as e:      # noqa: BLE001
                results.append({'name': name, 'size': cls, 'theme': th, 'error': str(e)})
                continue
            m = r['metrics']
            results.append({'name': name, 'size': cls, 'theme': th, 'ref_id': rid, 'view': view, 'fit_only': fit_only,
                            'ssim': m['ssim'], 'iou': m['iou'], 'ssim_fit': ra_['metrics']['ssim'], 'iou_fit': ra_['metrics']['iou'], 'mae': m['mae_mean'], 'dE_ink': m['delta_e_ink'],
                            'dE_px': m['delta_e_pixel_mean'], 'size_ratio': r['ink_size_ratio'],
                            'offset_px': r['ink_offset_px'], 'ref_ink_rgb': m['ref_ink_rgb'], 'svg_ink_rgb': m['svg_ink_rgb']})
    (out / 'metrics.json').write_text(json.dumps(results, indent=1))
    lines = ['| icone | tam | tema | SSIM | IoU | SSIM fit | IoU fit | MAE | dE tinta | dE pixel | razao w,h |', '|---|---|---|---|---|---|---|---|---|---|---|']
    for r in results:
        if 'error' in r:
            lines.append('| %s | %s | %s | erro: %s |||||' % (r['name'], r['size'], r['theme'], r['error'][:40]))
        else:
            lines.append('| %s | %d | %s | %.3f | %.3f | %.3f | %.3f | %.1f | %s | %s | %s |' % (
                r['name'], r['size'], r['theme'], r['ssim'], r['iou'], r['ssim_fit'], r['iou_fit'], r['mae'], r['dE_ink'], r['dE_px'], r['size_ratio']))
    (out / 'summary.md').write_text('\n'.join(lines) + '\n')
    print('\n'.join(lines))


if __name__ == '__main__':
    main()
