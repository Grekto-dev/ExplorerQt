// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerhomesource.h"
#include "explorerhomestore.h"
#include "explorersafetext.h"
#include "explorerbreadcrumb.h"
#include "explorerlibraries.h"

#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/filepath.h>

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QMimeDatabase>
#include <QPointer>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QXmlStreamReader>
#include <algorithm>
#include <atomic>
#include <gio/gio.h>
#include <pthread.h>

namespace PCManFM {

namespace {
QString sXbelOverride;
std::function<ExplorerHomeSource*(QObject*)> sFactory;

QString xbelPath() {
    if(!sXbelOverride.isEmpty()) return sXbelOverride;
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/recently-used.xbel");
}

QString uriOfLocal(const QString& path) {
    gchar* u = g_filename_to_uri(path.toUtf8().constData(), nullptr, nullptr);
    const QString out = u ? QString::fromUtf8(u) : QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);
    g_free(u);
    return out;
}

bool hasFileScheme(const QString& uri) { return uri.startsWith(QLatin1String("file:")); }
// w20 (H5): only file:///path (and file://localhost/path) is a local file; "file://etc/passwd" names the HOST "etc", which QUrl::toLocalFile()
// would turn into the local path "//etc/passwd".
bool isLocalUri(const QString& uri) {
    if(!hasFileScheme(uri)) return false;
    const QString host = QUrl(uri, QUrl::TolerantMode).host();
    return host.isEmpty() || host.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0;
}

// The local path of a file: URI that isLocalUri() accepted ("file://localhost/x" is /x; QUrl::toLocalFile() would make it the UNC "//localhost/x").
QString localPathOfUri(const QString& uri) {
    const QUrl url(uri, QUrl::TolerantMode);
    return url.host().isEmpty() ? url.toLocalFile() : url.path(QUrl::FullyDecoded);
}

std::atomic<int> sXbelReads{0};
std::function<void(const QString&)> sStatHook;
QMutex sStatHookMutex;
void noteStat(const QString& path) {
    std::function<void(const QString&)> hook;
    { QMutexLocker lock(&sStatHookMutex); hook = sStatHook; }
    if(hook) hook(path);
}

struct KnownFolder { ExplorerLibraries::Id id; const char* role; const char* name; };
const KnownFolder kKnown[] = {
    {ExplorerLibraries::Desktop, "desktop", QT_TRANSLATE_NOOP("PCManFM::ExplorerHome", "Área de Trabalho")},
    {ExplorerLibraries::Downloads, "downloads", QT_TRANSLATE_NOOP("PCManFM::ExplorerHome", "Downloads")},
    {ExplorerLibraries::Documents, "documents", QT_TRANSLATE_NOOP("PCManFM::ExplorerHome", "Documentos")},
    {ExplorerLibraries::Pictures, "pictures", QT_TRANSLATE_NOOP("PCManFM::ExplorerHome", "Imagens")},
    {ExplorerLibraries::Music, "music", QT_TRANSLATE_NOOP("PCManFM::ExplorerHome", "Músicas")},
    {ExplorerLibraries::Videos, "videos", QT_TRANSLATE_NOOP("PCManFM::ExplorerHome", "Vídeos")},
};
}  // namespace

QString explorerHomeLocationText(const QString& localDir) {
    const QString dir = QDir::cleanPath(localDir);
    const QString home = QDir::cleanPath(QDir::homePath());
    for(const KnownFolder& k : kKnown) {
        const QString p = QDir::cleanPath(ExplorerLibraries::path(k.id));
        if(!p.isEmpty() && p != home && p == dir) return QCoreApplication::translate("PCManFM::ExplorerHome", k.name);
    }
    const QString user = QFileInfo(home).fileName();
    if(dir == home) return user;
    if(dir.startsWith(home + QLatin1Char('/'))) return user + QLatin1Char('/') + dir.mid(home.size() + 1);
    return dir;
}

QString explorerHomeNameOfUri(const QString& uri) {
    const QUrl url(uri, QUrl::TolerantMode);
    QString name = url.path(QUrl::FullyDecoded);
    while(name.endsWith(QLatin1Char('/')) && name.size() > 1) name.chop(1);
    name = name.mid(name.lastIndexOf(QLatin1Char('/')) + 1);
    return name.isEmpty() ? url.host() : name;
}

