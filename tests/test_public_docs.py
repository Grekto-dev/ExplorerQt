#!/usr/bin/env python3
"""The public repository files exist and say what a first-time visitor needs: attribution, trademark notice, a 0.2.0 entry, working relative links, no local paths.

SPDX-License-Identifier: GPL-2.0-or-later
"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]

PUBLIC_FILES = ['README.md', 'CHANGELOG.md', 'CONTRIBUTING.md', 'SECURITY.md', 'CODE_OF_CONDUCT.md', 'docs/RELEASE_NOTES_0.1.0.md', 'docs/RELEASE_NOTES_0.2.0.md',
                'LICENSE', 'AUTHORS', '.github/PULL_REQUEST_TEMPLATE.md', '.github/ISSUE_TEMPLATE/bug_report.md',
                '.github/ISSUE_TEMPLATE/feature_request.md', '.github/ISSUE_TEMPLATE/config.yml', '.gitattributes', '.editorconfig',
                'docs/INSTALL.md', 'docs/ARCHITECTURE.md']
# No local path or other machine detail in what a visitor reads first.
NO_LOCAL_PATHS = ['README.md', 'CHANGELOG.md', 'CONTRIBUTING.md', 'SECURITY.md', 'CODE_OF_CONDUCT.md', 'docs/RELEASE_NOTES_0.1.0.md', 'docs/RELEASE_NOTES_0.2.0.md',
                  'docs/INSTALL.md', 'docs/ARCHITECTURE.md']
LINK = re.compile(r'(?<!\!)\[[^\]]*\]\(([^)\s]+)\)|!\[[^\]]*\]\(([^)\s]+)\)')


def text(rel):
    return (ROOT / rel).read_text(encoding='utf-8')


class PublicDocs(unittest.TestCase):
    def test_the_public_files_exist_and_are_not_empty(self):
        for rel in PUBLIC_FILES:
            with self.subTest(rel):
                self.assertTrue((ROOT / rel).is_file(), rel)
                self.assertGreater((ROOT / rel).stat().st_size, 50, rel)

    def test_relative_links_of_the_readme_resolve(self):
        for rel in ('README.md', 'CHANGELOG.md', 'CONTRIBUTING.md', 'docs/RELEASE_NOTES_0.1.0.md', 'docs/RELEASE_NOTES_0.2.0.md'):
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
        stats = json.loads(text('docs/origin-stats.json'))
        readme = text('README.md')
        self.assertIn(f"{stats['pct_new_lines']:.1f} %", readme)
        self.assertIn(f"{stats['pct_base_surviving']:.1f} %", readme)
        self.assertIn(f"{stats['new_lines']:,} of {stats['head_lines']:,}", readme)

    def test_changelog_has_the_releases_and_the_current_one_matches_cmake(self):
        changelog = text('CHANGELOG.md')
        self.assertRegex(changelog, r'(?m)^## \[0\.1\.0\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[0\.2\.0\] - \d{4}-\d{2}-\d{2}$')
        self.assertRegex(changelog, r'(?m)^## \[Unreleased\]\n\n## \[0\.2\.0\]')   # a new, empty Unreleased section above the current release
        for version in ('0.1.0', '0.2.0'):
            self.assertTrue((ROOT / f'docs/RELEASE_NOTES_{version}.md').is_file(), version)
        current = re.search(r'set\(EXPLORERQT_VERSION "([^"]+)"\)', text('CMakeLists.txt')).group(1)
        self.assertEqual(current, '0.2.0')
        self.assertIn(f'## [{current}]', changelog)
        self.assertIn(f'explorerqt_{current}_amd64.deb', text('README.md'))
        self.assertIn(f'explorerqt_{current}_amd64.deb', text('docs/INSTALL.md'))
        self.assertIn(f'Version: 1:{current}', text('docs/PACKAGING.md'))

    def test_the_public_text_has_no_internal_wording(self):
        for rel in NO_LOCAL_PATHS + ['.github/PULL_REQUEST_TEMPLATE.md']:
            body = text(rel)
            with self.subTest(rel):
                self.assertNotIn('/home/pedro', body)
                self.assertNotRegex(body, r'(?i)\bonda\b')
                self.assertNotRegex(body, r'\bw\d{2}[a-z]?\b')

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


if __name__ == '__main__':
    unittest.main()
