// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerattrjob.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <string>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

#ifndef STATX_MNT_ID
#define STATX_MNT_ID 0x00001000U
#endif

namespace PCManFM {
namespace ExplorerProps {

namespace {

QString errnoText(int err) { return QString::fromLocal8Bit(strerror(err)); }

std::atomic<int (*)(const char*, mode_t)> g_chmod{nullptr};

int chmodViaProc(const char* path, mode_t mode) {
    auto* fn = g_chmod.load();
    return fn ? fn(path, mode) : ::chmod(path, mode);
}

struct Node {
    mode_t mode = 0;
    quint64 dev = 0;
    quint64 mnt = 0;
    bool hasMnt = false;
};

// Type, mode, device and mount id of what the descriptor holds (never of a path: nothing to swap).
bool nodeOf(int fd, Node* node, int* err) {
    struct statx sx;
    if(statx(fd, "", AT_EMPTY_PATH | AT_SYMLINK_NOFOLLOW, STATX_TYPE | STATX_MODE | STATX_MNT_ID, &sx) != 0) {
        *err = errno;
        return false;
    }
    node->mode = sx.stx_mode;
    node->dev = makedev(sx.stx_dev_major, sx.stx_dev_minor);
    node->hasMnt = (sx.stx_mask & STATX_MNT_ID) != 0;
    node->mnt = node->hasMnt ? sx.stx_mnt_id : 0;
    return true;
}

bool sameMount(const Node& a, const Node& b) {
    if(a.dev != b.dev) return false;
    return !(a.hasMnt && b.hasMnt) || a.mnt == b.mnt;   // a bind mount of the same filesystem has the same device but another mount id
}

class Walker {
public:
    Walker(const AttrRequest& request, const std::atomic<bool>* cancel, const std::function<void(const AttrProgress&)>& progress) :
        req_(request), cancel_(cancel), progress_(progress) {
        clock_.start();
    }

    AttrReport run() {
        if(req_.countFirst && progress_) {
            apply_ = false;
            counting_ = true;
            walkRoots();
            counting_ = false;
            total_ = done_;
            report_ = AttrReport();   // the counting pass fills nothing in the report
            if(canceled()) { report_.canceled = true; return report_; }
        }
        apply_ = true;
        done_ = 0;
        walkRoots();
        emitProgress(true);
        return report_;
    }

private:
    bool canceled() {
        if(report_.canceled) return true;
        if(cancel_ && cancel_->load(std::memory_order_relaxed)) report_.canceled = true;
        return report_.canceled;
    }

    void walkRoots() {
        for(const QString& root : req_.roots) {
            if(canceled()) return;
            path_ = QFile::encodeName(root).toStdString();
            const int fd = open(path_.c_str(), O_PATH | O_NOFOLLOW | O_CLOEXEC);
            if(fd < 0) {
                fail(errnoText(errno));
                continue;
            }
            Node node;
            int err = 0;
            if(!nodeOf(fd, &node, &err)) {
                fail(errnoText(err));
                close(fd);
                continue;
            }
            visit(fd, node, node, 0);
            close(fd);
        }
    }

    // `item`: the failure is the entry's own (counted once in done_); false when it is a second problem of an entry already counted.
    void fail(const QString& reason, bool item = true) {
        if(item) ++done_;
        if(!apply_) return;
        ++report_.failed;
        if(report_.failures.size() < kAttrMaxListed) report_.failures.push_back({QFile::decodeName(path_.c_str()), reason});
    }

    void skip(const QString& reason) {
        if(!apply_) return;
        ++report_.notEntered;
        if(report_.skipped.size() < kAttrMaxListed) report_.skipped.push_back({QFile::decodeName(path_.c_str()), reason});
    }

    void emitProgress(bool force) {
        if(!progress_) return;
        if(!force && clock_.elapsed() < 40) return;
        clock_.restart();
        AttrProgress p;
        p.done = done_;
        p.total = total_;
        p.counting = counting_;
        p.current = QFile::decodeName(path_.c_str());
        progress_(p);
    }

    // `fd` is an O_PATH descriptor of the entry (opened without following links); `root` is the reference for the mount check.
    void visit(int fd, const Node& node, const Node& root, int depth) {
        if(canceled()) return;
        if(S_ISLNK(node.mode)) {   // links carry no permissions of their own and are never followed
            if(apply_) ++report_.links;
            return;
        }
        const bool isDir = S_ISDIR(node.mode);
        if(isDir && depth > 0) {
            if(!sameMount(node, root)) {
                skip(QCoreApplication::translate("PCManFM::ExplorerProps::AttrJob", "outro ponto de montagem (não é percorrido)"));
                return;
            }
        }
        if(isDir && req_.recursive && depth >= req_.maxDepth) {
            skip(QCoreApplication::translate("PCManFM::ExplorerProps::AttrJob", "mais de %1 níveis de profundidade (não é percorrido)").arg(req_.maxDepth));
            return;
        }
        if(apply_) change(fd, node);
        else ++done_;
        emitProgress(false);
        if(!isDir || !req_.recursive) return;
        descend(fd, root, depth);
    }

