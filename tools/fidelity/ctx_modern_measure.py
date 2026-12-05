#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Measure OUR rendering of the modern context menu icon row and print it next to the reference numbers.

Input: the PNGs written by tests/chrome/tst_ctxiconrow.cpp when CTXROW_SHOTS=<dir> is set
(ctxrow-light.png, ctxrow-dark.png = QMenu::grab at DPR 1 of a five-button file menu; ctxrow-<theme>-hover-cut.png = the same with
the pointer on Recortar). The reference is docs/fidelity/context-menu-modern-measurements.json (numbers only; no Windows image is read).
Output: a markdown table, the "Ours (rendered)" column of docs/fidelity/context-menu-modern-reference.md.

    CTXROW_SHOTS=/tmp/shots .state/w31-run.sh '^explorer-chrome-ctxrow$'
    python3 tools/fidelity/ctx_modern_measure.py /tmp/shots
"""
import json
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
REF = os.path.join(HERE, "..", "..", "docs", "fidelity", "context-menu-modern-measurements.json")


def near(a, b, tol=2):
    return all(abs(int(x) - int(y)) <= tol for x, y in zip(a[:3], b[:3]))


def hexrgb(s):
    s = s.split("..")[0]
    return tuple(int(s[i:i + 2], 16) for i in (1, 3, 5))


def runs(values):
    out = []
    for v in values:
        if out and v - out[-1][1] <= 1:
            out[-1][1] = v
        else:
            out.append([v, v])
    return out


def measure(shots, theme, ref):
    rest = Image.open(os.path.join(shots, f"ctxrow-{theme}.png")).convert("RGBA")
    hover_path = os.path.join(shots, f"ctxrow-{theme}-hover-cut.png")
    hover = Image.open(hover_path).convert("RGBA") if os.path.exists(hover_path) else None
    col = ref["txt_downward_reference"]["colors"][theme]
    w, h = rest.size
    px = rest.load()
    out = {"size": (w, h), "border": "#%02x%02x%02x" % px[w // 2, 0][:3],
           "corner": " ".join("#%02x%02x%02x/%d" % (px[i, i][:3] + (px[i, i][3],)) for i in range(4))}
    out["surface"] = "#%02x%02x%02x" % px[w - 12, 200][:3]
    div = hexrgb(col["divider"])
    out["h_dividers"] = [y for y in range(1, h - 1) if sum(near(px[x, y], div) for x in range(20, w - 20)) > 0.9 * (w - 40)]
    vdiv = hexrgb(col["vertical_divider"])
    xs = [x for x in range(1, w - 1) if sum(near(px[x, y], vdiv) for y in range(12, 48)) >= 33]
    out["v_dividers_x"] = xs
    if xs:
        x = xs[0]
        ys = [y for y in range(1, 58) if near(px[x, y], vdiv)]   # the closing horizontal divider (y 59) is another run
        out["v_divider_y"] = (min(ys), max(ys))
    if hover:
        hp = hover.load()
        plate = hexrgb(col["hover_button_plate"])
        pts = [(x, y) for y in range(1, 59) for x in range(1, w - 1) if near(hp[x, y], plate, 1) and not near(px[x, y], plate, 1)]
        if pts:
            out["plate_cut"] = (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts))
    # ink of glyph (rows 9..32) and label (rows 36..55) per cell, against the surface
    surface = px[w - 12, 100]
    cells = []
    for x0, x1 in zip([2] + [v + 1 for v in xs], xs + [w - 2]):
        def ink(y0, y1):
            pts = [(x, y) for y in range(y0, y1) for x in range(x0, x1) if not near(px[x, y], surface, 24)]
            return (min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)) if pts else None
        cells.append({"cell": (x0, x1), "glyph": ink(9, 33), "label": ink(36, 56)})
    out["cells"] = cells
    return out


def main():
    shots = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("CTXROW_SHOTS", "")
    if not shots or not os.path.isdir(shots):
        print(__doc__)
        return 2
    ref = json.load(open(REF))
    r = ref["txt_downward_reference"]
    print("| Measure | Windows (measured) | Ours (rendered) |")
    print("|---|---|---|")
    for theme in ("dark", "light"):
        m = measure(shots, theme, ref)
        c = r["colors"][theme]
        print(f"| {theme}: box width | {r['size'][0]} | {m['size'][0]} |")
        print(f"| {theme}: border / surface | {c['border']} / {c['surface']} | {m['border']} / {m['surface']} |")
        print(f"| {theme}: corner pixels (0,0)..(3,3) (rounded: the outer ones are not the border colour) | rounded, radius 8 | {m['corner']} |")
        print(f"| {theme}: horizontal dividers y (first 3) | {r['dividers_y_rel'][:1]} (under the icon row) | {m['h_dividers'][:3]} |")
        print(f"| {theme}: vertical dividers x | {r['icon_row']['vertical_dividers_x_rel']} | {m['v_dividers_x']} |")
        print(f"| {theme}: vertical divider y | {tuple(r['icon_row']['vertical_dividers_y_rel'])} | {m.get('v_divider_y')} |")
        print(f"| {theme}: hover plate of Recortar x0,y0,x1,y1 | {tuple(r['icon_row']['plate_hover_bbox_rel']['cut'])} | {m.get('plate_cut')} |")
        for name, cell in zip(r["icon_row"]["buttons"], m["cells"]):
            print(f"| {theme}: {name} glyph / label ink | glyph y {tuple(r['icon_row']['icon_glyph_band_y_rel'])}, label y {tuple(r['icon_row']['label_band_y_rel'])} | glyph {cell['glyph']}, label {cell['label']} |")
    return 0


if __name__ == "__main__":
    sys.exit(main())
