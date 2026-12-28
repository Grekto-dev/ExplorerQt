#!/usr/bin/env python3
"""The public repository files exist and say what a first-time visitor needs: attribution, trademark notice, release entries, working relative links, no local paths.

SPDX-License-Identifier: GPL-2.0-or-later
"""
from pathlib import Path
import os
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]

PUBLIC_FILES = ['README.md', 'CHANGELOG.md', 'CONTRIBUTING.md', 'SECURITY.md', 'CODE_OF_CONDUCT.md', 'docs/RELEASE_NOTES_0.1.0.md', 'docs/RELEASE_NOTES_0.2.0.md', 'docs/RELEASE_NOTES_0.2.1.md', 'docs/RELEASE_NOTES_0.2.2.md', 'docs/RELEASE_NOTES_0.2.3.md', 'docs/RELEASE_NOTES_0.2.4.md', 'docs/RELEASE_NOTES_0.2.5.md', 'docs/RELEASE_NOTES_0.3.0.md', 'docs/RELEASE_NOTES_0.3.1.md', 'docs/RELEASE_NOTES_0.3.2.md', 'docs/RELEASE_NOTES_0.3.3.md', 'docs/RELEASE_NOTES_0.3.4.md', 'docs/RELEASE_NOTES_0.3.5.md', 'docs/RELEASE_NOTES_0.3.6.md', 'docs/RELEASE_NOTES_0.4.0.md', 'docs/RELEASE_NOTES_0.4.1.md', 'docs/RELEASE_NOTES_0.5.0.md', 'docs/RELEASE_NOTES_0.6.0.md', 'docs/RELEASE_NOTES_0.7.0.md', 'docs/RELEASE_NOTES_0.8.0.md',
                'LICENSE', 'AUTHORS', '.github/PULL_REQUEST_TEMPLATE.md', '.github/ISSUE_TEMPLATE/bug_report.md',
                '.github/ISSUE_TEMPLATE/feature_request.md', '.github/ISSUE_TEMPLATE/config.yml', '.gitattributes', '.editorconfig',
                'docs/INSTALL.md', 'docs/ARCHITECTURE.md']
# No local path or other machine detail in what a visitor reads first.
NO_LOCAL_PATHS = ['README.md', 'CHANGELOG.md', 'CONTRIBUTING.md', 'SECURITY.md', 'CODE_OF_CONDUCT.md', 'docs/RELEASE_NOTES_0.1.0.md', 'docs/RELEASE_NOTES_0.2.0.md', 'docs/RELEASE_NOTES_0.2.1.md', 'docs/RELEASE_NOTES_0.2.2.md', 'docs/RELEASE_NOTES_0.2.3.md', 'docs/RELEASE_NOTES_0.2.4.md', 'docs/RELEASE_NOTES_0.2.5.md', 'docs/RELEASE_NOTES_0.3.0.md', 'docs/RELEASE_NOTES_0.3.1.md', 'docs/RELEASE_NOTES_0.3.2.md', 'docs/RELEASE_NOTES_0.3.3.md', 'docs/RELEASE_NOTES_0.3.4.md', 'docs/RELEASE_NOTES_0.3.5.md', 'docs/RELEASE_NOTES_0.3.6.md', 'docs/RELEASE_NOTES_0.4.0.md', 'docs/RELEASE_NOTES_0.4.1.md', 'docs/RELEASE_NOTES_0.5.0.md', 'docs/RELEASE_NOTES_0.6.0.md', 'docs/RELEASE_NOTES_0.7.0.md', 'docs/RELEASE_NOTES_0.8.0.md',
                  'docs/INSTALL.md', 'docs/ARCHITECTURE.md']
# Documents that must be written in English (the repository is public and English is the default language of the application).
ENGLISH_FILES = ['README.md', 'CHANGELOG.md', 'docs/RELEASE_NOTES_0.2.0.md', 'docs/RELEASE_NOTES_0.2.1.md', 'docs/RELEASE_NOTES_0.2.2.md', 'docs/RELEASE_NOTES_0.2.3.md', 'docs/RELEASE_NOTES_0.2.4.md', 'docs/RELEASE_NOTES_0.2.5.md', 'docs/RELEASE_NOTES_0.3.0.md', 'docs/RELEASE_NOTES_0.3.1.md', 'docs/RELEASE_NOTES_0.3.2.md', 'docs/RELEASE_NOTES_0.3.3.md', 'docs/RELEASE_NOTES_0.3.4.md', 'docs/RELEASE_NOTES_0.3.5.md', 'docs/RELEASE_NOTES_0.3.6.md', 'docs/RELEASE_NOTES_0.4.0.md', 'docs/RELEASE_NOTES_0.4.1.md', 'docs/RELEASE_NOTES_0.5.0.md', 'docs/RELEASE_NOTES_0.6.0.md', 'docs/RELEASE_NOTES_0.7.0.md', 'docs/RELEASE_NOTES_0.8.0.md', 'docs/ORIGIN.md', 'docs/PUBLISHING_AUDIT.md', 'docs/perf/release-0.2.0-bench.md']
PORTUGUESE_WORDS = re.compile(r'\b(para|uma|dos|das|você|não|são|também|arquivo|arquivos|pasta|janela|Lixeira|Início|Origem)\b')
ALLOWED_ACCENTED = {'Luís'}   # a name in the list of upstream authors
LINK = re.compile(r'(?<!\!)\[[^\]]*\]\(([^)\s]+)\)|!\[[^\]]*\]\(([^)\s]+)\)')


# The captures of the real Windows interface (and two header crops) that were removed from every commit (docs/PUBLISHING_AUDIT.md, Decision a).
REMOVED_CAPTURES = (
    [f'docs/fidelity/address-bar-behavior/compare-{t}-{n}.png' for t in ('clean-dark', 'clean-light', 'fluent-dark') for n in (1, 2)]
    + ['docs/fidelity/address-bar-start/hover-windows-vs-app.png', 'docs/fidelity/address-bar-start/rest-windows-vs-app.png']
    + [f'docs/fidelity/file-dialog-compare/{m}-{t}.png' for m in ('open', 'save', 'folder') for t in ('light', 'dark')]
    + ['docs/fidelity/header-empty-area/header-hoje.png', 'docs/fidelity/header-empty-area/header-quero.png']
    + [f'docs/fidelity/home-page/cmp-dark-{n}.png' for n in ('collapsed', 'compartilhado', 'favoritos', 'recent')] + ['docs/fidelity/home-page/cmp-light-recent.png']
    + [f'docs/fidelity/this-computer-page/cmp-mode-{n}.png' for n in ('content', 'details', 'l', 'list', 'm', 's', 'xl')]
    + [f'docs/fidelity/this-computer-page/cmp-tiles-{t}.png' for t in ('dark', 'light')])


def git_files():
    try:
        r = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-z'], capture_output=True, check=True)
    except (OSError, subprocess.CalledProcessError):
        return None
    return [f for f in r.stdout.decode().split('\0') if f]


def text(rel):
    return (ROOT / rel).read_text(encoding='utf-8')


