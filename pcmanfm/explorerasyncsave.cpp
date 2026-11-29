// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerasyncsave.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QSettings>
#include <QThread>
#include <atomic>
#include <pthread.h>

namespace PCManFM {
namespace ExplorerAsyncSave {

namespace {
bool g_enabled = false;
std::atomic<int> g_delayMs{0};
std::atomic<int> g_done{0};
std::atomic<unsigned long> g_threadId{0};

// Lives in the writer thread: queued calls to it run there, one after another.
class Runner : public QObject {
public:
    void execute(const std::function<void()>& job) {
        g_threadId = static_cast<unsigned long>(pthread_self());
        if(const int d = g_delayMs.load()) QThread::msleep(static_cast<unsigned long>(d));
        job();
        ++g_done;
    }
};

QThread* g_thread = nullptr;
Runner* g_runner = nullptr;

bool ensureThread() {
    if(g_thread) return true;
    g_thread = new QThread();
    g_thread->setObjectName(QStringLiteral("explorerSettingsWriter"));
    g_runner = new Runner();
    g_runner->moveToThread(g_thread);
    g_thread->start();
    return true;
}
}  // namespace

void setEnabled(bool enabled) {
    if(!enabled && g_enabled) waitIdle();
    g_enabled = enabled;
}
bool enabled() { return g_enabled; }

bool run(std::function<void()> job) {
    if(!g_enabled || !QCoreApplication::instance()) { job(); return false; }
    ensureThread();
    QMetaObject::invokeMethod(g_runner, [job = std::move(job)] { g_runner->execute(job); }, Qt::QueuedConnection);
    return true;
}

void adoptSettings(QSettings* settings) {
    if(!settings) return;
    if(!g_enabled || !QCoreApplication::instance()) { settings->sync(); delete settings; return; }
    ensureThread();
    // The object travels with its pending events (QSettings posts an UpdateRequest when a value is set), so nothing of it is touched by the
    // GUI thread any more; the writer syncs and deletes it.
    settings->moveToThread(g_thread);
    QMetaObject::invokeMethod(settings, [settings] {
        g_threadId = static_cast<unsigned long>(pthread_self());
        if(const int d = g_delayMs.load()) QThread::msleep(static_cast<unsigned long>(d));
        settings->sync();
        delete settings;
        ++g_done;
    }, Qt::QueuedConnection);
}

void waitIdle() {
    if(!g_thread || !g_runner || !g_thread->isRunning()) return;
    if(QThread::currentThread() == g_thread) return;
    // a blocking call to the runner returns after every call queued before it (events of the writer thread run in order)
    QMetaObject::invokeMethod(g_runner, [] {}, Qt::BlockingQueuedConnection);
}

void shutdown() {
    waitIdle();
    if(g_thread) {
        g_thread->quit();
        g_thread->wait();
        delete g_runner;
        delete g_thread;
        g_runner = nullptr;
        g_thread = nullptr;
    }
}

void setJobDelayForTests(int ms) { g_delayMs = ms; }
int jobsDoneForTests() { return g_done.load(); }
unsigned long writerThreadIdForTests() { return g_threadId.load(); }

}  // namespace ExplorerAsyncSave
}  // namespace PCManFM
