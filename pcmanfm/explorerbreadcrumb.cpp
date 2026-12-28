// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerbreadcrumb.h"
#include "explorerlibraries.h"
#include "application.h"
#include "exploreraddressicon.h"
#include "exploreranimation.h"
#include "explorertokens.h"
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/pathedit.h>
#include <QApplication>
#include <QCompleter>
#include <QAbstractItemView>
#include <QAccessible>
#include <QAccessibleWidget>
#include <QDir>
#include <QElapsedTimer>
#include <QEnterEvent>
#include <QFile>
#include <QFileInfo>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLayout>
#include <QMouseEvent>
#include <QMutex>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QScrollArea>
#include <QUrl>
#include <QStyle>
#include <QPromise>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QToolButton>
#include <QVariantAnimation>
#include <QWheelEvent>
#include <QWindow>
#include <xcb/xcb.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <deque>
#include <pthread.h>
#include <climits>
#include <unistd.h>
#include <cstdlib>
#include <dirent.h>
#include <sys/stat.h>
#include <gio/gio.h>

namespace PCManFM {
namespace {

// Same rule as the context menus: translucent top-levels only composite on non-X11 platforms or with a compositing manager;
// otherwise ARGB windows paint black corners, so the flyout is opaque and square there.
bool translucentPopups() {
    static int cached = -1;
    if(qEnvironmentVariableIsSet("EXPLORER_CTXMENU_FORCE_COMPOSITING")) return qEnvironmentVariableIntValue("EXPLORER_CTXMENU_FORCE_COMPOSITING") != 0;
    if(cached >= 0) return cached != 0;
    cached = 1;
    if(QGuiApplication::platformName() == QLatin1String("xcb")) {
        cached = 0;
        if(auto* x11 = qApp->nativeInterface<QNativeInterface::QX11Application>()) {
            if(xcb_connection_t* conn = x11->connection()) {
                const QByteArray name = "_NET_WM_CM_S0";
                auto atom = xcb_intern_atom_reply(conn, xcb_intern_atom(conn, 0, name.size(), name.constData()), nullptr);
                if(atom) {
                    auto owner = xcb_get_selection_owner_reply(conn, xcb_get_selection_owner(conn, atom->atom), nullptr);
                    cached = owner && owner->owner != XCB_NONE ? 1 : 0;
                    free(owner);
                    free(atom);
                }
            }
        }
    }
    return cached != 0;
}

bool showHidden() {
    auto* app = dynamic_cast<Application*>(qApp);
    return app && app->settings().showHidden();
}

// Hover/pressed/outline as white (dark) or black (light) overlays. Windows 11 VM (hover-plates.md, 96 dpi): hover +13 over a background of ~51..55 (6 %
// white), pressed +8 (4 %), and the 1 px outline of the control is the HOVER colour whichever part is touched; light: -9 / -6 / -9 (black 3.6 % / 2.4 %).
// The same overlay as the four buttons of the row. (The earlier recording measured 6.4 % / 3.8 % / 5.4 %: within 2 levels of these.)
struct Wash { QColor hover, pressed, outline; };
Wash wash() {
    if(ExplorerAnimation::darkMode()) return {QColor(255, 255, 255, 15), QColor(255, 255, 255, 10), QColor(255, 255, 255, 15)};
    return {QColor(0, 0, 0, 9), QColor(0, 0, 0, 6), QColor(0, 0, 0, 9)};
}

QPainterPath roundedGroup(const QRect& r, qreal radius) {
    QPainterPath path;
    path.addRoundedRect(QRectF(r), radius, radius);
    return path;
}

void paintChevronGlyph(QPainter& painter, const QRect& box, const QColor& ink, bool rtl, double angle) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(ink, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    // Same 5x8 outline and integer placement as the separators always had (a 5x8 ink box); turned about its centre while the flyout is open.
    painter.translate(QPoint(box.x() + (box.width() - 5) / 2, box.y() + (box.height() - 8) / 2));
    if(angle != 0.0) {
        painter.translate(2.5, 4.0);
        painter.rotate(rtl ? -angle : angle);   // ">" turns clockwise into "v"; the mirrored "<" counter-clockwise
        painter.translate(-2.5, -4.0);
    }
    if(rtl) { painter.translate(5, 0); painter.scale(-1, 1); }
    QPainterPath line(QPointF(0.75, 0.75));
    line.lineTo(4.25, 4);
    line.lineTo(0.75, 7.25);
    painter.drawPath(line);
    painter.restore();
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------------
// Disk access of the breadcrumb: only ever called from a worker thread (see BreadcrumbBehavior), except the pure helpers.
namespace CrumbIO {
namespace {
std::atomic<int> g_workerDelayMs{0};
std::atomic<int> g_scanLimit{kDefaultScanLimit};
std::atomic<int> g_mountParses{0};
std::atomic<int> g_scanTimeoutMs{0};
struct ScanJob;
// Scheduler books, shared by the GUI thread and every worker. Never destroyed: a worker that is stuck may come back during (or after) the
// static destruction at exit.
struct SchedState {
    QMutex mutex;
    int stuck = 0;                            // abandoned workers that have not returned yet
    int active = 0;                           // started scans that were not abandoned (the ones that count against kMaxActiveScans)
    QHash<QByteArray, int> runningDir;        // folder -> started scans in it that were not abandoned (one at a time: asking again waits for it)
    QHash<QByteArray, int> runningMount;      // mount point (never "/") -> started scans in it that were not abandoned (at most kMaxScansPerMount)
    QHash<QByteArray, int> hungText;          // path -> abandoned workers that were in it: it and everything below it fails at once
    QHash<QByteArray, int> hungMount;         // mount point -> abandoned workers that were in it: everything on it fails at once
    std::deque<std::shared_ptr<ScanJob>> queue;
};
SchedState& sched() { static SchedState* s = new SchedState; return *s; }
std::atomic<int> g_maxActiveScans{0};
QMutex g_hookMutex;
std::function<void(const QByteArray&)> g_scanHook;
std::function<void(const QByteArray&)> g_entriesHook;
std::atomic<int> g_maxStuck{0};
std::atomic<int> g_decisionMaxAgeMs{kDecisionMaxAgeMs};

// The table the UI and the workers share: interpreted once, kept for kDefaultMaxAge (the mounts change rarely), refreshed by whoever finds it
// stale on a worker thread. The GUI never reads /proc and never waits for a worker: it uses what is there.
constexpr int kDefaultMaxAgeMs = 10000;
struct MountCache {
    QMutex mutex;
    QSharedPointer<const MountTable> table;
    QElapsedTimer age;                      // started with `table`
    std::atomic<bool> refreshing{false};
    std::atomic<int> maxAgeMs{kDefaultMaxAgeMs};
    bool useText = false;
    QByteArray text;
};
MountCache& mountCache() { static MountCache* c = new MountCache; return *c; }   // (never destroyed: a late worker may still use it at exit)

QSharedPointer<const MountTable> refreshMountTable() {
    MountCache& c = mountCache();
    QByteArray raw;
    bool useText; { QMutexLocker l(&c.mutex); useText = c.useText; raw = c.text; }
    if(!useText) { QFile f(QStringLiteral("/proc/self/mountinfo")); raw = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(""); }   // (not under the lock)
    auto table = QSharedPointer<const MountTable>::create(MountTable::parse(raw));
    QMutexLocker l(&c.mutex);
    c.table = table;
    c.age.restart();
    return table;
}
bool mountTableStale(MountCache& c) { return !c.table || !c.age.isValid() || c.age.hasExpired(c.maxAgeMs.load()); }

// Worker side: the current table, read now when there is none or it is stale.
QSharedPointer<const MountTable> workerMountTable() {
    MountCache& c = mountCache();
    { QMutexLocker l(&c.mutex); if(!mountTableStale(c)) return c.table; }
    return refreshMountTable();
}
// The table as it is now, for whoever must not read /proc nor wait for it (the scheduler, under its mutex).
QSharedPointer<const MountTable> currentMountTable() { MountCache& c = mountCache(); QMutexLocker l(&c.mutex); return c.table; }
// A detached thread that reports failure instead of throwing (the build has no exceptions; std::thread would terminate).
bool spawnDetached(std::function<void()> fn) {
    auto* f = new std::function<void()>(std::move(fn));
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t id;
    const int rc = pthread_create(&id, &attr, [](void* arg) -> void* {
        std::unique_ptr<std::function<void()>> job(static_cast<std::function<void()>*>(arg));
        (*job)();
        return nullptr;
    }, f);
    pthread_attr_destroy(&attr);
    if(rc != 0) { delete f; return false; }
    return true;
}
// GUI side: whatever is there; a missing/stale table is refreshed by a short-lived thread (at most one at a time).
QSharedPointer<const MountTable> guiMountTable() {
    MountCache& c = mountCache();
    QSharedPointer<const MountTable> t;
    bool stale;
    { QMutexLocker l(&c.mutex); t = c.table; stale = mountTableStale(c); }
    bool expected = false;
    if(stale && c.refreshing.compare_exchange_strong(expected, true)) {
        if(!spawnDetached([] { refreshMountTable(); mountCache().refreshing = false; })) c.refreshing = false;
    }
    return t;
}

// The table, but only when it is young enough to decide something that must not be wrong (drag and drop: a drive mounted a moment ago is not in an
// old table and its files would look like they were on "/"). An old/missing table is renewed on a short-lived thread and the answer is null now.
// A table made from a test text is never old.
QSharedPointer<const MountTable> freshGuiMountTable() {
    MountCache& c = mountCache();
    QSharedPointer<const MountTable> t;
    bool fresh;
    { QMutexLocker l(&c.mutex); t = c.table; fresh = t && c.age.isValid() && (c.useText || !c.age.hasExpired(g_decisionMaxAgeMs.load())); }
    if(fresh) return t;
    bool expected = false;
    if(c.refreshing.compare_exchange_strong(expected, true)) {
        if(!spawnDetached([] { refreshMountTable(); mountCache().refreshing = false; })) c.refreshing = false;
    }
    return nullptr;
}

QByteArray unescapeMount(const QByteArray& in) {
    QByteArray out;
    for(int i = 0; i < in.size(); ++i) {
        if(in[i] == '\\' && in.size() - i >= 4) {
            bool ok = false;
            const int v = in.mid(i + 1, 3).toInt(&ok, 8);
            if(ok) { out.append(char(v)); i += 3; continue; }
        }
        out.append(in[i]);
    }
    return out;
}

bool remoteFs(const QByteArray& fs) {
    if(fs.startsWith("fuse")) return fs != "fuseblk";   // fuse, fuse.sshfs, fuse.gvfsd-fuse, fuse.portal...: user-space servers that can hang; fuseblk (ntfs-3g/exfat on a disk) is local
    static const QList<QByteArray> remote = {"nfs", "nfs4", "cifs", "smb3", "smbfs", "9p", "ceph", "afs", "davfs", "autofs", "ncpfs",
                                             "glusterfs", "lustre", "beegfs", "coda", "orangefs", "ocfs2"};
    return remote.contains(fs);
}
}  // namespace

QString foldKey(const QString& s) {
    QString out;
    out.reserve(s.size());
    for(const QChar c : s.normalized(QString::NormalizationForm_D)) {
        if(c.category() != QChar::Mark_NonSpacing) out.append(c.toCaseFolded());
    }
    return out;
}

// Explorer's order (StrCmpLogical): case- and accent-insensitive (the keys are already folded), digit runs compared as numbers ("2" before "10").
// Done by hand: QCollator's numeric mode needs ICU, which the Qt in use may lack.
int compareKeys(const QString& x, const QString& y) {
    int i = 0, j = 0;
    while(i < x.size() && j < y.size()) {
        if(x[i].isDigit() && y[j].isDigit()) {
            int ie = i, je = j;
            while(ie < x.size() && x[ie].isDigit()) ++ie;
            while(je < y.size() && y[je].isDigit()) ++je;
            QStringView xn = QStringView(x).mid(i, ie - i), yn = QStringView(y).mid(j, je - j);
            while(xn.size() > 1 && xn.startsWith(QLatin1Char('0'))) xn = xn.mid(1);
            while(yn.size() > 1 && yn.startsWith(QLatin1Char('0'))) yn = yn.mid(1);
            if(xn.size() != yn.size()) return xn.size() < yn.size() ? -1 : 1;
            if(const int c = xn.compare(yn)) return c < 0 ? -1 : 1;
            i = ie; j = je;
        }
        else {
            if(x[i] != y[j]) return x[i] < y[j] ? -1 : 1;
            ++i; ++j;
        }
    }
    if(x.size() - i != y.size() - j) return x.size() - i < y.size() - j ? -1 : 1;
    return 0;
}

int mountTableParseCount() { return g_mountParses.load(); }
void setScanHookForTests(const std::function<void(const QByteArray&)>& hook) { QMutexLocker l(&g_hookMutex); g_scanHook = hook; }
void setEntriesHookForTests(const std::function<void(const QByteArray&)>& hook) { QMutexLocker l(&g_hookMutex); g_entriesHook = hook; }
void setMaxStuckWorkersForTests(int n) { g_maxStuck = n; }
void setMountInfoForTests(const QByteArray& text, bool dropTable) {
    MountCache& c = mountCache();
    QMutexLocker l(&c.mutex);
    c.useText = true; c.text = text;
    if(dropTable) c.table.reset();
}
void clearMountInfoForTests() {
    MountCache& c = mountCache();
    QMutexLocker l(&c.mutex);
    c.useText = false; c.text.clear(); c.table.reset();
}
void setScanTimeoutForTests(int ms) { g_scanTimeoutMs = ms; }
int stuckWorkerCount() { SchedState& st = sched(); QMutexLocker l(&st.mutex); return st.stuck; }
int hungPlaceCount() { SchedState& st = sched(); QMutexLocker l(&st.mutex); return int(st.hungText.size() + st.hungMount.size()); }
void setMaxActiveScansForTests(int n) { g_maxActiveScans = n; }
void setMountTableMaxAgeForTests(int ms) { mountCache().maxAgeMs = ms > 0 ? ms : kDefaultMaxAgeMs; }
void setDecisionMaxAgeForTests(int ms) { g_decisionMaxAgeMs = ms > 0 ? ms : kDecisionMaxAgeMs; }
void refreshMountTableNowForTests() { refreshMountTable(); }
void prewarmMountTable() { guiMountTable(); }

MountTable MountTable::parse(const QByteArray& mountInfo) {
    ++g_mountParses;
    MountTable t;
    for(const QByteArray& line : mountInfo.split('\n')) {
        const QList<QByteArray> f = line.split(' ');
        const int dash = f.indexOf("-");
        if(f.size() < 7 || dash < 6 || dash + 1 >= f.size()) continue;
        t.entries_.push_back({unescapeMount(f[4]), f[dash + 1]});
    }
    // sorted by mount point; mounts on the same point keep the file's order (the later one is on top)
    std::stable_sort(t.entries_.begin(), t.entries_.end(), [](const Entry& a, const Entry& b) { return a.mountPoint < b.mountPoint; });
    return t;
}

QByteArray MountTable::mountPointOf(const QByteArray& path) const {
    const Entry* e = topEntry(path);
    return e ? e->mountPoint : QByteArray();
}

QByteArray MountTable::fsTypeOf(const QByteArray& path) const {
    const Entry* e = topEntry(path);
    return e ? e->fsType : QByteArray();
}

const MountTable::Entry* MountTable::topEntry(const QByteArray& path) const {
    if(path.isEmpty() || path[0] != '/') return nullptr;
    QByteArray p = path;
    while(p.size() > 1 && p.endsWith('/')) p.chop(1);
    for(;;) {   // the path itself, then each parent: the first mount point found is the longest one
        const auto it = std::upper_bound(entries_.begin(), entries_.end(), p, [](const QByteArray& key, const Entry& e) { return key < e.mountPoint; });
        if(it != entries_.begin() && std::prev(it)->mountPoint == p) return &*std::prev(it);
        if(p == "/") return nullptr;
        const qsizetype slash = p.lastIndexOf('/');
        p = slash <= 0 ? QByteArray("/") : p.left(slash);
    }
}

bool MountTable::isRemote(const QByteArray& path) const {
    if(path.contains("/gvfs/") || path.endsWith("/gvfs") || path.contains("/.gvfs")) return true;
    const QByteArray fs = fsTypeOf(path);
    return !fs.isEmpty() && remoteFs(fs);
}

bool isRemoteMount(const QByteArray& path, const QByteArray& mountInfo) {
    return MountTable::parse(mountInfo).isRemote(path);
}

bool isRemoteMountCached(const QByteArray& path) {
    if(path.contains("/gvfs/") || path.endsWith("/gvfs") || path.contains("/.gvfs")) return true;   // (the shape needs no table)
    const auto table = guiMountTable();
    return table && table->isRemote(path);
}

bool isListableRemoteUri(const QByteArray& uri) {
    // GIO locations whose folders are real folders on another machine / device (gvfs backends). The virtual places (trash, computer, network,
    // recent, menu, home...) are not, and file:// is a local path (handled as one).
    static const QList<QByteArray> schemes = {"smb", "sftp", "ssh", "ftp", "ftps", "dav", "davs", "afp", "nfs", "mtp", "gphoto2", "afc",
                                              "google-drive", "onedrive", "webdav", "webdavs"};
    const qsizetype colon = uri.indexOf("://");
    return colon > 0 && schemes.contains(uri.left(colon).toLower());
}

QByteArray mountPointOfCached(const QByteArray& path) {
    if(path.contains("/gvfs/") || path.endsWith("/gvfs") || path.contains("/.gvfs")) return QByteArray();
    const auto table = guiMountTable();
    if(!table || table->isRemote(path)) return QByteArray();
    return table->mountPointOf(path);
}

namespace {
enum class Resolved { Ok, Remote, Failed, Vetoed };

// Follows the links of an absolute path one component at a time (what realpath() does in one call), telling `touching` each place before it
// is touched and stopping at a remote mount before any IO on it: the first lstat() on a dead mount is where a worker would be lost, and
// knowing where it was is what lets the watchdog mark the right mount.
Resolved resolveReal(const QByteArray& dir, const MountTable& table, const std::function<bool(const QByteArray&)>& touching, QByteArray& out) {
    QByteArray cur("/");
    std::deque<QByteArray> todo;
    for(const QByteArray& part : dir.split('/')) if(!part.isEmpty()) todo.push_back(part);
    int links = 0;
    while(!todo.empty()) {
        const QByteArray c = todo.front();
        todo.pop_front();
        if(c == ".") continue;
        if(c == "..") {
            const qsizetype slash = cur.lastIndexOf('/');
            cur = slash <= 0 ? QByteArray("/") : cur.left(slash);
            continue;
        }
        QByteArray next = cur == "/" ? QByteArray("/") : QByteArray(cur).append('/');
        next.append(c);
        if(table.isRemote(next)) return Resolved::Remote;
        if(touching && !touching(next)) return Resolved::Vetoed;
        struct stat st {};
        if(::lstat(next.constData(), &st) != 0) return Resolved::Failed;
        if(S_ISLNK(st.st_mode)) {
            char buf[PATH_MAX];
            const ssize_t n = ++links > 40 ? -1 : ::readlink(next.constData(), buf, sizeof buf - 1);
            if(n < 0) return Resolved::Failed;
            const QByteArray target(buf, int(n));
            if(target.startsWith('/')) cur = "/";
            const QList<QByteArray> parts = target.split('/');
            for(qsizetype i = parts.size() - 1; i >= 0; --i) if(!parts[i].isEmpty()) todo.push_front(parts[i]);
            continue;
        }
        cur = next;
    }
    out = cur;
    return Resolved::Ok;
}
}  // namespace

RealPlace realPlaceOfCached(const QByteArray& path) {
    RealPlace r;
    if(!path.startsWith('/') || path.contains('\0')) return r;
    if(path.contains("/gvfs/") || path.endsWith("/gvfs") || path.contains("/.gvfs")) return r;   // (the shape needs no table)
    const auto table = freshGuiMountTable();
    if(!table || table->isRemote(path)) return r;
    QByteArray real;
    if(resolveReal(path, *table, {}, real) != Resolved::Ok) return r;   // stops before the first IO on a remote place on the way
    if(table->isRemote(real)) return r;
    r.mountPoint = table->mountPointOf(real);
    if(r.mountPoint.isEmpty()) return r;
    r.canonical = real;
    r.ok = true;
    return r;
}

namespace {
// A GIO location (smb://, sftp://, mtp://... served by gvfs): the same listing through GFile calls. Runs on the worker like the rest; a
// server that does not answer is the watchdog's business (the place is scheme://host).
Listing scanUri(const QByteArray& uri, qint64 knownMtimeNs, bool probeOnly, int limit, const std::function<bool()>& canceled,
                const std::function<bool(const QByteArray&)>& touching) {
    Listing r;
    r.remote = true;
    if(touching && !touching(uri)) { r.timedOut = true; return r; }
    std::function<void(const QByteArray&)> hook;
    { QMutexLocker l(&g_hookMutex); hook = g_scanHook; }
    if(hook) hook(uri);
    GFile* file = g_file_new_for_uri(uri.constData());
    if(GFileInfo* info = g_file_query_info(file, G_FILE_ATTRIBUTE_TIME_MODIFIED "," G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC "," G_FILE_ATTRIBUTE_STANDARD_TYPE,
                                           G_FILE_QUERY_INFO_NONE, nullptr, nullptr)) {
        if(g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_TIME_MODIFIED))
            r.mtimeNs = qint64(g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_TIME_MODIFIED)) * 1000000000LL
                      + qint64(g_file_info_get_attribute_uint32(info, G_FILE_ATTRIBUTE_TIME_MODIFIED_USEC)) * 1000LL;
        g_object_unref(info);
    }
    // (a backend without a folder mtime is always read again: -1 never vouches for a cached list)
    if(r.mtimeNs >= 0 && knownMtimeNs == r.mtimeNs) { r.unchanged = true; g_object_unref(file); return r; }
    for(int waited = 0; waited < g_workerDelayMs.load() && !canceled(); waited += 5) QThread::msleep(5);
    GFileEnumerator* en = g_file_enumerate_children(file, G_FILE_ATTRIBUTE_STANDARD_NAME "," G_FILE_ATTRIBUTE_STANDARD_DISPLAY_NAME ","
                                                    G_FILE_ATTRIBUTE_STANDARD_TYPE "," G_FILE_ATTRIBUTE_STANDARD_IS_HIDDEN,
                                                    G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
    g_object_unref(file);
    if(!en) { r.unreadable = true; return r; }
    if(touching) touching(QByteArray());   // the server answered: from here on a delay is a slow listing
    {
        std::function<void(const QByteArray&)> entriesHook;
        { QMutexLocker l(&g_hookMutex); entriesHook = g_entriesHook; }
        if(entriesHook) entriesHook(uri);
    }
    while(!canceled()) {
        GFileInfo* info = g_file_enumerator_next_file(en, nullptr, nullptr);
        if(!info) break;
        const GFileType type = g_file_info_get_file_type(info);
        if(type == G_FILE_TYPE_DIRECTORY || type == G_FILE_TYPE_MOUNTABLE) {
            const char* name = g_file_info_get_name(info);
            const bool dot = name && name[0] == '.';
            const bool hidden = dot || g_file_info_get_is_hidden(info);
            if(probeOnly) {
                (hidden ? r.hasHiddenSubfolder : r.hasSubfolder) = true;
                if(!hidden) { g_object_unref(info); break; }
            }
            else if(name && r.entries.size() >= limit) { r.truncated = true; g_object_unref(info); break; }
            else if(name) {
                Entry e;
                e.raw = QByteArray(name);
                const char* display = g_file_info_get_display_name(info);
                e.name = QString::fromUtf8(display ? display : name);
                e.hidden = hidden;
                e.key = foldKey(e.name);
                r.entries.append(std::move(e));
            }
        }
        g_object_unref(info);
    }
    g_file_enumerator_close(en, nullptr, nullptr);
    g_object_unref(en);
    std::sort(r.entries.begin(), r.entries.end(), [](const Entry& a, const Entry& b) {
        if(const int c = compareKeys(a.key, b.key)) return c < 0;
        return a.raw < b.raw;
    });
    return r;
}
}  // namespace

Listing scan(const QByteArray& dir, qint64 knownMtimeNs, bool probeOnly, int limit, const std::function<bool()>& canceled,
             const std::function<bool(const QByteArray&)>& touching) {
    if(dir.contains("://")) return scanUri(dir, knownMtimeNs, probeOnly, limit, canceled, touching);
    Listing r;
    const auto table = workerMountTable();
    // A remote place (FUSE such as rclone/sshfs, gvfs, NFS, CIFS...) is listed too - only here, on a worker that the watchdog can abandon, and
    // only when the user asked (its flyout; it is never probed). Its links are left to the kernel: no lstat() per component on the server.
    QByteArray target = dir;
    if(table->isRemote(dir)) r.remote = true;
    // The text of the path can hide a remote mount (a link to a NFS/FUSE folder): judge the real place. Resolving it may have to ask a hung
    // server; that is why this runs on a worker that the watchdog can abandon, never on the GUI thread.
    else if(dir.startsWith('/')) {
        switch(resolveReal(dir, *table, touching, target)) {
        case Resolved::Ok: break;
        case Resolved::Remote: r.remote = true; target = dir; break;
        case Resolved::Failed: r.unreadable = true; return r;
        case Resolved::Vetoed: r.timedOut = true; return r;
        }
    }
    else if(char* real = ::realpath(dir.constData(), nullptr)) {
        target = QByteArray(real);
        ::free(real);
        if(target != dir && table->isRemote(target)) r.remote = true;
    }
    if(touching && !touching(target)) { r.timedOut = true; return r; }
    std::function<void(const QByteArray&)> hook;
    { QMutexLocker l(&g_hookMutex); hook = g_scanHook; }
    if(hook) hook(dir);
    struct stat st {};
    if(::stat(target.constData(), &st) != 0) { r.unreadable = true; return r; }
    r.mtimeNs = qint64(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec;
    if(knownMtimeNs == r.mtimeNs) { r.unchanged = true; return r; }
    for(int waited = 0; waited < g_workerDelayMs.load() && !canceled(); waited += 5) QThread::msleep(5);
    DIR* d = ::opendir(target.constData());
    if(!d) { r.unreadable = true; return r; }
    if(touching) touching(QByteArray());   // the folder answered: from here on a delay is a slow listing, not a mount that does not answer
    {   // (test seam: a listing that is slow in its entries)
        std::function<void(const QByteArray&)> entriesHook;
        { QMutexLocker l(&g_hookMutex); entriesHook = g_entriesHook; }
        if(entriesHook) entriesHook(dir);
    }
    const int fd = ::dirfd(d);
    while(const dirent* e = ::readdir(d)) {
        if(canceled()) break;
        if(e->d_name[0] == '.' && (e->d_name[1] == 0 || (e->d_name[1] == '.' && e->d_name[2] == 0))) continue;
        bool isDir = e->d_type == DT_DIR;
        if(e->d_type == DT_LNK || e->d_type == DT_UNKNOWN) {   // a link to a folder counts as a folder
            struct stat s {};
            isDir = ::fstatat(fd, e->d_name, &s, 0) == 0 && S_ISDIR(s.st_mode);
        }
        if(!isDir) continue;
        const bool dot = e->d_name[0] == '.';
        if(probeOnly) {
            (dot ? r.hasHiddenSubfolder : r.hasSubfolder) = true;
            if(!dot) break;
            continue;
        }
        if(r.entries.size() >= limit) { r.truncated = true; break; }
        Entry en;
        en.raw = QByteArray(e->d_name);
        en.name = QString::fromUtf8(en.raw);
        en.hidden = dot;
        en.key = foldKey(en.name);
        r.entries.append(std::move(en));
    }
    ::closedir(d);
    std::sort(r.entries.begin(), r.entries.end(), [](const Entry& a, const Entry& b) {
        if(const int c = compareKeys(a.key, b.key)) return c < 0;
        return a.raw < b.raw;   // same letters in another case/accents: stable, deterministic
    });
    return r;
}

namespace {
Listing timedOutListing() { Listing r; r.timedOut = true; return r; }
}  // namespace

namespace {
// One request. It is queued, then started on a thread of its own; its promise is completed exactly once by whoever wins the state change:
// the worker (answer), the GUI-side watchdog (timeout) or the queue-wait limit (never started).
struct ScanJob {
    QPromise<Listing> promise;
    QByteArray dir;
    QByteArray mountPoint;   // of the text of `dir`, from the table as soon as there is one (empty or "/": no per-mount limit)
    bool mountKnown = false;
    qint64 known = -1;
    bool probeOnly = false;
    int limit = 0, timeoutMs = 0;
    std::atomic<int> state{0};   // 0 queued / running, 1 answered, 2 abandoned (it had started), 3 gave up waiting in the queue
    // guarded by sched().mutex:
    bool started = false;
    QByteArray touching;                                 // the place the worker is in (updated before every step)
    bool readingEntries = false;                         // the folder is open and its entries are being read: slow, but the mount answered
    std::vector<std::pair<bool, QByteArray>> marks;      // what the watchdog marked as hung for this job: (is a mount point, key)
};

bool pathUnder(const QByteArray& path, const QByteArray& base) {
    return path == base || (path.size() > base.size() && path.startsWith(base) && path[base.size()] == '/');
}
// The "mount" a path belongs to for the scheduler: its mount point, or for a GIO location its scheme://host root (one server = one place).
QByteArray placeOf(const QByteArray& path, const MountTable* table) {
    const qsizetype colon = path.indexOf("://");
    if(colon > 0) {
        const qsizetype slash = path.indexOf('/', colon + 3);
        return slash < 0 ? path : path.left(slash);
    }
    return table ? table->mountPointOf(path) : QByteArray();
}
// Is `path` in a place that is known to hang (the path or an ancestor was marked, or its mount point was)? Needs the mutex.
bool hungHit(const SchedState& st, const QByteArray& path, const MountTable* table) {
    for(auto it = st.hungText.cbegin(); it != st.hungText.cend(); ++it) if(pathUnder(path, it.key())) return true;
    if(!st.hungMount.isEmpty()) {
        const QByteArray mp = placeOf(path, table);
        if(!mp.isEmpty() && st.hungMount.contains(mp)) return true;
    }
    return false;
}
void unmark(SchedState& st, const std::vector<std::pair<bool, QByteArray>>& marks) {
    for(const auto& m : marks) {
        QHash<QByteArray, int>& h = m.first ? st.hungMount : st.hungText;
        if(auto it = h.find(m.second); it != h.end() && --it.value() <= 0) h.erase(it);
    }
}
bool limitedMount(const ScanJob& job) { return !job.mountPoint.isEmpty() && job.mountPoint != "/"; }
// A started scan stops counting (answered, abandoned, or never got a thread). Needs the mutex.
void releaseSlot(SchedState& st, const ScanJob& job) {
    --st.active;
    if(auto it = st.runningDir.find(job.dir); it != st.runningDir.end() && --it.value() <= 0) st.runningDir.erase(it);
    if(limitedMount(job)) if(auto it = st.runningMount.find(job.mountPoint); it != st.runningMount.end() && --it.value() <= 0) st.runningMount.erase(it);
}
void complete(const std::shared_ptr<ScanJob>& job, const Listing& r) {
    if(!job->promise.isCanceled()) job->promise.addResult(r);
    job->promise.finish();
}

// Where the work posted by a worker is delivered. A worker can come back at any time, even after the QApplication is gone (a mount that
// answers only at exit): qApp would then be null, and posting to a null context is not defined. This object is created on the GUI thread
// (startScan) and never destroyed, like the books above, so a late post only ever finds a live object: with the loop gone the event is
// simply never delivered. (No check of qApp: it could die between the check and the post.)
QObject* guiContext() { static QObject* c = new QObject; return c; }
void postToGui(std::function<void()> fn) { QMetaObject::invokeMethod(guiContext(), std::move(fn), Qt::QueuedConnection); }

void runJob(const std::shared_ptr<ScanJob>& job);
void armWatchdog(const std::shared_ptr<ScanJob>& job);

// Starts queued jobs while there are free slots. Needs the mutex; runs on the GUI thread and on workers. A job whose folder is already being
// read waits for that read (a place that does not answer is then told to everybody at once, not discovered by one worker per request), and
// so does one in a mount that already has kMaxScansPerMount scans in it (a mount that does not answer keeps the other slots free); a job
// whose place was found hung meanwhile is answered without a thread; one that was cancelled is dropped.
void pumpLocked(SchedState& st) {
    const int max = g_maxActiveScans.load() > 0 ? g_maxActiveScans.load() : kMaxActiveScans;
    const auto table = st.queue.empty() ? QSharedPointer<const MountTable>() : currentMountTable();
    for(auto it = st.queue.begin(); it != st.queue.end() && st.active < max;) {
        const auto job = *it;
        if(job->state.load() != 0) { it = st.queue.erase(it); continue; }
        if(job->promise.isCanceled()) { job->state = 1; it = st.queue.erase(it); job->promise.finish(); continue; }
        if(!job->mountKnown && (table || job->dir.contains("://"))) { job->mountPoint = placeOf(job->dir, table.data()); job->mountKnown = true; }   // (known once the table has been read)
        if(hungHit(st, job->dir, table.data())) { job->state = 1; it = st.queue.erase(it); complete(job, timedOutListing()); continue; }
        if(st.runningDir.value(job->dir) > 0 || (limitedMount(*job) && st.runningMount.value(job->mountPoint) >= kMaxScansPerMount)) { ++it; continue; }
        it = st.queue.erase(it);
        job->started = true;
        ++st.active;
        ++st.runningDir[job->dir];
        if(limitedMount(*job)) ++st.runningMount[job->mountPoint];
        if(!spawnDetached([job] { runJob(job); })) {   // no thread to be had: say so now instead of waiting for a watchdog
            releaseSlot(st, *job);
            job->state = 1;
            complete(job, timedOutListing());
            continue;
        }
        armWatchdog(job);
    }
}

// The clock of a scan starts here, when it starts; it is read on the GUI thread (QTimer), so the arming is posted there.
void armWatchdog(const std::shared_ptr<ScanJob>& job) {
    postToGui([job] {
        QTimer::singleShot(job->timeoutMs, guiContext(), [job] {
            const auto table = guiMountTable();
            SchedState& st = sched();
            QMutexLocker lock(&st.mutex);
            int running = 0;
            if(!job->started || !job->state.compare_exchange_strong(running, 2)) return;   // answered in time
            releaseSlot(st, *job);
            ++st.stuck;
            // Mark the place, not just the text that was asked for: the mount the worker was in (never "/": that would be every folder),
            // and the paths it was touching; whatever is under them fails at once from now on.
            const QByteArray where = job->touching.isEmpty() ? job->dir : job->touching;
            QList<QByteArray> paths{job->dir};
            if(where != job->dir) paths << where;
            for(const QByteArray& path : paths) {
                if(path == "/") continue;
                ++st.hungText[path];
                job->marks.push_back({false, path});
            }
            // The mount is marked only when the worker was stuck BEFORE the folder answered (link resolution, stat, opendir). One that is
            // slow inside the entries is a big or slow folder on a mount that works: marking the mount would refuse every other folder on it.
            const QByteArray mp = !job->readingEntries ? placeOf(where, table.data()) : QByteArray();
            if(!mp.isEmpty() && mp != "/") { ++st.hungMount[mp]; job->marks.push_back({true, mp}); }
            pumpLocked(st);
            lock.unlock();
            complete(job, timedOutListing());
        });
    });
}

void runJob(const std::shared_ptr<ScanJob>& job) {
    const auto table = workerMountTable();
    SchedState& st = sched();
    // Told before each step: where the worker is, and whether that place is known to hang (then: no IO at all).
    const auto touching = [job, table, &st](const QByteArray& path) {
        QMutexLocker l(&st.mutex);
        if(job->state.load() != 0) return false;
        if(path.isEmpty()) { job->readingEntries = true; return true; }   // (the folder is open; see scan())
        job->touching = path;
        return !hungHit(st, path, table.data());
    };
    // A listing that was cut because the request was cancelled is partial: it must not be taken for the folder's content.
    std::atomic<bool> sawCancel{false};
    const Listing r = scan(job->dir, job->known, job->probeOnly, job->limit, [job, &sawCancel] {
        const bool c = job->promise.isCanceled();
        if(c) sawCancel = true;
        return c;
    }, touching);
    QMutexLocker lock(&st.mutex);
    int running = 0;
    if(job->state.compare_exchange_strong(running, 1)) {
        releaseSlot(st, *job);
        pumpLocked(st);
        lock.unlock();
        complete(job, r);
        return;
    }
    // Abandoned by the watchdog meanwhile: the worker is back, so the place is not hung after all.
    --st.stuck;
    unmark(st, job->marks);
    job->marks.clear();
    lock.unlock();
    // Nobody is waiting on the promise any more, but a valid answer (a slow, healthy folder) is still worth showing / caching.
    if(r.timedOut || r.unreadable || r.unchanged) return;
    // Cancelled while it was away: what it brings is the part of the folder it read before it noticed, never the folder.
    if(sawCancel.load()) return;
    postToGui([dir = job->dir, probe = job->probeOnly, r] { Q_EMIT lateResults().arrived(dir, probe, r); });
}
}  // namespace

LateResults& lateResults() { static LateResults* l = new LateResults; return *l; }

QFuture<Listing> startScan(const QByteArray& dir, qint64 known, bool probeOnly) {
    auto job = std::make_shared<ScanJob>();
    QFuture<Listing> future = job->promise.future();
    job->promise.start();
    job->dir = dir;
    job->known = known;
    job->probeOnly = probeOnly;
    job->limit = g_scanLimit.load();
    job->timeoutMs = g_scanTimeoutMs.load() > 0 ? g_scanTimeoutMs.load() : kDefaultScanTimeoutMs;
    const auto table = guiMountTable();
    guiContext();   // (created here, on the GUI thread, before any worker can need it)
    SchedState& st = sched();
    bool refuse = false;
    {   // a place that is known to hang answers at once; with the stuck workers at their ceiling, so does whatever the mount table cannot vouch for
        QMutexLocker lock(&st.mutex);
        const int ceiling = g_maxStuck.load() > 0 ? g_maxStuck.load() : kMaxStuckWorkers;
        const bool provenLocal = table && !table->isRemote(dir) && !table->mountPointOf(dir).isEmpty();
        if(hungHit(st, dir, table.data()) || (st.stuck >= ceiling && !provenLocal)) refuse = true;
        else { st.queue.push_back(job); pumpLocked(st); }
    }
    if(refuse) {
        job->state = 1;
        complete(job, timedOutListing());
        return future;
    }
    // A request that never gets a thread (every slot busy) gives up after a longer wait; unlike a started scan it is not a stuck worker.
    QTimer::singleShot(job->timeoutMs * 3, qApp, [job] {
        SchedState& s = sched();
        QMutexLocker lock(&s.mutex);
        int waiting = 0;
        if(job->started || !job->state.compare_exchange_strong(waiting, 3)) return;
        std::erase(s.queue, job);
        lock.unlock();
        complete(job, timedOutListing());
    });
    return future;
}
}  // namespace CrumbIO

namespace {
// Listings by (directory, mtime): a re-open shows the cached list at once and a worker only revalidates it. Bounded by entry count.
// A remote folder's mtime is only trusted for kRemoteTrustMs (a FUSE/gvfs server may keep a folder's mtime while its content changes on the other
// side): after that the cached list is still shown at once, but the worker reads the folder again.
constexpr qint64 kRemoteTrustMs = 30000;
struct Cache {
    struct Item { QByteArray dir; QSharedPointer<const CrumbIO::Listing> listing; QElapsedTimer age; };
    QList<Item> lru;   // most recent first
    qint64 total = 0;
    QSharedPointer<const CrumbIO::Listing> get(const QByteArray& dir, qint64* ageMs = nullptr) {
        for(int i = 0; i < lru.size(); ++i) {
            if(lru[i].dir != dir) continue;
            auto hit = lru[i].listing;
            if(ageMs) *ageMs = lru[i].age.elapsed();
            lru.move(i, 0);
            return hit;
        }
        return {};
    }
    void put(const QByteArray& dir, const CrumbIO::Listing& l) {
        for(int i = 0; i < lru.size(); ++i) if(lru[i].dir == dir) { total -= lru[i].listing->entries.size(); lru.removeAt(i); break; }
        Item item{dir, QSharedPointer<const CrumbIO::Listing>::create(l), QElapsedTimer()};
        item.age.start();
        lru.prepend(std::move(item));
        total += l.entries.size();
        while(lru.size() > 1 && (total > 200000 || lru.size() > 24)) { total -= lru.last().listing->entries.size(); lru.removeLast(); }
    }
};
Cache& cache() { static Cache c; return c; }
}  // namespace

// ---------------------------------------------------------------------------------------------------------------------------
// Accessibility: the flyout is a List whose rows are ListItems (they are virtual children: the rows are painted, not widgets).
class CrumbRowAccessible : public QAccessibleInterface, public QAccessibleActionInterface {
public:
    CrumbRowAccessible(CrumbFlyout* flyout, int row) : f_(flyout), row_(row) {}
    int row() const { return row_; }
    bool isValid() const override { return f_ && row_ < f_->items_.size(); }
    QObject* object() const override { return nullptr; }
    QAccessibleInterface* parent() const override { return f_ ? QAccessible::queryAccessibleInterface(f_) : nullptr; }
    QAccessibleInterface* child(int) const override { return nullptr; }
    QAccessibleInterface* childAt(int, int) const override { return nullptr; }
    int childCount() const override { return 0; }
    int indexOfChild(const QAccessibleInterface*) const override { return -1; }
    QString text(QAccessible::Text t) const override { return t == QAccessible::Name && isValid() ? f_->items_[row_] : QString(); }
    void setText(QAccessible::Text, const QString&) override {}
    QRect rect() const override {
        if(!isValid()) return QRect();
        const QRect r = f_->rowRect(row_);
        return QRect(f_->mapToGlobal(r.topLeft()), r.size());
    }
    QAccessible::Role role() const override { return QAccessible::ListItem; }
    QAccessible::State state() const override {
        QAccessible::State st;
        st.focusable = true;
        st.selectable = true;
        if(isValid() && f_->hover_ == row_) { st.focused = true; st.selected = true; }
        if(isValid() && !f_->rect().intersects(f_->rowRect(row_))) st.offscreen = true;
        return st;
    }
    void* interface_cast(QAccessible::InterfaceType type) override {
        return type == QAccessible::ActionInterface ? static_cast<QAccessibleActionInterface*>(this) : nullptr;
    }
    QStringList actionNames() const override { return {QAccessibleActionInterface::pressAction()}; }
    void doAction(const QString& name) override {
        if(name != QAccessibleActionInterface::pressAction() || !isValid()) return;
        Q_EMIT f_->chosen(row_);
        f_->close();
    }
    QStringList keyBindingsForAction(const QString&) const override { return {QStringLiteral("Return")}; }
private:
    QPointer<CrumbFlyout> f_;
    int row_;
};

class CrumbFlyoutAccessible : public QAccessibleWidget {
public:
    explicit CrumbFlyoutAccessible(CrumbFlyout* w) : QAccessibleWidget(w, QAccessible::List) {}
    int childCount() const override { return flyout()->items_.size(); }
    QAccessibleInterface* child(int index) const override {
        CrumbFlyout* f = flyout();
        if(index < 0 || index >= f->items_.size()) return nullptr;
        const auto it = f->a11yRows_.constFind(index);
        if(it != f->a11yRows_.constEnd()) return QAccessible::accessibleInterface(*it);
        auto* row = new CrumbRowAccessible(f, index);
        f->a11yRows_.insert(index, QAccessible::registerAccessibleInterface(row));
        return row;
    }
    int indexOfChild(const QAccessibleInterface* c) const override {
        const auto* row = dynamic_cast<const CrumbRowAccessible*>(c);
        return row ? row->row() : -1;
    }
    QAccessibleInterface* childAt(int x, int y) const override {
        const QPoint local = flyout()->mapFromGlobal(QPoint(x, y));
        return child(flyout()->rowAt(local));
    }
    QAccessibleInterface* focusChild() const override { return child(flyout()->hover_); }
    QString text(QAccessible::Text t) const override {
        if(t == QAccessible::Name) {
            const QString n = flyout()->accessibleName();
            return n.isEmpty() ? QStringLiteral("Subpastas") : n;
        }
        return QAccessibleWidget::text(t);
    }
    QAccessible::State state() const override {
        QAccessible::State st = QAccessibleWidget::state();
        st.focusable = true;
        st.busy = flyout()->isLoading();
        return st;
    }
private:
    CrumbFlyout* flyout() const { return static_cast<CrumbFlyout*>(widget()); }
};

QAccessibleInterface* crumbAccessibleFactory(const QString& className, QObject* object) {
    if(className == QLatin1String("PCManFM::CrumbFlyout"))
        if(auto* flyout = qobject_cast<CrumbFlyout*>(object)) return new CrumbFlyoutAccessible(flyout);
    return nullptr;
}

void announceCurrent(CrumbFlyout* flyout, int row) {
    if(!QAccessible::isActive()) return;
    QAccessibleEvent event(flyout, QAccessible::Focus);
    event.setChild(row);
    QAccessible::updateAccessibility(&event);
}

// ---------------------------------------------------------------------------------------------------------------------------
CrumbFlyout::CrumbFlyout(QWidget* owner)
    : QWidget(owner, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint) {
    static const bool installed = (QAccessible::installFactory(&crumbAccessibleFactory), true);
    Q_UNUSED(installed);
    setObjectName(QStringLiteral("explorerCrumbFlyout"));
    setAccessibleName(QStringLiteral("Subpastas"));
    setAttribute(Qt::WA_DeleteOnClose, true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    translucent_ = translucentPopups();
    if(translucent_) setAttribute(Qt::WA_TranslucentBackground, true);
    anim_ = new QVariantAnimation(this);
    anim_->setEasingCurve(QEasingCurve::OutCubic);
    anim_->setDuration(kSlideMs);
    anim_->setStartValue(0.0);
    anim_->setEndValue(1.0);
    connect(anim_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) { slide_ = v.toDouble(); update(); });
}

CrumbFlyout::~CrumbFlyout() {
    for(const unsigned id : std::as_const(a11yRows_)) QAccessible::deleteAccessibleInterface(id);
}

int CrumbFlyout::rowCount() const {
    if(items_.isEmpty()) return message_.isEmpty() ? 0 : 1;
    return int(items_.size()) + (note_.isEmpty() ? 0 : 1);
}

QRect CrumbFlyout::rowRect(int row) const {
    return QRect(kPad, kPad + row * kRowHeight - scroll_, width() - 2 * kPad, kRowHeight);
}

void CrumbFlyout::setItems(const QStringList& names, const QList<QByteArray>& raws) {
    for(const unsigned id : std::as_const(a11yRows_)) QAccessible::deleteAccessibleInterface(id);
    a11yRows_.clear();
    items_ = names;
    raws_ = raws;
    message_.clear();
    loading_ = false;
    if(hover_ >= items_.size()) hover_ = -1;
    setProperty("explorerItems", names);
    relayout();
    scroll_ = qBound(0, scroll_, qMax(0, contentHeight() - viewHeight()));
    if(QAccessible::isActive()) { QAccessibleEvent event(this, QAccessible::ObjectReorder); QAccessible::updateAccessibility(&event); }
    update();
}

void CrumbFlyout::setMessage(const QString& text, bool loading) {
    for(const unsigned id : std::as_const(a11yRows_)) QAccessible::deleteAccessibleInterface(id);
    a11yRows_.clear();
    items_.clear();
    raws_.clear();
    note_.clear();
    message_ = text;
    loading_ = loading;
    hover_ = -1;
    scroll_ = 0;
    setProperty("explorerItems", QStringList());
    setProperty("explorerMessage", text);
    relayout();
    update();
}

void CrumbFlyout::setNote(const QString& text) {
    note_ = text;
    setProperty("explorerNote", text);
    relayout();
    update();
}

void CrumbFlyout::relayout() {
    ensurePolished();   // the application font (not the pre-polish default) decides the width
    const QFontMetrics fm(font());
    int widest = 0;
    if(items_.isEmpty()) {
        widest = fm.horizontalAdvance(message_);
    }
    else {
        // Measuring tens of thousands of names would stall the UI: the widest few by character count decide (the rest elide when painted).
        QList<int> longest;
        longest.reserve(items_.size());
        for(int i = 0; i < items_.size(); ++i) longest.append(i);
        const int probe = qMin<int>(48, longest.size());
        std::partial_sort(longest.begin(), longest.begin() + probe, longest.end(), [this](int a, int b) { return items_[a].size() > items_[b].size(); });
        for(int i = 0; i < probe; ++i) widest = qMax(widest, fm.horizontalAdvance(items_[longest[i]]));
        if(!note_.isEmpty()) widest = qMax(widest, fm.horizontalAdvance(note_));
    }
    const int width = qBound(kMinWidth, widest + 2 * kTextOffset + 6, 420);   // +6: the painter font can measure a pixel wider than the pre-show one
    resize(width, viewHeight() + 2 * kPad);
    if(isVisible()) place();
}

void CrumbFlyout::place() {
    QPoint at(rtl_ ? anchor_.right() + 1 - width() : anchor_.left(), topY_);
    if(const QScreen* screen = QGuiApplication::screenAt(at)) {
        const QRect avail = screen->availableGeometry();
        if(at.x() + width() > avail.right() + 1) at.setX(avail.right() + 1 - width());
        if(at.x() < avail.left()) at.setX(avail.left());
        if(at.y() + height() > avail.bottom() + 1) at.setY(qMax(avail.top(), anchor_.top() - height()));
    }
    if(at != pos()) move(at);
}

void CrumbFlyout::openAt(const QRect& anchor, int top, bool rtl) {
    anchor_ = anchor;
    topY_ = top;
    rtl_ = rtl;
    place();
    slide_ = 0.0;
    show();
    anim_->start();
    if(QAccessible::isActive()) { QAccessibleEvent event(this, QAccessible::PopupMenuStart); QAccessible::updateAccessibility(&event); }
}

int CrumbFlyout::rowAt(const QPoint& p) const {
    if(p.x() < 0 || p.x() >= width()) return -1;
    const int y = p.y() - kPad + scroll_;
    if(p.y() < kPad || p.y() >= kPad + viewHeight() || y < 0) return -1;
    const int row = y / kRowHeight;
    return row < items_.size() ? row : -1;   // the message and the note line are not selectable
}

void CrumbFlyout::scrollTo(int row) {
    if(row < 0 || row >= items_.size()) return;
    const int top = row * kRowHeight, bottom = top + kRowHeight;
    if(top < scroll_) scroll_ = top;
    else if(bottom > scroll_ + viewHeight()) scroll_ = bottom - viewHeight();
}

void CrumbFlyout::setCurrentRow(int row) { moveCurrent(row); }

void CrumbFlyout::moveCurrent(int row) {
    if(items_.isEmpty()) return;
    row = qBound(0, row, int(items_.size()) - 1);
    const bool changed = row != hover_;
    hover_ = row;
    scrollTo(row);
    update();
    if(changed) announceCurrent(this, row);
}

void CrumbFlyout::paintEvent(QPaintEvent*) {
    const auto& c = ExplorerTokens::chrome(ExplorerAnimation::darkMode());
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF box(0.5, 0.5, width() - 1.0, height() - 1.0);
    const qreal radius = translucent_ ? 8.0 : 0.0;
    p.setPen(QPen(QColor(c.menuBorder), 1));
    p.setBrush(QColor(c.menuBg));
    p.drawRoundedRect(box, radius, radius);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(1, 1, width() - 2.0, height() - 2.0), qMax(0.0, radius - 1), qMax(0.0, radius - 1));
    p.setClipPath(clip);
    p.setPen(Qt::NoPen);
    // The content slides down from under the top edge (f92-f97), clipped by it.
    p.translate(0, -qRound((1.0 - slide_) * viewHeight()));
    // Only the rows inside the view are painted (the list can hold tens of thousands).
    const int first = qMax(0, scroll_ / kRowHeight), last = qMin(rowCount() - 1, (scroll_ + viewHeight() - 1) / kRowHeight);
    QColor dim(c.text);
    dim.setAlpha(170);
    for(int i = first; i <= last; ++i) {
        const QRect row = rowRect(i);
        if(i == hover_) {
            p.setBrush(QColor(c.menuHover));
            p.drawRoundedRect(row.adjusted(0, 1, 0, -1), 4, 4);
        }
        const bool plain = i < items_.size();
        const QString& source = plain ? items_[i] : (items_.isEmpty() ? message_ : note_);
        p.setPen(plain ? QColor(c.text) : dim);
        const QString text = p.fontMetrics().elidedText(source, Qt::ElideRight, width() - kTextOffset - 8);
        p.drawText(QRect(kTextOffset, row.top(), width() - 2 * kTextOffset, row.height()), Qt::AlignVCenter | Qt::AlignLeft, text);
        p.setPen(Qt::NoPen);
    }
}

void CrumbFlyout::mouseMoveEvent(QMouseEvent* e) {
    Q_EMIT pointerAt(e->globalPosition().toPoint());
    const int row = rowAt(e->position().toPoint());
    if(row != hover_) { hover_ = row; update(); announceCurrent(this, row); }
}

void CrumbFlyout::mousePressEvent(QMouseEvent* e) {
    e->accept();
    Q_EMIT pointerAt(e->globalPosition().toPoint());
    if(!rect().contains(e->position().toPoint())) {
        // The closing click: when it lands on the chevron that opened us it only closes (toggle), it is not replayed to reopen.
        if(anchor_.contains(e->globalPosition().toPoint())) setAttribute(Qt::WA_NoMouseReplay, true);
        close();
        return;
    }
    pressed_ = rowAt(e->position().toPoint());
}

void CrumbFlyout::mouseReleaseEvent(QMouseEvent* e) {
    const int row = rowAt(e->position().toPoint());
    const int pressed = std::exchange(pressed_, -1);
    if(row >= 0 && row == pressed) {
        Q_EMIT chosen(row);
        close();
    }
}

void CrumbFlyout::leaveEvent(QEvent*) {
    if(hover_ != -1) { hover_ = -1; update(); }
}

// HYPOTHESIS (the recording never scrolled a flyout): a notch (120 angle units) moves one row; precise devices move by their pixels.
// A zero vertical delta (horizontal wheel/tilt) does nothing - it used to count as "scroll down".
void CrumbFlyout::wheelEvent(QWheelEvent* e) {
    e->accept();
    int delta = 0;
    if(!e->pixelDelta().isNull()) delta = e->pixelDelta().y();
    else delta = e->angleDelta().y() * kRowHeight / 120;
    if(delta == 0) return;
    const int maxScroll = qMax(0, contentHeight() - viewHeight());
    scroll_ = qBound(0, scroll_ - delta, maxScroll);
    hover_ = rowAt(e->position().toPoint());
    update();
}

// HYPOTHESIS (no keyboard use in the recording): arrows/Home/End/PageUp/PageDown move the current row, Enter/Space open it, Esc closes.
void CrumbFlyout::keyPressEvent(QKeyEvent* e) {
    const int last = int(items_.size()) - 1;
    switch(e->key()) {
    case Qt::Key_Escape: close(); return;
    case Qt::Key_Down: moveCurrent(hover_ < 0 ? 0 : hover_ + 1); return;
    case Qt::Key_Up: moveCurrent(hover_ < 0 ? last : hover_ - 1); return;
    case Qt::Key_Home: moveCurrent(0); return;
    case Qt::Key_End: moveCurrent(last); return;
    case Qt::Key_PageDown: moveCurrent(hover_ < 0 ? kMaxRows - 1 : hover_ + kMaxRows - 1); return;
    case Qt::Key_PageUp: moveCurrent(hover_ < 0 ? 0 : hover_ - (kMaxRows - 1)); return;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space:
        if(hover_ >= 0 && hover_ < items_.size()) { Q_EMIT chosen(hover_); close(); }
        return;
    default: break;
    }
    QWidget::keyPressEvent(e);
}

void CrumbFlyout::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    if(QAccessible::isActive()) { QAccessibleEvent event(this, QAccessible::PopupMenuEnd); QAccessible::updateAccessibility(&event); }
    Q_EMIT dismissed();
}

// ---------------------------------------------------------------------------------------------------------------------------
BreadcrumbBehavior::BreadcrumbBehavior(Fm::PathBar* bar, QScrollArea* area, QWidget* overlay)
    : QObject(overlay), bar_(bar), area_(area), viewport_(area->viewport()), content_(area->widget()), overlay_(overlay) {
    connect(&CrumbIO::lateResults(), &CrumbIO::LateResults::arrived, this, &BreadcrumbBehavior::lateArrived);
    turn_ = new QVariantAnimation(this);
    connect(turn_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
        angle_ = v.toDouble();
        if(turning_) turning_->setProperty("explorerChevronAngle", angle_);
        overlay_->update();
    });
    connect(turn_, &QVariantAnimation::finished, this, [this] {
        angle_ = turn_->endValue().toDouble();
        if(turning_) turning_->setProperty("explorerChevronAngle", angle_);
        overlay_->update();
    });
    // I-beam on every part of the bar that is not a segment (f44-f48); the segments and the two scrollers stay arrows (f50+).
    bar_->setCursor(Qt::IBeamCursor);
    for(QToolButton* button : bar_->findChildren<QToolButton*>(QString(), Qt::FindDirectChildrenOnly)) button->setCursor(Qt::ArrowCursor);
    for(QToolButton* button : bar_->findChildren<QToolButton*>(QStringLiteral("explorerPathMore"))) button->setCursor(Qt::ArrowCursor);
    for(QToolButton* button : bar_->findChildren<QToolButton*>(QStringLiteral("explorerPathEnd"))) button->setCursor(Qt::ArrowCursor);
    for(QWidget* w : {static_cast<QWidget*>(bar_), static_cast<QWidget*>(area_), viewport_, content_}) {
        w->setMouseTracking(true);
        w->installEventFilter(this);
    }
    QTimer::singleShot(0, this, [this] { polishEditor(); });
    // Read the mount table once, off the GUI thread, so that remote file systems are recognised without touching /proc here.
    CrumbIO::prewarmMountTable();
}

