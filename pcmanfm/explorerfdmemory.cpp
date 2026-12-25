// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfdmemory.h"

// See the header for the file format and the rules. POSIX calls on purpose (openat / flock / renameat on ONE directory descriptor): the checks and the
// writes then refer to the same directory even if a path above it is swapped while we work, and nothing is ever opened through a link.
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <fcntl.h>
#include <grp.h>
#include <optional>
#include <pwd.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/xattr.h>
#include <time.h>
#include <unistd.h>

namespace ExplorerFdMemory {

namespace {
std::function<void()>& betweenHook() {
    static std::function<void()> h;
    return h;
}
std::function<bool(Groups*)>& groupHook() {
    static std::function<bool(Groups*)> h;
    return h;
}
bool g_locking = true;
bool g_replaceWhole = false;

bool plainKeyChar(ushort u) {
    return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u == '-' || u == '_' || u == '.' || u == '{' || u == '}' || u == ':';
}

// A finite JSON number inside [lo, hi] -> int; anything else (a string, null, NaN / infinity cannot be written in JSON but 1e999 can) -> fallback.
int boundedInt(const QJsonValue& v, double lo, double hi, int fallback) {
    if(!v.isDouble()) return fallback;
    const double d = v.toDouble();
    if(!std::isfinite(d) || d < lo || d > hi) return fallback;
    return int(d);
}

QList<int> parseCols(const QJsonValue& v) {
    if(!v.isArray()) return {};
    const QJsonArray a = v.toArray();
    if(a.size() > 8) return {};   // not ours (1000 items): the field is ignored, the entry is not
    QList<int> out;
    bool any = false;
    for(int i = 0; i < kColumnCount; ++i) {
        const int w = boundedInt(a.at(i), kMinColumn, kMaxColumn, 0);
        out << w;
        if(w > 0) any = true;
    }
    return any ? out : QList<int>();
}

int openDirectory(const QString& dir) {
    if(dir.isEmpty()) return -1;
    const QByteArray path = QFile::encodeName(dir);
    return ::open(path.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
}

// One answer of getpwuid_r / getgrgid_r, whose buffer has no known size.
template<typename Entry, typename Ask> bool askDatabase(QByteArray& buffer, Entry& entry, const Ask& ask) {
    for(buffer.resize(1024); buffer.size() <= 1024 * 1024; buffer.resize(buffer.size() * 4)) {
        Entry* found = nullptr;
        int error;
        do error = ask(&entry, buffer.data(), size_t(buffer.size()), &found); while(error == EINTR);
        if(error != ERANGE) return error == 0 && found;
    }
    return false;
}

bool askGroups(Groups* out) {
    QByteArray buffer;
    passwd user {};
    if(!askDatabase(buffer, user, [](passwd* p, char* b, size_t n, passwd** r) { return ::getpwuid_r(::geteuid(), p, b, n, r); })) return false;
    out->primaryGroup = user.pw_gid;
    out->user = user.pw_name;
    struct group group {};
    if(!askDatabase(buffer, group, [&user](struct group* g, char* b, size_t n, struct group** r) { return ::getgrgid_r(user.pw_gid, g, b, n, r); })) return false;
    out->group = group.gr_name;
    for(char** m = group.gr_mem; m && *m; ++m) out->members << QByteArray(*m);
    return true;
}

// The private group of the user of this process, or none. The user database may be a slow one (a server): asked once, and only when it matters.
std::optional<std::optional<quint32>> g_privateGroup;

bool isPrivateGroup(quint32 folderGroup) {
    if(!g_privateGroup) {
        Groups g;
        const bool answered = groupHook() ? groupHook()(&g) : askGroups(&g);
        const bool alone = std::all_of(g.members.cbegin(), g.members.cend(), [&g](const QByteArray& member) { return member == g.user; });
        g_privateGroup = answered && !g.user.isEmpty() && g.group == g.user && alone ? std::optional<quint32>(g.primaryGroup) : std::nullopt;
    }
    return *g_privateGroup == folderGroup;
}

// The folder we may write in: ours, and nobody else can add / replace entries in it. A group that may write is fine only when it is the user's private one
// (umask 0002 of Mint / Ubuntu); with an access list the group bit is a mask that may stand for another user, so then it is not.
bool folderIsSafe(int dirFd) {
    struct stat st;
    if(::fstat(dirFd, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_uid != ::geteuid() || (st.st_mode & S_IWOTH) != 0) return false;
    if((st.st_mode & S_IWGRP) == 0) return true;
    if(::fgetxattr(dirFd, "system.posix_acl_access", nullptr, 0) >= 0) return false;
    return isPrivateGroup(st.st_gid);
}

QByteArray readFileAt(int dirFd) {
    const QByteArray name = fileName().toLatin1();
    // O_NOFOLLOW: not through a link; O_NONBLOCK: a FIFO cannot block us (and is refused below)
    const int fd = ::openat(dirFd, name.constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    if(fd < 0) return {};
    QByteArray out;
    struct stat st;
    if(::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_uid == ::geteuid() && st.st_size >= 0 && st.st_size <= kMaxFileBytes) {
        out.resize(int(st.st_size));
        qint64 done = 0;
        while(done < out.size()) {
            const ssize_t n = ::read(fd, out.data() + done, size_t(out.size() - done));
            if(n < 0 && errno == EINTR) continue;
            if(n <= 0) break;
            done += n;
        }
        out.truncate(int(done));
    }
    ::close(fd);
    return out;
}

// The lock of the folder: flock on its descriptor (an advisory lock shared by every process that stores here), polled for at most ~1 s.
class Lock {
public:
    explicit Lock(int fd): fd_(fd) {
        if(!g_locking) { held_ = true; return; }
        for(int tries = 0; tries < 50 && !held_; ++tries) {
            if(::flock(fd_, LOCK_EX | LOCK_NB) == 0) { held_ = true; break; }
            if(errno != EWOULDBLOCK && errno != EINTR) break;
            const struct timespec ts = {0, 20 * 1000 * 1000};
            ::nanosleep(&ts, nullptr);
        }
    }
    ~Lock() { if(held_ && g_locking) ::flock(fd_, LOCK_UN); }
    bool held() const { return held_; }
private:
    int fd_;
    bool held_ = false;
};
}  // namespace

QString fileName() { return QStringLiteral("file-dialog-windows.json"); }

QString viewsFile(const QString& dir) {
    const int dirFd = openDirectory(dir);
    if(dirFd < 0) return {};
    const QByteArray name = QByteArrayLiteral("file-dialog-views.json");
    struct stat st;
    bool ok = folderIsSafe(dirFd);
    if(ok && ::fstatat(dirFd, name.constData(), &st, AT_SYMLINK_NOFOLLOW) == 0) ok = S_ISREG(st.st_mode) && st.st_uid == ::geteuid() && (st.st_mode & S_IWUSR) != 0;
    else ok = ok && errno == ENOENT;
    ::close(dirFd);
    return ok ? dir + QLatin1Char('/') + QString::fromLatin1(name) : QString();
}

bool validKey(const QString& key) {
    if(key.isEmpty() || key.size() > kMaxKey) return false;
    for(const QChar c : key)
        if(!plainKeyChar(c.unicode())) return false;
    return true;
}

bool validCliKey(const QString& key) {
    return validKey(key) && key.at(0) != QLatin1Char('-') && key.at(0) != QLatin1Char('.');
}

QList<Entry> parse(const QByteArray& json) {
    QList<Entry> out;
    if(json.size() > kMaxFileBytes) return out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if(!doc.isArray()) return out;
    for(const QJsonValue& v : doc.array()) {
        if(!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        const QJsonValue key = o.value(QLatin1String("key"));
        if(!key.isString() || !validKey(key.toString())) continue;
        const auto num = [&](const char* name, double lo, double hi, bool* ok) {
            const QJsonValue x = o.value(QLatin1String(name));
            const bool good = x.isDouble() && std::isfinite(x.toDouble()) && x.toDouble() >= lo && x.toDouble() <= hi;
            if(!good) *ok = false;
            return good ? int(x.toDouble()) : 0;
        };
        bool ok = true;
        const int x = num("x", -1e6, 1e6, &ok), y = num("y", -1e6, 1e6, &ok), w = num("w", 1, 100000, &ok), h = num("h", 1, 100000, &ok);
        if(!ok) continue;
        Entry e;
        e.key = key.toString();
        e.rect = QRect(x, y, w, h);
        e.nav = boundedInt(o.value(QLatin1String("nav")), 1, kMaxNav, 0);
        e.cols = parseCols(o.value(QLatin1String("cols")));
        out.push_back(e);
        if(out.size() >= kMaxEntries) break;
    }
    return out;
}

QByteArray serialize(const QList<Entry>& entries) {
    QJsonArray arr;
    for(const Entry& e : entries) {
        QJsonObject o{{QStringLiteral("key"), e.key}, {QStringLiteral("x"), e.rect.x()}, {QStringLiteral("y"), e.rect.y()},
                      {QStringLiteral("w"), e.rect.width()}, {QStringLiteral("h"), e.rect.height()}};
        if(e.nav > 0) o.insert(QStringLiteral("nav"), e.nav);
        if(e.cols.size() == kColumnCount && std::any_of(e.cols.begin(), e.cols.end(), [](int w) { return w > 0; })) {
            QJsonArray cols;
            for(const int w : e.cols) cols.append(w >= kMinColumn && w <= kMaxColumn ? w : 0);
            o.insert(QStringLiteral("cols"), cols);
        }
        arr.append(o);
    }
    return QJsonDocument(arr).toJson(QJsonDocument::Compact);
}

QList<Entry> load(const QString& dir) {
    const int dirFd = openDirectory(dir);
    if(dirFd < 0) return {};
    const QList<Entry> out = parse(readFileAt(dirFd));
    ::close(dirFd);
    return out;
}

bool store(const QString& dir, const Entry& entry) {
    if(!validKey(entry.key)) return false;
    const int dirFd = openDirectory(dir);
    if(dirFd < 0) return false;
    struct Closer { int fd; ~Closer() { ::close(fd); } } closer{dirFd};
    if(!folderIsSafe(dirFd)) return false;
    Lock lock(dirFd);
    if(!lock.held()) return false;

    QList<Entry> all = g_replaceWhole ? QList<Entry>() : parse(readFileAt(dirFd));
    if(betweenHook()) betweenHook()();
    all.erase(std::remove_if(all.begin(), all.end(), [&](const Entry& e) { return e.key == entry.key; }), all.end());   // ONLY our key is replaced
    all.push_back(entry);
    while(all.size() > kMaxEntries) all.removeFirst();   // the oldest one goes
    const QByteArray bytes = serialize(all);

    const QByteArray name = fileName().toLatin1();
    struct stat cur;
    if(::fstatat(dirFd, name.constData(), &cur, AT_SYMLINK_NOFOLLOW) == 0) {
        // something is there: replace it only when it is a regular file of the user that the user left writable (a link, a FIFO, a read-only file stay as they are)
        if(!S_ISREG(cur.st_mode) || cur.st_uid != ::geteuid() || (cur.st_mode & S_IWUSR) == 0) return false;
    }
    else if(errno != ENOENT) return false;

    static int counter = 0;
    const QByteArray tmp = "." + name + ".tmp." + QByteArray::number(qlonglong(::getpid())) + "." + QByteArray::number(++counter);
    const int fd = ::openat(dirFd, tmp.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if(fd < 0) return false;
    bool ok = ::fchmod(fd, 0600) == 0;
    qint64 done = 0;
    while(ok && done < bytes.size()) {
        const ssize_t n = ::write(fd, bytes.constData() + done, size_t(bytes.size() - done));
        if(n < 0 && errno == EINTR) continue;
        if(n <= 0) ok = false; else done += n;
    }
    ok = ok && ::fsync(fd) == 0;
    ::close(fd);
    if(ok) ok = ::renameat(dirFd, tmp.constData(), dirFd, name.constData()) == 0;
    if(!ok) ::unlinkat(dirFd, tmp.constData(), 0);
    return ok;
}

void setBetweenReadAndWriteHookForTesting(std::function<void()> hook) { betweenHook() = std::move(hook); }
void setGroupLookupForTesting(std::function<bool(Groups*)> lookup) { 
    groupHook() = std::move(lookup);
    g_privateGroup.reset();
}
void setLockingForTesting(bool on) { g_locking = on; }
void setReplaceWholeFileForTesting(bool on) { g_replaceWhole = on; }

}  // namespace ExplorerFdMemory
