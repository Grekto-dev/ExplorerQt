#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Unpack a translation batch kept in the repository (tools/i18n/batches/*.json) into a todo directory for apply_translations.py.

  python3 tools/i18n/unpack_batch.py tools/i18n/batches/brand-text-batch8.json .state/i18n-todo

Writes todo<N>.json and out<N>/<lang>.json (+ .meta.json) for the batch number N stored in the file; refuses to overwrite an existing todo<N>.json
with other content. Then: python3 tools/i18n/apply_translations.py --todo-dir .state/i18n-todo
"""
import json
import os
import sys


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    data = json.load(open(argv[0], encoding="utf-8"))
    n, todo_dir = data["batch"], argv[1]
    os.makedirs(os.path.join(todo_dir, "out%d" % n), exist_ok=True)
    path = os.path.join(todo_dir, "todo%d.json" % n)
    if os.path.exists(path) and json.load(open(path, encoding="utf-8")) != data["todo"]:
        print("refused: %s exists with other content" % path, file=sys.stderr)
        return 1
    json.dump(data["todo"], open(path, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
    for lang, texts in data["out"].items():
        json.dump(texts, open(os.path.join(todo_dir, "out%d" % n, lang + ".json"), "w", encoding="utf-8"), ensure_ascii=False, indent=1)
        if lang in data.get("meta", {}):
            json.dump(data["meta"][lang], open(os.path.join(todo_dir, "out%d" % n, lang + ".meta.json"), "w", encoding="utf-8"), ensure_ascii=False)
    print("batch %d: %d messages, %d languages -> %s" % (n, len(data["todo"]), len(data["out"]), todo_dir))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
