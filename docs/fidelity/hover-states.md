# Hover and item states — wave 7

User request: *"replicate the behaviour in Windows Explorer when we hover the mouse over an item in each of the view modes"*.
Reference: only captures (clean room) from the Windows 11 pt-BR VM, 1440×900, **100%**, `virsh screenshot` + input via QEMU (no Windows-MCP strip),
measured with Python/PIL on the original PNGs. Evidence: `.state/p8/w7h-ref/` (`vm/`, `app/`, `sheets/`, `tools/`, `MANIFEST.md`, `MANIFEST.sha256`,
`measurements-{light,dark}.json`, `measurements-tooltip-dark.json`). VM fixture: 12 items (`Alfa`, `Beta`, `arquivo.zip`, `codigo.py`, `documento.pdf`,
`foto-azul.png`, `foto-verde.png`, `musica.mp3`, `notas.txt`, `planilha.csv`, `relatorio.txt`, a long name), created and deleted in this round.
Sequence of states per mode (`tools/pass.py`): rest → hover (item 5) → selected → selected+hover → hover on another item with one selected → Ctrl+click
(2 selected) → hover on the selected / on the unselected → inactive window (click on the taskbar) → hover on the selected / on the unselected while inactive.
Light **and** dark theme, each mode (xl, l, m, s, list, details, tiles, content).

## What Windows does (measured)

| State | Light | Dark |
|---|---|---|
| Hover on an **unselected** item | plate `#e5f3ff`, **no border**, soft corner (1 blended pixel, adjusted radius = 2) | `#4d4d4d`, no border |
| Selected, **current** (last clicked, active window) | `#cce8ff` + 1 px border `#000000` | `#505050` + `#c3c3c3` |
| Selected, **not current** (another selected item is the current one) | `#cce8ff` + 1 px border `#0078d4` | **`#626262` + `#60cdff`** |
| Selected + **hover** (also the non-current one) | the current's look: `#cce8ff` + `#000000` | `#505050` + `#c3c3c3` |
| **Inactive** window, selected (current or not) | `#d9d9d9` + `#949494` | `#333333` + `#2a2a2a` |
| Inactive window, hover on a selected one | **active** look (`#cce8ff` + `#000000`): hover wakes the selection | `#505050` + `#c3c3c3` |
| Inactive window, hover on an unselected one | `#e5f3ff` (same as active) | `#4d4d4d` |
| Hover on an empty area / outside the item | nothing | nothing |
| Hover with several selected | only the item under the pointer changes (the others keep their own look) | same |
| Keyboard focus on an unselected item | 1 px black rectangle (seen after Ctrl+click) | light rectangle |

Extent of the plate (hover, the same in light and dark; `measurements-*.json`):

| Mode | Measured plate | Note |
|---|---|---|
| Extra large icons | 271×276 px (pitch 308×277) | icon **and** label inside the plate |
| Large icons | 105×116 (pitch 113×132) | same |
| Medium icons | 74 px wide; height **68 px with a 1-line label, 83 with 2** (+15 px per line; re-measured in wave 17, `.state/p8/w11-ref/4-hover-placa`) | same; see "Wave 17" |
| Small icons | 207×28 (column width, vertical pitch 31) | Windows flows from left to right |
| List | 328×32 (column width, pitch 33) | |
| Details | **whole row**, all columns (598×24 on a 28 row; 2 px of slack above/below; ends 4 px before the last divider) | hovering Date/Type/Size or beyond the text lights the same row; over the list's empty area, nothing |
| Tiles | 186×52 (pitch 56) | |
| Content | 818×40 (48 row) | |

