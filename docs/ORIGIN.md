# Origin of ExplorerQt and how much of the original code is left

Author: Grekto. This document is the source of the numbers shown on the **About > Origin and credits** page of the application; they are measured, not estimated.

## What ExplorerQt is, legally and technically

- **A fork / derivative of PCManFM-Qt 2.4.1** (LXQt project, https://github.com/lxqt/pcmanfm-qt). The git history of this repository contains the complete upstream history (from 2012 up to the base commit below) and, after it, the project's own commits. Original authors: Hong Jen Yee (PCMan), the LXQt team, tsujan (also as "Tsu Jan"), Alf Gaida, Luís Pereira, Jerome Leclanche, Palo Kisa and many other people; the names are in `AUTHORS` (summary) and in `git log` (full list; some people appear under more than one spelling).
- **Uses libfm-qt** (https://github.com/lxqt/libfm-qt, LGPL-2.1-or-later, version 2.4.0) as its library. It is not in this repository: it is fetched from upstream and built with the 12 patches in `patches/libfm-qt/` (described in the `README.md` of that folder). The patches are the project's work on top of libfm-qt code, under the same license.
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

Measured at commit `3cdc513dc0`, the last code commit before the commit that records this document (field `measured_at` of `docs/origin-stats.json`). The commit is stored so that `--check` reproduces the same result at any time; the table **does not update itself** when the code changes, only when somebody runs `--write` (see "How to update").

<!-- origin-stats:begin -->
| Measure | Value |
|---|---|
| Base (last upstream commit) | `39f315d3d3` (tag 2.4.1), 1,757 upstream commits |
| Measured at commit | `3cdc513dc0` (1,568 project commits after the base) |
| Application source at the base (`pcmanfm/*.{cpp,h,ui}`) | 43 files, 17,542 lines |
| Application source now | 256 files, 92,380 lines |
| Lines still original (blame -w -M -C) | 11,974 (13.0 % of the current code) |
| New lines | 80,406 (87.0 % of the current code) |
| New non-blank lines | 87.6 % |
| Of the base code, still present | 68.3 % of the 17,542 lines |
| Compiled code only (listed in `pcmanfm/CMakeLists.txt`) | 192 files, 83,260 lines, 88.2 % new |
| New / removed files | 223 / 10 |
| Upstream files: identical / modified / rewritten (< 50 % original) | 6 / 27 / 10 |
| `git diff --shortstat` base..current in `pcmanfm/` | +532,336 −55,882 lines |
| Tests | 224 files, 120,865 lines, ~3,283 test functions, 446 CTest entries (upstream had no tests) |
| Local libfm-qt patches | 12 (+1,144 −101 lines) |
<!-- origin-stats:end -->

<!-- origin-files:begin -->
| Upstream file | Lines at the base | Still original | % | Status |
|---|---|---|---|---|
| `pcmanfm/desktopwindow.cpp` | 2,491 | 0 | 0.0 | removed |
| `pcmanfm/desktop-preferences.ui` | 729 | 0 | 0.0 | removed |
| `pcmanfm/application.cpp` | 1,134 | 739 | 65.2 | present |
| `pcmanfm/desktoppreferencesdialog.cpp` | 371 | 0 | 0.0 | removed |
| `pcmanfm/settings.h` | 1,217 | 961 | 79.0 | present |
| `pcmanfm/desktopwindow.h` | 216 | 0 | 0.0 | removed |
| `pcmanfm/about.ui` | 193 | 0 | 0.0 | removed |
| `pcmanfm/autorundialog.cpp` | 144 | 0 | 0.0 | removed |
| `pcmanfm/mainwindow.cpp` | 2,428 | 2,298 | 94.6 | present |
| `pcmanfm/tabpage.cpp` | 1,157 | 1,040 | 89.9 | present |
| `pcmanfm/preferencesdialog.cpp` | 554 | 454 | 81.9 | present |
| `pcmanfm/autorun.ui` | 96 | 0 | 0.0 | removed |
| `pcmanfm/desktoppreferencesdialog.h` | 68 | 0 | 0.0 | removed |
| `pcmanfm/settings.cpp` | 1,023 | 956 | 93.5 | present |
| `pcmanfm/desktop-folder.ui` | 60 | 0 | 0.0 | removed |
| `pcmanfm/autorundialog.h` | 54 | 0 | 0.0 | removed |
| `pcmanfm/main-win.ui` | 1,028 | 997 | 97.0 | present |
| `pcmanfm/preferences.ui` | 1,104 | 1,087 | 98.5 | present |
| `pcmanfm/view.cpp` | 250 | 236 | 94.4 | present |
| `pcmanfm/application.h` | 174 | 166 | 95.4 | present |
| `pcmanfm/tabpage.h` | 352 | 344 | 97.7 | present |
| `pcmanfm/desktopentrydialog.cpp` | 173 | 169 | 97.7 | present |
| `pcmanfm/launcher.cpp` | 115 | 112 | 97.4 | present |
| `pcmanfm/mainwindow.h` | 291 | 289 | 99.3 | present |
| `pcmanfm/preferencesdialog.h` | 81 | 79 | 97.5 | present |
| `pcmanfm/tabbar.cpp` | 186 | 185 | 99.5 | present |
| (other 17 upstream files) | 1,853 | 1,853 | 100.0 | present, no loss |
| (copies of base lines in new files, followed by `-C`) | | 9 | | new |
| **Total** | **17,542** | **11,974** | **68.3** | |
<!-- origin-files:end -->


## Why the number fell (94.6 % → 68.3 %)

An earlier version of this document and of `README.md` said **75.5 % new code and 94.6 % of the base code still present**, measured at commit `663c075f1f`. Today's numbers are **87.0 % and 68.3 %**. Both pairs were right for the commit they were measured at; what changed is the code. Between that commit and the one measured now the project removed dead code and PCManFM-Qt's desktop-manager mode, and rewrote parts of upstream files.

Of the 17,542 lines that PCManFM-Qt 2.4.1 had in `pcmanfm/`, **31.7 % are no longer in the code**, as follows:

- **25.2 % (4,422 lines) were in 10 upstream files that the project removed whole**: 9 files of PCManFM-Qt's desktop-manager mode (`desktopwindow.*`, `desktoppreferencesdialog.*`, `autorundialog.*`, `desktop-preferences.ui`, `desktop-folder.ui` and `autorun.ui`; 4,229 lines) and the `about.ui` of the old About page (193 lines), replaced by new code. Upstream compiles the desktop-manager mode; ExplorerQt never did (the file list of `CMakeLists.txt` stopped including it in the project's first commit) and the files were deleted before 0.2.0. Two `.desktop.in` templates of the same mode left too, but they are outside the scope of the measurement (only `*.cpp`, `*.h`, `*.ui`).
- **6.6 % (1,155 lines) were removed or rewritten inside files that remain.** The largest losses are in `application.cpp` (it lost 34.8 % of its original lines), `settings.h`, `mainwindow.cpp`, `tabpage.cpp` and `preferencesdialog.cpp`; the per-file table above lists them all. This is real rewriting, and it is part of the drop.

The two parts above do not add up exactly to the total, because 9 original lines are credited by `git blame -C` to files that did not come from PCManFM-Qt: they are in the share of lines that are still present but not in the per-file table.

The rest, 68.3 %, is still in today's files: the per-file table shows `mainwindow.cpp` with 94.6 %, `tabpage.cpp` with 89.9 % and `settings.cpp` with 93.5 % of their original lines, and 17 upstream files without a single lost line.

**Measured again for 0.2.1.** Between the two measurements the project changed little in the original files, and the share of the base code that is still present did not move: 12,127 original lines both times. `application.cpp` lost 2 of them (the two `--help` texts that named PCManFM-Qt) and `settings.cpp` is credited with 2 more by the copy detection of `git blame -C` (new lines identical to old ones), which is why the total is the same. The independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) went from 5,483 to 5,488, which agrees with the blame count within a few lines (it counts deleted lines, blame also follows moved ones). The current code grew by 240 lines (two new files for the application icon, the changed-keys writer of the settings, the item tip), all new, so the share of new code rose by one tenth of a point and the share of original code fell by the same amount.

