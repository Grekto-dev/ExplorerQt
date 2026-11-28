// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "startupguard.h"
#include <QDeadlineTimer>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QWaitCondition>
#include <memory>
#include <pthread.h>
#include <sys/stat.h>
#include <vector>

namespace PCManFM {
namespace StartupGuard {

namespace {
QMutex g_hookMutex;
std::function<void(const QByteArray&)> g_statHook;

// Everything a worker touches; the workers keep a shared_ptr, so the caller may return (and the answer of a late worker be dropped).
struct Shared {
    QMutex mutex;
    QWaitCondition changed;
    std::vector<char> done;
    int pending = 0;
};

struct Job {
    std::shared_ptr<Shared> shared;
    int index;
    QByteArray path;
    std::function<void(const QByteArray&)> hook;
};
}  // namespace

void setStatHookForTesting(std::function<void(const QByteArray&)> hook) {
    QMutexLocker lock(&g_hookMutex);
    g_statHook = std::move(hook);
}

QStringList unresponsiveNativePaths(const QStringList& paths, int budgetMs) {
    if(paths.isEmpty()) {
        return {};
    }
    std::function<void(const QByteArray&)> hook;
    {
        QMutexLocker lock(&g_hookMutex);
        hook = g_statHook;
    }
    auto shared = std::make_shared<Shared>();
    shared->done.assign(size_t(paths.size()), 0);
    shared->pending = int(paths.size());
    for(int i = 0; i < paths.size(); ++i) {
        auto* job = new Job{shared, i, QFile::encodeName(paths[i]), hook};
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        pthread_t thread;
        const int rc = pthread_create(&thread, &attr, [](void* arg) -> void* {
            std::unique_ptr<Job> job(static_cast<Job*>(arg));
            if(job->hook) {
                job->hook(job->path);
            }
            else {
                struct stat st;
                (void)::stat(job->path.constData(), &st);   // any answer (even ENOENT) is an answer
            }
            QMutexLocker lock(&job->shared->mutex);
            job->shared->done[size_t(job->index)] = 1;
            --job->shared->pending;
            job->shared->changed.wakeAll();
            return nullptr;
        }, job);
        pthread_attr_destroy(&attr);
        if(rc != 0) {   // no thread to ask with: do not call the path dead
            delete job;
            QMutexLocker lock(&shared->mutex);
            shared->done[size_t(i)] = 1;
            --shared->pending;
        }
    }
    QDeadlineTimer deadline(budgetMs);
    QStringList silent;
    QMutexLocker lock(&shared->mutex);
    while(shared->pending > 0 && !deadline.hasExpired()) {
        shared->changed.wait(&shared->mutex, deadline);
    }
    for(int i = 0; i < paths.size(); ++i) {
        if(!shared->done[size_t(i)]) {
            silent.push_back(paths[i]);
        }
    }
    return silent;
}

}  // namespace StartupGuard
}  // namespace PCManFM
