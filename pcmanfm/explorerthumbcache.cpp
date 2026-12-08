// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerthumbcache.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QList>
#include <QPointer>

#include <glib.h>
#include <libfm-qt6/core/thumbnailjob.h>

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cerrno>
#include <memory>
#include <mutex>

namespace PCManFM {
namespace ExplorerThumbCache {

namespace {

#ifdef EXPLORER_TEST_HOOKS
std::mutex& hookMutex() {
    static std::mutex m;
    return m;
}
std::function<void(const QString&, const QString&)>& beforeUnlinkHook() {
    static std::function<void(const QString&, const QString&)> h;
    return h;
}
std::function<void()>& afterRootOpenHook() {
    static std::function<void()> h;
    return h;
}
#endif

// <32 lower-case hex digits>.png : the name of a freedesktop thumbnail (the md5 of the URI)
bool isThumbnailName(const char* name) {
    int n = 0;
    for(; n < 32; ++n) {
        const char c = name[n];
        if(!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
            return false;
        }
    }
    return name[32] == '.' && name[33] == 'p' && name[34] == 'n' && name[35] == 'g' && name[36] == '\0';
}

// Opens `name` below `parentFd` as a real folder of the root's filesystem: -1 when it is absent, a link, not a folder or on another filesystem.
int openSubdir(int parentFd, const char* name, dev_t rootDev, int* ignored) {
    const int fd = openat(parentFd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if(fd < 0) {
        if(errno == ELOOP || errno == ENOTDIR) {   // a link (or a file) where a folder should be: not followed, not touched
            ++*ignored;
        }
        return -1;
    }
    struct stat st;
    if(fstat(fd, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_dev != rootDev) {
        close(fd);
        ++*ignored;
        return -1;
    }
    return fd;
}

// Removes the thumbnails of the folder `fd` (taken over: closed here); `label` names it for the hook.
void purgeFolder(int fd, const QString& label, dev_t rootDev, Result& r) {
#ifndef EXPLORER_TEST_HOOKS
    Q_UNUSED(label)
#endif
    DIR* dir = fdopendir(fd);
    if(!dir) {
        close(fd);
        return;
    }
    QList<QByteArray> names;
    while(const dirent* e = readdir(dir)) {
        if(e->d_name[0] == '.' && (e->d_name[1] == '\0' || (e->d_name[1] == '.' && e->d_name[2] == '\0'))) {
            continue;
        }
        names.append(QByteArray(e->d_name));
    }
    const int dfd = dirfd(dir);
    for(const QByteArray& name : std::as_const(names)) {
        if(!isThumbnailName(name.constData())) {
            ++r.ignored;
            continue;
        }
        struct stat st;
        if(fstatat(dfd, name.constData(), &st, AT_SYMLINK_NOFOLLOW) != 0) {
            continue;   // gone meanwhile
        }
        if(!S_ISREG(st.st_mode) || st.st_dev != rootDev) {   // link, folder, fifo, socket, device, a file mounted over the name
            ++r.ignored;
            continue;
        }
#ifdef EXPLORER_TEST_HOOKS
        std::function<void(const QString&, const QString&)> hook;
        {
            std::lock_guard<std::mutex> lock(hookMutex());
            hook = beforeUnlinkHook();
        }
        if(hook) {
            hook(label, QString::fromLocal8Bit(name));
        }
#endif
        // unlinkat() removes the NAME (never the target of a link that took its place meanwhile; a folder that took its place gives EISDIR)
        if(unlinkat(dfd, name.constData(), 0) == 0) {
            ++r.deleted;
        }
        else if(errno != ENOENT) {
            ++r.errors;
        }
    }
    closedir(dir);
}

struct AsyncJob {
    QString root;
    QPointer<QObject> context;
    std::function<void(const Result&)> done;
    QThreadPool* pool = nullptr;
};

void post(const std::shared_ptr<AsyncJob>& job, const Result& result) {
    QCoreApplication* app = QCoreApplication::instance();
    if(!app) {
        return;
    }
    QMetaObject::invokeMethod(app, [job, result] {
        if(job->context && job->done) {
            job->done(result);
        }
    }, Qt::QueuedConnection);
}

void* workerMain(void* arg) {
    std::unique_ptr<std::shared_ptr<AsyncJob>> holder(static_cast<std::shared_ptr<AsyncJob>*>(arg));
    const std::shared_ptr<AsyncJob> job = *holder;
    (void)setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 10);
    // a thumbnail job that already passed the "cache on" test of the library may still write its file: give it a moment (bounded)
    if(job->pool) {
        job->pool->waitForDone(1500);
    }
    post(job, purge(job->root));
    return nullptr;
}

} // namespace

QString defaultRoot() {
    return QString::fromUtf8(g_get_user_cache_dir()) + QStringLiteral("/thumbnails");
}

Result purge(const QString& root) {
    Result r;
    const QByteArray path = QFile::encodeName(root);
    const QByteArray leaf("/thumbnails");
    if(path.isEmpty() || path.at(0) != '/' || !path.endsWith(leaf) || path.size() == leaf.size()) {
        r.refused = true;
        r.error = QStringLiteral("not an absolute path ending in /thumbnails: ") + root;
        return r;
    }
    const int rootFd = open(path.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if(rootFd < 0) {
        if(errno == ENOENT) {
            return r;   // no cache, nothing to delete
        }
        r.refused = true;
        r.error = QStringLiteral("the thumbnails folder is a symbolic link or cannot be opened (") + QString::fromLocal8Bit(strerror(errno)) + QLatin1Char(')');
        return r;
    }
    struct stat rs;
    if(fstat(rootFd, &rs) != 0 || !S_ISDIR(rs.st_mode) || rs.st_uid != geteuid()) {
        close(rootFd);
        r.refused = true;
        r.error = QStringLiteral("the thumbnails folder is not a folder of this user");
        return r;
    }
#ifdef EXPLORER_TEST_HOOKS
    {
        std::function<void()> hook;
        {
            std::lock_guard<std::mutex> lock(hookMutex());
            hook = afterRootOpenHook();
        }
        if(hook) {
            hook();
        }
    }
#endif
    static const char* const sizeFolders[] = {"normal", "large", "x-large", "xx-large"};
    for(const char* name : sizeFolders) {
        const int fd = openSubdir(rootFd, name, rs.st_dev, &r.ignored);
        if(fd >= 0) {
            purgeFolder(fd, QString::fromLatin1(name), rs.st_dev, r);
        }
    }
    // the failure markers of THIS application only: fail/explorerqt (the folders of other programs next to it are never opened)
    const int failFd = openSubdir(rootFd, "fail", rs.st_dev, &r.ignored);
    if(failFd >= 0) {
        const int ownFd = openSubdir(failFd, "explorerqt", rs.st_dev, &r.ignored);
        if(ownFd >= 0) {
            purgeFolder(ownFd, QStringLiteral("fail/explorerqt"), rs.st_dev, r);
        }
        close(failFd);
    }
    close(rootFd);
    return r;
}

void purgeAsync(const QString& root, QObject* context, std::function<void(const Result&)> done) {
    auto job = std::make_shared<AsyncJob>();
    job->root = root;
    job->context = context;
    job->done = std::move(done);
    job->pool = Fm::ThumbnailJob::threadPool();   // fetched here: the lazy creation is not thread safe
    auto* holder = new std::shared_ptr<AsyncJob>(job);
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_t tid;
    const int rc = pthread_create(&tid, &attr, &workerMain, holder);
    pthread_attr_destroy(&attr);
    if(rc != 0) {
        // (std::thread would throw here and this library is built without exceptions) the purge is short: do it here
        delete holder;
        Result r = purge(root);
        r.threaded = false;
        post(job, r);
    }
}

#ifdef EXPLORER_TEST_HOOKS
void setBeforeUnlinkHookForTests(std::function<void(const QString&, const QString&)> hook) {
    std::lock_guard<std::mutex> lock(hookMutex());
    beforeUnlinkHook() = std::move(hook);
}
void setAfterRootOpenHookForTests(std::function<void()> hook) {
    std::lock_guard<std::mutex> lock(hookMutex());
    afterRootOpenHook() = std::move(hook);
}
#endif

} // namespace ExplorerThumbCache
} // namespace PCManFM
