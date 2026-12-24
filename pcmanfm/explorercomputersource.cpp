// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// GIO source of the "Este Computador" page: GVolumeMonitor volumes, network mounts and the root filesystem.
// Never mounts, unmounts or ejects on its own: open()/eject() are only called after a user click.
#include "explorercomputerpage.h"
#include "explorerstyle_nav.h"

#include <libfm-qt6/mountoperation.h>

#include <gio/gio.h>

#include <QCoreApplication>
#include <QFile>
#include <QHash>
#include <QLocale>
#include <QPointer>
#include <QTimer>
#include <memory>

namespace PCManFM {

QStringList explorerDedupeIds(const QStringList& keys) {
    const QSet<QString> reserved(keys.cbegin(), keys.cend());   // a suffixed id must not land on another entry's real key
    QSet<QString> used;
    QStringList out;
    for(const QString& key : keys) {
        QString id = key;
        int n = 2;
        while(used.contains(id) || (id != key && reserved.contains(id))) id = key + QLatin1Char('#') + QString::number(n++);
        used.insert(id);
        out << id;
    }
    return out;
}

bool explorerVolumeEjectable(bool canEject, bool driveRemovable, bool mounted, bool canUnmount) { return canEject || (driveRemovable && mounted && canUnmount); }

namespace {
QString fromC(const char* s) { return s ? QString::fromUtf8(s) : QString(); }

struct SpaceInfo { qint64 total = -1, free = -1; QString fs; };

QString keyOfVolume(GVolume* v) {
    QString key;
    if(char* uuid = g_volume_get_uuid(v)) { key = fromC(uuid); g_free(uuid); }
    if(key.isEmpty())
        if(char* dev = g_volume_get_identifier(v, G_VOLUME_IDENTIFIER_KIND_UNIX_DEVICE)) { key = fromC(dev); g_free(dev); }
    if(key.isEmpty())
        if(char* n = g_volume_get_name(v)) { key = fromC(n); g_free(n); }
    return QStringLiteral("vol:") + key;
}
// The volumes of one monitor snapshot with their (unique) ids, in the monitor's order; scan(), open() and eject() all go through this.
struct VolumeIds {
    GList* volumes = nullptr;
    QStringList ids;
    explicit VolumeIds(GVolumeMonitor* monitor) {
        volumes = g_volume_monitor_get_volumes(monitor);
        QStringList keys;
        for(GList* l = volumes; l; l = l->next) keys << keyOfVolume(G_VOLUME(l->data));
        ids = explorerDedupeIds(keys);
    }
    ~VolumeIds() { g_list_free_full(volumes, g_object_unref); }
    VolumeIds(const VolumeIds&) = delete;
    VolumeIds& operator=(const VolumeIds&) = delete;
    // a new reference to the volume with this id (null when it is gone)
    GVolume* find(const QString& id) const {
        int i = 0;
        for(GList* l = volumes; l; l = l->next, ++i) if(ids.value(i) == id) return G_VOLUME(g_object_ref(l->data));
        return nullptr;
    }
};
QString uriOfMount(GMount* m) {
    QString uri;
    if(GFile* root = g_mount_get_root(m)) {
        if(char* u = g_file_get_uri(root)) { uri = fromC(u); g_free(u); }
        g_object_unref(root);
    }
    return uri;
}
QString idOfMount(GMount* m) { return QStringLiteral("mnt:") + uriOfMount(m); }

bool iconIsOptical(GIcon* icon) {
    if(!icon || !G_IS_THEMED_ICON(icon)) return false;
    for(const char* const* n = g_themed_icon_get_names(G_THEMED_ICON(icon)); n && *n; ++n) {
        const QString s = fromC(*n);
        if(s.contains(QLatin1String("optical")) || s.contains(QLatin1String("cdrom")) || s.contains(QLatin1String("dvd"))) return true;
    }
    return false;
}
}  // namespace

struct ExplorerGioComputerSource::Private {
    ExplorerGioComputerSource* q = nullptr;
    GVolumeMonitor* monitor = nullptr;
    GCancellable* cancel = nullptr;
    QList<ExplorerDriveEntry> entries;
    QHash<QString, SpaceInfo> space;       // by entry id; filled asynchronously
    QHash<QString, QString> spaceUri;      // uri the cached space belongs to
    QTimer debounce;
    QList<gulong> handlers;
    quint64 generation = 0;
    bool capacities = true;                // false: no capacity queries at all (window-level eject source)
    bool active = true;                    // false: the tab left the page, the monitor handlers are blocked
    struct InFlight { QString uri; quint64 gen; };
    QHash<QString, InFlight> inFlight;     // capacity queries running per entry: a rescan does not ask the same question twice
    QHash<QString, int> started;           // capacity queries started per entry (tests)
    QSet<QString> stale;                   // entries whose cached capacity must be asked again (kept on screen meanwhile)
    QElapsedTimer sinceRequery;            // the last "ask everything again" (a window re-activated in a row asks once)

