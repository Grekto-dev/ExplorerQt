#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d1: derive the per-folder colour styles (numbers) by sampling the 256 px reference crops; writes d1_styles.json.

Only colour numbers are produced (plane fits and single-pixel samples). Shapes are drawn by hand in d1_draw.py.
"""
import json
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
from d1_measure import REF, load, robust_plane  # noqa: E402

CROPS = {
    'folder': 'folders-dark-300-xl/shell_folder_empty_at_256.png',
    'desktop': 'home-dark-300-xl/shell_home_area-de-trabalho_at_256.png',
    'downloads': 'home-dark-300-xl/shell_home_downloads_at_256.png',
    'documents': 'home-dark-300-xl/shell_home_documentos_at_256.png',
    'pictures': 'home-dark-300-xl/shell_home_imagens_at_256.png',
    'music': 'home-dark-300-xl/shell_home_musicas_at_256.png',
    'videos': 'home-dark-300-xl/shell_home_videos_at_256.png',
}


def hexc(v):
    return '#%02X%02X%02X' % tuple(int(round(min(255, max(0, x)))) for x in v)


def style(path):
    a = load(path)
    ys, xs = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    xi, yi = xs - 4, ys - 4
    front = (xi >= 10) & (xi <= 212) & (yi >= 46) & (yi <= 166)
    pl = robust_plane(a, front, tol=7)
    ev = lambda x, y: [p[0] + p[1] * x + p[2] * y for p in pl]
    g = np.array([[p[1], p[2]] for p in pl])          # per-channel gradient (3x2)
    k = np.argmax(np.abs(g).sum(1))
    d = g[k] / np.linalg.norm(g[k])                  # unit direction of the dominant channel
    p_tl, p_br = np.array([0.0, 28.0]), np.array([224.0, 176.0])
    t0, t1 = float(p_tl @ d), float(p_br @ d)
    p1 = p_tl - d * 0.0                               # start on the line through the top-left corner
    L = t1 - t0
    p2 = p1 + d * L
    col = lambda x, y: [int(v) for v in a[y + 4, x + 4]]
    out = {
        'grad': {'x1': round(float(p1[0]), 1), 'y1': round(float(p1[1]), 1), 'x2': round(float(p2[0]), 1), 'y2': round(float(p2[1]), 1),
                 'c0': hexc(ev(*p_tl)), 'c1': hexc(ev(*p_br)), 'inlier': round(float(np.mean([p[3] for p in pl])), 3)},
        'tab_left': hexc(col(4, 8)), 'tab_mid': hexc(col(80, 6)), 'rim': hexc(col(116, 25)), 'rim_right': hexc(col(205, 25)),
        'shade': hexc(col(40, 39)), 'shade_top': hexc(col(40, 24)),
        'band': hexc(col(116, 174)), 'band_left': hexc(col(20, 174)),
        'hi_right': hexc(col(116, 29)), 'hi_left': hexc(col(20, 41)), 'main_right_y32': hexc(col(116, 33)),
        'main_left_y45': hexc(col(20, 45)), 'hi_far': hexc(col(205, 29)), 'band_far': hexc(col(205, 174)),
    }
    return out


HAND = json.loads(Path(__file__).with_name('d1_styles_hand.json').read_text())


if __name__ == '__main__':
    res = {k: style(REF / v) for k, v in CROPS.items()}
    for k, v in HAND.items():            # hand-set overrides (non-linear gradients; samples listed in the report)
        res[k].update(v)
    Path(__file__).with_name('d1_styles.json').write_text(json.dumps(res, indent=1, sort_keys=True) + '\n')
    for k, v in res.items():
        print(k, json.dumps(v))
