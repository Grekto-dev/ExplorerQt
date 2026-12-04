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
  in `explorerstyle_nav.cpp` return null and the code already handles it (`terminalConfigured()`, `connectToServer`). What the pane brings **and the dialog turns off**: context menu
  (mount/eject/hide/Delete/Properties/Empty Trash), drag out, drop in and open in a new tab/window (`chdirRequested(type != 0)` is ignored).
  Proven by `navigationPaneListsThePlacesWithoutMenuOrDrops` and `navigationPaneItemNavigatesTheList`.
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
(`explorerViewModeSpecs`: "NOT AVAILABLE"): NÃO FEITO. No thumbnails in any mode (`setShowThumbnails(false)`): extra large/large are `IconMode` with 128/96 px icons, ESCOLHA.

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
- Initial scroll to `Vídeos`: done only when the scroll range leaves the row **exactly** at the top (a clamped value would cut a row in half); with few items the tree stays at the top.
  Draggable divider and minimum width: NOT MEASURED, not done.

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
| No context menu | `contextMenuEvent` accepts and does nothing; `onFileClicked` only handles `ActivatedClick`; pane `PreventContextMenu` | `noContextMenu…` and `navigationPane…` (mutates `ctxview`, `navctx`: they fail) |
| Hostile names | `explorerSafeText` + escaped tooltip + doubled `&` in menus; the returned value is always the real path | `tooltipsWithHostileNamesAreShownAsPlainText` (mutates `tips`) |
| Remotes | `isRemote()` (`Environment::isRemoteMount`, otherwise `CrumbIO::isRemoteMountCached`, which never reads /proc nor blocks) refuses to navigate, create a folder and paste | `remotePlacesAreRefusedWithoutTouchingThem`, `newFolderRefuses…` (mutates `remote`) |
| Folder that hangs | no I/O on the GUI thread: the listing is libfm's on a worker thread; the test defines `g_file_query_info` (3.5 s watchdog) and requires 0 calls on the GUI and 30+ 10 ms beats in 1 s | `aFolderThatDoesNotAnswerNeverBlocksTheGuiThread` (mutates `gui`: 1 call on the GUI) |
| 50,000 items | no thumbnails; `uniformRowHeights`; O(n) filter with *debounce*; measured by **thread CPU time** (`CLOCK_THREAD_CPUTIME_ID`) | `fiftyThousandFilesDoNotFreezeTheGuiThread` (Debug -O0, loaded machine: load 790-1350 ms of CPU **in total**, longest GUI slice 13-43 ms, 5 filter keystrokes 42-75 ms; test limits: slice < 2500 ms, filter < 6000 ms; mutates `uniform`: slice 2933 ms, fails) |

**`mkdir(2)` on the GUI thread** (New folder) is the only new synchronous I/O: it is a local folder that has just answered the listing (the list only shows local folders and `isRemote` has already refused FUSE/gvfs ones).
If the folder hangs at exactly that moment the GUI waits; I left it that way because it is an explicit user action (UNCERTAIN whether a *pthread* with a deadline is worth it).

## 10. Divergences from the frozen API (§3.3)

Only **additions** in `explorerfdparts.h` (no signature changed): `ExplorerFdView::{setMode, useModel, setMultiSelection, dark, hoverRow, Key, keyCommand, itemActivated}`;
in `ExplorerFdParts`: measurement constants, `canGoBack/Forward/Up`, `goBack/goForward/goUp`, `backHistory`, `createNewFolder`, `setNavigationPaneVisible`, `emptyText`, `visibleNames`, `itemCount`, `isLoading`
and the children's accessors (`pathBar`, `backButton`…, `organizeMenu`, `viewMenu`, `navTree`). `ExplorerFdParts` keeps emitting `activated/currentPathEdited/directoryChanged/selectionChanged`.
`activated(path, true)` **also** makes the list enter the folder (the owner may react to the signal).
`tests/filedialog/CMakeLists.txt`: `ENABLE_EXPORTS ON` on `tst_fdparts` (the test exports `g_file_query_info`) and two CTest entries `fd-parts-dpr15` / `fd-parts-dpr2` right below `fd-parts`.
New strings: `QCoreApplication::translate("ExplorerFileDialog", "...")`, source in pt-BR (the app's dialog convention); the `.ts` files will be regenerated by FD-6.
