// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorermenustore.h"
#include "application.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QStandardPaths>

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

}  // namespace

QString filePath() {
    if(!overridePath().isEmpty()) return overridePath();
    QString dir;
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) dir = app->settings().profileDir(app->settings().profileName());
    if(dir.isEmpty()) dir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/win11-explorer-qt/default");
    return dir + QStringLiteral("/context-menu.json");
}

void setFilePathOverride(const QString& path) { overridePath() = path; invalidate(); }

LoadResult load(const QString& path) {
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
    if(f.size() > EMC::kMaxFileBytes) { broken({tr("Arquivo grande demais.")}); return r; }
    if(!f.open(QIODevice::ReadOnly)) { broken({tr("Não foi possível ler o arquivo: %1").arg(f.errorString())}); return r; }
    const QByteArray data = f.read(EMC::kMaxFileBytes + 1);
    f.close();
    const EMC::ParseResult pr = EMC::parseJson(data);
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

bool save(const QString& path, const EMC::Config& config, QString* error) {
    const auto fail = [&](const QString& m) { if(error) *error = m; return false; };
    const QList<EMC::Problem> problems = EMC::validate(config);
    if(!problems.isEmpty()) return fail(EMC::describe(problems.first()));
    if(path.isEmpty()) return fail(tr("Caminho vazio."));
    if(!QDir().mkpath(QFileInfo(path).absolutePath())) return fail(tr("Não foi possível criar a pasta de configuração."));
    const QByteArray data = EMC::toJson(config);
    QSaveFile out(path);
    out.setDirectWriteFallback(false);
    if(!out.open(QIODevice::WriteOnly)) return fail(out.errorString());
    if(out.write(data) != data.size()) { out.cancelWriting(); return fail(out.errorString()); }
    // The previous file becomes the backup right before the new one replaces it.
    if(QFile::exists(path)) {
        const QString bak = path + QStringLiteral(".bak");
        QFile::remove(bak);
        QFile::copy(path, bak);
    }
    if(!out.commit()) return fail(out.errorString());
    return true;
}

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

bool setCurrent(const EMC::Config& config, QString* error) {
    EMC::Config c = config;
    EMC::normalize(&c);
    const QString path = filePath();
    if(!save(path, c, error)) return false;
    invalidate();
    current();
    return true;
}

bool isCustomized() { return current() != EMC::defaultConfig(); }

}  // namespace ExplorerMenuStore
}  // namespace PCManFM