**Measured again for 0.2.2.** The share of the base code that is still present did not move again: 12,127 original lines at the three measurements, and the independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) stayed at 5,488. The current code grew by 440 lines (the icon row of the Windows 11 style context menu and the settings reader that follows the file across processes), all new, so the share of new code rose by one tenth of a point and the share of original code fell by the same amount.

**Measured again for 0.2.3.** Almost nothing of the base code moved: 12,125 original lines (two fewer than at the three earlier measurements, 12,127), and the independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) went from 5,488 to 5,491, so the share of the base code that was still present was the same as before. The current code grew by 1,256 lines (the Windows 11 list of the context menu, the thumbnails of the file dialog and the command line without a display), all new, so the share of new code rose by three tenths of a point and the share of original code fell by the same amount.

**Measured again for 0.2.4.** Nothing of the base code moved: 12,125 original lines, as at 0.2.3, and the independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) is 5,491 again, so the share of the base code that was still present did not change. The current code is 20 lines shorter (72,814 against 72,834: the three Folder Options rows moved to another tab with less code than before), all of it new, so the share of new code fell by one tenth of a point and the share of original code rose by the same amount.

**Measured again for 0.2.5.** The base code moved a little for the first time since 0.2.3: 12,082 original lines (43 fewer than at 0.2.4, which had 12,125), all of them in `tabpage.cpp` (39) and `tabpage.h` (4): typing a letter in a folder now selects an item instead of opening the filter bar, and the code that handed the typed keys to the transient filter bar went with it. The independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) went from 5,491 to 5,534, the same 43 lines, so the share of the base code that was still present fell by two tenths of a point. The current code grew by 511 lines (73,325 against 72,814: 554 new lines, the purge of the thumbnail cache with its Folder Options row, the type-ahead and the address-bar fix among them, minus the 43 original lines above), so the share of new code rose by two tenths of a point and the share of original code fell by the same amount.