QString explorerHomeParentTextOfUri(const QString& uri) {
    QUrl url(uri, QUrl::TolerantMode);
    if(url.isLocalFile()) return explorerHomeLocationText(QFileInfo(url.toLocalFile()).absolutePath());
    QString path = url.path(QUrl::FullyDecoded);
    while(path.endsWith(QLatin1Char('/')) && path.size() > 1) path.chop(1);
    path = path.left(path.lastIndexOf(QLatin1Char('/')));
    return url.scheme() + QStringLiteral("://") + url.host() + path;
}

QList<ExplorerHomeFile> explorerParseRecentXbel(QIODevice* device, qint64 maxBytes, int maxEntries) {
    QList<ExplorerHomeFile> out;
    if(!device || !device->isOpen()) return out;
    const QByteArray data = device->read(maxBytes);
    QXmlStreamReader xml(data);
    ExplorerHomeFile cur;
    bool inBookmark = false;
    while(!xml.atEnd()) {
        const auto token = xml.readNext();
        if(token == QXmlStreamReader::StartElement) {
            if(xml.name() == QLatin1String("bookmark") && xml.namespaceUri().isEmpty()) {
                cur = ExplorerHomeFile();
                inBookmark = true;
                cur.uri = xml.attributes().value(QLatin1String("href")).toString();
                for(const char* attr : {"visited", "modified", "added"}) {
                    const QDateTime t = QDateTime::fromString(xml.attributes().value(QLatin1String(attr)).toString(), Qt::ISODate);
                    if(t.isValid()) { cur.accessed = t.toUTC(); break; }
                }
            } else if(inBookmark && xml.name() == QLatin1String("mime-type")) {
                cur.mime = xml.attributes().value(QLatin1String("type")).toString();
            }
        } else if(token == QXmlStreamReader::EndElement && inBookmark && xml.name() == QLatin1String("bookmark")) {
            inBookmark = false;
            if(!cur.uri.isEmpty() && cur.mime != QLatin1String("inode/directory") && out.size() < 50000) out.append(cur);
        }
    }
    // a broken file keeps what parsed before the error
    std::sort(out.begin(), out.end(), [](const ExplorerHomeFile& a, const ExplorerHomeFile& b) {
        if(a.accessed != b.accessed) return a.accessed > b.accessed;
        return a.uri < b.uri;
    });
    if(out.size() > maxEntries) out = out.mid(0, maxEntries);
    return out;
}

namespace {
// What one snapshot may spend on the disk: a time budget for all the stat() of the build and the mount table (read once, kernel memory) that
// tells which local paths lie on a remote/user-space file system, which are never touched (a dead mount parks the thread for good).
struct StatBudget {
    QElapsedTimer clock;
    int budgetMs = 0;
    CrumbIO::MountTable mounts;
    bool haveMounts = false;
    bool spent() const { return budgetMs > 0 && clock.elapsed() >= budgetMs; }
    bool mayStat(const QString& path) const {
        if(spent()) return false;
        return !(haveMounts && mounts.isRemote(QFile::encodeName(path)));
    }
};

// Fills name/location/local of a row from its URI; false when the row must be dropped (a local entry that is gone or a folder).
// A row that may not be asked (remote mount, budget spent) is kept as it is named, unverified: the next refresh looks again.
bool completeFile(ExplorerHomeFile& f, bool allowDir, StatBudget* budget = nullptr) {
    f.local = isLocalUri(f.uri);
    if(hasFileScheme(f.uri) && !f.local) return false;   // a host other than this machine: not something to list or stat as a local path
    if(f.local) {
        const QString path = localPathOfUri(f.uri);
        if(path.isEmpty()) return false;
        const QFileInfo fi(path);
        if(!budget || budget->mayStat(path)) {
            noteStat(path);
            if(!fi.exists()) return false;   // the one stat of the row (this runs off the GUI thread)
            f.isDir = fi.isDir();
            if(f.isDir && !allowDir) return false;
            f.size = f.isDir ? -1 : fi.size();
        } else {
            f.isDir = false;
            f.size = -1;
        }
        f.name = fi.fileName();
        f.location = explorerHomeLocationText(fi.absolutePath());
    } else {
        f.name = explorerHomeNameOfUri(f.uri);
        f.location = explorerHomeParentTextOfUri(f.uri);
    }
    if(f.name.isEmpty()) return false;
    return true;
}
}  // namespace

