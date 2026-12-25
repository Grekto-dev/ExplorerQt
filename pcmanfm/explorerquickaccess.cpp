// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerquickaccess.h"
#include "application.h"
#include "explorerasyncsave.h"
#include "explorerlibraries.h"
#include "settings.h"

#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/filepath.h>

#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QSettings>
#include <QThread>

#include <algorithm>
#include <cstring>
#include <fcntl.h>
#include <gio/gio.h>
#include <sys/file.h>
#include <unistd.h>

namespace PCManFM {

namespace {

constexpr qint64 kMaxSettingsBytes = 4 * 1024 * 1024;
constexpr qint64 kMaxBookmarksBytes = 4 * 1024 * 1024;

QPointer<ExplorerQuickAccess> sInstance;

QString settingsFileOf(const QString& folder) { return folder + QStringLiteral("/settings.conf"); }

QStringList storedPlaces(const QString& folder) {
    return ExplorerQuickAccess::hiddenPlacesIn(ExplorerLibraries::readRegularFile(settingsFileOf(folder), kMaxSettingsBytes));
}

// ---- the bookmarks file --------------------------------------------------------------------------------------------------------------
struct Pinned {
    Fm::FilePath path;
    QString name;   // empty = the name of the folder
};

// "<URI> <name>" per line, as libfm and GTK write it
QList<Pinned> pinnedIn(const QByteArray& text) {
    QList<Pinned> out;
    for(const QByteArray& line : text.split('\n')) {
        const qsizetype space = line.indexOf(' ');
        const QByteArray uri = space < 0 ? line : line.left(space);
        if(!uri.isEmpty()) out.append({Fm::FilePath::fromUri(uri.constData()), space < 0 ? QString() : QString::fromUtf8(line.mid(space + 1))});
    }
    return out;
}

// Makes the list in memory say what the file says: another process may have written it a moment ago.
void adopt(Fm::Bookmarks& bookmarks, const QList<Pinned>& disk) {
    for(int i = 0; i < disk.size(); ++i) {
        const auto& items = bookmarks.items();
        size_t at = size_t(i);
        while(at < items.size() && !(items[at]->path() == disk[i].path && (disk[i].name.isEmpty() || items[at]->name() == disk[i].name))) ++at;
        if(at >= items.size()) bookmarks.insert(disk[i].path, disk[i].name, i);
        else if(at != size_t(i)) {
            const auto item = items[at];   // a copy: the list it is a reference into changes
            bookmarks.reorder(item, i);
        }
    }
    while(bookmarks.items().size() > size_t(disk.size())) {
        const auto last = bookmarks.items().back();
        bookmarks.remove(last);
    }
}

// One change of the pinned folders: read, changed and written under the lock.
template<class F> void editPinned(F&& change) {
    const auto bookmarks = Fm::Bookmarks::globalInstance();
    const QString file = QString::fromUtf8(bookmarks->bookmarksFile().localPath().get());
    const ExplorerFolderLock lock(QFileInfo(file).absolutePath());
    // libfm saves from the event loop: an edit made elsewhere in this process that still waits for its save is written first ...
    QCoreApplication::sendPostedEvents(bookmarks.get(), QEvent::MetaCall);
    if(QFileInfo::exists(file)) adopt(*bookmarks, pinnedIn(ExplorerLibraries::readRegularFile(file, kMaxBookmarksBytes)));
    change(*bookmarks);
    QMetaObject::invokeMethod(bookmarks.get(), "save", Qt::DirectConnection);
    // ... and the saves this edit queued are dropped: they would write the list again after the lock, over what another process did meanwhile
    QCoreApplication::removePostedEvents(bookmarks.get(), QEvent::MetaCall);
}

}  // namespace

// ---- the lock -------------------------------------------------------------------------------------------------------------------------
ExplorerFolderLock::ExplorerFolderLock(const QString& folder) : fd_(::open(QFile::encodeName(folder).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)) {
    // held for one read and one write; a process stopped while it holds it must not stop the others for ever
    for(int i = 0; fd_ >= 0 && i < 400 && ::flock(fd_, LOCK_EX | LOCK_NB) != 0; ++i) QThread::msleep(5);
}
ExplorerFolderLock::~ExplorerFolderLock() {
    if(fd_ >= 0) ::close(fd_);   // releases the lock
}

// ---- pinned folders -------------------------------------------------------------------------------------------------------------------
bool ExplorerQuickAccess::isPinned(const Fm::FilePath& path) {
    const auto bookmarks = Fm::Bookmarks::globalInstance();
    return std::any_of(bookmarks->items().cbegin(), bookmarks->items().cend(), [&path](const auto& item) { return item->path() == path; });
}

void ExplorerQuickAccess::pin(const Fm::FilePath& path) {
    if(!path || isPinned(path)) return;
    editPinned([&path](Fm::Bookmarks& bookmarks) {
        if(!isPinned(path)) bookmarks.insert(path, QString::fromUtf8(path.baseName().get()).replace(QLatin1Char('\n'), QLatin1Char(' ')), -1);
    });
}

void ExplorerQuickAccess::unpin(const Fm::FilePath& path) {
    if(!isPinned(path)) return;
    editPinned([&path](Fm::Bookmarks& bookmarks) {
        const auto items = bookmarks.items();
        for(const auto& item : items) if(item->path() == path) bookmarks.remove(item);
    });
}

bool ExplorerQuickAccess::movePinned(const Fm::FilePath& path, int from, int to) {
    const auto shown = Fm::Bookmarks::globalInstance()->items();
    if(from < 0 || to < 0 || from == to || size_t(from) >= shown.size() || size_t(to) >= shown.size() || shown[size_t(from)]->path() != path) return false;
    const Fm::FilePath target = shown[size_t(to)]->path();
    editPinned([&](Fm::Bookmarks& bookmarks) {
        const auto items = bookmarks.items();
        const auto find = [&items](const Fm::FilePath& wanted, int expected) {
            if(size_t(expected) < items.size() && items[size_t(expected)]->path() == wanted) return expected;
            for(size_t i = 0; i < items.size(); ++i) if(items[i]->path() == wanted) return int(i);
            return -1;
        };
        const int source = find(path, from), place = find(target, to);
        if(source >= 0 && place >= 0 && source != place) bookmarks.reorder(items[size_t(source)], place);
    });
    return true;
}

// ---- unpinned places ------------------------------------------------------------------------------------------------------------------
QStringList ExplorerQuickAccess::hiddenPlacesIn(const QByteArray& settingsText) {
    QByteArray value;
    bool inPlaces = false;
    for(const QByteArray& raw : settingsText.split('\n')) {
        const QByteArray line = raw.trimmed();
        if(line.startsWith('[')) inPlaces = line == "[Places]";
        else if(inPlaces && line.startsWith("HiddenPlaces=")) value = line.mid(13);
    }
    if(value.isEmpty() || value == "@Invalid()") return {};
    QStringList out;
    QByteArray item;     // UTF-8
    bool quoted = false, wasQuoted = false;
    const auto finish = [&] {
        QString text = QString::fromUtf8(wasQuoted ? item : item.trimmed());
        if(text.startsWith(QLatin1String("@@"))) text.remove(0, 1);
        if(!text.isEmpty() && !out.contains(text)) out << text;
        item.clear();
        wasQuoted = false;
    };
    for(qsizetype i = 0; i < value.size(); ++i) {
        const char c = value[i];
        if(c == '"') { quoted = !quoted; if(quoted) { wasQuoted = true; item = item.trimmed(); } }
        else if(c == ',' && !quoted) finish();
        else if(c == '\\' && i + 1 < value.size()) {
            const char e = value[++i];
            static const char from[] = "abfnrtv", to[] = "\a\b\f\n\r\t\v";
            if(e == 'x' || (e >= '0' && e <= '7')) {   // a UTF-16 unit
                const int base = e == 'x' ? 16 : 8;
                qsizetype end = e == 'x' ? i + 1 : i;
                uint code = 0;
                for(; end < value.size(); ++end) {
                    bool digit = false;
                    const uint d = value.mid(end, 1).toUInt(&digit, base);
                    if(!digit) break;
                    code = code * uint(base) + d;
                }
                i = end - 1;
                item += QString(QChar(char16_t(code))).toUtf8();
            }
            else if(const char* at = strchr(from, e)) item += to[at - from];
            else item += e;
        }
        else if(!(wasQuoted && !quoted)) item += c;   // what follows a closing quote up to the comma is blank
    }
    finish();
    return out;
}

ExplorerQuickAccess::ExplorerQuickAccess(QObject* parent) : QObject(parent) {}

ExplorerQuickAccess::~ExplorerQuickAccess() { unfollow(); }

ExplorerQuickAccess* ExplorerQuickAccess::instance() {
    if(!sInstance) sInstance = new ExplorerQuickAccess(QCoreApplication::instance());
    if(const QString folder = ExplorerLibraries::directory(); sInstance->folder_ != folder) {   // first use, or the application loaded another profile
        ExplorerAsyncSave::waitIdle();   // a write still queued is what must be read
        sInstance->unfollow();
        sInstance->folder_ = folder;
        sInstance->hidden_ = storedPlaces(folder);
    }
    return sInstance;
}

void ExplorerQuickAccess::setHidden(const QString& place, bool hidden) {
    if(place.isEmpty()) return;
    const bool was = hidden_.contains(place);
    if(hidden && !was) hidden_ << place;
    else if(!hidden) hidden_.removeAll(place);
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) app->settings().setHiddenPlace(place, hidden);
    if(was != hidden && ExplorerLibraries::keepsChoices()) {
        ++writing_;
        const bool deferred = ExplorerAsyncSave::run([folder = folder_, place, hidden] {
            QDir().mkpath(folder);
            {
                const ExplorerFolderLock lock(folder);
                QStringList stored = storedPlaces(folder);
                if(stored.contains(place) != hidden) {
                    if(hidden) stored << place;
                    else stored.removeAll(place);
                    QSettings settings(settingsFileOf(folder), QSettings::IniFormat);
                    settings.setValue(QStringLiteral("Places/HiddenPlaces"), stored);
                    settings.sync();   // under the lock: the other keys are the ones of the file as it is now
                }
            }
            if(auto* app = QCoreApplication::instance(); app && QThread::currentThread() != app->thread())
                QMetaObject::invokeMethod(app, [] { if(sInstance) sInstance->written(); }, Qt::QueuedConnection);
        });
        if(!deferred) written();
    }
    Q_EMIT hiddenChanged(hidden ? QStringList{place} : QStringList(), hidden ? QStringList() : QStringList{place});
}

