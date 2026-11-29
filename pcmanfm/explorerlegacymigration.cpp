// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerlegacymigration.h"

#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include <cerrno>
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

bool copyFileNoClobber(const QByteArray& from, const QByteArray& to, const struct stat& st, Ctx& c) {
    const int in = ::open(from.constData(), O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    if(in < 0) { c.report->skipped << QString::fromLocal8Bit(from) + QStringLiteral(": ") + QString::fromLocal8Bit(strerror(errno)); return false; }
    struct stat fst;
    if(::fstat(in, &fst) != 0 || !S_ISREG(fst.st_mode)) { ::close(in); c.report->skipped << QString::fromLocal8Bit(from) + QStringLiteral(": not a regular file"); return false; }
    // Created with the final mode minus group/other write for the instant of the copy; fchmod below sets the exact original bits.
    const int out = ::open(to.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if(out < 0) { ::close(in); if(errno != EEXIST) c.report->skipped << QString::fromLocal8Bit(to) + QStringLiteral(": ") + QString::fromLocal8Bit(strerror(errno)); return false; }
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
    if(ok) ok = ::fchmod(out, st.st_mode & 07777) == 0;
    if(::close(out) != 0) ok = false;
    if(!ok) { ::unlink(to.constData()); c.report->skipped << QString::fromLocal8Bit(from) + QStringLiteral(": copy failed"); return false; }
    ++c.report->files;
    c.report->bytes += total;
    return true;
}

// Copies the regular files and folders of `from` into `to` (created if needed) without replacing anything already in `to`.
void copyTree(const QString& from, const QString& to, Ctx& c, int depth = 0) {
    if(depth > 16) { c.report->skipped << from + QStringLiteral(": too deep"); return; }
    const QByteArray fromB = QFile::encodeName(from);
    struct stat dst;
    if(::lstat(fromB.constData(), &dst) != 0 || !S_ISDIR(dst.st_mode)) return;
    const QByteArray toB = QFile::encodeName(to);
    if(::mkdir(toB.constData(), 0700) != 0 && errno != EEXIST) { c.report->skipped << to + QStringLiteral(": ") + QString::fromLocal8Bit(strerror(errno)); return; }
    const QDir dir(from);
    const QFileInfoList entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::Name);
    for(const QFileInfo& e : entries) {
        const QString name = e.fileName();
        struct stat st;
        const QByteArray p = QFile::encodeName(e.absoluteFilePath());
        if(::lstat(p.constData(), &st) != 0) continue;
        if(S_ISLNK(st.st_mode)) { c.report->skipped << e.absoluteFilePath() + QStringLiteral(": symbolic link"); continue; }
        if(S_ISDIR(st.st_mode)) { copyTree(e.absoluteFilePath(), to + QLatin1Char('/') + name, c, depth + 1); continue; }
        if(!S_ISREG(st.st_mode)) { c.report->skipped << e.absoluteFilePath() + QStringLiteral(": special file"); continue; }
        if(c.report->bytes + st.st_size > c.budget) { c.report->skipped << e.absoluteFilePath() + QStringLiteral(": over the copy budget"); continue; }
        copyFileNoClobber(p, QFile::encodeName(to + QLatin1Char('/') + name), st, c);
    }
    ::chmod(toB.constData(), dst.st_mode & 07777);   // after the children: a read-only folder stays writable while it is filled
}

bool exists(const QString& p) { struct stat st; return ::lstat(QFile::encodeName(p).constData(), &st) == 0; }
bool isDir(const QString& p) { struct stat st; return ::lstat(QFile::encodeName(p).constData(), &st) == 0 && S_ISDIR(st.st_mode); }

void removeTree(const QString& p) { QDir(p).removeRecursively(); }

// Builds `dest` from `sources` (first wins) through a private temporary sibling; true when `dest` was created by THIS call.
bool buildInto(const QString& dest, const QStringList& sources, qint64 maxBytes, Report& report) {
    QStringList present;
    for(const QString& s : sources) if(isDir(s)) present << s;
    if(present.isEmpty() || exists(dest)) return false;
    const QString parent = QFileInfo(dest).absolutePath();
    if(!QDir().mkpath(parent)) return false;
    const QString tmp = dest + QStringLiteral(".migrating-") + QString::number(::getpid());
    removeTree(tmp);
    Ctx c{&report, maxBytes};
    for(const QString& s : present) copyTree(s, tmp, c);
    if(!isDir(tmp)) return false;
    // The top folder takes the mode of the first source (the profile root of the old app).
    struct stat st;
    if(::stat(QFile::encodeName(present.first()).constData(), &st) == 0) ::chmod(QFile::encodeName(tmp).constData(), st.st_mode & 07777);
    if(::rename(QFile::encodeName(tmp).constData(), QFile::encodeName(dest).constData()) != 0) {   // a parallel instance won, or EEXIST: leave theirs
        removeTree(tmp);
        return false;
    }
    return true;
}

} // namespace

Roots currentRoots() {
    Roots r;
    r.configHome = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    r.dataHome = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    return r;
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