    static void onMonitorEvent(GVolumeMonitor*, gpointer, gpointer user) {
        static_cast<Private*>(user)->debounce.start();
    }

    struct Query { QPointer<ExplorerGioComputerSource> src; QString id, uri; quint64 gen; };
    static void onSpace(GObject* obj, GAsyncResult* res, gpointer user) {
        std::unique_ptr<Query> q(static_cast<Query*>(user));
        GFileInfo* info = g_file_query_filesystem_info_finish(G_FILE(obj), res, nullptr);
        if(info && q->src && q->gen == q->src->d->generation) {
            SpaceInfo s;
            if(g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_FILESYSTEM_SIZE)) s.total = qint64(g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_FILESYSTEM_SIZE));
            if(g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_FILESYSTEM_FREE)) s.free = qint64(g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_FILESYSTEM_FREE));
            if(const char* t = g_file_info_get_attribute_string(info, G_FILE_ATTRIBUTE_FILESYSTEM_TYPE)) s.fs = fromC(t).toUpper();
            q->src->d->space.insert(q->id, s);
            q->src->d->spaceUri.insert(q->id, q->uri);
            if(q->src->d->active) q->src->d->debounce.start();   // inactive: the cache is warm for when the page comes back, nothing is reported now
        }
        if(q->src) {
            const auto running = q->src->d->inFlight.constFind(q->id);
            if(running != q->src->d->inFlight.cend() && running->gen == q->gen && running->uri == q->uri) q->src->d->inFlight.remove(q->id);
        }
        if(info) g_object_unref(info);
    }
    void queryTotals(const ExplorerDriveEntry& e) {
        if(!capacities) return;
        if(e.uri.isEmpty() || (spaceUri.value(e.id) == e.uri && space.contains(e.id) && !stale.contains(e.id))) return;
        const auto running = inFlight.constFind(e.id);
        if(running != inFlight.cend() && running->gen == generation && running->uri == e.uri) return;   // already asked, answer pending
        inFlight.insert(e.id, {e.uri, generation});
        stale.remove(e.id);
        ++started[e.id];
        GFile* f = g_file_new_for_uri(e.uri.toUtf8().constData());
        g_file_query_filesystem_info_async(f, "filesystem::size,filesystem::free,filesystem::type", G_PRIORITY_LOW, cancel, onSpace,
                                           new Query{q, e.id, e.uri, generation});
        g_object_unref(f);
    }

    void requery() {
        sinceRequery.restart();
        for(const ExplorerDriveEntry& e : std::as_const(entries)) stale.insert(e.id);
        scan();
    }

    void scan() {
        QList<ExplorerDriveEntry> list;
        QHash<QByteArray, ExplorerMountEntry> mounts;
        {
            QFile f(QStringLiteral("/proc/self/mountinfo"));
            if(f.open(QIODevice::ReadOnly))
                for(const ExplorerMountEntry& m : explorerParseMountInfo(f.readAll())) mounts.insert(m.mountPoint, m);
        }
        const auto isNetworkRoot = [&](GFile* root) {
            if(!root) return false;
            if(!g_file_is_native(root)) return true;
            bool net = false;
            if(char* local = g_file_get_path(root)) {
                const auto found = mounts.constFind(QByteArray(local));
                if(found != mounts.cend()) net = explorerIsNetworkFilesystem(found->fsType, found->source);
                g_free(local);
            }
            return net;
        };
        const auto fill = [&](ExplorerDriveEntry& e, GMount* mount) {
            if(!mount) return;
            e.mounted = true;
            if(GFile* root = g_mount_get_root(mount)) {
                if(char* u = g_file_get_uri(root)) { e.uri = fromC(u); g_free(u); }
                e.native = g_file_is_native(root);
                g_object_unref(root);
            }
        };

        // root filesystem: always there, always mounted ("Sistema de arquivos"; the system volume of this machine)
        {
            ExplorerDriveEntry e;
            e.id = QStringLiteral("root");
            e.name = QCoreApplication::translate("ExplorerComputer", "Sistema de arquivos");
            e.kind = ExplorerDriveEntry::Fixed;
            e.system = true;
            e.mounted = true;
            e.uri = QStringLiteral("file:///");
            const auto rootMount = mounts.constFind(QByteArrayLiteral("/"));
            if(rootMount != mounts.cend() && rootMount->source.startsWith("/dev/")) e.device = QString::fromUtf8(rootMount->source);
            list << e;
        }
        QSet<QString> seenMounts;
        const VolumeIds volumeIds(monitor);
        int volumeIndex = 0;
        for(GList* l = volumeIds.volumes; l; l = l->next, ++volumeIndex) {
            GVolume* v = G_VOLUME(l->data);
            ExplorerDriveEntry e;
            e.id = volumeIds.ids.at(volumeIndex);
            char* name = g_volume_get_name(v);
            e.name = fromC(name);
            g_free(name);
            GIcon* icon = g_volume_get_icon(v);
            const bool optical = iconIsOptical(icon);
            if(icon) g_object_unref(icon);
            bool removable = g_volume_can_eject(v);
            if(GDrive* d = g_volume_get_drive(v)) {
                removable = removable || g_drive_is_removable(d) || g_drive_is_media_removable(d);
                g_object_unref(d);
            }
            e.canEject = g_volume_can_eject(v);
            if(char* dev = g_volume_get_identifier(v, G_VOLUME_IDENTIFIER_KIND_UNIX_DEVICE)) { e.device = fromC(dev); g_free(dev); }
            GMount* mount = g_volume_get_mount(v);
            // A removable drive (USB disk, card) may answer can_eject = false and still be \"Ejetar\" on Windows: GIO only says can_unmount (a USB HDD in
            // an enclosure without power-off reports can_eject = can_stop = 0 with is_removable = 1). Ejecting such a drive is unmounting it (flush, then
            // the user may pull the cable): eject() below does exactly that when the volume cannot be ejected.
            e.canEject = explorerVolumeEjectable(e.canEject, removable, mount != nullptr, mount && g_mount_can_unmount(mount));
            fill(e, mount);
            if(mount) {
                seenMounts.insert(idOfMount(mount));
                if(GFile* root = g_mount_get_root(mount)) {
                    if(isNetworkRoot(root)) { e.kind = ExplorerDriveEntry::Network; e.canDisconnect = true; e.canEject = false; }
                    g_object_unref(root);
                }
                g_object_unref(mount);
            }
            if(e.kind != ExplorerDriveEntry::Network) e.kind = optical ? ExplorerDriveEntry::Optical : (removable ? ExplorerDriveEntry::Removable : ExplorerDriveEntry::Fixed);
            if(e.kind == ExplorerDriveEntry::Optical) {
                // Windows: "Unidade de CD (D:)" is the first line and the disc label the second one.
                e.label = e.name;
                e.name = QCoreApplication::translate("ExplorerComputer", "Unidade de CD");
            }
            list << e;
        }
        // optical drives without a disc have no GVolume: the Windows page still shows "Unidade de CD" (name only, no bar)
        GList* drives = g_volume_monitor_get_connected_drives(monitor);
        for(GList* l = drives; l; l = l->next) {
            GDrive* d = G_DRIVE(l->data);
            if(g_drive_has_volumes(d) || g_drive_has_media(d)) continue;
            GIcon* icon = g_drive_get_icon(d);
            const bool optical = iconIsOptical(icon);
            if(icon) g_object_unref(icon);
            if(!optical) continue;
            ExplorerDriveEntry e;
            char* dn = g_drive_get_name(d);
            e.id = QStringLiteral("drv:") + fromC(dn);
            g_free(dn);
            e.name = QCoreApplication::translate("ExplorerComputer", "Unidade de CD");
            e.kind = ExplorerDriveEntry::Optical;
            if(char* dev = g_drive_get_identifier(d, G_DRIVE_IDENTIFIER_KIND_UNIX_DEVICE)) { e.device = fromC(dev); g_free(dev); }
            e.canEject = g_drive_can_eject(d);
            list << e;
        }
        g_list_free_full(drives, g_object_unref);
        // mounts without a volume: network shares (smb://, sftp://, ...) and other virtual mounts the user opened
        GList* mountList = g_volume_monitor_get_mounts(monitor);
        for(GList* l = mountList; l; l = l->next) {
            GMount* m = G_MOUNT(l->data);
            if(g_mount_is_shadowed(m)) continue;
            if(GVolume* vol = g_mount_get_volume(m)) { g_object_unref(vol); continue; }
            ExplorerDriveEntry e;
            e.id = idOfMount(m);
            if(seenMounts.contains(e.id)) continue;
            char* name = g_mount_get_name(m);
            e.name = fromC(name);
            g_free(name);
            fill(e, m);
            bool net = false;
            if(GFile* root = g_mount_get_root(m)) { net = isNetworkRoot(root); g_object_unref(root); }
            e.kind = net ? ExplorerDriveEntry::Network : ExplorerDriveEntry::Fixed;
            e.canDisconnect = net;
            e.canEject = !net && g_mount_can_eject(m);
            if(!net && e.uri.isEmpty()) continue;
            list << e;
        }
        g_list_free_full(mountList, g_object_unref);

        // two drives of the same model / two mounts of one URI share a key as well: every id on the page is unique
        QStringList allIds;
        for(const ExplorerDriveEntry& e : std::as_const(list)) allIds << e.id;
        allIds = explorerDedupeIds(allIds);
        for(int i = 0; i < list.size(); ++i) list[i].id = allIds.at(i);

        for(ExplorerDriveEntry& e : list) {
            queryTotals(e);
            const auto s = space.constFind(e.id);
            if(s != space.cend() && spaceUri.value(e.id) == e.uri) { e.total = s->total; e.free = s->free; e.fsType = s->fs; }
        }
        entries = list;
    }
};

