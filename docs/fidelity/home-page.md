# "Home" page (Início) — Windows 11 × implementation

User request (phase 8, wave 19; translated from the Portuguese original): “I also need to recreate the "Home" page, with all items (Quick access, Recent, Favorites, Shared, etc.),
icon on the tab, etc.”
Reference: `.state/p8/w19-ref/home/{RESUMO.md,MANIFEST.md,a0.uia.txt,*.png,light/,dpi125/}` (Windows 11 Pro 26H2 VM build 26300.9711, pt-BR, 1440×900, 100 %/125 %,
light and dark; w19v measurement) and the old frames `.state/p8/ref/full/inicio-*.png`.
Code: `pcmanfm/explorerhomepage.{h,cpp}` (widget), `explorerhomesource.{h,cpp}` (data source + `recently-used.xbel` reader),
`explorerhomestore.{h,cpp}` (app state: privacy, favorites, frequent), `explorerhomehost.cpp` (`TabPage` side).
Tests: `tests/home/tst_home.cpp` (`explorer-home`, `explorer-home-dpr15`, `explorer-home-dpr2`).

## What existed before

"Início" (Home) was only the first item of the side bar and opened the **home folder** (`file:///home/<user>`) in the `Fm::FolderView`; there was no page, no tab
with its own icon, no Quick access in tiles, no Recent, Favorites or Shared. The house icon only existed on the side bar item and on the silhouette
of the address bar of the home folder.

## How it works now

* **Address**: `home:///` (virtual scheme, like `computer:///`): `TabPage::chdir` does not create an `Fm::Folder`; the `folderView_` stays hidden and
  `ExplorerHomePage` (`QAbstractScrollArea`, hand-painted, only the visible strip is drawn) occupies the tab. For the rest of the app the tab has
  `path() == home:///` (history, back/forward, refresh = F5, search, new tab/window, side bar, address bar).
* **Entry points**: the **Início** (Home) item of the side bar (opens the page; "Abrir em nova guia/janela" (Open in new tab/window) in its menu too); **Alt+Home**;
  **"+" and Ctrl+T open a Home tab** (measured: frame 50, "2 abas Início", i.e. 2 Home tabs); the home folder remains on the side bar under *This PC*.
* **Tab**: title `Início` (`tr`), **house** icon = role `home` of `tools/icons/role_sources.py` (Windows: *Redesenho* (redrawn), Hayden has no house; Fluent: the Fluent icon
  `home`). The address bar shows the house + `Início`; the search box `Pesquisar em Início` (Search Home) filters tiles and rows by name (case- and accent-insensitive).
* **Data sources, without blocking the window** (no cookie, network or `stat` on the GUI thread):
  * *Quick access* = known XDG folders (`QStandardPaths`: Desktop, Downloads, Documents, Pictures, Music, Videos; fixed, with a pin,
    subtitle "Armazenado localmente" (Stored locally)) + folders pinned by the user (the same bookmarks as the side bar, `Fm::Bookmarks`) + **frequent** (open count kept by the
    app, ≥ 3, up to 20, no pin, subtitle = parent folder in Windows style `pedro/w8-fixture`). Folder existence is checked on the worker *thread*.
  * *Recent* = `~/.local/share/recently-used.xbel` read with `QXmlStreamReader` on a **detached thread** (`pthread`, at most 8 MiB read, 300 candidates, 100 rows
    shown), + files opened by the app (`Launcher::launchedFiles/Paths`). Local entries only appear if the *thread*'s `stat` confirms them; non-local URIs (`smb://`, `sftp://`…)
    are **never touched**. A dead network mount point delays the list, never the window (test with 5000 nonexistent entries: `refresh()` returns in < 0.5 s and the result arrives by signal).
  * *Favorites* = the app's list (`home.conf`), "Adicionar aos Favoritos" (Add to Favorites) in a row's menu.
  * *Shared* = GVfs network mounts (`smb://`, `sftp://`, `nfs://`, `dav://`…; `GVolumeMonitor`, no I/O). **Windows lists files shared with the Microsoft account**; there is no equivalent on Linux:
    with no mounts the measured empty state appears. (INFERRED: what the tab lists.)
