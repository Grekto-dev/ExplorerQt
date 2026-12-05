<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Column bar: the empty space to the right of the last column (wave 46)

User request: "attached are how the top column bar looks now and how I want it to look". Two 1716x36 px captures, dark theme, Details mode
(the first one shows how it was, the second how the user wants it; originals in `.state/p8/w46/`). Reference capture of the Windows interface: not distributed with the repository (third-party material).

## 1. The difference (measured with PIL, not eyeballed)

The two images are identical EXCEPT in the rectangle x=651..1700, y=0..29: the header space to the right of the last column's divider ("Tamanho" (Size), divider at x=650)
up to the scroll bar. Today it is `#272727` (39,39,39); the user wants `#191919` (25,25,25) = the color of the header sections and of the list background (below y=30 it is already
`#191919` in both). Text, dividers (`#636363`), sorting, width and the scroll bar do not change.

## 2. The cause (proven)

`QHeaderView` paints the space after the last section with `CE_HeaderEmptyArea` (in RTL, the space on the LEFT). What paints it is the window's QSS, not the style:

* the window's style sheet (`explorerStyleSheet`, `explorerchrome.cpp`) has `QAbstractItemView { background:white; ... }`, and the header **is** a `QAbstractItemView`;
  in dark mode `ExplorerAnimation::themed()` swaps `white` for `#272727` — the light strip in the capture;
* with a background rule in the style sheet, `QStyleSheetStyle::drawControl(CE_HeaderEmptyArea)` returns WITHOUT drawing (`rule.hasDrawable()`, qstylesheetstyle.cpp from Qt 6.8) and lets the rule's background
  show through: the local style `ExplorerContentStyle` never receives the `CE_HeaderEmptyArea` (proven with a `qInfo` in the handler: zero calls; a direct call
  of `style()->drawControl(CE_HeaderEmptyArea, ...)` on the real header painted nothing). That is why a `case CE_HeaderEmptyArea` in `ExplorerContentStyle::drawControl`
  (the copy of the dialog's `FdStyle`, which runs without that style sheet) does NOT fix the main window: the fix is in the list's style sheet.

Light: the same path gives `white` = `#ffffff`, equal to the sections (`explorerContentTokens(false).background`) and to the list, so light mode never showed the strip (measured before and after: 0 px of difference).

## 3. The fix

`explorerContentStyleSheet()` (`pcmanfm/explorerstyle_content.cpp`) gained a more specific rule, only for the header of a content list:

```
QAbstractItemView[explorerContent="true"] QHeaderView { background:<tokens.background>; border:0; }
```

`<tokens.background>` = `explorerContentTokens(dark).background` (`#ffffff` / `#191919`), the same color that `CE_HeaderSection` uses for the sections and that the list uses: the bar is
continuous in any theme, LTR and RTL, with and without a vertical scroll bar, at any DPR. Sections, dividers, sort indicator, hover and widths do not change.

The same style sheet everywhere the header appears with this style (all go through `View::applyRubberBandStyle` → `explorerApplyContentTheme`): main window in Details,
Trash (6 columns), search, tabs and new windows. This PC, the details pane and Preferences do not have this header. The file dialog also calls `explorerApplyContentTheme` for its list, so it gets the same
rule; the `CE_HeaderEmptyArea` of its `FdStyle` (`explorerfdparts.cpp`) stays as it is (second guard; `tst_fdparts` measures the result) and both paint `tokens.background`.

## 4. Before → after (real app, `tst_content headerEmptyAreaIsTheSectionColour`)

Grab of `QHeaderView::viewport()`, 1104 px window, columns "Nome"/"Data"/"Tipo"/"Tamanho" (Name/Date/Type/Size) (the last one at 80 and at 40 px, the minimum):

| theme | before (empty space) | after | sections / list |
|---|---|---|---|
| dark | `#272727` | `#191919` | `#191919` |
| light | `#ffffff` | `#ffffff` | `#ffffff` |

Pixel-by-pixel difference before×after (dark): exactly the empty rectangle (LTR x=602..end, RTL x=0..end of the strip; 326×29 px without a scroll bar, 310×29 with), 0 px outside it;
in light 0 px.

## 5. Windows (VM reference, already measured)

* Dark (`.state/p5/visual-20261118/vm-dark-details.png`, 1104x642): header y=136..160 with `#636363` dividers at x=432/576/696/776; to the right of the last divider (x=777..1104)
  the header is `#191919`, equal to the list background.
* Light (`.state/fidelity/reference/phase5/light-20261114T193431Z/crops/A03.png`): to the right of the last divider (`#e5e5e5` at x=776) the header is `#ffffff`, equal to the list.

Windows paints the empty space with the color of the sections; the user's "want" capture is the same result.

## 6. Test

`tests/content/tst_content.cpp` `headerEmptyAreaIsTheSectionColour` (CTest `explorer-content`, DPR 1; `explorer-header-empty-area-dpr-1.5` / `-2` run only that slot): 8 rows
(light/dark × LTR/RTL × with/without scroll bar), each with the last column at 80 and 40 px; every pixel of every column not covered by a section, from the top to the bottom of the header, must be
exactly `explorerContentTokens().background`; the space is ONE continuous strip on the side opposite the first section; the last column's divider (LTR) and the section fill stay as they were.
RED (rule removed): the 4 dark rows fail with `#272727`; the light ones pass before and after (the color was already the same).
`EXPLORER_W46_SHOTS=<folder>` writes the grabs.
