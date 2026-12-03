#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Apply the machine translations of the 53 non-English languages to pcmanfm/translations/pcmanfm-qt_<lang>.ts.

Inputs (a "todo directory", default <repo>/.state/i18n-todo, also found through the git common dir of a worktree, or --todo-dir / $I18N_TODO_DIR):
  todo.json           [{id, context, source, en, numerus, comment}]  the Portuguese-source messages that need a translation
  todo2.json, todo3.json, todo4.json, todo5.json ...  further BATCHES (a later wave: only the NEW messages, ids that continue the previous batch). Every batch N has its own
                      out directory (todo.json -> out/, todoN.json -> outN/); the tool reads all of them, so adding a batch never drops what the earlier
                      ones already applied. A language that has not delivered a batch yet only shows "missing" for that batch's messages (they stay
                      untranslated in its .ts: the English catalogue answers) and the doc says "status: partial" until every batch is in.
  nplurals.json       {lang: number of plural forms}
  langs.json          the languages that must be delivered (53)
  out/<lang>.json     {"<id>": "text" | ["form", ...]}  written by the translators (may be partial or absent)
  out/<lang>.meta.json  {"confidence": "...", "notes": "..."}  (optional; the first batch that has one wins)

For each language the tool
  * validates the JSON of each batch (every id exists in THAT batch, strings are non-empty, same %1/%n placeholders, same HTML tags, same number of
    newlines, exact number of plural forms, no control characters). A file with ANY invalid entry is REFUSED as a whole: nothing of it is written
    (--skip-invalid applies the valid entries instead); the other batches of the language are still applied;
  * matches each entry by (context, source[, comment]) in the .ts. Messages the .ts lacks are added (lupdate style, no <location>); a message the .ts has
    gets its <translation> replaced by the final text (no type="unfinished"; numerus messages get exactly nplurals forms);
  * is idempotent (the second run changes nothing) and safe with partial languages: missing ids are only reported.
It then writes docs/i18n-translations.md (status, per-language table, generated: do not edit by hand). "status: complete" is written only when every
language of langs.json is applied with no missing id and no refusal; tests/i18n/tst_i18n.cpp then enforces the per-language minimum of translations.

  python3 tools/i18n/apply_translations.py                 # apply + write the doc
  python3 tools/i18n/apply_translations.py --check         # report only, write nothing (exit 1 when something is refused)
  python3 tools/i18n/apply_translations.py --langs de ja   # only these languages (the doc still lists all)
