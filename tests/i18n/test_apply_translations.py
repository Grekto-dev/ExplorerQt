#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""tools/i18n/apply_translations.py on a small fixture: applies, adds missing messages, fixes plural forms, is idempotent, refuses invalid JSON,
tolerates partial languages and writes the 'status:' marker of docs/i18n-translations.md.
Usage: test_apply_translations.py TOOL"""
import json
import os
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET

TOOL = sys.argv[1]
del sys.argv[1]

TODO = [
    {"id": 0, "context": "Ctx", "source": "Abrir '%1'", "en": "Open '%1'", "numerus": False, "comment": None},
    {"id": 1, "context": "Ctx", "source": "Fechar &janela", "en": "Close &window", "numerus": False, "comment": None},
    {"id": 2, "context": "Other", "source": "%n item(ns)", "en": ["%n item", "%n items"], "numerus": True, "comment": None},
    {"id": 3, "context": "Other", "source": "<b>Atenção</b>\nlinha 2", "en": "<b>Warning</b>\nline 2", "numerus": False, "comment": None},
]
TS = """<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="%s" sourcelanguage="en">
<context>
    <name>Ctx</name>
    <message>
        <source>Abrir &apos;%%1&apos;</source>
        <translation type="unfinished"></translation>
    </message>
    <message>
        <source>Upstream text</source>
        <translation>Texto upstream</translation>
    </message>
</context>
<context>
    <name>Other</name>
    <message numerus="yes">
        <source>%%n item(ns)</source>
        <translation type="unfinished"><numerusform></numerusform><numerusform></numerusform></translation>
    </message>
