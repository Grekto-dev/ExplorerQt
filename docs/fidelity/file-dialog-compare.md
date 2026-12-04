# Common file dialog: MEASURED × IMPLEMENTED (FD-3, updated in FD-4)

Author: Grekto. Branch `phase8/w31-fd`. The REAL dialog (`explorerqt --file-dialog open|save|folder`, no owner, `EXPLORER_DIALOG_CHROME=mask`) was opened in a **private Xephyr**
(1280x800, `-dpi 96`, metacity, `QT_FONT_DPI=96`, `QT_SCALE_FACTOR=1`, `LC_ALL=pt_BR.UTF-8`, `EXPLORERQT_LANG=pt_BR`, 100% DPI), with a 30-item fixture folder (the 6 folders and
3 files of the Windows `w31-fixtures` folder, with the same dates, plus 21 `relatorio-NN.txt` and 3 `imagem-N.png`), and captured with `import -window root`. The reference is the
706x473 visible frame (DWM, at (235,137)) of the PNGs in `.state/p8/w31-ref/{open-light,save-light,folder-light,dark}`. The numbers below come from the PIXELS of the two images (script
`w31-meas.py`: row/column sweeps by color), not from constants in the code. Side-by-side images (Windows on the left, ExplorerQt on the right): `file-dialog-compare/*.png`.
Complete final captures (not committed): `.state/w31-shots/` of the worktree.

![Open, light](file-dialog-compare/open-light.png)
![Save as, light](file-dialog-compare/save-light.png)
![Select folder, light](file-dialog-compare/folder-light.png)
![Open, dark](file-dialog-compare/open-dark.png)
![Save as, dark](file-dialog-compare/save-dark.png)
![Select folder, dark](file-dialog-compare/folder-dark.png)

## 1. MEASURED × IMPLEMENTED (numbers)

### 1.1 Default size 981x690 (user request, 2026-12-01, measured on a capture of theirs)

Windows measures **706x473** (minimum 611x299). The user first asked for a window 15% larger (812x544) and then sent a capture of the dialog that the portal opened for
Chrome saying "this is the screen size I want". The DEFAULT opening size (when there is no remembered size for the key) became that of this capture:
**981x690** in ALL modes, languages and themes (Open, Save, Folder; `ExplorerFileDialogSize` in `explorerfiledialog.h`, with `static_assert`).

