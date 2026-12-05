# Windows 11 modern context menu (icon row) — reference measurements

Status: **measured reference + implemented for file, folder, Recycle Bin item, folder-background and drive (This Computer) menus.**
This documents what the Windows 11 Explorer shows when you right-click without "Show more options" (the short menu with the icon row on
top: cut / copy / rename / share / delete). The icon row is drawn by `IconRow` / `IconRowButton` in `pcmanfm/explorerchrome.cpp`
(`explorerStyleFileMenu`, `explorerStyleFolderMenu`), with the geometry and colours of this document (`ExplorerTokens::kCtx*`,
`ExplorerTokens::contextMenu()`); `tests/chrome/tst_ctxiconrow.cpp` reads `context-menu-modern-measurements.json` and measures our offscreen
render against it. The `Ours (rendered)` column below was filled with `tools/fidelity/ctx_modern_measure.py` (section 9 lists what is still
different, honestly). Earlier only the classic menu and the `...` menu had been measured against the VM (`context-menu-reference.md`,
`more-menu-reference.md`).

Labels are quoted in pt-BR, as shown by the reference (pt-BR Windows), with an English gloss the first
time. Measurements are in physical px at 100 % (96 dpi), 1440x900, relative to the menu's outer box
top-left unless noted (the 1 px border pixel is x=0,y=0). Precision is +-1 px. The PNGs are **not** in
the repository (Windows captures are never distributed); they live in
`.state/p9/ctx-modern-20261205/png/` of the p9-ctxbar worktree (251 files, sha256 in
`guest-manifest.json`) and the numbers in `docs/fidelity/context-menu-modern-measurements.json`.

## 1. Source and method

- Guest: Windows 11 Pro **26H2, build 26300.9711**, pt-BR, 1440x900, 100 % (AppliedDPI 96), dark theme
  before and after; light theme set with `AppsUseLightTheme/SystemUsesLightTheme` + `WM_SETTINGCHANGE`.
  The VM's classic-menu registry key (kept from an earlier session) was removed for the session and put back
  (empty REG_SZ default) with an Explorer restart each way.
- Input: real right-click and keys through QEMU (`input-send-event`, `send-key`), screenshots through
  `virsh screenshot` (no MCP banner). Windows built-in menus open at the pointer exactly (box top-left =
  click point) when they fit below.
- Fixture folder on the VM (deleted afterwards): .txt/.jpg/.png/.zip/.exe/.lnk, two folders, a read-only
  file; Details view, window at (185,0)-(1287,640). Also: This PC (C:), a pinned tile and a nav-pane entry
  of Home, the Recycle Bin folder and the Desktop icon, a folder on the read-only CD (D:).
- Each state was shot twice (pointer on the click point and pointer parked away), in light and dark,
  with a "base" shot without the menu for diffs (shadow, box).
- The Recycle Bin on the VM was empty at the start. To capture the non-empty bin menus one test file was
  trashed; it stays in the bin (emptying is forbidden by the VM rules) — see "Left behind".

## 2. What the modern menu contains (build 26300, pt-BR)

### 2.1 Icon row: buttons by kind of target

| Target | Buttons (left to right) | Notes |
|---|---|---|
| One file (.txt .jpg .png .zip .exe .lnk, also read-only attribute) | **Recortar, Copiar, Renomear, Compartilhar, Excluir** (5) | Compartilhar (Share) is the 4th |
| One folder | Recortar, Copiar, Renomear, Excluir (4) | **no Compartilhar** |
| One folder, clipboard has files | Recortar, Copiar, **Colar**, Renomear, Excluir (5) | Colar sits between Copiar and Renomear |
| 2 files (.txt) | Recortar, Copiar, Renomear, Compartilhar, Excluir (5) | Renomear stays with several items |
| Folder + file, or 5 mixed items | Recortar, Copiar, Renomear, Excluir (4) | Compartilhar only when **all** are files |
| Drive `C:` | Copiar, Renomear (2) | |
| Pinned tile on Home / nav-pane entry (Downloads) | Copiar (1) | |
| Pinned Lixeira tile / nav-pane Lixeira | no icon row | |
| Lixeira icon on the Desktop | Renomear (1) | |
| Item inside the Lixeira | Recortar, Excluir (2) | list has Restaurar |
| Folder background, clipboard empty | no icon row | |
| Folder background, clipboard has files | one button **Colar** | |
| Folder / file on read-only media (CD) | folder: Copiar; .exe: Copiar, Compartilhar | |

