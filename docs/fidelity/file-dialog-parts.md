# Common file dialog — parts (FD-2b): address, pane, list, command bar

Author: Grekto. Files: `pcmanfm/explorerfdparts.{h,cpp}`, `tests/filedialog/tst_fdparts.cpp` (CTest `fd-parts`, `fd-parts-dpr15`, `fd-parts-dpr2`).
Convention: **MEDIDO** (measured: number/text from the VM, quoted) · **ESCOLHA** (choice: my decision where Linux has no equivalent) · **INFERIDO** (inferred: deduction, no measurement) · **NÃO FEITO** (not done).
Measurements: `.state/p8/w31-ref/open-light/RESUMO.md` (round 1, light) and `round2/{A,D,E,G}/RESUMO.md` (dark).

## 1. The uncertain question of the project: do the breadcrumb and the pane work outside the MainWindow?

**Yes, without a single hunk in a file outside the batch** (no `shared:` commit; `bars` and `nav-ui` were not touched and do not need to be re-run because of this batch).

- **Address bar.** `Fm::PathBar` + `explorerPolishAddress(QWidget*)` (explorerchrome.h, a free function, already public) install the `BreadcrumbBehavior`/`CrumbFlyout` on their own
  (hover, pressed, subfolder flyout, rotating chevron, `CrumbIO` on a worker thread). The function only asks for a `Fm::PathBar` with `objectName == "explorerAddress"`;
  the crumbs' QSS rules come from `explorerStyleSheet(dark)` (applied only to the address strip, not to the window). Proven by `stripAndBarsHaveTheMeasuredSizes`,
  `backForwardUp…`, `addressBarEditedByHandIsReported` (a `PathBar` loose in a plain `QWidget`, `QApplication` and not `PCManFM::Application`).
- **Navigation pane.** `setupExplorerNav(Fm::SidePane*, nullptr)` + `explorerNavTree()` work with a hand-made `Fm::SidePane`: the two `qobject_cast<Application*>`
  in `explorerstyle_nav.cpp` return null and the code already handles it (`terminalConfigured()`, `connectToServer`). What the pane brings **and the dialog turns off**: the menu
  rows that act on what is behind a row (mount/eject/Delete/Properties/Empty Trash/open elsewhere), drag out, drop in and open in a new tab/window (`chdirRequested(type != 0)` is ignored).
  The rows that change the pane itself stay (section 4.1).
  Proven by `navigationPaneListsThePlacesWithoutDragsOrDrops` and `navigationPaneItemNavigatesTheList`.
