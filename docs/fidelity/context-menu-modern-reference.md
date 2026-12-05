# Windows 11 modern context menu (icon row) — reference measurements

Status: **reference only, no code changed.** This documents what the Windows 11 Explorer shows when
you right-click without "Show more options" (the short menu with the icon row on top: cut / copy /
rename / share / delete). `explorerStyleFileMenu` (`pcmanfm/explorerchrome.cpp`, ~line 1149) draws our
version of it; until now only the classic menu and the `...` menu were measured against the VM
(`context-menu-reference.md`, `more-menu-reference.md`). The `Ours` columns below describe the code as
read today; they are **TODO** at pixel level (nobody has rendered our menu against these numbers yet).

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

| Measure | Windows (measured) | Ours (code today) | Ours (rendered) |
|---|---|---|---|
| Outer box | 339 x 437 (widest row decides; see 3.2) | min width 339 (`kMenuWidth`), height = QMenu sum | TODO |
| Border | 1 px, corner radius **8** | 1 px, `border-radius:8px` | TODO |
| Icon row interior | 58 px tall (y 1..58); divider (1 px) at y 59 | bar widget `setFixedHeight(52)` + QSS separator (1 px + 4+4 margin = 9 px) | TODO |
| Gap divider -> first row cell | 3 px (cells start at y 63) | QMenu padding 4 + item margin 1 | TODO |
| Row cell / pitch | 32 px, hover pill **28 px** tall (2 px margin), x 6..332 (6 px from the outer edge) | item 22 + 2x4 padding + 2x1 margin = 32; pill = 30 px, 1 px margin, x 7.. (1 border + 4 padding + 2 margin) | TODO |
| Group separator | 9 px = 4 + 1 line + 4; line from x 4 to 334 (3 px inside the border) | `height:1px; margin:4px 8px` -> 9 px band, line inset ~12 px | TODO |
| Bottom padding | 3 px below the last cell | QMenu padding 4 | TODO |
| Row text | ink top = cell top + 10, cap height 11 px (Segoe UI Variable, ~14 px), origin x ~42 | app font Selawik 9 pt (12 px) | TODO |
| Row icon | 16 px glyph, left x 16..31, 15 px inside the border | menu icons from the theme | TODO |
| Shortcut text | right ink x <= 321 (17 px from the right edge), colour dark #cfcfcf / light #5f5f5f | QMenu shortcut column, padding-right 28 | TODO |
| Submenu chevron | 6 x 10 ink at x 314..319 (19 px from the right edge) | QMenu arrow | TODO |
| Icon-row buttons | 5 cells separated by **1 px dividers at x 66, 131, 196, 272** (cells 65/65/65/76/66 wide; Compartilhar is wider because its label is) | `QHBoxLayout`, 4 equal `Expanding` buttons, no dividers | TODO |
| Vertical dividers | 36 px tall (y 12..47), colour = border colour | none | TODO |
| Button hover plate | **56 x 48** (Compartilhar 67 x 48), x = divider+5, y 6..53 (5 px from every edge), radius ~4 | QSS `border-radius:4px`, plate = whole button box (full cell x 52 px tall) | TODO |
| Icon in button | 16 px glyph, ink y 13..28 (centre x = cell centre) | `setIconSize(20,20)` | TODO |
| Label in button | 12 px font, cap height 8, ink y 39..50, 10 px under the glyph | `padding:6px 4px 4px 4px`, `ToolButtonTextUnderIcon` | TODO |
| Tooltip | `Recortar (Ctrl+X)`, `Copiar (Ctrl+C)`, `Renomear (F2)`, `Compartilhar`, `Excluir (Delete)` after ~0.6 s, above the menu | `e.action->text()` without `&` (no shortcut) | TODO |

### 3.1 Colours