Unavailable buttons are **removed**, not greyed: no disabled button was ever seen in the icon row. The
only disabled entries are list rows (`Esvaziar Lixeira` when the bin is empty: Home tile, nav-pane entry,
Desktop icon, Recycle Bin folder background).

### 2.2 List rows (labels in order; `---` = separator; `>` = submenu; shortcut shown at the right)

| Target | Rows |
|---|---|
| .txt | Abrir (Enter), Abrir com >, Enviar para o Meu Telefone, Compartilhar com >, Adicionar aos Favoritos, Compactar para... >, Copiar como caminho (Ctrl+Shift+C), Propriedades (Alt+Enter) --- Editar no Bloco de Notas, Perguntar ao Copilot --- Mostrar mais opções |
| .jpg / .png | Abrir, Abrir com >, **Ações de IA >**, Enviar para o Meu Telefone, Compartilhar com >, **Definir como fundo da área de trabalho, Girar para a direita, Girar para a esquerda**, Adicionar aos Favoritos, Compactar para... >, Copiar como caminho, Propriedades --- Editar no Bloco de Notas, Perguntar ao Copilot, Edite com o Clipchamp, Editar com o Paint, Editar com o Visualizador de Fotos --- Mostrar mais opções |
| .zip | Abrir, Abrir com >, Abrir em nova guia, Abrir em nova janela, Enviar para o Meu Telefone, Compartilhar com >, **Extrair Tudo...**, Fixar em Iniciar, Adicionar aos Favoritos, Compactar para... >, Copiar como caminho, Propriedades --- Mostrar mais opções (no Notepad group) |
| .exe | Abrir, Enviar para o Meu Telefone, Compartilhar com >, **Executar como administrador**, Fixar em Iniciar, Adicionar aos Favoritos, Compactar para... >, Copiar como caminho, Propriedades --- Editar no Bloco de Notas --- Mostrar mais opções |
| .lnk | Abrir, Abrir com >, Enviar para o Meu Telefone, Compartilhar com >, **Abrir local do arquivo**, Adicionar aos Favoritos, Compactar para... >, Copiar como caminho, Propriedades --- Editar no Bloco de Notas --- Mostrar mais opções |
| Folder | Abrir, Abrir em nova guia, Abrir em nova janela, Fixar no Acesso rápido, Fixar em Iniciar, Compactar para... >, Copiar como caminho, Propriedades --- Abrir no Terminal --- Mostrar mais opções |
| 2 files | Abrir, Enviar para o Meu Telefone, Compartilhar com >, Adicionar aos Favoritos, Compactar para... >, Copiar como caminho, Propriedades --- Editar no Bloco de Notas, Perguntar ao Copilot --- Mostrar mais opções |
| Folder + file / mixed | Abrir, Abrir em nova janela, Fixar no Acesso rápido, Compactar para... >, Copiar como caminho, Propriedades --- Editar no Bloco de Notas, Abrir no Terminal --- Mostrar mais opções |
| Folder background | Exibir >, Classificar por >, Agrupar por > --- Novo >, Propriedades (Alt+Enter) --- Abrir no Terminal --- Mostrar mais opções; after a delete: **Desfazer Excluir (Ctrl+Z)** joins the Novo group; with clipboard: icon `Colar` |
| Drive `C:` | Abrir, Abrir em nova guia, Abrir em nova janela, Ligar BitLocker, Formatar..., Fixar no Acesso rápido, Fixar em Iniciar, Propriedades --- Mostrar mais opções |
| Home pinned tile (Downloads) | Abrir, Abrir em nova guia, Abrir em nova janela, Desafixar do Acesso rápido, Fixar em Iniciar, Compactar para... >, Copiar como caminho, Propriedades --- Abrir no Terminal --- Mostrar mais opções |
| Nav-pane Downloads | Abrir em nova guia, Abrir em nova janela, Desafixar do Acesso rápido, Fixar em Iniciar, Compactar para... >, Copiar como caminho, Novo >, Propriedades --- Abrir no Terminal --- Mostrar mais opções |
| Lixeira: Home tile | Abrir, Abrir em nova guia, Abrir em nova janela, Esvaziar Lixeira (**disabled** when empty), Desafixar do Acesso rápido, Fixar em Iniciar, Propriedades --- Mostrar mais opções |
| Lixeira: nav pane | Abrir em nova guia, Abrir em nova janela, Esvaziar Lixeira (disabled), Desafixar do Acesso rápido, Fixar em Iniciar, Propriedades --- Mostrar mais opções |
| Lixeira: Desktop icon | Abrir, Esvaziar Lixeira (disabled when empty), Fixar no Acesso rápido, Fixar em Iniciar, Propriedades --- Mostrar mais opções |
| Lixeira folder background | Exibir >, Classificar por >, Agrupar por > --- Esvaziar Lixeira (disabled when empty), [Desfazer Excluir (Ctrl+Z) when something was deleted,] Propriedades --- Mostrar mais opções |
| Item in the Lixeira | Enviar para o Meu Telefone, Compartilhar com >, **Restaurar**, Compactar para... >, Propriedades --- Mostrar mais opções |
| Folder on read-only CD | like a folder, icon row = Copiar only |
| .exe on read-only CD | Abrir, Enviar para o Meu Telefone, Compartilhar com >, Executar como administrador, Fixar em Iniciar, Adicionar aos Favoritos, Compactar para... >, Copiar como caminho, Propriedades --- Editar no Bloco de Notas --- Mostrar mais opções |

