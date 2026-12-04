# Phase 2 integration — local candidate

## Production wiring

`pcmanfm-core` includes the icon registries, the menu/button state helper, the controller and the transfer dialog. The `explorer_icons` resource is initialized for the static link; QAction, models and operations remain the real libfm-qt ones. The side pane keeps `Fm::PlacesView`; the custom decoration does not replace its model.

`application.cpp` registers the `createExplorerTransferDialog` factory before the operations. The dialog receives source, bytes, progress and completion from the real job. Pause is announced by the overlay only for a Copy of a single regular native local file. The button waits for an ACK; requesting a pause does not mean the checkpoint has already stopped. MOVE, LINK, directories and remote providers do not have this capability.

## Build and ABI

On 2026-10-31, the resumption rebuilt the missing overlay and the application with `./scripts/build.sh Debug`, limited to two jobs per step, using the SDK read-only. Installs live in `.state/libfm-overlay-prefix` and `.state/install` of this worktree. The script validates the upstream revision `4294f29ed314388f1f6d051ae0128320354e417a` and the hashes before the patches; LGPL and upstream notices are preserved.

Source in `.state/overlay-source/libfm-qt/src`, installed headers, compile flags, link and `ldd` were checked. `libfm-qt6.so.17` resolves in the private overlay of this same worktree, never in the ABI-incompatible SDK library. The CMake interpreter is `/usr/bin/python3`, with Pillow/Xlib.

## Tests run on the resumption

The runner exists: `uv tool run --from cmake ctest --test-dir .state/build --output-on-failure -V`. It does not depend on `ctest` being directly on PATH. The final registry contains ten CTest entries, all passed, including `transfer-controller-heavy` and the selection wrapper's safety. The XTEST opt-in is skipped in the offscreen run, and was run separately in Xephyr `:17` (three QtTest cases counting init/cleanup, no skips).

The heavy suite passed all 18 QtTest cases counting init/cleanup, with no skips: GCancellable wake cancelled directly during pause, late attach, SKIP conflict, error, cancellation and a real 2 GiB copy/hash. The UI test creates a real `Fm::FileOperation::Copy` with a materialized 4 GiB source, finds the production dialog, clicks pause, waits for “Retomar” (Resume), verifies the partial size stable for 300 ms, resumes and checks the final size. It is not a fake operation. It was repeated on XCB `:15`; the capture shows “Retomar” and progress received from the engine, not values assigned by the test. This verifies the dialog class used in production under QtTest; it is not a measurement of the Windows controls nor an E2E of pause driven by the standalone executable.

The standalone menu suite passed four QtTest cases counting init/cleanup. Menus have refined static Qt states, not perfectly replicated timed animations. The reference of about 15 fps does not support exact curves.

The production executable started cold in Xephyr `:15`, with Metacity, and private D-Bus and XDG. The seven existing checks passed: new tab/close, F2, copy with content equality, cut with source removal, new folder, native title-bar drag and native resize from the corner. Captures of the selection (details/grid), normal window and paused dialog, logs, commands and counts are in the local `.state/final-proof/`, outside Git. The new SVG states pending from another front are not part of this candidate.

## Isolation and remaining differences

The original baseline of the main tree was preserved. Its only divergence from the supplementary resumption baseline is the hash of `.config/<default-file-manager>/desktop-metadata`, already different before this resumption's tests; there is no evidence to attribute a cause. Nothing was restored or overwritten to hide the difference. The folder handler, FileManager1 owner, applets, icon configuration and MIME files remain stable; the supplementary check passes before and after.

Appearance is a Qt approximation, not full parity. No exact timing curves, no measured Windows pause, no equivalent accessibility coverage; cooperative pause remains restricted. GVFS/portal/FUSE warnings from the isolated session are preserved in the logs and were not classified as failures of tests that ended with zero. There was no system installation, no change of defaults and no publication of the private artifacts.
