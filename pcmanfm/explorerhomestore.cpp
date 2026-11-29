// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerhomestore.h"
#include "application.h"
#include "settings.h"
#include "explorerasyncsave.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTimeZone>
#include <algorithm>

namespace PCManFM {

namespace {
QPointer<ExplorerHomeStore> sOverride;
ExplorerHomeStore* sDefault = nullptr;

QString defaultPath() {
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) {
        return app->settings().profileDir(app->settings().profileName()) + QStringLiteral("/home.conf");
    }
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/explorerqt/default/home.conf");
}
}  // namespace

ExplorerHomeStore::ExplorerHomeStore(const QString& path, QObject* parent) : QObject(parent), path_(path.isEmpty() ? defaultPath() : path) {
    saveTimer_.setSingleShot(true);
    saveTimer_.setInterval(1500);
    connect(&saveTimer_, &QTimer::timeout, this, &ExplorerHomeStore::flush);   // (written by the writer thread when the application enabled it)
    load();
}

ExplorerHomeStore::~ExplorerHomeStore() {
    if(dirty_) flushNow();
    if(sDefault == this) sDefault = nullptr;
}

ExplorerHomeStore* ExplorerHomeStore::instance() {
    if(sOverride) return sOverride;
    if(!sDefault) {
        sDefault = new ExplorerHomeStore(QString(), QCoreApplication::instance());   // flushed when the application object dies
        if(QCoreApplication::instance()) {
            QObject::connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, sDefault, [] { if(sDefault) sDefault->flushNow(); });
        }
    }
    return sDefault;
}

void ExplorerHomeStore::setInstance(ExplorerHomeStore* store) { sOverride = store; }

void ExplorerHomeStore::load() {
    QSettings s(path_, QSettings::IniFormat);
    showRecent_ = s.value(QStringLiteral("Privacy/ShowRecentFiles"), true).toBool();
    showFrequent_ = s.value(QStringLiteral("Privacy/ShowFrequentFolders"), true).toBool();
    favorites_ = s.value(QStringLiteral("Favorites/Items")).toStringList();
    favorites_.removeAll(QString());
    favorites_.removeDuplicates();
    unpinnedKnown_ = s.value(QStringLiteral("Quick/UnpinnedKnown")).toStringList();
    unpinnedKnown_.removeAll(QString());
    clearedBefore_ = QDateTime::fromSecsSinceEpoch(s.value(QStringLiteral("History/ClearedBefore"), 0).toLongLong(), QTimeZone::UTC);
    if(clearedBefore_.toSecsSinceEpoch() == 0) clearedBefore_ = QDateTime();
    int n = s.beginReadArray(QStringLiteral("Frequent"));
    for(int i = 0; i < n && i < kMaxFrequentTracked; ++i) {
        s.setArrayIndex(i);
        Frequent f;
        f.uri = s.value(QStringLiteral("uri")).toString();
        f.count = s.value(QStringLiteral("count")).toInt();
        f.last = QDateTime::fromSecsSinceEpoch(s.value(QStringLiteral("last")).toLongLong(), QTimeZone::UTC);
        if(!f.uri.isEmpty() && f.count > 0) frequent_.append(f);
    }
    s.endArray();
    n = s.beginReadArray(QStringLiteral("Opened"));
    for(int i = 0; i < n && i < kMaxOpened; ++i) {
        s.setArrayIndex(i);
        Opened o;
        o.uri = s.value(QStringLiteral("uri")).toString();
        o.when = QDateTime::fromSecsSinceEpoch(s.value(QStringLiteral("when")).toLongLong(), QTimeZone::UTC);
        if(!o.uri.isEmpty()) opened_.append(o);
    }
    s.endArray();
    n = s.beginReadArray(QStringLiteral("Removed"));
    for(int i = 0; i < n && i < 1000; ++i) {
        s.setArrayIndex(i);
        const QString uri = s.value(QStringLiteral("uri")).toString();
        if(!uri.isEmpty()) removed_.insert(uri, QDateTime::fromSecsSinceEpoch(s.value(QStringLiteral("when")).toLongLong(), QTimeZone::UTC));
    }
    s.endArray();
}

