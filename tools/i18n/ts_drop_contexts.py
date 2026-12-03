#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Remove whole <context> blocks from .ts catalogues, WITHOUT re-serialising the files.

For the day a class (or a .ui) leaves the source for good: its context no longer appears in any `lupdate -no-obsolete` run, so every catalogue keeps
messages nobody can reach. `lupdate` would mark them obsolete; rewriting the catalogues with it would also re-wrap every other message (see
ts_merge_new.py), so this tool cuts only the named contexts, byte for byte, and leaves everything else untouched.

  ts_drop_contexts.py [--dry-run] --context AutoRunDialog --context DesktopFolder pcmanfm/translations/pcmanfm-qt_*.ts

Refuses (exit 2) a context that still appears in `--check-source DIR` as a quoted name or a `Name::` qualifier, so a live context is never dropped by
mistake. Idempotent. Prints one line per file that changed and the number of messages dropped.
"""
import argparse
import re
import sys
from pathlib import Path

CTX = re.compile(r"[ \t]*<context>\s*<name>(.*?)</name>.*?</context>\n?", re.S)


def live_in_source(name, src_dir):
    short = name.split("::")[-1]
    pat = re.compile(r'"' + re.escape(name) + r'"|(?<![A-Za-z0-9_])' + re.escape(short) + r"::|<class>" + re.escape(short) + r"</class>")
    for path in sorted(Path(src_dir).glob("*")):
        if path.suffix in (".cpp", ".h", ".ui") and pat.search(path.read_text(encoding="utf-8", errors="replace")):
            return str(path)
    return None


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--context", action="append", required=True, help="context name to drop (repeatable)")
    ap.add_argument("--check-source", metavar="DIR", help="refuse a context that is still named by a .cpp/.h/.ui in DIR")
    ap.add_argument("--dry-run", action="store_true")
    ap.add_argument("files", nargs="+")
    args = ap.parse_args()
    names = set(args.context)
    if args.check_source:
        for name in sorted(names):
            hit = live_in_source(name, args.check_source)
            if hit:
                print("REFUSED: context %r is still named in %s" % (name, hit), file=sys.stderr)
                return 2
    total = 0
    for f in args.files:
        path = Path(f)
        text = path.read_text(encoding="utf-8")
        dropped = 0

        def cut(m):
            nonlocal dropped
            if m.group(1) not in names:
                return m.group(0)
            dropped += m.group(0).count("<message")
            return ""

        new = CTX.sub(cut, text)
        if new != text:
            total += dropped
            print("%s: %d messages dropped" % (path.name, dropped))
            if not args.dry_run:
                path.write_text(new, encoding="utf-8")
    print("total messages dropped: %d" % total)
    return 0


if __name__ == "__main__":
    sys.exit(main())
