// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfreespace.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QPointer>
#include <QStorageInfo>
#include <QTimer>
#include <QUrl>

#include <gio/gio.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <pthread.h>
#include <mutex>

namespace PCManFM {

namespace {
// Leaked on purpose: a worker stuck in a dead mount may outlive static destruction at exit.
std::mutex& overrideMutex() { static std::mutex& m = *new std::mutex; return m; }
std::function<ExplorerFreeSpace::Info(const QString&)>& overrideFn() { static auto& fn = *new std::function<ExplorerFreeSpace::Info(const QString&)>; return fn; }

constexpr int kMaxWorkers = 8;               // threads out at once, stuck ones included: past this nothing new is started until one returns
std::atomic<int> g_workers{0};
std::atomic<bool> g_limitReported{false};    // the "limit reached" warning is logged once per episode, not at every tick
std::atomic<int> g_timeout{5000};

// The gate a worker passes to post its answer: closed when the application object starts to be destroyed (see stopDelivering()).
// Leaked on purpose, like the override: a worker may come back after static destruction.
std::mutex& deliveryMutex() { static std::mutex& m = *new std::mutex; return m; }
bool& deliveryClosed() { static bool& closed = *new bool(false); return closed; }

qint64 nowMs() {
    static QElapsedTimer clock = [] { QElapsedTimer t; t.start(); return t; }();
    return clock.elapsed();
}
}   // namespace

namespace {
std::atomic<int> g_debounce{150}, g_period{15000}, g_minInterval{2000};
}
int ExplorerFreeSpace::debounceMs() { return g_debounce; }
int ExplorerFreeSpace::periodMs() { return g_period; }
int ExplorerFreeSpace::minIntervalMs() { return g_minInterval; }
void ExplorerFreeSpace::setTimings(int debounce, int period, int minInterval) {
    g_debounce = debounce > 0 ? debounce : 150;
    g_period = period > 0 ? period : 15000;
    g_minInterval = minInterval > 0 ? minInterval : 2000;
}

void ExplorerFreeSpace::setQueryTimeout(int ms) { g_timeout = ms > 0 ? ms : 5000; }
int ExplorerFreeSpace::queryTimeoutMs() { return g_timeout; }

int ExplorerFreeSpace::workersOut() { return g_workers.load(); }

void ExplorerFreeSpace::stopDelivering() {
    std::lock_guard<std::mutex> lock(deliveryMutex());   // waits for a post that is under way: after this returns nothing new is posted
    deliveryClosed() = true;
}
void ExplorerFreeSpace::resumeDelivering() {
    std::lock_guard<std::mutex> lock(deliveryMutex());
    deliveryClosed() = false;
}

bool ExplorerFreeSpace::isVirtualLocation(const QString& where) {
    if(where.isEmpty()) return true;
    if(where.startsWith(QLatin1Char('/'))) return false;
    const int colon = where.indexOf(QLatin1Char(':'));
    if(colon <= 0) return true;
    const QString scheme = where.left(colon).toLower();
    static const QStringList virtualSchemes{QStringLiteral("computer"), QStringLiteral("trash"), QStringLiteral("search"), QStringLiteral("recent"),
                                            QStringLiteral("network"), QStringLiteral("burn"), QStringLiteral("favorites"),
                                            QStringLiteral("applications"), QStringLiteral("menu"), QStringLiteral("starred"), QStringLiteral("admin")};
    if(virtualSchemes.contains(scheme) || scheme.startsWith(QLatin1String("x-"))) return true;   // "x-…" schemes are desktop-private virtual places
    return false;   // file:, sftp:, smb:, mtp:... have a real filesystem behind them: GIO is asked (and may answer "no capacity")
}

ExplorerFreeSpace::Info ExplorerFreeSpace::query(const QString& where) {
    Info out;
    if(isVirtualLocation(where)) return out;
    QString local = where;
    if(where.startsWith(QLatin1String("file:"))) local = QUrl(where).toLocalFile();
    if(local.startsWith(QLatin1Char('/'))) {
        const QStorageInfo storage(local);
        if(!storage.isValid() || !storage.isReady()) return out;
        const qint64 total = storage.bytesTotal();
        const qint64 avail = storage.bytesAvailable();
        if(total <= 0 || avail < 0) return out;   // /proc, /sys, some FUSE: no capacity -> omit
        out.valid = true;
        out.totalBytes = qulonglong(total);
        out.freeBytes = qMin(qulonglong(avail), out.totalBytes);
        return out;
    }
    // Remote location: GIO, bounded by a watchdog that cancels the call after 5 s so a dead server cannot park the worker for good.
    // The watchdog is a detached pthread (not std::thread: this library is built without exceptions, and std::thread reports a failure to start by
    // throwing, i.e. aborting the whole application, exactly when the per-user process limit is hit). If it cannot be started the call is NOT made
    // unguarded (a dead server would hold this worker for good): the place simply answers "no capacity" and the next tick tries again.
    struct Watch {
        std::mutex m;
        std::condition_variable cv;
        bool done = false;
        GCancellable* cancel = g_cancellable_new();
        ~Watch() { g_object_unref(cancel); }
    };
    const auto watch = std::make_shared<Watch>();
    auto* handed = new std::shared_ptr<Watch>(watch);       // the thread's own reference: the watchdog may outlive this call by a moment
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t thread;
    const int rc = pthread_create(&thread, &attr, [](void* arg) -> void* {
        std::unique_ptr<std::shared_ptr<Watch>> mine(static_cast<std::shared_ptr<Watch>*>(arg));
        Watch& w = **mine;
        std::unique_lock<std::mutex> lock(w.m);
        if(!w.cv.wait_for(lock, std::chrono::seconds(5), [&] { return w.done; })) g_cancellable_cancel(w.cancel);
        return nullptr;
    }, handed);
    pthread_attr_destroy(&attr);
    if(rc != 0) {
        delete handed;
        qWarning("free space: could not start the watchdog thread (%s); %s gives no free space for now", strerror(rc), qUtf8Printable(where));
        return out;
    }
    GFile* file = g_file_new_for_uri(where.toUtf8().constData());
    GError* err = nullptr;
    GFileInfo* info = g_file_query_filesystem_info(file, G_FILE_ATTRIBUTE_FILESYSTEM_SIZE "," G_FILE_ATTRIBUTE_FILESYSTEM_FREE, watch->cancel, &err);
    { std::lock_guard<std::mutex> lock(watch->m); watch->done = true; }
    watch->cv.notify_all();
    if(info) {
        if(g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_FILESYSTEM_SIZE) && g_file_info_has_attribute(info, G_FILE_ATTRIBUTE_FILESYSTEM_FREE)) {
            const guint64 total = g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_FILESYSTEM_SIZE);
            const guint64 avail = g_file_info_get_attribute_uint64(info, G_FILE_ATTRIBUTE_FILESYSTEM_FREE);
            if(total > 0) {
                out.valid = true;
                out.totalBytes = total;
                out.freeBytes = qMin<guint64>(avail, total);
            }
        }
        g_object_unref(info);
    }
    if(err) g_error_free(err);
    g_object_unref(file);
    return out;
}

