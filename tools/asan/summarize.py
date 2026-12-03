#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Summarise the <test>.san.<pid> logs of w40-asan-run.sh.

Each leak block / ASan error / UBSan line is classified: APP when a frame of its stack lies in a source
file of this repository (pcmanfm/, portal/, tests/ ... but not .deps/), LIB otherwise. Prints one line per
block with the first app frame and the allocation site, so third-party leaks can be told from the app's own.
usage: summarize.py <out-dir> [--all]"""
import glob, os, re, sys, collections

out = sys.argv[1]
show_all = "--all" in sys.argv
APP = re.compile(r'(?:^|[/ ])(pcmanfm|portal|tests|tools)/[^ :]+\.(cpp|h|cc):\d+')
FR = re.compile(r'^\s+#(\d+) 0x[0-9a-f]+ (?:in )?(.*)$')

def short(frame):
    frame = re.sub(r'\(BuildId: [0-9a-f]+\)', '', frame)
    frame = frame.replace(os.getcwd() + '/', '')   # run it from the worktree root
    return frame[:150]

res = collections.defaultdict(list)
for f in sorted(glob.glob(os.path.join(out, "*.*san.*"))):
    test = re.split(r"\.(?:asan|ubsan|san)\.", os.path.basename(f))[0]
    block, kind = None, None
    for line in open(f, errors="replace"):
        m = re.match(r'(Direct|Indirect) leak of (\d+) byte\(s\) in (\d+) object', line)
        if m or line.startswith("ERROR: AddressSanitizer") or "==ERROR: AddressSanitizer" in line or "runtime error:" in line:
            if block: res[test].append(block)
            kind = "LEAK" if m else ("UB" if "runtime error" in line else "ASAN")
            block = {"kind": kind, "head": line.strip()[:200], "frames": []}
            continue
        if block is not None:
            fm = FR.match(line)
            if fm: block["frames"].append(short(fm.group(2)))
            elif line.startswith("SUMMARY") or (line.strip() == "" and block["frames"] and kind == "LEAK"):
                res[test].append(block); block = None
    if block: res[test].append(block)

ALLOC = re.compile(r"(malloc|calloc|realloc|operator new|g_malloc|g_malloc0|g_strdup|g_realloc|memalign|posix_memalign|g_slice|__cxa_|_Znw|_Zna)")
for test, blocks in res.items():
    print("== %s: %d blocks" % (test, len(blocks)))
    seen = {}
    for b in blocks:
        fr = [x for x in b["frames"] if not ALLOC.match(x)]
        if any("__sanitizer" in x or "__ubsan" in x for x in b["frames"]):
            cls = "SAN-INTERNAL"
        elif any(APP.search(x) for x in fr[:6]):
            cls = "APP"
        else:
            cls = "LIB"
        if b["kind"] != "LEAK": cls = b["kind"]
        first_app = next((x for x in b["frames"] if APP.search(x)), "")
        key = (cls, b["head"].split(" of ")[0] if b["kind"] == "LEAK" else b["head"], tuple(fr[:5]))
        if key in seen:
            seen[key][0] += 1; continue
        seen[key] = [1, b, fr, first_app]
    for (cls, _h, _f), (n, b, fr, first_app) in seen.items():
        if cls in ("LIB", "SAN-INTERNAL") and not show_all:
            continue
        print("  [%s x%d] %s" % (cls, n, b["head"]))
        for x in fr[:5]: print("      " + x[:140])
        if first_app and cls == "LIB": print("      via " + first_app[:140])
