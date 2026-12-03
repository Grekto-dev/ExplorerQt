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

struct Job {
    std::shared_ptr<SharedState> shared;
    int index;
    QByteArray path;
    std::function<void(const QByteArray&)> hook;
};
}  // namespace

void setStatHookForTesting(std::function<void(const QByteArray&)> hook) {
    QMutexLocker lock(&g_hookMutex);
    g_statHook = std::move(hook);
}

bool LateAnswer::answered() const {
    if(!state) {
        return true;
    }
    QMutexLocker lock(&state->mutex);
    return state->done[size_t(index)] != 0;
}

bool LateAnswer::exists() const {
    if(!state) {
        return true;
    }
    QMutexLocker lock(&state->mutex);
    return state->exists[size_t(index)] != 0;
}

QStringList unresponsiveNativePaths(const QStringList& paths, int budgetMs, std::vector<LateAnswer>* late, std::vector<char>* found) {
    if(found) {
        found->assign(size_t(paths.size()), 0);
    }
    if(paths.isEmpty()) {
        return {};
    }
    std::function<void(const QByteArray&)> hook;
    {
        QMutexLocker lock(&g_hookMutex);
        hook = g_statHook;
    }
    auto shared = std::make_shared<SharedState>();
    shared->done.assign(size_t(paths.size()), 0);
    shared->exists.assign(size_t(paths.size()), 0);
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
                job->hook(job->path);   // the test seam stands for a slow stat(): once it returns the real one tells whether the path is there
            }
            struct stat st;
            const bool found = ::stat(job->path.constData(), &st) == 0;   // any answer (even ENOENT) is an answer
            QMutexLocker lock(&job->shared->mutex);
            job->shared->exists[size_t(job->index)] = found ? 1 : 0;
            job->shared->done[size_t(job->index)] = 1;
            --job->shared->pending;
            job->shared->changed.wakeAll();
            return nullptr;
        }, job);
        pthread_attr_destroy(&attr);
        if(rc != 0) {   // no thread to ask with: do not call the path dead
            delete job;
            QMutexLocker lock(&shared->mutex);
            shared->exists[size_t(i)] = 1;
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
        if(found && shared->done[size_t(i)] && shared->exists[size_t(i)]) {
            (*found)[size_t(i)] = 1;
        }
        if(!shared->done[size_t(i)]) {
            silent.push_back(paths[i]);
            if(late) {
                late->push_back(LateAnswer{paths[i], shared, i});
            }
        }
    }
    return silent;
}

}  // namespace StartupGuard
}  // namespace PCManFM
