// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfolderviews.h"
#include "application.h"
#include "settings.h"
#include "explorerasyncsave.h"
#include "explorerlibraries.h"
#include "explorerquickaccess.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QMutex>
#include <QTimer>
#include <algorithm>
#include <sys/stat.h>
#include <utility>

namespace PCManFM {

static bool sWritingEnabled = true;

void ExplorerFolderViews::setWritingEnabled(bool enabled) { sWritingEnabled = enabled; }

ExplorerFolderViews::ExplorerFolderViews(const QString& file) : file_(file), landed_(std::make_shared<Landed>()) {}

ExplorerFolderViews::~ExplorerFolderViews() {
    flush();
    delete timer_;
}

ExplorerFolderViews* ExplorerFolderViews::instance() {
    static ExplorerFolderViews* sDefault = [] {
        auto* s = new ExplorerFolderViews();   // lives as long as the process; a choice is on disk at once, a column change 300 ms later
        if(QCoreApplication::instance()) {
            QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, QCoreApplication::instance(), [s] { s->flush(); });
        }
        return s;
    }();
    return sDefault;
}

QString ExplorerFolderViews::fileName() const {
    if(!file_.isEmpty()) return file_;
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) {
        return app->settings().profileDir(app->settings().profileName()) + QStringLiteral("/folder-views.json");
    }
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/explorerqt/default/folder-views.json");
}

// ---- columns: validation (everything read from disk and everything handed in passes through here) --------------------------------------------
ExplorerFolderViews::Columns ExplorerFolderViews::sanitized(const Columns& c) {
    Columns r;
    for(auto it = c.widths.constBegin(); it != c.widths.constEnd() && r.widths.size() < kMaxColumns; ++it) {
        if(it.key() < 0 || it.key() >= kMaxColumns) continue;
        r.widths.insert(it.key(), qBound(kMinColumnWidth, it.value(), kMaxColumnWidth));
    }
    for(int id : c.order) {
        if(id >= 0 && id < kMaxColumns && !r.order.contains(id) && r.order.size() < kMaxColumns) r.order << id;
    }
    for(int id : c.hidden) {
        if(id >= 0 && id < kMaxColumns && !r.hidden.contains(id) && r.hidden.size() < kMaxColumns) r.hidden << id;
    }
    std::sort(r.hidden.begin(), r.hidden.end());
    r.hiddenChosen = c.hiddenChosen || !r.hidden.isEmpty();
    return r;
}

static QJsonObject columnsToJson(const ExplorerFolderViews::Columns& c) {
    QJsonObject o;
    if(!c.widths.isEmpty()) {
        QJsonObject w;
        for(auto it = c.widths.constBegin(); it != c.widths.constEnd(); ++it) w.insert(QString::number(it.key()), it.value());
        o.insert(QStringLiteral("cw"), w);
    }
    if(!c.order.isEmpty()) {
        QJsonArray a;
        for(int id : c.order) a.append(id);
        o.insert(QStringLiteral("co"), a);
    }
    if(c.hiddenChosen) {
        QJsonArray a;
        for(int id : c.hidden) a.append(id);
        o.insert(QStringLiteral("ch"), a);
    }
    return o;
}

static ExplorerFolderViews::Columns columnsFromJson(const QJsonObject& o) {
    ExplorerFolderViews::Columns c;
    const QJsonValue w = o.value(QStringLiteral("cw"));
    if(w.isObject()) {
        const QJsonObject wo = w.toObject();
        for(auto it = wo.begin(); it != wo.end(); ++it) {
            bool ok = false;
            const int id = it.key().toInt(&ok);
            if(ok && it.value().isDouble()) c.widths.insert(id, int(qBound(-1.0, it.value().toDouble(), 1e6)));
        }
    }
    const QJsonValue co = o.value(QStringLiteral("co"));
    if(co.isArray()) for(const QJsonValue& v : co.toArray()) if(v.isDouble()) c.order << v.toInt(-1);
    const QJsonValue ch = o.value(QStringLiteral("ch"));
    if(ch.isArray()) {
        c.hiddenChosen = true;
        for(const QJsonValue& v : ch.toArray()) if(v.isDouble()) c.hidden << v.toInt(-1);
    }
    return ExplorerFolderViews::sanitized(c);
}

