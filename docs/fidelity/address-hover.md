# Address bar: hover/pressed plates, final chevron and Up from virtual places (wave 32)

User request (with two crops of our app): "we also need to fix the size of the buttons drawn on hover in the address bar". Reference: measurement on the Windows 11 26H2 VM (pt-BR, 96 dpi), `.state/p8/w32-ref/hover-plates.md` and `address-bar-by-folder.md` (captures in `full/hv-*`, `full/hv2-*`, `full/ab-*`).

## 1. The measured defect (before) and the fixed one (after)

REAL pointer (XTEST) in a private Xephyr, 1120x650 window, row background `#1a2128` (dark) / `#f0f5fa` (light); `.state/w32-cap.py`, `.state/w32-shots/xephyr/`.

| | before (base e6402b87) | after | Windows |
|---|---|---|---|
| Back/Forward/Up/Refresh, shape | **24 x 36**, SQUARE corners (x = button + 12, y = row − 2) | **32 x 32**, radius 4, centered on the glyph, 8 px below the top of the row | 32 x 32 = UIA, radius ~4 |
| color, dark hover | OPAQUE `#363636` (+28/+21/+14 over the background) | +13 over the background (white 6 %) | +12/+13 |
| color, dark pressed | opaque `#404040` | +9 (white 4 %) | +8 |
| color, light hover / pressed | opaque `#e7edf0` / `#dfe6ea` | −9 / −6 (black 3.6 % / 2.4 %) | −9 / −6 |
| DPR 1.5 / 2 | same (24 x 36) | 32 x 32 | — |