BreadcrumbBehavior::~BreadcrumbBehavior() {
    // Workers keep running to their end (a hung mount cannot be interrupted) but nobody listens any more.
    ++generation_;
    if(listWatch_) { listWatch_->cancel(); listWatch_->disconnect(this); }
    if(probeWatch_) { probeWatch_->cancel(); probeWatch_->disconnect(this); }
    if(flyout_) { flyout_->disconnect(this); flyout_->close(); }
}

void BreadcrumbBehavior::setWorkerDelayForTests(int ms) { CrumbIO::g_workerDelayMs = ms; }
void BreadcrumbBehavior::setScanLimitForTests(int limit) { CrumbIO::g_scanLimit = limit > 0 ? limit : CrumbIO::kDefaultScanLimit; }
void BreadcrumbBehavior::clearListingCacheForTests() { cache() = Cache(); }

bool BreadcrumbBehavior::isSegment(QObject* object) const {
    auto* button = qobject_cast<QToolButton*>(object);
    return button && button->parentWidget() == content_ && button->isCheckable();
}

QList<QToolButton*> BreadcrumbBehavior::segments() const {
    QList<QToolButton*> out;
    if(auto* layout = content_->layout()) {
        for(int i = 0; i < layout->count(); ++i) {
            auto* button = qobject_cast<QToolButton*>(layout->itemAt(i)->widget());
            if(button && !button->isHidden()) out << button;   // a crumb dropped after Back/Up is hidden until its deletion
        }
    }
    return out;
}

