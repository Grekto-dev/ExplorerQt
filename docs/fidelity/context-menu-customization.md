# Context menu customization

Request (Wave 5, item C): in Folder Options ▸ General (the row moved to the **View** tab in 0.2.4), a setting to customize the context menu (right button): a dedicated window,
reordering, entries and sub-entries with their own commands, for which file types they appear, export/import JSON. The default
items the menu already had **cannot be deleted, only rearranged**.

Access: **Preferences ▸ User Interface ▸ `Personalizar…`** (Customize…), under "Use classic context menus" (`preferencesdialog.cpp`; in Folder Options until 0.4.1,
`buildContextMenuStyleRow`, called from the View page) (tooltip and accessible name: "Personalizar menu de contexto…" (Customize context menu…)). It applies to both the classic
menu and the modern one, and to the folder background, files, folders and the drives of "This PC".

## Modules

| File | Role | Depends on widgets? |
|---|---|---|
| `pcmanfm/explorermenuconfig.{h,cpp}` | **Model**: tree of entries, catalog of the default items, versioned JSON (`schemaVersion`), strict validation, migration, normalization (reinserts the defaults), import (merge/replace), filters (`matches`), command expansion (`buildInvocation`), order plan (`plan`) | no (QtCore only) |
| `pcmanfm/explorermenustore.{h,cpp}` | **Persistence**: `context-menu.json` in the profile folder, atomic write (`QSaveFile`), `.bak` backup, tolerant reading, a cache that notices changes to the file | no |
| `pcmanfm/explorermenuengine.{h,cpp}` | **Engine**: applies the plan to a `QMenu` (the same `QAction`s of the default items, only reordered), creates custom actions/submenus, runs commands | `QMenu`/`QAction` |
| `pcmanfm/explorermenueditor.{h,cpp}` | **Editor window** + the import confirmation dialog | yes |
| `pcmanfm/explorercontextmenu.cpp` | small hooks: builds the "id → QAction" map and the context (selection) and calls the engine | — |

Hooks in the shared files (minimal diffs): `View::prepareFileMenu/prepareFolderMenu` (modern menu), `styleClassicFileMenu` /
`styleClassicFolderMenu` (classic menu, **before** the styling, so that the custom submenus get the same classic style),
`ExplorerComputerPage::buildContextMenu` (drives and background of "This PC") and the button in `explorerfolderoptions.cpp`.

## Model

Two **surfaces**, each with its own tree: `item` (selected files, folders and drives) and `background` (empty area of the folder and
of "This PC"). Each node is an `Entry`:

* `builtin` — default item (catalog `id`: `open`, `openWith`, `copyPath`, `sendTo`, `cut`, `copy`, `paste`, `delete`, `rename`,
  `properties`, `eject`, …, `extras` = "other system items" such as the archiver's). Only `id`; **no label, no command**: it is neither
  renamed nor altered. It only exists at the **root** (inside a submenu it could vanish when the submenu was filtered).
* `custom` — command: label, theme icon, program + arguments (list), working folder, terminal, wait, shell (off).
* `submenu` — label, icon, filter and children (up to **3 levels**).
* `separator` — line. The factory separators (`sep.f1…`) can be moved or removed; **the identifiers `sep.f<N>` are reserved**: a custom entry or submenu that uses one of them is renewed on reading/normalizing (and the import refuses it with the reserved-id message), and never removes the factory separator (`aCustomEntryCalledLikeAFactoryDividerDoesNotRemoveIt`, `normalizingACustomEntryCalledLikeAFactoryDividerKeepsTheDivider`); repeated separators/at the ends are
  collapsed when building.

Filters (`custom` and `submenu`): `types` (`file`, `folder`, `drive`, `background`; empty = all those of the surface), `include`/`exclude`
(name globs `*.png` and MIME globs `image/*`; the MIME also applies to the type's "ancestors"), `minSelected`/`maxSelected` (0 = no limit),
`contexts` (`classic`, `modern`). Semantics with several items: **all** the items must have an accepted type and match `include`;
**any** item that matches `exclude` hides the entry. On the folder background "the item" is the folder itself (the selected count is 0).

Limits: file ≤ 1 MiB, ≤ 500 nodes, label ≤ 128, ≤ 64 arguments of ≤ 4096 characters, ≤ 64 patterns per list (each pattern ≤ 256 characters, ≤ 4 `*`, ≤ 16 `?`,
≤ 8 classes `[...]`), id `[A-Za-z0-9._:-]{1,64}` (anchors `\A…\z`: a trailing `\n` does not pass).

### Order: how the default items stay safe

`plan()` receives the arrangement the menu **already has** (ids of the default items present, separators, `extras`) and decides the final order:

1. **Factory order** (the sequence of default items and factory separators at the root is the original one): the existing arrangement is kept
   (including per-type adjustments, such as "Abrir com" (Open with) next to "Extrair Tudo…" (Extract All…) on compressed files) and the custom entries are
   inserted after the default item that precedes them in the configuration (or the nearest one that exists in that menu).
2. **User order**: the configuration rules; default items that do not apply to that menu (e.g. "Ejetar" (Eject) on a file) simply do not appear.

Guarantees, in layers (any one alone is enough; the last is a safety net):

* `normalize()` — called on load, on import, on save and inside `plan()`: reinserts every default item that is missing (at its
  factory position: right after the previous one of the factory order that exists), discards duplicates, unknown ids and defaults nested in a submenu,
  renews repeated ids.
* `plan()` — never emits a default item of the base twice nor fails to emit one (it appends to the end and logs a warning).
* engine — the `QAction`s are **the same** (never recreated, renamed or deleted); an action that the plan did not place goes back to the end of the menu.
  An action that is not in the list (the modern menu's action bar draws Cut/Copy/Rename/Delete) is left as it is.

With the factory configuration the menu stays **bit for bit** as before (the engine returns without touching it). In the modern menu the action bar
(Cut/Copy/Rename/Delete) stays where it was; the order applies to the list items.

## JSON

```json
{
  "schema": "explorerqt.context-menu",
  "schemaVersion": 1,
  "menus": {
    "item": [
      {"id": "open", "type": "builtin"},
      {"id": "sep.f1", "type": "separator"},
      {"id": "custom.1a2b3c4d5e6f", "type": "custom", "label": "Converter para &PNG", "icon": "image-x-generic", "enabled": true,
       "command": {"program": "/usr/bin/convert", "args": ["%f", "%d/%n.png"], "workDir": "", "terminal": false, "wait": false, "shell": false},
       "filter": {"types": ["file"], "include": ["*.jpg", "image/*"], "exclude": ["*.png"], "minSelected": 1, "maxSelected": 0,
                  "contexts": ["classic", "modern"]}},
      {"id": "custom.2b…", "type": "submenu", "label": "Mais ações", "filter": {}, "children": [ … ]}
    ],
    "background": [ … ]
  }
}
```

* **Strict validation**: unknown key, wrong type, exceeded limit, repeated/reserved id, unknown/repeated/nested default item,
  depth, invalid placeholders… each error comes with the **JSON pointer** (`/menus/item/3/command/args/1`). Any error = nothing is used.
* **Version**: a `schemaVersion` greater than the current one is refused ("future version"). Version 0 or absent (a draft from the pre-release: `menu` instead of
  `menus`, `filter.selection{min,max}`) is **migrated** (warning). A `migrate*` chain remains for future versions.
* **Nothing is executed on import or load** (the test `importNeverExecutesAnything` and the import capture check the proof file).
* Export: "All" or "only custom entries" (without default items and without factory separators).
* **The one option of a default item**: `{"id": "editor", "type": "builtin", "onlyCompatibleFiles": false}`. The key is accepted on the
  `editor` item of `item` only (anywhere else it is an unknown key), it is written only when `false`, and a file without it (every file written
  before the option existed) means `true`. See "Edit in text editor: only on compatible files" below.

## Persistence

`<config>/explorerqt/<profile>/context-menu.json`. Atomic write (`QSaveFile`: temporary + rename), the previous file **if it is still valid** becomes
`context-menu.json.bak` (a corrupt file never replaces a good backup: it is kept as `context-menu.json.corrupt`), validation before writing (an invalid
configuration does not reach the disk). File, `.bak` and `.corrupt` at **0600** and the folders created at **0700**, whatever the umask. **Tolerant reading**: absent,
too large, malformed, invalid or future-version file ⇒ factory menu + warning (`qWarning` and a banner at the top of the editor); the bad file
**is neither deleted nor overwritten** until the user applies another configuration (then it is kept as `.corrupt` and the good `.bak` stays). A valid file that lacks
default items is repaired on load. The cache (`ExplorerMenuStore::current()`) compares the file's size/time: "Apply" takes effect for the
next menu of **all** windows, without restarting. The editor's geometry is kept in `context-menu-editor.conf` in the same folder.

## Command execution and security

* **Nothing runs while the menu is built** nor when the menu opens: only the `triggered` action calls `ExplorerMenuEngine::run`. Everything the
  command needs (selection, folder) is copied into the action at build time.
* **Program + argument list, no shell.** `QProcess::startDetached` (or `QProcess::start` with "wait") receives a ready `argv`: a file
  name with a space, `;`, `$(…)`, backticks, quotes, a line break, `-rf`, `*` arrives **as a single literal argument**
  (test with a proof file and a `PWNED` trap that never shows up).
* **Placeholders**: `%f` path of the first item · `%F` paths of all · `%n` name · `%N` names · `%d` shown folder · `%p` folder of the
  first item · `%u` URL · `%U` URLs · `%%` a `%`. `%F/%N/%U` must be an argument on their own (they become several arguments); the others
  may be inside an argument (`--out=%d/x`), but still make a single `argv`. **The program can never have a placeholder** (a path never becomes
  the executable). Working folder: absolute path, `%d` or `%p`; empty = the shown folder, or the **home folder** when the shown folder is not
  local (Trash, `sftp://`, This PC), never the folder the application itself was started from.
* **Non-local items** (Trash, `sftp://`, a drive or the background of This PC): `%u`/`%U` give the item's URI (`trash:///…`, `computer:///`),
  `%n`/`%N` its base name (for a drive: the name shown in This PC, not a file name), `%f`/`%F`/`%p`/`%d` are refused with a message (no local path).
  A symbolic link is passed as the link's own path, never its target.
* **Environment and input**: the command inherits the application's environment unchanged (nothing added or removed). Its standard input is
  `/dev/null` with and without "wait"; without "wait" its output goes where the application's goes.
* **Selection size**: above 5000 items the custom entries are not offered (see threat 6); a selection whose argument list exceeds the
  system limit (about 2 MB, or 128 KiB for one argument) fails with the start error (`Argument list too long`), nothing runs.
* **Non-UTF-8 names**: Qt cannot pass arbitrary bytes in a `QString`; the conversion would lose the name. The engine **refuses**
  (visible message) instead of acting on another file (`lossy`/`U+FFFD`); the same for a shown folder with such a name used as the default
  working folder.
* **Shell** (`shell: true`, off by default, marked "dangerous" in the editor with a red warning and `[SHELL]` on import): the text of the
  "Programa" (Program) field becomes a script of `/bin/sh -c '<script>' sh <args…>`; the files arrive in `$1`, `$@`… as **positional parameters**,
  never inside the text. The script text does **not** receive placeholders.
* **Terminal**: uses the configured emulator (Preferences ▸ Advanced), `-e` (or `--` for gnome-terminal/tilix/kgx/ptyxis; `-x` for xfce4-terminal/mate-terminal/terminator, whose `-e` accepts a single string; lxterminal only has that form and is **refused** with a message) and a **fixed script**
  with no user text (`"$0" "$@"; … read`) so the window waits for Enter; the command follows as arguments.
* **Errors**: program not found/no permission, nonexistent working folder, placeholder without an item, terminal not configured, start
  failure, and (with "wait") exit code ≠ 0 with the command's output ⇒ a **non-blocking** box (`show()`, never `exec()`).
* **Import**: the file is validated first; if valid, it opens the confirmation dialog with the summary, the **WARNING**, the list of **all the
  commands** (location, label, command line; shell ones in red) and the checkbox "Entendo que estes comandos poderão ser executados…" (I understand that these commands may be executed…), without
  which the **Import** button stays disabled. Modes **Merge** (appends; the order of the defaults stays; ids renewed on collision) and **Replace**
  (uses the file; the defaults remain). The import only changes the editor's working copy (undoable) — nothing goes to disk before Apply.

## Edit in text editor: only on compatible files

The default item **Edit in text editor** has a check box on its own row of the editor: select the row and the right pane shows
**Show only on compatible files** (`menuEditorEditorOnlyCompatible`), on by default for new and existing profiles. It lives there, not in
Folder Options, because that is where the user already arranges this entry and because it is stored with the menu (`context-menu.json`,
`onlyCompatibleFiles`): Apply takes effect for the next menu of every window, Undo/Redo and Restore Defaults include it, and the preview of the editor
follows the same rule for its sample name.

* **On**: the entry appears only when **every selected file** is text: its MIME type is `text/plain` or inherits from it (GIO
  `g_content_type_is_a`: source code, scripts, JSON, XML and `+xml` types such as SVG, YAML, TOML, `.desktop`, subtitles, logs, CSV, HTML, and
  `.conf`/`.ini`/`Dockerfile`/files without extension whose content GIO sniffs as text), or it is an **empty file** (`application/x-zerosize`, the
  type GIO gives an empty `.txt`). Not text: images (raster), audio, video, PDF, office documents, archives, executables,
  `application/octet-stream`, backup files (`application/x-trash`). Folders in the selection do not count (the entry opens the files only, as
  before); one non-text file hides the entry for the whole selection.
* **Off**: the entry appears on every regular, local, non-archive file, as before the option existed (the Windows shows "Edit in Notepad" on a
  photo or a song too).
* **Cost**: the decision uses the MIME type the file information already carries (no read, no `stat`), asks GIO once per distinct type of the
  selection, and reads the menu configuration only when a non-text file is selected. The option alone does not make the menus go through the
  customisation engine (`changesMenu` ignores it). Same rule in the classic menu, the Windows 11 list and the editor's preview.
* Tests: `menu-config-model` (`editorOption*`, `textEditableMimeRule`), `menu-config-editor` (`editorEntryHasTheOnlyCompatibleFilesOption`),
  `explorer-ctxmenu` (`editorEntryOnlyOnCompatibleFiles`, `editorOptionTakesEffectAtOnceAndOldConfigMeansOn`, the reference order in both
  states), `explorer-ctxmenu-modernlist` (`editorRowFollowsTheCompatibleFilesOption`).

## Editor window

* **Independent, non-modal top-level** window (like Properties): the Options dialog remains usable, you can apply and test the
  menu in a manager window without closing the editor; a single instance (`showFor` raises the open one). Without a parent ⇒ it appears in the window list.
* No WM frame, rounded corners through the **existing helper** `explorerwindowshape` (compositor proven ⇒ translucent with smoothed corners; otherwise a mask; `EXPLORER_MENUEDITOR_CHROME=plain|mask|translucent` for diagnostics). Resizable (edges via
  `startSystemResize`, minimum 760×520 that grows with the font), drag by the title bar, double click maximizes, geometry remembered.
* Light/dark (`ExplorerAnimation::darkMode`), stable object names, accessible names, tooltips, mnemonics, Tab order.
* Tree with a **padlock** on the default items; drag and drop (Qt does **not** move: the tree only reports the destination and the editor applies the model's
  rule, so mouse and buttons obey the same rules); **Move up/Move down/Outdent/Indent**, **Add entry/submenu/sub-entry/
  separator**, **Duplicate**, **Remove** (disabled and without effect for a default), **Undo/Redo** (up to 200 steps, each field edit is
  a step), **Restore defaults…** (confirms), **Import…**, **Export…**, **OK/Cancel/Apply** (Cancel asks if there are changes).
* Properties panel (a field is read back only when the user changed it, so an imported trailing empty argument or a folder name ending in a
  space survives an edit of the label): label, icon, enabled, program, arguments (one per line; `\n` and `\\` escape), working folder, terminal,
  wait, shell, types, "only for", "never for", minimum/maximum, classic/modern; **live validation** (tree row in red
  with ⚠, message in the panel; **Apply/OK stay disabled** while there is a problem).
* **Preview** tab: File/Folder/Drive/Background × one/several × classic/modern × sample name (the MIME comes from the extension),
  computed by the **same `plan()`** as the real menu.
* Keyboard: Alt+↑/↓ move, Alt+←/→ level, Ctrl+Z/Y undo/redo, Ctrl+N new entry, Ctrl+D duplicate, Delete remove, Ctrl+S apply, Esc cancel.

Keys and buttons are the same public operations (`moveEntry`, `addEntry`, `removeSelected`, …) that the tests call.

## Security: threat model and mitigations

**Model.** The `context-menu.json` file and the imported files are **potential code**: an entry is a program that runs with the user's permissions
when they trigger it. Adversaries considered: (a) whoever hands over a JSON "as a gift" (import); (b) a hostile file name in the shown folder or in the selection
(`-rf`, `--help`, `;`, `$(…)`); (c) a file planted in the shown folder (the default working directory); (d) text that lies about what it does (a label that imitates a default
item, text direction characters, the middle hidden by elision); (e) another process/window that rewrites the file; (f) reading of the file by other users.
Outside the model: whoever already writes to the user's account (they edit the file, the `PATH` or the target program directly) and the content of the program called.

| # | Threat | Mitigation | Test that proves it |
|---|---|---|---|
| 1 | `%n`/`%N` deliver `-rf`, `--help`, `-write` as an **option**, `+!cmd` as a vim/ex command, `@file` as a gcc/javac/ld options file | **Every** name (`%N`, and `%n` when it starts the argument) without a `/` gets `./` in front (`./-rf`, `./+!cmd`, `./@file`: the same file, never an option/command); the user's own option (`--out=%n`) is not touched and the paths (`%f`, `%F`) already start with `/`. It applies in shell mode (positional parameters) and in a composite argument that **starts** with the placeholder (`%n.bak` → `./-x.bak`). Accepted consequence: the program sees `./name` and not `name`; whoever wants the full path uses `%f`. Decision: prefix, and not refuse, because the file remains usable. (`buildInvocation`) | `dashNamesAreSafeInTheArgumentList`, `aRealProcessNeverSeesAFileNameAsAnOption` (proof executable that classifies each argument: `-…` = `OPT:`, `+…` = `CMD:`, `@…` = `RSP:`; names `-rf`, `+!cmd`, `@opts`) |
| 2 | **Relative** program with `/` (`./x.sh`, `bin/x`): validated against the application folder, executed after `chdir(shown folder)` | Only an **absolute path** or a **simple name** (looked up in the `PATH`). `checkCommand` refuses the relative one on validation, on import and in the editor (pointer `/command`); the engine looks the name up only in the **absolute** entries of the `PATH` (an entry `.` or empty is **ignored**: it would name the shown folder) and resolves to an **absolute** path before starting; it refuses again whatever is still relative. **With "run in terminal"** the user's program goes inside the emulator's fixed script (`"$0" "$@"`), where the shell would look it up in the `PATH` from the shown folder: it is resolved to an absolute path **before** being wrapped (`run`) and `wrapInTerminal` refuses a program that is not absolute. The shell mode's text is a script, not a path. | `relativeProgramsWithASlashAreRefused`, `aScriptPlantedInTheShownFolderIsNeverExecuted` (plants `./x.sh` and `bin/x` in the shown folder **and** in the application's: none runs), `aRelativePathEntryCannotSmuggleInThePlantedScript`, `wrapInTerminalRefusesAProgramThatIsNotAbsolute`, `aTerminalCommandCannotRunAScriptPlantedInTheShownFolder` (proof emulator + planted script; `PATH` with `.`, an empty entry at the start and in the middle; control: the legitimate program still runs) |
| 3 | A label/command that lies: U+200E/F, U+202A–202E, U+2066–2069, U+061C, U+2028/9, U+200B–D, U+FEFF… | Label, program, arguments, working folder, icon and patterns **refuse** C0/C1 controls, DEL, **format** characters (Cf), line/paragraph separators, lone surrogates and some "blanks" (U+115F/1160/3164/FFA0/2800…). Line break and tab only in an argument and in shell text (multiline script). ZWJ/ZWNJ in a label (composite emoji) is refused: accepted cost. | `invisibleAndBidiCharactersAreRefusedEverywhere` (26 code points × 7 fields), `ordinaryLayoutWhitespaceAndUnicodeTextStaysAllowed`, `importOfAFileWithABidiLabelIsRefusedWithItsPointer` |
| 3b | The import confirmation hides the middle (elision) | The list remains summarized (elides **on the right**, short hint) and below there is a **panel with each command in full**: line break at any point, scrolling, program, **one argument per line**, folder, terminal/wait, types, "only for"/"never for", selection min–max and the equivalent command line. **Highlights**: non-ASCII characters (yellow), line breaks/tabs/controls as visible escapes (`\n`, `\x1b`, `\u{202e}`; red) and long lines (> 200 characters) with a warning. `[SHELL]` also appears for an interpreter with embedded code (`sh/bash/zsh/dash -c`, `su -c`, `python -c`, `perl -e`, `ruby -e`, `node -e/-p/-pe/--eval[=]/--print[=]`, `php -r`, `awk` with `system(`/`getline`/pipe, `find -exec/-execdir/-ok/-okdir`, `ssh host command`, behind `env` (including `env -S "sh -c …"`), `sudo`, `nohup`, `timeout`…). **It is a heuristic mitigation, not a guarantee**: it does not cover everything (`sed`'s `e` command, `make`, any user script); the panel shows the whole command and the "Entendo…" checkbox is what protects. The one-column line escapes controls (`$'…\n…'`). | `importReviewShowsTheWholeCommandNotJustItsEnds`, `interpretersRunningInlineCodeAreMarkedAsShell`, `theDisplayedCommandLineEscapesWhatCouldForgeIt` |
| 4 | A label equal to a default item's (Delete, Paste…) to deceive | **Refusal** by the **confusables skeleton** (simplified UTS #39, `labelKey`): case, spaces, punctuation, accents, `&`, full width and compatibility forms are ignored; `I`, `i`, `1`, `|` and `l` are the same letter (in upper case the `i` is a capital `I`, which cannot be told apart from `l`), `O` and `0` too; `rn` reads as `m` and `vv` reads as `w`; Cyrillic, Greek and Armenian letters that look Latin become the Latin one. The result cannot equal that of a catalog item (pt-BR, translations and the English names): `CoIar`, `Co1ar`, `C0lar`, `Renornear`, `Excluir` with U+057D… are refused. We chose to refuse instead of marking the entry in the real menu: the mark would have to exist in both menu styles (and would change the look of every menu with custom entries); the full command line already appears in the entry's tooltip. **Accepted residue**: it is a list of designed look-alikes, not a proof; a rare alphabet or a specific font can still produce a look-alike that the skeleton does not cover. "Excluir tudo" (Delete all) remains allowed. | `labelsThatImpersonateAStandardItemAreRefused` (refused: the literals, `CoIar`, `Co1ar`, `Co|ar`, `C0lar`, `COIAR`, `Renornear`, `Exc1uir`, `ExcIuir`, `Pr0priedades`, Cyrillic `г`, Armenian U+057D/U+0578; accepted: 6) |
| 5 | ReDoS / freezing by glob (`*a*a*a*…*z`) | **Own** matcher (`*`, `?`, `[abc]`, `[a-z]`, `[!x]`, `\x`; no regex): a two-pointer walk that remembers only the last `*`, O(name × pattern). Validation: ≤ 4 `*`, ≤ 16 `?`, ≤ 8 classes, ≤ **64** characters (≤ 128 for a MIME type, which reaches ~75). The worst case that remains is polynomial, so there is a **budget per menu**: each matcher step and each folded character spends from a balance of 2 000 000 + 8 000 per selected item, shared among all the entries of that menu; each item's name (and MIMEs) is folded **once** per entry, not once per pattern. When the balance is exhausted, the entry is **hidden** (fail closed) and `plan()` warns; **after the overrun the other entries with a filter are hidden immediately**, without compiling, walking the selection or folding names (constant cost: the `exclude` loop also exits on the spot). Patterns are compiled once and kept (per-thread cache). Filters appear in the confirmation. | `aCatastrophicGlobFinishesInMilliseconds` (names of 24 to 60 000 characters), `globLimitsAreEnforced`, `globSemanticsAreUnchanged`, `manyItemsTimesManyPatternsStaysFast` (20 000 items × 65 patterns), `hostileGlobFiltersAgainstManyLongNamesFinishInMilliseconds` (64+64 patterns × 5000 items of 255 characters), `afterTheBudgetIsSpentTheExcludeLoopsLeaveImmediately` (400 `exclude`-only filters after the overrun, 5000 names of 255 characters: < 100 ms; before 33 s), `aPatternOverTheNewLimitIsRefusedButMimeTypesStillFit` |
| 6 | Every right click built context (MIME) for **all** the files | `changesMenu()`: with the factory configuration nothing is built; the MIME is only queried if some filter asks for it (`filtersByMime`) and each type is expanded **once per menu**; above **5000** items the custom entries (which depend on each file) are left out of that selection and the default items follow the configured order. | `theFactoryConfigurationBuildsNoContextAtAll` (real right click), `aHugeSelectionDoesNotFreezeTheMenu` (50 000 files) |
| 7 | `context-menu.json` readable/writable by others | 0600 (file, `.bak`, `.corrupt`), folders created at 0700. An older, more open file (0664) is tightened to **0600 on reading** (`load`), and the folder to **0700** when it is group/other-writable (without the sticky bit; a 0755 folder is not touched: nobody but the owner writes to it). A file of another user (**also for the administrator**: owner ≠ effective uid), a **symbolic link** (also a dangling one), a pipe/device/folder in place of the file, or one that could not be tightened and is writable by others, is **refused** with a warning and the default menu stays in use. The file is opened **only once** with `O_NOFOLLOW\|O_NONBLOCK` and owner, type, size, `fchmod` and the read use that same descriptor (no window between checking and reading; a pipe does not hang the interface). Apply also refuses to write "through" a link and does not wait on a pipe; the editor's backup copy and fingerprint read through the same safe path. Residues: the content of a 0664 written by the group *before* the tightening is tightened and **accepted** (it only holds from now on); the folder is checked by path and only the immediate one; the write (`QSaveFile`) is by path, so whoever writes to the folder (already 0700/refused) can still swap the file between the `lstat` and the write. | `theFileIsPrivateWhateverTheUmask` (umask 022, 002, 000), `aWiderExistingFileIsTightenedOnTheNextSave`, `aWideExistingFileAndFolderAreTightenedWhenLoaded` (0664 + folder 0775), `aLinkAsTheStoredFileIsRefusedAndItsTargetIsLeftAlone`, `aPipeAsTheStoredFileDoesNotBlockTheGui`, `aFileOfAnotherOwnerIsRefusedEvenForRoot` (as root of a user namespace) |
| 8 | "Custom only" + **Replace** lost the dividers; an entry after a divider appeared before it | `importInto(Replace)` of a document **without layout** (no default item nor factory divider) starts from the factory arrangement; a full document in which the user **removed** dividers stays without them. `plan()`: in factory order mode the factory divider advances the cursor, so the entry the user put **after** it appears after it. Preview and real menu use the same `plan()`. | `onlyCustomExportThenReplaceKeepsEveryFactoryDivider` (the 7 dividers of the item menu and the 5 of the background), `aDividerTheUserRemovedStaysRemovedOnAFullImport`, `aCustomEntryAfterADividerShowsUpAfterIt` (includes the real `QMenu`) |
| 9 | `$` matches before a trailing `\n` | `\A…\z` in id, factory separator, icon, MIME and display. | `idsAndIconsWithATrailingNewlineAreRefused` |
| 10 | An editor opened before the modal dialog was blocked when the Options reopened | `showFor` reparents (transient window) the existing editor to the current modal dialog (hides, swaps the transient parent, shows) and brings it back to the front when the dialog closes. | `anEditorOpenedBeforeTheModalDialogIsReparentedWhenTheDialogReopens` (real clicks), `openedFromAModalDialogItIsNotBlockedAndOutlivesIt` |
| 11 | Bad backup and concurrent editing | Only a valid file becomes `.bak`; the invalid one goes to `.corrupt`; a failure to copy **fails the Apply** (nothing is written). The editor keeps the file's **fingerprint** (SHA-256 of the content) on open/apply and, if it changed on Apply, asks: **Reload** (discards the edits), **Overwrite** or **Cancel**. The configuration shown and the fingerprint come from the **same read** (`ExplorerMenuStore::snapshot()`), and after writing the fingerprint of the written bytes holds: an external write between two reads is no longer recorded as already seen. | `aCorruptFileNeverReplacesAGoodBackup`, `aFailedBackupFailsTheSaveAndLeavesTheFileAlone`, `theFingerprintSeesAnotherWriter`, `aFileChangedBehindTheEditorIsNotOverwrittenSilently`, `theEditorShowsTheFileItFingerprinted` (content swapped with the same size and the same mtime: the cache does not notice, the fingerprint does) |
| 12 | `xfce4-terminal`/`mate-terminal`/`terminator`/`lxterminal` and `-e` with text | `-x` + argv for the first three; lxterminal refused with a message. | `everyKnownEmulatorReceivesAFormItUnderstands` (proof emulators that imitate the real `-e`/`-x`) |
| 13 | "Wait": open stdin, unbounded output, leaked `QProcess` | stdin = `/dev/null`; only the **tail** (16 KiB) of the output is kept; the process is deleted on finish or on a start failure. | `aWaitingCommandSeesEndOfInputAndIsReported`, `aNoisyWaitingCommandDoesNotGrowTheMemoryOfTheApplication` (64 MB of output, RSS) |
| 14 | A validation error discarded the **whole** file (relative program from an old version, label equal to a default item, glob too large…) | Reading the application's own file is **tolerant per entry** (`parseJson(json, lenient=true)`): the invalid entry (or the submenu, or just the child) is left **disabled** (it stays in the list for the user to fix in the editor) and the editor's banner says which entry and why; the rest of the file and the default items stay. They still refuse the whole file: invalid JSON, wrong structure, future version, too many entries. The **import** remains all-or-nothing (the user is looking at the result). Apply with an invalid entry is still refused until it is fixed or removed. | `oneInvalidEntryDoesNotDiscardTheWholeFile` (`./x.sh`, label "Abrir" (Open), invalid child of a submenu), `aFileThatIsNotStructurallyValidIsStillRefusedWhole` |

**Known residues.** Common non-ASCII spaces (NBSP, U+3000) and letters of other alphabets remain allowed and are only **highlighted** in the confirmation. The interpreter
heuristic is a mitigation and does not cover everything (`sed`'s `e`, `make`, user scripts…): that is why the confirmation shows the whole command and requires the "Entendo…" checkbox. The
application never executes anything on load/import; whoever triggers an imported entry remains responsible for it.

## Decisions and known limits

* Default items only at the root and with no "hide": that was the reading of the request ("cannot be deleted, only rearranged"). Hiding a default
  item would require a decision from the user and is left out.
* Two menus per surface share **one** tree (classic and modern); `contexts` filters only the custom entries. In the modern one the action
  bar is not reorderable.
* The side bar menu (folder tree) and the desktop one (nonexistent in this build) are not customizable.
* The "custom only" export does not keep **where** each entry sat relative to the defaults: on merge, they go to the end of the root. With **Replace**, a file with no
  default item nor factory divider (the "custom only" export) starts from the factory arrangement (with its dividers) and puts the entries after it.
* Non-UTF-8 file names are refused by the commands (a Qt limit, see above).
* No translation: the new texts are in pt-BR (the application's source language), like the other Options dialogs.
* Side adjustment in `explorerfolderoptions.cpp` (the General tab has a fixed height): the label "Limpar arquivos e buscas recentes do
  aplicativo" (Clear the application's recent files and searches) lost "do aplicativo" (now in the button's tooltip) to free a row for the `Personalizar…` button, stacked above
  `Restaurar Padrões` (Restore Defaults). The w5-small branch also touches that tab: resolve the space together at integration.

## Tests

`tests/ctxmenucfg/` (CTest `menu-config-model`, `menu-config-security`, `menu-config-engine`, `menu-config-editor`, `menu-config-editor-dpr15/dpr2`,
`menu-config-commands`: a battery of real processes whose recorder compares argv byte for byte, the working folder and the environment — hostile
names through the real right click, 1/2/1000/5000/20 000 items, non-local items, filters with a three-level submenu, program problems, waiting,
output floods, standard input, terminal, shell, the editor's commands run by a second process of the same profile, export/import and hostile
imports) and the case
`menuEditor` of `tests/textfit` (matrix DPR 1/1.5/2 × font 100/120/150 %, light/dark, 7 languages; includes the editor with command/shell/background
and the import dialog).

## Evidence

Verification (double build, private `HOME/XDG/TMPDIR` environment, offscreen, invalid DBus bus, libfm overlay from p6-integration):

* CTest on both icon sets (`EXPLORER_ICON_THEME=clean` and Fluent-only): `menu-config-model` (50), `menu-config-engine` (18),
  `menu-config-editor` (28, + DPR 1.5 and 2 variants), `menu-config-integration` (9, MainWindow + real libfm menus),
  `explorer-ctxmenu*`, `explorer-folder-options`, `textfit-dpr{1,1.5,2}-font{1,1.2,1.5}` (includes `menuEditor`), `explorer-computer*`,
  `explorer-props*`, `explorer-windowshape*`, `explorer-navmenu*`, `explorer-p8int*`, `bars-*`.
* Mutation: removing the line that reinserts a default in `normalize()` makes 5 `tst_menuconfig` tests fail.
* Captures in the real application (own Xephyr, private HOME/XDG/DBus, fixture and seeded configuration, light and dark): the file's classic menu
  with "Registrar nome (imagens)" (Register name (images)) and the "Ferramentas" (Tools) submenu open in the same style; Folder Options ▸ General with "Personalizar…" (the row was on that tab then; it is on View since 0.2.4); the editor window
  (properties of a command, preview, dark); the import dialog with the warning, the command list (the shell one in red) and
  "Import" disabled until the checkbox is ticked. Finding in the capture: the editor, opened from inside the Options (modal), stayed blocked behind them;
  it is now a child window of the dialog while it exists and becomes independent when it closes (test
  `openedFromAModalDialogItIsNotBlockedAndOutlivesIt`).
* **Integration (wave 5, `phase8/w5-int`)**: the "child window" was a QObject child of the dialog and **brought the application down when closing the Options with
  the editor open** (the editor inherited the dialog's stylesheet proxy, whose base style the dialog erased; SIGSEGV in
  `QWidget::isActiveWindow` on the first event after OK; reproduced in the real application in Xephyr). The editor is now a **transient** top-level window
  of the Options (`QWindow::setTransientParent`: exempt from the modal window's blocking, without inheriting the style/stylesheet or depending on the
  dialog's lifecycle) and goes back to the front when the dialog closes. The same holds for Preferences, which the menu opens without modality: a window
  manager keeps a dialog without an owner above every plain window of the application, so the editor is transient for it too, when opened and when asked for again. Tests: `generalPageKeepsEveryControlWhole_andCustomizeOpensTheMenuEditor`
  (real Options button ▸ editor, real click, OK, the editor survives) and `openedFromAModalDialogItIsNotBlockedAndOutlivesIt`.