class PublicDocs(unittest.TestCase):
    def test_the_public_files_exist_and_are_not_empty(self):
        for rel in PUBLIC_FILES:
            with self.subTest(rel):
                self.assertTrue((ROOT / rel).is_file(), rel)
                self.assertGreater((ROOT / rel).stat().st_size, 50, rel)

    def test_relative_links_of_the_readme_resolve(self):
        for rel in ('README.md', 'CHANGELOG.md', 'CONTRIBUTING.md', 'docs/RELEASE_NOTES_0.1.0.md', 'docs/RELEASE_NOTES_0.2.0.md', 'docs/RELEASE_NOTES_0.2.1.md'):
            base = (ROOT / rel).parent
            for match in LINK.finditer(text(rel)):
                target = (match.group(1) or match.group(2)).split('#')[0]
                if not target or re.match(r'^[a-z][a-z0-9+.-]*:', target):
                    continue   # pure anchor or absolute URL
                with self.subTest(f'{rel} -> {target}'):
                    self.assertTrue((base / target).exists(), f'{rel} links to a missing file: {target}')

    def test_readme_anchors_point_at_headings(self):
        readme = text('README.md')
        headings = {re.sub(r'[^a-z0-9 -]', '', h.lower()).strip().replace(' ', '-') for h in re.findall(r'(?m)^#{1,6} +(.+)$', readme)}
        for anchor in re.findall(r'\]\(#([^)]+)\)', readme):
            self.assertIn(anchor, headings, anchor)

    def test_readme_images_are_small_and_present(self):
        readme = text('README.md')
        images = re.findall(r'!\[[^\]]*\]\(([^)\s]+)\)', readme)
        self.assertGreaterEqual(len(images), 1)
        for img in images:
            path = ROOT / img
            self.assertTrue(path.is_file(), img)
            self.assertLess(path.stat().st_size, 400 * 1024, img)

    def test_readme_credits_the_upstream_and_carries_the_trademark_notice(self):
        readme = text('README.md')
        for needle in ('PCManFM-Qt', 'libfm-qt', 'LXQt', 'GPL-2.0-or-later', 'AUTHORS', 'docs/ORIGIN.md', 'THIRD_PARTY_NOTICES',
                       'not affiliated with, sponsored by or endorsed by Microsoft', 'trademarks of Microsoft Corporation',
                       'Releases', 'https://github.com/Grekto-dev/ExplorerQt', 'machine-generated'):
            self.assertIn(needle, readme)

    def test_readme_origin_numbers_are_the_measured_ones(self):
        import json
        s = json.loads(text('docs/origin-stats.json'))
        readme = text('README.md')
        section = readme[readme.index('## Origin and credits'):readme.index('## License')]
        rows = s['base_file_survival']
        lost_kept = s['base_lines'] - s['base_lines_in_removed_files'] - sum(r[2] for r in rows if r[3] == 'present')
        # each figure is read from its own sentence and compared with the JSON (a number elsewhere in the file does not satisfy it)
        m = re.search(r'\*\*([\d.]+) %\*\* of the current application code \(([\d,]+) of ([\d,]+) lines\) was written after the fork, and ([\d.]+) % of today', section)
        self.assertTrue(m)
        self.assertEqual(m.groups(), (f"{s['pct_new_lines']:.1f}", f"{s['new_lines']:,}", f"{s['head_lines']:,}", f"{s['pct_original_of_head']:.1f}"))
        m = re.search(r'\*\*([\d.]+) %\*\* of the original PCManFM-Qt 2\.4\.1 lines \(([\d,]+) of ([\d,]+)\) are still present\. The other ([\d.]+) % are gone: '
                      r'([\d.]+) % \(([\d,]+) lines\) were in (\d+) upstream files that were removed whole.*? and ([\d.]+) % \(([\d,]+) lines\) were removed or rewritten', section)
        self.assertTrue(m)
        self.assertEqual(m.groups(), (f"{s['pct_base_surviving']:.1f}", f"{s['original_lines']:,}", f"{s['base_lines']:,}", f"{100 - s['pct_base_surviving']:.1f}",
                                      f"{s['pct_base_in_removed_files']:.1f}", f"{s['base_lines_in_removed_files']:,}", str(s['files_removed']),
                                      f"{100.0 * lost_kept / s['base_lines']:.1f}", f"{lost_kept:,}"))
        m = re.search(r'- (\d+) test files with ([\d,]+) lines, (\d+) CTest entries', section)
        self.assertTrue(m)
        self.assertEqual(m.groups(), (str(s['test_files']), f"{s['test_lines']:,}", str(s['ctest_entries'])))
        self.assertIn(f"measured at commit `{s['measured_at'][:10]}`", section)
        # no other percentage in that section: only the measured ones (and the earlier 94.6 % named as the old figure)
        ok = {f"{s[k]:.1f}" for k in ('pct_new_lines', 'pct_original_of_head', 'pct_base_surviving', 'pct_base_in_removed_files')}
        ok |= {f"{100 - s['pct_base_surviving']:.1f}", f"{100.0 * lost_kept / s['base_lines']:.1f}", '94.6'}
        for token in re.findall(r'(?<![\d.])(\d+\.\d) %', section):
            self.assertIn(token, ok, token)
        self.assertNotIn('extended much more than it was rewritten', readme)

    def test_the_release_notes_of_0_1_0_point_at_the_current_measurement(self):
        import json
        s = json.loads(text('docs/origin-stats.json'))
        notes = text('docs/RELEASE_NOTES_0.1.0.md')
        m = re.search(r'the current measurement, about (\d+) % of the original lines still present', notes)
        self.assertTrue(m, 'the old release note must not leave the 95 % claim as the only statement')
        self.assertEqual(int(m.group(1)), round(s['pct_base_surviving']))

    def test_changelog_has_the_releases_and_the_current_one_matches_cmake(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[0\.1\.0\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.2\.0\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.2\.1\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.2\.2\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.2\.3\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.2\.4\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.2\.5\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.0\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.1\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.2\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.3\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.4\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.5\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.6\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.4\.0\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.4\.1\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.5\.0\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.6\.0\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[Unreleased\]\n\n(?:(?!## ).*\n)*## \[0\.8\.0\]')   # an Unreleased section (empty or with its entries) right above the current release
        self.assertRegex(changelog, r'(?m)^## \[0\.7\.0\] - \d{4}-\d{2}-\d{2}\n\n(?:(?!## ).*\n)*## \[0\.6\.0\]')   # and the current release right above the previous one
        for version in ('0.1.0', '0.2.0', '0.2.1', '0.2.2', '0.2.3', '0.2.4', '0.2.5', '0.3.0', '0.3.1', '0.3.2', '0.3.3', '0.3.4', '0.3.5', '0.3.6', '0.4.0', '0.4.1', '0.5.0', '0.6.0', '0.7.0', '0.8.0'):
            self.assertTrue((ROOT / f'docs/RELEASE_NOTES_{version}.md').is_file(), version)
        current = re.search(r'set\(EXPLORERQT_VERSION "([^"]+)"\)', text('CMakeLists.txt')).group(1)
        self.assertEqual(current, '0.8.0')
        self.assertIn(f'## [{current}]', changelog)
        self.assertIn(f'explorerqt_{current}_amd64.deb', text('README.md'))
        self.assertIn(f'version **{current}**', text('README.md'))   # the status line
        self.assertIn(f'ExplorerQt {current} is the latest release', text('SECURITY.md'))
        self.assertIn(f'explorerqt_{current}_amd64.deb', text('docs/INSTALL.md'))
        self.assertIn(f'Version: 1:{current}', text('docs/PACKAGING.md'))
        # every mention of the package in the install and packaging guides is the current one (a single stale line must not survive)
        for rel in ('README.md', 'docs/INSTALL.md', 'docs/PACKAGING.md'):
            self.assertEqual(set(re.findall(r'explorerqt_(\d+\.\d+\.\d+)_amd64\.deb', text(rel))) - {current}, set(), rel)
        self.assertEqual(set(re.findall(r'`1:(\d+\.\d+\.\d+)`', text('docs/INSTALL.md'))), {current})

    def test_the_public_text_has_no_internal_wording(self):
        for rel in NO_LOCAL_PATHS + ['.github/PULL_REQUEST_TEMPLATE.md']:
            body = text(rel)
            with self.subTest(rel):
                self.assertNotIn('/home/pedro', body)
                self.assertNotRegex(body, r'(?i)\bonda\b')
                self.assertNotRegex(body, r'\bw\d{2}[a-z]?\b')

    def test_the_public_documents_are_in_english(self):
        for rel in ENGLISH_FILES:
            body = text(rel)
            with self.subTest(rel):
                accented = set(re.findall(r'\w*[ãõçáéíóúâêôàÃÕÇÁÉÍÓÚ]\w*', body)) - ALLOWED_ACCENTED
                self.assertEqual(accented, set(), f'{rel} has words with Portuguese accents')
                self.assertEqual(set(PORTUGUESE_WORDS.findall(body)), set(), f'{rel} has Portuguese words')

    def test_the_public_documents_quote_the_english_interface_labels(self):
        """The app opens in English, so a visitor sees "Other apps", not "Outros aplicativos": no msgid of the catalogue (the Portuguese
        source strings, tools/i18n/en_catalog.py) whose English differs may appear in the user-facing documents."""
        import ast
        tree = ast.parse((ROOT / 'tools/i18n/en_catalog.py').read_text(encoding='utf-8'))
        pairs = {}
        for node in ast.walk(tree):
            if isinstance(node, ast.Call) and getattr(node.func, 'id', '') in ('add', 'add_gb'):
                for arg in node.args[1:]:
                    for elt in getattr(arg, 'elts', []):
                        if isinstance(elt, ast.Tuple) and len(elt.elts) == 2 and all(isinstance(e, ast.Constant) for e in elt.elts):
                            pairs.setdefault(elt.elts[0].value, elt.elts[1].value)

        def norm(label):
            return label.replace('&&{ ', '\0').replace('& } ;', '').replace('\0', '&').strip().rstrip('.…: ').strip()
        labels = {norm(pt) for pt, en in pairs.items() if len(norm(pt)) >= 8 and '%' not in pt and '\n' not in pt and norm(pt).lower() != norm(en).lower()}
        self.assertGreater(len(labels), 500)   # the parse really found the catalogue
        user_docs = ['README.md', 'CHANGELOG.md', 'CONTRIBUTING.md', 'SECURITY.md', 'docs/RELEASE_NOTES_0.1.0.md', 'docs/RELEASE_NOTES_0.2.0.md', 'docs/RELEASE_NOTES_0.2.1.md', 'docs/RELEASE_NOTES_0.2.2.md', 'docs/RELEASE_NOTES_0.2.3.md', 'docs/RELEASE_NOTES_0.2.4.md', 'docs/RELEASE_NOTES_0.2.5.md', 'docs/RELEASE_NOTES_0.3.0.md', 'docs/RELEASE_NOTES_0.3.1.md', 'docs/RELEASE_NOTES_0.3.2.md', 'docs/RELEASE_NOTES_0.3.3.md', 'docs/RELEASE_NOTES_0.3.4.md', 'docs/RELEASE_NOTES_0.3.5.md', 'docs/RELEASE_NOTES_0.3.6.md', 'docs/RELEASE_NOTES_0.5.0.md', 'docs/RELEASE_NOTES_0.6.0.md', 'docs/RELEASE_NOTES_0.7.0.md', 'docs/RELEASE_NOTES_0.8.0.md', 'docs/INSTALL.md',
                     'docs/PACKAGING.md', 'docs/BUILDING.md', 'docs/ARCHITECTURE.md', 'docs/TESTING_BY_HAND.md', 'packaging/THIRD_PARTY_NOTICES.md',
                     'explorerqt.1.in', '.github/PULL_REQUEST_TEMPLATE.md', '.github/ISSUE_TEMPLATE/bug_report.md', '.github/ISSUE_TEMPLATE/feature_request.md']
        for rel in user_docs:
            body = text(rel).lower()
            with self.subTest(rel):
                found = sorted(label for label in labels if re.search(r'(?<!\w)' + re.escape(label.lower()) + r'(?!\w)', body))
                self.assertEqual(found, [], f'{rel} quotes Portuguese interface labels; use the English text the app shows')

    def test_the_0_2_0_changelog_entry_is_dated_and_organised_by_category(self):
        changelog = text('CHANGELOG.md')
        entry = changelog[changelog.index('## [0.2.0]'):changelog.index('## [0.1.0]')]
        self.assertTrue(entry.startswith('## [0.2.0] - 2026-12-04'))
        for heading in ('### Added', '### Changed', '### Fixed', '### Performance', '### Known limitations'):
            self.assertIn(heading, entry)
        notes = text('docs/RELEASE_NOTES_0.2.0.md')
        for heading in ('## Download', '## What is new', '### Added', '### Changed', '### Fixed', '### Performance', '## Known limitations'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-04', notes)

    def test_the_0_2_1_changelog_entry_is_dated_and_organised_by_category(self):
        changelog = text('CHANGELOG.md')
        entry = changelog[changelog.index('## [0.2.1]'):changelog.index('## [0.2.0]')]
        self.assertTrue(entry.startswith('## [0.2.1] - 2026-12-05\n\nMaintenance release: '))
        for heading in ('### Added', '### Changed', '### Fixed'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Added'), entry.index('### Changed'))
        self.assertLess(entry.index('### Changed'), entry.index('### Fixed'))

    def test_the_0_2_2_changelog_entry_is_dated_and_organised_by_category(self):
        changelog = text('CHANGELOG.md')
        entry = changelog[changelog.index('## [0.2.2]'):changelog.index('## [0.2.1]')]
        self.assertTrue(entry.startswith('## [0.2.2] - 2026-12-05\n\nMaintenance release: '))
        for heading in ('### Added', '### Changed', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Added'), entry.index('### Changed'))
        self.assertLess(entry.index('### Changed'), entry.index('### Fixed'))
        self.assertLess(entry.index('### Fixed'), entry.index('### Known limitations'))
        self.assertIn('did nothing in 0.2.0 and 0.2.1', entry)   # the buttons that never worked are said to have been broken, not silently fixed

    def test_the_0_2_3_changelog_entry_is_dated_and_organised_by_category(self):
        changelog = text('CHANGELOG.md')
        entry = changelog[changelog.index('## [0.2.3]'):changelog.index('## [0.2.2]')]
        self.assertTrue(entry.startswith('## [0.2.3] - 2026-12-06\n\nFeature release: '))
        for heading in ('### Added', '### Changed', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Added'), entry.index('### Changed'))
        self.assertLess(entry.index('### Changed'), entry.index('### Fixed'))
        self.assertLess(entry.index('### Fixed'), entry.index('### Known limitations'))
        self.assertIn('`--version` and `--help` work without a display', entry)   # the command line without a display: a fix of something that existed in 0.2.2
        self.assertIn('Rows of the context menus that did nothing', entry)   # a bug of the released classic menu is said plainly
        self.assertIn('Luganda and Mapudungun show English', entry)

    def test_the_0_2_3_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.2.3.md')
        for heading in ('## Download', '## What changed', '### Added', '### Changed', '### Fixed', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-06', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertNotIn('Ubuntu 24.04 / Linux Mint 22', notes)
        self.assertIn('Larry Ewing', notes)
        for needle in ('Wayland', 'Shift+F10', 'declared omissions', 'Portuguese (Brazil)', 'Share and Send to appear only', 'drives in This Computer',
                       'external thumbnailers', '15 seconds', '20 seconds', 'needs a display', 'sensitive to the load', 'private sessions', 'machine-generated',
                       'Luganda and Mapudungun'):
            self.assertIn(needle, notes, needle)

    def test_the_0_2_5_changelog_entry_is_dated_organised_by_category_and_honest_about_the_cache(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.0\] - \d{4}-\d{2}-\d{2}\n\n(?:(?!## ).*\n)*## \[0\.2\.5\]')   # the 0.2.5 section sits right below the 0.3.0 one
        entry = changelog[changelog.index('## [0.2.5]'):changelog.index('## [0.2.4]')]
        self.assertTrue(entry.startswith('## [0.2.5] - 2026-12-08\n\nRelease with '))
        for heading in ('### Added', '### Changed', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Added'), entry.index('### Changed'))
        self.assertLess(entry.index('### Changed'), entry.index('### Fixed'))
        self.assertLess(entry.index('### Fixed'), entry.index('### Known limitations'))
        self.assertIn('**Option "Keep a cache of thumbnails"**', entry)
        self.assertIn('`CacheEnabled`', entry)
        self.assertIn('**Thumbnails that other programs made in those folders are deleted as well**', entry)   # the shared folder, said in bold
        self.assertIn('made again at every visit', entry)   # the cost of turning the cache off
        self.assertIn('slower on purpose', entry)
        self.assertIn('thumbnails/fail/explorerqt/', entry)
        self.assertIn('the libfm-qt overlay now has 11 patches', entry)
        self.assertGreaterEqual(len([p for p in (ROOT / 'patches/libfm-qt').glob('*.patch')]), 11)   # and it does (0012 came later)
        self.assertIn('**Typing a letter in a folder** no longer opens the filter bar', entry)
        self.assertIn('Ctrl+E', entry)
        self.assertIn('**Address bar after going back.**', entry)
        self.assertIn('Found in 0.2.4', entry)
        self.assertIn('Open / Save dialog', entry)

    def test_the_0_2_5_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.2.5.md')
        for heading in ('## Download', '## What changed', '### Added', '### Changed', '### Fixed', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-08', notes)
        self.assertIn('explorerqt_0.2.5_amd64.deb', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertNotIn('Ubuntu 24.04 / Linux Mint 22', notes)
        self.assertIn('Larry Ewing', notes)
        for needle in ('Wayland', 'Shift+F10', 'X11 only', 'machine-generated', 'Restore Defaults', 'Thumbnails that other programs made in those folders are deleted too',
                       'every visit to a folder makes its thumbnails again', 'slower, on purpose'):
            self.assertIn(needle, notes, needle)
        for language in ('Asturian (ast)', 'Welsh (cy)', 'Irish (ga)', 'Occitan (oc)', 'Basque (eu)', 'Filipino (fil)', 'Esperanto (eo)', 'Georgian (ka)', 'Kazakh (kk)',
                         'Sinhala (si)', 'Uyghur (ug)', 'Mapudungun (arn)', 'Luganda (lg)', 'Interlingue (ie)', 'Kabyle (kab)'):
            self.assertIn(language, notes, language)
        readme = text('README.md')
        self.assertIn('[0.2.5](docs/RELEASE_NOTES_0.2.5.md)', readme)   # the README still links the notes of the previous release
        self.assertIn('with 12 local patches (`patches/libfm-qt/`)', readme)   # p13: patch 0012 (terminal)
        self.assertEqual(len(list((ROOT / 'patches/libfm-qt').glob('*.patch'))), 12)

    def test_the_0_3_0_changelog_entry_is_dated_organised_by_category_and_says_what_was_measured(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.1\] - \d{4}-\d{2}-\d{2}\n\n(?:(?!## ).*\n)*## \[0\.3\.0\]')   # the 0.3.0 section sits right below the 0.3.1 one
        entry = changelog[changelog.index('## [0.3.0]'):changelog.index('## [0.2.5]')]
        self.assertTrue(entry.startswith('## [0.3.0] - 2026-12-09\n\nFeature release: '))
        for heading in ('### Added', '### Changed', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Added'), entry.index('### Changed'))
        self.assertLess(entry.index('### Changed'), entry.index('### Fixed'))
        self.assertLess(entry.index('### Fixed'), entry.index('### Known limitations'))
        # the New submenu: its rows in their English catalogue form, the two files that differ from an empty one, and the shortcut rules
        self.assertIn('**The Windows 11 "New" submenu.**', entry)
        for needle in ('Folder and Shortcut', 'Bitmap image, Text Document and Compressed (zipped) Folder', 'valid 1 x 1 white BMP (24 bits, 58 bytes)',
                       'Windows writes 0 bytes', '22-byte end-of-central-directory record', 'one-page **Create Shortcut** dialog', 'An internet address',
                       'never followed nor overwritten', '`New Bitmap image.bmp`', '`New Compressed (zipped) Folder.zip`'):
            self.assertIn(needle, entry, needle)
        # the fades: the measured durations, when nothing animates, the switch, and the measured cost
        for needle in ('Context menus (155 ms), submenus (225 ms), the command-bar drop-downs (216 ms)', 'tool tips (188 ms)', 'fade out (204 ms)',
                       'after 400 ms of hover', 'Nothing animates without a compositor', '`enable-animations`', '`EXPLORER_ANIMATIONS=0`',
                       'Windows and dialogs are left to the window manager', 'about 0.6-0.9 ms more per menu'):
            self.assertIn(needle, entry, needle)
        self.assertIn('**New application icon:**', entry)
        self.assertIn('C2PA content credentials', entry)
        self.assertIn('QtSvg 6.8 does not draw clip paths', entry)
        self.assertIn('83 more messages in 49 languages', entry)
        self.assertIn('the selection, hover and focus plate covers the whole label', entry)
        self.assertIn('a cache of at most 2,048 labels', entry)
        self.assertIn('1.7 -> 0.8 ms', entry)
        self.assertIn('14 -> 1.5 ms', entry)
        self.assertIn('`*.svg (*.[sS][vV][gG])`', entry)
        self.assertIn('the filter returned to the application and the case-insensitive matching are the same', entry)
        self.assertIn('it now runs in the home folder', entry)
        self.assertIn('it now gets `/dev/null`', entry)
        self.assertIn('"The folder name is not valid UTF-8 and cannot be passed to the command safely."', entry)   # the message in its English catalogue form
        self.assertIn('`New Note.txt.txt`', entry)
        self.assertEqual(entry.count('Found in 0.2.5'), 3)   # the defects of the released 0.2.5 are said to be such
        self.assertNotIn('Novo', entry)   # English labels only

    def test_the_0_3_0_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.3.0.md')
        for heading in ('## Download', '## What changed', '### Added', '### Changed', '### Fixed', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-09', notes)
        self.assertIn('explorerqt_0.3.0_amd64.deb', notes)
        self.assertIn('repository tag `v0.3.0`', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertNotIn('Ubuntu 24.04 / Linux Mint 22', notes)
        self.assertIn('Larry Ewing', notes)
        self.assertIn('C2PA content credentials', notes)
        for needle in ('Wayland', 'Shift+F10', 'X11 only', 'machine-generated', 'the blended picture itself was not seen', 'not tried on a real Cinnamon desktop',
                       'about 17-25 frames per second', 'Windows also reveals them from top to bottom', 'chevrons of the address bar', 'The new icon at 16 px', 'written in Portuguese',
                       'would invalidate its C2PA content credentials', 'Extract all was not tested', 'every visit to a folder makes its thumbnails again',
                       'Argument list too long'):
            self.assertIn(needle, notes, needle)
        for language in ('Asturian (ast)', 'Welsh (cy)', 'Esperanto (eo)', 'Basque (eu)', 'Filipino (fil)', 'Irish (ga)', 'Icelandic (is)', 'Georgian (ka)', 'Kazakh (kk)',
                         'Occitan (oc)', 'Sinhala (si)', 'Uyghur (ug)', 'Lithuanian (lt)', 'Mapudungun (arn)', 'Luganda (lg)', 'Interlingue (ie)', 'Kabyle (kab)'):
            self.assertIn(language, notes, language)
        readme = text('README.md')
        self.assertIn('[0.3.0](docs/RELEASE_NOTES_0.3.0.md)', readme)   # the README still links the notes of the previous release
        self.assertIn('ExplorerQt icon', readme)   # the README shows the application icon

    def test_the_0_3_1_changelog_entry_is_dated_organised_by_category_and_says_what_was_measured(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.2\] - \d{4}-\d{2}-\d{2}\n\n(?:(?!## ).*\n)*## \[0\.3\.1\]')   # the 0.3.1 section sits right below the 0.3.2 one
        entry = changelog[changelog.index('## [0.3.1]'):changelog.index('## [0.3.0]')]
        self.assertTrue(entry.startswith('## [0.3.1] - 2026-12-09\n\nPatch release: '))
        for heading in ('### Changed', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Changed'), entry.index('### Fixed'))
        self.assertLess(entry.index('### Fixed'), entry.index('### Known limitations'))
        self.assertNotIn('### Added', entry)
        for needle in ('**Context menus open at once, without a fade (a deliberate difference from Windows).**', 'the menu shown after a drag and drop',
                       'Windows fades them in over about 155 ms', 'median of 5 runs', 'from the right click to a fully visible menu 136-137 ms -> 7-10 ms',
                       'CPU time per right click 24-26 -> 22-24 ms', 'without one, 0.3.0 already showed the menu at once',
                       'command-bar drop-downs', 'tool tips keep their fades', '**Window backdrop:**', 'the pixels are the same',
                       '"Send to" no longer reads every mount at each right click', '`statfs()` of every mounted file system, network shares (CIFS, NFS) included',
                       'when the Send to row is highlighted or its submenu opens', 'the entry appears under the same conditions as before',
                       'docs/RELEASE_NOTES_0.3.1.md#known-limitations'):
            self.assertIn(needle, entry, needle)
        self.assertEqual(entry.count('Found in 0.3.0; the same code was already in 0.2.5.'), 1)   # the defect of the released versions is said to be such

    def test_the_0_3_1_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.3.1.md')
        for heading in ('## Download', '## What changed', '### Changed', '### Fixed', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertTrue(notes.startswith('# ExplorerQt 0.3.1 - release notes\n\nPatch release of ExplorerQt'))
        self.assertIn('Released 2026-12-09', notes)
        self.assertIn('- `explorerqt_0.3.1_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.1_amd64.deb`', notes)
        self.assertNotIn('explorerqt_0.3.0_amd64.deb', notes)
        self.assertIn('repository tag `v0.3.1`', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertIn('[RELEASE_NOTES_0.3.0.md](RELEASE_NOTES_0.3.0.md)', notes)
        self.assertIn('136-137 ms -> 7-10 ms', notes)
        self.assertIn('24-26 -> 22-24 ms', notes)
        self.assertIn('Found in 0.3.0; the same code was already in 0.2.5.', notes)
        self.assertIn('Larry Ewing', notes)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('Opening the Send to submenu of the classic context menu still reads every mount', 'network shares included',
                       'Context menus do not fade, unlike Windows', 'the menu shown after a drag and drop lost its fade as well',
                       'Wayland', 'Shift+F10', 'X11 only', 'machine-generated', 'the blended picture itself was not seen', 'not tried on a real Cinnamon desktop',
                       'about 17-25 frames per second', 'Windows also reveals them from top to bottom', 'chevrons of the address bar', 'The application icon at 16 px',
                       'written in Portuguese', 'Extract all was not tested', 'every visit to a folder makes its thumbnails again', 'Argument list too long',
                       '[0.3.0](RELEASE_NOTES_0.3.0.md#known-limitations)'):
            self.assertIn(needle, limits, needle)
        readme = text('README.md')
        self.assertIn('[0.3.1](docs/RELEASE_NOTES_0.3.1.md)', readme)   # the README still links the notes of the previous release

    def test_the_0_3_2_changelog_entry_is_dated_organised_by_category_and_says_what_was_measured(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.3\] - \d{4}-\d{2}-\d{2}\n\n(?:(?!## ).*\n)*## \[0\.3\.2\]')   # the 0.3.2 section sits right below the 0.3.3 one
        entry = changelog[changelog.index('## [0.3.2]'):changelog.index('## [0.3.1]')]
        self.assertTrue(entry.startswith('## [0.3.2] - 2026-12-10\n\nPatch release: '))
        for heading in ('### Added', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Added'), entry.index('### Fixed'))
        self.assertLess(entry.index('### Fixed'), entry.index('### Known limitations'))
        for needle in ('**Folder size in the item tip.**', '`Size: calculating…`', '`Size: 1.20 MB (calculating…)`', 'at most four times a second',
                       'nice 19, idle I/O class', 'stops when the pointer leaves the item', 'counts a hard-linked file once', 'does not follow symbolic links',
                       'does not enter other file systems', 'apparent size', 'network and FUSE mounts', 'the Recycle Bin, Network', 'The last 256 totals',
                       'trusted for 60 s', 'Debug build, warm disk cache', '130-195 ms of CPU time per 100 000 files', '28 µs-1.2 ms', 'more than 20.2 ms between two ticks',
                       '**Send to > Compressed folder did nothing without an archiver program.**', '`file-roller` by default', 'navigation pane',
                       "Compress to… > ZIP file and the command bar's Compress to ZIP file", 'system `zip` tool', '`<name> (2).zip`', 'nothing is replaced',
                       'install the `zip` package', 'used only by Compress to… > More options…', 'docs/RELEASE_NOTES_0.3.2.md#known-limitations'):
            self.assertIn(needle, entry, needle)
        self.assertEqual(entry.count('Found in 0.3.1 on a clean Ubuntu 24.04; the same code is in 0.3.0 and 0.2.5, which were not run; earlier versions not checked.'), 1)

    def test_the_0_3_2_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.3.2.md')
        for heading in ('## Download', '## What changed', '### Added', '### Fixed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertTrue(notes.startswith('# ExplorerQt 0.3.2 - release notes\n\nPatch release of ExplorerQt'))
        self.assertIn('Released 2026-12-10', notes)
        self.assertIn('- `explorerqt_0.3.2_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.2_amd64.deb`', notes)
        self.assertNotIn('explorerqt_0.3.1_amd64.deb', notes)
        self.assertIn('repository tag `v0.3.2`', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertIn('[RELEASE_NOTES_0.3.1.md](RELEASE_NOTES_0.3.1.md)', notes)
        self.assertIn('130-195 ms of CPU time per 100 000 files', notes)
        self.assertIn('20.2 ms between two ticks', notes)
        self.assertIn('Found in 0.3.1 on a clean Ubuntu 24.04; the same code is in 0.3.0 and 0.2.5, which were not run; earlier versions not checked.', notes)
        self.assertIn('Larry Ewing', notes)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('the cost on a cold disk was not measured', 'a local disk that stops answering was not tested', 'at most four times while the application runs',
                       "Extract all and libfm's Extract entries still use the archiver chosen in Preferences", 'may do nothing, with no message',
                       'The Compressed folder entry is shown even when `zip` is missing', 'were not compared with Windows',
                       'Opening the Send to submenu of the classic context menu still reads every mount', 'Context menus do not fade, unlike Windows',
                       'Wayland', 'Shift+F10', 'X11 only', 'machine-generated', 'the blended picture itself was not seen', 'not tried on a real Cinnamon desktop',
                       'Windows also reveals them from top to bottom', 'chevrons of the address bar', 'The application icon at 16 px', 'written in Portuguese',
                       'Extract all was not tested', 'every visit to a folder makes its thumbnails again', 'Argument list too long',
                       'Mapudungun, Luganda, Interlingue and Kabyle', '[0.3.1](RELEASE_NOTES_0.3.1.md#known-limitations)'):
            self.assertIn(needle, limits, needle)
        readme = text('README.md')
        self.assertIn('[0.3.2](docs/RELEASE_NOTES_0.3.2.md)', readme)   # the README still links the notes of the previous release

    def test_the_0_3_3_changelog_entry_is_dated_organised_by_category_and_says_what_was_measured(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.4\] - \d{4}-\d{2}-\d{2}\n\n(?:(?!## ).*\n)*## \[0\.3\.3\]')   # the 0.3.3 section sits right below the 0.3.4 one
        entry = changelog[changelog.index('## [0.3.3]'):changelog.index('## [0.3.2]')]
        self.assertTrue(entry.startswith('## [0.3.3] - 2026-12-10\n\nPatch release: '))
        for heading in ('### Added', '### Changed', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Added'), entry.index('### Changed'))
        self.assertLess(entry.index('### Changed'), entry.index('### Fixed'))
        self.assertLess(entry.index('### Fixed'), entry.index('### Known limitations'))
        for needle in ('**Recursive search from the search box.**', 'every sub-folder, by name and by the text inside documents', '`pdftotext`', '`poppler-utils`',
                       'Case and accents are ignored', 'several words must all be found', 'A **Folder** column', '**No items match your search.**',
                       '**Open file location**', '`Content of PDFs not searched: install poppler-utils`', 'searched by name only', 'nice 10', 'nice 19 in the idle I/O class',
                       'there is no search thread and no timer', '**Keep the text of documents for faster searches**', '`~/.cache/explorerqt/search`', '256 MB by default',
                       '**Update searched folders in the background when the computer is idle** (off by default)', 'after 5 minutes without keyboard or mouse input',
                       'kept in memory, not on disk', 'Debug build, everything on one CPU core, warm disk cache', '282 ms of CPU time', '3.58 s', '322 ms',
                       '97 600 results', '1.01 s of CPU time on the interface thread', 'more than 43 ms between two ticks',
                       '**Slow click to rename.**', 'The option to open items with a single click turns it off',
                       '**The Open/Save dialog that another program asks for is listed under that program on the taskbar** (X11)', '--parent-xid N`', 'its process id stays ExplorerQt',
                       '**The rename editor of the icon views (Extra large, Large and Medium icons) shows the whole name.**', 'exactly as tall as the lines of the name',
                       '**The package recommends `poppler-utils`**', '**Submenus of the classic context menu appeared first as a one-row strip.**',
                       '**Icon views (Extra large, Large and Medium icons): the empty space under a short name is background.**',
                       'docs/RELEASE_NOTES_0.3.3.md#known-limitations'):
            self.assertIn(needle, entry, needle)
        self.assertEqual(entry.count('Found in 0.3.2; introduced in 0.3.1'), 1)   # the submenu strip: the fade of 0.3.0 hid it
        self.assertEqual(entry.count('Found in 0.3.2; the rubber band selected by grid cell in every earlier release.'), 1)

    def test_the_0_3_3_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.3.3.md')
        for heading in ('## Download', '## What changed', '### Added', '### Changed', '### Fixed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertTrue(notes.startswith('# ExplorerQt 0.3.3 - release notes\n\nPatch release of ExplorerQt'))
        self.assertIn('Released 2026-12-10', notes)
        self.assertIn('- `explorerqt_0.3.3_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.3_amd64.deb`', notes)
        self.assertNotIn('explorerqt_0.3.2_amd64.deb', notes)
        self.assertIn('repository tag `v0.3.3`', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertIn('[RELEASE_NOTES_0.3.2.md](RELEASE_NOTES_0.3.2.md)', notes)
        self.assertIn('recommends `poppler-utils`', notes)
        for needle in ('282 ms of CPU time', '3.58 s', '322 ms', '1.01 s of CPU time on the interface thread', '43 ms between two ticks',
                       'Found in 0.3.2; introduced in 0.3.1', 'Found in 0.3.2; the rubber band selected by grid cell in every earlier release.'):
            self.assertIn(needle, notes, needle)
        self.assertIn('Larry Ewing', notes)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('The search was not compared with Windows', 'was not measured on the reference machine', 'no progress bar in the address bar',
                       '`.doc`, `.xls`, `.ppt`', 'scanned PDFs', 'Search results do not follow later file changes', 'about 100 000 results',
                       'the window waits once while it sorts', 'A search from `/` stays on the root file system', 'cost on a cold disk was not measured',
                       'Small icons, List and Details keep their one-line editor', 'in Large icons only', "this project's choice",
                       'Metacity window manager standing in', 'not on a real Cinnamon desktop', 'private Qt interface tied to the bundled Qt 6.8.3',
                       'The submenu fix was checked in a private X server', 'Opening the Send to submenu of the classic context menu still reads every mount',
                       'Context menus do not fade, unlike Windows', 'Wayland', 'Shift+F10', 'X11 only', 'machine-generated',
                       'Mapudungun keeps all in English, Luganda and Interlingue 12 and Kabyle 11', '[0.3.2](RELEASE_NOTES_0.3.2.md#known-limitations)'):
            self.assertIn(needle, limits, needle)
        readme = text('README.md')
        self.assertIn('[0.3.3](docs/RELEASE_NOTES_0.3.3.md)', readme)   # the README still links the notes of the previous release

    def test_the_0_3_4_changelog_entry_is_dated_organised_by_category_and_says_what_was_measured(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.5\] - \d{4}-\d{2}-\d{2}\n\n(?:(?!## ).*\n)*## \[0\.3\.4\]')   # the 0.3.4 section sits right below the 0.3.5 one
        entry = changelog[changelog.index('## [0.3.4]'):changelog.index('## [0.3.3]')]
        self.assertTrue(entry.startswith('## [0.3.4] - 2026-12-12\n\nPatch release: '))
        for heading in ('### Added', '### Changed', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Added'), entry.index('### Changed'))
        self.assertLess(entry.index('### Changed'), entry.index('### Fixed'))
        self.assertLess(entry.index('### Fixed'), entry.index('### Known limitations'))
        for needle in ('**Undo and Redo of file operations (Ctrl+Z / Ctrl+Y).**', 'a multi-rename is one step', 'Send to > Compressed (zipped) folder',
                       '**Undo** / **Redo** rows of the modern and classic background context menus', '**Undo Rename**', "the command bar's \"···\" menu",
                       'moves it to the Recycle Bin, never a permanent deletion', 'Nothing is overwritten', '**Item Not Found**', '**Cannot undo**',
                       '**A difference from Windows, asked by the owner:**', 'only while the active tab shows one of the folders it involved', 'Windows undoes from any folder',
                       'kept in memory only (never written to disk), at most 50 entries', 'Permanent deletion and operations on remote folders are not recorded',
                       'Debug build, one CPU core', '0.004 ms of CPU per item', '1.81-1.85 ms', '1.93-2.20 ms',
                       '**Ctrl+Z / Ctrl+Y in the rename editor.**', 'Ctrl+Y or Ctrl+Shift+Z', 'they never undo a file operation',
                       '**A refused name that is dismissed keeps the old name** (a difference from Windows, asked by the owner)', 'by minimizing the window',
                       'Before, the editor stayed open, as in Windows', '**Rename** (extension) and **Rename File** boxes now close with Esc',
                       '**Executable scripts and programs marked `Terminal=true` run in the user\'s terminal.**', 'Programs (ELF, AppImage) still run directly',
                       '**libfm-qt patch 0012:**', 'The libfm-qt overlay now has 12 patches',
                       '**Open in Terminal opened the home folder with terminals that ignore the folder they are started in**', 'win11terminal `-d`', 'without a shell',
                       '**Open with a program marked `Terminal=true` (htop, vim, nano...) failed when the terminal was not in libfm-qt\'s list**',
                       '**Tools > Open in Terminal (F4) on a place without a local folder**', 'docs/RELEASE_NOTES_0.3.4.md#known-limitations'):
            self.assertIn(needle, entry, needle)
        self.assertEqual(entry.count('Found in 0.3.3; every earlier release started the terminal the same way'), 1)   # the launcher of 0.1.0 already gave only the working directory
        self.assertEqual(entry.count('Found in 0.3.3; the same code was in every earlier release.'), 2)
        self.assertEqual(len(list((ROOT / 'patches/libfm-qt').glob('*.patch'))), 12)

    def test_the_0_3_4_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.3.4.md')
        for heading in ('## Download', '## What changed', '### Added', '### Changed', '### Fixed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertTrue(notes.startswith('# ExplorerQt 0.3.4 - release notes\n\nPatch release of ExplorerQt'))
        self.assertIn('Released 2026-12-12', notes)
        self.assertIn('- `explorerqt_0.3.4_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.4_amd64.deb`', notes)
        self.assertNotIn('explorerqt_0.3.3_amd64.deb', notes)
        self.assertIn('repository tag `v0.3.4`', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertIn('[RELEASE_NOTES_0.3.3.md](RELEASE_NOTES_0.3.3.md)', notes)
        self.assertIn('now with 12 patches', notes)
        for needle in ('0.004 ms of CPU per recorded rename', '1.81-1.85 ms', '1.93-2.20 ms', '**A difference from Windows, asked by the owner:**',
                       'Found in 0.3.3; every earlier release started the terminal the same way', 'Found in 0.3.3; the same code was in every earlier release.'):
            self.assertIn(needle, notes, needle)
        self.assertIn('Larry Ewing', notes)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('Undo works only inside a folder the operation involved', 'in memory only', 'at most 50 entries', 'Not recorded for Undo:',
                       'permanent deletion, links and any operation on a remote folder', 'drops the whole history',
                       'The English texts of Undo (the menu rows, Item Not Found, Cannot undo) are inferred', 'A dismissed refusal keeps the old name, unlike Windows.',
                       'Minimizing the window was tested offscreen', 'Only win11terminal was started for real', 'were not tested',
                       'a script path with spaces may be split there (not tested)', '`desktop_id`, `launch` and `custom_args`',
                       'Opening the Send to submenu of the classic context menu still reads every mount',
                       'Context menus do not fade, unlike Windows', 'Wayland', 'Shift+F10', 'X11 only', 'machine-generated',
                       'the 14 new messages of this release are kept in English in Mapudungun, Luganda, Interlingue and Kabyle', '[0.3.3](RELEASE_NOTES_0.3.3.md#known-limitations)'):
            self.assertIn(needle, limits, needle)
        readme = text('README.md')
        self.assertIn('[0.3.4](docs/RELEASE_NOTES_0.3.4.md)', readme)   # the README still links the notes of the previous release

    def test_the_0_3_5_changelog_entry_is_dated_organised_by_category_and_says_what_was_measured(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[0\.3\.6\] - \d{4}-\d{2}-\d{2}\n\n(?:(?!## ).*\n)*## \[0\.3\.5\]')   # the 0.3.5 section sits right below the 0.3.6 one
        entry = changelog[changelog.index('## [0.3.5]'):changelog.index('## [0.3.4]')]
        self.assertTrue(entry.startswith('## [0.3.5] - 2026-12-14\n\nPatch release: '))
        for heading in ('### Added', '### Changed', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Added'), entry.index('### Changed'))
        self.assertLess(entry.index('### Changed'), entry.index('### Fixed'))
        self.assertLess(entry.index('### Fixed'), entry.index('### Known limitations'))
        for needle in ('**Properties > Details by file type.**', 'docs/fidelity/properties-details.md', 'Description, Origin, Image, Camera, Advanced photo and GPS',
                       'frame width and height, frame rate, length and the audio stream', 'embedding rights', '"(multiple values)"',
                       'on a worker thread', 'more than 64 selected files get the File rows only',
                       'MP4/MOV/M4A, Matroska/WebM, MP3, FLAC, Ogg/Opus and WAV', 'Debug build, one CPU core', '0.8 ms more than a text file (10.0 vs 9.2 ms)',
                       '1.2 ms more', 'about 56 ms after the window opened',
                       '**Show only on compatible files**', '**Edit in text editor**', 'Folder Options > View > Customize...', '`onlyCompatibleFiles`',
                       '**Edit in text editor appears only on text files by default.**', 'also for existing menu configurations', '`text/plain`', 'an empty file',
                       'To get the old behavior back', 'untick **Show only on compatible files**', 'no file read and no `stat`',
                       '**ExplorerQt answers `org.freedesktop.FileManager1` while it is the default file manager**', 'never queues for it and installs no activation file',
                       'nothing is ever opened or run', 'docs/fidelity/show-items.md', '**The package suggests `ffmpeg`**', 'apt does not install Suggests by default',
                       '**"Show in folder" in other programs', 'opened the file itself instead of its folder**', 'the Cinnamon desktop', 'with the item selected',
                       '**Properties decoded the whole picture on the interface thread**', '+33 ms of interface-thread CPU for a 4K JPEG',
                       'docs/RELEASE_NOTES_0.3.5.md#known-limitations'):
            self.assertIn(needle, entry, needle)
        self.assertEqual(entry.count('Found in 0.3.4; the same code was in every earlier release.'), 2)   # Application::launchFiles and the image decode are identical in v0.1.0
        self.assertEqual(len(list((ROOT / 'patches/libfm-qt').glob('*.patch'))), 12)
        self.assertIn('Suggests: ffmpeg', text('scripts/make-deb.sh'))

    def test_the_0_3_5_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.3.5.md')
        for heading in ('## Download', '## What changed', '### Added', '### Changed', '### Fixed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertTrue(notes.startswith('# ExplorerQt 0.3.5 - release notes\n\nPatch release of ExplorerQt'))
        self.assertIn('Released 2026-12-14', notes)
        self.assertIn('- `explorerqt_0.3.5_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.5_amd64.deb`', notes)
        self.assertNotIn('explorerqt_0.3.4_amd64.deb', notes)
        self.assertIn('repository tag `v0.3.5`', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertIn('[RELEASE_NOTES_0.3.4.md](RELEASE_NOTES_0.3.4.md)', notes)
        self.assertIn('12 patches', notes)
        self.assertIn('It now suggests `ffmpeg`', notes)
        for needle in ('0.8 ms more than those of a text file (10.0 vs 9.2 ms)', '1.2 ms more', 'about 56 ms after the window opened', '+33 ms of interface-thread CPU for a 4K JPEG',
                       'untick **Show only on compatible files**', 'the Cinnamon desktop', 'Found in 0.3.4; the same code was in every earlier release.'):
            self.assertIn(needle, notes, needle)
        self.assertEqual(notes.count('Found in 0.3.4; the same code was in every earlier release.'), 2)
        self.assertIn('Larry Ewing', notes)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('The Details values are read-only.', '**Remove Properties and Personal Information**', 'EXE and DLL files show the rows of their version resource empty',
                       '**Without `ffprobe`**', 'the video bit rates stay empty', 'AVI, WMV/WMA, MPEG streams', 'The English labels of the Details rows are inferred',
                       'Edit in text editor is hidden on non-text files by default, unlike Windows', 'not clicked end to end on a real desktop',
                       'does not take `org.freedesktop.FileManager1` when its current owner does not allow replacement', 'opens a new window',
                       'Opening the Send to submenu of the classic context menu still reads every mount',
                       'Context menus do not fade, unlike Windows', 'Wayland', 'Shift+F10', 'X11 only', 'machine-generated',
                       'the 162 new messages of this release are kept in English in Mapudungun, Luganda, Interlingue and Kabyle', '[0.3.4](RELEASE_NOTES_0.3.4.md#known-limitations)'):
            self.assertIn(needle, limits, needle)
        other = 'ne' + 'mo'   # built from fragments: the desktop is named by its desktop, never by its file manager's program (tests/test_naming.py)
        self.assertNotRegex(notes, r'(?i)(?<![A-Za-z])' + other + r'(?![a-z])')
        readme = text('README.md')
        self.assertIn('[0.3.5](docs/RELEASE_NOTES_0.3.5.md)', readme)   # the README still links the notes of the previous release
        self.assertNotIn('it does not implement `org.freedesktop.FileManager1`', readme)   # 0.3.5 serves the name while it is the default
        self.assertIn('only while it is the default does it ask for `org.freedesktop.FileManager1`', readme)

    def test_the_0_3_6_changelog_entry_is_dated_organised_by_category_and_says_since_when(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[Unreleased\]\n\n(?:(?!## ).*\n)*## \[0\.8\.0\]')   # what is waiting for the next release sits in Unreleased
        entry = changelog[changelog.index('## [0.3.6]'):changelog.index('## [0.3.5]')]
        self.assertTrue(entry.startswith('## [0.3.6] - 2026-12-14\n\nPatch release: '))
        for heading in ('### Changed', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Changed'), entry.index('### Fixed'))
        self.assertLess(entry.index('### Fixed'), entry.index('### Known limitations'))
        for needle in ('**A click on an earlier crumb of the address bar drops the crumbs ahead.**', 'Windows keeps the crumbs of the folder you left after such a click (measured)',
                       'the owner asked for this behavior', 'docs/fidelity/address-bar-behavior.md', '(D11)',
                       '**The arrow after a folder of a remote or user-space mount did nothing.**', 'rclone', 'sshfs', '`smb://`', '`sftp://`', '`mtp://`',
                       '"Loading…" at once', 'never by the window', 'under 50 ms over a folder that takes 700 ms to answer',
                       '"The folder did not respond (timed out)" after 6 seconds', 'Closing the list cancels the read',
                       '**A missing file given on the command line opened nothing.**', 'exit code 1', 'the folder now opens without a selection',
                       'a mistyped folder name keeps its error', 'docs/fidelity/show-items.md',
                       '**Properties > Details did not see `ffprobe` or `pdfinfo` installed while the app was running.**', 'at every opening of a Properties dialog',
                       'docs/fidelity/properties-details.md',
                       '**"Open with" missed applications whose `.desktop` file sits in a folder without a current `mimeinfo.cache`**', '`update-desktop-database`',
                       '`MimeType=` keys', 'two `stat()` calls per data folder',
                       '**The Undo and Redo rows of the command bar\'s "···" menu had no glyph.**', '"Arrow Undo"', 'docs/fidelity/undo.md',
                       'the context-menu **Customize...** button is on the **View** tab of Folder Options', 'docs/RELEASE_NOTES_0.3.6.md#known-limitations'):
            self.assertIn(needle, entry, needle)
        # since when, checked in the tags: the remote rule and the GIO-only listing (appsForType) are identical in v0.1.0, the missing-path error
        # too; the ffprobe lookup came with the Details tab (0.3.5) and the glyph-less rows with Undo (0.3.4)
        self.assertEqual(entry.count('Found in 0.3.5; every earlier release had the same rule'), 1)
        self.assertEqual(entry.count('Found in 0.3.5; the same code was in every earlier release.'), 1)
        self.assertEqual(entry.count('Found in 0.3.5; earlier releases refused a missing path the same way.'), 1)
        self.assertEqual(entry.count('Found in 0.3.5, where the Details tab was introduced.'), 1)
        self.assertEqual(entry.count('Introduced in 0.3.4 with those rows; the same code was in 0.3.5.'), 1)
        self.assertNotIn('Folder Options > General > Customize', changelog)   # the 0.3.5 entry is corrected too
        self.assertEqual(len(list((ROOT / 'patches/libfm-qt').glob('*.patch'))), 12)

    def test_the_0_3_6_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.3.6.md')
        for heading in ('## Download', '## What changed', '### Changed', '### Fixed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertTrue(notes.startswith('# ExplorerQt 0.3.6 - release notes\n\nPatch release of ExplorerQt'))
        self.assertIn('Released 2026-12-14', notes)
        self.assertIn('- `explorerqt_0.3.6_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.6_amd64.deb`', notes)
        self.assertNotIn('explorerqt_0.3.5_amd64.deb', notes)
        self.assertIn('repository tag `v0.3.6`', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertIn('[RELEASE_NOTES_0.3.5.md](RELEASE_NOTES_0.3.5.md)', notes)
        self.assertIn('12 patches', notes)
        for needle in ('under 50 ms over a folder that takes 700 ms to answer', 'after 6 seconds', 'two `stat()` calls per data folder', '(D11)',
                       'Found in 0.3.5; every earlier release had the same rule', 'Found in 0.3.5; the same code was in every earlier release.',
                       'Found in 0.3.5; earlier releases refused a missing path the same way.', 'Found in 0.3.5, where the Details tab was introduced.',
                       'Introduced in 0.3.4 with those rows; the same code was in 0.3.5.'):
            self.assertIn(needle, notes, needle)
        self.assertIn('Larry Ewing', notes)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('**The sub-folder lists of remote folders were not tested against real smb, sftp or mtp servers, nor clicked in the window on a real rclone mount.**',
                       'up to 30 seconds old', 'This rule is not covered by a test',
                       '**The Open / Save dialog lists the sub-folders of a remote folder in its address bar but still refuses to enter remote folders**',
                       '**A click on an earlier crumb drops the crumbs ahead, unlike Windows**',
                       '**The Undo and Redo glyphs are the Fluent ones in the Windows icon theme too**', 'only when every selected file has the same type',
                       'Context menus do not fade, unlike Windows', 'Wayland', 'X11 only', 'machine-generated', 'this release adds no new messages',
                       '[0.3.5](RELEASE_NOTES_0.3.5.md#known-limitations)'):
            self.assertIn(needle, limits, needle)
        other = 'ne' + 'mo'   # built from fragments: the desktop is named by its desktop, never by its file manager's program (tests/test_naming.py)
        self.assertNotRegex(notes, r'(?i)(?<![A-Za-z])' + other + r'(?![a-z])')
        readme = text('README.md')
        self.assertIn('[0.3.6](docs/RELEASE_NOTES_0.3.6.md)', readme)   # the README still links the notes of the previous release

    def test_the_0_4_0_release_documents_have_their_sections_and_the_honest_limits(self):
        changelog = text('CHANGELOG.md')
        entry = changelog[changelog.index('## [0.4.0]'):changelog.index('## [0.3.6]')]
        for heading in ('### Added', '### Changed', '### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        notes = text('docs/RELEASE_NOTES_0.4.0.md')
        for heading in ('## Download', '## What changed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('explorerqt_0.4.0_amd64.deb', notes)
        self.assertIn('repository tag `v0.4.0`', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('never against a real volume', 'applies to ExplorerQt only', 'X11 only', 'machine-generated'):
            self.assertIn(needle, limits, needle)
        readme = text('README.md')
        self.assertIn('[0.4.0](docs/RELEASE_NOTES_0.4.0.md)', readme)   # the README still links the notes of the previous release

    def test_the_0_4_1_release_documents_have_their_sections_and_the_honest_limits(self):
        changelog = text('CHANGELOG.md')
        entry = changelog[changelog.index('## [0.4.1]'):changelog.index('## [0.4.0]')]
        self.assertTrue(entry.startswith('## [0.4.1] - 2026-12-25\n\nPatch release: '))
        for heading in ('### Fixed', '### Known limitations'):
            self.assertIn(heading, entry)
        notes = text('docs/RELEASE_NOTES_0.4.1.md')
        for heading in ('## Download', '## What changed', '### Fixed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-25', notes)
        self.assertIn('explorerqt_0.4.1_amd64.deb', notes)
        self.assertNotIn('explorerqt_0.4.0_amd64.deb', notes)
        self.assertIn('repository tag `v0.4.1`', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('Google Chrome 159 (Flatpak)', 'nested X server', 'real mouse', 'other programs', 'up to 0.5 s', '2 s if that program does not answer',
                       'only on a monitor other than the primary one', 'X11 only', 'machine-generated'):
            self.assertIn(needle, limits, needle)
        readme = text('README.md')
        self.assertIn('[0.4.1](docs/RELEASE_NOTES_0.4.1.md)', readme)   # the README still links the notes of the previous release

    def test_the_0_5_0_release_documents_have_their_sections_and_the_honest_limits(self):
        changelog = text('CHANGELOG.md')
        entry = changelog[changelog.index('## [0.5.0]'):changelog.index('## [0.4.1]')]
        self.assertTrue(entry.startswith('## [0.5.0] - 2026-12-25\n\nMinor release: '))
        notes = text('docs/RELEASE_NOTES_0.5.0.md')
        for rel, body in (('changelog', entry), ('notes', notes)):
            for heading in ('### Added', '### Changed', '### Removed', '### Fixed'):
                self.assertIn(heading, body, rel)
            # the menu that acted on another file is the first fix, and says which versions had it
            first = body[body.index('### Fixed\n') + len('### Fixed\n'):].split('\n- ')[0]
            for needle in ('Shift + right click', 'wrong item', 'In 0.4.1 and earlier', 'under the pointer'):
                self.assertIn(needle, first, rel)
        for heading in ('## Download', '## After updating', '## What changed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-25', notes)
        self.assertEqual(set(re.findall(r'explorerqt_([\d.]+)_amd64\.deb', notes)), {'0.5.0'})
        self.assertIn('repository tag `v0.5.0`', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        after = notes[notes.index('## After updating'):notes.index('## What changed')]
        for needle in ('never adjusted open in Details, by name', 'Apply to Folders in 0.4.1', '| Icon theme | Preferences > Display |', 'Preferences > User Interface',
                       'Shift + right click', 'Select all', 'Open with and New on a folder'):
            self.assertIn(needle, after, needle)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('really remote server', 'computers of the Network view', 'submenus outside a common folder', 'left out', 'adapted', 'gnome-disk-image-mounter',
                       'does not answer still keeps the Open / Save dialog from opening', 'synthetic pointer', 'X11 only', 'machine-generated'):
            self.assertIn(needle, limits, needle)
        readme = text('README.md')
        self.assertIn('[0.5.0](docs/RELEASE_NOTES_0.5.0.md)', readme)   # the README still links the notes of the previous release

    def test_the_0_6_0_release_documents_have_their_sections_and_the_honest_limits(self):
        changelog = text('CHANGELOG.md')
        entry = changelog[changelog.index('## [0.6.0]'):changelog.index('## [0.5.0]')]
        self.assertTrue(entry.startswith('## [0.6.0] - 2026-12-26\n\nMinor release: '))
        notes = text('docs/RELEASE_NOTES_0.6.0.md')
        for rel, body in (('changelog', entry), ('notes', notes)):
            for heading in ('### Added', '### Changed', '### Fixed'):
                self.assertIn(heading, body, rel)
            # the selection that changed by itself is the first fix, and says what was proven and what is only probable
            first = ' '.join(body[body.index('### Fixed\n') + len('### Fixed\n'):].split('\n- ')[0].split())
            for needle in ('"Single-click to open an item"', 'turning the wheel', 'Delete then took the wrong files', 'added to it while Ctrl was held',
                           'in 0.5.0, and probably in earlier versions', 'double-click to open, was not affected'):
                self.assertIn(needle, first, rel)
        for heading in ('## Download', '## After updating', '## What changed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-26', notes)
        self.assertEqual(set(re.findall(r'explorerqt_([\d.]+)_amd64\.deb', notes)), {'0.6.0'})
        self.assertIn('repository tag `v0.6.0`', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        after = notes[notes.index('## After updating'):notes.index('## What changed')]
        for needle in ('Large icons button of the status bar now shows icons of 96 px', '48 px', 'Medium icons', 'no longer scrolls'):
            self.assertIn(needle, after, needle)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('ends at Details', 'Tiles and Content', 'named views only', 'While a menu is open', 'selection rectangle', 'only with simulated events', 'around 35 px',
                       'right-to-left languages', 'under heavy load, in 0.4.1 and in 0.5.0', '`--remember-key`', '`file-dialog-views.json`', 'does not answer keeps the Open / Save dialog from opening',
                       'gnome-disk-image-mounter', 'X11 only', 'machine-generated', '[0.5.0](RELEASE_NOTES_0.5.0.md#known-limitations)'):
            self.assertIn(needle, limits, needle)
        readme = text('README.md')
        self.assertIn('[0.6.0](docs/RELEASE_NOTES_0.6.0.md)', readme)   # the README still links the notes of the previous release
        self.assertIn('- Ctrl + mouse wheel changes the size of the icons', readme)

    def test_the_0_7_0_release_documents_have_their_sections_and_the_honest_limits(self):
        changelog = text('CHANGELOG.md')
        entry = changelog[changelog.index('## [0.7.0]'):changelog.index('## [0.6.0]')]
        self.assertTrue(entry.startswith('## [0.7.0] - 2026-12-27\n\nMinor release: '))
        notes = text('docs/RELEASE_NOTES_0.7.0.md')
        for rel, body in (('changelog', entry), ('notes', notes)):
            flat = ' '.join(body.split())
            for needle in ('### Added', '### Changed', '### Fixed', 'Filter by column in the Details view', 'never selected', 'Reset everything…', 'focus on Cancel',
                           'Rotate right is a button of the command bar', 'The mouse wheel scrolls as on Windows 11', '"Disable smooth scrolling"',
                           '"Prefer the downloaded icons"', '"Mark the filtered column in the dark theme"', 'lights up under the pointer',
                           'no longer empties a list of recent files'):
                self.assertIn(needle, flat, f'{rel}: {needle}')
        for heading in ('## Download', '## After updating', '## What changed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-27', notes)
        self.assertEqual(set(re.findall(r'explorerqt_([\d.]+)_amd64\.deb', notes)), {'0.7.0'})
        self.assertIn('repository tag `v0.7.0`', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        after = notes[notes.index('## After updating'):notes.index('## What changed')]
        for needle in ('mouse wheel behaves differently', 'Prefer the downloaded icons', 'a filtered column has no mark'):
            self.assertIn(needle, after, needle)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('nothing shows that items are filtered out', 'one day of the week', 'over 80 GB was not measured', 'two real monitors', '4 px on each side',
                       'only with simulated events', 'no Burn button', '100 % only', 'right-to-left languages', 'does not answer keeps the Open / Save dialog from opening',
                       'X11 only', 'machine-generated', '[0.6.0](RELEASE_NOTES_0.6.0.md#known-limitations)'):
            self.assertIn(needle, limits, needle)
        readme = text('README.md')
        self.assertIn('[0.7.0](docs/RELEASE_NOTES_0.7.0.md)', readme)   # the README still links the notes of the previous release
        self.assertIn('Reset everything…', readme)

    def test_the_0_8_0_release_documents_have_their_sections_and_the_honest_limits(self):
        changelog = text('CHANGELOG.md')
        entry = changelog[changelog.index('## [0.8.0]'):changelog.index('## [0.7.0]')]
        self.assertTrue(entry.startswith('## [0.8.0] - 2026-12-28\n\nMinor release: '))
        notes = text('docs/RELEASE_NOTES_0.8.0.md')
        for rel, body in (('changelog', entry), ('notes', notes)):
            flat = ' '.join(body.split())
            for needle in ('### Added', '### Changed', '### Fixed', 'A library can be given a name of your own', 'the folder on disk is not renamed or moved',
                           '\"Smooth scrolling\"', 'off by default', 'listed in a new order: User Interface, Display, Thumbnail, Language, Behavior, Folders, Libraries, Volume, Other apps, Advanced',
                           '\"Animate scrolling\"', 'no longer renames the file selected in the list', 'no longer crashes', 'The 8 new messages'):
                self.assertIn(needle, flat, f'{rel}: {needle}')
        for heading in ('## Download', '## After updating', '## What changed', '### Tests and origin', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-28', notes)
        self.assertEqual(set(re.findall(r'explorerqt_([\d.]+)_amd64\.deb', notes)), {'0.8.0'})
        self.assertIn('repository tag `v0.8.0`', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        limits = notes[notes.index('## Known limitations'):notes.index('## Licenses and attribution')]
        for needle in ('F2 right after a click', 'displayed name only', 'file chooser portal', 'simulated wheel events', 'X11 only',
                       'does not answer keeps the Open / Save dialog from opening', 'machine-generated', '[0.7.0](RELEASE_NOTES_0.7.0.md#known-limitations)'):
            self.assertIn(needle, limits, needle)
        readme = text('README.md')
        self.assertIn('docs/RELEASE_NOTES_0.8.0.md#known-limitations', readme)
        self.assertIn('[Release notes 0.8.0](docs/RELEASE_NOTES_0.8.0.md)', readme)
        self.assertIn('the twentieth tagged release (0.7.0, 0.6.0,', readme)
        self.assertIn('can be given a name of your own', readme)

    def test_the_0_2_4_changelog_entry_is_dated_and_says_what_moved_and_what_is_recommended(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[0\.2\.5\] - \d{4}-\d{2}-\d{2}\n\n(?:(?!## ).*\n)*## \[0\.2\.4\]')   # the 0.2.4 section sits right below the 0.2.5 one
        entry = changelog[changelog.index('## [0.2.4]'):changelog.index('## [0.2.3]')]
        self.assertTrue(entry.startswith('## [0.2.4] - 2026-12-07\n\nSmall release: '))
        for heading in ('### Changed', '### Known limitations'):
            self.assertIn(heading, entry)
        self.assertLess(entry.index('### Changed'), entry.index('### Known limitations'))
        self.assertIn('**Folder Options:**', entry)
        self.assertIn('moved from the "General" tab to the "View" tab', entry)
        self.assertIn('**The `.deb` recommends the `zip` package.**', entry)
        self.assertIn('"The zip program was not found."', entry)   # the message of the app, in its English catalogue form
        self.assertIn('recommended package, not a dependency', entry)

    def test_the_0_2_4_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.2.4.md')
        for heading in ('## Download', '## What changed', '### Changed', '## What to check', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-07', notes)
        self.assertIn('explorerqt_0.2.4_amd64.deb', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertNotIn('Ubuntu 24.04 / Linux Mint 22', notes)
        self.assertIn('Larry Ewing', notes)
        self.assertIn('a recommended package, not a dependency', notes)
        self.assertIn('"The zip program was not found."', notes)
        self.assertIn('Recommends', notes)
        for needle in ('Wayland', 'Shift+F10', 'X11 only', 'machine-generated', 'Restore Defaults'):
            self.assertIn(needle, notes, needle)
        readme = text('README.md')
        self.assertIn('[0.2.4](docs/RELEASE_NOTES_0.2.4.md)', readme)   # the README still links the notes of the previous release

    def test_the_package_recommends_zip_and_the_docs_say_so(self):
        self.assertRegex(text('scripts/make-deb.sh'), r'(?m)^Recommends: [^\n]*\bzip\b')
        self.assertNotRegex(text('scripts/make-deb.sh'), r'(?m)^Depends: [^\n]*\bzip\b')
        self.assertIn('gvfs, zip', text('docs/PACKAGING.md'))
        self.assertRegex(text('scripts/make-deb.sh'), r'(?m)^Recommends: [^\n]*\bpoppler-utils\b')   # 0.3.3: pdftotext for the text of PDFs in the search
        self.assertIn('gvfs, zip, poppler-utils`', text('docs/PACKAGING.md'))

    def test_the_0_2_1_release_notes_have_their_sections_and_the_honest_download_line(self):
        notes = text('docs/RELEASE_NOTES_0.2.1.md')
        for heading in ('## Download', '## What changed', '### Added', '### Changed', '### Fixed', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-05', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertNotIn('Ubuntu 24.04 / Linux Mint 22', notes)   # the claim of 0.2.0 that was never tested
        self.assertIn('Larry Ewing', notes)
        for needle in ('build 26300', 'recent-files.conf', 'home.conf', 'folder-views.json', 'context-menu-editor.conf', 'FileManager1', 'Wayland',
                       'private sessions', 'machine-generated'):
            self.assertIn(needle, notes, needle)

    def test_the_0_2_2_release_notes_have_their_sections_and_the_honest_limits(self):
        notes = text('docs/RELEASE_NOTES_0.2.2.md')
        for heading in ('## Download', '## What changed', '### Added', '### Changed', '### Fixed', '## Known limitations', '## Licenses and attribution'):
            self.assertIn(heading, notes)
        self.assertIn('Released 2026-12-05', notes)
        self.assertIn('Linux Mint 22 is based on it but was not tested directly', notes)
        self.assertIn('Ubuntu 22.04 does not install', notes)
        self.assertNotIn('Ubuntu 24.04 / Linux Mint 22', notes)
        self.assertIn('did nothing in 0.2.0 and 0.2.1', notes)   # the broken buttons are named as a bug of the two earlier releases
        self.assertIn('Larry Ewing', notes)
        for needle in ('Wayland', 'Shift+F10', 'Portuguese (Brazil) only', '339 px', 'acrylic', 'settings.conf', 'Pinned tiles', 'Fluent', 'private sessions',
                       'machine-generated'):
            self.assertIn(needle, notes, needle)

    def test_the_release_notes_point_to_the_checksum_file_of_the_release(self):
        # The package embeds the commit it was built from and the notes live in that commit, so the notes cannot quote the
        # package's own SHA-256: they point to the SHA256SUMS file that is attached to the release.
        notes = text('docs/RELEASE_NOTES_0.2.0.md')
        self.assertIn('explorerqt_0.2.0_amd64.deb', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertNotIn('@DEB_SHA256@', notes)
        notes = text('docs/RELEASE_NOTES_0.2.1.md')
        self.assertIn('explorerqt_0.2.1_amd64.deb', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertNotIn('@DEB_SHA256@', notes)
        notes = text('docs/RELEASE_NOTES_0.2.2.md')
        self.assertIn('explorerqt_0.2.2_amd64.deb', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertNotIn('@DEB_SHA256@', notes)
        notes = text('docs/RELEASE_NOTES_0.2.3.md')
        self.assertIn('explorerqt_0.2.3_amd64.deb', notes)
        self.assertIn('`SHA256SUMS` file attached to the release', notes)
        self.assertIn('sha256sum -c SHA256SUMS', notes)
        self.assertNotIn('@DEB_SHA256@', notes)

    def test_the_counts_quoted_by_the_release_documents_are_the_measured_ones(self):
        import json
        s = json.loads(text('docs/origin-stats.json'))
        changelog = text('CHANGELOG.md')
        current = changelog[changelog.index('## [0.8.0]'):changelog.index('## [0.7.0]')]   # the release the measurement belongs to
        for rel, body in (('CHANGELOG.md [0.8.0]', current), ('docs/RELEASE_NOTES_0.8.0.md', text('docs/RELEASE_NOTES_0.8.0.md'))):
            self.assertTrue(f"{s['ctest_entries']} CTest entries" in body, f'{rel} must quote the measured number of CTest entries')
            m = re.search(r'([\d.]+) % of the original PCManFM-Qt lines are still present', body)
            self.assertTrue(m, rel)
            self.assertEqual(m.group(1), f"{s['pct_base_surviving']:.1f}", rel)
        m = re.search(r"([\d.]+) % of today's application code \(([\d,]+) of ([\d,]+) lines\) was written after the fork", text('docs/RELEASE_NOTES_0.8.0.md'))
        self.assertTrue(m)
        self.assertEqual(m.groups(), (f"{s['pct_new_lines']:.1f}", f"{s['new_lines']:,}", f"{s['head_lines']:,}"))
        m = re.search(r"\((\d+) in a Release configuration", text('docs/RELEASE_NOTES_0.8.0.md'))
        self.assertTrue(m)
        self.assertLess(int(m.group(1)), s['ctest_entries'])
        quoted = {rel: re.search(r'\((\d+) in a Release configuration', body) for rel, body in (('README.md', text('README.md')), ('CHANGELOG.md [0.8.0]', current),
                                                                                              ('docs/RELEASE_NOTES_0.8.0.md', text('docs/RELEASE_NOTES_0.8.0.md')))}
        self.assertTrue(all(quoted.values()), quoted)
        self.assertEqual(len({v.group(1) for v in quoted.values()}), 1, 'README, changelog and release notes quote the same Release count')

    def test_the_publishing_audit_records_the_decisions(self):
        audit = text('docs/PUBLISHING_AUDIT.md')
        self.assertNotIn('TODO-DECISION', audit)   # every decision is answered before the repository is public
        decision = audit[audit.index('\n## Decision'):]
        self.assertIn('Decision date: 2026-12-04', decision)
        for heading in ('### (a) Screenshots of the real Windows interface', '### (b) Personal e-mail address', '### (c) Re-creation of the repository',
                        '### (d) Commit hashes', '### (e) Release tags'):
            self.assertIn(heading, decision)
        for part in decision.split('### (')[1:]:
            self.assertIn('2026-12-04', part)
        for needle in ('176182924+Grekto-dev@users.noreply.github.com', 'ExplorerQt-private-backup', 'REMOVED from the working tree and from all commits',
                       'RE-CREATED', 'REMAPPED', 'v0.1.0'):
            self.assertIn(needle, decision)
        for needle in ('Windows UI screenshots', 'Risks for the owner', 'Tux drawing', 'Hayden'):
            self.assertIn(needle, audit)

    def test_the_audit_counts_the_tracked_pngs_and_none_of_the_removed_captures_is_left(self):
        tracked = git_files()
        if tracked is None:
            self.skipTest('not a git checkout')
        pngs = [f for f in tracked if f.endswith('.png')]
        m = re.search(r'PNG images \((\d+),', text('docs/PUBLISHING_AUDIT.md'))
        self.assertTrue(m)
        self.assertEqual(int(m.group(1)), len(pngs), 'the audit must quote the number of tracked PNGs')
        for rel in REMOVED_CAPTURES:
            with self.subTest(rel):
                self.assertNotIn(rel, tracked)
                self.assertFalse((ROOT / rel).exists(), rel)

    def test_no_relative_link_of_any_markdown_file_is_broken(self):
        tracked = git_files()
        if tracked is None:
            self.skipTest('not a git checkout')
        known = set(tracked) | {str(parent) for f in tracked for parent in Path(f).parents}
        broken = []
        for rel in tracked:
            if not rel.endswith('.md'):
                continue
            in_code = False
            for number, line in enumerate(text(rel).split('\n'), 1):
                if line.lstrip().startswith('```'):
                    in_code = not in_code
                if in_code:
                    continue
                for match in LINK.finditer(line):
                    target = (match.group(1) or match.group(2)).split('#')[0].split('?')[0]
                    if not target or re.match(r'^[A-Za-z][A-Za-z0-9+.-]*:', target):
                        continue
                    resolved = os.path.normpath(os.path.join(os.path.dirname(rel), target))
                    if resolved not in known and resolved != '.':
                        broken.append(f'{rel}:{number} {target}')
        self.assertEqual(broken, [], 'relative links to files that are not tracked')

    def test_the_contributors_file_states_the_licence_and_translation_rules(self):
        contributing = text('CONTRIBUTING.md')
        for needle in ('GPL-2.0-or-later', 'SPDX-License-Identifier', '## Translations', 'AI', 'Microsoft'):
            self.assertIn(needle, contributing)

    def test_code_of_conduct_cites_its_licence(self):
        self.assertIn('CC BY 4.0', text('CODE_OF_CONDUCT.md'))

    def test_the_new_name_is_used_in_the_install_and_architecture_pages(self):
        for rel in ('docs/INSTALL.md', 'docs/ARCHITECTURE.md'):
            body = text(rel)
            self.assertIn('explorerqt', body)
        self.assertIn('~/.local/opt/explorerqt', text('docs/INSTALL.md'))
        self.assertIn('~/.config/explorerqt', text('docs/INSTALL.md'))

    def test_issue_templates_name_this_project_only(self):
        for rel in ('.github/ISSUE_TEMPLATE/bug_report.md', '.github/ISSUE_TEMPLATE/feature_request.md', '.github/ISSUE_TEMPLATE/config.yml'):
            body = text(rel)
            self.assertNotRegex(body, r'(?i)pcmanfm-?qt|lxqt discussions')
        self.assertFalse((ROOT / '.github/ISSUE_TEMPLATE.md').exists(), 'the old single template hides the new ones')

    # Clean-system test of 0.3.5: the docs sent users to a tab that did not have the context-menu "Customize..." button. Since p19 the button is on the
    # User Interface page of Preferences and Folder Options has none; the access instructions must say so.
    def test_the_docs_name_the_page_that_holds_the_context_menu_customize_button(self):
        prefs = text('pcmanfm/preferencesdialog.cpp')
        functions = [(m.start(), m.group(1)) for m in re.finditer(r'^\w[\w:&* ]* PreferencesDialog::(\w+)\(', prefs, re.M)]
        self.assertEqual(max(f for f in functions if f[0] < prefs.index('"customizeContextMenu"'))[1], 'initUiPage')
        self.assertNotIn('customizeContextMenu', text('pcmanfm/explorerfolderoptions.cpp'))
        self.assertIn('Preferences ▸ User Interface ▸ `Personalizar…`', text('docs/fidelity/context-menu-customization.md'))
        self.assertIn('**Preferences ▸ User Interface**', text('docs/fidelity/context-menu-reference.md'))


if __name__ == '__main__':
    unittest.main()
