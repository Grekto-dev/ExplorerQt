# Status bar: centred item count and free space (phase 8, wave 5, item B)

User request (2026-11-25): «nas opções gerais, criar uma configuração checkbox para mostrar na barra inferior (texto horizontalmente centralizado na janela)
o número de itens e espaço livre naquela unidade» (in the general options, create a checkbox setting to show in the bottom bar (text horizontally centred in the window)
the number of items and the free space on that drive).

Implementation: `pcmanfm/statusbar.{h,cpp}` (`setCenteredInfo`, `setFreeSpace`, `updateCenter`), `pcmanfm/explorerfreespace.{h,cpp}` (threaded query),
`pcmanfm/explorerstyle_nav.cpp` (`explorerStatusCenteredText`), `pcmanfm/explorerfolderoptions.cpp` (the checkbox), `pcmanfm/settings.{h,cpp}`
(`Behavior/CenteredStatusInfo`, default **off**), `pcmanfm/mainwindow.cpp` (wiring). Tests: `tests/statusinfo/tst_statusinfo.cpp` (CTest `statusinfo-dpr{1,15,2}`),
`tests/options/tst_explorerfolderoptions.cpp` (`centeredStatusInfoCheckbox…`).

## The option
Preferences › User Interface (Folder Options until 0.4.1) › **«Mostrar o número de itens e o espaço livre na barra de status»** (Show the number of items and the free space in the status bar). When off (default) the bar is exactly what it was before (text on the left).
When on, the two texts on the left give way to **a single line**, centred in the middle of the **whole window** (the centre of the status bar, which has the width of the window;
not the centre of the space left between the other items). It applies live in all windows (Apply/OK) and is saved in the profile.

## Text (pt-BR, same size formatter `ExplorerDetails::formatSize`)
| Situation | Text |
|---|---|
| no selection | `9 itens, 52,5 GB livres` · `1 item, 52,5 GB livres` · `0 itens, 52,5 GB livres` |
| with selection | `2 itens selecionados (1,20 MB), 52,5 GB livres` · `1 item selecionado (90,0 KB), …` (the selection replaces the total count; the size goes in parentheses) |
| selection of folders only (no size) | `3 itens selecionados, 52,5 GB livres` |
| drive without capacity / virtual folder | only the count: `9 itens` (the space is omitted, never an invented «0 bytes livres») |

The size of the selected item stays what it is today (`explorerFormatSize`); the free space uses `ExplorerDetails::formatSize` (3 significant digits, truncated,
decimal comma, KB/MB/GB of 1024).

(Glosses for the pt-BR strings: itens = items, selecionados = selected, livres = free.)

