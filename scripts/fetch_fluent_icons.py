#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fetch and verify the pinned subset of microsoft/fluentui-system-icons (MIT) used by the app.

* The upstream commit is fixed in icons/fluent/mapping.json; every file is verified against the sha256
  in icons/fluent/manifest.json. A mismatch is a hard error and nothing is installed.
* Downloads go to a cache inside the project (.state/fluent-cache); once the cache is warm the script
  needs no network (--offline) and --check never touches the network at all.
* It never writes outside the project directory.

  fetch_fluent_icons.py            fetch missing files (cache first), verify, install into icons/fluent/svg
  fetch_fluent_icons.py --check    verify the installed files only (offline, read-only)
  fetch_fluent_icons.py --update-manifest   (maintainers) pin the hashes of freshly downloaded files
"""
import argparse
import hashlib
import json
import sys
import urllib.parse
import urllib.request
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
FLUENT = REPO / 'icons' / 'fluent'
RAW = 'https://raw.githubusercontent.com/microsoft/fluentui-system-icons/{sha}/{path}'


def die(msg):
    print(f'error: {msg}', file=sys.stderr)
    sys.exit(1)


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def inside_project(path):
    path = Path(path).resolve()
    if path != REPO and REPO not in path.parents:
        die(f'refusing to write outside the project: {path}')
    return path


def load_mapping():
    return json.loads((FLUENT / 'mapping.json').read_text(encoding='utf-8'))


def wanted(mapping):
    """{file name: upstream path} for every SVG the mapping uses."""
    out = {}
    for entry in mapping['icons']:
        if out.setdefault(entry['file'], entry['upstream_path']) != entry['upstream_path']:
            die(f"two different upstream paths for {entry['file']}")
    return out


def download(url):
    req = urllib.request.Request(url, headers={'User-Agent': 'win11-explorer-qt-fetch-fluent-icons'})
    with urllib.request.urlopen(req, timeout=60) as resp:
        return resp.read()


def check(svg_dir, mapping):
    manifest = json.loads((FLUENT / 'manifest.json').read_text(encoding='utf-8'))
    sha = mapping['upstream']['sha']
    problems = []
    want = wanted(mapping)
    for name in sorted(want):
        meta = manifest['files'].get(name)
        path = Path(svg_dir) / name
        if meta is None:
            problems.append(f'{name}: not in the manifest')
        elif meta['origin'] != f'fluentui-system-icons@{sha}':
            problems.append(f'{name}: manifest origin {meta["origin"]} is not the pinned commit')
        elif not path.is_file():
            problems.append(f'{name}: missing')
        elif sha256(path.read_bytes()) != meta['sha256']:
            problems.append(f'{name}: sha256 differs from the manifest')
    extra = sorted(p.name for p in Path(svg_dir).iterdir() if p.name not in manifest['files']) if Path(svg_dir).is_dir() else []
    problems += [f'{n}: file not listed in the manifest' for n in extra]
    lic = FLUENT / 'LICENSE'
    if not lic.is_file() or sha256(lic.read_bytes()) != manifest['license']['sha256']:
        problems.append('LICENSE: missing or sha256 differs from the manifest')
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--check', action='store_true', help='verify installed files only (offline, read-only)')
    ap.add_argument('--offline', action='store_true', help='fail instead of downloading')
    ap.add_argument('--update-manifest', action='store_true', help='pin the hashes of the downloaded files (maintainers)')
    ap.add_argument('--cache', default=str(REPO / '.state' / 'fluent-cache'))
    ap.add_argument('--svg-dir', default=str(FLUENT / 'svg'))
    args = ap.parse_args()
    mapping = load_mapping()
    sha = mapping['upstream']['sha']
    if args.check:
        problems = check(args.svg_dir, mapping)
        for p in problems:
            print(p)
        if problems:
            sys.exit(1)
        print(f'ok: {len(wanted(mapping))} SVGs and LICENSE match the manifest (fluentui-system-icons@{sha})')
        return
    cache = inside_project(args.cache)
    svg_dir = inside_project(args.svg_dir)
    manifest_path = FLUENT / 'manifest.json'
    manifest = json.loads(manifest_path.read_text(encoding='utf-8')) if manifest_path.exists() else {'files': {}, 'license': {}}
    items = dict(wanted(mapping))
    items['LICENSE'] = mapping['upstream']['license_file']
    fetched = {}
    for name, upstream in sorted(items.items()):
        cached = cache / sha / name
        if cached.is_file():
            data = cached.read_bytes()
        elif args.offline:
            die(f'{name} is not in the cache {cache} and --offline was given')
        else:
            data = download(RAW.format(sha=sha, path=urllib.parse.quote(upstream)))
            cached.parent.mkdir(parents=True, exist_ok=True)
            cached.write_bytes(data)
        digest = sha256(data)
        pinned = manifest['license'].get('sha256') if name == 'LICENSE' else manifest['files'].get(name, {}).get('sha256')
        if not args.update_manifest and digest != pinned:
            cached.unlink(missing_ok=True)
            die(f'{name}: sha256 {digest} differs from the manifest ({pinned}); nothing installed')
        fetched[name] = (upstream, data, digest)
    svg_dir.mkdir(parents=True, exist_ok=True)
    origin = f'fluentui-system-icons@{sha}'
    if args.update_manifest:
        manifest = {'schema': 1, 'origin': origin, 'files': {}, 'license': {}}
    for name, (upstream, data, digest) in fetched.items():
        if name == 'LICENSE':
            (FLUENT / 'LICENSE').write_bytes(data)
            if args.update_manifest:
                manifest['license'] = {'sha256': digest, 'origin': origin, 'upstream_path': upstream}
            continue
        (svg_dir / name).write_bytes(data)
        if args.update_manifest:
            manifest['files'][name] = {'sha256': digest, 'origin': origin, 'upstream_path': upstream}
    if args.update_manifest:
        manifest['files'] = dict(sorted(manifest['files'].items()))
        manifest_path.write_text(json.dumps(manifest, indent=1) + '\n', encoding='utf-8')
    print(f'installed {len(fetched) - 1} SVGs + LICENSE from {origin} into {svg_dir}')


if __name__ == '__main__':
    main()
