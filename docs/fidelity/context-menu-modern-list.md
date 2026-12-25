# Windows 11 modern context menu — the LIST (copy of the default menu)

Status: **implemented** for file, several files, folder, folder + file, Recycle Bin item, folder background and Recycle Bin background
(`ExplorerContextMenu::styleModernFileList` / `styleModernFolderList`, `pcmanfm/explorercontextmenu.cpp`). The icon row is documented in
`context-menu-modern-reference.md` (sections 2.1, 3); this file is the list below it. Reference text (rows, order, separators, shortcuts, which
Linux row each one became): `context-menu-modern-list.json`, read by `tests/chrome/tst_ctxmodernlist.cpp`. No Windows image is in the repository.

## 1. What the complementary capture added (2026-12-06, VM windows11, build 26300.9711, pt-BR, 96 dpi)

Most of the list had been captured on 2026-12-05 (`.state/p9/ctx-modern-20261205`, 251 PNGs). The complement (`.state/p9/ctx-modern-list-20261205`,
not in git) added, dark and light:

- the submenus of the folder background, never captured before: **Exibir**, **Classificar por**, **Agrupar por**, **Novo** (contents, marks, shortcuts,
  disabled rows, geometry), and of a .jpg: **Abrir com**, **Ações de IA**, **Compartilhar com**;