ExplorerGioComputerSource::ExplorerGioComputerSource(QObject* parent, bool capacities) : ExplorerComputerSource(parent), d(new Private) {
    d->q = this;
    d->capacities = capacities;
    d->monitor = g_volume_monitor_get();
    d->cancel = g_cancellable_new();
    d->debounce.setSingleShot(true);
    d->debounce.setInterval(150);
    connect(&d->debounce, &QTimer::timeout, this, [this] { d->scan(); Q_EMIT changed(); });
    for(const char* sig : {"volume-added", "volume-removed", "volume-changed", "mount-added", "mount-removed", "mount-changed", "drive-connected",
                           "drive-disconnected", "drive-changed"})
        d->handlers << g_signal_connect(d->monitor, sig, G_CALLBACK(Private::onMonitorEvent), d);
    d->scan();
}

ExplorerGioComputerSource::~ExplorerGioComputerSource() {
    ++d->generation;
    g_cancellable_cancel(d->cancel);
    for(gulong h : std::as_const(d->handlers)) g_signal_handler_disconnect(d->monitor, h);
    g_object_unref(d->cancel);
    g_object_unref(d->monitor);
    delete d;
}

QList<ExplorerDriveEntry> ExplorerGioComputerSource::entries() const { return d->entries; }

void ExplorerGioComputerSource::rescan() {
    d->scan();
    Q_EMIT changed();
}

