# Interactive selection proof — phase 2

## Linux/XTEST run (2026-10-31)

**Result:** the real reverse-rectangle gestures worked in details and in large icons; the three fixture items (`Nested`, `Notes.txt`, `Readme.txt`) stayed selected during and after the gesture. No production code change was needed. This verifies the existing native behavior of libfm-qt in this run; it does not establish Windows parity for gestures that were not observed.

### Environment and reproduction

- Worktree `phase2/selection`, executable built from this worktree at `.state/install/bin/explorerqt`, local Qt 6.8.3/libfm-qt 2.4.
- Isolated Xephyr `:12`, 1104×642, metacity; real XTEST input through `/usr/bin/python3` with the system's `python-xlib`. No event was sent to `:0`.
- Instance in an isolated D-Bus session, separate profile/config/cache/data under `.state/selection-proof/`.
- Isolated fixture: `Nested/Notes.txt`, `Notes.txt`, `Readme.txt`.
- Action: drag with the left button held from the empty spot `(950,500)` to `(181,171)` in details; then switch through **Visualizar → Visualização em ícones** (View → Icon view) and drag from the empty spot `(900,500)` to `(180,140)`. Held capture after ~0.9 s; another capture after releasing.
- Application run: `source .deps/env.sh`; `DISPLAY=:12 dbus-run-session -- .state/install/bin/explorerqt --profile selection-proof <fixture>` with `QT_QPA_PLATFORM=xcb`, `QT_STYLE_OVERRIDE=Fusion` and `XDG_*` pointing to the private directory. Xephyr and the WM must be started first.

### Evidence and measurement

Run artifacts (ignored by Git): `.state/selection-proof/` — `details-3-held.png`, `details-3-released.png`, `grid-held.png`, `grid-released.png`, `grid-before.png` and logs. The PNGs are real captures of the root of `:12`, decoded as BGRX; the fixture was created in this run.

- **Details:** the held capture shows the translucent rectangle and the three highlighted rows; the status bar shows “3 itens selecionados” (3 items selected). After releasing, the three stay selected and the bar keeps the count.
- **Large icons/grid:** the three labels appear highlighted inside the held rectangle; after releasing, the selection persists and the bar shows “3 itens selecionados”.
- **Windows reference** (`.state/fidelity/reference/phase2/20261031T0003-0300/interactions/05_details-drag-held.png`): RGB sample of the fill `(170,204,238)`; pixels of exactly that color occupy bbox `(354,326)–(1049,479)`. Blue border sampled `(0,120,212)` at the top. After releasing, the manifest reports `Nested`, `Notes.txt`, `Readme.txt` selected.
- **Windows reference grid** (`08_grid-drag-held.png`): same RGB fill `(170,204,238)`, segmented bbox `(354,301)–(849,519)`; three items selected according to the capture/manifest.
- **Linux details, held capture:** marquee fill outside the rows at `(233,240,245)`; bbox of the pixels of that color `(184,174)–(947,497)`. Outline sampled on the left edge `(193,210,224)`.
- **Linux grid, held capture:** fill `(233,240,245)`, bbox `(183,143)–(897,497)`. The selected rows and the status show 3 items.

Colors are RGB values actually sampled from PNGs, not intrinsic alpha: the capture does not contain the compositor's alpha layer from which to infer opacity. Bboxes are of exact fill pixels; border/selected-item pixels may not belong to the set. Resolutions, window size/position and the final points of the gestures differ from the VM; therefore the bboxes are not presented as a normalized geometry comparison nor as a parity tolerance. The directly comparable data here is the selection of three names in both modes; the observed colors are also recorded without any claim of equality.

### Limits

The observation was interactive: XTEST sent to the real app, held/released capture and selection state visible in the UI, including the real count in the bar. A test accessor that directly reads `selectedFiles()`/paths in memory was not included; names were checked visually in the captures and in the Windows manifest. There was no filesystem mutation by these gestures.

Not measured in this first reference: click/Ctrl/Shift, empty click, escape/cancellation, selection at the edges and drag-and-drop. This account is historical: the round below separately exercises the four cases already associated with the later reference, without widening the coverage of the first capture.

## Cycle 2: cleanup target and compositing (2026-11-12)

Base: `41e4c33ee009b6813535751e47b866226cead9e3`. New evidence, in this worktree: `.state/alpha-proof/cycle2/`. The full 70,728-byte/11-file diff was read (`review-ui-41e-full.diff`, SHA-256 `6db41ed320cbd07a31a9ba8f037adc796094c862c60b32178e58d5f2cea21a0e`), not the truncated artifact.

