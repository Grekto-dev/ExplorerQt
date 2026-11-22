#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d1 (F1 pastas): measure colours of the 256 px folder crops by sampling (numbers only; no tracing).

Prints, for each crop, the robust linear gradient of the front panel (per channel c = c0 + gx*x + gy*y in ink
coordinates, 4 px crop padding removed), the back/tab colour, rim colour, shadow, bottom band and top highlight.
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

REF = Path('/home/pedro/win11-explorer-qt/.state/p7/ref/F1-pastas')


def load(p):
    return np.array(Image.open(p).convert('RGB')).astype(float)


def robust_plane(a, mask, iters=6, tol=10.0):
    ys, xs = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    xi, yi = xs - 4, ys - 4
    m = mask.copy()
    out = []
    for c in range(3):
        mm = m.copy()
        for _ in range(iters):
            A = np.c_[np.ones(mm.sum()), xi[mm], yi[mm]]
            co = np.linalg.lstsq(A, a[:, :, c][mm], rcond=None)[0]
            pred = co[0] + co[1] * xi + co[2] * yi
            mm = m & (np.abs(pred - a[:, :, c]) < tol)
        out.append([round(float(v), 4) for v in co] + [round(float(mm.sum() / m.sum()), 3)])
    return out


def measure(path):
    a = load(path)
    ys, xs = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    xi, yi = xs - 4, ys - 4
    front = (xi >= 14) & (xi <= 208) & (yi >= 46) & (yi <= 166)
    plane = robust_plane(a, front)
    col = lambda x, y: [int(v) for v in a[y + 4, x + 4]]
    return {
        'plane_RGB(c0,gx,gy,inlier)': plane,
        'tab_x40_y8': col(40, 8), 'tab_x4_y8': col(4, 8), 'rim_x116_y25': col(116, 25), 'rim_x200_y25': col(200, 25),
        'shadow_x40_y38': col(40, 38), 'shadow_x40_y30': col(40, 30),
        'band_bottom_x116_y174': col(116, 174), 'band_bottom_x20_y174': col(20, 174),
        'hi_x116_y29': col(116, 29), 'hi_x20_y41': col(20, 41), 'hi_x200_y29': col(200, 29),
        'p0_x20_y60': col(20, 60), 'p1_x200_y160': col(200, 160), 'p2_x20_y160': col(20, 160), 'p3_x200_y60': col(200, 60),
    }


if __name__ == '__main__':
    res = {}
    for p in sys.argv[1:]:
        res[Path(p).name] = measure(p)
    print(json.dumps(res, indent=1))
