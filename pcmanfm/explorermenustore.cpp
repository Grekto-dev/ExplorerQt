// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorermenustore.h"
#include "application.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace PCManFM {
namespace ExplorerMenuStore {
namespace EMC = ExplorerMenuConfig;
namespace {

QString tr(const char* s) { return QCoreApplication::translate("PCManFM::ExplorerMenuStore", s); }

QString& overridePath() { static QString p; return p; }

struct Cache {
    bool valid = false;
    QString path;
    qint64 size = -1;
    qint64 mtime = 0;
    bool exists = false;
    EMC::Config config = EMC::defaultConfig();
    QStringList warnings;
    bool corrupt = false;
};
Cache& cache() { static Cache c; return c; }

void statFile(const QString& path, qint64* size, qint64* mtime, bool* exists) {
    const QFileInfo fi(path);
    *exists = fi.exists();
    *size = *exists ? fi.size() : -1;
    *mtime = *exists ? fi.lastModified().toMSecsSinceEpoch() : 0;
}

constexpr QFileDevice::Permissions kPrivateFile = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
constexpr QFileDevice::Permissions kPrivateDir = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;

// Creates `dir` and the missing folders above it with mode 0700 (only the ones that did not exist; existing folders are not touched).
bool mkPrivateDirs(const QString& dir) {
    if(QFileInfo(dir).isDir()) return true;
    const QString parent = QFileInfo(dir).absolutePath();
    if(parent != dir && !mkPrivateDirs(parent)) return false;
    return QDir().mkdir(dir, kPrivateDir) || QFileInfo(dir).isDir();
}

// Atomic write (temporary + rename) of a file only the owner can read or change: QSaveFile gives it the umask's permissions (and keeps the old
// file's), so the mode is set explicitly on the temporary file AND checked on the result.
bool writePrivate(const QString& path, const QByteArray& data, QString* error) {
    QSaveFile out(path);
    out.setDirectWriteFallback(false);
    if(!out.open(QIODevice::WriteOnly)) { *error = out.errorString(); return false; }
    out.setPermissions(kPrivateFile);
    if(out.write(data) != data.size()) { *error = out.errorString(); out.cancelWriting(); return false; }
    if(!out.commit()) { *error = out.errorString(); return false; }
    if((QFileInfo(path).permissions() & (QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther)) != 0)
        QFile::setPermissions(path, kPrivateFile);   // QSaveFile kept the permissions of a previous, wider file
    return true;
}

}  // namespace

namespace {
Fingerprint fingerprintOf(const QByteArray& data) {
    Fingerprint f;
    f.exists = true;
    f.size = data.size();
    f.hash = QCryptographicHash::hash(data, QCryptographicHash::Sha256);
    return f;
}

// How the stored file is opened (it holds commands that run with the user's permissions): ONE descriptor, opened without following a link
// (O_NOFOLLOW) and without waiting for a writer (O_NONBLOCK: a pipe in its place must not freeze the interface), and every later check and the
// reading itself use that same descriptor, so nothing can be swapped between «checked» and «read». Returns the descriptor, or -1 with `missing`
// (there is no such file) or `why` (it is there but must not be used).
int openRegularForRead(const QString& path, struct stat* st, QString* why, bool* missing) {
    const QByteArray raw = QFile::encodeName(path);
    const int fd = ::open(raw.constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_NOCTTY | O_CLOEXEC);
    if(fd < 0) {
        if(errno == ENOENT || errno == ENOTDIR) *missing = true;
        else if(errno == ELOOP) *why = tr("O arquivo é um link simbólico e não é usado (nem alterado); coloque aqui um arquivo comum.");
        else *why = tr("Não foi possível ler o arquivo: %1").arg(QString::fromLocal8Bit(strerror(errno)));
        return -1;
    }
    if(::fstat(fd, st) != 0 || !S_ISREG(st->st_mode)) {
        *why = tr("O caminho não é um arquivo comum (pasta, pipe ou dispositivo) e não é usado.");
        ::close(fd);
        return -1;
    }
    return fd;
}

// Reads at most `limit` bytes from the descriptor (a regular file: never waits).
QByteArray readFrom(int fd, qint64 limit) {
    QByteArray data;
    char buf[8192];
    while(data.size() < limit) {
        const ssize_t n = ::read(fd, buf, size_t(qMin<qint64>(sizeof buf, limit - data.size())));
        if(n < 0 && errno == EINTR) continue;
        if(n <= 0) break;
        data.append(buf, int(n));
    }
    return data;
}

// A file that the group or others could write (a context-menu.json from before the file was kept private, a folder opened up later) would let them plant
// a command: at READ time it is tightened to 0600 (through the descriptor) and the folder to 0700 when it is writable by others (the sticky bit, as in
// /tmp, protects an entry from other users); what cannot be tightened is refused with the reason. A file of ANOTHER user is never used, not even by
// the administrator (the commands would run with the permissions of whoever opens the application, but they were written by someone else).
// Returns an empty string when the file may be used.
QString securePermissions(int fd, const struct stat& st, const QString& path) {
    if(st.st_uid != ::geteuid()) return tr("O arquivo pertence a outro usuário (uid %1) e não é usado, nem pelo administrador.").arg(st.st_uid);
    if(st.st_mode & 077) {
        if(::fchmod(fd, 0600) != 0 && (st.st_mode & 022)) return tr("O arquivo pode ser alterado por outros usuários e não foi possível restringi-lo (%1).").arg(QString::fromLocal8Bit(strerror(errno)));
    }
    const QByteArray dirRaw = QFile::encodeName(QFileInfo(path).absolutePath());
    struct stat ds;
    if(::stat(dirRaw.constData(), &ds) == 0 && (ds.st_mode & 022) && !(ds.st_mode & S_ISVTX)) {
        if(ds.st_uid != ::geteuid() || ::chmod(dirRaw.constData(), 0700) != 0) return tr("A pasta do arquivo pode ser alterada por outros usuários e não foi possível restringi-la.");
    }
    return {};
}
}  // namespace

Fingerprint fingerprint(const QString& path) {
    struct stat st;
    QString why;
    bool missing = false;
    const int fd = openRegularForRead(path, &st, &why, &missing);
    if(fd < 0) return {};
    const QByteArray data = readFrom(fd, EMC::kMaxFileBytes + 1);
    ::close(fd);
    return fingerprintOf(data);
}

QString filePath() {
    if(!overridePath().isEmpty()) return overridePath();
    QString dir;
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) dir = app->settings().profileDir(app->settings().profileName());
    if(dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/win11-explorer-qt/default");
    return dir + QStringLiteral("/context-menu.json");
}

void setFilePathOverride(const QString& path) { overridePath() = path; invalidate(); }

namespace {
LoadResult loadImpl(const QString& path, Fingerprint* fp);
}
LoadResult load(const QString& path) { return loadImpl(path, nullptr); }

namespace {
LoadResult loadImpl(const QString& path, Fingerprint* fp) {
    LoadResult r;
    r.config = EMC::defaultConfig();
    struct stat st;
    QString why;
    bool missing = false;
    const int fd = openRegularForRead(path, &st, &why, &missing);
    if(fd < 0 && missing) return r;
    r.exists = true;
    const auto broken = [&](const QStringList& reasons) {
        r.corrupt = true;
        r.config = EMC::defaultConfig();
        r.warnings << tr("O arquivo de personalização do menu de contexto não pôde ser usado; o menu padrão está em uso. O arquivo foi mantido para você recuperar: %1").arg(path);
        r.warnings << reasons;
    };
    if(fd < 0) { broken({why}); return r; }
    if(const QString unsafe = securePermissions(fd, st, path); !unsafe.isEmpty()) { ::close(fd); broken({unsafe}); return r; }
    if(st.st_size > EMC::kMaxFileBytes) { ::close(fd); broken({tr("Arquivo grande demais.")}); return r; }
    const QByteArray data = readFrom(fd, EMC::kMaxFileBytes + 1);
    ::close(fd);
    if(fp) *fp = fingerprintOf(data);
    // Our own file, read leniently: one entry that no longer validates (a program path from an older version, a label equal to a standard item...)
    // is disabled with a warning, the rest of the menu stays.
    const EMC::ParseResult pr = EMC::parseJson(data, true);
    if(!pr.ok()) {
        QStringList why;
        for(int i = 0; i < pr.errors.size() && i < 10; ++i) why << EMC::describe(pr.errors.at(i));
        broken(why);
        return r;
    }
    r.config = pr.config;
    for(const auto& w : pr.warnings) r.warnings << EMC::describe(w);
    r.warnings += EMC::normalize(&r.config);
    return r;
}
}  // namespace

namespace {
bool saveImpl(const QString& path, const EMC::Config& config, QString* error, Fingerprint* written);
}
bool save(const QString& path, const EMC::Config& config, QString* error) { return saveImpl(path, config, error, nullptr); }
namespace {
bool saveImpl(const QString& path, const EMC::Config& config, QString* error, Fingerprint* written) {
    const auto fail = [&](const QString& m) { if(error) *error = m; return false; };
    const QList<EMC::Problem> problems = EMC::validate(config);
    if(!problems.isEmpty()) return fail(EMC::describe(problems.first()));
    if(path.isEmpty()) return fail(tr("Caminho vazio."));
    // The file holds commands that will run with the user's permissions: it and the folders created for it are private to the user whatever the umask.
    const QString dir = QFileInfo(path).absolutePath();
    if(!mkPrivateDirs(dir)) return fail(tr("Não foi possível criar a pasta de configuração."));
    const QByteArray data = EMC::toJson(config);

    // The previous file becomes the backup right before the new one replaces it - but only a file that still parses: a corrupt one must never
    // overwrite a good backup (it is set aside as .corrupt for the user to recover instead).
    // A link or a pipe in its place is not written through or waited on (loading refuses them too): the user removes it.
    struct stat now;
    if(::lstat(QFile::encodeName(path).constData(), &now) == 0) {
        if(S_ISLNK(now.st_mode)) return fail(tr("O arquivo de configuração é um link simbólico; remova-o ou troque-o por um arquivo comum para aplicar."));
        if(!S_ISREG(now.st_mode)) return fail(tr("O caminho do arquivo de configuração não é um arquivo comum; remova-o para aplicar."));
        struct stat seen;
        QString readWhy;
        bool missing = false;
        const int fd = openRegularForRead(path, &seen, &readWhy, &missing);
        if(fd < 0) return fail(tr("Não foi possível ler o arquivo atual para a cópia de segurança (backup): %1").arg(readWhy));
        const QByteArray previous = readFrom(fd, EMC::kMaxFileBytes + 1);
        ::close(fd);
        const bool good = previous.size() <= EMC::kMaxFileBytes && EMC::parseJson(previous).ok();
        QString why;
        if(!writePrivate(path + (good ? QStringLiteral(".bak") : QStringLiteral(".corrupt")), previous, &why))
            return fail(tr("Não foi possível criar a cópia de segurança (backup) do arquivo atual: %1").arg(why));
    }
    QString why;
    if(!writePrivate(path, data, &why)) return fail(why);
    if(written) *written = fingerprintOf(data);
    return true;
}
}  // namespace

const EMC::Config& current() {
    Cache& c = cache();
    const QString path = filePath();
    qint64 size, mtime;
    bool exists;
    statFile(path, &size, &mtime, &exists);
    if(c.valid && c.path == path && c.size == size && c.mtime == mtime && c.exists == exists) return c.config;
    const LoadResult r = load(path);
    c.valid = true;
    c.path = path;
    c.size = size;
    c.mtime = mtime;
    c.exists = exists;
    c.config = r.config;
    c.warnings = r.warnings;
    c.corrupt = r.corrupt;
    for(const auto& w : r.warnings) qWarning("context-menu.json: %s", qUtf8Printable(w));
    return c.config;
}

QStringList currentWarnings() { current(); return cache().warnings; }
bool currentFileCorrupt() { current(); return cache().corrupt; }
void invalidate() { cache().valid = false; }

Snapshot snapshot() {
    Cache& c = cache();
    const QString path = filePath();
    qint64 size, mtime;
    bool exists;
    statFile(path, &size, &mtime, &exists);   // BEFORE the read: a write after it makes the cache stale and the next current() re-reads
    Snapshot s;
    s.load = loadImpl(path, &s.fingerprint);
    c.valid = true;
    c.path = path;
    c.size = size;
    c.mtime = mtime;
    c.exists = exists;
    c.config = s.load.config;
    c.warnings = s.load.warnings;
    c.corrupt = s.load.corrupt;
    for(const auto& w : s.load.warnings) qWarning("context-menu.json: %s", qUtf8Printable(w));
    return s;
}

bool setCurrent(const EMC::Config& config, QString* error, Fingerprint* written) {
    EMC::Config c = config;
    EMC::normalize(&c);
    const QString path = filePath();
    if(!saveImpl(path, c, error, written)) return false;
    invalidate();
    current();
    return true;
}

bool isCustomized() { return current() != EMC::defaultConfig(); }

}  // namespace ExplorerMenuStore
}  // namespace PCManFM
