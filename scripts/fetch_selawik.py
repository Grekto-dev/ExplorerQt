#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fetch and verify the pinned Selawik fonts (microsoft/Selawik, SIL OFL 1.1) shipped in fonts/selawik.

* The release zip and every installed file are verified against fonts/selawik/manifest.json (sha256). A mismatch is a
  hard error and nothing is installed. Downloads are cached in .state/selawik-cache; nothing is written outside the project.
  fetch_selawik.py           fetch (cache first), verify, install the TTFs and the OFL text into fonts/selawik
  fetch_selawik.py --check   verify the installed files only (offline, read-only)
"""
import argparse
import hashlib
import io
import json
import sys
import urllib.request
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
DIR = REPO / 'fonts' / 'selawik'


def die(msg):
    print(f'error: {msg}', file=sys.stderr)
    sys.exit(1)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def get(url, cache):
    if cache.is_file():
        return cache.read_bytes()
    req = urllib.request.Request(url, headers={'User-Agent': 'win11-explorer-qt-fetch-selawik'})
    with urllib.request.urlopen(req, timeout=60) as resp:
        data = resp.read()
    cache.parent.mkdir(parents=True, exist_ok=True)
    cache.write_bytes(data)
    return data


def check(directory=DIR):
    man = json.loads((Path(directory) / 'manifest.json').read_text(encoding='utf-8'))
    problems = []
    for name, meta in man['files'].items():
        path = Path(directory) / name
        if not path.is_file():
            problems.append(f'{name}: missing')
        elif sha(path.read_bytes()) != meta['sha256']:
            problems.append(f'{name}: sha256 differs from the manifest')
    lic = Path(directory) / 'LICENSE'
    if not lic.is_file() or sha(lic.read_bytes()) != man['license_sha256']:
        problems.append('LICENSE: missing or not the pinned OFL text')
    extra = sorted(p.name for p in Path(directory).iterdir() if p.suffix.lower() in ('.ttf', '.otf', '.woff', '.woff2', '.eot')
                   and p.name not in man['files'])
    problems += [f'{n}: font file not listed in the manifest' for n in extra]
    return problems


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--check', action='store_true')
    args = ap.parse_args()
    if args.check:
        problems = check()
        for p in problems:
            print(p, file=sys.stderr)
        sys.exit(1 if problems else 0)
    man = json.loads((DIR / 'manifest.json').read_text(encoding='utf-8'))
    up = man['upstream']
    cache = REPO / '.state' / 'selawik-cache'
    zdata = get(up['release_asset'], cache / 'Selawik_Release.zip')
    if sha(zdata) != up['release_sha256']:
        (cache / 'Selawik_Release.zip').unlink(missing_ok=True)
        die('release zip sha256 differs from the pin; nothing installed')
    lic = get(up['license_url'], cache / 'LICENSE.txt')
    if sha(lic) != man['license_sha256']:
        die('licence text sha256 differs from the pin; nothing installed')
    with zipfile.ZipFile(io.BytesIO(zdata)) as z:
        blobs = {n: z.read(n) for n in man['files']}
    for n, meta in man['files'].items():
        if sha(blobs[n]) != meta['sha256']:
            die(f'{n}: sha256 differs from the manifest; nothing installed')
    for n, b in blobs.items():
        (DIR / n).write_bytes(b)
    (DIR / 'LICENSE').write_bytes(lic)
    print('installed', ', '.join(blobs), 'and LICENSE')


if __name__ == '__main__':
    main()
