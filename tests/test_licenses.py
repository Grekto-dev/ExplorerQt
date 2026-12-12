#!/usr/bin/env python3
"""Licence files, headers and notices are complete and say the same thing: ExplorerQt is GPL-2.0-or-later (like PCManFM-Qt).

SPDX-License-Identifier: GPL-2.0-or-later
"""
from pathlib import Path
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]


def tracked():
    out = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-z'], capture_output=True, check=True).stdout.decode()
    return [p for p in out.split('\0') if p and (ROOT / p).is_file() and not (ROOT / p).is_symlink()]


def head(rel, n=3000):
    return (ROOT / rel).read_text(encoding='utf-8', errors='replace')[:n]


SOURCE_SUFFIXES = ('.cpp', '.h', '.py', '.sh')
NOTICE = re.compile(r'SPDX-License-Identifier|General Public License|Lesser General Public|Permission is hereby granted|MIT License')


class Licences(unittest.TestCase):
    def test_license_file_is_the_gpl_v2_text(self):
        text = (ROOT / 'LICENSE').read_text()
        self.assertIn('GNU GENERAL PUBLIC LICENSE', text)
        self.assertIn('Version 2, June 1991', text)

    def test_every_source_of_the_application_and_its_tests_has_a_notice(self):
        missing = [p for p in tracked() if p.startswith(('pcmanfm/', 'tests/', 'scripts/', 'tools/', 'packaging/')) and p.endswith(SOURCE_SUFFIXES)
                   and not p.startswith(('scripts/fidelity/reference/',)) and not NOTICE.search(head(p, 2500))]
        self.assertEqual(missing, [], 'a source file without a licence notice')

    def test_the_application_code_is_gpl_2_or_later_exactly_as_upstream(self):
        # The SPDX id and the notice text of a file must say the same thing. Upstream's launcher.{h,cpp} carry the LGPL-2.1+ text: their id is
        # LGPL-2.1-or-later (GPL-2.0-or-later over it would contradict the text); every other file is GPL-2.0-or-later.
        lgpl_text = re.compile(r'GNU Lesser General Public[\s*]+License.{0,200}?version[\s*]+2\.1.{0,100}?any later version', re.S)
        wrong = []
        for p in tracked():
            if not (p.startswith('pcmanfm/') and p.endswith(('.cpp', '.h'))):
                continue
            h = head(p, 2500)
            lgpl = bool(lgpl_text.search(h))
            expected = 'LGPL-2.1-or-later' if lgpl else 'GPL-2.0-or-later'
            m = re.search(r'SPDX-License-Identifier:\s*([^\n*]+)', h)
            if m:
                if m.group(1).strip() != expected:
                    wrong.append((p, m.group(1).strip(), 'text says ' + expected))
            elif not lgpl and not re.search(r'either version 2 of the License, or\s*\(at your option\) any later version', h, re.S):
                wrong.append((p, 'no GPL-2+ text'))
        self.assertEqual(wrong, [])

    def test_the_lgpl_files_are_the_two_of_the_launcher_and_the_package_says_so(self):
        lgpl = sorted(p for p in tracked() if p.startswith('pcmanfm/') and p.endswith(('.cpp', '.h'))
                      and re.search(r'GNU Lesser General Public[\s*]+License', head(p, 2500)))
        self.assertEqual(lgpl, ['pcmanfm/launcher.cpp', 'pcmanfm/launcher.h'])
        c = (ROOT / 'packaging/debian-copyright').read_text()
        self.assertIn('pcmanfm/launcher.{h,cpp} (LGPL-2.1+', c)
        self.assertIn('License: GPL-2+ and MIT and LGPL-2.1+', c)

    def test_authors_credit_upstream_and_this_project(self):
        authors = (ROOT / 'AUTHORS').read_text()
        for needle in ('LXQt team', 'Hong Jen Yee (PCMan)', 'ExplorerQt', 'Grekto'):
            self.assertIn(needle, authors)

    def test_upstream_readme_is_kept_with_its_licence_statement(self):
        text = (ROOT / 'README.upstream.md').read_text()
        self.assertIn('PCManFM-Qt', text)
        self.assertRegex(text, r'GPLv2\]\([^)]*\) or any later version')

    def test_debian_copyright_names_every_origin_and_licence(self):
        c = (ROOT / 'packaging/debian-copyright').read_text()
        self.assertIn('Upstream-Name: explorerqt', c)
        self.assertIn('https://github.com/Grekto-dev/ExplorerQt', c)
        for needle in ('Hong Jen Yee (PCMan)', 'LXQt', 'Grekto', 'License: GPL-2+', 'License: LGPL-2.1+', 'LGPL-3', 'MIT', 'SIL OPEN FONT LICENSE', 'Selawik', 'Fluent',
                       'either version 2 of the', 'any later version'):
            self.assertIn(needle, c, needle)

    def test_third_party_notices_cover_the_components_of_the_about_page(self):
        t = (ROOT / 'packaging/THIRD_PARTY_NOTICES.md').read_text()
        for needle in ('ExplorerQt', 'PCManFM-Qt', '0.3.4', 'libfm-qt', 'LGPL-2.1-or-later', 'Qt 6.8.3', 'LGPL-3.0-only', 'Fluent UI System Icons', 'MIT',
                       'Selawik', 'SIL Open Font License 1.1', 'ICU', 'NOT included, NOT redistributed', 'https://github.com/Grekto-dev/ExplorerQt',
                       'trademark'):
            self.assertIn(needle, t, needle)

    def test_the_about_page_lists_what_the_notices_list(self):
        about = (ROOT / 'pcmanfm/exploreraboutdialog.cpp').read_text()
        for needle in ('GPL-2.0-or-later', 'LGPL-2.1-or-later', 'LGPL-3.0-only', 'SIL OFL 1.1', 'Unicode/ICU', 'THIRD_PARTY_NOTICES.md'):
            self.assertIn(needle, about, needle)


if __name__ == '__main__':
    unittest.main()