void ExplorerFreeSpace::setQueryOverride(std::function<Info(const QString&)> fn) {
    std::lock_guard<std::mutex> lock(overrideMutex());
    overrideFn() = std::move(fn);
}

ExplorerFreeSpace::ExplorerFreeSpace(QObject* parent) : QObject(parent) {
    static std::once_flag registered;
    std::call_once(registered, [] { qAddPostRoutine([] { ExplorerFreeSpace::stopDelivering(); }); });   // runs first thing when the application object is destroyed
    qRegisterMetaType<PCManFM::ExplorerFreeSpace::Info>();
    debounce_ = new QTimer(this);
    debounce_->setSingleShot(true);
    connect(debounce_, &QTimer::timeout, this, &ExplorerFreeSpace::start);
    periodic_ = new QTimer(this);
    connect(periodic_, &QTimer::timeout, this, &ExplorerFreeSpace::refresh);
    timeout_ = new QTimer(this);
    timeout_->setSingleShot(true);
    connect(timeout_, &QTimer::timeout, this, &ExplorerFreeSpace::onTimeout);
}

ExplorerFreeSpace::~ExplorerFreeSpace() = default;

void ExplorerFreeSpace::setLocation(const QString& where) {
    if(where == location_) return;
    location_ = where;
    ++generation_;                       // a pending/slow answer for the old place is now stale
    pending_ = false;
    timeout_->stop();
    if(info_.valid) {                    // never show the previous drive's space for the new place while the answer is on its way
        info_ = Info();
        Q_EMIT changed(info_);
    }
    if(!active_) return;
    if(isVirtualLocation(location_)) { debounce_->stop(); return; }
    lastStartMs_ = -1000000;             // a different place is asked at once (after the debounce), not held back by the rate limit
    debounce_->start(debounceMs());      // restarts on every call: only the LAST location of a quick series is queried
}