* **Privacy** (API for the Folder Options dialog; the checkbox/UI belongs to the dialog's agent): `ExplorerHomeStore::instance()`
  * `showRecent()` / `setShowRecent(bool)` — key `[Privacy] ShowRecentFiles` (default on). **Truly off**: the `xbel` is not read, nothing is written, the tab shows the state
    "Não é possível mostrar a atividade recente" (Recent activity cannot be shown) with the link **Abrir configurações de privacidade em Opções de Pasta** (Open privacy settings in Folder Options) (opens `showExplorerFolderOptions`).
  * `showFrequent()` / `setShowFrequent(bool)` — `[Privacy] ShowFrequentFolders`: when off, the frequent folders disappear and nothing is counted.
  * `clearHistory()` — **Limpar** (Clear) button: zeroes frequent, opened files and removals; everything accessed before now also disappears from the system list (keeps `History/ClearedBefore`; the system `xbel` is **not** edited). Favorites stay.
  * Signals `changed()` / `privacyChanged()`. File: `<profile>/home.conf` (same directory as `settings.conf`).
  * **Integrated in wave 19 (`w19-int`)**: Folder Options > General > Privacy has the checkboxes "Mostrar arquivos usados recentemente" (Show recently used files) (`showRecentFiles`) and "Mostrar pastas usadas frequentemente" (Show frequently used folders) (`showFrequentFolders`) bound to
    `showRecent()`/`showFrequent()` (OK/Apply save, Cancel does not, Restore Defaults turns both on) and **Limpar** (pending until Apply/OK, like the rest of the dialog) calls `clearHistory()` besides clearing the recent items/searches of `Settings`.

## Measurements (physical px at 100 %; viewport origin = (168,136) of the 1440×900 window)

| Element | Windows | Implementation (`ExplorerHomeMetrics`) | Test |
|---|---|---|---|
| Quick access header | arrow box 36×36 at (182,142); chevron 11×6 centered; text x226, 14 px semibold | `kChevronBox*`, `kHeaderTextX=58` | `geometryIsTheMeasuredOne` |
| Tile | UIA cell 270×64, X step 284, Y 60; visible plate = cell −3 px (264×58); icon 48 at (+79,+8); name 12 px at (+139,+8), subtitle (+139,+24); pin 10 px center (+148,+48) | same | same, `hoverAndSelectionPlates` |
| Grid columns | 4 at 1264 px; 3 at 125 % | `(w − 37 + 14) / 284` | `fewerColumnsOnANarrowView…` |
| Plates | tile hover = fill `#272727` + 2 px border `#343434`; selected = fill `#272727` + border `#4CC2FF`; selected+pointer = `#222222` / `#47B2E9`; light `#F6F6F6`/`#EDEDED`, `#0067C0`, `#F9F9F9`/`#1875C5`; radius 6; row: hover fill only | `Tokens` | `darkPixels…`, `lightPixels…`, `hoverAndSelectionPlates` |
| Pills | group y370; capsule 104/104/141 × 31 at y379, x226/338/450 (gap 8); active `#4CC2FF`/`#0067C0` with black/white text; inactive `#272727`+border `#212121` / `#F6F6F6`+`#FAFAFA`; hover `#222222`/`#F9F9F9`; text 14 px, icon 16 px at 12 px | `kPill*` | same |
| Collapse Quick access | pills move up from y379 to y197 | `kGapCollapsed=6` | `collapsingAcessoRapido…` |
| List | header y432 h26 (`Nome` (Name) x258, `Data de acesso` (Access date) x780, `Atividade` (Activity) x1099, 14 px); rows pitch 44, 1st at y475, plate x182..1417 (1236×40); icon 32 at x258; name/location/date 12 px at x302/302/780 | `kCol*`, `kRow*` | `geometryIsTheMeasuredOne`, `rowsShowNameLocationAndDate` |
| Row buttons | 3 buttons 24×24 (folder, Copilot, ···) on hover/selection, centers x672/712/752 | 2 buttons 24×24 (**no Copilot**: folder and ···) at dateX−68 / dateX−28 | `rowButtonsOpenTheLocationAndTheMenu` |
| Empty states | exact texts from RESUMO §2; illustration 117 px; bold title; body 20 px pitch; link `#99EBFF` | `emptyTitle/Body/Link*` | `emptyStatesUseTheMeasuredWording`, `recentsOffShowsThePermissionState…` |
| Colors | background `#191919`/`#FFFFFF`; text `#FFFFFF`/`#1B1B1B`; secondary `#CBCBCB`/`#616161` | `Tokens` | same; contrast ≥ 4.5:1 measured in pixels (`textContrastIsAtLeast4_5InBothThemes`, `emptyStateTextContrast`) |
| Context menus | pinned tile, frequent, Recent/Favorites row, background | items below | `knownFolderMenuUnpinsOnThePage`, `frequentFolderMenuPinsAndRemoves`, `recentRowMenu…`, `theBackgroundMenu…` |
| Tooltips | pinned tile `Fixo` (Pinned) / `Caminho: Armazenado localmente` (Path: Stored locally); ordinary `Caminho: Imagens` (Path: Pictures); row `Caminho: …`; buttons `Abrir o local do arquivo` (Open file location) / `Confira mais ações para esse arquivo` (See more actions for this file) | plain text (`Qt::convertFromPlainText`) | `tooltipsAreThePathAndThePinnedWord` |
| Status bar | `29 itens` (29 items) (9 tiles + 20 rows in the VM); `1 item selecionado` (1 item selected) + file size | `explorerStatusTotalText/SelectionText` | `geometryIsTheMeasuredOne`, `clickSelectsAndDoubleClickOpens` |

Menus (what the app can do; the rest of the Windows menu — Scan with Defender, Give access to, Restore previous versions, Include in library, Pin to Start,
Send to, Open in Terminal, Create shortcut, Open with…, Edit/Print/Ask Copilot — **does not exist here and was omitted**):

* pinned tile: **Abrir** (Open) (bold) · Abrir em nova guia · Abrir em nova janela · Desafixar do Acesso rápido (Unpin from Quick access) ‖ Copiar como caminho (Copy as path) ‖ Copiar (Copy) ‖ Propriedades (Properties)
  (on known folders, "Desafixar" hides them on the page — `home.conf [Quick] UnpinnedKnown`; the side bar's fixed list does not change);
* frequent tile: Abrir · new tab · new window · **Fixar no Acesso rápido** (Pin to Quick access) · **Remover do Acesso rápido** (Remove from Quick access) ‖ …;
* Recent row: Abrir · **Adicionar aos Favoritos** (or Remover dos Favoritos) · **Remover da lista** (Remove from list) ‖ Copiar como caminho ‖ Copiar ‖ Abrir local do arquivo (Open file location) ‖ Propriedades;
  Favorites: **Remover dos Favoritos** (Remove from Favorites) in place of Remover da lista; the ··· button opens the same menu;
* background: Exibir (View) ▸ (Blocos (Tiles) ✓, Conteúdo (Content) grayed) · Classificar por (Sort by) ▸ (grayed) · Agrupar por (Group by) ▸ (grayed) · **Atualizar** (Refresh) ‖ Colar (Paste) (grayed).

Keyboard: arrows move the selection (tile grid; ↓ from the last tile enters the list), Home/End/PgUp/PgDn, Shift extends, Ctrl moves without selecting, **Enter** opens,
**Ctrl+Enter** opens in a new tab, **Delete** = Remove from list / from Favorites (the file is never touched), Ctrl+A, Menu/Shift+F10, Backspace and the mouse buttons go back/forward.
Double click opens; middle click on a tile opens in a new tab.

## INFERRED (not measured in the VM)

* Light hover/selection colors of rows and of the link in the off state; keyboard focus ring (= selection plate); hover of the arrow button.
* Number of columns at widths ≠ 1264 px (formula above, at 125 % Windows shows 3); width of the Date column in narrow windows (`51 %` of the width, between 300 and 612); Activity column hidden when it does not fit.
* Maximum subtitle text (106 px on pinned, 114 on the others, from the ellipses in the frames); status count (`tiles + rows`).
* Limit of 100 rows in Recent and 20 frequent (the VM had < 30); "frequent" rule (≥ 3 opens).
* Wording of "Recent" on but empty (`Seus arquivos recentes aparecerão aqui.` (Your recent files will appear here.) / `Os arquivos que você abrir aparecerão aqui para acesso rápido.` (The files you open will appear here for quick access.)).
* Illustrations: our own vectors in place of the Windows bitmaps. Pill icons: our own vectors (clock, star, two people).

## Conscious divergences

* **Alt+Home**: on the measured Windows 11 it **does nothing** (tested 2×); the app keeps the `Home` action (Alt+Home) and it now opens the Home page.
* The command bar and the View menu of Home (Copy enabled with a selection, View = Tiles/Content, Filter by type) were **not** replicated: the page uses the same behavior
  as the This PC page (file commands disabled); the context menu has Copy.
* Scrolling: the app's bar (Windows' is a 2 px indicator that expands on hover).
* **Recommended** section (absent in the VM) and OneDrive/Microsoft account: they do not exist here.
* Details pane on Home (it only reports the current folder; no handling of its own).

## Captures

`docs/fidelity/home-page/` (offscreen, VM fixture): `home-{dark,light}-dpr{1,2}-{recent,favorites,shared,collapsed}.png` and `window-dpr{1,2}.png`
(whole window with the side bar and the tab). Comparison sheets (dropped from the repository): **on top the VM frame** (content area 1264×684), **below the implementation** (same width, different fixture data):
dark-recent, dark-favoritos, dark-compartilhado, dark-collapsed, light-recent. Reference capture of the Windows interface: not distributed with the repository (third-party material). Remaining visible differences: file icons (Fluent in place of the Windows ones), vector illustrations, the folder
separator (`/` instead of `\\`), glyphs 8 % wider (Selawik × Segoe UI Variable).