**No row is bold** in the modern menu (the classic menu bolds `Abrir`). Shell-extension rows (Copilot, Clipchamp, Paint, Fotos, Meu
Telefone) are Windows-only and load lazily; the first open of a type can show fewer rows.
`Mostrar mais opções` is always the last row, in its own group (the bridge to the classic menu, which opens
beside the pointer; it is the same menu measured in `context-menu-reference.md`).

## 3. Geometry (txt file, downward, same box in dark and light)

Reference box: click (400,235) -> outer box 400..738 x 235..671 = **339 x 437**. `kMenuWidth = 339` and the
32 px row step / 9 px separator in `explorertokens.h` (comment "partB B01") are confirmed.

| Measure | Windows (measured) | Ours (code) | Ours (rendered, DPR 1) |
|---|---|---|---|
| Outer box | 339 x 437 (widest row decides; see 3.2) | min width 339 (`kMenuWidth`), height = QMenu sum | 339 wide; height = 1 + 62 + 32 x rows + 9 x separators + 3 + 1 (test: first cell y 63, 3 px under the divider, 3 px above the border) |
| Border | 1 px, corner radius **8** | `1px solid`, `border-radius:8px` | border `#3b3b3b` / `#ebebeb` at mid edge; the arc is drawn (corner pixel is not the border colour) |
| Icon row interior | 58 px tall (y 1..58); divider (1 px) at y 59 | `IconRow` = 62 px block: 58 row + 1 px divider + 3 px air; upside down: air, divider, row | divider at y **59**, from x 4 to W-5 (3 px inside the border) |
| Gap divider -> first row cell | 3 px (cells start at y 63) | the 3 px are the row block's air | first list cell top **63** |
| Row cell / pitch | 32 px, hover pill **28 px** tall (2 px margin), x 6..332 | item `min-height:20` + 2 x 4 padding + 2 x 2 margin = 32; margin 5 px | pill 28 px tall, x 6..332, step 32 |
| Group separator | 9 px = 4 + 1 line + 4; line from x 4 to 334 | `height:1px; margin:4px 3px` | band 9 px (test) |
| Bottom padding | 3 px below the last cell | `setContentsMargins` 3 on the side without a row | 3 px (test, row on top and at the bottom) |
| Row text | ink top = cell top + 10, cap height 11 px (Segoe UI Variable, ~14 px), origin x ~42 | app font Selawik 9 pt (12 px); `padding-left:17` | text ink starts at x 43 +-2 (test, with an icon); font/size differ (see 9) |
| Row icon | 16 px glyph, left x 16..31, 15 px inside the border | `QMenu::icon { margin-left:20px }` (box moves by half) | icon box x 16..31 (test) |
| Shortcut text | right ink x <= 321 (17 px from the right edge), colour dark #cfcfcf / light #5f5f5f | QMenu shortcut column, `padding-right:28` | not measured (shortcut colour token `shortcut` exists, QMenu paints it with the text colour) |
| Submenu chevron | 6 x 10 ink at x 314..319 (19 px from the right edge) | QMenu arrow of the window sheet | not measured |
| Icon-row buttons | 5 cells separated by **1 px dividers at x 66, 131, 196, 272** (cells 65/65/65/76/66 wide; Compartilhar is wider because its label is) | fixed 64 px cells (Compartilhar 75), left aligned, first cell 1 px in; menu minimum width 339 | dividers at **66, 131, 196, 272** (exact); with fewer buttons the cells keep their width and the rest of the box stays empty, as on the reference (folder 307 px: dividers 66, 131, 196) |
| Vertical dividers | 36 px tall (y 12..47), colour = border colour | `IconRow::paintEvent` | y **12..47**, `#3d3d3d` / `#ebebeb` |
| Button hover plate | **56 x 48** (Compartilhar 67 x 48), x = divider+5, y 6..53 (5 px from every edge), radius ~4 | `IconRowButton::paintEvent`: cell minus 4 px sides / 5 px top-bottom, radius 4 | Recortar (6,6)-(61,53), the other four within 1 px (test) |
| Icon in button | 16 px glyph, ink y 13..28 (centre x = cell centre) | `kCtxGlyph` 16, top 12 | ink y 14..27 (the Fluent glyph's own margin), centres 33.5 / 98.5 / 163.5 / 234.5 / 304.5 = reference +-1 |
| Label in button | 12 px font, cap height 8, ink y 39..50, 10 px under the glyph | pixel size 12, baseline y 47 | Recortar ink (12,39)-(56,47) = the reference box (12,40)-(56,47); other labels y 39..50 |
| Tooltip | `Recortar (Ctrl+X)`, `Copiar (Ctrl+C)`, `Renomear (F2)`, `Compartilhar`, `Excluir (Delete)` after ~0.6 s, above the menu | `label (shortcut)`, shortcut from `QKeySequence::NativeText` (Delete literal); delay = the app's tip delay | strings equal to the reference (test); delay not changed |

### 3.1 Colours

| Item | Dark | Light | Ours dark / light (`ExplorerTokens::kCtxDark` / `kCtxLight`, modern context menus only) |
|---|---|---|---|
| Surface | `#2c2c2c` (acrylic: tints toward the wallpaper near the bottom) | `#f9f9f9`..`#fbfbfb` | `#2c2c2c` / `#fbfbfb` (rendered: equal; the acrylic tint is not modelled) |
| Border (1 px) | `#3b3b3b` | `#ebebeb` | `#3b3b3b` / `#ebebeb` |
| Dividers (horizontal and vertical) | `#3b3b3b`..`#3d3d3d` | `#ebebeb`..`#ededed` | horizontal `#3b3b3b` / `#ebebeb`, vertical `#3d3d3d` / `#ebebeb` |
| Row text | `#ffffff` | `#1b1b1b` | `#ffffff` / `#1b1b1b` |
| Shortcut text | `#cfcfcf` | `#5f5f5f` | token `shortcut` defined; QMenu paints the shortcut column with the text colour (not split) |
| Disabled row text (`Esvaziar Lixeira`) | `#787878` (ink extreme) | `#a1a1a1` (ink extreme) | `#787878` / `#a1a1a1` |
| Icon-row glyph (accent) | `#4cc2ff` | `#0078d4` | `#4cc2ff` / `#0078d4` (Fluent set: the glyph is tinted with it; the Windows-art set paints its own two-tone art) |
| Row hover pill | `#383838` | `#f2f2f2` | `#383838` / `#f2f2f2` |
| Button hover plate | `#383838` | `#f1f1f1` | `#383838` / `#f1f1f1` (separate from the row pill token) |
| Button pressed plate | `#343434` | `#f4f4f4` | `#343434` / `#f4f4f4` (test: `setDown(true)`) |
| Keyboard focus ring | white-ish 2 px ring (dark: not measured) | black 2 px rounded ring, **52 x 48** around the button | 2 px ring 52 x 48, no fill; `#000000` light, dark = the text colour `#ffffff` (a guess) |

The other menus of the app (command-bar dropdowns, `...` menu) still use `Chrome::menu*` (light: partB values, dark: own values); only the
modern file / folder / background menus take the colours above.

### 3.2 Menu sizes (outer box, w x h; widest row decides the width)

txt 339x437, lnk 339x437, zip 339x492, exe 344x437, jpg/png 408x654 (widest: `Editar com o Visualizador de
Fotos`), folder 307x405, 2 files 339x405, folder+file / 5 items 315x373, C: 287x364, Home tile 331x398,
nav-pane Downloads 331x405, folder background 277x259 (277x350 with clipboard), Lixeira folder
background 276x211 empty / 276x243 with an item, Lixeira item 315x268. Height with an icon row = 1 (border) + 58 (icon row) + 1 (divider) + 3 + 32 x rows + 9 x (separators after the
first group) + 3 + 1 (border); the txt menu has 11 rows and 2 separators: 1+58+1+3+352+18+3+1 = 437 (checked).
Without an icon row the 62 px head (58 + divider + 3) is replaced by a 3 px top padding.

### 3.3 Shadow

Ratio of a pixel with the menu open to the same pixel without it, beside a 307x405 menu: dark below
0.76, 0.80 (x3), 0.84, ... 1.0 at 16 px; sides 0.92 at 1 px, 1.0 at 8 px (left 7). Light below 0.88 at
1 px rising to 1.0 at 19 px; sides 0.95 at 1 px, 1.0 at 11 px. The shadow is softer to the sides and
longer below; the surface is acrylic (wallpaper tint visible near the bottom of tall menus).

## 4. Placement and the upward menu

The menu opens with its top-left at the pointer. Observed (txt-type menu, 437 tall; icon row position
given):

| Pointer y | Box y | Icon row | Rule seen |
|---|---|---|---|
| 235 | 235..671 | top | fits below |
| 403, 431, 404 | 337..773 | top | too low by a little: **shifted up** so the bottom sits 79 px above the screen bottom |
| 478, 687 | 101..537 / 310..746 | **bottom** | **flipped**: icon row moves to the BOTTOM; box bottom = pointer y + 59, i.e. the pointer is on the divider above the bottom icon row |
| jpg (654 tall), 347/375 | 71..724 | top | too tall for either side: pinned (bottom 128 px above the screen bottom) |
| folder (405), 379 | 376..780 | top | shifted |
| background, 560 | 301..559 | no row | flipped (bottom = pointer y) |
| background + clipboard, 560 | 270..619 | bottom (single `Colar`) | flipped |
| .exe on CD, 597 | 220..656 | bottom (`Copiar`, `Compartilhar`) | flipped |

When flipped the row order of the list is unchanged; only the icon row (with its divider above it) moves
to the bottom. Our `aboutToShow` already flips the bar to the bottom when it does not fit below; it does
**not** model the shift-up band (Windows keeps the menu downward-style and slides it up when the overflow
is smaller than ~66 px) nor the "pointer on the divider" anchor of the flipped case.

## 5. States and behaviour

- **Hover** row: rounded pill (28 x 327, margins 5 px inside the border, radius ~4), `#383838` dark /
  `#f2f2f2` light. **Hover** button: 56 x 48 plate, same colours. **Pressed** button plate: `#343434` /
  `#f4f4f4` (lighter than hover in light, darker in dark). Pressed with the pointer then moved outside and
  released: nothing happens (button cancelled).
- **Keyboard** (menu opened with Shift+F10, light): focus goes to **Recortar** with a 2 px ring. Down moves
  Recortar -> Copiar -> Renomear (the row is walked one button per Down), Right/Left move between buttons
  (no wrap at the ends: a fifth Right stayed on Excluir), Up from Recortar wraps to the last row
  (`Mostrar mais opções`). Left/Right on a list row do nothing. **Tab closes the menu** (and moves the list
  selection afterwards). Esc closes it. Enter on a button runs it.
- **Alt** shows access-key badges (grey squares): Recortar `O`, Copiar `C`, Renomear `R1`, Compartilhar `C1`,
  Excluir `X`; rows: Abrir `A`, Abrir com `I1`, Enviar para o Meu Telefone `N`, Compartilhar com `T`,
  Adicionar aos Favoritos `F`, Copiar como caminho `I2`, Propriedades `P` (digit = 2nd claimant of a
  letter). No underlines without Alt.
- **Compartilhar**: opens the Windows share sheet, a separate window titled `Compartilhar` (about 527 x 455,
  top-left near the Explorer window): file card (name, `4 Bytes`, copy button), `Nenhum contato ainda.`, a
  `Compartilhar usando` strip (Compartilhamento por perto..., Vincular ao Celular, Copilot, Outlook, Bloco
  de notas). Esc sent by QEMU did **not** close it twice; the X button did. Nothing was shared.
- **Several items**: Renomear stays; Compartilhar disappears as soon as a folder is in the selection;
  Abrir em nova janela / Fixar no Acesso rápido act on the folders; Abrir com disappears.
- **Disabled** only in list rows (`Esvaziar Lixeira`). No `Colar` button exists unless the clipboard holds
  files (then it is enabled; there is no greyed Colar).
- Row text is never bold; `Abrir` has no special weight.
- Submenus open to the right of the row on hover (seen after 1.4 s; the delay itself was not timed):
  `Abrir com >` = Bloco de notas, Procurar na Microsoft Store, Escolher outro aplicativo; `Compartilhar com >` =
  Vincular ao Celular, Copilot, Mais opções; `Compactar para... >` = Arquivo ZIP, Arquivo 7z, Arquivo TAR, Opções
  adicionais. The submenu has the same border/surface/pill as the parent and opens over the parent's right edge.

## 6. Differences found when reading the code (before this work) and what became of them

1. No Compartilhar / Colar button, always Cut/Copy/Rename/Delete -> **fixed**: buttons per target (section 2.1) except where noted in 9.
2. Equal-width `Expanding` buttons, no dividers, 20 px icon -> **fixed**: fixed cells, 1 px dividers, 16 px glyph, 58 px row, 56 x 48 plate.
3. Hover / pressed / focus shared one colour, focus was a fill -> **fixed**: three separate looks, 2 px ring.
4. Row pill 30 px with 1 px margins -> **fixed** for the modern file / folder / background menus: 28 px pill, 2 px margins, 5 px from the border.
5. Separator under the bar started at x 9 -> **fixed**: the divider is drawn by the row block, x 4..W-5; group separators too.
6. Dark tokens were own values -> **fixed** for the modern context menus (`kCtxDark`); light border `#ebebeb`, surface `#fbfbfb`.
7. Tooltips were the action text -> **fixed**: `Recortar (Ctrl+X)`.
8. Keyboard -> **fixed**: Menu key / Shift+F10 focuses Recortar, no wrap, Tab closes, Alt underlines (see 9).
9. libfm's full list and the background menu without Colar -> list: **kept** (decision in 9); background: **fixed** (Colar button).
10. Placement: flip only -> **unchanged** (see 9).

## 7. Not captured / uncertain

- Pressed colour of a list **row**, dark keyboard ring, access badges of the last three rows, submenu geometry
  numerically (only seen), open/close animations, 125/150 % DPI, behaviour of the long-press/right-button-down
  states, Windows behaviour when the file is opened by the Share window (not executed).
- Menu placement rule for the shift-up band is inferred from 7 points only; the first open of a type can lack
  shell-extension rows, so row counts of jpg/png can vary by one between opens.
- Build 26300 (26H2) is newer than retail Windows 11: `Ações de IA`, `Enviar para o Meu Telefone`, `Compartilhar
  com >` may not exist in the owner's build; the icon row (5 buttons for files) is older (since 21H2).
- Esc did not close the share window when sent through QEMU; unclear if that is the guest or the input path.

## 8. Reproduction and left-behind state

Scripts: `.state/p9/ctx-modern-20261205/tools/` (`g.py` user-session job runner via scheduled task, `cap.py`,
`bases.py`, `scenes.py`, `hov.py`, `kbd.py`, `kbd2.py`, `sub.py`, `up.py`, `bin.py`, `m3..m8.py` measurements).
VM restored: theme dark, classic-menu key back, fixture and task removed, VM shut down, lock released.
**Left behind:** the Recycle Bin of the VM holds one test item (`zz-bin-test.txt`, 1 KB); emptying it was not allowed.

## 9. What the implementation does, decisions, and what is still different

Where the row exists: single / multiple file and folder menus (`explorerStyleFileMenu`), items of the Recycle Bin, the folder background
(`explorerStyleFolderMenu`) and the drive menu of This Computer (Copiar only, below). Buttons by target (tested cell by cell against `icon_row_by_kind`): file(s) Recortar, Copiar, Renomear,
Compartilhar, Excluir; folder without Compartilhar; one folder while the clipboard holds files adds Colar between Copiar and Renomear; a
folder + file or several mixed items has four; a Recycle Bin item has Recortar + Excluir (libfm has no Cut there: the app's own action puts the
item on the clipboard so that a paste moves it out of the bin); the background has no row, or only Colar when the clipboard holds files.
What does not apply is **removed**, never greyed (the libfm Paste row also leaves the list of the file / folder / background menus: it is the
button or nothing). Consequence for the menu editor: Colar of the modern file / folder / background menus is no longer a list row that can be
reordered; Cut / Copy / Rename / Delete never were.

**Compartilhar (decision).** Linux has no share sheet to call and nothing is invented (no cloud, contacts or phone link). The button is placed
where Windows has it (after Renomear, 75 px cell) and opens the **same "Enviar para" menu the classic layout builds**
(`ExplorerContextMenu::popupSendToMenu` = `buildSendToImpl`: shortcut on the Desktop, copy into Documents / a mounted volume / a bookmark,
compressed folder), anchored under the button (above it when the row is at the bottom). It is offered only when every item is a local file
(a folder, a remote item or a Recycle Bin item takes it away, as on Windows) **and** `hasSendToTargets()` finds at least one real destination
(a Desktop or Documents folder, or a bookmarked folder); the menu itself is built when the button is pressed. No portal was used: the
freedesktop portals have no generic "share" interface (only OpenURI / Email / FileChooser), and the sheet of Windows (contacts, nearby sharing,
apps) has no equivalent here. The tooltip is just `Compartilhar`, as measured.

**Mostrar mais opções (decision: not added).** On Windows it is the bridge from the short menu to the full classic one. Here the modern list is
already libfm's full list, and the classic layout is a persistent choice of Folder Options (and of the `...` menu), not a second level of the same
menu; a last row that rebuilt the classic menu for the same item would need a second popup path (a second `Fm::FileMenu` for the same files at the
same position) and a place in the customisable list, for no command that the modern list lacks. Up on the first button still goes to the last
row of the list, as measured, which is simply the last list row here.

**Keyboard.** Menu key / Shift+F10 (`View::event` marks the context-menu event: `explorerSetKeyboardContextMenu`) puts the focus on Recortar with the
ring; with the mouse nothing is focused until Down/Up reaches the row. Left/Right do not wrap (a fifth Right stays on Excluir), Down/Up step one
button at a time and then continue into the list; Up on the first button goes to the last row; Tab / Shift+Tab close the menu; Enter and Space
activate once. Alt: the app's menu filter sets `explorerShowMnemonics`; the row underlines the access key of the **action** (libfm's mnemonic, the
same letter `MenuBarKeys` already runs) when its letter is in the label. Windows draws grey key badges (O, C, R, C, X); our keys are libfm's, not
Windows' letters, and only the underline is drawn, not a badge.

