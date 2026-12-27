# Size of file, folder and drive icons (wave 25)

User request: in "Ícones grandes" (Large icons) the file types showed very different visual sizes (small `.mp4`, large and wide `.pdf`, large and dark `.ps1`,
`.txt` with a narrow sheet). This document measures the problem, measures the Windows rule and describes the normalization done **once**, at
render time, downstream of the three layers of the Windows theme (own redraw → downloaded Hayden → Fluent) and of Fluent.

## Measured causes

1. **Each source has its own margin and proportion.** "Portrait" sheet of the `.ico` files (ink of 0.875 of the box), almost square illustration (`file-ps1` of the redraw:
   103×106 of 106), SVG with a wide margin (Fluent: 0.75 of the box), 24 px grid glyphs.
2. **The libfm path did not enlarge the bitmap.** The file views asked the freedesktop theme generated from the `.ico` files for the icon; there each frame is a fixed-size entry
   and Qt **never enlarges** a frame: for a 96/106 px box it delivers the 64 px frame and centers it. Measured (`iconsheet` with
   `ICONSHEET_THEME_PATH=1 EXPLORER_ICON_FRAME=0`, Windows, light, 106 px box, ink width×height):
   `video` **45×58**, `text-document` **45×58**, `executable` **64×48** (a 64 box!), `folder` **56×44**, against `pdf` (SVG, resized) **75×94**,
   `code` 71×94 and `file-ps1` **101×105**. That is the user's ~40 px `.mp4` in the screenshot next to the ~75 px `.pdf`.