int ExplorerGioComputerSource::queriesStarted(const QString& id) const { return d->started.value(id); }

void ExplorerGioComputerSource::refresh() {
    // Refresh: forget the cached capacities, rescan (no mount, no unmount)
    ++d->generation;
    d->space.clear();
    d->spaceUri.clear();
    d->scan();
    Q_EMIT changed();
}

void ExplorerGioComputerSource::open(const QString& id, std::function<void(const QString&, const QString&)> done) {
    if(id == QLatin1String("root")) { done(QStringLiteral("file:///"), QString()); return; }
    for(const ExplorerDriveEntry& e : std::as_const(d->entries))
        if(e.id == id && e.mounted && !e.uri.isEmpty()) { done(e.uri, QString()); return; }
    // not mounted: the one place where this page mounts, because the user asked for it (double click / Enter / Open)
    // the reference lives as long as the connection below: when this source dies mid-mount the lambda is destroyed with it and releases it
    const std::shared_ptr<GVolume> target(VolumeIds(d->monitor).find(id), [](GVolume* v) { if(v) g_object_unref(v); });
    if(!target) { done(QString(), QCoreApplication::translate("ExplorerComputer", "A unidade não está mais disponível.")); return; }
    // L4: NOT interactive: libfm would open its own English "Error" box on a failure; the password / question dialogs are signals of the GIO
    // operation and still appear. A failure is reported through operationFailed() in the Windows wording (explorerneterrors.h).
    auto* op = new Fm::MountOperation(false);
    static_cast<QObject*>(op)->setParent(this);   // (MountOperation::setParent takes a QWidget) owned: it cannot outlive the source (its destructor cancels the GIO operation)
    QPointer<ExplorerGioComputerSource> self(this);
    connect(op, &Fm::MountOperation::finished, this, [self, name = nameOfEntry(id)](GError* error) {
        if(error && self) self->reportFailure(error->domain, error->code, QString::fromUtf8(error->message), ExplorerNetErrors::Operation::Mount, name, {});
    });
    connect(op, &Fm::MountOperation::finished, this, [self, target, done](GError* error) {
        QString uri;
        if(!error)
            if(GMount* m = g_volume_get_mount(target.get())) { uri = uriOfMount(m); g_object_unref(m); }
        if(self) { self->d->debounce.start(); }
        // No message here: a failure was reported by operationFailed() above; without an error (the password dialog was cancelled: libfm
        // clears the error) the user chose this. A second dialog / a warning after cancelling would be wrong.
        done(uri, QString());
    });
    op->mount(target.get());
}

