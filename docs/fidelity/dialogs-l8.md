# Batches L8 and L9 — Properties sub-dialogs, "Open with" chooser, attributes and menu editor

Author: Grekto. Code: `pcmanfm/explorerframeddialog.{h,cpp}` (frame), `pcmanfm/explorerchooser.{h,cpp}` (chooser), `pcmanfm/explorerproperties.cpp`
(only the sub-dialogs: «Permissões para…» (Permissions for…), «Confirmar Alterações de Atributo» (Confirm Attribute Changes), «Alterar…» (Change…)), `pcmanfm/launcher.{h,cpp}` (call site),
`pcmanfm/explorermenueditor.{h,cpp}` (import windows). Tests: `tests/dialogs/` (`tst_dialogs`, CTest `dialogs-dpr-{1,1.5,2}` and
`dialogs-textfit-dpr*-font*`; optional `dialogs-x11-{none,compositor}` in a PRIVATE Xephyr, `-DEXPLORER_X11_TESTS=ON`).
Measurements from the VM (Windows 11 pt-BR, 100%, DPI 96) in `.state/p8/w8-ref/M-G/` (RESUMO.md): **MEASURED** = captured there; **INFERRED** = derived/design choice.

## 1. L8-a — the defect: sub-dialogs without a frame

The two sub-dialogs (`Qt::Dialog | Qt::FramelessWindowHint` with nothing drawn) had no title, border, shadow, or way to move the window.
`ExplorerFramedDialog` is the `ExplorerDialogChrome` of the message/transfer boxes inside a ready-made `QDialog`: 8 px corners, 1 px border,
24 px shadow margin with a compositor (opaque mask without one), 30 px title strip with the title and an **X** (`Caption::CloseOnly`), dragging by the
strip (window manager; without one, manual drag — applies to a bare X and to the offscreen platform), `Esc`/X/window manager close request
(Alt+F4) = `reject()`, initial focus on the content, centred over the owner window. `client()` + `setClientSize()`/`fitToLayout()` receive the content.

| item | value | status |
|---|---|---|
| «Permissões para <nome>» (title) | name of the file/folder | MEASURED (M-G §3) |
| body of the Win32 dialog | `#F0F0F0` to the edge, the same in light and dark (the dialog does NOT go dark) | MEASURED (M-G §3/§4) |
| border | 1 px `#ADADAD` (the VM measures `#B2B2B2` top / `#ADADAD` side) | MEASURED |
| title strip | neutral `#F3F3F3` (the VM has Mica tinted by the wallpaper, `#F9F0F1`) | INFERRED |
| content of «Permissões…» | owner/group/others bits of the filesystem (there is no Windows ACL) — only the frame and title follow Windows | design decision |

The parent dialog (Properties) is light even in the dark theme (decision documented in `properties-reference.md`); the classic sub-dialogs are light
too (`classicTheme()` + `classicPalette()`: the palette does NOT propagate to a child window, the style sheet does).

## 2. L8-b — the «Abrir com» (Open with) chooser

**Decision about libfm (without touching the overlay or the 3 patches).** `Fm::FileLauncher::chooseApp()` is `virtual` and the app's `Launcher` already overrode it:
the chooser goes in there (double-click on a file with no associated application). The «Outros aplicativos…» (Other applications…) entry of `Fm::FileMenu` opens the `AppChooserDialog` inside
a **private** slot (`onOpenWithTriggered`): the app already intercepted the *action* (`menu->openWithAction()`, `Launcher::guardFileMenu`, called by the window and
by the view); now it always intercepts it (before, only without the `menu-cached` helper) and opens its own chooser. Properties > Alterar… calls the chooser directly.
What is left of libfm: the «Personalizar» (Customize) of the `Fm::AppChooserComboBox` in libfm's properties window (`Fm::FilePropsDialog`), which the app cannot reach
(guarded since D-02). **Declared gap:** the chooser does not replace that point.

The chooser lists only through GIO (`g_app_info_get_all_for_type`, `g_app_info_get_all`); libmenu-cache (which aborted without `menu-cached`) no longer takes part.

**Applications of unindexed folders.** GIO maps a type to applications through the `mimeinfo.cache` index of each `applications/`
folder (written by `update-desktop-database`). A `.desktop` file put by hand in `~/.local/share/applications` (no index there), or added to a
folder after its index was written, is not returned by `g_app_info_get_all_for_type`; measured with GLib 2.80 and `gio mime text/plain` in a
private HOME: the two hand-made text/plain handlers of the clean-system test are missing from "Registered applications" (even the one
`mimeapps.list` names as the default) and appear as soon as `update-desktop-database` writes the index. The cause is the environment, and
GIO alone does not list them; the app no longer depends on the index: `ExplorerChooser::unindexedAppsForType` reads the `MimeType=` key of the
files of those folders only (missing index, or index older than the folder by more than 1 s), through `g_desktop_app_info_new` (so
`Hidden`/`NoDisplay`/`TryExec` and a missing program are refused as GIO does), and a subtype counts (`g_content_type_is_a`). The chooser's
first page and the «Abrir com» submenu (rows added above the divider of «Outros aplicativos», `Launcher::guardFileMenu`) list them. With
every folder indexed and current the cost is two `stat()` per data folder. Windows lists the programs registered for the type in the same two places
(submenu and first page of "How do you want to open this file?"), as described above; it has no equivalent of the missing index.
Test: `openwith`.
`Launcher::showNoAppMessage` (the English box «No application associated») and `pickApplicationWithoutMenuCache` are gone.

