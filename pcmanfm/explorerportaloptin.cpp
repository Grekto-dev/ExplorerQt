// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerportaloptin.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>

namespace ExplorerPortalOptIn {

namespace {

constexpr qint64 kMaxConfBytes = 64 * 1024;
const QLatin1String kPortalSubdir("xdg-desktop-portal");
const QLatin1String kRecordName("state.json");
const QLatin1String kBackupName("original-portals.conf");
const QLatin1String kLockName("lock");

QString L(const char* s) { return QString::fromLatin1(s); }

QString join(const QString& a, const QString& b) { return QDir::cleanPath(a + QLatin1Char('/') + b); }

QStringList splitDirs(const QString& value, const QStringList& fallback)
{
    if(value.isEmpty()) {
        return fallback;
    }
    QStringList out;
    const QStringList parts = value.split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for(const QString& p : parts) {
        if(p.startsWith(QLatin1Char('/'))) {  // the spec ignores relative entries
            out << QDir::cleanPath(p);
        }
    }
    return out.isEmpty() ? fallback : out;
}

QString sha256(const QByteArray& data) { return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()); }

// Reads a small regular file. `ok` is false when it exists but cannot be read; `tooBig` when it is larger than the limit.
QByteArray readSmall(const QString& path, bool* ok, bool* tooBig = nullptr)
{
    *ok = false;
    if(tooBig) {
        *tooBig = false;
    }
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    if(f.size() > kMaxConfBytes) {
        if(tooBig) {
            *tooBig = true;
        }
        return {};
    }
    const QByteArray data = f.read(kMaxConfBytes + 1);
    if(f.error() != QFileDevice::NoError || data.size() > kMaxConfBytes) {
        return {};
    }
    *ok = true;
    return data;
}

bool lexists(const QString& path) { return QFileInfo(path).isSymLink() || QFileInfo::exists(path); }

bool writeAtomic(const QString& path, const QByteArray& data, QFileDevice::Permissions perms)
{
    QSaveFile f(path);
    f.setDirectWriteFallback(false);
    if(!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    if(f.write(data) != data.size() || !f.commit()) {
        f.cancelWriting();
        return false;
    }
    return QFile::setPermissions(path, perms);
}

const QFileDevice::Permissions kPublicFile = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadGroup | QFileDevice::ReadOther;
const QFileDevice::Permissions kPrivateFile = QFileDevice::ReadOwner | QFileDevice::WriteOwner;

struct Record {
    bool present = false;
    bool corrupt = false;
    QString target;
    bool existedBefore = false;   // the target file existed (so a backup was made)
    bool createdDir = false;      // we created <config>/xdg-desktop-portal
    QString originalSha, writtenSha, baseSource, baseSha;
    QString profile;              // valid profile name or empty (records written before the profile existed have none)
    int originalPerms = 0;
};

QString recordPath(const Dirs& d) { return join(d.stateDir, kRecordName); }
QString backupPath(const Dirs& d) { return join(d.stateDir, kBackupName); }

Record readRecord(const Dirs& d)
{
    Record r;
    if(!QFileInfo::exists(recordPath(d))) {
        return r;
    }
    bool ok = false;
    const QByteArray raw = readSmall(recordPath(d), &ok);
    const QJsonDocument doc = QJsonDocument::fromJson(raw);
    if(!ok || !doc.isObject()) {
        r.corrupt = true;
        return r;
    }
    const QJsonObject o = doc.object();
    r.target = o.value(L("target")).toString();
    r.existedBefore = o.value(L("existedBefore")).toBool();
    r.createdDir = o.value(L("createdDir")).toBool();
    r.originalSha = o.value(L("originalSha")).toString();
    r.writtenSha = o.value(L("writtenSha")).toString();
    r.baseSource = o.value(L("baseSource")).toString();
    r.baseSha = o.value(L("baseSha")).toString();
    r.originalPerms = o.value(L("originalPerms")).toInt();
    const QString profile = o.value(L("profile")).toString();
    r.profile = isValidProfileName(profile) ? profile : QString();   // a hostile/garbled value is the same as none
    if(r.target.isEmpty() || !r.target.startsWith(QLatin1Char('/')) || r.writtenSha.size() != 64 || (r.existedBefore && r.originalSha.size() != 64)) {
        r.corrupt = true;
        return r;
    }
    r.present = true;
    return r;
}

bool writeRecord(const Dirs& d, const Record& r)
{
    QJsonObject o;
    o.insert(L("version"), 1);
    o.insert(L("target"), r.target);
    o.insert(L("existedBefore"), r.existedBefore);
    o.insert(L("createdDir"), r.createdDir);
    o.insert(L("originalSha"), r.originalSha);
    o.insert(L("writtenSha"), r.writtenSha);
    o.insert(L("baseSource"), r.baseSource);
    o.insert(L("baseSha"), r.baseSha);
    o.insert(L("originalPerms"), r.originalPerms);
    if(!r.profile.isEmpty()) {
        o.insert(L("profile"), r.profile);
    }
    o.insert(L("when"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    return writeAtomic(recordPath(d), QJsonDocument(o).toJson(QJsonDocument::Indented), kPrivateFile);
}

void removeRecord(const Dirs& d)
{
    QFile::remove(recordPath(d));
    QFile::remove(backupPath(d));
}

QString currentSha(const QString& path)  // empty when the file does not exist or cannot be read
{
    bool ok = false;
    const QByteArray data = readSmall(path, &ok);
    return ok ? sha256(data) : QString();
}

QString userPortalDir(const Dirs& d) { return join(d.configHome, kPortalSubdir); }

Health healthOf(const Dirs& d)
{
    Health h;
    h.portalPath = join(d.portalDir, QString::fromLatin1(kPortalName) + QLatin1String(".portal"));
    h.portalFile = QFileInfo(h.portalPath).isFile();
    const QString serviceName = QString::fromLatin1(kBusName) + QLatin1String(".service");
    for(const QString& dir : d.serviceDirs) {
        const QString p = join(dir, serviceName);
        if(QFileInfo(p).isFile()) {  // the bus uses the FIRST one it finds
            h.servicePath = p;
            h.serviceFile = true;
            break;
        }
    }
    if(h.serviceFile) {
        bool ok = false;
        const QByteArray raw = readSmall(h.servicePath, &ok);
        const QList<QByteArray> lines = raw.split('\n');
        for(const QByteArray& line : lines) {
            if(line.startsWith("Exec=")) {
                const QString exec = QString::fromUtf8(line.mid(5)).trimmed();
                h.backendPath = exec.section(QLatin1Char(' '), 0, 0);  // the bus splits at blanks, no shell
                break;
            }
        }
        const QFileInfo bi(h.backendPath);
        h.backendExecutable = !h.backendPath.isEmpty() && bi.isAbsolute() && bi.isFile() && bi.isExecutable();
    }
    return h;
}

// The file we edit: the portal's own pick when it lives in the user's directory, else <config home>/xdg-desktop-portal/portals.conf.
QString targetFor(const Dirs& d, const QString& effective)
{
    const QString userDir = userPortalDir(d) + QLatin1Char('/');
    if(!effective.isEmpty() && effective.startsWith(userDir)) {
        return effective;
    }
    return join(userPortalDir(d), QLatin1String("portals.conf"));
}

struct Lock {
    QLockFile file;
    bool held = false;
    explicit Lock(const Dirs& d) : file(join(d.stateDir, kLockName))
    {
        QDir().mkpath(d.stateDir);
        QFile::setPermissions(d.stateDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        file.setStaleLockTime(30000);
        held = file.tryLock(3000);
        stateDir = d.stateDir;
    }
    ~Lock()
    {
        file.unlock();
        // an operation that changed nothing leaves nothing behind (rmdir fails, harmlessly, while the record or the backup is there)
        QDir().rmdir(stateDir);
        QDir().rmdir(QFileInfo(stateDir).absolutePath());
    }
    QString stateDir;
};

Result refuse(const char* code, const QString& detail = {}) { return {Outcome::Refused, L(code), detail, {}, false}; }
Result fail(const char* code, const QString& detail = {}) { return {Outcome::Error, L(code), detail, {}, false}; }

// A lock we could not take: another process holds it (busy), or WE cannot create it (no permission / no state directory: nothing can be recorded, so
// nothing is changed).
Result lockFailed(const Lock& lock)
{
    return lock.file.error() == QLockFile::LockFailedError ? refuse("busy") : fail("state-write-failed", lock.stateDir);
}

void rmdirIfEmpty(const QString& dir) { QDir().rmdir(dir); }

}  // namespace

bool isValidProfileName(const QString& name)
{
    static const QRegularExpression re(QStringLiteral("\\A[A-Za-z0-9_][A-Za-z0-9_-]{0,63}\\z"));   // \z, not $: a trailing newline must not pass
    return re.match(name).hasMatch();
}

Dirs Dirs::fromEnvironment()
{
    Dirs d;
    const QString home = QDir::homePath();
    const auto env = [](const char* name) { return qEnvironmentVariable(name); };
    d.configHome = env("XDG_CONFIG_HOME").startsWith(QLatin1Char('/')) ? QDir::cleanPath(env("XDG_CONFIG_HOME")) : join(home, L(".config"));
    d.configDirs = splitDirs(env("XDG_CONFIG_DIRS"), {L("/etc/xdg")});
    d.dataHome = env("XDG_DATA_HOME").startsWith(QLatin1Char('/')) ? QDir::cleanPath(env("XDG_DATA_HOME")) : join(home, L(".local/share"));
    d.dataDirs = splitDirs(env("XDG_DATA_DIRS"), {L("/usr/local/share"), L("/usr/share")});
    const QString stateHome = env("XDG_STATE_HOME").startsWith(QLatin1Char('/')) ? QDir::cleanPath(env("XDG_STATE_HOME")) : join(home, L(".local/state"));
    d.stateDir = join(stateHome, L("explorerqt/portal-optin"));
    d.sysConfDir = L("/etc");
    d.dataDir = L("/usr/share");
#ifdef EXPLORER_TEST_HOOKS
    const QString root = env("EXPLORERQT_PORTAL_SYSROOT");
    if(root.startsWith(QLatin1Char('/'))) {
        d.sysConfDir = join(root, L("etc"));
        d.dataDir = join(root, L("usr/share"));
    }
#endif
    d.portalDir = join(d.dataDir, L("xdg-desktop-portal/portals"));
    d.serviceDirs << join(d.dataHome, L("dbus-1/services"));
    for(const QString& p : std::as_const(d.dataDirs)) {
        d.serviceDirs << join(p, L("dbus-1/services"));
    }
    d.serviceDirs << join(d.dataDir, L("dbus-1/services"));
    const QStringList desk = env("XDG_CURRENT_DESKTOP").toLower().split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for(const QString& x : desk) {
        d.desktops << x.trimmed();
    }
    d.desktops.removeAll(QString());
    return d;
}

QStringList searchOrder(const Dirs& d)
{
    QStringList locations;
    locations << d.configHome << d.configDirs << d.sysConfDir << d.dataHome << d.dataDirs << d.dataDir;
    QStringList out;
    for(const QString& loc : std::as_const(locations)) {
        const QString base = join(loc, kPortalSubdir);
        for(const QString& desktop : d.desktops) {
            out << join(base, desktop + QLatin1String("-portals.conf"));
        }
        out << join(base, QLatin1String("portals.conf"));
    }
    QStringList unique;  // the portal does not look at a directory twice (/usr/share is in XDG_DATA_DIRS and is also the compiled-in one)
    for(const QString& p : std::as_const(out)) {
        if(!unique.contains(p)) {
            unique << p;
        }
    }
    return unique;
}

QString effectiveConf(const Dirs& d)
{
    const QStringList order = searchOrder(d);
    for(const QString& p : order) {
        if(QFileInfo(p).isFile()) {
            return p;
        }
    }
    return {};
}

QByteArray withFileChooser(const QByteArray& text, QString* error)
{
    if(error) {
        error->clear();
    }
    QList<QByteArray> lines = text.split('\n');
    const bool crlf = !text.isEmpty() && text.contains("\r\n");
    const QByteArray eol = crlf ? QByteArray("\r") : QByteArray();
    QByteArray section;
    int lastKeyInPreferred = -1, lastPreferredHeader = -1, keyLine = -1;
    QByteArray previous, defaultValue;
    for(int i = 0; i < lines.size(); ++i) {
        const QByteArray t = lines.at(i).trimmed();
        if(t.isEmpty() || t.startsWith('#') || t.startsWith(';')) {
            continue;
        }
        if(t.startsWith('[') && t.endsWith(']')) {
            section = t.mid(1, t.size() - 2).trimmed();
            if(section == "preferred") {
                lastPreferredHeader = i;
                lastKeyInPreferred = i;
            }
            continue;
        }
        if(section != "preferred") {
            continue;
        }
        lastKeyInPreferred = i;
        const int eq = t.indexOf('=');
        if(eq < 0) {
            continue;
        }
        const QByteArray key = t.left(eq).trimmed();
        const QByteArray value = t.mid(eq + 1).trimmed();
        if(key == kFileChooserKey) {
            keyLine = i;  // GKeyFile: the last one wins
            previous = value;
        } else if(key == "default") {
            defaultValue = value;
        }
    }
    const auto tokens = [](const QByteArray& v) {
        QStringList out;
        const QStringList parts = QString::fromUtf8(v).split(QLatin1Char(';'));
        for(const QString& p : parts) {
            if(!p.trimmed().isEmpty()) {
                out << p.trimmed();
            }
        }
        return out;
    };
    QStringList list = tokens(previous);
    if(list.isEmpty()) {
        list = tokens(defaultValue);
    }
    if(list.contains(QLatin1String("none"))) {
        if(error) {
            *error = L("file-chooser-none");
        }
        return {};
    }
    const QString mine = QString::fromLatin1(kPortalName);
    if(keyLine >= 0 && !list.isEmpty() && list.first() == mine) {
        return text;  // already ours: nothing to change
    }
    list.removeAll(mine);
    if(list.isEmpty()) {
        list << QLatin1String("gtk");
    }
    list.prepend(mine);
    const QByteArray newLine = QByteArray(kFileChooserKey) + '=' + list.join(QLatin1Char(';')).toUtf8() + ';' + eol;
    if(keyLine >= 0) {
        lines[keyLine] = newLine;
    } else if(lastKeyInPreferred >= 0) {
        // after the last non-blank line of the section (it may be followed by comments that belong to the next section: stay before blanks)
        lines.insert(lastKeyInPreferred + 1, newLine);
    } else {
        while(!lines.isEmpty() && lines.last().trimmed().isEmpty()) {
            lines.removeLast();
        }
        lines << (QByteArray("[preferred]") + eol) << newLine << QByteArray();
    }
    (void)lastPreferredHeader;
    return lines.join('\n');
}

namespace {

// One sentence per code. `text` is the source key of the catalogues (pt-BR, the app's source language); `english` is the same sentence in English,
// what the command line prints: explorerqt-portal loads no catalogue (it is QtCore + QtDBus only), and English is the default language of the app.
// portal/tests/test_optin.py keeps `english` equal to the English catalogue.
struct CodeText { const char* code; const char* text; const char* english; };

const CodeText* findCodeText(const QString& code)
{
    static const CodeText kTexts[] = {
        {"enabled", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Ativado: o diálogo do ExplorerQt será usado pelos apps que usam o portal depois do reinício do portal."),
         "Enabled: the ExplorerQt dialog will be used by apps that use the portal after the portal restarts."},
        {"disabled", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Desativado: o arquivo de configuração voltou ao que era."),
         "Disabled: the configuration file is back to what it was."},
        {"already-enabled", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Já estava ativado."),
         "It was already enabled."},
        {"already-configured", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "O portals.conf já começa com explorerqt na linha do FileChooser (feito à mão); nada foi gravado, nada será desfeito por nós."),
         "portals.conf already starts with explorerqt on the FileChooser line (done by hand); nothing was written, and we will not undo anything."},
        {"not-enabled", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Não estava ativado; nada a desfazer."),
         "It was not enabled; nothing to undo."},
        {"forgotten", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "O registro do ExplorerQt foi apagado; o portals.conf não foi tocado."),
         "The ExplorerQt record was deleted; portals.conf was not touched."},
        {"files-not-installed", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Os arquivos do sistema (.portal, .service e o executável do backend) não estão todos instalados: instale o pacote .deb ou rode scripts/portal-system-files.sh install."),
         "Not all of the system files (.portal, .service and the backend executable) are installed: install the .deb package or run scripts/portal-system-files.sh install."},
        {"modified-by-others", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "O portals.conf foi alterado depois da nossa gravação; recusamos mexer nele. Revise-o à mão e, depois, use --forget."),
         "portals.conf was changed after we wrote it; we refuse to touch it. Review it by hand and then use --forget."},
        {"target-is-symlink", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "O portals.conf é um link simbólico (gerenciado por outra ferramenta); recusamos substituí-lo."),
         "portals.conf is a symbolic link (managed by another tool); we refuse to replace it."},
        {"target-unreadable", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Não foi possível ler o portals.conf."),
         "portals.conf couldn't be read."},
        {"target-too-large", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "O portals.conf tem mais de 64 KiB; recusamos editá-lo."),
         "portals.conf is larger than 64 KiB; we refuse to edit it."},
        {"config-dir-not-a-directory", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "~/.config/xdg-desktop-portal existe mas não é uma pasta."),
         "~/.config/xdg-desktop-portal exists but is not a folder."},
        {"file-chooser-none", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "A configuração tem FileChooser=none (o usuário desligou o seletor de arquivos); recusamos mudar isso."),
         "The configuration has FileChooser=none (the user turned the file chooser off); we refuse to change that."},
        {"no-record", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Não há registro do ExplorerQt para esquecer."),
         "There is no ExplorerQt record to forget."},
        {"stale-record", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "O registro do ExplorerQt estava obsoleto (o arquivo já voltou ao que era) e foi apagado."),
         "The ExplorerQt record was stale (the file had already gone back to what it was) and was deleted."},
        {"profile-updated", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "O diálogo dos outros aplicativos passa a usar o perfil indicado; o portals.conf não foi tocado."),
         "The dialog of other applications now uses the given profile; portals.conf was not touched."},
        {"invalid-profile", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Nome de perfil inválido (use só letras, números, _ e -)."),
         "Invalid profile name (use only letters, digits, _ and -)."},
        {"busy", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Outro processo está ativando/desativando o portal agora; tente de novo."),
         "Another process is enabling/disabling the portal right now; try again."},
        {"backup-failed", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Não foi possível gravar a cópia de segurança do portals.conf; nada foi alterado."),
         "The backup copy of portals.conf couldn't be written; nothing was changed."},
        {"write-failed", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Não foi possível gravar o portals.conf; nada foi alterado."),
         "portals.conf couldn't be written; nothing was changed."},
        {"state-write-failed", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "Não foi possível gravar o registro do ExplorerQt; nada foi alterado."),
         "The ExplorerQt record couldn't be written; nothing was changed."},
        {"state-corrupt", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "O registro do ExplorerQt está ilegível; apague-o com --forget depois de conferir o portals.conf."),
         "The ExplorerQt record is unreadable; delete it with --forget after checking portals.conf."},
        {"restore-failed", QT_TRANSLATE_NOOP("ExplorerPortalOptIn", "A cópia de segurança não confere com o registro; o portals.conf não foi tocado."),
         "The backup copy doesn't match the record; portals.conf was not touched."},
    };
    for(const CodeText& t : kTexts) {
        if(code == QLatin1String(t.code)) {
            return &t;
        }
    }
    return nullptr;
}

}  // namespace

