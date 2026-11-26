#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""License documents that must accompany every redistributed prefix / .deb."""
import hashlib
import shutil
import sys
from pathlib import Path

REQUIRED_DOCS = ['LICENSE', 'LICENSE.libfm-qt.LGPL-2.1', 'LICENSE.Qt-LGPL-3.0', 'LICENSE.Qt-GPL-3.0',
                 'LICENSE.ICU', 'LICENSE.Fluent-MIT', 'LICENSE.Selawik-OFL', 'LICENSE.Qt-translations-BSD-3-Clause', 'THIRD_PARTY_NOTICES.md']
# icu4c/LICENSE of tag release-73-2 (unicode-org/icu): full ICU licensing incl. Lao/Burmese and double-conversion notices.
ICU_LICENSE_SHA256 = 'f3005e195ff74d8812cc1f182a1c446fab678d70a10e3dada497585befee5416'
# LICENSE of microsoft/fluentui-system-icons at 67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44 (MIT, Copyright (c) 2020 Microsoft Corporation).
FLUENT_LICENSE_SHA256 = '69bc45dc42b9acb96a69823adbc6ae538374e3c0bde169b855b32c48eaaef52f'
# LICENSE.txt of microsoft/Selawik at b65ff9ce7c4673e75ec5c622924a6b6f61f2f876 (SIL OFL 1.1, Copyright 2015 Microsoft, RFN "Selawik").
SELAWIK_LICENSE_SHA256 = '77b7c2506d4efb22e09c8ccf10159f4956eab3ef7c007fef95de136bcf45300c'
# BSD-3-Clause notice for the Qt translations (qtbase_*.qm; qttranslations is "Commercial OR BSD-3-Clause"): packaging/licenses/LICENSE.Qt-translations-BSD-3-Clause.
QT_TRANSLATIONS_LICENSE_SHA256 = '45f77317288052493b1fd4231e0f3e0e38ee607fb30dfacc60775a4e7f9159c2'
COMMON = Path('/usr/share/common-licenses')


def die(msg):
    print(f'error: {msg}', file=sys.stderr)
    sys.exit(1)


def missing_docs(dest):
    dest = Path(dest)
    return [n for n in REQUIRED_DOCS if not (dest / n).is_file() or (dest / n).stat().st_size == 0]


def _first(*candidates):
    for c in candidates:
        if c and Path(c).is_file() and Path(c).stat().st_size > 200:
            return Path(c)
    return None


def install_license_docs(dest, repo, qt_root, menu_cache_copyright=None, common_licenses=COMMON):
    """Copy license texts into dest (share/doc/win11-explorer-qt). Missing source = hard error."""
    dest, repo, qt_root, common = Path(dest), Path(repo), Path(qt_root), Path(common_licenses)
    dest.mkdir(parents=True, exist_ok=True)
    sources = {
        'LICENSE': _first(repo / 'LICENSE'),
        'LICENSE.libfm-qt.LGPL-2.1': _first(repo / 'patches/libfm-qt/LICENSE.LGPL-2.1'),
        'LICENSE.Qt-LGPL-3.0': _first(qt_root / 'LICENSES/LGPL-3.0-only.txt', qt_root / 'LICENSE.LGPL3', common / 'LGPL-3'),
        'LICENSE.Qt-GPL-3.0': _first(qt_root / 'LICENSES/GPL-3.0-only.txt', qt_root / 'LICENSE.GPL3', common / 'GPL-3'),
        'LICENSE.ICU': _first(repo / 'packaging/licenses/LICENSE.ICU'),
        'LICENSE.Fluent-MIT': _first(repo / 'icons/fluent/LICENSE'),
        'LICENSE.Selawik-OFL': _first(repo / 'fonts/selawik/LICENSE'),
        'LICENSE.Qt-translations-BSD-3-Clause': _first(repo / 'packaging/licenses/LICENSE.Qt-translations-BSD-3-Clause'),
        'THIRD_PARTY_NOTICES.md': _first(repo / 'packaging/THIRD_PARTY_NOTICES.md'),
    }
    for name, src in sources.items():
        if src is None:
            die(f'cannot find the source of required license document {name} (looked in the repo, Qt SDK, {common})')
        if name == 'LICENSE.ICU' and hashlib.sha256(src.read_bytes()).hexdigest() != ICU_LICENSE_SHA256:
            die(f'{src} is not the pinned ICU 73.2 license text (sha256 {ICU_LICENSE_SHA256}); '
                'fetch icu4c/LICENSE from tag release-73-2')
        if name == 'LICENSE.Fluent-MIT' and hashlib.sha256(src.read_bytes()).hexdigest() != FLUENT_LICENSE_SHA256:
            die(f'{src} is not the pinned Fluent UI System Icons MIT text (sha256 {FLUENT_LICENSE_SHA256})')
        if name == 'LICENSE.Selawik-OFL' and hashlib.sha256(src.read_bytes()).hexdigest() != SELAWIK_LICENSE_SHA256:
            die(f'{src} is not the pinned Selawik OFL 1.1 text (sha256 {SELAWIK_LICENSE_SHA256})')
        if name == 'LICENSE.Qt-translations-BSD-3-Clause' and hashlib.sha256(src.read_bytes()).hexdigest() != QT_TRANSLATIONS_LICENSE_SHA256:
            die(f'{src} is not the pinned Qt translations BSD-3-Clause notice (sha256 {QT_TRANSLATIONS_LICENSE_SHA256})')
        shutil.copy2(src, dest / name)
    if menu_cache_copyright and Path(menu_cache_copyright).is_file():
        shutil.copy2(menu_cache_copyright, dest / 'copyright.libmenu-cache3')
    return dest
