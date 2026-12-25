# Sidebar context menu (phase 8, items 5, 7 and 11)

Source: `.state/p8/ref/REPORT.md` §3 (measured on Windows 11 26300, pt-BR, 96 dpi, dark and light, with and without Shift) and §5.
Code: `pcmanfm/explorernavmenu.{h,cpp}` (tables, texts, omissions, classic QMenu) and `NavTree::contextMenuEvent/execute`
in `pcmanfm/explorerstyle_nav.cpp` (node context + execution). Test of the tables: `tests/navmenu/tst_navmenu.cpp`
(independent transcription of the REPORT); app tests: `tests/nav/tst_nav.cpp` (`sidebarMenu*`, `hovering*`, `firstRow*`).

## Common rules
- With the classic menus on, with Shift and through *Mostrar mais opções* (Show more options) the menu is the classic one. With them off it is the Windows 11 menu
  (December 2026 measurement: `modernEntries`, `modernIconRow`, table in `context-menu-matrix.md`). The rest of this page is the classic one: `ExplorerContextMenu::applyClassicStyle`,
  width 36 + widest text + 76 (mechanism of the ctxwidth branch), 24 px rows, 7 px separator, +10 of border/padding
  (height = 24·rows + 7·separators + 10, equal to the 27 scenes of REPORT §3.2).
- Only 3 rows have an icon in Windows; the app only draws an icon on *Abrir no Terminal* (Open in Terminal) and *Esvaziar Lixeira* (Empty Recycle Bin).
- Arrows (▸) on *Enviar para* (Send to) and *Novo* (New) (real submenus: the Send to destinations of the file menu; New > Folder).
- Bold = default row: *Expandir/Recolher* (Expand/Collapse) when the node has children; gray when it has none (as in Windows).
- The row right-clicked receives the highlight of §3.1 (dark: fill 98,98,98 + border 96,205,255; light: 204,232,255 + black border; on the current folder: 80,80,80 + 195,195,195) while the menu is open; the selection of the current folder does not move.
- Shift+right-click: uses the "— Shift" tables of the REPORT (Open in new process, PowerShell, Defender and the reordering of Unpin/Terminal). Without a Shift capture (tree folder, user folder, Recycle Bin, library): the same table as without Shift.
- Windows items that the app cannot do are **omitted** (never a fake gray); the only row shown gray is the one Windows shows gray: *Expandir* without children and *Esvaziar Lixeira* with an empty Recycle Bin.

## Matrix (REPORT §3.3 × app)
Legend: ✔ implemented · ✖ omitted (reason in the table below) · ◐ conditional.

| Windows row | Home | Gallery¹ | Pinned | Frequent² | Tree | User | This PC | Local | CD | Network (drive) | Network | Recycle Bin | Libr.¹ | Background |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Expandir / Recolher (Expand / Collapse) | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | – |
| Abrir em nova guia / janela (Open in new tab / window) | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ✔ | ◐ mounted | ✔ | ✔ | ✔ | ✔ | – |
| Fixar / Desafixar no Acesso rápido (Pin to / Unpin from Quick access) | ✖ (→ *Fixar pasta atual* (Pin current folder)) ✔ | ✖ | ✔ | ✔ | ✔ | ✔ | ✖ | ✔ | ✔ | ✔ | ✖ | ✖ | ✖ | – |
| Fixar pasta atual em Acesso rápido (Pin current folder to Quick access) | ◐ local folder | – | – | – | – | – | – | – | – | – | – | – | – | – |
| Remover do Acesso rápido (Remove from Quick access) | – | – | – | ✖ | – | – | – | – | – | – | – | – | – | – |
| Abrir no Terminal | – | – | ✔ | ✔ | ✔ | ✔ | – | ✔ | ✔ | ✔ | – | – | – | – |
| Copiar como caminho (Copy as path) | – | – | ✔ | ✔ | ✔ | ✔ | – | – | – | – | – | – | – | – |
| Enviar para ▸ | – | – | ✔ | ✔ | ✔ | ✔ | – | – | – | – | – | – | ✖ | – |
| Recortar (Cut) | – | – | – | – | ✔ | – | – | – | – | – | – | – | – | – |
| Copiar (Copy) | – | – | ✔ | ✔ | ✔ | ✔ | – | ✔ | ✔ | ✔ | – | – | ✖ | – |
| Excluir (Delete) | – | – | – | – | ✔ (→ Trash, existing dialog) | ✖ | ✖ | – | – | – | ✖ | – | ✖ | – |
| Renomear (Rename) | – | – | – | – | ✔ (leaf, existing dialog) | – | ✖ | ✔ | – | ✔ | – | ✖ | ✖ | – |
| Novo ▸ Pasta (New ▸ Folder) | – | – | ✔ | ✔ | ✔ | ✔ | – | ✔ | – | ✔ | – | – | ✖ | – |
| Propriedades (Properties) | – | – | ✔ (app window) | ✔ | ✔ | – | ✖ | ✔ | ✔ | ✔ | ✖ | ✖ | ✖ | – |
| Ejetar (Eject) | – | – | – | – | – | – | – | ◐ removable | ◐ | – | – | – | – | – |
| Desconectar-se (unidade de rede) (Disconnect (network drive)) | – | – | – | – | – | – | – | – | – | ✔ (unmounts) | – | – | – | – |
| Adicionar um local de rede (Add a network location) | – | – | – | – | – | – | ✔ (Connect to server) | – | – | – | – | – | – | – |
| Esvaziar Lixeira | – | – | – | – | – | – | – | – | – | – | – | ✔ (gray if empty) | – | – |
| Expandir todas as pastas (✓) / Expandir para pasta atual (✓) (Expand all folders (✓) / Expand to current folder (✓)) | – | – | – | – | – | – | – | – | – | – | – | – | – | ✔ |
| Montar (Mount) (does not exist in Windows) | – | – | – | – | – | – | – | ◐ not mounted | ◐ | – | – | – | – | – |

