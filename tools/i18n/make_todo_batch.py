#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Make the todo file of a NEW translation batch: the messages that pcmanfm-qt_en.ts has now and had not at a base commit.

The 53 machine translations are delivered in batches (tools/i18n/apply_translations.py reads todo.json + out/, todo2.json + out2/, todo3.json + out3/...).
A batch holds only the messages the previous ones did not have, with the finished English text of pcmanfm-qt_en.ts (the translators work from it and from
the Portuguese source), and ids that continue the previous batch.

  python3 tools/i18n/make_todo_batch.py --base <commit before the new strings> --todo-dir .state/i18n-todo --number 3
  # writes todo3.json (ids continue after todo2.json); the translators write out3/<lang>.json (check<N>.py <lang> in the todo directory validates one).

Prints the number of messages. Refuses to overwrite an existing todo<N>.json (--force).
"""
import argparse
import json
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EN_TS = "pcmanfm/translations/pcmanfm-qt_en.ts"

# What the translators should know about where a message is shown (one line, added as "hint"; the apply tool ignores the key).
HINTS = {
    "ExplorerFileDialog": "Open/Save file dialog of ExplorerQt (look of the Windows 11 common dialog). A '&' marks the Alt mnemonic letter: keep exactly one '&' "
                          "before a letter of the translation (not the same letter as another button of the dialog if you can avoid it). Short labels must stay short.",
    "PCManFM::ExplorerPortalPage": "Preferences > Other apps: opt-in to use the ExplorerQt Open/Save dialog in other applications through the system file portal. "
                                   "Keep file names, commands and 'sudo' untranslated (pkexec, polkit, /usr/share, /usr/bin/sh, /tmp, .service, .portal, .deb, portals.conf, "
                                   "scripts/portal-system-files.sh, libexec/explorerqt-portal, 'ExplorerQt'). Some messages are the text of a confirmation window "
                                   "or a status line (Installed / Installing / Failed / Done / Canceled) of the buttons 'Install system files' / 'Remove system files': plain, short, "
                                   "friendly words; '%1' is replaced by the program (a path, a message or an exit code); keep the 'Turn on' button name consistent with the other messages of this page. "
                                   "The quoted lines \"# ExplorerQt: install the portal files\" / \"# ExplorerQt: remove the portal files\" are the literal first line of a system "
                                   "script: copy them exactly as they are (do NOT translate them).",
    "ExplorerPortalOptIn": "Sentence of the portal opt-in (plain text; the command line itself prints the English one). Keep file names, options (--forget) and paths untranslated.",
    "PCManFM::PreferencesDialog": "Label of an item in the list of pages of Preferences (short).",
}


def load(text):
    root = ET.fromstring(text)
    out = {}
    for c in root.iter("context"):
        name = c.find("name").text
        for m in c.iter("message"):
            src = m.find("source").text or ""
            cm = m.find("comment")
            tr = m.find("translation")
            numerus = m.get("numerus") == "yes"
            if numerus:
                forms = [f.text or "" for f in tr.findall("numerusform")] if tr is not None else []
            else:
                forms = (tr.text or "") if tr is not None else ""
            finished = tr is not None and tr.get("type") not in ("unfinished", "obsolete", "vanished")
            out[(name, src, (cm.text if cm is not None else "") or "")] = (numerus, forms, finished)
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--base", required=True, help="git commit whose pcmanfm-qt_en.ts is the previous state")
    ap.add_argument("--todo-dir", required=True)
    ap.add_argument("--number", type=int, required=True, help="batch number N: writes todo<N>.json (N >= 2)")
    ap.add_argument("--force", action="store_true")
    a = ap.parse_args(argv)
    base = load(subprocess.run(["git", "-C", ROOT, "show", "%s:%s" % (a.base, EN_TS)], capture_output=True, text=True, check=True).stdout)
    now = load(open(os.path.join(ROOT, EN_TS), encoding="utf-8").read())
    last_id = -1
    for name in os.listdir(a.todo_dir):
        m = re.fullmatch(r"todo(\d*)\.json", name)
        if m and int(m.group(1) or 1) < a.number:
            last_id = max([last_id] + [x["id"] for x in json.load(open(os.path.join(a.todo_dir, name), encoding="utf-8"))])
    path = os.path.join(a.todo_dir, "todo%d.json" % a.number)
    if os.path.exists(path) and not a.force:
        print("%s exists (use --force)" % path, file=sys.stderr)
        return 1
    items, bad = [], []
    for (ctx, src, cmt), (numerus, forms, finished) in now.items():
        if (ctx, src, cmt) in base:
            continue
        if not finished:
            bad.append("%s: %s" % (ctx, src[:60]))
            continue
        item = {"id": last_id + 1 + len(items), "context": ctx, "source": src, "en": forms, "numerus": numerus, "comment": cmt or None}
        if ctx in HINTS:
            item["hint"] = HINTS[ctx]
        items.append(item)
    if bad:
        print("%d new messages have no finished English text yet (run fill_en.py): %s" % (len(bad), "; ".join(bad[:5])), file=sys.stderr)
        return 1
    with open(path, "w", encoding="utf-8") as f:
        json.dump(items, f, ensure_ascii=False, indent=1)
        f.write("\n")
    print("%s: %d messages, ids %d..%d" % (path, len(items), items[0]["id"] if items else 0, items[-1]["id"] if items else 0))
    return 0


if __name__ == "__main__":
    sys.exit(main())
