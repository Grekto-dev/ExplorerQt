# Details pane and the "Detalhes" (Details) button (phase 8, items 10 and 12)

Reference: the VM's Windows 11 (pt-BR, 1440×900, 100 % physical), by captures only, light and dark. Material in `.state/p8/details-ref/` (`REPORT.md`, `MANIFEST.md` with SHA-256, `full/`, `data/`). Implementation: `pcmanfm/explorerdetailspane.{h,cpp}`; tests: `tests/details/tst_explorerdetails.cpp` (CTest `explorer-details-*`).

## What Windows does (measured)

UI strings measured on the pt-BR Windows are kept in Portuguese and glossed in English on first use.

| Item | Measurement (physical px at 100 %) |
|---|---|
| Shortcut | `Alt+Shift+P` opens and closes the pane (captured in both directions); the button does the same |
| Button | 92×36 at (1328, 95): 6 px above, **4 px below** (down to the bottom line of the bar), 12 px to the right edge; all bar buttons occupy y 95–130 |
| Button states | normal / hover / pressed only change the background (dark 25 / 39 / 34); **pane open = pane closed** (0 px difference); releasing outside cancels |
| Tooltip | "Mostrar ou ocultar o painel de detalhes." (Show or hide the details pane.) |
| Pane | no "Detalhes" header at the top: it starts with the preview area (220 px high, dark background 34 / light 249), then the card (dark 25 / light 255) |
| Separator | 3 px (x 1130–1132), 1 px center line (dark 43 with 32 beside it; light 247); ↔ cursor only on the tested center px |
| Width | default = minimum = **302 px** (separator + 299); dragging to the right locks at the default; measured maximum 1059 px (the list is left with 205 px); Windows stores the state in `DetailsContainer` (1 open / 2 closed) and `DetailsContainerSizer` |
| Preview | image: fits in the 299×220 rectangle keeping the aspect ratio, **enlarged** when smaller (16×16 → 220×220 smoothed); other types: 96 px icon centered (center y = 110) |
| Title | 16 px semibold, 20 px margin; files: 32 px icon on the left (text at x=61) and a single line, elided with "…" at the end; others: no icon, wraps into 21 px lines |
| Buttons | "Compartilhar" (Share) (files only) and "Propriedades" (Properties): 29 px high, 12 px text, 16 px icon, 4 px radius, dark fill 39 / light 255 |
| Rows | label on the left (1/3 of the width), value right-aligned, 12 px, 22 px pitch; secondary color (203 / 97); label and value elided at the end |
| Information box | no selection or several items: 1 px border (41 / 240), radius 4, "i" icon, 14 px text wrapped into 18.5 px lines |

### Content by type (exact order and labels)

* **File**: title (with icon) · `Compartilhar` · `Detalhes` (Details) · Tipo (Type) · Tamanho (Size) · Local do arquivo (File location) · Data de modificação (Date modified) [· Dimensões (Dimensions)] · `Propriedades`.
  Images gain `Dimensões` (`640 x 480`, with a lowercase "x" between spaces); audio gains `Comprimento` (Length) and `Taxa de bits` (Bit rate).
* **Folder**: title (no icon) · `Detalhes` · Tipo `Pasta de arquivos` (File folder) · Local do arquivo · Data de modificação · `Propriedades` (no Compartilhar, no Tamanho).
* **Drive (This PC)**: Tipo · Espaço usado (Used space) (`84%`) · Espaço livre (Free space) · Tamanho total (Total size) · Sistema de arquivos (File system) · Status do BitLocker (BitLocker status) · `Propriedades`.
* **Several items** (any mix, up to two images): card-stack icon · `N itens selecionados` (N items selected) · box "Selecione um único arquivo para obter mais informações e compartilhar seu conteúdo de nuvem." (Select a single file to get more information and share its cloud content.)
* **Nothing selected**: the location's icon · `<nome> (N itens)` (<name> (N items)) · the same box (Home, Gallery, Network, Recycle Bin, This PC, any folder).
* **Size**: 3 significant digits, truncated: `0 bytes`, `1 bytes` (no singular), `1023 bytes`, `1,00 KB`, `2,37 KB`, `46,2 KB`, `430 KB`, `1,00 MB`, `1,46 GB`.
  **A single formatter** (`ExplorerDetails::formatSize`) for the pane and for the This PC page (`explorerComputerSizeText` calls it): no thousands grouping ("1000 bytes", not "1.000 bytes"), "1 bytes", unit switch at **1024** (measured: 1023 bytes / 1,00 KB; 1 MiB = 1,00 MB). **NOT MEASURED**: 1000–1023 KB (follows the 1024 threshold; the old page switched at 1000).