Other measured facts:
* **Checkboxes:** `AutoCheckSelect=0` in the VM (the Windows 11 default): hover shows **no** checkbox in any mode. With the option "Itens com caixas de seleção" (Item check boxes) on they were measured in wave 17 (see "Wave 17"); the app **does not have this option**.
* **Cursor:** normal arrow over the item, in all modes (`virsh screenshot` draws the cursor).
* **Item tip (tooltip), dark, Details:** it only appears after a small movement inside the item (a single absolute jump of the pointer does not open it). It appears between ~1.0 and 1.4 s later (captures at ~3 frames/s: ~0.3 s resolution) and enters with a *fade* (one intermediate frame). Box `#2b2b2b`, 1 px border `#767676`, **square corners**, white text, top-left corner 1 px to the right and 19 px below the pointer. Content, one line per property:
  * document: `Tipo: Arquivo PY` (Type: PY file) / `Tamanho: 10 bytes` (Size) / `Data de modificação: 25/11/2026 21:26` (Date modified) (`Documento de Texto` (Text Document), `Pasta compactada` (Compressed folder), `Arquivo CSV` (CSV file), `Microsoft Edge PDF Document`);
  * image: `Tipo de item: Arquivo PNG` (Item type: PNG file) / `Dimensões: 256 x 180` (Dimensions) / `Tamanho: 13,1 KB` (no date); audio: `Tipo de item: Arquivo MP3` / `Tamanho: 4,00 KB`;
  * empty folder: `Data da criação: 25/11/2026 21:26` (Date created) / `Pasta vazia` (Empty folder);
  * size: "N bytes" below 1 KB, then 3 significant digits **truncated** (`4,885` → `4,88 KB`), decimal comma;
  * long name: the first line repeats the whole name.

## What the app does now (implemented)

| Mode | Hover | Selected / current / hover / inactive | Tip | Tests |
|---|---|---|---|---|
| Extra large, large, medium icons | plate over the **whole item** (icon + label), under the delegate; the whole plate rectangle lights up (not just the label) | all the states of the table above | yes | `hoverPlateInEveryMode`, `iconModePlateCoversIconAndLabel`, `selectedStates` |
| Small icons / List | item row (`CE_ItemViewItem`) | same | yes | same |
| Details | whole row (it already was; now with the measured colours) | same | yes | same + `detailsHoverIsTheWholeRow` |
| Tiles, Content | **do not exist** in the app (libfm-qt has no such layouts; the menu shows them disabled) | — | — | `viewModeTableMatchesTheMeasuredWindowsModes` |

