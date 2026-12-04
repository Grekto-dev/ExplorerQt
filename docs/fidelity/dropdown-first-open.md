# Bar dropdown cut off on first open (3rd round: probable cause found and removed; the visual defect itself is still not reproduced)

User request: “fix this bug of the top bar dropdown being cut off every time I open the app and click a bar menu button (closing the dropdown and
opening it again makes it go back to normal)”. The attached screenshot no longer exists.

## State of the first two rounds: cause NOT found, no fix made (the 3rd round, below, found the intermediate configuration)

Under all the conditions below, the 1st opening of each dropdown was EQUAL to the 2nd (popup geometry, sizeHint and pixels, difference 0) and the popup was complete.
No production code was changed.

Measurements (private Xephyr, real Debug app and also the installed Release `0.2.0-d84541e`, clean start per run, XTEST click):

| dropdown | 1st opening | 2nd opening |
|---|---|---|
| New | 209x74 (pt-BR 261x74) | same |
| Sort | 159x412 (pt-BR 273x412) | same |
| View | 170x307 (pt-BR 193x307) | same |
| ··· | 190x220 | same |
| Advanced menu | 113x234 (pt-BR 120x234) | same |
| breadcrumb chevron | 85x74 | same |
| Filter (Home) | 224x230 | same |

Variations tested: light/dark/“system” theme, DPR 1, 1.5 and 2, `Language=pt_BR`, `windows` icon theme (real cache copied), click ~1 s after the
window appeared, folder with 400 images, Home (`home:///`), maximized window under metacity, `QT_ACCESSIBILITY=1`, `QT_QPA_PLATFORMTHEME=kde|gtk3`.

## Second angle: a real compositor, the user's profile and environment (also NOT reproduced)

Setup (everything in a PRIVATE Xephyr, `+extension COMPOSITE/DAMAGE/RENDER`, private session bus and HOME/XDG, nothing in the real HOME changed):

