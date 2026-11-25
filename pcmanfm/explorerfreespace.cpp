// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfreespace.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QPointer>
#include <QRunnable>
#include <QStorageInfo>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

#include <gio/gio.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace PCManFM {

namespace {
std::mutex& overrideMutex() { static std::mutex m; return m; }
std::function<ExplorerFreeSpace::Info(const QString&)>& overrideFn() { static std::function<ExplorerFreeSpace::Info(const QString&)> fn; return fn; }

QThreadPool* pool() {
    // Own single-thread pool: a hung query occupies one thread and cannot starve the shared global pool; kept for the process lifetime.
    static QThreadPool* p = [] { auto* q = new QThreadPool; q->setMaxThreadCount(1); q->setExpiryTimeout(5000); return q; }();
    return p;
}

qint64 nowMs() {
    static QElapsedTimer clock = [] { QElapsedTimer t; t.start(); return t; }();
    return clock.elapsed();
}

class Job final : public QRunnable {
public:
    Job(QPointer<ExplorerFreeSpace> owner, int generation, QString where) : owner_(std::move(owner)), generation_(generation), where_(std::move(where)) { setAutoDelete(true); }
    void run() override {
        ExplorerFreeSpace::Info info;
        std::function<ExplorerFreeSpace::Info(const QString&)> hook;
        { std::lock_guard<std::mutex> lock(overrideMutex()); hook = overrideFn(); }
        info = hook ? hook(where_) : ExplorerFreeSpace::query(where_);
        QPointer<ExplorerFreeSpace> owner = owner_;
        const int generation = generation_;
        // Delivered through the application object (always alive while the loop runs), checked for the owner on the GUI thread: posting
        // straight to a window that is being destroyed would race its destructor.
        if(QCoreApplication* app = QCoreApplication::instance()) {
            QMetaObject::invokeMethod(app, [owner, generation, info] { if(owner) owner->deliver(generation, info); }, Qt::QueuedConnection);
        }
    }
private:
    QPointer<ExplorerFreeSpace> owner_;
    int generation_;
    QString where_;
};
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
    GFile* file = g_file_new_for_uri(where.toUtf8().constData());
    GCancellable* cancel = g_cancellable_new();
    std::mutex m;
    std::condition_variable cv;
    bool done = false;
    std::thread watchdog([&] {
        std::unique_lock<std::mutex> lock(m);
        if(!cv.wait_for(lock, std::chrono::seconds(5), [&] { return done; })) g_cancellable_cancel(cancel);
    });
    GError* err = nullptr;
    GFileInfo* info = g_file_query_filesystem_info(file, G_FILE_ATTRIBUTE_FILESYSTEM_SIZE "," G_FILE_ATTRIBUTE_FILESYSTEM_FREE, cancel, &err);
    { std::lock_guard<std::mutex> lock(m); done = true; }
    cv.notify_all();
    watchdog.join();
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
    g_object_unref(cancel);
    g_object_unref(file);
    return out;
}

void ExplorerFreeSpace::setQueryOverride(std::function<Info(const QString&)> fn) {
    std::lock_guard<std::mutex> lock(overrideMutex());
    overrideFn() = std::move(fn);
}

ExplorerFreeSpace::ExplorerFreeSpace(QObject* parent) : QObject(parent) {
    qRegisterMetaType<PCManFM::ExplorerFreeSpace::Info>();
    debounce_ = new QTimer(this);
    debounce_->setSingleShot(true);
    connect(debounce_, &QTimer::timeout, this, &ExplorerFreeSpace::start);
    periodic_ = new QTimer(this);
    connect(periodic_, &QTimer::timeout, this, &ExplorerFreeSpace::refresh);
}

ExplorerFreeSpace::~ExplorerFreeSpace() = default;

void ExplorerFreeSpace::setLocation(const QString& where) {
    if(where == location_) return;
    location_ = where;
    ++generation_;                       // a pending/slow answer for the old place is now stale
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
        ++generation_;
        if(info_.valid) { info_ = Info(); Q_EMIT changed(info_); }
    }
}

void ExplorerFreeSpace::start() {
    if(!active_ || isVirtualLocation(location_)) return;
    lastStartMs_ = nowMs();
    pool()->start(new Job(QPointer<ExplorerFreeSpace>(this), generation_, location_));
}

void ExplorerFreeSpace::deliver(int generation, const Info& info) {
    if(generation != generation_ || !active_) return;   // stale: the folder changed (or the option was turned off) while it ran
    if(info == info_) return;
    info_ = info;
    Q_EMIT changed(info_);
}

}   // namespace PCManFM
