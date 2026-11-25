#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d7: compares the address-bar icon AS THE APP PAINTS IT (Qt raster in a private Xephyr, native 100 %) with the VM crop.

Both images are turned into ink coverage maps (pixel luma between the local background and the measured ink luma) so that the
different surface under the icon (Windows' translucent bar vs. our flat bar) does not count; SSIM (7x7, tools/icons/compare.ssim) and
the IoU of the >0.25 coverage masks are computed with the cell aligned by the origin of each ink box (ink-centred/fitted, not a placement proof) and by the
ink bounding box (shape-only).  usage: d7_app_compare.py <capture.png> <crop name e.g. dark-thispc> [--cell X Y]
The capture is outside the repository (.state/cap-after); crops come from the reference tree of d7_compare (D7_REF / .state/p8/ref found upward)
after the SHA check of d7_compare.load_crop.
"""
import sys
from pathlib import Path
import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent)); sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import compare  # noqa: E402
import d7_compare as C  # noqa: E402


def luma(a):
    return 0.2126 * a[..., 0] + 0.7152 * a[..., 1] + 0.0722 * a[..., 2]


def coverage(rgb, bg, ink):
    a = np.asarray(rgb.convert('RGB'), dtype=float)
    l, lb, li = luma(a), luma(np.array(bg, float)), luma(np.array(ink, float))
    return np.clip((l - lb) / (li - lb), 0, 1)


def ink_origin(cov, thr=0.25):
    ys, xs = np.where(cov > thr)
    return xs.min(), ys.min(), xs.max(), ys.max()


def score(cr, ca, shift=(0, 0)):
    ca = np.roll(np.roll(ca, shift[1], 0), shift[0], 1)
    img = lambda c: Image.fromarray((c * 255).astype('uint8')).convert('RGB')
    s = compare.ssim(img(cr), img(ca))[0]
    mr, ma = cr > 0.25, ca > 0.25
    return round(float(s), 4), round(float((mr & ma).sum() / max(1, (mr | ma).sum())), 4)


def main():
    cap, name = sys.argv[1], sys.argv[2]
    theme, short = name.split('-', 1)
    crop, rec = C.load_crop(theme, short)
    ink = tuple(int(C.INK[theme][i:i + 2], 16) for i in (1, 3, 5))
    ref = coverage(crop, crop.getpixel((2, 18)), ink)
    shot = Image.open(cap).convert('RGB')
    bgp = shot.getpixel((221, 38))                  # bar surface under the icon cell
    arr = np.asarray(shot, dtype=float)[:, 207:236]
    lumap = luma(arr)
    # the app's ink is the theme text colour, Windows' is its own grey: each is normalised by ITS strongest pixel in the cell
    ours_ink = arr.reshape(-1, 3)[np.argmax(np.abs(lumap - luma(np.array(bgp, float))).reshape(-1))]
    cov_all = coverage(shot, bgp, ours_ink)
    cov_all[:, :207] = 0; cov_all[:, 236:] = 0      # the icon cell only, before the first chevron / text
    region = cov_all[:, 203:240]
    x0, y0, x1, y1 = ink_origin(region)
    x0 += 203; x1 += 203
    # our crop: put OUR ink box's top-left where the reference's is (ink-centred/fitted: the origin of each ink box)
    rx0, ry0, rx1, ry1 = ink_origin(ref[:, :40])
    ours = np.zeros_like(ref)
    h, w = ref.shape
    for y in range(h):
        for x in range(w):
            sx, sy = x - rx0 + x0, y - ry0 + y0
            if 0 <= sy < cov_all.shape[0] and 0 <= sx < cov_all.shape[1] and sx < 240:
                ours[y, x] = cov_all[sy, sx]
    s, i = score(ref[:, :40], ours[:, :40])
    print(f'{Path(cap).name:34s} vs {name:14s} ink box ref {rx1-rx0+1}x{ry1-ry0+1} app {x1-x0+1}x{y1-y0+1}  SSIM {s:.3f}  IoU {i:.3f}  (crop sha {rec["crop_sha256"][:12]})')


if __name__ == '__main__':
    main()