* **Used space**: integer **rounded up**. The VM showed 84 % for the disk whose truncated texts (62,8 GB / 10,3 GB) bound the real usage to 83.44–83.63 %: only the ceiling gives 84 across the whole interval (the nearest would give 83 for part of it; truncation, 83). A single measured point: it **does not distinguish "up" from "nearest"** for other values (declared). Before: it truncated (83 %).
* **Date**: `dd/MM/aaaa HH:mm` (the pt-BR pattern: day/month/year hour:minute). **Type** of an unknown extension: `Arquivo XYZ` (XYZ file); without an extension: `Arquivo` (File).

## What the app does now

* **Button** (`explorerDetails`): enabled, checkable (`checked` = pane open), 92×36, shortcut `Alt+Shift+P`, Windows tooltip. The active state does not change the button (`QToolButton[plainChecked="true"]:checked` returns to the normal background; hover and pressed continue).
* **Item 12 (spacing)**: the `QToolBarLayout` margins of the command bar are pinned at (left 8, top 6, right 12, bottom 4+1 of the line) by `ExplorerDetails::pinCommandBarMargins`. `QToolBarLayout` applies transposed `contentsMargins()` in a horizontal bar ("left" = distance from the top, "top" = distance from the left), so the stored values are `(6, 8, 14, 5)`. **Why 14 and not 12**: measured by probe on Qt 6.8.3 (test `detailsButtonGeometryMatchesWindows`), the right margin appears **2 px smaller** than the stored one (12 left 10 px to the edge); the `QToolBarLayout` source is not on this machine to cite the line, so the exact reason **was not traced**; the measurement stands, and the test pins the 12 visible px at DPR 1, 1.5 and 2.
  The pin reapplies the margins **synchronously** (in the filter, before `LayoutRequest`/after `StyleChange`/`Show`/`Polish`, and once more at 0 ms after `StyleChange`): there was no frame with the style's margins on a theme change. With 4 probe triggers (bar QSS twice, light/dark palette) Qt 6.8.3 did **not** reset the margins (test `commandBarMarginsAreRestoredBeforeTheNextLayoutNotOnATimer`, a regression guard: it also passed before the fix; the flicker itself **was not reproduced**).
  Before, the buttons sat 8 px from the top and **2 px** from the bottom line. The `padding-top:4px` of the buttons' QSS keeps glyph and label where the VM measured them (the plate rose 2 px, the drawing did not).
  The left padding of Details is **7 px** in the QSS (`QToolBar#explorerCommands QToolButton#explorerDetails { padding-left:7px }`; it was 2): with the glyph's 3 px of slack inside the 20 px box the drawing lands at **+10 px** from the button, as on Windows (the previous version of this document said 8: wrong).
  Test `detailsButtonGeometryMatchesWindows` at DPR 1, 1.5 and 2: 92×36, 6 / 4 / 12 (logical), all buttons in the same vertical rectangle.
* **Pane** (`ExplorerDetailsPane`): to the right of the side+list group, full height; draggable 3 px separator (`explorerDetailsGrip`, ↔ cursor), width between 302 and `window − side − 205`; vertical scrolling when the content is larger; follows the current selection, model and tab (selection, rename, new folder, tab/folder switch update within one event cycle; hidden it costs nothing).
* **Real properties**: GIO/libfm (`FileInfo`: localized MIME type, size, modification date, folder), dimensions with `QImageReader::size()` (header only), thumbnail through the existing `Fm::ThumbnailJob` (XDG cache). **Drive**: only the This PC page selects drives, and the pane uses the page's data (`describeComputerPage`: GIO source, asynchronous capacity) — Tipo · Espaço usado · Espaço livre · Tamanho total · Sistema de arquivos; the old branch of `describe()` (synchronous `QStorageInfo`/`statvfs` on a mount point) was dead code and was **removed**. CD/DVD (as on Windows) has no "Espaço usado" row.
* **Work off the interface thread** (review): (1) the **thumbnail** (hero) runs in its own 1-thread pool (`previewPool()`), not in libfm's single queue that the folder uses for hundreds of thumbnails (the preview only showed up when the folder finished); (2) the **image is identified by path + mtime + size**: the same file never starts a 2nd job (neither while the 1st runs, nor afterwards), a rewritten file gets a new preview and the old one of the same path stays on screen until the new one arrives (no flicker); (3) the job is **cancelled** (`g_cancellable_cancel` on the stored `GCancellable`, never through the object, which may already have been destroyed on the thread) when the selection changes, the pane is hidden or destroyed; (4) the model's `dataChanged` only reacts if it touches **selected rows** (ranges of the `QItemSelectionModel`, without scanning the model); (5) multiple selection uses only the **count** (`describeMany`), `selectedFiles()` is only called with 1 item; (6) the **dimensions** are read by a task in `dimensionsPool()` and the "Dimensões" row enters when it arrives; SVG larger than 1 MiB (`kMaxSvgBytesForDimensions`) and `.svgz` are never measured (QtSvg reads the whole document). Test counters: `refreshCount()`, `previewJobsStarted()`, `previewJobsCancelled()`, `dimensionJobsStarted()`.
* **Persistence**: `[Window] DetailsPaneVisible` and `DetailsPaneWidth` (default 302) in `Settings`. The stored width is restored with `restorePaneWidth` (**integer** value, not limited by the window, which does not yet have its final size, and without emitting `paneWidthChanged`); the displayed width = the desired one limited by the window **as of now** and follows the window in both directions. Before, a saved 700 came back as 555 (limited by the initial window) and the limited value was written over it. Test `restoredWidthSurvivesTheWindowReachingItsFinalSize` (700, 1920 window).
* **Theme**: measured colors of both schemes, read at every paint (`ExplorerAnimation::darkMode()`), so they follow the live switch; Clean and Fluent use the same icons as the app (`ExplorerIcons`), DPR 1 / 1.5 / 2 without fractional pixels on the separator line.
* **Text without clipping**: each text is its own widget (`CellWidget`) that declares the elision to the audit (`TextFitCell::elideAtEnd`, elision at the end like Windows) and carries the full text in the tooltip; `Compartilhar` shows "Compartilhar (indisponível nesta versão)" (Share (unavailable in this version)) and is dimmed, like the bar's button.

