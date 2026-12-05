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

## 4. Rename editor (F2)

MEASURED: with the item selected, F2 opens an editor that shows the whole name wrapped on as many lines as it needs, the base
name selected (blue selection). It replaces the label. This already exists in the app (`rename-inline.md`); nothing changes.

## 5. What the app does (this wave)

* The app's label is libfm-qt's `FolderItemDelegate` (icon + up to 3 lines, `...` at the end of the last one). Windows allows 4
  lines; the app keeps libfm's 3 (changing it moves the grid): **CHOICE / known divergence**, unchanged.
* The item tip (`explorerShowItemTip`) puts the complete name, wrapped to <= 399 px, as the first lines of the tip **only when the
  label of that item is cut** in the current view: the same test the delegate uses (icon modes: the lines that fit under the icon
  at the cell width; list/compact/details: the text is wider than its rectangle). It is evaluated for the ONE item under the pointer,
  on the help event; nothing runs per item, at rest or on paint (0 ms/s idle, no cost with Ctrl+A on 50 000 items).
* Labels are NOT expanded on selection or hover: Explorer does not do it in the reference VM, and an expansion would be a
  second behaviour with its own cost on large selections.

Open decision for the owner: if the Windows they use DOES grow the label of a selected item (older builds did), tell us the
Windows build and we measure that build; the expansion would be implemented only for the selected items inside the viewport.

## 6. Evidence and state of the VM

Outside git: `.state/p8/w61/vm/` (captures, `MANIFEST.sha256`), `.state/p8/w61/tools/` (QEMU input helpers, measurements).
The fixture was `C:\Users\pedro\w61-fullname` (55 items: 53 files and 2 folders, names from 9 to 230 characters, one in Japanese); it was deleted at the end (permanent delete, not through the Recycle Bin: the Recycle Bin still holds 0 items). Initial
state (theme dark, 0 Explorer windows, 0 items in the Recycle Bin, privacy boxes untouched) was restored; the VM was shut down
with `virsh shutdown`.

NOT MEASURED: 125/150/200 % scale, Arabic/Hebrew names, the tip while a drag is running, the exact tip delay curve (a guest-side
recorder would be needed), per-folder differences in the Content view.