- Display: CLI, `DISPLAY` and `EXPLORER_XTEST_DISPLAY` must match before the WM and before each X11 open, including cleanup. PID/starttime, peer, ancestry and flock remain. Two tests without a real server intercept opens/input and went from RED (one improper open in each case) to GREEN (zero opens/injections). The native case also refuses `--session --display :19` under real ownership of `:20`, before creating `wm.log`.
- Alpha: only the local brush changed, to RGBA `(0,102,204,85)`, keeping the border `(0,120,212)`. It is a SourceOver model inferred from the PNGs, not an observed Windows API. On the grid reference, inclusive ROI `(374,398)–(704,417)`: 105 black pixels become `(0,34,68)`; the 6,620 pixels agree with the model within 1 level/channel. White becomes `(170,204,238)`.
- The regression in both modes paints black/white/colored markers through the real delegate: RED erased black with `(170,204,238)`; GREEN requires `(0,34,68)`, `(170,204,238)` and `(40,134,208)`, respectively. It checks the border, an unchanged outside point, the restoration of the markers/border after release and the selected names. Global opacity, palette, model, font, service, and proxy ownership/reuse did not change.
- N1: coverage of left DragMove → NoButton Drop, different URLs, single consumption, enter/leave, modifiers and right button passed without changing the implementation. The cross-device negative now only reads/stats `/proc/self/comm`, proving a different device; it does not do Drop/FileOperation over that path nor write to `/dev/shm`.

Incremental build with two jobs and a read-only SDK. The cache pointed to a removed CMake; reconfiguring the same directory fixed it, without rebuilding the prefix. `ldd.log` confirms libfm-qt in the private overlay of this worktree. `ctest-final.log`: 9/9 outside the heavy test, including the UI suite and the six wrapper tests.

`native-final/runner-result.json`: exit 0 in the four previous native cases and in `rubberBandCompositesOverContent`, in our own Xephyr `:20`. Held/released PNGs of details/grid were inspected: names/icons visible, rectangle absent after release. `selection-names.json` records the same two names held/released and compositing preserved over 153 dark pixels in details and 192 in grid. `pixel-proof.json` contains the analysis and hashes of the 19 PNGs; `analyze_pixels.py` allows reproducing it.

Limitations recorded, not hidden: two attempts (`native/` and the later repetition `native-complete/`) failed with zero items at the first native selection; `native-retry/` and the complete round `native-final/` passed. Perfect stability is not claimed; the cause of the intermittency was not demonstrated. The full CTest ended at 9/10 (`ctest-full.log`): the heavy test failed on the pause ACK timeouts; in isolation it failed again in `liveOperationPauseButtonWaitsForBackendAck` (`ctest-heavy-retry.log`). That subsystem was not changed and its failure was not attributed to a cause without proof. There is no independent approval or perfect parity.

The before/after desktop snapshots were identical. The historical baseline already diverged before (D-Bus owner, applets, MIME and default-manager metadata); the difference remained identical afterwards. No personal baseline/configuration was rewritten. No input was directed to `:0`, `:1` or the VM; the inherited display only hosted the Xephyr.

## Fixes from the S1/L1/L2/L3/N1 review (2026-10-31)

Fix worktree: `.state/worktrees/fix-ui-review`, base `785bc3b`. Evidence from this round is kept in that worktree's `.state/`, not in the historical `.state/selection-proof/`.

- L1: icon replacement in `initStyleOption`, after the Qt base. The regression actually paints a magenta `DecorationRole` with a known name and compares the image with the default painting using the expected SVG. It also checks preservation of the path role and of the model's icon, and the fallback for an unknown name. The sidebar aliases translate existing roles (Home, documents, downloads, media, computer, network, optical drive, trash), without creating paths, services, accounts or a OneDrive entry.
- L2: each child view reuses its single own style proxy, located among the direct children even when QSS wraps `style()`. Repetition, navigation and details/icons switching preserve that boundary; the global style stays alive and intact. The painting regression keeps separately checking the RGB fill `(170,204,238)` and the border `(0,120,212)`.
- S1: both wrappers converge on `run_selection_x11.py`; the display is configurable, default `:18`, with refusal of `:0`, `:1`, non-canonical variants, a busy display and a concurrent reservation. `flock` on a persistent file in the common TMPDIR is acquired before probing/initialization. The lock file is not removed, so as not to swap its inode. The runner requires its own live Xephyr, correct PID/starttime/parent, Xephyr executable, display in the cmdline and a matching UNIX peer `SO_PEERCRED` before the WM/input. The QtTest binary validates this data and the wrapper's ancestry before creating QApplication and again at the actual input connection. It is not a sandbox against malicious code of the same UID.
- L3: scope cleanup in each synthetic/XTEST marquee and in the click and DND helpers; explicit completion of the lambda and short-circuiting prevent the next gesture after a premature return. Regressions inject a failure return and an exception after pressing mouse/Ctrl/Shift: the synthetic one observes the release events and XTEST queries the real server state, requiring buttons/modifiers released and a single attempt. The wrapper's cleanup is only an additional protection against timeout.
- N1: the selection is read again after release in both modes and written to `selection-names.json`, in addition to the held/released captures.

