#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Add the Portuguese (pt_BR, pt) catalogue entries wave 8 / L6 needs: PCManFM::Launcher (7 messages that were missing) and the
'Output' override of the libfm-qt message boxes. Idempotent."""
import re
import sys
from xml.sax.saxutils import escape

LAUNCHER = [
    ("No application associated", "Nenhum aplicativo associado"),
    ("No application is associated with this file type.", "Nenhum aplicativo está associado a este tipo de arquivo."),
    ('Use "Open with" to choose an application.', "Use “Abrir com” para escolher um aplicativo."),
    ("Application chooser unavailable", "Seletor de aplicativos indisponível"),
    ('The application chooser is not available in this environment (the libmenu-cache helper "menu-cached" was not found).',
     "O seletor de aplicativos não está disponível neste ambiente (o auxiliar “menu-cached” da libmenu-cache não foi encontrado)."),
    ('The Applications view is not available in this environment (the libmenu-cache helper "menu-cached" was not found).',
     "A exibição de Aplicativos não está disponível neste ambiente (o auxiliar “menu-cached” da libmenu-cache não foi encontrado)."),
    ("Choose an application", "Escolher um aplicativo"),
]
# libfm-qt's own catalogue (libfm-qt_pt_BR.qm / libfm-qt_pt.qm) says 'Output' -> 'Destino' ("destination") for the title of the
# box that shows the output of a custom action. The app's translator is installed AFTER libfm's, so these entries win.
OUTPUT = [("Fm::FileMenu", "Output", "Saída"), ("Fm::FolderMenu", "Output", "Saída")]


# English-source strings pcmanfm-qt_pt_BR.ts did not know (found by tst_i18n everyStringOfTheSourceIsInTheCatalogues): the technical or
# format-only ones are the same text on purpose (a finished identity translation), the four sentences are translated.
PT_BR_EXTRA = [
    ("AboutDialog", '<a href="https://github.com/lxqt/libfm-qt">libfm-qt (LXQt)</a> — LGPL-2.1-or-later<br/><a href="https://github.com/microsoft/fluentui-system-icons">Fluent UI System Icons</a> — MIT<br/><a href="https://github.com/microsoft/Selawik">Selawik</a> — SIL OFL 1.1', None),
    ("ExplorerFolderOptions", "OK", "OK"),
    ("PCManFM::ExplorerMenuEditor", "OK", "OK"),
    ("ExplorerTransferDialog", "%1 %2: %3", "%1 %2: %3"),
    ("ExplorerTransferDialog", "%1 %2", "%1 %2"),
    ("MainWindow", "Ctrl+,", "Ctrl+,"),
    ("PCManFM::ExplorerMenuImportDialog", "[SHELL] ", "[SHELL] "),
    ("QObject", "%1 (%2)", "%1 (%2)"),
    ("PCManFM::MainWindow", 'Unavailable: the libmenu-cache helper "menu-cached" was not found',
     "Indisponível: o auxiliar “menu-cached” da libmenu-cache não foi encontrado"),
    ("PCManFM::PreferencesDialog", "Windows-style, redrawn (built-in, follows the light/dark scheme; Fluent for icons not redrawn yet)",
     "Estilo Windows, redesenhados (integrado, segue o esquema claro/escuro; Fluent para os ícones ainda não redesenhados)"),
    ("PCManFM::PreferencesDialog", "Fluent (built-in, follows the light/dark scheme)", "Fluent (integrado, segue o esquema claro/escuro)"),
    ("PCManFM::PreferencesDialog", "The built-in icon theme is always used and cannot be changed here. Choose between the Windows-style and the Fluent icons in Folder Options > General.",
     "O tema de ícones integrado é sempre usado e não pode ser alterado aqui. Escolha entre os ícones no estilo Windows e Fluent em Opções de Pasta > Geral."),
]


def add_extra(text):
    for ctx, src, tr in PT_BR_EXTRA:
        if tr is None:
            tr = src  # the link line is the same in every language
        key = "<source>%s</source>" % escape(src)
        m = re.search(r"<context>\s*<name>%s</name>.*?</context>" % re.escape(escape(ctx)), text, re.S)
        msg = "    <message>\n        <source>%s</source>\n        <translation>%s</translation>\n    </message>\n" % (escape(src), escape(tr))
        if m and key in m.group(0):
            continue
        if m:
            end = m.end() - len("</context>")
            text = text[:end] + msg + text[end:]
        else:
            text = text.rstrip("\n").replace("</TS>", "") + "<context>\n    <name>%s</name>\n%s</context>\n</TS>\n" % (escape(ctx), msg)
    return text


def block(name, msgs):
    out = ["<context>\n    <name>%s</name>\n" % name]
    for src, tr in msgs:
        out.append("    <message>\n        <source>%s</source>\n        <translation>%s</translation>\n    </message>\n"
                   % (escape(src), escape(tr)))
    out.append("</context>\n")
    return "".join(out)


def apply(text, launcher=True):
    if launcher and "<name>PCManFM::Launcher</name>" not in text:
        marker = "<context>\n    <name>PCManFM::MainWindow</name>"
        assert marker in text
        text = text.replace(marker, block("PCManFM::Launcher", LAUNCHER) + marker, 1)
    for ctx in ("Fm::FileMenu", "Fm::FolderMenu"):
        if "<name>%s</name>" % ctx not in text:
            marker = "<context>\n    <name>HiddenShortcutsDialog</name>"
            assert marker in text
            text = text.replace(marker, block(ctx, [("Output", "Saída")]) + marker, 1)
    return text


if __name__ == "__main__":
    for p in sys.argv[1:]:
        t = open(p, encoding="utf-8").read()
        n = apply(t, launcher=p.endswith("_pt_BR.ts"))
        if p.endswith("_pt_BR.ts"):
            n = add_extra(n)  # European Portuguese: only the libfm override (own wording)
        if n != t:
            open(p, "w", encoding="utf-8", newline="").write(n)
            print("updated", p)
