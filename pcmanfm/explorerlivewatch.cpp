// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerlivewatch.h"
#include "tabpage.h"
#include <libfm-qt6/core/folder.h>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <atomic>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/statfs.h>
#include <string.h>

namespace PCManFM {

namespace {
std::atomic<int> g_firstMs{ExplorerLiveWatch::kFirstMs}, g_maxMs{ExplorerLiveWatch::kMaxMs}, g_minGapMs{ExplorerLiveWatch::kMinGapMs};
std::atomic<int> g_workers{0};                   // looks still out (a hung mount keeps its worker): never more than kMaxWorkers
constexpr int kMaxWorkers = 3;
QMutex g_hookMutex;
std::function<ExplorerLiveWatch::Probe(const QString&)> g_hook;

// File systems whose changes made by the other side do not raise inotify events on this machine.
bool remoteMagic(unsigned long type) {
    switch(type) {
    case 0x65735546:   // FUSE (sshfs, rclone, gvfs-fuse, ...)
    case 0x6969:       // NFS
    case 0x517B:       // SMB
    case 0xFF534D42:   // CIFS
    case 0xFE534D42:   // SMB2
    case 0x01021997:   // 9p
    case 0x7461636F:   // OCFS2
    case 0x47504653:   // GPFS
    case 0x013111A8:   // IBRIX
    case 0xC36400:     // Ceph
    case 0x5346414F:   // AFS
        return true;
    default:
        return false;
    }
}

// Does one of OUR inotify instances hold a watch on this directory? /proc/self/fdinfo lists them as `inotify wd:N ino:<hex> sdev:<hex> ...`. A system
// that is out of watches (or instances) lets GLib create the monitor and then never sends an event: the folder looks watched and is blind.
// Unreadable /proc counts as watched (nothing is polled on a guess).
bool hasWatchOn(quint64 ino, quint64 devMajor, quint64 devMinor) {
    const QString inoText = QString::number(ino, 16), sdevText = QString::number((devMajor << 20) | devMinor, 16);
    DIR* fds = ::opendir("/proc/self/fd");
    if(!fds) return true;
    bool sawInotify = false, found = false;
    while(dirent* e = ::readdir(fds)) {
        if(e->d_name[0] == '.') continue;
        char link[320], target[64];
        snprintf(link, sizeof link, "/proc/self/fd/%s", e->d_name);
        const ssize_t n = ::readlink(link, target, sizeof target - 1);
        if(n <= 0) continue;
        target[n] = 0;
        if(!strstr(target, "inotify")) continue;
        sawInotify = true;
        char info[320];
        snprintf(info, sizeof info, "/proc/self/fdinfo/%s", e->d_name);
        QFile f(QString::fromLatin1(info));
        if(!f.open(QIODevice::ReadOnly)) { ::closedir(fds); return true; }
        const QByteArray all = f.readAll();   // (a /proc file reports size 0: atEnd()/readLine() would stop at once)
        for(const QByteArray& line : all.split('\n')) {
            if(!line.startsWith("inotify wd:")) continue;
            const int i = line.indexOf(" ino:"), s = line.indexOf(" sdev:");
            if(i < 0 || s < 0) continue;
            if(QString::fromLatin1(line.mid(i + 5, s - i - 5)) == inoText && QString::fromLatin1(line.mid(s + 6).split(' ').value(0)).trimmed() == sdevText) { found = true; break; }
        }
        if(found) break;
    }
    ::closedir(fds);
    Q_UNUSED(sawInotify);
    return found;
}

ExplorerLiveWatch::Probe probeOf(const QString& dir) {
    ExplorerLiveWatch::Probe out;
    {
        QMutexLocker lock(&g_hookMutex);
        if(g_hook) { auto hook = g_hook; lock.unlock(); return hook(dir); }
    }
    const QByteArray path = QFile::encodeName(dir);
    struct statx sx;
    if(::statx(AT_FDCWD, path.constData(), AT_STATX_SYNC_AS_STAT, STATX_MTIME | STATX_INO, &sx) != 0) return out;   // a hung mount parks here, in a worker
    out.ok = true;
    out.watched = hasWatchOn(sx.stx_ino, sx.stx_dev_major, sx.stx_dev_minor);
    out.mtimeNs = qint64(sx.stx_mtime.tv_sec) * 1000000000LL + qint64(sx.stx_mtime.tv_nsec);
    struct statfs sf;
    if(::statfs(path.constData(), &sf) == 0) out.remote = remoteMagic(static_cast<unsigned long>(sf.f_type));
    return out;
}

struct Job {
    QPointer<ExplorerLiveWatch> owner;
    quint64 generation;
    QString dir;
};
}  // namespace

ExplorerLiveWatch::ExplorerLiveWatch(QObject* parent) : QObject(parent) {
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, [this] { look(); });
}

ExplorerLiveWatch::~ExplorerLiveWatch() = default;

void ExplorerLiveWatch::setIntervalsForTests(int firstMs, int maxMs, int minGapMs) {
    g_firstMs = firstMs > 0 ? firstMs : kFirstMs;
    g_maxMs = maxMs > 0 ? maxMs : kMaxMs;
    g_minGapMs = minGapMs >= 0 ? minGapMs : kMinGapMs;
}

void ExplorerLiveWatch::setProbeHookForTests(std::function<Probe(const QString&)> hook) {
    QMutexLocker lock(&g_hookMutex);
    g_hook = std::move(hook);
}