</context>
</TS>
"""


class ApplyTool(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="w29i-apply-")
        r = self.tmp.name
        self.todo, self.ts, self.doc = os.path.join(r, "todo"), os.path.join(r, "ts"), os.path.join(r, "doc", "i18n-translations.md")
        os.makedirs(os.path.join(self.todo, "out"))
        os.makedirs(self.ts)
        json.dump(TODO, open(os.path.join(self.todo, "todo.json"), "w"))
        json.dump({"xx": 2, "yy": 3}, open(os.path.join(self.todo, "nplurals.json"), "w"))
        json.dump(["xx", "yy"], open(os.path.join(self.todo, "langs.json"), "w"))
        for l in ("xx", "yy"):
            open(os.path.join(self.ts, "pcmanfm-qt_%s.ts" % l), "w", encoding="utf-8").write(TS % l)

    def tearDown(self):
        self.tmp.cleanup()

    def out(self, lang, data):
        json.dump(data, open(os.path.join(self.todo, "out", lang + ".json"), "w", encoding="utf-8"), ensure_ascii=False)

    def run_tool(self, *extra):
        return subprocess.run([sys.executable, TOOL, "--todo-dir", self.todo, "--ts-dir", self.ts, "--doc", self.doc, *extra], capture_output=True, text=True)

    def read(self, lang):
        return open(os.path.join(self.ts, "pcmanfm-qt_%s.ts" % lang), encoding="utf-8").read()

    def messages(self, lang):
        root = ET.fromstring(self.read(lang))
        out = {}
        for c in root.findall("context"):
            for m in c.findall("message"):
                t = m.find("translation")
                out[(c.find("name").text, m.find("source").text)] = (m.get("numerus"), t.get("type"), t.text if t.find("numerusform") is None else [f.text for f in t.findall("numerusform")])
        return out

    GOOD_XX = {"0": "Öffnen '%1'", "1": "Fenster &schließen", "2": ["%n Element", "%n Elemente"], "3": "<b>Achtung</b>\nZeile 2"}

    def test_applies_adds_and_finishes(self):
        self.out("xx", self.GOOD_XX)
        r = self.run_tool()
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        m = self.messages("xx")
        self.assertEqual(m[("Ctx", "Abrir '%1'")], (None, None, "Öffnen '%1'"))                    # existing unfinished: finished
        self.assertEqual(m[("Ctx", "Fechar &janela")], (None, None, "Fenster &schließen"))          # missing message: added
        self.assertEqual(m[("Other", "%n item(ns)")], ("yes", None, ["%n Element", "%n Elemente"]))
        self.assertEqual(m[("Other", "<b>Atenção</b>\nlinha 2")][2], "<b>Achtung</b>\nZeile 2")      # tags and newline survive the XML round trip
        self.assertEqual(m[("Ctx", "Upstream text")], (None, None, "Texto upstream"))               # what the tool does not know is untouched
        self.assertNotIn('type="unfinished"', self.read("xx"))

    def test_idempotent(self):
        self.out("xx", self.GOOD_XX)
        self.run_tool()
        first = self.read("xx")
        r = self.run_tool()
        self.assertEqual(self.read("xx"), first)
        self.assertIn("+0 new, 0 replaced", r.stdout)

    def test_plural_forms_follow_nplurals(self):
        self.out("yy", dict(self.GOOD_XX, **{"2": ["a %n", "b %n", "c %n"]}))
        self.assertEqual(self.run_tool().returncode, 0)
        self.assertEqual(self.messages("yy")[("Other", "%n item(ns)")][2], ["a %n", "b %n", "c %n"])
        before = self.read("xx")
        self.out("xx", dict(self.GOOD_XX, **{"2": ["only one", "two", "three"]}))   # xx has 2 forms
        r = self.run_tool("--langs", "xx")
        self.assertEqual(r.returncode, 1)
        self.assertEqual(self.read("xx"), before)
        self.assertIn("plural forms", r.stdout)

    def test_refuses_the_whole_file_on_a_bad_entry(self):
        before = self.read("xx")
        for bad in ({"0": "Öffnen"},                          # lost %1
                    {"3": "Achtung\nZeile 2"},                # lost the tags
                    {"3": "<b>Achtung</b> Zeile 2"},          # lost the newline
                    {"1": "   "},                             # empty
                    {"99": "x"}):                             # unknown id
            self.out("xx", dict(self.GOOD_XX, **bad))
            r = self.run_tool("--langs", "xx")
            self.assertEqual(r.returncode, 1, bad)
            self.assertIn("refused", r.stdout)
            self.assertEqual(self.read("xx"), before, "nothing of a refused file is written: %r" % bad)

    def test_skip_invalid_applies_the_valid_ones(self):
        self.out("xx", dict(self.GOOD_XX, **{"0": "kaputt"}))
        r = self.run_tool("--langs", "xx", "--skip-invalid")
        self.assertEqual(r.returncode, 0, r.stdout)
        m = self.messages("xx")
        self.assertEqual(m[("Ctx", "Fechar &janela")][2], "Fenster &schließen")
        self.assertEqual(m[("Ctx", "Abrir '%1'")][1], "unfinished")

    def test_partial_language_reports_missing(self):
        self.out("xx", {k: v for k, v in self.GOOD_XX.items() if k in ("0", "1")})
        r = self.run_tool()
        self.assertEqual(r.returncode, 0)
        line = [l for l in r.stdout.splitlines() if l.startswith("xx")][0]
        self.assertRegex(line, r"applied\s+2/4\s+missing\s+2")
        yy = [l for l in r.stdout.splitlines() if l.startswith("yy")][0]
        self.assertIn("absent", yy)
        m = self.messages("xx")
        self.assertEqual(m[("Other", "%n item(ns)")][1], "unfinished")          # the missing id stays unfinished

    def test_check_writes_nothing(self):
        self.out("xx", self.GOOD_XX)
        before = self.read("xx")
        self.assertEqual(self.run_tool("--check").returncode, 0)
        self.assertEqual(self.read("xx"), before)
        self.assertFalse(os.path.exists(self.doc))

    def test_status_marker(self):
        self.out("xx", self.GOOD_XX)
        json.dump({"confidence": "alta", "notes": "native | check"}, open(os.path.join(self.todo, "out", "xx.meta.json"), "w"))
        self.run_tool()
        doc = open(self.doc, encoding="utf-8").read()
        self.assertIn("status: partial", doc)
        self.assertIn("languages processed: 1/2", doc)
        self.assertRegex(doc, r"\| xx \| xx \| full \| alta \| 2 \| LTR \| 4 \| 4 \| 100% \|")
        self.assertNotIn("status: complete", doc)
        self.out("yy", dict(self.GOOD_XX, **{"2": ["a %n", "b %n", "c %n"]}))
        self.run_tool()
        doc = open(self.doc, encoding="utf-8").read()
        self.assertIn("status: complete", doc)
        self.assertIn("languages processed: 2/2", doc)
        self.assertRegex(doc, r"\| yy \| yy \| full \| n/a \| 3 \|")
        # a partial language takes the marker back
        self.out("yy", {"0": "x '%1'"})
        self.run_tool()
        self.assertIn("status: partial", open(self.doc, encoding="utf-8").read())

    # ---- batches (todo2.json + out2/ ...): a later wave adds its messages without dropping what the first one applied -----------------------------------------
    TODO2 = [{"id": 4, "context": "Dialog", "source": "Salvar como", "en": "Save As", "numerus": False, "comment": None},
             {"id": 5, "context": "Dialog", "source": "%1 já existe.", "en": "%1 already exists.", "numerus": False, "comment": None}]

    def second_batch(self, data=None):
        json.dump(self.TODO2, open(os.path.join(self.todo, "todo2.json"), "w"))
        os.makedirs(os.path.join(self.todo, "out2"), exist_ok=True)
        if data is not None:
            json.dump(data, open(os.path.join(self.todo, "out2", "xx.json"), "w", encoding="utf-8"), ensure_ascii=False)

    def test_a_second_batch_is_added_and_the_first_is_kept(self):
        self.out("xx", self.GOOD_XX)
        self.assertEqual(self.run_tool().returncode, 0)
        first = self.read("xx")
        self.second_batch({"4": "Speichern unter", "5": "%1 ist bereits vorhanden."})
        r = self.run_tool("--langs", "xx")
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertRegex([l for l in r.stdout.splitlines() if l.startswith("xx")][0], r"applied\s+6/6\s+missing\s+0")
        m = self.messages("xx")
        self.assertEqual(m[("Dialog", "Salvar como")], (None, None, "Speichern unter"))
        self.assertEqual(m[("Dialog", "%1 já existe.")][2], "%1 ist bereits vorhanden.")
        self.assertEqual(m[("Ctx", "Fechar &janela")][2], "Fenster &schließen")        # batch 1 untouched
        self.assertTrue(set(first.splitlines()) <= set(self.read("xx").splitlines()))   # nothing the first batch wrote was lost
        after = self.read("xx")
        self.assertIn("+0 new, 0 replaced", self.run_tool("--langs", "xx").stdout)      # idempotent
        self.assertEqual(self.read("xx"), after)

    def test_a_language_that_has_not_delivered_the_new_batch_is_partial_and_keeps_its_ts(self):
        self.out("xx", self.GOOD_XX)
        self.out("yy", dict(self.GOOD_XX, **{"2": ["a %n", "b %n", "c %n"]}))
        self.assertEqual(self.run_tool().returncode, 0)
        before = self.read("xx")
        self.second_batch({"4": "Speichern unter", "5": "%1 ist bereits vorhanden."})   # xx delivers batch 2, yy does not
        r = self.run_tool()
        self.assertEqual(r.returncode, 0, r.stdout)
        yy = [l for l in r.stdout.splitlines() if l.startswith("yy")][0]
        self.assertRegex(yy, r"applied\s+4/6\s+missing\s+2")
        doc = open(self.doc, encoding="utf-8").read()
        self.assertIn("status: partial", doc)                       # honest: the new messages are not translated in yy yet
        self.assertIn("languages still missing messages: 1 (2 messages", doc)
        self.assertIn("translation batches: 2 (4, 2 messages)", doc)
        self.assertRegex(doc, r"\| yy \|[^\n]*\| 4 \| 6 \| 67% \|")
        self.assertNotIn("Speichern unter", self.read("yy"))        # nothing invented for yy: its .ts lacks the messages, the English catalogue answers
        self.assertNotEqual(before, self.read("xx"))

    def test_a_refused_second_batch_does_not_undo_or_block_the_first(self):
        self.out("xx", self.GOOD_XX)
        self.second_batch({"4": "Speichern unter", "5": "ist bereits vorhanden."})        # lost %1: the batch-2 file is refused
        before_ids = set(self.messages("xx"))
        r = self.run_tool("--langs", "xx")
        self.assertEqual(r.returncode, 1)
        self.assertIn("refused", r.stdout)
        self.assertIn("todo2: 5:", r.stdout)                                               # the error names the batch
        m = self.messages("xx")
        self.assertEqual(m[("Ctx", "Fechar &janela")][2], "Fenster &schließen")           # batch 1 applied
        self.assertNotIn(("Dialog", "Salvar como"), set(m) - before_ids)                   # nothing of the refused file

    def test_ids_must_continue_across_batches(self):
        json.dump([dict(self.TODO2[0], id=3)], open(os.path.join(self.todo, "todo2.json"), "w"))
        r = self.run_tool("--check")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("ids of a batch must continue", r.stdout + r.stderr)

    # ---- later batches (todo4.json + out4/, todo5.json + out5/): the numbers may skip, every batch has its own out directory, nothing already applied is dropped -----
    TODO4 = [{"id": 4, "context": "Dialog", "source": "&Tipo:", "en": "Save as &type:", "numerus": False, "comment": "Save dialog"}]
    TODO5 = [{"id": 5, "context": "Page", "source": "O arquivo .service aponta para %1/libexec/x.", "en": "The .service file points to %1/libexec/x.", "numerus": False, "comment": None},
             {"id": 6, "context": "Page", "source": "Use install --prefix <pasta de instalação>.", "en": "Use install --prefix <installation folder>.", "numerus": False, "comment": None},
             {"id": 7, "context": "Page", "source": "<b>Pronto</b>: removido.", "en": "<b>Done</b>: removed.", "numerus": False, "comment": None}]
    GOOD4 = {"4": "Speichern als &Typ:"}
    GOOD5 = {"5": "Die .service-Datei verweist auf %1/libexec/x.", "6": "Verwenden Sie install --prefix <Installationsordner>.", "7": "<b>Fertig</b>: entfernt."}

    def later_batches(self, out4=None, out5=None):
        for n, todo, data in ((4, self.TODO4, out4), (5, self.TODO5, out5)):
            json.dump(todo, open(os.path.join(self.todo, "todo%d.json" % n), "w"))
            os.makedirs(os.path.join(self.todo, "out%d" % n), exist_ok=True)
            if data is not None:
                json.dump(data, open(os.path.join(self.todo, "out%d" % n, "xx.json"), "w", encoding="utf-8"), ensure_ascii=False)

    def test_batches_4_and_5_are_applied_on_top_of_the_first_without_dropping_it(self):
        self.out("xx", self.GOOD_XX)
        self.assertEqual(self.run_tool().returncode, 0)
        first = self.read("xx")
        self.later_batches(self.GOOD4, self.GOOD5)                 # todo2 and todo3 do not exist: the numbering may skip
        r = self.run_tool("--langs", "xx")
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertRegex([l for l in r.stdout.splitlines() if l.startswith("xx")][0], r"applied\s+8/8\s+missing\s+0")
        m = self.messages("xx")
        self.assertEqual(m[("Page", "O arquivo .service aponta para %1/libexec/x.")][2], "Die .service-Datei verweist auf %1/libexec/x.")
        self.assertEqual(m[("Page", "Use install --prefix <pasta de instalação>.")][2], "Verwenden Sie install --prefix <Installationsordner>.")   # not an HTML tag
        self.assertIn("<translation>Speichern als &amp;Typ:</translation>", self.read("xx"))
        self.assertIn("<comment>Save dialog</comment>", self.read("xx"))                  # the key of batch 4 keeps its comment
        self.assertTrue(set(first.splitlines()) <= set(self.read("xx").splitlines()))     # nothing of the first batch was lost
        after = self.read("xx")
        self.assertIn("+0 new, 0 replaced", self.run_tool("--langs", "xx").stdout)        # idempotent
        self.assertEqual(self.read("xx"), after)
        doc_run = self.run_tool()
        self.assertEqual(doc_run.returncode, 0, doc_run.stdout)
        self.assertIn("translation batches: 3 (4, 1, 3 messages)", open(self.doc, encoding="utf-8").read())
        # a language that has delivered nothing is reported as absent with every message missing, and nothing is invented for it (the English catalogue answers)
        yy = [l for l in doc_run.stdout.splitlines() if l.startswith("yy")]
        self.assertRegex(yy[0], r"absent\s.*applied\s+0/8\s+missing\s+8")
        self.assertNotIn("Speichern", self.read("yy"))

    def test_dropping_out5_does_not_erase_what_batch_5_wrote(self):
        self.out("xx", self.GOOD_XX)
        self.later_batches(self.GOOD4, self.GOOD5)
        self.assertEqual(self.run_tool("--langs", "xx").returncode, 0)
        after = self.read("xx")
        os.remove(os.path.join(self.todo, "out5", "xx.json"))
        r = self.run_tool("--langs", "xx")
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertRegex([l for l in r.stdout.splitlines() if l.startswith("xx")][0], r"applied\s+5/8\s+missing\s+3")
        self.assertEqual(self.read("xx"), after)                                          # a missing delivery only reports; the .ts keeps the text

    def test_a_real_html_tag_or_a_placeholder_lost_in_batch_5_refuses_that_file(self):
        self.out("xx", self.GOOD_XX)
        self.later_batches(self.GOOD4, dict(self.GOOD5, **{"7": "Fertig: entfernt."}))   # lost <b>
        r = self.run_tool("--langs", "xx")
        self.assertEqual(r.returncode, 1)
        self.assertIn("todo5: 7:", r.stdout)
        m = self.messages("xx")
        self.assertEqual(m[("Ctx", "Fechar &janela")][2], "Fenster &schließen")           # batch 1 applied
        self.assertEqual(m[("Dialog", "&Tipo:")][2], "Speichern als &Typ:")               # batch 4 applied
        self.assertNotIn(("Page", "<b>Pronto</b>: removido."), m)                         # nothing of the refused file

    # ---- honesty: what the translator kept in English is not a translation ------------------------------------------------------------------------------
    def test_kept_in_english_makes_a_language_partial_and_is_not_written(self):
        data = dict(self.GOOD_XX, **{"0": "Open '%1'", "1": "Close &window"})       # 2 of 4 equal the English source (50%)
        self.out("xx", data)
        r = self.run_tool("--langs", "xx")
        self.assertEqual(r.returncode, 0, r.stdout)
        line = [l for l in r.stdout.splitlines() if l.startswith("xx")][0]
        self.assertRegex(line, r"partial\s+applied\s+2/4\s+missing\s+0\s+kept-in-English\s+2")
        m = self.messages("xx")
        self.assertEqual(m[("Ctx", "Abrir '%1'")][1], "unfinished")                 # stays untranslated: the English catalogue answers
        self.assertEqual(m[("Other", "%n item(ns)")][2], ["%n Element", "%n Elemente"])   # the translated ones are applied
        self.assertNotIn("Close &amp;window", self.read("xx"))

    def test_a_language_that_is_a_copy_of_english_is_not_applied_and_is_documented(self):
        copy = {"0": "Open '%1'", "1": "Close &window", "2": ["%n item", "%n items"], "3": "<b>Warning</b>\nline 2"}
        self.out("xx", copy)
        self.out("yy", dict(self.GOOD_XX, **{"2": ["a %n", "b %n", "c %n"]}))
        before = self.read("xx")
        r = self.run_tool()
        self.assertEqual(r.returncode, 0, r.stdout)
        self.assertEqual(self.read("xx"), before)                                    # nothing written
        doc = open(self.doc, encoding="utf-8").read()
        self.assertRegex(doc, r"\| xx \| xx \| none \(no translation\) \|")
        self.assertRegex(doc, r"\| xx \|[^\n]*\| 0 \| 4 \| 0% \|")
        self.assertIn("status: complete", doc)                                       # every language was processed; the honest outcome is documented
        self.assertIn("languages translated in full: 1, partially: 0, not translated: 1", doc)


if __name__ == "__main__":
    unittest.main()