## App × VM comparison (private Xephyr, 1432×852, 100 %, light and dark, Clean and Fluent)

App captures in `.state/p8/details-ref/app/{antes,depois}/` (`antes` = before, `depois` = after; `cap2.py`/`cap.sh` in the worktree's `.state/`), measured with the same ink bands as the VM captures (the app window draws the 1 px border inside, so the pane is 1 px to the left of the VM's; the numbers below already discount that):

| Measurement | VM | App after | App before |
|---|---|---|---|
| Details button (hover plate) | 92×36, 6 / 4 / 12 | **92×36, 6 / 4 / 12** (light and dark) | disabled, no plate; ink 2 px from the bottom line (buttons 8 px from the top) |
| Compartilhar (file) | y 424–452, x 1154–1272 | **identical** | — |
| Propriedades | y 636–664 (png), 527–555 (folder) | **identical** | — |
| "Detalhes" header | y 489–497 | **identical** | — |
| Rows | y 517, 539, 561, 583, 605 | identical (±1 px of ink) | — |
| Information box | y 420–520, x 1154–1410 | **identical** | — |
| Title | y 388–403 (no icon) | identical; with icon: ink 1 px higher (the app's icon is larger) | — |
| Elided labels | "Local do arqui…", "Data de modi…" | same | — |

Differences that remain: the title's 32 px icon has more ink than Windows'; text in English in the captures because the capture environment is `C.UTF-8` (the MIME types come from shared-mime-info in the session language); "Compartilhar" dimmed (no back end); no "Comprimento/Taxa de bits".

## NOT MEASURED / declared differences

* **Animation** of opening/closing: captures at ~0.3 s per frame catch no intermediate frame of the pane (it appears complete between 0.4 and 0.8 s); the app shows and hides without animation.
* **Comprimento and Taxa de bits** (audio/video): the app has no media backend (no QtMultimedia/GStreamer/ffprobe in the build); the rows are **omitted**, not invented.
* **Status do BitLocker**: does not exist on Linux; the row is omitted on drives.
* **Creation date**: the Windows pane only shows "Data de modificação"; the app follows Windows.
* **Hover/pressed of the pane's buttons** (`Compartilhar`, `Propriedades`): not captured; the app uses its own nearby backgrounds (NOT MEASURED).
* **Separator cursor**: only the center pixel (x 1131) was tested; the app uses a 3 px area.
* **Maximum width**: measured at 100 % in a 1432 px window; the app derives it from the window (side + 205 px of list).
* **Default width on a clean Windows install**: the value stored before first use (277) is smaller than the minimum; only the open pane (302) was measured.
* DPR 1.5 and 2 on Windows: not measured (the VM is at 100 %); in the app the logical values are the same and the separator line has `max(1, round(dpr))` physical px.
* The "Local do arquivo" text on Windows uses localized names (`C:\Usuários\Público`); in the app it is the real Linux path.
* PDF/video/document preview: Windows shows the icon (PDF) or the content's thumbnail; in the app whatever the `ThumbnailJob` generates applies.
* Labels "Local do arquivo", "Data de modificação": the Windows text is elided at 1/3 of the width ("Local do arqui…") and the app does the same.
* Pre-existing and out of scope: the `explorerStatusTotal` label of the status bar ("9 itens", 16 px text in 15 px) is flagged by the text audit when the whole window is audited; the pane's audit is done on the pane only.
