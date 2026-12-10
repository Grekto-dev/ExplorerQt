# Long file names in the icon views: what Explorer does (wave 61)

Request: "when a file name is too long and is cut with an ellipsis in the default thumbnail view, the whole name is shown".

Every claim below is labelled **MEASURED** (read from the reference VM), **INFERRED** (deduced from measurements, not observed
directly) or **CHOICE** (a decision of this project where Windows was not measured or the app cannot do the same).
Reference: Windows 11 pt-BR VM, 100 % scale, dark theme (light repeated for the key states), 1440x900, window maximised.
Captures were taken with `virsh screenshot` + QEMU input (no automation banner). The PNGs show the Windows interface and stay
outside the repository; only the measurements are quoted here.

## 1. The finding that shapes the work

**MEASURED: Explorer in the reference VM does NOT expand the label of a selected, focused or hovered item.** In every icon view
(Extra large, Large, Medium) a long name stays cut at the same line with the same ellipsis in all of these states:

| State | Large | Medium | Extra large | Result |
|---|---|---|---|---|
| single click (selected, current, window active) | yes | yes | yes | label unchanged, plate only |
| selected + pointer on it (also 6 s later) | yes | – | – | unchanged |
| selected by keyboard (arrows, End) | yes | – | yes | unchanged |
| several items selected (Ctrl+click) / Ctrl+A | yes | – | – | unchanged, no overlap |
| window inactive, item selected | yes | – | – | unchanged (grey plate) |
| item in the last row, touching the bottom of the window | – | – | yes | unchanged, nothing grows or scrolls |
| light theme, selected | yes | – | – | unchanged |
| pointer over an unselected item (icon or label) | yes | yes | yes | plate only |

What does show the **whole name** is the item tip (infotip). That is the behaviour this wave reproduces (sections 3 and 5).
Windows keeps no other "full name" surface in the icon views except the rename editor (F2), which already exists in the app.

## 2. Resting label (name too long for the cell)

| Item | Value | Label |
|---|---|---|
| Lines | **4 lines at most** in Extra large, Large and Medium (the 4th ends with `...`); 15 px line pitch | MEASURED |
| Ellipsis | at the END of the last visible line (`...`, 3 dots), never in the middle | MEASURED |
| Wrapping | at word boundaries; inside a token with no space (`02_Relatorio_anual_...`, no-extension, long-extension names) the line breaks at any character | MEASURED |
| Alignment | centred on the cell | MEASURED |
| Ink width of the text | Large <= 91 px, Medium <= 59 px, Extra large <= 258 px (widest line over the whole fixture) | MEASURED |
| Plate (selected/hover) width | Large 105, Medium 74, Extra large 270 px; plate height grows with the lines: Large 116 + 15 px per extra line (161 with 4 lines), Medium 68 + 15 (113 with 4 lines) | MEASURED |
| Small icons | one line, cut with `...` at the column width | MEASURED |
| Tiles | name on at most 2 lines, `...` at the end of the 2nd | MEASURED |
| Details | one line in the Name column, `...` at the end | MEASURED |
| List, Content | no cut at the column width used (the names fit) | MEASURED (no elision observed) |
| 4 full lines without cut (`05 um nome medio para ter tres linhas no modo grande.txt`) | no ellipsis, nothing different | MEASURED |
| CJK names | break at any character, ellipsis at the end | MEASURED (Extra large, Large) |
| Arabic / RTL | not measured (the VM is LTR pt-BR) | NOT MEASURED |

## 3. The item tip when the label is cut

MEASURED on the same fixture (names with and without spaces, long extension, no extension, a folder, CJK):

