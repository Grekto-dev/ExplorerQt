# Clean-room icons (phase 7): own artwork, today layer 2 of the Windows theme

**Current state (wave 16).** The artwork (`icons/clean/svg/`, 306 files with size variants and `.dark`; 155 redrawn names, 129 aliases) is
**the first layer of the Windows icon theme**: this redesign > Hayden (downloaded) > Fluent ("Prefer the downloaded icons" swaps the first two). It is **always** compiled (Qt resource `redrawn_icons`, generated
at configuration time by `tools/icons/build_clean_theme.py`: themes `win11-redrawn` and `win11-redrawn-dark`, `Inherits=win11-fluent[-dark]`) and is only
consulted when the Windows theme is active; the Fluent theme is pure Fluent. **There is no longer a «clean» selector**: no `EXPLORER_ICON_THEME`, no
`Appearance/IconSet`, no «redesenhados» (redrawn) checkbox and no `EXPLORER_ICON_SET=clean`; the user's choice is only `IconTheme=fluent|windows`
(`docs/fidelity/icon-themes.md`, with the role → source table). **Legal risk: see the end of this file.** The owner decided on 2026-11-27 to use the artwork in this layer.
The process rules (source = only the VM screen, no automatic tracing, captures outside the repository, clean SVG) are in
`docs/fidelity/icon-cleanroom-process.md` and are validated by code (`tools/icons/cleanroom_check.py`).

## How it works today (integration in the app)

| Piece | Detail |
|---|---|
| Compilation | `pcmanfm/CMakeLists.txt`: `explorer_generate_clean_theme` → `redrawn_icons` (`:/icons/win11-redrawn[-dark]/…`, `:/icons/redrawn-names.json`, `:/icons/redrawn-aliases.json`) and `address_glyphs` (`:/address-glyphs/addressbar-*.svg`). Always, in every build. |
| When it applies | `ExplorerIcons::hasRedrawnArt(name)`: Windows theme in use (validated cache loaded) **and** the name has artwork in both schemes. Without a validated cache: false for everything (pure Fluent), except the roles shared by both themes: `terminal` ([terminal-icon.md](terminal-icon.md)) and the commands of the selection ([image-actions.md](image-actions.md)). |
| Live switch | `Application::setWindowsIconTheme(bool)`: `ExplorerIcons::installTheme()` (Qt theme = `win11-redrawn[-dark]`, which inherits `win11-windows` and Fluent; with downloaded icons preferred, theme = `win11-windows`, fallback = `win11-redrawn[-dark]`), `Fm::IconInfo::updateQIcons()`, `QEvent::ThemeChange` on every window. The interface points with their own painter decide again on every paint. |
| Size variants | `ThemedSvgEngine` keeps only the **name** and resolves the file when painting: size in **device pixels**; if `<name>@N.svg` exists with an exact N it uses it (`NxN/<context>/`), otherwise the `scalable` one (16 → `@16`, 32 → `@32`, 48 → `@48` where they exist; with DPR 2, 16 logical use `@32`; fractional DPR: see `icons-clean-dpr.md` (not published), a file that was not restored). |
| Light/dark | Colored without `.dark.svg`: the same file in both schemes. Monochrome: `currentColor`/`{{ink}}` become the palette color (`palette.json`) in each generated theme, with a minimum contrast of 3:1 guaranteed by the generator and measured on the pixels by the test. |
| States | Disabled = Normal at 0.36 opacity. |
| Aliases | Alias of a non-redrawn name → canonical name → Fluent (`redrawn-aliases.json`). |

The documents `icons-clean-d1…d7`, `icons-clean-ws2` and `icons-clean-dpr` (per-family measurements) were **not restored**: they are in git history (commit `167b235`).

### Points of use (audited)

- **Via `ExplorerIcons::icon()`** (follow the set, the scheme and the size): navigation bar, command bar (`CommandToolBar`, `AccentIcon`),
  side panel (`explorerstyle_nav`), "More" menu, window/tab icon of the chrome, arrows and magnifier of the style sheet (files).
- **Via the Qt/libfm theme** (follow through `Inherits`/`ThemeChange`): list of files and folders (freedesktop/MIME names → clean aliases),
  Properties (file icon, `Fm::IconInfo`), tabs (`QIcon::fromTheme("folder")`), libfm dialogs, libfm menus.
- **Folder Options illustrations** (folder, document, Privacy): now `ExplorerIcons::icon("folder"/"text-document"/"documents")`
  (before, files of the legacy theme `icons/explorer`) and are refreshed when applying the switch. The app icon (`explorerqt`) remains
  the legacy one from `icons/explorer` (it is the installed icon, not part of the theme).
