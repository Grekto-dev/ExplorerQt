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
#include <sys/stat.h>
#include <unistd.h>

namespace PCManFM {
namespace ExplorerMenuStore {
namespace EMC = ExplorerMenuConfig;
namespace {

QString tr(const char* s) { return QCoreApplication::translate("ExplorerMenuStore", s); }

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

// The file holds commands that run with the user's permissions. One that the group or others could write (a context-menu.json from before the
// file was kept private, a folder opened up later) would let them plant a command: at READ time it is tightened to 0600 and the folder to 0700 when
// it is writable by others (the sticky bit, as in /tmp, protects an entry from other users); what cannot be tightened is refused with the reason.
// Returns an empty string when the file may be used.
QString securePermissions(const QString& path) {
    const QByteArray raw = QFile::encodeName(path);
    struct stat st;
    if(::stat(raw.constData(), &st) != 0) return {};
    const bool root = ::geteuid() == 0;
    if(!root && st.st_uid != ::geteuid()) return tr("O arquivo pertence a outro usuário.");
    if(st.st_mode & 077) {
        if(::chmod(raw.constData(), 0600) != 0 && (st.st_mode & 022)) return tr("O arquivo pode ser alterado por outros usuários e não foi possível restringi-lo (%1).").arg(QString::fromLocal8Bit(strerror(errno)));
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
    QFile file(path);
    if(!file.exists() || !file.open(QIODevice::ReadOnly)) return {};
    return fingerprintOf(file.read(EMC::kMaxFileBytes + 1));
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
    QFile f(path);
    if(!f.exists()) return r;
    r.exists = true;
    const auto broken = [&](const QStringList& why) {
        r.corrupt = true;
        r.config = EMC::defaultConfig();
        r.warnings << tr("O arquivo de personalização do menu de contexto não pôde ser usado; o menu padrão está em uso. O arquivo foi mantido para você recuperar: %1").arg(path);
        r.warnings << why;
    };
    if(const QString unsafe = securePermissions(path); !unsafe.isEmpty()) { broken({unsafe}); return r; }
    if(f.size() > EMC::kMaxFileBytes) { broken({tr("Arquivo grande demais.")}); return r; }
    if(!f.open(QIODevice::ReadOnly)) { broken({tr("Não foi possível ler o arquivo: %1").arg(f.errorString())}); return r; }
    const QByteArray data = f.read(EMC::kMaxFileBytes + 1);
    f.close();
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
    if(QFile::exists(path)) {
        QFile old(path);
        if(!old.open(QIODevice::ReadOnly)) return fail(tr("Não foi possível ler o arquivo atual para a cópia de segurança (backup): %1").arg(old.errorString()));
        const QByteArray previous = old.read(EMC::kMaxFileBytes + 1);
        old.close();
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