struct ExplorerFolderViews::Landed {
    QMutex mutex;
    Stamp stamp;
    int underWay = 0;   // writes handed to the writer thread and not finished
};

ExplorerFolderViews::Stamp ExplorerFolderViews::stampOf(const QString& file) {
    struct stat st;
    if(::stat(QFile::encodeName(file).constData(), &st) != 0) return {};
    return {qint64(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec, qint64(st.st_size), quint64(st.st_ino)};
}

bool ExplorerFolderViews::replacedByAnotherProcess() {
    {
        QMutexLocker lock(&landed_->mutex);
        if(landed_->underWay > 0) return false;   // our own write is about to replace the file: what is in memory is the newest
    }
    const Stamp now = stampOf(fileName());
    if(now == Stamp{} || now == known_) return false;   // (gone: keep what is in memory)
    known_ = now;
    QMutexLocker lock(&landed_->mutex);
    return now != landed_->stamp;
}

void ExplorerFolderViews::ensureLoaded() {
    if(!loaded_) {
        loaded_ = true;
        entries_.clear();
        defaults_.clear();
        waitingFolders_.clear();
        waitingZooms_.clear();
        waitingDefaults_.clear();
        replacedByAnotherProcess();   // which file is being read, taken before reading it
        readFile();
        return;
    }
    if(!replacedByAnotherProcess()) return;
    const QHash<QString, Entry> mine = entries_;
    const QHash<QString, Columns> mineDefaults = defaults_;
    entries_.clear();
    defaults_.clear();
    if(!readFile()) {   // not readable (any more): this process goes on with what it has
        entries_ = mine;
        defaults_ = mineDefaults;
        return;
    }
    for(const QString& key : std::as_const(waitingFolders_)) {
        Entry& e = entries_[key];
        e.columns = mine.value(key).columns;
        e.stamp = mine.value(key).stamp;
    }
    for(const QString& key : std::as_const(waitingZooms_)) {
        Entry& e = entries_[key];
        e.mode = mine.value(key).mode;
        e.iconPx = mine.value(key).iconPx;
        e.stamp = mine.value(key).stamp;
    }
    for(const QString& set : std::as_const(waitingDefaults_)) defaults_.insert(set, mineDefaults.value(set));
}

// Adds what the file holds to entries_ / defaults_. False when there is nothing it can use.
bool ExplorerFolderViews::readFile() {
    keepOldFile_ = false;
    QFile f(fileName());   // a local file under ~/.config: the only file this class reads
    if(!f.open(QIODevice::ReadOnly)) return false;
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.read(8 * 1024 * 1024), &err);
    if(err.error != QJsonParseError::NoError || !doc.isObject()) {   // corrupt / truncated / not ours: ignore it (kept as .bak before the first write)
        keepOldFile_ = f.size() > 0;
        return false;
    }
    const int version = doc.object().value(QStringLiteral("version")).toInt(1);
    if(version > kVersion || version < 1) {   // written by a later release: do not interpret it, do not destroy it
        keepOldFile_ = true;
        return false;
    }
    const QJsonObject folders = doc.object().value(QStringLiteral("folders")).toObject();
    for(auto it = folders.begin(); it != folders.end(); ++it) {
        if(it.key().isEmpty() || it.key().size() > 4096 || !it.value().isObject()) continue;
        const QJsonObject o = it.value().toObject();
        Entry e;
        e.mode = o.value(QStringLiteral("mode")).toString().left(16).toLatin1();
        e.iconPx = o.value(QStringLiteral("px")).toInt(0);
        if(e.mode.isEmpty() || e.iconPx < kMinIconPx || e.iconPx > kMaxIconPx) e.iconPx = 0;
        e.sortColumn = o.value(QStringLiteral("col")).toInt(-1);
        e.sortOrder = o.value(QStringLiteral("ord")).toInt(0) == int(Qt::DescendingOrder) ? int(Qt::DescendingOrder) : int(Qt::AscendingOrder);
        e.stamp = qint64(o.value(QStringLiteral("t")).toDouble());
        if(e.sortColumn < -1 || e.sortColumn > 64) e.sortColumn = -1;
        e.columns = columnsFromJson(o);
        if(!e.mode.isEmpty() || e.sortColumn >= 0 || !e.columns.isEmpty()) entries_.insert(it.key(), e);
    }
    const QJsonObject defs = doc.object().value(QStringLiteral("defaults")).toObject();
    for(auto it = defs.begin(); it != defs.end() && defaults_.size() < 16; ++it) {
        if(it.key().isEmpty() || it.key().size() > 32 || !it.value().isObject()) continue;
        const Columns c = columnsFromJson(it.value().toObject());
        if(!c.isEmpty()) defaults_.insert(it.key(), c);
    }
    trimToCap(QString());
    return true;
}

