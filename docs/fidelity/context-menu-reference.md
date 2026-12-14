# Classic context menus (Windows 10 style) — phase 6

Option: **Folder Options ▸ General ▸ "Usar menus de contexto clássicos (estilo Windows 10)"** (Use classic context menus (Windows 10 style)) (key `Behavior/ClassicContextMenu`, `Settings::classicContextMenu()`, default `false`). Off, nothing changes: right-click shows the current menu (libfm's list with the Windows 11 icon row Cut/Copy/Rename/Delete, `explorerStyleFileMenu`). On, right-click opens the classic menu **directly**. The menu is built on every click, so the option takes effect for all open windows as soon as it is applied (Apply/OK; Cancel discards; Restore Defaults unchecks it and only takes effect when applied).

Code: `pcmanfm/explorercontextmenu.{h,cpp}` (layout and style), minimal hooks in `View::prepareFileMenu/prepareFolderMenu`, the option's row in `ExplorerFolderOptions::buildContextMenuStyleRow()`. Tests: `tests/ctxmenu/tst_ctxmenu.cpp` (`explorer-ctxmenu`).

Menu entries are cited by their pt-BR labels, as measured on the pt-BR Windows and as they appear in the app's source strings. Glosses: Abrir (Open), nova guia (new tab), nova janela (new window), Fixar no Acesso rápido (Pin to Quick access), Fixar (Pin), Desafixar (Unpin), Abrir no Terminal (Open in Terminal), Conceder acesso a (Give access to), Restaurar versões anteriores (Restore previous versions), Incluir na biblioteca (Include in library), Fixar em Iniciar (Pin to Start), Copiar como caminho (Copy as path), Enviar para (Send to), Recortar (Cut), Copiar (Copy), Colar (Paste), Criar atalho (Create shortcut), Excluir (Delete), Renomear (Rename), Propriedades (Properties), Abrir com (Open with), Outro aplicativo… (Other application…), Editar no Bloco de Notas (Edit in Notepad), Favoritos (Favorites), Compartilhar (Share), Exibir (View), Classificar por (Sort by), Agrupar por (Group by), Atualizar (Refresh), Personalizar esta pasta… (Customize this folder…), Novo (New), Extrair Tudo… (Extract All…), Extrair aqui (Extract Here), Girar à direita/à esquerda (Rotate right/left), Definir como fundo (Set as background), Imprimir (Print), Transmitir para Dispositivo (Cast to Device), Selecionar tudo (Select all), Mostrar arquivos ocultos (Show hidden files), Pasta compactada (Compressed folder), Área de Trabalho (Desktop), Documentos (Documents), Personalizar… (Customize…), Restaurar Padrões (Restore Defaults), Mostrar mais opções (Show more options).

## Measured reference (round 2: VM captures, 2026-11-21)

Source: `.state/p5/classic-ctx-20261121/` (repo root; 1440×900, 1×, 96 dpi, Windows 11 build 26300.9711, pt-BR; local, not distributed; sha256 in `guest-manifest.json`). Measured with Python/PIL (color runs, row/column profiles, diff against `window-dark.png`). Use the **stable** version of the menu (`dark-folder-stable.png`, with "Abrir no Terminal"): the real menu varies with extension loading.

| Measurement | Reference (Windows) | Ours (QSS/QStyle local to the instance) |
|---|---|---|
| Outer box, folder (dark) | x417–722, y252–728 → **306 × 477** | width by the formula below (no minimum; 306 only with Windows's widest text); height = sum of the rows (test `geometryRowsSeparatorsWidthBothThemes`) |
| Box, folder background | **240** × ~285 (width dictated by the widest item: "Personalizar esta pasta…") | by the formula below (243 with our widest item, "Mostrar arquivos ocultos") |
| Submenu "Enviar para" / "Exibir" | 270 × 154 / 220 × 202 (content) | same, by content |
| Surface / 1 px border / divider — **dark** | `#2c2c2c` / `#3e3e3e` / `#3e3e3e` | same (`CM::palette(true)`) |
| Surface / border / divider — **light** | `#f9f9f9` / `#e5e5e5` / `#e5e5e5` | same (`CM::palette(false)`) |
| Text dark / light | `#ffffff` / `#000000` | same |
| Hover (pill) dark / light | `#353535` / `#f0f0f0`; rows 281–304 (24 px), x422–717 (4 px inside the border), radius ≈ 4 | same: `margin:0 4px; border-radius:4px; height:24px` (test `hoverPillDisabledInkAndCornersBothThemes`) |
| Disabled text ("Colar") | dark max ink `#797979`; light `#9f9f9f` (measured on the glyph ink, may be slightly stronger than the nominal color) | same |
| Padding border→first/last row | 4 px | 4 px |
| Row pitch | 24 px | 24 px |
| Divider | 7 px = 3 + 1 px line + 3; line 4 px inside the border (x422–717) | same |
| Outer corners | radius ≈ 4 px (straight border starts 4 px from the corner; antialiased arc) | `border-radius:4px` + translucent popup (`WA_TranslucentBackground`) |
| Text: origin | ink of the 1st glyph at x454 = box+37 (origin ≈ +36), **the same in all rows and menus**, with or without icon/mark | `kTextOffset = 36`, kept by `textColumnShift` (see "Menu width") |
| Icon | 16 px, ink x428–443 = box+11 (10 inside the border), centered on the row | `QMenu::icon { padding-left }` + `kIconInkCorrection` (the QSS drew the icon at x8, 3 px to the left; now x11 ±1, test `textOriginAndIconColumnStayAtTheWindowsPositions`); Fluent/app theme icons, never Windows ones |
| Submenu arrow | 1 px chevron, 5 × 7 px (ink x704–708 of 417–722 → 14 px from the border; y543–549 on row 535–558, 1 px above center) | generated 5 × 7 PNG chevron; test compares x (±1) and vertical center (±2) |
| Option mark (Exibir ▸ Detalhes) | ● 7 × 6 px, x16–22 inside the submenu box, centered on the row; submenu text at +38 | `QMenu::indicator` with ● 7 × 6 (`kBulletOffset`) |
| Bold | only "Abrir" | same |
| Text box height | cap-height 9 px (A: y264–272) ⇒ Segoe UI 9 pt = 12 px | app font (Selawik, approximate; not Segoe UI) |
| Submenu offset | the child's box starts **5 px inside** the parent's right border (717 vs 722; 934 vs 939); the parent row stays highlighted | `kSubmenuOverlap = 5`, applied on the submenu's `QEvent::Show` (the QSS style ignores `PM_SubMenuOverlap`); test `submenuOverlapsParentByFivePixels` |
| Submenu vertical alignment | box top = parent row top **−3 px** (Enviar para 535→532, Conceder acesso 408→405, Incluir na biblioteca 456→453, Novo 605→602) and **−5 px** in Exibir (385→380: 1st row aligned with the parent row) | `kSubmenuTopOffset = 3`, `kSubmenuTopOptions = 5` (submenu with checkable items), applied on the submenu's `Show` only if Qt did not move the window to fit it on screen; test `submenuTopMatchesTheReferenceOffsets`. Classificar por (also checkable) uses −5 by analogy: **UNMEASURED** (no capture) |
| Menus open upward for lack of space | yes (files: `dark-file-*.png`) | default `QMenu::popup` logic (flips up/left when it does not fit) |
| Keys, Esc, mnemonics | — | arrows, Esc, mnemonics (underline only after the 1st key) |

## Menu width (phase 8, user's item 3)

Complaint (`.state/p8/user/3-context-width.png`): the app's menu was ~37 % wider than Windows's (359 × 262 px in the reduced image; same font → ratio ≈ 1.29 after correcting the image scale by the ratio of the text widths), with a larger text indent and more slack on the right.

### Measurement on Windows (physical px at 100 %, `.state/p5/classic-ctx-20261121/`, dark and light)
Measured on all full boxes (borders by column runs ≥ 100 px; text ink per row, excluding arrow/icon): **width = x of the rightmost ink of the widest row + 77**, no minimum width observed (smallest measured box: 181):

> Convention for "right ink": x of the **last inked pixel** (INCLUSIVE) of the widest row, counted from the left border column (= 0); the text advance ends 1 px later (ink + 1) and the real advance is ≥ that (right bearing ≥ 0). Reading the ink instead of the advance can only underestimate the formula's input by 0–1 px (the −1 px bias that the ±1 tolerance absorbs). The test `widthFormulaReproducesTheWindowsCaptures` READS box and ink from the PNGs (p5 and `.state/p8/ref/menus`, light and dark) with this convention; no measurement literal. At DPR 1.5/2 the virtual offscreen screen is tall (2400×3600) so that no menu is cut off and only has a `>=` floor; the test fails and names the menu/DPR if any still is.

| Box | Widest row (ink, x from the left border) | Width |
|---|---|---|
| folder background (light and dark) | "Personalizar esta pasta…" 37–163 | **240** |
| folder / txt / zip | "Restaurar versões anteriores" 37–229 | **306** |
| jpg | 37–244 | **321** |
| submenu Enviar para | 37–193 | **270** |
| submenu Exibir (with ●) | 37–143 | **220** |
| submenu Novo | 37–146 | **223** |
| submenu Incluir na biblioteca | 37–104 | **181** |

Decomposition (all rows, any kind — plain, with arrow, with icon, with ● mark): left margin up to the text origin **36**; text advance; **76** from the tip of the text to the right border (arrow/shortcut column + margin + 1 px border). The arrow sits 14 px from the border (ink x−14…−9) and does not increase the width in the captures (the widest row never has an arrow). Icon column: ink 11–26; ● mark: 16–22. Shortcuts (accelerator): the classic Windows menu does not show them — the text→shortcut distance is **UNMEASURED**; here the popup just grows as needed (never elides).

Formula: `width = 36 + advance(widest text) + 76` (±1 px), `ExplorerContextMenu::classicMenuWidthFor/classicMenuWidth`. Test `widthFormulaReproducesTheWindowsCaptures` reads the 5 full boxes from the PNGs and checks the formula on the 7 widths above.

### Root cause (ours)
1. `kMinimumWidth = 306` was imposed on **every** classic menu: 306 is the width of the Windows *folder* menu, dictated by "Restaurar versões anteriores" (an entry we omit). Background (Windows 240), files and submenus inherited 306/the larger natural width.
2. Qt's QSS style reserves a column before the text of **all** rows as soon as one row has an icon (+20 px = icon-size 16 + 4) or a mark (+8 px = indicator width): the text sat at x57–58 (icon) / x46 (mark) instead of 37, and the icon at x8 instead of 11. Windows keeps the 36 px margin constant. It is not `SH_Menu…`/`QProxyStyle`: the column is computed inside `QStyleSheetStyle` (a `QProxyStyle` that zeroes `maxIconWidth` in `drawControl/sizeFromContents` was tried and has **no** effect); hence `textColumnShift` takes the column out of the item's `padding-left` (per menu, in `aboutToShow`).
3. Qt's natural right tail (padding 32 + 4 + border + arrow column) was ~75 px on plain rows and varied with icon/arrow/mark, and did not coincide with 76.

### Fix
`applyClassicStyle`: on every `aboutToShow` (after libfm's lazy filling, e.g. New) it recomputes `textColumnShift` (reapplies the QSS with `padding-left = 32 − shift`) and `setMinimumWidth(classicMenuWidth)`. No fixed minimum. The text is neither cut nor elided (the floor is Qt's natural size; test with 100-character text, ± icon/arrow/mark/bold/disabled, light and dark).

### Result (logical px; physical = × DPR, 1/1.5/2 tested offscreen: `explorer-ctxmenu-dpr15/dpr2`)
Font Selawik 9 pt (≠ Segoe UI, advances ±3 px). Before → after, our real menu:

| Menu | Before | After | Windows (same structure) |
|---|---|---|---|
| folder background | 306 | **243** | 240 (its widest item: "Personalizar…" 127 px of ink; ours: "Mostrar arquivos ocultos" 131) |
| folder | 306 | **231** | 306 (only with "Restaurar versões anteriores"; without it Windows would give ≈ 36 + 119 + 76 = 231) |
| txt file | 306 | **241** | 306 (same) |
| Exibir ▸ | 196 | **221** | 220 |
| Classificar por ▸ | 210 | **224** | not captured |
| Novo ▸ | 144 | **162** | 223 (Windows's wider items) |
| Enviar para ▸ | 235 | **272** | 270 |
| Abrir com ▸ | 205 | **219** | — |
| text: 1st ink (with icon/mark) | 57–58 / 46 | **37–38** | 37 |
| Terminal icon: left ink | 8 | **11** | 11 |

⋯ (More) menu, unchanged: 190 (nothing selected) / 224 (selection) × Windows 190 / 223 (`more-folder*.png`, surface #2c2c2c); test `moreMenuWidthMatchesTheWindowsCaptures` pins ±1. Note: the font of the ⋯ rows is smaller than the capture's (ink "Fixar no Acesso rápido" 118 × 138 px) and the icon sits 4 px to the left of Windows's (x8 × x12); the width only coincides because of the 190 minimum. Default modern menu (libfm list + icon row): 170 (background) / 339 (folder and file, fixed by the 309 px icon row) × modern Windows 323 / 355–372; different content (shortcuts, icons), not matched here.

### Differences in background-menu items (seen in the image; **not implemented**)
VM reference (`dark-background-hover-view.png`): Exibir ▸, Classificar por ▸, **Agrupar por ▸**, Atualizar ‖ **Personalizar esta pasta…** ‖ Colar (disabled without clipboard) · Abrir no Terminal ‖ **Conceder acesso a ▸** ‖ Novo ▸ ‖ Propriedades. All are in the reference and in `kWindowsOnlyOmitted`/"Folder background menu" below: Agrupar por (the model does not group), Personalizar esta pasta… (Windows folder properties), Conceder acesso a (Windows sharing) are omitted; **Colar** exists and follows libfm's state (enabled only with something copied); ours has in addition **Selecionar tudo** and **Mostrar arquivos ocultos** (Linux functions with no position in the reference), which make our background menu 9 rows × Windows's 10.

### Shadow (measured and implemented, with caveats)
Measured by diff `window-dark.png` × `dark-folder-stable.png` (background darkening ratio, mean of 45 columns): **below** the box 10.1 % → 9.7 % (2 px) → 8.6 % (4) → 7.0 % (6) → 5.4 % (8) → 3.5 % (10) → 2.4 % (12) → 1.2 % (14) → 0.4 % (16) → 0 (18+); **sides** 3.2 % next to the border → 2.5 % (2) → 1.1 % (4) → 0.9 % (6) → 0.3 % (8) → 0 (10); **above**: not measurable in the captures (window content differs), assumed 0.

Implementation: `MenuShadow`, a sibling translucent window (Qt::ToolTip, no focus, input-transparent) with 10 px (sides) and 19 px (bottom) margins around the popup, mapped in `aboutToShow` — **before** the popup, so the server stacks it below it — and that follows the menu's `Show/Move/Resize/Hide`. The popup does **not** change size or position, so the `QMenu::popup` anchor (including opening upward/left for lack of space) stays intact. It applies to the menu and its submenus. Test `shadowWindowMatchesTheMeasuredFalloffAndKeepsThePopupAnchor`: shadow window geometry, per-pixel alpha (tolerance 3/255) below (d = 1, 7, 11, 13, 19) and on the sides, nothing above, same popup `geometry()` in two openings, and the profile compared with the real captures (tolerance 0.03).

Limitations (recorded, not hidden):
- **X11 without a compositor**: ARGB windows without a compositor turn black where they should be transparent. Hence `compositingAvailable()` queries the `_NET_WM_CM_S0` selection (via xcb); without a compositor the menu is **opaque, square-cornered and without a shadow** (no shadow/black corner). On Wayland/offscreen compositing is assumed. `EXPLORER_CTXMENU_FORCE_COMPOSITING=0|1` forces the result (diagnostics).
- **Real stacking** (shadow below the popup) can only be verified on an X11 server with a compositor; the offscreen test proves geometry and alpha, not the stacking order. There was no verification on `:0/:1` (forbidden in this task).
- The top profile (0) and the corner one are approximate (Euclidean distance); the Windows shadow has a slight downward offset that is modeled here by the two profiles.

### Font
Segoe UI Variable 9 pt (12 px) on Windows; here Selawik (approximate) — recorded; hence the pixel tests compare geometry/colors/dividers/arrow and the structure of the text rows, not the text.

### UNMEASURED (the captures do not allow it)
- **Submenu open/close time** (hover delay): static captures; we use Qt's default delay (`SH_Menu_SubMenuPopupDelay`) and immediate opening by → / Enter.
- **Pressed** color (item under click): not captured; same as hover.
- Width of the background and of text-dependent submenus (different font).
- Windows's opening animation (fade/slide).
- Submenu shadow (there is no submenu capture over a uniform background; we use the same profile), vertical alignment of Classificar por and colored app icons (Copilot, Fotos, Clipchamp).

## File/folder menu: reference × ours, by type

Rule: the reference sequence (captures `dark-file-*.png`, `dark-multi-all.png`, `dark-folder-stable.png`) is kept in order; entries of `kWindowsOnlyOmitted` disappear and the dividers that are left empty collapse. Real Linux items with no Windows counterpart (libfm extras) enter where described. The tests `fileMenuOrderPerTypeMatchesReferenceMinusOmitted` (txt, jpg, mp3, zip, multi; dark and light) and `classicFolderOrderLabelsBoldArrowsIcons` derive the expectation **from the reference transcription** inside the test itself.

| Type | Reference (Windows 11, transcription) | Ours (Linux) |
|---|---|---|
| **folder** | **Abrir**, nova guia, nova janela, Fixar no Acesso rápido, Terminal, Defender ‖ Conceder acesso, Restaurar versões, Incluir na biblioteca, Fixar em Iniciar, Copiar como caminho ‖ Enviar para ‖ Recortar, Copiar ‖ Criar atalho, Excluir, Renomear ‖ Propriedades | **Abrir**, nova guia, nova janela, Fixar, Terminal, Abrir com ▸ ‖ Copiar como caminho ‖ [libfm extras] ‖ Enviar para ▸, Novo ▸ ‖ Recortar, Copiar, Colar ‖ Criar atalho, Excluir, Renomear ‖ Propriedades |
| **txt** | **Abrir**, Copilot, Editar, Imprimir, Editar no Bloco de Notas, Favoritos, Defender, Abrir com… ‖ Conceder acesso ▸, Copiar como caminho, Compartilhar, Restaurar versões ‖ Enviar para ▸ ‖ Recortar, Copiar ‖ Criar atalho, Excluir, Renomear ‖ Propriedades | **Abrir**, Editar no editor de texto*, Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ Recortar, Copiar ‖ Criar atalho, Excluir, Renomear ‖ Propriedades |
| **jpg** | **Abrir**, Editar com Fotos, Copilot, Editar com o Paint, Clipchamp, Definir como fundo, Imprimir, Editar no Bloco de Notas, Favoritos ‖ Girar à direita, Girar à esquerda ‖ Transmitir para Dispositivo ▸, Defender, Abrir com ▸ ‖ Conceder acesso ▸, Copiar como caminho, Compartilhar, Restaurar versões ‖ Enviar para ▸ ‖ … | **Abrir**, Editar no editor de texto* ‖ Abrir com ▸ (its own group, as in the reference) ‖ Copiar como caminho ‖ Enviar para ▸ ‖ … |
| **mp3** | **Abrir**, Clipchamp, Adicionar à fila (Reprodutor), Tocar (Reprodutor), Editar no Bloco de Notas, Favoritos, Transmitir ▸, Defender, Abrir com ▸ ‖ Conceder acesso ▸, Copiar como caminho, Compartilhar, Restaurar versões ‖ Enviar para ▸ ‖ … | **Abrir**, Editar no editor de texto*, Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ … |
| **zip** | **Abrir**, nova guia, nova janela, Favoritos ‖ **Extrair Tudo…**, Fixar em Iniciar, Defender, Abrir com… ‖ Conceder acesso ▸, Copiar como caminho, Compartilhar, Restaurar versões ‖ Enviar para ▸ ‖ … | **Abrir** ‖ **Extrair Tudo…** (libfm archiver), Extrair aqui, Abrir com ▸ ‖ Copiar como caminho ‖ Enviar para ▸ ‖ … (no text editor: same as the reference) |
| **multiple selection** (folders + files) | **Abrir**, nova janela, Fixar no Acesso rápido, Editar no Bloco de Notas, Terminal, Defender ‖ Conceder acesso ▸, Copiar como caminho ‖ Enviar para ▸ ‖ Recortar, Copiar ‖ Criar atalho, Excluir, Renomear ‖ Propriedades | **Abrir**, nova janela (folders only), Fixar (folders only), Editar no editor de texto* (files only), Terminal (folders only) ‖ Copiar como caminho ‖ Enviar para ▸ ‖ … (no Abrir com: mixed types) |

\* "Editar no editor de texto" (Edit in the text editor) replaces "Editar no Bloco de Notas": it only appears if there is a **real** default application for `text/plain` (GIO `g_app_info_get_default_for_type`), in selections with at least one regular file that is not an archive (txt, jpg, mp3 and multi, as in the reference; zip no). It opens the files in the default application (test `editorEntryRunsTheDefaultTextEditorOnRegularFiles` uses a fixture editor that records the arguments). With no application configured, the item disappears. Since the option **Show only on compatible files** (on by default, the row of this entry in the context-menu editor; see context-menu-customization.md) the entry is shown only when every selected file is text, so jpg, mp3 and a selection with a picture no longer have it; with the option off the reference rows above hold again (test `fileMenuOrderPerTypeMatchesReferenceMinusOmitted` checks both states).

Details:
- **Abrir com**: libfm submenu (real apps by MIME + "Outro aplicativo…"); in the reference it is an "Abrir com…" dialog for txt/zip and a submenu for jpg/mp3 — a submenu is kept in both cases. Position: end of group 1; in zip it sits next to "Extrair Tudo…"; in images it is in its own group; it disappears in a mixed-type selection.
- **Extrair Tudo…** = "Extract to…" of libfm's archiver (`Fm::Archiver`, e.g. file-roller), a label recognized by the source text or translated (`libfmTexts`); **Extrair aqui** = "Extract Here" (no Windows counterpart, kept right after). Without a configured archiver, libfm does not create them (the zip test then skips the pair).
- **Comprimir** (Compress) (libfm) became **Enviar para ▸ Pasta compactada** (as on Windows), using the same archiver; if the archiver does not create files, libfm's entry stays among the extras.
- Mixed selections: the classic menu creates "Abrir em nova janela", "Fixar" and "Abrir no Terminal" acting only on the selection's **folders** (`Application::openFolders`, `Fm::Bookmarks`, `openFolderInTerminal`); "nova guia" only for a folders-only selection.
- Terminal only appears with a configured terminal command (Preferences). Recortar, Copiar, Colar, Excluir, Restaurar, Renomear, Propriedades, Abrir and Abrir com are libfm's own `QAction`s (renamed and without an icon, never copied): behavior, enabled/disabled states and delete/trash confirmations are those of the current menu.
- For a **file** selection the final groups coincide with the end of the reference; the test `pixelsMatchTheWindowsReferenceTail` compares those 201 rows (y528–728 of `dark-folder-stable.png`) against the PNG (dividers on the same rows, borders, surface, position of the text and of the arrow).
- libfm extras (custom actions, Mount/Eject, "Trust" (Confiar)): between "Copiar como caminho" and "Enviar para" (no position in the reference).

### Real actions
- **Pin/Unpin to Quick access** (Fixar/Desafixar no Acesso rápido): libfm folder bookmarks (`Fm::Bookmarks`), the same as the side pane and the ⋯.
- **Copiar como caminho**: absolute path in double quotes, one per line (like Windows; the ⋯'s "Copiar caminho" does not use quotes).
- **Criar atalho**: symbolic link in the same folder as the item, `<nome> - Atalho`, `… (2)`… without overwriting; disabled if the folder is not writable; error in a message box.
- **Enviar para ▸** (order of the `dark-folder-hover-sendto.png` reference, without email/Bluetooth): **Área de Trabalho (criar atalho)** (Desktop (create shortcut)) (creates the symbolic link `<nome> - Atalho` on the XDG Desktop, does not copy), **Documentos** (copies, `Fm::FileOperation::copyFiles`, like paste), **Pasta compactada** (archiver, if it creates files), mounted writable drives in `/media`, `/run/media`, `/mnt`, and finally the local folder bookmarks (our extra). Without a real destination, the item is omitted.

### Omitted (`ExplorerContextMenu::kWindowsOnlyOmitted`; nothing is simulated)
Windows-only entries with no real function on Linux, omitted by the coordinator's decision (the user can reverse it later, item by item):

| Entry | Where it appears | Reason |
|---|---|---|
| Verificar com o Microsoft Defender… (Scan with Microsoft Defender…) | folder, file, multi | Windows antivirus |
| Conceder acesso a ▸ (+ "Configurações de compartilhamento avançadas…" (Advanced sharing settings…)) | folder, file, background | Windows sharing |
| Restaurar versões anteriores | folder, file | VSS |
| Incluir na biblioteca ▸ (Documentos, Imagens, Músicas, Vídeos) | folder | Windows libraries |
| Fixar em Iniciar | folder, file | Start menu |
| Perguntar ao Copilot (Ask Copilot), Compartilhar | file | Windows services |
| Dispositivo Bluetooth (Bluetooth device), Destinatário de email (Mail recipient) (in Enviar para ▸) | submenu | no equivalent |
| Personalizar esta pasta…, Agrupar por ▸ | background | no equivalent / the model does not group |
| Editar (verb), Imprimir | txt, jpg | duplicate of "Editar no editor de texto" / no safe, portable print command (lpr depends on a print queue) |
| Editar com Fotos, Editar com o Paint, Edite com o Clipchamp, Perguntar ao Copilot | jpg, mp3, txt | Windows apps; the real apps are in Abrir com ▸ |
| **Definir como fundo da área de trabalho** (Set as desktop background) | jpg | **no real, safe command**: depends on the environment (Cinnamon/GNOME gsettings, xfconf…) and would change the user's wallpaper; recorded here by decision |
| Girar para a direita / esquerda | jpg | would rewrite the file (ImageMagick/exiftran): destructive operation, not wired |
| Adicionar à fila / Tocar (Reprodutor Multimídia) (Add to queue / Play (Media Player)) | mp3 | Windows players; the real player is in Abrir com ▸ |
| Transmitir para Dispositivo ▸ | jpg, mp3 | Windows DLNA/Miracast |
| Abrir em nova guia/janela, Fixar no Acesso rápido (for .zip) | zip | Windows treats .zip as a folder; here it is a file |
| Adicionar aos Favoritos (Add to Favorites) | file | only with real persistence; it does not exist |
| "Editar no Bloco de Notas" | txt, jpg, mp3, multi | **wired** as "Editar no editor de texto" (only with a real application); not an omission |

Without them the menu is smaller than the reference's; the per-row geometry is identical.

### Linux functions with no position in the reference (nothing is lost)
libfm extras (custom actions, mount/eject, "Trust") sit between "Copiar como caminho" and "Enviar para"; "Extrair aqui" right after "Extrair Tudo…"; "Abrir com ▸" per the by-type table. Background: "Selecionar tudo" and "Mostrar arquivos ocultos" sit in the group where "Conceder acesso a" appears in the reference.

## Folder background menu (reference: `dark-background*.png`, `light-background.png`)
Reference: Exibir ▸ (Ícones extra grandes…, Grandes, Médios, Pequenos, Lista, **Detalhes ●**, Blocos, Conteúdo) (Extra large icons…, Large, Medium, Small, List, Details, Tiles, Content), Classificar por ▸, Agrupar por ▸, Atualizar | Personalizar esta pasta… | Colar (disabled) · Abrir no Terminal | Conceder acesso a ▸ | Novo ▸ (Pasta, Atalho, Imagem de bitmap, Documento…, Pasta compactada…) (Folder, Shortcut, Bitmap image, Document…, Compressed folder…) | Propriedades.
Ours (real): **Exibir ▸** (the window's real View modes, exclusive, ● on the current one — `MainWindow::fillContextViewMenu`, the same actions as the View button; unavailable modes do not appear), **Classificar por ▸** (libfm fields/order), **Atualizar** (`TabPage::reload`) | Colar · Abrir no Terminal | Selecionar tudo · Mostrar arquivos ocultos | libfm extras | **Novo ▸** (libfm Folder/file/templates) | Propriedades.

## The option survives other running instances (bug "unticking the classic menus has no effect")

Reported: unticking **Usar menus de contexto clássicos** (Use classic context menus) in Folder Options had no effect. What was measured, in a private Xephyr session with a read-only copy of the reporter's profile and the installed 0.2.0-cd32b96 binary:

- Untick + Apply/OK in one process works: `settings.conf` gets `ClassicContextMenu=false` and the next menu of every window of that process is the Windows 11 one (file, folder, background, Trash, Este Computador); the box comes back unticked when the dialog is reopened. The Home page, the tab strip, the address bar and the navigation pane menus never read the option (the navigation pane menu is classic by design, see `sidebar-menu-reference.md`).
- Root cause: every process keeps its **own copy** of `Settings` and `Settings::saveFile` wrote **every** key from that copy. A second instance of the profile (a second D-Bus session, a window opened before the change) still holding `ClassicContextMenu=true` rewrote the whole file when it saved (debounced save or quit) and the old value came back; the next start read `true` again. Reproduced by running two primary instances of one profile, unticking in one and quitting the other: the file went `false` -> `true`.
- Fix (`pcmanfm/settings.cpp`, `ChangedKeysWriter`): a save writes only the keys **this process changed** since it last read or wrote the file, plus the keys the file lacks and the ones the loader normalised or migrated (an unknown icon theme name, the old default thumbnail size); a save under another profile name (a copy) still writes everything. What the process holds for each key is recorded by a dry run of `writeValues()` at the end of `loadFile()` and after each successful save.
- Test: `tests/ctxmenu/tst_ctxmenu.cpp`, `untickingTheClassicMenuSurvivesAStaleSettingsWriter` (dialog flow, a stale `Settings` that loaded the file while the box was ticked saves through `save()` and through the settings writer thread, two open windows get the modern menu, the box is unticked on reopening) and `settingsSaveOnlyWhatThisProcessChanged` (the general rule). Both failed before the fix.
- Third report ("still no effect"): the fix above stopped a stale process from undoing the choice, but the stale process itself kept the value it loaded, so its menus stayed classic and its Folder Options showed the box ticked until a restart. Reproduced with the installed 0.2.1-59b2b66 in a private Xephyr session (two primary instances of one profile on separate D-Bus sessions): untick + Apply in the second one wrote `ClassicContextMenu=false`, the first one still opened the classic menu (241 x 309 px popup instead of the 339 x 217 px one with the action bar) and wrote nothing back when it quit. A single process, a second window of it, OK instead of Apply and a reopened dialog all behave.
- Fix (`Settings::refreshClassicContextMenu`, called by `ExplorerContextMenu::classicEnabled()` at every popup and when Folder Options builds the row): one `stat()` of `settings.conf` (mtime, size, inode) against what this process last read; only when the file was replaced is the `Behavior/ClassicContextMenu` line read again, and a value another process saved is adopted (and recorded as already persisted, so it is never written back). No timer, no file watcher, no D-Bus. A write of this process that is still queued on the settings writer thread keeps the old stamp, so the old content still on disk is not taken for another process' choice.
- Test: `aChoiceSavedByAnotherProcessReachesTheMenusAtOnce` (the other process is a plain replacement of the file; menus of two windows, a save of this process in between, the way back, the dialog's box) and `aPendingDeferredSaveOfThisProcessIsNotTakenForAnotherProcess`.
- Not covered: the other settings of a running instance (everything but this option) keep the value loaded at start until a restart; `recent-files.conf`, `home.conf`, `folder-views.json` and the bookmarks are still written whole by each process.

## Known gaps
- The **modern** menu remains the current one (libfm's full list + icon row); the short Windows 11 menu with "Mostrar mais opções" was not created (the `ctx-modern-folder-kbd.png` reference was not implemented: outside the requested scope, the default does not change).
- Shadow: implemented as a sibling window (see "Shadow"); only verified offscreen (geometry/alpha). On X11 **without a compositor** the menu is opaque, square-cornered and without a shadow; real stacking was not verified on an X11 server (forbidden in this task).
- File menu: order by type copied from the reference (table above). Windows-only items omitted (`kWindowsOnlyOmitted`), including **Definir como fundo da área de trabalho** (no real, safe command) and Girar/Imprimir. "Abrir com" remains a submenu (on Windows txt/zip is a dialog).
- Submenu vertical alignment measured and applied (−3/−5); Classificar por assumes −5 (UNMEASURED); open time: see UNMEASURED.
- Action tests cover: create shortcut (symlink), copy path, new tab, Send to Desktop/Documents, Exibir changes the mode, Atualizar, Novo ▸ present, pin/unpin, keyboard, light/dark, persistence of the option. Hover/arrow/dividers/corners: pixels against the reference crops (tolerance 1/channel; 3 for hover and filtered pixels).
- Tests do not exercise Excluir (it would go to the Trash) nor Renomear's inline editor: under offscreen QPA no editor opens even with the modern menu (probe made during development); the test checks that "Renomear" is libfm's `QAction` and is enabled.
- Text font in the pixel test: Selawik/environment fallback, not Segoe UI; hence the text is compared by structure (rows, first ink column, vertical center), not by pixel.
- The option's row shares the line of the "Restaurar Padrões" button (checkbox on two lines) because the General page has a fixed height of 487 px; it slightly squeezes the Privacy group.
- There is no checkable item in the ⌄ menu (`explorerAdvanced`): optional, and the chevron belongs to another agent.
