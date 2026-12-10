// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * ExplorerQt: folder size for the item tip (see explorerfoldersize.h).
 */
#include "explorerfoldersize.h"

#include <QCache>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QFile>
#include <QList>
#include <QMutex>
#include <QMutexLocker>
#include <QWaitCondition>

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/syscall.h>
#include <sys/sysmacros.h>
#include <time.h>
#include <unistd.h>

#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace PCManFM {

namespace {
qint64 monotonicNs() {
    timespec ts{};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    return qint64(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}
}

ExplorerFsKind explorerFsKindOfMagic(qint64 magic, const QByteArray& fsTypeName) {
    switch(quint32(magic)) {
    case 0xFF534D42u:   // CIFS
    case 0xFE534D42u:   // SMB2
    case 0x0000517Bu:   // SMB
    case 0x00006969u:   // NFS
    case 0x73757245u:   // CODA
    case 0x5346414Fu:   // AFS
    case 0x6B414653u:   // kAFS
    case 0x01021997u:   // 9P (also WSL/VM shares)
    case 0x00C36400u:   // Ceph
    case 0x0000564Cu:   // NCP
    case 0x47504653u:   // GPFS
    case 0x0BD00BD0u:   // Lustre
    case 0x19830326u:   // FhGFS/BeeGFS
        return ExplorerFsKind::Remote;
    case 0x65735546u:   // FUSE: fuseblk (ntfs-3g, exfat-fuse on a local disk) is local; sshfs, rclone, gvfsd-fuse, s3fs... are not
        return fsTypeName == "fuseblk" ? ExplorerFsKind::Local : ExplorerFsKind::Remote;
    case 0x00009FA0u:   // proc
    case 0x62656572u:   // sysfs
    case 0x0027E0EBu:   // cgroup
    case 0x63677270u:   // cgroup2
    case 0x64626720u:   // debugfs
    case 0x74726163u:   // tracefs
    case 0x73636673u:   // securityfs
    case 0x00001CD1u:   // devpts
    case 0xCAFE4A11u:   // bpf
    case 0x6165676Cu:   // pstore
    case 0xDE5E81E4u:   // efivarfs
    case 0x62656570u:   // configfs
    case 0x65735543u:   // fusectl
    case 0x19800202u:   // mqueue
    case 0x42494E4Du:   // binfmt_misc
    case 0x00000187u:   // autofs (listing it may mount things)
        return ExplorerFsKind::Pseudo;
    default:
        return ExplorerFsKind::Local;
    }
}

namespace {
struct MountLine { QByteArray mountPoint, fsType, source, majMin; };
QByteArray unescapeMountField(const QByteArray& f) {
    QByteArray out;
    out.reserve(f.size());
    for(int i = 0; i < f.size(); ++i) {
        if(f[i] == '\\' && i + 3 < f.size() && f[i + 1] >= '0' && f[i + 1] <= '3') { out.append(char(f.mid(i + 1, 3).toInt(nullptr, 8))); i += 3; }
        else out.append(f[i]);
    }
    return out;
}
// "36 35 98:0 /root /mnt rw,noatime master:1 - ext3 /dev/root rw"
QList<MountLine> parseMounts(const QByteArray& text) {
    QList<MountLine> list;
    for(const QByteArray& line : text.split('\n')) {
        const int dash = line.indexOf(" - ");
        if(dash < 0) continue;
        const QList<QByteArray> head = line.left(dash).split(' ');
        const QList<QByteArray> tail = line.mid(dash + 3).split(' ');
        if(head.size() < 5 || tail.size() < 2) continue;
        list.append({unescapeMountField(head.at(4)), tail.at(0), unescapeMountField(tail.at(1)), head.at(2)});
    }
    return list;
}
ExplorerFsKind kindOfTypeName(const QByteArray& type, const QByteArray& source) {
    static const char* const remote[] = {"cifs", "smb3", "smbfs", "nfs", "nfs4", "davfs", "9p", "afs", "ncpfs", "ceph", "glusterfs", "lustre",
                                         "orangefs", "coda", "gpfs", "beegfs"};
    static const char* const pseudo[] = {"proc", "sysfs", "cgroup", "cgroup2", "debugfs", "tracefs", "securityfs", "devpts", "bpf", "pstore",
                                         "efivarfs", "configfs", "fusectl", "mqueue", "binfmt_misc", "autofs"};
    for(const char* r : remote) if(type == r) return ExplorerFsKind::Remote;
    for(const char* p : pseudo) if(type == p) return ExplorerFsKind::Pseudo;
    if(type == "fuseblk") return ExplorerFsKind::Local;
    if(type == "fuse" || type.startsWith("fuse.")) return ExplorerFsKind::Remote;   // sshfs, rclone, gvfsd-fuse, s3fs, a test server...
    if(source.startsWith("//")) return ExplorerFsKind::Remote;                     // "//server/share" under any name
    return ExplorerFsKind::Local;
}
}

ExplorerFsKind explorerFsKindOfPath(const QByteArray& path, const QByteArray& mountInfoText) {
    // the mount whose mount point is the longest prefix of the path (string only: nothing is asked of the folder)
    const MountLine* best = nullptr;
    const QList<MountLine> mounts = parseMounts(mountInfoText);
    for(const MountLine& m : mounts) {
        const QByteArray& mp = m.mountPoint;
        const bool under = mp == "/" ? path.startsWith('/') : (path == mp || (path.startsWith(mp) && path.size() > mp.size() && path.at(mp.size()) == '/'));
        if(under && (!best || mp.size() >= best->mountPoint.size())) best = &m;   // >=: the last of stacked mounts is the visible one
    }
    return best ? kindOfTypeName(best->fsType, best->source) : ExplorerFsKind::Local;
}

namespace {
QByteArray fsTypeNameOfDevice(dev_t dev) {
    // only asked for FUSE: is it fuseblk? /proc/self/mountinfo is kernel memory (never blocks on the mount)
    QFile f(QStringLiteral("/proc/self/mountinfo"));
    if(!f.open(QIODevice::ReadOnly)) return QByteArray();
    const QByteArray want = QByteArray::number(major(dev)) + ':' + QByteArray::number(minor(dev));
    for(const MountLine& m : parseMounts(f.readAll()))
        if(m.majMin == want) return m.fsType;
    return QByteArray();
}

struct InodeKey {
    dev_t dev; ino_t ino;
    bool operator==(const InodeKey& o) const { return dev == o.dev && ino == o.ino; }
};
struct InodeHash { size_t operator()(const InodeKey& k) const { return std::hash<quint64>()(quint64(k.ino) * 1000003u ^ quint64(k.dev)); } };

#ifdef EXPLORER_TEST_HOOKS
std::atomic<int> g_batchDelayUs{0};
#endif

constexpr size_t kMaxOpenDepth = 128;   // folders deeper than this are walked later from their path (bounded number of open descriptors)

// Walk of one folder already opened as `rootFd` (owned); `rootDev` = its file system
ExplorerFolderSizeOutcome walkFrom(int rootFd, dev_t rootDev, const std::string& rootPath, ExplorerFolderSizeProgress& p,
                                   std::unordered_set<InodeKey, InodeHash>& linked, std::vector<std::string>& deferred) {
    struct Frame { DIR* dir; size_t pathLen; };
    std::vector<Frame> stack;
    std::string path = rootPath;
    DIR* d0 = ::fdopendir(rootFd);
    if(!d0) { ::close(rootFd); p.unreadable.fetch_add(1, std::memory_order_relaxed); return ExplorerFolderSizeOutcome::Complete; }
    stack.push_back({d0, path.size()});
    quint64 bytes = p.bytes.load(std::memory_order_relaxed), files = p.files.load(std::memory_order_relaxed),
            folders = p.folders.load(std::memory_order_relaxed);
    const auto publish = [&] {
        p.bytes.store(bytes, std::memory_order_relaxed);
        p.files.store(files, std::memory_order_relaxed);
        p.folders.store(folders, std::memory_order_relaxed);
    };
    while(!stack.empty()) {
        Frame& top = stack.back();
        errno = 0;
        const dirent* e = ::readdir(top.dir);
        if(!e) {
            ::closedir(top.dir);
            stack.pop_back();
            if(!stack.empty()) path.resize(stack.back().pathLen);
            continue;
        }
        if(p.cancel.load(std::memory_order_relaxed)) {
            for(Frame& f : stack) ::closedir(f.dir);
            publish();
            return ExplorerFolderSizeOutcome::Cancelled;
        }
        const char* name = e->d_name;
        if(name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0))) continue;
        const int dfd = ::dirfd(top.dir);
        struct stat st {};
        if(::fstatat(dfd, name, &st, AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT) != 0) continue;   // vanished meanwhile
        if(S_ISDIR(st.st_mode)) {
            if(st.st_dev != rootDev) { p.otherDevice.fetch_add(1, std::memory_order_relaxed); continue; }   // a mount point: not ours
            ++folders;
            const int fd = ::openat(dfd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
            if(fd < 0) { p.unreadable.fetch_add(1, std::memory_order_relaxed); continue; }
            struct stat fst {};
            if(::fstat(fd, &fst) != 0 || fst.st_dev != rootDev || fst.st_ino != st.st_ino) { ::close(fd); continue; }   // swapped meanwhile
            const size_t parentLen = path.size();
            path += '/';
            path += name;
            if(stack.size() >= kMaxOpenDepth) {
                ::close(fd);
                deferred.push_back(path);
                path.resize(parentLen);
                continue;
            }
            DIR* sub = ::fdopendir(fd);
            if(!sub) { ::close(fd); path.resize(parentLen); p.unreadable.fetch_add(1, std::memory_order_relaxed); continue; }
            stack.back().pathLen = parentLen;
            stack.push_back({sub, path.size()});
        }
        else {
            ++files;
            if(S_ISREG(st.st_mode)) {
                if(st.st_nlink > 1 && !linked.insert({st.st_dev, st.st_ino}).second) continue;   // another name of a file already counted
                bytes += quint64(st.st_size);
            }
            // symbolic links, FIFOs, sockets, devices: counted as items, no bytes (a link is never followed)
        }
        if(((files + folders) & 63) == 0) {
            publish();
#ifdef EXPLORER_TEST_HOOKS
            if(const int us = g_batchDelayUs.load(std::memory_order_relaxed)) ::usleep(useconds_t(us));
#endif
        }
    }
    publish();
    return ExplorerFolderSizeOutcome::Complete;
}
}

