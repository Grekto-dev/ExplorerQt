#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""leaks.py <log-glob...> : compact list of the distinct leak stacks (one line each: bytes x objects | top frames)."""
import glob, re, sys, collections
seen = collections.OrderedDict()
for pat in sys.argv[1:]:
    for f in sorted(glob.glob(pat)):
        cur = None
        for line in open(f, errors="replace"):
            m = re.match(r"(Direct|Indirect) leak of (\d+) byte\(s\) in (\d+) object", line)
            if m: cur = [m.group(1)[0], int(m.group(2)), int(m.group(3)), []]; continue
            if cur is not None:
                fm = re.match(r"\s+#\d+ 0x[0-9a-f]+ (?:in )?(.*)$", line)
                if fm:
                    fr = re.sub(r"\(BuildId.*\)", "", fm.group(1))
                    fr = fr.replace(__import__("os").getcwd() + "/", "")   # run it from the worktree root
                    fr = re.sub(r"\(.*\+0x[0-9a-f]+\)", "", fr).strip()
                    if not re.match(r"(malloc|calloc|realloc|operator new|g_malloc|g_malloc0|g_strdup|g_realloc|std::|QtPrivate|void std)", fr):
                        cur[3].append(fr[:110])
                elif line.strip() == "" or line.startswith("SUMMARY"):
                    key = tuple(cur[3][:int(__import__("os").environ.get("N", "6"))])
                    e = seen.setdefault((cur[0], key), [0, 0, set()])
                    e[0] += cur[1]; e[1] += cur[2]; e[2].add(f.split("/")[-1].split(".")[0]); cur = None
for (k, key), (b, n, tests) in seen.items():
    print("%s %dB/%d [%s] | %s" % (k, b, n, ",".join(sorted(tests)), " <- ".join(key)))
