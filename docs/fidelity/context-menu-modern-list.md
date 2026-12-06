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
| Novo | Pasta, Atalho, Imagem de bitmap, Documento de Texto, Pasta compactada (icon each) |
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
| Adicionar aos Favoritos | Add to Favorites |  | - | **omitted** | Windows Favorites (Home): there is no store for favourite files on Linux | txt, jpg, zip, exe, lnk, multi-txt |
| Compactar para... ▸ | Compress to... |  | Compactar para… ▸ | mapped |  | txt, jpg, zip, exe, lnk, folder, multi-txt, mixed, trash-item |
| Copiar como caminho | Copy as path | Ctrl+Shift+C | Copiar como caminho | kept | the real action | txt, jpg, zip, exe, lnk, folder, multi-txt, mixed |
| Propriedades | Properties | Alt+Enter | Propriedades | kept | the real action | txt, jpg, zip, exe, lnk, folder, multi-txt, mixed, background, trash-item, trash-background, drive-c |
| Editar no Bloco de Notas | Edit in Notepad |  | Editar no editor de texto | mapped | the default text editor of the system (shown only when one is configured) | txt, jpg, exe, lnk, multi-txt, mixed |
| Perguntar ao Copilot | Ask Copilot |  | - | **omitted** | Windows Copilot | txt, jpg, multi-txt |
| Mostrar mais opções | Show more options |  | Mostrar mais opções | kept | the real action | txt, jpg, zip, exe, lnk, folder, multi-txt, mixed, background, trash-item, trash-background, drive-c |
| Ações de IA ▸ | AI actions |  | - | **omitted** | Windows AI actions | jpg |
| Definir como fundo da área de trabalho | Set as desktop background |  | Definir como fundo de tela | mapped | the app's own wallpaper job (gsettings / Plasma / Xfce), only where the desktop has a way to set it | jpg |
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
| Abrir local do arquivo | Open file location |  | - | **omitted** | Linux shortcuts (symlinks / .desktop) have no resolved target to reveal here | lnk |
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

Rows that exist only conditionally here: *Editar no editor de texto* (a default text editor is configured), *Definir como fundo de tela* (the desktop has a way to set
it: gsettings, Plasma, Xfce; one local still image), *Girar* (JPEG/PNG the rotate code supports), *Compactar para… ▸ Opções adicionais…* (the system archiver can create
archives), *Enviar para* (a Desktop/Documents folder or a bookmark exists). The drive menu of This Computer, the Home tiles and the navigation pane keep their own menus
(not part of this lot).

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
| Width | by the widest row (txt 339, folder 307, background 277) | txt 340; menus with an icon row keep the 5-cell minimum (339), so folder / mixed / trash item are wider than the reference; background follows its content |
| "Mostrar mais opções" | last row, own group, opens the classic menu at the click point | same; also Shift+F10 while the modern menu is open |

## 5. Not captured / uncertain

- The VM was shut down by the coordinator during the work; nothing below could be measured afterwards.
- Submenu boxes are +-3 px (diff of captures, shadows included); the pt-BR labels of **Ações de IA** rows are Windows-only.
- Pressed colour of a list row, the disabled icon colour of `Esvaziar Lixeira` (only its text colour was read), the sub-row icons of **Abrir com** (apps of the VM), open/close
  animations, DPR 125/150 % of the list (only the 100 % captures exist; DPR 1.5/2 are asserted for logical geometry only).
- The acrylic tint at the bottom of tall menus and the shadow are not modelled (as in the icon row).
- The reference menu is build 26300 (26H2); `Ações de IA`, `Enviar para o Meu Telefone` and `Compartilhar com ▸` may not exist in an older Windows 11.

## 6. How it is built (for the next change)

- One builder for both layouts: `styleFileMenuImpl(menu, parts, terminalConfigured, modern)` builds every real action once (Open with, Send to, Copy as path, Pin, editor,
  Terminal for mixed selections...); the classic path arranges them exactly as before (the classic tests are unchanged), the modern path calls `arrangeModernFile`.
- `View::prepareFileMenu` / `prepareFolderMenu`: modern = `explorerStyleFileMenu` (icon row) -> `styleModernFileList` -> `customizeModernFileMenu` (the menu editor's order and custom entries still
  apply; the bridge row is kept last by `keepShowMoreLast`). `View::showClassicMenu` rebuilds the classic menu for the same files (or the background) with `g_forceClassicMenu`.
- Icons: `modernRowIcon(name)`: the active set's glyph when it has the role, otherwise the project's own redrawn art in the scheme in effect (`ExplorerIcons::redrawnArtPath`),
  cached per (set, scheme, name). `properties` always takes the redrawn wrench (Fluent draws an info circle).
- Shortcut column: `ShortcutOverlay`; the action keeps its shortcut in the `explorerShortcut` property, the menu's minimum width is the widest row that has one.
- Shortcuts shown are real: Enter (open), Ctrl+Shift+C (the window's existing "Copy full path": ONE selected item, unquoted; the row itself copies every selected path, quoted,
  like the classic "Copiar como caminho"), Alt+Enter (properties). Known difference: with several items selected the key copies nothing.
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

Cost of the popup on one core (`taskset -c 0`, 40 menus, Debug build): build + style **14.5 ms** against 2.3 ms for the previous modern list (icon row + libfm list), show + close 3.6 ms
against 3.0 ms. **The new list is slower to build** (about 12 ms per right click, in a Debug build): it builds Send to (volumes, bookmarks), the archiver check, the default text editor
and the wallpaper capability. Not optimised yet (candidates: build the Send to submenu lazily, cache the wallpaper capability).

Gates run on the final code (68 CTest entries: explorer-chrome*, explorer-ctxmenu*, menu-config-*, explorer-ui, explorer-p8int*, explorer-navmenu*, explorer-computer*, explorer-home*, nav-ui,
i18n-*, no-other-fm-names, license-headers, naming-contract, public-docs, explorer-properties, explorer-dnd, delpaths, rename, fileprompts): **68/68 passed**.
Tests changed because the list changed on purpose: `explorer-ctxmenu` (the modern sheet now has a submenu arrow), `delpaths` (the Lixeira's Empty Trash is no longer the first row).
Not run: the 52-language translation batch for the four new strings (they show English), the Release flavour.