void ExplorerFolderViews::trimToCap(const QString& keep) {
    if(entries_.size() <= kMaxEntries) return;
    QList<QPair<qint64, QString>> byAge;   // drop the oldest tenth
    for(auto it = entries_.constBegin(); it != entries_.constEnd(); ++it) byAge.append({it->stamp, it.key()});
    std::sort(byAge.begin(), byAge.end());
    int drop = entries_.size() - kMaxEntries + kMaxEntries / 10;
    for(int i = 0; i < byAge.size() && drop > 0; ++i) {
        if(byAge.at(i).second != keep) { entries_.remove(byAge.at(i).second); --drop; }
    }
}

std::optional<ExplorerFolderViews::Entry> ExplorerFolderViews::lookup(const QString& key) {
    ensureLoaded();
    const auto it = entries_.constFind(key);
    if(it == entries_.constEnd()) return std::nullopt;
    return *it;
}

bool ExplorerFolderViews::write() {
    if(!sWritingEnabled) return false;
    dirty_ = false;
    if(timer_) timer_->stop();
    const QSet<QString> changedFolders = std::exchange(waitingFolders_, {}) | std::exchange(waitingZooms_, {}), changedDefaults = std::exchange(waitingDefaults_, {});
    const bool everything = std::exchange(replaceAll_, false) || keepOldFile_;
    QJsonObject folders;
    for(auto it = entries_.constBegin(); it != entries_.constEnd(); ++it) {
        QJsonObject o = columnsToJson(it->columns);
        if(!it->mode.isEmpty()) o.insert(QStringLiteral("mode"), QString::fromLatin1(it->mode));
        if(it->iconPx > 0) o.insert(QStringLiteral("px"), it->iconPx);
        if(it->sortColumn >= 0) {
            o.insert(QStringLiteral("col"), it->sortColumn);
            o.insert(QStringLiteral("ord"), it->sortOrder);
        }
        o.insert(QStringLiteral("t"), double(it->stamp));
        folders.insert(it.key(), o);
    }
    QJsonObject defs;
    for(auto it = defaults_.constBegin(); it != defaults_.constEnd(); ++it) defs.insert(it.key(), columnsToJson(it.value()));
    QJsonObject root;
    root.insert(QStringLiteral("version"), kVersion);
    root.insert(QStringLiteral("folders"), folders);
    if(!defs.isEmpty()) root.insert(QStringLiteral("defaults"), defs);
    const QString name = fileName();
    QDir().mkpath(QFileInfo(name).absolutePath());
    if(keepOldFile_) {   // never destroy a file this release could not read
        QFile::remove(name + QStringLiteral(".bak"));
        QFile::rename(name, name + QStringLiteral(".bak"));
        keepOldFile_ = false;
    }
    const auto writeFile = [name, root, changedFolders, changedDefaults, everything, based = known_, landed = landed_]() -> bool {
        // Another process may have written since this one last read: under a lock of the folder the file is read again, and only what changed here goes
        // over it. (Nothing usable there, "forget every folder" or too many entries: what this process holds is written whole.)
        const ExplorerFolderLock folder(QFileInfo(name).absolutePath());
        QJsonObject merged = root;
        bool foreign = false;
        const Stamp now = stampOf(name);
        const auto known = [&] { QMutexLocker held(&landed->mutex); return now == based || now == landed->stamp; };
        if(!everything && now != Stamp{} && !known()) {
            const QJsonObject disk = QJsonDocument::fromJson(ExplorerLibraries::readRegularFile(name, 8 * 1024 * 1024)).object();
            const QJsonObject mineFolders = root.value(QStringLiteral("folders")).toObject(), mineDefaults = root.value(QStringLiteral("defaults")).toObject();
            QJsonObject folders = disk.value(QStringLiteral("folders")).toObject(), defs = disk.value(QStringLiteral("defaults")).toObject();
            const auto put = [](QJsonObject& into, const QJsonObject& mine, const QSet<QString>& keys) {
                for(const QString& key : keys) if(mine.contains(key)) into.insert(key, mine.value(key));
            };
            put(folders, mineFolders, changedFolders);
            put(defs, mineDefaults, changedDefaults);
            foreign = disk.value(QStringLiteral("version")).toInt() == kVersion && folders.size() <= kMaxEntries && defs.size() <= 16
                && (folders != mineFolders || defs != mineDefaults);
            if(foreign) {
                merged.insert(QStringLiteral("folders"), folders);
                merged.remove(QStringLiteral("defaults"));
                if(!defs.isEmpty()) merged.insert(QStringLiteral("defaults"), defs);
            }
        }
        const QByteArray bytes = QJsonDocument(merged).toJson(QJsonDocument::Compact);
        QSaveFile out(name);   // temp file + rename: never a half-written store
        if(!out.open(QIODevice::WriteOnly)) return false;
        out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        out.write(bytes);
        out.flush();
        struct stat st;
        const bool stamped = ::fstat(out.handle(), &st) == 0;   // the rename of commit() keeps all three
        if(!out.commit()) return false;
        QMutexLocker lock(&landed->mutex);
        // with something in it that this process has not seen, the file is not "our own write": the next use reads it
        landed->stamp = stamped && !foreign ? Stamp{qint64(st.st_mtim.tv_sec) * 1000000000 + st.st_mtim.tv_nsec, qint64(st.st_size), quint64(st.st_ino)} : Stamp{};
        return true;
    };
    // w28 (B6): the commit ends in fdatasync (6-34 ms): the writer thread does it when the application enabled it (the document above is already
    // a snapshot); the result of a deferred write is not known here
    if(ExplorerAsyncSave::enabled()) {
        { QMutexLocker lock(&landed_->mutex); ++landed_->underWay; }
        ExplorerAsyncSave::run([writeFile, landed = landed_] {
            writeFile();
            QMutexLocker lock(&landed->mutex);
            --landed->underWay;
        });
        return true;
    }
    return writeFile();
}

