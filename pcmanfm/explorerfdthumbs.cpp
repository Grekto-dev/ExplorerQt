// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfdthumbs.h"

#include <libfm-qt6/core/thumbnailjob.h>

#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <QThreadPool>

#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <unordered_set>

namespace {

#ifdef EXPLORER_TEST_HOOKS
std::atomic<int> g_delayMs{0};
std::atomic<int> g_niceLowered{0}, g_niceValue{0};
QMutex g_logMutex;
QStringList g_startedNames, g_readNames;
#endif

void lowerPriorityOfThisWorker() {
    (void)setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 10);
#ifdef EXPLORER_TEST_HOOKS
    g_niceValue = getpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)));
    ++g_niceLowered;
#endif
}

// The reader of the main window's thumbnails (cache folder, picture, external thumbnailer), one file per job: a job is the unit that can be withdrawn.
class FdThumbJob final : public Fm::ThumbnailJob {
public:
    FdThumbJob(Fm::FileInfoList files, int size): Fm::ThumbnailJob(files, size, false) {   // local files only: the dialog never lists a remote folder (explorerfdparts navigate())
#ifdef EXPLORER_TEST_HOOKS
        if(!files.empty() && files.front()) name_ = files.front()->displayName();
#endif
    }
protected:
    void exec() override {
        // The worker yields to the interface on a single core: it runs at a lower priority (nice 10 of this thread only; the GUI thread keeps its own)
        thread_local bool niced = false;
        if(!niced) { niced = true; lowerPriorityOfThisWorker(); }
#ifdef EXPLORER_TEST_HOOKS
        if(const int ms = g_delayMs.load()) QThread::msleep(ms);
#endif
        if(!isCancelled()) {   // withdrawn while it waited for a worker: nothing is read
#ifdef EXPLORER_TEST_HOOKS
            { QMutexLocker lock(&g_logMutex); g_readNames << name_; }
#endif
            Fm::ThumbnailJob::exec();
        }
    }
#ifdef EXPLORER_TEST_HOOKS
private:
    QString name_;
#endif
};

QThreadPool* pool() {
    static QThreadPool* instance = [] {
        auto* p = new QThreadPool();   // not deleted: a worker busy with a picture must never delay the end of the process
        p->setMaxThreadCount(ExplorerFdThumbs::workerCount());
        p->setExpiryTimeout(2000);     // idle workers go away
        return p;
    }();
    return instance;
}

}  // namespace

ExplorerFdThumbs::ExplorerFdThumbs(QObject* parent): QObject(parent) {}

ExplorerFdThumbs::~ExplorerFdThumbs() {
    reset();
}

int ExplorerFdThumbs::workerCount() {
    return QThread::idealThreadCount() >= 2 ? 2 : 1;
}

void ExplorerFdThumbs::setEdge(int devicePixels) {
    devicePixels = std::max(0, devicePixels);
    if(devicePixels == edge_) return;
    reset();   // pictures of another size are of no use
    edge_ = devicePixels;
}

void ExplorerFdThumbs::reset() {
    for(const Flight& f : inflight_) g_cancellable_cancel(f.cancel.get());
    cancelled_ += int(inflight_.size() + pending_.size());
    inflight_.clear();
    pending_.clear();
    cache_.clear();
    lru_.clear();
    bytes_ = 0;
}

QImage ExplorerFdThumbs::image(const Info& info) const {
    const auto it = cache_.find(info.get());
    if(it == cache_.end()) return QImage();
    lru_.splice(lru_.begin(), lru_, it->second);   // the rows being painted are the last to go
    return it->second->image;
}

