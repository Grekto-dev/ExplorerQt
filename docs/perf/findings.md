# Debugging findings (w26) — ASan + UBSan + LSan, no fixes

Build: `.state/build-asan` = Debug + `-fsanitize=address,undefined -fno-omit-frame-pointer` (app, tests and the overlay's libfm-qt6 **not** instrumented: only the app/tests). Nothing was fixed (measurement-only phase). In the 30-min idle round (`mem.py --idle-min 30`) the app exited **on its own between 10 and 15 min** (`app.log` ends at `aboutToQuit`; the app has a SIGTERM handler, `application.cpp:169/1308`; **no crash/ASan**): probably an external SIGTERM from another agent (shared machine), **not confirmed**; see Gaps. To reproduce: `tools/perf/ctest-subset.sh build-asan '<regex>' <out>` and `tools/perf/asan_session.py --bin asan` (README in `tools/perf/`).

## State after w28 (`phase8/w28-perf`)

| finding | status | commit |
|---|---|---|
| F1 `sortActions[-1]` (stack-buffer-overflow) | **fixed** (C1): the new page does not write column -1 | 5239fc58 |
| F2 `eventFilter` with the child view being destroyed (vptr) | **fixed** (C2): the filter leaves the old child before the mode switch | a5e7d64e |
| F3 `QPointer<QDialog>` of an object being destroyed | **fixed** (C3): compares the raw `QObject*` | 07490e7d |
| F4 `static_cast<Application*>(qApp)` | **fixed** (C4): `qobject_cast` | 8990d4b9 |
| F7 freed balloon read by the `rename` test | **fixed in the test** (`QPointer`) | b0d2a979 |
| F5 leaks (LSan), F6 false positives | unchanged (not the project's / low severity) | — |

**"Green" ASan subset (build-asan, `ASAN_LEAKS=0`, private session per test):** `explorer-ui` (127 cases), `explorer-w24int`, `explorer-theme-pref`, `bars-fluent-dpr1`, `explorer-home`, `startup-block`, `w19int`, `explorer-content`, `explorer-large-icons`, `explorer-view-persist`, `explorer-addressbar`, `explorer-ctxmenu`, `explorer-computer`, `windows-theme`, `explorer-properties`, `explorer-p8int-dpr-1`, `delpaths-dpr-1`, `neterrors-dpr-1`, `explorer-transferdlg`, `nav-ui`, `explorer-folder-options`, `fileprompts-dpr-1`, `icon-sizing`, `i18n-catalogues` etc.: **zero ASan/UBSan reports** (no `asan.*`/`ubsan.*` file). Remaining failures are timing ones, see below.

**Failures under ASan that are NOT project findings (classification):**
* `explorer-chrome` (2 animation tests: "só 0–2 quadros viram o cartão deslizar", i.e. only 0–2 frames see the card slide): they count animation frames; under ASan + load the animation ends between two frames. No sanitizer report.
* `msgbox-dpr-1` (`boxesLargerThanTheScreenAreCappedWrappedAndScrollable`): hit the function timeout (300 s) in the round with the machine loaded; **rerun in isolation it passed (54/54, 0 reports)**. It was load.
* `attrjob`: the **first** failure is `aBigFolderDoesNotFreezeTheEventLoopAndEndsInAReport: maxGap < 500` (the event loop stopped 883 ms in the first round, 694 ms in the isolated rerun with load ≈ 6, limit 500 ms: ASan makes the scan of 20,000 items ~3× slower). The following 10 failures are a **consequence** (the previous test's progress box is still open: "20101 de 20101 itens" (20101 of 20101 items) where "3021" was expected). It passes without ASan (gate). Zero sanitizer reports. Classification: latency limit under ASan, not a bug; the test was not weakened.

## W28 gaps
* GUI tests under ASan/UBSan depend on low load; `attrjob` and the `explorer-chrome` animation are not deterministic under ASan with the shared machine.
* The ASan build has to be fully rebuilt after rebuilding the libfm overlay (`-isystem` headers are not tracked by ninja).
* TSan is still not run; the w26 shutdown at 10–15 min is still not reproduced.

## URGENT

**No crash, data loss or real race was found.** In particular, the guided session did **Shift+Delete on 45 files and cancelled** (the box "Excluir Vários Arquivos… 45 itens?" (Delete Multiple Files… 45 items?) appeared; Escape): **the 45 files stayed in the folder** (checked on disk at the end of the step). The most serious finding is F1 below (real UB with a read outside the vector, harmless today but it triggers ASan and aborts almost every GUI test in the sanitized build).

TSan was **not run**: it would need a third full build (≈20 min at `-j2`) and the SDK's precompiled Qt 6.8 is not instrumented for TSan (false positives in every `QObject`); no time/value to filter. It stays as a gap. The candidate areas for races (the thumbnail `QThreadPool` threads with `BlockingQueuedConnection`, `ExplorerGioHomeSource` with `pthread_create` and watchdog, `ExplorerFreeSpace`, `StartupGuard`) deserve manual review — there was no symptom in 4 ASan rounds + 15 workload rounds.

## Findings in the project code

### F1 — `sortActions[-1]`: **stack-buffer-overflow** (ASan) in `MainWindow::updateViewMenuForCurrentPage` — **medium** severity (UB; 8 B read before a stack array)
* **Where**: `pcmanfm/mainwindow.cpp:1882` (`auto action = sortActions[tabPage->sortColumn()];`, array `QAction* sortActions[8]` on the stack, line 1868). Stack: `addTabWithPage` (`mainwindow.cpp`) → `QTabBar::insertTab` → `currentChanged` → `onTabBarCurrentChanged` (`:1748`) → `updateUIForCurrentPage` (`:1983`) → `updateViewMenuForCurrentPage` (`:1882`).
* **Cause**: `sortColumn()` is **-1** (`0xFFFFFFFF` as `ColumnId`) during tab creation. The origin is `TabPage::saveFolderSorting()` (`tabpage.cpp:1321`): `folderSettings_.setSortColumn(static_cast<ColumnId>(proxyModel_->sortColumn()))`, and the `QSortFilterProxyModel` returns **-1** while it has not been sorted yet; the `sortFilterChanged` lambda (`tabpage.cpp:135-139`) is already fired in `addFilter` in the constructor (`tabpage.cpp:166`, `changingDir_` still false). UBSan itself reports the value at `pcmanfm/settings.h:79` ("load of value 4294967295, which is not a valid value for type 'ColumnId'"; 25× in the 31 tests, 1× in the session).
* **Effect in the real app**: index -1 reads 8 garbage bytes from the stack, `actions.contains(action)` is false and it falls into the branch that unchecks the menu's checks — **harmless today**, but it depends on the stack contents (it could coincide with a pointer and check the wrong item) and **aborts the process under ASan** (the ASan app also goes through this path when creating the first tab; that is why `mainwindow.cpp` was compiled without ASan in the guided session — see the method note). Also `lastSortColumn_` (`tabpage.cpp:1334`) receives -1 and the user's first sort is treated as "changed" and saved (`:1334-1337`) — a side effect of writing one extra entry per folder; confirm with a test.
* **Impact on the tests**: 7 of the 26 tests in the ASan subset are **aborted** at this point (`explorer-ui`, `explorer-theme-pref`, `explorer-w24int`, `bars-fluent-dpr1`, `explorer-home`, `startup-block`, `w19int`; 7 of the 8 ASan reports). **It is not Release nor load**. Other tests go through the same path without aborting (the result depends on the stack layout), so the real app executes it **at every tab creation**.
* **How to fix (not done)**: clamp in `saveFolderSorting` (`if(col >= 0)`) and in `updateViewMenuForCurrentPage` (`if(col >= 0 && col < 8)`). **Test**: a QTest that creates a `TabPage` and asserts `sortColumn() >= 0`; the CI's own ASan build would catch the regression.

### F2 — `eventFilter` called with the child view **being destroyed** (UBSan, `-fsanitize=vptr`) — **low-medium** severity (lifetime UB)
* **Where**: `pcmanfm/view.cpp:251, 276, 317, 321` and `pcmanfm/tabpage.cpp:259` ("member call on address … which does not point to an object of type 'QAbstractScrollArea' / object is of type 'QWidget'"). Stack: `explorerApplyViewMode` (`explorercontent.cpp:998`) → `TabPage::setExplorerViewMode` (`tabpage.cpp:1191`) → `TabPage::setViewMode` (`:1245`) → `View::setViewMode` (`view.cpp:189`) → the old `child` is destroyed and the final events (`ChildRemoved`, `Hide`, …) reach `View::eventFilter`/`TabPage::eventFilter`, which call `childView()->viewport()` on an object whose `QAbstractScrollArea` part has already been destroyed (the vptr is already `QWidget`'s).
* **Effect**: it works today because `viewport()` only reads `d_ptr`, but it is a use after partial destruction; it may break with another compiler/Qt. It happens **at every view-mode switch** (Ctrl+Shift+1–4), 7× in the test set.
* **Suggested fix**: `removeEventFilter` on the old `child`/`viewport` **before** `deleteLater()/delete`, and keep the `QPointer` of `childView()` (`qobject_cast` instead of `static_cast`). **Test**: `explorer-content`/`explorer-large-icons` already switch modes; just run them in the ASan build.

### F3 — `QPointer<QDialog>` converted from an object being destroyed (UBSan) — **low** severity
* **Where**: `include/QtCore/qpointer.h:75` called from `ExplorerDialogChrome::eventFilter` (`pcmanfm/explorerdialogchrome.cpp:312`), during `ExplorerTransferDialog::~ExplorerTransferDialog` (`explorertransferdialog.cpp:264`) and, in the guided session, when closing **Preferences** (`explorerdialogskin.cpp:518`). Same pattern as F2 (`dialog_` is a `QPointer<QDialog>` and the filter still receives the dialog's events in the destructor).
* **Suggested fix**: `removeEventFilter(this)` in the chrome's destructor (or in the 1st line of the dialog's destructor).

### F4 — `Application::styleHint` does `static_cast<Application*>(qApp)` (UBSan) — **informative** severity (tests only)
* `pcmanfm/application.cpp:88`: the tests create a plain `QApplication`, and the `static_cast` to `Application*` is invalid there ("object is of type 'QApplication'"). In the real app it is valid. It only shows up in the test binaries (`attrjob`); change to `qobject_cast`/a check if a clean ASan build is wanted.

### F5 — Leaks (LSan, end of the guided session: 3,030 bytes in 58 allocations; 17 blocks) — **low** severity
All small and unique per run (3 KB in total):
* `Fm::PathEditJob::runJob()` — `libfm-qt-src/src/pathedit.cpp:37` (4 blocks): the `GFileEnumerator`/list of the **address field's autocomplete** job when the app exits with a job in progress (upstream libfm-qt code).
* `Fm::PlacesModelMountItem::update()` — `placesmodelitem.cpp:177` (`g_strdup`, 12+4+4 objects in the tests; 1 in the session): the side pane's mount item allocates strings that it never frees when replaced; code from the overlay's **patch 0004 (places-trash-async)** or upstream — check whether the string is freed in `update()` before the next `g_strdup`. It grows **only with mounts/unmounts** (a few bytes per event).
* `Fm::LibFmQtData::LibFmQtData()` — `libfmqt.cpp:71`: upstream singleton, destroyed at the end (LSan false positive).
* Entries attributed to `View::eventFilter`/`TabPage::eventFilter`/`explorerdialogskin.cpp:518` in the leak lists are **allocations of UBSan's own report** (demangle symbol), not the project's.

### F6 — ASan false positives with system libraries (not the project's)
`strndup` in `libxkbcommon-x11` (`xkb_x11_keymap_new_from_device`) and `strchr` in `libxcb-cursor` (`xcb_cursor_load_cursor`) report `heap-buffer-overflow` when reading X server strings without a NUL (ASan interceptors). The script uses `intercept_strchr=0:intercept_strndup=0:intercept_strlen=0:intercept_strstr=0`. In `QXcbIntegration` this brought the ASan app down before the window opened.

## Coverage and results of the battery

**Release (28 GUI tests): 28/28 pass.** Detail in `baseline.md` §5.1.

**ASan+UBSan+LSan — two rounds of the same GUI subset (`ctest-asan-run1.log`/`ctest-asan/` with LSan on: 31 tests; `ctest-asan-noleak/` with `detect_leaks=0`: 26 tests, machine with load 4–8)**. Note: the ASan/LSan reports go to the `ubsan.<pid>`/`lsan.<pid>` files of the `log_path`, **not** to `ctest.log` (the sanitizers' runtime shares the report file); the table below read those files.

| result (without LSan, 26 tests) | tests | cause |
|---|---|---|
| **Pass (13)** | `explorer-hover` (136 s), `explorer-large-icons`, `explorer-view-persist`, `explorer-addressbar`, `explorer-ctxmenu`, `explorer-computer`, `windows-theme`, `explorer-properties`, `explorer-details-dpr-1`, `explorer-p8int-dpr-1`, `delpaths-dpr-1`, `neterrors-dpr-1`, `explorer-transferdlg` | — (the 12 without `hover` show up as `Failed` in the round **with** LSan only because LSan returns exit≠0 for small leaks at the end of the process: F5) |
| **Aborted by ASan in F1 (7)** | `explorer-ui`, `explorer-theme-pref`, `explorer-w24int`, `bars-fluent-dpr1`, `explorer-home`, `startup-block`, `w19int` | `AddressSanitizer: stack-buffer-overflow … mainwindow.cpp:1882` (7 of 8 reports) |
| **Heap-use-after-free (1)** | `rename-dpr-1` (`RenameTest::invalidCharactersAreRefusedWithTheBalloon`) | **F7** below |
| **Timeout from ASan slowness (4)** | `nav-ui` (120 s), `explorer-chrome` (120 s), `explorer-folder-options` (45 s), `msgbox-dpr-1` (180 s) | ASan 5–10× slower; each has 42–55 `PASS` before the cutoff. In Release they finish in 3–72 s. **Not a code failure.** |
| **Assertion failure under ASan, passes in isolation (1)** | `fileprompts-dpr-1`: `aFileSwappedForAnotherBetweenTheSimAndTheEndIsNotDeletedAndTheUserIsTold` (`tst_fileprompts.cpp:1106`, `'told' returned FALSE`) | **timing-flaky**: passes 3/3 alone and the whole binary passes 38/38 (44 s, load 3.7); it failed only in ctest with the machine loaded. A data-safety test (a file swapped between the simulation and the end is not deleted): worth **running in a loop in CI under load** to prove it is not a real window. |
| (`attrjob`, 1st round only) | `attrjob` | 21/21 pass under ASan in 6 s with the machine free; in the 1st round (load 8–14) it gave 11 `FAIL!` in 143 s: **load/timing**, not a bug |

Objective answer to the two questions: **`explorer-w24int` failed because ASan found F1** (confirmed by running the binary directly: `stack-buffer-overflow`; not Release nor load); **`explorer-folder-options` failed on timing** (45 s in ASan under load) and, in the 1st Release round, because I killed `ctest` (SIGKILL when cleaning up processes): rerun, it passed in 3.0 s.

### F7 — `heap-use-after-free` in the `rename` test (`invalidCharactersAreRefusedWithTheBalloon`) — **low-medium** severity
* `READ of size 8` in the test itself (`tests/rename/tst_rename.cpp`, test function) of a `NameBalloon` **freed** by `ExplorerRename::NameBalloon::~NameBalloon()` (`pcmanfm/explorerrenameprompts.cpp:552`, the destructor has a `QTimer timer_` with `QWidget::hide` at line 548) and **allocated** in `ExplorerRename::EditorFilter::refuse()` (`explorerrenameprompts.cpp:1052`, called from `EditorFilter::eventFilter`, `:1179`). The test keeps a raw pointer to the balloon and reads it after the balloon was destroyed (the balloon disappears by itself through a timer/`deleteLater`). **Probably a test bug**, but it indicates unclear ownership of the balloon (a `QPointer` would solve it). In the real app, the balloon belongs to the `EditorFilter`; confirm that `refuse()` does not keep a raw pointer after the `delete`.

**Guided session (`asan_session.py`, private Xephyr, `.state/p8/w26-perf/asan-session/`, screenshots of each dialog)**: open; navigate 10 folders; back ×3 + up; Icons/Thumbnails/Compact/Details; sort by type; **Preferences (Ctrl+,) opens and closes**; **Shift+Delete on 45 items + cancel (nothing deleted)**; open/close 4 tabs; select all; drag a file to the folder `Alfa`; context menu; Properties; This PC, Trash, Network, Home; 2,000 images with thumbnails; quit with Alt+F4. **Zero ASan errors** (no heap/stack/use-after-free in the app, with F1 neutralized by compiling only `mainwindow.cpp` without `-fsanitize=address`; see note), 8 UBSan sites (F1–F4) and the leaks of F5. *Session gaps*: the "Folder Options" and "About" steps (pop-up menus) **did not open** through the script (the XTEST click on the `…` button/top menu did not open the pop-up in this build; verified in the screenshots) — the Folder Options code is covered by the `explorer-folder-options` test (passes in Release; in ASan it timed out); `explorer-about` was not included in this round.

> Method note: for the guided session to get past F1, `mainwindow.cpp.o` was recompiled **without** `-fsanitize=address` (only in the `build-asan` test build, object outside ninja; not production code). Backup of the original object in the scratch (removed at the end).

## Debugging gaps
* **Shutdown at 10–15 min of idleness**: the app (installed Debug, private Xephyr) exited with `aboutToQuit` between the 10 min point and the 15 min point of the 30-min round; RSS stable at 84 MB until the 10th minute. Not reproduced nor explained (only one round; no `strace` on). Repeat with `strace -f -e trace=signals` to see who sent the SIGTERM.
* TSan not run (above). * The guided session's Folder Options/About steps did not open (pop-up menus). * The ASan set would have to be repeated after fixing F1 to see the following tests (28 aborted/timed out early): it is recommended to run the 28 again with F1 fixed and `ASAN_OPTIONS=detect_leaks=1`, with no other agents running, to close F2–F5.