**How the measurement was taken** (capture `dashboard_..._image_9a1184.png`, 982x692 px, dark, visual-preview profile, Hayden icons): the image is NOT just the frame. It has
3 px of shadow on the left (columns 0..2 in #0C0C0C/#0B0B0B/#0D0D0D) and 2 px at the bottom (rows 690..691 in #0E0E0E), none on top (the 1 px #3D3D3D border is on row 0)
and the crop cut off the right border. The left border is at column 3 and the bottom one at row 689; the right one is outside the image, but the arc of the top-right corner
(columns 976..981, rows 0..3) is the exact mirror of the left corner (columns 3..10), which puts it at column 983. Frame = columns 3..983 = **981** wide,
rows 0..689 = **690** high (the frame is counted from border to border, like the 706x473 of Windows and like `visibleSize()`). The same count over 982x692 would give 1 px and 2 px of
extra shadow: it was discarded because the shadow pixels are in the image.

Rules:

* **Only the window grows.** The other measurements do NOT scale: rows 28 px, header 25 px (29 with the 4 px before the 1st row), buttons 88x26, footer 81/156 px, navigation
  pane 154 px (+ the extra for long labels, `navExtraWidth`), command bar 31 px, and the **minimum 611x299 stays as measured** (the pane's extra only raises the minimum).
* **The opening width is the total, in any language**: the long-label pane (pt-BR, +20..47 px) takes space from the list, the window does not grow with it (before it grew, because
  the base was the measured 706). This way the user sees what they sent in the capture. In the capture the pane is ~201 px with a scrollbar: there is no proof that it is the default
  (154 + extra) or a width they dragged, so the default pane width did NOT change.
* **The extra space goes to the list** (544 -> 819 px of width in English): the address bar stretches, the search keeps 202x34;
  Date 144 / Type 120 / Size 80 keep the measured widths and only **Name** grows (`ExplorerFdView::fitColumns`: Name = max(272, viewport - Date - Type - Size); in
  resized Windows, round2/H, "Name is the one that grows"). At the measured width (or less) Name stays 272 and Size is reached by scrolling, as in Windows.
* **"Ocultar pastas"** (Hide folders) (Save): the shrunken window is the measured one (address row + footer) times the factor of the opening HEIGHT (690/473 = 1.459), never below the minimum;
  showing the folders goes back to the previous size.
* **A size remembered per key** (`file-dialog-windows.json`) wins over the default: the default applies on the first opening of each key (§1.2: the CLI also remembers, per application).
* **Small screen**: the size is limited by the available area (as before), never below the minimum (CTest `filedialog-smallscreen`, 700x500 screen).
* The fallback `QFileDialog` (`EXPLORER_FILE_DIALOG=qt`) and the skin use the same size.
* Tests: `tst_fdlook` (`theDialogOpensAtTheSizeOfTheUsersCapture`: en/pt_BR x light/dark x Open/Save/Folder, at DPR 1/1.5/2;
  `theWindowOpensAtTheUsersSizeInEveryLanguage`; `theExtraRoomGoesToTheNameColumnAndNothingElseScales`; `hidingTheFolders...`; `aSmallScreenLimitsTheOpeningSize`),
  `tst_filedialog` (remembered size wins; frame borders), `tst_dialogskin`, `tests/test_fd_xephyr.py` (real window). Mutation: going back to 812x544 fails.

### 1.2 What the dialog remembers (user request: "the size of the columns and of the left sidebar must be persistent")

* **Key.** `file-dialog-windows.json` keeps one entry per key (like Windows, which remembers by the client's GUID): in the CLI the key is `--remember-key K`; the **portal backend**
  passes the `app_id` that the portal sends in `OpenFile`/`SaveFile` (e.g. `com.google.Chrome`), only if it is a simple name (`[A-Za-z0-9][A-Za-z0-9._-]{0,79}`); empty (an application outside a sandbox) or
  anything else (`../x`, space, newline, more than 80) becomes `portal`. Each application finds the dialog as it left it; the 981x690 default applies on the first opening of each key.
* **What is written:** `x,y,w,h` of the frame, `nav` (pane width, only if the user dragged it) and `cols` (4 integers: Name, Date, Type, Size; 0 = automatic). **Only widths that the USER
  changed are stored** (dragging the divider, or double-clicking the divider to fit the content: libfm signals `columnResizedByUser`, never our own layout): a column they never touched stays automatic and follows the
  window size and the language (the computed width is never written). Name is only absolute after the user drags it. No folder, file name or history: the JSON only has numbers and the key.
* **When:** when the dialog closes (OK, Cancel or ×; Cancel also writes size, pane and columns, never the folder), when size/position/pane change (as before) and ~400 ms after the last
  column changes. It restores **before** the first layout; `fitColumns()` uses the user's width and only computes what is automatic (Name = what is left), so opening another folder, changing the mode or the
  window width does not undo the drag. Save and Folder use the same keys and data (Folder only lists the column if it shows details).
* **Where/how it writes (`ExplorerFdMemory`):** only in the profile folder that **already exists**, owned by the user and without write for group/others (otherwise it does not write; the CLI does not create a profile); through the folder descriptor
  (`openat`/`renameat`, `O_NOFOLLOW`: a link, FIFO or directory in place of the file is neither read nor replaced; a read-only file is left as it is); `O_EXCL` 0600 temporary + `fsync` + `rename`
  (nobody reads half a file); `flock` on the folder (waits up to ~1 s, never hangs) around **read, merge ONLY the own key, write**: two dialogs at the same time (two applications, or the
  application and the CLI) do not lose each other's entry. Validation on load per entry and per field (wrong types, negatives, giants, `cols` with more than 8 items, a key with `/`), at most
  64 keys (the oldest leaves), 64 KiB; an invalid entry is ignored without bringing down the rest. File/folder that cannot be written: the dialog works the same.
* **Measured column limits:** 40..4000 px (outside that the column goes back to automatic).
* **Uncertainty:** the application's internal callers (menu editor, "Open with"...) do not pass a key today (only the tests do), so only the CLI/portal remembers in practice; there is no proof that the pane
  of ~201 px in the capture is the default (154 + pt-BR extra) or a drag by the user: the default did not change.
* Tests: `tst_fdmemory` (+ mutations `fd-memory-mutation-*`), `tst_fdparts` (drag divider/double click/restore), `tst_filedialog` (close and reopen, same/other/no key), `tst_fdcli`
  (parser), `tests/test_fd_remember.py` (`fd-cli-remember`: CLI as a real process, two launches), `portal/tests` (`RememberKeyTests`, `RememberedWidthsTests`, mutation `nokey`).

| Element | MEASURED (Windows 11) | IMPLEMENTED (capture pixels) | |
|---|---|---|---|
| Visible frame | 706x473 | **981x690** (X window 981x690 in `mask`; with a compositor there are 24 more px of shadow per side): the DEFAULT opening size is **that of the user's capture, AT THEIR REQUEST** (§1.1) | larger on purpose |
| Minimum | 611x299 | 611x299 (`tst_filedialog`: `setMinimumSize`) | equal |
| Title bar | 31 px, Mica #F9F1F0 (light) / #2C1B1A (dark), 16x16 owner icon, × only, Segoe UI title | 31 px, #F3F3F3 / #202020, 16x16 app icon (FD-4), × only, Noto Sans title | only the color differs (Mica depends on the wallpaper) |
| Address bar | 341x34 at (138,41); 1 px border #D9D9D9, square corners | 341x34 at (138,41) (rows 41 and 74, columns 138 and 478); border #D9D9D9, square corners | equal |
| Search | control 204x36 at (490,40); box 202x34, border x 491 and 692 | box 202x34, border x 491 and 692 (before the fix: 490/693 = 204x36) | equal |
| Command bar | 31 px (30 rows #F5F6F7 + hairline #E8E9EA on 116) | rows 86..115 (30) + hairline on 116 | equal |
| Navigation pane | 154 px wide | 154 px (`kNavPaneWidth`, `tst_fdparts`) | equal (content: Linux places) |
| Header | 25 px painted + 4 px before the 1st row | 29 px (test `theListKeepsItsMeasuredGeometryInsideTheDressedDialog`); before the fix 36 px | equal |
| 1st row (text center) | y = 160 | y = 159.5 (before: 166.5) | ±0.5 px |
| Row pitch | 28 px | 28 px | equal |
| Open / Folder footer | rows #F0F0F0 391..471 = 81 px (+ the frame border on 472) | 391..471 = 81 px (before: 390..471 = 82) | equal |
| Save footer | block #F9F9F9 316..415 (100 px) + strip #F0F0F0 416..471 (56 px) = 156 px | block 316..415 + strip 416..471 (before: 314/414) | equal |
| Question (pending item 3) | the Save list ends 75 px higher (UIA: pane 198 px against 274 px in Open) | the Save footer DOES have more than 82 px in Windows (156): it is not a bug of the footer batch | equal |
| Buttons | 88x26 (face 86x24: cols 501..686 Open+Cancel; Save 502..585, Cancel 602..685) | faces on the same rows 431..452 and columns 502..585 / 602..685 | equal (±1 px on Open) |
| "Selecionar pasta" (Select folder) button | 125x26 | face 480..585 (106 px) = the same as Windows | equal |
| Footer color | #F0F0F0 / #383838 | #F0F0F0 / #383838 | equal |
| List, pane, header color | #FFFFFF / #191919 | #FFFFFF / #191919 | equal |
| Address strip | #FFFFFF / #191919 | #FFFFFF / #191919 | equal |
| Command bar | #F5F6F7 / #202020 | #F5F6F7 / #202020 | equal |

Raw tables from the script (`w31-meas.py`, one per case; "measured" = Windows, "implemented" = capture):


| open-light | measured (Windows) | implemented |
|---|---|---|
| borders@y57 | [16, 62, 138, 282, 456, 478, 491, 511] | [138, 478, 491, 692] |
| addr box rows (x=300) | [41, 74] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(86, 94, 9), (106, 115, 10)] |
| footer rows (x=20) | [(391, 471, 81)] | [(391, 471, 81)] |
| name text rows centres | [119.0, 129.0, 133.0, 160.0, 188.0, 219.0, 245.5, 273.5, 301.5] | [159.5, 187.5, 218.5, 245.0, 267.0, 273.5, 300.5, 328.5, 355.5] |
| row pitch | [10.0, 4.0, 27.0, 28.0, 31.0, 26.5, 28.0, 28.0] | [28.0, 31.0, 26.5, 22.0, 6.5, 27.0, 28.0, 27.0] |
| button face rows | [(420, 421), (431, 452)] | [(420, 421), (431, 452)] |
| button face cols | [(501, 686, 186)] | [(502, 685, 184)] |
| px list bg (300,200) | #ffffff | #ffffff |
| px footer bg (20,450) | #f0f0f0 | #f0f0f0 |
| px title (300,10) | #f9f1f0 | #f3f3f3 |
| px nav strip (300,45) | #ffffff | #ffffff |
| px header (300,130) | #ffffff | #ffffff |

| save-light | measured (Windows) | implemented |
|---|---|---|
| borders@y57 | [16, 62, 138, 282, 456, 478, 491, 511] | [138, 478, 491, 692] |
| addr box rows (x=300) | [41, 74] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(86, 94, 9), (106, 115, 10)] |
| footer rows (x=20) | [] | [(416, 471, 56)] |
| name text rows centres | [119.0, 129.0, 133.0, 160.0, 188.0, 219.0, 245.5, 273.5, 296.5] | [159.5, 187.5, 218.5, 245.0, 267.0, 273.5, 298.0, 337.5, 362.5] |
| row pitch | [10.0, 4.0, 27.0, 28.0, 31.0, 26.5, 28.0, 23.0] | [28.0, 31.0, 26.5, 22.0, 6.5, 24.5, 39.5, 25.0] |
| button face rows | [(431, 452)] | [(431, 452)] |
| button face cols | [(502, 585, 84), (602, 685, 84)] | [(502, 585, 84), (602, 685, 84)] |
| px list bg (300,200) | #ffffff | #ffffff |
| px footer bg (20,450) | #f0f0f0 | #f0f0f0 |
| px title (300,10) | #f9f1f0 | #f3f3f3 |
| px nav strip (300,45) | #ffffff | #ffffff |
| px header (300,130) | #ffffff | #ffffff |

| folder-light | measured (Windows) | implemented |
|---|---|---|
| borders@y57 | [16, 62, 138, 282, 456, 478, 491, 511] | [138, 478, 491, 692] |
| addr box rows (x=300) | [41, 74] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(86, 94, 9), (106, 115, 10)] |
| footer rows (x=20) | [(392, 471, 80)] | [(391, 471, 81)] |
| name text rows centres | [119.0, 129.0, 133.0, 160.0, 188.0, 219.0, 245.5, 273.5, 301.5] | [159.5, 187.5, 218.5, 245.0, 267.0, 273.5, 300.5] |
| row pitch | [10.0, 4.0, 27.0, 28.0, 31.0, 26.5, 28.0, 28.0] | [28.0, 31.0, 26.5, 22.0, 6.5, 27.0] |
| button face rows | [(431, 452)] | [(431, 452)] |
| button face cols | [(480, 585, 106), (602, 685, 84)] | [(480, 585, 106), (602, 685, 84)] |
| px list bg (300,200) | #ffffff | #ffffff |
| px footer bg (20,450) | #f0f0f0 | #f0f0f0 |
| px title (300,10) | #f9f1f0 | #f3f3f3 |
| px nav strip (300,45) | #ffffff | #ffffff |
| px header (300,130) | #ffffff | #ffffff |

| open-dark | measured (Windows) | implemented |
|---|---|---|
| borders@y57 | [115, 117, 184, 191, 195, 198, 205, 208] | [0, 80, 89, 138, 478, 491, 692, 705] |
| addr box rows (x=300) | [56, 60] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(1, 30, 30), (86, 94, 9)] |
| footer rows (x=20) | [(391, 471, 81)] | [(391, 471, 81)] |
| name text rows centres | [119.0, 130.5, 160.0, 188.0, 219.0, 245.5, 273.5, 301.5, 328.5] | [119.5, 128.0, 131.0, 134.0, 159.5, 187.5, 218.5, 245.0, 267.0] |
| row pitch | [11.5, 29.5, 28.0, 31.0, 26.5, 28.0, 28.0, 27.0] | [8.5, 3.0, 3.0, 25.5, 28.0, 31.0, 26.5, 22.0] |
| button face rows | [(420, 421), (431, 452)] | [(420, 421), (431, 452)] |
| button face cols | [(501, 686, 186)] | [(502, 685, 184)] |
| px list bg (300,200) | #191919 | #191919 |
| px footer bg (20,450) | #383838 | #383838 |
| px title (300,10) | #2c1b1a | #202020 |
| px nav strip (300,45) | #191919 | #191919 |
| px header (300,130) | #191919 | #191919 |

