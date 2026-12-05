# Rounded corners of the main window (phase 8, Wave 4)

User request: "we also want the window to have rounded corners". This document says what was measured in the VM captures
(without using the VM), what was implemented, how it was verified and **what was not measured or not verified**.

## 1. Diagnosis of the main window (before)

| Point | Situation in `phase8/int` (0ad2915) |
|---|---|
| Creation | `MainWindow` (QMainWindow) with `Qt::FramelessWindowHint` (`setupExplorerChrome`), no window-manager decoration (`_MOTIF_WM_HINTS` without decoration), type `_NET_WM_WINDOW_TYPE_NORMAL`, no `WM_TRANSIENT_FOR` |
| Title bar | its own: `TitleBar` (tabs + `CaptionButton` minimize/maximize/close), 38 px + divider |
| Move | `mousePressEvent` of the `TitleBar` → `QWindow::startSystemMove()`; double click → `showMaximized()/showNormal()` |
| Resize | `FrameController` (global filter): 5 px borders **inside** the window → `startSystemResize(edges)` + border cursors |
| 1 px border | QSS `QMainWindow#MainWindow { border:1px solid @windowBorder@ }` + `setContentsMargins(1,1,1,1)` (1 **logical** px) |
| Shadow | none (opaque window, no margin) |
| Snap/tiling | left to the window manager; the app did not know (corners always square today) |
| Corners | square (the whole window is the opaque rectangle) |

## 2. What the VM captures show (measured) and what they do not

Measured on existing captures (`.state/reference`, `.state/p5/props-20261121`, `.state/p5/annotated-20261119`,
`.state/p8/details-ref`); the VM was not touched.

| Item | Value | Source / remark |
|---|---|---|
| Corner radius, floating Explorer window (dark, 100%) | **8 px**: the arc of the left/top border goes from (169,128) to (177,121) | `props-20261121/props-folder-general.png` (dark Explorer behind Properties, window at x=169..1271, y=121..762) |
| Radius of the Properties window | 8 px (already measured in phase 8, `properties-reference.md`) | same source |
| Shadow (dark, active) | darkens the background 42% at 1 px from the left border, 30% at 5 px, 17% at 9 px, 9% at 13 px, 5% at 17 px, 2% at 25 px (≈ 30 px of reach); on top it is weaker (27% at 2 px, 10% at 8 px, 1.5% at 14 px): source shifted downward | luminance profiles on the same capture, gradient wallpaper background (the ratio uses the unshadowed column 100 px further on) |
| 1 px border (light) | `#7f93a3` (token `windowBorder` `#7f93a1`) | `explorer-desktop.png`, pixel (127,100) and neighboring rows |
| Maximized window | **square corners**, flush with the screen, no shadow | `p8/details-ref/full/btn-open-hover-light.png` and all the F1–F6 captures (maximized) |
| Invisible resize frame | `visible=[168,120,1272,762]` × `outer=[161,120,1279,769]`: 7 px on the left/right/bottom, 0 on top | `annotated-20261119/guest-window.json` |
| **Discrepancy** | the **light capture of 30/10** (`explorer-desktop.png`, 1440×900, window at 128..1232 × 100..742) shows the corners of the Explorer window **square**, 1 px border `#7f93a3`, **no visible shadow**; the **dark capture of 21/11** shows corners of radius 8 and a shadow | Two different states/sessions of the same VM (build 26300.9711 in both? only the 21/11 one has the build recorded). We follow the user's request (rounded corners, radius 8 = the Windows 11 default) and the 21/11 capture; the 30/10 one is recorded as an **unexplained** counter-example |
| NOT MEASURED | exact color of the **dark** border (the `#3a3a3a` token is our own); shadow of an **inactive** window; shadow on the right/bottom side with precision (the capture has the taskbar and other windows); radius at 125%/150%/200% of the VM (the VM only has 100% captures with a floating window); border thickness at 150–300% (DWM uses 1 physical px; see §4); behavior of the border when dragging to the corner (snap) | — |

## 3. Implementation

`pcmanfm/explorerwindowshape.{h,cpp}` (new, shared with the Properties window, which no longer has its own copy):