Code changes (`pcmanfm/explorercontent.cpp|h`, minimal hook in `view.cpp`, `explorertokens.h`/`explorerchrome.cpp` for the tooltip):
* tokens: hover `#e5f3ff` / `#4d4d4d` (before `#d9eeff` / `#2e3a48`, which did not reproduce), `selectedNonCurrent` (dark `#626262`), dark borders `#60cdff` / `#2a2a2a`, dark inactive `#333333`; hover radius 2;
* `paintRowPill`: a single rule "current **or** under the pointer ⇒ emphasised look; otherwise inactive window ⇒ grey; otherwise non-current"; the hover comes **only** from `explorerHoverRow` (Qt's `State_MouseOver` went stale: a window opened under the old cursor lit an item nobody was pointing at);
* icon modes: libfm only asks the style for the label rectangle. `explorerPaintCellPlates` paints, before the delegate, the plates of the selected/under-the-pointer/current items (`View::eventFilter`, `QEvent::Paint` of the viewport); `explorerHoverRowAt` lights by the whole plate (libfm's `indexAt` only answers over the icon and the label);
* `Leave` clears the hover even before the first property;
* **the hover follows the item, not just the pointer (F-04):** the row under the REAL cursor is recomputed on every viewport `Paint` (`syncHoverRow` in `view.cpp`), only when the cursor is actually over it (not under a menu): mouse-wheel scrolling, grid reflow on resize and a mode change with the mouse still left the plate on the item that took over the old row;
* **repaint proportional to what is visible (F-01):** `explorerPaintCellPlates` walks the selection ranges and tests `visualRect` against the clip before computing the label (50,000 selected items: 1011 ms → 9 ms per repaint, measured offscreen);
* tip: `ExplorerFolderProxy::data(ToolTipRole)` → `explorerInfoTipText` → own box `explorerShowItemTip` (wave 17; pt-BR, same text/order as the VM; the words and "bytes" go through `tr()` in the `ExplorerContent` context, source in Portuguese, English in `en`/`en_GB` via `tools/i18n/en_catalog.py`; the decimal separator follows the user's `QLocale`, pt-BR under the C locale). **Never blocks the GUI (F-02):** it only reads the header of a REGULAR file (`stat` + `open(O_NONBLOCK)` + `fstat`, up to 256 MiB) and only asks a folder whether it has a first entry (`readdir` stops at the first one), in a worker that the GUI waits for at most 100 ms (at most 8 stuck); a FIFO/device/socket named `.png`, a hung mount or a folder of 100,000 entries are left without the "Dimensões"/"Pasta vazia" line instead of freezing the window; box/colours/ink per theme in wave 17 (below).

## NOT measured / inferred / known differences (honestly)

* **Hover animation/fade:** the plate is already in its final colour in the first frame (< 0.2–0.3 s after the pointer); `virsh screenshot` (~3 frames/s) does not resolve a short fade. The app paints without a fade. I did not record with the guest recorder (it would require the Windows-MCP strip).
* **DPR 150%/200%:** the VM only has 100%; the tests compare the same colours in logical px and read the device pixel (DPR 1, 1.5 and 2, see below).
* Tip in Tiles/Content (non-existent modes); tip delay: Windows shows it between 0.80 and 1.05 s, Qt uses 700 ms (**not changed**: the delay is decided by the viewport's `style()`, outside the content's local style).
* **Hover over a column title**: this line used to say it was measured and "did not change". The painting existed, but no title ever lit up in a window: see "Column titles" at the end.
* **Focus rectangle** on an unselected item after a click/Ctrl+click: Windows shows it, the app only after using the keyboard (previous decision A07, not changed).
* **Small icons** flow top to bottom in libfm (Windows: left to right); the plate has libfm's column width, not Windows' 207 px.
* **Neighbouring plates** in the icon modes touch (libfm's grid does not have Windows' 37 px gap). Since the 0.3.2 cycle the plate is also the item's hit area (see "The plate is the hit area" below): a click on the plate beside the icon selects the item.
* **Corners:** selected keeps radius 1 (already measured); only the hover went to radius 2.
* During the VM's 1st pass the Explorer's keyboard focus stayed on a test item and contaminated the hover (black rectangle on an item): that pass was discarded and preserved in `vm/v1-contaminated-focus/`; all the measurements above come from the 2nd pass (focus on unselected item 3, mapped in `tools/pass.py`).

## Eyeball reading of the contact sheets (resumption of wave 7)

Sheets `sheets/cmp-{claro,escuro}-{xl,l,m,s,list,details}-{clean,fluent}.png` (VM on the left, app on the right), checked by visual inspection and by enlarged crop
(xl light/clean, selected). Colour, border, radius and states match the VM in all modes and in both themes; no text clipped by the plate. **Real** differences that remain:

| Difference | Where | Reason / decision |
|---|---|---|
| Icon-mode plate 264×277 px (VM 270×275 in xl); neighbours touching | xl, l, m | libfm-qt's grid fixes the cell (already listed above); **DIVERGENCE**, outside `explorercontent*` |
| Small icons in a single column, top to bottom, plate at libfm's column width | s | same; Windows flows from left to right |
| "Medium" label wraps at another point (`foto-azul.p/ng` in the VM, one line in the app) | m | libfm's cell width; **DIVERGENCE** |
| Different image thumbnail (no 1 px shadow from the VM; the VM fixture had a gradient, the app's is flat blue) | xl, l, m | content of the test file and thumbnail, not hover; out of scope |
| White/black focus rectangle on an unselected item (VM, `arquivo.zip`, after a click) | all | previous decision A07 kept (already listed) |
| Tip: "PNG File", "Compressed folder", "909 bytes" on the sheets | all | the app captures run under `LC_ALL=C` (no pt-BR translation loaded) and with a fixture of another size; the text comes from `ctr()` and the same formatter (`infoTipSizeText`, tested) |
| Tiles and Content absent from the sheets | — | the app has no such layouts (libfm-qt); nothing to compare |

No colour/geometry difference inside `explorercontent*` was found, so there was no colour fix in this resumption.

### Next VM session (exact actions, **NOT MEASURED**)
1. Folder tip: what Windows does with **more than 3 folder names** (the app puts "..." there too: inferred from the file), the order of the names (the app uses natural order) and whether "Tamanho" is the whole tree.
2. Checkbox: pressed state, keyboard focus, indeterminate, "select all" box checked.
3. Tiles and Content: measure and only then decide whether a layout of their own is worth it (requires work in libfm-qt).
4. DPR 150%/200%: repeat hover/selected with the VM's scale at 150%.

### Gate
The only red of the last fluent gate was `explorer-about` due to a **30 s timeout under load** (3 fractions in parallel, slow `gvfsd` on activation); in isolation, with a private environment, it passes in 1.7 s. It has no relation to the hover.

## Wave 17: measurements from `.state/p8/w11-ref` applied, and what was not
Source: `2-tooltips`, `3-caixas-selecao`, `4-hover-placa` (Windows 11 pt-BR VM, DPI 96, light and dark). F-01..F-04 of the wave 7 review were already closed (commits `0a7309a`, `abe626a`, `d4734e2`, `1757054`); here only sort/keyboard was added to the F-04 test.

| Measurement | Windows | App now | Test |
|---|---|---|---|
| Medium icons plate, width | 74 px | **74 px**, centred on the icon (libfm's cell is 88 px; before, the plate was the whole cell). It is wider than 74 px **only when a word of the name does not fit in 74 px** (libfm wraps the label at its 88 px cell, Explorer at the plate): then the plate is the label's selection rectangle (line + 2 px each side), so that it covers the whole label (accepted divergence, see "The plate covers the whole label" below) | `mediumPlateIsTheMeasuredSize` (width, pixels of the plate's border, no label ink below it; `zzarquivogrande.txt`, one 75 px word, widens it) |
| Medium icons plate, height | 68 (1 line) / 83 (2 lines), +15 px per line | **71 / 87: DIVERGENCE accepted.** libfm's `FolderItemDelegate` puts the label 3–4 px lower (ink of the 1st line from +57 to +68; in Windows from +53 to +64) and 68 px would clip the descenders. Only a patch in libfm or a delegate of our own aligns it | same (pins 71/87) |
| Plate without fade | no intermediate step (< 30 ms) | no fade | — |
| Tip: lines and order | full folder: Data da criação / Tamanho / Pastas / Arquivos (Date created / Size / Folders / Files); empty folder: Data da criação / Pasta vazia; file: Tipo / Tamanho / Data de modificação; image: Tipo de item / Dimensões / Tamanho | equal (the full folder is new) | `infoTipListsTheFolderContents`, `infoTipTextMatchesTheVm`, `infoTipIsTranslated` |
| Full-folder tip | up to 3 folders and up to 3 files, the file list ends in "..." | up to 3 names of each kind in natural order (`arquivo2` before `arquivo10`), "..." when there are more (in both lists: **inferred**); hidden ones are not listed; "Tamanho" = sum of the whole tree without following links, with a 70 ms budget (exceeded: the line disappears); all in the bounded worker of F-02 | same |
| Tip: box | height 15·N+5, width = text + 14, ink 6–7 px from the border | same. The app uses Selawik 9 pt (natural 16 px line): the spacing is imposed with a percentage `line-height` and the height fixed at 15·N+5; the width is the app's text width + 14, not Segoe's 216 px | `itemTipBoxIsTheMeasuredOne` (light/dark, DPR 1/1.5/2: height, border, ink colour, inset, position) |
| Tip: colours | light `#f9f9f9` / border `#e5e5e5` / ink `#575757`; dark `#2b2b2b` / `#767676` / `#ffffff` | equal (the light ink was `#1b1b1b`; the app's other tips keep `#1b1b1b`) | same |
| Tip: corners and shadow | light ≈ 3 px, dark square; shadow on the right/bottom (5/4 px) | corners equal **where the window server composites** (without compositing they are square); the shadow is **not** drawn | — (no offscreen compositing) |
| Tip: position | top-left corner = pointer + (0, 18) | same (Qt adds (2, 16): compensated) | same |
| Tip: delay | 0.80–1.05 s | Qt's 700 ms, **not changed** (decided by the viewport's `style()`, outside the content's local style) | — |
| Preference "no item tip" | — | still applies | `noItemTooltipSettingSuppressesTheTip` |
| **Checkboxes** | 13×13, border `#626262`, radius 3, fill `#F3F3F3` (hover `#EAEAEA`), checked `#005FB8` (hover `#196EBF`) with a white tick; Details: (+4, +6) from the plate, icon at +19; Medium icons: (+4, +2) from the plate; only on hover or checked; "select all" box 13×13 always visible in the header | **NOT IMPLEMENTED.** The app does not have the option "Itens com caixas de seleção" (neither in View > Show nor in Folder Options). Without the option, the checkbox-free hover, the Windows default, already matches. Implementing it requires deciding to offer the option and wiring it in `mainwindow.cpp` / Folder Options (outside this wave) | — |

### The plate covers the whole label (0.3.0 cycle)
The plate of an icon-mode item (hover, selection, focus) is as tall as the label libfm's `FolderItemDelegate::drawText` really draws: `explorerCellPlateRect` lays the label out the same way (item font, italic for hidden files, word-boundary-or-anywhere wrap, the delegate's line width, leading, the lines that fit under the icon, the elided last line). Before, a wrap-anywhere box capped at 3 lines left the third line of `Gravando 2026-12-09 085902.mp4` below the plate. In **Medium icons** the plate keeps the measured 74 px and only grows wider when a word of the name does not fit in 74 px (libfm wraps at its 88 px cell, Explorer at the plate); it then takes the width of the label's selection rectangle (decision accepted by the coordinator: the plate must cover all of the text).

Cost: that layout doubled the CPU of plates. The laid-out label size is cached (`explorercontent.cpp`, a 2048-entry LRU keyed by the label text and the layout context: view font, item font, line width, room under the icon, logical DPI, device pixel ratio), so a font, DPR, mode or icon-size change and a rename look up other keys; nothing runs on a timer and the cache never holds more than 2048 labels (50 000 names: 2048 entries, about 0.27 MB of heap). `benchPlates2000` (manual, `P10_PLATE_BENCH=1`, `taskset -c 0`, Debug, 2 000 selected items, CPU time of the thread, best of 5, three runs):

| Build | Repaint with every visible plate | 7 700 pointer positions |
|---|---|---|
| before the exact layout (`ec5333cc^`) | 1.68–1.72 ms | 13.6–14.3 ms |
| exact layout, no cache (`ec5333cc`) | 2.60–2.80 ms | 28.5–29.1 ms |
| exact layout + cache | 0.78–0.80 ms | 1.46–1.51 ms |

The bench repeats the same labels, so it measures cache hits; a label seen for the first time (scrolling, a new folder) costs one layout, as before.

Tests: `plateCoversTheWholeLabel` (label ink inside the painted plate, xl/l/m, light/dark, thumbnails on/off, DPR 1/1.5/2), `mediumPlateIsTheMeasuredSize`, and `plateCacheNeverServesAStaleLabel` (cached plate = freshly laid-out plate after a view-font change, a rename, an item font, Medium icons and the font back, at DPR 1/1.5/2; cache bounded with 50 000 names). Mutations that leave the fonts, the text or the line width/height out of the key each fail it.

### The plate is the hit area (0.3.2 cycle)
Found in 0.3.2 (owner's recording, Large icons with thumbnails, dark theme): libfm's grid cell is as tall as the longest label it can
hold (up to 4 lines), so under a short label (`Untitled.mp3`) there is empty space between two rows. A rubber band drawn only in that
space selected the items above it, and a click there with the slightest hand movement did the same: Qt's `QListView` selects by the
whole CELL. In Windows the item is what is drawn (icon + label, the plate); the space under a short label is background.

Now one answer serves every pointer use: `explorerItemAt` (`explorercontent.cpp`) = the cell under the point when its plate
(`explorerCellPlateRect`, the cached label layout of the 0.3.0 cycle) contains it. Hover (`explorerHoverRowAt`), the item tip, the drop
target, clicks, double clicks, drag starts and the context menu use it: libfm's own `indexAt` only answers on the icon and the label,
so `View` delivers a press (and its moves and release, same offset: the drag distance is unchanged) or a context-menu event that lands
on the plate beside the icon at the icon's centre. The rubber band keeps Qt's code (drawing, auto-scroll, Ctrl/Shift rules): the
view's selection model is an `ExplorerPlateSelectionModel` that, while a band is dragged, keeps only the rows Qt found whose plate
the band touches (libfm's selection slot is connected again to it). Keyboard navigation, Details and List are unchanged (their
selection is not a band over icon cells; Small icons/List are not `IconMode`).

Since when: the band selection by cell is Qt's `QListView::setSelection`, which neither libfm's `FolderViewListView` nor this
project's patches override, and no version up to 0.3.2 replaced the selection model (`git grep setSelectionModel v0.2.5 v0.3.0
add7073d -- pcmanfm` finds nothing), so it has been like this since the first release; the click with a small movement is the same
band. The hover under the label was already right (the plate since wave 7).

Tests: `tests/content/tst_hitplate.cpp` (CTest `explorer-hitplate-dpr-{1,1.5,2}`, light/dark x Extra large/Large/Medium, a fixture
with a folder, short names and a long name, a PNG thumbnail): `emptySpaceUnderAShortLabelIsBackground` (no hover, no tip, the label
still lights), `clickUnderTheLabelDeselects` (with 0-3 px of movement), `bandSelectsOnlyThePlatesItTouches` (band only in the gap
selects nothing during and after the drag; reaching the label selects that item; shrinking back releases it),
`thePlateBesideTheIconIsTheItem` (click selects, right click = one menu of the item, under the label = the background menu, double
click under the label opens nothing, beside the icon opens the folder). `benchBand2000` (manual) measures a band move.

### Hover/selection checked by eye (offscreen captures, light/dark, DPR 1 and 2)
`W17H_CAPTURE_DIR=<dir> tst_hover captureStates` saves, per mode and theme, "hover on an unselected item with two selected" and "hover on a selected one" (and the tips in Details). Checked by eye: Extra large, large, medium, small icons, List and Details, light and dark, DPR 1 and 2: plate over icon + label (whole row in Details), the three selection looks (current, non-current, under the pointer) with the measured border and colour, no clipped label, no ghost plate. DPR 1.5 only by the pixel tests. **Tiles and Content do not exist in the app** (libfm-qt without those layouts): not covered.

## Tests

`tests/content/tst_hover.cpp` (CTest `explorer-hover`, `explorer-hover-clean`, `explorer-hover-fluent-dpr-{1.5,2}`, `explorer-hover-clean-dpr-{1.5,2}`): 62 cases at DPR 1 (54 at 1.5×/2×, where the real-pointer ones are skipped) + `captureStates`, which only runs with `W17H_CAPTURE_DIR`.
* `hoverPlateInEveryMode` (light/dark × xl, l, m, s, list, details): rest without a plate, hover = measured token, neighbour and empty area without a plate, blended corner (no border on hover), arrow cursor;
* `iconModePlateCoversIconAndLabel`: the plate covers the icon **and** the label and stops below it;
* `selectedStates`: non-current, current, hover on a selected one, hover on an unselected one with two selected, inactive window (another window active), hover in an inactive window — fill colour **and** border;
* `detailsHoverIsTheWholeRow`: hover on any column lights the others; nothing beyond the last column;
* `infoTipSizeText`, `infoTipTextMatchesTheVm`, `modelServesTheInfoTip`: tip texts equal to the VM's;
* `infoTipIgnoresSpecialFilesAndHugeFolders`, `helpEventOverAFifoReturnsAtOnce` (F-02): FIFO `.png`/`.txt`, link to a FIFO, `/dev/zero`, a 300 MiB file and a folder of 100,000 entries return in < 200 ms (a watchdog writer releases the reader after 1.5 s: the old code measured 1.5 s instead of hanging the test); the real help event over the item too;
* `selectAllRepaintCostsTheVisibleItems` (F-01): 50,000 selected items, repaint < 120 ms;
* `hoverFollowsAWheelScroll` (Details, Medium, Large), `hoverFollowsAResize`, `hoverFollowsAModeChange`, `hoverFollowsASortAndAKeyScroll` (F-04; cursor still, DPR 1 only: skipped at 1.5×/2×); the mode change already followed before the fix; sorting and scrolling by keyboard fail (RED measured) without the re-read on every `Paint`;
* `infoTipIsTranslated` (F-03): the tip's words in English with the `en` catalogue.
At DPR 1 the pointer is real (`QTest::mouseMove` → `QCursor::pos` → the view's filter). The `offscreen` plugin's screen is 800×600 **device** pixels: at 1.5×/2× most of the window is outside it and the platform does not deliver pointer events, so in those runs the test pins the same state (`explorerHoverRow`) and exercises the part that depends on the DPR, the painting.
The project's 3:1 contrast contract (text over the plate) and `textfit` stay green (`textfit-*`, `explorer-content*`); old tests that read `#d9eeff` or pinned synthetic states with the pointer parked on a row were updated to the measured rule.

## Wave 9, D3: grey background stuck on "Visualizar" (View) and "···" after a menu/dialog (not reproduced offscreen)
Capture of the installed app (`light-pt-16-toolbar-estado-pos-opcoes.png`): after opening a command bar menu and/or the "Opções" (Options) dialog and moving the pointer off the buttons, the hover plate (`QToolButton:hover`, `cmdHover` #f6f6f6 / #323232) stayed on the two menu buttons.
**Attempts (offscreen, `tests/chrome/tst_explorerchrome.cpp`):**
1. `commandButtonHoverIsClearedWhenItsMenuClosesElsewhere` (light/dark × Visualizar/Mais × close by Escape/`close()`): pointer over the button (the plate lights, proven by pixel), click opens the menu, the pointer leaves (`QCursor::setPos` outside the bar) with the popup open, the popup closes. Result: the plate **returns to rest** in all 8 cases (Qt's `closePopup()` redelivers Enter/Leave from `QCursor::pos()`).
2. `commandButtonHoverIsClearedAfterAModalDialogOpenedFromItsMenu`: the same, with a popup item opening a **modal** dialog under the pointer, the pointer leaving while the dialog is open (the blocked window does not receive Leave) and the dialog closing. It also clears in the 4 cases.
(A first version of the test moved the pointer with `QTest::mouseMove(menu, …)`: it does not move `QCursor::pos()` in the popup, the button legitimately stayed "under the mouse"; discarded.)
**Conclusion:** it does not reproduce without a real X server; the most likely cause is the XTest artefact of the capture (the injected pointer leaves through the edge without the popup's ungrab `LeaveNotify` that a physical mouse generates). **No fix made** (clearing the hover on the menu's `hide`/`WindowDeactivate` would be a patch without a proven cause). The two tests stay as a non-regression guard. If the user reproduces it with a physical mouse, the path is an event filter on the button's `QMenu` that resends `Leave` to the button on `hide` when the pointer is not over it.

## Column titles (0.6.0 -> next)
Request: *"on Windows, moving the mouse over the title of the columns [...] highlights the cell"*. Measured again on the Windows 11 VM (pt-BR, 100 %, light and dark);
the numbers the tests read are in `tests/content/header-hover.json`.

### What Windows does
| | Light | Dark |
|---|---|---|
| At rest / divider | `#ffffff` / `#e5e5e5` | `#191919` / `#636363` |
| Text (the same with the pointer over it and held down) | `#4c607a` | `#dedede` |
| **Pointer over the title** | **`#d9ebf9`** | **`#434343`** (an older reading, `#333d4a`, was not reproduced) |
| **Held down** | `#bcdcf4` | `#838383` |
| Corners | all four soft (radius 2) | square |

* Only Details has titles; folders, the Recycle Bin, This PC and the Open dialog look the same. Home and the other modes have none.
* The plate is the whole cell, 25 px tall, over its own divider; the divider of the previous column stays. The first one begins at the edge of the list, 14-15 px to
  the left of the rows. Nothing happens over the empty room beside the last column.
* No fade in or out.
* Where a divider can be dragged, the title that lights up is the one that gets resized (the one on the left), also during the drag.
* With the pointer over it a title also shows a button on the right (15 px, a line and a small "v"). It opens a list with check boxes that filters the folder by
  that column ("A - E", "Today", "Text Document"...).

### What was wrong
`QHeaderView` finds the title under the pointer in `event()`, from the hover events of the header itself. `Qt::WA_Hover` was set on its viewport, whose events never
get there. The main window and the Open / Save dialog had the same line and the same fault; This PC, which paints its own titles, had no such state. The old test
painted a title with an invented "mouse over" state, so it stayed green.

### What the app does now
`explorerTrackHeader()` (`explorercontent.cpp`) serves folders, search results, the Recycle Bin and the Open / Save dialog; This PC has the same rules in
`explorercomputerpage.cpp`. Everything in the table and in the list above is followed, the button included: it is the filter of the column
([column-filter.md](column-filter.md)). Also:
* a title that moves under a pointer that rests (horizontal scrolling, a column that changes its width) is looked up again;
* right to left, Qt hands over each title one pixel to the right of the place it repaints, so repainting one title (also without the pointer) erased the divider
  beside it: the titles are drawn in their place;
* the arrow of the first title is centred as on Windows (it was 4-5 px to the left); in This PC the titles are 25 px tall, as measured (they were 31).

Cost (counted in the tests): moving inside a title repaints nothing; going from one title to the next is one repaint of those two cells; the list is not repainted.
There is no timer.

### Differences and what was not measured
* The resize zone is Qt's, 4 px on each side of the divider; on Windows it goes from the divider to 9 px on its right.
* A column that is dragged: Windows moves it with the pointer and the others make room at once; Qt shows a translucent copy and moves it on release.
* In This PC a click on a title sorts by it, within each group; a second click turns the order around. The first order of a newly clicked column is ascending,
  like the titles of a folder (Windows: not measured there).
* Not measured on Windows: search results in Details, the Save dialog, a window without the focus, the menu of the titles, right to left, 150 % and 200 %.

Tests: `tests/content/tst_headerhover.cpp` (CTest `explorer-header-hover-dpr-{1,1.5,2}`, `explorer-header-hover-trash`): the pointer of the platform and the pixels
of the window, not of a grab, so that a missing repaint shows.
