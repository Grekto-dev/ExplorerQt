#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""d2: writes icons/clean/fragments/d2.{mapping,provenance}.json for the F2 SVGs in icons/clean/svg/.

Resolve the driver's metric rows against both inventories and the original PNGs. The screenshots themselves
never enter the repository. Use --out to regenerate in scratch.
"""
import argparse
import hashlib
import json
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(Path(__file__).resolve().parent))
from d2_compare import OUT_DIR, REF_DIR, TARGETS, read_inventories  # noqa: E402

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


def reference_provenance(ref_dir, metrics, stems):
    """Pair each measurement with its inventory record and verify the inventory PNG bytes."""
    p1, p2 = read_inventories(ref_dir)
    by_file = {x['file']: x for x in p1 + p2}
    if len(by_file) != len(p1) + len(p2):
        raise ValueError('duplicate reference file in inventories')
    measured, verified = defaultdict(dict), set()
    for row in metrics:
        name, size, theme = row['name'], row['size'], row['theme']
        if 'error' in row:
            raise ValueError(f'{name}@{size}/{theme}: measurement failed: {row["error"]}')
        file = row['ref_file']
        x = by_file.get(file)
        if x is None or (row['ref_id'], theme, row['ref_sha256']) != (x['id'], x['theme'], x['sha256']):
            raise ValueError(f'{name}@{size}/{theme}: reference does not match inventory: {file}')
        if file not in verified:
            if hashlib.sha256((ref_dir / file).read_bytes()).hexdigest() != x['sha256']:
                raise ValueError(f'reference SHA-256 differs from inventory: {file}')
            verified.add(file)
        if (size, theme) in measured[name]:
            raise ValueError(f'duplicate measurement: {name}@{size}/{theme}')
        pair = {'id': x['id'], 'sha256': x['sha256'], 'file': file, 'size': size, 'theme': theme,
                'view': row['view'], 'fit_only': row['fit_only']}
        if row['ref_crop_box'] is not None:
            pair['crop_box'] = row['ref_crop_box']
        measured[name][size, theme] = pair

    provenance = {}
    for stem in stems:
        name, _, suffix = stem.partition('@')
        candidates = sorted(measured[name].values(), key=lambda r: (-r['size'], r['theme']))
        if not candidates:
            raise ValueError(f'{stem}: no successful reference measurements for {name}')
        sizes = {int(suffix)} if suffix else {256, 48}  # both render the base SVG
        pairs = [r for r in candidates if r['size'] in sizes]
        fallback = not pairs
        if fallback:
            # No measurement of this SVG variant: cite the best available size of the same icon.
            pairs = [r for r in candidates if r['size'] == candidates[0]['size']]
        provenance[stem] = {'ref_sha256': pairs[0]['sha256'], 'refs': list(dict.fromkeys(r['id'] for r in pairs)),
                            'reference_fallback': fallback, 'references': pairs}
    return provenance


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--ref-dir', type=Path, default=REF_DIR)
    ap.add_argument('--metrics', type=Path, default=OUT_DIR / 'metrics.json')
    ap.add_argument('--out', type=Path, default=ROOT / 'icons' / 'clean' / 'fragments')
    args = ap.parse_args(argv)
    own = set(TARGETS)      # the merged tree also holds d1/d3/d4 files: only d2 names here
    svgs = sorted(p.name[:-4] for p in (ROOT / 'icons' / 'clean' / 'svg').glob('*.svg') if p.name[:-4].split('@')[0] in own)
    try:
        references = reference_provenance(args.ref_dir, json.loads(args.metrics.read_text()), svgs)
    except (OSError, ValueError, KeyError) as e:
        ap.exit(1, f'd2_fragments: {e}\n')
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
        name = stem.split('@')[0]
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
        prov.append({'id': stem, 'family': 'F2', **references[stem],
                     'method': 'hand-drawn', 'author': 'p7-d2', 'date': '2026-11-21', 'notes': flat})
    out = args.out
    out.mkdir(parents=True, exist_ok=True)
    (out / 'd2.mapping.json').write_text(json.dumps(mapping, indent=1) + '\n')
    (out / 'd2.provenance.json').write_text(json.dumps(prov, indent=1) + '\n')
    print(len(mapping), 'mapping entries,', len(prov), 'provenance entries')


if __name__ == '__main__':
    main()