void ExplorerFolderViews::scheduleWrite() {
    dirty_ = true;
    if(!QCoreApplication::instance()) { write(); return; }
    if(!timer_) {
        timer_ = new QTimer();
        timer_->setSingleShot(true);
        timer_->setInterval(kWriteDelayMs);
        QObject::connect(timer_, &QTimer::timeout, timer_, [this] {
            if(!dirty_) return;
            ensureLoaded();   // what another process wrote during the delay
            write();
        });
    }
    timer_->start();   // the debounce: restarts at every step of a drag
}

void ExplorerFolderViews::flush() {
    if(dirty_) {
        ensureLoaded();   // what another process wrote during the delay
        write();
    }
    ExplorerAsyncSave::waitIdle();   // (a deferred write of an earlier change is on disk when this returns)
}

bool ExplorerFolderViews::remember(const QString& key, const QByteArray& mode, int sortColumn, int sortOrder) {
    if(key.isEmpty() || key.size() > 4096 || (mode.isEmpty() && sortColumn < 0)) return false;
    ensureLoaded();
    Entry e = entries_.value(key);
    const Entry before = e;
    if(!mode.isEmpty()) { e.mode = mode; e.iconPx = 0; }
    if(sortColumn >= 0) {
        e.sortColumn = sortColumn;
        e.sortOrder = sortOrder == int(Qt::DescendingOrder) ? int(Qt::DescendingOrder) : int(Qt::AscendingOrder);
    }
    if(entries_.contains(key) && e.mode == before.mode && e.iconPx == before.iconPx && e.sortColumn == before.sortColumn && e.sortOrder == before.sortOrder) return false;
    e.stamp = QDateTime::currentMSecsSinceEpoch();
    entries_.insert(key, e);
    waitingFolders_.insert(key);
    trimToCap(key);
    write();   // also writes pending column changes
    return true;
}

