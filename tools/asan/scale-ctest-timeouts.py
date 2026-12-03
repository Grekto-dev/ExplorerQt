#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Multiply every `TIMEOUT "N"` of the generated CTestTestfile.cmake files of ONE build dir by FACTOR.

ctest's --timeout never overrides a TIMEOUT test property, and a sanitizer build is ~3x slower, so the
generated files of the sanitizer build tree (never the project's CMakeLists) are rewritten from a saved
`.orig` copy; running it again with another factor is idempotent. A reconfigure regenerates the files:
run it again afterwards."""
import os, re, shutil, sys

build, factor = sys.argv[1], float(sys.argv[2])
n = 0
for root, _, files in os.walk(build):
    if "CTestTestfile.cmake" not in files:
        continue
    f = os.path.join(root, "CTestTestfile.cmake")
    orig = f + ".orig"
    if not os.path.exists(orig):
        shutil.copyfile(f, orig)
    text = open(orig).read()
    text, k = re.subn(r'TIMEOUT "(\d+)"', lambda m: 'TIMEOUT "%d"' % int(int(m.group(1)) * factor), text)
    open(f, "w").write(text)
    n += k
print("scaled %d TIMEOUT values by %g" % (n, factor))
