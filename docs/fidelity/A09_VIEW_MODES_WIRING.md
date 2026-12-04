# A09 — View menu

In the pt-BR capture of 2026-11-18 (`vm-light-view-full.png`), the window's DWM
crop is `(168,120)`, 1104×642. The eight modes appear in the order below, with a
step of ~32 px, before the panes and **Mostrar** (Show). The capture does not prove
keyboard shortcuts for these rows.

| Item | A09 ID | libfm-qt mode | Size |
|---|---|---|---:|
| Ícones extra grandes (Extra large icons) | `xl` | Thumbnail | 256 px |
| Ícones grandes (Large icons) | `l` | Thumbnail | 96 px |
| Ícones médios (Medium icons) | `m` | Icon | 48 px |
| Ícones pequenos (Small icons) | `s` | Compact | 16 px |
| Lista (List) | `list` | Compact | 16 px |
| Detalhes (Details) | `details` | DetailedList | 16 px |
| Blocos (Tiles) | `tiles` | unavailable | — |
| Conteúdo (Content) | `content` | unavailable | — |

The six active items go through `explorerApplyViewMode` → `TabPage` →
`MainWindow::viewModeChanged`, preserving the filters and the style of the
recreated view, plus the Name/Date/Type/Size order without zebra striping in "Detalhes".

The explicit choice (variant and size) applies only to the current tab and folder.
Reloading the folder or applying Preferences without changing the tab's mode keeps
the choice. A new size in Preferences becomes the default for the other folders, without
replacing the active choice. Navigating to another path, including through history,
or changing mode through another flow discards the choice and applies the size
configured for the resulting mode. Going back to the folder does not recover the variant.
A per-folder custom view still saves only the libfm-qt mode,
not the A09 ID or the size.

The check mark follows the explicit choice while it holds. Without it, Compact
marks "Lista", and Thumbnail marks "Ícones grandes", or "Ícones extra grandes" if
the configured size is 256 px. The menu uses the 32 px step of the existing Qt style
and a background band to indicate the marked row, instead of the separate dot in the
Windows capture.

**Mostrar** reuses the Linux actions for hidden files (`Ctrl+H`) and thumbnails.
`Ctrl+Shift+1/2/3/4` still select, respectively, Icon, Thumbnail,
Compact, and DetailedList with the sizes from Preferences. These shortcuts and the
status buttons discard the explicit choice even in the same libfm-qt mode.
The status bar keeps the previous DetailedList and Icon actions (the icons
button marks "Ícones médios" in the menu, without changing the configured size).
With a custom size, the mark indicates the mode family and not an exact
size. No new shortcut was added.

## Automated regressions

The `explorer-content` test (QtTest, offscreen) opens the real menu and confirms
Preferences through the OK button. It covers the transition to another folder with Icon,
Thumbnail, and Compact; going back through history; reloading the same folder;
confirming Preferences with or without a size change; and opening the same folder
in another tab with the saved mode but without the A09 choice. It also covers "Detalhes",
**Mostrar**, the four legacy shortcuts, and switching through the status bar.

## Gaps

- "Blocos" and "Conteúdo" appear disabled: libfm-qt does not provide these layouts.
  The details and preview panes were neither simulated nor added.
- "Ícones pequenos" still flows top to bottom like "Lista", not left
  to right as in Windows. The icon-mode highlight covers the label,
  not the icon+label set, and the grid spacing is not identical.

## Wave 21: 10% larger icons in "Ícones grandes", thumbnails unchanged

User request: in **"Ícones grandes"** mode (`l`, the libfm thumbnail mode below the 256 px of "Ícones extra grandes") the ICON (file-type glyph, folder glyph, and
their emblems) becomes 10% larger; image/video THUMBNAILS stay the usual size; the other modes do not change.

* One constant, one place: `ExplorerTokens::kLargeIconScale = 1.10` (`explorertokens.h`). `View::iconEdgeFor()` applies it (96 -> 106 px); `View::setIconSize/setModel`
  (they hide the libfm ones; `TabPage` and `updateFromSettings` always call through `View`) store the NOMINAL edge (`View::nominalIconSize`, the mode's edge before the enlargement).
* libfm uses the same edge for the icon, the cell/grid, the delegate, the emblem (half the edge), and the size it asks the thumbnail loader for. The cell and
  grid follow the new edge through libfm's own formula (`max(icon, 13 characters)+4+2*margin` x `icon+3 lines+4+2*margin`: 116x(106+3 lines+10) instead of 106x...),
  the hover/selection plate (`explorerCellPlateRect`) uses `iconSize()` and follows. The label does not change.
* `View::syncThumbnailSize()` gives `ProxyFolderModel` back the nominal thumbnail size (96 x DPR px: same cache, same pixels as the loader); nothing is loaded in the
  meantime (thumbnails are requested by `data()`, afterwards).
* Qt stretches the thumbnail of a `QIcon(QPixmap)` to the icon box when the DPR is greater than 1 (measured: 192x135 px become 212x148 in a 106 px box at 2x). Therefore,
  while the mode is enlarged, `ExplorerFolderProxy` delivers the thumbnail as an icon that paints it at its own size, centred in the box (`CentredPixmapIconEngine`);
  in the other modes nothing changes.
* "Este Computador" (This PC), large mode: icon 106 px, cell 115, and steps 126 x 142 (the label keeps the measured width and the line wrapping).
* Tests: `tests/content/tst_largeicons.cpp` (`explorer-large-icons`, DPR 1 / 1.5 / 2, light and dark): 96 -> 106, thumbnail pixel-for-pixel equal to the loader's image, icon 1.1x,
  cell/plate without clipping or overlap, the other modes with the usual edges and cell.