// The timer's write: the data is copied here (a consistent snapshot) and written by the writer thread (w28 B6). flushNow() is the
// synchronous one: quit, destructor, tests.
void ExplorerHomeStore::flush() {
    saveTimer_.stop();
    if(!dirty_) return;
    dirty_ = false;
    Snapshot snap;
    snap.showRecent = showRecent_; snap.showFrequent = showFrequent_; snap.favorites = favorites_; snap.unpinnedKnown = unpinnedKnown_;
    snap.clearedBefore = clearedBefore_; snap.frequent = frequent_; snap.opened = opened_; snap.removed = removed_;
    const QString path = path_;
    ExplorerAsyncSave::run([path, snap] { writeSnapshot(path, snap); });
}

void ExplorerHomeStore::flushNow() {
    flush();
    ExplorerAsyncSave::waitIdle();
}

void ExplorerHomeStore::writeSnapshot(const QString& path, const Snapshot& snap) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    // w20 (H4): this file is a usage history (opened files, frequent folders): owner only, from the first byte (the file exists with 0600 before
    // QSettings' atomic rename, which keeps the permissions of the file it replaces) and again after the write.
    const QFile::Permissions ownerOnly = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    if(!QFileInfo::exists(path)) {
        QFile created(path);
        if(created.open(QIODevice::WriteOnly)) created.setPermissions(ownerOnly);
    }
    QSettings s(path, QSettings::IniFormat);
    s.clear();
    s.setValue(QStringLiteral("Privacy/ShowRecentFiles"), snap.showRecent);
    s.setValue(QStringLiteral("Privacy/ShowFrequentFolders"), snap.showFrequent);
    s.setValue(QStringLiteral("Favorites/Items"), snap.favorites);
    s.setValue(QStringLiteral("Quick/UnpinnedKnown"), snap.unpinnedKnown);
    s.setValue(QStringLiteral("History/ClearedBefore"), snap.clearedBefore.isValid() ? snap.clearedBefore.toSecsSinceEpoch() : 0);
    s.beginWriteArray(QStringLiteral("Frequent"), snap.frequent.size());
    for(int i = 0; i < snap.frequent.size(); ++i) {
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("uri"), snap.frequent.at(i).uri);
        s.setValue(QStringLiteral("count"), snap.frequent.at(i).count);
        s.setValue(QStringLiteral("last"), snap.frequent.at(i).last.toSecsSinceEpoch());
    }
    s.endArray();
    s.beginWriteArray(QStringLiteral("Opened"), snap.opened.size());
    for(int i = 0; i < snap.opened.size(); ++i) {
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("uri"), snap.opened.at(i).uri);
        s.setValue(QStringLiteral("when"), snap.opened.at(i).when.toSecsSinceEpoch());
    }
    s.endArray();
    s.beginWriteArray(QStringLiteral("Removed"), snap.removed.size());
    int i = 0;
    for(auto it = snap.removed.constBegin(); it != snap.removed.constEnd(); ++it, ++i) {
        s.setArrayIndex(i);
        s.setValue(QStringLiteral("uri"), it.key());
        s.setValue(QStringLiteral("when"), it.value().toSecsSinceEpoch());
    }
    s.endArray();
    s.sync();
    const QFile::Permissions others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
    if(QFile::permissions(path) & others) QFile::setPermissions(path, ownerOnly);
}

void ExplorerHomeStore::scheduleSave() {
    dirty_ = true;
    saveTimer_.start();
    Q_EMIT changed();
}

void ExplorerHomeStore::setShowRecent(bool show) {
    if(show == showRecent_) return;
    showRecent_ = show;
    scheduleSave();
    Q_EMIT privacyChanged();
}