void ExplorerGioComputerSource::eject(const QString& id) {
    GVolume* vol = VolumeIds(d->monitor).find(id);
    auto* op = new Fm::MountOperation(false);   // L4: see open()
    static_cast<QObject*>(op)->setParent(this);
    QPointer<ExplorerGioComputerSource> self(this);
    QString rootUri;
    for(const ExplorerDriveEntry& e : std::as_const(d->entries)) if(e.id == id) rootUri = e.uri;
    connect(op, &Fm::MountOperation::finished, this, [self, rootUri](GError* error) {
        if(!error && self) Q_EMIT self->ejected(rootUri);
    });
    connect(op, &Fm::MountOperation::finished, this, [self, id, name = nameOfEntry(id)](GError* error) {
        if(error && self) self->reportFailure(error->domain, error->code, QString::fromUtf8(error->message), ExplorerNetErrors::Operation::Eject, name, [self, id] { if(self) self->eject(id); });
    });
    if(!vol && id.startsWith(QLatin1String("drv:"))) {   // an optical drive without a disc: only the tray
        ejectDrive(id);
        delete op;
        return;
    }
    if(vol) {
        GMount* m = g_volume_get_mount(vol);
        bool network = false;
        if(m) { for(const ExplorerDriveEntry& e : std::as_const(d->entries)) if(e.id == id) network = e.canDisconnect; }
        if(m) g_object_unref(m);
        if(network || !g_volume_can_eject(vol)) op->unmount(vol); else op->eject(vol);   // a removable drive that cannot be ejected is \"ejected\" by unmounting it
        g_object_unref(vol);
        return;
    }
    GList* mountList = g_volume_monitor_get_mounts(d->monitor);
    for(GList* l = mountList; l; l = l->next) {
        GMount* m = G_MOUNT(l->data);
        if(idOfMount(m) != id) continue;
        if(g_mount_can_eject(m)) op->eject(m); else op->unmount(m);
        g_list_free_full(mountList, g_object_unref);
        return;
    }
    g_list_free_full(mountList, g_object_unref);
    delete op;
}

