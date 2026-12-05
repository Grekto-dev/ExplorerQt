# Wave 19 integration (`phase8/w19-int`)

Base `phase8/w18-fix` (`6036bc8`, installed). `--no-ff` merges, in this order: `w19-trash` (bad2d7f), `w19-home` (d9a7bcd), `w19-chrome` (865c894), `w19-dialogs` (f66a291).

## Conflicts
**No text conflicts** in the four merges (`ort` strategy; `en_catalog.py`, `pcmanfm-qt_en*.ts`, `pcmanfm/CMakeLists.txt`, `tests/CMakeLists.txt`, `application.*`, `mainwindow.cpp`, `tabpage.cpp`,
`explorerstyle_nav.cpp` merged on their own; both CMake lists were kept). `en_catalog.py` passes `py_compile`, the `.ts` files pass `xmllint`, no conflict markers. The conflicts were **semantic**:

| # | Clash | Resolution | Test (`tests/w19int`, `tests/startup`) |
|---|---|---|---|
| a | `ExplorerHomeStore` (home) × disabled boxes/Clear buttons (dialogs) | the `showRecentFiles`/`showFrequentFolders` boxes are enabled and reflect the state; OK/Apply write, Cancel does not, Restore Defaults turns both on; `Limpar` (Clear) (always available, "Pendente" (Pending) until Apply/OK — Windows was not measured with an extra confirmation) also calls `clearHistory()`; the open page follows through the `changed` signal of the store | `privacyBoxesAreEnabledAndReflectTheStore`, `okAndApplyWriteCancelDoesNot`, `limparClearsTheHomeHistoryWhenConfirmedNotOnCancel`, `theOpenInicioPageFollowsThePrivacyBoxesAndLimpar` |
| b | tab/home icon × corner button | no overlap at 760 and 1280 px, light/dark; "+" opens Home 6x; scrolling brings the current tab into view; the corner menu opens with Preferences | `cornerButtonTabsAndPlusLiveTogetherWithInicio` |
| c | "···" menu on Home | **fixed**: "Fixar no Acesso rápido" (Pin to Quick access) appeared on Home with no selection (pinning `home:///`; harmless today because of `isNative`) and "Propriedades" (Properties) was enabled with no folder; now hidden/disabled (Windows: `w19-ref/3-botao-mais`) | `commandBarAndMoreButtonWorkOnTheInicioPage` |
| d | themed dialogs × open Home | body, live theme and "Abrir Preferências…" (Open Preferences…) follow the scheme with the page open | `dialogsFollowTheSchemeWithInicioOpen` |
| e | open < 1 s with `gvfsd-trash` stuck × Home | window with Home in 47–69 ms (6000-entry xbel, read in a thread). **Bug found**: the saved `home:///` tab went to libfm's `FileInfoJob`, which opened a modal error box (blocking startup) → `Launcher::launchPaths` opens `home:///` directly, preserving tab order | `aMainWindowWithInicioOpensWhileTheDaemonIsStuck`, `aSavedInicioTabIsRestoredWhileTheDaemonIsStuck`, `startup-block-real-fuse` |
| f | dark hover/pressed of the bar (`#323232`/`#3a3a3a`) × Windows | the VM crops show `#272727`/`#222222` on "Classificar" (Sort), "Visualizar" (View), "Mais" (More) and "Detalhes" (Details) (see `w19-chrome.md`): applied to **all** buttons | `darkCommandHoverAndPressedAreTheWindowsOnes` |

| g | `dialogtheme-dpr-{1,1.5,2}` (`keyboardFocusIsVisible`) in the 1st full CTest | the Privacy boxes, now enabled and **checked** by default, did not show keyboard focus: the ring was the accent-color border and the checked indicator is already filled with it. `ExplorerDialogSkin`: `QCheckBox::indicator:checked:focus` (and `indeterminate`) uses the text color on the border | `keyboardFocusIsVisible` (light/dark) |
| h | (found validating the installed app, Xephyr) corner button kept the hover color when the menu closed with the pointer away from it | the popup grabs the pointer and Qt never sends `Leave`: `underMouse()` stayed true. `TabMenuButton::watchMenu`: when the menu closes the real pointer position decides, and any pointer event on the button counts again | `cornerButtonLeavesHoverWhenTheMenuClosesAwayFromIt` (RED #a8c7fa/#004b74, GREEN) |
| i | (installed validation) Folder Options opened with its top-left corner at the center of the window and the bottom edge off a 1080 px screen: the constructor's `move()` used the size from before the layout (now `SetFixedSize`) | `setVisible`: centers on the window with the final size (again after the skin's frame) and clamps inside the screen | `folderOptionsIsCentredOnItsWindowAndInsideTheScreen` (RED: edge off screen) |