| Item | Value | Label |
|---|---|---|
| Name line | the tip starts with the **complete name** when the label is cut (any view: Extra large, Large, Medium, Small, Tiles, Details), followed by the usual lines (`Tipo:` / `Tamanho:` / `Data de modificação:`; folders: `Data da criação:` / ...) | MEASURED |
| No name line | when the whole name is visible in the view (names that fit, including the 4-line name without an ellipsis) | MEASURED |
| Wrapping of the name in the tip | at word boundaries, and at any character inside a long token; maximum box width 413 px (409-413 observed), i.e. text <= ~399 px + 6 px padding each side | MEASURED |
| Box | height 15 x lines + 5 (a 2-line name gives 80 px with the 3 info lines), top-left = pointer + (0, 18), border `#767676`, fill `#2b2b2b`, white ink (dark) | MEASURED (matches `hover-states.md`) |
| Selection does not matter | the same tip appears on a selected and on an unselected item | MEASURED |
| Delay (first tip) | between 1.2 and 1.6 s after the pointer stops (frame resolution ~0.3 s) | MEASURED |
| Delay (next item shortly after) | the tip is back within ~0.3-0.5 s when the previous one was hidden less than ~2 s ago | MEASURED (coarse) |
| Details view, hover over another column of a cut-name row | not measured; the app puts the name line only when the Name cell is the hovered one | CHOICE |
| Keyboard navigation (End key) | Explorer showed the item tip next to the focused item with no pointer movement; the app does not do it | INFERRED / CHOICE: not reproduced |
| Tip delay in the app | Qt's 700 ms stays (decided by the viewport style, outside this wave, see `hover-states.md`) | CHOICE |

## 4. Rename editor (F2, Rename, slow click)

MEASURED: with the item selected, F2 opens an editor that shows the whole name wrapped on as many lines as it needs, the base
name selected (blue selection). It replaces the label.

Owner's screen recording (0.3.2 cycle, Windows 11, Large icons, dark theme, 125 % scale; kept outside the repository): the long
name that "expands over the row below" in it is this editor, not a selection state. Timeline: right click at t = 2.9 s, the
pointer on **Renomear** (Rename), the editor from t = 4.0 s to 7.5 s on a 68-character hash name; a second item is selected at
t = 7.7 s (its label stays cut); a second right click at t = 10.4 s, **Renomear** again, the editor on that item's copy from
t = 11.4 s to 14.0 s (six lines). Both editors were opened from the menu: the recording has no slow click. Measured on the
1920x1020 recording (logical px = recording px / 1.25):