ExplorerHomeSnapshot explorerBuildHomeSnapshot(const ExplorerHomeInput& in) {
    ExplorerHomeSnapshot snap;
    StatBudget budget;
    budget.clock.start();
    budget.budgetMs = in.statBudgetMs;
    {
        const QByteArray text = in.mountInfoText.isNull() ? [] { QFile f(QStringLiteral("/proc/self/mountinfo")); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }()
                                                           : in.mountInfoText;
        if(!text.isEmpty()) { budget.mounts = CrumbIO::MountTable::parse(text); budget.haveMounts = true; }
    }
    // ---- Quick access ----
    QSet<QString> seen;
    for(const auto& pin : in.pins) {
        ExplorerHomeFolder f;
        f.pinned = true;
        f.known = pin.known;
        f.name = pin.name;
        f.iconRole = pin.role;
        if(pin.path.contains(QLatin1String("://"))) {
            f.uri = pin.path;
            f.local = isLocalUri(pin.path);
            if(f.name.isEmpty()) f.name = explorerHomeNameOfUri(pin.path);
            f.subtitle = explorerHomeParentTextOfUri(pin.path);
        } else {
            const QFileInfo fi(pin.path);
            if(budget.mayStat(pin.path)) {
                noteStat(pin.path);
                if(!fi.isDir() && !pin.keepMissing) continue;
            }
            f.uri = uriOfLocal(fi.absoluteFilePath());
            if(f.name.isEmpty()) f.name = fi.fileName();
            f.subtitle = pin.known ? QCoreApplication::translate("PCManFM::ExplorerHome", "Armazenado localmente")
                                   : explorerHomeLocationText(fi.absolutePath());
        }
        if(f.iconRole.isEmpty()) f.iconRole = QStringLiteral("folder");
        if(f.name.isEmpty() || seen.contains(f.uri)) continue;
        seen.insert(f.uri);
        snap.quick.append(f);
    }
    int frequent = 0;
    for(const QString& uri : in.frequent) {
        if(frequent >= kExplorerHomeMaxFrequent) break;
        if(seen.contains(uri)) continue;
        ExplorerHomeFolder f;
        f.uri = uri;
        f.iconRole = QStringLiteral("folder");
        f.local = isLocalUri(uri);
        if(f.local) {
            const QString path = localPathOfUri(uri);
            const QFileInfo fi(path);
            if(path.isEmpty()) continue;
            if(budget.mayStat(path)) {
                noteStat(path);
                if(!fi.isDir()) continue;
            }
            f.name = fi.fileName().isEmpty() ? path : fi.fileName();
            f.subtitle = explorerHomeLocationText(fi.absolutePath());
        } else {
            f.name = explorerHomeNameOfUri(uri);
            f.subtitle = explorerHomeParentTextOfUri(uri);
        }
        if(f.name.isEmpty()) continue;
        seen.insert(uri);
        snap.quick.append(f);
        ++frequent;
    }
    // ---- Recent: the system list + the files opened through the app, one row per URI (the newest access wins) ----
    if(!in.xbelPath.isEmpty() || !in.opened.isEmpty()) {
        QHash<QString, ExplorerHomeFile> byUri;
        if(!in.xbelPath.isEmpty()) {
            QFile file(in.xbelPath);
            ++sXbelReads;
            if(file.open(QIODevice::ReadOnly)) {
                for(const ExplorerHomeFile& f : explorerParseRecentXbel(&file, in.maxXbelBytes, in.maxCandidates)) byUri.insert(f.uri, f);
            }
        }
        for(const ExplorerHomeFile& o : in.opened) {
            auto it = byUri.find(o.uri);
            if(it == byUri.end() || it->accessed < o.accessed) byUri.insert(o.uri, o);
        }
        QList<ExplorerHomeFile> all = byUri.values();
        std::sort(all.begin(), all.end(), [](const ExplorerHomeFile& a, const ExplorerHomeFile& b) {
            if(a.accessed != b.accessed) return a.accessed > b.accessed;
            return a.uri < b.uri;
        });
        if(all.size() > in.maxCandidates) all = all.mid(0, in.maxCandidates);
        for(ExplorerHomeFile& f : all) {
            if(completeFile(f, false, &budget)) snap.recent.append(f);
        }
    }
    // ---- Favorites ----
    for(const QString& uri : in.favorites) {
        ExplorerHomeFile f;
        f.uri = uri;
        f.favorite = true;
        if(completeFile(f, true, &budget)) snap.favorites.append(f);
    }
    return snap;
}

