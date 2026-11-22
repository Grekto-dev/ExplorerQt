#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d2: writes icons/clean/fragments/d2.{mapping,provenance}.json for the F2 SVGs in icons/clean/svg/.

The provenance needs the sha256 of the main reference crop; it is read from .state/p7/ref/inventory.json (the
screenshots themselves never enter the repository).  Re-run only on a machine that has the references.
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
REF = Path('/home/pedro/win11-explorer-qt/.state/p7/ref')
sys.path.insert(0, str(Path(__file__).resolve().parent))
from d2_compare import TARGETS  # noqa: E402

NEW = {   # names not in mapping.json: category, notes
    'file-zero': ('document', 'blank sheet shown for 0-byte files of unknown type (zero.qzx9)'),
    'file-hidden': ('document', 'hidden file: the text sheet at ~50 % opacity (hidden.txt)'),
    'file-dll': ('executable', 'sheet with two gears (.dll / .db without associated app)'),
    'file-css': ('code', 'sheet with one gear (.css in the VM)'),
    'file-config': ('document', 'sheet with a large gear in front (.ini)'),
    'file-bat': ('executable', 'window with two gears (.bat/.cmd)'),
    'file-url': ('link', 'globe with the shortcut overlay (.url)'),
    'file-ps1': ('executable', 'sheet with a slanted blue console window (.ps1)'),
    'file-msi': ('executable', 'monitor with a disc (.msi)'),
    'file-web': ('web', 'globe for .html/.svg/.xml (VM shows the default browser logo; generic globe drawn)'),
}
NOTES = {
    'file-ps1': 'generic console window with prompt (no vendor logo; trademark_omitted)',
    'file-msi': 'generic monitor + disc (no vendor logo)',
    'file-lnk-overlay': 'shortcut arrow badge drawn alone from the tile region of the .lnk captures (fit-only comparison)',
    'audio': 'media-player logo simplified: plain play button on a gradient ring (trademark_omitted)',
    'video': 'identical to audio (the VM shows the same media glyph; trademark_omitted)',
    'image': 'photo-viewer logo simplified: blue tile with mountain and sun (trademark_omitted)',
    'pdf': 'red PDF band; letters drawn as strokes, no vendor logo (trademark_omitted)',
    'file-url': 'browser logo replaced by a generic globe (trademark_omitted)',
    'file-web': 'browser logo replaced by a generic globe (trademark_omitted)',
    'document-word': 'VM has no office suite: the generic blank sheet is what Windows shows (no vendor logo)',
    'spreadsheet': 'VM has no office suite: the generic blank sheet is what Windows shows (no vendor logo)',
    'presentation': 'VM has no office suite: the generic blank sheet is what Windows shows (no vendor logo)',
    'csv': 'no spreadsheet app in the VM: generic blank sheet', 'code': 'py/json/sh/yml show the blank sheet in the VM',
    'database': 'shares the gear sheet of .dll (.db in the VM); .sqlite shows the blank sheet',
}


EMBLEM = {
    'file-ps1': 'window #C6F0FC to #009ACF, bar #EEEEEF to #BBBBBB, prompt #EAFBFF', 'file-msi': 'screen #3EE2E7 to #0B75C0, bezel #4F5558, disc #FFFFFF/#E5EBEB/#B7BEBE',
    'audio': 'ring #F28B58 to #9465B8, disc #444444 to #292929, triangle #F7F7F7',
    'video': 'ring #F28B58 to #9465B8, disc #444444 to #292929, triangle #F7F7F7',
    'image': 'tile #2F6FC1 to #1A8BD8, mountain #48DBFB to #1493DF, sun #D7DFE6',
    'pdf': 'band #EA0612 to #DE0612, letters #FFFFFF, lines #ADADAD',
    'file-dll': 'gear #A6AFB8 to #99A2A9, small gear #4F5558', 'database': 'gear #A6AFB8 to #99A2A9, small gear #4F5558',
    'file-css': 'gear #A8B1BA to #9BA4AC', 'disk-image': 'disc #FAFAFA/#E4EAEA/#C3C6C6/#ABADAD',
    'font': 'letter #4C6CC8 to #1E42BA', 'archive': 'folder #FFE494 to #FFD55F, back #F6BA1E, zipper #8E8E86',
    'executable': 'frame #797774, client #FAFAFA, panel #128DDA to #086EC0, lines #969696',
    'file-bat': 'frame #797774, gears #A8B2BB/#5A6165', 'shortcut': 'outline #8E9091 (#9B9C9C..#888A8A), fill #F8F9FA, overlay arrow #0178D4',
    'file-lnk-overlay': 'arrow #0178D4 on white tile', 'file-url': 'globe #4FC3F7/#1F86DA/#1C4FA8 (generic, not measured)',
    'file-web': 'globe #4FC3F7/#1F86DA/#1C4FA8 (generic, not measured)',
    'text-document': 'outline #9B9C9C..#888A8A, fill #F8F9FA..#F6F7F8, fold #F1F1F1..#E3E3E3, lines #ADADAD',
    'file-hidden': 'text sheet at opacity 0.5',
}


