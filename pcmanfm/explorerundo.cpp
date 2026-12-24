// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerundo.h"
#include "explorerbounded.h"
#include "explorericons.h"
#include "explorerfileprompts.h"
#include "explorermessagebox.h"

#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/fileoperationjob.h>
#include <libfm-qt6/utilities.h>

#include <QAbstractSpinBox>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSet>
#include <QHash>
#include <QIcon>
#include <QKeySequence>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPointer>
#include <QShortcut>
#include <QTextEdit>
#include <QTimer>

#include <gio/gio.h>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

namespace ExplorerUndo {

namespace {

constexpr int kMaxEntries = 50;   // not measured on Windows (docs/fidelity/undo.md): a bound for memory

struct State {
    QList<Entry> undo, redo;
    QList<Item> pendingRenames;   // renames of the current event-loop turn (one multi-rename = one entry)
    bool flushQueued = false;
    int suppress = 0;             // > 0 while undo/redo itself runs operations: they are not recorded
    int running = 0;              // async undo/redo operations still running: Ctrl+Z waits for them
    std::function<void(const QString&, const QString&)> messageHook;
};
State& st() { static State s; return s; }

QString localOf(const Fm::FilePath& p) {
    if(!p || !p.isNative()) return QString();
    return QDir::cleanPath(QString::fromUtf8(p.localPath().get()));
}
QString parentOf(const QString& p) {
    const int i = p.lastIndexOf(QLatin1Char('/'));
    return i <= 0 ? QStringLiteral("/") : p.left(i);
}
QString baseOf(const QString& p) { return p.mid(p.lastIndexOf(QLatin1Char('/')) + 1); }
QByteArray enc(const QString& p) { return QFile::encodeName(p); }

bool lstatOf(const QString& p, struct stat* sb) { return ::lstat(enc(p).constData(), sb) == 0; }
bool isFree(const QString& p) { struct stat sb; return !lstatOf(p, &sb) && errno == ENOENT; }
bool identityOf(const QString& p, quint64* dev, quint64* ino) {
    struct stat sb;
    if(!lstatOf(p, &sb)) return false;
    *dev = quint64(sb.st_dev); *ino = quint64(sb.st_ino);
    return true;
}
// The item is still the one recorded (dev/ino 0 = identity unknown: existence only).
bool sameItem(const QString& p, quint64 dev, quint64 ino) {
    struct stat sb;
    if(!lstatOf(p, &sb)) return false;
    return (dev == 0 && ino == 0) || (quint64(sb.st_dev) == dev && quint64(sb.st_ino) == ino);
}
bool sameDevice(const QString& item, const QString& targetDir) {
    struct stat a, b;
    return lstatOf(item, &a) && ::stat(enc(targetDir).constData(), &b) == 0 && a.st_dev == b.st_dev;
}
// Never overwrites: RENAME_NOREPLACE; a filesystem without it gets a free-check right before a plain rename.
bool renameNoReplace(const QString& from, const QString& to) {
    const QByteArray f = enc(from), t = enc(to);
#ifdef RENAME_NOREPLACE
    if(::renameat2(AT_FDCWD, f.constData(), AT_FDCWD, t.constData(), RENAME_NOREPLACE) == 0) return true;
    if(errno != EINVAL && errno != ENOSYS) return false;
#endif
    if(!isFree(to)) return false;
    return ::rename(f.constData(), t.constData()) == 0;
}

void appendFolder(QStringList& folders, const QString& f) { if(!f.isEmpty() && !folders.contains(f)) folders << f; }

void changed() { Q_EMIT Notifier::instance()->changed(); }

void push(Entry e) {
    if(e.items.isEmpty()) return;
    st().undo.append(std::move(e));
    while(st().undo.size() > kMaxEntries) st().undo.removeFirst();
    st().redo.clear();   // a new operation clears the redo list (measured)
    changed();
}

void flushRenames() {
    State& s = st();
    s.flushQueued = false;
    if(s.pendingRenames.isEmpty()) return;
    Entry e;
    e.kind = Kind::Rename;
    e.items = s.pendingRenames;
    s.pendingRenames.clear();
    for(const Item& it : e.items) appendFolder(e.folders, parentOf(it.to));
    push(std::move(e));
}

QString kindName(Kind k) {
    switch(k) {
    case Kind::Rename: return QCoreApplication::translate("ExplorerUndo", "Renomear");
    case Kind::Move: return QCoreApplication::translate("ExplorerUndo", "Mover");
    case Kind::Copy: return QCoreApplication::translate("ExplorerUndo", "Copiar");
    case Kind::New: return QCoreApplication::translate("ExplorerUndo", "Novo");
    case Kind::Trash: return QCoreApplication::translate("ExplorerUndo", "Excluir");
    }
    return QString();
}

void showMessage(QWidget* parent, const QString& title, const QString& text) {
    if(st().messageHook) { st().messageHook(title, text); return; }
    ExplorerMessageBox::warning(parent, title, text);
}
// Measured box of Windows 11 when the item is gone ("Item Não Encontrado"); Windows offers "Tentar novamente": here the entry is dropped.
void missingBox(QWidget* parent, const QString& path) {
    showMessage(parent, QCoreApplication::translate("ExplorerUndo", "Item Não Encontrado"),
                QCoreApplication::translate("ExplorerUndo", "Não foi possível localizar este item") + QStringLiteral("\n\n") +
                QCoreApplication::translate("ExplorerUndo", "Ele não está mais localizado em %1. Verifique o local do item e tente novamente.")
                    .arg(QDir::toNativeSeparators(parentOf(path))));
}
void occupiedBox(QWidget* parent, const QString& path) {
    showMessage(parent, QCoreApplication::translate("ExplorerUndo", "Não é possível desfazer"),
                QCoreApplication::translate("ExplorerUndo", "Já existe um item chamado \"%1\" neste local. Nada foi substituído.").arg(baseOf(path)));
}

void trackRunning(Fm::FileOperation* op) {
    if(!op) return;
    ++st().running;
    QObject::connect(op, &QObject::destroyed, Notifier::instance(), [] { if(st().running > 0) --st().running; changed(); });
}

// The items of the Lixeira whose original path is one of `wanted` (the newest deletion of each). Empty result path = not in the Lixeira.
QHash<QString, Fm::FilePath> findInTrash(const QStringList& wanted) {
    QHash<QString, Fm::FilePath> found;
    QHash<QString, QString> dateOf;
    GFile* trash = g_file_new_for_uri("trash:///");
    GFileEnumerator* en = g_file_enumerate_children(trash, "standard::name,trash::orig-path,trash::deletion-date", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS,
                                                    nullptr, nullptr);
    if(en) {
        while(GFileInfo* info = g_file_enumerator_next_file(en, nullptr, nullptr)) {
            const char* orig = g_file_info_get_attribute_byte_string(info, "trash::orig-path");
            const QString o = orig ? QDir::cleanPath(QFile::decodeName(orig)) : QString();
            if(!o.isEmpty() && wanted.contains(o)) {
                const char* d = g_file_info_get_attribute_string(info, "trash::deletion-date");
                const QString date = d ? QString::fromLatin1(d) : QString();
                if(!found.contains(o) || date >= dateOf.value(o)) {
                    GFile* child = g_file_get_child(en ? g_file_enumerator_get_container(en) : trash, g_file_info_get_name(info));
                    found.insert(o, Fm::FilePath(child, false));
                    dateOf.insert(o, date);
                }
            }
            g_object_unref(info);
        }
        g_file_enumerator_close(en, nullptr, nullptr);
        g_object_unref(en);
    }
    g_object_unref(trash);
    return found;
}

// Puts `paths` (original places) back from the Lixeira through libfm's untrash job (progress, no GUI wait). false: refused (box shown).
bool restoreFromTrash(const QStringList& paths, QWidget* parent) {
    const auto found = findInTrash(paths);
    for(const QString& p : paths) if(!found.contains(p)) { missingBox(parent, p); return false; }
    for(const QString& p : paths) if(!isFree(p)) { occupiedBox(parent, p); return false; }
    Fm::FilePathList list;
    for(const QString& p : paths) list.push_back(found.value(p));
    ++st().suppress;
    Fm::FileOperation* op = Fm::FileOperation::unTrashFiles(list, parent);
    --st().suppress;
    trackRunning(op);
    return true;
}

bool sendToTrash(const QStringList& paths, QWidget* parent) {
    Fm::FilePathList list;
    for(const QString& p : paths) list.push_back(Fm::FilePath::fromLocalPath(enc(p).constData()));
    ++st().suppress;
    Fm::FileOperation* op = PCManFM::ExplorerFilePrompts::trashFiles(list, false, parent);
    --st().suppress;
    trackRunning(op);
    return true;
}

// Moves cur[i] -> target[i] (rename/move undo or redo). Same device: renameat2 NOREPLACE at once; other device: libfm's move job.
bool moveBack(const QList<Item>& items, bool backwards, QWidget* parent, QList<Item>* updated) {
    for(const Item& it : items) {
        const QString cur = backwards ? it.to : it.from, target = backwards ? it.from : it.to;
        if(!sameItem(cur, it.dev, it.ino)) { missingBox(parent, cur); return false; }
        if(!isFree(target)) { occupiedBox(parent, target); return false; }
    }
    Fm::FilePathList srcs, dests;
    for(int i = items.size() - 1; i >= 0; --i) {   // reverse order: a chain a->b, b->c goes back c->b, b->a
        Item it = items.at(i);
        const QString cur = backwards ? it.to : it.from, target = backwards ? it.from : it.to;
        if(sameDevice(cur, parentOf(target))) {
            if(!renameNoReplace(cur, target)) { occupiedBox(parent, target); return false; }
        }
        else {
            srcs.push_back(Fm::FilePath::fromLocalPath(enc(cur).constData()));
            dests.push_back(Fm::FilePath::fromLocalPath(enc(target).constData()));
            it.dev = it.ino = 0;   // a cross-device move makes a new inode: existence only from now on
        }
        (*updated)[i] = it;
    }
    if(!srcs.empty()) {
        ++st().suppress;
        Fm::FileOperation* op = Fm::FileOperation::moveFiles(srcs, dests, parent);
        --st().suppress;
        trackRunning(op);
    }
    return true;
}

// Runs one entry backwards (undo) or forwards (redo). false: refused, the entry is dropped.
bool apply(Entry& e, bool backwards, QWidget* parent) {
    switch(e.kind) {
    case Kind::Rename:
    case Kind::Move: {
        QList<Item> updated = e.items;
        if(!moveBack(e.items, backwards, parent, &updated)) return false;
        e.items = updated;
        return true;
    }
    case Kind::Copy:
    case Kind::New: {
        QStringList paths;
        for(const Item& it : e.items) paths << it.to;
        if(backwards) {
            for(const Item& it : e.items) if(!sameItem(it.to, it.dev, it.ino)) { missingBox(parent, it.to); return false; }
            return sendToTrash(paths, parent);   // the copies / new items go to the Lixeira, never a permanent deletion (measured)
        }
        return restoreFromTrash(paths, parent);
    }
    case Kind::Trash: {
        QStringList paths;
        for(const Item& it : e.items) paths << it.from;
        if(backwards) return restoreFromTrash(paths, parent);
        for(const Item& it : e.items) if(!sameItem(it.from, 0, 0)) { missingBox(parent, it.from); return false; }
        return sendToTrash(paths, parent);
    }
    }
    return false;
}

bool textHasFocus() {
    QWidget* f = QApplication::focusWidget();
    return qobject_cast<QLineEdit*>(f) || qobject_cast<QAbstractSpinBox*>(f) || qobject_cast<QTextEdit*>(f) || qobject_cast<QPlainTextEdit*>(f);
}

bool involves(const Entry& e, const QString& folder) { return !folder.isEmpty() && e.folders.contains(folder); }

struct Pending {   // a watched transfer
    Fm::FileOperation::Type type = Fm::FileOperation::Copy;
    QStringList srcs;
    QString dest;
    QList<bool> existedBefore;
    QList<Item> trashed;   // Trash: identity before the operation
    QHash<QString, QString> renamedTo;   // conflict answered with "rename": src -> new destination
    QSet<QString> conflicted;
};

} // namespace

Notifier* Notifier::instance() { static Notifier n; return &n; }

QString folderOf(const Fm::FilePath& path) { return localOf(path); }

void recordRename(const Fm::FilePath& from, const Fm::FilePath& to) {
    const QString f = localOf(from), t = localOf(to);
    if(f.isEmpty() || t.isEmpty() || f == t || st().suppress) return;
    Item it;
    it.from = f; it.to = t;
    if(!identityOf(t, &it.dev, &it.ino)) return;
    st().pendingRenames << it;
    if(!st().flushQueued) {
        st().flushQueued = true;
        QTimer::singleShot(0, Notifier::instance(), [] { flushRenames(); });
    }
}

void recordCreated(const Fm::FilePath& path) {
    const QString p = localOf(path);
    if(p.isEmpty() || st().suppress) return;
    flushRenames();
    Entry e;
    e.kind = Kind::New;
    Item it;
    it.to = p;
    if(!identityOf(p, &it.dev, &it.ino)) return;
    e.items << it;
    e.folders << parentOf(p);
    push(std::move(e));
}

Fm::FileOperation* watch(Fm::FileOperation* op, const Fm::FilePathList& srcs, const Fm::FilePath& dest) {
    if(!op || st().suppress) return op;
    auto ctx = std::make_shared<Pending>();
    ctx->type = op->type();
    if(ctx->type != Fm::FileOperation::Copy && ctx->type != Fm::FileOperation::Move && ctx->type != Fm::FileOperation::Trash) return op;
    for(const auto& s : srcs) {
        const QString p = localOf(s);
        if(p.isEmpty()) return op;   // remote / virtual: not recorded
        ctx->srcs << p;
    }
    if(ctx->type == Fm::FileOperation::Trash) {
        for(const QString& p : ctx->srcs) { Item it; it.from = p; identityOf(p, &it.dev, &it.ino); ctx->trashed << it; }
    }
    else {
        ctx->dest = localOf(dest);
        if(ctx->dest.isEmpty()) return op;
        // What is already there. A library the user chose (or a remote folder) may never answer: it is looked at off the GUI thread for a
        // moment only, and a destination that stays silent is not recorded for Undo.
        const auto existing = [srcs = ctx->srcs, to = ctx->dest] {
            QList<bool> out;
            for(const QString& p : srcs) out << !isFree(to + QLatin1Char('/') + baseOf(p));
            return out;
        };
        if(PCManFM::explorerMayHang(ctx->dest)) {
            auto answer = std::make_shared<QList<bool>>();
            if(!PCManFM::explorerRunBounded([answer, existing] { *answer = existing(); }, 150)) return op;
            ctx->existedBefore = *answer;
        }
        else ctx->existedBefore = existing();
        if(auto* job = op->job()) {
            // Runs after libfm's own handler (connected first): reads the answer the conflict box gave.
            QObject::connect(job, &Fm::FileOperationJob::fileExists, Notifier::instance(),
                             [ctx](const Fm::FileInfo& src, const Fm::FileInfo&, Fm::FileOperationJob::FileExistsAction& response, Fm::FilePath& newDest) {
                                 const QString s = localOf(src.path());
                                 ctx->conflicted.insert(s);
                                 if(response == Fm::FileOperationJob::RENAME && newDest) ctx->renamedTo.insert(s, localOf(newDest));
                             }, Qt::BlockingQueuedConnection);
        }
    }
    QObject::connect(op, &Fm::FileOperation::finished, Notifier::instance(), [ctx] {
        flushRenames();
        Entry e;
        if(ctx->type == Fm::FileOperation::Trash) {
            e.kind = Kind::Trash;
            for(const Item& it : ctx->trashed) if(isFree(it.from)) { e.items << it; appendFolder(e.folders, parentOf(it.from)); }
            push(std::move(e));
            return;
        }
        e.kind = ctx->type == Fm::FileOperation::Move ? Kind::Move : Kind::Copy;
        for(int i = 0; i < ctx->srcs.size(); ++i) {
            const QString& s = ctx->srcs.at(i);
            QString created;
            if(ctx->renamedTo.contains(s)) created = ctx->renamedTo.value(s);
            else if(!ctx->conflicted.contains(s) && !ctx->existedBefore.value(i)) created = ctx->dest + QLatin1Char('/') + baseOf(s);
            if(created.isEmpty() || created == s) continue;   // overwritten / skipped: never undone (the old item is gone)
            Item it;
            it.from = s; it.to = created;
            if(!identityOf(created, &it.dev, &it.ino)) continue;
            if(e.kind == Kind::Move && !isFree(s)) continue;
            e.items << it;
            appendFolder(e.folders, parentOf(s));
        }
        appendFolder(e.folders, ctx->dest);
        push(std::move(e));
    });
    return op;
}

void paste(const Fm::FilePath& destPath, QWidget* parent) {
    // libfm's pasteFilesFromClipboard, plus watch(): same clipboard formats and the same "keep a cut selection until the move succeeded" rule.
    QClipboard* clipboard = QApplication::clipboard();
    const QMimeData* data = clipboard->mimeData();
    if(!data) return;
    Fm::FilePathList paths;
    bool isCut = false;
    if(data->hasFormat(QStringLiteral("x-special/gnome-copied-files"))) {
        QByteArray gnome = data->data(QStringLiteral("x-special/gnome-copied-files"));
        const int eol = gnome.indexOf('\n');
        if(eol >= 0) {
            isCut = gnome.left(eol) == "cut";
            paths = Fm::pathListFromUriList(gnome.mid(eol + 1).constData());
        }
    }
    if(paths.empty() && data->hasUrls()) {
        paths = Fm::pathListFromQUrls(data->urls());
        const QByteArray cut = data->data(QStringLiteral("application/x-kde-cutselection"));
        isCut = !cut.isEmpty() && cut.at(0) == '1';
    }
    if(paths.empty()) return;
    if(!isCut) { watch(Fm::FileOperation::copyFiles(paths, destPath, parent), paths, destPath); return; }
    const QByteArray signature = data->data(QStringLiteral("x-special/gnome-copied-files")) + data->data(QStringLiteral("text/uri-list"));
    if(auto* op = watch(Fm::FileOperation::moveFiles(paths, destPath, parent), paths, destPath)) {
        QObject::connect(op, &Fm::FileOperation::finished, clipboard, [op, clipboard, signature] {
            const QMimeData* current = clipboard->mimeData();
            if(!op->hadErrors() && !op->isCancelled() && current &&
               current->data(QStringLiteral("x-special/gnome-copied-files")) + current->data(QStringLiteral("text/uri-list")) == signature)
                clipboard->clear(QClipboard::Clipboard);
        });
    }
}

bool canUndo(const QString& folder) { flushRenames(); return !st().undo.isEmpty() && st().running == 0 && involves(st().undo.last(), folder); }
bool canRedo(const QString& folder) { flushRenames(); return !st().redo.isEmpty() && st().running == 0 && involves(st().redo.last(), folder); }

QString undoText(const QString& folder) {
    return canUndo(folder) ? QCoreApplication::translate("ExplorerUndo", "&Desfazer %1").arg(kindName(st().undo.last().kind)) : QString();
}
QString redoText(const QString& folder) {
    return canRedo(folder) ? QCoreApplication::translate("ExplorerUndo", "&Refazer %1").arg(kindName(st().redo.last().kind)) : QString();
}

bool undo(const QString& folder, QWidget* parent) {
    if(!canUndo(folder)) return false;   // owner's rule: only inside one of the involved folders; the top is never skipped
    Entry e = st().undo.takeLast();
    const bool ok = apply(e, true, parent);
    if(ok) st().redo.append(std::move(e));
    changed();
    return ok;
}

bool redo(const QString& folder, QWidget* parent) {
    if(!canRedo(folder)) return false;
    Entry e = st().redo.takeLast();
    const bool ok = apply(e, false, parent);
    if(ok) st().undo.append(std::move(e));
    changed();
    return ok;
}

void installShortcuts(QWidget* window, std::function<Fm::FilePath()> folder) {
    auto bind = [window, folder](QKeySequence keys, bool isUndo) {
        auto* sc = new QShortcut(keys, window);
        sc->setObjectName(isUndo ? QStringLiteral("explorerUndoShortcut") : QStringLiteral("explorerRedoShortcut"));
        sc->setContext(Qt::WindowShortcut);
        QObject::connect(sc, &QShortcut::activated, window, [window, folder, isUndo] {
            if(textHasFocus()) return;   // the address box, the search box and the rename editor keep their own text undo
            const QString f = folderOf(folder());
            if(isUndo) undo(f, window); else redo(f, window);
        });
    };
    bind(QKeySequence(Qt::CTRL | Qt::Key_Z), true);
    bind(QKeySequence(Qt::CTRL | Qt::Key_Y), false);
}

static QAction* rowAction(QMenu* menu, const Fm::FilePath& folderPath, bool isUndo) {
    const QString folder = folderOf(folderPath);
    const QString text = isUndo ? undoText(folder) : redoText(folder);
    if(!menu || text.isEmpty()) return nullptr;
    auto* a = new QAction(text, menu);
    a->setObjectName(isUndo ? QStringLiteral("explorerUndo") : QStringLiteral("explorerRedo"));
    a->setShortcut(isUndo ? QKeySequence(Qt::CTRL | Qt::Key_Z) : QKeySequence(Qt::CTRL | Qt::Key_Y));
    a->setShortcutContext(Qt::WidgetShortcut);   // shown in the row; the window's QShortcut does the work
    a->setShortcutVisibleInContextMenu(true);
    QPointer<QMenu> owner(menu);
    QObject::connect(a, &QAction::triggered, menu, [owner, folder, isUndo] {
        QWidget* parent = owner ? owner->parentWidget() : nullptr;
        if(parent) parent = parent->window();
        if(isUndo) undo(folder, parent); else redo(folder, parent);
    });
    return a;
}
QAction* undoAction(QMenu* menu, const Fm::FilePath& folder) { return rowAction(menu, folder, true); }
QAction* redoAction(QMenu* menu, const Fm::FilePath& folder) { return rowAction(menu, folder, false); }

QList<QAction*> moreMenuRows(QMenu* menu, const Fm::FilePath& folderPath) {
    QList<QAction*> rows;
    const QString folder = folderOf(folderPath);
    if(!menu) return rows;
    QPointer<QMenu> owner(menu);
    const auto row = [&](bool isUndo) {
        // measured: both rows carry the undo/redo glyph. The Windows icon package (Hayden) has no such glyph and the redraw has none
        // either, so both themes answer with the Fluent "Arrow Undo"/"Arrow Redo" (ExplorerIcons: same engine, size and colours as the
        // other rows of the menu, light/dark at every paint). QIcon::fromTheme("edit-undo") was null in the app's own themes.
        auto* a = new QAction(PCManFM::ExplorerIcons::icon(isUndo ? QStringLiteral("undo") : QStringLiteral("redo")),
                              isUndo ? QCoreApplication::translate("ExplorerUndo", "Desfazer") : QCoreApplication::translate("ExplorerUndo", "Refazer"), menu);
        a->setObjectName(isUndo ? QStringLiteral("explorerMoreUndo") : QStringLiteral("explorerMoreRedo"));
        QObject::connect(a, &QAction::triggered, menu, [owner, folder, isUndo] {
            QWidget* parent = owner ? owner->parentWidget() : nullptr;
            if(parent) parent = parent->window();
            if(isUndo) undo(folder, parent); else redo(folder, parent);
        });
        rows << a;
    };
    if(canUndo(folder)) row(true);
    if(canRedo(folder)) row(false);
    if(!rows.isEmpty()) {
        auto* separator = new QAction(menu);
        separator->setSeparator(true);
        rows << separator;
    }
    return rows;
}

int undoCount() { flushRenames(); return st().undo.size(); }
int redoCount() { flushRenames(); return st().redo.size(); }
Entry topUndo() { flushRenames(); return st().undo.isEmpty() ? Entry() : st().undo.last(); }
void clear() { st().undo.clear(); st().redo.clear(); st().pendingRenames.clear(); changed(); }
void setMessageHookForTests(std::function<void(const QString&, const QString&)> hook) { st().messageHook = std::move(hook); }
void flushPendingForTests() { flushRenames(); }

} // namespace ExplorerUndo