void ExplorerFdThumbs::setWanted(const std::vector<Info>& rows) {
    if(edge_ <= 0) return;
    // what fits: the visible rows must always fit in the cache with room to spare
    const qint64 perRow = qint64(edge_) * edge_ * 4;
    const size_t limit = size_t(std::clamp<qint64>(kMaxBytes / 2 / std::max<qint64>(perRow, 1), 16, kMaxWanted));
    const size_t n = std::min(rows.size(), limit);
    std::unordered_set<const Fm::FileInfo*> want;
    want.reserve(n * 2);
    for(size_t i = 0; i < n; ++i) want.insert(rows[i].get());
    // 1. the rows that left the screen: queued requests are withdrawn, a running one is cancelled (its answer, if it still comes, is dropped by id)
    for(auto it = pending_.begin(); it != pending_.end();) {
        if(want.count(it->get())) { ++it; continue; }
        it = pending_.erase(it);
        ++cancelled_;
    }
    for(auto it = inflight_.begin(); it != inflight_.end();) {
        if(want.count(it->info.get())) { ++it; continue; }
        g_cancellable_cancel(it->cancel.get());
        it = inflight_.erase(it);
        ++cancelled_;
    }
    // 2. the rows that are on or next to it and have nothing yet, nearest first
    std::unordered_set<const Fm::FileInfo*> busy;
    for(const Flight& f : inflight_) busy.insert(f.info.get());
    std::deque<Info> next;
    for(size_t i = 0; i < n; ++i) {
        const Fm::FileInfo* key = rows[i].get();
        if(cache_.count(key) || busy.count(key)) continue;
        next.push_back(rows[i]);
    }
    pending_ = std::move(next);   // the order of THIS call: a request made earlier for a row farther from the screen now waits behind the nearer ones
    pump();
}

void ExplorerFdThumbs::pump() {
    while(int(inflight_.size()) < workerCount() && !pending_.empty()) {
        Info info = std::move(pending_.front());
        pending_.pop_front();
        start(info);
    }
}

void ExplorerFdThumbs::start(const Info& info) {
    Fm::FileInfoList list;
    list.push_back(info);
    auto* job = new FdThumbJob(std::move(list), edge_);
    job->setAutoDelete(true);
#ifdef EXPLORER_TEST_HOOKS
    { QMutexLocker lock(&g_logMutex); g_startedNames << info->displayName(); }
#endif
    const quint64 id = ++nextId_;
    inflight_.push_back(Flight{info, job->cancellable(), id});
    ++started_;
    connect(job, &Fm::ThumbnailJob::thumbnailLoaded, this, [this, id](const std::shared_ptr<const Fm::FileInfo>& file, int size, QImage image) {
        onLoaded(id, file, size, image);
    }, Qt::QueuedConnection);
    pool()->start(job);
}

void ExplorerFdThumbs::onLoaded(quint64 id, const Info& info, int size, const QImage& image) {
    const auto it = std::find_if(inflight_.begin(), inflight_.end(), [id](const Flight& f) { return f.id == id; });
    if(it == inflight_.end()) return;   // cancelled meanwhile: nobody is waiting for it
    inflight_.erase(it);
    if(size == edge_) {
        insert(info, image);
        if(image.isNull()) ++failed_; else ++loaded_;
        if(!image.isNull() && onReady) onReady(info);
    }
    pump();
}

void ExplorerFdThumbs::insert(const Info& info, const QImage& image) {
    if(cache_.count(info.get())) return;
    Entry e;
    e.info = info;
    e.image = image;
    e.bytes = image.isNull() ? 0 : image.sizeInBytes();
    bytes_ += e.bytes;
    lru_.push_front(std::move(e));
    cache_[info.get()] = lru_.begin();
    while(!lru_.empty() && (int(lru_.size()) > kMaxEntries || bytes_ > kMaxBytes)) {
        const Entry& last = lru_.back();
        bytes_ -= last.bytes;
        cache_.erase(last.info.get());
        lru_.pop_back();
    }
}

ExplorerFdThumbs::Stats ExplorerFdThumbs::stats() const {
    Stats s;
    s.started = started_;
    s.cancelled = cancelled_;
    s.loaded = loaded_;
    s.failed = failed_;
    s.pending = int(pending_.size());
    s.inflight = int(inflight_.size());
    s.cacheEntries = int(lru_.size());
    s.cacheBytes = bytes_;
    return s;
}

#ifdef EXPLORER_TEST_HOOKS
void ExplorerFdThumbs::setDelayForTests(int ms) { g_delayMs = ms; }
QStringList ExplorerFdThumbs::startedNamesForTests() { QMutexLocker lock(&g_logMutex); return g_startedNames; }
QStringList ExplorerFdThumbs::readNamesForTests() { QMutexLocker lock(&g_logMutex); return g_readNames; }
void ExplorerFdThumbs::resetLogsForTests() { QMutexLocker lock(&g_logMutex); g_startedNames.clear(); g_readNames.clear(); }
ExplorerFdThumbs::WorkerNice ExplorerFdThumbs::workerNiceForTests() { return WorkerNice{g_niceLowered.load(), g_niceValue.load()}; }
#endif
