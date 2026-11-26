#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rewrite the <source> key of existing .ts messages, keeping every translation.

Wave 6 changed the source text of some tr() calls and .ui strings from the upstream English to Portuguese (the app's
source language). The ~55 translated catalogues keyed on the English text stopped matching. This tool rewrites the key of
each (context, old source) to the new source, in place and byte-for-byte otherwise (the files are text-edited, not
re-serialised), so the translations match again.

  ts_rekey.py [--en-from-old] translations/pcmanfm-qt_*.ts

Per catalogue kind:
  * pt_BR  : the message is REMOVED (the Portuguese source is already the Portuguese text; the old translation was the
             English->Portuguese one the wave replaced).
  * en, en_GB : only the key changes (the English text is written by fill_en.py, from en_catalog.py).
  * others : only the key changes; the translation stays.
Idempotent: re-running changes nothing.
"""
import re
import sys
from xml.sax.saxutils import escape

# (context, old English source, new Portuguese source): the exact diff of f6defb3 (main-win.ui and view.cpp).
REKEY = [
    ("MainWindow", "Show &Hidden", "&Itens ocultos"),
    ("MainWindow", "&Ascending", "&Crescente"),
    ("MainWindow", "&Descending", "&Decrescente"),
    ("MainWindow", "&By File Name", "&Nome"),
    ("MainWindow", "By &Modification Time", "Data de &modificação"),
    ("MainWindow", "By C&reation Time", "Data de c&riação"),
    ("MainWindow", "By Deletio&n Time", "Hora da e&xclusão"),
    ("MainWindow", "By File &Type", "&Tipo"),
    ("MainWindow", "By &Owner", "&Proprietário"),
    ("MainWindow", "By &Group", "&Grupo"),
    ("MainWindow", "&Folder First", "Pastas pr&imeiro"),
    ("MainWindow", "&Hidden Last", "&Ocultos por último"),
    ("MainWindow", "&Case Sensitive", "Diferenciar mai&úsculas e minúsculas"),
    ("MainWindow", "By File &Size", "Ta&manho"),
    ("MainWindow", "Open &Terminal", "Abrir no &Terminal"),
    ("MainWindow", "Show Thumb&nails", "Mi&niaturas"),
    ("MainWindow", "Show Thumbnails", "Miniaturas"),
    ("PCManFM::View", "Open in New T&ab", "Abrir em nova &guia"),
    ("PCManFM::View", "Open in New Win&dow", "Abrir em nova &janela"),
    ("PCManFM::View", "Open in Termina&l", "Abrir no &Terminal"),
    # Later, the mnemonic letters of the sort menu and of the classic context menus were made unique (14b1897): the sources changed
    # again. Chained after the steps above, so a catalogue at either stage ends on the current source.
    ("MainWindow", "Ta&manho", "Tam&anho"),
    ("MainWindow", "Diferenciar mai&úsculas e minúsculas", "Di&ferenciar maiúsculas e minúsculas"),
    ("QObject", "Rec&ortar", "R&ecortar"),
    ("QObject", "&Desafixar do Acesso rápido", "De&safixar do Acesso rápido"),
    ("QObject", "Editar no editor de &texto", "Editar no e&ditor de texto"),
    ("QObject", "Mostrar arquivos o&cultos", "Mostrar arq&uivos ocultos"),
    ("QObject", "Selecionar &tudo", "&Selecionar tudo"),
]

MSG = re.compile(r"[ \t]*<message[^>]*>.*?</message>\n", re.S)


def context_span(text, name):
    m = re.search(r"<context>\s*<name>%s</name>.*?</context>" % re.escape(escape(name)), text, re.S)
    return (m.start(), m.end()) if m else None


def kind_of(text):
    return re.search(r'<TS\b[^>]*?\slanguage="([^"]*)"', text).group(1)


def rekey(text):
    lang = kind_of(text)
    for ctx, old, new in REKEY:
        span = context_span(text, ctx)
        if not span:
            continue
        block = text[span[0]:span[1]]
        eo, en = "<source>%s</source>" % escape(old), "<source>%s</source>" % escape(new)
        out, pos = [], 0
        for m in MSG.finditer(block):
            msg = m.group(0)
            if eo in msg:
                if lang == "pt_BR":
                    msg = ""
                else:
                    msg = msg.replace(eo, en)
            out.append(block[pos:m.start()]); out.append(msg); pos = m.end()
        out.append(block[pos:])
        text = text[:span[0]] + "".join(out) + text[span[1]:]
    return text


def main(paths):
    changed = 0
    for p in paths:
        with open(p, encoding="utf-8") as f:
            text = f.read()
        new = rekey(text)
        if new != text:
            with open(p, "w", encoding="utf-8", newline="") as f:
                f.write(new)
            changed += 1
    print("rewrote %d of %d files" % (changed, len(paths)))


if __name__ == "__main__":
    main([a for a in sys.argv[1:] if not a.startswith("--")])
