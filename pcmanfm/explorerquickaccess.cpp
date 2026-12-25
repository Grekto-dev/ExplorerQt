// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerquickaccess.h"
#include "application.h"
#include "explorerasyncsave.h"
#include "explorerlegacymigration.h"
#include "explorerlibraries.h"
#include "explorersafetext.h"
#include "settings.h"

#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/filepath.h>

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QPointer>
#include <QSettings>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <gio/gio.h>
#include <optional>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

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

// What saving the list writes, byte for byte (Fm::Bookmarks::save).
QByteArray textOf(const Fm::Bookmarks& bookmarks) {
    QByteArray text;
    for(const auto& item : bookmarks.items()) text += QByteArray(item->path().uri().get()) + ' ' + item->name().toUtf8() + '\n';
    return text;
}

// The text of the file (empty when there is none); nothing when it is there and cannot be read.
std::optional<QByteArray> textIn(const QString& file) {
    const QFileInfo info(file);
    if(!info.exists()) return QByteArray();
    const QByteArray text = ExplorerLibraries::readRegularFile(file, kMaxBookmarksBytes);
    if(text.isEmpty() && (!info.isReadable() || info.size() > 0)) return std::nullopt;
    return text;
}

// ---- which file ------------------------------------------------------------------------------------------------------------------------
// Fm::Bookmarks takes gtk-3.0/bookmarks when it holds an entry and ~/.gtk-bookmarks otherwise, once, when it is created. A process that starts
// after the last favourite was removed then works on another file than the ones already running: what it pins is not seen by them, and is gone as
// soon as one of them pins something. No content of the file avoids that (libfm looks at the entries, and an entry is a row in every program), so
// the instance is put on the right file here. The members are reached through explicit instantiations, where access is not checked ([temp.spec]):
// nothing of libfm is patched, and a libfm without them does not compile.
template<class Tag, typename Tag::Type member> struct Reach { friend typename Tag::Type reach(Tag) { return member; } };
struct FileOf { using Type = Fm::FilePath Fm::Bookmarks::*; friend Type reach(FileOf); };
struct MonitorOf { using Type = Fm::GObjectPtr<GFileMonitor> Fm::Bookmarks::*; friend Type reach(MonitorOf); };
struct QueuedOf { using Type = bool Fm::Bookmarks::*; friend Type reach(QueuedOf); };
struct ReloadOf { using Type = void (*)(GFileMonitor*, GFile*, GFile*, GFileMonitorEvent, Fm::Bookmarks*); friend Type reach(ReloadOf); };
template struct Reach<FileOf, &Fm::Bookmarks::file_>;
template struct Reach<MonitorOf, &Fm::Bookmarks::mon>;
template struct Reach<QueuedOf, &Fm::Bookmarks::idle_handler>;
template struct Reach<ReloadOf, &Fm::Bookmarks::_onFileChanged>;

// The list is read again, as when the file changes.
void reload(Fm::Bookmarks& bookmarks) { reach(ReloadOf())(nullptr, nullptr, nullptr, G_FILE_MONITOR_EVENT_CHANGED, &bookmarks); }

// The save libfm queued is not made (it may queue the next one).
void dropQueuedSave(Fm::Bookmarks& bookmarks) {
    QCoreApplication::removePostedEvents(&bookmarks, QEvent::MetaCall);
    bookmarks.*reach(QueuedOf()) = false;
}

QString gtkBookmarks() { return QString::fromUtf8(g_get_user_config_dir()) + QStringLiteral("/gtk-3.0/bookmarks"); }
QString legacyBookmarks() { return QString::fromUtf8(g_get_home_dir()) + QStringLiteral("/.gtk-bookmarks"); }

// The file in use: gtk-3.0/bookmarks when it holds an entry (or cannot be read), as for libfm and GTK. While it is empty, the one written last:
// an older file with entries is left from other times when the newer one was emptied after it, and is the one in use when it was written since
// (until 0.4.1 the favourites went there whenever the newer one was empty). Without a gtk-3.0/bookmarks it is the older one, existing or not.
QString bookmarksInUse() {
    const QString gtk = gtkBookmarks(), legacy = legacyBookmarks();
    struct stat a {}, b {};
    if(::stat(QFile::encodeName(gtk).constData(), &a) != 0) return legacy;
    if(const auto text = textIn(gtk); !text || !pinnedIn(*text).isEmpty()) return gtk;
    if(::stat(QFile::encodeName(legacy).constData(), &b) != 0) return gtk;
    return std::pair(b.st_mtim.tv_sec, b.st_mtim.tv_nsec) >= std::pair(a.st_mtim.tv_sec, a.st_mtim.tv_nsec) ? legacy : gtk;
}

