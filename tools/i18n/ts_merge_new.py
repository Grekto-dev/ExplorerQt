#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Add to a .ts the messages a fresh lupdate found that it does not have yet, WITHOUT re-serialising the file.

lupdate rewrites every message of a catalogue (escapes apostrophes, re-wraps numerus forms, copies "same text" guesses into other entries),
so a plain `lupdate -ts` on the hand-kept en/en_GB files makes a diff of hundreds of lines. This copies only the (context, source) pairs the
target lacks, as unfinished messages, appended at the end of their context (a new context at the end of the file). fill_en.py then writes the
English from en_catalog.py.

  lupdate pcmanfm/*.cpp pcmanfm/*.h pcmanfm/*.ui -no-obsolete -locations none -ts /scratch/fresh.ts
  python3 tools/i18n/ts_merge_new.py /scratch/fresh.ts pcmanfm/translations/pcmanfm-qt_en.ts pcmanfm/translations/pcmanfm-qt_en_GB.ts

Idempotent. Prints what it added; exit 0.
"""
import re
import sys

CTX = re.compile(r"<context>\s*<name>(.*?)</name>(.*?)</context>", re.S)
MSG = re.compile(r"[ \t]*<message[^>]*>.*?</message>\n?", re.S)
SRC = re.compile(r"<source>(.*?)</source>", re.S)


def messages(text):
    out = {}
    for c in CTX.finditer(text):
        for m in MSG.finditer(c.group(2)):
            s = SRC.search(m.group(0))
            if s:
                out[(c.group(1), s.group(1))] = m.group(0)
    return out


def unfinished(block):
    block = re.sub(r"[ \t]*<location[^>]*/>\n?", "", block)
    block = re.sub(r"[ \t]*<translatorcomment>.*?</translatorcomment>\n?", "", block, flags=re.S)
    block = re.sub(r"<translation[^>]*?(?:/>|>.*?</translation>)", '<translation type="unfinished"></translation>', block, flags=re.S)
    if 'numerus="yes"' in block.split(">", 1)[0]:
        block = block.replace('<translation type="unfinished"></translation>',
                              '<translation type="unfinished"><numerusform></numerusform><numerusform></numerusform></translation>')
    return block if block.endswith("\n") else block + "\n"


def merge(fresh, target):
    have = messages(target)
    add = {}
    for key, block in messages(fresh).items():
        if key not in have:
            add.setdefault(key[0], []).append(unfinished(block))
    added = sum(len(v) for v in add.values())

    def ctx_sub(m):
        extra = add.pop(m.group(1), None)
        if not extra:
            return m.group(0)
        return "<context>\n    <name>%s</name>%s%s</context>" % (m.group(1), m.group(2).rstrip(" ") if m.group(2).endswith("\n") else m.group(2) + "\n", "".join(extra))
    new = CTX.sub(ctx_sub, target)
    tail = "".join("<context>\n    <name>%s</name>\n%s</context>\n" % (n, "".join(b)) for n, b in add.items())
    if tail:
        new = new.replace("</TS>", tail + "</TS>")
    return new, added


def main(args):
    fresh = open(args[0], encoding="utf-8").read()
    for p in args[1:]:
        text = open(p, encoding="utf-8").read()
        new, n = merge(fresh, text)
        if n:
            open(p, "w", encoding="utf-8", newline="").write(new)
        print("%s: +%d messages" % (p, n))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
