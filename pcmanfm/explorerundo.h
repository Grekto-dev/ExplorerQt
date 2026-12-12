// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Undo / Redo of file operations (Ctrl+Z / Ctrl+Y, "Desfazer <op>" / "Refazer <op>" rows of the background menus), docs/fidelity/undo.md.
//
// One history per process, shared by every window (measured on Windows 11), kept in memory only. Each entry remembers the operation, the
// paths it touched and the FOLDERS it involved (rename/new/trash: the item's folder; move: source folder(s) and destination; copy: destination
// and source folder(s)). Owner's rule, stricter than Windows: an entry is undone/redone only while the folder shown by the active tab is one of
// the folders of the entry at the TOP of the stack; elsewhere Ctrl+Z does nothing and the menu row is hidden. Entries are never skipped: the
// top is always the next one.
//
// Safety: before acting, every item must still be where the entry left it (same inode for renames/moves/creations) and the place it goes back
// to must be free; nothing is ever overwritten (renameat2 RENAME_NOREPLACE, untrash only into a free path). When the state does not match,
// the box "Item Não Encontrado" (measured text) is shown and the entry is dropped. Undoing a copy or a creation moves the items to the Lixeira
// (never a permanent deletion, as Windows); undoing "move to the Lixeira" restores the same items from it. Only local (native) paths are
// recorded.
#include <QObject>
#include <QString>
#include <QStringList>
#include <QList>
#include <functional>
#include <libfm-qt6/core/filepath.h>

class QWidget;
class QAction;
class QMenu;
namespace Fm { class FileOperation; }

namespace ExplorerUndo {

enum class Kind { Rename, Move, Copy, New, Trash };

struct Item {
    QString from;          // Rename/Move: old path; Trash: original path
    QString to;            // Rename/Move: new path; Copy/New: the created path
    quint64 dev = 0, ino = 0;   // identity of the item at `to` (Rename/Move/Copy/New) when the entry was recorded
};

struct Entry {
    Kind kind = Kind::Rename;
    QList<Item> items;
    QStringList folders;   // the folders involved (clean absolute paths)
};

// ---- recording (call sites: short hooks)
void recordRename(const Fm::FilePath& from, const Fm::FilePath& to);   // renames of one event-loop turn = one entry (a multi-rename)
void recordCreated(const Fm::FilePath& path);                          // Novo > Pasta / file
Fm::FileOperation* watch(Fm::FileOperation* op, const Fm::FilePathList& srcs, const Fm::FilePath& destDir = Fm::FilePath());   // copy / move / trash (libfm's engine)
void paste(const Fm::FilePath& dest, QWidget* parent);                 // Ctrl+V: libfm's pasteFilesFromClipboard + watch()

// ---- state for the active folder
bool canUndo(const QString& folder);
bool canRedo(const QString& folder);
QString undoText(const QString& folder);   // "Desfazer Renomear" (empty when not available here)
QString redoText(const QString& folder);
bool undo(const QString& folder, QWidget* parent);   // false: nothing done (other folder, empty, refused)
bool redo(const QString& folder, QWidget* parent);
QString folderOf(const Fm::FilePath& path);         // local clean path of a shown folder (empty for non-local)

// ---- window integration
// Ctrl+Z / Ctrl+Y on `window`; `folder` returns the active tab's folder. Ignored while a text field has the focus (its own text undo wins).
void installShortcuts(QWidget* window, std::function<Fm::FilePath()> folder);
// "Desfazer X" / "Refazer X" rows for a background menu of `folder` (nullptr when not available).
QAction* undoAction(QMenu* menu, const Fm::FilePath& folder);
QAction* redoAction(QMenu* menu, const Fm::FilePath& folder);
// Lead rows of the command bar's "···" menu (measured: plain "Desfazer" / "Refazer", no shortcut text, then a divider); empty when neither is
// available in `folder`. The caller inserts them first and deletes them on the next opening.
QList<QAction*> moreMenuRows(QMenu* menu, const Fm::FilePath& folder);

// ---- tests
int undoCount();
int redoCount();
Entry topUndo();
void clear();
void setMessageHookForTests(std::function<void(const QString& title, const QString& text)> hook);
void flushPendingForTests();   // closes the coalesced rename group now

class Notifier : public QObject {
    Q_OBJECT
public:
    static Notifier* instance();
Q_SIGNALS:
    void changed();
};

} // namespace ExplorerUndo
