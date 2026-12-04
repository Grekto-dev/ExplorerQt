# SPDX-License-Identifier: GPL-2.0-or-later
"""Contract tests for the Fluent UI System Icons (MIT) integration: mapping, manifest, licence, palette, theme."""
import hashlib
import json
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
FLUENT = REPO / 'icons' / 'fluent'
SCRIPTS = REPO / 'scripts'
MAPPING = json.loads((FLUENT / 'mapping.json').read_text(encoding='utf-8'))
MANIFEST = json.loads((FLUENT / 'manifest.json').read_text(encoding='utf-8')) if (FLUENT / 'manifest.json').exists() else {}
PALETTE = json.loads((FLUENT / 'palette.json').read_text(encoding='utf-8')) if (FLUENT / 'palette.json').exists() else {}
SHA = '67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44'
LIGHT_BG, DARK_BG = '#FFFFFF', '#202020'
# Real chrome / list / hover / selection surfaces of the two schemes (contrast must hold on every one, not only on the page background).
LIGHT_SURFACES = ['#FFFFFF', '#F9F9F9', '#F3F3F3', '#E6E6E6']
DARK_SURFACES = ['#202020', '#272727', '#2B2B2B', '#323232']
# sha256 of the MIT LICENSE of microsoft/fluentui-system-icons @ 67e6dec (literal, NOT derived from our own manifest).
FLUENT_LICENSE_SHA256_LITERAL = '69bc45dc42b9acb96a69823adbc6ae538374e3c0bde169b855b32c48eaaef52f'
FOLDER_REFERENCE = REPO.parents[2] / '.state/fidelity/reference/phase5/light-20261114T193431Z/crops/A03.png'

REQUIRED_USAGE = [
    # chrome / actions
    'back', 'forward', 'up', 'refresh', 'search', 'new', 'cut', 'copy', 'paste', 'rename', 'share', 'delete', 'sort', 'view',
    'more', 'properties', 'open', 'tab-close', 'tab-new', 'chevron-right', 'chevron-left', 'chevron-down', 'chevron-up',
    'expand', 'collapse', 'minimize', 'maximize', 'restore', 'close', 'panel-nav', 'panel-details', 'panel-preview',
    'sort-asc', 'sort-desc', 'filter', 'new-folder', 'link', 'see-more', 'plus',
    # places
    'home', 'desktop', 'downloads', 'documents', 'pictures', 'music', 'videos', 'computer', 'drive', 'usb', 'network',
    'trash', 'onedrive', 'favorites', 'shared-folder',
    # folders and file types
    'folder', 'folder-open', 'folder-empty', 'document-generic', 'text-document', 'spreadsheet', 'presentation', 'pdf', 'image',
    'audio', 'video', 'archive', 'code', 'executable', 'csv', 'shortcut', 'font', 'database', 'disk-image', 'unknown',
]
THEME_NAMES = ['inode-directory', 'folder', 'text-x-generic', 'application-pdf', 'image-x-generic', 'audio-x-generic',
               'video-x-generic', 'application-zip', 'user-home', 'user-desktop', 'user-trash', 'drive-harddisk', 'computer',
               'folder-documents']


