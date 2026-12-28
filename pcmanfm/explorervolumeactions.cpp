// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorervolumeactions.h"
#include "explorerlibraries.h"
#include "explorerterminal.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QVariantMap>

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace PCManFM {
namespace ExplorerVolume {
namespace {

QString& systemRoot() { static QString root; return root; }
QString& busName() { static QString name; return name; }

QString tr(const char* text) { return QCoreApplication::translate("PCManFM::ExplorerVolume", text); }

QByteArray readSmall(const QString& path) {
    QFile f(systemRoot() + path);
    if(!f.open(QIODevice::ReadOnly)) return {};
    return f.read(256 * 1024);   // /proc and sysfs report size 0: read, don't trust size()
}

// "\040" (fstab / mountinfo) and "\x20" (udev *_ENC) escapes
QString unescape(const QByteArray& in) {
    QByteArray out;
    out.reserve(in.size());
    for(int i = 0; i < in.size(); ++i) {
        if(in.at(i) == '\\' && i + 3 < in.size()) {
            bool ok = false;
            const int value = in.at(i + 1) == 'x' ? in.mid(i + 2, 2).toInt(&ok, 16) : in.mid(i + 1, 3).toInt(&ok, 8);
            if(ok) { out += char(value); i += 3; continue; }
        }
        out += in.at(i);
    }
    return QString::fromUtf8(out);
}

bool isSystemMountPoint(const QString& path) {
    static const QStringList points{QStringLiteral("/"), QStringLiteral("/boot"), QStringLiteral("/boot/efi"), QStringLiteral("/efi"),
                                    QStringLiteral("/usr"), QStringLiteral("/var"), QStringLiteral("/home")};
    return points.contains(path);
}

// /dev/mapper/x and /dev/disk/by-*/x name the same node as /dev/dm-0 or /dev/sdb1
QString canonicalDevice(const QString& device) {
    const QString real = QFileInfo(systemRoot() + device).canonicalFilePath();
    if(real.isEmpty()) return device;
    return real.startsWith(systemRoot()) ? real.mid(systemRoot().size()) : real;
}

struct Udev { QString type, label, uuid, partUuid, partLabel; };
Udev udevOf(const QString& blockName) {
    Udev u;
    const QByteArray number = readSmall(QStringLiteral("/sys/class/block/%1/dev").arg(blockName)).trimmed();
    if(number.isEmpty() || number.contains('/')) return u;
    const QList<QByteArray> lines = readSmall(QStringLiteral("/run/udev/data/b") + QString::fromLatin1(number)).split('\n');
    for(const QByteArray& line : lines) {
        if(!line.startsWith("E:")) continue;
        const int eq = line.indexOf('=');
        if(eq < 0) continue;
        const QByteArray key = line.mid(2, eq - 2), value = line.mid(eq + 1);
        if(key == "ID_FS_TYPE") u.type = QString::fromLatin1(value);
        else if(key == "ID_FS_LABEL_ENC") u.label = unescape(value);
        else if(key == "ID_FS_LABEL" && u.label.isEmpty()) u.label = QString::fromUtf8(value);
        else if(key == "ID_FS_UUID") u.uuid = QString::fromLatin1(value);
        else if(key == "ID_PART_ENTRY_UUID") u.partUuid = QString::fromLatin1(value);
        else if(key == "ID_PART_ENTRY_NAME") u.partLabel = unescape(value);
    }
    return u;
}

bool fstabNames(const QString& spec, const Facts& facts, const Udev& u) {
    const auto tag = [&spec](const char* prefix, const char* dir, const QString& value) {
        if(value.isEmpty()) return false;
        QString given;
        if(spec.startsWith(QLatin1String(prefix))) given = spec.mid(int(strlen(prefix)));
        else if(spec.startsWith(QLatin1String(dir))) given = spec.mid(int(strlen(dir)));
        else return false;
        if(given.size() >= 2 && given.startsWith(QLatin1Char('"')) && given.endsWith(QLatin1Char('"'))) given = given.mid(1, given.size() - 2);
        return given.compare(value, Qt::CaseInsensitive) == 0;
    };
    return tag("UUID=", "/dev/disk/by-uuid/", u.uuid) || tag("LABEL=", "/dev/disk/by-label/", u.label)
           || tag("PARTUUID=", "/dev/disk/by-partuuid/", u.partUuid) || tag("PARTLABEL=", "/dev/disk/by-partlabel/", u.partLabel)
           || (spec.startsWith(QLatin1String("/dev/")) && canonicalDevice(spec) == facts.device);
}

bool isOnlineLabelFs(const QString& t) {
    static const QStringList types{QStringLiteral("ext2"), QStringLiteral("ext3"), QStringLiteral("ext4"), QStringLiteral("btrfs"),
                                   QStringLiteral("reiserfs"), QStringLiteral("nilfs2")};
    return types.contains(t);
}

bool isManagedBySystem(const Facts& facts) { return facts.system || facts.inFstab; }

QDBusConnection bus() { return busName().isEmpty() ? QDBusConnection::systemBus() : QDBusConnection(busName()); }

constexpr int kAuthTimeoutMs = 5 * 60 * 1000;   // the polkit dialog waits for the user

QDBusMessage udisksCall(const QString& path, const char* iface, const char* method) {
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.UDisks2"), path, QString::fromLatin1(iface), QString::fromLatin1(method));
    m.setInteractiveAuthorizationAllowed(true);
    return m;
}

QString entryValue(QString s) {   // Desktop Entry Specification: escapes of a string value
    s.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
    s.replace(QLatin1Char('\n'), QLatin1String("\\n"));
    s.replace(QLatin1Char('\r'), QLatin1String("\\r"));
    s.replace(QLatin1Char('\t'), QLatin1String("\\t"));
    return s;
}

}  // namespace

Facts probe(const QString& device, const QString& mountPoint, bool isSystemVolume) {
    Facts f;
    f.mountPoint = mountPoint;
    f.system = isSystemVolume || isSystemMountPoint(mountPoint);
    if(!device.startsWith(QLatin1String("/dev/"))) return f;
    f.device = canonicalDevice(device);
    const QString name = f.device.section(QLatin1Char('/'), -1);
    const Udev u = udevOf(name);
    f.fsType = u.type;
    f.label = u.label;
    f.uuid = u.uuid;
    f.partUuid = u.partUuid;
    bool ok = false;
    const qint64 sectors = readSmall(QStringLiteral("/sys/class/block/%1/size").arg(name)).trimmed().toLongLong(&ok);
    if(ok && sectors > 0) f.size = sectors * 512;
    const QList<QByteArray> lines = readSmall(QStringLiteral("/etc/fstab")).split('\n');
    for(const QByteArray& line : lines) {
        const QList<QByteArray> fields = line.simplified().split(' ');
        if(fields.size() < 2 || fields.first().startsWith('#')) continue;
        const QString where = unescape(fields.at(1));
        if(fstabNames(unescape(fields.first()), f, u) || (!mountPoint.isEmpty() && where == mountPoint)) {
            f.inFstab = true;
            f.system = f.system || isSystemMountPoint(where);
        }
    }
    return f;
}

int labelLimit(const QString& fsType) {
    if(fsType == QLatin1String("vfat")) return 11;
    if(fsType == QLatin1String("xfs")) return 12;
    if(fsType == QLatin1String("exfat")) return 15;
    if(fsType == QLatin1String("ext2") || fsType == QLatin1String("ext3") || fsType == QLatin1String("ext4") || fsType == QLatin1String("reiserfs")) return 16;
    if(fsType == QLatin1String("ntfs")) return 32;
    if(fsType == QLatin1String("udf")) return 126;
    if(fsType == QLatin1String("btrfs")) return 255;
    if(fsType == QLatin1String("f2fs")) return 512;
    if(fsType == QLatin1String("nilfs2")) return 80;
    return 0;
}

bool canRename(const Facts& facts) {
    if(facts.device.isEmpty() || isManagedBySystem(facts) || labelLimit(facts.fsType) == 0) return false;
    return facts.mountPoint.isEmpty() || isOnlineLabelFs(facts.fsType);
}

bool isStillTheSame(const Facts& facts) {
    const Facts now = probe(facts.device, facts.mountPoint, facts.system);
    if(now.device != facts.device || now.fsType != facts.fsType || now.size != facts.size || now.uuid != facts.uuid || now.partUuid != facts.partUuid)
        return false;
    if(facts.uuid.isEmpty() && now.label != facts.label) return false;   // nothing else tells two such volumes apart
    return !isManagedBySystem(now);
}

QString formatTool() { return explorerResolveProgram(QStringLiteral("gnome-disks")); }

bool canFormat(const Facts& facts) { return !facts.device.isEmpty() && !isManagedBySystem(facts) && !formatTool().isEmpty(); }

bool openFormatTool(const Facts& facts) {
    if(!canFormat(facts) || !isStillTheSame(facts)) return false;
    return QProcess::startDetached(formatTool(), {QStringLiteral("--block-device"), facts.device, QStringLiteral("--format-device")});
}

void rename(const Facts& facts, const QString& newLabel, QObject* context, std::function<void(bool, const QString&)> done) {
    if(!canRename(facts)) { done(false, tr("Não é possível renomear este volume.")); return; }
    if(!isStillTheSame(facts)) { done(false, tr("A unidade não está mais disponível.")); return; }
    // ext* tools cut a long label silently: refuse it here instead
    if(newLabel.toUtf8().size() > labelLimit(facts.fsType) && (facts.fsType.startsWith(QLatin1String("ext")) || facts.fsType == QLatin1String("xfs"))) {
        done(false, tr("O nome é longo demais para este sistema de arquivos."));
        return;
    }
    const auto failed = [done](const QDBusError& error) {
        // the user closed the authentication dialog: nothing to report
        if(error.name() == QLatin1String("org.freedesktop.UDisks2.Error.NotAuthorizedDismissed")) done(false, QString());
        else done(false, error.message().isEmpty() ? error.name() : error.message());
    };
    QDBusMessage resolve = udisksCall(QStringLiteral("/org/freedesktop/UDisks2/Manager"), "org.freedesktop.UDisks2.Manager", "ResolveDevice");
    resolve << QVariantMap{{QStringLiteral("path"), facts.device}} << QVariantMap();
    auto* first = new QDBusPendingCallWatcher(bus().asyncCall(resolve), context);
    const auto setLabel = [context, newLabel, done, failed](const QString& object) {
        QDBusMessage set = udisksCall(object, "org.freedesktop.UDisks2.Filesystem", "SetLabel");
        set << newLabel << QVariantMap();
        auto* call = new QDBusPendingCallWatcher(bus().asyncCall(set, kAuthTimeoutMs), context);
        QObject::connect(call, &QDBusPendingCallWatcher::finished, context, [done, failed](QDBusPendingCallWatcher* w) {
            w->deleteLater();
            const QDBusPendingReply<> result = *w;
            if(result.isError()) failed(result.error());
            else done(true, QString());
        });
    };
    QObject::connect(first, &QDBusPendingCallWatcher::finished, context, [context, uuid = facts.uuid, done, failed, setLabel](QDBusPendingCallWatcher* watcher) {
        watcher->deleteLater();
        const QDBusPendingReply<QList<QDBusObjectPath>> reply = *watcher;
        if(reply.isError()) { failed(reply.error()); return; }
        if(reply.value().size() != 1) { done(false, tr("A unidade não está mais disponível.")); return; }
        const QString object = reply.value().first().path();
        if(uuid.isEmpty()) { setLabel(object); return; }
        // the object UDisks holds for that device must be the file system that was being renamed
        QDBusMessage get = udisksCall(object, "org.freedesktop.DBus.Properties", "Get");
        get << QStringLiteral("org.freedesktop.UDisks2.Block") << QStringLiteral("IdUUID");
        auto* check = new QDBusPendingCallWatcher(bus().asyncCall(get), context);
        QObject::connect(check, &QDBusPendingCallWatcher::finished, context, [object, uuid, done, failed, setLabel](QDBusPendingCallWatcher* w) {
            w->deleteLater();
            const QDBusPendingReply<QDBusVariant> answer = *w;
            if(answer.isError()) failed(answer.error());
            else if(answer.value().variant().toString().compare(uuid, Qt::CaseInsensitive) != 0) done(false, tr("A unidade não está mais disponível."));
            else setLabel(object);
        });
    });
}

QString createDesktopShortcut(const QString& name, const QString& uri, const QString& iconName, QString* error) {
    const auto fail = [error](const QString& why) { if(error) *error = why; return QString(); };
    // the Desktop of the libraries (it can be moved in Preferences). Only the system's own folder is made when it is missing: a folder
    // the user chose that is not there is reported, not invented.
    const QString dir = ExplorerLibraries::path(ExplorerLibraries::Desktop);
    if(dir.isEmpty() || !(ExplorerLibraries::isCustomPath(ExplorerLibraries::Desktop) ? QFileInfo(dir).isDir() : QDir().mkpath(dir)))
        return fail(ExplorerLibraries::customName(ExplorerLibraries::Desktop).isEmpty() ? tr("A Área de Trabalho não está disponível.")
                    : tr("A pasta \"%1\" não está disponível.").arg(ExplorerLibraries::name(ExplorerLibraries::Desktop)));
    QString base = name;
    base.replace(QLatin1Char('/'), QLatin1Char('_'));
    base.replace(QLatin1Char('\n'), QLatin1Char(' '));
    while(base.toUtf8().size() > 180) base.chop(1);   // a file name is at most 255 bytes
    const QString first = QObject::tr("%1 - Atalho").arg(base);
    const QByteArray body = QStringLiteral("[Desktop Entry]\nType=Link\nName=%1\nIcon=%2\nURL=%3\n")
                                .arg(entryValue(QObject::tr("%1 - Atalho").arg(name)), entryValue(iconName), entryValue(uri)).toUtf8();
    for(int n = 1; n < 1000; ++n) {
        const QString file = dir + QLatin1Char('/') + (n == 1 ? first : QObject::tr("%1 (%2)").arg(first).arg(n)) + QStringLiteral(".desktop");
        const QByteArray path = QFile::encodeName(file);
        // O_EXCL: never replaces a file, never writes through a link planted under that name
        const int fd = ::open(path.constData(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0755);
        if(fd < 0) {
            if(errno == EEXIST) continue;
            return fail(QString::fromLocal8Bit(strerror(errno)));
        }
        const bool written = ::write(fd, body.constData(), size_t(body.size())) == ssize_t(body.size());
        const int saved = errno;
        ::close(fd);
        if(!written) { ::unlink(path.constData()); return fail(QString::fromLocal8Bit(strerror(saved))); }
        return file;
    }
    return fail(QString::fromLocal8Bit(strerror(EEXIST)));
}

#ifdef EXPLORER_TEST_HOOKS
void setSystemRootForTests(const QString& root) { systemRoot() = root; }
void setBusForTests(const QString& connectionName) { busName() = connectionName; }
#endif

}  // namespace ExplorerVolume
}  // namespace PCManFM