- the 16 px icon of every row of every captured target, cut out per row (`icons/<theme>-<slug>.png`, 33 distinct icons x 2 themes + `sprite-<theme>.png`;
  the cell is found from the label's ink, cap top = cell top + 10);
- the colours and metrics of the list text, shortcut, chevron and icon ink (`json/list-colours-typography.json`);
- the behaviour of **Mostrar mais opções**: the classic menu opens with its top-left exactly at the click point (box 400,235 for a click at 400,235).

State of the guest: the classic-menu key `HKCU\Software\Classes\CLSID\{86ca1aa0-...}\InprocServer32` exists **as an empty key with no (Default) value** (left by
an earlier session; the menu is the modern one, nothing was changed by this work). Theme restored to dark, fixture folder and window removed. The VM
was left running by this work and then shut down by the coordinator.

## 2. The reference list (build 26300, pt-BR)

Per target: see `targets` in the JSON (12 targets, each with the rows in order, `sep_before`, shortcut, submenu flag). Summary of what is below
the icon row: file: `Abrir (Enter), Abrir com ▸, [Ações de IA ▸], Enviar para o Meu Telefone, Compartilhar com ▸, [image rows], Adicionar aos Favoritos,
Compactar para... ▸, Copiar como caminho (Ctrl+Shift+C), Propriedades (Alt+Enter) | Editar no Bloco de Notas, ... | Mostrar mais opções`; folder:
`Abrir, Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Fixar em Iniciar, Compactar para... ▸, Copiar como caminho, Propriedades |
Abrir no Terminal | Mostrar mais opções`; background: `Exibir ▸, Classificar por ▸, Agrupar por ▸ | Novo ▸, Propriedades (Alt+Enter) | Abrir no Terminal |
Mostrar mais opções`.

### 2.1 Submenus (rows as shown; `---` separator; ● marks the current option)

| Submenu | Rows |
|---|---|
| Exibir | Ícones extra grandes (Ctrl+Shift+1), Ícones grandes (+2), Ícones médios (+3), Ícones pequenos (+4), Lista (+5), Detalhes (+6) ●, Blocos (+7), Conteúdo (+8); icons on every row, ● in the column left of the icon |
| Classificar por | Nome ●, Data da modificação, Tipo, Tamanho --- Ordem Crescente ●, Ordem Decrescente (no icons) |
| Agrupar por | Nome, Data da modificação, Tipo, Tamanho --- Ordem Crescente / Decrescente (**disabled** while not grouped) --- Mais... |
| Novo | Pasta, Atalho, Imagem de bitmap, Documento de Texto, Pasta compactada (icon each); ExplorerQt: [new-menu.md](new-menu.md) |
| Compactar para... | Arquivo ZIP, Arquivo 7z, Arquivo TAR, Opções adicionais |
| Abrir com (.jpg) | Ferramenta de Captura, Paint, Visualizador de Fotos, Procurar na Microsoft Store, Escolher outro aplicativo (no icon on the last row) |
| Compartilhar com | Vincular ao Celular, Paint, Ferramenta de Captura, Copilot, Mais opções |
| Ações de IA (.jpg) | Pesquisa visual com o Bing, Desfoque de fundo com o Visualizador de Fotos, Apagar objetos com o Visualizador de Fotos, Remover segundo plano com o Paint |

Geometry (+-3 px, diff of the captures): a submenu opens over the right edge of its parent (about 6 px), 32 px rows, same border/surface/pill as the parent;
when it does not fit on the right it opens to the left (Exibir at x 1440 limit). Sort/Group boxes 183/156 px wide; Exibir 303 x 266; Novo 187 x 165; background
parent 275 x 258.

## 3. Windows entry -> ExplorerQt action

`kept` = same label and a real action; `mapped` = real action with the Linux label; **omitted** = no honest equivalent: no dead row is drawn. Whatever the
modern list does not name (Cut/Copy/Paste/Delete/Rename of the classic list, Create shortcut, Select all, Show hidden files, Refresh, Extract here, trust entries...)
is one click away in the classic menu of the same target (**Mostrar mais opções**).

| Windows row (pt-BR) | Windows (en) | Shortcut | ExplorerQt | Result | Why | Targets |
|---|---|---|---|---|---|---|
| Abrir | Open | Enter | Abrir | kept | the real action | txt, jpg, zip, exe, lnk, folder, multi-txt, mixed, drive-c |
| Abrir com ▸ | Open with |  | Abrir com ▸ | kept | the real action | txt, jpg, zip, lnk |
| Enviar para o Meu Telefone | Send to My Phone |  | - | **omitted** | Windows Phone Link: no Linux equivalent | txt, jpg, zip, exe, lnk, multi-txt, trash-item |
| Compartilhar com ▸ | Share with |  | Enviar para ▸ | mapped | the real destinations of the classic "Enviar para" (Desktop shortcut, Documents, volumes, bookmarks, compressed folder); files only, as Windows | txt, jpg, zip, exe, lnk, multi-txt, trash-item |
| Adicionar aos Favoritos | Add to Favorites |  | Adicionar aos Favoritos | kept | the Favorites list of the Home page (Remover dos Favoritos when every file is there) | txt, jpg, zip, exe, lnk, multi-txt |
| Compactar para... ▸ | Compress to... |  | Compactar para… ▸ | mapped |  | txt, jpg, zip, exe, lnk, folder, multi-txt, mixed, trash-item |
| Copiar como caminho | Copy as path | Ctrl+Shift+C | Copiar como caminho | kept | the real action | txt, jpg, zip, exe, lnk, folder, multi-txt, mixed |
| Propriedades | Properties | Alt+Enter | Propriedades | kept | the real action | txt, jpg, zip, exe, lnk, folder, multi-txt, mixed, background, trash-item, trash-background, drive-c |
| Editar no Bloco de Notas | Edit in Notepad |  | Editar no editor de texto | mapped | the default text editor of the system (shown only when one is configured) | txt, jpg, exe, lnk, multi-txt, mixed |
| Perguntar ao Copilot | Ask Copilot |  | - | **omitted** | Windows Copilot | txt, jpg, multi-txt |
| Mostrar mais opções | Show more options |  | Mostrar mais opções | kept | the real action | txt, jpg, zip, exe, lnk, folder, multi-txt, mixed, background, trash-item, trash-background, drive-c |
| Ações de IA ▸ | AI actions |  | - | **omitted** | Windows AI actions | jpg |
| Definir como fundo da área de trabalho | Set as desktop background |  | Definir como fundo da área de trabalho | kept | the app's own wallpaper job (gsettings / Plasma / Xfce), only where the desktop has a way to set it | jpg |
| Girar para a direita | Rotate right |  | Girar para a direita | kept | EXIF orientation, lossless (the command-bar action) | jpg |
| Girar para a esquerda | Rotate left |  | Girar para a esquerda | kept | the real action | jpg |
| Edite com o Clipchamp | Edit with Clipchamp |  | - | **omitted** | Windows app (real apps are under Abrir com) | jpg |
| Editar com o Paint | Edit with Paint |  | - | **omitted** | Windows app (real apps are under Abrir com) | jpg |
| Editar com o Visualizador de Fotos | Edit with Photos |  | - | **omitted** | Windows app (real apps are under Abrir com) | jpg |
| Abrir em nova guia | Open in new tab |  | Abrir em nova guia | kept | the real action | zip, folder, drive-c |
| Abrir em nova janela | Open in new window |  | Abrir em nova janela | kept | the real action | zip, folder, mixed, drive-c |
| Extrair Tudo... | Extract All... |  | Extrair Tudo… | mapped |  | zip |
| Fixar em Iniciar | Pin to Start |  | - | **omitted** | Windows Start menu | zip, exe, folder, drive-c |
| Executar como administrador | Run as administrator |  | - | **omitted** | no safe Linux equivalent (pkexec would run an arbitrary file as root) | exe |
| Abrir local do arquivo | Open file location |  | Abrir local do arquivo | kept | on a symbolic link: the folder of the target, with the target selected; none on a broken link | lnk |
| Fixar no Acesso rápido | Pin to Quick access |  | Fixar no Acesso rápido | kept | the real action | folder, mixed, drive-c |
| Abrir no Terminal | Open in Terminal |  | Abrir no Terminal | kept | the real action | folder, mixed, background |
| Exibir ▸ | View |  | Exibir ▸ | kept | the real action | background, trash-background |
| Classificar por ▸ | Sort by |  | Classificar por ▸ | kept | the real action | background, trash-background |
| Agrupar por ▸ | Group by |  | - | **omitted** | the folder model does not group | background, trash-background |
| Novo ▸ | New |  | Novo ▸ | kept | the real action | background |
| Restaurar | Restore |  | Restaurar | kept | the real action | trash-item |
| Esvaziar Lixeira | Empty Recycle Bin |  | Esvaziar Lixeira | kept | the real action | trash-background |
| Ligar BitLocker | Turn on BitLocker |  | - | **omitted** | Windows disk encryption | drive-c |
| Formatar... | Format... |  | - | **omitted** | destructive; the drive pages of this app do not format | drive-c |

Rows that exist only conditionally here: *Editar no editor de texto* (a default text editor is configured and, with the option "Show only on compatible files" on, the default, every selected file is text: the photo row of the reference is the option off), *Definir como fundo da área de trabalho* (the desktop has a way to set
it: gsettings, Plasma, Xfce; one local still image), *Girar* (JPEG/PNG the rotate code supports), *Compactar para… ▸ Opções adicionais…* (the system archiver can create
archives), *Enviar para* (a Desktop/Documents folder or a bookmark exists). The navigation pane and the drives of This Computer have their own tables; the rows by place and kind of item are in `context-menu-matrix.md`.

## 4. Geometry, typography, colours: measured x ours

| Measure | Windows | Ours (tests) |
|---|---|---|
| Row cell / pill | 32 px, 28 px pill, 5 px margin | same (`tst_ctxiconrow`, `tst_ctxmodernlist` heights: 1 + (62 or 3) + 32n + 9s + 3 + 1, exact for every target) |
| Icon box | 16 px at x 16..31 | ink inside x 14..33 (test) |
| Label | Segoe UI Variable 14 px, ink at x 43, cap rows 11..20 | menu font-size 14 px (Selawik, metric-compatible), ink at 43 +-2 (test) |
| Shortcut | 12 px, `#cfcfcf` / `#5f5f5f`, ink ends 17 px from the right edge, 77 px after the label | same: drawn by an overlay (a style sheet cannot colour the accelerator), width of the txt menu 340 against 339 (test), colour within 12/765 of the measured one |
| Chevron | 6 x 10 ink at 19 px from the right edge, `#bdbdbd` / `#7f7f7f` | 8 x 10 image, ink ends 19 +-4 px (test) |
| Option mark (Classificar/Exibir) | dot at x 16 of the submenu | dot (`QMenu::indicator`), not compared numerically |
| Disabled icon | not measured (`Esvaziar Lixeira` text `#787878` / `#a1a1a1`) | text colour only |
| Row hover | pill `#383838` / `#f2f2f2` | unchanged token |
| Width | by COLUMNS: label at x 43 + the widest label of the menu + a gap + the widest shortcut + 17 px; the icon row (5 cells = 339) is the minimum | same rule (`ShortcutOverlay::neededWidth`, gap 41 px fitted on the folder menu: 307 measured, 307 here); txt 339 (icon row), background 281 against 277 (see 4.2). The old rule ("the row that has a shortcut + 77 px") made the folder menu 340 wide |
| "Mostrar mais opções" | last row, own group, opens the classic menu at the click point | same; also Shift+F10 while the modern menu is open |

### 4.1 Outer box by target: measured x ours (light, DPR 1; read from the PNGs of both sides, see the images in the review notes)

Heights follow `1 + (62 or 3) + 32 n + 9 s + 3 + 1`; every height difference below is whole omitted rows (32 px each, listed in section 3), nothing else.

| Target | Windows w x h | Ours w x h | Why they differ |
|---|---|---|---|
| txt | 339 x 437 | 339 x 373 | height: 2 omitted rows (Send to My Phone, Ask Copilot) = 64 px. Width: the icon row (5 cells) |
| jpg | 408 x 654 | 339 x 437 | height: 7 omitted rows (My Phone, AI actions, Favorites, Copilot, Clipchamp, Paint, Photos) = 224 px, +1 px of the extra group gap; width: the widest Windows labels ("Definir como fundo da área de trabalho", "Editar com o Visualizador de Fotos") are omitted or shorter here |
| folder | 307 x 405 | 307 x 373 | height: Pin to Start (32). Width: same |
| multi-txt | 339 x 405 | 339 x 341 | height: 2 omitted rows = 64 px |
| mixed | 317 x 373 | 303 x 373 | width: the reference shows the Ctrl+Shift+C shortcut with two items (the key does nothing there, so the row does not show it here: decided, tested); the 15 px are that shortcut column |
| Recycle Bin item | 315 x 268 | 281 x 172 | height: Phone, Share with, Compress to (they have no meaning for an item of the bin) = 96 px; width: the widest label ("Enviar para o Meu Telefone") is omitted |
| background | 277 x 259 | 281 x 227 | height: Group by (32). Width +4: not a row or a shortcut we have and Windows does not, see 4.2 (test tolerance 5) |

### 4.2 Why the background menu is 281 here and 277 on the reference (looked at 2026-12-06, VM off: from the committed measurement, no new capture)

Both menus have the same structure (label column at x 43, widest label, gap, widest shortcut, 17 px + 1 border) and the same rows apart from one: the reference's
background list has **Agrupar por** (omitted here, section 3), but its label is shorter than the widest one (**Mostrar mais opções**) and it has no shortcut, so
it does not decide the width and its omission is not the cause. Ours has no row or shortcut that the reference lacks (rows, labels and the `Alt+Enter` of
**Propriedades** are the same). The difference is in the text widths: with our text (Selawik, which is metric-compatible with Segoe UI, not with Segoe UI Variable)
the two measured menus need two different gaps. Folder: widest label + widest shortcut + gap = 246 px on the reference; background: 216 px. With our fonts the
first pair (`Fixar no Acesso rápido` + `Ctrl+Shift+C`) is 205 px wide and the second (`Mostrar mais opções` + `Alt+Enter`) 179 px, i.e. gaps of 41 and 37 px. A single
constant gap of 41 px (the fit of the folder menu, kept) gives folder 307 (measured 307) and background 281 (277); 39 px would give 305 / 279 (-2 / +2) and 38 px
304 / 278 (-3 / +1), which only moves the error around. It is a font difference, not a padding or an omission, so it is **declared and left at +4 px**
(the width of the Recycle Bin background, measured 276, is the same 5 px). A per-menu fudge factor would be a number fitted to one measurement; the next capture of
the VM with the labels' ink extents (not only the box) can settle it. `tst_ctxmodernlist widthFollowsTheWidestLabelAndTheWidestShortcut` keeps its tolerance of 5 for the background.

## 5. Not captured / uncertain

- The VM was shut down by the coordinator during the work; nothing below could be measured afterwards.
- Submenu boxes are +-3 px (diff of captures, shadows included); the pt-BR labels of **Ações de IA** rows are Windows-only.
- Pressed colour of a list row, the disabled icon colour of `Esvaziar Lixeira` (only its text colour was read), the sub-row icons of **Abrir com** (apps of the VM), open/close
  animations, DPR 125/150 % of the list (only the 100 % captures exist; DPR 1.5/2 are asserted for logical geometry only).
- The acrylic tint at the bottom of tall menus and the shadow are not modelled (as in the icon row).
- The reference menu is build 26300 (26H2); `Ações de IA`, `Enviar para o Meu Telefone` and `Compartilhar com ▸` may not exist in an older Windows 11.

## 6. How it is built (for the next change)

- One builder for both layouts: `styleFileMenuImpl(menu, parts, terminalConfigured, modern)` builds every real action once (Open with, Send to, Copy as path, Pin, editor,
  Terminal for mixed selections...); the rows and their order come from the table of `explorermenurules.cpp`, by place and kind of item, for both looks.
- `View::prepareFileMenu` / `prepareFolderMenu`: modern = `explorerStyleFileMenu` (icon row) -> `styleModernFileList` -> `customizeModernFileMenu` (the menu editor's order and custom entries still
  apply; the bridge row is kept last by `keepShowMoreLast`). `View::showClassicMenu` rebuilds the classic menu for the same files (or the background) with `g_forceClassicMenu`.
- Icons: `modernRowIcon(name)`: the active set's glyph when it has the role, otherwise the project's own redrawn art in the scheme in effect (`ExplorerIcons::redrawnArtPath`),
  cached per (set, scheme, name). `properties` always takes the redrawn wrench (Fluent draws an info circle).
- Shortcut column: `ShortcutOverlay`; the action keeps its shortcut in the `explorerShortcut` property, the menu's minimum width is the widest row that has one.
- Shortcuts shown are real, so a key is drawn only where the application has it: Enter (open), Ctrl+Shift+C (the window's existing "Copy full path": ONE selected item, unquoted; the row itself copies every selected path, quoted, like the classic "Copiar como caminho"), Alt+Enter (properties of the selection, or of the folder when nothing is selected, as the background menu promises). One difference from the reference, which shows it: with several items selected the row **Copiar como caminho** has no key (the window's action is disabled for more than one item).
- Customised menus: the engine only knows the standard ids and lumps every other row into one slot, so `withForeignRowsKept` takes the modern-only rows out, lets the engine plan the standard
  entries and puts each row back after the entry it followed (with its separator); `keepShowMoreLast` keeps the bridge last.

## 7. Tests, mutation, gates

`tests/chrome/tst_ctxmodernlist.cpp` (CTest `explorer-ctxmenu-modernlist`, `-dpr-1.5`, `-dpr-2`) reads the JSON and checks, per target and theme (light and dark, DPR 1 / 1.5 / 2): rows, order and
separators; shortcuts, submenu flags and a non-empty 16 px icon on every row; no Windows-only row drawn dead; heights (exact formula); the txt menu width (339 +-2), the label
column (x 43), the shortcut (17 px from the edge, its own colour) and the chevron; the bridge (point handed over, Shift+F10, the real `View` path with a key event, and with the classic
setting on); every row's effect (Copy as path puts the quoted path on the clipboard, Compress ▸ ZIP, Rotate, Open with / Send to are real submenus, View / Sort / New fill their submenus).
Order of work: the code was written first and the test after it (not RED-first); the test was then proved able to fail by 9 mutants, all killed: no shortcut on Copy as path (2 slots),
Open with before Open (2), no separator before the editor (1), no bridge row (5), bridge at the wrong point (2), a dead "Adicionar aos Favoritos" row (2), Open with on folders (2),
the bridge building the modern menu again (2), the shortcut in the label's colour (1).

Gates run on the final code (68 CTest entries: explorer-chrome*, explorer-ctxmenu*, menu-config-*, explorer-ui, explorer-p8int*, explorer-navmenu*, explorer-computer*, explorer-home*, nav-ui,
i18n-*, no-other-fm-names, license-headers, naming-contract, public-docs, explorer-properties, explorer-dnd, delpaths, rename, fileprompts): **68/68 passed** again after the cost lot (two parallel sessions, then the whole set in one).
Tests changed because the list changed on purpose: `explorer-ctxmenu` (the modern sheet now has a submenu arrow), `delpaths` (the Lixeira's Empty Trash is no longer the first row).
The four new strings (Show more options, ZIP file, More options…, Compress to…) are translated in 51 languages (batch 15, `tools/i18n/batches/ctxmodernlist-batch15.json`); Luganda and Mapudungun stay in English on purpose. Not run: the Release flavour.

### 7.1 Row -> test (every row that exists here is pressed with the mouse in a real window; fake programs write their arguments to a log)

`tests/chrome/tst_ctxmodernrows.cpp`, CTest `explorer-ctxmenu-rows` (private HOME / XDG / PATH, no desktop bus, `/dev/shm` temp files). The effect is read where it happens.

| Row | Slot | What is checked |
|---|---|---|
| Open (file) | `fileRows` | the default application is started with the file |
| Open with ▸ (list + run) | `fileRows` | the app that is not the default is listed and started with the file |
| Edit in the text editor | `fileRows` | the editor is started with the file |
| Copy as path | `fileRows` | the quoted path is on the clipboard |
| Properties (file) | `fileRows` | the properties dialog opens for that file |
| Send to ▸ Documents | `fileRows` | the file is copied into Documents |
| Compress to ▸ ZIP file | `fileRows` | `alvo.zip` exists and has content |
| Rotate right / left | `pictureRows` | the EXIF orientation of the JPEG changes (no re-encode) |
| Set as desktop background | `pictureRows` | the desktop tool is asked for `picture-uri` with that picture |
| Extract All… | `archiveRow` | the system archiver (a fake `file-roller`) is started on the zip |
| Open in new tab / new window | `folderRows` | a tab / a window shows that folder |
| Open in Terminal (folder) | `folderRows`, `backgroundRows` | the terminal starts in that folder |
| Open (folder) | `folderRows` | the tab navigates into it |
| View ▸ List / Details | `backgroundRows` | the tab's view mode changes (compact, details) |
| Sort by ▸ Size | `backgroundRows` | the tab's sort column becomes Size |
| New ▸ Folder | `backgroundRows` | a folder is created |
| Properties (background) | `backgroundRows` | the properties of the folder open |
| Show more options (click) | `showMoreAndTheClassicRows` | the classic menu of the SAME target opens at the click point; its Open runs |
| Show more options (Shift+F10) | `showMoreAndTheClassicRows` | the same |
| Refresh / Copy / Paste (classic, through the bridge) | `classicBackgroundRows` | the folder reloads; a file is copied and pasted into another folder |
| Restore / Empty Recycle Bin / Pin to Quick access / Open in new tab of a drive | `tst_ctxmodernlist` (`libfmRowsStayWired`, `libfmFolderRowsStayWired`, `customisedMenuKeepsTheRowsAlive`) | wiring of the libfm / app rows (earlier lot) |

Not covered by a row test: Undo and Customize this folder (they are rows of the classic menu only; the bridge test opens that menu, but does not press them), the Home tiles and drive menu (other lots).
Mutants of this test (all killed): Rotate a no-op (`pictureRows`), Set as background a no-op (`pictureRows`), Compress to ZIP a no-op (`fileRows`), Refresh a no-op (`classicBackgroundRows`), Show more options a no-op (`showMoreAndTheClassicRows`, `classicBackgroundRows`).

### 7.2 Checks of the review (looked at, with the pictures next to each other)

- **List against the VM, row by row** (txt, jpg, folder, 2 files, mixed, background, Recycle Bin item; light and dark): labels, order, icons, shortcuts, chevrons, separators and the 32 px pitch agree; every difference is a row listed as omitted in section 3 (Phone, Favorites, Copilot, AI actions, Clipchamp, Paint, Photos, Pin to Start, Group by) or one of the width notes of 4.1. The numbers "340 x 341" and "340 x 437" of the review were the heights of menus without those 3 and 7 rows: 437 - 96 = 341 and 662 - 224 = 438 (437 here, 1 px of the group gap).
- **Mirrored layout** (ar at DPR 1, he at DPR 2, captured with `CTXLIST_QM=<qm> CTXLIST_RTL=1 CTXLIST_SHOTS=<dir>`): the icon row runs right to left, icons stand on the right of the labels, chevrons and shortcuts on the left. One defect found and fixed: the shortcut touched the left edge (test `mirroredShortcutKeepsItsAirOnTheLeft`). **DPR 1.5 and 2** (pt-BR light and dark): crisp, aligned, nothing clipped; the CTest entries `-dpr-1.5` / `-dpr-2` check the geometry.
- **The classic menu is the one of 0.2.2, pixel for pixel**: the installed 0.2.2 (read only, private HOME / XDG / bus, private X server) and this build with "Use classic context menus" on, same window, same click: file, folder, background and two files, light and dark = 8 pairs; the menu area (including the 4 x 4 px corners) has **0 different pixels** in all 8.

## 8. Popup cost

Measured with the CPU clock of the thread (`CLOCK_THREAD_CPUTIME_ID`), pinned to one core (`taskset -c 0`), Debug build, one menu = libfm menu + icon row + list + customisation,
60 menus per run, median of 5 interleaved runs (`CTXLIST_BENCH=60 tst_ctxmodernlist popupCost`, one data row per target; the allocations are the main thread's `malloc`/`calloc`/`realloc`
calls). "Before" is the code of `ab845a82`, "after" this lot, "previous layout" the same binary with the list switched off (`CTXLIST_NOLIST=1`: icon row + libfm's own list, which is what the
modern menu cost before the list was copied).

| Target | Build + style, CPU us: before / **after** / previous layout | Allocations: before / **after** / previous | Show + close, CPU us: before / **after** / previous |
|---|---|---|---|
| file (`relatorio.txt`) | 3514 / **1833** / 1459 | 5023 / **3638** / 3186 | 4298 / **3552** / 3200 |
| picture (`foto.jpg`) | 4204 / **2293** / 2194 | 7429 / **5909** / 5401 | 4871 / **4112** / 3646 |
| folder | 3008 / **1789** / 1541 | 4056 / **3559** / 3094 | 4052 / **3809** / 3217 |
| folder background | 868 / **770** / 568 | 1331 / **1262** / 993 | 6484 / **6477** / 5588 |
| first popup of the process (file) | 4355 / **2861** / 2495 | 10065 / **8680** / 7944 | |

The figure of the first version of this note (14.5 ms against 2.3 ms) could not be reproduced: it was a wall-clock time of a loaded machine; the CPU time of the same loop on `ab845a82` is
3.5 ms, 2.4 times the previous layout. After this lot the build of a file menu costs 1.26 times the previous layout (1.05 for a picture, 1.16 for a folder, 1.35 for the background), under
2.3 ms in every case, and the show + close 1.11 to 1.18 times.

What cost: a sampling profile (SIGPROF at 1 kHz through `tools/perf/w26shim.c`, charged to the first application function) of the loop on `ab845a82` put the list at 18 % of all CPU samples:
`buildSendTo` 9.3 % (the Send to submenu was filled at every right click: `QStorageInfo::mountedVolumes()` reads every mount, stats of the Desktop / Documents / bookmark folders, the archiver check),
`arrangeModernFile` 3.9 %, `defaultTextEditorName` 3.5 % (GIO parses the editor's `.desktop` file at every call; it was asked twice). With the picture rows the wallpaper capability (a `PATH` search
and a GSettings schema lookup) was another 1.2 %. What changed:

- Send to, Compress to and View are filled in `QMenu::aboutToShow` (`LazyFill`); Send to is offered when the cheap check says there is a destination (an existing Desktop / Documents / bookmark, or an
  archiver that can create archives). The classic layout and the navigation pane keep the eager builder. One difference: a machine whose only destination is a mounted volume (no Desktop, no Documents, no
  bookmark, no archiver) no longer gets the entry in the modern list.
- The default text editor is kept until `GAppInfoMonitor` reports a change of the application databases; the wallpaper capability is kept for 20 s while the session's desktop is the same and no test seam is armed
  (`ExplorerWallpaper::capabilityCached`); the factory configuration returns before the customisation tables are made.
- The icons were already cached per (set, scheme, name) (`modernRowIcon`): 8 icon files are read by the first popup and none by the next ones (a test counts them).

What stays, and why: the remaining 0.35 ms of build and about 0.35 ms of show over the previous layout are the 13 rows with an icon, a shortcut and a chevron against the 9 rows of libfm's list (`popup()` sizes
the menu through the style sheet, 0.36 ms of it), the Compress to submenu object and the shortcut layer; they are the content of the reference menu. The screens are unchanged: the 14 menus (7 targets, light and dark)
are byte-identical in `before` and `after` at DPR 1, 1.5 and 2 (PNG hash of `CTXLIST_SHOTS`).

The budget test (`popupBuildBudget`, in the CTest entries `explorer-ctxmenu-modernlist*`) counts operations, never milliseconds: no icon file read, no editor lookup and no wallpaper probe by four more popups; the submenus
wait for their first opening (`calls_.view == 0` until the View submenu opens); the allocations of one build stay under 4160 (file), 6700 (picture), 4070 (folder), 1480 (background) (+14 % over the measure). Mutants:
`EXPLORER_NO_ICON_CACHE=1` fails 4 rows, `EXPLORER_NO_EDITOR_CACHE=1` 2, `EXPLORER_NO_CAPABILITY_CACHE=1` 1, the lazy fill made eager 5 slots, Send to made eager 3 slots. The allocation counter is not active under a sanitizer.