| Property | Windows (recording px) | Logical px | App |
|---|---|---|---|
| Box width | 131 (x 1047..1177), the plate's own width (the selected plate at t = 3.0 s spans x 1047..1176) | 105 (Large) | the plate's width in every icon mode (`explorerCellPlateRect`), so Medium (74 px) and Extra large follow the plate measured in `hover-states.md` |
| Border | 1 px `#ffffff` (dark) | 1 | unchanged: 1 px `#000` light / `#fff` dark (`rename-inline.md`) |
| Fill | `#211e22`..`#202020` (dark) | | unchanged theme fill (`#212121` dark / `#fff` light) |
| Room around the lines | 1 px above and below, about 3 px beside | 1 / 2 | QSS `padding: 1px 2px` on the icon-mode `QTextEdit`, document margin 0 |
| Line pitch | 20 | 16 | the label's line spacing (same font) |
| Height | 104 for 5 lines (498..601), 124 for 6 (498..621): 2 + 20 x lines + 2 | 2 + 16 x lines + 2 | 2 + lines x 16 (the label's pitch: font line spacing, leading 0) + 2: exactly the lines of the name, one line (20 px) for `Nova pasta`. Before, libfm's box filled the label area of the cell (57 px for one line in Large icons; owner's photo of 0.3.2) |
| Position | first line where the label's first line was (ink from y 505 in both frames) | | top = label top - 2 (border + padding), x = plate x |
| Over the row below | yes, the grid does not move | | yes: a child of the viewport raised above it, the grid untouched |
| Selection | base name, `.png` outside | | unchanged (libfm: base name for files, whole name for folders, whole name for dotfiles) |
| Text alignment | centred lines (the last, short line is centred) | | centred (libfm) |

The app's `EditorFilter::fitIconEditor` (`pcmanfm/explorerrenameprompts.cpp`) places libfm's `QTextEdit` there on open (F2, Rename,
slow click, and New > Folder / file, which opens the editor right after creating the item), on every text change (it grows and shrinks while typing) and whenever the list places it again (scroll, resize). CHOICE (not measured): the
box never runs past the bottom of the visible list; a name that does not fit there scrolls inside the box (the caret is kept
visible). Small icons, List and Details keep their one-line editor (`rename-inline.md`); not re-measured in this cycle.

**While the editor is open the item's label is not painted** (both recordings: only the plate around the icon, down to the box's top,
and the box). libfm's delegate always draws the resting label, so `EditorFilter` stacks a plain child of the viewport right under the
box that covers the item's label room (box top to the bottom of the cell / plate) with the list's background; it moves with the box and
hides with it. Before (0.3.3 candidate), a long name erased down to `x` left the old cut lines on the plate around and below the
one-line box. Test `shrunkEditorShowsNoOldLabel` (no ink of the old label outside the box after shrinking and after growing again, the
room the taller box covered over the next row repainted exactly as before, the label back after Esc).

**Second recording (0.3.3 cycle, said to be Medium icons, 1920x1020, 14 s, same chrome and scale as the first: 125 %).** The editor is
open on a 103-`A` `AAAA...txt` name. Measured on the frame at t = 4.0 s: box x 337..467 = **131 px (105 logical)**,
exactly the plate (x 337..467 at y 220); border 1 px white; 9 lines of 20 px (box y 290..473 = 2 + 20 x 9 + 2); **12 `A` per line**;
plate top y 169, i.e. 121 px (97 logical) of icon area above the box; the neighbours' thumbnails are 108 x 61 px. These are the
**Large** geometry of the first recording (plate 131 px, icon area 121 px from 377 to 498, thumbnails 108 px wide) and of the reference VM
(Large plate 105 logical), not the VM's Medium (plate 74, icon area ~53: 92 and 66 px at 125 %). So the recording confirms the rule
"box = the plate of the mode" and the Large width; it gives no new Medium measurement. The app keeps Medium = the 74 px plate (about 9
`A` per line); Extra large keeps the plate rule too (not measured). If the owner's Medium really has a 105 px plate, the whole Medium
cell differs from the VM, not just the editor: to be measured with View > Medium icons visible in the recording.

**Slow click** (Windows behaviour, not in the recording): a single left click, without modifiers and without dragging, on the
LABEL of the item that is already the only selected one and the current one opens the same editor once the double-click interval
has passed with no second click. A double click still opens the item; a click on the icon, on one of several selected items, or the
click that activates the window does not rename. The single-click activation option turns it off. `ExplorerRename::trackSlowClick`
(fed by `View::eventFilter` before the plate routing); its single-shot timer only runs from such a click to the end of the
double-click interval.

Before and after the editor, while the item is only selected (with or without focus) or hovered, the label stays cut, as in
section 1 (`selectingOrHoveringACutLabelDoesNotGrowIt`). Tests: `tests/content/tst_renameeditor.cpp` (DPR 1 / 1.5 / 2, light and
dark, Extra large / Large / Medium).

## 5. What the app does (this wave)

* The label is libfm-qt's `FolderItemDelegate` (icon + up to 3 lines, `...` at the end of the last one). Windows allows 4 lines;
  the app keeps libfm's 3 (changing it moves the grid): **CHOICE / known divergence**, unchanged. Small icons and List in the app
  size each item to its own text and never cut it (Windows cuts Small icons at a column width): **known divergence**, unchanged,
  so those modes never get a name line.
* `explorerShowItemTip` (`pcmanfm/explorercontent.cpp`, help event of the item views) puts the complete name, wrapped to <= 399 px,
  as the first lines of the tip **only when the label of that item is cut** in the current view. `explorerLabelIsCut()` decides:
  icon modes = libfm's own layout (`FolderItemDelegate::drawText` step by step: the lines that fit under the icon at the cell
  width, cut exactly when a further line does not fit); Details = the name is wider than its text rectangle, and only over the
  Name cell (**CHOICE**: the other columns keep the usual lines). The name goes through `explorerSafeText` (no forged lines, no
  bidi controls), then every line of the tip wraps at 399 px (`explorerWrapTipName`: word boundaries, anywhere inside a token with
  no space; **MEASURED** for the name and the long `Tipo:` line, **INFERRED** for the other lines).
