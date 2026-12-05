#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""The language of `explorerqt-portal` on the command line: ENGLISH by default, whatever the desktop locale says.

English is the default language of ExplorerQt until the user picks another one. The command line loads no catalogue (QtCore + QtDBus only), so
every sentence it prints is either written in English in portal/main.cpp or comes from OptIn::codeTextEnglish(), whose table sits next to the
Portuguese source keys of the catalogues in pcmanfm/explorerportaloptin.cpp. Same sandboxes as test_optin.py: private HOME/XDG_*, fake system files."""
import os, re, sys, unittest
import xml.etree.ElementTree as ET

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from portal_harness import REPO
from test_optin import Box, wr

OPTIN_CPP = os.path.join(REPO, 'pcmanfm', 'explorerportaloptin.cpp')
EN_TS = os.path.join(REPO, 'pcmanfm', 'translations', 'pcmanfm-qt_en.ts')

# what a Brazilian desktop sets (LANG alone, LC_ALL + LANGUAGE) and what the tests use elsewhere
LOCALES = {
    'LANG=pt_BR.UTF-8': {'LANG': 'pt_BR.UTF-8'},
    'LC_ALL=pt_BR.UTF-8 LANGUAGE=pt_BR:pt': {'LC_ALL': 'pt_BR.UTF-8', 'LANGUAGE': 'pt_BR:pt', 'LANG': 'pt_BR.UTF-8'},
    'LANG=C.UTF-8': {'LANG': 'C.UTF-8'},
}
# words of the Portuguese texts the command line used to print (whole words, any case); none of them is an English word
PORTUGUESE = re.compile(r'\b(uso|estado|arquivos?|sistema do|desligue|ligue|ligado|encerre|sess[aã]o|reiniciar|reiniciado|saída|desconhecido|argumento|'
                        r'recusamos|registro|nada foi|não|sim|incompletos?|aten[cç][aã]o|aviso|problema|diálogo|ativado|desativado|executável|apaga|grava)\b',
                        re.IGNORECASE)


def c_string(raw):
    """The value of a C string literal body (only \\\\ and \\" escapes occur in the table)."""
    return raw.replace('\\"', '"').replace('\\\\', '\\')


def table():
    """[(code, pt-BR source key, english)] of OptIn::codeText, read from the C++ source."""
    with open(OPTIN_CPP, encoding='utf-8') as f:
        text = f.read()
    body = text[text.index('const CodeText* findCodeText'):text.index('QString codeText(const QString& code)')]
    lit = r'"((?:[^"\\]|\\.)*)"'
    rows = re.findall(r'\{"([a-z-]+)",\s*QT_TRANSLATE_NOOP\("ExplorerPortalOptIn",\s*' + lit + r'\),\s*' + lit + r'\}', body)
    return [(code, c_string(pt), c_string(en)) for code, pt, en in rows]


def en_catalogue():
    """source -> English translation of the context ExplorerPortalOptIn in pcmanfm-qt_en.ts."""
    root = ET.parse(EN_TS).getroot()
    out = {}
    for ctx in root.iter('context'):
        if ctx.findtext('name') == 'ExplorerPortalOptIn':
            for m in ctx.iter('message'):
                out[m.findtext('source')] = m.findtext('translation')
    return out


class CliLanguageTests(unittest.TestCase):
    def box(self, **kw):
        b = Box(**kw)
        self.addCleanup(b.cleanup)
        return b

    def check_english(self, p, what):
        out = p.stdout + p.stderr
        self.assertTrue(out.strip(), what + ': printed nothing')
        self.assertTrue(out.isascii(), '%s: non-ASCII text (Portuguese?): %r' % (what, [c for c in out if not c.isascii()][:5]))
        m = PORTUGUESE.search(out)
        self.assertIsNone(m, '%s: Portuguese word %r in:\n%s' % (what, m and m.group(0), out))

    def test_every_message_of_the_command_line_is_english_in_every_locale(self):
        for name, env in LOCALES.items():
            with self.subTest(locale=name):
                b = self.box()
                run = lambda *a: b.run(*a, env=env)
                # help, unknown argument, --json for the backend (usage errors)
                p = run('--help'); self.assertEqual(p.returncode, 0); self.check_english(p, name + ' --help')
                self.assertTrue(p.stdout.startswith('usage: explorerqt-portal'), p.stdout)
                p = run('-h'); self.assertEqual(p.returncode, 0); self.check_english(p, name + ' -h')
                p = run('--bogus'); self.assertEqual(p.returncode, 2); self.check_english(p, name + ' --bogus')
                self.assertIn('unknown argument: --bogus', p.stderr)
                self.assertIn('usage: explorerqt-portal', p.stderr)
                p = run('--json'); self.assertEqual(p.returncode, 2); self.check_english(p, name + ' --json')
                self.assertIn('--json does not apply to the backend', p.stderr)
                p = run('--version'); self.assertEqual(p.returncode, 0); self.check_english(p, name + ' --version')
                # status: healthy, then enabled
                p = run('--status'); self.assertEqual(p.returncode, 0); self.check_english(p, name + ' --status')
                self.assertIn('state: disabled', p.stdout)
                self.assertIn('system files: ok  (.portal yes, .service yes, executable yes)', p.stdout)
                self.assertIn('file the portal uses today: ', p.stdout)
                self.assertIn('file that would be edited: ' + b.conf, p.stdout)
                # enable (with the restart note), the same again, status, disable, forget
                p = run('--enable'); self.assertEqual(p.returncode, 0); self.check_english(p, name + ' --enable')
                self.assertIn('Enabled: the ExplorerQt dialog will be used', p.stdout)
                self.assertIn('the portal must restart', p.stdout)
                self.assertIn('systemctl --user restart xdg-desktop-portal', p.stdout)
                self.assertIn('Nothing was restarted by this program.', p.stdout)
                p = run('--enable'); self.assertEqual(p.returncode, 0); self.check_english(p, name + ' --enable again')
                self.assertIn('It was already enabled.', p.stdout)
                p = run('--status'); self.check_english(p, name + ' --status enabled')
                self.assertIn('state: enabled', p.stdout)
                p = run('--disable'); self.assertEqual(p.returncode, 0); self.check_english(p, name + ' --disable')
                self.assertIn('Disabled: the configuration file is back to what it was.', p.stdout)
                p = run('--forget'); self.check_english(p, name + ' --forget')
                self.assertIn('There is no ExplorerQt record to forget.', p.stdout)

    def test_the_warnings_and_the_refusals_are_english_too(self):
        env = LOCALES['LANG=pt_BR.UTF-8']
        # system files missing: --enable is refused (files-not-installed), --status says NO
        b = self.box(installed=False)
        p = b.run('--enable', env=env); self.assertEqual(p.returncode, 1); self.check_english(p, 'refusal')
        self.assertIn('Not all of the system files (.portal, .service and the backend executable) are installed', p.stdout)
        p = b.run('--status', env=env); self.check_english(p, 'status without files')
        self.assertIn('system files: INCOMPLETE  (.portal NO, .service NO, executable NO)', p.stdout)
        # enabled and then the binary vanished: the warning; and the base file changed after us: the notice
        b = self.box()
        b.js('--enable')
        wr(os.path.join(b.xdp_sys, 'x-cinnamon-portals.conf'), 'org.freedesktop.impl.portal.Wallpaper=xapp;gtk;\n', 'a')
        os.remove(b.exe)
        p = b.run('--status', env=env); self.check_english(p, 'warnings')
        self.assertIn('WARNING: enabled, but the system files are incomplete: turn it off with --disable.', p.stdout)
        self.assertIn('note: the system file the configuration was copied from has changed since', p.stdout)
        # a record the user edited: modified-by-others (and its detail line)
        b = self.box()
        b.js('--enable')
        wr(b.conf, '\n# edited by hand\n', 'a')
        p = b.run('--disable', env=env); self.assertEqual(p.returncode, 1); self.check_english(p, 'modified by others')
        self.assertIn('portals.conf was changed after we wrote it; we refuse to touch it.', p.stdout)
        p = b.run('--status', env=env); self.check_english(p, 'status modified by others')
        self.assertIn('state: modified-by-others', p.stdout)

    def test_json_keeps_its_machine_readable_text_independent_of_the_locale(self):
        # --json carries codes and paths, never a sentence: the same under every locale
        outs = set()
        for env in LOCALES.values():
            b = self.box()
            p = b.run('--status', '--json', env=env)
            outs.add(p.stdout.replace(b.root, '<root>'))
        self.assertEqual(len(outs), 1, outs)

    def test_the_english_table_matches_the_english_catalogue(self):
        # the table of the command line and the "ExplorerPortalOptIn" context of pcmanfm-qt_en.ts say the same thing, sentence by sentence
        rows = table()
        self.assertGreaterEqual(len(rows), 23, rows)
        catalogue = en_catalogue()
        for code, pt, en in rows:
            with self.subTest(code=code):
                self.assertEqual(catalogue.get(pt), en, 'the English catalogue says something else for ' + code)
                self.assertTrue(en.isascii() or '\u2019' in en, en)
                self.assertIsNone(PORTUGUESE.search(en), en)
        self.assertEqual(len({c for c, _, _ in rows}), len(rows), 'a code twice')

    def test_every_code_the_module_can_return_has_a_sentence(self):
        with open(OPTIN_CPP, encoding='utf-8') as f:
            text = f.read()
        used = set(re.findall(r'\b(?:refuse|fail)\(\s*(?:tooBig \? )?"([a-z-]+)"(?: : "([a-z-]+)")?', text))
        used = {c for pair in used for c in pair if c}
        used |= set(re.findall(r'Outcome::\w+, L\("([a-z-]+)"\)', text)) | set(re.findall(r'(?:\*error|s\.problem) = L\("([a-z-]+)"\)', text))
        known = {c for c, _, _ in table()}
        self.assertTrue(used, 'no code found in the module: the pattern is stale')
        self.assertFalse(used - known, 'codes without a sentence: %s' % sorted(used - known))


if __name__ == '__main__':
    unittest.main()
