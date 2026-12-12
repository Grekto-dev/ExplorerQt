# Inline create and rename (batch L3)

Code: `pcmanfm/explorerrenameprompts.{h,cpp}` (logic), minimal hooks in `mainwindow.cpp` (4 calls) and `view.cpp` (3 points), editor with the
measured look in `explorerstyle_content.cpp` / `explorercontent.cpp`. Tests: `tests/rename/tst_rename.cpp` (`rename-dpr-1|1.5|2`,
`rename-textfit-*`). Measurements: `.state/p8/w8-ref/M-C/RESUMO.md` (Windows 11 pt-BR VM, 25–26/11/2026). The boxes use the L1 engine
(`explorermessagebox.*`, see `message-boxes.md` §8).

Windows pt-BR strings are quoted as measured; the English meaning follows in parentheses where needed.

## 1. What Windows does and how it is here

| Windows (MEASURED, M-C) | Here |
|---|---|
| New > Folder creates `Nova pasta` (New folder) **immediately** and opens the name in edit mode, all selected; 2nd `Nova pasta (2)`, 3rd `(3)` | `createAndEdit(Folder)`: `g_file_make_directory` (`EXISTS` failure → next number, atomic), then `editWhenListed` waits for the row to appear in the model (model signals, 4 s) and calls `edit(index)` |
| New > Text Document: `Novo(a) Documento de Texto.txt` (New Text Document.txt; exact text of this Windows, with “(a)”), 0 KB, only the name selected without `.txt`; 2nd `… (2).txt` | `createAndEdit(TextFile)`: `g_file_create` (O_EXCL). The selection without the extension is that of the list's own editor (file) |
| Enter confirms; **Esc keeps the default name** (the item already exists) | Esc belongs to the list (`RevertModelCache`, nothing is renamed or deleted); Enter goes through `commitRename` |
| Edit box 96×20 px, 1 px border `#000` (light) / `#fff` (dark), background `#fff` / `#212121`, selection `#0078D4` with white text 4 px from the border | `explorerContentStyleSheet` (border, background, selection, 1 px of padding + 2 px of the QLineEdit itself) and `EditorFilter::fitWidth` (96 px minimum, 20 px height, centered on the row) |
| Invalid character `\ / : * ? " < > \|`: the character is **not inserted** (`a` `/` `b` → `ab`) and the balloon appears in <0.4 s | `EditorFilter`: key refused; pasted/dragged/IME text is filtered by difference (only the INSERTED part: a name that already had `:` on Linux keeps it) |
| Balloon 417×46 px, 1 px black border, radius ≈5, black 9 pt text (line 2 centered), 13 px arrow with the vertical side at body.x+16, top 18 px below the editor, body.x = editor.x+34, shadow ≈5 px, ≈10 s, same in light and dark | `NameBalloon` (frameless `Qt::ToolTip` window, **never takes focus**, `WA_ShowWithoutActivating`, 10,000 ms restarted on each refusal). With no room below it goes above with the arrow pointing down (INFERRED). Without a compositor: opaque window with a mask |
| Changing or **removing** the extension: `Renomear` (Rename) box (Yes default / No; Esc does not close; the editor stays open on No) | `extensionChangeBox` (`Shell` profile, light in both themes). **Divergence asked by the owner (§9):** Esc / X = No, and No ends the edit with the old name. Only for a file that HAD an extension and only if it changed (`.txt`→`.TXT` does not ask; folder never; dotfile has no extension; adding an extension to one that had none does NOT ask: INFERRED) |
| File to a name that exists: `Renomear Arquivo` (Rename File), `Deseja renomear "A" como "B (N)"?` (Do you want to rename "A" as "B (N)"?) + `Já há um arquivo com o mesmo nome neste local.` (A file with the same name already exists in this location.) Yes/No | `renameExistsBox` (Shell + 12 pt blue instruction, text wrapping at ≈326 px as in Windows). `B (N)`: first free starting at 2 (a typed ` (k)` suffix is replaced: typing `… (2).txt` with `(2)` taken suggests `(3)`, as measured). **Yes** renames to the suggestion with the same non-replacing call; **No** (and, by the owner's request, Esc / X / minimizing) ends the edit with the old name (§9; Windows returns to the editor) |
| Folder to a folder that exists: `Confirmar substituição de pasta` (Confirm Folder Replace) (merge) | `mergeFolderBox` + `startMerge`: the folder's contents are moved into the existing one by the transfer engine (its conflict dialog asks before replacing ANYTHING) and the source folder is only removed if it ended up empty (`g_file_delete` refuses a non-empty folder). Gap: the engine draws ONE thumbnail (the 2nd folder becomes text under “por este?” (with this one?)) |
| File/folder in use: `Arquivo em Uso` (File In Use) / `Pasta em Uso` (Folder In Use) (482×227, Try again default / Cancel = Esc; on Cancel the editor stays open) | `inUseBox` (`Confirm` profile). Cancel ends the edit with the old name (owner, §9). `processHolding` searches `/proc` (the user's own processes: cwd, exe, fds) for the program name for “open in X”; if not found, it uses the “another program” text |

## 2. Filesystem failures → boxes (mapping)

`renameEntry` / `createEntry` return `Outcome` (`outcomeForErrno` and `outcomeForGError`, tested one by one):

| errno / GIO | Outcome | Box | State |
|---|---|---|---|
| `EEXIST`, `ENOTEMPTY`; `G_IO_ERROR_EXISTS/WOULD_MERGE/WOULD_RECURSE/NOT_EMPTY` | Exists | `Renomear Arquivo` (suggestion) or folder merge | MEASURED |
| `EBUSY`, `ETXTBSY`, `EXDEV`; `G_IO_ERROR_BUSY` | InUse | `Arquivo em Uso` / `Pasta em Uso` | MEASURED (the Linux equivalent of “open in another program”: folder as cwd, mount point, change between filesystems) |
| `EACCES`, `EPERM`, `EROFS`; `G_IO_ERROR_PERMISSION_DENIED/READ_ONLY` | AccessDenied | create: `Acesso Negado à Pasta de Destino` (Destination Folder Access Denied) (MEASURED in M-D, `Você precisa de permissão para executar esta ação` (You need permission to perform this action), Try again / Cancel); rename: `Acesso ao Arquivo Negado` (File Access Denied) / `Acesso à Pasta Negado` (Folder Access Denied) with the same text | text MEASURED, rename title INFERRED. Cancel ends the edit (the name comes back) |
| `ENAMETOOLONG`, name > 255 bytes; `G_IO_ERROR_FILENAME_TOO_LONG` | NameTooLong | `Renomear`: `O nome do arquivo é muito longo.` (The file name is too long.) (OK ends the edit with the old name, §9) | INFERRED |
| `ENOENT`, `ENOTDIR`; `G_IO_ERROR_NOT_FOUND` | NotFound | `O item não foi encontrado. Verifique o local do item e tente novamente.` (The item was not found. Check the item's location and try again.) | INFERRED (Windows text from memory) |
| `ENOSPC`, `EDQUOT`; `G_IO_ERROR_NO_SPACE` | NoSpace | `Não há espaço suficiente no disco para concluir esta operação.` (There is not enough disk space to complete this operation.) | INFERRED |
| `EINVAL`, empty name/`.`/`..`/with `/` or NUL | InvalidName | the balloon (the editor stays open); an empty name cancels the edit | INFERRED (Windows was not measured with an empty name) |
| any other | Other | `Renomear` / `Novo` (New) with the system message, OK | INFERRED |

## 3. Safety

- **Never overwrites.** Create: `mkdir`, `O_EXCL` (`g_file_create`), template copy without `G_FILE_COPY_OVERWRITE`. Rename:
  `renameat2(RENAME_NOREPLACE)` on a local file; on a filesystem without the flag (`EINVAL`) an `lstat` refuses the destination (narrow race
  window, accepted and declared) and the same file with another case (`a`→`A`, case-insensitive system) is allowed; outside the local disk
  `g_file_set_display_name` (fails with `EXISTS`). A dangling symbolic link counts as an occupied name (`NOFOLLOW`).
- Names `""`, `.`, `..`, with `/` or NUL and with more than 255 bytes are refused before any call (`../escape` does not leave the folder).
- **Names are bytes.** A non-UTF-8 name that the user did not change is never rewritten (Enter without editing = nothing happens, compared with the list's
  “edit name”); when changed, the new name is UTF-8.
- One of our boxes being open (nested modal) does not let the list confirm behind it (`busy_`); closing the editor does not confirm again (`closing_`).

## 4. Entry points

“New” command bar (`actionNewFolder`/`actionNewBlankFile`, Ctrl+Shift+N / Ctrl+Alt+N), the folder's context menu “New” (folder, blank file and
templates: libfm's submenu is rewired, templates create `Novo(a) <type>.<ext>` — INFERRED), “Rename” from F2, the action bar and the file's context
menu (rewired to the list's editor), slow click, loss of focus (confirms through the same tests). Side pane “New folder”: creates
with the default name; only opens the editor when the folder is the one displayed (GAP: the side tree editor does not exist).

## 5. Declared gaps

- ~~Renaming several items follows libfm's dialog~~ — done in w17 (§8). Renaming through the side pane still follows libfm's dialog.
- Balloon for an empty/spaces-only name, reserved name and timing with continuous typing: NOT measured.
- Extension box: 554×169 px against 544×148 measured (the L1 engine's `Shell` profile has 21 px more padding; the engine is not editable in this
  batch). `Renomear Arquivo`: 339×195 against 352×191 (the Selawik font is wider than Segoe UI and the text wraps to 3 lines as in Windows).
- Merging folders: only one thumbnail (see §1).
- The list's editor in icon mode (`QTextEdit`): since the 0.3.2 cycle it takes the plate's width and the whole name's height, over the rows
  below (`icon-label-expand.md` §4); while it is open the item's resting label is covered (only the box is painted, as in Windows).
  Slow click: added in the same cycle (it was listed above but did not exist).
- The 1st button's focus ring always appears (L1 gap).

## 6. Verification

`tst_rename` (62 cases, DPR 1 / 1.5 / 2; `RENAME_SHOTS=<folder>` writes the captures): name rules, error mapping, never overwrite
(file, folder, dangling link), numbered creation, editor open with the name selected in details and icons modes, Esc/Enter, balloon
with each of the 9 characters (position 34/18/13/16 px, 417×46, 10,000 ms, restart, disappears by the timer), paste, extension (change/remove/No/Yes),
existing name (Yes/No, nothing overwritten, merge), non-UTF-8 names, in-use/permission/others by fault injection, real context menus, loss of focus,
light = dark (balloon pixel by pixel; editor colors), textfit (balloon and 7 boxes in light/dark, fonts 120/150 %), English without Portuguese.
`tst_content` (`renameEditorSelectsOnlyTheBaseNameAndHasAFocusBorder`, `renameEditorInIconModeKeepsExtensionAndHasBorder`) now expects the
MEASURED border (`#000000` in light); before it pinned the accent `#0078d4`, which was NOT MEASURED.

## 7. Wave 13 (`phase8/w13-ren`): findings from the wave 12 review

- **A1 — a symbolic link never merges.** Folder merging only applies to a REAL folder on both sides (`isRealDirectory`: `G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS`
  says directory). A link (to a folder, to a file, dangling or not) onto an existing name, or a folder onto a name that is a link, gets the
  “Renomear Arquivo” / “Renomear Pasta” (Rename File / Rename Folder) box (name in use, suggestion “name (2)”), without merging and without replacing. `startMerge` repeats the refusal. Before, `info->isDir()`
  and `factsOf` (which follow the link) called the merge box and `g_file_enumerate_children` enumerated the link's TARGET.
- **M3 — names are text.** The rename boxes are `Qt::PlainText`; name, holder (`/proc/<pid>/comm`), dates, type and GIO message go through
  `ExplorerSafeText::safeName` (`explorersafetext.h`, the same as the copy dialog: controls, line breaks and bidi become U+FFFD). Properties (title,
  location, object labels and values) are also `PlainText`; `explorerneterrors` neutralizes the typed text, the location, the name and the message.
  Left out (file from another batch): `explorerfileprompts.*` (M4, delete box).
- **B3/B4.** `createEntry` refuses a name that would leave the folder (“a/b”, “..”, NUL, > 255 bytes); a name longer than 255 bytes typed in the editor opens
  “O nome do arquivo é muito longo.” (The file name is too long.) instead of the forbidden-characters balloon. A template item that is not found in the menu remains disabled (gap).

## 8. Renaming SEVERAL items (w17, `phase8/w17-boxes`)

Measurement: `.state/p8/w17-ref/1-rename-multi/RESUMO.md` (Windows 11 pt-BR dark, 15 scenarios, the proof of which original became which name is in the `*-result.txt`). Code: `ExplorerRename::planBatchRename / batchBaseOf / commitRenameMany / editFocusedOfSelection` and the hook in `EditorFilter::commit` (`explorerrenameprompts.*`); `MainWindow::on_actionRename_triggered`: 2-line hunk (F2, the bar and the context menu go through it). Tests: `tests/rename` (`batchNamesFollowTheMeasuredWindowsScenarios` = the measured table, `f2OnSeveralItems*`, `enterRenamesAll*`, `aNumberTakenOutside*`, `foldersOnlyTakeTheFirstFreeName*`, `anExtensionTyped*`, `aNameTooLong*`, `theMenuRename*`); RED: with the hook off only the focused item is renamed.

**MEASURED.** F2 opens the editor **only on the focused item** (the last clicked; with no selected focus, the first in the list), with the name without the extension selected; the others stay selected and without an editor. Enter renames **all** at once, with no box or progress, and the selection continues. Esc renames nothing. The typed name becomes the base name of each item (each one's extension stays), in **list order, circular starting from the focused item**. If the selection has **2 or more FILES with the same extension**, **all** items get “ (n)”, with one counter per extension (folders count separately), starting at 1; otherwise each item takes its first free name (`novo`, `novo (2)`, …). A name that exists **outside** the selection is skipped, without a box (“File already exists” (Arquivo já existe) never appears in these flows).

**INFERRED (not measured; marked as such).** (1) A typed extension: the focused item keeps its own extension; if the typed text changes, removes or adds it, **only that item** is renamed, through the single-item path (with the extension “Rename” question) and the others are not touched. (2) Invalid name: the characters `\ / : * ? " < > |` do not enter the editor (the usual balloon); a name too long (> 255 bytes with the “ (n)”) refuses the WHOLE batch before renaming anything, with the long-name box, and the editor stays open. (3) A name taken by ANOTHER item of the selection itself is also skipped (every name that exists counts as taken): nothing is replaced and no item needs a temporary name. (4) A failure of one item (in use, access denied…): its box, as in single-item rename; the batch **stops** there and what was already renamed stays. (5) The selection afterwards: the renamed items are selected again, with focus on the first (Windows keeps the selection). (6) Selections with items in different folders (search result) or outside the local filesystem: the single-item path, only the focused item. (7) Typing the same name it already had renames nothing.

**Safety.** Never replaces: each item goes through `commitRename` → `renameat2(RENAME_NOREPLACE)` (the plan avoids existing names and the race that remains falls into the “Renomear Arquivo” box, which never replaces). **Undo does not exist** in this app and is not promised; Windows does not ask beforehand either (nothing in the measurement), so there is **no preview box** — decision: what the user types in the editor is the preview and the result is deterministic (the table above).

**Gaps.** Invalid names in the middle of the batch, hidden extensions, undo and 30+ items were not measured on Windows. In the offscreen capture the selected rows outside focus come out in the “inactive” tone because the test window is not active (the list delegate paints the active tone in an active window; not part of this change).

## 9. Owner's request (0.3.3 cycle): a dismissed refusal restores the old name; Ctrl+Z / Ctrl+Y undo the text

**Divergence from the measured Windows behaviour, asked by the owner.** Windows (M-C) keeps the editor open after No / Cancel on the rename
boxes and its Yes/No boxes ignore Esc. Here, when the typed name is refused through a box and the user dismisses it, the edit ends and the item
keeps its OLD name (nothing renamed, nothing left on disk, the item selected and current, the focus on the list):

| Box | No / Cancel / OK | Esc | X | Minimizing the window |
|---|---|---|---|---|
| `Renomear` (extension changed / removed) | old name | old name (Esc = No, was: nothing) | old name (X enabled, was: disabled) | old name |
| `Renomear Arquivo` / `Renomear Pasta` (name taken; also when the `B (2)` suggestion is declined) | old name | old name (Esc = No, was: nothing) | old name (X enabled) | old name |
| `Confirmar substituição de pasta` (merge declined) | old name | old name | old name | old name |
| `O nome do arquivo é muito longo.` (OK) | old name | old name | old name | old name |
| `Arquivo em Uso` / `Pasta em Uso` (Cancel) | old name (was: editor open) | old name | old name | old name |
| `Acesso … Negado`, other failures | old name (unchanged) | old name | old name | old name |

Unchanged success paths: Yes on the suggestion renames to `B (N)`; a confirmed merge merges; Try again tries again; Enter / a click outside with
a valid name confirms. Names refused with the **balloon only** (`.`, `..`, an invalid character typed or pasted, which is simply not
inserted) are not an error box: the editor stays open, and Esc (also with the balloon up) or minimizing ends the edit with the old name.
An empty name (for example everything erased or a paste of only invalid characters) cancels as before.

- **Minimizing (decision).** Minimizing the window while the editor is open ends the edit with the old name, whatever the text (a valid
  typed name is NOT committed by minimizing; a click elsewhere still commits). A rename box that is open when its window (or the box itself) is
  minimized answers its cancel button. Code: `MinimizeAnswers` / `execBox` and `EditorFilter::eventFilter` (window `WindowStateChange`, and a
  `FocusOut` that arrives while the window is already minimized). Plain deactivation (another window activated) is unchanged.
- **New item (decision).** New > Folder / Text Document followed by a refused name that is dismissed keeps the item with its default name
  (`Nova pasta`): it is not deleted, as Esc on a new item.
- **Batch rename.** A name too long for the batch now ends the edit too (same box, OK = the old names).

**Ctrl+Z / Ctrl+Y in the editor.** In every view mode (the multi-line icon editor and the one-line editor of List / Details) Ctrl+Z undoes the
last change of the TEXT and Ctrl+Y or Ctrl+Shift+Z redo it. The history is the editor's own (`EditorFilter::recordUndo / stepUndo`): a run of
typed characters (including the first one that replaced the selection) is one step, a run of erased characters is one step, a paste / drop is
one step (already filtered), a refused character is no step; a space starts a new step. Undoing past the start stays on the name the editor
opened with (the editor stays open); a new change after an undo drops the redo. The box grows and shrinks with the text. While the editor has
the focus the three shortcuts are consumed (`ShortcutOverride`): the window's shortcuts (the file-operation undo) never fire; once the editor
is closed they are the window's again.

Tests (`tests/rename`): `dismissingTheBoxOfARefusedNameRestoresTheOldName` (6 boxes × 4 ways), `escOrMinimizeWithTheBalloonUpRestoresTheOldName`,
`aNewFolderWhoseNameIsRefusedKeepsTheDefaultName`, `undoAndRedoInTheEditorChangeOnlyItsText` (Details, List, Icons; a fake window `QAction`
on Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z must not fire); `tests/content/tst_renameeditor`: `undoInTheIconEditorShrinksAndRedoGrowsTheBox`.
Minimizing is tested offscreen through `showMinimized()` (a `WindowStateChange`); a real window manager's minimize was not exercised.