void BreadcrumbBehavior::adopt(QToolButton* segment) {
    if(segment->property("explorerCrumbAdopted").toBool()) return;
    segment->setProperty("explorerCrumbAdopted", true);
    segment->setProperty("explorerChevronAngle", 0.0);
    segment->setMouseTracking(true);
    segment->setCursor(Qt::ArrowCursor);
    segment->installEventFilter(this);
}

// The path a crumb stands for. libfm keeps the crumbs that were ahead of the current one after going up, so crumbs past the
// checked one are rebuilt from their label (libfm doubled the '&' for display).
Fm::FilePath BreadcrumbBehavior::segmentPath(QToolButton* segment) const {
    const auto segs = segments();
    int index = -1, checked = -1;
    for(int i = 0; i < segs.size(); ++i) {
        if(segs[i] == segment) index = i;
        if(segs[i]->isChecked()) checked = i;
    }
    if(index < 0 || checked < 0 || !bar_->path().isValid()) return Fm::FilePath();
    Fm::FilePath path = bar_->path();
    if(index <= checked) {
        for(int i = 0; i < checked - index; ++i) path = path.parent();
        return path;
    }
    for(int i = checked + 1; i <= index; ++i) {
        QString name = segs[i]->text();
        name.replace(QStringLiteral("&&"), QStringLiteral("&"));
        path = path.child(QFile::encodeName(name).constData());
    }
    return path;
}