"""
import argparse
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

# Native names (QLocale::nativeLanguageName() spelling) for the table of docs/i18n-translations.md.
NATIVE = {
    "ar": "العربية", "arn": "Mapudungun", "ast": "asturianu", "bg": "български", "ca": "català", "cs": "čeština", "cy": "Cymraeg",
    "da": "dansk", "de": "Deutsch", "el": "Ελληνικά", "eo": "esperanto", "es": "español", "es_VE": "español (Venezuela)", "et": "eesti",
    "eu": "euskara", "fi": "suomi", "fil": "Filipino", "fr": "français", "ga": "Gaeilge", "gl": "galego", "he": "עברית", "hi": "हिन्दी",
    "hr": "hrvatski", "hu": "magyar", "id": "Indonesia", "ie": "Interlingue", "is": "íslenska", "it": "italiano", "ja": "日本語",
    "ka": "ქართული", "kab": "Taqbaylit", "kk": "қазақ тілі", "ko": "한국어", "lg": "Luganda", "lt": "lietuvių", "lv": "latviešu",
    "nb_NO": "norsk bokmål (Norge)", "nl": "Nederlands", "oc": "occitan", "pl": "polski", "pt": "português", "ro": "română",
    "ru": "русский", "si": "සිංහල", "sk_SK": "slovenčina (Slovensko)", "sl": "slovenščina", "sv": "svenska", "tr": "Türkçe",
    "ug": "ئۇيغۇرچە", "uk": "українська", "vi": "Tiếng Việt", "zh_CN": "中文 (中国)", "zh_TW": "中文 (台灣)",
}
RTL = {"ar", "he", "ug"}

# Honesty rules (docs/fidelity/i18n-l7.md): the translators were told to keep English where they could not translate. An item whose forms all equal the
# English text is a "kept in English" item. When SAME_PARTIAL or more of a language is kept, the language is "partial": those items are NOT written, so the
# message stays untranslated and the English catalogue (the safety net installed under every language) shows it. When SAME_NONE or more is kept, the
# language was not translated at all ("none"): nothing is written and the language is not offered in Preferences (its .qm has no translations).
SAME_PARTIAL = 0.10   # ~4% of the items are legitimately identical to English (OK, shortcuts, ExplorerQt, Commit...), so 10% marks a real gap
SAME_NONE = 0.90

PLACEHOLDER = re.compile(r"%(?:n|L?\d+)")
# An HTML tag: a known HTML element name (Qt rich text), with whatever attributes. A text between angle brackets that is not one (a placeholder such as
# "<installation folder>" that the translator must be free to translate, even into a single word) is plain text and is not compared.
TAG = re.compile(r"</?(?:a|b|i|u|s|p|br|hr|em|strong|span|div|code|tt|pre|ul|ol|li|h[1-6]|font|small|big|sub|sup|table|tr|td|th|thead|tbody|img|blockquote|center|kbd|html|body|head|title|style|meta|nobr|dl|dt|dd|del|ins|q|cite|var|samp)(?![A-Za-z0-9_-])[^>]*>", re.I)
CONTROL = re.compile(r"[\x00-\x08\x0b\x0c\x0e-\x1f\x7f]")
CTX = re.compile(r"<context>\s*<name>(.*?)</name>(.*?)</context>", re.S)
MSG = re.compile(r"[ \t]*<message[^>]*>.*?</message>\n?", re.S)
SRC = re.compile(r"<source>(.*?)</source>", re.S)
CMT = re.compile(r"<comment>(.*?)</comment>", re.S)
TRN = re.compile(r"[ \t]*<translation[^>]*?(?:/>|>.*?</translation>)\n?", re.S)


def xml_escape(t, apos=False):
    t = t.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")
    return t.replace("'", "&apos;") if apos else t


def xml_unescape(t):
    t = re.sub(r"&#x([0-9a-fA-F]+);", lambda m: chr(int(m.group(1), 16)), t)
    t = re.sub(r"&#(\d+);", lambda m: chr(int(m.group(1))), t)
    return t.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", '"').replace("&apos;", "'").replace("&amp;", "&")


def find_todo_dir(explicit=None):
    cands = [explicit, os.environ.get("I18N_TODO_DIR"), os.path.join(ROOT, ".state", "i18n-todo")]
    try:
        common = subprocess.run(["git", "-C", ROOT, "rev-parse", "--git-common-dir"], capture_output=True, text=True, check=True).stdout.strip()
        cands.append(os.path.join(os.path.dirname(os.path.abspath(os.path.join(ROOT, common))), ".state", "i18n-todo"))
    except (OSError, subprocess.CalledProcessError):
        pass
    for c in cands:
        if c and os.path.isfile(os.path.join(c, "todo.json")):
            return c
    return None


def load_superseded():
    """tools/i18n/superseded.json: [[context, source], ...] of messages whose source text was reworded later (the new text is in a later batch).
    They are dropped from every batch (and from the translators' files by id) so a re-run never writes the old text back into a catalogue."""
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "superseded.json")
    if not os.path.exists(path):
        return set()
    return {(c, s) for c, s in json.load(open(path, encoding="utf-8"))}


def find_batches(todo_dir, out_dir=None):
    """-> [{"name", "todo": [...], "out_dir"}]: todo.json (out/), then todo2.json (out2/), todo3.json (out3/)... in numeric order.
    --out-dir replaces the directory of the FIRST batch only."""
    found = []
    for name in os.listdir(todo_dir):
        m = re.fullmatch(r"todo(\d*)\.json", name)
        if m:
            found.append((int(m.group(1) or 1), name, m.group(1)))
    found.sort()
    batches, seen = [], {}
    superseded = load_superseded()
    for n, name, suffix in found:
        todo = json.load(open(os.path.join(todo_dir, name), encoding="utf-8"))
        dropped = {str(x["id"]) for x in todo if (x["context"], x["source"]) in superseded}
        todo = [x for x in todo if str(x["id"]) not in dropped]
        for x in todo:
            if x["id"] in seen:
                raise SystemExit("id %s is in %s and in %s: the ids of a batch must continue the previous one" % (x["id"], seen[x["id"]], name))
            seen[x["id"]] = name
        od = out_dir if (out_dir and not batches) else os.path.join(todo_dir, "out" + suffix)
        batches.append({"name": name[:-5], "todo": todo, "out_dir": od, "dropped": dropped})
    return batches


def load_inputs(todo_dir, out_dir=None):
    def j(name, default=None):
        p = os.path.join(todo_dir, name)
        return json.load(open(p, encoding="utf-8")) if os.path.exists(p) else default
    return find_batches(todo_dir, out_dir), j("nplurals.json", {}), j("langs.json", [])