void ExplorerLiveWatch::setPage(TabPage* page) {
    const std::shared_ptr<Fm::Folder> folder = page ? page->folder() : nullptr;
    QString dir;
    if(folder && folder->path() && folder->path().isNative()) dir = QString::fromUtf8(folder->path().localPath().get());
    const bool same = page == page_ && folder == folder_ && dir == dir_;
    page_ = page;
    if(same) {
        // a folder that just finished loading may now tell whether it has a monitor
        if(state_ == State::None && folder_ && folder_->isLoaded()) classify();
        return;
    }
    ++generation_;           // an answer for the old folder is stale
    timer_.stop();
    folder_ = folder;
    dir_ = dir;
    state_ = State::None;
    intervalMs_ = g_firstMs;
    lastMtimeNs_ = -1;
    rechecked_ = false;
    catchUp_ = false;
    if(folder_ && !dir_.isEmpty() && folder_->isLoaded()) classify();
}

void ExplorerLiveWatch::classify() {
    if(!folder_ || dir_.isEmpty()) return;
    if(!folder_->hasFileMonitor()) {   // inotify refused (or not available): the folder never tells
        state_ = State::Blind;
        catchUp_ = true;   // the first look after this must also show what happened since the folder was listed
        arm();
        return;
    }
    // one look decides whether the monitor can see this file system's changes; a local folder ends here for good
    state_ = State::Probing;
    look();
}

void ExplorerLiveWatch::setActive(bool active) {
    if(active == active_) return;
    active_ = active;
    if(!active_) { timer_.stop(); ++generation_; inFlight_ = false; return; }
    if(state_ == State::Blind) arm();
}

void ExplorerLiveWatch::arm() {
    if(state_ != State::Blind || !active_ || inFlight_) return;
    if(!timer_.isActive()) timer_.start(intervalMs_);
}

void ExplorerLiveWatch::kick() {
    if(!active_ || (state_ != State::Blind && state_ != State::Probing)) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if(now - lastLookMs_ < g_minGapMs) return;
    timer_.stop();
    intervalMs_ = g_firstMs;
    look();
}

void ExplorerLiveWatch::look() {
    if(inFlight_ || (state_ != State::Blind && state_ != State::Probing) || dir_.isEmpty()) return;
    if(state_ == State::Blind && !active_) return;
    int workers = g_workers.load();
    do {
        if(workers >= kMaxWorkers) { arm(); return; }   // stuck mounts hold their workers: try again at the next tick
    } while(!g_workers.compare_exchange_weak(workers, workers + 1));
    inFlight_ = true;
    ++looks_;
    lastLookMs_ = QDateTime::currentMSecsSinceEpoch();
    auto* job = new Job{QPointer<ExplorerLiveWatch>(this), generation_, dir_};
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t th;
    const int rc = pthread_create(&th, &attr, [](void* arg) -> void* {
        std::unique_ptr<Job> j(static_cast<Job*>(arg));
        const Probe probe = probeOf(j->dir);
        --g_workers;
        if(QCoreApplication* app = QCoreApplication::instance())
            QMetaObject::invokeMethod(app, [j = std::move(*j), probe] { if(j.owner) j.owner->answered(j.generation, j.dir, probe); }, Qt::QueuedConnection);
        return nullptr;
    }, job);
    pthread_attr_destroy(&attr);
    if(rc != 0) {   // out of threads: nothing blocks, the next tick tries again
        delete job;
        --g_workers;
        inFlight_ = false;
        arm();
    }
}

void ExplorerLiveWatch::answered(quint64 generation, const QString& dir, const Probe& probe) {
    if(generation != generation_ || dir != dir_) return;   // the folder (or the window state) changed meanwhile
    inFlight_ = false;
    if(state_ == State::Probing) {
        if(!probe.ok || (!probe.remote && probe.watched)) { state_ = State::Local; return; }   // a local file system with its watch in place: libfm's own monitor sees everything
        if(!probe.remote && !rechecked_) {   // no watch seen yet: GLib may still be adding it; one more look before deciding it was refused
            rechecked_ = true;
            const quint64 gen = generation_;
            QTimer::singleShot(1500, this, [this, gen] { if(gen == generation_ && state_ == State::Probing) look(); });
            return;
        }
        state_ = State::Blind;
        lastMtimeNs_ = probe.mtimeNs;
        if(!probe.remote) { catchUp_ = false; if(folder_) folder_->reload(); }   // (the watch was refused: whatever happened since the listing is read now, once)
        arm();
        return;
    }
    if(state_ != State::Blind) return;
    if(probe.ok && lastMtimeNs_ >= 0 && probe.mtimeNs != lastMtimeNs_) {
        lastMtimeNs_ = probe.mtimeNs;
        intervalMs_ = g_firstMs;           // something is happening here: look again soon
        if(folder_) folder_->reload();
    } else {
        if(probe.ok && lastMtimeNs_ < 0) {
            lastMtimeNs_ = probe.mtimeNs;
            if(catchUp_) { catchUp_ = false; if(folder_) folder_->reload(); }   // monitor refused: read what happened since the listing, once
        }
        intervalMs_ = qMin(intervalMs_ * 2, int(g_maxMs));   // quiet: slower and slower
    }
    arm();
}

}  // namespace PCManFM
