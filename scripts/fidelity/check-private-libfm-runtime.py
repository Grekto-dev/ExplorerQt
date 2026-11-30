#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate the loader's physical libfm identity without executing app main."""
from pathlib import Path
import re
import subprocess
import sys


# Host-specific roots: an absolute path under one of these that is NOT inside the package is a path into somebody's
# worktree/home (the thing that made the installed library depend on a worktree that may be removed).  System roots
# (/usr, /etc, /proc, /run, /var, /tmp, /opt ...) and D-Bus style names (/org/freedesktop/...) are fine.
HOST_ROOTS = ('home', 'root', 'mnt', 'media', 'srv', 'Users', 'workspace', 'data')
_PATH_RE = re.compile(rb'/(?:%s)(?:/[\x21-\x7e]+)+' % '|'.join(HOST_ROOTS).encode())


def embedded_foreign_paths(artifact, package_root):
    """Absolute host paths embedded in the ELF file that point outside `package_root`."""
    package_root = Path(package_root).resolve(strict=True)
    found = set()
    for match in _PATH_RE.finditer(Path(artifact).read_bytes()):
        text = match.group(0).decode('ascii', 'replace')
        # strings are NUL separated, but a path may be glued to the next token by a non-printable: cut at ':' (RPATH lists) too
        for part in text.split(':'):
            if not part.startswith('/'):
                continue
            try:
                inside = Path(part).is_relative_to(package_root)
            except ValueError:
                inside = False
            if not inside:
                found.add(part)
    return sorted(found)


def validate(prefix, binary, manifest):
    prefix = Path(prefix).resolve(strict=True)
    lines = Path(manifest).read_text().splitlines()
    if len(lines) != 1 or not Path(lines[0]).is_absolute():
        raise ValueError('invalid configured artifact manifest')
    artifact = Path(lines[0]).resolve(strict=True)
    if not artifact.is_relative_to(prefix):
        raise ValueError(f'configured artifact outside selected prefix: {artifact}')
    foreign = embedded_foreign_paths(artifact, prefix)
    if foreign:
        shown = ', '.join(foreign[:3]) + (f' (+{len(foreign) - 3} more)' if len(foreign) > 3 else '')
        raise ValueError(f'{artifact.name} embeds paths outside the package {prefix}: {shown}')
    dynamic = subprocess.run(['readelf', '-d', str(artifact)], check=True,
                             text=True, capture_output=True).stdout
    names = re.findall(r'\(SONAME\)[^\n]*\[([^]/]+)\]', dynamic)
    if len(names) != 1:
        raise ValueError('missing/ambiguous ELF SONAME')
    soname = names[0]
    soname_file = (prefix / 'lib' / soname).resolve(strict=True)
    if soname_file != artifact:
        raise ValueError(f'SONAME resolves to {soname_file}, expected {artifact}')
    trace = subprocess.run(['ldd', str(binary)], check=True, text=True, capture_output=True).stdout
    loaded = re.findall(r'^\s*libfm-qt6\.so[^\s]*\s+=>\s+(.+?)\s+\(0x[0-9a-fA-F]+\)',
                        trace, re.MULTILINE)
    if len(loaded) != 1 or Path(loaded[0]).resolve(strict=True) != artifact:
        raise ValueError(f'loader did not select configured artifact {artifact}: {trace.strip()}')
    if not re.search(r'^\s*' + re.escape(soname) + r'\s+=>', trace, re.MULTILINE):
        raise ValueError(f'consumer does not request configured SONAME {soname}')


if __name__ == '__main__':
    try:
        validate(*sys.argv[1:])
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        print(f'Runtime ABI mismatch: {error}', file=sys.stderr)
        sys.exit(1)