**Measured again for 0.3.0.** Nothing of the base code moved: 12,082 original lines, as at 0.2.5, and the independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) is 5,534 again, so the share of the base code that is still present was the same as at 0.2.5. The current code grew by 1,048 lines (74,373 against 73,325: the Windows 11 New submenu and its Create Shortcut dialog, the fades of menus and tool tips, the cache of label sizes behind the icon-view plate and the readable filter labels of the file dialog among them), all new, so the share of new code rose by three tenths of a point and the share of original code fell by the same amount.

**Measured again for 0.3.1.** Nothing of the base code moved: 12,082 original lines, as at 0.3.0, and the independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) is 5,534 again. The current code grew by 63 lines (74,436 against 74,373: the Send to rows of the classic context menu made when the submenu opens, the kept outline of the window backdrop and the context menus that open without a fade), all new; rounded to one decimal, none of the three shares moved.

**Measured again for 0.3.2.** Nothing of the base code moved: 12,082 original lines, as at 0.3.1, and the independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) is 5,534 again, so the share of the base code that is still present was the same as at 0.3.1. The current code grew by 901 lines (75,337 against 74,436: the folder size of the item tip with its background count, and the ZIP code that Send to, Compress to and the command bar now share, among them), all new, so the share of new code rose by two tenths of a point and the share of original code fell by the same amount.

