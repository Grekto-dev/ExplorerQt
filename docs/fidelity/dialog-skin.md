# Windows 11 frame and controls for generic windows — `ExplorerDialogSkin` (Wave 8, batch L5)

> **Wave 19:** no dialog is "always light" anymore (Preferences, Connect to server and Create launcher follow the app, live); Folder Options, Properties and the
> sub-dialogs do too. The "always light" rows on this page are the state from BEFORE; the current state and the full inventory are in `dialog-theme-audit.md`.

Author: Grekto. Code: `pcmanfm/explorerdialogskin.{h,cpp}` (filter), `pcmanfm/explorerdialogchrome.{h,cpp}` (frame, reused from L1).
Tests: `tests/dialogskin/` (`tst_dialogskin`, 12 CTest entries: `dialogskin-dpr-{1,1.5,2}` and `dialogskin-textfit-dpr*-font*`).
Windows measurements: `.state/p8/w8-ref/M-E/RESUMO.md` (Notepad: Open / Save as / Confirm Save As / save warning; winver; Map network drive, Add a network location and Create Shortcut wizards). Inventory: `docs/fidelity/dialogs-inventory.md` §3 and §6 (L5).
Status convention (the same as `message-boxes.md`): **MEASURED** · **INFERRED** · **NOT MEASURED**.

## 1. What it does

