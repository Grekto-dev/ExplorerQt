#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Side-by-side of the Windows 11 reference crops (.state/p5/props-20261121) and our offscreen captures.
Usage: PROPS_CAPTURE_DIR=<dir> tst_explorerproperties; compare_reference.py <capture dir> <out.png>"""
import sys
from PIL import Image
import os
REF = os.environ.get('PROPS_REFERENCE_DIR', '/home/pedro/win11-explorer-qt/.state/p5/props-20261121') + '/'
BOXES = {  # dialog window in the 1440x900 reference PNGs (measured, 1px border included)
    'folder-general': ('props-folder-general.png', (404, 297, 767, 795)),
    'folder-security': ('props-folder-security.png', (404, 297, 767, 795)),
}
cap, out = sys.argv[1], sys.argv[2]
tiles = []
for key, (name, box) in BOXES.items():
    ref = Image.open(REF + name).convert('RGB').crop(box)
    ours = Image.open(f'{cap}/ours-{key}.png').convert('RGB')
    tiles += [ref, ours]
sheet = Image.new('RGB', (sum(t.width for t in tiles) + 10 * len(tiles), max(t.height for t in tiles)), (128, 128, 128))
x = 0
for t in tiles:
    sheet.paste(t, (x, 0)); x += t.width + 10
sheet.save(out)
