#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""brand-text: the interface of ExplorerQt does not call the user's system "Windows" and does not cite Microsoft products as if they were part of it.

The app runs on Linux. A message such as "O Windows não pode acessar ..." or "Pesquisar com Cortana e OneDrive" told a Linux user that the system
is something it is not. This test fails when a message of the interface (the pt-BR source that lupdate extracts from pcmanfm/, and every catalogue
pcmanfm/translations/*.ts: msgid AND translation) contains Windows / Microsoft / OneDrive / Cortana / Office / BitLocker / Defender / PowerShell,
unless the message is in ALLOW below. The list is explicit and every entry says WHY the name cannot be avoided (a fact, an attribution that the
licences or the law ask for, or text that is never shown). A new message with a brand name must be added there, with its reason, by someone who
decided that there is no neutral wording: that is the review this test forces.

What is NOT checked here (not interface text): comments, identifiers, object names, the settings value IconTheme=windows, docs, the .desktop/man/.deb
description, tests. docs/fidelity/brand-text.md lists them as out of scope.

Usage: test_brand_text.py LUPDATE SRC_DIR TS_DIR
"""
import glob
import os
import re
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

LUPDATE, SRC_DIR, TS_DIR = sys.argv[1:4]
del sys.argv[1:4]

# "Windows" the operating system is a capitalised word; the lower-case "windows" of "close the windows of the app" is English for "janelas".
OS_NAME = re.compile(r"\bWindows\b")
URL = re.compile(r"https?://[^\s\"'<>]+")
PRODUCTS = re.compile(r"microsoft|onedrive|cortana|bitlocker|defender|powershell|\boffice\b|file explorer|explorador de arquivos|meu computador", re.I)
# Office applications cited as file types ("Word", "Excel", "PowerPoint" as the labels of the Home filter): case-sensitive, "Word" only as a whole text.
OFFICE_APPS = re.compile(r"\b(?:Excel|PowerPoint)\b|^\s*Word\s*$")

# (context, start of the msgid, why the name stays). The match is by prefix of the source text of the message; the translations of an allowed
# message may of course carry the name too.
ALLOW = [
    # -- legal notices and credits: a trademark notice and a licence credit must name the owner --------------------------------------------------
    ("ExplorerAboutDialog", "O ExplorerQt é um projeto independente", "non-affiliation notice: names Microsoft, Windows and Explorer as the marks the look refers to"),
    ("ExplorerAboutDialog", "Windows, Explorer, Segoe e Fluent são marcas", "trademark notice of the Licenses page: the owner must be named"),
    ("ExplorerAboutDialog", "Qt 6 (LGPL-3.0) é a base da interface", "credit line of the MIT / OFL components (Fluent System Icons, Selawik): 'Copyright Microsoft' is the copyright holder"),
    # -- the optional third-party icon theme that is literally called Windows (the id, the combo label and the downloaded icons are the owner's) --
    ("ExplorerAboutDialog", "Ícones do Windows", "About heading for the optional downloaded icon theme named Windows"),
    ("ExplorerAboutDialog", "Os ícones do Windows não fazem parte", "About text of that theme: says they are not part of ExplorerQt (what they are is the name of the theme)"),
    ("PCManFM::PreferencesDialog", "Como no Windows (padrão)", "choice of the mouse wheel: the scrolling measured on Windows, against the user's own numbers (owner's wording)"),
    ("PCManFM::Application", "Os ícones do Windows baixados não passaram", "notice about the downloaded icons of the theme named Windows"),
    ("PCManFM::Application", "Usar ícones do Windows", "title of the box of the theme named Windows"),
    ("PCManFM::ExplorerIconTheme", "Usar ícones do Windows", "title of the download window / consent box of the theme named Windows"),
    ("PCManFM::ExplorerIconTheme", "Os ícones do Windows serão baixados", "consent box of the theme named Windows"),
    ("PCManFM::ExplorerIconTheme", "• Os ícones são propriedade da Microsoft", "the disclaimer: the icons are Microsoft's property, from a third-party repository (must stay)"),
    ("PCManFM::ExplorerIconTheme", "Os ícones do Windows são baixados após", "tooltip of the theme named Windows"),
    ("PCManFM::ExplorerIconTheme", "No tema Windows, usa os ícones baixados", "tooltip of 'Preferir os ícones baixados': says which theme the box is about (the theme named Windows)"),
    ("PCManFM::ExplorerIconTheme", "Windows", "label of the icon theme combo: the name of the theme (owner's decision, see docs/fidelity/brand-text.md)"),
    ("ExplorerFolderOptions", "Volta ao tema Fluent e apaga os ícones do Windows", "tooltip of 'Remover ícones baixados' (the theme named Windows)"),
    # -- text that no user ever sees ------------------------------------------------------------------------------------------------------------
    ("PCManFM::ExplorerNavMenu", "Abrir janela do Power&Shell aqui", "label of a row of the measured reference table that the app omits (omitted() is used by tests only): never shown"),
    ("PCManFM::ExplorerNavMenu", "Verificar com o Microsoft Defender", "same: omitted row of the reference table, never shown"),
    ("PCManFM::ExplorerNavMenu", "Ligar BitLoc&ker", "same: omitted row of the reference table, never shown"),
    # -- not a Microsoft product -----------------------------------------------------------------------------------------------------------------
    ("DesktopEntryDialog", "Semicolon separated categories", "'Office' is a category of the freedesktop.org Desktop Entry specification"),
]


def text_of(el):
    if el is None:
        return ""
    forms = el.findall("numerusform")
    return " ".join("".join(f.itertext()) for f in forms) if forms else "".join(el.itertext())


def hits(text):
    plain = URL.sub(" ", text).replace("&amp;", "&").replace("&", "")   # "BitLoc&ker": the mnemonic marker splits the word; a link target is no text
    return OS_NAME.findall(plain) + PRODUCTS.findall(plain) + OFFICE_APPS.findall(plain)


def allowed(ctx, source, allow):
    return any(ctx == c and source.startswith(p) for c, p, _why in allow)


def read_ts(path):
    out = []
    for c in ET.parse(path).getroot().findall("context"):
        name = c.findtext("name") or ""
        for m in c.findall("message"):
            tr = m.find("translation")
            if tr is not None and tr.get("type") in ("obsolete", "vanished"):
                continue
            out.append((name, m.findtext("source") or "", text_of(tr)))
    return out


def lupdate_source():
    with tempfile.TemporaryDirectory(prefix="w41t-lu-") as tmp:
        ts = os.path.join(tmp, "source.ts")
        files = sorted(glob.glob(os.path.join(SRC_DIR, "*.cpp")) + glob.glob(os.path.join(SRC_DIR, "*.h")) + glob.glob(os.path.join(SRC_DIR, "*.ui")))
        r = subprocess.run([LUPDATE, "-no-obsolete", "-locations", "none"] + files + ["-ts", ts], capture_output=True, text=True, timeout=240)
        assert r.returncode == 0, r.stderr
        return [(c, s) for c, s, _t in read_ts(ts)]


def scan_raw(messages, allow, with_translation=True):
    """-> [(context, source, names found)] of the messages that name a brand and are not allowed."""
    out = []
    for ctx, source, translation in messages:
        found = hits(source) + (hits(translation) if with_translation else [])
        if found and not allowed(ctx, source, allow):
            out.append((ctx, source, sorted(set(found))))
    return out


def scan(messages, allow, with_translation=True):
    return ["%s | %s -> %s" % (ctx, source[:110].replace("\n", "\\n"), names) for ctx, source, names in scan_raw(messages, allow, with_translation)]


class BrandText(unittest.TestCase):
    def test_the_pt_br_source_of_the_interface(self):
        source = lupdate_source()
        self.assertGreater(len(source), 1000)
        bad = scan([(c, s, "") for c, s in source], ALLOW, with_translation=False)
        self.assertEqual([], bad, "%d interface messages name Windows/Microsoft products (reword them, or allow-list with a reason):\n  " % len(bad) + "\n  ".join(bad))

    def test_the_english_catalogues(self):
        for name in ("pcmanfm-qt_en.ts", "pcmanfm-qt_en_GB.ts"):
            bad = scan(read_ts(os.path.join(TS_DIR, name)), ALLOW)
            self.assertEqual([], bad, "%s: %d messages:\n  %s" % (name, len(bad), "\n  ".join(bad)))

    def test_every_catalogue(self):
        files = sorted(glob.glob(os.path.join(TS_DIR, "pcmanfm-qt*.ts")))
        self.assertGreaterEqual(len(files), 56)
        bad = []
        for f in files:
            bad += ["%s: %s" % (os.path.basename(f)[len("pcmanfm-qt_"):-3] or "template", b) for b in scan(read_ts(f), ALLOW)]
        self.assertEqual([], bad, "%d catalogue messages:\n  %s" % (len(bad), "\n  ".join(bad[:60])))

    def test_the_detector_sees_the_allowed_messages(self):
        """With an EMPTY allow-list the scan fails on every allowed message: the list holds no stale entry and the scan is not blind."""
        found = scan_raw([(c, s, "") for c, s in lupdate_source()], [], with_translation=False)
        self.assertTrue(found, "an empty allow-list must make the scan fail")
        stale = [(ctx, prefix) for ctx, prefix, _why in ALLOW if not any(c == ctx and s.startswith(prefix) for c, s, _n in found)]
        self.assertEqual([], stale, "allow-list entries that match no message of the source (remove them): %s" % stale)

    def test_the_old_wordings_are_gone(self):
        """The messages this lot rewrote must not come back (each entry is the old pt-BR text)."""
        old = ["O Windows não pode localizar", "O Windows não pode acessar", "Pesquisar com Cortana e OneDrive", "índice do Windows Search",
               "recomendações da conta Microsoft", "estilo Windows 10", "menu do Windows 11", "integração com NTFS do Windows",
               "bibliotecas do Windows", "como no Windows", "Meu Computador do Windows", "Explorador de Arquivos"]
        source = [s for _c, s in lupdate_source()]
        back = [o for o in old if any(o in s for s in source)]
        self.assertEqual([], back, "old wording is back in the source: %s" % back)


if __name__ == "__main__":
    unittest.main()