| Item | Dark | Light | Ours dark / light (`explorertokens.h`) |
|---|---|---|---|
| Surface | `#2c2c2c` (acrylic: tints toward the wallpaper near the bottom) | `#f9f9f9`..`#fbfbfb` | `#2b2b2b` / `#fcfcfc` |
| Border (1 px) | `#3b3b3b` | `#ebebeb` | `#454545` / `#f0f0f0` |
| Dividers (horizontal and vertical) | `#3b3b3b`..`#3d3d3d` | `#ebebeb`..`#ededed` | `#3d3d3d` / `#ededed` |
| Row text | `#ffffff` | `#1b1b1b` | `#f0f0f0` / `#1b1b1b` |
| Shortcut text | `#cfcfcf` | `#5f5f5f` | (menu text colour) |
| Disabled row text (`Esvaziar Lixeira`) | `#787878` (ink extreme) | `#a1a1a1` (ink extreme) | `#7d7d7d` / `#a0a0a0` |
| Icon-row glyph (accent) | `#4cc2ff` | `#0078d4` | `#60cdff` / `#0078d4` |
| Row hover pill | `#383838` | `#f2f2f2` | `#3a3a3a` / `#f2f2f3` |
| Button hover plate | `#383838` | `#f1f1f1` | same as row hover |
| Button pressed plate | `#343434` | `#f4f4f4` | same as hover (QSS `:pressed` = `menuHover`) |
| Keyboard focus ring | white-ish 2 px ring (dark: not measured) | black 2 px rounded ring, **52 x 48** around the button | QSS `:focus` = hover colour fill, no ring |

(Our dark menu tokens were marked UNMEASURED in the header; these are the first dark measurements. Light
tokens differ by 1-5 levels from the measured ones.)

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

## 6. Differences already visible reading `explorerchrome.cpp` / `ExplorerAnimation::menuStyleSheet`

1. **No Compartilhar button** (and no Colar button); ours is always Cut/Copy/Rename/Delete. Windows: files 5,
   folders 4, clipboard adds Colar, other places (drive, Home tile, Desktop Lixeira, bin item, read-only media)
   have their own subset; buttons that do not apply are removed.
2. Buttons are equal-width `Expanding` (QSS padding 6/4/4/4, 52 px) with a 20 px icon; Windows has cells of
   65/65/65/76/66 px with **1 px vertical dividers**, a 16 px glyph, a 58 px interior and a 56 x 48 hover plate
   inset 5 px from every edge.
3. Hover/pressed/focus of the buttons share one colour in QSS and the focus ring is a fill, not a 2 px ring;
   Windows has distinct hover (`#383838`/`#f1f1f1`) and pressed (`#343434`/`#f4f4f4`) fills and a black ring.
4. Row pill 30 px (22 + 2x4 padding) with 1 px margins vs the measured 28 px with 2 px margins; text origin and
   icon column (16 px glyph at x 16, text at x 42) come from Qt's own QMenu icon column.
5. The separator under the bar is a QSS separator with 8 px side margins (line from x 9); Windows draws it from x 4 to
   334 like every other separator.
6. Dark tokens were "own values": measured surface `#2c2c2c`, border `#3b3b3b`, hover `#383838`, text `#ffffff`, accent
   `#4cc2ff` (ours `#2b2b2b`, `#454545`, `#3a3a3a`, `#f0f0f0`, `#60cdff`). Light border measured `#ebebeb` (ours `#f0f0f0`),
   surface `#f9f9f9`-`#fbfbfb` (ours `#fcfcfc`).
7. Tooltips: ours shows the action text; Windows shows `Label (Shortcut)` (`Recortar (Ctrl+X)`, `Renomear (F2)`,
   `Excluir (Delete)`, `Compartilhar` without shortcut).
8. Keyboard: ours lands on the bar with Down/Up and walks it with Left/Right/Home/End, plus mnemonics without Alt;
   Windows focuses the first button on open, walks the row with Down/Up/Left/Right, closes on Tab and shows
   badges on Alt.
9. The menu list is libfm's full list, not the short Windows list with the final `Mostrar mais opções` bridge
   (known gap in `context-menu-reference.md`); the background menu uses `FolderMenu` and gets no `Colar` bar.
10. Placement: we flip when it does not fit; Windows first slides up (overflow <= ~66 px) and anchors a flipped
    menu with the pointer on the divider above the bottom icon row.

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