void ExplorerFreeSpace::refresh() {
    if(!active_ || isVirtualLocation(location_)) return;
    if(debounce_->isActive()) return;    // a request is already waiting
    const qint64 since = nowMs() - lastStartMs_;
    debounce_->start(since >= minIntervalMs() ? debounceMs() : int(qMax<qint64>(debounceMs(), minIntervalMs() - since)));
}

void ExplorerFreeSpace::setActive(bool active) {
    if(active == active_) return;
    active_ = active;
    if(active_) {
        periodic_->start(periodMs());
        if(!isVirtualLocation(location_)) { lastStartMs_ = -1000000; debounce_->start(debounceMs()); }
    } else {
        periodic_->stop();
        debounce_->stop();
        timeout_->stop();
        pending_ = false;
        ++generation_;
        if(info_.valid) { info_ = Info(); Q_EMIT changed(info_); }
    }
}

void ExplorerFreeSpace::start() {
    if(!active_ || isVirtualLocation(location_)) return;
    lastStartMs_ = nowMs();
    if(running_.contains(location_)) { pending_ = true; return; }     // one is still out for this very path (maybe stuck): ask again when it returns
    int workers = g_workers.load();
    do {
        if(workers >= kMaxWorkers) {   // too many stuck: try again at the next tick (and say so once: the window shows no free space meanwhile)
            if(!g_limitReported.exchange(true))
                qWarning("free space: %d queries are still out (mounts that do not answer?); the limit was reached, no new query is started until one returns", kMaxWorkers);
            return;
        }
    } while(!g_workers.compare_exchange_weak(workers, workers + 1));
    running_.insert(location_);
    timeout_->start(queryTimeoutMs());
    const QPointer<ExplorerFreeSpace> owner(this);
    const int generation = generation_;
    const QString where = location_;
    // One thread per query (a stuck mount holds only its own), detached: it hands its answer over through the application object, checked for
    // the owner on the GUI thread, because posting straight to a window that is being destroyed would race its destructor.
    auto* job = new std::function<void()>([owner, generation, where] {
        ExplorerFreeSpace::Info info;
        std::function<ExplorerFreeSpace::Info(const QString&)> hook;
        { std::lock_guard<std::mutex> lock(overrideMutex()); hook = overrideFn(); }
        info = hook ? hook(where) : ExplorerFreeSpace::query(where);
        --g_workers;
        g_limitReported = false;
        // The gate is held while posting: the application's post routine (stopDelivering) waits for a post under way and closes it, so the
        // application object is never posted to once its destruction has begun (a stuck mount can send this worker back at exit, any time).
        std::lock_guard<std::mutex> gate(deliveryMutex());
        if(!deliveryClosed()) {
            if(QCoreApplication* app = QCoreApplication::instance())
                QMetaObject::invokeMethod(app, [owner, generation, where, info] { if(owner) { owner->deliver(generation, info); owner->onQueryEnded(where); } }, Qt::QueuedConnection);
        }
    });
    // pthread_create (not std::thread: this library is built without exceptions, and std::thread reports a failure by throwing): a failure to start
    // (the per-user process limit, memory) gives back the slot taken above, otherwise the path would look "still running" and the worker count taken
    // for good.
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t thread;
    const int rc = pthread_create(&thread, &attr, [](void* arg) -> void* {
        std::unique_ptr<std::function<void()>> run(static_cast<std::function<void()>*>(arg));
        (*run)();
        return nullptr;
    }, job);
    pthread_attr_destroy(&attr);
    if(rc != 0) {
        delete job;
        --g_workers;
        running_.remove(where);
        timeout_->stop();
        qWarning("free space: could not start the query thread (%s); will try again at the next tick", strerror(rc));
    }
}

void ExplorerFreeSpace::onQueryEnded(const QString& where) {
    running_.remove(where);
    if(where == location_ && pending_ && active_) { pending_ = false; refresh(); }
}

void ExplorerFreeSpace::onTimeout() {
    if(!active_ || !running_.contains(location_)) return;
    ++generation_;                       // whatever it answers later is stale: the window shows no free space for a drive that does not answer
    if(info_.valid) { info_ = Info(); Q_EMIT changed(info_); }
}

void ExplorerFreeSpace::deliver(int generation, const Info& info) {
    if(generation != generation_ || !active_) return;   // stale: the folder changed (or the option was turned off) while it ran
    timeout_->stop();
    if(info == info_) return;
    info_ = info;
    Q_EMIT changed(info_);
}

}   // namespace PCManFM
