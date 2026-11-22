#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Generate icons/clean/INVENTORY_TARGETS.md from icons/clean/mapping.json (+ icons/fluent/mapping.json for the "novo" mark).

The file lists every clean-room name under its family (F1-F6) and says whether it already has hand-drawn artwork
(`file` set in the mapping) or still falls back to Fluent.  It is derived data: never edit it by hand.

Usage: inventory_targets.py            rewrite the file
       inventory_targets.py --check    exit 1 when the committed file differs from what the mapping produces (offline, read-only)
"""
import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
CLEAN = REPO / 'icons' / 'clean'
FAMILY_TITLES = {
    'F1': 'Pastas',
    'F2': 'Arquivos',
    'F3': 'Unidades e locais',
    'F4': 'Barra de comandos',
    'F5': 'Navegação e moldura da janela',
    'F6': 'Menus de contexto',
}
HEADER = """# Alvos do inventário de ícones clean room (F1–F6)

Gerado por `tools/icons/inventory_targets.py` a partir de `icons/clean/mapping.json` (campos `family`, `file`, `colored`,
`aliases`) — não editar à mão; `inventory_targets.py --check` (teste `clean-merged`) falha se estiver desatualizado.
Cada nome é um alvo desenhado à mão a partir de capturas da VM (`docs/fidelity/icon-cleanroom-process.md`).
`arte limpa` = `file` definido (com as variantes `@N` listadas); `sem arte` = ainda cai no Fluent (ou, sem Fluent, fica
desconhecido); `novo` = nome que o Fluent do app não tem; `(alias: …)` = nomes freedesktop/usos que compartilham a mesma arte.
"""


def fluent_names():
    data = json.loads((REPO / 'icons' / 'fluent' / 'mapping.json').read_text(encoding='utf-8'))
    return {n for e in data['icons'] for n in [e['name']] + e.get('aliases', [])}


def render(mapping=None, fluent=None):
    mapping = mapping if mapping is not None else json.loads((CLEAN / 'mapping.json').read_text(encoding='utf-8'))
    fluent = fluent if fluent is not None else fluent_names()
    families = {}
    for e in mapping['icons']:
        families.setdefault(e['family'], []).append(e)
    unknown = sorted(set(families) - set(FAMILY_TITLES))
    if unknown:
        raise SystemExit(f'unknown family in mapping.json: {unknown}')
    out = [HEADER]
    for fam in sorted(FAMILY_TITLES):
        out.append(f'## {fam} — {FAMILY_TITLES[fam]}\n')
        for e in families.get(fam, []):
            marks = [e['context'], 'colorido' if e['colored'] else 'monocromático']
            if e['name'] not in fluent:
                marks.append('novo')
            if e.get('file'):
                art = 'arte limpa' + (' @' + ' @'.join(str(s) for s in sorted(e.get('sizes', []))) if e.get('sizes') else '')
                marks.append(art)
            else:
                marks.append('sem arte')
            line = f"- `{e['name']}` — {', '.join(marks)}"
            if e.get('aliases'):
                line += f" (alias: {', '.join(e['aliases'])})"
            out.append(line)
        out.append('')
    return '\n'.join(out).rstrip('\n') + '\n'


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    text = render()
    target = CLEAN / 'INVENTORY_TARGETS.md'
    if '--check' in argv:
        ok = target.is_file() and target.read_text(encoding='utf-8') == text
        print('INVENTORY_TARGETS.md is up to date' if ok else 'INVENTORY_TARGETS.md differs from what mapping.json produces (run tools/icons/inventory_targets.py)')
        return 0 if ok else 1
    target.write_text(text, encoding='utf-8')
    print(f'wrote {target.relative_to(REPO)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