bool BreadcrumbBehavior::chevronPainted(const QToolButton* segment) const {
    const QVariant v = segment->property("explorerChevron");
    return v.isValid() ? v.toBool() : true;
}

bool BreadcrumbBehavior::chevronActive(const QToolButton* segment) const {
    return chevronPainted(segment) && segment->property("explorerChevronActive").toBool();
}

// Whether the folder lives where the UI thread must not go (FUSE, gvfs, sshfs, nfs...). Decided from the mount table a worker read
// (and the gvfs path shape); never reads /proc or the folder here.
bool BreadcrumbBehavior::looksRemote(const QByteArray& dir) const {
    return dir.contains("://") || CrumbIO::isRemoteMountCached(dir);
}

// What a crumb's flyout lists: the local path of a folder of the file system (local or a FUSE/gvfs/NFS mount), or the URI of a GIO location whose
// folders are real folders (smb://, sftp://, mtp://...). Empty: nothing to list (the virtual places: Recycle Bin, This PC, Network...).
QByteArray BreadcrumbBehavior::crumbDir(const Fm::FilePath& path) {
    if(!path.isValid()) return QByteArray();
    if(path.isNative()) return QByteArray(path.localPath().get());
    const QByteArray uri(path.uri().get());
    return CrumbIO::isListableRemoteUri(uri) ? uri : QByteArray();
}

