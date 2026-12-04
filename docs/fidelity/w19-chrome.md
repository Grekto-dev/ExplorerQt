# Wave 19 — window chrome: advanced menu in the corner, "···" button, icons −15%

User request (2026-11-28, verbatim, excerpts; originally in Portuguese): "we have to recreate the settings button, because the current one looks nothing like the Windows one (…) let's move the advanced menu
to the top-left corner, next to the first tab. let's make it like in Chrome — I left two reference images (…) (with hover and without hover). also reduce the attached icons
by 15%." Attachments: `.state/p8/w19-in/ref-menu-{sem-hover,hover-azul}.png`, `ref-icones-barra-comandos.png` (cut, copy, paste, rename, share, delete).

## A. "Menu avançado" (Advanced menu) next to the first tab (Chrome "search tabs")

**Measured on the references** (PIL, 347×84 px, 100%): plate **28 × 28 px**, radius **8**, 6 px from the edge and **6 px from the first tab**; without hover `#3c3c3c`, with hover **`#004b74`**
(dark blue); downward chevron `#d2e3fb` (peak), arms at 45°, 7 px wide, ~1.7 px stroke, ink of 8 × 5 px centred on the plate. The references only exist in dark.

| | before (wave 11) | now |
|---|---|---|
| where | address row, to the right of the search, 40 × 40 button, 34 px glyph | title strip, **before the 1st tab**, 28 × 28 plate at (8, 8) of the strip (centred on the tab's 31 px body), 6 px to the tab |
| search | 205 px | **253 px** again (the address row ended up as before wave 11: 8 + 3 margin to the edge = 11 px) |
| menu | the same 7 items, anchored by the right corner | **the same items**, opens **below** the button, left edge = the button's left edge |
| Tab order | search → chevron | the chevron is the **first** stop (after the command bar the cycle returns to it) |

Implementation: `TabMenuButton` (`pcmanfm/explorerchrome.cpp`, hand-drawn: plate + vector chevron in logical px, so it scales with the DPR), `TitleBar::setLeadingButton`;
colours/measurements in `ExplorerTokens::tabMenu()` / `kTabMenu*` (`explorertokens.h`). The tab bar reserves 28 + 6 px on the left (the rest of the strip — drag, double click, "+",
scrolling, close — did not change; the tabs start at x = 42 instead of 8).

**Light theme (derived, no reference):** plate `#b9cddc` (one step darker than the strip `#ccdeeb`), hover `#a8c7fa` (light blue, the equivalent of the dark blue), pressed/menu
open `#8fb4f0`, chevron `#1b1b1b` (normal plate) and `#041e49` (hover). Glyph contrast (WCAG, in the test): normal ≥ 3:1 (≈ 8:1), hover ≥ 3:1 (≈ 9:1), pressed ≥ 3:1.
**Dark:** normal `#3c3c3c`, hover `#004b74`, pressed `#003a5c` (derived), chevron `#d2e3fb`.
**Keyboard focus:** 2 px ring (`#60cdff` dark / `#0067c0` light, ≥ 3:1 against the plate and the strip), only for Tab/shortcut focus (not for click). Tooltip and accessible name
"Menu avançado" (Advanced menu) (identical). There was no Alt+… accelerator for the menu (the text had no `&`); none was added. The "Preferências" (Preferences) item and the menu itself were not touched.

Narrow window (760 px, 7 tabs): the button neither disappears nor overlaps tabs, "+" or caption buttons (test). **Tests deliberately replaced** (they pinned the old position):
`advancedChevronSitsRightOfTheSearchOnTheAddressRow`, `advancedMenuIsAnchoredByItsRightCorner`, `tabGoesFromTheSearchFieldToTheChevron` (tests/bars) and, in tests/chrome, the
search 205 → 253 px / end 1044 → 1092, the active-tab colour probe (x 30 → 64, there is now the button before it) and `advancedChevronPointsDownAsTheMirrorOfTheOldUpChevron` (the button no longer has an
icon: the chevron's vertex is still below the arms, measured by pixels). §L of `bars-alignment.md` stays as history.

## B. "···" (See more) — what was assumed to be the "settings button"

The app has no button with a gear. The only "settings" control on the bar is the **"···"** at the end of the command bar, whose menu ends in **Opções** (Options) (gear). That is what was
recreated. Measured in the Windows 11 VM (build 26300, 96 dpi, dark, Home page; `.state/p8/w19-ref/settings-btn/`, `RESUMO.md`/`MANIFEST.md`):

| | Windows | app before | app now |
|---|---|---|---|
| plate | 40 × 36, radius 4 | 42 × 36 | **40 × 36** |
| hover / pressed (dark) | `#272727` / `#222222` (bar `#191919`) | `#323232` / `#3a3a3a` | `#272727` / `#222222` |
| hover / pressed (light) | `#f6f6f6` / `#f9f9f9` (previous frames) | same | same |
| dots | 3, diameter **3.1 px**, pitch **6.23 px**, centre 0.74 px below the plate's centre, `#ffffff` (dark) / `#1b1b1b` (light) | 2 px, pitch 5.8 | Windows measurements (`MoreDotsIcon`) |
| tooltip | "Ver mais" (See more) | "Mais" (More) | "Ver mais" (`tr()`, en "See more") |

The dots have their final size (they do not go through the −15%, see C). The menu stays the same (Selecionar tudo / Limpar seleção / Inverter seleção (Select all / Clear selection / Invert selection), Propriedades (Properties), Opções (Options); with a selection also
Compactar (Compress), Fixar… (Pin…), Copiar caminho (Copy path)): compared side by side with the Windows one (dark), 32 px rows, 9 px separator, radius and background match; the app's menu glyphs are thinner
(theme art, not changed). **Not measured in the VM:** keyboard focus of the "···" (the app's generic ring, 1 px accent), light pressed, light menu. Note for the coordination: the
**dark** `cmdHover`/`cmdPressed` of the other buttons on the bar (`#323232`/`#3a3a3a`) diverge from Windows (`#272727`/`#222222` also on "Detalhes" (Details), frame `det-dark-hover`); only the "···" was
fixed (scope of the request).

## C. Command bar icons −15%

`ExplorerTokens::kCommandGlyphScale = 0.85` (ONE constant: 16 → 13.6 in the 16-unit drawing; 20 px box → 17 px glyph at 100%, 26 at 150%, 34 at 200%). `ScaledGlyphIcon`
wraps the icon of the bar's **buttons** (New, Cut, Copy, Paste, Rename, Share, Delete, Sort, View, Details), **above** the layer decision
(Hayden/redraw/Fluent): the glyph is drawn into an image of the box in DEVICE px, with an integer size in device px and the same centre (odd differences: floor, ≤ 0.5 px
at 100%), and copied 1:1. Button, spacing and label do not change (iconSize stays 20). The QActions keep the full icon: **dropdown and context menus do not change** (test). Dropdown
arrows (menu indicator) are not icons and did not change. The "···" is an exception (B). Test/override: property `explorerCommandGlyphScale` (1.0 = old size).
`annotatedCommandInk` (tests/chrome, art pixels against the Windows measurement at 100%) now deliberately measures with the scale at 1.0; the scale is asserted in `tests/bars`.

## Tests (RED → GREEN)
`tests/bars`: `advancedButtonSitsBeforeTheFirstTabAtTheTopLeft` (light/dark × 760/900/1280/1920), `advancedButtonColoursGlyphAndFocusRing`, `advancedMenuOpensBelowTheButton`,
`tabStartsAtTheAdvancedButton`, `titleStripKeepsDragNewTabAndMaximise`, `commandBarGlyphsAre85PercentOfTheOldSize`, `moreButtonMatchesTheWindowsMeasure`; DPR 1 / 1.5 / 2.
Review captures: slot `captureWave19Evidence` (`W19_SHOTS_DIR`).

## Integration update (w19-int)
The **dark** hover/pressed fills of the other command bar buttons were checked against the VM crops (`.state/p8/ref/crops/cmdbar-hover-{classificar,visualizar,mais}-dark.png`, `det-btn-dark-{hover,pressed}.png`):
dominant hover colour **(39,39,39) = `#272727`** and pressed colour **(34,34,34) = `#222222`** on ALL of them (Classificar (Sort), Visualizar (View), Mais (More), Detalhes (Details)), equal to the "···". `ExplorerTokens::kDark.cmdHover/cmdPressed`
went from `#323232`/`#3a3a3a` to `#272727`/`#222222` (test `darkCommandHoverAndPressedAreTheWindowsOnes`). The light one (`#f6f6f6`/`#f9f9f9`) was already the measured one.
