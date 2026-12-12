// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Windows 11 inline create / rename (lot L3, docs/fidelity/rename-inline.md; measurements: .state/p8/w8-ref/M-C/RESUMO.md).
//
//  * New > Folder / Text Document / templates create the item AT ONCE with the default name ("Nova pasta", "Nova pasta (2)", "Novo(a) Documento
//    de Texto.txt") and open the in-line editor of the list on it (name selected without the extension for a file). Esc keeps the default name.
//  * Rename (F2, menu, slow click) goes through the same editor: the characters \ / : * ? " < > | are refused with the 417 x 46 balloon (10 s),
//    a changed / removed extension asks "Renomear", a name that already exists asks "Renomear Arquivo" (or the folder merge confirmation) and a
//    failure of the file system opens the closest measured box ("Arquivo em Uso" / "Pasta em Uso", "Acesso Negado ...").
//  * NEVER overwrites: creation is O_EXCL / mkdir, renaming is renameat2(RENAME_NOREPLACE) (g_file_set_display_name off the local file system).
//    Names are bytes: an untouched non-UTF-8 name is never rewritten.
#include <libfm-qt6/core/filepath.h>

#include <QCoreApplication>
#include <QByteArray>
#include <QMargins>
#include <QObject>
#include <QPersistentModelIndex>
#include <QPixmap>
#include <QPoint>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QWidget>

#include <functional>
#include <memory>

class ExplorerMessageBox;
class QAbstractItemView;
class QEvent;
class QKeyEvent;
class QLineEdit;
class QTextEdit;
namespace Fm {
class FolderMenu;
class FolderView;
}