**Still different (honest list).**
- Cell width: 64 px (Compartilhar 75) are the pt-BR measurements; a cell grows to label advance + 4 px when its label is longer (German, Russian, Spanish...), as the Compartilhar cell does on Windows. The reference VM is pt-BR only, so no other language was measured; in English the Compartilhar cell stays 75 px although "Share" is shorter.
- Menu width: `kMenuWidth` 339 is a constant minimum; the reference sizes follow the widest label (folder 307, folder with clipboard 328, mixed items 315/317, Recycle Bin item 315, background 277), so those menus are 10-32 px wider here.
- Keyboard: the Menu key opens the menu with the focus on Recortar (checked in a private X session); Shift+F10 did not open any context menu there, the application does not handle it itself.
- Glyph art: the Fluent set draws Rename and Copy differently from Segoe Fluent (ink y 14..27 against 13..28); the Windows-art set paints its own.
- Fonts: Selawik 12 px against Segoe UI Variable 14 px in the list rows (documented app-wide choice); label x extents therefore differ by a pixel or two.
- The acrylic surface, the shadow profile (section 3.3) and the open/close animations are not modelled.
- Placement: we flip the row to the bottom when the menu does not fit below, but do not model the slide-up band (overflow <= ~66 px) nor the
  "pointer on the divider above the bottom row" anchor; the upward menu mirrors the block exactly (3 px, divider, row).
