#!/usr/bin/env python3
"""The application is called ExplorerQt (id/package/binary: explorerqt) everywhere, and no tracked file names another file manager.

SPDX-License-Identifier: GPL-2.0-or-later
"""
import configparser
import os
from pathlib import Path
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]
TEXT_SUFFIXES = {'.cpp', '.h', '.ui', '.py', '.sh', '.md', '.txt', '.in', '.desktop', '.ts', '.json', '.yaml', '.yml', '.cmake', '.svg', '.conf', '.xml', '.qrc', ''}
# The ONE place that still names the former application on purpose: it reads the old folders (copy only) on the first run.
FORMER_NAME_ALLOWED = {
    'pcmanfm/explorerlegacymigration.cpp', 'pcmanfm/explorerlegacymigration.h', 'pcmanfm/explorermenuconfig.cpp',
    'tests/legacy/tst_legacymigration.cpp', 'tests/filedialog/tst_fdnavsync.cpp', 'tests/w27int/tst_w27int.cpp', 'tests/test_naming.py', 'docs/ORIGIN.md', 'docs/INSTALL.md', 'README.md', 'CHANGELOG',
    'docs/origin-stats.json', 'scripts/make-deb.sh',
}


def tracked():
    try:
        out = subprocess.run(['git', '-C', str(ROOT), 'ls-files', '-z'], capture_output=True, check=True).stdout.decode()
        return [p for p in out.split('\0') if p and (ROOT / p).is_file() and not (ROOT / p).is_symlink()]
    except (OSError, subprocess.CalledProcessError):
        skip = {'.git', '.state', '.deps', 'build'}
        return [str(p.relative_to(ROOT)) for p in ROOT.rglob('*') if p.is_file() and not skip.intersection(p.relative_to(ROOT).parts)]


def text_of(rel):
    path = ROOT / rel
    if path.suffix not in TEXT_SUFFIXES:
        return None
    try:
        return path.read_text(encoding='utf-8')
    except (UnicodeDecodeError, OSError):
        return None


