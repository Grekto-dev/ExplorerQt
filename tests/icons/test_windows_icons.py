# SPDX-License-Identifier: GPL-2.0-or-later
"""Contract of the optional "Windows" icon theme (docs/fidelity/icon-themes.md).

* NO Windows icon is part of the repository: no tracked .ico/.cur/.icns, no tracked file whose bytes are one of the pinned icons, no icon
  data in a Qt resource; the only data file is the manifest (names, sizes, sha256).
* The manifest pins an https + raw.githubusercontent.com endpoint at a 40-hex commit, with a sha256 and a size for every file.
* The MIT attribution of the Fluent icons is kept; the notices say the Windows icons are NOT included nor redistributed, only downloaded by
  the user's choice.
* The redrawn art (icons/clean: the project's own hand-drawn SVGs) is layer 2 of the Windows theme, always compiled in; the old clean-theme
  SELECTION (build option, run-time set, checkbox) stays gone. Fluent is untouched by it.
"""
import hashlib
import json
import re
import subprocess
import sys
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
        self.assertRegex(readme, r'(?m)^## Windows icons$')
        sec = readme.split('## Windows icons', 1)[1].split('\n## ', 1)[0]
        for needle in ('Fluent', 'MIT', 'Windows', 'Microsoft', 'not part of this software', 'HaydenReeve/WindowsIcons', '9442e3e',
                       'at your own risk', 'Remove downloaded icons', 'icon-themes.md'):
            self.assertIn(needle, sec)


class RedrawnLayer(unittest.TestCase):
    """icons/clean is OUR art (clean room, hand-drawn): present, valid, deterministic, compiled in unconditionally, and not a selector any more."""

    def test_the_art_is_there_and_clean(self):
        svgs = sorted((REPO / 'icons' / 'clean' / 'svg').glob('*.svg'))
        self.assertGreaterEqual(len(svgs), 300)
        for tool in ('cleanroom_check.py', 'build_clean_theme.py'):
            args = [sys.executable, str(REPO / 'tools' / 'icons' / tool)] + (['--check'] if tool.startswith('build') else [])
            r = subprocess.run(args, capture_output=True, text=True, cwd=REPO)
            self.assertEqual(r.returncode, 0, (r.stdout + r.stderr)[-2000:])
        prov = json.loads((REPO / 'icons' / 'clean' / 'provenance.json').read_text(encoding='utf-8'))['icons']
        # never traced, never converted from a Windows file: hand-drawn, or handed over by the project owner (w23: the Options gear, icons/clean/source/)
        self.assertLessEqual({p['method'] for p in prov}, {'hand-drawn', 'user-supplied'})
        for p in prov:
            if p['method'] == 'user-supplied':
                # the supplied file is kept byte for byte in icons/clean/source/ and the entry carries ITS hash
                self.assertEqual(len(p['refs']), 1, p['id'])
                source = REPO / p['refs'][0]
                self.assertTrue(source.is_file() and source.parent == REPO / 'icons' / 'clean' / 'source', p['id'])
                self.assertEqual(sha256(source), p['ref_sha256'], p['id'])
                self.assertIn('usuário', p['author'])
        self.assertEqual({p['id'] for p in prov}, {p.stem for p in svgs})

    def test_it_is_always_compiled_and_never_a_selector(self):
        cmake = (REPO / 'pcmanfm' / 'CMakeLists.txt').read_text(encoding='utf-8')
        self.assertRegex(cmake, r'(?m)^explorer_generate_clean_theme\(')          # not inside an if(): always compiled
        self.assertIn('redrawn_icons', cmake)
        self.assertNotIn('EXPLORER_ICON_THEME', (REPO / 'CMakeLists.txt').read_text(encoding='utf-8'))
        for rel in ('pcmanfm/CMakeLists.txt', 'tests/CMakeLists.txt', 'tests/icons/CMakeLists.txt'):
            self.assertIsNone(re.search(r'EXPLORER_ICON_THEME|clean_icons', (REPO / rel).read_text(encoding='utf-8')), rel)
        for p in (REPO / 'pcmanfm').glob('*.cpp'):
            self.assertIsNone(re.search(r'cleanSetActive|hasCleanArt|setCleanIconSet|win11-clean|cleanIconSet', p.read_text(encoding='utf-8')), p.name)
        self.assertEqual([n for n in repo_files() if re.search(r'test_clean_|tst_clean', n)], [])
        # the theme names of the redrawn layer never collide with Fluent's
        theme = (REPO / 'tools' / 'icons' / 'build_clean_theme.py').read_text(encoding='utf-8')
        self.assertIn("'win11-redrawn'", theme)

    def test_the_docs_table_is_the_generated_one_and_the_counts_add_up(self):
        r = subprocess.run([sys.executable, str(REPO / 'tools' / 'icons' / 'role_sources.py'), '--check'], capture_output=True, text=True, cwd=REPO)
        self.assertEqual(r.returncode, 0, r.stdout[-500:])
        table = json.loads(subprocess.run([sys.executable, str(REPO / 'tools' / 'icons' / 'role_sources.py'), '--json'], capture_output=True, text=True, cwd=REPO).stdout)
        c = table['counts']
        self.assertEqual(sum(c.values()), len(table['roles']))
        # our drawing goes first: a downloaded file answers only a role the project has not drawn; every role of the manifest is in the table as one of the two
        drawn = {e['name'] for e in json.loads((REPO / 'icons' / 'clean' / 'mapping.json').read_text(encoding='utf-8'))['icons'] if e.get('file')}
        downloadable = {x['name'] for x in ROLES['roles']}
        for row in table['roles']:
            self.assertEqual(row['source'] == 'redrawn', row['role'] in drawn, row['role'])
            self.assertEqual(row['source'] == 'hayden', row['role'] in downloadable - drawn, row['role'])
            self.assertEqual(bool(row['also_downloaded']), row['role'] in downloadable & drawn, row['role'])
        self.assertEqual(c['hayden'] + sum(1 for row in table['roles'] if row['also_downloaded']), len(downloadable))

    def test_the_notices_call_it_own_work_and_keep_fluent_mit(self):
        notices = (REPO / 'packaging' / 'THIRD_PARTY_NOTICES.md').read_text(encoding='utf-8')
        self.assertIn('icons/clean', notices)
        self.assertIn('own work', notices)
        self.assertIn('MIT', notices)
        self.assertEqual(hashlib.sha256((REPO / 'icons' / 'fluent' / 'LICENSE').read_bytes()).hexdigest(), FLUENT_LICENSE_SHA256)

    def test_the_docs_describe_the_three_layers(self):
        doc = (REPO / 'docs' / 'fidelity' / 'icon-themes.md').read_text(encoding='utf-8')
        for needle in ('Fluent', 'Windows', 'sha256', '9442e3ef014520d4337409a24be10b970a36d66b', 'Remover ícones baixados', 'immediately', 'redraw', 'Hayden', 'three layers'):
            self.assertIn(needle, doc)


