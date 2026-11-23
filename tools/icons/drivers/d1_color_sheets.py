#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Side-by-side evidence sheets for the d1 colour correction: reference | before (36a0bf7 theme) | after (this tree's theme).

  d1_color_sheets.py OUT_DIR --before-root DIR     DIR = a checkout (git archive) of the pre-correction tree (icons/clean + tools)
Sheets are written outside Git (the references are screenshots that must not enter the repository).
"""
import argparse
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import d1_color_audit as A  # noqa: E402

ZOOM = {16: 8, 32: 5, 48: 4, 96: 2, 256: 1, 344: 1}
BG = {'dark': (0x19, 0x19, 0x19), 'light': (255, 255, 255)}


def theme_png(theme_dir, scheme, name, P):
    svg = A.shipped_svg(theme_dir, scheme, name, P)
    im = A.render.render_svg(svg, P)
    base = Image.new('RGBA', im.size, BG[scheme] + (255,))
    return Image.alpha_composite(base, im).convert('RGB')


def vm_png(icon, scheme, P):
    for r in A.vm_refs({icon}):
        if r['scheme'] == scheme and r['scale'] == 100:
            with Image.open(r['path']) as im:
                rgb = np.array(im.convert('RGB'))
            c = A.crop_ink(rgb, tuple(int(v) for v in rgb[0, 0]))
            if c and A.phys_from_ink(c[0].shape[1]) == P:
                return Image.open(r['path']).convert('RGB')
    return None


def label(im, text, h=16):
    out = Image.new('RGB', (max(im.width, 8 * len(text) + 6), im.height + h), (60, 60, 60))
    out.paste(im, (0, h))
    ImageDraw.Draw(out).text((3, 2), text, fill=(255, 255, 255))
    return out


def fit(im, P, scheme):
    """center the icon on a fixed canvas of the same size as a 232x184-style capture so columns line up"""
    z = ZOOM.get(P, 1)
    return im.resize((im.width * z, im.height * z), Image.NEAREST)


def hstack(images, gap=6, bg=(40, 40, 40)):
    w = sum(i.width for i in images) + gap * (len(images) + 1)
    h = max(i.height for i in images) + 2 * gap
    out = Image.new('RGB', (w, h), bg)
    x = gap
    for i in images:
        out.paste(i, (x, gap))
        x += i.width + gap
    return out


def vstack(images, gap=6, bg=(40, 40, 40)):
    w = max(i.width for i in images) + 2 * gap
    h = sum(i.height for i in images) + gap * (len(images) + 1)
    out = Image.new('RGB', (w, h), bg)
    y = gap
    for i in images:
        out.paste(i, (gap, y))
        y += i.height + gap
    return out


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('out')
    ap.add_argument('--before-root', required=True)
    a = ap.parse_args(argv)
    out_dir = Path(a.out)
    out_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='d1sheets-') as tmp:
        after = A.shipped_theme(tmp + '/after')
        before = A.shipped_theme(tmp + '/before', Path(a.before_root) / 'icons' / 'clean')
        written = []
        # 1. plain folder, 16/32/48/256, both schemes: reference | before | after (columns = sizes)
        for scheme in ('dark', 'light'):
            cols = []
            for P in (16, 32, 48, 256):
                ref = vm_png('folder', scheme, P) or (vm_png('folder', scheme, 32) if P == 32 else None)
                if ref is None and P == 32 and scheme == 'light':
                    ref = None
                col = []
                for title, img in (('VM ref', ref), ('before 36a0bf7', theme_png(before, scheme, 'folder', P)), ('after', theme_png(after, scheme, 'folder', P))):
                    if img is None:
                        img = Image.new('RGB', (40, 30), (90, 30, 30))
                        title += ' (no crop)'
                    col.append(label(fit(img, P, scheme), '%s %dpx' % (title, P)))
                cols.append(vstack(col, bg=BG[scheme]))
            sheet = hstack(cols, bg=BG[scheme])
            p = out_dir / ('folder-%s-16-32-48-256.png' % scheme)
            sheet.save(p)
            written.append(p)
        # 2. the user's picture: reference | before | after at its own scale
        user = Image.open(A.USER_REF).convert('RGB')
        for scheme_theme in ('dark',):
            imgs = [label(user, 'user reference'), label(theme_png(before, 'dark', 'folder', 344).resize(user.size), 'before 36a0bf7'),
                    label(theme_png(after, 'dark', 'folder', 344).resize(user.size), 'after')]
            # ours is on #191919 in theme_png: re-composite on the picture's #282828 so the three panels share a background
            for i, nm in ((1, 'before 36a0bf7'), (2, 'after')):
                src = A.render.render_svg(A.shipped_svg(before if i == 1 else after, 'dark', 'folder', 344), 344)
                base = Image.new('RGBA', src.size, A.BG['user'] + (255,))
                comp = Image.alpha_composite(base, src).convert('RGB')
                canvas = Image.new('RGB', user.size, A.BG['user'])
                canvas.paste(comp, ((user.width - comp.width) // 2 + 0, (user.height - comp.height) // 2 - 0))
                imgs[i] = label(canvas, nm)
            p = out_dir / 'folder-user-reference.png'
            hstack(imgs, bg=A.BG['user']).save(p)
            written.append(p)
        # 3. the family: after, 48 and 256, both schemes (plain folder reference first)
        names = ['folder', 'folder-open', 'folder-hidden', 'folder-zip', 'folder-with-items', 'favorites', 'folder-contacts',
                 'folder-saved-games', 'folder-links', 'folder-searches', 'shared-folder', 'desktop', 'downloads', 'documents',
                 'pictures', 'music', 'videos']
        for scheme in ('dark', 'light'):
            rows = []
            for n in names:
                cells = []
                for P in (48, 256):
                    ref = vm_png(n if n not in ('folder-open', 'shared-folder') else 'folder', scheme, P)
                    cells.append(label(fit(ref, P, scheme) if ref else Image.new('RGB', (40, 30), (90, 30, 30)), 'ref %s %d' % (n, P)))
                    cells.append(label(fit(theme_png(before, scheme, n, P), P, scheme), 'before'))
                    cells.append(label(fit(theme_png(after, scheme, n, P), P, scheme), 'after'))
                rows.append(hstack(cells, bg=BG[scheme]))
            p = out_dir / ('family-%s.png' % scheme)
            vstack(rows, bg=BG[scheme]).save(p)
            written.append(p)
    for p in written:
        print(p)
    return 0


if __name__ == '__main__':
    sys.exit(main())
