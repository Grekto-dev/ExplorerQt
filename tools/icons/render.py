#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Render an SVG to PNG at the standard icon sizes with rsvg-convert + PIL (no Qt, no network).

  render.py icon.svg                       -> icon-16.png ... icon-256.png next to --out-dir
  render.py icon.svg --sizes 16,32 --bg '#FFFFFF' --out-dir /tmp/x [--ink '#202020'] [--sheet sheet.png]

`currentColor` and the {{ink}} token are replaced by --ink (default #202020) before rendering.  The background is
transparent unless --bg is given.  Non-square viewBoxes are fitted (aspect preserved) and centred in an NxN canvas.
"""
import argparse
import io
import re
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image

SIZES = (16, 20, 24, 32, 48, 64, 96, 128, 256)
DEFAULT_INK = '#202020'


class RenderError(RuntimeError):
    pass


def parse_color(value, default_alpha=255):
    v = value.strip().lstrip('#')
    if len(v) == 3:
        v = ''.join(c * 2 for c in v)
    if len(v) == 6:
        v += f'{default_alpha:02x}'
    if len(v) != 8 or not re.fullmatch(r'[0-9a-fA-F]{8}', v):
        raise ValueError(f'bad colour {value!r}')
    return tuple(int(v[i:i + 2], 16) for i in (0, 2, 4, 6))


def substitute_ink(svg_text, ink=DEFAULT_INK):
    return svg_text.replace('currentColor', ink).replace('{{ink}}', ink)


def rsvg_binary():
    exe = shutil.which('rsvg-convert')
    if not exe:
        raise RenderError('rsvg-convert not found in PATH')
    return exe


def render_svg(svg, size, bg=None, ink=DEFAULT_INK):
    """svg: path, str or bytes of an SVG.  Returns an RGBA PIL image of exactly size x size (size int or (w, h))."""
    if isinstance(svg, Path) or (isinstance(svg, str) and '<svg' not in svg):
        svg = Path(svg).read_bytes()
    if isinstance(svg, bytes):
        svg = svg.decode('utf-8')
    w, h = (size, size) if isinstance(size, int) else size
    data = substitute_ink(svg, ink).encode('utf-8')
    proc = subprocess.run([rsvg_binary(), '-f', 'png', '-w', str(w), '-h', str(h), '--keep-aspect-ratio', '-'],
                          input=data, capture_output=True, timeout=60)
    if proc.returncode != 0:
        raise RenderError(f'rsvg-convert failed: {proc.stderr.decode("utf-8", "replace").strip()}')
    img = Image.open(io.BytesIO(proc.stdout)).convert('RGBA')
    if img.size != (w, h):   # fitted with preserved aspect: centre it
        canvas = Image.new('RGBA', (w, h), (0, 0, 0, 0))
        canvas.paste(img, ((w - img.width) // 2, (h - img.height) // 2))
        img = canvas
    if bg is not None:
        base = Image.new('RGBA', img.size, parse_color(bg) if isinstance(bg, str) else tuple(bg))
        img = Image.alpha_composite(base, img)
    return img


def contact_sheet(images, gap=8, bg=(255, 255, 255, 255)):
    """Place the rendered sizes side by side, bottom aligned."""
    width = sum(i.width for i in images) + gap * (len(images) + 1)
    height = max(i.height for i in images) + 2 * gap
    sheet = Image.new('RGBA', (width, height), bg)
    x = gap
    for img in images:
        sheet.alpha_composite(img.convert('RGBA'), (x, height - gap - img.height))
        x += img.width + gap
    return sheet


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('svg')
    ap.add_argument('--sizes', default=','.join(map(str, SIZES)))
    ap.add_argument('--bg', default=None, help="background colour, e.g. '#FFFFFF' (default transparent)")
    ap.add_argument('--ink', default=DEFAULT_INK, help='colour for currentColor / {{ink}}')
    ap.add_argument('--out-dir', default='.')
    ap.add_argument('--prefix', default=None, help='output file prefix (default: the SVG stem)')
    ap.add_argument('--sheet', default=None, help='also write all sizes side by side to this PNG')
    args = ap.parse_args(argv)
    sizes = [int(s) for s in args.sizes.split(',') if s]
    src = Path(args.svg)
    out = Path(args.out_dir)
    out.mkdir(parents=True, exist_ok=True)
    prefix = args.prefix or src.stem
    images = []
    for s in sizes:
        img = render_svg(src, s, args.bg, args.ink)
        img.save(out / f'{prefix}-{s}.png')
        images.append(img)
        print(out / f'{prefix}-{s}.png')
    if args.sheet:
        contact_sheet(images).save(args.sheet)
        print(args.sheet)
    return 0


if __name__ == '__main__':
    try:
        sys.exit(main())
    except RenderError as exc:
        print(f'render: {exc}', file=sys.stderr)
        sys.exit(2)