* `ExplorerWindowShape::compositorPresent()` / `automaticChrome()` / `chromeFromName()` / `roundedPath()` / `applyRoundedMask()` /
  `publishFrameExtents()`: the mechanism of the Properties window extracted with no change of behavior (compositor only by **proof**:
  `_NET_WM_CM_S0` with an owner; Wayland/offscreen always composite).
* `ExplorerWindowShapeController` (one per `MainWindow`, its child; `attach()` is called in `setupExplorerChrome` before `setStyleSheet`):

| Mode | When | What it does |
|---|---|---|
| **Translucent** | compositor proven | `WA_TranslucentBackground` (32-bit ARGB visual); a transparent margin of **24 px** around the visible frame **on X11 only** (`kShadowMargin`; `_GTK_FRAME_EXTENTS` = 24·DPR); `WindowBackdrop` (lowest child) draws the shadow (measured model, §2) and the frame filled with `@window@` clipped by an antialiased rounded path; `WindowCorners` (highest child, only on the 1 px ring + the corner squares) replaces what the content painted outside the arc with the shadow (exact coverage, no light notch) and traces the 1 px border on the arc |
| **Mask** | X11 without a compositor | opaque (24-bit) window with a rounded-rectangle `setMask` (jagged, never a black corner); `WindowCorners` traces the border on the arc; original QSS kept |
| **Plain** | `RoundedWindowCorners=false`, `EXPLORER_WINDOW_CHROME=plain`, or square state | exactly the previous look |

* **Square** (no margin, no mask, square 1 px border) when the window is **maximized, full screen or tiled**:
  reapplied on `QEvent::WindowStateChange` (and on `Show`/`WinIdChange`); tiling comes from `_GTK_EDGE_CONSTRAINTS`
  (bits 0,2,4,6 = tiled edge), which Muffin publishes (verified: 170 normal, 85 maximized, 89 with Super+Left).
  The margin also leaves `contentsMargins` (24+1 → 1) and the minimum size (+2·24), and the size saved/restored in the profile
  (`LastWindowWidth/Height`, `launcher.cpp`, `autorundialog.cpp`) is that of the **visible frame**: the margin does not leak into the configuration.
* **Move/resize/snap**: children transparent to the mouse (`WA_TransparentForMouseEvents`); `FrameController` asks
  `ExplorerWindowShapeController::resizeEdgesAt()`: a band from **8 px outside** (`kResizeOutside`) to **5 px inside** (`kResizeInside`) of the
  **visible frame**. The rest of the 24 px margin lets the click through: on X11 the window publishes the **input region** (Shape extension,
  type Input, `ShapeRectangles` request sent raw because the xcb-shape headers are not part of the build) = visible frame + 8 px,
  rebuilt on Show, Resize, state/screen/scale change; a square window (maximized/full screen/tiled) goes back to the whole area.
  Windows has ~7–8 invisible px;
  dragging a tab out of the window (`tabbar.cpp`) uses the visible frame.
* **Reversion** (square corners if the user asks): a single point, the profile key `[Window] RoundedWindowCorners=false` in
  `settings.conf` (default = `ExplorerWindowShape::kRoundedByDefault`, today `true`; applies to windows opened afterwards). No preferences
  interface (not requested). `EXPLORER_WINDOW_CHROME=plain|mask|translucent` and `EXPLORER_WINDOW_SHADOW=0|1` force modes (diagnostics/tests).
* Menus/popups/flyouts: they use the button's `mapToGlobal`, so they do not depend on the margin. Verified on X11 (§5): the **Classificar** (Sort by) menu opens at
  (397,131) relative to the visible frame with and without the margin.

