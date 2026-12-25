# Folder Options: the look of the Windows 11 property sheet

Code: `pcmanfm/explorerfolderoptions.cpp` (pages), `pcmanfm/explorerfolderoptionslook.h` (scale, colours, style sheet, tabs, marks, pictures),
`explorerPropertySheet` in `pcmanfm/explorerdialogskin.cpp` (flat body). Tests: `tests/options/tst_folderoptionslook.cpp`.

Reference: the real window on Windows 11 build 26300, pt-BR, 100 %, light, read pixel by pixel from the captures (which stay outside the repository).
Coordinates are pixels of the visible frame (its border is x 0 / y 0). **Windows never darkens this window**: with the system in dark mode the client
area is identical. Ours follows the app's scheme: the dark colours are ours, the geometry is the same.

## Text and scale

The captions advance like an 8 pt face (10.67 px), not 9 pt; only the title is 9 pt. The sheet uses Selawik 8 pt: "Modo de Exibição" 87 px (Windows 84),
"Mostrar arquivos usados recentemente" 189 (182), "Restaurar Padrões" 88 (87). Line pitch of a wrapped caption: 15 px, Windows 13.
Every length below is multiplied by (application font size / 9 pt), as a Win32 dialog does with its dialog units.

## Geometry (x, y, width x height)

| part | Windows | before (0.4.1, pt) | now |
|---|---|---|---|
| frame | 382x488 | 574x626 | 382x488 |
| tabs | 3; rows 38..58 (others 40..58) | 4; 41..69 | 3; 38..58 (others 40..58) |
| page with its border | 7,58 366x392 | 13,69 548x512 | 7,58 366x392 |
| OK / Cancel / Apply | 139 / 220 / 301, 458, 73x21 | 324 / 405 / 486, 591, 75x22 | 139 / 220 / 301, 458, 73x21 |
| General: combo box | 173,71 height 21 | 290,80 256x24 | 173,71 178x21 |
| General: Browse group | 22,102 height 55 | 28,118 518x59 | 22,102 329x55 |
| its radio buttons | 73,113 and 73,134 13x13 | 75,131 and 75,152 18x18 | 73,113 and 73,134 13x13 |
| General: Click group | 22,175 height 91 | 28,191 518x80 | 22,175 329x73 (a) |
| General: Privacy group | 22,284 329x136 | 28,285 518x105 | 22,266 329x102 (a) |
| Clear | 61x21, 8 px above the group's line | 63x22 | 61x21, 8 px above the group's line |
| General: Restore Defaults | 243,422 106x21 | 424,550 122x22 | 243,422 106x21 |
| View: group | 26,74 330x91 | 28,88 518x77 | 26,74 330x91 |
| Apply to Folders / Reset Folders | 96 / 227, 134, 114x22 | 308 / 425, 136 | 96 / 227, 134, 114x22 |
| settings list | 26,190 330x195 | 28,193 518x255 | 26,190 330x195 |
| its rows | 16 px; boxes at x 50 (level 2), 69 (level 3) | 21 px; 37, 50 | 16 px; x 50, 69 |
| View: Restore Defaults | 252,402 103x21 | 424,547 122x22 | 252,402 103x21 |
| Search: groups | 22,77 336x53 and 22,149 336x89 | 28,88 518x73 and 28,175 518x89 | 22,77 336x53 and 22,149 336x89 |
| its check boxes | 41,92; 41,162; 41,180 | 39,136; 39,291; 39,312 | 41,92; 41,162; 41,180 |
| Search: Restore Defaults | 221,248 136x21 | 424,385 122x22 | 221, 136x21, under our third group (b) |

(a) Windows has two underline rows and four Privacy boxes; we have one and three, so the groups are 18 and 34 px shorter and what follows moves up.
No control that does nothing was added to fill the space. (b) "Faster searches" is ours.

In Windows the combo box and the first two groups of General run past the page and are cut (pt-BR). Ours end where the Privacy group ends, and long
captions wrap instead of being cut. In the settings list they scroll sideways, as in Windows.

## Colours of the light window

| part | Windows and ours |
|---|---|
| body / page / page border | `#F0F0F0` / `#F9F9F9` / `#E5E5E5` |
| tabs that are not selected / under the pointer | `#F3F3F3` / `#EDEDED` |
| group lines | `#DCDCDC`, square corners |
| button: fill, border, lower border | `#FDFDFD`, `#D0D0D0`, `#BABABA` |
| default button border / lower | `#0078D4` / `#006BBE` |
| button under the pointer: fill, border, lower | `#E0EEF9`, `#0078D4`, `#006BBE` |
| pressed button: fill, border | `#CCE4F7`, `#005499` |
| disabled button: fill, border, text | `#F9F9F9`, `#E9E9E9`, `#838383` |
| box and radio button: fill, border | `#F3F3F3`, `#626262` |
| the same under the pointer / pressed | fill `#EAEAEA` / fill `#E2E2E2`, border `#C3C3C3` (a pressed radio button shows a white dot) |
| chosen / its mark | `#005FB8` / white |
| chosen under the pointer / pressed | `#196EBF` / `#327EC5` |
| selected row of the settings list | `#0078D4`, white text |
| disabled box: border; disabled caption | `#C3C3C3`; `#6D6D6D` |
| settings list: fill, border | `#FFFFFF`, `#828790` |
| its scroll bars: track, thumb | `#F0F0F0`, `#858585` (2 px, wider under the pointer) |

The title strip stays `#F3F3F3`: in Windows it is tinted by the wallpaper. Not measured, so ours: the disabled combo box, and the boxes of the settings
list under the pointer or pressed (they use the colours of the other boxes).

## Focus (measured)

Only a focus that comes from the keyboard shows: a dotted 1 px rectangle around the caption of a box or radio button (never around the box), and 2 px
inside the border of a button. The blue border of the default button goes with the focus, and so does Enter; with no button in focus both are OK's. In
the settings list the caption of the row in focus is white on blue.

## Decisions

- **Options that Windows has there and this app does not support** stay, disabled, with the reason in the tooltip: start folder, underline (now a radio
  button as in Windows, not chosen, because the app does not underline), account recommendations, NTFS colours, sync provider notifications, protected
  files, windows at logon, search index, compressed files. The category "Navigation pane" is left out: its only row here would be the libraries, which are
  chosen one by one in Preferences > Libraries. "Search with a virtual assistant and the cloud" was removed: Windows has no such row.
- **Preferences** is not a tab any more. It is the link "Open Preferences…" in the free corner of General, on the row of Restore Defaults (on its own
  line when the two captions do not fit). The advanced menu still opens it.
- **Rows that Windows does not have** (status bar text, icon theme, classic context menus, new tabs) live in Preferences only.
- **The text of the "Folder views" group** is ours: "Apply to Folders" also carries the sorting, and "Reset Folders" goes back to the default chosen in
  Preferences > Folders.
- **Pictures** are drawn in code; the folder is the project's own drawing, whatever the icon theme.
- **Keyboard:** Tab stops at the chosen radio button of each group. In the settings list Up, Down, Home and End walk the rows without changing them and
  Space changes the row, as in the Windows tree. Each row is still a Tab stop (in Windows the tree is one).
