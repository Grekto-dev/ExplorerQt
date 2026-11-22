#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d5: writes icons/clean/fragments/d5.{mapping,provenance}.json for the F5 SVGs drawn by d5.

The provenance needs the sha256 of the main reference crop; it is read from .state/p7/ref/inventory.pass2.json
(the screenshots themselves never enter the repository).  Re-run only on a machine that has the references.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
FRAG = ROOT / 'icons' / 'clean' / 'fragments'
sys.path.insert(0, str(Path(__file__).resolve().parent))
import d5_compare as dc  # noqa: E402

DATE = '2026-11-21'
# name: (family, new?, colored, fill_light, fill_dark, aliases, notes)
ICONS = {
    'minimize': ('F5', False, False, '#000000', '#FFFFFF', [], dict(
        geometry='rect 10x1 at the cell (3,8); caption glyph 10x10 px cell, 100 %, hard edges (no antialias)',
        measured_ink='pure #000000 (light) / #FFFFFF (dark)',
        hover_pressed_bg='light: normal over mica (224,212,237) -> hover (215,204,228) pressed (219,207,231) = black overlay ~4 % / ~2 %; '
                         'dark: (0,13,22) -> hover (15,27,36) pressed (11,23,32) = white overlay ~6 % / ~4.3 %',
        note='hover/pressed backgrounds belong to the app theme, only the glyph is drawn')),
    'maximize': ('F5', False, False, '#000000', '#FFFFFF', [], dict(
        geometry='rounded square 10x10, stroke 1.06 (outer edge on the pixel grid), corner radius 0.9 on the centre line',
        measured_ink='#000000 / #FFFFFF', note='light-capture file names -max-/-norm- are swapped; extra.mode used')),
    'restore': ('F5', False, False, '#000000', '#FFFFFF', [], dict(
        geometry='front rounded square 8x8 + back square 8x8 offset (+2,-2) clipped by the front square grown by 0.94 px (evenodd clipPath); stroke 1.06, r 0.88',
        measured_ink='#000000 / #FFFFFF')),
    'close': ('F5', False, False, '#000000', '#FFFFFF', [], dict(
        geometry='two diagonals corner to corner of the 10x10 cell (3.18..12.82), stroke 1.0, butt caps',
        measured_ink='#000000 / #FFFFFF (peak coverage 0.9 on the diagonal: pixels 22,22,24 on mica light)',
        hover_pressed_bg='close: hover #C42B1C (196,43,28) light and dark, glyph (250,238,237); pressed light #C63D30 (198,61,48), dark #AF281A (175,40,26), glyph (248,238,237)')),
    'search': ('F5', False, False, '#2A2A2A', '#FBFBFB', [], dict(
        geometry='lens circle r 3.76 (stroke 0.8) + handle 45 deg to (13.2,13.2); ink box 12x12 at 100 %',
        measured_ink='fitted: #2A2A2A light (stroke 0.77), #FBFBFB dark (fitted stroke 1.03: light-on-dark gamma thickening, not reproduced: single currentColor svg uses 0.8)')),
    'search-clear': ('F5', False, False, '#585858', '#C9C9C9', [], dict(
        geometry='x of 9x9 px ink box, stroke 0.8, half-extent 3.95',
        measured_ink='fitted: #585858 light (stroke 0.8), #C9C9C9 dark (fitted stroke 1.16)')),
    'check': ('F5', False, False, None, None, [], dict(
        geometry='two-segment tick (6.9 x 5.2 px) centred on the 16 cell; same polyline as checkbox-checked shifted by (+1.4,+1.4); stroke 0.71',
        measured_ink='white #FFFFFF on #005FB8 inside the box; standalone colour is the theme ink (no measured standalone use)')),
    'checkbox-unchecked': ('F5', True, True, None, None, [], dict(
        geometry='13x13 box, border 1 centred (r 2.53), viewBox 0 0 13 13 (native size of the control)',
        measured_colours='border #626262, fill #F3F3F3 (identical in light and dark captures, Explorer list checkboxes); row/hover backgrounds are not part of the glyph')),
    'checkbox-checked': ('F5', True, True, None, None, [], dict(
        geometry='13x13 rounded square r 3.03 filled #005FB8 + white tick (3.3,6.68)-(5.51,8.83)-(9.88,4.5) stroke 0.71, viewBox 0 0 13 13',
        measured_colours='fill #005FB8, tick #FFFFFF (light and dark identical)')),
    'header-sort-asc': ('F5', True, False, '#303030', '#D0D0D0', [], dict(
        geometry='chevron up, 7.4 wide x 3.7 tall (stroke 0.71); fitted at 100 %',
        measured_ink='fitted #252525 light / ~#D3D3D3 dark (peak coverage assumed)',
        note='the Explorer asc and desc chevrons are NOT mirror images (asc 8x5 ink box, desc 7x4); d4 sort-asc/sort-desc kept untouched')),
    'header-sort-desc': ('F5', True, False, '#303030', '#D0D0D0', [], dict(
        geometry='chevron down, 5.2 wide x 2.6 tall (stroke 0.58, round caps); fitted at 100 %',
        measured_ink='fitted #323232 light / #C7C7C7 dark')),
    'view-details': ('F4', False, False, '#555555', '#E0DFDF', [], dict(
        geometry='4 lines 11.76 x 1 at 3 px pitch (ink box 12x10)',
        measured_ink='#555555 (light capture); dark capture is a light plate with a black glyph (renderer artefact): fill_dark is the d4 command-bar dark ink, UNMEASURED here')),
    'view-large-icons': ('F4', False, False, '#555555', '#E0DFDF', [], dict(
        geometry='frame 12x10 outline 1 (r 0.23) + base line 12x1 two px below (ink box 12x12)',
        measured_ink='#555555 (light capture); dark UNMEASURED (same plate artefact as view-details)')),
    'collapse': ('F5', False, False, '#1B1B1B', '#FFFFFF', [], dict(
        geometry='tree chevron pointing down: legs 4 x 4 px, stroke 1.55 (miter), ink box 9x6',
        measured_ink='#1B1B1B light / #FFFFFF dark (expanded node)')),
    'tree-expand': ('F5', True, False, '#8B8B8B', '#D9D9D9', [], dict(
        geometry='tree chevron pointing right: legs 4 x 4 px, stroke 1.55 (miter), ink box 6x9; collapsed node',
        measured_ink='#8B8B8B light / #D9D9D9 dark (collapsed, not hovered); d4 expand kept untouched (stroke 1.2, 8.3 tall)')),
    'pin-nav': ('F5', True, False, '#95A0A6', '#95A0A6', [], dict(
        geometry='tilted (45 deg) thumbtack: head 5.65 x 6.2, flange 7 x 1.4, needle 1.9 wide; ink box 11x11',
        measured_ink='#95A0A6 in both themes; d4 pin kept untouched')),
}
# measured crops of each icon: which SPECS (driver) it was measured against
SPEC_ICON = {n: n for n in ICONS}


