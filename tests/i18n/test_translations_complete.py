#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every language of docs/i18n-translations.md loads and has enough translations once the tool has applied all of them.
While the document says 'status: partial' (tools/i18n/apply_translations.py has not applied the 53 languages yet) the test is SKIPPED, not passed
silently: it prints the skip line ctest turns into 'Skipped'. 'status: complete' makes it strict: lrelease must generate at least MIN finished
translations for each 'full' language of the table (the app's ~1220 messages plus the upstream ones: a language that lost its work falls under it), at least the
number the table says for a 'partial' one, and 'none' languages (a copy of English: arn) are skipped.
Usage: test_translations_complete.py LRELEASE DOC TS_DIR"""
import os
import re
import subprocess
import sys
import tempfile
import unittest

LRELEASE, DOC, TS_DIR = sys.argv[1:4]
del sys.argv[1:4]
MIN = 1000


class Complete(unittest.TestCase):
    def test_every_language_has_its_translations(self):
        text = open(DOC, encoding="utf-8").read() if os.path.exists(DOC) else ""
        m = re.search(r"^status: (\w+)$", text, re.M)
        if not m or m.group(1) != "complete":
            # "partial" is not about how many languages were processed (53/53 already are): the tool writes 'complete' only when no language still lacks
            # a message of any delivered batch, and the doc says how many do ("languages still missing messages: 52 (364 messages ...)").
            behind = re.search(r"^languages still missing messages: (.+)$", text, re.M)
            print("SKIPPED: docs/i18n-translations.md says status: %s (the tool writes 'complete' only when every language has every message; the doc says: languages still missing messages: %s)"
                  % (m.group(1) if m else "missing", behind.group(1) if behind else "not stated"))
            self.skipTest("status partial")
        rows = []
        for line in text.splitlines():
            cells = [c.strip() for c in line.strip().strip("|").split("|")]
            if line.startswith("|") and len(cells) >= 9 and cells[0] not in ("Code", "---") and not set(cells[0]) <= set("-"):
                rows.append((cells[0], cells[2], int(cells[6])))   # code, kind, translated
        self.assertGreaterEqual(len(rows), 53)
        bad, loaded = [], 0
        with tempfile.TemporaryDirectory(prefix="w29i-qm-") as tmp:
            for lang, kind, translated in rows:
                if kind.startswith("none"):
                    continue   # not translated at all: documented, not offered, no catalogue to count
                ts = os.path.join(TS_DIR, "pcmanfm-qt_%s.ts" % lang)
                qm = os.path.join(tmp, lang + ".qm")
                r = subprocess.run([LRELEASE, ts, "-qm", qm], capture_output=True, text=True)
                g = re.search(r"Generated (\d+) translation\(s\) \((\d+) finished", r.stdout + r.stderr)
                # full languages: at least MIN; partial ones: at least what the table says was applied
                need = MIN if kind == "full" else translated
                if r.returncode != 0 or not g or int(g.group(2)) < need or not os.path.getsize(qm):
                    bad.append("%s (%s, need %d): %s" % (lang, kind, need, g.group(0) if g else (r.stdout + r.stderr)[-120:]))
                else:
                    loaded += 1
                    print("%-6s %-8s %5d finished translations" % (lang, kind, int(g.group(2))))
        self.assertEqual(bad, [], "languages under their minimum")
        self.assertGreaterEqual(loaded, 50)


if __name__ == "__main__":
    unittest.main()