### Real execution and results

Reproduction, after the private overlay is already built:

```sh
source .deps/env.sh
cmake --build .state/build --parallel 2
uv tool run --from cmake ctest --test-dir .state/build --output-on-failure
LD_LIBRARY_PATH="$PWD/.state/libfm-overlay-prefix/lib:$LD_LIBRARY_PATH" \
  /usr/bin/python3 tests/run_selection_x11.py \
  --binary .state/build/tests/tst_explorer --display :18 \
  --artifacts .state/native-proof-2 \
  --case nativeOwnershipRejectsMismatches \
  --case nativeInputFailureCleanup \
  --case nativeXTestSelectionGestures \
  --case nativeExplorerGesturesMatchWindows
```

`ctest.log`: **10/10 tests passed**, including `explorer-ui`, wrapper safety and the heavy transfer. The offscreen suite skips the native cases by design; the separate proof `native-proof-2/runner-result.json` records **exitCode 0 in the four native cases**. `ldd` resolved libfm-qt to the private overlay of this worktree.

REDs actually run: `ui-red.log` (painting not replaced and three proxies where there should be one); `places-alias-red.log` (user-home without a mapping); `cleanup-red.log` (synthetic mouse stayed pressed); `ownership-direct-red.log` (direct binary accepted the absence of ownership); `drop-red.log` (right drag improperly consumed). `wrapper-red.log` showed the absence of exclusion; the dead-Xephyr path also exceeded the timeout in the old wrapper. The corresponding greens and the CTest are in the same `.state/`.

The first trial with a naive `buttons()==LeftButton` restriction failed in the real DND (`native-proof/`, `drop-probe/`). The trace recorded DragMove with button 1 and Drop with button 0: in XDND, the Drop arrives after the release. The fix keeps only the identity of the URLs of an eligible left DragMove, consumes/clears that memory on each move/drop and on enter/leave/mode switch, and revalidates the target/filesystem at the drop. No new engine: MOVE/COPY remain in libfm-qt. Modifiers, right/absent button with no observed left origin, invalid/non-local URLs, a non-directory target and another filesystem do not enter the MOVE shortcut. The negative test uses only its own fixtures, including a temporary one in `/dev/shm` to prove distinct devices.

`native-proof-2/selection-names.json` contains `Nested Notes.txt` and `Readme.txt`, during and after release, in details and icons. `native-gesture-comparison.json` contains the names selected in the Ctrl-toggle/Shift-range/empty-click steps and the SHA-256 read from the real files in the MOVE and Ctrl-COPY; the captures of each step are alongside. The MOVE's source disappears; the COPY's remains; destination/source hashes are compared in the QtTest itself.

### Limitations and pending review

There is no independent approval in this delivery. Autoscroll, Escape/selection cancellation, accessibility, additional modes or new Windows gestures were not exercised, nor was temporal/geometric parity measured. Independent visual inspection of the new captures is still up to the integration; the results here are programmatic checks and captures produced, not visual approval.

The main isolation historical baseline showed differences in applets, `mimeapps.list` and default-manager desktop metadata in the query after the trials. It was not rewritten nor "fixed"; there was no earlier snapshot from this round that allows attributing those differences. This worktree does not modify those files/configurations. The parent must reconcile the baseline before declaring global isolation approved. No input was sent to the host: Xephyr uses the inherited display only to host its window, and all events injected in this round used the own server `:18`.

## Band over selected rows in the Details list (2026-11-21, `phase6/bandfix`)

- Symptom (user's screenshot, real X11, dark theme): during the drag the rectangle came out `#113355` (alpha 85 over `#191919`) also over the selected rows (`#505050`), which lost their fill under the band. The expected value over `#505050` is ≈ `#355779`.
- Cause: the row's *pill* was painted only by the first column's cell and `QTreeView::drawRow` skips the cells outside the bounding rectangle of the dirty region. The band (libfm `FolderViewTreeView::paintEvent`, after `QTreeView::paintEvent`) only updates its own region; with the pointer moving a few pixels per event the selection does not change, the dirty region does not reach the Name column, the row's fill is not repainted and the background shows under the band. `QPaintEvent` log during the drag: `rect (291,184 431x221)`, with the Name column at x<258.
- Local fix (`paintRowPill`): every cell paints its slice of the pill (clip to the cell's rectangle); without changing the libfm patch.
- Test: `ContentTest::rubberBandOverSelectedRowsKeepsTheirFill` (light/dark; reads the real backing store via `QScreen::grabWindow`, since `QWidget::grab()` repaints everything and hides the defect).
- Dark selection treatment: fill `#505050` measured in `vm-dark-selected.png`; the blue border `#4cc2ff` of the selected non-current rows is an assumption documented in the code (the VM shows only the current row, light border) — not changed.

