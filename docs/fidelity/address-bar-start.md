# Address bar start (wave 23)

Request (wave 22b, `.state/agents/p8-user-requests.md`): compare `ref-barra-endereco-A.png` (Windows: home button, `›` chevron with a hover plate, text `Início` (Home)) with `ref-barra-endereco-B.png`
(app: the refresh button beside it, a box with home icon + `Início` and the `›` AFTER the text) and make them match. The app's text DID render with the accent (`Início`, checked magnified 6×); the difference was the STRUCTURE.

## Measurement (VM, `.state/p8/w23-ref/address-start/{RESUMO.md,MANIFEST.md}`, 96 dpi, light and dark)
Scenes: Home, A\B, This PC (+ Downloads/Documents as support). Per element: rectangles (UIA and pixels), normal/hover/pressed colors, glyphs, flyout, edit mode,
tooltip, click on the icon. Summary (guest px; address box at x=209, height 32):

| | Windows |
|---|---|
| order | `[16 px icon at +13] [chevron in a 26×24 plate at +38] [label at +64: 9 + text + 9] [24×24 chevron if the label has subfolders] …` |
| Home | `house › Início`, **no** chevron after the name (`Início` 52×24) |
| This PC | `monitor › Este Computador ›` |
| ordinary folder / A\B | `monitor › Este Computador › Windows (C:) › Usuários › … › B` (the root icon is always the same and is followed by its own chevron) |
| Refresh | **left** of the box (x=163, 32×32), same as the app: not a difference |
| icon | inert image: no hover plate, no pressed state, **clicking does not navigate**, no tooltip |
| chevron (1st and the labels') | 26×24 / 24×24 plate, `›` glyph 5×8; hover +13 in dark, −9 in light; pressed +7 / −6; **no tooltip**; open: plate in the pressed color and `v` glyph |
| 1st chevron's flyout | list of places (children of the shell Desktop): Início, Galeria, OneDrive, Área de Trabalho, Documentos, Downloads, Imagens, Músicas, Vídeos, pedro… (10 visible, scrolls); 259 px, `#2C2C2C`, step 32, text at 16 px, corners ≈ 8 |
| edit mode | Home: the field shows `Início` **selected**; folder/This PC: the path/name, cursor at the end with no selection; 2 px `#4BC0FC` underline; text 11 px from the edge |

(Windows pt-BR strings, with glosses: `Início` = Home, `Este Computador` = This PC, `Usuários` = Users, `Galeria` = Gallery, `Área de Trabalho` = Desktop, `Documentos` = Documents, `Imagens` = Pictures, `Músicas` = Music, `Vídeos` = Videos.)

## What the app did (before) and now does
* Before: Home = ONE button `[house][Início][›]` (chevron after the name, on the label's plate); This PC = `[monitor][Este Computador][›]`; click on the `›`: nothing (no flyout); edit field: `home:///`.
* Now (`pcmanfm/explorerbreadcrumb.*`, `exploreraddressicon.cpp`, QSS in `explorerchrome.cpp`): the first crumb of **Home** and **This PC** (property `explorerLead`) is
  `[16 icon at +13][chevron at +38, 26×24 plate, its own group][name at +64 (9 + text + 9)]`; Home **without** a chevron after the name; This PC with the `›` after it (as in Windows).
  Zones: `Icon` (arrow, no plate, does not tint the bar, click = the crumb's previous behavior: goes to its own page), `Lead` (hover/pressed/open, release inside opens the flyout, does not navigate),
  `Label` (the rest, as always). The name's hover outlines only the item's own chevron (same as before); the leading chevron is independent (nothing is outlined around it).
* Leading chevron's flyout (`BreadcrumbBehavior::leadPlaces`): Home, Desktop, Documents, Downloads, Pictures, Music, Videos, the user's folder, This PC, Network, Trash.
  **INFERRED**: Windows lists the Desktop's children (only the first 10 rows were seen); Gallery and OneDrive do not exist here. Same style as the subfolder flyout (`CrumbFlyout`).
* Edit field in Home/This PC: shows the NAME (selected) instead of the URI; Enter on the untouched name returns to the page.
* No tooltip on the icon or the chevron (the app already had none; guarded by a test).

## Unchanged (on purpose) / declared gaps
* The app's ordinary-folder crumbs (root `/` with icon-only + 24 chevron; `paintSegment` for the rest) **did not change** (`folderStartIsUnchanged`: 69 px). Windows shows `monitor › This PC › Windows (C:) ›`
  at the start of EVERY path; the app shows the Linux path starting at `/`. Aligning the `/` root to Windows' 64 px (13 + 16 + 9 + 26) was left out so as not to touch the widths of
  `tst_addressbar`/`tst_bars`: **GAP**.
* Edit mode on folders: the app selects the whole path (existing tests depend on it); Windows (measured) leaves the cursor at the end with no selection. **GAP**.
* RTL: the leading crumb is mirrored by the same constants, with no Windows measurement (**INFERRED**).
* The icon (colored house in Fluent, silhouette in the Windows theme) did not change.

## Tests
`tests/chrome/tst_addressstart.cpp` (CTest `explorer-addressstart`, `-dpr-1.5`, `-dpr-2`; the pointer ones at DPR 1 only): structure and per-pixel positions (icon, 5×8 chevron centered at +51, name at +74, nothing after),
hover/pressed/26×24 plate in light and dark, inert icon, click on the chevron opens the flyout and choosing `Este Computador` navigates, edit field, unchanged `/` root. RED by turning off the
`explorerLead` property: 5 of 7 fail (`.state/w23-red-addressstart.log`); GREEN afterwards. Screenshots: `ADDRESS_START_SHOTS=<dir>`.
