// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfolderviews.h"
#include "application.h"
#include "settings.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

namespace PCManFM {

static bool sWritingEnabled = true;

void ExplorerFolderViews::setWritingEnabled(bool enabled) { sWritingEnabled = enabled; }

ExplorerFolderViews::ExplorerFolderViews(const QString& file) : file_(file) {}

ExplorerFolderViews* ExplorerFolderViews::instance() {
    static ExplorerFolderViews* sDefault = new ExplorerFolderViews();   // lives as long as the process; every change is already on disk
    return sDefault;
}

QString ExplorerFolderViews::fileName() const {
    if(!file_.isEmpty()) return file_;
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) {
        return app->settings().profileDir(app->settings().profileName()) + QStringLiteral("/folder-views.json");
    }
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/win11-explorer-qt/default/folder-views.json");
}

void ExplorerFolderViews::ensureLoaded() {
    if(loaded_) return;
    loaded_ = true;
    entries_.clear();
    QFile f(fileName());   // a local file under ~/.config: the only file this class reads
    if(!f.open(QIODevice::ReadOnly)) return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.read(8 * 1024 * 1024));
    const QJsonObject folders = doc.object().value(QStringLiteral("folders")).toObject();
    for(auto it = folders.begin(); it != folders.end(); ++it) {
        const QJsonObject o = it.value().toObject();
        Entry e;
        e.mode = o.value(QStringLiteral("mode")).toString().toLatin1();
        e.sortColumn = o.value(QStringLiteral("col")).toInt(-1);
        e.sortOrder = o.value(QStringLiteral("ord")).toInt(0) == int(Qt::DescendingOrder) ? int(Qt::DescendingOrder) : int(Qt::AscendingOrder);
        e.stamp = qint64(o.value(QStringLiteral("t")).toDouble());
        if(e.sortColumn < -1 || e.sortColumn > 64) e.sortColumn = -1;
        if(!e.mode.isEmpty() || e.sortColumn >= 0) entries_.insert(it.key(), e);
    }
}

std::optional<ExplorerFolderViews::Entry> ExplorerFolderViews::lookup(const QString& key) {
    ensureLoaded();
    const auto it = entries_.constFind(key);
    if(it == entries_.constEnd()) return std::nullopt;
    return *it;
}

bool ExplorerFolderViews::write() const {
    if(!sWritingEnabled) return false;
    QJsonObject folders;
    for(auto it = entries_.constBegin(); it != entries_.constEnd(); ++it) {
        QJsonObject o;
        if(!it->mode.isEmpty()) o.insert(QStringLiteral("mode"), QString::fromLatin1(it->mode));
        if(it->sortColumn >= 0) {
            o.insert(QStringLiteral("col"), it->sortColumn);
            o.insert(QStringLiteral("ord"), it->sortOrder);
        }
        o.insert(QStringLiteral("t"), double(it->stamp));
        folders.insert(it.key(), o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("folders"), folders);
    const QString name = fileName();
    QDir().mkpath(QFileInfo(name).absolutePath());
    QSaveFile out(name);   // temp file + rename: never a half-written store
    if(!out.open(QIODevice::WriteOnly)) return false;
    out.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    out.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    return out.commit();
}

bool ExplorerFolderViews::remember(const QString& key, const QByteArray& mode, int sortColumn, int sortOrder) {
    if(key.isEmpty() || (mode.isEmpty() && sortColumn < 0)) return false;
    ensureLoaded();
    Entry e = entries_.value(key);
    const Entry before = e;
    if(!mode.isEmpty()) e.mode = mode;
    if(sortColumn >= 0) {
        e.sortColumn = sortColumn;
        e.sortOrder = sortOrder == int(Qt::DescendingOrder) ? int(Qt::DescendingOrder) : int(Qt::AscendingOrder);
    }
    if(entries_.contains(key) && e.mode == before.mode && e.sortColumn == before.sortColumn && e.sortOrder == before.sortOrder) return false;
    e.stamp = QDateTime::currentMSecsSinceEpoch();
    entries_.insert(key, e);
    if(entries_.size() > kMaxEntries) {   // drop the oldest tenth
        QList<QPair<qint64, QString>> byAge;
        for(auto it = entries_.constBegin(); it != entries_.constEnd(); ++it) byAge.append({it->stamp, it.key()});
        std::sort(byAge.begin(), byAge.end());
        for(int i = 0; i < kMaxEntries / 10 && i < byAge.size(); ++i) {
            if(byAge.at(i).second != key) entries_.remove(byAge.at(i).second);
        }
    }
    write();
    return true;
}

void ExplorerFolderViews::clear() {
    ensureLoaded();
    if(entries_.isEmpty()) return;
    entries_.clear();
    write();
}

void ExplorerFolderViews::reload() {
    loaded_ = false;
    ensureLoaded();
}

}   // namespace PCManFM