class Naming(unittest.TestCase):
    def test_cmake_project_and_version(self):
        cmake = (ROOT / 'CMakeLists.txt').read_text()
        self.assertRegex(cmake, r'(?m)^project\(explorerqt\)')
        self.assertRegex(cmake, r'(?m)^set\(EXPLORERQT_VERSION "0\.6\.0"\)')
        self.assertNotIn('preview', re.search(r'(?m)^set\(EXPLORERQT_VERSION "[^"]*"\)', cmake).group(0))

    def test_command_line_option_texts_name_this_application(self):
        # The descriptions of --help come from tr() calls in application.cpp (and from the catalogues keyed on them):
        # none may name the upstream program.
        source = (ROOT / 'pcmanfm/application.cpp').read_text(encoding='utf-8')
        body = source[source.index('bool Application::parseCommandLineArgs()'):]
        body = body[:body.index('parser.process(')]
        self.assertGreater(len(re.findall(r'tr\(\"', body)), 10)   # the option list was really found
        self.assertNotRegex(body, r'(?i)pcmanfm')
        self.assertIn('tr("Run ExplorerQt as a daemon")', body)
        self.assertIn('tr("Quit ExplorerQt")', body)
        for rel in ('pcmanfm/translations/pcmanfm-qt.ts', 'pcmanfm/translations/pcmanfm-qt_pt_BR.ts', 'pcmanfm/translations/pcmanfm-qt_ja.ts'):
            with self.subTest(rel):
                ts = (ROOT / rel).read_text(encoding='utf-8')
                self.assertIn('<source>Run ExplorerQt as a daemon</source>', ts)
                self.assertIn('<source>Quit ExplorerQt</source>', ts)
                self.assertNotIn('<source>Run PCManFM-Qt as a daemon</source>', ts)
                self.assertNotIn('<source>Quit PCManFM-Qt</source>', ts)

    def test_desktop_entries(self):
        for rel in ('packaging/explorerqt.desktop', 'packaging/explorerqt.desktop.in'):
            with self.subTest(rel):
                text = (ROOT / rel).read_text()
                parser = configparser.RawConfigParser(strict=False)
                parser.optionxform = str
                parser.read_string(text)
                entry = parser['Desktop Entry']
                self.assertEqual(entry['Name'], 'ExplorerQt')
                self.assertEqual(entry['StartupWMClass'], 'explorerqt')
                self.assertEqual(entry['Icon'], 'explorerqt')
                self.assertRegex(entry['Exec'], r'(^|/)explorerqt %U$')
                if rel.endswith('.in'):   # the template of the .deb / user prefix carries the "New Window" action
                    self.assertIn('NewWindow', entry.get('Actions', ''))
                    self.assertRegex(parser['Desktop Action NewWindow']['Exec'], r'(^|/)explorerqt -n$')
                self.assertNotRegex(text, r'(?i)win11')
                # English by default and the name ExplorerQt in every language: no localized key of any kind (Name[xx], Comment[xx], ...)
                self.assertNotRegex(text, r'(?m)^[A-Za-z-]+\[[^\]]+\]\s*=')
                for section in parser.sections():
                    self.assertFalse([k for k in parser[section] if '[' in k], section)
        self.assertFalse((ROOT / 'packaging/win11-explorer-qt.desktop').exists())

    def test_files_carry_the_new_name(self):
        for rel in ('packaging/explorerqt.sh', 'packaging/explorerqt.desktop', 'packaging/icons/explorerqt.svg', 'explorerqt.1.in'):
            self.assertTrue((ROOT / rel).is_file(), rel)
        man = (ROOT / 'explorerqt.1.in').read_text().splitlines()[0]
        self.assertTrue(man.startswith('.TH ExplorerQt '), man)

    def test_target_and_runtime_names(self):
        cm = (ROOT / 'pcmanfm/CMakeLists.txt').read_text()
        self.assertIn('add_executable(explorerqt pcmanfm.cpp)', cm)
        app = (ROOT / 'pcmanfm/application.cpp').read_text()
        for needle in ('setApplicationName(QStringLiteral("explorerqt"))', 'setDesktopFileName(QStringLiteral("explorerqt"))',
                       'setApplicationDisplayName(QStringLiteral("ExplorerQt"))', '"org.grekto.ExplorerQt"'):
            self.assertIn(needle, app)
        self.assertIn('ExplorerLegacyMigration::migrate', app)

    def test_the_former_name_only_where_it_is_read_on_purpose(self):
        former = re.compile(r'win11-explorer-qt|Win11 Explorer|Grekto Explorer|GREKTO_EXPLORER|Win11ExplorerQt|win11_explorer_qt')
        offenders = []
        for rel in tracked():
            if rel in FORMER_NAME_ALLOWED:
                continue
            text = text_of(rel)
            if text is None:
                continue
            for number, line in enumerate(text.split('\n'), 1):
                if former.search(line) and '/home/pedro/win11-explorer-qt' not in line:
                    offenders.append(f'{rel}:{number}')
        self.assertEqual(offenders, [])

    def test_no_other_file_manager_is_named(self):
        # "no-other-fm-names": the owner's rule, nothing in the UI, docs, code or catalogues names another file manager. The pattern is built from
        # pieces so this file does not contain the words; it needs a non-letter before ("mnemonic" and "SidePaneMode" are not hits) and no
        # letter after (Unicode: Slovak "nemožno" is not a hit).
        names = ('ne' + 'mo', 'naut' + 'ilus', 'dol' + 'phin', 'thu' + 'nar')
        pattern = re.compile(r'(?<![^\W\d_])(?:' + '|'.join(names) + r')(?![^\W\d_])', re.I)   # any Unicode letter around is not a hit (Slovak "nemo"+"žno")
        offenders = []
        for rel in tracked():
            if rel == 'tests/test_naming.py':
                continue
            text = text_of(rel)
            if text is None:
                continue
            for number, line in enumerate(text.split('\n'), 1):
                if pattern.search(line):
                    offenders.append(f'{rel}:{number}')
        self.assertEqual(offenders, [], 'another file manager is named in a tracked file')


if __name__ == '__main__':
    unittest.main()