- **List.** `PCManFM::View`/`TabPage` do not fit (menus, DnD, launcher, `Application` casts): `ExplorerFdView : Fm::FolderView` reuses only free pieces of the app:
  `ExplorerContentStyle` (header, light/dark sort arrows, scroll bars), `explorerApplyContentTheme`, `explorerKeepDetailsOrder`, `ExplorerFolderProxy`
  (Type/Size/Date texts, icons from the app's set) and `ExplorerRename::EditorFilter` (inline rename with an invalid-character balloon). The `ExplorerContentStyle`s embed
  `qobject_cast<Application*>`, which returns null outside the app (only `singleClick`).

Pitfalls found (useful to whoever reuses this):
- libfm-qt's `Fm::Folder::makeDirectory` is a **stub** (returns false): "Nova pasta" (New folder) uses `mkdir(2)` (a local folder that has just been listed, `EEXIST` → next number).
- `explorerKeepDetailsOrder` must be called **with the model already set** (otherwise it marks the tree as "kept" without hooking up the reset): the Windows column order only holds this way.
- `PathBar::setPath` emits `chdir` when marking the crumb; the editor (`PathEdit`) is created only in `openEditor()` and is still not "visible" in the same turn (only an explicit `hide()` counts as closed).
- `QTest::mouseMove` to the same global point as the previous test is discarded: move to another point first.

## 2. Geometry (MEDIDO, 96 dpi, client area of the 706x473 frame → 704 px) and how the code reproduces it

| Element | Measured | Code |
|---|---|---|
| Navigation strip | 704x55 | `kAddressRowHeight = 55` |
| Back/Forward/Recent | 96x32 at (4,11) | 3 buttons 32x32 |
| Up | 36x36 at (100,11) | 36x36 button |
| Address box | 341x34 at (137,10), border #D9D9D9 | `PathBar` 34 high; width = `w - 363` (341 at 704 px) |
| Search box | 204x36, hint `Pesquisar em <pasta>` (Search in <folder>) | `kSearchWidth/Height`; sits 11 px from the right edge |
| Command bar | 31 px, #F5F6F7, hairline #E8E9EA (dark #202020) | `kCommandBarHeight = 31` |
| Organizar ▾ (Organize) / Nova pasta (New folder) | 95x26 at x=3 / 89x26 at x=98 | same |
| View mode | 55x26 at x=576 (704-128) | same; **the Preview pane and Help buttons (28x26, x=631/667) were not done** (NÃO FEITO: the pane would only say "Nenhuma visualização disponível." (No preview available.); Help would open the user's browser) |
| Navigation pane | 154x274, 32 px items | `kNavPaneWidth = 154` (the app's pane uses 158 in the main window) |
| List | starts at x=160 and y=86, without the main window's 15 px inset | `FolderView` margin zeroed after `explorerApplyContentTheme` |
| Header | 25 px painted + 4 px before the 1st row (item at y=148 = top+31) | `header()->height() == 29`, as in the main window |
| Columns | Nome (Name) 272 / Data de modificação (Date modified) 144 / Tipo (Type) 120 / Tamanho (Size) 80 | `setCustomColumnWidths({272,144,120,80,0,0,0,0})`; Creation/Deletion/Owner/Group columns hidden; with a 544 px list the 4th is beyond the edge (as in Windows: horizontal scrolling) |
| Rows | pitch 28, item 24 (small plate with 2 px of slack) | the content style answers 28; `uniformRowHeights` on (caution 45(b): it heals if the 1st row ends up without height) |

Modes: default **Details**; the menu has Extra large icons, Large icons, Medium icons, Small icons, List, Details (order MEASURED, round 1). **Tiles** and **Content** do not exist in libfm-qt
(`explorerViewModeSpecs`: "NOT AVAILABLE"): NÃO FEITO. **Thumbnails: in every mode, only for the rows on screen** (section 11; the earlier choice "no thumbnails in any mode" is withdrawn): extra large / large / medium are `IconMode` with 128 / 96 / 48 px icons, small icons and List are the compact mode and Details the list, the last three with 16 px icons; the thumbnail has the size of the icon of the mode.

## 3. List colours (MEDIDO)

| State | Light | Dark |
|---|---|---|
| Background | #FFFFFF | #191919 |
| Selected **with** focus | #CCE8FF + 1 px outline #0078D4 | #505050 + outline #C3C3C3 (round2/G) |
| Selected **without** focus | #CCE8FF + #0078D4 (round 1 measured it only once; INFERIDO the same) | #333333, **no** outline (round2/G) |
| Hover | #E5F3FF | #4D4D4D (INFERIDO: the list's dark hover was not measured; it is the main window's) |
| Command bar / strip | #F5F6F7 / #FFFFFF | #202020 / #191919 (INFERIDO the dark hairline #2B2B2B and the field border #3A3A3A) |

Implementation: `FdStyle` (a QProxyStyle around `ExplorerContentStyle`) paints the dialog's small plate first and strips `State_Selected/MouseOver/HasFocus` from what the app's style
sees (the app's uses the main window's tokens, which differ: black border on the current item). Side effect: the Date/Type/Size columns of a selected row get the
secondary (grey) ink, not black/white (INFERIDO acceptable: contrast ≥ 4.5:1 in both themes). Live theme: `PaletteChange` → one event-loop turn later, stylesheet first and palette afterwards
(`liveThemeSwitchEqualsAWindowOpenedAfterIt`). `ExplorerFd::Environment::darkTheme` is **not** read (the app's style decides from the palette; a single criterion).

## 4. Navigation pane: MEDIDO × choice

Measured (round2/D, Windows order): `Início` (Home), `Galeria` (Gallery), `OneDrive`, `Área de Trabalho` (Desktop), `Downloads`, `Documentos` (Documents), `Imagens` (Pictures), `Músicas` (Music), `Vídeos` (Videos) (pinned), recent folders,
separator, `Este Computador ▾ (unidades)` (This PC ▾ (drives)), `Rede` (Network); **the tree opens scrolled down to `Vídeos`** (the 8 items above are above the visible area).

Choice (what exists on Linux, coming from the app's `PlacesModel`, unchanged):
- `Início` → becomes the **home folder** (the app's Home is a `home:///` page; in the dialog there are only folders). ESCOLHA.
- `Galeria`, `OneDrive`: **do not exist** on Linux, are not invented.
- `Área de Trabalho, Downloads, Documentos, Imagens, Músicas, Vídeos`: the XDG folders that exist (same list as the app). User bookmarks (`gtk-3.0/bookmarks`) appear as in the app.
- `Lixeira` (Trash): appears (an app place), but the Trash is `trash:///` (virtual): **clicking does not navigate** in phase 1. `Rede` (`network:///`): same (no remotes in phase 1).
- `Este Computador` → navigates to **`/`** (there is no drives page in the dialog; INFERIDO). Mounted drives navigate normally; unmounted ones mount (libfm flow).
- Initial scroll to `Vídeos`: measured, **no longer done**. It assumed the Windows order of the libraries; with the order, the pinned folders and the hidden rows of the user it put
  the first rows out of sight, and the pane of the app opens at the top.
  Draggable divider and minimum width: NOT MEASURED, not done.

### 4.1 The pane is the pane of the app

What the user did to the navigation pane of the main window is what every Open / Save dialog shows, also the one other programs get through the portal (profile of the opt-in record,
`file-dialog-portal.md`), and what is pinned or unpinned in the dialog is what the app shows. Both build the pane with the same code from the same three stores; nothing is copied:

| Store | Holds | Read / followed / written by |
|---|---|---|
| `gtk-3.0/bookmarks` | pinned folders, their names and order | `Fm::Bookmarks`; edits through `ExplorerQuickAccess` |
| `settings.conf`, `[Places] HiddenPlaces` | places unpinned from the pane | `ExplorerQuickAccess` |
| `libraries.json` + `library-icons/` | libraries: shown, folder, order, icon | `ExplorerLibraries` (`libraries.md`) |

- **Writing.** A change is written at once: the file is read again under a lock (`flock` on its folder, no lock file) and only that change is put over it. Opening a dialog writes and
  creates nothing; a profile folder that does not exist is created by the first change only, and starts from the settings of the application's former name when there are any
  (`ExplorerLegacyMigration::migrateConfigBeforeFirstWrite`: a folder that exists is never migrated into). `ExplorerQuickAccess` is the only writer of `HiddenPlaces`: `Settings` reads it
  and leaves it alone, so a process that heard nothing of another one's change (no inotify instance left) does not undo it.
- **When the lock is taken.** The interface waits 200 ms at most. Then the change is shown and tried again every 250 ms while it waits (no timer otherwise); after 10 s it is written
  without the lock (its holder is stopped), and at the latest when the process ends.
- **When the bookmarks cannot be written** (read-only, unreadable), the pane shows what is on disk and a box names the file.
- **Which bookmarks file.** `Fm::Bookmarks` uses `gtk-3.0/bookmarks` when it has an entry and `~/.gtk-bookmarks` otherwise, and decides once per process. After the last favourite was
  removed a new process therefore worked on another file than the ones already open. `ExplorerQuickAccess` puts it on the right one (without a patch): the newer file when it has an
  entry; while it is empty, whichever was written last (up to 0.4.1 the pins went to the older file when the newer one was empty: they stay in use); without a newer file, the older one.
  Neither is created, merged or changed by opening a window. No neutral content would do: libfm looks at the entries, and an entry is a row in every program.
- **Following.** One inotify watch on the profile folder, no timer. A dialog that is open follows pins, unpins, libraries, light / dark and the icon theme; an app that is open
  follows the dialog. While the profile folder does not exist, the nearest existing folder above it is watched.
- **Menu in the dialog**: Expand / Collapse, Pin to / Unpin from Quick access, Pin current folder to Quick access, Copy as path; on the empty area, Expand all folders and Expand to
  current folder. The other rows of the app's menu open windows or act on a folder, a drive or the Recycle Bin, and are left out.
- **Different on purpose**: the width (each dialog key remembers its own); what is expanded and the two marks of the empty area belong to one window, in the app too, and every pane
  opens with the defaults; `Home` opens the personal folder and `This PC` opens `/`; the Recycle Bin and Network do not navigate; no drag and drop, so pinned folders are reordered in the app.
- **Limit**: pinning from the menu of a file or folder in the main window, and the bookmark editor, still go through libfm's own save, which does not take the lock or tell of a failure.
- **Limit**: a pinned folder on a mount that never answers still stops the start of the dialog, and of the app: libfm looks for `<folder>/.directory` on the GUI thread when it reads the
  bookmarks (`Fm::BookmarkItem`). Libraries on such a mount do not.

Tests: `tst_fdnavsync` (CTest `fd-nav-sync`): the app and the real `--file-dialog` in two processes on one private profile, compared row by row (text, order, icon, pin, divider,
target, expansion, current row, pixels) after each kind of change, for a dialog opened afterwards, one already open and one of the app itself; the menu, simultaneous writers, a
library on a mount that never answers. Through the real portal backend: `portal-profile`, `test_the_navigation_pane_is_the_one_of_the_recorded_profile`.

## 5. Address bar and buttons (MEDIDO round2/E)

Exact tooltips: `Voltar para <pasta anterior> (Alt + Seta para a Esquerda)` (Back to <previous folder> (Alt + Left arrow); with no history: `Voltar (Alt + Seta para a Esquerda)`, INFERIDO),
`Avançar (Alt + Seta para a Direita)` (Forward (Alt + Right arrow)), `Locais recentes` (Recent locations), `Até "<pasta pai>" (Alt + Seta para Cima)` (Up to "<parent folder>" (Alt + Up arrow); at the root: `Subir (Alt + Seta para Cima)`, INFERIDO).
Back starts **disabled** (MEDIDO). Folder names go through `explorerSafeText` and the tooltip is shown as **escaped text** (`Qt::convertFromPlainText`): `<b>x&amp;` never becomes HTML.
`Locais recentes` opens a list (history backwards and forwards, most recent first; `&` doubled so it does not become a mnemonic).
Click on the empty area / **F4** → editing with the whole path selected (MEDIDO). **Ctrl+L and Alt+D do nothing** in Windows (MEDIDO) and here too. Esc closes the editing (from `PathBar`).
Alt+←/→/↑ apply across the whole set (widget shortcuts); Backspace in the list = parent folder (round 1); F2 renames; Delete → Trash (`ExplorerFilePrompts::trashFiles`, with confirmation); F5 reloads;
Ctrl+E goes to the search. The typed text + Enter is reported in `currentPathEdited(text)` and the view navigates if it is a local folder; the footer (FD-2c) decides the rest (errors, file, wildcard).

## 6. Search (partially MEDIDO)

204x36 box, hint `Pesquisar em <pasta>`, magnifier on the right, ✕ when typing. **Phase 1: filters the current folder by substring, case-insensitive, NO recursion** (Windows uses Windows Search; recursive
search costs time and leaks into subfolders the user did not open: §6 of the project). Typing with a 150 ms *debounce* (one O(n) pass per pause, never one per key). The search is
**per folder**: navigating clears it. No result: **"Nenhum item corresponde à pesquisa."** (No item matches the search.) (MEDIDO). Empty folder: **"Esta pasta está vazia."** (This folder is empty.) (INFERIDO: the measurement was lost in the VM, round2/E).
No permission: **"Você não tem permissão para acessar esta pasta."** (You do not have permission to access this folder.) (INFERIDO). Nonexistent path: **"O caminho não existe."** (The path does not exist.) (MEDIDO, the same sentence as the error boxes).

## 7. Organizar ▾ (Organize) (MEDIDO round2/A): 13 items, order and states

Order: Recortar (Cut), Copiar (Copy), Colar (Paste), Desfazer (Undo), Refazer (Redo), —, Selecionar tudo (Select all), —, Layout ▸, Opções (Options), —, Excluir (Delete), Renomear (Rename), Remover propriedades (Remove properties), Propriedades (Properties), —, Fechar (Close).

| Item | none | file | folder | Note |
|---|---|---|---|---|
| Recortar / Copiar | 0 / 0 | 1 / 1 | 1 / 1 | libfm clipboard (`cutFilesToClipboard`); Recortar 0 in a read-only dialog |
| Colar | 0 | 0 | 0 | MEASURED always 0 (empty clipboard); here 1 only if there are URLs on the clipboard and the dialog is not read-only |
| Desfazer / Refazer | 0 | 0 | 0 | MEASURED, no undo stack |
| Selecionar tudo | 0 | 0 | 0 | MEASURED 0 (uncertain); **divergence**: 1 when the dialog is multi-selection and there are items |
| Layout ▸ | 1 | 1 | 1 | submenu with only "Painel de navegação" (Navigation pane) (toggle); Details/Preview pane: NÃO FEITO |
| Opções | 0 | 0 | 0 | MEASURED |
| Excluir / Renomear | 0 | 1 | 1 | 0 when read-only |
| Remover propriedades | 0 | 1 (MEASURED) | 0 | **divergence: always 0** (there is no property writer) |
| Propriedades | 1 | 1 | 1 | `showExplorerProperties` (the app's dialog); with no selection, the current folder |
| Fechar | 0 | 0 | 0 | MEASURED |

The states are recalculated in `aboutToShow`. Test: `organizeMenuHasTheMeasuredItemsInOrderAndStates` (states row `0000010010` / `1100011110`).

## 8. New folder (MEDIDO round2/G)

Creates `Nova pasta` (if it exists: `Nova pasta (2)`, `(3)`… — the numbered form is Windows', INFERIDA for the text), selects it and opens inline editing with **the whole name selected**; Enter confirms the typed text
(renames on disk). Disabled and without effect in a read-only dialog, in a remote location and outside a local folder. Ctrl+Shift+N does **not** do anything (MEDIDO, round2/F).

## 9. Safety and performance (§6 of the project)

| Rule | How | Test (RED by mutation seen) |
|---|---|---|
| No DnD (out and in) | `dragEnabled/acceptDrops` false on the list and the pane, `NoDragDrop`; `childDrag*Event` ignore | `noContextMenuNoDragNoLauncher` (mutates `dnd`/`dnd2`: fails at `!dragEnabled()`) |
| No context menu on the list | `contextMenuEvent` accepts and does nothing; `onFileClicked` only handles `ActivatedClick`; the pane keeps only the rows of section 4.1 | `noContextMenu…` (mutates `ctxview`: it fails) and `theMenuOfTheDialogOnlyOffersWhatAChooserCanDo` |
| Hostile names | `explorerSafeText` + escaped tooltip + doubled `&` in menus; the returned value is always the real path | `tooltipsWithHostileNamesAreShownAsPlainText` (mutates `tips`) |
| Remotes | `isRemote()` (`Environment::isRemoteMount`, otherwise `CrumbIO::isRemoteMountCached`, which never reads /proc nor blocks) refuses to navigate, create a folder and paste | `remotePlacesAreRefusedWithoutTouchingThem`, `newFolderRefuses…` (mutates `remote`) |
| Folder that hangs | no I/O on the GUI thread: the listing is libfm's on a worker thread; the test defines `g_file_query_info` (3.5 s watchdog) and requires 0 calls on the GUI and 30+ 10 ms beats in 1 s | `aFolderThatDoesNotAnswerNeverBlocksTheGuiThread` (mutates `gui`: 1 call on the GUI) |
| 50,000 items | thumbnails only for the rows on screen and one screen around them (section 11: O(rows on screen) requests, none while the listing arrives); `uniformRowHeights`; O(n) filter with *debounce*; measured by **thread CPU time** (`CLOCK_THREAD_CPUTIME_ID`) | `fiftyThousandFilesDoNotFreezeTheGuiThread` (Debug -O0, loaded machine: load 790-1350 ms of CPU **in total**, longest GUI slice 13-43 ms, 5 filter keystrokes 42-75 ms; test limits: slice < 2500 ms, filter < 6000 ms; mutates `uniform`: slice 2933 ms, fails) |

**`mkdir(2)` on the GUI thread** (New folder) is the only new synchronous I/O: it is a local folder that has just answered the listing (the list only shows local folders and `isRemote` has already refused FUSE/gvfs ones).
If the folder hangs at exactly that moment the GUI waits; I left it that way because it is an explicit user action (UNCERTAIN whether a *pthread* with a deadline is worth it).

## 10. Divergences from the frozen API (§3.3)

Only **additions** in `explorerfdparts.h` (no signature changed): `ExplorerFdView::{setMode, useModel, setMultiSelection, dark, hoverRow, Key, keyCommand, itemActivated}`;
in `ExplorerFdParts`: measurement constants, `canGoBack/Forward/Up`, `goBack/goForward/goUp`, `backHistory`, `createNewFolder`, `setNavigationPaneVisible`, `emptyText`, `visibleNames`, `itemCount`, `isLoading`
and the children's accessors (`pathBar`, `backButton`…, `organizeMenu`, `viewMenu`, `navTree`). `ExplorerFdParts` keeps emitting `activated/currentPathEdited/directoryChanged/selectionChanged`.
`activated(path, true)` **also** makes the list enter the folder (the owner may react to the signal).
`tests/filedialog/CMakeLists.txt`: `ENABLE_EXPORTS ON` on `tst_fdparts` (the test exports `g_file_query_info`) and two CTest entries `fd-parts-dpr15` / `fd-parts-dpr2` right below `fd-parts`.
New strings: `QCoreApplication::translate("ExplorerFileDialog", "...")`, source in pt-BR (the app's dialog convention); the `.ts` files will be regenerated by FD-6.

## 11. Thumbnails

**Decision (replaces "no thumbnails in any mode", sections 2 and 9 and `file-dialog-design.md` 7):** the dialog shows thumbnails in every view mode (extra large, large, medium, small icons, List, Details). The thumbnail has the size of the icon of the mode (128, 96, 48 px in the icon modes, 16 px in small icons, List and Details; multiplied by the display scale, like the main window). The icon of the type is drawn first and the picture replaces it when it is ready. The work is done only for the rows on the screen and one screen around them, by one worker (two on a machine with two or more cores), so a folder of 50 000 files opens for the same CPU time as before.

**What libfm already did** (measured with the slot `libfmOwnLoaderFollowsPaintsAndNeverWithdraws`, `FDTHUMBS_LIBFM=1`, 1 500 pictures): `Fm::ProxyFolderModel::data()` asks for a thumbnail the first time a row's decoration is read, which happens when the row is painted, so it does **not** ask for all rows (10 answers standing still in Details, 8 in Large icons). What it lacks for the dialog: (1) a request is never withdrawn, so a scroll that jumps over 8 pages leaves the worker producing every page that was painted on the way (95 and 104 pictures, nobody sees them); (2) the pictures stay in the model item for ever (no bound); (3) one worker thread shared by the whole process at normal priority; (4) the answer comes back with a blocking queued call to the GUI thread. Patching libfm was not needed: the dialog keeps libfm's loader off (`setShowThumbnails(false)`) and has its own.

**How it works** (`pcmanfm/explorerfdthumbs.{h,cpp}`, `ExplorerFdView::refreshThumbnails`):

- `ExplorerFdThumbs::image(info)` is a lookup in an LRU cache and never starts work: the proxy (`FdProxy::data`, column 0, `DecorationRole`) calls it for every painted row. A video thumbnail keeps the application's stamp (`stampThumbnail`), as in the main window.
- The rows to read are found from the view: two binary searches over `visualRect` give the first row that ends below the top of the viewport and the last one that starts above its bottom (down-flowing views: Details and the icon modes; the compact modes flow sideways, so the same search runs on x), plus one screen on each side, nearest first, at most 512 rows (and at most half of the cache bytes). Nothing is guessed from the model signals.
- `setWanted(rows)` withdraws the queued requests and cancels the running ones of the rows that left the screen, and hands the missing ones, in the order of nearness, to `Fm::ThumbnailJob` (the reader of the main window: the freedesktop cache in `~/.cache/thumbnails` first, then the picture or the external thumbnailer, with the size limits and "local files only" of the profile). One file per job, so a job can be withdrawn. The workers run at nice 10.
- The cache keeps 1 024 pictures / 16 MiB at most (an unreadable file counts as an entry). Changing the mode, or the folder, forgets it.
- No timer lives in the loader. The refresh is armed by a paint of the list (30 ms coalescing, one timer at a time) and does nothing while the listing arrives (`pauseThumbnails` / `resumeThumbnails` around the load, no request before the folder is complete); nothing runs in an idle dialog.
- The option "show thumbnails" (default on) is read once when the dialog is built: from the live settings inside the app, from `[Thumbnail]` of the profile's `settings.conf` (read only, together with the size limits and "local files only") in `explorerqt --file-dialog` and in the portal backend. Off: no loader object, no job, nothing read from or written to the cache folder. The dialog never lists a remote folder (`navigate()` refuses it), and the job applies "local files only" besides.
- Thumbnails of the Details and List modes are drawn by the same delegate and style as the main window at the icon size; no row height changed (28 px rows, 25 px header).

**Cost** (Debug -O0, `taskset -c 0`, median of 5 interleaved runs of `FDTHUMBS_BENCH=1 tst_fdthumbs bench`, private HOME and cold thumbnail cache; "before" = the commit without the loader, "off" = the new code with the option off, "on" = the option on; CPU time of the GUI thread unless it says process):

| What | before | off | on |
|---|---|---|---|
| open 50 000 files, Details: GUI CPU (ms) | 703.8 | 725.4 | 710.4 |
| open 50 000 files, Large icons: GUI CPU (ms) | 717.5 | 730.7 | 731.2 |
| open 50 000 files: malloc calls (Details) | 7 729 767 | 7 729 754 | 7 729 771 |
| open 50 000 files: resident memory growth (Details, KiB) | 209 668 | 209 876 | 209 840 |
| open 2 000 pictures, Details: GUI CPU (ms) | 33.6 | 34.4 | 39.0 |
| open 2 000 pictures, Large icons: GUI CPU (ms) | 30.9 | 30.6 | 35.2 |
| open 2 000 pictures, Extra large icons: GUI CPU (ms) | 32.4 | 32.2 | 36.7 |
| scroll through the 2 000 pictures, Large icons: GUI CPU (ms) / worst frame (ms) | 268.6 / 1.8 | 277.2 / 1.9 | 311.1 / 1.9 |
| the same: process CPU, workers included (ms) | 333.9 | 343.5 | 2 437.7 |
| the same: resident memory growth (KiB) | 0 | 0 | 10 968 |
| scroll through the 2 000 pictures, Details: GUI CPU (ms) / worst frame (ms) | 510.6 / 3.8 | 533.9 / 4.1 | 559.0 / 5.0 |
| the same: process CPU, workers included (ms) | 538.1 | 563.5 | 1 420.9 |

Reading the table: the opening of a folder of 50 000 files costs the same (the three columns differ by less than the run-to-run spread; identical to within 20 malloc calls, because nothing is asked while the listing arrives and only the rows on screen are asked afterwards). The 4-5 ms more when 2 000 pictures open with the option on are the first screen's pictures being drawn. The scroll through every picture of a cold folder makes the workers generate the 2 000 thumbnails (decode + a PNG written to the freedesktop cache): that is the process CPU of the last column, paid by a nice-10 thread, once per picture (a later visit reads the cache); the GUI thread's worst frame stays 1.9 ms (Large icons) and 5.0 ms (Details). Mallocs of the "on" scroll rows are process-wide (the workers' decoding). The memory growth is the cache (16 MiB limit).

**Tests** (`tests/filedialog/tst_fdthumbs.cpp`, CTest `fd-thumbs`, `fd-thumbs-dpr15`, `fd-thumbs-dpr2`; they need `EXPLORER_TEST_HOOKS`: the loader's counters, `ExplorerFdParts::thumbnailStatsForTests`, exist only in test builds and the Release build does not define them): every mode shows the thumbnail of each visible row (the colour of each test picture is found in the pixels of the grab, its size is the mode's icon x DPR, the icon of the type shows first while a slow worker delays the picture); 3 000 pictures and 50 000 files ask for O(rows on screen) pictures (at most three screens' worth, none during the load); the option off means no loader, no request and no file in the cache folder; a jump scroll cancels the requests of the pages left behind; the cache stays within its limits while scrolling through 1 200 pictures; leaving a folder forgets its pictures; the folder loads, scrolls and takes keys while a worker takes 300 ms per picture (longest GUI slice); the real `explorerqt --file-dialog open` process shows the colours with the option on and shows none, with no cache file, with `ShowThumbnails=false` in the profile. Mutants (each one makes a slot fail): ask for every row, ignore the option, never withdraw, no cache limit, thumbnail of a fixed size, no device pixel ratio, no pause while loading, no follow-the-screen refresh.

**A hung external thumbnailer.** `Fm::Thumbnailer::run` (libfm-qt) waits for the program with `g_spawn_command_line_sync`, without a limit, and `Fm::ThumbnailJob` has ONE worker thread: a decoder that never returns held the worker for ever (measured: a fake thumbnailer that sleeps, `thumbsStarted 2, thumbsLoaded 0`). libfm-qt is not patched: the loader of the dialog watches its own jobs. A job that has not answered after 15 s (`kStuckMs`) is abandoned (its worker lives until the end of the program, it cannot be killed from outside), the file is marked as failed, the MIME type gets no more external-thumbnailer jobs in this dialog, and the pool grows by one thread per abandoned worker, at most 4 (`kMaxAbandoned`); after that no external thumbnailer is started at all (the built-in readers of pictures still run). Test `aHungExternalThumbnailerDoesNotHoldTheWorkers`: a real process, a private `XDG_DATA_HOME` with its own MIME type and a `.thumbnailer` that sleeps, six hung files + 12 pictures: the pictures are painted, at most `workerCount + 12` jobs start. (Why a first attempt did not invoke the program: the MIME type of the test files was unknown to the shared-mime-info database of the private profile, so `*.thumbnailer` for it was never looked up; `update-mime-database` on the private `XDG_DATA_HOME` fixes it, after the XML file is closed.)

**11b. The thumbnail cache on disk (option "Keep a cache of thumbnails", w78).** The dialog and the main window read and write the same freedesktop cache, `$XDG_CACHE_HOME/thumbnails` (`g_get_user_cache_dir()`, normally `~/.cache/thumbnails`): `normal` (128 px), `large` (256), `x-large` (512), chosen by the edge asked for (icon x device pixel ratio), name = md5 of the file's URI, valid while `Thumb::MTime` equals the file's mtime. The folder is shared with other programs. Key `[Thumbnail] CacheEnabled` of `settings.conf` (default true; absent = true), set from Folder Options > View. In the app the process-wide switch is `Fm::ThumbnailJob::setDiskCacheEnabled` (libfm-qt patch 0011), so the main window and the in-process dialog follow it at once; `explorerqt --file-dialog` and the portal backend read the key in `installFdThumbnails` when they start, so a dialog that is already open keeps the value it started with.
- *On* (the old behaviour plus failure markers): a valid PNG is read, otherwise the picture is made and written; a file that was read but that no decoder or thumbnailer could handle gets the marker `thumbnails/fail/explorerqt/<md5>.png` (1x1 PNG, `Thumb::URI`, `Thumb::MTime`, folders 0700) and is skipped until its mtime changes. Only our subfolder is read; the `fail/` folders of other programs are not. Not marked: over the size limits, unreadable file, cancelled job (the watchdog of the dialog that gives up a hung thumbnailer cancels the job, so a timeout never becomes a marker), a type with no thumbnailer. The markers are checked only after a cache miss, so a folder whose PNGs are all valid does the same work as before.
- *Off*: no PNG is read or written, no marker, no `mkdir`; an external thumbnailer writes a private temporary file (0600, in `TMPDIR`) that is read and removed. Pictures still appear (made for the session; the dialog's LRU still applies).
- *Deleting* (`pcmanfm/explorerthumbcache.*`, only from Folder Options on a ticked -> unticked Apply/OK, after a confirmation whose initial focus is Cancel, and only after the settings were saved): regular files named `<32 lower-case hex>.png` in `normal`, `large`, `x-large`, `xx-large` and `fail/explorerqt` of the same filesystem; nothing else (no other `fail/` subfolder, no other name, no sub-folder, no link followed or removed, no file mounted from another filesystem, no FIFO opened). Every folder is opened with `openat(O_NOFOLLOW|O_DIRECTORY)` below its parent's descriptor and entries are removed with `unlinkat`, so a folder swapped for a link during the sweep is not followed; a `thumbnails` folder that is itself a link is refused. It runs on a detached thread at nice 10 (after giving in-flight thumbnail jobs up to 1.5 s) and the GUI thread only receives the result.
- Cost (Debug -O0, `taskset -c 0`, private cold `XDG_CACHE_HOME`, CPU time; "before" = the same source without patch 0011, built the same way). **Dialog** (`FDTHUMBS_BENCH=1 tst_fdthumbs bench`, 8 interleaved runs each, old test binary + old libfm vs new binary + new libfm, thumbnails on): opening 50 000 files in Details 637.5 -> 640.6 ms (identical to 13 mallocs of 7.7 million), in Large icons 647.3 -> 674.2 ms (+4.2 % of the median, ranges 636-689 and 639-722 overlap, mallocs 7 715 737 -> 7 715 738; no code of that path changed and the cause was not isolated: machine noise or code layout), 2 000 pictures in Details 35.5 -> 35.8 ms, Large icons 32.0 -> 32.0 ms, scrolling through the 2 000 pictures (worker CPU included) 2158 -> 2180 ms (icons) and 1212 -> 1196 ms (Details). **The reader of the main window and the dialog** (`Fm::ThumbnailJob`, `w78_thumbbench`: 400 pictures 400x300 + 150 files a fake thumbnailer cannot handle, 5 interleaved runs, medians): generating and writing the cache 478 -> 491 ms, a revisit that reads the cache 55-58 -> 56-58 ms (no change), failing files first visit 67 -> 92 ms (+25 ms to write 150 markers; the 113 ms of thumbnailer processes is the same), failing files second visit 60 ms + 112 ms of thumbnailer processes -> 10 ms + none (this is the saving), cache off 314 ms per pass of the 400 pictures (everything is made again) and the failing files cost what they cost before on every visit.
- Tests: `thumbcache-purge` (`tests/thumbcache`), `libfm-thumb-cache` (`tests/libfmdata/tst_thumbcache_libfm.cpp`), `fd-thumbs*` `theRealFileDialogProcessHonoursCacheEnabled` (the real `--file-dialog` process), `explorer-folder-options` (the box, the confirmation, Restore Defaults, failed save).


**Mutants of the tests of this section** (each applied to the code, the named test fails, restored; run on the final tests):

| Mutant | Test that kills it | Failure |
|---|---|---|
| worker without `nice` | `theWorkersRunAtALowerPriority` | no worker lowered its priority |
| not resuming a folder that was already loaded | `aFolderThatWasAlreadyLoadedStillGetsItsThumbnails` | the second dialog got no thumbnail |
| picture on any column | `onlyTheNameColumnCarriesThePicture` | row 0 column 1 carries the picture |
| the dialog process without the size limit of the profile | `theRealFileDialogProcessAppliesTheSizeLimitOfTheProfile` | the file over the limit is read |
| a running job is not cancelled | `aRunningJobIsCancelledWhenItsRowLeavesTheScreen` | cancelled while it ran but read anyway |
| cache without the duplicate check | `theCacheHoldsOnePictureAndRespectsItsByteLimit` | the cache holds the same picture twice (compared values differ) |
| video without the application's stamp | `theFileDialogKeepsTheStampOnAVideoThumbnail` (`tst_appicons`) | the frame is a plain picture |
| cache limited by count only, not by bytes | `theCacheHoldsOnePictureAndRespectsItsByteLimit`, `theCacheStaysWithinItsLimitsWhileScrollingThroughEverything` | 48 000 000 bytes cached |
| DPR ignored in the picture's size | `everyModeShowsThumbnailsOfTheRowsOnScreen` (DPR 2 entry: the size is the icon x DPR) | thumbnail 128 x 96, the mode's icon is 256 px |
| picture applied by the row index, not by the file | `aPictureFollowsItsFileWhenTheOrderChanges` | the arrival of a picture repainted row 0, which is another file now |
| the option read at every paint | `theOptionIsReadOnceNotAtEveryPaint` | asked 10 times to build the dialog |
| no watchdog | `aHungExternalThumbnailerDoesNotHoldTheWorkers` | 0 of 12 colours painted |
| the pool not grown by the abandoned worker | the same | 0 of 12 colours painted |
| the MIME type not poisoned | the same | 16 jobs started |

No mutant is equivalent (each changes an observable thing). The first seven rows are the survivors of the review, the next four the ones it asked for afterwards (bytes, DPR, index, option per paint), the last three belong to the watchdog.

**Visual verdict** (2026-12-06; `FDTHUMBS_SHOTS=<dir> [FDTHUMBS_DARK=1] [QT_SCALE_FACTOR=2] tst_fdthumbs capturesForReview`: 24 pictures, 6 modes x light / dark x DPR 1 / 2, each one looked at; 30 pictures of three proportions (landscape 4:3, portrait 3:4, square, each a colour-quadrant pattern with a diagonal so a stretch or a wrong crop shows), a folder and a text file on the first screen, the 3rd item selected and the 5th under the pointer). The picture is scaled to fit the icon box keeping its proportion (no crop, no stretch) and centred in it; the plates under it are the ones of the main window (`explorerPaintCellPlates` is the same function, called from the dialog's paint event); the thumbnail is opaque on top of the plate in both states, in light and dark; at DPR 2 the pictures are as sharp as at DPR 1 (the edge asked for is the icon x 2). No defect >= 2 px was found; no code was changed for this check. The main window itself was not captured for a pixel comparison of the margins: "same drawing" rests on the shared plate function, the shared item delegate and the shared stamp, not on a diff of two pictures.

| Mode | Verdict |
|---|---|
| Extra large (128) | Landscape 128 x 96, portrait 96 x 128 and square 128 x 128 keep their proportion and sit centred in the 128 box above the label; the folder and the text file keep the icon of the type at the same size; selection and hover plates cover picture + label, the picture is not tinted. |
| Large (96) | Same as extra large at 96 px; the label of the selected item is inside its plate with a few px of air. |
| Medium (48) | Pictures proportional and centred over the label; the plate is the measured 74 px one of the main window, so a 12 character name ("img-0001.png", 77 px of text) is 1-2 px wider than the plate: the same plate and the same text as the main window's Medium mode, not a thumbnail effect. |
| Small icons (16) | 16 px pictures (landscape 16 x 12) vertically centred on the text line in the row, same as the folder and the text file icons; selection and hover plates as in the main window. |
| List | Identical to Small icons in this dialog (one flow of rows in columns; the pre-existing layout, not a thumbnail matter); thumbnails aligned with the labels. |
| Details | 16 px picture in the name column, 28 px rows unchanged, the focus frame and the hover plate run over the whole row; the Date and Type columns are untouched. |

The video with the stamp is not in these pictures (it needs a planted frame and an application for the type); its pixels are measured by `theFileDialogKeepsTheStampOnAVideoThumbnail` (`tst_appicons`, DPR 1 / 1.5 / 2: frame and the player's icon on the screen). That test compared a logical rectangle with the device pixels of the grab and failed only at DPR 2 (`frame pixels 0` although the picture was painted, checked on the grab); it now scales the rectangle by the device pixel ratio.

**What is not done / limits.** A very large window with small icons can show more rows than the 512 the loader asks for at once (or than half the cache bytes allow at big sizes): the rows beyond keep the icon of the type. A file that has no thumbnail is remembered in memory while the dialog stays in the folder and, since libfm-qt patch 0011, on disk too (section 11b). An external thumbnailer (video, PDF) starts a process per file on the worker, and a change of the options in the app ("show thumbnails", "Keep a cache of thumbnails") shows in the next dialog opened, not in one that is already open. Tiles and Content (section 2) still do not exist.
