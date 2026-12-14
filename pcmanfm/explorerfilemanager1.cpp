// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorerfilemanager1.h"

#include <QDBusConnectionInterface>
#include <QDBusReply>
#include <QDebug>
#include <QPointer>
#include <QThread>

#include <gio/gio.h>

#include <memory>

namespace PCManFM {

ExplorerFileManager1::ExplorerFileManager1(Handlers handlers, QObject* parent) : QObject(parent), handlers_(std::move(handlers)) {
    setObjectName(QStringLiteral("explorerFileManager1"));
}

ExplorerFileManager1::~ExplorerFileManager1() {
    waitForLookup();
    release();
}

QString ExplorerFileManager1::claimName(Claim c) {
    switch(c) {
    case Claim::Owner: return QStringLiteral("owner");
    case Claim::Busy: return QStringLiteral("busy");
    case Claim::NotDefault: return QStringLiteral("not-default");
    case Claim::NoBus: return QStringLiteral("no-bus");
    }
    return QString();
}

bool ExplorerFileManager1::isDefaultForFolders(const QString& appId) {
    if(appId.isEmpty()) {
        return false;
    }
    GAppInfo* info = g_app_info_get_default_for_type("inode/directory", FALSE);
    if(!info) {
        return false;
    }
    const char* id = g_app_info_get_id(info);
    const bool ours = id && appId == QString::fromUtf8(id);
    g_object_unref(info);
    return ours;
}

ExplorerFileManager1::Claim ExplorerFileManager1::claim(const QDBusConnection& bus, bool isDefault) {
    if(owns_) {
        return Claim::Owner;
    }
    if(!isDefault) {
        return Claim::NotDefault;
    }
    if(!bus.isConnected() || !bus.interface()) {
        return Claim::NoBus;
    }
    bus_ = bus;
    if(!exported_) {
        // Only the three methods of the interface: no other slot or property of the application is reachable through this path.
        exported_ = bus_.registerObject(QLatin1String(kPath), this, QDBusConnection::ExportScriptableSlots);
        if(!exported_) {
            return Claim::NoBus;
        }
    }
    // ReplaceExistingService = REPLACE_EXISTING | DO_NOT_QUEUE; AllowReplacement lets the program we replaced (or a later file manager)
    // take the name back. An owner that did not set ALLOW_REPLACEMENT keeps it: the bus answers EXISTS and nothing is queued.
    const QDBusReply<QDBusConnectionInterface::RegisterServiceReply> reply =
        bus_.interface()->registerService(QLatin1String(kName), QDBusConnectionInterface::ReplaceExistingService,
                                          QDBusConnectionInterface::AllowReplacement);
    if(reply.isValid() && reply.value() == QDBusConnectionInterface::ServiceRegistered) {
        owns_ = true;
        // Replaced later by another program (it asked with REPLACE_EXISTING): the bus sends NameLost to us only.
        bus_.connect(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"),
                     QStringLiteral("NameLost"), this, SLOT(onNameLost(QString)));
        return Claim::Owner;
    }
    bus_.unregisterObject(QLatin1String(kPath));
    exported_ = false;
    return reply.isValid() ? Claim::Busy : Claim::NoBus;
}

void ExplorerFileManager1::onNameLost(const QString& name) {
    if(name == QLatin1String(kName)) {
        owns_ = false;
    }
}

void ExplorerFileManager1::release() {
    if(owns_ && bus_.isConnected() && bus_.interface()) {
        bus_.interface()->unregisterService(QLatin1String(kName));
        bus_.disconnect(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"), QStringLiteral("org.freedesktop.DBus"),
                        QStringLiteral("NameLost"), this, SLOT(onNameLost(QString)));
    }
    owns_ = false;
    if(exported_ && bus_.isConnected()) {
        bus_.unregisterObject(QLatin1String(kPath));
    }
    exported_ = false;
}

void ExplorerFileManager1::claimWhenDefaultAsync(const QDBusConnection& bus, const QString& appId) {
    if(lookup_ || owns_) {
        return;
    }
    auto answer = std::make_shared<bool>(false);
    lookup_ = QThread::create([answer, appId] { *answer = isDefaultForFolders(appId); });
    lookup_->setObjectName(QStringLiteral("explorerFileManager1Lookup"));
    connect(lookup_, &QThread::finished, this, [this, answer, bus] {
        lookup_->deleteLater();
        lookup_ = nullptr;
        const Claim c = claim(bus, *answer);
        if(c == Claim::Busy) {
            qInfo().noquote() << QStringLiteral("explorerqt: %1 belongs to another program that does not allow replacement; \"Show in folder\" "
                                                "requests reach ExplorerQt only through that program").arg(QLatin1String(kName));
        }
        Q_EMIT claimFinished(c);
    });
    lookup_->start(QThread::LowPriority);
}

void ExplorerFileManager1::waitForLookup() {
    if(lookup_) {
        lookup_->wait();
    }
}

void ExplorerFileManager1::ShowFolders(const QStringList& uris, const QString& startupId) {
    Q_UNUSED(startupId);
    if(handlers_.showFolders) {
        handlers_.showFolders(uris);
    }
}

void ExplorerFileManager1::ShowItems(const QStringList& uris, const QString& startupId) {
    Q_UNUSED(startupId);
    if(handlers_.showItems) {
        handlers_.showItems(uris);
    }
}

void ExplorerFileManager1::ShowItemProperties(const QStringList& uris, const QString& startupId) {
    Q_UNUSED(startupId);
    if(handlers_.showItemProperties) {
        handlers_.showItemProperties(uris);
    }
}

}  // namespace PCManFM
