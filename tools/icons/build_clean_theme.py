#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the `win11-clean` (light) and `win11-clean-dark` freedesktop icon themes from the hand-drawn clean-room SVGs.

Input : <root>/{mapping.json,palette.json,provenance.json,svg/*.svg}   (default root: icons/clean)
Output: <out>/<theme>/index.theme
        <out>/<theme>/scalable/{actions,places,mimetypes,status}/<name>.svg           (one copy per alias)
        <out>/<theme>/<N>x<N>/<context>/<name>.svg    for every `sizes` entry that has a <name>@N.svg
        <out>/clean-names.json   (name -> "<context>/<canonical name>" for the redrawn names only)
        <out>/clean-aliases.json (alias -> canonical name, for the aliases of names that are NOT redrawn: the app resolves the
                                  alias through the Fluent glyph of its canonical name)

Only names whose mapping `file` is set are generated; every other name falls through to the Fluent theme because
the generated index.theme says Inherits=win11-fluent (light) / win11-fluent-dark.

Colours: monochrome icons have `currentColor` / the {{ink}} token replaced by fill_light/fill_dark or by the palette
colour of the name/category; colored icons keep their colours (a <name>.dark.svg replaces the file in the dark theme;
without it the same file is used) and only the two tokens are replaced, by fill_* or the palette `ink`.

Output is byte-for-byte deterministic.  The tree is validated with cleanroom_check first (elements, provenance).
`--check` is offline and read-only: validates, builds twice in temporary directories and compares the sha256 of
every file; `--expect-digest` additionally pins the tree digest.
"""
import argparse
import hashlib
import json
import re
import shutil
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import cleanroom_check  # noqa: E402

REPO = HERE.parents[1]
DEFAULT_ROOT = REPO / 'icons' / 'clean'
THEMES = {'light': ('win11-clean', 'win11-fluent'), 'dark': ('win11-clean-dark', 'win11-fluent-dark')}
CONTEXTS = {'actions': 'Actions', 'places': 'Places', 'mimetypes': 'MimeTypes', 'status': 'Status'}
MARKER = 'X-Win11ExplorerQt-Generated=true'
HEX6 = re.compile(r'^#[0-9a-fA-F]{6}$')
NAME_RE = re.compile(r'^[a-z0-9][a-z0-9._+-]*$')
FAMILIES = cleanroom_check.FAMILIES


class BuildError(Exception):
    pass


def load_json(path):
    try:
        return json.loads(Path(path).read_text(encoding='utf-8'))
    except (OSError, ValueError) as exc:
        raise BuildError(f'{path}: {exc}')


def validate_mapping(mapping, palette, svg_dir):
    """Return a list of problems with mapping.json against palette.json and the svg directory."""
    errors, seen = [], {}
    if mapping.get('schema') != 1 or not isinstance(mapping.get('icons'), list):
        return ['mapping.json: expected {"schema":1,"icons":[...]}']
    referenced = set()
    for e in mapping['icons']:
        name = e.get('name')
        where = f'mapping {name!r}'
        if not isinstance(name, str) or not NAME_RE.match(name):
            errors.append(f'{where}: bad name')
            continue
        if e.get('context') not in CONTEXTS:
            errors.append(f'{where}: context must be one of {sorted(CONTEXTS)}')
        if e.get('family') not in FAMILIES:
            errors.append(f'{where}: family must be one of {sorted(FAMILIES)}')
        if not isinstance(e.get('colored'), bool):
            errors.append(f'{where}: colored must be true/false')
        if not isinstance(e.get('aliases'), list) or not all(isinstance(a, str) and NAME_RE.match(a) for a in e.get('aliases', [])):
            errors.append(f'{where}: aliases must be a list of names')
            continue
        for n in [name] + e['aliases']:
            if n in seen:
                errors.append(f'{where}: name {n!r} already used by {seen[n]!r}')
            seen[n] = name
        sizes = e.get('sizes', [])
        if not isinstance(sizes, list) or not all(isinstance(s, int) and 8 <= s <= 512 for s in sizes) or len(set(sizes)) != len(sizes):
            errors.append(f'{where}: sizes must be a list of distinct ints 8..512')
            sizes = []
        for key in ('fill_light', 'fill_dark'):
            if key in e and not HEX6.match(str(e[key])):
                errors.append(f'{where}: {key} must be #RRGGBB')
        file = e.get('file', '')
        if file == '':
            if sizes:
                errors.append(f'{where}: sizes without a file')
            continue
        if file != f'{name}.svg':
            errors.append(f'{where}: file must be "{name}.svg"')
            continue
        for f in [f'{name}.svg'] + [f'{name}@{s}.svg' for s in sizes]:
            if not (svg_dir / f).is_file():
                errors.append(f'{where}: missing svg/{f}')
            referenced.add(f)
        for f in [f'{name}.dark.svg'] + [f'{name}@{s}.dark.svg' for s in sizes]:
            if (svg_dir / f).is_file():
                if not e.get('colored'):
                    errors.append(f'{where}: svg/{f} only makes sense for colored icons')
                referenced.add(f)
        if not e.get('colored'):
            cat = palette.get('categories', {}).get(e.get('category'))
            ov = palette.get('overrides', {}).get(name)
            if not (cat or ov or ('fill_light' in e and 'fill_dark' in e)):
                errors.append(f'{where}: palette has no colour for category {e.get("category")!r}')
    if svg_dir.is_dir():
        for p in sorted(svg_dir.glob('*.svg')):
            if p.name not in referenced:
                errors.append(f'svg/{p.name}: not referenced by mapping.json')
    for scheme in ('light', 'dark'):
        for key in ('categories', 'overrides'):
            for k, v in palette.get(key, {}).items():
                if not HEX6.match(str(v.get(scheme, ''))):
                    errors.append(f'palette {key}.{k}.{scheme}: bad colour')
        if not HEX6.match(str(palette.get('ink', {}).get(scheme, ''))):
            errors.append(f'palette ink.{scheme}: bad colour')
    return errors


def ink_for(entry, palette, scheme):
    if entry.get('colored'):
        return (entry.get(f'fill_{scheme}') or palette['ink'][scheme]).upper()
    explicit = entry.get(f'fill_{scheme}')
    if explicit:
        return explicit.upper()
    chosen = palette.get('overrides', {}).get(entry['name']) or palette['categories'][entry['category']]
    return chosen[scheme].upper()


def paint(svg_text, ink):
    return svg_text.replace('currentColor', ink).replace('{{ink}}', ink)


def index_theme(scheme, theme, parent, dirs):
    """dirs: list of (relative dir, size, type, context) in lookup order (sized first, scalable last)."""
    lines = [
        '# SPDX-License-Identifier: GPL-2.0-or-later',
        '# Generated by tools/icons/build_clean_theme.py - do not edit.',
        '[Icon Theme]',
        f'Name={theme}',
        f'Comment=Hand-drawn clean-room icons for the {scheme} scheme; names not redrawn fall back to {parent}',
        f'Inherits={parent}',
        'Directories=' + ','.join(d[0] for d in dirs),
        MARKER,
        '',
    ]
    for rel, size, typ, ctx in dirs:
        lines += [f'[{rel}]', f'Size={size or 32}', f'Type={typ}']
        if typ == 'Scalable':
            lines += ['MinSize=8', 'MaxSize=512']
        lines += [f'Context={CONTEXTS[ctx]}', '']
    return '\n'.join(lines)


def build(out, root=DEFAULT_ROOT, check_clean=True):
    root, out = Path(root).resolve(), Path(out).resolve()
    if len(out.parts) < 3:
        raise BuildError(f'refusing to build into {out}')
    mapping, palette = load_json(root / 'mapping.json'), load_json(root / 'palette.json')
    svg_dir = root / 'svg'
    problems = validate_mapping(mapping, palette, svg_dir)
    if check_clean:
        problems += cleanroom_check.check_tree(root)
    if problems:
        raise BuildError('\n'.join(problems))
    out.mkdir(parents=True, exist_ok=True)
    names = {}
    fallback_aliases = {}   # alias of a name that is NOT redrawn -> its canonical name (lets the app reach the Fluent glyph of that name)
    for scheme, (theme, parent) in THEMES.items():
        troot = out / theme
        if troot.exists():
            idx = troot / 'index.theme'
            if not idx.is_file() or MARKER not in idx.read_text(encoding='utf-8', errors='replace'):
                raise BuildError(f'{troot} exists and is not a generated clean theme; refusing to delete it')
            shutil.rmtree(troot)
        troot.mkdir(parents=True)
        used = {}   # relative dir -> (size, type, context)
        for e in mapping['icons']:
            if not e.get('file'):
                for n in e['aliases']:
                    fallback_aliases[n] = e['name']
                continue
            name = e['name']
            for size, suffix in [(None, '')] + [(s, f'@{s}') for s in sorted(e.get('sizes', []))]:
                light = svg_dir / f'{name}{suffix}.svg'
                dark = svg_dir / f'{name}{suffix}.dark.svg'
                src = dark if scheme == 'dark' and e['colored'] and dark.is_file() else light
                data = paint(src.read_text(encoding='ascii'), ink_for(e, palette, scheme)).encode('ascii')
                rel = f'scalable/{e["context"]}' if size is None else f'{size}x{size}/{e["context"]}'
                used[rel] = (size or 0, 'Scalable' if size is None else 'Fixed', e['context'])
                (troot / rel).mkdir(parents=True, exist_ok=True)
                for n in [name] + e['aliases']:
                    (troot / rel / f'{n}.svg').write_bytes(data)
            for n in [name] + e['aliases']:
                names[n] = f'{e["context"]}/{name}'
        dirs = sorted(((rel, s, t, c) for rel, (s, t, c) in used.items()), key=lambda d: (d[2] == 'Scalable', d[1], d[0]))
        (troot / 'index.theme').write_bytes(index_theme(scheme, theme, parent, dirs).encode('ascii'))
    (out / 'clean-names.json').write_bytes((json.dumps(dict(sorted(names.items())), indent=1) + '\n').encode('ascii'))
    (out / 'clean-aliases.json').write_bytes((json.dumps(dict(sorted(fallback_aliases.items())), indent=1) + '\n').encode('ascii'))
    return out


def tree_digest(out):
    """(sha256 over the sorted (relative path, file sha256) pairs, file count) of everything under out."""
    out = Path(out)
    h = hashlib.sha256()
    files = sorted(p for p in out.rglob('*') if p.is_file())
    for p in files:
        h.update(p.relative_to(out).as_posix().encode() + b'\0' + hashlib.sha256(p.read_bytes()).digest())
    return h.hexdigest(), len(files)


def check(root, expect=None):
    """Offline: validate, build twice into temp dirs, compare. Returns (digest, files)."""
    with tempfile.TemporaryDirectory(prefix='cleantheme-') as tmp:
        a, b = Path(tmp) / 'a', Path(tmp) / 'b'
        build(a, root)
        build(b, root)
        da, db = tree_digest(a), tree_digest(b)
        if da != db:
            raise BuildError(f'non-deterministic build: {da[0]} != {db[0]}')
        if expect and expect != da[0]:
            raise BuildError(f'digest {da[0]} differs from the expected {expect}')
        return da


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', default=str(DEFAULT_ROOT), help='icons/clean-like directory')
    ap.add_argument('--out', help='directory that will contain win11-clean/, win11-clean-dark/ and clean-names.json')
    ap.add_argument('--check', action='store_true', help='offline validation + determinism check (no output written)')
    ap.add_argument('--expect-digest', default=None)
    args = ap.parse_args(argv)
    if not args.out and not args.check:
        ap.error('--out or --check is required')
    try:
        if args.out:
            out = build(args.out, args.root)
            digest, count = tree_digest(out)
            print(f'built {", ".join(t[0] for t in THEMES.values())} in {out} ({count} files, sha256 {digest})')
        if args.check:
            digest, count = check(args.root, args.expect_digest)
            print(f'check ok: deterministic, {count} files, sha256 {digest}')
    except BuildError as exc:
        print(f'error: {exc}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main())