void ExplorerHomeStore::setShowFrequent(bool show) {
    if(show == showFrequent_) return;
    showFrequent_ = show;
    scheduleSave();
    Q_EMIT privacyChanged();
}

void ExplorerHomeStore::addFavorite(const QString& uri) {
    if(uri.isEmpty() || favorites_.contains(uri)) return;
    favorites_.append(uri);
    scheduleSave();
}

void ExplorerHomeStore::removeFavorite(const QString& uri) {
    if(favorites_.removeAll(uri) > 0) scheduleSave();
}

void ExplorerHomeStore::setKnownUnpinned(const QString& uri, bool unpinned) {
    if(uri.isEmpty()) return;
    if(unpinned ? !unpinnedKnown_.contains(uri) : unpinnedKnown_.contains(uri)) {
        if(unpinned) unpinnedKnown_.append(uri); else unpinnedKnown_.removeAll(uri);
        scheduleSave();
    }
}

void ExplorerHomeStore::recordFolderOpened(const QString& uri) {
    if(!showFrequent_ || uri.isEmpty()) return;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    auto it = std::find_if(frequent_.begin(), frequent_.end(), [&](const Frequent& f) { return f.uri == uri; });
    if(it != frequent_.end()) {
        ++it->count;
        it->last = now;
    } else {
        frequent_.append(Frequent{uri, 1, now});
        if(frequent_.size() > kMaxFrequentTracked) {   // forget the least used, oldest first
            auto worst = std::min_element(frequent_.begin(), frequent_.end(), [](const Frequent& a, const Frequent& b) {
                return a.count != b.count ? a.count < b.count : a.last < b.last;
            });
            frequent_.erase(worst);
        }
    }
    scheduleSave();
}

QList<ExplorerHomeStore::Frequent> ExplorerHomeStore::frequentFolders(int max) const {
    QList<Frequent> out;
    if(!showFrequent_) return out;
    for(const Frequent& f : frequent_) if(f.count >= kFrequentThreshold) out.append(f);
    std::sort(out.begin(), out.end(), [](const Frequent& a, const Frequent& b) { return a.count != b.count ? a.count > b.count : a.last > b.last; });
    if(out.size() > max) out = out.mid(0, max);
    return out;
}

void ExplorerHomeStore::forgetFolder(const QString& uri) {
    const auto before = frequent_.size();
    frequent_.erase(std::remove_if(frequent_.begin(), frequent_.end(), [&](const Frequent& f) { return f.uri == uri; }), frequent_.end());
    if(frequent_.size() != before) scheduleSave();
}

void ExplorerHomeStore::recordFileOpened(const QString& uri) {
    if(!showRecent_ || uri.isEmpty()) return;
    opened_.erase(std::remove_if(opened_.begin(), opened_.end(), [&](const Opened& o) { return o.uri == uri; }), opened_.end());
    opened_.prepend(Opened{uri, QDateTime::currentDateTimeUtc()});
    while(opened_.size() > kMaxOpened) opened_.removeLast();
    removed_.remove(uri);   // opening it again brings it back
    scheduleSave();
}

void ExplorerHomeStore::removeRecent(const QString& uri) {
    if(uri.isEmpty()) return;
    removed_.insert(uri, QDateTime::currentDateTimeUtc());
    opened_.erase(std::remove_if(opened_.begin(), opened_.end(), [&](const Opened& o) { return o.uri == uri; }), opened_.end());
    scheduleSave();
}

bool ExplorerHomeStore::isRecentHidden(const QString& uri, const QDateTime& accessed) const {
    if(clearedBefore_.isValid() && accessed.isValid() && accessed <= clearedBefore_) return true;
    const auto it = removed_.constFind(uri);
    return it != removed_.constEnd() && (!accessed.isValid() || accessed <= it.value());
}

void ExplorerHomeStore::clearHistory() {
    frequent_.clear();
    opened_.clear();
    removed_.clear();
    clearedBefore_ = QDateTime::currentDateTimeUtc();
    scheduleSave();
}

}  // namespace PCManFM