| save-dark | measured (Windows) | implemented |
|---|---|---|
| borders@y57 | [115, 117, 184, 191, 195, 198, 205, 208] | [0, 80, 89, 138, 478, 491, 692, 705] |
| addr box rows (x=300) | [56, 60] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(1, 30, 30), (86, 94, 9)] |
| footer rows (x=20) | [(315, 442, 128)] | [(316, 471, 156)] |
| name text rows centres | [119.0, 130.5, 160.0, 188.0, 219.0, 245.5, 273.5, 297.0, 326.0] | [119.5, 128.0, 131.0, 134.0, 159.5, 187.5, 218.5, 245.0, 267.0] |
| row pitch | [11.5, 29.5, 28.0, 31.0, 26.5, 28.0, 23.5, 29.0] | [8.5, 3.0, 3.0, 25.5, 28.0, 31.0, 26.5, 22.0] |
| button face rows | [(431, 452)] | [(431, 452), (472, 472)] |
| button face cols | [(502, 585, 84), (602, 685, 84)] | [(502, 585, 84), (602, 685, 84)] |
| px list bg (300,200) | #191919 | #191919 |
| px footer bg (20,450) | #383838 | #383838 |
| px title (300,10) | #2c1b1a | #202020 |
| px nav strip (300,45) | #191919 | #191919 |
| px header (300,130) | #191919 | #191919 |