void BreadcrumbBehavior::refresh() {
    const auto segs = segments();
    if(segs.isEmpty()) return;
    bool anyChecked = false;
    for(auto* s : segs) anyChecked = anyChecked || s->isChecked();
    if(!anyChecked) return;
    // A flyout belongs to the folder shown when it opened: navigating (keys, tab switch, D-Bus) dismisses it.
    if(flyout_ && !(bar_->path() == barPathAtOpen_)) closeFlyout();
    for(int i = 0; i < segs.size(); ++i) {
        QToolButton* segment = segs[i];
        const QByteArray dir = crumbDir(segmentPath(segment));
        const bool native = !dir.isEmpty() && !looksRemote(dir);
        // Every crumb with another crumb after it has a sub-folder by construction; the last one only if it really does (f1: the
        // empty Downloads has no chevron) - asked of a worker thread (until the answer arrives: no chevron). Remote locations (FUSE such as
        // rclone/sshfs, gvfs, smb://...) keep the separator and are never probed; their flyout lists on demand (owner's request).
        bool painted = true;
        if(i == segs.size() - 1 && native) {
            requestProbe(dir);
            painted = probedKnown_ && probedDir_ == dir && (probedHas_ || (showHidden() && probedHasHidden_));
        }
        // Home, Recycle Bin, Network: no chevron after the name (Windows). Not when a crumb follows it: inside the Recycle Bin (and after Up, libfm keeps the
        // crumbs that were ahead) the chevron separates the name from the next one.
        if(segment->property("explorerNoChevron").toBool() && i == segs.size() - 1) painted = false;
        const bool active = painted && !dir.isEmpty();
        segment->setProperty("explorerChevronActive", active);
        if(!segment->property("explorerChevron").isValid() || segment->property("explorerChevron").toBool() != painted) {
            segment->setProperty("explorerChevron", painted);
            segment->style()->unpolish(segment);
            segment->style()->polish(segment);
            segment->updateGeometry();
            // The probe answers after the first layout: the last crumb gets (or loses) its chevron room later, which pushes it towards the
            // right edge. Re-lay out and keep the current crumb in view, as PathBar does when it toggles a button.
            if(i == segs.size() - 1 && segment->isChecked()) {
                if(content_->layout()) content_->layout()->activate();
                area_->ensureWidgetVisible(segment, 1);
            }
        }
    }
    overlay_->update();
}

