// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The Windows 11 "Novo" (New) submenu, ONE builder for every place that shows it: the modern and the classic context menu of the folder
// background, the classic menu of a selected folder and the command bar's "Novo" button (docs/fidelity/context-menu-modern-list.md, "Novo").
//
//   Pasta | Atalho | --- | Imagem de bitmap | Documento de Texto | Pasta compactada [| --- | the user's templates (XDG_TEMPLATES_DIR)]
//
// Every row creates its item in the folder AT ONCE (O_EXCL / mkdir: nothing is ever overwritten, a symbolic link with the target name is not
// followed) and opens the inline name editor in the list, like the rest of the app ("Novo(a) Imagem de bitmap.bmp", "... (2).bmp"). "Atalho"
// opens a small "Criar Atalho" dialog (location + Procurar..., name) and creates the same kind of shortcut as "Criar atalho" (a symbolic
// link). The rows are made when the submenu opens; the templates are read from libfm's Templates list, refreshed at every opening.
#include <QDialog>
#include <QString>
#include <functional>
#include <libfm-qt6/core/filepath.h>

class QAction;
class QLineEdit;
class QMenu;
class QPushButton;
class QWidget;
namespace Fm { class FolderView; }

namespace PCManFM {
namespace ExplorerNewMenu {

enum class Item { Folder, Shortcut, Bitmap, TextDocument, ZipFolder };

// Where the rows act. `dir` is read when a row is triggered / the menu opens (the command bar follows the current tab).
struct Target {
    std::function<Fm::FolderView*()> view;     // the list that shows `dir` (inline editing); may return nullptr
    std::function<Fm::FilePath()> dir;
    std::function<QWidget*()> dialogParent;
};

// Fills `menu` with the Windows rows when it is about to show (first time) and refreshes the template rows at every opening.
// `folderAction` / `textAction`: existing actions to use as the "Pasta" / "Documento de Texto" rows (the command bar's actionNewFolder /
// actionNewBlankFile keep their shortcuts and slots); the builder only relabels them and gives them their icon.
void install(QMenu* menu, Target target, QAction* folderAction = nullptr, QAction* textAction = nullptr);
// Puts our submenu in place of libfm's "Create New" one under `createAction` (Fm::FolderMenu / Fm::FileMenu). libfm's menu stays a hidden
// child (it keeps the shared Templates list alive, which spares a new scan of the templates folder at every right click).
void replaceLibfmMenu(QAction* createAction, Fm::FolderView* view, const Fm::FilePath& dir);
// Runs a pending fill now (tests, or a caller that wants to read the rows without opening the menu).
void fillNow(QMenu* menu);
// The menu `install` was called on (an objectName per row: explorerNewFolder, explorerNewShortcut, explorerNewBitmap, explorerNewText,
// explorerNewZip; templates: explorerNewTemplate, behind the separator explorerNewTemplatesSeparator).
bool isNewMenu(const QMenu* menu);

// Creates the item of `row` in `dir` (inline editor when `view` shows `dir`); Shortcut opens the dialog. false = nothing created.
bool create(Item row, Fm::FolderView* view, const Fm::FilePath& dir, QWidget* dialogParent);

// ---- "Criar Atalho" -----------------------------------------------------------------------------------------------------------------------
// Result of a shortcut request (the dialog's checks, usable without the dialog).
enum class ShortcutProblem { None, EmptyTarget, RemoteTarget, MissingTarget, BadName, Failed };
// Creates `dir/<name>` as a symbolic link to `target` (absolute; "~/" and a relative path are resolved, file:// accepted). A taken name gets
// " (2)", " (3)" ...; nothing is ever overwritten. `created` = the path made.
ShortcutProblem createShortcut(const QString& dir, const QString& target, const QString& name, QString* created = nullptr, QString* resolved = nullptr);
QString suggestedShortcutName(const QString& target);

class ShortcutDialog : public QDialog {
    Q_OBJECT
public:
    ShortcutDialog(const QString& dir, QWidget* parent = nullptr);
    QString createdPath() const { return created_; }
    QLineEdit* targetEdit() const { return target_; }
    QLineEdit* nameEdit() const { return name_; }
#ifdef EXPLORER_TEST_HOOKS
    // Replaces the file dialog of "Procurar..." (returns the chosen path, empty = cancelled).
    static void setBrowseHookForTests(std::function<QString()> hook);
#endif
public Q_SLOTS:
    void accept() override;
private:
    void browse();
    QString dir_;
    QString created_;
    QLineEdit* target_ = nullptr;
    QLineEdit* name_ = nullptr;
    QPushButton* finish_ = nullptr;
    bool nameEdited_ = false;
};

}  // namespace ExplorerNewMenu
}  // namespace PCManFM