| folder-dark | measured (Windows) | implemented |
|---|---|---|
| borders@y57 | [115, 117, 184, 191, 195, 198, 205, 208] | [0, 80, 89, 138, 478, 491, 692, 705] |
| addr box rows (x=300) | [56, 60] | [41, 74] |
| command band rows (x=600) | [(86, 115, 30)] | [(1, 30, 30), (86, 94, 9)] |
| footer rows (x=20) | [(392, 471, 80)] | [(391, 471, 81)] |
| name text rows centres | [119.0, 130.5, 160.0, 188.0, 219.0, 245.5, 273.5] | [119.5, 128.0, 131.0, 134.0, 159.5, 187.5, 218.5, 245.0, 267.0] |
| row pitch | [11.5, 29.5, 28.0, 31.0, 26.5, 28.0] | [8.5, 3.0, 3.0, 25.5, 28.0, 31.0, 26.5, 22.0] |
| button face rows | [(431, 452)] | [(431, 452), (472, 472)] |
| button face cols | [(480, 585, 106), (602, 685, 84)] | [(480, 585, 106), (602, 685, 84)] |
| px list bg (300,200) | #191919 | #191919 |
| px footer bg (20,450) | #383838 | #383838 |
| px title (300,10) | #2c1b1a | #202020 |
| px nav strip (300,45) | #191919 | #191919 |
| px header (300,130) | #191919 | #191919 |