// The last crumb's folder is probed once per (path, mtime) off the GUI thread; sync() runs on every layout pass, so a known answer is
// only re-asked (cheaply: a worker stat()s the mtime) every few seconds.
void BreadcrumbBehavior::contentChanged(Fm::PathBar* bar) {
    if(!bar) return;
    if(auto* behavior = bar->findChild<BreadcrumbBehavior*>()) behavior->invalidateProbe();
}

void BreadcrumbBehavior::invalidateProbe() {
    if(!probedKnown_) return;   // never probed: the first layout asks
    if(!reprobe_) {
        reprobe_ = new QTimer(this);
        reprobe_->setSingleShot(true);
        reprobe_->setInterval(250);
        connect(reprobe_, &QTimer::timeout, this, [this] { probeStale_ = true; refresh(); });
    }
    if(!reprobe_->isActive()) reprobe_->start();
}

void BreadcrumbBehavior::requestProbe(const QByteArray& dir) {
    const bool same = dir == probedDir_;
    if(same && probeBusy_) return;   // (a stale mark stays: the answer that is out may predate the change; it is asked again when it arrives)
    const bool force = probeStale_;
    probeStale_ = false;
    if(same && probedKnown_ && !force && !probedAge_.hasExpired(3000)) return;
    if(!same) {
        if(probeWatch_) { probeWatch_->cancel(); probeWatch_->disconnect(this); probeWatch_->deleteLater(); probeWatch_ = nullptr; }
        probedDir_ = dir;
        probedKnown_ = probedHas_ = probedHasHidden_ = false;
        probedMtime_ = -1;
    }
    probeBusy_ = true;
    bar_->setProperty("explorerProbing", true);
    auto* watcher = new QFutureWatcher<CrumbIO::Listing>(this);
    probeWatch_ = watcher;
    connect(watcher, &QFutureWatcher<CrumbIO::Listing>::finished, this, [this, watcher, dir] {
        const bool current = watcher == probeWatch_ && dir == probedDir_;
        const CrumbIO::Listing r = watcher->isCanceled() || watcher->future().resultCount() == 0 ? CrumbIO::Listing() : watcher->result();
        const bool answered = !watcher->isCanceled() && watcher->future().resultCount() > 0;
        if(watcher == probeWatch_) probeWatch_ = nullptr;
        watcher->deleteLater();
        if(!current || !answered) { if(current) { probeBusy_ = false; bar_->setProperty("explorerProbing", false); } return; }
        probeBusy_ = false;
        bar_->setProperty("explorerProbing", false);
        if(r.timedOut) {   // the folder does not answer: no chevron; asked again only after the usual few seconds (and then fails at once while it hangs)
            probedHas_ = probedHasHidden_ = false;
            probedMtime_ = -1;
            probedKnown_ = true;
            probedAge_.restart();
            refresh();
            return;
        }
        if(!r.unchanged) {
            probedHas_ = r.hasSubfolder;
            probedHasHidden_ = r.hasHiddenSubfolder;
            probedMtime_ = r.mtimeNs;
        }
        probedKnown_ = true;
        probedAge_.restart();
        refresh();
    });
    watcher->setFuture(CrumbIO::startScan(dir, probedKnown_ ? probedMtime_ : -1, true));
}

bool BreadcrumbBehavior::isLead(const QToolButton* segment) { return segment && segment->property("explorerLead").toBool(); }
bool BreadcrumbBehavior::isLeadFolders(const QToolButton* segment) { return isLead(segment) && segment->property("explorerLeadFolders").toBool(); }

BreadcrumbBehavior::Zone BreadcrumbBehavior::zoneAt(QToolButton* segment, const QPoint& local) const {
    if(local.y() < kGroupInset || local.y() >= segment->height() - kGroupInset) return Zone::None;
    if(isLead(segment)) {
        const int x = segment->layoutDirection() == Qt::RightToLeft ? segment->width() - 1 - local.x() : local.x();   // distance from the leading edge
        if(x < kLeadPadLeft + kLeadIconCell) return Zone::Icon;
        if(x < kLeadWidth) {
            if(!isLeadFolders(segment)) return Zone::Lead;
            return chevronActive(segment) ? Zone::Chevron : Zone::Icon;   // the root of the file system: its chevron lists its sub-folders
        }
    }
    if(chevronActive(segment)) {
        const bool rtl = segment->layoutDirection() == Qt::RightToLeft;
        if(rtl ? local.x() < kChevronWidth : local.x() >= segment->width() - kChevronWidth) return Zone::Chevron;
    }
    return Zone::Label;
}

QRect BreadcrumbBehavior::chevronRect(const QRect& bounds, bool rtl) const {
    return QRect(rtl ? bounds.x() : bounds.right() + 1 - kChevronWidth, bounds.y(), kChevronWidth, bounds.height());
}