def sha256(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def luminance(hex_color):
    channels = [int(hex_color[i:i + 2], 16) / 255 for i in (1, 3, 5)]
    lin = [c / 12.92 if c <= 0.03928 else ((c + 0.055) / 1.055) ** 2.4 for c in channels]
    return 0.2126 * lin[0] + 0.7152 * lin[1] + 0.0722 * lin[2]


def contrast(a, b):
    la, lb = sorted((luminance(a), luminance(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


def build_theme(out):
    return subprocess.run([sys.executable, str(SCRIPTS / 'build_fluent_theme.py'), '--out', str(out)], capture_output=True, text=True)


class MappingAndManifest(unittest.TestCase):
    def test_every_required_usage_name_is_mapped(self):
        names = {e['name'] for e in MAPPING['icons']}
        self.assertEqual([n for n in REQUIRED_USAGE if n not in names], [])

    def test_upstream_is_pinned_to_the_exact_commit(self):
        self.assertEqual(MAPPING['upstream']['sha'], SHA)
        self.assertEqual(MAPPING['upstream']['license'], 'MIT')
        self.assertEqual(MAPPING['upstream']['repo'], 'https://github.com/microsoft/fluentui-system-icons')

    def test_mapping_resolves_to_existing_files_with_manifest_sha256(self):
        for entry in MAPPING['icons']:
            path = FLUENT / 'svg' / entry['file']
            self.assertTrue(path.is_file(), entry['name'])
            self.assertEqual(sha256(path), MANIFEST['files'][entry['file']]['sha256'], entry['name'])
            self.assertTrue(entry['upstream_path'].endswith('/SVG/' + entry['file']), entry['name'])

    def test_approximate_entries_state_their_reason(self):
        approx = [e for e in MAPPING['icons'] if e['approximate']]
        self.assertTrue(approx)
        for entry in approx:
            self.assertTrue(entry.get('reason'), entry['name'])

    def test_no_file_outside_the_manifest_and_all_from_upstream(self):
        on_disk = {p.name for p in (FLUENT / 'svg').iterdir()}
        self.assertEqual(on_disk, set(MANIFEST['files']))
        for name, meta in MANIFEST['files'].items():
            self.assertEqual(meta['origin'], 'fluentui-system-icons@' + SHA, name)
            self.assertEqual(sha256(FLUENT / 'svg' / name), meta['sha256'], name)
            self.assertTrue(re.fullmatch(r'ic_fluent_[a-z0-9_]+_\d+_(regular|filled)\.svg', name), name)
        listed = {p.name for p in FLUENT.iterdir()}
        self.assertEqual(listed - {'svg', 'mapping.json', 'manifest.json', 'palette.json', 'LICENSE', 'NOTICE', 'FluentTheme.cmake'}, set())
        for p in (FLUENT / 'svg').iterdir():
            text = p.read_text(encoding='utf-8')
            self.assertNotIn('<script', text)
            self.assertNotIn('href=', text)
            self.assertNotIn('Segoe', text)

    def test_every_mapped_alias_is_unique(self):
        seen = {}
        for e in MAPPING['icons']:
            for n in [e['name']] + e['aliases']:
                self.assertNotIn(n, seen, f"{n} used by {e['name']} and {seen.get(n)}")
                seen[n] = e['name']


class Licence(unittest.TestCase):
    def test_mit_text_with_microsoft_copyright_is_preserved_and_pinned(self):
        text = (FLUENT / 'LICENSE').read_text(encoding='utf-8')
        self.assertIn('MIT License', text)
        self.assertIn('Copyright (c) 2020 Microsoft Corporation', text)
        self.assertEqual(sha256(FLUENT / 'LICENSE'), FLUENT_LICENSE_SHA256_LITERAL)
        self.assertEqual(sha256(FLUENT / 'LICENSE'), MANIFEST['license']['sha256'])
        self.assertEqual(MANIFEST['license']['origin'], 'fluentui-system-icons@' + SHA)

    def test_notice_names_commit_and_files(self):
        notice = (FLUENT / 'NOTICE').read_text(encoding='utf-8')
        self.assertIn(SHA, notice)
        self.assertIn('microsoft/fluentui-system-icons', notice)
        self.assertIn('ic_fluent_folder_24_filled.svg', notice)
        self.assertNotIn('Segoe', notice.replace('Segoe Fluent Icons / Segoe UI Variable are NOT used', ''))

    def test_packaging_installs_the_fluent_licence_with_a_pinned_hash(self):
        sys.path.insert(0, str(SCRIPTS))
        import pkg_licenses
        self.assertIn('LICENSE.Fluent-MIT', pkg_licenses.REQUIRED_DOCS)
        self.assertEqual(pkg_licenses.FLUENT_LICENSE_SHA256, FLUENT_LICENSE_SHA256_LITERAL)
        self.assertEqual(pkg_licenses.FLUENT_LICENSE_SHA256, sha256(FLUENT / 'LICENSE'))
        with tempfile.TemporaryDirectory() as tmp:
            dest = Path(tmp) / 'doc'
            qt = Path(tmp) / 'qt'
            (qt / 'LICENSES').mkdir(parents=True)
            for n in ('LGPL-3.0-only.txt', 'GPL-3.0-only.txt'):
                (qt / 'LICENSES' / n).write_text('x' * 300)
            pkg_licenses.install_license_docs(dest, REPO, qt)
            self.assertEqual(sha256(dest / 'LICENSE.Fluent-MIT'), pkg_licenses.FLUENT_LICENSE_SHA256)

    def test_attribution_documents_mention_fluent(self):
        for rel in ('packaging/THIRD_PARTY_NOTICES.md', 'packaging/debian-copyright', 'README.md', 'docs/fidelity/icons.md', 'docs/ARCHITECTURE.md'):
            self.assertIn('fluentui-system-icons', (REPO / rel).read_text(encoding='utf-8'), rel)
        self.assertIn('LICENSE.Fluent-MIT', (REPO / 'scripts/make-deb.sh').read_text(encoding='utf-8'))

    FALSE_CLAIMS = [
        r'no microsoft (font|asset)', r'sem (qualquer )?recursos? (da )?microsoft', r'recursos? vetoria\w* originai', r'[ií]cones? originai',
        r'original icons?', r'reconstru[cç][õo]es? originai', r'bundled original', r'escolha[^.\n]{0,20}original', r'recria[cç][õo]es[^.\n]{0,30}autora',
        r'desenhos originais', r'original colou?r', r'tratamento de cor original', r'no third-party icon', r'sem [ií]cones de terceiros',
    ]

    @staticmethod
    def tracked_text_files():
        r = subprocess.run(['git', '-C', str(REPO), 'ls-files', '-z'], capture_output=True, text=True)
        names = [n for n in r.stdout.split('\0') if n] if r.returncode == 0 else [
            str(p.relative_to(REPO)) for p in REPO.rglob('*') if p.is_file() and not {'.state', '.deps', '.git', '__pycache__'} & set(p.parts)]
        skip_prefix = ('patches/', 'packaging/licenses/', '.state/')
        skip = {'README.upstream.md', 'tests/icons/test_fluent_icons.py', 'AUTHORS', 'CHANGELOG'}
        for n in names:
            if n.startswith(skip_prefix) or n in skip or n.endswith(('.svg', '.png', '.jpg', '.ico', '.qm', '.ts', '.deb', '.gz')):
                continue
            path = REPO / n
            if path.is_file():
                yield n, path.read_text(encoding='utf-8', errors='replace')

    def test_no_file_of_the_repository_makes_a_false_original_or_no_microsoft_asset_claim(self):
        scanned = 0
        hits = []
        for name, text in self.tracked_text_files():
            scanned += 1
            for pattern in self.FALSE_CLAIMS:
                for m in re.finditer(pattern, text, re.I):
                    hits.append(f'{name}: {m.group(0)!r}')
        self.assertGreater(scanned, 200)       # README, docs, packaging, scripts, sources, tests: the whole repository
        self.assertEqual(hits, [])

    def test_icons_readme_describes_the_fluent_tests_not_the_removed_hand_drawn_ones(self):
        text = (REPO / 'tests/icons/README.md').read_text(encoding='utf-8')
        for stale in ('observedToolbarStatesRenderExplicitColors', 'EXPLORER_ICONS_STATE_ARTIFACTS', '40 PNGs', 'make_state_sheet'):
            self.assertNotIn(stale, text)
        for current in ('Fluent', 'test_fluent_icons.py', 'tst_explorericons', 'tst_fluentapp', '67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44'):
            self.assertIn(current, text)
        self.assertFalse((REPO / 'tests/icons/make_state_sheet.py').exists())

    def test_debian_copyright_covers_the_glyphs_and_carries_the_full_mit_text(self):
        text = (REPO / 'packaging/debian-copyright').read_text(encoding='utf-8')
        stanza = next(s for s in text.split('\n\n') if 'Fluent UI System Icons' in s and s.startswith('Files:'))
        files = stanza.split('Copyright:')[0]
        self.assertIn('icons/fluent/svg/*', files)                                   # the glyphs themselves (source form)
        self.assertIn('opt/explorerqt/libexec/explorerqt', files)      # the binary that embeds them
        self.assertIn('MIT', stanza.split('Comment:')[0])
        paragraph = next(s for s in text.split('\n\n') if s.startswith('License: MIT'))
        body = (FLUENT / 'LICENSE').read_text(encoding='utf-8').split('\n\n', 2)[2]    # licence text without title/copyright
        flat = lambda t: re.sub(r'\s+', ' ', t.replace('\n .\n', '\n').replace('\n .', '\n')).strip()
        self.assertIn(flat(body.split('\n\n')[0]), flat(paragraph))
        for chunk in body.split('\n\n'):
            self.assertIn(flat(chunk), flat(paragraph))
        self.assertIn('Copyright (c) 2020 Microsoft Corporation', text)

    def test_palette_docs_say_inspired_by_fluent_tokens(self):
        text = (REPO / 'docs/fidelity/icons.md').read_text(encoding='utf-8')
        self.assertIn('inspired by the Fluent tokens', text)
        self.assertNotIn('inicial e original', text)
        self.assertNotIn('initial and original', text)


class NoBrandArtwork(unittest.TestCase):
    def test_legacy_theme_has_no_onedrive_brand_mark(self):
        self.assertFalse((REPO / 'icons/explorer/scalable/places/onedrive.svg').exists())
        for p in (REPO / 'icons/explorer').rglob('*'):
            if p.is_file():
                text = p.read_text(encoding='utf-8', errors='replace').lower()
                self.assertNotIn('onedrive', text, p)
                self.assertNotIn('#138be2', text, p)

    def test_cloud_place_is_the_generic_fluent_cloud_glyph(self):
        entry = next(e for e in MAPPING['icons'] if e['name'] == 'onedrive')
        self.assertEqual((entry['fluent'], entry['file']), ('Cloud', 'ic_fluent_cloud_24_filled.svg'))
        self.assertIn('cloud', entry['aliases'])


class Palette(unittest.TestCase):
    def test_every_category_has_light_and_dark_colour(self):
        cats = {e['category'] for e in MAPPING['icons']}
        self.assertEqual(sorted(cats - set(PALETTE['categories'])), [])
        for cat, colours in PALETTE['categories'].items():
            for scheme in ('light', 'dark'):
                self.assertRegex(colours[scheme], r'^#[0-9A-Fa-f]{6}$', f'{cat}/{scheme}')

    def test_glyph_contrast_is_at_least_3_to_1_on_every_real_surface(self):
        every = dict(PALETTE['categories'])
        every.update({'override:' + k: v for k, v in PALETTE['overrides'].items()})
        self.assertEqual(PALETTE['backgrounds'], {'light': LIGHT_BG, 'dark': DARK_BG})
        self.assertEqual(PALETTE['surfaces'], {'light': LIGHT_SURFACES, 'dark': DARK_SURFACES})
        for cat, colours in every.items():
            for bg in LIGHT_SURFACES:
                self.assertGreaterEqual(contrast(colours['light'], bg), 3.0, f"{cat} light {colours['light']} on {bg}")
            for bg in DARK_SURFACES:
                self.assertGreaterEqual(contrast(colours['dark'], bg), 3.0, f"{cat} dark {colours['dark']} on {bg}")

    def test_light_folder_is_a_vivid_yellow_fill_whose_outline_carries_the_contrast(self):
        fill = PALETTE['fills']['folder']['light']
        outline = PALETTE['categories']['folder']['light']
        r, g, b = (int(fill[i:i + 2], 16) for i in (1, 3, 5))
        self.assertTrue(r >= 240 and 180 <= g <= 235 and b <= 130, fill)     # vivid yellow, not mustard/brown
        self.assertLess(contrast(fill, '#FFFFFF'), 3.0)                       # the fill alone could never pass 3:1 ...
        for bg in LIGHT_SURFACES:
            self.assertGreaterEqual(contrast(outline, bg), 3.0, f'outline {outline} on {bg}')   # ... the outline does
        r, g, b = (int(outline[i:i + 2], 16) for i in (1, 3, 5))
        self.assertTrue(r > g > b and r < 0xB0, outline)                      # dark amber outline

    def test_folder_fill_is_the_one_measured_in_the_windows_reference(self):
        if not FOLDER_REFERENCE.is_file():
            self.skipTest('reference capture not present (ignored, local-only evidence)')
        from PIL import Image
        import statistics
        im = Image.open(FOLDER_REFERENCE).convert('RGB')
        px = [im.getpixel((x, y)) for y in range(168, 192) for x in range(175, 200)]
        px = [p for p in px if p[0] > 200 and p[2] < 150 and p[0] - p[2] > 90]
        self.assertGreater(len(px), 100)
        median = '#%02X%02X%02X' % tuple(int(statistics.median(ch)) for ch in zip(*px))
        self.assertEqual(PALETTE['fills']['folder']['light'], median)
        self.assertEqual(PALETTE['fills']['folder']['measured_from'].split('#')[0].strip(), 'light-20261114T193431Z/crops/A03.png')

    def test_folder_stays_yellowish_in_both_schemes(self):
        for scheme in ('light', 'dark'):
            c = PALETTE['fills']['folder'][scheme] if scheme in PALETTE['fills']['folder'] else PALETTE['categories']['folder'][scheme]
            r, g, b = (int(c[i:i + 2], 16) for i in (1, 3, 5))
            self.assertTrue(r > g > b and r - b > 100 and g > 150, c)


class GeneratedTheme(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.out = Path(cls.tmp.name) / 'a'
        cls.result = build_theme(cls.out)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_builder_succeeds(self):
        self.assertEqual(self.result.returncode, 0, self.result.stderr)

    def test_two_valid_themes_with_directories_for_every_context(self):
        for theme in ('win11-fluent', 'win11-fluent-dark'):
            index = (self.out / theme / 'index.theme').read_text(encoding='utf-8')
            self.assertIn('[Icon Theme]', index)
            dirs = re.search(r'^Directories=(.*)$', index, re.M).group(1).split(',')
            self.assertEqual(sorted(dirs), ['scalable/actions', 'scalable/mimetypes', 'scalable/places'])
            for d in dirs:
                self.assertIn(f'[{d}]', index)
                self.assertTrue((self.out / theme / d).is_dir())
            self.assertIn('MIT', index)
            self.assertIn('Inherits=hicolor', index)

    def test_freedesktop_names_exist_non_empty_in_both_schemes(self):
        for theme in ('win11-fluent', 'win11-fluent-dark'):
            for name in THEME_NAMES + REQUIRED_USAGE:
                hits = [p for p in (self.out / theme / 'scalable').glob(f'*/{name}.svg') if p.stat().st_size > 100]
                self.assertEqual(len(hits), 1, f'{theme}: {name}')

    def test_names_json_lists_every_name_and_alias_with_its_directory(self):
        names = json.loads((self.out / 'names.json').read_text(encoding='utf-8'))
        expected = {n: f"{e['context']}/{e['name']}" for e in MAPPING['icons'] for n in [e['name']] + e['aliases']}
        self.assertEqual(names, expected)
        for n, target in names.items():
            ctx = target.split('/')[0]
            self.assertTrue((self.out / 'win11-fluent' / 'scalable' / ctx / f'{n}.svg').is_file(), n)
            self.assertTrue((self.out / 'win11-fluent' / 'scalable' / f'{target}.svg').is_file(), n)

    def test_folder_and_inode_directory_are_the_same_artwork(self):
        for theme in ('win11-fluent', 'win11-fluent-dark'):
            a = (self.out / theme / 'scalable/places/folder.svg').read_bytes()
            self.assertEqual(a, (self.out / theme / 'scalable/places/inode-directory.svg').read_bytes())

    def test_colours_come_from_the_palette_and_differ_between_schemes(self):
        for scheme, theme in (('light', 'win11-fluent'), ('dark', 'win11-fluent-dark')):
            for cat, name in (('folder', 'folder'), ('pdf', 'application-pdf'), ('spreadsheet', 'x-office-spreadsheet')):
                svg = next((self.out / theme / 'scalable').glob(f'*/{name}.svg')).read_text(encoding='utf-8')
                self.assertIn(f'fill="{PALETTE["categories"][cat][scheme].upper()}"', svg.replace(f'fill="{PALETTE["categories"][cat][scheme].lower()}"', f'fill="{PALETTE["categories"][cat][scheme].upper()}"'))
                self.assertNotIn('#212121', svg)
        light = (self.out / 'win11-fluent/scalable/places/folder.svg').read_bytes()
        dark = (self.out / 'win11-fluent-dark/scalable/places/folder.svg').read_bytes()
        self.assertNotEqual(light, dark)

    def test_light_folder_composes_the_yellow_filled_glyph_under_the_dark_regular_outline(self):
        fill = PALETTE['fills']['folder']['light'].upper()
        outline = PALETTE['categories']['folder']['light'].upper()
        for name in ('folder', 'inode-directory', 'folder-open'):
            svg = (self.out / 'win11-fluent/scalable/places' / f'{name}.svg').read_text(encoding='utf-8')
            self.assertEqual(svg.count('<path'), 2, name)
            self.assertLess(svg.index(f'fill="{fill}"'), svg.index(f'fill="{outline}"'), name)   # fill first, outline on top
            self.assertNotIn('#212121', svg)
        dark = (self.out / 'win11-fluent-dark/scalable/places/folder.svg').read_text(encoding='utf-8')
        self.assertEqual(dark.count('<path'), 1)                    # no outline needed on dark surfaces
        self.assertIn(f'fill="{PALETTE["categories"]["folder"]["dark"].upper()}"', dark)

    def test_composite_sources_are_pinned_like_every_other_file(self):
        for e in MAPPING['icons']:
            if 'outline_file' in e:
                self.assertIn(e['outline_file'], MANIFEST['files'])
                self.assertTrue((FLUENT / 'svg' / e['outline_file']).is_file())
                self.assertTrue(e['outline_upstream_path'].endswith('/SVG/' + e['outline_file']))
        self.assertEqual({e['name'] for e in MAPPING['icons'] if 'outline_file' in e}, {'folder', 'folder-open'})

    def test_build_is_deterministic(self):
        with tempfile.TemporaryDirectory() as tmp:
            second = Path(tmp) / 'b'
            self.assertEqual(build_theme(second).returncode, 0)
            def snapshot(root):
                return {str(p.relative_to(root)): sha256(p) for p in sorted(root.rglob('*')) if p.is_file()}
            self.assertEqual(snapshot(self.out), snapshot(second))

    def test_builder_refuses_to_write_outside_a_task_directory_it_was_given_as_file(self):
        bad = subprocess.run([sys.executable, str(SCRIPTS / 'build_fluent_theme.py'), '--out', '/'], capture_output=True, text=True)
        self.assertNotEqual(bad.returncode, 0)


class Fetcher(unittest.TestCase):
    def test_offline_check_verifies_every_file_against_the_manifest(self):
        r = subprocess.run([sys.executable, str(SCRIPTS / 'fetch_fluent_icons.py'), '--check'], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_check_detects_a_tampered_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            svg = Path(tmp) / 'svg'
            svg.mkdir()
            for p in (FLUENT / 'svg').iterdir():
                (svg / p.name).write_bytes(p.read_bytes())
            victim = svg / 'ic_fluent_folder_24_filled.svg'
            victim.write_text(victim.read_text() + '<!-- x -->')
            r = subprocess.run([sys.executable, str(SCRIPTS / 'fetch_fluent_icons.py'), '--check', '--svg-dir', str(svg)], capture_output=True, text=True)
            self.assertNotEqual(r.returncode, 0)
            self.assertIn('ic_fluent_folder_24_filled.svg', r.stdout + r.stderr)


def load_fetcher():
    import importlib.util
    spec = importlib.util.spec_from_file_location('fetch_fluent_icons_under_test', SCRIPTS / 'fetch_fluent_icons.py')
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


class FetcherSecurity(unittest.TestCase):
    """fetch_fluent_icons.py must never turn mapping data into a path outside the project or an unbounded download."""

    def setUp(self):
        self.fetch = load_fetcher()
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.project = Path(self.tmp.name).resolve() / 'project'
        (self.project / 'icons' / 'fluent').mkdir(parents=True)

    def mapping(self, **override):
        entry = {'name': 'x', 'file': 'ic_fluent_ok_24_regular.svg', 'upstream_path': 'assets/Ok/SVG/ic_fluent_ok_24_regular.svg'}
        entry.update(override.pop('entry', {}))
        data = {'upstream': {'sha': SHA, 'license_file': 'LICENSE'}, 'icons': [entry]}
        data['upstream'].update(override)
        return data

    def run_main(self, mapping, *args):
        (self.project / 'icons' / 'fluent' / 'mapping.json').write_text(json.dumps(mapping), encoding='utf-8')
        self.fetch.REPO = self.project
        self.fetch.FLUENT = self.project / 'icons' / 'fluent'
        old = sys.argv
        sys.argv = ['fetch_fluent_icons.py', '--cache', str(self.project / '.state' / 'c'), '--svg-dir', str(self.project / 'icons' / 'fluent' / 'svg'), *args]
        try:
            with self.assertRaises(SystemExit) as cm:
                self.fetch.main()
        finally:
            sys.argv = old
        return cm.exception.code

    def written_outside(self):
        return sorted(p.name for p in Path(self.tmp.name).iterdir() if p.name != 'project')

    def test_names_must_match_the_strict_pattern(self):
        for bad in ('../../../evil.svg', '..\\evil.svg', 'ic_fluent_x.svg/../../evil.svg', 'IC_FLUENT_X.svg', 'ic_fluent_x.png', 'ic_fluent_.svg',
                    '/etc/passwd', 'ic_fluent_x.svg\n', 'ic_fluent_a b.svg'):
            with self.subTest(name=bad):
                with self.assertRaises(SystemExit):
                    self.fetch.validate_mapping(self.mapping(entry={'file': bad, 'upstream_path': 'assets/A/SVG/' + bad}))
        self.fetch.validate_mapping(self.mapping())

    def test_sha_must_be_40_lowercase_hex(self):
        for bad in ('../../x', SHA[:39], SHA + '0', SHA.upper(), 'g' * 40, ''):
            with self.subTest(sha=bad):
                with self.assertRaises(SystemExit):
                    self.fetch.validate_mapping(self.mapping(sha=bad))

    def test_upstream_path_must_be_a_plain_svg_path_for_the_same_file(self):
        for bad in ('assets/Ok/SVG/../../../x.svg', 'https://evil/x', 'assets/Ok/SVG/ic_fluent_other_24_regular.svg', 'assets//SVG/ic_fluent_ok_24_regular.svg'):
            with self.subTest(path=bad):
                with self.assertRaises(SystemExit):
                    self.fetch.validate_mapping(self.mapping(entry={'upstream_path': bad}))

    def test_update_manifest_with_a_traversing_name_writes_nothing_outside_the_project(self):
        evil = '../../../evil.svg'
        code = self.run_main(self.mapping(entry={'file': evil, 'upstream_path': 'assets/A/SVG/' + evil}), '--update-manifest', '--offline')
        self.assertNotEqual(code, 0)
        self.assertEqual(self.written_outside(), [])
        self.assertFalse((Path(self.tmp.name) / 'evil.svg').exists())
        self.assertFalse((self.project / 'evil.svg').exists())

    def test_normal_run_with_a_traversing_sha_or_name_is_refused_before_any_io(self):
        self.assertNotEqual(self.run_main(self.mapping(sha='../../../evil')), 0)
        self.assertNotEqual(self.run_main(self.mapping(entry={'file': '../../../evil.svg', 'upstream_path': 'assets/A/SVG/../../../evil.svg'})), 0)
        self.assertEqual(self.written_outside(), [])
        self.assertFalse((self.project / '.state').exists())

    def test_final_path_is_resolved_inside_the_target_directory(self):
        base = self.project / 'svg'
        base.mkdir()
        outside = Path(self.tmp.name) / 'outside'
        outside.mkdir()
        (base / 'ic_fluent_link_24_regular.svg').symlink_to(outside / 'target.svg')
        with self.assertRaises(SystemExit):
            self.fetch.REPO = self.project
            self.fetch.safe_child(base, 'ic_fluent_link_24_regular.svg')
        self.assertEqual(self.fetch.safe_child(base, 'ic_fluent_ok_24_regular.svg'), base / 'ic_fluent_ok_24_regular.svg')

    def test_download_is_size_limited(self):
        import io

        class Opener:
            def open(self, req, timeout=None):
                return io.BytesIO(b'x' * (self.fetch_limit + 1))

        opener = Opener()
        opener.fetch_limit = self.fetch.MAX_DOWNLOAD_BYTES
        with self.assertRaises(SystemExit):
            self.fetch.download('https://raw.githubusercontent.com/x', opener=opener)

    def test_redirects_leave_only_the_expected_https_host_are_refused(self):
        import urllib.request
        handler = self.fetch.StrictRedirectHandler()
        req = urllib.request.Request('https://raw.githubusercontent.com/a')
        for target in ('http://raw.githubusercontent.com/b', 'https://evil.example/b', 'https://raw.githubusercontent.com.evil.example/b',
                       'file:///etc/passwd', 'https://user@evil.example/b'):
            with self.subTest(target=target):
                with self.assertRaises(SystemExit):
                    handler.redirect_request(req, None, 302, 'Found', {}, target)
        ok = handler.redirect_request(req, None, 302, 'Found', {}, 'https://raw.githubusercontent.com/b')
        self.assertIsNotNone(ok)

    def test_download_refuses_a_url_outside_the_expected_host(self):
        for url in ('http://raw.githubusercontent.com/x', 'https://evil.example/x', 'file:///etc/passwd'):
            with self.subTest(url=url):
                with self.assertRaises(SystemExit):
                    self.fetch.download(url, opener=object())


if __name__ == '__main__':
    unittest.main()
