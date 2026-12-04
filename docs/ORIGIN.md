# Origin of ExplorerQt and how much of the original code is left

Author: Grekto. This document is the source of the numbers shown on the **About > Origin and credits** page of the application; they are measured, not estimated.

## What ExplorerQt is, legally and technically

- **A fork / derivative of PCManFM-Qt 2.4.1** (LXQt project, https://github.com/lxqt/pcmanfm-qt). The git history of this repository contains the complete upstream history (from 2012 up to the base commit below) and, after it, the project's own commits. Original authors: Hong Jen Yee (PCMan), the LXQt team, tsujan (also as "Tsu Jan"), Alf Gaida, Luís Pereira, Jerome Leclanche, Palo Kisa and many other people; the names are in `AUTHORS` (summary) and in `git log` (full list; some people appear under more than one spelling).
- **Uses libfm-qt** (https://github.com/lxqt/libfm-qt, LGPL-2.1-or-later, version 2.4.0) as its library. It is not in this repository: it is fetched from upstream and built with the 10 patches in `patches/libfm-qt/` (described in the `README.md` of that folder). The patches are the project's work on top of libfm-qt code, under the same license.
- **License**: GPL-2.0-or-later (the text in `LICENSE` is the GPL v2; the headers of the files that come from PCManFM-Qt say "version 2 of the License, or (at your option) any later version", and new files carry `SPDX-License-Identifier: GPL-2.0-or-later`). Checked by `tests/test_licenses.py`.
- **Independent of Microsoft**: "Windows" and "Explorer" are trademarks of Microsoft; the project has no affiliation with Microsoft and distributes no asset of theirs (Windows icons are downloaded on demand, after a notice, from a third-party repository; see `packaging/THIRD_PARTY_NOTICES.md`).

## Method (reproducible)

`python3 tools/origin_stats.py --json` (or `--write`, which also rewrites the tables below, `docs/origin-stats.json` and `pcmanfm/explorerorigindata.h`). `--check` recomputes everything at the commit stored in the JSON and fails if anything differs (CTest `origin-stats-contract`). How to refresh the numbers: see "How to update" at the end.

1. **Base** = the parent of the project's first commit (author `Grekto` or `Hermes Agent`, the accounts of this repository): the last upstream commit, tag `2.4.1`.
2. **Scope** = the tracked `*.cpp`, `*.h`, `*.ui` files of `pcmanfm/` (the application). The generated file `explorerorigindata.h` is left out.
3. **Original line** = a line of the measured commit that `git blame -w -M -C` attributes to a commit that is the base or one of its ancestors. `-w` ignores whitespace-only changes; `-M`/`-C` follow lines moved inside a file and copied between files. Without `-C`, code moved into a new file would count as new.
4. **Files** (against the base): *identical* (same blob), *modified*, *rewritten* (modified, with fewer than 50 % original lines), *removed* (gone, following renames) and *new*.
5. **Compiled code only** = the files listed in `pcmanfm/CMakeLists.txt`.
6. **Tests** = files and lines under `tests/`, test functions (QtTest, by regular expression: approximate) and CTest entries (given with `--ctest-entries N`, counted with `ctest -N` in the build). Upstream had no automated tests at the base.
7. **libfm-qt patches** = the `+`/`-` lines of the files `patches/libfm-qt/*.patch`.

The numbers are stored in a file and are **never computed while the program runs**.

## Numbers (generated)

Measured at commit `x`, the last code commit before the commit that records this document (field `measured_at` of `docs/origin-stats.json`). The commit is stored so that `--check` reproduces the same result at any time; the table **does not update itself** when the code changes, only when somebody runs `--write` (see "How to update").

<!-- origin-stats:begin -->
<!-- origin-stats:end -->

<!-- origin-files:begin -->
<!-- origin-files:end -->


## Why the number fell (94.6 % → 69.1 %)

An earlier version of this document and of `README.md` said **75.5 % new code and 94.6 % of the base code still present**, measured at commit `29fb8b6097`. Today's numbers are **82.4 % and 69.1 %**. Both pairs were right for the commit they were measured at; what changed is the code. Between that commit and the one measured now the project removed dead code and PCManFM-Qt's desktop-manager mode, and rewrote parts of upstream files.

Of the 17,542 lines that PCManFM-Qt 2.4.1 had in `pcmanfm/`, **30.9 % are no longer in the code**, as follows:

- **25.2 % (4,422 lines) were in 10 upstream files that the project removed whole**: 9 files of PCManFM-Qt's desktop-manager mode (`desktopwindow.*`, `desktoppreferencesdialog.*`, `autorundialog.*`, `desktop-preferences.ui`, `desktop-folder.ui` and `autorun.ui`; 4,229 lines) and the `about.ui` of the old About page (193 lines), replaced by new code. Upstream compiles the desktop-manager mode; ExplorerQt never did (the file list of `CMakeLists.txt` stopped including it in the project's first commit) and the files were deleted before 0.2.0. Two `.desktop.in` templates of the same mode left too, but they are outside the scope of the measurement (only `*.cpp`, `*.h`, `*.ui`).
- **5.7 % (1,002 lines) were removed or rewritten inside files that remain.** The largest losses are in `application.cpp` (it lost 34.1 % of its original lines), `settings.h`, `mainwindow.cpp`, `tabpage.cpp` and `preferencesdialog.cpp`; the per-file table above lists them all. This is real rewriting, and it is part of the drop.

The rest, 69.1 %, is still in today's files: the per-file table shows `mainwindow.cpp` with 94.8 %, `tabpage.cpp` with 93.3 % and `settings.cpp` with 94.9 % of their original lines, and 19 upstream files without a single lost line.

Two remarks to read the numbers correctly:

- "Of the base code, still present" (69.1 %) and "lines still original" of the current code (17.6 %) answer different questions (the first has as its denominator what upstream had, the second what the project has today, which grew). Neither of them reduces the attribution: what remains is PCManFM-Qt code.
- "Rewritten" in the table of numbers means that fewer than half of the file's **current** lines are original; this also happens when a file only grew (`view.cpp` keeps 245 of its 250 original lines and has 777 today). That is why the count (6 files) is not a count of files rewritten from scratch.

**Attribution has not changed.** ExplorerQt is still a derivative of PCManFM-Qt 2.4.1 (GPL-2.0-or-later; authors Hong Jen Yee (PCMan), the LXQt team, tsujan and many others, 175 distinct author names in the history; see `AUTHORS`). The files that came from upstream keep their headers and copyright notices, the complete upstream history is in this repository (the base `56312ce4a0`, tag 2.4.1, contains every removed file), and `LICENSE`, `AUTHORS` and `README.upstream.md` stay as they are.

## Verdict

- **82.4 % of the current code** (56,584 of 68,711 lines of `pcmanfm/`) was written after the fork; only 17.6 % of today's lines still come from PCManFM-Qt. The test suite (85,670 lines, which upstream did not have) is larger than the application itself.
- **69.1 % of the 17,542 lines** of PCManFM-Qt 2.4.1 are still in the code; 30.9 % are gone, most of it (25.2 %) with 10 files removed whole and the rest (5.7 %) removed or rewritten inside files that remain.
- So ExplorerQt is a **derivative of PCManFM-Qt**: about two thirds of the original code is still in today's files, and the project also removed and rewrote part of it. Saying the original was “barely rewritten” would be an exaggeration, and saying it was “rewritten almost entirely” would be false. What these numbers support: most of today's code was written after the fork, on top of PCManFM-Qt, and about two thirds of the original code is still there. The About page shows the same numbers.

## How to update

1. The code commits come first; the numbers describe one commit and **the commit that records the result is never the measured one** (it comes after it).
2. Count the CTest entries with `ctest -N` in the build with test hooks (a Release build lists fewer entries; see `docs/PACKAGING.md`). This measurement used 348.
3. Run `python3 tools/origin_stats.py --at <last code commit> --ctest-entries N --write` (without `--at` the default is `HEAD`). This rewrites `docs/origin-stats.json`, `pcmanfm/explorerorigindata.h` (data of the About page; rebuild) and the two tables of this document.
4. Rewrite by hand the prose that quotes numbers: "Why the number fell" and "Verdict" here, and the "Origin and credits" lines of `README.md`. `tests/test_origin_stats.py` and `tests/test_public_docs.py` compare every percentage of the prose with the JSON and fail if one differs.
5. Check with `python3 tools/origin_stats.py --check` and run those two tests; then commit. Later code commits do not break `--check` (it always measures the recorded commit), but they leave the numbers stale: measure again before each published release.