constexpr int kInterfaceWaitMs = 200;   // the longest the interface stands still for a lock somebody else holds
constexpr int kRetryMs = 250;
constexpr int kMaxTries = 40;           // then it is written without the lock: its holder is stopped or stuck

bool onInterfaceThread() { return QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread(); }

void storeHidden(const QString& folder, const QString& place, bool hidden) {
    QStringList stored = storedPlaces(folder);
    if(stored.contains(place) == hidden) return;
    if(hidden) stored << place;
    else stored.removeAll(place);
    QSettings settings(settingsFileOf(folder), QSettings::IniFormat);
    settings.setValue(QStringLiteral("Places/HiddenPlaces"), stored);
    settings.sync();   // under the lock: the other keys are the ones of the file as it is now
}

}  // namespace

// ---- the lock -------------------------------------------------------------------------------------------------------------------------
ExplorerFolderLock::ExplorerFolderLock(const QString& folder, int waitMs) : fd_(::open(QFile::encodeName(folder).constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC)) {
    // held for one read and one write; a process stopped while it holds it must not stop the others for ever, nor the interface for long
    if(waitMs < 0) waitMs = onInterfaceThread() ? kInterfaceWaitMs : 2000;
    QElapsedTimer clock;
    clock.start();
    while(fd_ >= 0 && ::flock(fd_, LOCK_EX | LOCK_NB) != 0) {
        if(errno != EWOULDBLOCK && errno != EINTR) break;   // a file system without locks
        if(clock.elapsed() >= waitMs) { busy_ = true; break; }
        QThread::msleep(5);
    }
}
ExplorerFolderLock::~ExplorerFolderLock() {
    if(fd_ >= 0) ::close(fd_);   // releases the lock
}

// ---- pinned folders -------------------------------------------------------------------------------------------------------------------
void ExplorerQuickAccess::useRightBookmarks() {
    if(!bookmarks_) bookmarks_ = Fm::Bookmarks::globalInstance();   // held from now on: another instance would choose its file again
    const QString file = bookmarksInUse();
    const Fm::FilePath path = Fm::FilePath::fromLocalPath(QFile::encodeName(file).constData());
    Fm::Bookmarks& bookmarks = *bookmarks_;
    if(!(bookmarks.*reach(FileOf()) == path)) {
        QCoreApplication::sendPostedEvents(&bookmarks, QEvent::MetaCall);   // an edit that waits for its save belongs to the other file
        bookmarks.*reach(FileOf()) = path;
        auto& monitor = bookmarks.*reach(MonitorOf());
        if(monitor) g_signal_handlers_disconnect_by_data(monitor.get(), &bookmarks);
        monitor = Fm::GObjectPtr<GFileMonitor>{g_file_monitor_file(path.gfile().get(), G_FILE_MONITOR_NONE, nullptr, nullptr), false};
        if(monitor) g_signal_connect(monitor.get(), "changed", G_CALLBACK(reach(ReloadOf())), &bookmarks);
        reload(bookmarks);
    }
    // While the older file is in use a program of the desktop may create the newer one: followed then. (Not without its folder: GLib would look for it
    // again every few seconds.)
    const QString gtk = gtkBookmarks();
    const bool watch = file != gtk && QFileInfo(QFileInfo(gtk).absolutePath()).isDir();
    if(!watch) stopWatchingGtk();
    else if(!gtkMonitor_) {
        GFile* target = g_file_new_for_path(QFile::encodeName(gtk).constData());
        gtkMonitor_ = g_file_monitor_file(target, G_FILE_MONITOR_NONE, nullptr, nullptr);
        g_object_unref(target);
        using Changed = void (*)(GFileMonitor*, GFile*, GFile*, GFileMonitorEvent, gpointer);
        const Changed changed = [](GFileMonitor*, GFile*, GFile*, GFileMonitorEvent event, gpointer self) {
            if(event == G_FILE_MONITOR_EVENT_CHANGED || event == G_FILE_MONITOR_EVENT_ATTRIBUTE_CHANGED) return;   // still being written
            auto* access = static_cast<ExplorerQuickAccess*>(self);   // after this callback: the monitor may be dropped
            QMetaObject::invokeMethod(access, [access] { access->useRightBookmarks(); }, Qt::QueuedConnection);
        };
        if(gtkMonitor_) g_signal_connect(gtkMonitor_, "changed", G_CALLBACK(changed), this);
    }
}