QString codeText(const QString& code)
{
    const CodeText* t = findCodeText(code);
    return t ? QCoreApplication::translate("ExplorerPortalOptIn", t->text) : code;
}

QString codeTextEnglish(const QString& code)
{
    const CodeText* t = findCodeText(code);
    return t ? QString::fromUtf8(t->english) : code;
}

Status status(const Dirs& d)
{
    Status s;
    s.health = healthOf(d);
    s.effectiveConf = effectiveConf(d);
    s.targetConf = targetFor(d, s.effectiveConf);
    const Record r = readRecord(d);
    if(r.corrupt) {
        s.problem = L("state-corrupt");
        return s;
    }
    if(!r.present) {
        return s;
    }
    s.recordedTarget = r.target;
    s.targetConf = r.target;
    s.profile = r.profile;
    const QString cur = currentSha(r.target);
    if(cur == r.writtenSha) {
        s.mode = Mode::Enabled;
        if(!r.baseSource.isEmpty() && QFileInfo(r.baseSource).isFile() && currentSha(r.baseSource) != r.baseSha) {
            s.baseSourceChanged = true;
        }
    } else if(r.existedBefore ? cur == r.originalSha : !lexists(r.target)) {
        s.mode = Mode::Stale;
    } else {
        s.mode = Mode::ModifiedByOthers;
        s.problem = L("modified-by-others");
    }
    return s;
}

