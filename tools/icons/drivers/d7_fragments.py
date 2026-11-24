#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d7: writes icons/clean/fragments/d7.{mapping,provenance}.json for the address-bar silhouettes (family F5, navigation).

The provenance binds every id to the SHA-256 of the actual 100 % crop (and of its full frame), both read from
.state/p8/ref/MANIFEST.md through d7_compare.load_crop, which also checks that the crop is the full frame's sub-image.
The mapping and provenance of the whole theme are then rebuilt ONLY by tools/icons/merge_fragments.py.
Re-run only on a machine that has the references (they never enter the repository).
"""
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE))
import d7_build_svgs as B  # noqa: E402
import d7_compare as C  # noqa: E402

FRAG = REPO / 'icons' / 'clean' / 'fragments'
DATE = '2026-11-23'
FILL = (C.INK['light'].upper(), C.INK['dark'].upper())   # (light, dark) measured peak ink of the strokes
TITLES = {'addressbar-home': 'Inicio (house)', 'addressbar-gallery': 'Galeria (picture frame)',
          'addressbar-computer': 'monitor: every other root (Este Computador, drives, CD, libraries, Lixeira, folders)',
          'addressbar-network': 'Rede (globe with a small solid monitor)'}
# measured stroke coverage (px at 100 %): columns/rows of the crops, see docs/fidelity/icons-clean-d7.md
STROKE = {'addressbar-home': '1.13 (wall 0.87+0.25, door top 0.91+0.22)', 'addressbar-gallery': '1.38 (frames), ~1.17 (diagonal mountain)',
          'addressbar-computer': '1.25-1.28 (side 0.36+0.92, top 1.0+0.25)', 'addressbar-network': '~1.1-1.2 (circle), ~0.86 (grid lines)'}
INK_BOX = {'addressbar-home': '14x15', 'addressbar-gallery': '16x16', 'addressbar-computer': '16x15', 'addressbar-network': '16x16'}
OMITTED = {
    'addressbar-computer': ('OneDrive "Iniciar backup" cloud (coloured logo) that Windows shows for Desktop/Documents/Pictures/Music/Videos '
                            'and their sub-folders is NOT drawn (brand mark; no crop was cut); those roots use this monitor. '
                            'No Windows logo, browser or Microsoft mark appears in any glyph.'),
}


def main():
    maps, provs = [], []
    for name in B.G:
        names = C.SPECS[name]
        recs = {}
        for n in names:
            for theme in C.THEMES:
                crop, rec = C.load_crop(theme, n)
                recs[(theme, n)] = rec
        primary = recs[('dark', names[0])]
        light = recs[('light', names[0])]
        shas = {}
        for rec in recs.values():
            shas.setdefault(rec['crop_sha256'], rec['uid'])
        refs = [primary['uid'], light['uid']] + [u for u in shas.values() if u not in (primary['uid'], light['uid'])]
        notes = {'viewBox': '0 0 16 16', 'cell_origin_in_crop_px': list(C.CELL), 'ink_box_px': INK_BOX[name], 'kind': 'ink only (currentColor)',
                 'stroke_px': STROKE[name], 'measured_ink_dark': FILL[1], 'measured_ink_light': FILL[0],
                 'primary_ref_uid': primary['uid'], 'reference_theme': 'dark', 'light_ref_uid': light['uid'],
                 'full_frame_dark': [primary['full_file'], primary['full_sha256']], 'full_frame_light': [light['full_file'], light['full_sha256']],
                 'crop_box_in_full': primary['crop_box_in_full'], 'scale': '100 % only (the -x8 files are nearest-neighbour enlargements, not an independent scale)',
                 'shows': TITLES[name], 'distinct_crop_sha256': len(shas), 'crops_compared': len(recs)}
        if name in OMITTED:
            notes['trademark_omitted'] = OMITTED[name]
        maps.append({'name': name, 'file': name + '.svg', 'sizes': [], 'colored': False, 'fill_light': FILL[0], 'fill_dark': FILL[1],
                     'new': True, 'family': 'F5', 'category': 'action', 'context': 'actions', 'aliases': []})
        provs.append({'id': name, 'family': 'F5', 'ref_sha256': primary['crop_sha256'], 'refs': refs, 'method': 'hand-drawn',
                      'author': 'p8-addricon', 'date': DATE, 'notes': json.dumps(notes, sort_keys=True)})
    (FRAG / 'd7.mapping.json').write_text(json.dumps(maps, indent=1) + '\n')
    (FRAG / 'd7.provenance.json').write_text(json.dumps(provs, indent=1) + '\n')
    print(len(maps), 'mapping entries,', len(provs), 'provenance entries')


if __name__ == '__main__':
    main()
