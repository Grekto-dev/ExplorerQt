#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Fill pcmanfm-qt_en.ts / pcmanfm-qt_en_GB.ts with tools/i18n/en_catalog.py (English for the Portuguese-source strings).

  cd pcmanfm/translations && lupdate ../*.cpp ../*.h ../*.ui -locations relative -ts pcmanfm-qt_en.ts   # (once; new file)
  lupdate ... -ts pcmanfm-qt_en_GB.ts                                                                  # (keeps upstream messages)
  python3 tools/i18n/fill_en.py pcmanfm/translations/pcmanfm-qt_en.ts pcmanfm/translations/pcmanfm-qt_en_GB.ts

Reports entries of the catalogue that match no message (typos) and exits 1 if there are any. Idempotent."""
import os
import re
import sys
from xml.sax.saxutils import escape as _escape

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from en_catalog import E, EC, GB  # noqa: E402

def escape(t):
    return _escape(t, {'"': "&quot;"})  # as lupdate writes it


def escape_source(t):
    return escape(t).replace("'", "&apos;")  # lupdate writes the apostrophe of a SOURCE as &apos; (translations keep it as typed)


CMT = re.compile(r"<comment>(.*?)</comment>", re.S)
CTX = re.compile(r"<context>\s*<name>(.*?)</name>(.*?)</context>", re.S)
MSG = re.compile(r"<message[^>]*>.*?</message>", re.S)
SRC = re.compile(r"<source>(.*?)</source>", re.S)
TRN = re.compile(r"<translation[^>]*?(?:/>|>.*?</translation>)", re.S)


def fill(text, table):
    used = set()

    def ctx_sub(m):
        name = m.group(1)

        def msg_sub(mm):
            msg = mm.group(0)
            src = SRC.search(msg)
            key = (name, src.group(1)) if src else None
            cm = CMT.search(msg)
            if key and cm and (key + (cm.group(1),)) in table:   # a message with a <comment> has its own row (EC) and wins over the (context, source) row
                key = key + (cm.group(1),)
            if key in table:
                used.add(key)
                value = table[key]
                if 'numerus="yes"' in msg.split(">", 1)[0]:
                    forms = value if isinstance(value, tuple) else (value, value)
                    new = "<translation>%s</translation>" % "".join("<numerusform>%s</numerusform>" % f for f in forms)
                else:
                    assert not isinstance(value, tuple), key
                    new = "<translation>%s</translation>" % value
                msg = TRN.sub(lambda _m: new, msg, count=1)
            return msg
        return "<context>\n    <name>%s</name>%s</context>" % (name, MSG.sub(msg_sub, m.group(2)))
    return CTX.sub(ctx_sub, text), used


def main(paths):
    def build(rows):
        return {(escape(c), escape_source(s)): (tuple(escape(x) for x in e) if isinstance(e, tuple) else escape(e)) for c, s, e in rows if e is not None}
    base = build(E)
    base.update({(escape(c), escape_source(s), escape(k)): escape(e) for c, s, k, e in EC})
    gb = dict(base)
    gb.update(build(GB))   # en_GB: the en text, with the British spellings of en_catalog.GB on top
    bad = 0
    for p in paths:
        table = gb if os.path.basename(p).endswith("_en_GB.ts") else base
        text = open(p, encoding="utf-8").read()
        new, used = fill(text, table)
        missing = sorted(set(table) - used)
        if missing:
            bad += len(missing)
            print("%s: %d catalogue entries match nothing, e.g. %r" % (p, len(missing), missing[:3]))
        if new != text:
            open(p, "w", encoding="utf-8", newline="").write(new)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
