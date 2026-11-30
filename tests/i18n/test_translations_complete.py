#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every language of docs/i18n-translations.md loads and has enough translations once the tool has applied all of them.
While the document says 'status: partial' (tools/i18n/apply_translations.py has not applied the 53 languages yet) the test is SKIPPED, not passed
silently: it prints the skip line ctest turns into 'Skipped'. 'status: complete' makes it strict: lrelease must generate at least MIN finished
translations for each language of the table (the app's ~1220 messages plus the upstream ones: a language that lost its work falls under it).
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
            print("SKIPPED: docs/i18n-translations.md says status: %s (the tool writes 'complete' when 53/53 languages are applied)" % (m.group(1) if m else "missing"))
            self.skipTest("status partial")
        langs = re.findall(r"^\| ([A-Za-z_]+) \| ", text, re.M)
        langs = [l for l in langs if l != "Code"]
        self.assertGreaterEqual(len(langs), 53)
        bad = []
        with tempfile.TemporaryDirectory(prefix="w29i-qm-") as tmp:
            for lang in langs:
                ts = os.path.join(TS_DIR, "pcmanfm-qt_%s.ts" % lang)
                qm = os.path.join(tmp, lang + ".qm")
                r = subprocess.run([LRELEASE, ts, "-qm", qm], capture_output=True, text=True)
                g = re.search(r"Generated (\d+) translation\(s\) \((\d+) finished", r.stdout + r.stderr)
                if r.returncode != 0 or not g or int(g.group(2)) < MIN or not os.path.getsize(qm):
                    bad.append("%s: %s" % (lang, g.group(0) if g else (r.stdout + r.stderr)[-120:]))
        self.assertEqual(bad, [], "languages under %d finished translations" % MIN)


if __name__ == "__main__":
    unittest.main()