- compositor: `muffin` 6.6.3 alone AND the `cinnamon` 6.6 shell itself (with panel, window effects on, Mint-Y-Dark-Aqua theme) as the manager. Proof that it
  was compositing: the `_NET_WM_CM_S0` selection has an owner (that is what the app's `compositingAvailable()` reads) and a second manual `XCompositeRedirectSubwindows` gives `BadAccess`.
  Software GL (llvmpipe) in both; `-glamor` also falls back to llvmpipe here. The user's real GPU was not covered.
- app: the INSTALLED Release `0.2.0-d84541e` (and the HEAD Debug), with `--profile visual-preview` and a copy of the real `settings.conf` (Hayden/`IconTheme=windows`,
  `Language=pt_BR`, `Theme=system`, thumbnail mode 96, saved maximized window), `folder-views.json`, Hayden icon cache and `windows-icons.verified` seal.
- user environment (read from the real Cinnamon process): `QT_QPA_PLATFORMTHEME=kde` (the plugin does not exist in the package: Qt falls back to `gtk3` through
  `XDG_CURRENT_DESKTOP=X-Cinnamon`; checked in `/proc/<pid>/maps`: `libqgtk3.so` + `libgtk-3` loaded), `QT_ACCESSIBILITY=1` with a live AT-SPI bus,
  `GTK_MODULES=gail:atk-bridge`, `LANG=pt_BR.UTF-8`, `~/.config/kdeglobals` (Breeze Dark) copied.
- the private bus needs a services directory without `SystemdService=` (otherwise the UDisks2 volume monitor stalls startup for 25 s) and
  `GIO_USE_VOLUME_MONITOR=unix`.

Measured (1st opening vs 2nd opening, pixel by pixel INSIDE the popup rectangle, 0 px difference in all; the popup size is the same and identical between
muffin and Cinnamon):

| variant | result |
|---|---|
| New, Sort, View, ···, Advanced menu, breadcrumb chevron, Filter (Home), ··· of Home/This PC/Pictures with 1 image selected/txt selected | same |
| click 0, 100, 300, 1000 ms after the window maps (the window still has the 24 px shadow margin and is still going to maximize) | same |
| folder with 8000-20000 files loading; 300-400 JPEG 2400x1800 generating thumbnails; real HOME `/home/pedro`, `Downloads` (224), `Imagens` (677) (Pictures), read-only | same |
| non-maximized window (1400x800, shadow margin) and maximized; Cinnamon with panel (usable area 1920x1040) | same |
| idle 65 s, another window focused, 1st click directly on the button (inactive window) | same |
| `QT_FONT_DPI=120` and 144 | same |
| hovering the pointer 1.6 s before (tooltip appears at y=62, above the button) | same, the tooltip does not cover the popup |
| popup capture at ~1 ms intervals from the mouse button (`root.get_image`) | 1st frame: background; then the COMPLETE popup at once (no partial frame), on the 1st and 2nd openings; the 1st is 20-140 ms slower (native window creation/polish), slower still with the 20000-item folder |

X events of the popup (monitor on the root's `SubstructureNotify`): the 1st opening creates the native window with the size of the still-hidden QMenu (e.g. 190x30), issues a
`ConfigureNotify` to the final size and ONLY THEN `MapNotify`; the 2nd creates it already at the final size. Neither opening resizes/moves after the `MapNotify`
(including ···, whose `showEvent` calls `move()`: Qt's position is already the final one), so the compositor always receives the frame at the right size. The window is new on every
opening (Qt destroys the native one when hiding).

Observations that are NOT the bug: the 1st click right after the map may miss the button when the driver uses the window origin with the 24 px shadow margin
(coordinate artifact, the window transitions 1968x1088 -> 1920x1040); the “Lixeira” (Trash) row of the navigation pane appears after startup (it is probed
asynchronously), unrelated to the menus.

### What remains uncovered (hence no fix)

- The real GPU of the user's compositor (hardware Cogl/GL): only software here. A window-texture defect OR on the first map of a window created
  with a size different from the final one would only appear there; the app already delivers Create -> Configure -> Map in that order, with nothing after the Map.
- multiple monitors/panel scale (Xephyr does not expose real RANDR outputs) and the real ibus running.
- the user's original screenshot (it did not arrive).

If the defect happens again: ask for the screenshot and `xwininfo -root -tree` with the cut-off dropdown open (the popup window's X size vs what is painted)
and the result of `xprop -root _NET_WORKAREA`; this separates “popup smaller than the content” (ours) from “compositor texture” (muffin).

The drivers (Xephyr + muffin/cinnamon + private bus + XTEST + fast capture) live in `.state/fd2/` of the worktree (not versioned): `up.py :N muffin|none`,
`drv2.py`, `one.sh`, `mon.py`.

## Third round: the user's photo

The phone photo (`.state/p8/w45/dropdown-foto-celular.jpg`, inside the main repository) shows the “···” menu with **nothing selected** (in the bar only “Colar” (Paste)
is lit; “Renomear”, “Compartilhar” and “Excluir” (Rename, Share, Delete) are dimmed; the two previous rounds tested exactly this state). The popup is **190 x ~30 logical px**
(the popup/text ratio of “Fixar no Acesso rápido” (Pin to Quick access) in the photo is the same as the app's 190/119, not 224/119 nor a full 42 px row) and shows only the first
row (“Fixar no Acesso rápido”; with no selection “Compactar para arquivo ZIP” (Compress to ZIP file) is hidden). 190 x 30 is the size of the `QMenu` **before it is shown for the
first time** (100 x 30 of a child widget, taken to 190 by the minimum width): the popup in the photo is at the size of the newly created native window, with the final position
(right edge at the button) and with the content already filled in by `aboutToShow`. The complete menu in this state measures 190 x 220.

Cause (measured; Qt 6.8.3, `SubstructureNotify` monitor on the root, HEAD Debug app): “···” is the only dropdown whose `showEvent` the app touches (`move()` to
align to the right of the button). At that instant the widget is already “visible” but the native window still has its creation size; `QWidgetPrivate::setGeometry_sys`
(visible widget, position only) calls `QWindow::setPosition`, which sends the final position **with the old size** to X. X sequence of the 1st opening:

| opening | X events of the popup window |
|---|---|
| ··· before the fix, 1st | `Create 190x30` -> `Configure 488,138 190x30` (OLD size) -> `Configure 488,138 190x220` -> `Map` |
| ··· 2nd | `Create 488,138 190x220` -> `Map` |
| New / Sort / View, 1st | `Create 100x30` -> `Configure final` -> `Map` (a single configure) |
| ··· after the fix, 1st | `Create 190x30` -> `Configure 488,138 190x220` -> `Map` |

That is, only the 1st opening of “···” delivered to the compositor/Qt an intermediate geometry of 190 x 30, which is exactly what appears in the photo. Qt has
compression of consecutive `ConfigureNotify` events (`QXcbConnection::compressEvent`) and `processGeometryChangeEvent` applies the last event read; a compositor/GPU
slower than the Xephyr of this environment may read the old geometry in isolation (read race), which is why none of the local reproductions (metacity, muffin,
Cinnamon, software GL) showed the cut. **The visual cut was not reproduced**; what was proved is the wrong intermediate configuration and that it goes away.

Fix: `ExplorerMoreMenu::place()` now runs in `setVisible(true)`, with the widget still hidden (`QWidget::move` only marks the pending position and `show_sys`
sends ONE configure with the final geometry). Same position and same size as before (width, margins, style and right alignment to the button do not change).

Test: `moreMenuFirstOpeningShowsEveryRow` (in `dropdown-first-dpr1|15|2`): “···” with no selection, with a folder, a file, folder+file and an image (bar extras in the menu) at
1104 and 760 px, light and dark. It requires all the expected rows, size == `sizeHint`, no row outside the popup and none without ink, 1st == 2nd opening (rows,
geometry, pixels), measured position (right edge at the button, 2 px below the bar) and that the popup **receives no `Move`/`Resize` after becoming visible** (this
last one is what turns red on the old code; the others passed, because offscreen the cut does not appear).

If the cut still appears after this fix, ask the user, from a terminal, with the dropdown open: `sleep 5; xwininfo -root -tree` and
`xprop -root _NET_WORKAREA`, and the result of `xdpyinfo | grep -i composite` (the popup window's X size vs what is painted separates “ours” from “compositor texture”).

## Test

`tests/dropdownfirst/tst_dropdownfirst.cpp` (ctest `dropdown-first-dpr1|15|2`): NEW window per dropdown, real pointer click on the QWindow
(`QTest::mousePress(QWindow*, ...)`; the `QToolButton` opens the menu through `QMenu::exec`, so the state is read from a timer inside the nested loop),
compares size, sizeHint, rows and pixels of the 1st with the 2nd opening, light/dark. Today it passes (nothing to fix was found); it stays as a guard of the invariant.
`DROPDOWN_SHOTS=<dir>` writes the captures; `DROPDOWN_SETTLE_MS=1` opens without waiting for the window to settle.

Test note: the three `dropdown-first-dpr*` entries now run with the offscreen screen of `tests/textfit/offscreen-dpr<N>.json` (like the other DPR suites).
With the default offscreen screen (800x600 device) `dropdown-first-dpr2` failed on “Sort”: “size 400x380 hint 540x380”, that is, the popup was
limited by the 400 logical px screen, not by a menu defect (with the 1920x1080 screen the popup is 273x412 at DPR 1 and at DPR 2, 1st = 2nd).