void ExplorerQuickAccess::stopWatchingGtk() {
    if(!gtkMonitor_) return;
    g_signal_handlers_disconnect_by_data(gtkMonitor_, this);
    g_file_monitor_cancel(gtkMonitor_);
    g_object_unref(gtkMonitor_);
    gtkMonitor_ = nullptr;
}

// One change of the pinned folders: read, changed and written under the lock. When somebody holds it, the change is shown and written a little later.
void ExplorerQuickAccess::editPinned(PinChange change) {
    pinChanges_ << std::move(change);
    if(writePinned(kInterfaceWaitMs, false)) return;
    QCoreApplication::sendPostedEvents(bookmarks_.get(), QEvent::MetaCall);
    pinChanges_.last()(*bookmarks_);
    dropQueuedSave(*bookmarks_);
    Q_EMIT bookmarks_->changed();
    retryLater();
}

// False when the lock is not to be had (nothing was done).
bool ExplorerQuickAccess::writePinned(int waitMs, bool always) {
    if(pinChanges_.isEmpty()) return true;
    useRightBookmarks();
    Fm::Bookmarks& bookmarks = *bookmarks_;
    const QString file = QString::fromUtf8(bookmarks.bookmarksFile().localPath().get());
    const ExplorerFolderLock lock(QFileInfo(file).absolutePath(), waitMs);
    if(lock.busy() && !always) return false;
    // libfm saves from the event loop: an edit made elsewhere in this process that still waits for its save is written first ...
    QCoreApplication::sendPostedEvents(&bookmarks, QEvent::MetaCall);
    const QList<PinChange> changes = std::exchange(pinChanges_, {});
    const auto disk = textIn(file);
    bool written = false;
    if(disk) {
        if(QFileInfo::exists(file)) adopt(bookmarks, pinnedIn(*disk));
        for(const PinChange& change : changes) change(bookmarks);
        QMetaObject::invokeMethod(&bookmarks, "save", Qt::DirectConnection);
        const auto now = textIn(file);   // libfm does not tell whether it could write
        written = now && *now == textOf(bookmarks);
    }
    // ... and the saves this edit queued are dropped: they would write the list again after the lock, over what another process did meanwhile
    dropQueuedSave(bookmarks);
    if(!written) {
        if(disk) reload(bookmarks);   // what is shown is what is there
        warnNotSaved(file);
    }
    return true;
}

void ExplorerQuickAccess::warnNotSaved(const QString& file) {
    if(!qobject_cast<QApplication*>(QCoreApplication::instance())) return;
    // after the menu or the drag this comes from
    QTimer::singleShot(0, this, [this, file] {
        if(warning_) return;
        QWidget* parent = QApplication::activeModalWidget() ? QApplication::activeModalWidget() : QApplication::activeWindow();
        auto* box = new QMessageBox(QMessageBox::Warning, tr("Acesso rápido"),
                                    tr("Não foi possível gravar a alteração em Acesso rápido. Verifique a permissão do arquivo %1.").arg(explorerSafeText(file)), QMessageBox::Ok, parent);
        box->setObjectName(QStringLiteral("quickAccessSaveError"));
        box->setTextFormat(Qt::PlainText);
        box->setAttribute(Qt::WA_DeleteOnClose);
        warning_ = box;
        box->open();
    });
}

void ExplorerQuickAccess::retryLater() {
    if(!retry_) {
        retry_ = new QTimer(this);
        retry_->setSingleShot(true);
        retry_->setInterval(kRetryMs);
        connect(retry_, &QTimer::timeout, this, [this] { writeWaiting(++tries_ >= kMaxTries); });
        if(auto* app = QCoreApplication::instance()) connect(app, &QCoreApplication::aboutToQuit, this, [] { flush(); });
    }
    if(!retry_->isActive()) retry_->start();
}

void ExplorerQuickAccess::writeWaiting(bool always) {
    const bool pinned = writePinned(0, always), hidden = writeHidden(0, always);
    if(pinned && hidden) tries_ = 0;
    else retryLater();
}

