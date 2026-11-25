#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d7 driver: measured comparison of the hand-drawn address-bar silhouettes against the p8 VM crops.

Does NOT trace anything: renders our SVGs (rsvg, native 16 px cell, no supersampling) and compares them
(SSIM/IoU/MAE/dE via tools/icons/compare.py) with reference crops that live OUTSIDE the repository
(.state/p8/ref/crops/addr, 64x36 px at 100 %, cut from the full frame full/addr-<theme>-<name>.png at (212,46)).
Every crop is verified against the SHA-256 listed in .state/p8/ref/MANIFEST.md and against the pixels of its full frame.

Two scores per case, labelled by alignment (see the clean-room skill):
  fitted  = ink-centred/fitted: the SVG's 16x16 cell is pasted at crop pixel (10, 10), an origin DERIVED from the ink of the very crop it is
            then compared with (the ink bbox of the monitor starts there). It measures fit on that crop, NOT placement in the control:
            no independently known control origin exists for these crops (the skill's rule: only that proves placement).
  aligned = ink bounding boxes aligned by compare.compare (shape only, hides offset/size).

  /usr/bin/python3 tools/icons/drivers/d7_compare.py [--ref DIR] [--only name,name] [--out DIR] [--no-sheets]
The reference crops live outside Git: --ref DIR (or $D7_REF) is the p8 reference tree (MANIFEST.md, crops/, full/); without either it is
looked for as `.state/p8/ref` in this checkout and its parents (a worktree under <repo>/.state/worktrees finds the repository's).
Results go to --out DIR (or $D7_OUT; default `.state/p8/out/d7` in this checkout), outside Git.
"""
import argparse
import hashlib
import json
import os
import re
import sys
import tempfile
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(REPO / 'tools' / 'icons'))
import compare  # noqa: E402
import render  # noqa: E402
from d7_build_svgs import G  # noqa: E402



def _find_state(rel):
    """`.state/<rel>` in this checkout or the nearest parent that has it (None when no ancestor does)."""
    for base in (REPO, *REPO.parents):
        if (base / '.state' / rel).exists():
            return base / '.state' / rel
    return None


# outside Git: $D7_REF / --ref, else .state/p8/ref found upward from this checkout (None = must be given)
REF = Path(os.environ['D7_REF']) if os.environ.get('D7_REF') else _find_state('p8/ref')
OUT = Path(os.environ['D7_OUT']) if os.environ.get('D7_OUT') else REPO / '.state' / 'p8' / 'out' / 'd7'
SVG_DIR = REPO / 'icons' / 'clean' / 'svg'
CELL = (10, 10)                 # crop pixel of the glyph cell's top-left corner (measured)
CROP_ORIGIN_IN_FULL = (212, 46)
CROP_SIZE = (64, 36)
VIEW = (6, 6, 30, 30)           # region compared: the 16 px cell plus a 4 px margin
# measured peak ink of the stroke (brightest pixel of the glyph, REPORT section 7) per scheme
INK = {'light': '#636262', 'dark': '#D3D1D0'}
# icon -> list of crop names (REPORT section 7 / data/addr_icons.json); each is compared in light and dark
SPECS = {
    'addressbar-home': ['inicio'],
    'addressbar-gallery': ['galeria'],
    'addressbar-computer': ['thispc', 'c', 'cd', 'cd-top', 'downloads', 'publico', 'taskowned', 'lixeira', 'lib-root', 'lib-item', 'onedrive'],
    'addressbar-network': ['rede'],
}
THEMES = ('light', 'dark')

_manifest = None


def manifest():
    """{(relative file): sha256} from MANIFEST.md rows (`| id | `file` | ... | `sha` | ...`)."""
    global _manifest
    if REF is None:
        raise ValueError('no reference tree: pass --ref DIR or set D7_REF (the p8 VM references live outside Git)')
    if _manifest is None:
        rows = {}
        text = (REF / 'MANIFEST.md').read_text(encoding='utf-8')
        for line in text.splitlines():
            m = re.match(r'\|\s*[^|]+\|\s*`([^`]+)`\s*\|.*\|\s*`([0-9a-f]{64})`\s*\|', line)
            if m:
                rows[m.group(1)] = m.group(2)
        if not rows:
            raise ValueError('MANIFEST.md lists no files')
        _manifest = rows
    return _manifest


def load_crop(theme, name):
    """-> (RGB crop, record) after checking the crop SHA, the full-frame SHA and that crop == the full frame's sub-image."""
    rel = f'crops/addr/{theme}-{name}.png'
    full_rel = f'full/addr-{theme}-{name}.png'
    man = manifest()
    data = (REF / rel).read_bytes()
    sha = hashlib.sha256(data).hexdigest()
    if sha != man.get(rel):
        raise ValueError(f'{rel}: SHA-256 mismatch against MANIFEST.md')
    fdata = (REF / full_rel).read_bytes()
    fsha = hashlib.sha256(fdata).hexdigest()
    if fsha != man.get(full_rel):
        raise ValueError(f'{full_rel}: SHA-256 mismatch against MANIFEST.md')
    crop = Image.open(REF / rel).convert('RGB')
    if crop.size != CROP_SIZE:
        raise ValueError(f'{rel}: expected {CROP_SIZE}, got {crop.size}')
    full = Image.open(REF / full_rel).convert('RGB')
    ox, oy = CROP_ORIGIN_IN_FULL
    if full.crop((ox, oy, ox + CROP_SIZE[0], oy + CROP_SIZE[1])).tobytes() != crop.tobytes():
        raise ValueError(f'{rel}: pixels differ from {full_rel} at {CROP_ORIGIN_IN_FULL}')
    return crop, dict(uid=f'{rel}|{sha}', crop_file=rel, crop_sha256=sha, full_file=full_rel, full_sha256=fsha,
                      crop_box_in_full=[ox, oy, ox + CROP_SIZE[0], oy + CROP_SIZE[1]], theme=theme, name=name)


def bg_of(crop):
    return '#%02X%02X%02X' % crop.getpixel((2, 18))


def svg_path(icon):
    p = SVG_DIR / f'{icon}.svg'
    if not p.is_file():
        raise ValueError(f'missing SVG: {p}')
    return p


def fitted(icon, crop, theme, bg):
    """Cell pasted at CELL (derived from this crop's own ink: fit, not placement) on the crop's background; metric dict of the VIEW region."""
    bgc = compare.hex_rgb(bg)
    cell = render.render_svg(svg_path(icon), 16, ink=INK[theme])
    layer = Image.new('RGBA', crop.size, (0, 0, 0, 0))
    layer.paste(cell, CELL)
    svg_rgb = compare.composite(layer, bgc)
    ref_c, svg_c = crop.crop(VIEW), svg_rgb.crop(VIEW)
    thr = 32
    mr, ms = compare.ink_mask(ref_c, bgc, None, thr), compare.ink_mask(svg_c, bgc, None, thr)
    s, _ = compare.ssim(ref_c, svg_c)
    mae = compare.mae_per_channel(ref_c, svg_c)
    return dict(ssim=round(s, 5), iou=round(compare.iou(mr, ms), 5), mae_mean=round(sum(mae) / 3, 4),
                ref_ink_bbox=list(mr.getbbox() or (0, 0, 0, 0)), svg_ink_bbox=list(ms.getbbox() or (0, 0, 0, 0)),
                ref_ink_pixels=compare.count_on(mr), svg_ink_pixels=compare.count_on(ms)), ref_c, svg_c


def run_one(icon, name, theme, outdir, tmp, sheets=True):
    crop, rec = load_crop(theme, name)
    bg = bg_of(crop)
    pl, ref_c, svg_c = fitted(icon, crop, theme, bg)
    cell_ref = tmp / 'ref.png'
    crop.crop((CELL[0] - 2, CELL[1] - 2, CELL[0] + 18, CELL[1] + 18)).save(cell_ref)
    al = compare.compare(svg_path(icon), cell_ref, bg=bg, ref_scale=1.0, align=True, ink=INK[theme])
    for k in ('ref', 'svg'):
        al.pop(k, None)
    tag = f'{icon}__{theme}-{name}'
    if sheets:
        sheet = outdir / 'sheets' / f'{tag}_fitted.png'
        sheet.parent.mkdir(parents=True, exist_ok=True)
        compare.make_sheet(ref_c, svg_c, f"fitted (ink-centred) ssim {pl['ssim']:.3f} iou {pl['iou']:.3f}", zoom=12).save(sheet)
    return dict(icon=icon, bg=bg, ink=INK[theme], fitted=pl, alignment_basis='ink-centred/fitted (origin derived from the compared crop)', aligned=al, **rec)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--ref', help='p8 reference tree (MANIFEST.md, crops/, full/); default $D7_REF or .state/p8/ref found upward')
    ap.add_argument('--only')
    ap.add_argument('--out', default=str(OUT))
    ap.add_argument('--no-sheets', action='store_true')
    a = ap.parse_args(argv)
    global REF, _manifest
    if a.ref:
        REF, _manifest = Path(a.ref), None
    only = set(SPECS) if a.only is None else {t.strip() for t in a.only.split(',')}
    if unknown := only - SPECS.keys():
        ap.error(f"unknown --only target(s): {', '.join(map(repr, sorted(unknown)))}")
    if set(G) != set(SPECS):
        ap.error('SPECS and the drawn glyphs differ')
    try:
        manifest()
    except (OSError, ValueError) as e:
        ap.error(f'manifest: {e}')
    outdir = Path(a.out)
    results = []
    with tempfile.TemporaryDirectory() as t:
        for icon, names in SPECS.items():
            if icon not in only:
                continue
            for name in names:
                for theme in THEMES:
                    try:
                        results.append(run_one(icon, name, theme, outdir, Path(t), sheets=not a.no_sheets))
                    except Exception as e:   # keep the good measurements but fail the run
                        results.append(dict(icon=icon, name=name, theme=theme, error=str(e)))
    measured = [r for r in results if 'error' not in r]
    errors = len(results) - len(measured)
    covered = {r['icon'] for r in measured}
    for icon in only - covered:
        errors += 1
        print('ERROR: no measurement for', icon, file=sys.stderr)
    if not a.no_sheets or measured:
        outdir.mkdir(parents=True, exist_ok=True)
        (outdir / 'd7_results.json').write_text(json.dumps(results, indent=1))
    print(f"{'icon':20s} {'crop':10s} th | fitted ssim iou | aligned ssim iou dE | size_ratio offset")
    for r in results:
        if 'error' in r:
            print(r['icon'], r['theme'], r['name'], 'ERROR', r['error'], file=sys.stderr)
            continue
        A, P = r['aligned'], r['fitted']
        m = A['metrics']
        print(f"{r['icon']:20s} {r['name']:10s} {r['theme'][0]}  | {P['ssim']:.3f} {P['iou']:.3f} | {m['ssim']:.3f} {m['iou']:.3f} "
              f"{m['delta_e_ink'] if m['delta_e_ink'] is not None else -1:5.1f} | {A['ink_size_ratio']} {A['ink_offset_px']}")
    print(f'{len(only)} targets, {len(measured)} measurements, {errors} errors')
    return 0 if measured and not errors else 1


if __name__ == '__main__':
    raise SystemExit(main())
