#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Markdown tables of the d1 colour correction (before = tree at 36a0bf7, after = this tree), from the committed reference numbers.

  d1_color_report.py --before-root DIR [--gate-before gate0.csv --gate-after gate2.csv] > tables.md
`--gate-*`: CSV rows `name,scheme,size,surface,bg,ratio` printed by tst_cleanapp with CLEAN_CONTRAST_REPORT=1 (min over surfaces is shown).
"""
import argparse
import collections
import json
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import d1_color_audit as A  # noqa: E402

REGIONS = ('tab', 'tab_shadow', 'front_tl', 'front_tr', 'front_c', 'front_bl', 'front_br', 'edge')


def label(r):
    return {'user': 'user picture', 'dark': 'VM escuro', 'light': 'VM claro'}[r['scheme']] + (' %d%%' % r['scale'] if r['scale'] not in (0, 100) else '')


def table_plain(rows, before, after, icon='folder'):
    lines = ['| referência | px | arte | ' + ' | '.join(REGIONS) + ' |', '|---|---:|---|' + '---:|' * len(REGIONS)]
    by_b = {(r['id'], r['source']): r for r in before}
    by_a = {(r['id'], r['source']): r for r in after}
    for r in rows:
        if r['icon'] != icon:
            continue
        lab = 'shipped-' + ('light' if r['scheme'] == 'light' else 'dark')
        b, a = by_b.get((r['id'], lab)), by_a.get((r['id'], lab))
        if not a:
            continue
        cells = []
        for k in REGIONS:
            ra = a['regions'].get(k)
            rb = b['regions'].get(k) if b else None
            cells.append('-' if not ra else ('%.1f → %.1f' % (rb['dE'], ra['dE']) if rb else '%.1f' % ra['dE']))
        lines.append('| %s | %d | %s | %s |' % (label(r), r['P'], lab.replace('shipped-', 'gerado '), ' | '.join(cells)))
    return '\n'.join(lines)


def table_family(rows, before, after):
    """worst dE per icon and region over all reference sizes, shipped before -> after (same scheme as the reference)"""
    worst = collections.defaultdict(lambda: [0.0, 0.0])
    for src, idx in ((before, 0), (after, 1)):
        for r in src:
            if not r['source'].startswith('shipped') or r['icon'] not in A_ICONS:
                continue
            for k, v in r['regions'].items():
                key = (r['icon'], r['scheme'] if r['scheme'] != 'user' else 'dark', k)
                worst[key][idx] = max(worst[key][idx], v['dE'])
    lines = ['| ícone | tema | ' + ' | '.join(REGIONS) + ' |', '|---|---|' + '---:|' * len(REGIONS)]
    for icon in A_ICONS:
        for scheme in ('dark', 'light'):
            cells = []
            any_ = False
            for k in REGIONS:
                if (icon, scheme, k) in worst:
                    b, a = worst[(icon, scheme, k)]
                    cells.append('%.1f → %.1f' % (b, a))
                    any_ = True
                else:
                    cells.append('-')
            if any_:
                lines.append('| `%s` | %s | %s |' % (icon, scheme, ' | '.join(cells)))
    return '\n'.join(lines)


A_ICONS = ['folder', 'folder-empty', 'folder-open', 'folder-with-items', 'folder-hidden', 'folder-zip', 'favorites', 'folder-contacts',
           'folder-saved-games', 'folder-links', 'folder-searches', 'shared-folder', 'desktop', 'downloads', 'documents', 'pictures', 'music', 'videos']


def gate_table(before_csv, after_csv):
    def load(p):
        m = {}
        for line in Path(p).read_text().splitlines():
            parts = line.strip().split(',')
            if len(parts) != 6:
                continue
            n, sch, sz, surf, bg, ratio = parts
            k = (n, sch, int(sz))
            if k not in m or float(ratio) < m[k][0]:
                m[k] = (float(ratio), '%s %s' % (surf, bg))
        return m
    b, a = load(before_csv), load(after_csv)
    names = [n for n in A_ICONS if any(k[0] == n for k in a)]
    lines = ['| ícone | tema | 16 px | 32 px | 48 px | pior fundo (depois, 48 px) |', '|---|---|---:|---:|---:|---|']
    for n in names:
        for sch in ('dark', 'light'):
            cells = []
            for sz in (16, 32, 48):
                k = (n, sch, sz)
                cells.append('%.2f → %.2f' % (b[k][0], a[k][0]) if k in a and k in b else '-')
            lines.append('| `%s` | %s | %s | %s |' % (n, sch, ' | '.join(cells), a.get((n, sch, 48), (0, ''))[1]))
    return '\n'.join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument('--before-root', required=True)
    ap.add_argument('--gate-before')
    ap.add_argument('--gate-after')
    a = ap.parse_args(argv)
    rows = A.expand_proxies(json.loads(A.REF_JSON.read_text())['rows'])
    with tempfile.TemporaryDirectory(prefix='d1report-') as tmp:
        after_out = A.shipped_theme(tmp + '/after')
        before_out = A.shipped_theme(tmp + '/before', Path(a.before_root) / 'icons' / 'clean')
        after = A.audit(rows, after_out)
        before = A.audit(rows, before_out)
    print('### Pasta lisa (`folder`): ΔE76 por região, tema gerado antes → depois\n')
    print(table_plain(rows, before, after))
    print('\n### Todas as variantes: pior ΔE76 por região sobre todos os tamanhos de referência, gerado antes → depois\n')
    print(table_family(rows, before, after))
    if a.gate_before and a.gate_after:
        print('\n### Gate 3:1 (Qt, menor razão sobre todos os fundos), antes → depois\n')
        print(gate_table(a.gate_before, a.gate_after))
    return 0


if __name__ == '__main__':
    sys.exit(main())
