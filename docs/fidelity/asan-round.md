# ASan + UBSan round (w40-asan)

User request: "run a round of tests for debugging and fix whatever needs fixing". This round built the app and the tests with
**AddressSanitizer + UBSan** (GCC 13, `-fsanitize=address,undefined -fno-omit-frame-pointer`, Debug, Fluent theme) and ran, one at a time, the
CTest entries that exercise memory, threads and object lifetime the most. It **does not prove the absence of defects**: it shows what
these tests reached, on this machine (coverage in the "What ran" section).

## How to repeat

```
tools/asan/build.sh                      # configures (if needed) and builds .state/build-asan with nice -j3
tools/asan/run.sh <out> <test>...     # one test at a time, one private session (HOME/XDG/TMPDIR, own dbus, offscreen)
tools/asan/summarize.py <out> [--all]  # classifies each finding: APP (app stack) or LIB (third party)
tools/asan/leaks.py '<out>/*san.*'     # compact list of leak stacks
tools/asan/exec.sh <binary> [slot]      # one binary/slot, with the same options
```

* The flags go in only through the configuration (`tools/asan/configure.sh`): no `CMakeLists.txt` was changed.
* The libfm-qt overlay is **not** instrumented; only the libasan runtime (loaded by the executables) covers it.
* `ASAN_OPTIONS=detect_leaks=1:abort_on_error=0:halt_on_error=0:detect_stack_use_after_return=1:log_path=<dir>/<test>.san`,
  `UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=0`, `LSAN_OPTIONS=suppressions=tools/asan/lsan.supp`.
* **GCC ignores `log_path` for UBSan**: its reports go to the test's stderr. That is why `run.sh` uses `ctest -V`; the first
  batch (without `-V`) showed nothing from UBSan in the tests that passed, and everything was run again (round "F" below).
* `ctest --timeout` does not override a test's `TIMEOUT` property: `tools/asan/scale-ctest-timeouts.py` multiplies by 4 the
  `TIMEOUT` **in the generated `CTestTestfile.cmake` files of the ASan tree** (never in the `CMakeLists`).
* Under ASan, GCC only continues after a UBSan error; an ASan error (use after free) ends the process: each one shows up as
  `rc=8` with the full report.

## Findings and fixes