// ---------------------------------------------------------------------------------------------------------------------------------

struct ExplorerGioHomeSource::Private {
    ExplorerGioHomeSource* q = nullptr;
    ExplorerHomeSnapshot snap;
    quint64 generation = 0;
    bool loading = false;
    bool active = true;
    bool dirtyWhileInactive = false;
    // w20 (H3): ONE worker at a time; requests that arrive meanwhile are folded into one more run after it. A worker that does not come
    // back (a stat() parked on a dead local disk) is declared stuck by the watchdog: it is left behind, and at most kMaxThreads are ever alive.
    static constexpr int kMaxThreads = 3;
    int inFlight = 0;
    bool stuck = false;
    bool pendingRefresh = false;
    QTimer watchdog;
    QTimer debounce;
    GFileMonitor* xbelMonitor = nullptr;   // recently-used.xbel, only while the page is shown: another program opened a file (GIO shares the process's ONE inotify instance: a Qt watcher would take one more of the user's 128)
    std::shared_ptr<Fm::Bookmarks> bookmarks;
    QList<QString> pinnedUris;   // pinned by the user (bookmarks)

    // One watch on recently-used.xbel while the page is shown (GTK writes a temp file and renames it over: GIO reports it for the name); none
    // while it is not. Costs nothing between the rare writes of that file.
    static void onXbelEvent(GFileMonitor*, GFile*, GFile*, GFileMonitorEvent event, gpointer user) {
        if(event == G_FILE_MONITOR_EVENT_CHANGES_DONE_HINT) return;
        static_cast<Private*>(user)->debounce.start();
    }
    void dropXbelWatch() {
        if(!xbelMonitor) return;
        g_signal_handlers_disconnect_by_data(xbelMonitor, this);
        g_object_unref(xbelMonitor);
        xbelMonitor = nullptr;
    }
    void syncXbelWatch() {
        const bool want = active && store_showRecent();
        if(!want) { dropXbelWatch(); return; }
        if(xbelMonitor) return;
        const QByteArray path = QFile::encodeName(xbelPath());
        if(path.isEmpty()) return;
        GFile* file = g_file_new_for_path(path.constData());
        xbelMonitor = g_file_monitor_file(file, G_FILE_MONITOR_NONE, nullptr, nullptr);   // null when the system refuses a watch: the window activation still re-reads
        g_object_unref(file);
        if(xbelMonitor) g_signal_connect(xbelMonitor, "changed", G_CALLBACK(onXbelEvent), this);
    }
    static bool store_showRecent() { return ExplorerHomeStore::instance()->showRecent(); }

    QList<ExplorerHomeFile> sharedNow() const {
        QList<ExplorerHomeFile> out;
        GVolumeMonitor* monitor = g_volume_monitor_get();
        GList* mounts = g_volume_monitor_get_mounts(monitor);   // in memory: the monitor does no I/O here
        for(GList* l = mounts; l; l = l->next) {
            GMount* mount = G_MOUNT(l->data);
            GFile* root = g_mount_get_root(mount);
            if(root && !g_file_is_native(root)) {
                gchar* uri = g_file_get_uri(root);
                gchar* name = g_mount_get_name(mount);
                ExplorerHomeFile f;
                f.uri = QString::fromUtf8(uri);
                f.name = QString::fromUtf8(name);
                f.local = false;
                f.isDir = true;
                f.mime = QStringLiteral("inode/directory");
                f.location = QUrl(f.uri, QUrl::TolerantMode).scheme();
                if(!f.name.isEmpty()) out.append(f);
                g_free(uri);
                g_free(name);
            }
            if(root) g_object_unref(root);
        }
        g_list_free_full(mounts, g_object_unref);
        g_object_unref(monitor);
        return out;
    }
};

