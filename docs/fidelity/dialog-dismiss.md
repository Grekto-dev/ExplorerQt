# Clicking outside a dialog: which ones close and why (w31-fd, application chooser)

Author: Grekto. User request: "when the dialog for choosing the default application opens (or any other dialog that does not open a standalone window),
clicking outside it must close it".
Code: `pcmanfm/explorerframeddialog.{h,cpp}` (`setCloseOnDeactivate`, `OutsideClickFilter`), `pcmanfm/explorerchooser.cpp` (`ExplorerChooser::choose`).
Tests: `tests/test_chooser_dismiss_xephyr.py` + `tests/dialogs/chooser_dismiss_probe.cpp` (CTest `chooser-dismiss-xephyr`, XTEST in a private Xephyr,
skipped without `DISPLAY`) and the `chooser*` / `choose*` slots of `tests/dialogs/tst_dialogs.cpp` (real mouse through the `QWindow`, DPR 1).

## 1. Root cause (measured)

The chooser used to be opened with `QDialog::exec()`, that is, **application-modal**. Qt discards the mouse event of a window blocked by a modal
**before** any event filter, activation or the window itself sees it (`QGuiApplicationPrivate::processMouseEvent`); since the window does not receive
focus either, **there is never a `WindowDeactivate` or a `MouseButtonPress`**. The "close on focus loss" rule (`setCloseOnDeactivate`) only fired when another
**application** took the focus. The coordinator's hypothesis holds for every window of the app itself and also applies to the parent's title bar.