Cause: the button is a 48 x 36 slot (48 px pitch) and the plate was made with transparent 8 px side borders plus `background-clip:padding`; the QSS painted only the core of the button (minus the 5 px padding of the general stylesheet) and over the whole height of the slot. Now the button has `border:0; padding:0; margin:2px 8px` and the plate is the 32 x 32 box at the center of the slot (`ExplorerAnimation::styleButton`), with the color as a translucent OVERLAY (`rgba(255,255,255,15|10)` / `rgba(0,0,0,9|6)`; the background is the row's Mica, which changes with the wallpaper: alpha, not hex). The «Menu avançado» (Advanced menu) button (40 x 40, deliberate, bars-alignment.md §L) uses the same overlay.

Horizontal position: the Back plate starts at x = 12 of the window (Windows: 19 — the Windows window has 7 px more on the left; the 48 px pitch, the size and the centering on the glyph are the measured ones). Not changed in this wave (not requested; see `bars-alignment.md`).

## 2. Breadcrumbs

They already had: separate plates for the text and the chevron, a 1 px outline around the whole control when any part has hover, an inert first-item icon (no hover or pressed, arrow cursor) and the 26 x 24 chevron plate that follows it. In this wave the values become the measured ones: hover 6 % / 3.6 %, pressed 4 % / 2.4 %, the outline = the hover color (before 6.4 / 3.8 / 5.4 %, within 2 levels). Measured on the VM (Usuários 544..639): text 544..614 + chevron 615..638 (24 px), the outline at the control's edges (+12/+13) and the pressed half with the pressed color (+7/+8) including at its border, the other half with only the hover outline.

**The chevron of the last breadcrumb HAS a plate** (divergence from the request's note). `hover-plates.md` says «final chevron with no hover and no plate», but the data itself (`data/hv2-*-plates.json`, `hv2-dark-fix-chev-hover.png`) shows the opposite: the last breadcrumb (`w32-fix`, UIA 726..813) is a SplitButton like the others, with its own chevron that lights up (789..812); what does NOT light up is the `›` measured at x ≈ 822, which is beyond the control (the empty area of the box, which enters edit mode). Kept: the last breadcrumb with subfolders has chevron + plate + the subfolder menu.

There is no «Locais recentes» (Recent locations)/history inside the box nor on Back/Forward in the VM (only the `›`). In the app there is no such button either: Back/Forward only have the context menu (right click) with the history, which remains. Nothing was removed.

## 3. Final chevron per place (address-bar-by-folder.md)

`[icon] › Lixeira`, `[icon] › Rede`, `[icon] › Início`, `[icon] › Galeria`: NO chevron after the name; Este Computador, Imagens, Downloads, Documentos, Área de Trabalho, Músicas, Vídeos and the physical folders: WITH one. (In English: Recycle Bin, Network, Home, Gallery; This PC, Pictures, Downloads, Documents, Desktop, Music, Videos.) The app opened Lixeira and Rede with the `›` (the previous agent copied the one from Este Computador); now the name of Lixeira and Rede has no chevron when it is the LAST breadcrumb (`explorerNoChevron` in `ExplorerAddressIcon::apply`, read by `BreadcrumbBehavior::refresh` only for the last one), as Início already did. Inside the Trash (`trash:///pasta`) the name has a following item and keeps the chevron (it is what separates it from the folder). Gallery does not exist as a place in the app.

## 4. Up (Alt + Up Arrow)

UIA (`ab-dark-cheia.json`): in Este Computador, Rede, Início, Galeria and Lixeira the button is named `Até "Área de Trabalho" (Alt + Seta para Cima)` (Up to "Desktop" (Alt + Up Arrow)) and is enabled; in Imagens, Downloads, Documentos, Músicas and Vídeos too («Área de Trabalho»: there the known folders are virtual children of the desktop); on Área de Trabalho itself it is `Até um nível (...)` (Up one level), DISABLED. In an ordinary physical folder the name is that of the parent folder (`Até "Público"`, `Até "Este Computador"` for `C:\`).

In the app (before): Up was DISABLED in Início, Este Computador, Lixeira and Rede (the parent of `trash:///`, `network:///`, `computer:///`, `home:///` does not exist). Now, in those four places (the root of the place, not a folder inside the Trash), Up goes to the user's Desktop (`QStandardPaths::DesktopLocation`, only if it exists and is local) and the tooltip and the accessible name say `Até "<nome da pasta>" (Alt + Seta para Cima)`; without a usable Desktop, it stays as before. Physical folders: nothing changed (the filesystem parent, tooltip «Uma pasta acima» (One folder up)); the Windows rule «known folders go up to the Desktop» was NOT copied (on Linux `~/Imagens` is a child of `~`). The dynamic tooltip with the parent's name for physical folders (`Até "Público"`) was NOT done (root/parent names on Linux were not measured). Not measured: Gallery (it does not exist in the app), Up with the Windows history.

New string (context `PCManFM::MainWindow`): `Até "%1" (Alt + Seta para Cima)` = «Up to "%1" (Alt + Up Arrow)» (en/en_GB regenerated; batch `todo7.json` in `.state/i18n-todo`).

## 5. Tests

`tests/chrome/tst_navhover.cpp` (`explorer-navhover`, `-dpr-1.5`, `-dpr-2`; real pointer: `QTest::mouseMove/mousePress` on the QWindow, not the widget overloads):

* `buttonPlatesAre32x32WithRadiusAndTheMeasuredOverlay`: plate bbox 32 x 32 (±1 physical px), top 8 px below the top of the row, center = center of the glyph ink (±1.5), color = the background + 6 % white / −3.6 % black (±2), radius (empty corner, row 0 inset ~2 px, filled edge 4 px further on), pressed 4 % / 2.4 % with the same box; light and dark.
* `aDisabledButtonLightsNothing`; `crumbPartsLightSeparatelyAndTheControlIsOutlined` (text and chevron separate, outline of the whole control, plates meeting 24 px before the end, pressed 4 %; the middle breadcrumb and the last one); `theFirstItemIconHasNoPlateButItsChevronHas` (inert icon at 4 positions, hover and pressed; 26 x 24 chevron at +38); `theFinalChevronFollowsTheMeasuredTable`; `upFromAVirtualPlaceGoesToTheDesktop` (enabled, tooltip and accessible name, destination).
* RED on the base (DPR 1): plate 24 x 36 (`plate 24 x 36, want 32 x 32`), Up disabled in the four places, chevron present in Lixeira and Rede. GREEN afterwards (22/22 at the three DPRs).
* Mutations that fail it: plate 28 x 28; button without radius; hover on the first item's icon (the icon zone becomes the chevron's); final chevron always painted (6 lines).