def nplurals_of(npl, lang):
    return npl.get(lang, 0) or 2


def validate(lang, data, todo, npl):
    """-> (valid {id: value}, errors [str]). Missing ids are not errors."""
    errors, valid = [], {}
    if not isinstance(data, dict):
        return {}, ["not a JSON object"]
    by_id = {str(x["id"]): x for x in todo}
    for k in data:
        if k not in by_id:
            errors.append("%s: unknown id" % k)
    n = nplurals_of(npl, lang)
    for k, x in by_id.items():
        if k not in data:
            continue
        v, src = data[k], x["en"]
        bad = []
        if x["numerus"]:
            if not isinstance(v, list) or len(v) != n or not all(isinstance(f, str) and f.strip() for f in v):
                errors.append("%s: needs %d non-empty plural forms" % (k, n))
                continue
            forms, srcs = v, [src[min(i, len(src) - 1)] for i in range(n)]
            # %n may be left out of a form ("one" in some languages), the numbered placeholders may not
            for a, b in zip(forms, srcs):
                if sorted(p for p in PLACEHOLDER.findall(a) if p != "%n") != sorted(p for p in PLACEHOLDER.findall(b) if p != "%n"):
                    bad.append("placeholders %r -> %r" % (b, a))
        else:
            if not isinstance(v, str) or not v.strip():
                errors.append("%s: empty or not a string" % k)
                continue
            forms, srcs = [v], [src]
            if sorted(PLACEHOLDER.findall(v)) != sorted(PLACEHOLDER.findall(src)):
                bad.append("placeholders %r -> %r" % (src, v))
        for a, b in zip(forms, srcs):
            if sorted(TAG.findall(a)) != sorted(TAG.findall(b)):
                bad.append("tags %r -> %r" % (b, a))
            if a.count("\n") != b.count("\n"):
                bad.append("newlines %r -> %r" % (b, a))
            if CONTROL.search(a):
                bad.append("control character in %r" % a)
        if bad:
            errors.extend("%s: %s" % (k, b[:160]) for b in bad)
        else:
            valid[k] = v
    return valid, errors


def build_translation(item, value):
    if item["numerus"]:
        return "<translation>%s</translation>" % "".join("<numerusform>%s</numerusform>" % xml_escape(f) for f in value)
    return "<translation>%s</translation>" % xml_escape(value)


def new_message(item, value):
    head = '<message numerus="yes">' if item["numerus"] else "<message>"
    comment = "        <comment>%s</comment>\n" % xml_escape(item["comment"]) if item.get("comment") else ""
    return "    %s\n        <source>%s</source>\n%s        %s\n    </message>\n" % (head, xml_escape(item["source"], True), comment, build_translation(item, value))


def apply_to_text(text, items_values):
    """items_values: [(item, value)]. -> (new text, added, replaced, changed_existing)"""
    want = {}
    for item, value in items_values:
        want[(item["context"], item["source"], item.get("comment") or "")] = (item, value)
    done, added, replaced = set(), 0, 0

    def ctx_sub(m):
        nonlocal added, replaced
        name = xml_unescape(m.group(1))

        def msg_sub(mm):
            nonlocal replaced
            msg = mm.group(0)
            s = SRC.search(msg)
            if not s:
                return msg
            c = CMT.search(msg)
            key = (name, xml_unescape(s.group(1)), xml_unescape(c.group(1)) if c else "")
            if key not in want or key in done:
                return msg
            done.add(key)
            item, value = want[key]
            trn = "        " + build_translation(item, value) + "\n"
            body = TRN.sub("", msg)
            body = re.sub(r"([ \t]*)</message>", lambda x: trn + x.group(1) + "</message>", body, count=1)
            head, rest = body.split(">", 1)
            head = re.sub(r'\s+numerus="[^"]*"', "", head)
            if item["numerus"]:
                head += ' numerus="yes"'
            body = head + ">" + rest
            if body != msg:
                replaced += 1
            return body
        inner = MSG.sub(msg_sub, m.group(2))
        extra = ""
        for key, (item, value) in want.items():
            if key[0] == name and key not in done:
                done.add(key)
                extra += new_message(item, value)
                added += 1
        if extra:
            inner = (inner if inner.endswith("\n") else inner + "\n") + extra
        return "<context>\n    <name>%s</name>%s</context>" % (m.group(1), inner)
    new = CTX.sub(ctx_sub, text)
    tail = ""
    ctx_new = {}
    for key, (item, value) in want.items():
        if key not in done:
            ctx_new.setdefault(key[0], []).append(new_message(item, value))
            added += 1
    for name, msgs in ctx_new.items():
        tail += "<context>\n    <name>%s</name>\n%s</context>\n" % (xml_escape(name), "".join(msgs))
    if tail:
        new = new.replace("</TS>", tail + "</TS>")
    return new, added, replaced


