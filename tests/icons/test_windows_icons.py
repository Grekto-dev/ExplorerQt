# SPDX-License-Identifier: GPL-2.0-or-later
"""Contract of the optional "Windows" icon theme (docs/fidelity/icon-themes.md).

* NO Windows icon is part of the repository: no tracked .ico/.cur/.icns, no tracked file whose bytes are one of the pinned icons, no icon
  data in a Qt resource; the only data file is the manifest (names, sizes, sha256).
* The manifest pins an https + raw.githubusercontent.com endpoint at a 40-hex commit, with a sha256 and a size for every file.
* The MIT attribution of the Fluent icons is kept; the notices say the Windows icons are NOT included nor redistributed, only downloaded by
  the user's choice.
* The removed "clean" theme leaves nothing behind (no SVGs, no build option, no test of it).
"""
import hashlib
import json
import re
import subprocess
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
MANIFEST_PATH = REPO / 'pcmanfm' / 'data' / 'windows-icons-manifest.json'
ROLES_PATH = REPO / 'tools' / 'icons' / 'windows-icon-roles.json'
MANIFEST = json.loads(MANIFEST_PATH.read_text(encoding='utf-8'))
ROLES = json.loads(ROLES_PATH.read_text(encoding='utf-8'))
COMMIT = '9442e3ef014520d4337409a24be10b970a36d66b'
FLUENT_LICENSE_SHA256 = '69bc45dc42b9acb96a69823adbc6ae538374e3c0bde169b855b32c48eaaef52f'
BAD_SUFFIXES = ('.ico', '.cur', '.icns')


def git(*args):
    r = subprocess.run(['git', '-C', str(REPO), *args], capture_output=True, text=True)
    return r.stdout if r.returncode == 0 else None


def repo_files():
    """Tracked files, plus untracked-but-not-ignored ones (a derived icon must fail BEFORE it is committed)."""
    tracked = git('ls-files', '-z', '--cached', '--others', '--exclude-standard')
    if tracked is not None:
        return [n for n in tracked.split('\0') if n]
    skip = {'.state', '.deps', '.git', '__pycache__'}
    return [str(p.relative_to(REPO)) for p in REPO.rglob('*') if p.is_file() and not skip & set(p.parts)]


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


class NoWindowsIconInTheRepository(unittest.TestCase):
    def test_no_icon_container_is_tracked(self):
        bad = [n for n in repo_files() if n.lower().endswith(BAD_SUFFIXES) and (REPO / n).exists()]
        self.assertEqual(bad, [], 'icon container files must never be committed (the Windows icons are downloaded by the user)')

    def test_no_file_has_the_bytes_of_a_pinned_icon(self):
        pinned = {f['sha256'] for f in MANIFEST['files']}
        offenders = []
        for n in repo_files():
            p = REPO / n
            if not p.is_file() or p.stat().st_size > 600 * 1024 or n == 'pcmanfm/data/windows-icons-manifest.json':
                continue
            if p.suffix.lower() in ('.svg', '.png', '.ico', '.cur', '.icns', '.bmp', '.dat', '.bin', ''):
                if sha256(p) in pinned:
                    offenders.append(n)
        self.assertEqual(offenders, [])

    def test_no_png_or_svg_is_named_after_a_windows_icon_directory(self):
        pat = re.compile(r'(^|/)Icons/(applications|devices|emblems|files|folders|objects)/', re.I)
        self.assertEqual([n for n in repo_files() if pat.search(n) and not n.endswith(('.py', '.md', '.json', '.cpp', '.h', '.txt'))], [])

    def test_gitignore_keeps_them_out(self):
        text = (REPO / '.gitignore').read_text(encoding='utf-8')
        for line in ('*.ico', '*.cur', 'icons-windows/'):
            self.assertIn(line, text.split('\n'))

    def test_no_resource_embeds_an_ico(self):
        for rel in ('pcmanfm/CMakeLists.txt', 'CMakeLists.txt', 'tests/icons/CMakeLists.txt'):
            text = (REPO / rel).read_text(encoding='utf-8')
            self.assertNotRegex(text, r'\.ico\b', rel)
        self.assertEqual(list((REPO / 'pcmanfm').rglob('*.ico')), [])

    def test_packaging_does_not_ship_them(self):
        for rel in ('scripts/make-deb.sh', 'scripts/portable_prefix.py', 'scripts/make-portable-prefix.sh'):
            p = REPO / rel
            if p.exists():
                self.assertNotRegex(p.read_text(encoding='utf-8'), r'WindowsIcons|icons-windows|\.ico\b', rel)

    def test_the_manifest_is_the_only_data_file(self):
        data = sorted(p.name for p in (REPO / 'pcmanfm' / 'data').iterdir())
        self.assertEqual(data, ['windows-icons-manifest.json'])


