#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Merge per-agent fragments (icons/clean/fragments/*.mapping.json, *.provenance.json) into the real
icons/clean/mapping.json and icons/clean/provenance.json.

Deterministic and idempotent: the merged files are rebuilt from the committed base (`mapping.base.json` is the
mapping as it stood before any fragment; created on first run from the current mapping.json) plus every fragment.
Name collisions between fragments are resolved by OWNERS below (the losing fragment's entries for that name and for
the files it owns are dropped); an unresolved collision is an error.  Offline, stdlib only.

Usage: merge_fragments.py [--check]   (--check: fail if the committed merged files differ from a fresh merge)
"""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2] / 'icons' / 'clean'
FRAG = ROOT / 'fragments'
# name -> fragment that owns it (decided by the coordinator after comparing the measured results)
OWNERS = {'favorites': 'd1', 'network': 'd3'}
# alias -> the name that keeps it (an alias may only resolve to one icon)
ALIAS_OWNERS = {'user-trash-full': 'recycle-bin-full'}
DEFAULTS = {'family': 'F1', 'category': 'action', 'context': 'actions', 'aliases': [], 'colored': False}


def load(p):
    return json.loads(p.read_text(encoding='utf-8'))


def stem_name(entry_id):
    return entry_id.split('@')[0].split('.')[0]


def merge():
    base_path = ROOT / 'mapping.base.json'
    if not base_path.exists():
        base_path.write_text(json.dumps(load(ROOT / 'mapping.json'), indent=1, ensure_ascii=False) + '\n', encoding='utf-8')
    base = load(base_path)
    icons = {e['name']: dict(e) for e in base['icons']}
    order = [e['name'] for e in base['icons']]
    prov = []
    claimed = {}
    for mp in sorted(FRAG.glob('*.mapping.json')):
        owner = mp.name.split('.')[0]
        for e in load(mp):
            name = e['name']
            if name in OWNERS and OWNERS[name] != owner:
                continue
            if name in claimed and claimed[name] != owner:
                raise SystemExit(f'unresolved collision on {name!r}: {claimed[name]} vs {owner}')
            claimed[name] = owner
            cur = icons.get(name)
            if cur is None:
                cur = {**DEFAULTS, 'name': name, 'sizes': [], 'file': '', 'fluent_fallback': False}
                order.append(name)
            for k in ('file', 'sizes', 'colored', 'family', 'category', 'context', 'fill_light', 'fill_dark'):
                if k in e and e[k] not in (None, ''):
                    cur[k] = e[k]
            cur['aliases'] = sorted(set(cur.get('aliases', [])) | set(e.get('aliases', [])))
            cur['fluent_fallback'] = False
            icons[name] = cur
        pp = FRAG / (owner + '.provenance.json')
        for p in load(pp):
            n = stem_name(p['id'])
            if n in OWNERS and OWNERS[n] != owner:
                continue
            prov.append(p)
    for alias, keeper in ALIAS_OWNERS.items():
        for n, e in icons.items():
            if n != keeper and alias in e.get('aliases', []):
                e['aliases'] = [a for a in e['aliases'] if a != alias]
    # provenance: one entry per id, stable order
    byid = {}
    for p in prov:
        if p['id'] in byid:
            raise SystemExit(f"duplicate provenance id {p['id']}")
        byid[p['id']] = p
    mapping = {**base, 'icons': [icons[n] for n in order]}
    provenance = {'schema': 1, 'icons': [byid[k] for k in sorted(byid)]}
    return mapping, provenance


def main():
    mapping, provenance = merge()
    m = json.dumps(mapping, indent=1, ensure_ascii=False) + '\n'
    p = json.dumps(provenance, indent=1, ensure_ascii=False) + '\n'
    if '--check' in sys.argv:
        ok = (ROOT / 'mapping.json').read_text(encoding='utf-8') == m and (ROOT / 'provenance.json').read_text(encoding='utf-8') == p
        print('merged files are up to date' if ok else 'merged files differ from a fresh merge')
        return 0 if ok else 1
    (ROOT / 'mapping.json').write_text(m, encoding='utf-8')
    (ROOT / 'provenance.json').write_text(p, encoding='utf-8')
    print(f"mapping: {len(mapping['icons'])} names, provenance: {len(provenance['icons'])} ids")
    return 0


if __name__ == '__main__':
    sys.exit(main())