Note on the raw dark tables: the script looks for the #3A3A3A border (INFERRED) in the boxes; in dark Windows the real border has another color, so "borders@y57" and
"addr box rows" of dark Windows are not reliable (the light ones are). The footer rows, buttons, row text and background colors hold in both themes.

## 2. VISUAL differences that remain (looking at the images side by side, after FD-4)

Top to bottom. **[expensive]** = not cheap (left for a batch of its own), **[font]** = depends on font/platform, **[ok]** = conscious choice, **[done FD-4]** = closed in this batch (with a test in `tests/filedialog/tst_fdlook.cpp`).

1. **App icon in the title bar** [done FD-4]: 16x16 at x=9, title at x=31 (`ExplorerDialogChrome::setTitleIcon`; the icon is the owner's/app's, the app's theme folder when there is none). Test `titleHasTheAppIcon`.
2. **Title bar color**: Windows Mica (#F9F1F0 light / #2C1B1A dark, varies with the wallpaper); here neutral #F3F3F3 / #202020. [ok]
3. **Address bar**: [done FD-4] history chevron (measured Tab stop: Up → trail → chevron → search) and Refresh (↻) INSIDE the box, centered at 51 and 17 px from the right border (like Windows),
   with the trail between the icon and the buttons (margins 28 / 68). The buttons use the active icon theme (`ExplorerIcons`: Hayden/redrawn/Fluent) painted in gray (#6D6D6D light / #C8C8C8 dark).
   Test `theAddressBoxHasTheFolderIconTheHistoryChevronAndRefresh` (includes "they draw pixels").
4. **Breadcrumbs**: [done FD-4 the folder icon before the trail (16 px, x=9)]. Remaining: the real Linux path with `…` and `>`, not `« Público > w31-fixtures >` (the content is different). [ok]
5. **Search magnifier** [done FD-4]: 12 px gray (#6D6D6D / #C8C8C8) instead of 16 px black (Windows: 11x11, ~#787878). The horizontal offset still differs by ~6 px (the `QLineEdit` action sits on the right of the box).
6. **Command bar**: [done FD-4] the "Modo de exibição" (View mode) button shows the thin-lines glyph (Details) or 2x2 (Icons) + the arrow; **deliberately NOT done**: "Painel de visualização" (Preview pane) (the dialog has no preview pane: the button would do nothing)
   and "?" (Help): what Windows does on click was NOT measured (only the 28x26 rectangle in UIA: `HelpButton`/`PreviewButton`). The app has no dialog help; omitted rather than a button that does nothing. [ok]
7. **Navigation pane**: Linux content (Início (Home), Área de Trabalho (Desktop), Lixeira (Trash), Este Computador (This PC), Rede (Network)) instead of Vídeos/Capturas/Público/mg/Windows (C:); icons from the app's theme. It does not scroll down to "Vídeos" (Videos) because the `PlacesModel` has few rows. [ok]
8. **Sort arrow** next to "Nome" (Name): now it appears (the skin stopped stripping the header style), 1 px lower than Windows'. [font/ok]
9. **Font**: Segoe UI in Windows; Noto Sans (or that of the GTK theme in dark: the dark one was captured with `QT_QPA_PLATFORMTHEME=gtk3`, a wider font) here: texts ~8% wider, so "Pasta de arquivos" (File folder) and "Documento de Texto" (Text Document) are cut a bit earlier.
   Elision is now DECLARED **in the middle** (`Pasta com nome m…logo de arquivos`, tooltip = the exact text when cut; Windows cuts at the end: "Pasta com nome muito longo para testar…"): an FD-4 choice (the app's text-fit rule, item 25 of the skill). [font/ok]
10. **Save: link "^ Ocultar pastas"** (Hide folders) [done FD-4]: bottom-left corner (x 10, 99x22, 5 px below the top of the buttons), Tab stop between Type and Save; when used it becomes "v Procurar Pasta" (Browse folders), the pane, the command bar and the list disappear and the window SHRINKS
    (address row + footer = 243 visible px of height at 100%); another use restores the previous size. Divergence: in Windows the shrunken window is 173 visible px and the Name field disappears behind "Tipo" (Type)
    (capture `hide-folders-clicked.png`): it was not possible to measure why, and Name is needed to save, so it STAYS here. The shrunken window is not written to the size memory. Test `saveHasTheHideFoldersLinkWhichShrinksTheWindowAndComesBack`.
11. **Resize grip** [done FD-4]: 3 rows of dots (1+2+3) in the bottom-right corner of the footer, ↘ cursor and `startSystemResize` on drag. Test `theFooterHasTheSizeGrip`.
12. **"Pasta:" (Folder:) field of the folder picker** [done FD-4]: flat, no side border, 2 px #0067C0 underline (measured: rows 422/423 of the frame) when focused. Test `theSelectFolderFieldIsFlatWithABlueUnderline`. Dark uses the white focus color of the Name field (not measured).
13. **Dark**: the color table matches (list #191919, footer #383838, buttons); the border of the address/search boxes in dark is INFERRED (#3A3A3A) and was not compared pixel by pixel.

## 3. What this round fixed (all with a test)

| Finding in the comparison | Cause | Fix | Test |
|---|---|---|---|
| list header 36 px, 1st row 6.5 px lower, gray line around the list | the skin's generic sheet (`QAbstractItemView {border}`, `QHeaderView::section {padding}`, `QScrollBar` 12 px) leaked into the list | `withoutViewRules` removes those rules from the `ExplorerFileDialog` sheet | `theListKeepsItsMeasuredGeometryInsideTheDressedDialog` (RED: header 36 ≠ 29) |
| footer 1 px (Open/Folder) and 2 px (Save) taller than Windows' | the heights 82/158 of the footer batch were "with the border" | 81/156; Save fields at y 10/35, buttons at 113 | `tst_fdfooter` (`open/folder/saveFooterHas…`), `theFooterHasTheMeasuredHeightInEveryMode` |
| search box 204x36 (Windows draws 202x34 inside the 204x36 control) | `QLineEdit` geometry = the control | `setGeometry(+1,+1, -2,-2)` | `theSearchBoxDrawsItsMeasuredBorderInsideTheSlot` |
| rounded corners on the address bar and the search | `border-radius:4px` in the parts' sheet | `0` (Windows is square) | seen in the captures |
| CLI in pt_BR showed "File folder", "Date modified", "Text Document" | the CLI did not load the `pt*` catalog | it loads it (the source of the list strings is English) | capture + `cli-boundary` |
| the frame's X "did not close" in the sweeps | the 400 ms shield swallows the click right after opening | `setInputShieldMsForTesting(0)` in the skin sweep | `escapeAltF4AndTheXCloseEveryDressedDialog` |

| At 120% and 150% font the dialog failed text-fit (fixed widths) | buttons 88 px, "Organizar" (Organize) 95, date column 144, Type combo 188, pane 154, field heights | the Windows measurements become the MINIMUM: what the text needs wins (button sizeHint, the Type combo grows up to 45% of the footer and elides in the MIDDLE with tooltip = exact text, Date/Size columns, navigation pane, heights from the font); the window only grows (`minimumVisible`); at 100% nothing changes | `textFitMatrix` (pt-BR, +40%, German+40%, Finnish+40%, light/dark, no overlap), `measuredSizeAtTheMeasuredFont` |
| RTL (ar/he) | manual positions without mirroring | `put()`/`mirrored()` mirror footer, address, commands and pane; the combo/link text goes to the other side | `rightToLeftDoesNotBreakTheDialog` |
| list Name / Type cut without declaring | the delegate's elision was not declared | `FdProxy`: `kTextFitElidableRole` + tooltip = exact text when cut, `ElideMiddle` | `textFitMatrix` (long names in the test folder) |

## 4. Not verified / uncertainties

- The Windows font (Segoe UI) does not exist on Linux: every text-width comparison is approximate.
- Xephyr has no compositor: the frame was captured in `EXPLORER_DIALOG_CHROME=mask` (corners by mask, no shadow). The shadow (24 px) and the translucent corners are covered by `dialogtheme`
  (`cornersTransparent=4/4`) and not by this comparison.
- Dark was captured with the dark GTK3 theme (`GTK_THEME=Adwaita:dark`): the font comes from the theme, not from the app's default.
- DPR 1.5/2 and fonts 120/150% were NOT compared with Windows (only 100%): FD-4 tests that NOTHING cuts, overlaps or leaves the frame at those scales (CTest `filedialog-dpr-*` and `filedialog-textfit-dpr*-font*`), not that it looks like Windows there.
- The "long" translations are a SIMULATION (German and Finnish: the visible captions translated by hand + 40% of letters; pt-BR + 40%). They are not delivered catalogs (FD-6 has not made the `.ts` files yet).
- "Painel de visualização" and `?`: see item 6. The "Ocultar pastas": see item 10 (the height of the shrunken window differs from Windows').
- RTL: verified by geometry (mirrored, no overlap, fits) and by the test; it was not captured on screen and compared with Windows in Arabic/Hebrew.