¹ The app has no Gallery node nor Libraries: the tables exist and are tested (scenes `galeria`, `lib-root`, `lib-item`), no node triggers them.
² The app does not keep a list of frequent folders; only the table exists.

## "Omitted" table (`ExplorerNavMenu::omissionReason`)
| Windows row | Reason |
|---|---|
| Fixar em Iniciar (Pin to Start) | Windows Start menu |
| Gerenciar (Manage) | Windows management console |
| Mapear unidade de rede... (Map network drive...) / Desconectar unidade de rede... (Disconnect network drive...) | drive letters do not exist on Linux (the mounted share has *Desconectar-se*) |
| Ligar BitLocker (Turn on BitLocker) | Windows disk encryption |
| Verificar com o Microsoft Defender... (Scan with Microsoft Defender...) | Windows antivirus |
| Conceder acesso a (Give access to) / Restaurar versões anteriores (Restore previous versions) / Incluir na biblioteca (Include in library) | Windows sharing, VSS and libraries |
| Abrir em novo processo (Open in new process) | single-instance app (D-Bus): another process would only forward the request |
| Abrir janela do PowerShell aqui (Open PowerShell window here) | PowerShell is a Windows thing (the equivalent is *Abrir no Terminal*) |
| Formatar... (Format...) | destructive and privileged, with no safe, portable command |
| Remover do Acesso rápido | the app does not keep frequent folders |
| Mostrar bibliotecas (Show libraries) / Restaurar bibliotecas padrão (Restore default libraries) / Não mostrar no painel de navegação (Don't show in navigation pane) | the app has no libraries |
| Excluir / Renomear / Propriedades on This PC, Network, drives, Recycle Bin | system objects; the personal folder is protected |
| Terminal / Copiar / Copiar como caminho / Enviar para / Novo on non-local locations | they only exist for local folders |
| Fixar no Acesso rápido on virtual locations or unmounted volumes | favorites only keep local folders |

## Execution
- Pin/Unpin = libfm bookmarks (`Fm::Bookmarks`, the same store as the file menu); a system folder (Documents, Downloads…) is "unpinned" by hiding the place (`hiddenItemSet`, persisted as before) and "pinned" again by showing it again.
- Open in new tab/window: `SidePane::chdirRequested(1|2)` of the **clicked item** (not of the current folder).
- Delete/Rename use `FileOperation::trashFiles` and `renameFile` (same dialogs as the file menu); Properties uses `showExplorerProperties` (own window from the props branch, current API).

## Item 7
`NavTree::viewportEvent` sets `Qt::PointingHandCursor` on the viewport over a row (32 px) and removes the cursor over the background, the 13 px inset above Home, the divider gap and outside the pane. No font/QSS rule changes on mouse-over; the test measures **pixels** (no horizontal run of ink in the label color under it on hover, and the detector is first proven on an underlined font) besides scanning the QSS.

**13 px gap (6 until wave 47) / divider**: left click (press/release/double/middle), hover (fill), hand cursor and context menu use the same `hitIndex` (only the 32 px of content): in the gap there is no hover, click, hand or menu (test `thePaddingOfARowIsBackgroundForHoverClickAndCursor`).

**Access keys**: "Fixar no Acesso rápido" comes out WITHOUT a key (`[-]`, REPORT §3.3) on C:, CD (under the PC and at the root) and a network drive, also with Shift; on the other types it is `&A`; "Desafixar" and "Fixar pasta atual…" as in the REPORT. `accessKeysOfEveryCapturedSceneAreTheReportOnes` checks the key sequence of each captured scene (transcribed from the REPORT).

**Personal folder**: marked on rebuild by the identity of the `home` item (role `Qt::UserRole+103`), not by comparing path text. **Send to**: builds the `FileInfo` from the path only (no synchronous `g_file_query_info` on the UI at every right-click; Properties/Rename still query, once, per action). **Delete/Rename/Empty Recycle Bin** have a test that triggers the real command (confirmation/rename dialog, `explorerNavRunCommand`) and checks that it acts only on the path of the clicked node, in a disposable HOME (the Recycle Bin uses a substitute target through `explorerNavSetEmptyTrashTarget`, never the real trash).

## Item 11
`kExplorerNavTopInset = 13` px since wave 47 (it was 6, REPORT §5; the user asked for Home 7 px lower, `bars-alignment.md` §1f; the same in light and dark): the first row of the pane occupies 13 + 32 px; painting, highlight and mouse hit-testing use only the bottom 32 px. The test measures the top of the selected row's fill against the top of the viewport at DPR 1, 1.5 and 2.