* It runs for the ONE item under the pointer, on the help event. Nothing runs per item, at rest, on paint or on Ctrl+A: a test
  counts the calls (0 with 600 items selected and repainted, 1-3 for one help event) and a CPU-time test shows the cost of one
  decision does not depend on the folder (13 us per call in a Debug build with 5 or 50 000 items). Idle cost: 0.
* Labels are NOT expanded on selection or hover: Explorer does not do it in the reference VM, and an expansion would be a
  second behaviour with its own cost on large selections. A test pins it (no pixel below the cell changes when a cut label is
  selected or hovered).

Open decision for the owner: if the Windows they use DOES grow the label of a selected item (older builds did), tell us the
Windows build and we measure that build; the expansion would be implemented only for the selected items inside the viewport.

Tests (`tests/content/tst_hover.cpp`, CTest `explorer-hover*`, DPR 1 / 1.5 / 2, light and dark): `tipStartsWithTheWholeNameWhenTheLabelIsCut`
(Extra large, Large, Medium, Details: ASCII with and without spaces, no extension, long extension, CJK, Arabic, emoji, a name with a
newline, a folder; names that fit get no extra line; box 15 x lines + 5, <= 413 px), `cutDecisionMatchesTheDrawnLabel` (the decision
equals "a line of the text was left out of the lines really painted", counted from the grab), `detailsTipOverAnotherColumnKeepsTheUsualLines`,
`selectingOrHoveringACutLabelDoesNotGrowIt`, `tipNameWrapsAtWordsThenAnywhere`, `ctrlAAndPaintRunNoCutTestAndTheTipRunsOne`,
`cutTestCostDoesNotGrowWithTheFolder`. RED on the base behaviour (no name line): 8 + 3 failures. Mutations, each killed by at least one
slot: never cut, always cut, no wrapping, name without safe text, wrong fit (+17 px), name line over every column, cut test inside the
paint loop, label that grows when selected.

Performance (CPU time of the app, pinned core, 6 runs each of the base build and this build, interleaved, Debug builds, host load 6-9;
the bench of `docs`-external harness `bench.py`, step names as in it): the paint and scroll path is untouched (the diff only adds code
reached from the help event), and the numbers agree: `malloc` counts are equal to 0.1 % in every step; CPU medians, with the 10 ms
resolution of the clock and the load, overlap.

| step (50 000 items) | CPU s before (median, min..max) | CPU s after | mallocs k before / after |
|---|---|---|---|
| view-icons | 0.145 (0.12..0.22) | 0.160 (0.12..0.20) | 28.83 / 28.82 |
| scroll100-icons | 0.155 (0.13..0.21) | 0.150 (0.13..0.17) | 71.69 / 71.67 |
| select-all (Ctrl+A, first paint) | 0.345 (0.30..0.39) | 0.350 (0.30..0.46) | 306.90 / 306.88 |

No gain is claimed and no regression is measurable at this resolution.

## 6. Evidence and state of the VM

Outside git: `.state/p8/w61/vm/` (captures, `MANIFEST.sha256`), `.state/p8/w61/tools/` (QEMU input helpers, measurements).
The fixture was `C:\Users\pedro\w61-fullname` (55 items: 53 files and 2 folders, names from 9 to 230 characters, one in Japanese); it was deleted at the end (permanent delete, not through the Recycle Bin: the Recycle Bin still holds 0 items). Initial
state (theme dark, 0 Explorer windows, 0 items in the Recycle Bin, privacy boxes untouched) was restored; the VM was shut down
with `virsh shutdown`.

NOT MEASURED: 125/150/200 % scale, Arabic/Hebrew names, the tip while a drag is running, the exact tip delay curve (a guest-side
recorder would be needed), per-folder differences in the Content view.