RED proven: with `explorerfolderoptions.cpp` from `w19-dialogs`, `explorerchrome.cpp` and tokens from before the integration, 6 of the 14 `tst_w19int` cases fail for the right reason; GREEN 14/14.

## libfm
Patch `0004-places-trash-async.patch` (w19-trash) changes libfm-qt: the gate uses the overlay `.state/libfm-overlay-prefix` (copy of `p8-w19-trash`'s overlay) and the installation carries the private patched `.so`.

## Gate (Phase 2)
1 flavor (Fluent), `nice -n 10 ninja -j3`, full CTest ONCE with `ctest-par.sh` in 3 fractions (203 tests, patched overlay `.state/libfm-overlay-prefix`): 200 passed, 3 failed (item g, real failure,
fixed); rerun in isolation after the fix: `explorer-folder-options`, `explorer-properties`, `msgbox-dpr-*`, `dialogskin-dpr-*`, `dialogtheme-dpr-*`, `dialogs-dpr-*`, `w19int` (15/15). `startup-block` and
`startup-block-real-fuse` (unresponsive FUSE in `unshare -Urm`) passed.

## Known gap (not fixed, predates the wave)
The command bar buttons with a menu (New, Sort, View, "···") keep the hover color when the menu closes with the pointer away (the popup grabs the pointer and Qt does not send `Leave`); only the corner button was fixed
(`TabMenuButton::watchMenu`). Measured in the installed app: "···" `#f6f6f6` with the pointer 800 px away, until the pointer passes over the button again.

# Wave 19 review fixes (`phase8/w20-fix`)

Base `e0bf15b` (installed). H1 (privacy tied to `ExplorerHomeStore`) and H2 (`home:///` tab in the Launcher) were already closed by the integrator and **confirmed** by test, not redone: H1 = `theOpenInicioPageFollowsThePrivacyBoxesAndLimpar` / `okAndApplyWriteCancelDoesNot` (`tests/w19int`); H2 = `aSavedInicioTabIsRestoredWhileTheDaemonIsStuck` (`tests/startup`). Both passed in the final state.

| Finding | Fix | Test (RED → GREEN) |
|---|---|---|
| **P0** installation depended on a worktree | libfm-qt6 stored in the binary the build's INSTALL path (`LIBFM_QT_DATA_DIR` → `p8-w19-trash/.state/libfm-overlay-prefix/share/libfm-qt6`) and read `terminals.list`, `archivers.list`, translations from it. Patch `0005-runtime-data-dir.patch`: the directory is resolved at run time from the loaded `.so` (`<dir of the .so>/../share/libfm-qt6`); the compiled fallback is `/usr/share/libfm-qt6`; overlay built with `-ffile-prefix-map` (no source/build/worktree paths); `portable_prefix.py` copies the data; `check-private-libfm-runtime.py` fails any embedded host path outside the package | `private-libfm-embedded-paths` (RED: the old `.so` embedded 133 host paths, 113 inside `p8-w19-trash/.state/overlay-source`), `libfm-data-dir` (a copy of the `.so` in another directory lists the terminals/archivers of ITS OWN copy) |
| **T1** slow saved tab vanished | `StartupGuard::unresponsiveNativePaths` also returns the handle of the `stat()` still in progress (`LateAnswer`); `Application` keeps the paths as pending (`pendingTabPaths()`), opens the tab in the most recent visible window when the `stat()` returns (and discards with `qWarning`, no error box, if the answer is "does not exist") and `MainWindow` writes them to `TabPaths` when the last window closes; with no window when it answers, they go back to `TabPaths`. Never a silent loss. A tab that never answers (dead mount) stays in the session for the next start | `aSlowSavedTabOpensWhenItAnswers`, `aSlowSavedTabStaysInTheSessionWhenTheWindowClosesFirst` |
| **H3** Home refresh | only refreshes with the page active (and on activation, once); 1 thread at a time (requests during the work become ONE extra run); an 8 s watchdog declares the thread stuck and at most 3 live; the work does not `stat()` recents on a remote mount (`/proc/self/mountinfo` read once in the thread) and has a 2 s budget (the rest is kept without verification, not discarded) | `aPageThatIsNotShownDoesNotReadTheListForEveryNavigation`, `requestsWhileAWorkerRunsAreCoalesced`, `remoteMountsAreNeverAskedAndTheStatBudgetStopsTheWork` |
| **H4** `home.conf` 0644 | file created with 0600 before `QSettings` (the atomic swap preserves it) and checked afterwards | `homeConfIsWrittenOwnerOnly` (umask 022, also an old 0644 file) |
| **D1** inert Preferences | `Application::preferences(page, owner)` with Preferences already open and no owner makes it a modal child of Folder Options (`setParent` + `ApplicationModal`) | `preferencesOpenedFromTheMenuStaysUsableFromTheOptions` (click and Esc respond) |
| **C1** Tab order | the corner button is the 1st stop of the chain (`setTabOrder(window, button)`, with a temporary focus policy on the window: Qt ignores `first` without a focus policy; reapplied after the 1st event cycle) | `tabStartsAtTheAdvancedButton` (now really asserts the 1st stop) |
| **H5** `file://etc/passwd` | only `file:///…` and `file://localhost/…` are local; a foreign host is discarded, without `stat()`; `file://localhost/x` becomes `/x` (Qt's `toLocalFile()` gave `//localhost/x`) | `aFileUriWithAForeignHostIsNotAKindOfLocalFile` |
| **H6** new tabs | "Abrir novas abas em: Início \| Esta pasta" (Open new tabs in: Home \| This folder) in Folder Options > General and in Preferences > Interface (`[Behavior] NewTabOpensHome`, default Home as in the measured Windows). Applies to `+`, Ctrl+T and double-click on the tab strip. **Alt+Home still opens Home** (fidelity decision) | `newTabOpensTheCurrentFolderWhenChosen`, `newTabChoiceIsInGeneralAndInPreferences` |

RED: each test above was seen failing with the fix off (`.state/w20-red.log` in the worktree: 11 failures for the right reason) and passing with it on.

## Known gaps (not fixed, recorded from the review)
- **T2** (libfm 0004): with `gvfsd-trash` stuck each `PlacesModel` waits 300 ms and holds 1 GIO pool thread until the window is destroyed.
- **T3**: cancelling the `supportTrash` probe at 1.5 s leaves the provisional value `true`; it only affects the visibility of `actionTrash` and of the "usar Lixeira" (use Trash) box (no delete path reads the value).
- **T4**: "remote" is the FS type in `/proc/self/mountinfo`; local FUSE counts as remote (safe side); a local path that is a link into an NFS is judged local.
- **T5**: when the Trash answer differs (Yes→No) all windows receive a full `updateFromSettings`.
- **H6 (rest)**: actions that assume a real folder on Home (paste, new folder, sort) were not guarded like those of This PC; Ctrl+V over `home:///` was not tested.
- **C2**: `kCommandGlyphScale` re-renders at every paint and is read from an app property (test seam); the chevron test uses a centroid, not pixel by pixel.
- **D2/D3**: `SH_DialogButtonLayout=WinLayout` applies to every `QDialogButtonBox`; `followApp` reacts to every `ApplicationPaletteChange` without coalescing.
- The installation still depends on `.deps/` (Qt 6.8.3, sysroot glib, via `RUNPATH`/`LD_LIBRARY_PATH` of `scripts/run.sh`): it is the repository's shared SDK, outside any worktree; only the portable prefix (`make-portable-prefix.sh`) dispenses with it.
- `scripts/fidelity/build-libfm-overlay.sh` ends with an error when linking the standalone test `tests/transfer` (`ExplorerFilePrompts::isTooLargeForTrash` undefined in `tst_explorertransfercontroller`): predates w20; the overlay is already installed before that step and CTest does not use that target.
