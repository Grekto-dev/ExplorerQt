#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Remove single messages (context + source) from .ts catalogues, WITHOUT re-serialising the files.

For a message whose string left the source for good while its context is still live (ts_drop_contexts.py cuts whole contexts only). The tool
refuses (exit 2) a message that `--check-source DIR` still finds as a quoted literal in the .cpp/.h/.ui files of that directory, so a live string is
never dropped by mistake. Deletions only; everything else stays byte for byte. Idempotent.

  ts_drop_messages.py [--dry-run] --check-source pcmanfm --message 'PCManFM::PreferencesDialog' 'Windows-style, redrawn (built-in...)' pcmanfm/translations/pcmanfm-qt_*.ts

`--message CONTEXT SOURCE` may be repeated. SOURCE is the plain text (the tool escapes it the way lupdate writes it).
"""
import argparse
import re
import sys
from pathlib import Path
from xml.sax.saxutils import escape

CTX = re.compile(r"(<context>\s*<name>)(.*?)(</name>)(.*?)(</context>)", re.S)
MSG = re.compile(r"[ \t]*<message[^>]*>.*?</message>\n?", re.S)


def lupdate_escape(text):
    return escape(text).replace("'", "&apos;").replace('"', "&quot;")


def drop(text, wanted):
    """-> (new text, number of messages dropped)."""
    dropped = 0

    def ctx_sub(m):
        nonlocal dropped
        name = m.group(2)
        keys = {lupdate_escape(s) for c, s in wanted if lupdate_escape(c) == name}
        if not keys:
            return m.group(0)

        def msg_sub(mm):
            nonlocal dropped
            src = re.search(r"<source>(.*?)</source>", mm.group(0), re.S)
            if src and src.group(1) in keys:
                dropped += 1
                return ""
            return mm.group(0)

        return m.group(1) + name + m.group(3) + MSG.sub(msg_sub, m.group(4)) + m.group(5)

    return CTX.sub(ctx_sub, text), dropped


def literal_in_source(src_dir, text):
    needle = text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")
    for path in sorted(Path(src_dir).glob("*")):
        if path.suffix in (".cpp", ".h", ".ui"):
            body = path.read_text(encoding="utf-8", errors="replace")
            if needle in body or escape(text) in body:
                return str(path)
    return None


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("--check-source")
    ap.add_argument("--message", nargs=2, action="append", metavar=("CONTEXT", "SOURCE"), required=True)
    ap.add_argument("files", nargs="+")
    a = ap.parse_args(argv)
    wanted = [(c, s) for c, s in a.message]
    if a.check_source:
        for c, s in wanted:
            where = literal_in_source(a.check_source, s)
            if where:
                print("refused: %r is still in %s" % (s[:60], where), file=sys.stderr)
                return 2
    total = 0
    for f in a.files:
        p = Path(f)
        old = p.read_text(encoding="utf-8")
        new, n = drop(old, wanted)
        if n:
            total += n
            print("%s: %d dropped" % (f, n))
            if not a.dry_run:
                p.write_text(new, encoding="utf-8", newline="")
    print("total %d" % total)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