void ExplorerQuickAccess::flush() {
    if(!sInstance || (sInstance->pinChanges_.isEmpty() && sInstance->hiddenChanges_.isEmpty())) return;
    sInstance->retry_->stop();
    sInstance->writePinned(kInterfaceWaitMs, true);
    sInstance->writeHidden(kInterfaceWaitMs, true);
}

bool ExplorerQuickAccess::isPinned(const Fm::FilePath& path) {
    const auto bookmarks = instance()->bookmarks_;
    return std::any_of(bookmarks->items().cbegin(), bookmarks->items().cend(), [&path](const auto& item) { return item->path() == path; });
}

void ExplorerQuickAccess::pin(const Fm::FilePath& path, const QString& name) {
    if(!path || (isPinned(path) && instance()->pinChanges_.isEmpty())) return;
    QString text = name.isEmpty() ? QString::fromUtf8(path.baseName().get()) : name;
    text.replace(QLatin1Char('\n'), QLatin1Char(' ')).replace(QLatin1Char('\r'), QLatin1Char(' '));   // the file is one line per folder
    instance()->editPinned([path, text](Fm::Bookmarks& bookmarks) {
        const auto& items = bookmarks.items();
        if(std::none_of(items.cbegin(), items.cend(), [&path](const auto& item) { return item->path() == path; })) bookmarks.insert(path, text, -1);
    });
}

void ExplorerQuickAccess::unpin(const Fm::FilePath& path) {
    if(!isPinned(path) && instance()->pinChanges_.isEmpty()) return;
    instance()->editPinned([path](Fm::Bookmarks& bookmarks) {
        const auto items = bookmarks.items();
        for(const auto& item : items) if(item->path() == path) bookmarks.remove(item);
    });
}

bool ExplorerQuickAccess::movePinned(const Fm::FilePath& path, int from, int to) {
    const auto shown = instance()->bookmarks_->items();
    if(from < 0 || to < 0 || from == to || size_t(from) >= shown.size() || size_t(to) >= shown.size() || shown[size_t(from)]->path() != path) return false;
    const Fm::FilePath target = shown[size_t(to)]->path();
    instance()->editPinned([path, target, from, to](Fm::Bookmarks& bookmarks) {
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

ExplorerQuickAccess::~ExplorerQuickAccess() {
    unfollow();
    stopWatchingGtk();
}

ExplorerQuickAccess* ExplorerQuickAccess::instance() {
    if(!sInstance) {
        sInstance = new ExplorerQuickAccess(QCoreApplication::instance());
        sInstance->useRightBookmarks();
    }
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
        if(ExplorerAsyncSave::enabled()) {   // the writer thread can wait for the lock
            ExplorerAsyncSave::run([folder = folder_, place, hidden] {
                createProfile(folder);
                {
                    const ExplorerFolderLock lock(folder);
                    storeHidden(folder, place, hidden);
                }
                QMetaObject::invokeMethod(QCoreApplication::instance(), [] { if(sInstance) sInstance->written(); }, Qt::QueuedConnection);
            });
        }
        else {
            hiddenChanges_.append({folder_, place, hidden});
            if(!writeHidden(kInterfaceWaitMs, false)) retryLater();
        }
    }
    Q_EMIT hiddenChanged(hidden ? QStringList{place} : QStringList(), hidden ? QStringList() : QStringList{place});
}

// False when the lock is not to be had (nothing was done).
bool ExplorerQuickAccess::writeHidden(int waitMs, bool always) {
    if(hiddenChanges_.isEmpty()) return true;
    if(createProfile(hiddenChanges_.first().folder)) behind_ = true;   // the choices of the former name came along: shown once written
    const qsizetype count = hiddenChanges_.size();
    {
        const ExplorerFolderLock lock(hiddenChanges_.first().folder, waitMs);
        if(lock.busy() && !always) return false;
        const QList<HiddenChange> changes = std::exchange(hiddenChanges_, {});
        for(const HiddenChange& change : changes) storeHidden(change.folder, change.place, change.hidden);
    }
    for(qsizetype i = 0; i < count; ++i) written();
    return true;
}

bool ExplorerQuickAccess::createProfile(const QString& folder) {
    if(QFileInfo(folder).isDir()) return false;
    const bool migrated = ExplorerLegacyMigration::migrateConfigBeforeFirstWrite();
    QDir().mkpath(folder);
    return migrated;
}

void ExplorerQuickAccess::written() {
    --writing_;
    follow();   // the profile may have just been created
    if(writing_ == 0 && behind_) {
        refresh();
        ExplorerLibraries::instance()->refresh();
    }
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