3. **Thick outline in the redraw.** The `product_paint` rule of `icons/clean/palette.json` widened the outline of the redrawn sheets (`document-word`,
   `spreadsheet`, `presentation`, `code`, `csv`…) from 1/3 to 12 units of 256 (4.7 %), with navy ink: in the 106 px box, a ~5 px stroke
   against the ~1 px stroke of the `.ico` files. Now 4 units (≈1.7 px at 106 px; 0.75 px at 48 px; Hayden's `.ico` has 3 units, in gray ink; the navy color stays the same and the 3:1 contrast against the light sheet is kept).

**The hand-drawn variants and the frame.** For a sheet asked at 20 to 32 px, what is framed is its `@32` drawing, also when the frame redraws it a little
smaller (30 to 32 px of ink against 28 at 32) and at 20 and 24, which have no drawing of their own: the large art has hairlines, and before this rule a
text file was a blank page there. `text-document` is nothing but its lines, so it keeps that drawing up to 48 px (Medium icons, Tiles) and takes the
`@16` one at 20. Above that, and for the other categories, a variant reaches the screen only when its ink already is the frame of that size; otherwise the
large art is redrawn to fit. The sheets of `audio`, `video`, `image` and `file-ps1` are drawn to the frame (`theHandDrawnSmallVariantsReachTheScreen`,
`tst_iconsizing`); the text document and every place that shows a file are in `aTextFileKeepsItsLinesOnEverySurface` (`tst_windowstheme`). The `@16` of
`file-config` and `pdf` is still not used.

## Windows rule (measured on the VM, 2026-11-29)

`IShellItemImageFactory` (`SIIGBF_ICONONLY`, no thumbnail) for 44 items of a fixtures folder at sizes 16/24/32/48/96/106/256, plus Explorer screenshots
in "Ícones grandes", "Extra grandes" (Extra large), "Médios" (Medium), "Pequenos" (Small), "Lista" (List) and "Detalhes" (Details) (the "Ícones grandes" one matches the API pixel by pixel:
96 px box). Ink = alpha > 16. Data in `.state/p8/w25-ref/icons/` (`RESUMO.md`, `MANIFEST.md`, `shell-api*/`, `shell-api-measure.csv`); none of it
is in the repository (Windows artwork).

| category | examples | ink at 96 px | at 256 px | at 48 px | at 16 px |
|---|---|---|---|---|---|
| sheet (portrait) | txt, mp4, mp3, png, docx, json, sh, py, no extension | 64×84 (height 0.875; margin 6 px = 6.25 %) | 167×224 | 32×42 | 12×16 |
| sheet, `pdf` | pdf | 68×84 | 179×224 | 36×42 | 16×16 |
| folder | folder, special folders, Documents… | 84×67 (width 0.875) | 224×176 | 42×33 | 16×13 |
| compressed file | zip, 7z, rar | 86×67 (width 0.90; it is a folder with a zipper) | 227×176 | 43×33 | 16×14 |
| application | exe, bat, cmd | 96×72 (width 1.00) | 256×192 | 48×36 | 16×12 |
| equipment | This PC 84×75, Recycle Bin 72×84, C: drive 87×69 | | | | |
| Windows' own exceptions | html, svg, url, xml, js, vbs, ps1 (Edge / WSH / PowerShell icons) | ~96×96 | | | |

Margins: 16 px → 0 (the ink fills the box), 24 px → 2 px (0.917), ≥ 32 px → 0.875 (6.25 % on each side), centered on both axes (vertical center
0.49–0.50). All of this holds equally in "Ícones grandes" (96 px), "Extra grandes" (256), medium (48), small/list/details (16): "Lista" and "Detalhes" at
16 px repeat 12×16 / 16×13 / 16×12 (`icons/details-16px-measure.txt`).

## Implemented rule

`pcmanfm/explorericonframe.{h,cpp}` (`IconFrame::normalize`) is the single point: `ThemedSvgEngine::rasterize` (`explorericons.cpp`), after the layer
has answered and before painting.

- **Categories** (`tools/icons/gen_icon_frames.py` → `pcmanfm/explorericonframe_table.inc`, 183 names between roles and freedesktop aliases): `Folha`,
  `Pasta`, `Equipamento`, `Aplicativo`; the interface glyphs (command bar, navigation, window, expanders, badges and the `home` house of Home/address bar) are **not** touched (exact sizes; the measured geometry of the address bar depends on this).
- **Frame**: the largest dimension of the ink measures `frameFraction(category, px)` · box (1.0 up to 16 px; 0.917 at 24; 0.875 from 32 on; `Aplicativo` + 6.25 %
  with at most `(px-2)/px`), proportion kept, centered. Portrait sheet → height = frame; folder/equipment → width (or height) = frame.
- **It rescales the SOURCE, never a ready-made bitmap**: the vector is redrawn at the size that puts the ink in the frame; for the `.ico` the nearest **larger** frame is used
  (`WindowsIcons::bestFrame`), reduced with smoothing, and at 64 px or less the size is searched 1 px at a time (each frame has its own margin and hinting). If the ink of the
  native frame is already within 1.5 % / 0.5 px it is only centered, with the hinted pixels of that size.
- **Cache** by (role, box in device pixels, DPR, scheme, layer, epoch) in each engine; the epoch goes up at every `installTheme()`, so switching
  theme/scheme/re-download recomputes. The DPR enters as device pixels: the 16/24 px frames are the physical-pixel ones, as on Windows.
- **The `.ico` files are not touched**: nothing is written; the test checks the hash of the cache tree before/after drawing everything.
- **All surfaces**: the ones that already used `ExplorerIcons::icon` (side pane, Home, This PC, address bar, tabs, dialogs, Preferences) go
  through the point unchanged; the ones that asked for libfm's `QIcon` (file list in the 6 modes, details pane, properties, confirmation prompts, recent
  menu) use `ExplorerFileIcon::fromInfo` (`explorerfileicon.cpp`), which translates the GIcon names to `ExplorerIcons::icon` (same name order as libfm).
  **Image/video thumbnails (QImage) do not change.** `ExplorerFileIcon` also skips badges (`emblem-*`, the arrow libfm lists second for a `.lnk`) and translates `application-x-ms-shortcut` → `shortcut` and `application-x-powershell` → `file-ps1`, which have their own artwork (without this the `.lnk` became just the arrow and the `.ps1` the blank sheet). Badges (shortcut, lock, cloud) are still drawn by the delegate at 1/2 of the frame's icon.

