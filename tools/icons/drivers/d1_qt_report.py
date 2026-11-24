#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Per-region colour error (CIE76 dE) of the SHIPPED clean folder theme as QtSvg draws it, against the numbers of
d1_color_reference.json (VM crops + the user's picture).

  D1_QT_RASTER=<qt_svg_raster> d1_qt_report.py --json OUT.json [--theme DIR]   worst dE per (icon, scheme, source, region) over all sizes
  d1_qt_report.py --compare BEFORE.json AFTER.json                              markdown table "before -> after"
Numbers only; no image is read or written besides the render inputs of the helper.
"""
import argparse
import json
import sys
import tempfile
from pathlib import Path

import d1_color_audit as A

REGION_ORDER = ('tab', 'tab_shadow', 'front_tl', 'front_tr', 'front_c', 'front_bl', 'front_br', 'edge')


def worst(theme=None):
    A.use_renderer('qt')
    rows = json.loads(A.REF_JSON.read_text())['rows']
    with tempfile.TemporaryDirectory(prefix='d1qtrep-') as tmp:
        out = Path(theme) if theme else A.shipped_theme(tmp + '/theme')
        res = A.audit(rows, out)
    table = {}
    for r in res:
        if not r['source'].startswith('shipped'):
            continue
        for region, v in r['regions'].items():
            key = '%s|%s' % (r['icon'], r['scheme'] if r['scheme'] != 'user' else 'dark')
            cur = table.setdefault(key, {}).get(region)
            if cur is None or v['dE'] > cur['dE']:
                table[key][region] = {'dE': v['dE'], 'ours': v['ours'], 'ref': v['ref'], 'id': r['id']}
    return table


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--json')
    ap.add_argument('--theme')
    ap.add_argument('--compare', nargs=2, metavar=('BEFORE', 'AFTER'))
    a = ap.parse_args(argv)
    if a.json:
        Path(a.json).write_text(json.dumps(worst(a.theme), indent=1, sort_keys=True) + '\n')
    if a.compare:
        b, c = (json.loads(Path(p).read_text()) for p in a.compare)
        print('| icon | scheme | ' + ' | '.join(REGION_ORDER) + ' |')
        print('|---|---|' + '---:|' * len(REGION_ORDER))
        for key in sorted(c):
            icon, scheme = key.split('|')
            cells = []
            for region in REGION_ORDER:
                x, y = b.get(key, {}).get(region), c[key].get(region)
                cells.append('-' if y is None else ('%.1f' % y['dE'] if x is None else '%.1f -> %.1f' % (x['dE'], y['dE'])))
            print('| `%s` | %s | %s |' % (icon, scheme, ' | '.join(cells)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