**Measured again for 0.3.3.** The base code moved by three lines: 12,085 original lines, three more than at 0.3.2 (12,082). One line of the base changed in `tabpage.cpp` (a column clicked in the search results is not saved as the folder's sort), and four new lines, three of the search's status text in `tabpage.cpp` and one of the **Open file location** entry in `view.cpp`, repeat lines of PCManFM-Qt word for word, so `git blame -C` attributes them to the base; the independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) went from 5,534 to 5,535, the one line that changed. The share of the base code that is still present did not change. The current code grew by 2,599 lines (77,936 against 75,337: the recursive search with its text extractors, cache and results model, the rename editor of the icon views and the slow click, the item's plate as its hit area, and the taskbar identity of the file dialog, among them), so the share of new code rose by half a point and the share of original code fell by the same amount.

**Measured again for 0.3.4.** The base code moved by seven lines: 12,078 original lines, seven fewer than at 0.3.3 (12,085). They are lines that the changes of this release replaced: three of libfm-qt's terminal call in `Application::openFolderInTerminal` (`application.cpp`; the app now starts the terminal itself, with the folder option of the emulator), two in `launcher.cpp` that handed the Quick Exec setting to libfm-qt (the app applies it itself now, to run scripts in the terminal), one in `settings.cpp` that handed the configured terminal to libfm-qt (it now gets the terminal that is installed) and one in `mainwindow.cpp` (Paste now goes through the Undo history). The independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) went from 5,535 to 5,542, the same seven lines. The share of the base code that is still present did not change. The current code grew by 1,122 lines (79,058 against 77,936: the Undo history of file operations, the terminal command builder and the terminal launch of scripts, and the rename boxes that now end the edit, among them), so the share of new code rose by two tenths of a point and the share of original code fell by the same amount.

**Measured again for 0.3.5.** The base code moved by three lines: 12,075 original lines, three fewer than at 0.3.4 (12,078), all in `application.cpp`, where "Show in folder" changed two upstream functions: `Application::doLaunchFiles` now shows a file argument in its folder instead of opening it, and `Application::ShowItems` groups the items by folder through code that file arguments share. The independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) went from 5,542 to 5,551: nine lines of the base left their place in `application.cpp`, and `git blame -M` follows six of them to where they moved in the same file. The share of the base code that is still present fell by one tenth of a point. The current code grew by 2,092 lines (81,150 against 79,058: the Details tab by file type with its extractors, the `org.freedesktop.FileManager1` service and the rule of **Edit in text editor**, among them), so the share of new code rose by four tenths of a point and the share of original code fell by the same amount.

**Measured again for 0.3.6.** Nothing of the base code moved: 12,075 original lines, as at 0.3.5, and the independent count (lines of the base that `git diff --numstat` shows as deleted in the files of `pcmanfm/`) is 5,551 again. The current code grew by 267 lines (81,417 against 81,150: the sub-folder lists of remote folders in the address bar, the missing file on the command line that opens its folder, the applications of unindexed folders in **Open with** and the new lookup of `ffprobe` and `pdfinfo` at every opening of Properties, among them), all new, so the share of new code rose by one tenth of a point, and the share of original code fell by the same amount.

**Measured again for 0.4.0.** 12,076 original lines, one more than at 0.3.6. The current code grew by 2,784 lines (84,201 against 81,417): the This PC menus and volume actions, the selection rectangle and the Libraries page.

**Measured again for 0.4.1.** Nothing of the base code moved: 12,076 original lines, as at 0.4.0. The current code grew by 435 lines (84,636 against 84,201): the drag to other programs and the placement of popups on a second monitor.

**Measured again for 0.5.0.** The base code lost 92 lines: 11,984 original lines against 12,076 at 0.4.1. The losses are in `settings.h`, `preferencesdialog.cpp`, `preferences.ui`, `settings.cpp`, `view.cpp`, `tabpage.cpp` and a few others, where the default folder view and the Preferences pages replaced upstream code. The current code grew by 2,568 lines (87,204 against 84,636): the table of the context menus, the default folder view, the look of Folder Options and the shared Quick access.