namespace ExplorerRename {

// ---- names ---------------------------------------------------------------------------------------------------------------------------
QString invalidCharacters();                       // \ / : * ? " < > |  (the Windows set the balloon names)
bool containsInvalidCharacter(const QString& text);
QString withoutInvalidCharacters(const QString& text);

enum class NameProblem { None, Empty, Dots, Separator, Nul, TooLong };
// FS-level checks of a name the user committed (bytes): empty, "." / "..", '/', NUL, more than 255 bytes.
NameProblem nameProblem(const QByteArray& name);

QString defaultFolderName(int n = 1);              // "Nova pasta", "Nova pasta (2)" ... (translated)
QString defaultBitmapFileName(int n = 1);          // "Novo(a) Imagem de bitmap.bmp" ... (translated)
QString defaultZipFileName(int n = 1);             // "Novo(a) Pasta compactada.zip" ... (translated)
QString templateBaseName(const QString& displayName);   // "Novo(a) <template name>" (translated)
QByteArray newBitmapBytes();                       // content of a new bitmap image: the smallest valid BMP (1x1 white, 24 bits, 58 bytes)
QByteArray newZipBytes();                          // content of a new compressed folder: an empty ZIP (End Of Central Directory, 22 bytes)
QString defaultTextFileName(int n = 1);            // "Novo(a) Documento de Texto.txt", "Novo(a) Documento de Texto (2).txt"
QString numberedName(const QString& base, const QString& extension, int n);   // n < 2: base+ext; else "base (n)ext"
QString extensionOf(const QString& name);          // ".txt"; empty when there is none or the name is a dotfile (".bashrc")
// Windows warns when the extension of a FILE (not a folder) that had one is changed or removed. Case-only changes are not a change.
bool extensionChangeNeedsWarning(const QString& oldName, const QString& newName, bool isDir);
// "Deseja renomear A como B?": the typed name with " (N)" before the extension, N the first free number from 2 (a typed " (k)" suffix is
// replaced). `exists` says whether a candidate name is taken.
QString suggestFreeName(const QString& typed, bool isDir, const std::function<bool(const QString&)>& exists);

// ---- file operations (never overwrite) ----------------------------------------------------------------------------------------------------
// Mapping of the failures of the file system to the boxes (docs/fidelity/rename-inline.md):
//   Exists -> "Renomear Arquivo" / merge confirmation | InUse (EBUSY, ETXTBSY, EXDEV, G_IO_ERROR_BUSY) -> "Arquivo em Uso" / "Pasta em Uso"
//   AccessDenied (EACCES, EPERM, EROFS, G_IO_ERROR_PERMISSION_DENIED / READ_ONLY) -> "Acesso Negado ..."   NameTooLong, NotFound, NoSpace, Other.
enum class Outcome { Ok, Exists, InUse, AccessDenied, NameTooLong, InvalidName, NotFound, NoSpace, Other };
Outcome outcomeForErrno(int err);
Outcome outcomeForGError(int domainIsGio, int code);   // code of G_IO_ERROR_*; domainIsGio = 0 maps to Other

struct OpResult {
    Outcome outcome = Outcome::Ok;
    int err = 0;                 // errno when known
    QString message;             // the system's message ("Permission denied" / GIO text)
    QByteArray name;             // the name that was created / renamed to (bytes)
    Fm::FilePath path;           // its path
    bool ok() const { return outcome == Outcome::Ok; }
};

enum class CreateKind { Folder, TextFile, FromTemplate, Bitmap, ZipFolder };   // Bitmap: 1x1 white BMP; ZipFolder: empty ZIP (22 bytes)
// Creates `dir/<default name>` for the first free number (atomically: mkdir / O_EXCL / copy without overwrite).
// For FromTemplate `templ` is the template file and `baseName`/`extension` the default name; for the other kinds they are filled in.
OpResult createEntry(CreateKind kind, const Fm::FilePath& dir, QString baseName = QString(), QString extension = QString(),
                     const Fm::FilePath& templ = Fm::FilePath());
// Renames without replacing anything: renameat2(RENAME_NOREPLACE) on a local file (a plain rename guarded by lstat on a file system without
// the flag), g_file_set_display_name elsewhere. The name is checked with nameProblem().
OpResult renameEntry(const Fm::FilePath& path, const QByteArray& newName);
bool pathExists(const Fm::FilePath& dir, const QByteArray& name);
// A real folder: lstat / G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS says directory (a symbolic link to a folder, pending or not, is NOT one).
bool isRealDirectory(const Fm::FilePath& path);
// Test seam: replaces the rename call made by commitRename (to inject EBUSY / EACCES, which a test cannot provoke on a plain directory).
using RenameFn = std::function<OpResult(const Fm::FilePath&, const QByteArray&)>;
void setRenameOverrideForTests(RenameFn fn);

// ---- boxes -----------------------------------------------------------------------------------------------------------------------------------
// Each builder returns the box ready to exec() (tests inspect it); the show* / ask* wrappers exec it.
struct FileFacts {                // what the "em uso" / "acesso negado" boxes show about the item
    QString name, type, created, modified;
    qint64 size = -1;
    bool isDir = false;
    QPixmap icon;
};
std::unique_ptr<ExplorerMessageBox> extensionChangeBox(QWidget* parent);                                   // "Renomear" (Yes/No)
std::unique_ptr<ExplorerMessageBox> renameExistsBox(QWidget* parent, const QString& oldName, const QString& suggested, bool isDir, bool targetIsDir);  // "Renomear Arquivo"/"Renomear Pasta"
std::unique_ptr<ExplorerMessageBox> mergeFolderBox(QWidget* parent, const FileFacts& existing, const FileFacts& moving);
std::unique_ptr<ExplorerMessageBox> inUseBox(QWidget* parent, const FileFacts& item, const QString& holder);   // "Arquivo em Uso" / "Pasta em Uso"
std::unique_ptr<ExplorerMessageBox> accessDeniedBox(QWidget* parent, const FileFacts& item, bool creating);
std::unique_ptr<ExplorerMessageBox> failureBox(QWidget* parent, Outcome outcome, const QString& detail, bool creating);   // the rest
// A batch of several renames that stopped half way (`renamed` of `total` done, `failed` could not be renamed, `untried` were never reached).
std::unique_ptr<ExplorerMessageBox> partialRenameBox(QWidget* parent, int renamed, int total, const QString& failed, const QStringList& untried);
FileFacts factsOf(const Fm::FilePath& path);
QString processHolding(const Fm::FilePath& path);       // best effort: name of a process of this user that has the item open / as cwd; empty if none

// ---- the balloon -----------------------------------------------------------------------------------------------------------------------------
// 417 x 46 px white balloon, 1 px black border, radius 5, arrow 13 px at body.x + 16, body 18 px under the editor and 34 px right of its left
// edge, text "Os nomes de arquivo não podem conter nenhum dos seguintes caracteres:" / "\ / : * ? \" < > |"; always light (Windows').
// A frameless tool-tip window that never takes the focus, hidden after 10 s (restarted by every new refusal).
class NameBalloon : public QWidget {
    Q_OBJECT
public:
    static constexpr int kBodyWidth = 417, kBodyHeight = 46, kArrow = 13, kArrowX = 16, kRadius = 5;
    static constexpr int kGapBelowEditor = 18, kOffsetX = 34, kDefaultDurationMs = 10000;
    explicit NameBalloon(QWidget* editor);
    ~NameBalloon() override;
    void showUnder(QWidget* editor);     // (re)positions, shows and restarts the timer
    QRect bodyRect() const;              // in global coordinates
    QPoint arrowTip() const;             // global
    bool arrowPointsUp() const { return !above_; }
    QStringList lines() const;
    QTimer* timer() { return &timer_; }
    static void setDurationMs(int ms);   // tests
protected:
    void paintEvent(QPaintEvent*) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    QSize bodySize() const;
    int linePitch() const;
    QMargins margins() const;
    void place();
    QPointer<QWidget> editor_;
    QTimer timer_;
    bool above_ = false;
    bool composited_ = true;
};
NameBalloon* balloonOf(QWidget* editor);   // the one attached to an editor (null when never shown)

// ---- the editor ------------------------------------------------------------------------------------------------------------------------------
enum class CommitResult { Unchanged, Done, KeepEditing, Cancelled };
// Everything that happens when the user confirms `newName` for the item `path` (checks, prompts, the rename itself). `finalPath` gets the path of
// the renamed item. Modal boxes run nested event loops. Folder merges are handed to the transfer engine and finish later.
CommitResult commitRename(QWidget* dialogParent, const Fm::FilePath& path, bool isDir, const QString& oldName, const QString& newName,
                          Fm::FilePath* finalPath = nullptr, NameProblem* problem = nullptr);

// Installed by View on every item editor (QLineEdit / QTextEdit): refuses the invalid characters (typed and pasted), shows the balloon and
// commits through commitRename on Enter / focus loss. Esc is left to the delegate. Deleted with the editor.
// Owner's requests (docs/fidelity/rename-inline.md §9): minimizing the window while the editor (or one of its boxes) is open ends the edit with the
// old name; Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z undo and redo the TEXT of the editor (its own history: typing runs and erasing runs are one step each,
// a refused character is no step, a paste is one step) and never reach the window's shortcuts while the editor has the focus.
class EditorFilter : public QObject {
    Q_OBJECT
public:
    EditorFilter(Fm::FolderView* view, QWidget* editor);
    ~EditorFilter() override;
    static void attach(Fm::FolderView* view, QObject* candidate);    // no-op for anything but a text editor of the list
    QWidget* editor() const { return editor_; }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    QString text() const;
    bool commit();                        // true: the editor was closed
    void closeEditor(bool focusList = false);
    void sanitize();
    void refuse();
    void fitWidth();                      // Windows' editor is as wide as its text (96 px for "Nova pasta"), not as the column
    void fitIconEditor();                 // icon modes: as wide as the plate, as tall as the whole name, over the rows below
    void cancelEdit();                    // ends the edit with the old name (as Esc), the focus on the list
    void focusListAfterClose();
    // ---- text undo (Ctrl+Z / Ctrl+Y) ----
    enum class UndoKey { None, Undo, Redo };
    static UndoKey undoKeyOf(const QKeyEvent* ke);
    void recordUndo();                    // after every accepted change of the text
    void stepUndo(int delta);             // -1 undo, +1 redo; past either end: nothing
    struct UndoState { QString text; int cursor = 0; };
    QList<UndoState> undo_;
    int undoAt_ = 0;
    enum class RunKind { None, Typing, Erasing };
    RunKind run_ = RunKind::None;          // the step at the top of the history can still grow with the next keystroke of the same kind
    int runAt_ = -1;                       // where the next keystroke of the run happens
    bool applyingUndo_ = false;
    QPointer<QWidget> window_;            // the editor's window: minimizing it ends the edit
    QPointer<Fm::FolderView> view_;
    QPointer<QWidget> editor_;
    QPersistentModelIndex index_;
    QPointer<QWidget> labelCover_;        // icon modes: hides the item's resting label under / around the box (Windows paints only the box)
    QString previous_;
    int fullWidth_ = 0, fullHeight_ = 0, fullTop_ = 0;   // the box the list gave the editor (the column, the row)
    bool fitting_ = false;
    bool busy_ = false, sanitizing_ = false, closing_ = false;   // closing_: the editor is on its way out (Esc / our own close): no commit
};

// ---- slow click -------------------------------------------------------------------------------------------------------------------------------
// Windows: a single click on the LABEL of the item that is already the only selected one and the current one (window active, no modifier, no
// drag) opens the rename editor once the double-click interval has passed without a second click (a double click still opens the item).
// View feeds the viewport's mouse events here (before its own plate routing re-sends them); the state lives in a small object parented to the
// item view, and its single-shot timer only runs between such a click and the end of the double-click interval.
void trackSlowClick(Fm::FolderView* view, QAbstractItemView* child, QEvent* event);
// The point is on the label of `index` (icon modes: inside the plate, below the icon; list and details: the name cell, past the icon).
bool slowClickOnLabel(QAbstractItemView* child, const QModelIndex& index, const QPoint& pos);

// ---- several items at once (F2 on a multiple selection) --------------------------------------------------------------------------------------
// MEASURED (Windows 11, .state/p8/w17-ref/1-rename-multi/RESUMO.md, 15 scenarios): F2 opens the editor ONLY on the item that has the focus (the others
// stay selected); Enter renames ALL the selected items at once (no box, no progress), Esc renames nothing. The typed name replaces the base name of
// each item, whose own extension stays; the order is the list's, circular from the focused item. When the selection holds 2 or more FILES with the
// same extension EVERY item gets " (n)" with a counter per extension (folders count apart), from 1; otherwise each item takes the first free
// name of its own ("novo", "novo (2)", ...). A name that exists outside the selection is skipped, without a box (never replaced).
// INFERRED (not measured): an extension typed in the editor (the focused item keeps its own: anything else renames only that item, with the
// usual "Renomear" question), an invalid name (the same balloon / box of the single rename, before anything is renamed), a name already taken
// by ANOTHER selected item (also skipped: every name that exists counts, so nothing is ever replaced and no item needs a temporary name),
// a failure of one item (its box, as in the single rename; the batch stops there and what was renamed stays), the selection afterwards.
// There is no undo in this app and none is promised; Windows asks nothing either, so no preview box (a decision, see docs/fidelity/rename-inline.md).
struct BatchItem {
    QString name;               // its current name
    bool isDir = false;         // a folder (a link to a folder looks like one): no extension, counted apart
};
struct BatchPlan {
    bool numbered = false;      // every item gets " (n)"
    QStringList names;          // the new name of each item, in the order of the input (equal to the old name: untouched)
};
// `items` in list order starting at the focused one (circular); `base` the typed name without the focused item's extension. `taken(name)` says
// whether a name exists in the folder (the item's own current name is never taken against itself).
BatchPlan planBatchRename(const QList<BatchItem>& items, const QString& base, const std::function<bool(const QString&)>& taken);
// What the editor holds for the focused item -> the base to apply: `typed` must keep the focused item's own extension (case aside). false otherwise
// (the extension was changed or added: a single rename with its own question).
bool batchBaseOf(const QString& focusedOldName, bool focusedIsDir, const QString& typed, QString* base);
struct BatchEntry {
    Fm::FilePath path;
    QString name;               // current name (the one the editor showed)
    bool isDir = false;
};
// Renames every entry (focused first, circular list order) to the names of the plan. All entries live in ONE folder. Stops at the first
// item that gives anything but Done / Unchanged. `renamed` (optional) gets the new paths.
CommitResult commitRenameMany(QWidget* dialogParent, const QList<BatchEntry>& entries, const QString& base, QList<Fm::FilePath>* renamed = nullptr);
// F2 with several items selected: the editor opens on the item with the focus (the current one, else the first), the selection stays.
bool editFocusedOfSelection(Fm::FolderView* view);

// ---- entry points used by the window ---------------------------------------------------------------------------------------------------------
// Creates in `dir` (the folder shown by `view`: the editor opens on the new item once the model has it; another folder: just created).
bool createAndEdit(Fm::FolderView* view, CreateKind kind, const Fm::FilePath& dir, const QString& baseName = QString(),
                   const QString& extension = QString(), const Fm::FilePath& templ = Fm::FilePath());
// Selects `path` in the list and opens its editor as soon as the model has it (immediately when it already does; gives up after 4 s).
void editWhenListed(Fm::FolderView* view, const Fm::FilePath& path);

}  // namespace ExplorerRename