# w41: the system drive ("Windows (C:)") of the Windows theme is the owner's Tux-on-a-drive drawing; the downloaded icon whose picture is the
# Windows logo is out of the manifest for good.
LOGO_FILE = 'Icons/devices/drives/windows.ico'
LOGO_FILE_SHA256 = 'd29bad76a0aa174d74f66dd3f937b779f0321d0566a0af5751d94ba459b0dbcc'   # kept only to prove nothing in the repository is that file
TUX_SOURCE_SHA256 = 'ead53fb5d9cb622989470cb7c9fb4c10c07805b8d2d7bef2aaf367efe3994711'


class SystemDriveIsTheOwnersTux(unittest.TestCase):
    def test_the_manifest_has_forty_files_and_not_the_logo_file(self):
        self.assertEqual(len(MANIFEST['files']), 40)
        self.assertEqual(len({f['path'] for f in MANIFEST['files']}), 40)
        self.assertNotIn(LOGO_FILE, {f['path'] for f in MANIFEST['files']})
        self.assertNotIn(LOGO_FILE_SHA256, {f['sha256'] for f in MANIFEST['files']})
        self.assertNotIn('drive-system', {r['name'] for r in MANIFEST['roles']})
        self.assertNotIn(LOGO_FILE, {r['file'] for r in MANIFEST['roles']})
        self.assertNotIn('drive-system', {r['name'] for r in ROLES['roles']})
        self.assertNotIn(LOGO_FILE, {r['file'] for r in ROLES['roles']})
        self.assertNotIn('windows.ico', MANIFEST_PATH.read_text(encoding='utf-8'))
        self.assertNotIn('windows.ico', ROLES_PATH.read_text(encoding='utf-8'))

    def test_the_limits_agree_with_the_files(self):
        total = sum(f['size'] for f in MANIFEST['files'])
        self.assertEqual(total, 2673814)                       # the 41-file total (2728288) minus the 54474 bytes of the retired file
        self.assertLessEqual(total, MANIFEST['max_total_bytes'])
        self.assertLessEqual(max(f['size'] for f in MANIFEST['files']), MANIFEST['max_file_bytes'])
        self.assertEqual(MANIFEST['max_file_bytes'], 512 * 1024)
        self.assertEqual(MANIFEST['max_total_bytes'], 8 * 1024 * 1024)

    def test_the_retired_file_is_refused_by_the_generator_and_by_the_app(self):
        gen = (REPO / 'tools' / 'icons' / 'build_windows_manifest.py').read_text(encoding='utf-8')
        self.assertRegex(gen, r"RETIRED = \('" + re.escape(LOGO_FILE) + r"',\)")
        self.assertIn('names a retired file', gen)
        cpp = (REPO / 'pcmanfm' / 'explorerwindowsicons.cpp').read_text(encoding='utf-8')
        self.assertIn('QStringLiteral("' + LOGO_FILE + '")', cpp)
        self.assertIn('retiredFiles().contains(f.path)', cpp)
        self.assertIn('removeRetiredFiles(cacheRoot())', cpp)

    def test_nothing_in_the_repository_is_the_logo_file(self):
        offenders = []
        for n in repo_files():
            p = REPO / n
            if p.is_file() and p.stat().st_size <= 600 * 1024 and sha256(p) == LOGO_FILE_SHA256:
                offenders.append(n)
        self.assertEqual(offenders, [])

    def test_the_owners_file_is_kept_byte_for_byte_and_the_shipped_art_is_its_derivation(self):
        source = REPO / 'icons' / 'clean' / 'source' / 'tux-drive-owner.svg'
        self.assertEqual(sha256(source), TUX_SOURCE_SHA256)
        text = source.read_text(encoding='utf-8')
        self.assertEqual(text.count('feGaussianBlur'), 2)      # the original keeps its two blur filters
        r = subprocess.run([sys.executable, str(REPO / 'tools' / 'icons' / 'derive_tux_drive.py'), '--check'], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr[-500:])

    def test_the_shipped_art_is_the_system_drive_of_the_redrawn_layer(self):
        svg = (REPO / 'icons' / 'clean' / 'svg' / 'drive-system.svg').read_text(encoding='utf-8')
        for token in ('<filter', 'filter=', 'feGaussianBlur'):
            self.assertNotIn(token, svg)
        self.assertIn('viewBox="0 0 1254 1254"', svg)
        for token in ('url(#glow)', 'url(#led)', 'url(#gold)', 'url(#black)', 'url(#metal)'):
            self.assertIn(token, svg)
        self.assertFalse((REPO / 'icons' / 'clean' / 'svg' / 'drive-system@16.svg').exists())
        self.assertFalse((REPO / 'icons' / 'clean' / 'svg' / 'drive-system.dark.svg').exists())     # the same drawing in both schemes
        entry = {e['name']: e for e in json.loads((REPO / 'icons' / 'clean' / 'mapping.json').read_text(encoding='utf-8'))['icons']}['drive-system']
        self.assertEqual(entry['file'], 'drive-system.svg')
        self.assertTrue(entry['colored'])
        self.assertNotIn('sizes', entry)
        prov = {p['id']: p for p in json.loads((REPO / 'icons' / 'clean' / 'provenance.json').read_text(encoding='utf-8'))['icons']}
        self.assertEqual(prov['drive-system']['method'], 'user-supplied')
        self.assertEqual(prov['drive-system']['ref_sha256'], TUX_SOURCE_SHA256)
        self.assertNotIn('drive-system@16', prov)

    def test_the_credit_and_the_licence_are_written_down(self):
        notices = (REPO / 'packaging' / 'THIRD_PARTY_NOTICES.md').read_text(encoding='utf-8')
        readme = (REPO / 'icons' / 'clean' / 'source' / 'README.md').read_text(encoding='utf-8')
        for text in (notices, readme):
            self.assertIn('Tux', text)
            self.assertIn('Larry Ewing', text)
            self.assertIn('GPL-2.0-or-later', text)
        self.assertIn(TUX_SOURCE_SHA256, readme)
        self.assertTrue(readme.startswith('<!-- SPDX-License-Identifier: GPL-2.0-or-later -->'))

    def test_the_reference_pictures_of_the_original_are_there(self):
        ref = REPO / 'tests' / 'icons' / 'data' / 'tux-reference'
        self.assertEqual(sorted(p.name for p in ref.glob('*.png')), sorted('tux-%d.png' % n for n in (16, 20, 24, 32, 48, 64, 256)))


if __name__ == '__main__':
    unittest.main()