void ExplorerQuickAccess::written() {
    --writing_;
    follow();   // the profile may have just been created
    if(writing_ == 0 && behind_) refresh();
}

void ExplorerQuickAccess::refresh() {
    behind_ = writing_ > 0;
    if(behind_) return;
    const QStringList now = storedPlaces(folder_);
    QStringList added, removed;
    for(const QString& place : now) if(!hidden_.contains(place)) added << place;
    for(const QString& place : std::as_const(hidden_)) if(!now.contains(place)) removed << place;
    hidden_ = now;
    if(added.isEmpty() && removed.isEmpty()) return;
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) {
        for(const QString& place : std::as_const(added)) app->settings().setHiddenPlace(place, true);
        for(const QString& place : std::as_const(removed)) app->settings().setHiddenPlace(place, false);
    }
    Q_EMIT hiddenChanged(added, removed);
}

// ---- following the profile ------------------------------------------------------------------------------------------------------------
void ExplorerQuickAccess::unfollow() {
    if(monitor_) {
        g_signal_handlers_disconnect_by_data(monitor_, this);
        g_file_monitor_cancel(monitor_);
        g_object_unref(monitor_);
    }
    monitor_ = nullptr;
    monitored_.clear();
}

void ExplorerQuickAccess::follow() {
    if(!ExplorerLibraries::keepsChoices() || monitored_ == folder_) return;
    // GLib looks for a missing folder again every few seconds: the nearest one that exists is followed instead, until the profile is created
    QString target = folder_;
    while(!QFileInfo(target).isDir() && target.size() > 1) target = QFileInfo(target).absolutePath();
    if(target == monitored_) return;
    unfollow();
    GFile* file = g_file_new_for_path(QFile::encodeName(target).constData());
    monitor_ = g_file_monitor_directory(file, G_FILE_MONITOR_WATCH_MOVES, nullptr, nullptr);
    g_object_unref(file);
    if(!monitor_) return;   // out of inotify instances: the pane shows what the profile said when it opened
    monitored_ = target;
    using Changed = void (*)(GFileMonitor*, GFile*, GFile*, GFileMonitorEvent, gpointer);
    const Changed changed = [](GFileMonitor*, GFile* file, GFile* other, GFileMonitorEvent event, gpointer self) {
        if(event == G_FILE_MONITOR_EVENT_CHANGED || event == G_FILE_MONITOR_EVENT_ATTRIBUTE_CHANGED) return;   // still being written
        for(GFile* f : {file, other}) {
            if(!f) continue;
            char* name = g_file_get_basename(f);
            static_cast<ExplorerQuickAccess*>(self)->onFileEvent(QString::fromUtf8(name));
            g_free(name);
        }
    };
    g_signal_connect(monitor_, "changed", G_CALLBACK(changed), this);
}

void ExplorerQuickAccess::onFileEvent(const QString& name) {
    if(monitored_ != folder_) {
        if(!QFileInfo(folder_).isDir()) return;
        // the profile was created: from now on it is followed itself (after this callback: the monitor is replaced)
        QMetaObject::invokeMethod(this, [this] { follow(); refresh(); ExplorerLibraries::instance()->refresh(); }, Qt::QueuedConnection);
        return;
    }
    if(name == QLatin1String("settings.conf")) {
        refresh();
        Q_EMIT settingsFileChanged();
    }
    else if(name == QLatin1String("libraries.json")) ExplorerLibraries::instance()->refresh();
}

}  // namespace PCManFM
