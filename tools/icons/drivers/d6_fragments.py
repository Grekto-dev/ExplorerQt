#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d6: writes icons/clean/fragments/d6.{mapping,provenance}.json for the F6 SVGs in icons/clean/svg/.

The provenance needs the sha256 of the main reference crop (read from .state/p7/ref/inventory.pass2.json; the
screenshots never enter the repository).  Re-run only on a machine that has the references.
"""
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[2]
sys.path.insert(0, str(HERE))
import d6_build_svgs as B  # noqa: E402
import d6_compare as C  # noqa: E402

FRAG = REPO / 'icons' / 'clean' / 'fragments'
DATE = '2026-11-21'
INK = ('#555555', '#E0DFDF')   # measured ink of the menu/command-bar glyphs (light, dark)
FILL = {'radio-bullet': ('#606060', '#CFCFCF'), 'menu-check': ('#606060', '#ABABAB'), 'menu-chevron-right': ('#7F7F7F', '#BCBCBC')}
NEW = {'open-in-new-tab', 'show-more-options', 'pin-to-quick-access', 'terminal', 'send-to-phone', 'open-file-location',
       'add-to-favorites', 'ai-actions', 'set-as-wallpaper', 'rotate-right', 'rotate-left', 'group-by',
       'view-extra-large-icons', 'view-compact', 'show-item-checkboxes', 'show-file-extensions', 'show-hidden-items',
       'settings', 'menu-chevron-right', 'menu-check', 'menu-view-details', 'menu-view-large-icons', 'recycle-restore-all',
       'recycle-restore-selected', 'eject', 'recycle-empty', 'dialog-warning', 'dialog-file-delete'}
ALIASES = {'pin-to-quick-access': ['pin-to-start']}
STATUS = {'dialog-warning', 'dialog-file-delete'}
TRADEMARK = {
    'terminal': 'Windows Terminal mark omitted, including its three-segment title strip; original console with a continuous rim and generic >_ prompt',
}
EXTRA = {
    'send-to-phone': 'light theme outline #636363, dark theme #8BD3E4 (cyan, not the accent)',
    'pin-to-quick-access': 'pin-to-start is an alias for the same drawn art, not an action alias or a claim of pixel-identical captures',
    'terminal': 'original fixed palette: face #252F36, continuous rim #AAB6BF, prompt #F5F3EA, cursor #8DE1B8',
    'dialog-warning': 'triangle gradient #FFCA00..#FFB900, mark #000000; 28x28 ink on a 32 viewBox; mask-free',
    'dialog-file-delete': 'sheet #FAFAFA, shadow edge #686764, outline #C8C7C6, fold #EAE9E9, cross #E0572B; 32x36 ink on a 36 viewBox',
    'menu-chevron-right': 'menu chevron is 6x10 px (the breadcrumb chevron of d4 is 4.7x8): different art per context',
    'recycle-empty': 'lid y=2.5 spans the full 16 px; measured separately from d4 delete (lid y=3, 15.3 wide)',
    'menu-view-details': 'same art as the d4 `view` glyph (4 lines, 16x10); kept as its own name to avoid colliding with the status bar view-details of d5',
    'menu-view-large-icons': 'Visualizar menu glyph (monitor with a base line); the d5 status bar glyph has the same name without the menu- prefix',
    'menu-check': 'selection tick of the menus (Mostrar); not the checkbox tick of d5',
}


def verified_refs(name):
    refs = []
    for rid, theme in C.SPECS[name]:
        inv = C.find(rid, theme)
        _, box = C.read_capture(name, inv)
        refs.append((inv, box))
    return refs


def main():
    maps, provs = [], []
    for name, (w, h, body, kind, size) in B.G.items():
        two = kind in ('two', 'phone')
        fl, fd = FILL.get(name, INK)
        e = {'name': name, 'file': name + '.svg', 'sizes': [], 'colored': kind != 'mono'}
        if kind in ('mono', 'two', 'phone'):
            e.update(fill_light=fl, fill_dark=fd)
        if name in NEW:
            e.update(new=True, family='F6', category='status' if name in STATUS else 'action')
            if name in STATUS:
                e['context'] = 'status'
        e['aliases'] = ALIASES.get(name, [])
        maps.append(e)
        refs = verified_refs(name)
        by_theme = {theme: [(inv, box) for inv, box in refs if inv['theme'] == theme] for theme in ('light', 'dark')}
        notes = {'viewBox': '0 0 %d %d' % (size, size), 'ink_box_px': '%gx%g' % (w, h), 'stroke_px': 1 if kind != 'fixed' else 'n/a',
                 'kind': {'two': 'ink + accent', 'mono': 'ink only', 'phone': 'two-theme single colour', 'fixed': 'fixed colours'}[kind]}
        if kind in ('mono', 'two'):
            notes['measured_ink_dark'] = fd
            notes['measured_ink_light' if by_theme['light'] else 'ink_light'] = fl
        if two and kind == 'two':
            notes['accent_light'], notes['accent_dark'] = B.ACC_L, B.ACC_D
        if name in TRADEMARK:
            notes['trademark_omitted'] = TRADEMARK[name]
        if name in EXTRA:
            notes['note'] = EXTRA[name]
        variants = [(name, 'light'), (name + '.dark', 'dark')] if two else [(name, 'dark')]
        for sid, theme in variants:
            derived = theme == 'light' and not by_theme[theme] and name in C.DERIVED_LIGHT
            source = 'dark' if derived else theme
            if not by_theme[source]:
                raise ValueError(f'{sid}: no {source} primary reference')
            primary, box = by_theme[source][0]
            uids = list(dict.fromkeys([primary['uid'], *(inv['uid'] for inv, _ in refs)]))
            info = dict(notes, primary_ref_uid=primary['uid'], reference_theme=source)
            if box is not None:
                info['primary_ref_box_in_crop'] = box
            if two:
                info['variant_theme'] = theme
            if derived:
                info['derived_from_theme'] = source
            provs.append({'id': sid, 'family': 'F6', 'ref_sha256': primary['sha256'], 'refs': uids,
                          'method': 'hand-drawn', 'author': 'p7-d6', 'date': DATE,
                          'notes': json.dumps(info, sort_keys=True)})
    (FRAG / 'd6.mapping.json').write_text(json.dumps(maps, indent=1) + '\n')
    (FRAG / 'd6.provenance.json').write_text(json.dumps(provs, indent=1) + '\n')
    print(len(maps), 'mapping entries,', len(provs), 'provenance entries')


if __name__ == '__main__':
    main()
