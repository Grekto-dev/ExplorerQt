# Common file dialog (Open / Save as / Select folder) — technical design (w31-fd)

Author: Grekto. Status: **DESIGN, nothing built.** Base: `phase8/int` c8aa05de, branch `phase8/w31-fd`. Reconnaissance done only by reading the code, the cited
primary sources and the system (read-only). Nothing was installed or changed outside this file.
Convention: **VERIFIED** (I read the code/doc/file and cite where) · **INFERRED** (my deduction) · **UNCERTAIN** (I did not verify; stated as coming from memory or left as a question).
The measurement of the real dialog in the VM belongs to ANOTHER agent (`.state/p8/w31-ref/`, still empty when I wrote this): this document does **not** repeat measurements; the existing ones
(M-E, wave 8) are in `.state/p8/w8-ref/M-E/RESUMO.md` and summarized in §2.

---------------------------------------------------------------------------------------------------------------------------------------------

## 1. Inventory of `QFileDialog` calls (VERIFIED by grep in `pcmanfm tests tools scripts`)

| # | where | form | mode | filters / options | in the build? |
|---|---|---|---|---|---|
| 1 | `pcmanfm/explorermenueditor.cpp:1321` (`onExport`) | `getSaveFileName(this, "Exportar menu de contexto", $HOME/menu-de-contexto.json, "Menu de contexto (*.json);;Todos os arquivos (*)")` ("Export context menu"; "Context menu (*.json);;All files (*)") | AnyFile / AcceptSave | 2 filters separated by `;;`; no `selectedFilter`, **no `defaultSuffix`** (a name without `.json` comes back as it came), default options (native allowed) | yes |
| 2 | `explorermenueditor.cpp:1327` (`onImport`) | `getOpenFileName(this, "Importar menu de contexto", $HOME, same filter)` | ExistingFile | same | yes |
| 3 | `pcmanfm/desktopentrydialog.cpp:68` (launcher icon) | `getOpenFileName(this, "Select an icon", iconDir, "Images (*.png *.xpm *.svg *.svgz )")` | ExistingFile | 1 filter (note the space before the `)`: the parser has to tolerate it) | yes |
| 4 | `desktopentrydialog.cpp:91` (command, Application type) | `getOpenFileName(this, "Select an executable file", homeDir)` | ExistingFile | no filter (the dialog adds "Todos os arquivos" (All files)) | yes |
| 5 | `desktopentrydialog.cpp:99` (command, Link type) | `getOpenFileUrl(this, "Select a file", QUrl(homeDir.toString()))` | ExistingFile, **URL** | no `supportedSchemes` (only `file`) | yes |
| 6 | `pcmanfm/explorerchooser.cpp:488` ("Escolha um aplicativo no seu PC" (Choose an app on your PC), inside the "Abrir com" (Open with) chooser) | instance `QFileDialog picker(&dlg, "Escolher um aplicativo", "/usr/bin")`, `ExistingFile`, `DontUseNativeDialog` | ExistingFile | **child** of the `ExplorerAppChooser`, which closes by itself when it loses focus: it walks the `parentWidget()` chain of `QApplication::activeWindow()` (`explorerframeddialog.cpp:118-122`) — the new dialog **must be a widget child** of it, otherwise the chooser disappears | yes |
| 7 | `pcmanfm/desktoppreferencesdialog.cpp:276,320,346` | `Fm::FileDialog` (image, `ThumbnailMode`, size/splitter kept in `Settings`) and 2× `QFileDialog` `Directory`+`ShowDirsOnly` | ExistingFile / Directory | filter built from `QImageReader::supportedImageFormats()` | **no**: `desktoppreferencesdialog.cpp` is not in `pcmanfm/CMakeLists.txt` (dead desktop mode). Migrate only to avoid leaving divergent dead code; no test possible |
| 8 | `pcmanfm/launcher.cpp:28` | only `#include <QFileDialog>` (unused) | — | — | yes: delete the include |
| 9 | tests: `tests/dialogtheme/tst_dialogtheme.cpp:132` (`filedialog` row), `tests/dialogskin/tst_dialogskin.cpp` (228-235, 572, 640-655) | `QFileDialog` with `DontUseNativeDialog` | — | cover the **skin** of `QFileDialog` (706×473, dark sheet, date column, "is it native?" decision) | — |

Conclusions: (i) all the real callers are **local to the app** (Preferences/menus/launcher/chooser); none uses `defaultSuffix`, `confirmOverwrite`, `labelText`, `setNameFilters` with
`HideNameFilterDetails`, multiple files (`getOpenFileNames`) or `getExistingDirectory` **in compiled code** — the full API of §4 is for the future (b)/(c) and for the CLI mode,
not for today's callers. (ii) Today the skin (`pcmanfm/explorerdialogskin.cpp`) **dresses** Qt's `QFileDialog` only when the app uses the widget one
(`platformMayShowNatively`, lines ~291-309, mirrors `canBeNativeDialog()`); with a platform theme that has a native dialog (GTK3/Portal) the user sees the **native** one, which is not touched.
`QFileDialog` is dressed in `Skin::applyLook` (~319-336: buttons 60+26=86 px, dark sheet `#191919/#333333/#383838`), `Skin::eventFilter` case `Show` (~534: `resize(706×473 + margins)`) and
`scheduleFileColumns` (date columns). See `docs/fidelity/dialog-skin.md` §2-§4 (the Windows address bar, command bar and navigation pane are marked "NOT reproduced").

**Important finding:** the libfm-qt pinned in `.deps/src/libfm-qt/src` already ships `Fm::FileDialog` (`filedialog.cpp`, 1469 lines, its own QDialog over `FolderView`/`ProxyFolderModel`) and
`Fm::FileDialogHelper : QPlatformFileDialogHelper` with the C function `createFileDialogHelper()` (`filedialoghelper.cpp:451`), and the headers go into the overlay
(`.state/libfm-overlay-prefix/include/libfm-qt6/{filedialog,filedialoghelper}.h`). Useful as a **logic reference** (`parseNames` with quotes, `suffix()`, `accept()`), not as a base: upstream's own appearance
(`filedialog.ui`), an overwrite warning with `QMessageBox::warning` in English (`tr("%1 already exists.\nDo you want to replace it?")`) and a check by `QFileInfo::exists` followed by accepting
(race window, §6), `QMessageBox::critical(tr("Error"), tr("Please select a file"))`. The app only uses it in the dead code of row 7.

---------------------------------------------------------------------------------------------------------------------------------------------

## 2. What already exists and what is missing

### 2.1 Reusable (real names, VERIFIED unless noted)