| element | value | status |
|---|---|---|
| window | 448×371 (2 rows + 2 links), no title bar, no X, corners ≈8 px, shadow, centred over the owner | MEASURED |
| title | «Selecione um aplicativo para abrir este .zzz arquivo» (Select an app to open this .zzz file) / «Selecione um aplicativo padrão para arquivos .zzz» (Select a default app for .zzz files) (in Properties) | MEASURED |
| footer | 59 px; buttons 195×32 at x=26 and x=229, y=325: «Sempre» (Always) and «Só uma vez» (Just once) (**disabled** until a row is chosen); in Properties only «Definir padrão» (Set default) on the right | MEASURED |
| list | rows 422×52, 32 px icon at x+14, name at x+56; chosen row with plate + 3×16 accent bar | MEASURED |
| colors | body `#323232`/`#FDFDFD`; footer `#2B2B2B`/`#FCFCFC`; border `#3B3B3B`/`#AEAEAE`; plate `#3B3B3B`/`#F7F7F7`; bar `#4CC2FF`/`#0067C0`; link `#99EBFF`/`#003E92`; button `#373737`/`#3F3F3F` and `#FEFEFE`/`#EDEDED` | MEASURED |
| **Esc** closes without opening anything; **losing focus closes** (any background operation dismisses it) | `setCloseOnDeactivate`; a child window of it (error box, file chooser) does not count as a loss | MEASURED (behavior) |
| «Sempre» button enabled | accent background (`#4CC2FF` black text / `#0067C0` white text) | INFERRED (the VM only shows it disabled) |
| hover/pressed, keyboard focus, double-click/Enter on the row = «Só uma vez» | — | INFERRED |
| more than 2 applications | the window grows 52 px per row up to 5 visible rows, then scrolls | INFERRED (M-G §5: not measured) |
| links | «Mostrar mais aplicativos» (Show more apps) (lists all installed ones) in place of «Procurar aplicativos na Microsoft Store» (Look for an app in the Microsoft Store); «Escolha um aplicativo no seu PC» (Choose an app on your PC) (executable) | declared substitution (there is no Store) |
| text «Sempre usar este aplicativo para abrir arquivos .ext» (Always use this app to open .ext files) | **not used**: the VM measures the buttons «Sempre»/«Só uma vez» without a checkbox | the measurement wins over the request |
| drag | Windows has no bar or drag; here the body (outside controls) drags the window | declared deviation |

«Sempre» writes `g_app_info_set_as_default_for_type` (and opens); «Só uma vez» does **not** change any association (libfm's `AppChooserDialog` wrote
`set_as_last_used_for_type`).

## 3. L8-c — «Confirmar Alterações de Atributo»

Win32 dialog (light in both themes), 388×247 measured (width/height grow when the app font is wider than Segoe UI: the 388 width only holds
when «Aplicar as alterações a esta pasta, subpastas e arquivos» (Apply changes to this folder, subfolders and files) fits). Exact texts from M-G §4; the lines «definir como somente leitura» (set as read-only) / «remover definição
somente leitura» (remove read-only setting) depend on the attribute (hence `Prompts::recursiveChoice` takes `bool makeReadOnly`). Default radio = «…a esta pasta, subpastas e arquivos»
(MEASURED); **OK** is the default button and has focus; Esc/X/Cancelar return 0 and nothing is changed.

Declared deviations: (1) Windows **disables** «apenas a esta pasta» (only this folder) when the folder has content; here it stays enabled, since changing only the folder (chmod) is a
valid operation on the filesystem. (2) On Windows **Cancelar also closes Properties**; here it closes only the confirmation and Properties stays open
(nothing was applied: safer).

Update w17a (M8): the «…subpastas e arquivos» choice no longer runs on the GUI thread: cancellable worker with a progress box and report, not following symbolic
links nor crossing mount points — see `docs/fidelity/properties-attributes-job.md`.

## 4. L9 — the context menu editor family