def sha_and_refs(name):
    refs, main = [], None
    for s in dc.SPECS:
        if s['icon'] != name:
            continue
        inv = dc.find(s['theme'], s['ref'])
        if inv['uid'] not in refs:
            refs.append(inv['uid'])
        if main is None and s['theme'] == 'light':
            main = inv['sha256']
        if main is None:
            main = inv['sha256']
    if name == 'check':   # measured inside the checked box
        return sha_and_refs('checkbox-checked')
    return main, refs


def main():
    mapping, prov = [], []
    for name, (fam, new, colored, fl, fd, aliases, notes) in ICONS.items():
        e = dict(name=name, file=name + '.svg', sizes=[], colored=colored, family=fam, category='action', aliases=aliases)
        if fl:
            e['fill_light'], e['fill_dark'] = fl, fd
        if new:
            e['new'] = True
        mapping.append(e)
        sha, refs = sha_and_refs(name)
        prov.append(dict(id=name, family=fam, ref_sha256=sha, refs=refs, method='hand-drawn', author='p7-d5', date=DATE,
                         notes=json.dumps(dict(notes, viewBox='0 0 13 13' if name.startswith('checkbox') else '0 0 16 16',
                                               scale='100 % (1 logical px = 1 physical px), pass-2 references'), sort_keys=True)))
    (FRAG / 'd5.mapping.json').write_text(json.dumps(mapping, indent=1) + '\n')
    (FRAG / 'd5.provenance.json').write_text(json.dumps(prov, indent=1) + '\n')
    print(len(mapping), 'names written')


if __name__ == '__main__':
    main()