| piece | file / class | use in the dialog | caution |
|---|---|---|---|
| Win11 frame (radius 8, 30 px strip, X, shadow) | `ExplorerDialogChrome` (`explorerdialogchrome.h`), dressed by `ExplorerDialogSkin` onto any `QDialog` with a layout; `ExplorerFramedDialog` (fixed size, `followApp`) | **I recommend a plain `QDialog` + skin**: the skin already gives resizing by the edges, live light/dark theme, button strip and the 706×473; `ExplorerFramedDialog` is fixed-size (`setClientSize`) | the skin decides by `qobject_cast<QFileDialog*>` in 4 places (`applyLook`, `dress`, `Show`, `scheduleFileColumns`): replacing it with a property (`explorerFileDialog=true`) is the skin's only hunk |
| Live light/dark theme | `ExplorerDialogTheme::paletteIsDark()`, `ExplorerDialogSkin::styleSheetFor/paletteFor(dark)`, `applyExplorerNavStyle`, `explorerApplyContentTheme(view, dark)` | already follow `ApplicationPaletteChange` | lesson from w19: "sheet first, palette afterwards", one turn later |
| Address bar / breadcrumb | `Fm::PathBar` + `BreadcrumbBehavior`/`CrumbFlyout` layer (`explorerbreadcrumb.h`), `ExplorerAddressIcon` | clickable trail + subfolder flyouts | today assembled by `MainWindow::createPathBar` (mainwindow.cpp ~106-121); **UNCERTAIN** whether `BreadcrumbBehavior` attaches to a `PathBar` outside the `MainWindow` without a hunk (read the construction; it is the 1st task of batch UI-b) |
| Safe breadcrumb I/O | `CrumbIO::{Listing, scan, MountTable, isRemoteMountCached, kDefaultScanLimit=100000}` | **basis of name autocompletion** and of protection against remote mounts (`remote`, `timedOut`, `truncated`) — never list in the GUI thread | already has tests in the main app (INFERRED: `tests/bars`, `tests/nav`) |
| Path editing | `Fm::PathEdit` (libfm) | **only completes SUBFOLDERS** (`pathedit.cpp:35-60`: filters `G_FILE_TYPE_DIRECTORY`, appends `/`) and uses `BlockingQueuedConnection` | fine for the editable address field; **not usable** for "Nome do arquivo" (File name) (needs files + filter) |
| Navigation pane | `setupExplorerNav(Fm::SidePane*, QSplitter*)`, `explorerNavTree`, `kExplorerNavPaneWidth=158`, PlacesModel | Quick access/This PC/Network tree | `explorerstyle_nav.cpp` has 2 `Application*>(qApp)` casts (ok inside the app; **forbidden** for (b)); no mount/eject context menu in the dialog (decision: keep navigation only) |
| File view | `Fm::FolderView` + `ExplorerFolderProxy` (`explorercontent.h`) + `ExplorerContentStyle` + `explorerApplyDetailsOrder` (Name, Date modified, Type, Size) + `explorerApplyContentTheme` | details/list/icons with the already-measured 28 px rows | do **not** reuse `PCManFM::View`/`TabPage` (context menus, DnD, launcher, 8+24 `Application` casts, opens files on the 2nd click): create a minimal `ExplorerFdView : Fm::FolderView`, without outgoing DnD; thumbnails only for the rows on screen, from the dialog's own loader (W70, file-dialog-parts.md section 11) |
| Command bar | `MainWindow` buttons/actions and `explorerchrome.*` (**UNCERTAIN** what of it is reusable: I did not read it) | metrics reference; the dialog has only "Organizar ▾" (Organize), "Nova pasta" (New folder), view mode, panes | build a small one by hand (QToolButton + a `QMenu` already styled by the app) |
| Icons | `ExplorerIcons::icon(name)`, `ExplorerFileIcon` | file/folder/arrow icons of the three themes (Fluent/redrawn/Windows) | use only names that already exist (`tests/icons` sweeps the roles) |
| Dates/sizes/type | `ExplorerDateTime`, `ExplorerDetails::formatSize`, types in `explorercontent.cpp` (`ctr("File folder")`) | columns | — |
| Text fitting | `explorertextfit.h` (`TextFitProvider`, `kTextFitElidableRole`), `ExplorerElidedLabel` | labels/rows elided **with a tooltip identical to the text** (audit rule, font 150 %) | mandatory coverage in `tests/textfit` |
| Hostile text | `PCManFM::explorerSafeText` / `ExplorerSafeText::safeName` | **every** name displayed outside the list (labels, warnings, overwrite title, Name field when filling from the selection) | display as `Qt::PlainText`; see §6 |
| Boxes | `ExplorerMessageBox` (it is not `QMessageBox`) | "Confirmar Salvar como" (Confirm Save As), "file does not exist", name errors | already has a 400 ms shield, safe focus, plain text |
| Child file chooser | `ExplorerAppChooser` closes-on-focus-loss | the dialog must be a widget descendant (row 6 of §1) | regression test |
| i18n | `QCoreApplication::translate("Ctx","literal")` (lupdate only sees literals; w34e), 57 `.ts` in `pcmanfm/translations/` (the request's "54 languages": **check** the exact count before the batch), `tools/i18n/{ts_merge_new,fill_en,en_catalog}.py` | new strings | skill recipe items 31/35 |
| Atomic persistence | `ExplorerFolderViews` (file in the profile, atomic write) | template for remembering the dialog's size/mode/columns | **no** recent files history |

### 2.2 What is missing (none of this exists)

1. **Footer** "Nome do arquivo:" (File name:) (editable combo) + "Tipo:" (Type:) (filter combo) + Open/Save/Select folder and Cancel buttons (86×24, measured), Alt+mnemonics.
2. **Resolution of what the user typed** (absolute/relative path/`~`/variables?, folder → navigate, wildcard → filter, several quoted names, nonexistent name → warning, URL/GIO).
3. **Filters**: parser of `"Texto (*.txt *.md);;Todos (*)"`, `HideNameFilterDetails`, `selectedNameFilter`, application to libfm's proxy (`Fm::ProxyFolderModelFilter`).
4. **Default extension** (`defaultSuffix`) and swapping it when the filter changes (decision pending from the VM).
5. **Overwrite confirmation** (title/buttons/focus/Esc measured: "Confirmar Salvar como", default **No**, Esc does not close — M-E §2) without TOCTOU (§6).
6. **Organizar ▾** (Cut/Copy/Paste? Undo? Select all, Layout, Delete, Rename, Properties — **ask the VM** what exists in the real dialog), **Nova pasta** (creates + renames inline; see `explorerrenameprompts.*` for the rename flow; **UNCERTAIN** whether it works outside the main window), view modes, preview pane (optional, outside phase 1).
7. **Search** from the field in the top-right corner ("Pesquisar em X" (Search X)): phase 1 = **filters the current folder by substring** (like `TabPage`'s filter), no recursive search (cost/privacy: §6).
8. **Autocompletion** of the Name field (files + folders of the current folder, filtered) with a popup in the app's style; **asynchronous** (use `CrumbIO::scan`).
9. **Memory** of size/position/mode/widths (per profile) and of the **last folder per caller** (optional, can be turned off).
10. **CLI mode** `explorerqt --file-dialog ...` (§4.1) and the public API (§3).
11. Test of everything (§5).

---------------------------------------------------------------------------------------------------------------------------------------------

## 3. Proposed API: `ExplorerFileDialog`

Global namespace (like the other `Explorer*`), `pcmanfm/explorerfiledialog.{h,cpp}`. Principle: **replace `QFileDialog::` with `ExplorerFileDialog::` in the callers without touching the arguments.**
Reuses `QFileDialog::Options/Option/FileMode/AcceptMode/DialogLabel` (types only; including `<QFileDialog>` creates no Qt widget).

```cpp
class ExplorerFileDialog : public QDialog {           // plain QDialog, dressed by ExplorerDialogSkin (property explorerFileDialog)
    Q_OBJECT
public:
    using FileMode = QFileDialog::FileMode;          // AnyFile, ExistingFile, ExistingFiles, Directory
    using AcceptMode = QFileDialog::AcceptMode;      // AcceptOpen, AcceptSave
    using Option = QFileDialog::Option; using Options = QFileDialog::Options;
    using DialogLabel = QFileDialog::DialogLabel;    // LookIn, FileName, FileType, Accept, Reject

    explicit ExplorerFileDialog(QWidget* parent = nullptr, const QString& caption = {}, const QString& directory = {}, const QString& filter = {});
    // state (same names as QFileDialog)
    void setFileMode(FileMode); void setAcceptMode(AcceptMode); void setOption(Option, bool = true); void setOptions(Options);
    void setDirectory(const QString&); void setDirectory(const QUrl&); QString directoryPath() const; QUrl directoryUrl() const;
    void selectFile(const QString& nameOrPath); void selectUrl(const QUrl&);
    void setNameFilters(const QStringList&); void setNameFilter(const QString&);     // accepts ";;" in setNameFilter
    void selectNameFilter(const QString&); QString selectedNameFilter() const;
    void setDefaultSuffix(const QString&);            // without the dot ("txt"); Save only; does not duplicate an extension already present
    void setLabelText(DialogLabel, const QString&);   // the caller's text is displayed as PlainText
    void setSupportedSchemes(const QStringList&);     // "file" by default; "sftp","smb"... via GIO (§3.2)
    void setConfirmOverwrite(bool);                   // = !DontConfirmOverwrite
    // result
    QStringList selectedFiles() const; QList<QUrl> selectedUrls() const;   // only read after accepted
    // static: signatures identical to QFileDialog's
    static QString getOpenFileName(QWidget* parent = nullptr, const QString& caption = {}, const QString& dir = {}, const QString& filter = {}, QString* selectedFilter = nullptr, Options = {});
    static QStringList getOpenFileNames(/* same */);
    static QString getSaveFileName(/* same */);
    static QString getExistingDirectory(QWidget* parent = nullptr, const QString& caption = {}, const QString& dir = {}, Options = ShowDirsOnly);
    static QUrl getOpenFileUrl(...); static QList<QUrl> getOpenFileUrls(...); static QUrl getSaveFileUrl(...); static QUrl getExistingDirectoryUrl(...);
Q_SIGNALS: void fileSelected(const QString&); void filesSelected(const QStringList&); void currentChanged(const QString&); void directoryEntered(const QString&); void filterSelected(const QString&);
    // test and CLI hook: without it the static functions call exec()
    static void setScriptForTesting(std::function<void(ExplorerFileDialog&)> script);
};
```

Semantics (reference: the Qt 6 `QFileDialog` docs, read at doc.qt.io/qt-6/qfiledialog.html; VERIFIED what I cite):
- `Options`: `ShowDirsOnly`, `DontResolveSymlinks` (**Qt's default on Unix: resolve** — "if /usr/tmp is a symlink to /var/tmp, the dialog changes to /var/tmp after entering /usr/tmp"; decision: keep Qt's default for the **current folder** and **never** resolve the last component of the chosen file; resolution in a background thread with a deadline), `DontConfirmOverwrite`, `DontUseNativeDialog` (accepted and **ignored**: this dialog is never native; document that `AA_DontUseNativeDialogs` is also irrelevant), `ReadOnly` (no "Nova pasta", no rename/delete), `HideNameFilterDetails` (show "Texto" (Text) instead of "Texto (*.txt *.md)"), `DontUseCustomDirectoryIcons` (always the default folder icon).
- `FileMode`: `ExistingFile` (1 existing file), `ExistingFiles` (≥1), `AnyFile` (Save, or Open of a name that does not exist yet), `Directory` (+`ShowDirsOnly` shows only folders; `getExistingDirectory` uses `ShowDirsOnly` by default).
- Filters: `"Texto (*.txt *.md)"`: label + patterns between the **last** pair of parentheses; patterns separated by space (and by `;`? UNCERTAIN: Qt only accepts space; the VM/Windows uses `;` — accept both), comparison **case-insensitive** (like Qt on files), tolerates a space before `)` (row 3 of §1), a lone `*` = everything, an empty filter = "Todos os arquivos (*)". `selectedFilter` (pointer) receives the **complete original label** of the chosen filter.
- Return on cancellation: `QString()` / empty list / `QUrl()` (same as Qt).
- **Non-local URLs via GIO**: `getOpenFileUrl(..., supportedSchemes)` — only accepts the listed schemes; navigation in `sftp://`, `smb://` etc. through libfm's infrastructure (`Fm::FilePath`/`Fm::Folder`, already used by the main window); `selectedFiles()` with a non-local scheme returns the **gvfs FUSE path** when it exists (`/run/user/<uid>/gvfs/...`, INFERRED) and empty otherwise; a `QString` caller never receives a raw URI. **Decision to be confirmed by the user**: phase 1 supports only `file`; remote ones come in phase 2 (remote listing in the GUI thread is the risk of §6).
- **Modal/owner**: application-modal `exec()` to the `parent`; without a `parent` it uses `activeWindow()`; transient to the owner (X11: `WM_TRANSIENT_FOR`); no file is touched until `accept()`.

### 3.1 Logic core without GUI — `ExplorerFd::` (`pcmanfm/explorerfdcore.{h,cpp}`, QtCore only)

Everything that decides lives here, testable without a display, with a **file-system seam** (`ExplorerFd::Fs` with `stat/lstat/list`) to simulate a folder that hangs, a link, a hostile name, permissions:

```cpp
namespace ExplorerFd {
struct NameFilter { QString label /*complete*/, display /*without details*/; QStringList patterns; };
QList<NameFilter> parseNameFilters(const QStringList& filters /*accepts ";;"*/, bool hideDetails);
bool matches(const NameFilter&, const QString& fileName);               // case-insensitive, only the name (never the path)
QStringList splitTypedNames(const QString& text, bool* ok);             // "a b.txt" "c.txt" ; one word without quotes = 1 name (spaces included); unbalanced quotes -> ok=false
enum class Typed { Empty, File, ExistingFolder, MissingFile, MissingFolder, Wildcard, InvalidName, TooLong, NotAllowedHere, Remote };
struct Resolved { Typed kind; QString path /*absolute, without resolving the last component*/; QString filterToApply; QString reason; };
Resolved resolveTyped(const QString& typed, const QString& currentDir, FileMode, AcceptMode, const Fs&, const Policy&);   // ~ and $VARS only if Policy allows
QString withDefaultSuffix(const QString& name, const QString& defaultSuffix, const NameFilter* current);   // does not duplicate "x.txt"+txt; name ending in '.' ?
enum class Overwrite { No, AskUser, Refuse /*folder/device/FIFO*/ };
Overwrite overwritePolicy(const FileFacts& existing, bool confirmEnabled);   // decides by lstat; the final decision belongs to ExplorerFd::commit()
Result commit(...);   // rechecks identity (dev, ino, mtime ns, type) right before returning; if it changed since the question, asks again (§6)
bool validComponent(const QString& name, QString* why);                 // no '/', NUL, "." ".." ; ≤255 UTF-8 BYTES; no control/bidi (explorerSafeText)
QStringList orderForReturn(...);                                        // stable order of the selection
}
```
The rules that the VM has to confirm (§7) live in `Policy` (a struct of named decisions), so that the logic batch does not wait for the measurement: default value = the behavior of `QFileDialog`/Windows measured in M-E; changing it later is one line.

### 3.2 UI units (new files, prefix `explorerfd`)

`explorerfiledialog.{h,cpp}` (class + static functions + default-button state machine) · `explorerfdparts.{h,cpp}` (address bar + pane + command bar + `ExplorerFdView`) ·
`explorerfdfooter.{h,cpp}` (Name + Type + buttons + autocompletion + boxes) · `explorerfdcli.{h,cpp}` (§4.1). No `Application*>(qApp)` in any of them (phase (b) depends on this): configuration comes in through an
`ExplorerFd::Environment` (pointers to storage, theme, icons) that the app fills in once.

### 3.3 L0 (done): API frozen in the headers and differences from the text above

The headers `pcmanfm/explorerfd{core,parts,footer,cli}.h` and `explorerfiledialog.h` (branch `phase8/w31-fd`, commits `chore(w31-L0)`) are **the** source of the API; where they diverge from §3/§3.1 the header wins:
- **Types that §3.1 used without declaring** were declared in `explorerfdcore.h`: `FileMode`/`AcceptMode` (the core's own enums, `enum class`, numeric values = those of `QFileDialog`, because the core is QtCore only; `AcceptMode::AcceptOpen/AcceptSave`),
  `Fs` (class with virtual `lstat`/`stat`/`list` + `Fs::real()`), `FileFacts` (+ `FileType`, `sameIdentity`), `Listing`, `Policy` (named fields with the default values), `Confirmation`, `Result{Status,paths,toConfirm,reason}`, `Environment` (+ `setEnvironment/environment`).
- `commit(const QStringList& finalPaths, const QList<Confirmation>& confirmed, FileMode, AcceptMode, bool confirmOverwrite, const Fs&) -> Result` (the `...` of §3.1); `orderForReturn(typedOrder, viewSelection)`; `matches`, `validComponent`, `withDefaultSuffix`, `overwritePolicy`, `splitTypedNames`, `parseNameFilters`, `resolveTyped` as in §3.1.
- `Environment` (QtCore): `homeDir`, `storageDir`, `darkTheme()`, `safeText()`, `isRemoteMount()`, `rememberLastFolderPerCaller` (default **false**, decision 3 of §9). Icons/live theme stay with the UI units (`ExplorerIcons`, `ExplorerDialogTheme`): they do not enter the core.
- `ExplorerFileDialog` (§3) **adds** only getters (`fileMode`, `acceptMode`, `options`, `testOption`, `nameFilters`, `defaultSuffix`, `labelText`, `supportedSchemes`, `confirmOverwrite`) and an explicit destructor/`exec()`; the internal state is a `Private` (pimpl): the batches do not change the header to add members. The URL static functions take `supportedSchemes` as in `QFileDialog`.
- `ExplorerFdParts`/`ExplorerFdFooter` (§3.2/§5.1) have the interface listed in the headers (signals `activated`, `currentPathEdited`, `directoryChanged`, `selectionChanged`; `acceptRequested(QStringList)`, `rejectRequested`, `directoryChanged`, `filterChanged`, `typedTextChanged`). The footer and the parts use the core's enums, not `QFileDialog`'s.
- **CLI entry point (changes §4.1/§5.3):** the hook is **not** in `application.cpp`: it lives in `pcmanfm/pcmanfm.cpp` `main()`, before `PCManFM::Application app(argc, argv)` (`ExplorerFdCli::wantsFileDialog(argc, argv)` → `runFileDialogCli(argc, argv)`), which comes before the D-Bus registration and `parseCommandLineArgs()`. `application.cpp` needs no hunk; FD-5 only edits `explorerfdcli.*` (`runFileDialogCli(argc, argv)` creates its own `QApplication` with the app's look).
- Tests: `tests/filedialog/CMakeLists.txt` (`fd_add_test`): `fd-core`, `filedialog-api`, `fd-parts`, `fd-footer`, `filedialog-look`, all `TIMEOUT 600`.

---------------------------------------------------------------------------------------------------------------------------------------------

## 4. Integration forms

### 4.1 Phase 1 (recommended): (a) only inside ExplorerQt + test CLI

- Replace `QFileDialog` with `ExplorerFileDialog` in the 6 compiled points of §1 (rows 1-6) and remove the dead `#include`; the dead code of row 7 migrates along (compiled by syntax only).
- **`explorerqt --file-dialog open|open-multiple|save|folder [--title T] [--dir D] [--name N] [--filter "Texto (*.txt *.md);;Todos (*)"] [--selected-filter F] [--default-suffix txt] [--no-confirm-overwrite] [--hide-filter-details] [--accept-label L] [--parent-xid N] [--print0|--json]`**:
  prints one path per line (`--print0`: NUL-separated; `--json`: `{"accepted":true,"files":[...],"filter":"..."}`), **exit code 0 = accepted, 1 = cancelled, 2 = usage error**. It runs **without forwarding to the primary instance** (today `Application` registers the D-Bus
  service `org.grekto.ExplorerQt` and the 2nd instance forwards the command line: the mode has to exit **before** that point; `application.cpp` ~lines 255-420 build the `QCommandLineParser`;
  boundary test in `tests/test_cli.py` (`cli-boundary`)). Arguments always through argv (never through a shell), limited size, output without interpretation.
  This CLI is **the single contract** that phases (b)/(c) use: both adapters only convert their request into argv and read the output — neither needs to load the UI inside a foreign process.
- What changes for the user: the app now **always** shows its own Win11 dialog, also in GTK/Portal sessions (today it would be the native one). Announce it in the CHANGELOG.
- Effort: the largest (batches of §5). Risk: low for the system (nothing outside the app).
- Open point: keep the `QFileDialog` + skin path as a **fallback** (`EXPLORER_FILE_DIALOG=qt`) for 1 version (the current `dialogskin`/`dialogtheme` tests remain valid) — I recommend keeping it and deleting it only later.

### 4.2 (b) `QPlatformTheme` / `QPlatformFileDialogHelper` plugin — OPTIONAL phase

Sources read: Qt Platform Abstraction (https://doc.qt.io/qt-6/qpa.html: "There are no source or binary compatibility guarantees for the QPA classes… API changes will however only be made in minor releases");
Qt code (`src/gui/kernel/qguiapplication.cpp`, `qplatformthemefactory.cpp`, branch `dev`, downloaded from raw.githubusercontent.com/qt/qtbase): the theme comes from
`QT_QPA_PLATFORMTHEME` / `-platformtheme`, after `xdgdesktopportal` (only if Flatpak/Snap) and the names the platform suggests; the loader looks for the `platformthemes/` folder in the
plugin paths (`QFactoryLoader(..., "/platformthemes")`); no theme → a null `new QPlatformTheme`. `QFileDialog` only becomes native if the theme's `usePlatformNativeDialog(FileDialog)` is true
(`QFileDialog` doc: "By default, a native file dialog is shown unless you use a subclass … that contains the Q_OBJECT macro, … AA_DontUseNativeDialogs … or the platform does not have a native dialog").

- **Covers:** **Qt** apps (static `QFileDialog` and an instance without `DontUseNativeDialog`) of the **same minor Qt version** the plugin was built against. It does not cover GTK/Electron/Flatpak.
- **Structure:** `libqexplorerqt.so` in `platformthemes/` with a `QPlatformThemePlugin` whose `create("explorerqt")` returns a theme that **delegates everything** to the previous theme (GTK3/gnome/…) except
  `usePlatformNativeDialog(FileDialog)=true` and `createPlatformDialogHelper(FileDialog)`. The helper (`QPlatformFileDialogHelper`) **launches `explorerqt --file-dialog ... --json`** and reads the output (out-of-process dialog: no Qt ABI, no GIO/libfm-qt inside the foreign app). Pattern reference: libfm-qt's `Fm::FileDialogHelper` + `createFileDialogHelper()` (which loads the lib through `dlopen`).
- **Risks:** (1) QPA ABI per **minor version**: this PC has the system's Qt **6.4.2** (`libqt6gui6t64 6.4.2`), Qt **5.15.13** (`libqt5gui5t64`, with `qtbase5-dev` installed) and the repo's private SDK **6.8.3** (`.deps/Qt/6.8.3`, has `qplatformdialoghelper.h`); **there is no `qt6-base-private-dev`** on the system, so a plugin for the system's Qt6 apps (6.4.2) **cannot be built without installing packages (root)**; for the system's Qt5 it can (headers present, UNCERTAIN whether the private `qpa/*` ones are). A 6.8.3 plugin only serves apps that use that Qt. (2) A single `QT_QPA_PLATFORMTHEME`: the user loses their own theme (e.g. the `qgtk3` that exists in the system's `platformthemes/`) if there is no delegation — hence the design with delegation. (3) Modality/focus/parent across processes (`--parent-xid`, transient through `XSetTransientForHint`; Wayland has no simple equivalent: UNCERTAIN). (4) `QFileDialog::setOption`s and real-time `currentChanged` signals do not exist out of process (they degrade).
- **Installing without root:** yes, in theory — `~/.local/lib/explorerqt/plugins/platformthemes/libqexplorerqt.so` + `QT_PLUGIN_PATH=~/.local/lib/explorerqt/plugins` and `QT_QPA_PLATFORMTHEME=explorerqt` **per app** (launch script) or global in `~/.config/environment.d/90-explorerqt.conf` (takes effect only after a new login; UNCERTAIN — systemd's `environment.d`, from memory, I did not read the doc here).
- **Reverting:** delete the `.so` and the `.conf` (or `unset` the two variables); no user data changes. **Safe test:** `env QT_PLUGIN_PATH=... QT_QPA_PLATFORMTHEME=explorerqt <Qt app> ` in a single process, without touching the session's environment.
- **Effort (UNCERTAIN):** 4-7 days of one agent (plugin + delegation + per-version build + tests with a `QFileDialog::getOpenFileName` Qt test app); the hard part is the Qt version matrix, not the code.

### 4.3 (c) Portal backend `org.freedesktop.impl.portal.FileChooser` — OPTIONAL phase

Sources **read** (flatpak.github.io/xdg-desktop-portal, the cited pages downloaded and read in full):
- `docs/doc-org.freedesktop.impl.portal.FileChooser.html`: methods `OpenFile(handle o, app_id s, parent_window s, title s, options a{sv}) → (response u, results a{sv})`, `SaveFile(...)`, `SaveFiles(...)`. `OpenFile` options: `accept_label`, `modal`, `multiple`, `directory`, `filters a(sa(us))`, `current_filter`, `choices a(ssa(ss)s)`, `current_folder ay`; `SaveFile`: + `current_name`, `current_file`; `SaveFiles`: `files aay`, `current_folder`. Result: `uris as` (**all `file://`**; "URIs that cannot be normalized should be discarded"), `choices`, `current_filter`, `writable`.
- `docs/doc-org.freedesktop.portal.FileChooser.html` (the app's interface, version 4 of the interface): filters = name + list of `(0, glob)` or `(1, mime)`, **"Patterns are case-sensitive"** (`*.[iI][cC][oO]`), "filters are purely there to aid the user… applications must be prepared to handle" a file outside the filter; `choices` with combos and check boxes ("empty array = boolean choice"); `current_folder` is a NUL-terminated `ay`.
- `docs/writing-a-new-backend.html`: the backend is an executable **activatable through D-Bus**, with a `foo.portal` file (`[portal] DBusName=… Interfaces=…;org.freedesktop.impl.portal.FileChooser;… UseIn=…`) in `{DATADIR}/xdg-desktop-portal/portals` and a configuration file that selects it.
- `docs/portals.conf.html`: `portals.conf` (ini) with `[preferred] default=… ` and `org.freedesktop.impl.portal.<Interface>=<;-separated list>`, searched in order: `$XDG_CONFIG_HOME/xdg-desktop-portal/{DESKTOP-}portals.conf` (highest precedence), `$XDG_CONFIG_DIRS`, `/etc`, `$XDG_DATA_HOME`, `$XDG_DATA_DIRS`, `/usr/share`; the list is walked in order ("the first implementation found"); special values `none` and `*`.
- **Code** (`desktop-portal/xdp-portal-config.c`, branch `main`, VERIFIED lines 340-362): the `.portal` files are read from `$XDG_DESKTOP_PORTAL_DIR` (for tests only; it ignores the rest), otherwise from **`$XDG_DATA_HOME/xdg-desktop-portal/portals`**, then `$XDG_DATA_DIRS/.../portals`, then `${datadir}/.../portals`. **UNCERTAIN** that the Ubuntu 1.20.0 installed here (`xdg-desktop-portal 1.20.0+ds-2ubuntu1`) behaves the same as `main`: confirm in a private environment before promising.
- I did not read the "Window Identifiers" page (how to interpret `parent_window`: `x11:<XID>` / `wayland:<handle>`, from memory): **UNCERTAIN**.

**State of this PC (read-only):** `XDG_CURRENT_DESKTOP=X-Cinnamon`; `/usr/share/xdg-desktop-portal/x-cinnamon-portals.conf` = `[preferred] default=xapp;gtk; org.freedesktop.impl.portal.Secret=gnome-keyring;`; backends: `gtk.portal`
(declares `FileChooser`, `AppChooser`, `Print`, … `UseIn=gnome`) and `xapp.portal` (no FileChooser); active services `xdg-desktop-portal 1.20`, `-gtk`, `-xapp` (`busctl --user list`); `~/.config/xdg-desktop-portal` and `~/.local/share/dbus-1/services` **do not exist**.
That is, today the FileChooser of any app through the portal is the **GTK** one.

- **Covers:** GTK apps with a portal (`GTK_USE_PORTAL=1`/sandbox: UNCERTAIN, from memory), Flatpak/Snap (always portal), Firefox (preference `widget.use-xdg-desktop-portal.file-picker`: UNCERTAIN, from memory), recent Electron/Chromium (UNCERTAIN per version) and Qt with the `xdgdesktopportal` theme (Qt adds it by itself in Flatpak/Snap — VERIFIED in `qguiapplication.cpp`; in the system's 6.4.2 the plugin is **not** in `platformthemes/`, only `libqgtk3.so`).
- **Structure:** an executable (`explorerqt --portal-backend`, a long-lived D-Bus service) that exports `org.freedesktop.impl.portal.FileChooser` and `org.freedesktop.impl.portal.Request` (for `Close`), converts `filters/choices/current_*` into phase 1 CLI argv and returns `uris` **only `file://`** (hostile names: correct percent-encoding; `choices` and `writable`). One dialog at a time per `handle`; `modal`/`parent_window` → `--parent-xid`.
- **Risks:** (1) it is a **resident service** — if it hangs or fails, **all** the apps that depend on the portal are left without a file dialog (mitigation: an `explorerqt;gtk` list in `portals.conf` — **UNCERTAIN** that xdg-desktop-portal falls back to `gtk` when the 1st is present but fails/hangs; test with the service dead and with the service hung); (2) through the portal, the **non-sandboxed and the sandboxed app** go through the same dialog, which sees the user's whole disk: no history/recents/heavy thumbnails; (3) `SaveFiles` (folder + names) and `choices` require extra UI (phase 3); (4) the dialog belongs to the user's session: no root.
- **Installing without root (planned, NOT done):** three files, all the user's —
  1. `~/.local/share/xdg-desktop-portal/portals/explorerqt.portal` (`DBusName=org.freedesktop.impl.portal.desktop.explorerqt`, `Interfaces=org.freedesktop.impl.portal.FileChooser;`) — `main` reads that directory (above);
  2. `~/.local/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service` (`[D-BUS Service] Name=…` `Exec=<absolute path>/explorerqt --portal-backend`; the session bus also looks for services in `$XDG_DATA_HOME/dbus-1/services` — **from memory of the spec, I did not read it here**; the gtk `.service` on this PC has `SystemdService=` and `Exec=/usr/libexec/xdg-desktop-portal-gtk`, ours may omit `SystemdService`);
  3. `~/.config/xdg-desktop-portal/portals.conf` with `[preferred]` **repeating the keys of the system's `x-cinnamon-portals.conf`** (`default=xapp;gtk;` and `Secret=gnome-keyring;`) **plus** `org.freedesktop.impl.portal.FileChooser=explorerqt;gtk;` (a file in the user's directory wins over the system's by the order above; whether the user's file **replaces** or **merges** with the system's is not stated on the page: **UNCERTAIN**, hence copy the keys).
  xdg-desktop-portal reads the configuration on start: `systemctl --user restart xdg-desktop-portal` (restart of the **user** service, no root) after installing and after reverting. **Before any real installation**, validate in a **private** session: `dbus-run-session` with `XDG_DATA_HOME/XDG_CONFIG_HOME/XDG_DESKTOP_PORTAL_DIR` in scratch (the system's `.portal` files are not seen) and `gdbus call … org.freedesktop.portal.FileChooser.OpenFile`.
- **Reverting safely:** delete the 3 files (first keep a copy of `~/.config/xdg-desktop-portal/` if it already exists — today it does not), `systemctl --user restart xdg-desktop-portal`; check with `busctl --user introspect org.freedesktop.portal.Desktop /org/freedesktop/portal/desktop` and by opening a dialog from a GTK app. A **switch without deleting**: `org.freedesktop.impl.portal.FileChooser=gtk;` in the same `portals.conf`.
- **Effort (UNCERTAIN):** 3-6 days of one agent (`QDBus` service + conversions + tests with `dbus-run-session` and a `gdbus` client, without touching the real session) **after** the phase 1 CLI/dialog is ready. It is the form with the **most reach** (it covers non-Qt apps) and the one with the **greatest responsibility** (a resident service).

### 4.4 Recommendation

**Phase 1 = (a) + CLI** (batches of §5). **Phases (b) and (c) remain the user's decision** after phase 1 is measured and faithful; both reuse the CLI and do not require changing the dialog.
If only one: (c) reaches more apps on this PC (Cinnamon uses the GTK portal today), (b) only reaches Qt apps of the exact version and this PC does not have the system Qt6 headers.

---------------------------------------------------------------------------------------------------------------------------------------------

## 5. Architecture and parallel batches

### 5.0 Prerequisite (coordinator, ~30 min): **L0 scaffold** — avoids the most likely conflicts
A single commit, before opening the batches: empty stubs (header with SPDX + minimal body that compiles) of `explorerfdcore.{h,cpp}`, `explorerfiledialog.{h,cpp}`, `explorerfdparts.{h,cpp}`, `explorerfdfooter.{h,cpp}`, `explorerfdcli.{h,cpp}`
**already listed in `pcmanfm/CMakeLists.txt`** (the `pcmanfm-core` source list is the first cause of conflicts), `tests/filedialog/CMakeLists.txt` + `add_subdirectory(filedialog)` in `tests/CMakeLists.txt`, the headers with the **frozen §3 API** (signatures, not bodies) and `ExplorerFd::Environment`. Each batch fills in **its own** `.cpp` files.

### 5.1 Batches (each: own files · interface · done when · RED→GREEN tests)

**FD-1 Logic core** — `explorerfdcore.{h,cpp}`, `tests/filedialog/tst_fdcore.cpp` (QtTest without GUI, `-fexceptions` not needed).
Interface: §3.1 (no `QWidget`, no `Application`). Done: filter parser (includes `;;`, `HideNameFilterDetails`, space before `)`, patterns with `;`), `splitTypedNames` (quotes, quote inside, names with spaces, empty), `resolveTyped` (table of ~40 cases: abs/relative/`~`/`..`/folder/wildcard/nonexistent/name ≥256 bytes/NUL/control/bidi/link/FIFO/device), `withDefaultSuffix`, `overwritePolicy`, `commit` with identity recheck.
RED: the test exists before the body (stubs return `Empty`/false) and fails for the right reason; GREEN: the whole table; plus **mutation** (turn off the identity recheck → the link-swap test fails; technique of skill item 34(b)/44(b)). Estimate: **4-6 h** of one agent (pure logic, quick to test).

**FD-2a Dialog shell** — `explorerfiledialog.{h,cpp}`, `tests/filedialog/tst_filedialog.cpp` (API/states part).
Interface: uses FD-1, accepts `FD-2b` and `FD-2c` as child widgets through a small interface (`ExplorerFdParts::`, `ExplorerFdFooter::` with signals `acceptRequested(QStringList)`, `directoryChanged`, `filterChanged`). Done: the §3 API (static functions + signals + `setScriptForTesting`), modes and default/disabled button, initial focus (Name in Save; list/Name in Open — **as per the VM**), Esc/X/Alt+F4, modal and transient, the correct `parentWidget()` in row 6 of §1, property `explorerFileDialog`. RED: slots that call the API before it exists. Estimate: **8-12 h**.

**FD-2b Address bar + pane + view + command bar** — `explorerfdparts.{h,cpp}`, `tests/filedialog/tst_fdparts.cpp`.
Interface: `ExplorerFdParts` exposes `setDirectory/directory`, `selection`, `setNameFilter(NameFilter)`, `setShowOnlyDirs`, `activated(path,isDir)` (double click/Enter), `currentPathEdited`. Done: `Fm::PathBar` (+ breadcrumb) and `PathEdit`; the `setupExplorerNav` tree; `ExplorerFdView`; Organize/New folder/view mode; substring search; 50 000 items without hanging (§6); no DnD; no app context menu. **1st task**: prove that `BreadcrumbBehavior` works outside the `MainWindow` (UNCERTAIN); if it requires a hunk in `explorerbreadcrumb.*`, that hunk belongs to this batch (the batch's own file for that case). Tests: row/header pixels (28 px), columns, live theme, 50 000 files < N ms of thread CPU (measure `CLOCK_THREAD_CPUTIME_ID`, item 44(c)), a folder that hangs (`g_file_query_info` hook, item 37(a)). Estimate: **12-18 h** (the largest; it can be split into 2b-1 bar/pane and 2b-2 view/commands).

**FD-2c Footer, autocompletion, warnings** — `explorerfdfooter.{h,cpp}`, `tests/filedialog/tst_fdfooter.cpp`.
Interface: receives `Resolved` from FD-1; shows `ExplorerMessageBox` (overwrite, does not exist, invalid name, no permission); `QCompleter` over a model fed by `CrumbIO::scan` (asynchronous, limited). Done: Name combo (pre-selected text as per the VM; several quoted names when selecting several), Type combo (filters), 86×24 buttons, mnemonics, autocompletion popup with consistent Tab/Esc, "Confirmar Salvar como" with **No** as the default and an Esc that does **not** close (M-E §2). Estimate: **8-12 h**.

**FD-3 Integration** — `pcmanfm/desktopentrydialog.cpp`, `explorermenueditor.cpp`, `explorerchooser.cpp`, `desktoppreferencesdialog.cpp` (syntax only), `launcher.cpp` (include), `explorerdialogskin.cpp` (hunks: property instead of `qobject_cast<QFileDialog*>` in the 4 places; 706×473; dark sheet), `tests/dialogtheme/tst_dialogtheme.cpp` (+row), `tests/dialogskin/tst_dialogskin.cpp` (+cases), `application.cpp` (nothing: the CLI hook is in `pcmanfm.cpp`, §3.3), `tests/dialogs` if needed.
Interface: only the §3 API. Done: 6 calls replaced; `EXPLORER_FILE_DIALOG=qt` keeps the fallback; existing tests green; test of row 6 (the "Abrir com" chooser does not close). RED: a test that requires `ExplorerFileDialog` in each caller (through `setScriptForTesting`) and that the chooser survives. Estimate: **3-4 h** (depends on FD-2a having the API).

**FD-4 Fidelity/robustness tests** — `tests/filedialog/tst_fdlook.cpp` (pixel, focus/Tab, textfit), new rows in `tests/textfit`, `tests/dialogtheme`.
Done: DPR 1/1.5/2 × font 100/120/150 % (CTest entries `filedialog-dpr-*` and `filedialog-textfit-dpr*-font*` like `dialogskin`), light and dark, visible focus (w19 sweep), Tab order = the measured one, hostile text (`<b>x&amp;`, U+202E, `\n`), 255-byte names, **declared** elision. TIMEOUT 600 on the entries (item 37(h)). Starts when FD-2a/b/c have a first version; runs on both build flavors (`fluent`/`clean`). Estimate: **6-9 h** (+ adjustments after the VM measurement).

**FD-5 CLI** — `explorerfdcli.{h,cpp}` (the `pcmanfm.cpp` hunk before the `Application` already exists, §3.3), `tests/test_cli.py` (+cases), `explorerqt.1.in` (man). Done: the §4.1 contract, exit codes, `--json`/`--print0`, no side effects (does not open the main window, does not write history, does not query the primary instance). Tests: Python through `dbus-run-session`, dialog driven by `setScriptForTesting` + an environment variable only in a test build; argv abuse (quotes, `--`, names with `\n`). Estimate: **3-5 h**.

**FD-6 i18n** — `pcmanfm/translations/*.ts` (57 files), `tools/i18n/en_catalog.py`. **Only after the strings are frozen** (end of FD-2/FD-3). All strings in `QCoreApplication::translate("ExplorerFileDialog", "...")` with a literal (lupdate does not see a context variable, item 34(e)); an `explorerfdstrings.h` file does not help (lupdate); do `lupdate` → `ts_merge_new.py` → `fill_en.py` with both `.ts` paths and a run-time sweep in `en_US` (item 18). The other languages stay with the source (pt-BR) until real translation: tell the user so. Estimate: **2-3 h** + 1 h of en/en_GB review.

**FD-7 Documentation** — `docs/fidelity/file-dialog.md` (measurements × implemented, in the MEASURED/INFERRED pattern), `docs/fidelity/dialog-skin.md` (§2/§4 updated), `CHANGELOG.md`, `docs/ORIGIN.md` not. Estimate: **2 h** (at the end; receives the VM measurement).

### 5.2 Order and critical path
`L0` → { `FD-1` ‖ `FD-2a` ‖ `FD-2b` ‖ `FD-2c` ‖ `FD-5` (the CLI part without UI uses the stub)} → `FD-3` → `FD-4` ‖ `FD-6` → `FD-7` → final gate (2-flavor gate, ~15 min per flavor with `nice`, skill items 32).
With 4-5 agents in parallel and the shared machine: **~2-3 calendar days** to a complete, green phase 1 (UNCERTAIN: depends on load — the skill records builds of 10+ min and UI tests that time out under load 10). Sum of the batches' effort: **~50-75 agent-hours**.
Without the VM measurement, FD-1/FD-2a/FD-5 can already proceed with the default `Policy`; **FD-2b/FD-2c/FD-4 only close fidelity after the measurement**.

### 5.3 File conflict points (resolve beforehand)
| file | who touches it | how to avoid |
|---|---|---|
| `pcmanfm/CMakeLists.txt`, `tests/CMakeLists.txt` | all the batches that create files | **L0** lists everything at once |
| `pcmanfm/pcmanfm.cpp` (not `application.cpp`) | FD-5 (CLI) | the hunk has existed since L0 (§3.3); only FD-5 touches the body, in `explorerfdcli.*` |
| `pcmanfm/explorerdialogskin.cpp` | FD-3 (property/size) | FD-3 only; FD-2a only defines the property |
| `pcmanfm/explorerbreadcrumb.*`, `explorerstyle_nav.*` | FD-2b, if it needs a hunk | FD-2b only; minimal change, with a main-app test (`bars`, `nav-ui`) |
| `pcmanfm/translations/*.ts`, `tools/i18n/en_catalog.py` | FD-6 (and any batch that adds `tr`) | the other batches do **not** regenerate `.ts`; FD-6 runs at the end (`--ours` + lupdate, item 35) |
| `tests/dialogtheme`, `tests/dialogskin`, `tests/textfit/*` | FD-3 and FD-4 | FD-3 = only what is needed not to break; FD-4 adds afterwards |
| `tests/test_cli.py` | FD-5 | FD-5 only |
| `docs/fidelity/dialog-skin.md` | FD-3 (note) and FD-7 | FD-7 consolidates |

---------------------------------------------------------------------------------------------------------------------------------------------

## 6. Security and privacy

1. **Hostile names**: every string derived from a file name outside the list cell goes through `explorerSafeText` and to `Qt::PlainText` (title/line of the overwrite warning, the "Nome" label, tooltips, autocompletion popup, the CLI result in `--json` with correct escaping). The **value returned** to the caller is the **real** name (never the sanitized one): only the display is cleaned. Test: `<b>x&amp;`, U+202E, U+2066, `\n`, a name with `"` (breaks the quoted list), ≥255 bytes, non-UTF-8 bytes (`CrumbIO::Entry::raw`).
2. **TOCTOU in overwrite**: the "already exists" warning based on `exists()` followed by accepting (as in `Fm::FileDialog::accept`, `filedialog.cpp:624-684`) has a race window. Design: decide by `statx(AT_SYMLINK_NOFOLLOW)`, keep the identity `(dev, ino, mtime ns, type)`, and `ExplorerFd::commit()` **rechecks right before returning**; if it changed since the question, it asks again; folder/device/FIFO/socket = refusal ("Refuse"). The dialog **neither opens nor creates** the file (the caller writes; the race between the dialog and the write is not the dialog's — document it, and the app's `getSaveFileName` must create with `O_EXCL`/atomic rename where it confirmed "does not exist").
3. **Symlinks**: see §3 (`DontResolveSymlinks`); do not follow the last component in the overwrite decision; a link to a folder shows as a folder (like the app's `View`, libfm's `isDir()` follows the link: use `lstat` when the decision matters — skill item 31).
4. **"Recent" history**: do **not** write to `recently-used.xbel`, nor `Fm::Bookmarks`, nor Qt's `QSettings` (`QFileDialog` writes `history`/`lastVisited`); only what §2.2 item 9 declares (size/mode/widths and, optional and switchable off, the last folder **per caller**). No list of typed names. Test: private `HOME`, open/accept, compare the file tree.
5. **Hung network/gvfs/FUSE in the GUI**: no `QFile::exists`/`stat`/`opendir` in the GUI thread on a remote path (the `gvfsd-trash` problem: skill items 37 w19, 30-GUI file probes). Use `CrumbIO::isRemoteMountCached`, `scan` with a deadline and `timedOut`, `statx` in a `pthread` with a bounded wait (item 20/37(a); `-fno-exceptions`: no `std::thread`). Resolving a typed remote path returns `Typed::Remote` ("verificando…" (checking…), asynchronous). Test with a FIFO and with the `g_file_query_info` stub (3.5 s watchdog).
6. **Modal and focus**: 400 ms input shield on opening (like the app's boxes, item 16), Enter only triggers the focused button, no focus stealing by autocompletion; transient to the owner; Esc never accepts; the dialog creates no global shortcut; spontaneous Alt+F4 = reject. **In (c)**: a malicious/slow app must not be able to stack dialogs — one per `handle`, with a limit and `Request.Close`.
7. **50 000 items**: thumbnails only for the rows on (and one screen around) the screen, asked through the dialog's own loader and never while the listing arrives (W70, file-dialog-parts.md section 11: the folder opens for the same CPU time as without them), no per-file `QFileIconProvider`/MIME (use what libfm's `FolderModel` already caches; patch `0006-foldermodel-hash-index` already covers the index), `uniformRowHeights` (mind item 45(b): the height of the 1st row), an **O(n)** filter proxy without re-sorting on every key (debounce), limited autocompletion (`kDefaultScanLimit`, `truncated`). Test goal: open a 50 000-item folder and type in the filter without blocking the GUI thread for > 100 ms (measure the thread's CPU time; the limit is UNCERTAIN until measured).
8. **Typed path**: no expansion of `$VAR`/`%VAR%`/`~user` outside an explicit `Policy` (phase 1: only `~/`); nothing is executed; a `file://` URL with `localhost`/UNC is handled like item 38(d); `//host/x` does not become silent network access.
9. **CLI / portal**: arguments through argv, output validated by the adapter, the portal's `uris` only `file://` (the doc requires it), maximum size of list/name, no shell, no predictable temporary file.
10. **Dead code of libfm's `Fm::FileDialog`**: do not use it; when migrating row 7 of §1, remove the dependency.

---------------------------------------------------------------------------------------------------------------------------------------------

## 7. Objective questions for the measurement agent (beyond the list already requested from them)

The list already requested (do not repeat): Open/Save/Folder layout; focus/Tab/autocompletion/typed path/wildcard/nonexistent-name error/confirm overwrite/default extension/multiple selection/double click/shortcuts/Organize and view menus/New folder/resize and memory/dark theme/DPI.
**Add** (each with a capture + UIA if possible):
1. **Select folder**: is it the modern picker (`IFileOpenDialog` with `PICKFOLDERS`: title "Selecionar Pasta" (Select Folder), field "Pasta:" (Folder:), button "Selecionar pasta") or the old "Procurar Pasta" (Browse For Folder) tree 320×320 (M-E §5)? Which one does each common application use? Measure both if both exist.
2. **Dialog navigation pane**: items and order (Home? Gallery? Quick access, OneDrive, This PC, Network, Libraries?), width in px, icons (16 px), whether it shows pinned Quick access folders, whether it is resizable by a divider.
3. **Dialog address bar**: do Back/Forward/History/Up buttons exist? The "Pesquisar em <pasta>" (Search <folder>) field (width, text, icon, Ctrl+E/F3 shortcut); what happens when typing in it (filters the current folder or recursive search? does a green progress bar appear?); click on an empty area/Alt+D/F4 → editing; Esc while editing.
4. **"Nome do arquivo" (File name) field**: what does the dropdown list (recently typed names? files in the folder?); does autocompletion show files or only folders, when does it open (on every key? Tab?), does selecting from the popup fill and accept or only fill; does the history persist between openings/applications?
5. **Typing a path**: an existing folder + Enter (navigates and keeps the field?), a file in another folder (`C:\x\y.txt`), a relative path, `..`, `%USERPROFILE%`/`~`, UNC `\\srv\x`, URL `https://`, `shell:Downloads`, a name with `<>:"/\|?*` (text and **title** of the message), a name with only spaces/dots, a reserved name (`CON`), name > 255, path > 260; the exact text of each warning (for pt-BR) and the default button/focus.
6. **Save**: overwriting (a) a read-only file, (b) a file in use by another process, (c) a folder without permission, (d) a name that differs only in case, (e) a name equal to an existing **folder**; what changes with "Todos os arquivos" (All files) (the extension is not added?); does changing the "Salvar como tipo" (Save as type) filter **change the extension** already typed?
7. **Open**: a typed nonexistent file (exact text/title); a folder typed in `ExistingFile` mode; several names `"a" "b"`; selecting several and the text the field shows (quotes? only the last one? "N arquivos"?); the "Abrir" (Open) button with an empty field (disabled? opens the selection?); Open button menu (arrow ▾: "Abrir como somente leitura" (Open as read-only)?).
8. **Filter / wildcard**: typing `*.txt` + Enter changes the "Tipo" combo (to what?) or only filters; does the typed filter persist when navigating; the "Tipo" combo lists exact labels (`Documentos de texto (*.txt)`) and what it shows without details.
9. **Command bar**: exact items of **Organizar ▾** in this dialog (Cut, Copy, Paste, Undo, Redo, Select all, Layout ▸ (Details/Preview/Navigation pane), Folder and search options, Delete, Rename, Remove properties, Close); **View/"Modos de exibição"** (View modes) (icons/list/details… which ones), preview/details pane (what they show), the help `?` (opens what); the disabled state of each item in Save × Open × Folder.
10. **List**: context menu (items and order; does Delete exist? does it go to the Recycle Bin? inline Rename? "Novo ▸" (New)?), dragging a file **out of** the dialog (allowed?), header: click sorts, column menu, default columns and widths, grouping; empty folder message ("Esta pasta está vazia."), folder without permission, search without results; selection and focus of the first row on opening; does typing a letter in the list jump to the item or go to the Name field?
11. **Keyboard**: complete Tab order (Name → Type → Open → Cancel → list → pane → address?), Alt+mnemonics (`N` Name, `T` Type, `S` Save / `A` Open), F4 / Alt+D / Ctrl+L / F6 / Ctrl+F / F5 / F2 / Delete / Backspace / Alt+← / Alt+↑ / Ctrl+Shift+N inside the dialog; Enter on the list over a folder; Enter with text in the Name field and a list item selected (which wins); Esc when the autocompletion popup is open.
12. **Initial state**: initial folder when the app passes none (last folder used **per application**? global?), where the focus is, what comes pre-selected in Name, when the app passes a suggested name; what the window shows while a large/network folder **loads** (animation? time?).
13. **Window**: minimum size, resize behavior (which columns grow), remembered position, **memory of size/mode/columns between openings**, dimmed/inactive owner window, taskbar entry, strip buttons (X only, measured: confirm in the three modes), Alt+Space.
14. **Performance (optional, but useful)**: opening a folder with 50 000 files (time to the 1st row, whether the list appears before finishing, what happens when typing in the Name/Search field).
15. **Dark and DPI** beyond M-E: hover/pressed/disabled of the buttons and the list items in **this** dialog, focus/selection color of the list with and without focus, 125 % / 150 % / 200 % (frame size and font).
16. **Network**: a nonexistent/slow network path typed in the Name field or address: what the window does (freezes? shows a warning? for how long?) and the error text.

---------------------------------------------------------------------------------------------------------------------------------------------

## 8. Honest estimate (do not promise what I did not measure)

| batch | agent-hours | note |
|---|---|---|
| L0 scaffold | 0.5 | coordinator |
| FD-1 core | 4-6 | predictable |
| FD-2a shell | 8-12 | depends on the measurement for focus/states |
| FD-2b parts (address/pane/view/commands) | 12-18 | **UNCERTAIN**: reuse of `BreadcrumbBehavior` outside the `MainWindow` |
| FD-2c footer/autocompletion/warnings | 8-12 | |
| FD-3 integration | 3-4 | |
| FD-4 fidelity tests | 6-9 | + rework after the measurement |
| FD-5 CLI | 3-5 | |
| FD-6 i18n | 2-3 | only with frozen strings |
| FD-7 docs | 2 | |
| **Total phase 1** | **~50-75 agent-hours** | **~2-3 calendar days** with 4-5 agents (UNCERTAIN: machine load, builds of 10+ min, 2-flavor gate) |
| (b) QPlatformTheme plugin | 4-7 days | UNCERTAIN; Qt version matrix; no system Qt6 headers |
| (c) portal backend | 3-6 days | UNCERTAIN; resident service; tests in a private session |

I did not measure: the dialog's build time, memory cost, real behavior on Wayland, nor the behavior of the installed xdg-desktop-portal 1.20 (I only read the docs/code of the `main` branch).

---------------------------------------------------------------------------------------------------------------------------------------------

## 9. Decisions for the user (before opening the batches)

1. Confirm **phase 1 = (a) + CLI**; (b)/(c) afterwards, separately.
2. Should the app **always** show its own Win11 dialog (including under GTK/Portal)? (I recommend yes; `EXPLORER_FILE_DIALOG=qt` as a fallback for one version.)
3. Memory of the **last folder per caller**: on or off by default? (I recommend off until the VM shows what Windows does; no recents list in any case.)
4. Remote (`sftp://`, `smb://`) already in phase 1 or in phase 2? (I recommend 2.)
5. Folder picker: modern (like `IFileOpenDialog`) or the old tree? (depends on question 1 of §7.)
6. i18n: accept real pt-BR + en/en_GB and the other languages falling back to the source until there is a translation?

## Sources read in this task
- Repository code (worktree `p8-w31-fd`, base c8aa05de) and `.deps/src/libfm-qt/src/{filedialog,filedialoghelper,pathedit}.*`.
- `https://flatpak.github.io/xdg-desktop-portal/docs/` : `doc-org.freedesktop.portal.FileChooser.html`, `doc-org.freedesktop.impl.portal.FileChooser.html`, `portals.conf.html`, `writing-a-new-backend.html`.
- `https://raw.githubusercontent.com/flatpak/xdg-desktop-portal/main/desktop-portal/xdp-portal-config.c` (`.portal` discovery, branch `main`).
- `https://doc.qt.io/qt-6/qfiledialog.html`, `https://doc.qt.io/qt-6/qpa.html`, and `src/gui/kernel/{qguiapplication,qplatformthemefactory}.cpp` from qtbase's `dev` branch (via raw.githubusercontent.com).
- System (read-only): `/usr/share/xdg-desktop-portal/{x-cinnamon-portals.conf,portals/*.portal}`, `/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.gtk.service`, `dpkg -l`, `busctl --user list`.