def is_kept_in_english(item, value):
    src = item["en"]
    if item["numerus"]:
        return all(f == src[min(i, len(src) - 1)] for i, f in enumerate(value))
    return value == src


def process_language(lang, batches, npl, ts_dir, write, skip_invalid):
    total = sum(len(b["todo"]) for b in batches)
    rep = {"lang": lang, "status": "absent", "applied": 0, "missing": total, "errors": [], "added": 0, "replaced": 0, "confidence": None, "notes": "", "kind": "-",
           "kept_english": 0, "per_batch": []}
    many = len(batches) > 1
    pairs, refused, present, n_valid = [], False, False, 0
    for b in batches:
        mpath = os.path.join(b["out_dir"], lang + ".meta.json")
        if os.path.exists(mpath) and rep["confidence"] is None and not rep["notes"]:
            try:
                meta = json.load(open(mpath, encoding="utf-8"))
                rep["confidence"] = str(meta.get("confidence", "")) or None
                rep["notes"] = str(meta.get("notes", ""))
            except (OSError, ValueError):
                rep["errors"].append("%s: meta.json unreadable" % b["name"])
        jpath = os.path.join(b["out_dir"], lang + ".json")
        if not os.path.exists(jpath):
            rep["per_batch"].append(0)
            continue
        present = True
        prefix = ("%s: " % b["name"]) if many else ""
        try:
            data = json.load(open(jpath, encoding="utf-8"))
        except (OSError, ValueError) as e:
            rep["errors"].append(prefix + "JSON unreadable: %s" % e)
            refused = True
            rep["per_batch"].append(0)
            continue
        if b.get("dropped") and isinstance(data, dict):
            data = {k: v for k, v in data.items() if k not in b["dropped"]}
        valid, errors = validate(lang, data, b["todo"], npl)
        rep["errors"].extend(prefix + e for e in errors)
        if errors and not skip_invalid:
            refused = True
            rep["per_batch"].append(0)
            continue
        by_id = {str(x["id"]): x for x in b["todo"]}
        pairs.extend((by_id[k], v) for k, v in valid.items())
        n_valid += len(valid)
        rep["per_batch"].append(len(valid))
    if not present:
        return rep
    if refused:
        rep["status"] = "refused"
    kept = [(x, v) for x, v in pairs if is_kept_in_english(x, v)]
    ratio = len(kept) / len(pairs) if pairs else 0.0
    rep["kept_english"] = len(kept)
    rep["kind"] = "none" if pairs and ratio >= SAME_NONE else "partial" if ratio >= SAME_PARTIAL else "full"
    if rep["kind"] == "none":
        pairs = []
    elif rep["kind"] == "partial":
        kept_ids = {id(x) for x, _ in kept}
        pairs = [(x, v) for x, v in pairs if id(x) not in kept_ids]
    ts = os.path.join(ts_dir, "pcmanfm-qt_%s.ts" % lang)
    if not os.path.exists(ts):
        rep.update(status="refused", errors=rep["errors"] + ["%s does not exist" % ts])
        return rep
    text = open(ts, encoding="utf-8").read()
    new, added, replaced = apply_to_text(text, pairs)
    rep.update(applied=len(pairs), missing=total - n_valid, added=added, replaced=replaced)
    if not refused:
        rep["status"] = "applied" if pairs else "untranslated"
    if write and new != text:
        with open(ts, "w", encoding="utf-8", newline="") as f:
            f.write(new)
    return rep