## Free space
- **Never on the interface thread**: `ExplorerFreeSpace` queries on a **thread per query** (`QStorageInfo` for local paths, GIO
  `g_file_query_filesystem_info` with a 5 s watchdog for the others). Each response carries a **generation**: the slow response for the previous folder is discarded.
  A hung mount (unresponsive NFS/FUSE) no longer holds the windows (before: a 1-thread pool with no deadline): the query has a **5 s deadline** (also on the local branch; past the deadline
  the window stops showing the space of that drive), the stuck thread ends by itself when the system returns, **nothing new is queued while a query is in progress for the
  same path** (at most one new one on returning) and there are at most 8 threads in flight in the process. The query and its 5 s watchdog (remote query through GIO) use `pthread_create` with `PTHREAD_CREATE_DETACHED`, never `std::thread` (the library has no exceptions: a `std::thread` failure would abort the application exactly when the process limit is exhausted). If the watchdog cannot be created, the remote query is **not** made without a watchdog and the place answers «sem capacidade» (no capacity) with a warning (`theRemoteQueryWithoutAWatchdogThreadAnswersNoCapacityInsteadOfAborting`, which also checks that no watchdog is left behind). If the query thread fails (the user's process limit, memory), the query's slot is given back (the path does not stay «in progress» and the counter does not leak) and a warning is issued; on reaching the 8 threads in flight **one** warning per episode is also issued (the windows stay without free space until one returns). Tests: `aThreadThatCannotBeStartedGivesItsSlotBack` (`RLIMIT_NPROC` limit), `reachingTheWorkerLimitIsReported`. Tests: `aHungDriveDoesNotLeaveOtherWindowsWithoutFreeSpace`,
  `aHungQueryIsGivenUpOnAndNeverQueuedTwiceForTheSamePath`.
- **Hidden or minimized window: no query** (`MainWindow::syncFreeSpaceActivity`: active only with the option on and the window visible); when it reappears the response returns.
  Test `aHiddenWindowAsksNothing`.
- Updates **when changing folder/drive** (150 ms debounce since the last change: a quick series generates a single query), when the folder content changes
  (coalesced, at least 2 s between queries) and **periodically** every 15 s while the option is on. Off: no timer, no query.
- When changing folder the previous folder's value disappears until the new response arrives (the space of another drive is not shown).
- **No capacity** (`bytesTotal() ≤ 0`, e.g. `/proc`): omitted. **Virtual folders** (This PC, Trash, search, recent, network…): never queried.

## Layout
The central label is a free child of the bar (the `QStatusBar` layout does not centre on the whole), with the same 1 px elevation as the left-hand texts. Maximum width =
twice the smaller gap between the centre and the left margin/the **real reserve** of the mode buttons on the right (from the position of the reserved space to the edge of the bar, not just the width of the buttons: a right margin counts): it **never overlaps the buttons**. In addition the text is elided **in the middle**,
the tooltip carries the full text and the `textFitFullText` property declares it for the `tests/textfit` audit. The label width has the parity of the bar,
for the same number of pixels on each side.

## Pixel tests
`StatusInfoTest::centredOnTheWholeWindow`: window of 700/1104/1600 px × light/dark × DPR 1/1.5/2: the centre of the text ink in the real window capture differs from the
window centre by ≤ 1.5 logical px (bearing of the first/last glyph), the bar is centred on the window, the text does not touch the mode buttons.

Variant with the shadow margin of composited X11 (`EXPLORER_WINDOW_CHROME=translucent EXPLORER_WINDOW_SHADOW=1`, CTest `statusinfo-shadow-dpr1/2`): the measured centre is that of the **visible**
window (`ExplorerWindowShapeController::visibleFrame`), with the shadow margin demonstrably active. `aBarWithARightMarginKeepsTheElidedTextClearOfTheButtons`: with a right margin of
12/24 px the elided text stays ≥ 8 px before the buttons (before the fix, using the buttons' width, the label's edge reached 195 against the button at 196).

## «Almost white» divider in dark (capture of the real app, wave 9, D2): it is the reference's measurement
The capture of the installed app shows, in dark, a 1 px #f7f7f7 line after «15 itens» (in light it disappears into the white background). The VM reference has **exactly that**:
`.state/p5/visual-20261118/vm-dark-selected-full.png` (1440×900, 96 DPI): a 12 px #f7f7f7 column over the #1c1c1c bar at x=233 (after «14 itens») and at x=397 (after the selection size);
`.state/p5/annotated-20261119/guest-dark-closed-full.png`: the same column at x=233, with no selection. In light (A03/A14) it is the same #f7f7f7 over #ffffff. That is, the `statusSeparator` token
(#f7f7f7) is **measured in both themes**, not inferred, and the app already paints the same pixel as Windows. No color change: changing the value would move the app away from the reference.
Test `statusDividerIsTheMeasuredF7F7F7InBothSchemes` (`tests/nav/tst_nav.cpp`, runs in both flavors): light and dark, bar #ffffff/#1c1c1c, divider 1×12 #f7f7f7 with neighbours the color of the bar.
If the product prefers a discreet divider in dark, it is a deliberate choice against the reference (the value is in `kDark.statusSeparator`, `explorerstyle_nav.cpp`), to be decided by the coordinator.