* The editor's boxes (restore default, export, file conflict) are `QMessageBox`: they are already dressed by the L1 engine (`ExplorerMessageBoxFilter`, Win32
  profile = light also in the dark theme, MEASURED in M-A). The test `menuEditorBoxesAreDressedAndLegible` proves the three are dressed and legible (>= 4.5:1 in pixels)
  with the editor's style sheet cascading.
* «Importar menu de contexto» (Import context menu) (`ExplorerMenuImportDialog`) and «Importação recusada» (Import refused) become `ExplorerFramedDialog`: title, X, drag, shadow, corners; the body is the
  editor background (`#202020`/`#F3F3F3`) and they inherit the editor's style sheet (text colors declared there). Width 780 (620 for the refusal), height by the layout, capped at 90%
  of the screen (the lists shrink down to the minimum height).
* **Security intact** (tested: `importReviewWindowIsFramedAndKeepsItsSecurityRules`): the panel shows **each command in full** (including an argument of 900+
  characters), `[SHELL]`/`[LINHA LONGA]` (long line)/`[NÃO ASCII]` (non-ASCII) in the list, «Entendo que estes comandos…» (I understand that these commands…) disables «Importar» until it is checked, «Cancelar» is the default, Esc/X/Alt+F4
  cancel without changing anything, and **no command is executed** (a command that would create a marker file does not create it, not even after importing).
* No Windows equivalent: all INFERRED (editor colors + L1 engine frame).

## 5. Verification

`tst_dialogs` (28 entries with the data ones, DPR 1/1.5/2): frame/drag/close/focus; Permissions, Alterar… and the confirmation **opened by the real Properties window**; chooser
measurements (448×371, buttons, rows, per-pixel colors, accent bar); keyboard, Esc, double-click, loss of focus, «Sempre» × «Só uma vez» against the real GIO;
legibility (>= 4.5:1) in pixels in both themes with the real `explorerStyleSheet` on the owner; `textFitMatrix` (`tests/textfit` auditor) across DPR × font 100/120/150%.
RED (run before delivery, with the base's `explorerproperties.*`/`launcher.*`): `permissionsSubdialogIsFramed`, `permissionsSubdialogMovesAndClosesEveryWay`,
`alterarOpensTheWindows11Chooser` and `attributesDialogHasTheMeasuredTextsAndFrame` fail («sub-dialog is a QDialog, not an ExplorerFramedDialog…»).
Existing tests adjusted because the old behavior is gone: `tst_explorer` (the «No application associated» box → the chooser opens and Esc chooses nothing; «Outros
aplicativos» opens the app's chooser), `tst_i18n` (without `showNoAppMessage`), `tst_explorerproperties`/`tst_textfit` (signature of `recursiveChoice`).
X11 (private Xephyr, metacity without compositor and muffin with): 32 bits + `_GTK_FRAME_EXTENTS` 24 px under a compositor, 24 bits opaque without; transient for the owner; no window
manager frame; drag (strip / chooser body), Esc, X, Alt+F4, and the chooser closes when another application receives focus.

## 6. Real remaining differences (by eye) and gaps

1. **Font**: Selawik (and Noto Sans in Xephyr), not Segoe UI: text 7–10% wider; the chooser title breaks «…abrir este / .zzz arquivo» (the VM: «…este .zzz / arquivo») and,
   with the VM's 14 pt font, the window would grow up to 6 px (the body uses 18 px to keep 371).
2. Title strip of the Win32 dialogs: neutral `#F3F3F3` (the VM is tinted Mica).
3. Chooser icons: those of the system theme (the VM shows Windows icons).
4. The «Personalizar» of `Fm::AppChooserComboBox` (libfm properties) remains libfm's (guarded, unreachable by the app).
5. Recursive «Aplicar»/«OK» on folders: the app does not disable the «apenas esta pasta» option nor close Properties on Cancel (see §3).
6. Hover/pressed of the chooser buttons, opening animation (fade ≈ 0.3 s) and the per-type chooser (.txt with more applications): NOT measured (M-G §5).

## Wave 13 — «Sempre» / «Definir padrão» and the real type (review M6)

The chooser writes the whole MIME TYPE of the first file (`g_app_info_set_as_default_for_type`; `mimeapps.list` has no glob). For a generic type
(`application/octet-stream`, `inode/*`) that would change the application of ALL unknown files: `ExplorerChooser::choose` does not write in those cases, the button
(«Sempre» or «Definir padrão») is disabled with the reason in the tooltip (`setAssociationNote(tip, locked=true)`), Enter/double-click do not bypass it and only
«Só uma vez» opens. For a specific type the title of «Definir padrão» says «arquivos do tipo <type description>» (files of type <type description>) (not «arquivos .txt») and «Sempre» gets the tooltip
«Vale para todos os arquivos do tipo <description>» (Applies to all files of type <description>). Gap: in «Propriedades > Alterar…» of a file of a generic type the only button is disabled (there is no way to
associate an extension without creating a MIME type of our own).