## Before → after (Windows and Fluent, light, dpr 1, 96 and 16 px box)

"Before" = what the layers give on their own through `ExplorerIcons::icon` (`EXPLORER_ICON_FRAME=0`); the numbers for the real libfm path are in the causes section
(the user's worst case: `.mp4` 45×58 against `.ps1` 101×105, ratio **1.8** in ink height; now 70×92 and 70×92 at 106 px). Ratio = longer side of the largest/smallest
ink in the same category; the largest discrepancies before were `file-ps1` 96 against `audio` 84 (Windows sheet, 1.14), `usb` 80 against `optical-drive` 90
(equipment, 1.12) and `executable` 96 against `font` 84 (application, 1.14). Fluent: `disk-image` 72 against `code` 84 (sheet, 1.17) and `pictures` 72 against `folder-open` 84 (folder, 1.17).

| theme | size | category | n | smallest ink (px) | largest ink (px) | max/min ratio | area ratio |
|---|---:|---|---:|---|---|---:|---:|
| windows | 16 | sheet | 24 | 14 `pdf` → 16 `audio` | 16 `audio` → 16 `audio` | **1.14 → 1.00** | 1.35 → 1.17 |
| windows | 16 | folder | 26 | 14 `pictures` → 16 `archive` | 16 `archive` → 16 `archive` | **1.14 → 1.00** | 2.67 → 3.04 |
| windows | 16 | device | 11 | 14 `drive` → 15 `drive-system` | 16 `computer` → 16 `computer` | **1.14 → 1.07** | 2.39 → 1.96 |
| windows | 16 | app | 4 | 15 `file-bat` → 15 `file-bat` | 16 `executable` → 16 `executable` | **1.07 → 1.07** | 1.15 → 1.15 |
| windows | 96 | sheet | 24 | 84 `audio` → 84 `audio` | 96 `file-url` → 84 `audio` | **1.14 → 1.00** | 1.42 → 1.25 |
| windows | 96 | folder | 26 | 84 `desktop` → 84 `archive` | 90 `shared-folder` → 84 `archive` | **1.07 → 1.00** | 1.49 → 1.15 |
| windows | 96 | device | 11 | 80 `usb` → 83 `recycle-bin-full` | 90 `optical-drive` → 84 `computer` | **1.12 → 1.01** | 2.04 → 1.85 |
| windows | 96 | app | 4 | 84 `font` → 89 `file-msi` | 96 `executable` → 90 `executable` | **1.14 → 1.01** | 1.33 → 1.04 |
| fluent | 16 | sheet | 15 | 12 `disk-image` → 16 `audio` | 15 `unknown` → 16 `audio` | **1.25 → 1.00** | 2.28 → 2.59 |
| fluent | 16 | folder | 15 | 12 `pictures` → 16 `archive` | 15 `folder-open` → 16 `archive` | **1.25 → 1.00** | 2.50 → 3.17 |
| fluent | 16 | device | 6 | 12 `optical-drive` → 16 `computer` | 14 `computer` → 16 `computer` | **1.17 → 1.00** | 1.33 → 1.51 |
| fluent | 16 | app | 2 | 12 `executable` → 16 `executable` | 14 `font` → 16 `executable` | **1.17 → 1.00** | 1.19 → 1.71 |
| fluent | 96 | sheet | 15 | 72 `disk-image` → 84 `audio` | 84 `code` → 84 `audio` | **1.17 → 1.00** | 2.76 → 3.22 |
| fluent | 96 | folder | 15 | 72 `pictures` → 84 `archive` | 84 `folder-open` → 84 `archive` | **1.17 → 1.00** | 3.43 → 3.46 |
| fluent | 96 | device | 6 | 72 `optical-drive` → 84 `computer` | 82 `trash` → 84 `computer` | **1.14 → 1.00** | 1.30 → 1.61 |
| fluent | 96 | app | 2 | 72 `executable` → 90 `executable` | 81 `font` → 90 `executable` | **1.12 → 1.00** | 1.31 → 1.72 |

(The **area** ratio of the ink between icons of a category goes up a little in Fluent after the frame because stroke glyphs occupy less area than the full
illustrations; the height/width, which is what the eye compares, stays within ≤ 1 %.)

`file-ps1` at 106 px: 101×105 → 90×93 (the illustration of 1.0 of the box moved to the sheet's frame). At 16 px the `.ico` result can end up 1 px below the frame (ratio ≤ 1.07).

## Inferred (not measured)

- The extra 0.0625 factor for `Aplicativo` (Windows fills 1.00 of the box; here 0.9375 so the ink does not touch the edge). The Windows exceptions (html/svg/url/
  xml/js/vbs/ps1 filling the whole box) were **not** copied: the corresponding roles (`file-web`, `file-url`, `file-ps1`, `code`) follow the sheet rule,
  as the user asked for "padronizar" (standardize).
- The linear interpolation of the factor between 16, 24 and 32 px (Windows was only measured at those sizes and at 48, 96, 106, 256).
- The "Equipamento" (computer, drives, Recycle Bin, network) frame is the same 0.875 as the folder; Windows shows 0.875 to 0.92 (drive 87/96).
- The category of roles with a Fluent-only name follows the map in `gen_icon_frames.py`; freedesktop names that no role knows still have no frame.

## Known limits

- **Sharpness of the `.ico` files**: the frames go up to 256 px. A downloaded role only goes past 256 px if the device box is larger (256 px at DPR 2 = 512 px: the 256
  frame is enlarged 2×, softer than the redraw/Fluent SVG, which is redrawn). Nothing is enlarged beyond that without notice: this is the notice. The
  `edgeStep` test measures sharpness only on the vector layers in those cases. At 106 px the reduced 256 frame is used (always sharp).
- At 16 px the `.ico` result is the hinted 16 frame (or 20/24 reduced) and can end up 1 px smaller/larger than the frame (1.5 px tolerance in the tests).
- The 3:1 contrast of the redrawn outline at 16/32 px depends on the hand-drawn `@16`/`@32` frames, which did not change.

## Tools and tests

- `tests/iconsizing/iconsheet.cpp` (target `iconsheet`, not a test): `iconsheet <roles.json> <cache icons-windows> <saida> [dprs]` → `measure.csv` (one record per
  theme × scheme × role × size × DPR: ink box, area, center of mass), `sheet-*.png` (contact sheet) and `strip-*.png` (the user's types at 96/48/24 px).
  `EXPLORER_ICON_FRAME=0` = before; `ICONSHEET_THEME_PATH=1` = the previous freedesktop theme path.
- `tests/iconsizing/tst_iconsizing.cpp` (CTest `icon-sizing`): all file/folder/drive roles in Windows (deterministic `.ico` fixture with different margins and
  proportions per file, or the real cache with `W25_REAL_ICONS=<dir>`) and Fluent, light/dark, 16–256 px, DPR 1/1.5/2: ink in the category's frame (±3 %),
  center within 1 px, no ink outside the box or touching it (≥ 32 px), no blur, bounded area range, glyphs without a frame, proportion kept, **no `.ico`
  written** (tree hash equal), libfm path and live theme switch. RED: `W25_MUTATE_NOFRAME=1` (frame off) → 14 failures of 21; GREEN: 21/21.
- `tools/icons/gen_icon_frames.py --check` (CTest `icon-frames-table`).

## The real cache and the framed-image cache

`W25_REAL_ICONS=<icons-windows dir> tst_iconsizing theWindowsThemeFitsEveryFileRoleToItsFrame` runs the same check with the 40 real downloaded `.ico` files (41 until wave 40: the system disk one was dropped, see icon-themes.md) (the verified copy
of the `visual-preview` profile's cache): 8/8 (light/dark × DPR 1, 1.5, 2). One more process-level cache: `ExplorerIcons::icon()` creates one engine per call, so the framed
images live in a process cache (key: role, box, scheme, layer, state, theme epoch). Without it the Preferences page took ~280 s in the `windows-theme` test
(each icon redone at every paint); with it the whole test takes ~55 s.