Result enable(const Dirs& d, const QString& profile)
{
    Lock lock(d);
    if(!lock.held) {
        return lockFailed(lock);
    }
    const Record rec = readRecord(d);
    if(rec.corrupt) {
        return fail("state-corrupt", recordPath(d));
    }
    if(rec.present) {
        const Status st = status(d);
        if(st.mode == Mode::Enabled) {
            return {Outcome::NoChange, L("already-enabled"), rec.target, rec.target, false};
        }
        if(st.mode == Mode::ModifiedByOthers) {
            return refuse("modified-by-others", rec.target);
        }
        removeRecord(d);  // Stale: nothing of ours is active; start again
    }
    const Health h = healthOf(d);
    if(!h.ok()) {
        QStringList missing;
        if(!h.portalFile) {
            missing << h.portalPath;
        }
        if(!h.serviceFile) {
            missing << join(d.dataDir, L("dbus-1/services/") + QString::fromLatin1(kBusName) + L(".service"));
        } else if(!h.backendExecutable) {
            missing << h.backendPath;
        }
        return refuse("files-not-installed", missing.join(QLatin1Char('\n')));
    }

    const QString eff = effectiveConf(d);
    const QString target = targetFor(d, eff);
    const QString dir = userPortalDir(d);
    if(lexists(dir) && !QFileInfo(dir).isDir()) {
        return refuse("config-dir-not-a-directory", dir);
    }
    if(QFileInfo(target).isSymLink()) {
        return refuse("target-is-symlink", target);
    }
    const bool existed = QFileInfo::exists(target);
    QByteArray base;
    QString baseSource;
    bool ok = true, tooBig = false;
    QByteArray original;
    int originalPerms = 0;
    if(existed) {
        original = readSmall(target, &ok, &tooBig);
        if(!ok) {
            return refuse(tooBig ? "target-too-large" : "target-unreadable", target);
        }
        base = original;
        originalPerms = int(QFile::permissions(target));
    } else if(!eff.isEmpty()) {
        base = readSmall(eff, &ok, &tooBig);
        if(!ok) {
            return refuse(tooBig ? "target-too-large" : "target-unreadable", eff);
        }
        baseSource = eff;
    }
    QString err;
    QByteArray text = withFileChooser(base, &err);
    if(!err.isEmpty()) {
        return refuse(err.toLatin1().constData(), existed ? target : eff);
    }
    if(existed && text == base) {
        return {Outcome::NoChange, L("already-configured"), target, target, false};
    }
    if(!existed) {
        text = QByteArray("# Criado por ExplorerQt (explorerqt-portal --enable). Desfazer: explorerqt-portal --disable.\n") + text;
    }

    Record out;
    out.present = true;
    out.target = target;
    out.existedBefore = existed;
    out.createdDir = !QFileInfo(dir).isDir();
    out.originalSha = existed ? sha256(original) : QString();
    out.writtenSha = sha256(text);
    out.baseSource = baseSource;
    out.baseSha = baseSource.isEmpty() ? QString() : sha256(base);
    out.originalPerms = originalPerms;
    out.profile = isValidProfileName(profile) ? profile : QString();

    if(existed) {  // never replace a file of the user without a verified copy
        if(!writeAtomic(backupPath(d), original, kPrivateFile) || currentSha(backupPath(d)) != out.originalSha) {
            QFile::remove(backupPath(d));
            return fail("backup-failed", backupPath(d));
        }
    }
    if(!writeRecord(d, out)) {  // the record goes first: a crash after it is a Stale record, never an unexplained change
        removeRecord(d);
        return fail("state-write-failed", recordPath(d));
    }
    if(!QDir().mkpath(dir)) {
        removeRecord(d);
        return fail("write-failed", dir);
    }
    if(!writeAtomic(target, text, kPublicFile)) {
        removeRecord(d);
        if(out.createdDir) {
            rmdirIfEmpty(dir);
        }
        return fail("write-failed", target);
    }
    return {Outcome::Done, L("enabled"), target, target, true};
}