void BreadcrumbBehavior::paintSegment(QPainter& painter, QToolButton* segment, const QRect& allBounds) {
    const bool rtl = segment->layoutDirection() == Qt::RightToLeft;
    const Wash w = wash();
    const bool open = open_ == segment;
    QRect bounds = allBounds;
    if(isLead(segment)) {
        // The leading chevron is a group of its own (Windows: only its 26x24 plate changes, nothing is outlined around it); the rest of the crumb is
        // an ordinary label (+ chevron) group that starts 64 px in.
        const QRect leadBox = rtl ? QRect(allBounds.right() + 1 - kLeadWidth, allBounds.y() + kGroupInset, kLeadChevronWidth, allBounds.height() - 2 * kGroupInset)
                                  : QRect(allBounds.x() + kLeadPadLeft + kLeadIconCell, allBounds.y() + kGroupInset, kLeadChevronWidth, allBounds.height() - 2 * kGroupInset);
        // The root of the file system ("/", icon only) has the same icon + chevron group as the places, but ITS chevron is the crumb's own (the list of
        // its sub-folders, zone Chevron), not the list of places; there is nothing after the group.
        const bool folders = isLeadFolders(segment);
        const Zone leadZone = folders ? Zone::Chevron : Zone::Lead;
        const bool hotLead = hot_ == segment && hotZone_ == leadZone, pressLead = pressed_ == segment && pressedZone_ == leadZone;
        const bool leadOpen = open && openLead_ != folders;
        QColor fill(Qt::transparent);
        if(pressLead || leadOpen) fill = w.pressed; else if(hotLead) fill = w.hover;
        if(fill.alpha()) {
            painter.save();
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setClipPath(roundedGroup(leadBox, 4));
            painter.fillRect(leadBox, fill);
            painter.restore();
        }
        const double leadAngle = turning_ == segment && turningLead_ != folders ? angle_ : 0.0;
        if(!folders || chevronPainted(segment))
            paintChevronGlyph(painter, QRect(leadBox.x(), allBounds.y(), leadBox.width(), allBounds.height()), segment->palette().color(QPalette::ButtonText), rtl, leadAngle);
        if(folders) return;
        bounds = rtl ? allBounds.adjusted(0, 0, -kLeadWidth, 0) : allBounds.adjusted(kLeadWidth, 0, 0, 0);
    }
    const bool painted = chevronPainted(segment);
    const bool split = chevronActive(segment);
    const QRect group(bounds.x(), bounds.y() + kGroupInset, bounds.width(), bounds.height() - 2 * kGroupInset);
    QRect chevronBox = chevronRect(bounds, rtl);
    QRect labelBox = group, chevronGroup = group;
    if(painted && split) {
        const QRect cg = chevronRect(group, rtl);
        chevronGroup = cg;
        labelBox = rtl ? QRect(cg.right() + 1, group.y(), group.width() - cg.width(), group.height()) : QRect(group.x(), group.y(), group.width() - cg.width(), group.height());
    }
    const bool openRight = open && !openLead_;
    const bool hotLabel = hot_ == segment && hotZone_ == Zone::Label, hotChev = hot_ == segment && hotZone_ == Zone::Chevron;
    const bool pressLabel = pressed_ == segment && pressedZone_ == Zone::Label, pressChev = pressed_ == segment && pressedZone_ == Zone::Chevron;
    QColor labelFill(Qt::transparent), chevFill(Qt::transparent);   // NB: an invalid QColor reports alpha 255
    if(pressLabel) labelFill = w.pressed; else if(hotLabel) labelFill = w.hover;
    if(pressChev || openRight) chevFill = w.pressed; else if(hotChev) chevFill = w.hover;
    const bool active = labelFill.alpha() || chevFill.alpha() || openRight;
    if(active) {
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        const QPainterPath shape = roundedGroup(group, 4);
        painter.setClipPath(shape);
        if(labelFill.alpha()) painter.fillRect(labelBox, labelFill);
        if(chevFill.alpha() && painted && split) painter.fillRect(chevronGroup, chevFill);
        // The outline surrounds the whole group; the half that is filled has no separate edge (f78: +13 up to the border).
        QPainterPath ring = shape;
        ring -= roundedGroup(group.adjusted(1, 1, -1, -1), 3);
        QRegion unfilled(group);
        if(labelFill.alpha()) unfilled -= QRegion(labelBox);
        if(chevFill.alpha() && painted && split) unfilled -= QRegion(chevronGroup);
        painter.setClipRegion(unfilled);
        painter.setClipPath(shape, Qt::IntersectClip);
        painter.fillPath(ring, w.outline);
        painter.restore();
    }
    if(painted) {
        const double angle = turning_ == segment && !turningLead_ ? angle_ : 0.0;
        paintChevronGlyph(painter, chevronBox, segment->palette().color(QPalette::ButtonText), rtl, angle);
    }
}

void BreadcrumbBehavior::clearHot(QToolButton* segment) {
    if(hot_ == segment) {
        hot_.clear();
        hotZone_ = Zone::None;
        overlay_->update();
    }
    updateBarHot();
}

void BreadcrumbBehavior::pointer(QToolButton* segment, const QPoint& local, const QPoint& global) {
    lastGlobal_ = global;
    if(suppressHover_) {
        // After the flyout closes the hover only returns once the mouse moves (f107-f114: eight frames with the pointer on the chevron).
        if(global == suppressAt_) return;
        suppressHover_ = false;
    }
    const Zone zone = zoneAt(segment, local);
    const auto want = zone == Zone::None ? Qt::IBeamCursor : Qt::ArrowCursor;
    if(segment->cursor().shape() != want) segment->setCursor(want);
    pointerInBar_ = true;
    if(zone == Zone::None) { clearHot(segment); return; }
    if(hot_ != segment || hotZone_ != zone) {   // (Zone::Icon is "hot" too: nothing is painted for it, but the bar does not tint under the pointer)
        hot_ = segment;
        hotZone_ = zone;
        overlay_->update();
    }
    updateBarHot();
}

void BreadcrumbBehavior::setBarHot(bool on) {
    if(barHot_ == on) return;
    barHot_ = on;
    bar_->setProperty("explorerBarHot", on);
    bar_->style()->unpolish(bar_);
    bar_->style()->polish(bar_);
    bar_->update();
}

// The old tint (QWidget#explorerAddress:hover) also lit up while the pointer was on a segment; the recording shows a constant bar fill
// there (f1-f340). Over the bar's own surface it stays (NOT MEASURED in the recording).
void BreadcrumbBehavior::updateBarHot() {
    setBarHot(pointerInBar_ && !hot_ && !suppressHover_ && !flyout_);
}