def render_doc(reports, langs, todo_n, npl, batches=None):
    # "processed" = a delivery was read and applied without refusal; "complete" also needs every message of every batch delivered by every language.
    ok = [r for r in reports if r["status"] in ("applied", "untranslated") and not r["errors"] and r["kind"] != "-"]
    behind = [r for r in reports if r["missing"] > 0 and r["kind"] != "none"]   # a language nobody translated (kind none) has nothing to deliver
    complete = len(langs) > 0 and len(ok) == len(langs) and not behind
    count = lambda kind: sum(1 for r in ok if r["kind"] == kind)
    lines = [
        "<!-- Generated by tools/i18n/apply_translations.py. Do not edit by hand: re-run the tool. -->",
        "# Translations of the interface",
        "",
        "status: %s" % ("complete" if complete else "partial"),
        "languages processed: %d/%d" % (len(ok), len(langs)),
        "languages translated in full: %d, partially: %d, not translated: %d" % (count("full"), count("partial"), count("none")),
        "messages per language: %d" % todo_n,
    ]
    if batches and len(batches) > 1:
        lines.append("translation batches: %d (%s messages)" % (len(batches), ", ".join(str(len(b["todo"])) for b in batches)))
    if behind:
        lines.append("languages still missing messages: %d (%d messages without a translation yet; they show English)" % (len(behind), sum(r["missing"] for r in behind)))
    lines += [
        "",
        "English is the default language; the user changes it in Preferences > Language (see docs/fidelity/i18n-l7.md).",
        "English, English (UK) and Portuguese (Brazil) are maintained by hand. All other translations were **generated by an AI model and have not been",
        "reviewed by native speakers**; corrections are welcome (edit the `.ts`, or the JSON and re-run the tool).",
        "",
        "Kind: `full` = translated; `partial` = %d%% or more of the messages were kept in English by the translator, only the translated ones are applied and the rest show"
        % round(SAME_PARTIAL * 100),
        "English; `none` = %d%% or more kept in English: no translation was applied, the language is not offered in Preferences and the app shows English." % int(SAME_NONE * 100),
        "",
        "| Code | Native name | Kind | Confidence | Plural forms | Direction | Translated | Of | Share | Notes |",
        "|---|---|---|---|---|---|---|---|---|---|",
    ]
    for r in reports:
        lang = r["lang"]
        note = (r["notes"] or "").replace("|", "/").replace("\n", " ")
        if len(note) > 140:
            note = note[:137] + "..."
        if r["status"] not in ("applied", "untranslated"):
            note = ("**%s**; " % r["status"] + note).strip("; ")
        kind = r["kind"] if r["kind"] != "none" else "none (no translation)"
        lines.append("| %s | %s | %s | %s | %d | %s | %d | %d | %d%% | %s |" % (
            lang, NATIVE.get(lang, lang), kind, r["confidence"] or "n/a", nplurals_of(npl, lang), "RTL" if lang.split("_")[0] in RTL else "LTR",
            r["applied"], todo_n, round(100.0 * r["applied"] / todo_n) if todo_n else 0, note))
    lines.append("")
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--todo-dir")
    ap.add_argument("--out-dir")
    ap.add_argument("--ts-dir", default=os.path.join(ROOT, "pcmanfm", "translations"))
    ap.add_argument("--doc", default=os.path.join(ROOT, "docs", "i18n-translations.md"))
    ap.add_argument("--langs", nargs="*")
    ap.add_argument("--check", action="store_true", help="validate and report, write nothing")
    ap.add_argument("--skip-invalid", action="store_true", help="apply the valid entries of a file that has invalid ones")
    a = ap.parse_args(argv)
    todo_dir = find_todo_dir(a.todo_dir)
    if not todo_dir:
        print("todo directory not found (--todo-dir or $I18N_TODO_DIR)", file=sys.stderr)
        return 2
    batches, npl, all_langs = load_inputs(todo_dir, a.out_dir)
    if not batches:
        print("no todo.json in %s" % todo_dir, file=sys.stderr)
        return 2
    todo_n = sum(len(b["todo"]) for b in batches)
    langs = a.langs if a.langs else all_langs
    reports = [process_language(l, batches, npl, a.ts_dir, not a.check, a.skip_invalid) for l in langs]
    refused = 0
    for r in reports:
        print("%-6s %-12s %-7s applied %4d/%d  missing %4d  kept-in-English %4d  (+%d new, %d replaced)  confidence %s" % (
            r["lang"], r["status"], r["kind"], r["applied"], todo_n, r["missing"], r["kept_english"], r["added"], r["replaced"], r["confidence"] or "-"))
        for e in r["errors"][:8]:
            print("        ! " + e)
        if len(r["errors"]) > 8:
            print("        ! ... %d more" % (len(r["errors"]) - 8))
        refused += r["status"] == "refused"
    if not a.check and not a.langs:
        os.makedirs(os.path.dirname(a.doc), exist_ok=True)
        doc = render_doc(reports, all_langs, todo_n, npl, batches)
        if not os.path.exists(a.doc) or open(a.doc, encoding="utf-8").read() != doc:
            open(a.doc, "w", encoding="utf-8").write(doc)
        print("%s: %s" % (a.doc, doc.split("status: ")[1].split("\n")[0]))
    return 1 if refused else 0


if __name__ == "__main__":
    sys.exit(main())