| # | Category | Where | Cause | Fix (SHA) |
|---|---|---|---|---|
| 1 | **heap-use-after-free** (app) | `ExplorerRename::EditorFilter::commit()`, `pcmanfm/explorerrenameprompts.cpp:1129` (`tst_rename`, `aBatchThatFailsHalfWayTellsTheUserWhichItemsWereNotRenamed`) | the filter is a child of the editor; `commit()` set `busy_ = false` after `commitRenameMany()`/`commitRename()` and only then asked whether the editor still existed. The editor (and the filter) were freed inside the box/the task (the list reloaded): a write to freed memory. Free stack: `~EditorFilter` ← `QObjectPrivate::deleteChildren()` | the check now comes before `busy_ = false`, at both points (`434195fd`). The same slot, green under ASan, is the regression test: the error only shows up with ASan |
| 2 | **leak** (app) | `ExplorerFileDialog::Shield` (`pcmanfm/explorerfiledialog.cpp:113/423`) | it received the dialog as an argument but **not as the parent `QObject`**, and nobody deleted it: one object per opening of "Abrir/Salvar como" (Open/Save as) (also the app's callers: `ExplorerMenuEditor`, `DesktopEntryDialog`, the "Abrir com" (Open with) chooser) | `Shield(QObject(dialog), …)` (`5d3847db`); new slot `TstFileDialog::theInputShieldIsOwnedByTheDialogAndDiesWithIt` (red before: the shield is not a child of the dialog; green after) |
| 3 | **UB (vptr)** (app) | `Skin::eventFilter`, `pcmanfm/explorerdialogskin.cpp:544` (`downcast of address … which does not point to an object of type 'QDialog'`; seen in tst_content, tst_filedialog, tst_dialogskin, tst_w12int, tst_dialogs, tst_portalprefs, tst_fileprompts, tst_ctxmenu) | `~QWidget` keeps sending events (the layout's `ChildRemoved`, events of the children) through the filter after `~QDialog` has finished; the `QPointer<QDialog>` is not null yet and the conversion to `QDialog*` is a downcast of a plain `QWidget` | the filter keeps a second `QPointer<QObject>` and only converts with `qobject_cast` (virtual, false after `~QDialog`) (`2dbf4b79`). No visible effect; the report disappeared from all the tests |
| 4 | **UB (vptr)** (app) | `ShadowController::eventFilter`, `pcmanfm/explorercontextmenu.cpp:477` (`downcast … 'QMenu'`, tst_transient) | same mechanism: `Hide` from the menu's `~QWidget` after `~QMenu` | comparison as `QObject*` and `qobject_cast` only for Show/Move/Resize (`ccd4bfca`); `tst_transient` and `tst_ctxmenu` clean afterwards |
| 5 | **stack use after return** (test) | `tst_explorerchrome.cpp` `commandButtonHoverIsClearedAfterAModalDialogOpenedFromItsMenu` | `QTimer::singleShot(0, …, [&] …)` read `onItem`, a local of the timer's lambda, after it had returned (ASan: `stack-use-after-return` in `QPoint operator-`) | captures `onItem` by value (`8e9966ff`) |
| 6 | **leak** (test) | `tests/home/tst_homefilter.cpp` | `new FakeSource` handed to `ExplorerHomePage`, which only observes it (QPointer) | `std::unique_ptr` (`da5e716a`) |

Where possible, each fix was proven: #1 and #5 by the test itself under ASan (red → green); #2 by a new test that
fails without the fix; #3/#4 by the absence of the report in the tests that produced it.

## False positives and items that are **not** the app's (no "fix")

* **libfm-qt / GLib / gvfs leaks** (suppressed in `tools/asan/lsan.supp`, each entry with the stack that justifies it):
  `Fm::PlacesModelMountItem::update` (`g_strdup` without `g_free`, `placesmodelitem.cpp:177`), `Fm::changeFileName`
  (`utilities.cpp:162`), `Fm::PathEditJob::runJob` (`pathedit.cpp:37`), `_fm_search_vfile_new`, `g_file_info_get_deletion_date`
  (the returned `GDateTime` is never freed), the `libgvfsdbus.so`/`libgvfscommon.so` modules (GDBus proxies created in
  `g_vfs_get_default()` and in the signal handlers), and the **empty `Fm::DirTreeModel::~DirTreeModel() {}`** (`dirtreemodel.cpp:34`): the
  roots created by `addRoot()` are never deleted and take every `DirTreeModelItem` with them.
* **Noise from UBSan itself**: `__sanitizer::Symbolizer::Demangle` leaves 8 bytes per report (suppressed).
* **nav-ui residue** (≈200 KB, *indirect* leak): the stacks only have frames from libfm (`DirTreeModelItem`), GIO and generic Qt
  (`QArrayData::allocate`, `QObjectPrivate::connectImpl`, `g_array_insert_vals`); since no stack goes through `pcmanfm/`, it was **not**
  treated as an app finding, and `QArrayData`/`connectImpl` were not suppressed (too broad).
* **`ExplorerDnd::Session::ensureOverlay()`** (`pcmanfm/explorerdragdrop.cpp:471`, 576 + 104 bytes, indirect, only in tst_nav): the
  drag overlay is a top-level `QWidget` created once per process and kept until the end; `~QApplication` only calls
  `destroy()` on the windows, not `delete`. Constant cost, does not grow: **not fixed**.
* **Latency failures under ASan (none reported by the sanitizer)**: `explorer-dnd`/`explorer-dnd-dpr-2`
  (`aHugeDropIsAnalysedInLinearTimeAndOnce`: 204–256 ms against 100 ms; `aHugeDragMoveOnTheViewCostsLessThan100Ms`), `nav-trash-live`
  (the private dbus's `gvfsd-trash` does not answer in time: SKIP "no trash:///" and a failure of `Lixeira`; it passed in the 1st batch, failed 2× afterwards), `fd-parts` (the editor's 5 s `QTRY`), `explorer-content` (`renameEditorSelection(dotfile)`,
  `visualViewChoiceResyncsAfterFolderRemoval`) and `explorer-chrome` (`final title offset` 25 and 5 against ≤ 3: animation sampling) fail intermittently with the
  machine at load 15–30 and the code 2–3× slower; they passed in another run (table). The limit was **not** relaxed.
* The error `Cannot initialize inotify: Too many open files` from the private dbus shows up when the user's limit (128) fills up with several
  daemons from other sessions; it is not the app's.

## What ran

Two batches: (1) the first (lots A/B/C, without `-V`) found #1, #2, #3, #5 and #6; (2) the final batch "F" (`ctest -V`, ASan tree rebuilt with the
fixes, suppressions active) repeated **all** the entries below and showed the full UBSan output (it found #4). The "F" column is the result of the
final batch; "G" is the isolated repetition of those that failed on latency.

Legend: **clean** = 0 ASan/LSan reports from the app and 0 `runtime error` lines; **finding** = discovered and fixed in this round;
**latency** = timing assertion failure with no sanitizer report (see above); **third party** = only libfm/GIO/Qt stacks.

| test | F (final batch) | s | G (isolated) | note |
|---|---|---|---|---|
| `commandbar-model` | clean | 0s | — |  |
| `explorer-props-lifetime-with` | clean | 3s | — |  |
| `explorer-props-lifetime-control` | clean | 1s | — |  |
| `attrjob` | clean | 10s | — |  |
| `explorer-transferdlg` | clean | 8s | — |  |
| `commandbar-window` | clean | 37s | — |  |
| `commandbar-eject` | clean | 17s | — |  |
| `imageactions-rotate` | clean | 1s | — |  |
| `imageactions-wallpaper` | clean | 10s | — |  |
| `fileprompts-dpr-1` | clean | 47s | — |  |
| `imageactions-window` | clean | 23s | — |  |
| `nav-ui` | third party | 100s | — | third parties: libfm DirTreeModel (indirect, ≈200 KB) + DnD overlay (singleton, not fixed) |
| `msgbox-dpr-1` | clean | 27s | — |  |
| `neterrors-dpr-1` | clean | 6s | — |  |
| `explorer-computer` | clean | 4s | — |  |
| `delpaths-dpr-1` | clean | 36s | — |  |
| `explorer-home` | clean | 11s | — |  |
| `explorer-home-filter` | clean (after fix) | 4s | — | finding #6 (test leak) |
| `explorer-navmenu` | clean | 19s | — |  |
| `rename-dpr-1` | clean (after fix) | 24s | — | finding #1 (heap-use-after-free), fixed |
| `explorer-ctxmenu` | clean | 16s | clean | UB #3 seen in the 1st batch |
| `statusinfo-dpr1` | clean | 17s | — |  |
| `statusinfo-shadow-dpr1` | clean | 4s | — |  |
| `startup-block` | clean | 11s | — |  |
| `nav-trash-live` | latency | 87s | rc=8 ub=0 | latency (Trash in 2 s) under load |
| `dialogskin-dpr-1` | clean (after fix) | 18s | — | findings #2/#3 (shield leak; downcast UB) |
| `libfm-foldermodel-index` | clean | 21s | — |  |
| `w12int-dpr-1` | clean | 1s | — |  |
| `w13int-dpr-1` | clean | 1s | — |  |
| `dialogs-dpr-1` | clean | 22s | — |  |
| `explorer-ui` | clean | 47s | — |  |
| `explorer-properties` | clean | 8s | — |  |
| `dialogtheme-dpr-1` | clean (after fix) | 79s | — | findings #2/#3 |
| `cosm-dates` | clean | 0s | — |  |
| `cosm-menu` | clean | 3s | — |  |
| `cosm-props-dpr1-font1` | clean | 1s | — |  |
| `legacy-migration` | clean | 1s | — |  |
| `langprefs-dpr-1` | clean | 19s | — |  |
| `boot-zone` | clean | 3s | — |  |
| `boot-language` | clean | 13s | — |  |
| `portalprefs-dpr-1` | clean | 81s | — |  |
| `fd-core` | clean | 4s | — |  |
| `fd-cli` | clean | 1s | — |  |
| `fd-memory` | clean | 1s | — |  |
| `explorer-content` | latency | 87s | clean | UB #3; sporadic latency (renameEditorSelection, resync after removal) |
| `filedialog-api` | clean (after fix) | 17s | — | finding #2 (shield leak) + #3; new shield slot |
| `explorer-widths-persist` | clean | 34s | — |  |
| `explorer-addressbar` | clean | 16s | — |  |
| `fd-parts` | latency | 38s | clean | latency (the editor's 5 s QTRY) under load |
| `fd-footer` | clean | 6s | — |  |
| `explorer-details-dpr-1` | clean | 30s | — |  |
| `explorer-chrome` | clean (after fix) | 80s | rc=8 ub=0 | finding #5 (stack-use-after-return in the test); sporadic latency ("title offset") |
| `explorer-p8int-dpr-1` | clean | 12s | — |  |
| `filedialog-look` | clean | 32s | — |  |
| `explorer-dnd` | latency | 17s | rc=8 ub=0 | latency (>100 ms) under ASan |
| `explorer-windowshape-dpr-1` | clean | 16s | — |  |
| `filedialog-dpr-1` | clean | 38s | — |  |
| `filedialog-smallscreen` | clean | 2s | — |  |
| `fd-callers` | clean (after fix) | 5s | — | finding #2 (the app's real callers) |
| `transient-dpr1` | finding (UB) | 36s | clean | finding #4 (vptr UB in the menu) |
| `explorer-hover` | clean | 80s | — |  |
| `explorer-large-icons` | clean | 11s | — |  |
| `bars-fluent-dpr1` | clean | 50s | — |  |
| `menu-config-editor` | clean | 6s | — |  |
| `explorer-view-persist` | clean | 19s | — |  |
| `menu-config-integration` | clean | 21s | — |  |
| `explorer-folder-options` | clean | 19s | — |  |
| `fd-icons` | clean | 123s | — |  |
| `delpaths-dpr-2` | clean | 43s | — |  |
| `portal-optin` | clean | 5s | — |  |
| `portal-system-files` | clean | 3s | — |  |
| `statusinfo-dpr2` | clean | 21s | — |  |
| `explorer-w28perf` | clean | 81s | — |  |
| `rename-dpr-2` | clean | 34s | — |  |
| `explorer-dnd-dpr-2` | latency | 27s | — | latency (>100 ms) under ASan |
| `explorer-w24int` | clean | 38s | — |  |
| `portal-session` | clean | 88s | — |  |
| `explorer-w27int` | clean | 15s | — |  |
| `w19int` | clean | 14s | — |  |
| `w17int` | clean | 1s | — |  |
| `explorer-hover-fluent-dpr-2` | clean | 65s | — |  |
| `portal-profile` | clean | 58s | — |  |
| `portal-elevation-contract` | clean | 2s | — |  |
| `explorer-large-icons-dpr-2` | clean | 11s | — |  |
| `commandbar-window-dpr2` | clean | 35s | — |  |
| `fd-cli-remember` | clean | 79s | — |  |
| `explorer-w28perf-dpr-2` | clean | 88s | — |  |

### Requests that did **not** run, and why

* `textfit-*` / `-font1.2` / `-font1.5` / `dpr-1.5` variants of the `rename-*`, `dialogskin-*`, `dialogtheme-*`, `langprefs-*`, `filedialog-*`,
  `cosm-props-*`, `explorer-hover*`, `explorer-large-icons*`, `explorer-dnd*`, `explorer-w28perf*`, `commandbar-window*`, `delpaths-*` families: they run the same
  code with another scale/font; only `dpr-1` (and `dpr-2` in six families) was repeated under ASan for lack of time (120 min limit,
  machine at load 15–30). They were **not** verified.
* `portal-mutation-*`, `fd-memory-mutation-*` (mutation of the test code, not new code), `fd-cli-xephyr` and `chooser-dismiss-xephyr`
  (they need Xephyr/a real `DISPLAY`; rule of this round: GUI only offscreen), `startup-block-real-fuse` (needs `unshare`/FUSE).
* `explorer-w27int`, `w19int`, `w17int`, `explorer-w24int`: they ran (table), but `w17int` finishes in 1 s and `w19int` in 20 s under ASan:
  the coverage of those two is shallow.
* The **normal** build (Fluent Debug without a sanitizer) was **not** run in this worktree; the fixes were validated only by the ASan+UBSan
  tree. The coordinator must rebuild the normal build and run the gate.
* The user's real app, the real HOME, the real Trash, the real dbus and the external drive were not used: each test ran in a private session
  (own `HOME/XDG_*/TMPDIR`, `dbus-run-session`, `QT_QPA_PLATFORM=offscreen`).

## Suppressions (`tools/asan/lsan.supp`)

Only proven third-party leaks, plus the sanitizer's own noise. Each entry in the file carries the stack that justifies it. Nothing
under `pcmanfm/`, `portal/` or `tests/` is suppressed, and no generic Qt/GLib pattern (`g_malloc`, `QObject::QObject`, `QArrayData`) was used.