def main():
    inv = json.loads((REF / 'inventory.json').read_text())
    items = [x for x in inv if x['family'] == 'F2 arquivos' and x['state'] == 'normal' and x['scale'] == 100]
    metrics = json.loads(Path('/home/pedro/win11-explorer-qt/.state/p7/out/d2/metrics.json').read_text())
    best = {}
    for m in metrics:
        if 'ref_id' in m:
            best.setdefault((m['name'], m['size']), m)
    sha = {(x['id'], x['theme'], x['view']): x for x in items}
    own = set(TARGETS)      # the merged tree also holds d1/d3/d4 files: only d2 names here
    svgs = sorted(p.name[:-4] for p in (ROOT / 'icons' / 'clean' / 'svg').glob('*.svg') if p.name[:-4].split('@')[0] in own)
    mapping, prov = [], []
    names = sorted({s.split('@')[0] for s in svgs})
    for name in names:
        sizes = sorted(int(s.split('@')[1]) for s in svgs if s.startswith(name + '@'))
        e = {'name': name, 'file': name + '.svg', 'sizes': sizes, 'colored': True}
        if name in NEW:
            e.update(category=NEW[name][0], context='status' if name == 'file-lnk-overlay' else 'mimetypes',
                     family='F2', new=True, aliases=[])
        mapping.append(e)
    for stem in svgs:
        name, _, sz = stem.partition('@')
        cls = int(sz) if sz else 256
        ext = TARGETS.get(name, 'lnk-file' if name == 'file-lnk-overlay' else 'apk')
        m = best.get((name, cls)) or best.get((name, 256)) or best.get((name, 48))
        refid = m['ref_id'] if m else 'shell/file/%s@256' % ext
        th, view = (m['theme'], m['view']) if m else ('dark', 'xl')
        crop = sha.get((refid, th, view))
        if crop is None:
            crop = next(x for x in items if x['id'].startswith('shell/file/%s@' % ext))
        notes = {
            'measured_colours': 'page outline #797774, page fill #FAFAFA, text lines #ADADAD (dark 256 px crop, same in light)',
            'geometry': {'256': 'sheet 167x222 px (3 px outline, fold 49 px)', '32': 'sheet 23x30 (1 px outline, fold 6)',
                         '16': 'sheet 12x16 (1 px outline, fold 3)'},
            'emblem_colours': EMBLEM.get(name, ''),
            'detail': NOTES.get(name, ''),
        }
        if 'trademark_omitted' in NOTES.get(name, ''):
            notes['trademark_omitted'] = True
        # cleanroom_check requires `notes` to be a string: flatten the structured notes
        flat = '; '.join('%s: %s' % (k, v if not isinstance(v, dict) else ', '.join('%s px %s' % (a, b) for a, b in v.items()))
                         for k, v in notes.items() if v not in ('', None))
        prov.append({'id': stem, 'family': 'F2', 'ref_sha256': crop['sha256'], 'refs': [refid],
                     'method': 'hand-drawn', 'author': 'p7-d2', 'date': '2026-11-21', 'notes': flat})
    out = ROOT / 'icons' / 'clean' / 'fragments'
    out.mkdir(parents=True, exist_ok=True)
    (out / 'd2.mapping.json').write_text(json.dumps(mapping, indent=1) + '\n')
    (out / 'd2.provenance.json').write_text(json.dumps(prov, indent=1) + '\n')
    print(len(mapping), 'mapping entries,', len(prov), 'provenance entries')


if __name__ == '__main__':
    main()
