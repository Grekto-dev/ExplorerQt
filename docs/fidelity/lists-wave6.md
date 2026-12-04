# Lists — wave 6 (Details columns, selected icon, English texts)

User request (captures of the real app × Windows). Item 1 (second divider of the sidebar) is in `bars-alignment.md` §1c. The right inset of the two dividers was reverted in wave 7 to the measured value (width − 28), at the user's request: `bars-alignment.md` §1d.
Reference material: captures only (clean room), `.state/p5/visual-20261118/vm-{dark,light}-details-full.png` (1440×900, 100%, light/dark),
`.state/p8/polish-ref/full/`, `.state/p7/ref/` and `.state/p8/w6l-ref/` (new captures of the VM from this wave and of the app).

## 2. Details columns after navigating

**Windows (VM, measured on the existing captures `vm-*-details-full.png`, header dividers by column sweep):** order
**Nome (Name) · Data de modificação (Date modified) · Tipo (Type) · Tamanho (Size)**; dividers at x = 600 / 744 / 864 / 944 with the list starting at 328:
Name 271 (from the start of the list; the app measures 258 plus the list's 15 px inset = 273, A03: ±2 px, not changed), **Date modified 144, Type 120, Size 80**.
The values 258/144/120/80 were already the app's defaults (`CustomColumnWidths`, `ExplorerDefaultsVersion` 2) and did not change.

**Cause of the deviation in the app.** The Name/Date/Type/Size order was applied **once** per tree (`MainWindow::setTabIcon`, `moveSection`). Each tab navigation
resets the proxy model; `QHeaderView::reset()` erases the visual order (back to Name, Type, Size, Date), and libfm (`FolderViewTreeView::layoutColumns`, queued
in the same `reset()`) distributes widths per **visual** column — Date modified started to receive the 4th width (80 px, truncated text) and Type/Size those of 144/120.
The «Tamanho» title appeared cut off because the header was working with the wrong width. Reproduced by a test (`order QList(0, 1, 2, 3)` after `chdir`).

**Fix** (`explorerKeepDetailsOrder` / `explorerApplyDetailsOrder`, `pcmanfm/explorercontent.cpp`): the order is reapplied on every `modelReset` of the tree
model (the connection is made after the view's own, so it runs after `QHeaderView::reset()` and before libfm's queued layout) and, when a section is moved
(new tab, tree recreated when switching view mode), libfm's `layoutColumns()` is re-queued to redistribute the widths in the right order. Remaining columns (Created, Deleted,
Owner, Group, hidden by default) go after, in logical order.

**Persistence.** The app keeps **one global list** of widths (`FolderView/CustomColumnWidths`, per visual column, written to `settings.conf` on exit and
read at startup), shared by all tabs, windows, and folders: a width dragged by the user stays on the SAME column after navigating, in a new tab, in a new
window, and after restarting (test `detailsUserWidthsPersistAcrossNavigationAndTabs`; writing/reading the file is the path already covered by
`oldDefaultsMigrateButUserChoicesSurvive`). The order is not configurable (no section dragging), always Name/Date/Type/Size.