An opt-in application filter (the same path as L1's `ExplorerMessageBoxFilter`) that, when it **polishes** a `QDialog`:

1. replaces the window manager frame with the Windows 11 one (`ExplorerDialogChrome`, `Dialog` mode, `CloseOnly` caption: corners with radius 8, 1 px border, 30 px title strip with the title and only the X, 24 px shadow when there is a compositor, rounded mask without a compositor). The frame is drawn by a **child widget** (`explorerDialogUnderlay`) lowered beneath the content: no `paintEvent` of the dialog (or of subclasses) is touched;
2. puts the dialog's own layout inside the frame (`setContentsMargins`), keeps the dialog **resizable if it was** (dragging by the edges via `startSystemResize`, resize cursors, a 6 px zone outside / 5 px inside the border) and **fixed if it was fixed** (the fixed size grows by what the frame occupies);
3. draws the Windows button strip (`#F0F0F0` under a line, same as the body in dark) under the `QDialogButtonBox` that sits at the bottom;
4. declares an **explicit palette and a controls stylesheet on the dialog's OWN sheet** (buttons, fields, combo boxes, spin boxes, lists/trees/tables and headers, tabs, groups, checkboxes and radio buttons with a mark drawn in SVG, thin scroll bars, progress bar, menus and tooltips inside the dialog). **The lesson from L1:** the main window's sheet (`explorerStyleSheet`) has `QWidget { color: ... }` (almost white in the dark theme) and cascades down to every child dialog, beating the `palette`; the widget's own sheet beats the inherited one, which is why every color is declared there (including `QMenu`/`QToolTip`, which inherit the same cascade);
5. changes nothing for the caller: modality, owner (`parent`), Tab order, initial focus, Esc / Alt+F4 / X and return codes belong to the dialog.

Hook-up: **one line** in `Application::Application` (`ExplorerDialogSkin::install(this)`, next to `ExplorerMessageBoxFilter::install`). `EXPLORER_DIALOG_SKIN=0` turns it off (`=1` forces it on); `ExplorerDialogSkin::setEnabled()` is ignored while the variable exists. Diagnostics: `EXPLORER_DIALOG_CHROME=plain|mask|translucent`, `EXPLORER_DIALOG_SHADOW=0|1` (the same names as the engine, with the `EXPLORER_DIALOG` prefix).

## 2. Dressed and undressed windows

| window | class / origin | dressed? | theme | note |
|---|---|---|---|---|
| About | `ExplorerFramedDialog` (`ExplorerAboutDialog`, `MainWindow::on_actionAbout_triggered`) | yes | follows the app | winver is light even in dark (MEASURED), but a rich-text link reads the color from the **application's** palette (`QTextHtmlParser`): a light dialog in a dark app would be unreadable (1.8:1, caught by the test). Decision: follows the app. winver size (460×423, logo) **not reproduced** |
| Preferences | `PCManFM::PreferencesDialog` | yes | ~~always light~~ **follows the app (w19)** | was: mirrored Folder Options (classic, light even in dark) |
| Connect to server | `PCManFM::ConnectServerDialog` | yes | ~~always light~~ **follows the app (w19)** | equivalent of the "Mapear Unidade de Rede" (Map Network Drive) wizard (light in both themes, MEASURED). The wizard (blue header `#003399`, pages, Finish) is **not** reproduced: the app has a single screen |
| Create launcher | `PCManFM::DesktopEntryDialog` | yes | ~~always light~~ **follows the app (w19)** | equivalent of "Criar Atalho" (Create Shortcut) (MEASURED light); no wizard |
| Bulk rename | `PCManFM::BulkRenameDialog` | yes | follows the app | no Windows equivalent |
| QProgressDialog (Renomeando arquivos…, Renaming files…) | `bulkrename.cpp` ×3 | yes | follows the app | positions label/bar/button by hand against the whole rectangle: a queued readjustment (`relayoutProgress`) puts them back inside the frame and follows `setLabelText`/resizing. Without a title, the strip shows the application name |
| Hidden shortcuts | `HiddenShortcutsDialog` (`shortcuts.ui`) | yes | follows the app | |
| Edit bookmarks / Search files | `Fm::EditBookmarksDialog`, `Fm::FileSearchDialog` (libfm) | yes (any `QDialog`) | follows the app | no Windows equivalent |
| Open / Save as / Select folder | `QFileDialog` | yes, **if the app uses the widget one** | follows the app (dark MEASURED) | size 706×473, buttons 86×24, list `#191919` / header `#333333` / footer `#383838` in dark (M-E). The native Portal/GTK file dialog is **not** touched (§4) |
| Select color / font | `QColorDialog`, `QFontDialog` | yes, if widget-based | follows the app | Notepad 11 has no font dialog (expander in Settings): no reference |
| QInputDialog | Qt / libfm | yes | follows the app | |
| QMessageBox | — | **no** (L1 already dresses it) | — | `notDressedReason`: "a QMessageBox" |
| transfer, conflict, compare, error | `ExplorerTransferDialog`, `ExplorerConflictDialog`… | **no** (own frame) | — | `FramelessWindowHint` already in the constructor |
| Properties, menu editor | `ExplorerProperties`, `ExplorerMenuEditor` | **no** (own frame) | follows the app (w19) | same. The "Open with" and "Permissions" sub-dialogs have the frame from batch **L8**. **Folder Options** (w19) no longer has its own frame: it is dressed by this skin |
| Notepad's 318×187 save warning | — | n/a | — | the app has neither an editor nor this warning (MEASURED, no caller) |
| "Confirmar Salvar como" (Confirm Save As) | `QFileDialog`'s internal `QMessageBox` | already dressed by L1 | — | Qt's text "já existe / Deseja substituí-lo?" (already exists / Do you want to replace it?) (Qt catalog) matches Windows'; the **title** is the dialog's ("Salvar como", Save as), not "Confirmar Salvar como", and Esc follows the app policy (Esc = No), not the measured one (Esc does not close): gap |

Out of scope (`notDressedReason`): `QMessageBox`; an already frameless window; `WA_DontShowOnScreen` (the `QFileDialog` shown by the platform); `QFileDialog`/`QColorDialog`/`QFontDialog` that the platform would show natively (§4); a window that is not `Qt::Dialog` (popup, tool); a `QDialog` without a layout (except `QProgressDialog`); the `explorerNativeDialog` property.

## 3. Safety and usability

- **Closing**: the X (32×30 target), Esc and Alt+F4 close as before (Esc and the window manager's request belong to `QDialog`; the X calls `close()`, which goes through `closeEvent`/`reject`). Test `escapeAltF4AndTheXCloseEveryDressedDialog` goes through the 15 dialogs of the test, including a spontaneous Alt+F4 (`QWindow::close()`).
- **Focus and Tab**: no focusable widget is added (the X and the layer take no focus). Test `tabOrderAndInitialFocusAreTheOriginals`: a 15-step chain identical to the one of the dialog without the filter, in 14 dialogs.
- **Modality and owner** preserved (`setWindowFlags` keeps `parent` and modality; the test checks `activeModalWidget`, `transientParent`, `exec()` and the codes).
- **Resizable**: what was resizable remains so; what was `setFixedSize` remains fixed (plus the frame); the `QSizeGrip` (which would fall in the shadow margin) is turned off: the edges resize.
- **Native file dialog**: `platformMayShowNatively` reproduces Qt's `canBeNativeDialog()` (exact class, no `DontUseNativeDialog`, no `AA_DontUseNativeDialogs`, `QPlatformTheme::usePlatformNativeDialog`). The `QFileDialog` is already **polished from the constructor**, so the decision cannot wait for `show`. Without a native theme (offscreen, plain xcb) the widget dialog is what the user sees and it is dressed. **Not verified with a real Portal/GTK** (no graphical session allowed): only the decision branch and `WA_DontShowOnScreen`.
- **Native window**: as in L1, a window created without `WA_TranslucentBackground` keeps the 24-bit visual: the attribute goes in before the flags and the still-hidden window is destroyed so that `show()` recreates it in ARGB.
- **`QFileDialog` date column**: Qt's detail list elides the date ("26 Nov …1:00:49"; a defect of Qt itself, also without the filter, caught by the text-fit audit). The filter widens the columns to the content and the Name column yields before a scroll bar appears.

## 4. M-E measurements applied × not applied

| item | value | status | in the code |
|---|---|---|---|
| Open / Save as: frame | 706×473 | MEASURED | `Skin::dress` (`QFileDialog` only) |
| Open/Save/Cancel buttons | 86×24 | MEASURED | `min-width/max-width:60px` (+ padding and border = 86), height = text + 3 px padding + border (24 at 100 %) |
| dark: list / header / fields+footer | `#191919` / `#333333` / `#383838` | MEASURED | extra `QFileDialog` sheet |
| light: list / footer | `#FFFFFF` / `#F0F0F0` (fields `#F9F9F9`) | MEASURED | theme body and footer; the `#F9F9F9` fields strip becomes `#F0F0F0` (a single strip): INFERRED |
| address bar, command bar (Organize / New folder), Windows navigation pane | — | **NOT reproduced** | Qt's `QFileDialog` has its own "Look in"/toolbar/sidebar |
| common buttons (other dialogs) | 75×23, gap 8–9 | MEASURED (M-A, `Win32`) | `QDialogButtonBox QPushButton { min-width:49px }` (QSS `min-width` is the CONTENT box: 49 + 2×12 padding + 2 border = 75); height = text + 2 px padding + border (23 at 100 %; no `min-height`, which becomes the widget's real minimum and squeezes the text at 150 %) |
| default button | border `#0078D4` (dark: white) | MEASURED (M-A/M-B) | `QPushButton:default`; the dotted focus rectangle is **not** drawn (QSS has none) |
| body / title strip / border / radius | `ExplorerDialogTheme` tokens | MEASURED (light) / neutrals INFERRED (strip `#F3F3F3`/`#202020`, as in L1) | `ExplorerDialogChrome` |
| text fields (border `#7A7A7A`, focus `#0078D4`; dark `#9B9B9B`/`#60CDFF`, background `#1F1F1F`) | — | INFERRED (Windows 11 classic controls) | `sheetOf()` |
| list selection (`#CCE8FF`/black; dark `#1B5E96`/white), tabs, groups, progress bar, scroll bars | — | INFERRED | `sheetOf()` |
| hover / pressed / disabled | — | INFERRED (as in L1) | |
| font | the application's (Selawik 9 pt) | — | unchanged |
| wizards (blue header, `#F0F0F0` footer with Next/Finish 80×21, icon in the title), "Adicionar local de rede" (Add a network location), "Procurar Pasta" (Browse for Folder) | M-E §5 | MEASURED, **not reproduced** | the app has no wizards; the equivalent windows only get a light frame and buttons |
| 318×187 save warning (XAML ContentDialog: radius 8, buttons 91/89/80, accent `#0067C0`/`#4CC2FF`) | M-E §3 | MEASURED, **no caller** | — |
| winver 460×423 | M-E §4 | MEASURED, **not reproduced** | the app's "About" has its own content and tabs |

## 5. Preferences × Folder Options (assessment only)

Folder Options (`ExplorerFolderOptions`, 3 tabs General / View / Search) is the measured Windows equivalent; **Preferences** (`PreferencesDialog`, inherited from upstream, pages listed by how it looks, how it behaves and the system around it: User Interface, Display, Thumbnail, Language, Behavior, Folders, Libraries, Volume, Other apps, Advanced) is reached by: the "Preferences" action (`MainWindow::on_actionPreferences_triggered`, legacy menu of the hidden menu bar), the command line `--show-pref[=page]` and the "terminal emulator not set" warning (opens on the Advanced page). Overlap of keys: `PreferencesDialog::syncFolderOptions` exists precisely because the **two windows edit the same keys** (Folder Options calls it when applying, `explorerfolderoptions.cpp:612`), and both write `Settings`. Pages that were **not compared key by key** with Folder Options (not verified here): Thumbnails, Volume and Advanced seem to have no equivalent there; Behavior and Display partly overlap (clicks, confirm delete, hidden). **Recommendation** (not implemented: the request was only to document): keep Preferences while these three pages are not migrated; afterwards remove what Behavior/Display duplicate and leave the window as "More options"; meanwhile it only gets the frame and the controls (light, like Folder Options).

## 6. Verification

`tst_dialogskin` (20 cases): frame on a generic `QDialog` (corners, strip, body, border per pixel) and on 14 real dialogs (About, Preferences, Connect, Bulk rename, launcher, Shortcuts, libfm's Edit bookmarks and Search files, QInputDialog, QColorDialog, QFontDialog, QFileDialog open/save, QProgressDialog); Esc / Alt+F4 / X; Tab order and initial focus equal to the original; modal and owner; **legibility measured in pixels (≥ 4.5:1 text, ≥ 3:1 the X) in light and dark app WITH the app's real sheet (`explorerStyleSheet`) on an owner, and without an owner**; "always light" dialogs in a dark app; palette switch with the dialog open; `#F0F0F0` button strip, button ≥ 75×21, default border; resizable × fixed, drag zone and cursors, shadow margin; `QProgressDialog` inside the frame; native dialog and refusals (`QMessageBox`, frameless, `explorerNativeDialog`, no layout); switch (`setEnabled(false)`, `EXPLORER_DIALOG_SKIN=0|1`); text fit (`TextFit::Audit`, DPR 1/1.5/2 × font 100/120/150 %); 1 device-pixel border at 1/1.5/2.
**RED:** with `EXPLORER_DIALOG_SKIN=0` (the original dialog) 14 of the 19 cases then existing failed (the 20th, for `QFileDialog`, came later); with the filter, 20/20 at DPR 1, 1.5 and 2. The tests were written together with the implementation and the RED was measured against the filter turned off (there was no round before the implementation).
Offscreen light/dark captures of each window: `DIALOGSKIN_SHOTS=<dir>` (outside Git); inspected by eye.

## 7. Declared gaps

- No real Portal/GTK/compositor: the native branch was verified only by logic; the shadow and edge dragging (`startSystemResize`) were not exercised on X11 (L1 has `msgbox-x11-*` in a private Xephyr; there is **no** equivalent here, offscreen has no window manager).
- The dotted focus of the Windows default button is not reproduced; focus ring = accent border.
- The Windows wizards (blue header, pages) do not exist in the app; the equivalent windows only have the frame and the light color.
- "Confirmar Salvar como": title and Esc differ from the measured ones (§2).
- Icons of the `QFileDialog` toolbar buttons are Qt's style ones (visible in both themes, but not the Windows ones).
- Preferences × Folder Options: documented only.