Evidence 1 (spy filter on the probe's `qApp`, `CHD_SPY=1`, XTEST click on the owner window with the modal chooser open): no `MouseButtonPress`
(type 2) on any widget; the only activity is the `WindowDeactivate`/`FocusIn` from opening the chooser.

Evidence 2 (`tests/test_chooser_dismiss_xephyr.py`, private Xephyr + metacity, pointer via XTEST; "before" = commit 611ad27f, "after" = this one):

| click | before | after |
|---|---|---|
| owner window, left / right / middle button | does NOT close | closes |
| owner window title bar | does NOT close | closes |
| another window of the app itself | does NOT close | closes |
| from Properties > Change...: on the Properties window (left and right) | does NOT close | closes |
| ... on the Properties title bar | does NOT close | closes |
| ... on the grandparent window (the one that opened Properties) | does NOT close | closes |
| window of ANOTHER application | closes (already) | closes |
| DESKTOP-type window (what a shell's desktop is) | closes (already: another X client takes the focus) | closes |
| root with no desktop window at all (bare metacity) | does not close | does not close (limit, see §5) |
| inside the chooser (title, row, right/middle buttons) | does not close | does not close |
| link "Escolha um aplicativo no seu PC" (Choose an app on your PC; opens the file chooser) | does not close | does not close; Esc closes only the file chooser, then only the chooser |
| Esc | closes, nothing chosen | closes, nothing chosen |

Before: 12 failures in 14 scenarios; after: 0 (the 2 that remain in the §5 table became a test that documents the limit).

## 2. Fix (the simplest one that can be proven with XTEST)

1. `ExplorerChooser::choose()` no longer uses `exec()`: it shows the chooser **non-modally** (`show()` + a local `QEventLoop` that exits on `finished` and on
   `destroyed`), with the same results and codes (`Result{app, remembered, error}`; closing without choosing = `Choice::None` = null `app`). The chooser
   now lives on the heap behind a `QPointer`: the parent (Properties, a main window) owns it and may be destroyed while it is open
   (before: the stack-allocated `ExplorerAppChooser dlg` would have been destroyed twice).
2. Without the block, the click on the window behind is delivered and **activates** the window behind: the chooser's `WindowDeactivate` closes it (a rule that already existed).
   So as not to depend on the window manager, and so that the click that closes **does not act** on the window behind (an OK in Properties could destroy the
   caller of `choose()` underneath it), `ExplorerFramedDialog` installs, while visible and with `setCloseOnDeactivate(true)`, a filter on `qApp`:
   a **button press** (or double click) on a window of the app that the dialog **does not own** (the `parent` chain does not go through it; no active popup)
   closes it one event-loop turn later (only once) and **consumes the click**. The focus-loss rule remains (another application, Alt+Tab) and the
   exception "an owned window took the focus: still in use" was preserved.
3. Discarded alternative: keep the modal and listen for the click on the blocked window. A filter on `qApp` / `QWindow` never sees it (evidence 1);
   `QEvent::WindowBlocked` only reports that the window was blocked; what remains is a `QAbstractNativeEventFilter` with xcb XInput2 events, which is
   platform-specific, has no offscreen test and is fragile. The non-modal approach works on xcb, offscreen and Wayland.
4. Accepted side effect: with the chooser open, the window behind is not blocked (the keyboard stays on the chooser; any click on that window closes the chooser and is consumed).
   Closing the window behind by other means (taskbar) destroys the chooser along with it: `choose()` returns "nothing chosen" (test
   `chooseSurvivesItsParentBeingDestroyedWhileOpen`; the first draft hung because the loop only exited on `finished`).

## 3. Inventory and classification

Criterion. (A) flyout/chooser: a panel without a title bar or without data to lose, whose closing is harmless and whose result of closing is "nothing chosen":
**click outside closes**. (B) the rest: confirmations, errors, progress, forms with data, Properties, menu editor, About, Preferences,
Open/Save: a standalone window with a title bar and X (or closing by mistake costs something); **click outside does NOT close** (Windows does not close them either;
closing a delete/overwrite confirmation, or throwing away a form, by an accidental click is dangerous).

| Dialog (file) | Class | Note |
|---|---|---|
| `ExplorerAppChooser` (`explorerchooser.*`): Open with / Set default | **A** | no title bar or X; the only exception; **applied** |
| `CrumbFlyout` (subfolder list under the chevron, `explorerbreadcrumb.*`) | A (already) | `Qt::Popup`: Qt already closes it on outside click; not a dialog |
| `ExplorerHomeFilterPopup` (`explorerhomefilter.*`) | A (already) | `Qt::Popup`, same |
| `ExplorerMessageBox` (confirmations, errors, warnings; `explorermessagebox.*`) and all the `QMessageBox`es in `launcher`, `explorermenuengine`, `explorerneterrors`, `application`, `mainwindow`, `explorerportalpage`, `explorericontheme` (download consent) | B | user decision (delete, overwrite, rename with extension, network); some are modal for safety |
| `ExplorerConflictDialog`, `ExplorerConflictListDialog` (copy conflict) | B | decision involving data loss |
| `ExplorerTransferDialog` (copy/move/delete progress), `AttrBox` ("Aplicando atributos", i.e. Applying attributes), the `QProgressDialog` of bulk rename | B | progress with cancel; closing is not the action of the click |
| Properties (`explorerproperties.*`), "Permissões para..." (Permissions for...) and "Confirmar Alterações de Atributo" (Confirm Attribute Changes) (`ExplorerFramedDialog` with a title strip) | B | forms; standalone window (Properties is non-modal) |
| `ExplorerMenuEditor`, `ExplorerMenuImportDialog` and "Importação recusada" (Import refused) | B | editor with unsaved data |
| `ExplorerAboutDialog` ("Sobre", i.e. About) | B | window with a title bar and X; no data, but it is a real window |
| `PreferencesDialog`, `ExplorerFolderOptions` ("Opções de Pasta", i.e. Folder Options) | B | forms |
| `ConnectServerDialog`, `BulkRenameDialog`, `DesktopEntryDialog`, `HiddenShortcutsDialog`, `DownloadDialog` (Windows icons) | B | forms / progress |
| `ExplorerFileDialog` (Open / Save / Folder, also `--file-dialog`) | B | standalone window with a title bar and X |
| `NameBalloon` (rename balloon), `DragOverlay`, `FilterBar` | — | not dialogs (embedded widgets / balloons that the editor itself controls) |

**Only the chooser** is class (A) among the dialogs; the two `Qt::Popup`s are already closed by Qt. `setCloseOnDeactivate` is only used by the chooser (and by a test in
`tst_filedialog`), so no other dialog started closing on an outside click.

## 4. Tests and mutations

- Xephyr (`chooser-dismiss-xephyr`, 15 scenarios): see the §1 table.
- QTest with a real mouse (`QTest::mouseClick(QWindow*, ...)`: it goes through event delivery; the widget overloads do not work): owner with the 3 buttons, Properties and
  its owner, margin/shadow, body (3 buttons), popup menu, child window, closed only once with two clicks, destroyed parent, result of a real choice,
  focus loss and child window still existing.
- Justified adjustment of existing tests (none relaxed): `driveModal` (tst_dialogs) and the `tst_fdcallers` poller looked for the chooser through
  `activeModalWidget()`; it is no longer modal, so they now also look for a visible `ExplorerAppChooser` (`dialogToDrive()` / `chooserOnScreen()`).
  `tst_explorer` already looked for it through `topLevelWidgets()`.
- Mutations (each one makes tests fail, restored afterwards):
  - going back to modal (`ApplicationModal`): 2 QTest slots and 9 Xephyr scenarios fail (the same ones as "before" in §1);
  - turning off closing on outside click (filter not installed): 3 QTest slots fail;
  - closing on a click inside/margin (`owns()` false): the margin slot fails;
  - closing when the child window takes the focus (removing the window-chain exception): 2 QTest slots and the file-chooser scenario in Xephyr fail;
  - not consuming the click (filter returns `false`): the slot that counts the clicks received by the window behind fails.

## 5. Known limits

- **Bare root**: under a manager with no desktop window (bare metacity in Xephyr) a click on the desktop area neither changes the focus nor reaches the app: the
  chooser does not close. With a `DESKTOP`-type window (the desktop of a shell that has a background window that accepts focus) the focus changes and it closes
  (tested with a `_NET_WM_WINDOW_TYPE_DESKTOP` window). Catching the click on the root would require raw XInput2 on xcb; not done.
- The click that closes is consumed (a safety decision); a second click acts normally.