bool BreadcrumbBehavior::eventFilter(QObject* watched, QEvent* event) {
    if(isSegment(watched)) return filterSegment(static_cast<QToolButton*>(watched), event);
    if(auto* edit = qobject_cast<Fm::PathEdit*>(watched)) {
        // Esc cancels the edit and restores the crumbs (like Enter/focus loss do), instead of falling through to the window-wide
        // "clear the search" shortcut. An open completer popup keeps its own Esc.
        const bool popupOpen = edit->completer() && edit->completer()->popup() && edit->completer()->popup()->isVisible();
        if(event->type() == QEvent::ShortcutOverride && !popupOpen) {
            auto* key = static_cast<QKeyEvent*>(event);
            if(key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier) { event->accept(); return true; }
        }
        else if(event->type() == QEvent::KeyPress && !popupOpen) {
            auto* key = static_cast<QKeyEvent*>(event);
            if(key->key() == Qt::Key_Escape && key->modifiers() == Qt::NoModifier) {
                bar_->closeEditor();
                return true;
            }
            // Home / This PC show their NAME in the field (Windows), not the URI: Enter on the untouched name goes back to the page.
            if((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && edit->property("explorerShownText").isValid()
               && edit->text() == edit->property("explorerShownText").toString())
                edit->setText(edit->property("explorerShownUri").toString());
            // Typing the NAME of one of those places goes there (Windows: "Lixeira", "Rede", "Este Computador" in the box + Enter), not to a
            // folder of that name in the working directory; the URI (trash:///) works as it always did.
            else if(key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
                const QString uri = ExplorerAddressIcon::uriForTypedName(edit->text());
                if(!uri.isEmpty()) edit->setText(uri);
            }
        }
        return false;
    }
    switch(event->type()) {
    case QEvent::ChildAdded:
        if(watched == bar_) QTimer::singleShot(0, this, [this] { polishEditor(); });
        break;
    case QEvent::Enter:
        pointerInBar_ = true;
        updateBarHot();
        break;
    case QEvent::MouseMove: {
        auto* move = static_cast<QMouseEvent*>(event);
        lastGlobal_ = move->globalPosition().toPoint();
        if(suppressHover_ && lastGlobal_ != suppressAt_) suppressHover_ = false;
        pointerInBar_ = true;
        updateBarHot();
        break;
    }
    case QEvent::Hide:
    case QEvent::Destroy:
        if(watched == bar_ && flyout_) closeFlyout();   // tab switch / window teardown: the list belongs to a bar nobody sees
        break;
    case QEvent::Leave:
        if(watched == bar_) {
            pointerInBar_ = false;
            if(hot_) { hot_.clear(); hotZone_ = Zone::None; overlay_->update(); }
            updateBarHot();
        }
        break;
    default:
        break;
    }
    return false;
}

void BreadcrumbBehavior::polishEditor() {
    for(auto* edit : bar_->findChildren<Fm::PathEdit*>(QString(), Qt::FindDirectChildrenOnly)) {
        if(edit->property("explorerEscFilter").toBool()) continue;
        edit->setProperty("explorerEscFilter", true);
        edit->installEventFilter(this);
        // Windows, edit mode on the places that have no folder path: the field reads "Início" (selected) / "Este Computador", never "home:///".
        // The Recycle Bin and Network are the same kind of place: INFERRED (not measured in the VM) that they read "Lixeira" / "Rede"; a folder inside
        // the Recycle Bin keeps its URI (trash:///pasta) in the field.
        const QString uri = bar_->path().isValid() ? QString::fromUtf8(bar_->path().uri().get()) : QString();
        const QString shown = bar_->path().isValid() && ExplorerAddressIcon::virtualRootUri(bar_->path()) == uri ? ExplorerAddressIcon::virtualRootName(bar_->path()) : QString();
        if(!shown.isEmpty() && edit->text() == uri) {
            edit->setProperty("explorerShownText", shown);
            edit->setProperty("explorerShownUri", uri);
            edit->setText(shown);
            edit->selectAll();
        }
    }
}

bool BreadcrumbBehavior::filterSegment(QToolButton* segment, QEvent* event) {
    switch(event->type()) {
    case QEvent::Enter: {
        auto* enter = static_cast<QEnterEvent*>(event);
        pointer(segment, enter->position().toPoint(), enter->globalPosition().toPoint());
        return false;
    }
    case QEvent::MouseMove: {
        auto* move = static_cast<QMouseEvent*>(event);
        pointer(segment, move->position().toPoint(), move->globalPosition().toPoint());
        return false;
    }
    case QEvent::Leave:
        clearHot(segment);
        return false;
    case QEvent::MouseButtonPress: {
        auto* press = static_cast<QMouseEvent*>(event);
        if(press->button() != Qt::LeftButton) return false;
        lastGlobal_ = press->globalPosition().toPoint();
        const Zone zone = zoneAt(segment, press->position().toPoint());
        if(zone == Zone::None) {
            // The strip of the bar around the segment box is bar surface: an edit click (I-beam there).
            pressed_.clear();
            pressedZone_ = Zone::None;
            bar_->openEditor();
            return true;
        }
        pressed_ = segment;
        pressedZone_ = zone;
        overlay_->update();
        return zone == Zone::Chevron || zone == Zone::Lead;   // a chevron press neither navigates nor opens the editor; the flyout waits for the release
    }
    case QEvent::MouseButtonRelease: {
        auto* release = static_cast<QMouseEvent*>(event);
        if(release->button() != Qt::LeftButton) return false;
        lastGlobal_ = release->globalPosition().toPoint();
        if(pressed_ != segment) return false;
        const Zone was = pressedZone_;
        pressed_.clear();
        pressedZone_ = Zone::None;
        overlay_->update();
        if(was != Zone::Chevron && was != Zone::Lead) return false;
        if(zoneAt(segment, release->position().toPoint()) == was) { if(was == Zone::Lead) toggleLeadFlyout(segment); else toggleFlyout(segment); }
        return true;
    }
    case QEvent::KeyPress: {
        // HYPOTHESIS (keyboard use was not recorded): Alt+Down on a focused crumb with a chevron opens its flyout, like a combo box.
        auto* key = static_cast<QKeyEvent*>(event);
        if(key->key() == Qt::Key_Down && (key->modifiers() & Qt::AltModifier) && chevronActive(segment)) {
            toggleFlyout(segment, true);
            return true;
        }
        return false;
    }
    case QEvent::MouseButtonDblClick: {
        auto* click = static_cast<QMouseEvent*>(event);
        const Zone z = click->button() == Qt::LeftButton ? zoneAt(segment, click->position().toPoint()) : Zone::None;
        return z == Zone::Chevron || z == Zone::Lead;
    }
    default:
        return false;
    }
}

void BreadcrumbBehavior::turnChevron(QToolButton* segment, double to, int ms) {
    turn_->stop();
    turning_ = segment;
    turn_->setStartValue(angle_);
    turn_->setEndValue(to);
    turn_->setDuration(ms);
    turn_->setEasingCurve(QEasingCurve::Linear);
    if(ms <= 0 || angle_ == to) {
        angle_ = to;
        if(turning_) turning_->setProperty("explorerChevronAngle", angle_);
        overlay_->update();
        return;
    }
    turn_->start();
}

void BreadcrumbBehavior::cancelListing() {
    ++generation_;
    if(listWatch_) {
        listWatch_->cancel();
        listWatch_->disconnect(this);
        listWatch_->deleteLater();
        listWatch_ = nullptr;
    }
}

void BreadcrumbBehavior::toggleFlyout(QToolButton* segment, bool byKeyboard) {
    if(flyout_) {
        closeFlyout();
        return;
    }
    const Fm::FilePath path = segmentPath(segment);
    const QByteArray dir = crumbDir(path);
    if(dir.isEmpty()) return;
    const bool remote = looksRemote(dir);   // (the cached table: no IO here; the listing itself runs on a worker)
    auto* flyout = new CrumbFlyout(bar_->window());
    flyout_ = flyout;
    openLead_ = turningLead_ = false;
    flyoutPath_ = path;
    flyoutDir_ = dir;
    flyoutByKeyboard_ = byKeyboard;
    barPathAtOpen_ = bar_->path();
    open_ = segment;
    hot_.clear();
    hotZone_ = Zone::None;
    flyout->setAccessibleName(QStringLiteral("Subpastas de %1").arg(segment->text().remove(QLatin1Char('&'))));
    connect(flyout, &CrumbFlyout::pointerAt, this, [this](const QPoint& g) { lastGlobal_ = g; });
    connect(flyout, &CrumbFlyout::dismissed, this, &BreadcrumbBehavior::onDismissed);
    connect(flyout, &CrumbFlyout::chosen, this, [this, path](int row) {
        const QByteArray raw = flyout_ ? flyout_->rawAt(row) : QByteArray();
        if(raw.isEmpty()) return;
        // The name as stored on disk (it need not be UTF-8): never round-tripped through a QString.
        const Fm::FilePath target = path.child(raw.constData());
        // After the popup is gone: the bar rebuilds its crumbs (and its pointer state) for the new path.
        QTimer::singleShot(0, this, [this, target] { Q_EMIT bar_->chdir(target); });
    });
    // The list: from the cache at once when there is one (a worker only revalidates it by mtime), else a "Carregando…" line.
    qint64 cachedAgeMs = 0;
    const auto cached = cache().get(dir, &cachedAgeMs);
    bool shown = false;
    if(cached && !cached->entries.isEmpty()) shown = fillFlyout(*cached);
    if(!shown) flyout->setMessage(tr("Carregando…"));
    const bool rtl = segment->layoutDirection() == Qt::RightToLeft;
    const QRect box = isLeadFolders(segment)
        ? QRect(segment->mapToGlobal(QPoint(rtl ? segment->width() - kLeadWidth : kLeadPadLeft + kLeadIconCell, 0)), QSize(kLeadChevronWidth, segment->height()))
        : QRect(segment->mapToGlobal(QPoint(rtl ? 0 : segment->width() - kChevronWidth, 0)), QSize(kChevronWidth, segment->height()));
    const int top = bar_->mapToGlobal(QPoint(0, bar_->height())).y() + 1;   // f92: the flyout starts ~1 px under the bar
    turnChevron(segment, 90.0, 70);
    updateBarHot();
    overlay_->update();
    flyout->openAt(box, top, rtl);

    const quint64 generation = ++generation_;
    auto* watcher = new QFutureWatcher<CrumbIO::Listing>(this);
    listWatch_ = watcher;
    connect(watcher, &QFutureWatcher<CrumbIO::Listing>::finished, this, [this, watcher, dir, generation] {
        const bool answered = !watcher->isCanceled() && watcher->future().resultCount() > 0;
        const CrumbIO::Listing r = answered ? watcher->result() : CrumbIO::Listing();
        if(watcher == listWatch_) listWatch_ = nullptr;
        watcher->deleteLater();
        if(answered && generation == generation_) listingArrived(dir, r);
    });
    const bool trustMtime = cached && !cached->entries.isEmpty() && (!remote || cachedAgeMs < kRemoteTrustMs);
    watcher->setFuture(CrumbIO::startScan(dir, trustMtime ? cached->mtimeNs : -1, false));
}

// Shows `listing` (minus dot folders unless "show hidden" is on). False when there is nothing to show.
bool BreadcrumbBehavior::fillFlyout(const CrumbIO::Listing& listing) {
    if(!flyout_) return false;
    QStringList names;
    QList<QByteArray> raws;
    names.reserve(listing.entries.size());
    raws.reserve(listing.entries.size());
    const bool hidden = showHidden();
    for(const auto& e : listing.entries) {
        if(e.hidden && !hidden) continue;
        names << e.name;
        raws << e.raw;
    }
    if(names.isEmpty()) return false;
    flyout_->setItems(names, raws);
    flyout_->setNote(listing.truncated ? tr("Mais pastas não listadas (limite de %1)").arg(listing.entries.size()) : QString());
    if(flyoutByKeyboard_ && flyout_->currentRow() < 0) flyout_->setCurrentRow(0);
    return true;
}

void BreadcrumbBehavior::listingArrived(const QByteArray& dir, const CrumbIO::Listing& listing) {
    if(!flyout_ || dir != flyoutDir_) return;
    if(listing.unreadable) {
        flyout_->setMessage(tr("Não foi possível abrir a pasta"), false);
        return;
    }
    if(listing.timedOut) {   // a hung folder: the wait is over (the worker was abandoned), say so
        flyout_->setMessage(tr("A pasta não respondeu (tempo esgotado)"), false);
        return;
    }
    if(listing.unchanged) {
        if(flyout_->isLoading()) closeFlyout();   // cannot happen without a cached list; never leave "Carregando…" behind
        return;
    }
    cache().put(dir, listing);
    if(!fillFlyout(listing)) closeFlyout();   // no sub-folders (or only dot folders): nothing to list
}

// A worker that the watchdog had given up on came back with a real answer (the folder was only slow): the flyout that is still waiting on
// that folder shows it, the cache keeps it for the next open, and the last crumb gets (or loses) its chevron.
void BreadcrumbBehavior::lateArrived(const QByteArray& dir, bool probeOnly, const CrumbIO::Listing& listing) {
    if(probeOnly) {
        if(dir != probedDir_ || probeBusy_) return;
        probedHas_ = listing.hasSubfolder;
        probedHasHidden_ = listing.hasHiddenSubfolder;
        probedMtime_ = listing.mtimeNs;
        probedKnown_ = true;
        probedAge_.restart();
        refresh();
        return;
    }
    cache().put(dir, listing);
    if(flyout_ && dir == flyoutDir_) listingArrived(dir, listing);
}

// The places under the leading chevron. Windows lists the children of its Desktop (Home, Gallery, OneDrive, Desktop, Documentos, Downloads, Imagens,
// Music, Videos, the user's folder, This PC, Network, Recycle Bin…): the same locations this program has, in that order. INFERRED from the one list shown
// in the VM (10 rows visible of a longer one). Gallery / OneDrive have no counterpart here.
QList<QPair<QString, QByteArray>> BreadcrumbBehavior::leadPlaces() {
    QList<QPair<QString, QByteArray>> out;
    out.append({tr("Início"), QByteArray("home:///")});
    const auto folder = [&out](const QString& usual, ExplorerLibraries::Id id) {
        const QString own = ExplorerLibraries::customName(id);
        const QString name = own.isEmpty() ? usual : own;
        const QString dir = ExplorerLibraries::path(id);
        // a folder the user chose is listed without being looked at (it may sit on a mount that does not answer)
        if(!dir.isEmpty() && (ExplorerLibraries::isCustomPath(id) || (QFileInfo(dir).isDir() && dir != QDir::homePath())))
            out.append({name, QFile::encodeName(QUrl::fromLocalFile(dir).toString())});
    };
    folder(tr("Área de Trabalho"), ExplorerLibraries::Desktop);
    folder(tr("Documentos"), ExplorerLibraries::Documents);
    folder(tr("Downloads"), ExplorerLibraries::Downloads);
    folder(tr("Imagens"), ExplorerLibraries::Pictures);
    folder(tr("Músicas"), ExplorerLibraries::Music);
    folder(tr("Vídeos"), ExplorerLibraries::Videos);
    out.append({QDir(QDir::homePath()).dirName(), QFile::encodeName(QUrl::fromLocalFile(QDir::homePath()).toString())});
    out.append({tr("Este Computador"), QByteArray("computer:///")});
    out.append({tr("Rede"), QByteArray("network:///")});
    out.append({tr("Lixeira"), QByteArray("trash:///")});
    return out;
}

void BreadcrumbBehavior::toggleLeadFlyout(QToolButton* segment) {
    if(flyout_) {
        closeFlyout();
        return;
    }
    auto* flyout = new CrumbFlyout(bar_->window());
    flyout_ = flyout;
    flyoutPath_ = Fm::FilePath();
    flyoutDir_.clear();
    flyoutByKeyboard_ = false;
    barPathAtOpen_ = bar_->path();
    open_ = segment;
    openLead_ = turningLead_ = true;
    hot_.clear();
    hotZone_ = Zone::None;
    flyout->setAccessibleName(tr("Locais"));
    connect(flyout, &CrumbFlyout::pointerAt, this, [this](const QPoint& g) { lastGlobal_ = g; });
    connect(flyout, &CrumbFlyout::dismissed, this, &BreadcrumbBehavior::onDismissed);
    connect(flyout, &CrumbFlyout::chosen, this, [this](int row) {
        const QByteArray raw = flyout_ ? flyout_->rawAt(row) : QByteArray();
        if(raw.isEmpty()) return;
        const Fm::FilePath target = Fm::FilePath::fromUri(raw.constData());
        QTimer::singleShot(0, this, [this, target] { Q_EMIT bar_->chdir(target); });
    });
    QStringList names;
    QList<QByteArray> raws;
    for(const auto& place : leadPlaces()) { names << place.first; raws << place.second; }
    flyout->setItems(names, raws);
    const bool rtl = segment->layoutDirection() == Qt::RightToLeft;
    const QRect box(segment->mapToGlobal(QPoint(rtl ? segment->width() - kLeadWidth : kLeadPadLeft + kLeadIconCell, 0)), QSize(kLeadChevronWidth, segment->height()));
    const int top = bar_->mapToGlobal(QPoint(0, bar_->height())).y() + 1;
    turnChevron(segment, 90.0, 70);
    updateBarHot();
    overlay_->update();
    flyout->openAt(box, top, rtl);
}

void BreadcrumbBehavior::closeFlyout() {
    if(flyout_) flyout_->close();
    else cancelListing();
}

void BreadcrumbBehavior::onDismissed() {
    cancelListing();
    if(!open_) return;
    QToolButton* segment = open_;
    open_.clear();
    suppressHover_ = true;
    suppressAt_ = lastGlobal_;
    turnChevron(segment, 0.0, 100);   // f255-f258: back to ">" in about three frames
    updateBarHot();
    overlay_->update();
}

}  // namespace PCManFM
