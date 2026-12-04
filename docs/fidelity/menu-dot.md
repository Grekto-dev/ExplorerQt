# Menu option mark: the dot (wave 45)

Owner's decision: the **Classificar** (Sort by) menu marks the active column and the direction ("Crescente"/"Decrescente", Ascending/Descending) with a DOT, "as in the VM" (before: the check mark ✓, commit e23e00c7).

## Measurement (VM, Recycle Bin Sort by menu, dark, 100%)

`.state/p8/w32-ref/full/menus-dark/mn-dark-lixeira-none-Classificar.png` (and `mn-dark-comum-none-Visualizar.png`, the same dot):

* a **6 × 6 px** box with a circle of diameter 5 centered (radius 2.5); menu border at x = 373 (1 px), interior from 374, dot at x = 392..397 → **18 px inside the interior = 19 px from the outer border**; centered vertically on the row (32 px rows, dot at y 77..82 in the first);
* pixels (R channel value over background 43): `99 99 | 171 207 207 171 | 99 207 207 207 207 99 | ...` — coverage of a circle of R 2.5 over whole pixels;
* **color**: core 207 over 44 = white at 77.2% (the secondary text color of dark Windows, `TextFillColorSecondary` #C5FFFFFF). **Light: black at 62%, INFERRED from the WinUI token — there is no light capture of the Sort by menu (only the dark one).**
* the row text starts 44 px inside the interior (the app already has the text at x ≈ 45 from the outer border).

## How the app does it

`pcmanfm/explorermenudot.{h,cpp}`: a `QIconEngine` that only paints in the `On` (checked) state. A menu with QSS draws the ICON of a checkable action in place of the check mark; the eight columns and the two directions of `menuSorting` get that icon (`MainWindow`, next to the `QActionGroup`s). The style, the layout direction (mirrors in RTL: 19 px from the right border) and the DPR (the icon is painted in device pixels, `scaledPixmap`) do the rest. The color follows the palette (`ExplorerAnimation::darkMode()`).

Only the Sort by menu changed (the command bar, the "Classificar" submenu of `···` and the menu bar share the same `QMenu`). The three non-exclusive rows ("Pastas primeiro", "Ocultos por último", "Diferenciar maiúsculas e minúsculas": folders first, hidden last, case sensitive) and all the other menus of the app keep the check mark. The Windows "Visualizar" (View) menu also uses the dot (`mn-dark-comum-none-Visualizar.png`: "Detalhes" and "Painel de detalhes", Details and Details pane) — the app does not draw it like Windows yet; left for another batch.

## Test

`explorer-sort-menu` (+ `-dpr-1.5`, `-dpr-2`, large screen so the menu does not break into two columns): pixels of the real popup, light/dark, LTR/RTL: 6 × 6 box (10..12 at 200%), at 19 px from the border (mirrored in RTL), centered on the row, circle of diameter 5 in the text color at 77.2% / 62% (tolerance 4% of the amplitude at 100%), nothing on the inactive rows, the dot follows the click. Mutations: position −1 px, rectangle in place of the circle, opaque color → all fail. RED before: the check mark (7 × 7).