namespace {
struct Job {
    ExplorerHomeInput input;
    QPointer<ExplorerGioHomeSource> source;
    quint64 generation = 0;
};
void* runJob(void* arg) {
    Job* job = static_cast<Job*>(arg);
    const ExplorerHomeSnapshot snap = explorerBuildHomeSnapshot(job->input);
    QPointer<ExplorerGioHomeSource> src = job->source;
    const quint64 gen = job->generation;
    delete job;
    if(QCoreApplication::instance()) {
        QMetaObject::invokeMethod(QCoreApplication::instance(), [src, gen, snap] { if(src) src->deliver(gen, snap); }, Qt::QueuedConnection);
    }
    return nullptr;
}
}  // namespace

ExplorerGioHomeSource::ExplorerGioHomeSource(QObject* parent) : ExplorerHomeSource(parent), d(new Private) {
    d->q = this;
    d->bookmarks = Fm::Bookmarks::globalInstance();
    d->debounce.setSingleShot(true);
    d->debounce.setInterval(120);
    connect(&d->debounce, &QTimer::timeout, this, &ExplorerGioHomeSource::refresh);
    d->watchdog.setSingleShot(true);
    d->watchdog.setInterval(8000);
    connect(&d->watchdog, &QTimer::timeout, this, [this] {
        d->stuck = true;   // the worker is left behind; the next request may start another (up to kMaxThreads alive)
        d->loading = false;
        if(d->pendingRefresh && d->active) refresh();
    });
    connect(d->bookmarks.get(), &Fm::Bookmarks::changed, this, [this] { d->debounce.start(); });
    d->syncXbelWatch();
    connect(ExplorerHomeStore::instance(), &ExplorerHomeStore::changed, this, [this] { d->debounce.start(); });
    connect(ExplorerLibraries::instance(), &ExplorerLibraries::changed, this, [this] { d->debounce.start(); });
    refresh();
}

ExplorerGioHomeSource::~ExplorerGioHomeSource() {
    d->dropXbelWatch();
    delete d;   // a worker still running finds the QPointer null and drops its result
}

ExplorerHomeSnapshot ExplorerGioHomeSource::snapshot() const { return d->snap; }
bool ExplorerGioHomeSource::loading() const { return d->loading; }
void ExplorerGioHomeSource::setXbelPathForTesting(const QString& path) { sXbelOverride = path; }
int explorerHomeXbelReadsForTesting() { return sXbelReads.load(); }
void explorerHomeSetStatHookForTesting(std::function<void(const QString&)> hook) { QMutexLocker lock(&sStatHookMutex); sStatHook = std::move(hook); }

void ExplorerGioHomeSource::setActive(bool active) {
    d->active = active;
    d->syncXbelWatch();
    if(active) refresh();   // the list may have changed while another page was shown (one run, whatever was asked meanwhile)
}

void ExplorerGioHomeSource::refresh() {
    d->debounce.stop();
    // w20 (H3): a page that is not shown does not re-read the list for every folder navigated in any tab; it does it once when it is shown again
    if(!d->active) {
        d->dirtyWhileInactive = true;
        return;
    }
    d->dirtyWhileInactive = false;
    if(d->inFlight > 0 && (!d->stuck || d->inFlight >= Private::kMaxThreads)) {
        d->pendingRefresh = true;   // coalesced: runs when the worker in flight returns
        return;
    }
    d->pendingRefresh = false;
    ExplorerHomeStore* store = ExplorerHomeStore::instance();
    auto* job = new Job;
    job->source = this;
    job->generation = ++d->generation;
    ExplorerHomeInput& in = job->input;
    const QString home = QDir::cleanPath(QDir::homePath());
    QSet<QString> known;
    for(const KnownFolder& k : kKnown) {
        const QString dir = QDir::cleanPath(ExplorerLibraries::path(k.id));
        const bool chosen = ExplorerLibraries::isCustomPath(k.id);   // a chosen folder stays on the page even while it is missing
        if(dir.isEmpty() || (dir == home && !chosen) || known.contains(dir)) continue;
        known.insert(dir);
        if(store->isKnownUnpinned(uriOfLocal(dir))) continue;   // "Desafixar do Acesso rápido" of a known folder (it can come back as a frequent one)
        in.pins.append({dir, QCoreApplication::translate("PCManFM::ExplorerHome", k.name), QString::fromLatin1(k.role), true, chosen});
    }
    d->pinnedUris.clear();
    for(const auto& item : d->bookmarks->items()) {
        const QString uri = QString::fromUtf8(item->path().uri().get());
        d->pinnedUris.append(uri);
        const QString local = item->path().isNative() ? QDir::cleanPath(QString::fromUtf8(item->path().localPath().get())) : QString();
        if(!local.isEmpty() && known.contains(local)) continue;
        in.pins.append({local.isEmpty() ? uri : local, explorerSafeText(item->name()), QString(), false});
    }
    for(const auto& f : store->frequentFolders(kExplorerHomeMaxFrequent * 2)) in.frequent.append(f.uri);
    if(store->showRecent()) {
        in.xbelPath = xbelPath();
        for(const auto& o : store->openedFiles()) {
            ExplorerHomeFile f;
            f.uri = o.uri;
            f.accessed = o.when;
            in.opened.append(f);
        }
    }
    in.favorites = store->favorites();
    d->loading = true;
    d->stuck = false;
    ++d->inFlight;
    d->watchdog.start();
    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if(pthread_create(&th, &attr, runJob, job) != 0) {   // out of threads: the page stays as it was, nothing blocks
        d->loading = false;
        --d->inFlight;
        d->watchdog.stop();
        delete job;
    }
    pthread_attr_destroy(&attr);
}