class ManifestPolicy(unittest.TestCase):
    def test_endpoint_is_pinned_https_and_allow_listed(self):
        m = MANIFEST
        self.assertEqual(m['scheme'], 'https')
        self.assertEqual(m['host'], 'raw.githubusercontent.com')
        self.assertEqual(m['commit'], COMMIT)
        self.assertRegex(m['commit'], r'^[0-9a-f]{40}$')
        self.assertEqual(m['base_path'], '/HaydenReeve/WindowsIcons/' + COMMIT + '/')
        self.assertEqual(m['repository'], 'https://github.com/HaydenReeve/WindowsIcons')
        self.assertLessEqual(m['max_file_bytes'], 512 * 1024)
        self.assertLessEqual(m['max_total_bytes'], 8 * 1024 * 1024)

    def test_every_file_is_pinned(self):
        files = MANIFEST['files']
        self.assertTrue(30 <= len(files) <= 120, 'only the subset the app uses, never the 521 icons')
        seen = set()
        total = 0
        for f in files:
            self.assertRegex(f['path'], r'^Icons/[a-z]+(/[a-z]+)*/[a-z0-9]+\.ico$')
            self.assertNotIn('..', f['path'])
            self.assertRegex(f['sha256'], r'^[0-9a-f]{64}$')
            self.assertTrue(0 < f['size'] <= MANIFEST['max_file_bytes'], f['path'])
            self.assertNotIn(f['path'], seen)
            seen.add(f['path'])
            total += f['size']
        self.assertLessEqual(total, MANIFEST['max_total_bytes'])
        self.assertLess(total, 8 * 1024 * 1024, 'a few MB, never the 83 MB of the repository')

    def test_roles_point_at_listed_files_and_match_the_roles_table(self):
        listed = {f['path'] for f in MANIFEST['files']}
        used = set()
        for r in MANIFEST['roles']:
            self.assertIn(r['file'], listed, r['name'])
            used.add(r['file'])
        self.assertEqual(used, listed, 'every pinned file serves at least one role (nothing extra is downloaded)')
        table = {r['name']: r['file'] for r in ROLES['roles']}
        self.assertEqual({r['name']: r['file'] for r in MANIFEST['roles']}, table)

    def test_the_downloader_source_keeps_its_guards(self):
        src = (REPO / 'pcmanfm' / 'explorerwindowsicondownload.cpp').read_text(encoding='utf-8')
        icons = (REPO / 'pcmanfm' / 'explorerwindowsicons.cpp').read_text(encoding='utf-8')
        self.assertIn('ManualRedirectPolicy', src)
        self.assertNotRegex(src + icons, r'QProcess|system\(|popen|execv|dlopen')
        self.assertNotRegex(src, r'"http://')
        self.assertIn('kAllowedHost', (REPO / 'pcmanfm' / 'explorerwindowsicons.h').read_text(encoding='utf-8'))
        self.assertIn('rename', icons.lower())
        self.assertIn('lstat', icons)


class Attribution(unittest.TestCase):
    def test_fluent_mit_attribution_is_kept(self):
        self.assertEqual(sha256(REPO / 'icons' / 'fluent' / 'LICENSE'), FLUENT_LICENSE_SHA256)
        notices = (REPO / 'packaging' / 'THIRD_PARTY_NOTICES.md').read_text(encoding='utf-8')
        for needle in ('microsoft/fluentui-system-icons', 'MIT', 'Copyright (c) 2020 Microsoft Corporation', 'LICENSE.Fluent-MIT'):
            self.assertIn(needle, notices)
        notice = (REPO / 'icons' / 'fluent' / 'NOTICE').read_text(encoding='utf-8')
        for needle in ('microsoft/fluentui-system-icons', 'MIT License', '67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44'):
            self.assertIn(needle, notice)
        self.assertIn('LICENSE.Fluent-MIT', (REPO / 'scripts' / 'make-deb.sh').read_text(encoding='utf-8'))

    def test_notices_say_the_windows_icons_are_not_included(self):
        notices = (REPO / 'packaging' / 'THIRD_PARTY_NOTICES.md').read_text(encoding='utf-8')
        self.assertIn('NOT included, NOT redistributed', notices)
        for needle in ('property of Microsoft', 'HaydenReeve/WindowsIcons', COMMIT, 'declares no license', 'user'):
            self.assertIn(needle, notices)
        notice = (REPO / 'icons' / 'fluent' / 'NOTICE').read_text(encoding='utf-8')
        self.assertIn('never redistributed', notice)

    def test_readme_has_the_icons_section(self):
        readme = (REPO / 'README.md').read_text(encoding='utf-8')
        self.assertRegex(readme, r'(?m)^## Ícones$')
        sec = readme.split('## Ícones', 1)[1].split('\n## ', 1)[0]
        for needle in ('Fluent', 'MIT', 'Windows', 'Microsoft', 'não fazem parte deste software', 'HaydenReeve/WindowsIcons', '9442e3e',
                       'por conta e risco', 'Remover ícones baixados', 'icon-themes.md'):
            self.assertIn(needle, sec)


class CleanThemeIsGone(unittest.TestCase):
    def test_no_clean_assets_or_options(self):
        files = repo_files()
        self.assertEqual([n for n in files if n.startswith(('icons/clean/', 'tools/icons/render.py', 'tests/icons/fixtures/clean'))], [])
        self.assertEqual([n for n in files if re.search(r'icons-clean|icon-cleanroom|test_clean_|tst_clean', n)], [])
        self.assertNotIn('EXPLORER_ICON_THEME', (REPO / 'CMakeLists.txt').read_text(encoding='utf-8'))
        for rel in ('pcmanfm/CMakeLists.txt', 'tests/CMakeLists.txt', 'tests/icons/CMakeLists.txt'):
            self.assertNotRegex((REPO / rel).read_text(encoding='utf-8'), r'EXPLORER_ICON_THEME|icons/clean|clean_icons|CleanTheme', rel)
        pc = (REPO / 'pcmanfm').glob('*.cpp')
        for p in pc:
            self.assertNotRegex(p.read_text(encoding='utf-8'), r'cleanSetActive|hasCleanArt|setCleanIconSet|win11-clean', p.name)

    def test_the_docs_describe_two_themes(self):
        doc = (REPO / 'docs' / 'fidelity' / 'icon-themes.md').read_text(encoding='utf-8')
        for needle in ('Fluent', 'Windows', 'sha256', '9442e3ef014520d4337409a24be10b970a36d66b', 'Remover ícones baixados', 'ao vivo'.replace('ao vivo', 'na hora')):
            self.assertIn(needle, doc)


if __name__ == '__main__':
    unittest.main()