- Drives: the drive menu of This Computer has the icon row with **Copiar only** (the drive's folder goes to the clipboard; `explorerInstallMenuIconRow`);
  Renomear does not exist because a volume cannot be renamed from here without privileges (removed, not greyed). Pinned tiles (Home), navigation-pane
  entries and the Desktop icon of the Recycle Bin: Windows gives them a row (Copiar / none / Renomear); their menus are the Windows 10 style specs of the
  home page and the navigation pane (`explorer-navmenu`, `explorer-home` pin their rows) and keep Copiar as a list row; not changed here.
- Shortcut text colour and the submenu chevron geometry were not compared numerically; the row text uses the menu text colour.
- Dark keyboard ring is a guess (the VM only gave the light ring).
- DPR 1.5 / 2: logical geometry is asserted (`explorer-chrome-ctxrow-dpr-*`), pixels are measured at 1x only.

**Cost of the popup.** The row is painted by hand and its sheet is a cached string, so opening a file menu does less work than before: with
`CTXROW_BENCH=1 tst_ctxiconrow popupCost` (40 menus, icons in both variants, bookmarks held as the application does) build + style + show + close
took 4.6 ms against 4.9 ms for the previous bar (per-popup toolbar-button sheet, four buttons); each glyph is rasterised once per popup.

**Reproducing the "Ours (rendered)" column.** `CTXROW_SHOTS=/tmp/shots .state/w31-run.sh '^explorer-chrome-ctxrow$'` writes the grabs;
`python3 tools/fidelity/ctx_modern_measure.py /tmp/shots` prints the table (numbers only; no Windows image is read).