QString recordedProfile(const Dirs& d)
{
    // The backend calls this for every request: a regular file only (a FIFO at that path must not block the backend), size-limited by readSmall.
    const QFileInfo fi(recordPath(d));
    if(!fi.isFile()) {
        return {};
    }
    const Record r = readRecord(d);
    return r.present ? r.profile : QString();
}

Result setProfile(const Dirs& d, const QString& profile)
{
    if(!isValidProfileName(profile)) {
        return refuse("invalid-profile");
    }
    Lock lock(d);
    if(!lock.held) {
        return lockFailed(lock);
    }
    Record r = readRecord(d);
    if(r.corrupt) {
        return fail("state-corrupt", recordPath(d));
    }
    if(!r.present) {
        return refuse("no-record");
    }
    const Status st = status(d);
    if(st.mode == Mode::Stale) {
        return refuse("not-enabled", r.target);   // nothing of ours is active: the page offers Ativar, not this
    }
    if(r.profile == profile) {
        return {Outcome::NoChange, L("already-enabled"), r.target, {}, false};
    }
    r.profile = profile;
    if(!writeRecord(d, r)) {   // atomic (QSaveFile): a failure leaves the old record as it was
        return fail("state-write-failed", recordPath(d));
    }
    return {Outcome::Done, L("profile-updated"), r.target, {}, false};   // portals.conf is not touched and no restart is needed: the backend reads this at every request
}