**Measured again for 0.6.0.** The base code moved by two lines: 11,982 original lines against 11,984 at 0.5.0, one in `tabpage.cpp` and one in `view.cpp`. The current code grew by 1,133 lines (88,337 against 87,204): the sizes of Ctrl + mouse wheel.

**Measured again for 0.7.0.** The base code moved by nine lines: 11,973 original lines against 11,982 at 0.6.0. There are seven fewer in `preferences.ui`, two fewer in `preferencesdialog.cpp` and in `settings.cpp`, one fewer in `view.cpp` and three more in `tabpage.cpp`. The current code grew by 3,333 lines (91,670 against 88,337): the column filter, the mouse wheel rules, Reset everything and the mark of symbolic links among them.

**Measured again for 0.8.0.** 11,974 original lines, one more than at 0.7.0 (11,973), in `mainwindow.cpp`: `git blame -C` attributes it to the base. The current code grew by 710 lines (92,380 against 91,670): the names of the libraries with their editor, the **Smooth scrolling** box and the guard of the accessibility trees, among them.

Two remarks to read the numbers correctly:

- "Of the base code, still present" (68.3 %) and "lines still original" of the current code (13.0 %) answer different questions (the first has as its denominator what upstream had, the second what the project has today, which grew). Neither of them reduces the attribution: what remains is PCManFM-Qt code.
- "Rewritten" in the table of numbers means that fewer than half of the file's **current** lines are original; this also happens when a file only grew (`view.cpp` keeps 236 of its 250 original lines and has 1,135 today). That is why the count (10 files) is not a count of files rewritten from scratch.

**Attribution has not changed.** ExplorerQt is still a derivative of PCManFM-Qt 2.4.1 (GPL-2.0-or-later; authors Hong Jen Yee (PCMan), the LXQt team, tsujan and many others, 175 distinct author names in the history; see `AUTHORS`). The files that came from upstream keep their headers and copyright notices, the complete upstream history is in this repository (the base `39f315d3d3`, tag 2.4.1, contains every removed file), and `LICENSE`, `AUTHORS` and `README.upstream.md` stay as they are.

## Verdict

- **87.0 % of the current code** (80,406 of 92,380 lines of `pcmanfm/`) was written after the fork; only 13.0 % of today's lines still come from PCManFM-Qt. The test suite (120,865 lines, which upstream did not have) is larger than the application itself.
- **68.3 % of the 17,542 lines** of PCManFM-Qt 2.4.1 are still in the code; 31.7 % are gone, most of it (25.2 %) with 10 files removed whole and the rest (6.6 %) removed or rewritten inside files that remain.
- So ExplorerQt is a **derivative of PCManFM-Qt**: about two thirds of the original code is still in today's files, and the project also removed and rewrote part of it. Saying the original was “barely rewritten” would be an exaggeration, and saying it was “rewritten almost entirely” would be false. What these numbers support: most of today's code was written after the fork, on top of PCManFM-Qt, and about two thirds of the original code is still there. The About page shows the same numbers.

## How to update

1. The code commits come first; the numbers describe one commit and **the commit that records the result is never the measured one** (it comes after it).
2. Count the CTest entries with `ctest -N` in the build with test hooks (a Release build lists fewer entries; see `docs/PACKAGING.md`). This measurement used 446.
3. Run `python3 tools/origin_stats.py --at <last code commit> --ctest-entries N --write` (without `--at` the default is `HEAD`). This rewrites `docs/origin-stats.json`, `pcmanfm/explorerorigindata.h` (data of the About page; rebuild) and the two tables of this document.
4. Rewrite by hand the prose that quotes numbers: "Why the number fell" and "Verdict" here, and the "Origin and credits" lines of `README.md`. `tests/test_origin_stats.py` and `tests/test_public_docs.py` compare every percentage of the prose with the JSON and fail if one differs.
5. Check with `python3 tools/origin_stats.py --check` and run those two tests; then commit. Later code commits do not break `--check` (it always measures the recorded commit), but they leave the numbers stale: measure again before each published release.
