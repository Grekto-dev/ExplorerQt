// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerdefaultfm.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>

#include <gio/gdesktopappinfo.h>
#include <gio/gio.h>

#include <sys/stat.h>

namespace ExplorerDefaultFm {

const char* const kTypes[] = {kFolderType, nullptr};

namespace {

constexpr qint64 kMaxFileBytes = 256 * 1024;   // a mimeapps.list is a few KiB; a bigger one is not something to rewrite blindly
const QLatin1String kDefaultGroup("Default Applications");
const QLatin1String kAddedGroup("Added Associations");
const QLatin1String kRemovedGroup("Removed Associations");
const QLatin1String kRecordName("default-fm-backup.json");
const QLatin1String kLockName("default-fm.lock");

QStringList typeList() {
    QStringList out;
    for(const char* const* t = kTypes; *t; ++t) out << QString::fromLatin1(*t);
    return out;
}

QString sha256Hex(const QByteArray& data) { return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()); }

// ---------------------------------------------------------------------------------------------------------------------------------------------
// GIO
AppRef appById(const QString& id) {
    AppRef ref;
    ref.id = id;
    if(id.isEmpty()) return ref;
    GDesktopAppInfo* info = g_desktop_app_info_new(id.toUtf8().constData());
    if(info) {
        ref.installed = true;
        ref.name = QString::fromUtf8(g_app_info_get_name(G_APP_INFO(info)));
        g_object_unref(info);
    }
    return ref;
}

AppRef effectiveDefault(const QString& type) {
    GAppInfo* app = g_app_info_get_default_for_type(type.toUtf8().constData(), FALSE);
    if(!app) return {};
    AppRef ref;
    const char* id = g_app_info_get_id(app);
    ref.id = id ? QString::fromUtf8(id) : QString();
    ref.name = QString::fromUtf8(g_app_info_get_name(app));
    ref.installed = true;
    g_object_unref(app);
    return ref;
}

// The launcher of this application and the program it starts: both must exist, else setting it as the default would make folders unopenable.
struct SelfCheck { AppRef self; QString problem; QString detail; };

SelfCheck checkSelf(const QString& appId) {
    SelfCheck out;
    out.self.id = appId;
    GDesktopAppInfo* info = appId.isEmpty() ? nullptr : g_desktop_app_info_new(appId.toUtf8().constData());
    if(!info) {
        // GLib refuses an entry whose program (Exec / TryExec) does not exist: tell that apart from a launcher that is not there at all
        const QString file = appId.isEmpty() ? QString() : QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("applications/") + appId);
        if(file.isEmpty()) {
            out.problem = QStringLiteral("no-desktop-file");
            out.detail = appId;
            return out;
        }
        out.problem = QStringLiteral("exec-missing");
        out.detail = file;
        GKeyFile* kf = g_key_file_new();
        if(g_key_file_load_from_file(kf, file.toUtf8().constData(), G_KEY_FILE_NONE, nullptr)) {
            gchar* exec = g_key_file_get_string(kf, "Desktop Entry", "Exec", nullptr);
            if(exec) {
                gchar* program = nullptr;
                gint argc = 0;
                gchar** argv = nullptr;
                if(g_shell_parse_argv(exec, &argc, &argv, nullptr) && argc > 0) program = g_strdup(argv[0]);
                g_strfreev(argv);
                if(program) out.detail = QString::fromUtf8(program);
                g_free(program);
                g_free(exec);
            }
        }
        g_key_file_free(kf);
        return out;
    }
    out.self.installed = true;
    out.self.name = QString::fromUtf8(g_app_info_get_name(G_APP_INFO(info)));
    const char* exe = g_app_info_get_executable(G_APP_INFO(info));
    const QString program = exe ? QString::fromUtf8(exe) : QString();
    g_object_unref(info);
    bool found = false;
    if(program.startsWith(QLatin1Char('/'))) {
        const QFileInfo fi(program);
        found = fi.isFile() && fi.isExecutable();
    } else if(!program.isEmpty()) {
        found = !QStandardPaths::findExecutable(program).isEmpty();
    }
    if(!found) {
        out.problem = QStringLiteral("exec-missing");
        out.detail = program;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// the file
struct FileState {
    bool exists = false;
    QByteArray bytes;
    QFileDevice::Permissions mode;
    QString problem;   // refusal code when it cannot be rewritten
    QString sha() const { return exists ? sha256Hex(bytes) : QString(); }
};

// Reads the file and decides whether it is safe to REPLACE it (GLib, and we, write a new file and rename it over the old one).
FileState readFile(const QString& path) {
    FileState st;
    const QFileInfo dir(QFileInfo(path).absolutePath());
    struct stat sb;
    if(::lstat(QFile::encodeName(path).constData(), &sb) == 0) {
        if(S_ISLNK(sb.st_mode)) { st.problem = QStringLiteral("mimeapps-symlink"); return st; }   // would be replaced by a regular file
        if(!S_ISREG(sb.st_mode)) { st.problem = QStringLiteral("mimeapps-not-file"); return st; }
        const QFileInfo fi(path);
        if(!fi.isWritable()) { st.problem = QStringLiteral("mimeapps-readonly"); return st; }   // a chmod a-w says "do not touch": GLib would still replace it
        if(fi.size() > kMaxFileBytes) { st.problem = QStringLiteral("mimeapps-too-large"); return st; }
        QFile f(path);
        if(!f.open(QIODevice::ReadOnly)) { st.problem = QStringLiteral("mimeapps-readonly"); return st; }
        st.bytes = f.readAll();
        st.exists = true;
        st.mode = fi.permissions();
    }
    if(!dir.exists()) {
        // the folder does not exist yet: GLib creates it; we only check that its parent could hold it
        if(!QFileInfo(dir.absolutePath()).isWritable()) st.problem = QStringLiteral("config-dir-unwritable");
    } else if(!dir.isDir() || !dir.isWritable()) {
        st.problem = QStringLiteral("config-dir-unwritable");   // a directory without write permission: no file can be replaced in it
    }
    return st;
}

bool writeAtomically(const QString& path, const QByteArray& bytes, QFileDevice::Permissions mode) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    f.setDirectWriteFallback(false);
    if(!f.open(QIODevice::WriteOnly)) return false;
    if(f.write(bytes) != bytes.size()) { f.cancelWriting(); return false; }
    if(!f.commit()) return false;
    if(mode) QFile::setPermissions(path, mode);
    return true;
}

// Puts a file back as it was: its bytes, or no file at all.
bool restoreFile(const QString& path, bool existed, const QByteArray& bytes, QFileDevice::Permissions mode) {
    if(!existed) return !QFileInfo::exists(path) || QFile::remove(path);
    return writeAtomically(path, bytes, mode);
}

// ---------------------------------------------------------------------------------------------------------------------------------------------
// the record
struct TypeRecord {
    bool defaultFound = false, addedFound = false, removedFound = false;
    QString defaultRaw, addedRaw, removedRaw;
    QString effectiveId;   // who the default was before (GIO), explicit or not
};

struct Record {
    bool valid = false;
    QString appId;
    bool fileExisted = false;
    QByteArray fileBytes;
    QString shaBefore, shaAfter;   // shaAfter empty = the change did not finish (or the module crashed in the middle)
    int mode = 0;
    QMap<QString, TypeRecord> types;
};

QString recordPath(const Environment& env) { return QDir::cleanPath(env.stateDir + QLatin1Char('/') + kRecordName); }

QJsonObject toJson(const Record& r) {
    QJsonObject o;
    o.insert(QStringLiteral("version"), 1);
    o.insert(QStringLiteral("appId"), r.appId);
    o.insert(QStringLiteral("fileExisted"), r.fileExisted);
    o.insert(QStringLiteral("fileBase64"), QString::fromLatin1(r.fileBytes.toBase64()));
    o.insert(QStringLiteral("sha256Before"), r.shaBefore);
    o.insert(QStringLiteral("sha256After"), r.shaAfter);
    o.insert(QStringLiteral("mode"), r.mode);
    QJsonObject types;
    for(auto it = r.types.cbegin(); it != r.types.cend(); ++it) {
        QJsonObject t;
        t.insert(QStringLiteral("defaultFound"), it->defaultFound);
        t.insert(QStringLiteral("default"), it->defaultRaw);
        t.insert(QStringLiteral("addedFound"), it->addedFound);
        t.insert(QStringLiteral("added"), it->addedRaw);
        t.insert(QStringLiteral("removedFound"), it->removedFound);
        t.insert(QStringLiteral("removed"), it->removedRaw);
        t.insert(QStringLiteral("effectiveId"), it->effectiveId);
        types.insert(it.key(), t);
    }
    o.insert(QStringLiteral("types"), types);
    return o;
}

bool saveRecord(const Environment& env, const Record& r) {
    QDir().mkpath(env.stateDir);
    QSaveFile f(recordPath(env));
    f.setDirectWriteFallback(false);
    if(!f.open(QIODevice::WriteOnly)) return false;
    const QByteArray data = QJsonDocument(toJson(r)).toJson(QJsonDocument::Indented);
    if(f.write(data) != data.size()) { f.cancelWriting(); return false; }
    if(!f.commit()) return false;
    QFile::setPermissions(recordPath(env), QFile::ReadOwner | QFile::WriteOwner);
    return true;
}

// `unreadable` is set when a file is there but is not a record this version understands.
Record loadRecord(const Environment& env, bool* unreadable = nullptr) {
    Record r;
    if(unreadable) *unreadable = false;
    QFile f(recordPath(env));
    if(!f.exists()) return r;
    if(!f.open(QIODevice::ReadOnly) || f.size() > 2 * kMaxFileBytes) { if(unreadable) *unreadable = true; return r; }
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    const QJsonObject o = doc.object();
    if(!doc.isObject() || o.value(QStringLiteral("version")).toInt() != 1 || !o.value(QStringLiteral("types")).isObject()) {
        if(unreadable) *unreadable = true;
        return r;
    }
    r.appId = o.value(QStringLiteral("appId")).toString();
    r.fileExisted = o.value(QStringLiteral("fileExisted")).toBool();
    r.fileBytes = QByteArray::fromBase64(o.value(QStringLiteral("fileBase64")).toString().toLatin1());
    r.shaBefore = o.value(QStringLiteral("sha256Before")).toString();
    r.shaAfter = o.value(QStringLiteral("sha256After")).toString();
    r.mode = o.value(QStringLiteral("mode")).toInt();
    const QJsonObject types = o.value(QStringLiteral("types")).toObject();
    for(auto it = types.begin(); it != types.end(); ++it) {
        const QJsonObject t = it.value().toObject();
        TypeRecord tr;
        tr.defaultFound = t.value(QStringLiteral("defaultFound")).toBool();
        tr.defaultRaw = t.value(QStringLiteral("default")).toString();
        tr.addedFound = t.value(QStringLiteral("addedFound")).toBool();
        tr.addedRaw = t.value(QStringLiteral("added")).toString();
        tr.removedFound = t.value(QStringLiteral("removedFound")).toBool();
        tr.removedRaw = t.value(QStringLiteral("removed")).toString();
        tr.effectiveId = t.value(QStringLiteral("effectiveId")).toString();
        r.types.insert(it.key(), tr);
    }
    r.valid = !r.appId.isEmpty() && !r.types.isEmpty();
    if(!r.valid && unreadable) *unreadable = true;
    return r;
}

QString joinIds(const QStringList& ids) { return ids.isEmpty() ? QString() : ids.join(QLatin1Char(';')) + QLatin1Char(';'); }

// Is the entry (a list of ids) usable: at least one of them is installed. An entry that names only gone applications is not written back.
bool anyInstalled(const QString& raw) {
    for(const QString& id : MimeappsText::ids(raw)) if(appById(id).installed) return true;
    return false;
}

QString pathFor(const Environment& env) { return env.mimeappsPath; }

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------------------------------
namespace MimeappsText {

namespace {
struct Parsed {
    QList<QByteArray> lines;
    QList<QByteArray> groupOf;   // group of each line ("" before the first header); header lines belong to their own group
    QList<bool> isKey;
    QList<QByteArray> keyOf;
};

Parsed parse(const QByteArray& file) {
    Parsed p;
    p.lines = file.split('\n');
    QByteArray group;
    for(const QByteArray& line : std::as_const(p.lines)) {
        const QByteArray t = line.trimmed();
        bool key = false;
        QByteArray k;
        if(t.size() >= 2 && t.startsWith('[') && t.endsWith(']')) {
            group = t.mid(1, t.size() - 2);
        } else if(!t.isEmpty() && !t.startsWith('#') && !t.startsWith(';')) {
            const int eq = t.indexOf('=');
            if(eq > 0) { key = true; k = t.left(eq).trimmed(); }
        }
        p.groupOf << group;
        p.isKey << key;
        p.keyOf << k;
    }
    return p;
}
}  // namespace

QStringList ids(const QString& rawList) {
    QStringList out;
    for(const QString& part : rawList.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString t = part.trimmed();
        if(!t.isEmpty()) out << t;
    }
    return out;
}

QString value(const QByteArray& file, const QString& group, const QString& key, bool* found) {
    if(found) *found = false;
    const Parsed p = parse(file);
    const QByteArray g = group.toUtf8(), k = key.toUtf8();
    QString out;
    for(int i = 0; i < p.lines.size(); ++i) {
        if(!p.isKey[i] || p.groupOf[i] != g || p.keyOf[i] != k) continue;
        const QByteArray t = p.lines[i].trimmed();
        out = QString::fromUtf8(t.mid(t.indexOf('=') + 1).trimmed());
        if(found) *found = true;
    }
    return out;
}

QByteArray with(const QByteArray& file, const QString& group, const QString& key, const QString& value, bool remove) {
    Parsed p = parse(file);
    const QByteArray g = group.toUtf8(), k = key.toUtf8();
    QList<int> hits;
    for(int i = 0; i < p.lines.size(); ++i) if(p.isKey[i] && p.groupOf[i] == g && p.keyOf[i] == k) hits << i;
    const QByteArray newLine = k + '=' + value.toUtf8();
    if(remove) {
        for(int n = hits.size() - 1; n >= 0; --n) p.lines.removeAt(hits[n]);
        return p.lines.join('\n');
    }
    if(!hits.isEmpty()) {
        p.lines[hits.last()] = newLine;
        for(int n = hits.size() - 2; n >= 0; --n) p.lines.removeAt(hits[n]);
        return p.lines.join('\n');
    }
    // not there: after the last non-blank line of the group, else a new group at the end
    int groupLast = -1;
    for(int i = 0; i < p.lines.size(); ++i) if(p.groupOf[i] == g && !p.lines[i].trimmed().isEmpty() && !g.isEmpty()) groupLast = i;
    if(groupLast >= 0) {
        p.lines.insert(groupLast + 1, newLine);
        return p.lines.join('\n');
    }
    QByteArray out = file;
    if(!out.isEmpty() && !out.endsWith('\n')) out += '\n';
    if(!out.isEmpty()) out += '\n';
    out += '[' + g + "]\n" + newLine + '\n';
    return out;
}

}  // namespace MimeappsText

// ---------------------------------------------------------------------------------------------------------------------------------------------
Environment Environment::fromEnvironment() {
    Environment env;
    env.mimeappsPath = QDir::cleanPath(QString::fromUtf8(g_get_user_config_dir()) + QStringLiteral("/mimeapps.list"));
    const QString stateHome = qEnvironmentVariable("XDG_STATE_HOME");
    env.stateDir = QDir::cleanPath((stateHome.startsWith(QLatin1Char('/')) ? stateHome : QDir::homePath() + QStringLiteral("/.local/state")) + QStringLiteral("/explorerqt"));
    const QString desktopName = QGuiApplication::desktopFileName();
    env.appId = (desktopName.isEmpty() ? QStringLiteral("explorerqt") : desktopName) + QStringLiteral(".desktop");
    return env;
}

Status status(const Environment& env) {
    Status st;
    st.mimeappsPath = env.mimeappsPath;
    const SelfCheck self = checkSelf(env.appId);
    st.self = self.self;
    st.current = effectiveDefault(QString::fromLatin1(kFolderType));
    const Record rec = loadRecord(env);
    if(!self.problem.isEmpty()) {
        st.state = State::NotInstalled;
        st.problem = self.problem;
        st.detail = self.detail;
        return st;
    }
    const bool ours = st.current.id == env.appId;
    if(ours) {
        st.state = rec.valid && rec.appId == env.appId ? State::DefaultSetHere : State::DefaultOutside;
        if(st.state == State::DefaultSetHere) {
            const TypeRecord tr = rec.types.value(QString::fromLatin1(kFolderType));
            st.previous = appById(tr.effectiveId);
            st.previousExplicit = tr.defaultFound;
        }
    } else {
        st.state = State::NotDefault;
        st.staleRecord = rec.valid && rec.appId == env.appId;
    }
    return st;
}

namespace {

QString winningFiles(const Environment& env, const QString& type) {
    const QFileInfo own(env.mimeappsPath);
    QStringList names;
    const QStringList found = own.dir().entryList(QStringList() << QStringLiteral("*mimeapps.list"), QDir::Files, QDir::Name);
    for(const QString& n : found) {
        if(n == own.fileName()) continue;
        QFile f(own.dir().filePath(n));
        if(!f.open(QIODevice::ReadOnly)) continue;
        bool has = false;
        MimeappsText::value(f.readAll(), kDefaultGroup, type, &has);
        if(has) names << n;
    }
    return names.join(QStringLiteral(", "));
}

Result refused(const QString& code, const QString& detail = QString()) {
    Result r;
    r.outcome = Outcome::Refused;
    r.code = code;
    r.detail = detail;
    return r;
}

Result failed(const QString& code, const QString& detail = QString()) {
    Result r;
    r.outcome = Outcome::Error;
    r.code = code;
    r.detail = detail;
    return r;
}

}  // namespace

namespace {
// The state directory exists only while there is something in it: an action that ends without a record leaves no empty folder behind. Declared
// BEFORE the lock, so it runs after the lock file is gone.
struct TidyStateDir {
    QString dir;
    ~TidyStateDir() { QDir().rmdir(dir); }   // fails (and does nothing) when it holds the record or anything else
};
}  // namespace

Result setAsDefault(const Environment& env) {
    // refusals that need nothing written are decided before the folder is even made
    const Status early = status(env);
    if(early.state == State::NotInstalled) return refused(QStringLiteral("not-installed"), early.problem + QLatin1Char(':') + early.detail);
    if(early.state == State::DefaultSetHere || early.state == State::DefaultOutside) {
        Result r;
        r.code = QStringLiteral("already-default");
        return r;
    }
    const bool stateDirExisted = QFileInfo(env.stateDir).isDir();
    QDir().mkpath(env.stateDir);
    if(!stateDirExisted) QFile::setPermissions(env.stateDir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);   // a folder we made is private; one that was there is left alone
    TidyStateDir tidy{stateDirExisted ? QString() : env.stateDir};
    QLockFile lock(env.stateDir + QLatin1Char('/') + kLockName);
    lock.setStaleLockTime(30000);
    if(!lock.tryLock(3000)) return refused(QStringLiteral("busy"));

    const Status st = status(env);
    if(st.state != State::NotDefault) {   // changed while we waited for the lock
        if(st.state == State::NotInstalled) return refused(QStringLiteral("not-installed"), st.problem + QLatin1Char(':') + st.detail);
        Result r;
        r.code = QStringLiteral("already-default");
        return r;
    }
    const QString path = pathFor(env);
    const FileState before = readFile(path);
    if(!before.problem.isEmpty()) return refused(before.problem, path);

    // 1. the record, BEFORE anything is changed: without it nothing is done
    Record rec;
    rec.appId = env.appId;
    rec.fileExisted = before.exists;
    rec.fileBytes = before.bytes;
    rec.shaBefore = before.sha();
    rec.mode = int(before.mode);
    for(const QString& type : typeList()) {
        TypeRecord tr;
        tr.defaultRaw = MimeappsText::value(before.bytes, kDefaultGroup, type, &tr.defaultFound);
        tr.addedRaw = MimeappsText::value(before.bytes, kAddedGroup, type, &tr.addedFound);
        tr.removedRaw = MimeappsText::value(before.bytes, kRemovedGroup, type, &tr.removedFound);
        tr.effectiveId = effectiveDefault(type).id;
        rec.types.insert(type, tr);
    }
    if(!saveRecord(env, rec)) {
        QFile::remove(recordPath(env));
        return failed(QStringLiteral("backup-failed"), recordPath(env));
    }
    const auto undo = [&]() {
        const FileState now = readFile(path);
        if(!(now.exists == before.exists && now.bytes == before.bytes)) restoreFile(path, before.exists, before.bytes, before.mode);
        QFile::remove(recordPath(env));
    };

    // 2. the system call
    GDesktopAppInfo* app = g_desktop_app_info_new(env.appId.toUtf8().constData());
    if(!app) { undo(); return refused(QStringLiteral("not-installed"), QStringLiteral("no-desktop-file:") + env.appId); }
    for(const QString& type : typeList()) {
        GError* err = nullptr;
        if(!g_app_info_set_as_default_for_type(G_APP_INFO(app), type.toUtf8().constData(), &err)) {
            const QString message = err ? QString::fromUtf8(err->message) : QString();
            if(err) g_error_free(err);
            g_object_unref(app);
            undo();
            return failed(QStringLiteral("gio-failed"), message);
        }
    }
    g_object_unref(app);

    // 3. did it take effect? (a `<desktop>-mimeapps.list` of the user wins over mimeapps.list)
    for(const QString& type : typeList()) {
        if(effectiveDefault(type).id != env.appId) {
            const QString winners = winningFiles(env, type);
            undo();
            return failed(QStringLiteral("overridden"), winners);
        }
    }
    const FileState after = readFile(path);
    rec.shaAfter = after.exists ? sha256Hex(after.bytes) : QString();
    if(!saveRecord(env, rec)) {
        undo();
        return failed(QStringLiteral("backup-failed"), recordPath(env));
    }
    Result r;
    r.outcome = Outcome::Done;
    r.code = QStringLiteral("set");
    return r;
}

Result revert(const Environment& env) {
    if(!QFileInfo::exists(recordPath(env))) {
        Result r;
        r.code = QStringLiteral("no-record");
        return r;
    }
    TidyStateDir tidy{env.stateDir};   // after the revert the folder is empty again (it was made by the first change): gone, like the record
    QLockFile lock(env.stateDir + QLatin1Char('/') + kLockName);
    lock.setStaleLockTime(30000);
    if(!lock.tryLock(3000)) return refused(QStringLiteral("busy"));

    bool unreadable = false;
    const Record rec = loadRecord(env, &unreadable);
    if(unreadable) return refused(QStringLiteral("record-unreadable"), recordPath(env));
    if(!rec.valid) {
        Result r;
        r.code = QStringLiteral("no-record");
        return r;
    }
    const QString path = pathFor(env);
    const QString appId = rec.appId;

    // which types still belong to us
    QStringList mine, others;
    QString otherName;
    for(auto it = rec.types.cbegin(); it != rec.types.cend(); ++it) {
        const AppRef cur = effectiveDefault(it.key());
        if(cur.id == appId) mine << it.key();
        else { others << it.key(); otherName = cur.name; }
    }
    if(mine.isEmpty()) {
        QFile::remove(recordPath(env));   // nothing of ours is active any more: the record is obsolete
        Result r;
        r.code = QStringLiteral("changed-by-others");
        r.detail = otherName;
        r.notRestored = others;
        return r;
    }
    const FileState cur = readFile(path);
    if(!cur.problem.isEmpty()) return refused(cur.problem, path);

    // the old default entries that point to an application that is gone are not written back
    bool previousUsable = true;
    for(auto it = rec.types.cbegin(); it != rec.types.cend(); ++it) if(it->defaultFound && !anyInstalled(it->defaultRaw)) previousUsable = false;

    if(others.isEmpty() && previousUsable && !rec.shaAfter.isEmpty() && cur.exists && cur.sha() == rec.shaAfter) {
        // still exactly what GLib wrote: the old file comes back byte for byte (or none)
        if(!restoreFile(path, rec.fileExisted, rec.fileBytes, QFileDevice::Permissions(rec.mode)))
            return failed(QStringLiteral("write-failed"), path);
    } else {
        // the file changed since (or the old entry is gone): edit only our lines
        QByteArray bytes = cur.bytes;
        for(const QString& type : mine) {
            const TypeRecord tr = rec.types.value(type);
            if(tr.defaultFound && anyInstalled(tr.defaultRaw)) bytes = MimeappsText::with(bytes, kDefaultGroup, type, tr.defaultRaw, false);
            else bytes = MimeappsText::with(bytes, kDefaultGroup, type, QString(), true);
            // [Added Associations]: take our id out again unless it was already there
            if(!MimeappsText::ids(tr.addedRaw).contains(appId)) {
                bool found = false;
                const QStringList now = MimeappsText::ids(MimeappsText::value(bytes, kAddedGroup, type, &found));
                if(found && now.contains(appId)) {
                    QStringList rest = now;
                    rest.removeAll(appId);
                    bytes = rest.isEmpty() ? MimeappsText::with(bytes, kAddedGroup, type, QString(), true)
                                           : MimeappsText::with(bytes, kAddedGroup, type, joinIds(rest), false);
                }
            }
            // [Removed Associations]: GLib takes our id out of it when it sets the default: put it back when it was there
            if(MimeappsText::ids(tr.removedRaw).contains(appId)) {
                QStringList now = MimeappsText::ids(MimeappsText::value(bytes, kRemovedGroup, type));
                if(!now.contains(appId)) { now << appId; bytes = MimeappsText::with(bytes, kRemovedGroup, type, joinIds(now), false); }
            }
        }
        if(bytes != cur.bytes) {
            if(!writeAtomically(path, bytes, cur.mode)) return failed(QStringLiteral("write-failed"), path);
        }
    }
    QFile::remove(recordPath(env));
    Result r;
    r.outcome = Outcome::Done;
    r.code = others.isEmpty() ? QStringLiteral("reverted") : QStringLiteral("reverted-partly");
    r.notRestored = others;
    return r;
}

}  // namespace ExplorerDefaultFm