Result disable(const Dirs& d)
{
    Lock lock(d);
    if(!lock.held) {
        return lockFailed(lock);
    }
    const Record r = readRecord(d);
    if(r.corrupt) {
        return fail("state-corrupt", recordPath(d));
    }
    if(!r.present) {
        return {Outcome::NoChange, L("not-enabled"), {}, {}, false};
    }
    const Status st = status(d);
    if(st.mode == Mode::ModifiedByOthers) {
        return refuse("modified-by-others", r.target);
    }
    if(st.mode == Mode::Stale) {
        removeRecord(d);
        return {Outcome::NoChange, L("stale-record"), r.target, {}, false};
    }
    if(QFileInfo(r.target).isSymLink()) {
        return refuse("target-is-symlink", r.target);
    }
    const QString dir = QFileInfo(r.target).absolutePath();
    if(r.existedBefore) {
        bool ok = false;
        const QByteArray original = readSmall(backupPath(d), &ok);
        if(!ok || sha256(original) != r.originalSha) {
            return fail("restore-failed", backupPath(d));
        }
        const QFileDevice::Permissions perms = r.originalPerms ? QFileDevice::Permissions(r.originalPerms) : kPublicFile;
        if(!writeAtomic(r.target, original, perms)) {
            return fail("write-failed", r.target);
        }
    } else {
        if(!QFile::remove(r.target)) {
            return fail("write-failed", r.target);
        }
        if(r.createdDir) {
            rmdirIfEmpty(dir);
        }
    }
    removeRecord(d);
    return {Outcome::Done, L("disabled"), r.target, r.target, true};
}

Result forget(const Dirs& d)
{
    Lock lock(d);
    if(!lock.held) {
        return lockFailed(lock);
    }
    const Record r = readRecord(d);
    if(!r.present && !r.corrupt) {
        return {Outcome::NoChange, L("no-record"), {}, {}, false};
    }
    removeRecord(d);
    return {Outcome::NoChange, L("forgotten"), r.target, {}, false};
}

}  // namespace ExplorerPortalOptIn