ExplorerFsKind explorerFsKindOfFd(int fd) {
    struct statfs sfs {};
    if(::fstatfs(fd, &sfs) != 0) return ExplorerFsKind::Local;
    struct stat st0 {};
    const qint64 magic = qint64(quint32(sfs.f_type));
    return explorerFsKindOfMagic(magic, magic == 0x65735546 && ::fstat(fd, &st0) == 0 ? fsTypeNameOfDevice(st0.st_dev) : QByteArray());
}

void explorerLowerThreadPriority(int nice, ExplorerIoClass io) {
    const pid_t tid = pid_t(::syscall(SYS_gettid));
    ::setpriority(PRIO_PROCESS, id_t(tid), nice);
    // ioprio_set(IOPRIO_WHO_PROCESS, tid, IOPRIO_PRIO_VALUE(class, data)): idle, or best-effort at its lowest level (7)
    constexpr int kWhoProcess = 1, kClassBestEffort = 2, kClassIdle = 3, kClassShift = 13;
    const int value = io == ExplorerIoClass::Idle ? (kClassIdle << kClassShift) : ((kClassBestEffort << kClassShift) | 7);
    ::syscall(SYS_ioprio_set, kWhoProcess, int(tid), value);
}

ExplorerFolderSizeOutcome explorerFolderSizeWalk(const QByteArray& path, ExplorerFolderSizeProgress& p) {
    // the hovered folder itself may be reached through a link (it is shown as a folder); nothing below it is
    const int fd = ::open(path.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
    if(fd < 0) return ExplorerFolderSizeOutcome::NotAFolder;
    {
        const ExplorerFsKind kind = explorerFsKindOfFd(fd);
        if(kind != ExplorerFsKind::Local) { ::close(fd); return kind == ExplorerFsKind::Remote ? ExplorerFolderSizeOutcome::Remote : ExplorerFolderSizeOutcome::Pseudo; }
    }
    struct stat st {};
    if(::fstat(fd, &st) != 0 || !S_ISDIR(st.st_mode)) { ::close(fd); return ExplorerFolderSizeOutcome::NotAFolder; }
    std::unordered_set<InodeKey, InodeHash> linked;
    std::vector<std::string> deferred;
    ExplorerFolderSizeOutcome out = walkFrom(fd, st.st_dev, std::string(path.constData(), size_t(path.size())), p, linked, deferred);
    while(out == ExplorerFolderSizeOutcome::Complete && !deferred.empty()) {
        const std::string next = deferred.back();
        deferred.pop_back();
        const int dfd = ::open(next.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
        struct stat dst {};
        if(dfd < 0) { p.unreadable.fetch_add(1, std::memory_order_relaxed); continue; }
        if(::fstat(dfd, &dst) != 0 || dst.st_dev != st.st_dev) { ::close(dfd); continue; }
        out = walkFrom(dfd, st.st_dev, next, p, linked, deferred);
    }
    return out;
}

// ---- the service ---------------------------------------------------------------------------------------------------------------------
namespace {
struct CacheEntry {
    quint64 bytes = 0, files = 0, folders = 0;
    qint64 mtimeNs = 0, ctimeNs = 0;
    dev_t dev = 0; ino_t ino = 0;
    qint64 doneAtNs = 0;
};

struct Job {
    quint64 ticket = 0;
    QByteArray path;
    ExplorerFolderSizeProgress progress;
    std::atomic<int> kind{ExplorerFolderSizeStatus::Walking};
    bool haveCached = false;
    CacheEntry cached;
    std::atomic<qint64> cancelAtNs{0};
    std::atomic<bool> walkStarted{false};
};

struct Engine {
    QMutex mutex;
    QWaitCondition wake;
    std::shared_ptr<Job> pending, running, latest;
    quint64 nextTicket = 1;
    int generation = 0;          // a worker whose generation is old leaves as soon as it gets back (it was stuck in a system call)
    int threads = 0, threadsStarted = 0, stuckLeft = 0;
    long workerTid = 0;
    bool workerBusy = false;
    qint64 lastCancelLatencyNs = -1;
    quint64 walksStarted = 0;
    QCache<QByteArray, CacheEntry> cache{ExplorerFolderSize::kCacheEntries};
    QByteArray mountInfoForTests;
};
Engine& engine() {
    static Engine* e = new Engine;   // never destroyed: a parked or stuck worker may still hold its lock at exit
    return *e;
}
constexpr int kMaxStuckWorkers = 4;
constexpr qint64 kStuckAfterNs = 1000LL * 1000 * 1000;   // a cancelled walk that has not returned after 1 s is blocked in the kernel

void lowerOwnPriority() { explorerLowerThreadPriority(19, ExplorerIoClass::Idle); }

void runJob(Job* job) {
    Engine& e = engine();
    // revalidation of a cached total: the folder itself unchanged and the total young enough -> no walk
    const int fd = ::open(job->path.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
    struct stat st {};
    if(fd < 0 || ::fstat(fd, &st) != 0) {
        if(fd >= 0) ::close(fd);
        job->kind.store(ExplorerFolderSizeStatus::NotComputed);
        return;
    }
    ::close(fd);
    const qint64 mtimeNs = qint64(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec, ctimeNs = qint64(st.st_ctim.tv_sec) * 1000000000LL + st.st_ctim.tv_nsec;
    if(job->haveCached && job->cached.mtimeNs == mtimeNs && job->cached.ctimeNs == ctimeNs && job->cached.dev == st.st_dev && job->cached.ino == st.st_ino
       && monotonicNs() - job->cached.doneAtNs < qint64(ExplorerFolderSize::kTrustMs) * 1000000LL) {
        job->progress.bytes = job->cached.bytes;
        job->progress.files = job->cached.files;
        job->progress.folders = job->cached.folders;
        job->kind.store(ExplorerFolderSizeStatus::Done);
        return;
    }
    {
        QMutexLocker lock(&e.mutex);
        ++e.walksStarted;
    }
    job->walkStarted.store(true);
    const ExplorerFolderSizeOutcome out = explorerFolderSizeWalk(job->path, job->progress);
    switch(out) {
    case ExplorerFolderSizeOutcome::Complete: {
        auto* entry = new CacheEntry;
        entry->bytes = job->progress.bytes;
        entry->files = job->progress.files;
        entry->folders = job->progress.folders;
        entry->mtimeNs = mtimeNs;
        entry->ctimeNs = ctimeNs;
        entry->dev = st.st_dev;
        entry->ino = st.st_ino;
        entry->doneAtNs = monotonicNs();
        QMutexLocker lock(&e.mutex);
        e.cache.insert(job->path, entry);
        job->kind.store(ExplorerFolderSizeStatus::Done);
        break;
    }
    case ExplorerFolderSizeOutcome::Cancelled: {
        const qint64 at = job->cancelAtNs.load();
        QMutexLocker lock(&e.mutex);
        if(at > 0) e.lastCancelLatencyNs = monotonicNs() - at;
        job->kind.store(ExplorerFolderSizeStatus::None);
        break;
    }
    default:
        job->kind.store(ExplorerFolderSizeStatus::NotComputed);
        break;
    }
}

void* workerMain(void* arg) {
    const int generation = int(reinterpret_cast<quintptr>(arg));
    lowerOwnPriority();
    Engine& e = engine();
    QMutexLocker lock(&e.mutex);
    if(generation == e.generation) e.workerTid = long(::syscall(SYS_gettid));
    for(;;) {
        while(!e.pending && generation == e.generation) e.wake.wait(&e.mutex);   // parked: no timeout, no wakeup
        if(generation != e.generation) break;
        std::shared_ptr<Job> job = std::move(e.pending);
        e.pending.reset();
        e.running = job;
        e.workerBusy = true;
        lock.unlock();
        if(!job->progress.cancel.load()) runJob(job.get());
        else job->kind.store(ExplorerFolderSizeStatus::None);
        lock.relock();
        if(generation != e.generation) break;   // replaced while blocked: the new worker owns the queue
        if(e.running == job) e.running.reset();
        e.workerBusy = false;
    }
    // only a replaced worker gets here (request() has already stopped counting it)
    return nullptr;
}

bool startWorker(Engine& e) {   // under the lock
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&attr, 256 * 1024);
    pthread_t th;
    const bool ok = pthread_create(&th, &attr, workerMain, reinterpret_cast<void*>(quintptr(e.generation))) == 0;
    pthread_attr_destroy(&attr);
    if(ok) { ++e.threads; ++e.threadsStarted; }
    return ok;
}

void cancelJob(const std::shared_ptr<Job>& job) {
    if(!job || job->progress.cancel.load()) return;
    job->cancelAtNs.store(monotonicNs());
    job->progress.cancel.store(true);
}

QByteArray mountInfoText(Engine& e) {
    if(!e.mountInfoForTests.isEmpty()) return e.mountInfoForTests;
    QFile f(QStringLiteral("/proc/self/mountinfo"));   // kernel memory: reading it never waits on a mount
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
}

namespace ExplorerFolderSize {

quint64 request(const QByteArray& localPath) {
    Engine& e = engine();
    QMutexLocker lock(&e.mutex);
    auto job = std::make_shared<Job>();
    job->ticket = e.nextTicket++;
    job->path = localPath;
    cancelJob(e.running);
    cancelJob(e.pending);
    e.pending.reset();
    e.latest = job;
    // remote/pseudo by the mount table first (no system call on the folder; the worker checks again with fstatfs)
    if(localPath.isEmpty() || !localPath.startsWith('/') || explorerFsKindOfPath(localPath, mountInfoText(e)) != ExplorerFsKind::Local) {
        job->kind.store(ExplorerFolderSizeStatus::NotComputed);
        return job->ticket;
    }
    if(const CacheEntry* c = e.cache.object(localPath)) {
        job->haveCached = true;
        job->cached = *c;
    }
    e.pending = job;
    // the worker is blocked in the kernel on a cancelled walk (a mount that stopped answering): leave it there, start another one
    if(e.running && e.running->progress.cancel.load() && monotonicNs() - e.running->cancelAtNs.load() > kStuckAfterNs && e.stuckLeft < kMaxStuckWorkers) {
        ++e.generation;
        ++e.stuckLeft;
        --e.threads;   // the old one no longer counts; it leaves when its system call returns
        e.running.reset();
        e.workerBusy = false;
    }
    if(e.threads <= 0) {
        e.threads = 0;
        if(!startWorker(e)) { e.pending.reset(); job->kind.store(ExplorerFolderSizeStatus::NotComputed); return job->ticket; }
    }
    e.wake.wakeAll();
    return job->ticket;
}

ExplorerFolderSizeStatus status(quint64 ticket) {
    Engine& e = engine();
    std::shared_ptr<Job> job;
    {
        QMutexLocker lock(&e.mutex);
        if(e.latest && e.latest->ticket == ticket) job = e.latest;
    }
    ExplorerFolderSizeStatus s;
    if(!job) return s;
    s.kind = ExplorerFolderSizeStatus::Kind(job->kind.load());
    s.bytes = job->progress.bytes.load(std::memory_order_relaxed);
    s.files = job->progress.files.load(std::memory_order_relaxed);
    s.folders = job->progress.folders.load(std::memory_order_relaxed);
    s.walking = job->walkStarted.load();
    s.haveCached = job->haveCached;
    s.cachedBytes = job->cached.bytes;
    return s;
}

void cancel(quint64 ticket) {
    Engine& e = engine();
    QMutexLocker lock(&e.mutex);
    if(!e.latest || e.latest->ticket != ticket) return;
    cancelJob(e.latest);
    if(e.pending == e.latest) e.pending.reset();
    if(e.latest->kind.load() == ExplorerFolderSizeStatus::Walking) e.latest->kind.store(ExplorerFolderSizeStatus::None);
}

#ifdef EXPLORER_TEST_HOOKS
bool workerIdleForTests() {
    Engine& e = engine();
    QMutexLocker lock(&e.mutex);
    return !e.workerBusy && !e.pending;
}
int threadsStartedForTests() {
    Engine& e = engine();
    QMutexLocker lock(&e.mutex);
    return e.threadsStarted;
}
long workerTidForTests() {
    Engine& e = engine();
    QMutexLocker lock(&e.mutex);
    return e.workerTid;
}
void clearCacheForTests() {
    Engine& e = engine();
    QMutexLocker lock(&e.mutex);
    e.cache.clear();
}
qint64 lastCancelLatencyNsForTests() {
    Engine& e = engine();
    QMutexLocker lock(&e.mutex);
    return e.lastCancelLatencyNs;
}
quint64 walksStartedForTests() {
    Engine& e = engine();
    QMutexLocker lock(&e.mutex);
    return e.walksStarted;
}
void setMountInfoForTests(const QByteArray& text) {
    Engine& e = engine();
    QMutexLocker lock(&e.mutex);
    e.mountInfoForTests = text;
}
void setBatchDelayUsForTests(int us) { g_batchDelayUs.store(us); }
#endif

} // namespace ExplorerFolderSize
} // namespace PCManFM