void ExplorerGioComputerSource::ejectDrive(const QString& id) {
    struct Request { QPointer<ExplorerGioComputerSource> source; QString id, name; };
    GList* drives = g_volume_monitor_get_connected_drives(d->monitor);
    for(GList* l = drives; l; l = l->next) {
        GDrive* drive = G_DRIVE(l->data);
        char* dn = g_drive_get_name(drive);
        const bool wanted = QStringLiteral("drv:") + fromC(dn) == id && g_drive_can_eject(drive);
        g_free(dn);
        if(!wanted) continue;
        g_drive_eject_with_operation(drive, G_MOUNT_UNMOUNT_NONE, nullptr, d->cancel, [](GObject* object, GAsyncResult* result, gpointer user) {
            std::unique_ptr<Request> request(static_cast<Request*>(user));
            GError* error = nullptr;
            if(!g_drive_eject_with_operation_finish(G_DRIVE(object), result, &error) && error) {
                if(request->source && !g_error_matches(error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
                    request->source->reportFailure(error->domain, error->code, QString::fromUtf8(error->message), ExplorerNetErrors::Operation::Eject, request->name, {});
                g_error_free(error);
            }
        }, new Request{this, id, nameOfEntry(id)});
        break;
    }
    g_list_free_full(drives, g_object_unref);
}

QString ExplorerGioComputerSource::nameOfEntry(const QString& id) const {
    for(const ExplorerDriveEntry& e : std::as_const(d->entries))
        if(e.id == id) return e.name;
    return QString();
}

void ExplorerGioComputerSource::reportFailure(quint32 domain, int code, const QString& message, ExplorerNetErrors::Operation operation, const QString& name, std::function<void()> retry) {
    ExplorerNetErrors::Input in;
    in.operation = operation;
    in.domain = ExplorerNetErrors::domainOf(domain);
    in.code = code;
    in.name = name;
    in.message = message;
    Q_EMIT operationFailed(in, std::move(retry));
}

void ExplorerGioComputerSource::setActive(bool active) {
    if(active == d->active) return;
    d->active = active;
    if(!active) {
        d->debounce.stop();   // events already seen are dropped: coming back rescans anyway
        for(gulong h : std::as_const(d->handlers)) g_signal_handler_block(d->monitor, h);
        return;
    }
    for(gulong h : std::as_const(d->handlers)) g_signal_handler_unblock(d->monitor, h);
    d->requery();            // what happened meanwhile, capacities included (the old numbers stay until the new ones arrive)
    Q_EMIT changed();
}

void ExplorerGioComputerSource::viewed() {
    if(!d->active) return;
    if(d->sinceRequery.isValid() && !d->sinceRequery.hasExpired(2000)) return;
    d->requery();
    Q_EMIT changed();
}

bool ExplorerGioComputerSource::listening() const {
    if(!d->active || d->handlers.isEmpty()) return false;
    for(const char* sig : {"volume-added", "volume-removed", "volume-changed", "mount-added", "mount-removed", "mount-changed", "drive-connected",
                           "drive-disconnected", "drive-changed"}) {
        const guint id = g_signal_lookup(sig, G_TYPE_FROM_INSTANCE(d->monitor));
        if(!g_signal_handler_find(d->monitor, GSignalMatchType(G_SIGNAL_MATCH_ID | G_SIGNAL_MATCH_DATA | G_SIGNAL_MATCH_UNBLOCKED), id, 0, nullptr, nullptr, d))
            return false;
    }
    return true;
}

namespace {
std::function<ExplorerComputerSource*(QObject*)>& sourceFactory() {
    static std::function<ExplorerComputerSource*(QObject*)> f;
    return f;
}
}  // namespace

ExplorerComputerSource* explorerCreateComputerSource(QObject* parent) {
    if(sourceFactory()) return sourceFactory()(parent);
    return new ExplorerGioComputerSource(parent);
}

namespace {
std::function<ExplorerComputerSource*(QObject*)>& ejectSourceFactory() {
    static std::function<ExplorerComputerSource*(QObject*)> f;
    return f;
}
}  // namespace

ExplorerComputerSource* explorerCreateEjectSource(QObject* parent) {
    if(ejectSourceFactory()) return ejectSourceFactory()(parent);
    return new ExplorerGioComputerSource(parent, false);
}

void explorerSetEjectSourceFactory(std::function<ExplorerComputerSource*(QObject*)> factory) { ejectSourceFactory() = std::move(factory); }

void explorerSetComputerSourceFactory(std::function<ExplorerComputerSource*(QObject*)> factory) { sourceFactory() = std::move(factory); }

}  // namespace PCManFM