### Border and HiDPI
The ring is **floor(DPR) whole physical pixels**: 1 px at 100% and at 150%, 2 px at 200%. Always crisp (a 1.5 px ring would tint half a pixel of the neighbor
and broke the Close button's "lost pixel" test at 150%), never wider than the 1 **logical** px strip that the content already left free
(`contentsMargins` 1; the old QSS was also 1 logical px). A 1 physical px ring at 200% would leave a 1 px line of the window color inside (the fringe that the
request forbids), so there it is 2. **Half a pixel** of slack remains at 150%: `WindowBackdrop` paints the title strip color under the strip
(`stripBg`), so the slack vanishes at the top (enlarged captures: no light line). Windows uses 1 physical px at any scale: **declared difference** (200%). The radius is
exactly 8·DPR physical px (12 at 150%, 16 at 200%).

## 4. Verification (what was run)

See the end of this file (§7) for the numbers of the final run.

* `tests/windowshape/tst_windowshape.cpp` (CTest `explorer-windowshape-dpr-1|1.5|2`, offscreen, **real** window): the 4 corners are transparent
  (alpha 0 at the corner pixel) and, row by row, the transparent run follows a circle of radius `8·DPR` (±1.2 px); antialiased arc; border
  of exactly floor(DPR) px on the 4 straight edges (color of the light/dark token; ≤ 4/765 at 1.5 due to 8-bit quantization of the coverage), and the ring follows the arc (some row of the corner has the almost pure border color); shadow margin (visible = 1104×642 + 24 px), shadow decreasing outward, weaker on top than on the bottom, no light notch at the
  corner; maximized/full screen/tiled → square corners, margin 0, minimum size restored; saved size = visible; **mask** without a compositor
  (corners out, middle in, radius ≈ 5 px on row 0, disappears on maximize); square corners by profile and by `plain`; reading of the backing store
  after partial repaints of the corners (idempotent); two windows.
* **RED**: the same test against the binary without `ExplorerWindowShapeController::attach` fails (see §7); the X11 verifier against the base
  `0ad2915` fails on the 4 corners (`TL corner is not the desktop colour: (127,147,161) vs (0,0,0)`).
* `tests/run_main_window_x11.sh <binary> <none|compositor> <output>` (CTest `main-window-x11-none|compositor`, `-DEXPLORER_X11_TESTS=ON`, label `x11`):
  private Xephyr (never :0/:1) + metacity `--no-composite` / Muffin (GL, `_NET_WM_CM_S0` with an owner). It asserts: `WM_TRANSIENT_FOR` absent, type NORMAL,
  no SKIP_TASKBAR; with a compositor, a 32-bit visual + `_GTK_FRAME_EXTENTS`=24, corners of the visible frame **not black** over the white desktop and with a shadow
  on the right; without a compositor, a 24-bit visual, no extents, corners **equal to the desktop** (the mask lets the background show); dragging by the title
  moves the frame exactly; Sort by menu at the expected position relative to the visible frame; resizing by edge, by corner and (with a compositor) by the transparent
  margin; maximize (double click with Muffin; button with metacity, see §6), `_NET_WM_STATE_MAXIMIZED_*`, extents 0, square border at the corners, restore with the same visible size and
  the margin back; full screen through `_NET_WM_STATE_FULLSCREEN`; tiling with Super+Left (only recorded if the WM does not tile); minimize/restore;
  second window (Ctrl+N) with the same extents; closing one with Alt+F4 without affecting the other.

## 5. What was NOT verified

* **Real Cinnamon** (personal session untouched): Muffin inside Xephyr+GL was the test bench. The behavior of `_GTK_FRAME_EXTENTS` with the panel,
  Alt+Tab/thumbnails and Muffin's own shadow over ARGB windows were not observed in the real session.
* **Cost of the no-compositor fallback**: the mask is jagged (1 px steps; at 150% the logical mask is scaled and ends up with 1.5 px steps) and
  there is no shadow. A WM that composites **without** publishing `_NET_WM_CM_S0` falls into this mode (safe side). If the user turns compositing on/off
  with the app open, the mode only changes on the next window.
* Wayland (only the "always composites" path, no shadow), 125%/175%, monitors with different scales, RTL with the title bar mirrored.
* (Resolved in wave 6) The shadow margin no longer swallows clicks: only the 8 px band resizes; the rest is transparent to input. The **Properties** window still handles its margin (12 px) as before.
* Moving to a monitor with a different scale: rebuilding of the shadow/extents is covered by a unit test (`DevicePixelRatioChange` event / `screenChanged` with a simulated scale); **not** exercised with two real monitors.
* Shadow of an inactive window, measured dark border, and the radius at 125–300% of Windows (there are no captures).
* Restoring from maximized/tiled depends on the WM reapplying `_GTK_FRAME_EXTENTS` (tested only with Muffin and metacity).
* `Settings` has no Preferences screen for the `RoundedWindowCorners` key.

## 6. Side finding (not fixed)

Under **metacity** the double click on the title does **not** maximize (not even on the base `0ad2915`): the initial press becomes `startSystemMove()` and the WM swallows the
release, so Qt does not see the second click as a double click. Under **Muffin** it maximizes. The verifier uses the maximize button when the double click does not work and records which was used.

## 7. Final run

Tree at `a0b95c0` (code = `deeb32c`, then docs only). Serial CTest `-j1`, private environment, libfm overlay of `p6-integration` verified (`diff -r` of the rebuilt source = identical, headers and `fm-qt6_export.h` equal, `.so` newer than the source):

| Build | Result |
|---|---|
| `EXPLORER_ICON_THEME=clean` | 100/100 pass (840 s), includes `explorer-windowshape-dpr-1/1.5/2`, `explorer-chrome*`, `nav-ui*`, `explorer-p8int*`, `fidelity-harness`, `explorer-properties*` |
| Fluent-only | 75/75 pass (518 s) |
| X11 verifier (private Xephyr) | `main-window-x11` none/compositor at 100% and 150%, light and dark: all the asserted facts pass; `props-window-x11` (Properties, after the helper extraction) none/compositor pass |
| RED | without `attach()` the tests fail (`WA_TranslucentBackground` false, `shape` null); the X11 verifier against the base `0ad2915` fails on the 4 corners |

Only adjustment to an existing test: `explorer-chrome*` (`cleanCaptionButtonsPaintTheD5SvgsInEveryState`) now ignores the pixels of the top-right corner of the **window** ((radius+1)² square) when looking for "lost pixels" of the Close button: measured, at 200% the inner ring of the arc tints (78,0) at 4/255 and at 150% the pixel (68,12); they belong to the window shape, not to the button. Tolerance not relaxed. A run with `EXPLORER_WINDOW_CHROME=translucent EXPLORER_WINDOW_SHADOW=1` forced across the whole CTest (composited X11 mode on offscreen): **fails** in tests that measure the whole window (`explorer-ui` minimum width 808≠760, `nav-ui`, `explorer-chrome`: positions shift by 24 px), as expected: that mode only exists on composited X11, out of reach of the offscreen CTest; the geometry tests run in the default offscreen mode (no margin).

Captures (Xephyr+Muffin GL / metacity, `docs/fidelity/window-corners/`): `canto-sup-esq-ampliado-12x.png` (compositor light/dark, mask light/dark), `compositor-escuro.png`, `sem-compositor-claro.png`, `maximizada-reta.png`. Inspected by eye: smooth antialiased arc and continuous border on the compositor (soft shadow, no black pixel or notch); 1 px steps and no black corner on the mask; maximized square, 1 px border, no margin.

**Conflict with `phase8/polish-bars` (f7c3c7e)**: `git merge-tree` with this branch reports no textual conflict (explorerchrome.cpp, tests/CMakeLists.txt, tst_explorerchrome.cpp touch distinct sections). Untested semantic risk: `tst_bars` measures glyphs in the bars in window coordinates (on offscreen the margin is 0, so it should not change) and the Close button test of both branches touches near the same loop.

## 8. Wave 6 (polish)
* **Input region** (RED→GREEN in the X11 verifier, Xephyr + Muffin): on the base, dragging 20 px outside the frame resized (width 1230→1250) and the window was under the pointer at 20 px; afterwards, dragging at 20 px does not resize, at 4 px it resizes, the window is under the pointer at 4 and 7 px and **not** at 20 px, `input_shape` = [16,16,frame+16]; maximized = whole area; restored = frame + band again. Without a compositor (metacity) everything is the same as before.
* `makeShadow` does not allocate a window-sized image with margin 0 (the transparent `Source` that it did, so that the partial repaint started from empty, became a transparent `fillRect` in the backdrop); `of()` is a registry lookup, not a sweep of the children at every MouseMove.
* Close button: the window's corner square is no longer ignored in the test; every pixel must be plate, ring, a blend with the strip/window color or transparent.