- **Without a clean drawing:** `open`, `filter`, `new-folder`, `link`, `usb` and `onedrive` inherit Fluent;
  `stop`, `history`, `send-to` and `give-access-to` have no drawing in either set. The alias
  `drive-removable` resolves in the `ExplorerIcons::icon()` wrapper, but not through `QIcon::fromTheme()`; the aliases
  `window-*` have files in the clean theme and the frame paints them (see the D5/D6 section below).

### D5/D6: what is wired to the UI and what is not (`phase7/wired2`, code 434183d)

This section describes the **real** matrix of the `phase7/wired2` branch (frame/commands, surfaces and dialogs fronts, plus the
review fixes: search ✕, chevrons, Show highlight, dialogs' icon helper). It replaces the text of base `9362007`.

Rule common to the wired surfaces: the Clean SVG is only used if the Clean set is active **and** the name has Clean artwork in both
schemes (`ExplorerIcons::hasCleanArt`, or `cleanSetActive()` + `resourcePath(name)` containing `win11-clean`, or the helper
`ExplorerCleanIcon::cleanArt()`, which still requires the engine to return a non-null icon), decided **on every paint/open**;
otherwise the previous painter/icon applies (Fluent, names without artwork). The live Clean↔Fluent switch repaints without recreating widgets
(`SeamIcon` in the frame; reapplication on every open in the menus). Details of status/header/tree/View in
`icons-clean-ws2.md` (not published). "Wired" means that the painter consumes the SVG and that there is a test (pixel, contrast,
live switch); it does **not** mean parity with Windows, which only exists where there is a cited measurement. This table brings no new
VM measurement; contrasts cited are WCAG ratios of the app's raster.

**Wired**

| Surface | Names | Where | Note |
|---|---|---|---|
| Frame (D5) | `minimize`, `maximize`, `restore`, `close` | `CaptionButton::paintEvent` (`explorerchrome.cpp`) | Same 46×30 button; `restore` comes from `isMaximized()`; the SVG (16 px canvas) is rasterized at the device DPR, recolored with the state's ink (disabled = disabled text color, not the 36% fade; close on hover = white on red) and aligned to a physical pixel at any DPR. |
| Search / clear (D5) | `search`, `search-clear` | `syncSearchActions`/`syncSearchClearVisibility` (`explorerchrome.cpp`) | **Clean only**: the `QLineEdit`'s native clear is turned off and a trailing `QAction` `search-clear` enters, visible only with text; the magnifier (`search`) is always re-added last. The ✕ is synchronized with the text also when the field is changed with signals blocked (`updateExplorerSearch`: Esc, tab switch, folder change). Same semantics as the native button (`clear()` + `textEdited("")` once; nothing on an empty field). In Fluent the native clear remains. |
| Command bar (D5) | `cut`, `copy`, `rename`, `share` | `accentIcon` → `SeamIcon` + `AccentIcon` (`explorerchrome.cpp`) | Clean returns the **duotone** SVG (ink + accent, with a `.dark` twin); the `SourceIn` in the accent color stays only in Fluent. Paste, Delete and New keep the previous `LineIcon`s. |
| More menu (D6) | `compress-to-zip`, `pin-to-quick-access`, `add-to-favorites` (stays disabled), `copy-as-path`, `select-all`, `select-none`, `invert-selection`, `properties`, `settings` | `moreIcon`/`SeamIcon` in `setupExplorerChrome` | Each row falls back, per item, to the old `LineIcon`/Fluent icon when there is no Clean artwork. |
| Details button (D5/D6) | `panel-details` | `SeamIcon` in `setupExplorerChrome` | Stays disabled (no pane). |
| Chevron of the ⌄ button (advanced menu) | `chevron-down` | `SeamIcon` with `kCleanChevronScale` = 1.5 (`explorerchrome.cpp`) | The Clean artwork has little ink in the 16-unit box; it is drawn 1.5× larger (central crop) and the 20 px `QToolButton` uses 16/20 of that to match the QSS indicator. Fluent is not scaled. |
| QSS: chevrons of the New/Sort/View buttons | `chevron-down` | `QToolButton::menu-indicator` (`@chevronDown@`, `@chevronBox@`, `@chevronRight@`, `@chevronRightNew@`) | Clean: indicator box 24 px (16 × 1.5) with `right:` compensated to keep the same center; Fluent: 8×8 and `right:14/13px` unchanged (the test checks the style sheet text). The indicator of the More/⌄ button is `image:none` (the button's icon is the chevron). The app requires in the raster ≥ 5×3 logical px of ink, ≤ 9 px wide and ≥ 3:1 over the bar (`cleanDropdownChevronsHaveTheMeasuredSizeAndContrast`, 1×, 1.5× and 2×). |
| QSS: submenu arrow of the modern menus | `menu-chevron-right` | `QMenu::right-arrow` in the window's sheet (`explorerchrome.cpp`) | Clean only. The classic context menu has its own, more specific rule (measured PNG), and does not see this one. Limit declared below. |
| Status bar | `view-details`, `view-large-icons` | `ModeButton::paintEvent` (`statusbar.cpp`) | See ws2. |
| List header | `header-sort-asc`, `header-sort-desc` | `PE_IndicatorHeaderArrow` (`explorercontent.cpp`) | Two distinct artworks (not a mirror); position by the ink of the ascending one, offset in device pixels. See ws2 and the contrast limit below. |
| Side panel tree | `tree-expand` (collapsed; rotated 90° and in the text ink when expanded), `pin-nav` | `NavDelegate::paint` (`explorerstyle_nav.cpp`) | See ws2. The chevrons only appear with the pointer over the panel. |
| View menu | `view-extra-large-icons`, `menu-view-large-icons`, `view-medium-icons`, `view-small-icons`, `view-list`, `menu-view-details`, `view-tiles`, `view-content` (Tiles and Content **stay disabled**), `show-hidden-items` (real Ctrl+H action of Show) | `MainWindow::setupExplorerViewMenu` (`mainwindow.cpp`) | Reapplied on every open. Since the `show-hidden-items` icon replaces the check mark under QSS, the Show submenu (`menuViewShow`) receives the `::item:checked:!selected` highlight of the mode rows: before, checked and unchecked were identical (0 px difference in the tests). The classic context menu (`fillContextViewMenu`) carries no icons. |
| Folder Options (D5) | `checkbox-unchecked`, `checkbox-checked` (13×13) | `OptionsCheckBox` + `OptionsStyle::drawPrimitive` (`explorerfolderoptions.cpp`), `ExplorerCleanIcon::checkboxArt` | The artwork only replaces the **indicator**; label, mnemonic and focus are the style's (`QCheckBox::paintEvent`), identical to the Fluent path. If the engine returns a null icon, it goes back to the previous painter. |
| Properties (D5) | `checkbox-unchecked`, `checkbox-checked` | `ClassicCheck` (`explorerproperties.cpp`) | Same rule, with the same fallback of the null icon to the painter. |
| Properties warning (D6) | `dialog-warning` | `QMessageBox::setIconPixmap` at the box's DPR (`explorerproperties.cpp`) | Only the **warning** icon; with no artwork/null icon it keeps the style's Warning icon. |
| Modern context menus (D6) | `open-in-new-tab`, `open-in-new-window`, `terminal` | `menuIcon()` in `view.cpp`; `terminal` also in the classic one (`explorercontextmenu.cpp`) | Each with a fallback to `QIcon::fromTheme`. |

**Declared gaps (not wired, or wired with a limit)**

| Item | State |
|---|---|
| Legacy `TabPage` filter (`FilterBar`, `tabpage.cpp`) | `QLineEdit::setClearButtonEnabled(true)` with the **native** clear; `search-clear` applies only to the header search (`explorerSearch`). |
| Submenu chevron of the **classic** menu | The classic menu has its own `QMenu::right-arrow` only if `arrowImage()` (`explorercontextmenu.cpp`) can write the PNG to the cache. With the cache **not writable** (`arrowImage()` empty) it has no rule of its own and would inherit the clean arrow from the window's sheet. There is only a comment in the code (`explorerchrome.cpp`, ~1402); **the comment gets the justification wrong**: it says "QSS cannot unset an inherited image", but the same file uses `image:none` (~1364) for the indicator of the More/⌄ buttons, so a `QMenu::right-arrow { image:none }` in the classic menu's sheet would be possible. It was neither done nor was the comment corrected in this round (the compiled and tested code is 434183d). No test for the scenario. |
| **Descending** sort arrow at 1× | Below the 3:1 gate (2–3 connected px; `QEXPECT_FAIL` only in that case in `sortArrowsStayLegibleInBothSchemes`, light and dark), but **faithful to the reference**: the VM's own reference measures 3.69:1 (light) and 4.70:1 (dark) and 3 connected px (see `icons-clean-d5.md` (not published), "Contraste da seta de ordenação" (Sort arrow contrast)). Our SVG: 3.41 and 4.58. At 1.5× and 2× it passes. Thickening the stroke worsens the measured similarity. |
| Sort menu | `sort-asc`/`sort-desc` arrive through `view-sort-ascending/descending` of the `.ui` via the theme, with no new wiring: "Ascending" and "Descending" **do not have distinct icons** (same line drawing, they do not indicate direction). |
| Tri-state and disabled boxes | `OptionsCheckBox`/`ClassicCheck` keep their own painter in those states; `checkbox-indeterminate` and the disabled variants are not consumed. |
| Show submenu | The `:checked` plate (`QMenu#menuViewShow::item:checked:!selected`) is in the menu's sheet without a set condition: **it also appears in Fluent**. The other Show items (`show-item-checkboxes`, `show-file-extensions`, `view-compact`, `panel-nav`, `panel-preview`, `radio-bullet`, `menu-check`) have no operation in the app; only `show-hidden-items` got an icon. |
| **Classic** context menu | Still without icons, except Terminal (`terminal`) and Empty Recycle Bin (`recycle-empty`), as on Windows. |
| Question and error dialogs | `QMessageBox` Question and Critical (and `dialog-question`/`dialog-error`) unchanged: only the Properties Warning was wired. |
| Modern menu items without an operation in the app | `show-more-options`, `open-with`, `send-to-phone`, `open-file-location`, `extract-all`, `ai-actions`, `set-as-wallpaper`, `rotate-*`, `group-by`, `recycle-*`, `eject`: no action uses them. |
| Names without artwork | Without a Clean drawing (inherit Fluent): `open`, `filter`, `new-folder`, `link`, `usb`, `onedrive`. Without a drawing in any set: `stop`, `history`, `send-to`, `give-access-to` (list in `icons/clean/INVENTORY_TARGETS.md`). |
| Items without a capture | What pass 2 did not capture (for example 200/300% of D5, see `icons-clean-d5.md`) remains without measured artwork; nothing was invented. |
| Dark Clean folder in large icons | Fixed on 2026-11-23: the «body `#765313` at 2.53:1» was a brown recoloring of the generated theme (`product_paint`), not the reference. Now tab `#FBBC19` over `#191919` ≈ 10:1 (the reference passes with 6.3–14.3:1 on dark backgrounds). The light folder keeps the darkened lip for the 3:1 gate (the reference reaches 1.5–2.3:1). See «Correção de cores 2026-11-23» (Color correction 2026-11-23) in `icons-clean-d1.md` (not published). |
| Qt 6.6/6.7 | **Not run.** Only Qt 6.8.3 (build and tests). The `< 6.8` branch of `SeamIcon::scaledPixmap` was not exercised. |
| Window icon on X11 | Verified only as an offscreen `QWindow`; the native `_NET_WM_ICON` property is not proven by a test. |
| Parity with Windows | Only where there is a measurement cited in the D1–D6/ws2 reports; menu chevrons, search ✕ and the Show highlight have no VM measurement in this round. |

**QSKIPs that count as success** (from `.state/ctest-clean.log` and `.state/ctest-fluent.log`, via `.state/parse.py`; both 100% green,
56/56 in the dual build and 38/38 in the Fluent-only one, serial; a QSKIP is **not** an execution):

| CTest test (dual build) | QSKIPs |
|---|---|
| `explorer-ui` | 6: `paletteLuminanceDecidesDarkModeBeforeTheColourScheme` (offscreen platform ignores `setColorScheme`), `nativeQtRoutingRejectsOverrides`, `nativeOwnershipRejectsMismatches`, `nativeInputFailureCleanup` (require their own Xephyr), `nativeXTestSelectionGestures`, `nativeExplorerGesturesMatchWindows` (require `EXPLORER_ENABLE_XTEST=1`) |
| `explorer-content` (runs with `EXPLORER_ICON_SET=fluent`) | 6: `sortArrowsMatchTheCleanArtPixelForPixelInBothSchemes` (4 rows) and `sortArrowsAscendingAndDescendingAreNotMirrorsInTheCleanSet` (clean set inactive; covered by `explorer-content-clean`), `saveEvidence` |
| `nav-ui` (Fluent) | 3: `saveScreenshots`, `treeChevronAndPinAreTheCleanArtAndLegibleOnEveryRowFill`, `statusAndTreeGlyphsFollowTheDevicePixelRatio` (clean inactive; covered by `nav-ui-clean`) |
| `explorer-content-clean`, `nav-ui-clean` | 1 each: `saveEvidence` / `saveScreenshots` (evidence, not a gate) |
| `explorer-chrome` (Fluent) | 1: `evidenceGrabsOfARealFixtureFolder` |
| `fluent-app`, `clean-app` | 1 each: `savesWindowScreenshotsOfTheRequestedFolder` / `savesCleanVersusFluentScreenshots` (evidence) |
| `explorer-properties` | 1: `captureAll` |

In the Fluent-only build (38/38): `explorer-ui` 6 (the same ones), `explorer-content` 8 and `nav-ui` 4 (those of the dual build plus the live-switch ones, "the clean set is not part of this binary"),
`explorer-chrome` **33** (the entire Clean block: frame buttons, search ✕, chevrons, More menu, Details, modern menu chevrons, live switch, legibility),
`explorer-folder-options` 3, `explorer-ctxmenu` 2, `explorer-properties` 9 (boxes, warning, label icons) and `fluent-app` 1. In that build the Clean coverage is **null by construction**: it only
proves that Fluent remains intact and that the app compiles without the Clean qrc.

The tests of the Clean surfaces (`explorer-chrome-clean*`, `explorer-folder-options-clean-dpr*`, `explorer-properties-clean-dpr*`,
`explorer-ctxmenu-clean`, `explorer-content-clean*`, `nav-ui-clean*`) run without any QSKIP other than the evidence ones; `explorer-content-clean` records 2 expected XFAILs (descending arrow, see above), no XPASS.

**Divergences seen in the integration** (captures in a private Xephyr, light/dark × Clean/Fluent; the images stay in `.state/`, ignored by Git):

- The menu chevrons of the Sort/View/New buttons and of the ⌄ button were 3×2 px at 1.78:1 (light) in the `phase7/wired` merge; they were fixed
  (1.5 scale of the Clean glyph, see above). The 1.78/2.47 note of that version **no longer applies**; the current gate is that of the chevron test (≥ 3:1).
- Sort arrows (Clean): peak 3.95 (asc.) and 3.41 (desc.) in light, 5.03 and 4.58 in dark; see the gap above.
- Search with text: in Clean the order is magnifier and then trailing ✕, both thin; in Fluent the native round ✕ comes before the magnifier.
- Folder context menu: in Clean the three items "Abrir em nova guia/janela/terminal" (Open in new tab/window/terminal) have an icon; in Fluent only "Abrir em nova guia" has an icon (the theme's "+"). The English labels ("Open", "Create New", "Show Thumbnails") come from libfm/upstream.

## Tools (`tools/icons/`, Python 3 + PIL; host's `rsvg-convert`; numpy is optional)

| Tool | Function |
|---|---|
| `cleanroom_check.py` | Validates `icons/clean/svg/*.svg` + `provenance.json` and scans `tools/` and `scripts/` (and an extra `--scan-log`) for tracers. Exits with 1 if it finds anything. |
| `render.py` | SVG → PNG at 16/20/24/32/48/64/96/128/256 px (`--sizes`), transparent background or `--bg`, `--ink` for `currentColor`/`{{ink}}`, `--sheet` sheet. |
| `compare.py` | SVG × reference crop (RGB or RGBA PNG): aligns by the ink box, Lanczos, per-channel MAE, SSIM, IoU, ΔE; JSON output and `reference \| svg \| diff` sheet. |
| `inventory_targets.py` | Generates `icons/clean/INVENTORY_TARGETS.md` from `mapping.json` (family, clean artwork × no artwork, aliases). `--check` fails if the file is out of date. |
| `merge_fragments.py` | Merges the per-agent fragments (`icons/clean/fragments/`) into `mapping.json`/`provenance.json`; `--check` compares with a fresh union. |
| `build_clean_theme.py` | Generates `win11-clean` and `win11-clean-dark` from `icons/clean/{mapping,palette,provenance}.json` + `svg/`. Offline `--check`; `--expect-digest`. |

### `cleanroom_check.py`

- Allowed elements: `svg g defs path rect circle ellipse line polyline polygon linearGradient radialGradient stop clipPath mask`.
  Rejects `<image> <text> <style> <script> <use> <metadata> <foreignObject>`, any `href`/`xlink`, DOCTYPE, entities
  (`&`), CDATA, comments, processing instructions (other than `<?xml ?>`), namespaces other than SVG's
  (`sodipodi`, `inkscape`, `rdf`…), attributes outside an allowed list (`style`, `on*`…), non-ASCII text.
- Painting: only hex (`#rgb`, `#rgba`, `#rrggbb`, `#rrggbbaa`), `none`, `currentColor`, the `{{ink}}` token or `url(#id)` with an
  `id` that exists in the file. `d`/`points`/`transform` only with geometry characters. `viewBox` mandatory and positive.
- Limits: 16 KiB, 400 elements, depth 12.
- File name: `name[@N][.dark].svg`; the provenance *id* is the name without `.svg` (`folder`, `folder.dark`, `folder@16`).
  Each id must be in `provenance.json` (`{"schema":1,"icons":[{id, family F1–F6, ref_sha256 (64 hex of the capture
  used), method:"hand-drawn", author, ISO date, notes}]}`); a file without an entry, an entry without a file, files that are
  not `.svg` and subdirectories fail. With `--ref-dir .state/p7/ref` the `ref_sha256` must be the sha256 of a file
  in that folder (`--require-refs` fails if the folder does not exist).
- Scan for forbidden tools: `potrace`, `pypotrace`, `autotrace`, `vtracer`, `img2svg`, `imagetracer`,
  `inkscape … --trace`, `trace-bitmap`, `object-trace`… in `tools/` and `scripts/` (`cleanroom_check.py` itself is exempt
  because it defines the patterns). A command history can be checked with `--scan-log file`.

```sh
/usr/bin/python3 tools/icons/cleanroom_check.py                      # repository (CI/ctest)
/usr/bin/python3 tools/icons/cleanroom_check.py --ref-dir .state/p7/ref --require-refs --scan-log my-history.log
```

### `compare.py` — method and how to read it

```sh
/usr/bin/python3 tools/icons/compare.py icons/clean/svg/folder.svg .state/p7/ref/crops/folder-100.png \
    --bg '#FFFFFF' --ref-scale 1 --sheet /tmp/folder-100.png --json /tmp/folder-100.json
```

1. The reference is composited over `--bg` (known background of the theme); the ink mask is the alpha channel (RGBA PNG) or
   `max|pixel−background| > --ink-threshold` (default 32/255).
2. The SVG is rendered square (side = longest side of the crop, ×4 supersampling), composited on the same background and
   masked the same way.
3. **Alignment** (default): crops both ink boxes (+`--pad` 2 px) and rescales the SVG's with Lanczos to the
   reference's. What the alignment hides is reported: `ink_offset_px` (center offset) and `ink_size_ratio`
   (width/height of the SVG's ink ÷ reference), plus `*_ink_size_logical` (logical px = px ÷ `--ref-scale`).
   `--no-align` compares the canvases as they are.
4. Metrics (`metrics`): `mae_rgb` (0–255 per channel), `mae_mean`, `ssim` (uniform 7×7 window over luma, own
   implementation; numpy when available, otherwise PIL+pure Python — same values, tested), `iou` of the masks,
   `delta_e_ink` (CIE76 between the average color of the ink **core** — pixels with contrast ≥ 75% of the 90th percentile, without the
   smoothed edge) and `delta_e_pixel_mean` (per-pixel mean where both have ink), plus `ref_ink_rgb`/`svg_ink_rgb`.
5. JSON output (stdout, and `--json`); exit code 2 with `{"error": …}` if the reference/SVG has no ink.

Known limits: the reference's ink box is whole (pixel) and the SVG's is fractional, so an **identical** drawing does not reach
SSIM 1 (≈0.96 on a synthetic 64 px pair); it only compares one crop at a time (one size/scale).
Use the metrics to **compare variants with each other and track evolution**, not as an absolute acceptance threshold —
the real thresholds must be defined when there are references from the VM (`.state/p7/ref/`, still being captured).

### `build_clean_theme.py` and the mapping

`icons/clean/mapping.json` (same schema as Fluent) has the 76 original names with **the same `category`, `context` and
`aliases`** (plus new aliases: `drive-removable`→`usb`, `drive-fixed`→`drive`, `window-*`→`minimize/maximize/restore/close`,
`breadcrumb-separator`/`submenu-arrow`→`chevron-right`) and 33 new names that the Windows shell distinguishes (list by
family in `icons/clean/INVENTORY_TARGETS.md`, F1 folders, F2 files, F3 drives, F4 command bar, F5 navigation
and frame, F6 menus). Fields per entry:

| Field | Meaning |
|---|---|
| `name`, `category`, `context`, `aliases` | as in Fluent; `context` ∈ `actions places mimetypes status` |
| `family` | F1–F6 (`INVENTORY_TARGETS.md`; tested) |
| `file` | `""` (not redrawn → falls back to Fluent) or `<name>.svg` in `icons/clean/svg/` |
| `colored` | `true`: keeps the SVG's colors (optional `<name>.dark.svg` file for dark); `false`: monochrome, `currentColor` and `{{ink}}` become the theme color |
| `sizes` | per-size variants `[16, 20…]`, each with `<name>@N.svg` (and `@N.dark.svg` if colored) |
| `fill_light`/`fill_dark` | explicit color (`#RRGGBB`) instead of the palette |
| `fluent_fallback` | the current Fluent already has this name |

`palette.json`: same format as the Fluent palette (`categories`, `overrides`) + `ink` (color of `currentColor` in the colored ones).
The initial values are those of Fluent (project tokens, **not** measured); they must be replaced by the colors measured by
sampling the captures (process rule 6).

Output: `clean-aliases.json` (alias of a non-redrawn name → canonical name, used by the app) and `win11-clean[-dark]/index.theme` (`Inherits=win11-fluent[-dark]`, `NxN/<ctx>` directories `Type=Fixed` first and
`scalable/<ctx>` last, only those that exist), the SVGs (one copy per alias) and `clean-names.json`
(name → `<ctx>/<canonical>`, only redrawn names). Deterministic: two builds give the same sha256 per file and
`--check` builds twice in temporary directories and compares (no network, does not write outside TMPDIR). The builder
runs `cleanroom_check` beforehand and refuses to delete a theme directory that does not have the generated marker.

## Build option `EXPLORER_ICON_THEME` (OBSOLETE)

This build option ceased to exist in wave 15/16: the redesign's qrc (`redrawn_icons`) is **always** compiled and is only consulted when the
user chooses the «Windows» theme at run time (redesign → Hayden → Fluent cascade; see `icon-themes.md`). The Fluent theme (default) never uses
the redesign. The old sentence «before going to `main`/release the default must go back to `fluent`» (antes de ir para `main`/release o padrão deve voltar a `fluent`) is **fulfilled**: the default is Fluent. The owner's decision
on the legal risk was made on 2026-11-27 and **confirmed again by the owner** on the same date (see «Risco legal» (Legal risk), below). The command block that
follows describes only the historical build flow and no longer applies.

```sh
cmake -S . -B .state/build -DEXPLORER_ICON_THEME=clean ...   # default on this branch
cmake -S . -B .state/build-fluent -DEXPLORER_ICON_THEME=fluent ...   # without the redrawn set
```

## Tests

Python (`/usr/bin/python3`, CTest): `clean-icons-contract` (`test_clean_icons.py`: validator, `compare`, deterministic build, real mapping in the **merged state**),
`clean-merged` (`test_clean_merged.py`: see below) and the six suites `clean-d1` to `clean-d6`.

- `test_clean_icons.py` in the merged state: coverage = names with `file`; every Fluent name of the app either has clean artwork or `fluent_fallback`; `clean-names.json`
  has exactly the drawn names (and aliases) and `clean-aliases.json` the aliases of the undrawn ones; every Fluent alias resolves to a single entry
  (the owner is the same name or the one decided in `merge_fragments.ALIAS_OWNERS`); `INVENTORY_TARGETS.md` is **generated** by `tools/icons/inventory_targets.py`
  from the mapping and the test fails if it is out of date (`inventory_targets.py --check`). No cleanliness validation was loosened.
- `test_clean_merged.py` (`clean-merged`, does not cite names: applies to d5/d6 and refinements): `merge_fragments.py --check`, `inventory_targets.py --check`,
  `cleanroom_check` without problems, deterministic `build_clean_theme --check`, no duplicate alias, every entry with `file` has `svg/` (+`@N`, `.dark`) and
  provenance, every `svg` has an entry in the mapping, every provenance has a file.
- `test_clean_d1..d6.py`: the six families run on the merged tree. D5 verifies that `collapse` has a single
  provenance, from D4; the D5 comparison uses the D4 drawing without assuming its ownership.

C++ (QtTest, offscreen):

- `tst_cleanicons.cpp` (`clean-icons`): `explorericons.cpp` with `EXPLORER_ICON_THEME_CLEAN` against the **synthetic** theme of `tests/icons/fixtures/clean`
  (theme installation, palette color per scheme, alias, `16x16` by theme lookup, fallback, Disabled 0.36).
- `tst_cleanapp.cpp` (`clean-app`, only with `EXPLORER_ICON_THEME=clean`): production `pcmanfm-core` with the **real** set: both sets in the binary and clean as the default;
  choice by preference and by environment; every mapping name has artwork or fallback in light/dark; **pixels per size** (16 → `@16`, 32 → `@32`, 48 → variant for the four libraries / base when there is no variant, 1× and 2×,
  `paint()`, theme lookup and MIME/alias fallback with Qt and libfm); scheme ink in the monochrome ones and minimum contrast (3:1 on the palette's page background, explicit and self-expiring list
  `kKnownLowContrast` for `pin`; secondary ones only reported); colored without `.dark` equal in dark; Disabled 0.36; an icon created earlier follows the set/scheme switch;
  `Appearance/IconSet` key (default, round trip, invalid value, absent); initialization reads the preference and the environment wins; **live switch** of a
  real `MainWindow` (bar and list change, go back to the same pixels). `CLEAN_APP_LIST_DIR=<folder> CLEAN_APP_SHOT_DIR=<output>` saves clean × fluent × light/dark × list/icons captures, Options and View/More menus (evidence, not a gate).
- `tst_explorerfolderoptions.cpp` (`explorer-folder-options`): the box (text, default checked, Cancel discards, Apply switches live and writes `Appearance/IconSet`,
  Restore Defaults, nothing clipped/overlapping, the whole classic menu row, labels with complete wrapping).
- `tst_fluentapp.cpp` (`fluent-app`) and the suites `explorer-ui`, `nav-ui`, `explorer-chrome`, which measure pixels/names of **Fluent**, run with `EXPLORER_ICON_SET=fluent`
  (the environment wins over the preference). With the environment free (clean), these fail: `everyChromeIconIsLegible…` (the light folder has a "gap" 65–90 < 100 and dark `home` 69 < 100 at the thresholds tuned to Fluent),
  `NavTest::measuredDarkWindowPixels` (requires the Fluent theme installed), `ChromeTest::lightColoursMatchTheMeasuredPixels` (folder color) and
  `advancedChevronPointsDownAsTheMirrorOfTheOldUpChevron` (the clean chevron does not have the measured pattern). These are fidelity decisions for the authors, not loosened here.
- No Windows reference image is in the repository; `tests/icons/fixtures/clean` only has our own geometric shapes.

On the candidate, the contrast check of `clean-app` is **red**: `pin-nav` gives 2.673:1 on white at 16 and 48 px.
The global 3:1 threshold did not change, nor did the pre-existing exception for `pin`. The preference/live-switch smoke and the proof of Qt/libfm
resolution are independent of the Fluent visual expectation.

Other findings on the quality of the artwork (reported, not fixed here): `pin` uses the measured gray `#959FA6` (2.70:1 on white; `expand` 2.73:1 on `#e6e6e6`);
`text-document`/`nota.txt` is a white page of light gray lines and almost disappears over `#f7f7f7` (Folder Options illustration) and in large icons over white;
`document-word`, `csv`, `code`, `spreadsheet`… are plain pages (Windows without Office shows the generic page).

## Gaps / next steps

- Draw the names without artwork, decide the contrast of `pin-nav` and wire what the D5/D6 section lists as not wired (without confusing presence in the theme with use in the app).
- Decide the measured grays below 3:1 (`pin`, `expand`, chevrons) × the project rule, and the legibility of `text-document` on a light background.
- The alias `drive-removable` remains only in `ExplorerIcons::icon()`; if it is needed via `QIcon::fromTheme`, draw the canonical name or generate the alias in the theme.
- The default `EXPLORER_ICON_THEME=clean` and `Appearance/IconSet=clean` apply only to this development branch.

## Legal risk (read before publishing)

An independent drawing protects against file copying, but does **not** prevent an icon very similar to Microsoft's artwork from being
considered derivative or confusable. The set is a visual-fidelity experiment. **Owner's decision (2026-11-27):** the artwork goes into the
executable as layer 2 of the Windows theme (opt-in: the user chooses «Windows» and accepts the download warning; in the Fluent theme, the default, it is not
used); the risk above was assumed, together with that of the Hayden `.ico` files. The owner **confirmed** this decision explicitly («confirmo isso» (I confirm this), 2026-11-27) after seeing the role → source table and the risk warning. The default remains Fluent (MIT), the safe set.


## Wave 25: stroke of the redrawn sheets and default frame

The outline of the redrawn sheets (`document-word`, `spreadsheet`, `presentation`, `code`, `csv`, `database`, `file-*`, `shortcut`…) that the `product_paint` rule of
`icons/clean/palette.json` widened from 1/3 to 12 units of 256 becomes **4** (≈1.7 px at 106 px; before ≈5 px, the «thick outline» of the `.ps1`): the navy-blue ink stays the same. The
visual size of all file/folder/drive roles, redrawn ones included, is decided downstream by the category's default frame ([icon-sizing.md](icon-sizing.md)): the measured SVGs
in `icons/clean/svg` and their margins were not changed.