    void change(int fd, const Node& node) {
        const mode_t current = node.mode & 07777;
        const mode_t wanted = req_.readOnly ? mode_t(current & ~mode_t(0222)) : mode_t(current | S_IWUSR);
        if(wanted == current) {
            ++done_;
            ++report_.unchanged;
            return;
        }
        char proc[64];
        snprintf(proc, sizeof proc, "/proc/self/fd/%d", fd);
        // chmod() on the descriptor's /proc entry acts on the inode the descriptor holds (fchmod() refuses O_PATH descriptors).
        if(chmodViaProc(proc, wanted) != 0) {
            const int err = errno;
            if(err == ENOENT && access("/proc/self/fd", F_OK) != 0)
                fail(QCoreApplication::translate("PCManFM::ExplorerProps::AttrJob", "o /proc não está montado (ele é necessário para alterar o arquivo sem seguir links simbólicos)"));
            else
                fail(errnoText(err));
            return;
        }
        // Some filesystems (vfat, ntfs, a few FUSE mounts) accept chmod and keep a fixed mode: read it back before saying it worked.
        Node after;
        int err = 0;
        if(nodeOf(fd, &after, &err)) {
            const bool ok = req_.readOnly ? (after.mode & 0222) == 0 : (after.mode & S_IWUSR) != 0;
            if(!ok) {
                fail(QCoreApplication::translate("PCManFM::ExplorerProps::AttrJob", "o sistema de arquivos aceitou a mudança mas não a aplicou (comum em vfat, ntfs e alguns sistemas FUSE)"));
                return;
            }
        }
        ++done_;
        ++report_.changed;
    }

    void descend(int fd, const Node& root, int depth) {
        // Reopening the O_PATH descriptor through /proc yields the SAME inode, not whatever the name points to now.
        char proc[64];
        snprintf(proc, sizeof proc, "/proc/self/fd/%d", fd);
        const int dfd = open(proc, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
        if(dfd < 0) {
            fail(QCoreApplication::translate("PCManFM::ExplorerProps::AttrJob", "não foi possível abrir a pasta: %1").arg(errnoText(errno)), false);
            return;
        }
        DIR* dir = fdopendir(dfd);
        if(!dir) {
            const int err = errno;
            close(dfd);
            fail(QCoreApplication::translate("PCManFM::ExplorerProps::AttrJob", "não foi possível ler a pasta: %1").arg(errnoText(err)), false);
            return;
        }
        const size_t base = path_.size();
        if(path_.empty() || path_.back() != '/') path_.push_back('/');
        const size_t prefix = path_.size();
        errno = 0;
        while(struct dirent* entry = readdir(dir)) {
            if(canceled()) break;
            const char* name = entry->d_name;
            if(name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0))) continue;
            path_.resize(prefix);
            path_ += name;
            const int child = openat(dirfd(dir), name, O_PATH | O_NOFOLLOW | O_CLOEXEC);
            if(child < 0) {
                fail(errnoText(errno));
            } else {
                Node node;
                int err = 0;
                if(nodeOf(child, &node, &err)) visit(child, node, root, depth + 1);
                else fail(errnoText(err));
                close(child);
            }
            errno = 0;
        }
        if(errno != 0 && !canceled()) {
            path_.resize(base);
            fail(QCoreApplication::translate("PCManFM::ExplorerProps::AttrJob", "não foi possível ler a pasta: %1").arg(errnoText(errno)), false);
        }
        closedir(dir);
        path_.resize(base);
    }

    const AttrRequest& req_;
    const std::atomic<bool>* cancel_;
    const std::function<void(const AttrProgress&)>& progress_;
    AttrReport report_;
    std::string path_;
    qulonglong done_ = 0, total_ = 0;
    bool apply_ = false, counting_ = false;
    QElapsedTimer clock_;
};

}   // namespace

AttrReport applyReadOnly(const AttrRequest& request, const std::atomic<bool>* cancel, const std::function<void(const AttrProgress&)>& progress) {
    Walker walker(request, cancel, progress);
    return walker.run();
}

bool chmodNoFollow(const QString& path, mode_t newMode, QString* error) {
    const auto fail = [&](const QString& why) {
        if(error) *error = QStringLiteral("%1: %2").arg(path, why);
        return false;
    };
    const QByteArray raw = QFile::encodeName(path);
    const int fd = open(raw.constData(), O_PATH | O_NOFOLLOW | O_CLOEXEC);
    if(fd < 0) return fail(errnoText(errno));
    Node node;
    int err = 0;
    if(!nodeOf(fd, &node, &err)) {
        close(fd);
        return fail(errnoText(err));
    }
    if(S_ISLNK(node.mode)) {   // never chmod through a symlink
        close(fd);
        return fail(QCoreApplication::translate("PCManFM::ExplorerProps::AttrJob", "não é possível alterar permissões (link simbólico)"));
    }
    char proc[64];
    snprintf(proc, sizeof proc, "/proc/self/fd/%d", fd);
    const int rc = chmodViaProc(proc, newMode & 07777);
    const int chmodErr = errno;
    close(fd);
    if(rc != 0) return fail(errnoText(chmodErr));
    return true;
}

void setAttrChmodForTest(int (*fn)(const char*, mode_t)) { g_chmod.store(fn); }

AttributeJob::AttributeJob(AttrRequest request, QObject* parent) : QThread(parent), request_(std::move(request)) {
    qRegisterMetaType<PCManFM::ExplorerProps::AttrProgress>();
}

AttributeJob::~AttributeJob() {
    cancel();
    wait();
}

void AttributeJob::run() {
    report_ = applyReadOnly(request_, &cancel_, [this](const AttrProgress& p) { Q_EMIT progress(p); });
}

}   // namespace ExplorerProps
}   // namespace PCManFM