**Does Windows keep this per folder? YES (measured on the VM, `.state/p8/w6l-ref/vm/`, 2026-11-25, dark theme, 100%).** Two new, never-visited folders, `w6l-a` and `w6l-b` (task-owned, created and
deleted in this round), opened in Details (the default for a new folder). Header dividers measured by column sweep (`tools/hdrdiv.py`, color #636363):

| Capture | x of the dividers (list starts at 168) | widths Name / Date / Type / Size |
|---|---|---|
| `10-a-fresh` (new folder) | 439 · 583 · 703 · 783 | 271 · **144 · 120 · 80** |
| `11-a-date-wider` (drag of the Date divider, +60 px) | 439 · 643 · 763 · 843 | 271 · **204** · 120 · 80 |
| `12-b-same-window` (same window navigated to `w6l-b`, never seen) | 439 · 583 · 703 · 783 | back to the default 144 · 120 · 80 |
| `13-a-back-same-window` (went back to `w6l-a` in the same window) | 439 · 643 · 763 · 843 | **204 kept** |
| `14-a-new-window` (another window on `w6l-a`) | 439 · 643 · 763 · 843 | **204 kept** |

That is: Windows remembers the width **per folder** (and a new folder starts with 144/120/80); the app keeps **one global list** (the last width the user dragged applies to all folders).
The measured default matches the app's (258/144/120/80). **Known and deliberate deviation of this wave:** Windows' per-folder memory (`Shell\Bags`) was not reproduced, only the
order and the defaults; the app must not cut off or swap columns when navigating, which was the request. **NOT MEASURED:** Windows persistence after **restarting Explorer/the machine** (restarting
processes is not allowed on this VM; the state lives in the registry `HKCU\Software\Classes\Local Settings\Software\Microsoft\Windows\Shell\Bags/BagMRU`, 90 bags on the VM, which indicates persistence), and the
effect of «Aplicar às pastas» (Apply to Folders) / of another folder type (Pictures, Music, Downloads have their own column templates on Windows).

Tests (`tests/content/tst_content.cpp`): `detailsColumnsSurviveNavigation` (light/dark: order, widths 258/144/120/80 and **title that fits in the section** — text width ≤ section − 7 − 8 (first column 16) —
after opening, `chdir`, going back, going forward, an empty folder, reloading, a new tab, and a new window) and `detailsUserWidthsPersistAcrossNavigationAndTabs`. CTest: `explorer-content`,
`explorer-content-clean` (DPR 1), `explorer-content-clean-dpr-{1.5,2}` and `explorer-content-lists-fluent-dpr-{1.5,2}`.
RED on the base: `after chdir: order QList(0, 1, 2, 3)`; a version of the fix without libfm's relayout still failed in the new tab with swapped widths (`258, 80, 200, 120`).

## 3. Selected folder icon olive/greyish

**Cause:** `QCommonStyle` paints the icon of a selected row with `QIcon::Selected`, which Qt *generates* by blending the pixmap with the palette's highlight color
(yellow folder → olive in dark, bluish in light). Windows keeps the icon's colors and only changes the background.
**Fix** (`ExplorerContentStyle::drawControl`, `NoSelectionTintIconEngine`): the selected item is painted with a `QIcon` whose Selected mode returns the Normal pixmap
(Disabled and Active stay as they were); the row background (pill, colors, and border) did not change. It applies to the Details tree and to the horizontal modes
(List/Compact), which go through the same `CE_ItemViewItem`; the icon modes already painted the icon as Normal (libfm selects the text). The sidebar tree already
painted with `QIcon::Normal`.
**Test:** `selectedFolderIconKeepsItsColour` — the most vivid pixel (S·V) inside the 16 px box of the selected folder icon has the same hue (< 8°) and saturation (< 0.12) as that of the unselected
folder, active and inactive window, light and dark, `clean` and Fluent, DPR 1/1.5/2. RED on the base: `#b9a63e` (selected) × `#f5b205` in dark, `#28519a` × `#f5b205` in light.

## 4. English texts

**Where they come from** (captures in the private Xephyr with `LC_ALL=C` and `LC_ALL=pt_BR.UTF-8`, `.state/p8/w6l-ref/app/`):

| English text | Origin | Translated |
|---|---|---|
| Name · Date modified · Type · Size, «File folder», «CSV File», «Text Document» (header and Type column) | **the app itself**: `ExplorerContent` (`explorercontent.cpp`, `ctr()`), English source + catalog `pcmanfm-qt_pt_BR.ts` | catalog (see below); **not changed** |
| By File Name… · Ascending/Descending · Folder First… (Sort menu), Show Hidden · Show Thumbnails (Show), Open Terminal | **the app itself**: `main-win.ui` | **yes, Portuguese source** |
| Open in New Tab / New Window / Terminal (modern context menu) | **the app itself**: `view.cpp` | **yes, Portuguese source** |
| Open · Open With… · Create New · Paste · Select All · Sorting · Show Hidden · Folder Properties · Compress · Properties (modern context menu) | **libfm-qt** (`filemenu.cpp`/`foldermenu.cpp`), its own catalog `libfm-qt_pt_BR.qm` | **no** — environmental gap |

**Catalogs and the installed app in pt-BR.** `Application::init()` loads `pcmanfm-qt_<locale>.qm` from `<exe>/../share/explorerqt/translations`. With the locale
`pt_BR` **and** the `.qm` installed (portable prefix and `.state/install`) everything of the app appears in Portuguese (captured: «Por nome» (By name), «Ascendente» (Ascending), header «Nome · Data de modificação · Tipo · Tamanho», «Pasta de arquivos» (File folder)).
Running the binary from a build directory (without `share/`) or with a locale that is not pt, English appears. The column and type texts (`ExplorerContent`) still
depend on the catalog (the types table is entirely in English in the source); the list requested by the user (Show, Open in Terminal, Ascending/Descending) now has a Portuguese source.
Words chosen from Windows pt-BR (Ascending/Descending measured in `this-computer-page.md`): «Crescente», «Decrescente», «Itens ocultos» (Hidden items), «Miniaturas» (Thumbnails), «Nome», «Data de modificação», «Tipo», «Tamanho»,
«Abrir em nova guia/janela» (Open in new tab/window), «Abrir no Terminal» (Open in Terminal). The translation of the `.ts` entries of the other languages stops matching these sources (they fall back to Portuguese); `pcmanfm-qt_pt_BR.ts` keeps the old entries (test `ptBrTermsAreConsistent` reads them).

**ENVIRONMENTAL GAP (fixed in wave 8 / L6: see `i18n-l6.md`; text from the time below): libfm-qt without a catalog.** `libfm-qt_pt_BR.qm` exists in the SDK (`.deps/prefix/share/libfm-qt6/translations/`, contains «Show Hidden», «Create &New»…),
but libfm-qt looks in `LIBFM_QT_DATA_DIR/translations` — in the private overlay that is `<overlay>/share/libfm-qt6` (without `translations/`) and the installed portable prefix
(`~/.local/opt/explorerqt/share`: `doc icons explorerqt`) does not bring `share/libfm-qt6/translations`. That is why Open, Open With…, Create New, Paste, Select All, Sorting, Show Hidden,
Folder Properties, Compress, and Properties of the modern context menu appear in English **even in pt_BR** in the installed app. Fixing it is packaging (copying libfm-qt's `.qm` files) or
replacing those labels in the classic/modern menu (today only the classic one is renamed, `explorercontextmenu.cpp`); out of scope for this request.

Tests: `ExplorerTest::sortAndShowMenusAreInPortugueseWithoutACatalogue` and `CtxMenuTest::modernMenuEntriesOfTheAppAreInPortugueseWithoutACatalogue` (RED with `view.cpp` reverted:
`find(m, "Abrir em nova guia")` false).

## NOT MEASURED
* Windows persistence after restarting Explorer and columns of special folder types (Pictures, Music, Downloads): see §2.
* Windows at 150%/200%: only 100% on the VM; the tests compare the same values in logical px.
* Fluent: captures of the app with the Fluent set were made with the `clean` build binary forcing `EXPLORER_ICON_SET=fluent`.