bool ExplorerFolderViews::rememberZoom(const QString& key, const QByteArray& mode, int iconPx) {
    if(key.isEmpty() || key.size() > 4096 || mode.isEmpty()) return false;
    if(iconPx < kMinIconPx || iconPx > kMaxIconPx) iconPx = 0;
    ensureLoaded();
    Entry e = entries_.value(key);
    if(e.mode == mode && e.iconPx == iconPx) return false;
    e.mode = mode;
    e.iconPx = iconPx;
    e.stamp = QDateTime::currentMSecsSinceEpoch();
    entries_.insert(key, e);
    waitingZooms_.insert(key);
    trimToCap(key);
    scheduleWrite();
    return true;
}

std::optional<ExplorerFolderViews::Columns> ExplorerFolderViews::columnsFor(const QString& key) {
    ensureLoaded();
    const auto it = entries_.constFind(key);
    if(it == entries_.constEnd() || it->columns.isEmpty()) return std::nullopt;
    return it->columns;
}

bool ExplorerFolderViews::rememberColumns(const QString& key, const Columns& columns) {
    if(key.isEmpty() || key.size() > 4096) return false;
    ensureLoaded();
    const Columns c = sanitized(columns);
    if(c.isEmpty()) return false;
    Entry e = entries_.value(key);
    if(entries_.contains(key) && e.columns == c) return false;
    e.columns = c;
    e.stamp = QDateTime::currentMSecsSinceEpoch();
    entries_.insert(key, e);
    waitingFolders_.insert(key);
    trimToCap(key);
    scheduleWrite();
    return true;
}

ExplorerFolderViews::Columns ExplorerFolderViews::defaultColumns(const QString& set) {
    ensureLoaded();
    return defaults_.value(set);
}

bool ExplorerFolderViews::rememberDefaultColumns(const QString& set, const Columns& columns) {
    if(set.isEmpty() || set.size() > 32) return false;
    ensureLoaded();
    if(!defaults_.contains(set) && defaults_.size() >= 16) return false;
    const Columns c = sanitized(columns);
    if(c.isEmpty() || (defaults_.contains(set) && defaults_.value(set) == c)) return false;
    defaults_.insert(set, c);
    waitingDefaults_.insert(set);
    scheduleWrite();
    return true;
}

void ExplorerFolderViews::clear() {
    ensureLoaded();
    if(entries_.isEmpty() && defaults_.isEmpty()) return;
    entries_.clear();
    defaults_.clear();
    replaceAll_ = true;
    write();
}

void ExplorerFolderViews::reload() {
    dirty_ = false;
    if(timer_) timer_->stop();
    loaded_ = false;
    ensureLoaded();
}

}   // namespace PCManFM