void ExplorerGioHomeSource::deliver(quint64 generation, const ExplorerHomeSnapshot& snap) {
    if(d->inFlight > 0) --d->inFlight;
    if(generation != d->generation) {   // an older answer (e.g. of a worker the watchdog gave up on)
        if(d->inFlight == 0 && d->pendingRefresh && d->active) refresh();
        return;
    }
    d->watchdog.stop();
    ExplorerHomeStore* store = ExplorerHomeStore::instance();
    ExplorerHomeSnapshot s = snap;
    QList<ExplorerHomeFile> recent;
    for(const ExplorerHomeFile& f : std::as_const(s.recent)) {
        if(store->isRecentHidden(f.uri, f.accessed)) continue;
        recent.append(f);
        if(recent.size() >= kExplorerHomeMaxRecent) break;
    }
    s.recent = recent;
    s.shared = d->sharedNow();
    d->snap = s;
    d->loading = false;
    d->stuck = false;
    Q_EMIT changed();
    if(d->pendingRefresh && d->active) refresh();   // what was asked while the worker ran: one more run
}

bool ExplorerGioHomeSource::isPinned(const QString& uri) const {
    for(const auto& item : d->bookmarks->items()) if(QString::fromUtf8(item->path().uri().get()) == uri) return true;
    return ExplorerLibraries::isMovedHere(QUrl(uri).toLocalFile());
}

void ExplorerGioHomeSource::setPinned(const QString& uri, bool pinned) {
    const Fm::FilePath p = Fm::FilePath::fromUri(uri.toUtf8().constData());
    std::vector<std::shared_ptr<const Fm::BookmarkItem>> existing;
    for(const auto& item : d->bookmarks->items()) if(item->path() == p) existing.push_back(item);
    const QString local = QUrl(uri).toLocalFile();
    if(pinned ? ExplorerLibraries::isMovedHere(local) || ExplorerLibraries::showMovedHere(local) : ExplorerLibraries::unpinMovedHere(local) && existing.empty()) return;
    if(pinned && existing.empty()) {
        QString name = QString::fromUtf8(p.baseName().get());
        name.replace(QLatin1Char('\n'), QLatin1Char(' '));
        d->bookmarks->insert(p, name, -1);
    } else if(!pinned) {
        for(const auto& item : existing) d->bookmarks->remove(item);
    } else {
        return;
    }
    QMetaObject::invokeMethod(d->bookmarks.get(), "save", Qt::DirectConnection);
}

ExplorerHomeSource* explorerCreateHomeSource(QObject* parent) {
    if(sFactory) return sFactory(parent);
    return new ExplorerGioHomeSource(parent);
}

void explorerSetHomeSourceFactory(std::function<ExplorerHomeSource*(QObject*)> factory) { sFactory = std::move(factory); }

}  // namespace PCManFM
