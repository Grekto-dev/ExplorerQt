// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerlegacymigration.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QList>
#include <QDebug>
#include <QStandardPaths>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <dirent.h>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace PCManFM {
namespace ExplorerLegacyMigration {

const char* oldName() { return "win11-explorer-qt"; }
const char* newName() { return "explorerqt"; }
const char* oldOrgName() { return "Grekto"; }

bool isOwnDesktopId(const char* desktopId) {
    if(!desktopId) return false;
    const QByteArray id(desktopId);
    return id == QByteArray(newName()) + ".desktop" || id == QByteArray(oldName()) + ".desktop";
}

namespace {

struct Ctx {
    Report* report;
    qint64 budget;
};

// What is copied of the mode: the permission bits only. A setuid / setgid / sticky bit of the old folder is never reproduced in the new one.
constexpr mode_t kModeMask = 0777;

QString text(const QByteArray& b) { return QString::fromLocal8Bit(b); }
void skip(Ctx& c, const QByteArray& path, const QString& why) { c.report->skipped << text(path) + QStringLiteral(": ") + why; }
void fail(Ctx& c, const QByteArray& path, const QString& why) { ++c.report->failed; skip(c, path, why); }

bool copyFileNoClobber(const QByteArray& from, const QByteArray& to, const struct stat& st, Ctx& c) {
    const int in = ::open(from.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if(in < 0) { fail(c, from, text(strerror(errno))); return false; }
    struct stat fst;
    if(::fstat(in, &fst) != 0 || !S_ISREG(fst.st_mode)) { ::close(in); skip(c, from, QStringLiteral("not a regular file")); return false; }
    // Created private for the instant of the copy; fchmod below sets the original permission bits (without setuid / setgid / sticky).
    const int out = ::open(to.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if(out < 0) { ::close(in); if(errno != EEXIST) fail(c, to, text(strerror(errno))); return false; }
    char buf[64 * 1024];
    bool ok = true;
    qint64 total = 0;
    for(;;) {
        const ssize_t n = ::read(in, buf, sizeof buf);
        if(n < 0) { if(errno == EINTR) continue; ok = false; break; }
        if(n == 0) break;
        ssize_t off = 0;
        while(off < n) {
            const ssize_t w = ::write(out, buf + off, size_t(n - off));
            if(w < 0) { if(errno == EINTR) continue; ok = false; break; }
            off += w;
        }
        if(!ok) break;
        total += n;
    }
    ::close(in);
    if(ok) ok = ::fchmod(out, st.st_mode & kModeMask) == 0;
    if(::close(out) != 0) ok = false;
    if(!ok) { ::unlink(to.constData()); fail(c, from, QStringLiteral("copy failed")); return false; }
    ++c.report->files;
    c.report->bytes += total;
    return true;
}

// Copies the regular files and folders of `from` into `to` (created if needed) without replacing anything already in `to`. Names are handled as
// the bytes they are (a name that is not valid UTF-8 is copied as it is).
void copyTree(const QByteArray& from, const QByteArray& to, Ctx& c, int depth = 0) {
    if(depth > 16) { skip(c, from, QStringLiteral("too deep")); return; }
    struct stat dst;
    if(::lstat(from.constData(), &dst) != 0 || !S_ISDIR(dst.st_mode)) return;
    if(::mkdir(to.constData(), 0700) != 0 && errno != EEXIST) { fail(c, to, text(strerror(errno))); return; }
    QList<QByteArray> names;
    if(DIR* d = ::opendir(from.constData())) {
        while(const dirent* e = ::readdir(d)) {
            const QByteArray n(e->d_name);
            if(n != "." && n != "..") names << n;
        }
        ::closedir(d);
    }
    else fail(c, from, text(strerror(errno)));
    std::sort(names.begin(), names.end());
    for(const QByteArray& name : std::as_const(names)) {
        const QByteArray p = from + '/' + name, q = to + '/' + name;
        struct stat st;
        if(::lstat(p.constData(), &st) != 0) continue;
        if(QString::fromUtf8(name).toUtf8() != name) c.report->notes << text(p) + QStringLiteral(": name is not valid UTF-8 (copied byte for byte)");
        if(S_ISLNK(st.st_mode)) { skip(c, p, QStringLiteral("symbolic link")); continue; }
        if(S_ISDIR(st.st_mode)) { copyTree(p, q, c, depth + 1); continue; }
        if(!S_ISREG(st.st_mode)) { skip(c, p, QStringLiteral("special file")); continue; }
        if(c.report->bytes + st.st_size > c.budget) { skip(c, p, QStringLiteral("over the copy budget")); continue; }
        copyFileNoClobber(p, q, st, c);
    }
    ::chmod(to.constData(), dst.st_mode & kModeMask);   // after the children: a read-only folder stays writable while it is filled
}

bool exists(const QString& p) { struct stat st; return ::lstat(QFile::encodeName(p).constData(), &st) == 0; }

// Removes a tree that THIS call created, never following a link: a link is unlinked (the link, not its target), a folder is emptied and rmdir'ed.
void removeOwnTree(const QByteArray& path, int depth = 0) {
    struct stat st;
    if(depth > 24 || ::lstat(path.constData(), &st) != 0) return;
    if(!S_ISDIR(st.st_mode)) { ::unlink(path.constData()); return; }   // (a link, a file: it, not what it points to)
    if(DIR* d = ::opendir(path.constData())) {
        while(const dirent* e = ::readdir(d)) {
            const QByteArray n(e->d_name);
            if(n != "." && n != "..") removeOwnTree(path + '/' + n, depth + 1);
        }
        ::closedir(d);
    }
    ::rmdir(path.constData());
}

// A source root: a real folder, or ONE symbolic link to a folder of the user (a dotfiles manager keeps ~/.config/<app> as a link): the link is
// followed once and its target must be a folder of this very user. Links INSIDE the tree are never followed (copyTree).
QByteArray resolveRoot(const QString& root, Report& report) {
    const QByteArray raw = QFile::encodeName(root);
    struct stat st;
    if(::lstat(raw.constData(), &st) != 0) return QByteArray();
    if(S_ISDIR(st.st_mode)) return raw;
    if(!S_ISLNK(st.st_mode)) return QByteArray();
    char* real = ::realpath(raw.constData(), nullptr);
    if(!real) { ++report.failed; report.skipped << root + QStringLiteral(": symbolic link to nowhere"); return QByteArray(); }
    const QByteArray target(real);
    ::free(real);
    struct stat ts;
    if(::stat(target.constData(), &ts) != 0 || !S_ISDIR(ts.st_mode)) { report.skipped << root + QStringLiteral(": symbolic link, not to a folder"); return QByteArray(); }
    if(ts.st_uid != ::geteuid()) { report.skipped << root + QStringLiteral(": symbolic link to a folder of another user"); return QByteArray(); }
    report.notes << root + QStringLiteral(": symbolic link to ") + text(target) + QStringLiteral(" (followed once, as the root of the old folder)");
    return target;
}

// Builds `dest` from `sources` (first wins) through a private temporary sibling; true when `dest` was created by THIS call.
bool buildInto(const QString& dest, const QStringList& sources, qint64 maxBytes, Report& report) {
    if(exists(dest)) return false;
    QList<QByteArray> present;
    for(const QString& s : sources) { const QByteArray r = resolveRoot(s, report); if(!r.isEmpty()) present << r; }
    if(present.isEmpty()) return false;
    const QString parent = QFileInfo(dest).absolutePath();
    if(!QDir().mkpath(parent)) return false;
    // The temporary folder is made by mkdtemp: an unpredictable name, created exclusively (0700), so nobody can have planted something there.
    QByteArray tmp = QFile::encodeName(dest + QStringLiteral(".migrating-XXXXXX"));
    if(!::mkdtemp(tmp.data())) { ++report.failed; report.skipped << dest + QStringLiteral(": cannot create the temporary folder: ") + text(strerror(errno)); return false; }
    Ctx c{&report, maxBytes};
    for(const QByteArray& s : std::as_const(present)) copyTree(s, tmp, c);
    // The top folder takes the permission bits of the first source (the profile root of the old app).
    struct stat st;
    if(::stat(present.first().constData(), &st) == 0) ::chmod(tmp.constData(), st.st_mode & kModeMask);
    if(::rename(tmp.constData(), QFile::encodeName(dest).constData()) != 0) {   // a parallel instance won, or EEXIST: leave theirs
        removeOwnTree(tmp);
        return false;
    }
    return true;
}

} // namespace

void logReport(const Report& r) {
    if(r.configCopied || r.dataCopied)
        qInfo().noquote() << QStringLiteral("ExplorerQt: copied the folders of the former name (config: %1, data: %2): %3 file(s), %4 byte(s), %5 skipped or failed")
                                 .arg(r.configCopied ? QStringLiteral("yes") : QStringLiteral("no"), r.dataCopied ? QStringLiteral("yes") : QStringLiteral("no"))
                                 .arg(r.files).arg(r.bytes).arg(r.skipped.size());
    constexpr int kMaxLines = 20;
    for(const QString& n : r.notes.mid(0, kMaxLines)) qInfo().noquote() << QStringLiteral("ExplorerQt: legacy migration: ") + n;
    for(int i = 0; i < r.skipped.size() && i < kMaxLines; ++i)
        qWarning().noquote() << QStringLiteral("ExplorerQt: legacy migration: ") + r.skipped.at(i);
    if(r.skipped.size() > kMaxLines) qWarning().noquote() << QStringLiteral("ExplorerQt: legacy migration: and %1 more").arg(r.skipped.size() - kMaxLines);
    if(r.failed > 0) qWarning().noquote() << QStringLiteral("ExplorerQt: legacy migration: %1 failure(s)").arg(r.failed);
}

Roots currentRoots() {
    Roots r;
    r.configHome = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    r.dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return r;
}

bool migrateConfigBeforeFirstWrite() {
    const Roots roots{currentRoots().configHome, QString()};
    const Report report = migrate(roots);
    if(report.configCopied || report.failed) logReport(report);
    return report.configCopied;
}

Report migrate(const Roots& roots, qint64 maxBytes) {
    Report report;
    const QString n = QString::fromLatin1(newName()), o = QString::fromLatin1(oldName()), org = QString::fromLatin1(oldOrgName());
    if(!roots.configHome.isEmpty())
        report.configCopied = buildInto(roots.configHome + QLatin1Char('/') + n,
                                        {roots.configHome + QLatin1Char('/') + o, roots.configHome + QLatin1Char('/') + org + QLatin1Char('/') + o},
                                        maxBytes, report);
    if(!roots.dataHome.isEmpty())
        report.dataCopied = buildInto(roots.dataHome + QLatin1Char('/') + n,
                                      {roots.dataHome + QLatin1Char('/') + org + QLatin1Char('/') + o, roots.dataHome + QLatin1Char('/') + o},
                                      maxBytes, report);
    return report;
}

} // namespace ExplorerLegacyMigration
} // namespace PCManFM
