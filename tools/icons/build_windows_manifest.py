#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Regenerates pcmanfm/data/windows-icons-manifest.json from tools/icons/windows-icon-roles.json.

It downloads each file named by the roles table ONCE, from the pinned commit of HaydenReeve/WindowsIcons, into --workdir
(a scratch directory: the icons are NEVER written into the repository), and records path, size and sha256. Run it only when the roles
table or the pinned commit changes; the app itself never runs it. Needs network. No redirect to another host is followed.

  tools/icons/build_windows_manifest.py --workdir ~/scratch/w15-manifest [--commit <40 hex>]
"""
import argparse
import hashlib
import json
import os
import struct
import sys
import urllib.error
import urllib.parse
import urllib.request

HOST = 'raw.githubusercontent.com'
REPO = 'HaydenReeve/WindowsIcons'
COMMIT = '9442e3ef014520d4337409a24be10b970a36d66b'
MAX_FILE = 512 * 1024
# Files that must never be named again: the picture of Icons/devices/drives/windows.ico is the Windows logo; the system drive is the project's own
# Tux-on-a-drive art now (icons/clean/source/tux-drive-owner.svg). pcmanfm/explorerwindowsicons.cpp (kRetiredFiles) refuses a manifest that lists one.
RETIRED = ('Icons/devices/drives/windows.ico',)
MAX_TOTAL = 8 * 1024 * 1024
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a, **k):
        return None


def valid_ico(data):
    if len(data) < 22 or struct.unpack('<HHH', data[:6])[:2] != (0, 1):
        return False
    count = struct.unpack('<H', data[4:6])[0]
    if not 1 <= count <= 64 or 6 + 16 * count > len(data):
        return False
    for i in range(count):
        size, off = struct.unpack('<II', data[6 + 16 * i + 8:6 + 16 * i + 16])
        if off < 6 + 16 * count or off + size > len(data):
            return False
        if not (data[off:off + 8] == b'\x89PNG\r\n\x1a\n' or struct.unpack('<I', data[off:off + 4])[0] == 40):
            return False
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--workdir', required=True)
    ap.add_argument('--commit', default=COMMIT)
    ap.add_argument('--roles', default=os.path.join(ROOT, 'tools/icons/windows-icon-roles.json'))
    ap.add_argument('--out', default=os.path.join(ROOT, 'pcmanfm/data/windows-icons-manifest.json'))
    args = ap.parse_args()
    if len(args.commit) != 40 or any(c not in '0123456789abcdef' for c in args.commit):
        sys.exit('commit must be 40 lower-case hex digits')
    roles = json.load(open(args.roles))['roles']
    if any(r['file'] in RETIRED for r in roles):
        sys.exit('the roles table names a retired file: ' + ', '.join(sorted({r['file'] for r in roles} & set(RETIRED))))
    os.makedirs(args.workdir, mode=0o700, exist_ok=True)
    opener = urllib.request.build_opener(NoRedirect)
    files, total = [], 0
    for path in sorted({r['file'] for r in roles}):
        url = f'https://{HOST}/{REPO}/{args.commit}/' + '/'.join(urllib.parse.quote(s) for s in path.split('/'))
        with opener.open(urllib.request.Request(url, headers={'User-Agent': 'explorerqt-manifest'}), timeout=60) as r:
            data = r.read(MAX_FILE + 1)
        if len(data) > MAX_FILE or not valid_ico(data):
            sys.exit(f'{path}: too large or not an ICO')
        with open(os.path.join(args.workdir, path.replace('/', '__')), 'wb') as f:
            f.write(data)
        total += len(data)
        files.append({'path': path, 'sha256': hashlib.sha256(data).hexdigest(), 'size': len(data)})
    if total > MAX_TOTAL:
        sys.exit('total over the limit')
    manifest = {
        'schema': 1,
        'repository': f'https://github.com/{REPO}',
        'commit': args.commit,
        'scheme': 'https',
        'host': HOST,
        'base_path': f'/{REPO}/{args.commit}/',
        'max_file_bytes': MAX_FILE,
        'max_total_bytes': MAX_TOTAL,
        'note': 'Names and sha256 only. No icon is stored in this repository; the app downloads them after the user accepted the disclaimer.',
        'files': files,
        'roles': [{'name': r['name'], 'aliases': r.get('aliases', []), 'file': r['file']} for r in roles],
    }
    with open(args.out, 'w') as f:
        json.dump(manifest, f, indent=1, ensure_ascii=False)
        f.write('\n')
    print(f'{len(files)} files, {total} bytes -> {args.out}')


if __name__ == '__main__':
    main()
