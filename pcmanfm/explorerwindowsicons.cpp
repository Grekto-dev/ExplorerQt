// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerwindowsicons.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace PCManFM {
namespace WindowsIcons {
namespace {

Manifest g_testManifest;
QString g_testRoot;
bool g_loaded = false;
QHash<QString, QVector<QImage>> g_frames;   // by file path

QString flatName(const QString& path) {
    QString p = path;
    if(p.startsWith(QLatin1String("Icons/"))) p = p.mid(6);
    p.replace(QLatin1Char('/'), QLatin1String("__"));
    return p;
}

bool setWhy(QString* why, const QString& text) {
    if(why) *why = text;
    return false;
}

// lstat that never follows a link.
bool statNoFollow(const QString& path, struct stat* st) {
    return ::lstat(QFile::encodeName(path).constData(), st) == 0;
}

bool removeTree(const QString& path) {
    struct stat st;
    if(!statNoFollow(path, &st)) return true;   // already gone
    if(!S_ISDIR(st.st_mode)) return ::unlink(QFile::encodeName(path).constData()) == 0;
    if(DIR* dir = ::opendir(QFile::encodeName(path).constData())) {
        while(const dirent* e = ::readdir(dir)) {
            const QString name = QFile::decodeName(e->d_name);
            if(name == QLatin1String(".") || name == QLatin1String("..")) continue;
            removeTree(path + QLatin1Char('/') + name);
        }
        ::closedir(dir);
    }
    return ::rmdir(QFile::encodeName(path).constData()) == 0;
}

bool privateDirectory(const QString& path, QString* why) {
    struct stat st;
    if(!statNoFollow(path, &st)) return setWhy(why, QStringLiteral("missing: ") + path);
    if(!S_ISDIR(st.st_mode)) return setWhy(why, QStringLiteral("not a directory (or a link): ") + path);
    if(st.st_uid != ::getuid()) return setWhy(why, QStringLiteral("not owned by the user: ") + path);
    if(st.st_mode & (S_IRWXG | S_IRWXO)) return setWhy(why, QStringLiteral("group/other access: ") + path);
    return true;
}

bool hexOf(const QString& s, int length) {
    static const QRegularExpression re(QStringLiteral("^[0-9a-f]+$"));
    return s.size() == length && re.match(s).hasMatch();
}

bool safePath(const QString& path) {
    static const QRegularExpression re(QStringLiteral("^Icons(/[A-Za-z0-9_-]+)+\\.ico$"));
    return re.match(path).hasMatch();
}

QString rolesStamp() {
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(manifest().commit.toUtf8());
    QStringList names = manifest().roles.keys();
    std::sort(names.begin(), names.end());
    for(const QString& n : std::as_const(names)) { h.addData(n.toUtf8()); h.addData("=", 1); h.addData(manifest().roles.value(n).toUtf8()); h.addData("\n", 1); }
    for(const FileEntry& f : manifest().files) { h.addData(f.sha256.toUtf8()); }
    return QString::fromLatin1(h.result().toHex());
}

QVector<QImage> decodeFrames(const QString& path) {
    QVector<QImage> out;
    QImageReader reader(path, "ico");
    reader.setAutoTransform(false);
    const int count = reader.imageCount();
    for(int i = 0; i < qMax(count, 1) && i < 64; ++i) {
        if(count > 0 && !reader.jumpToImage(i)) continue;
        const QImage image = reader.read();
        if(!image.isNull()) out.append(image.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    }
    return out;
}

// Writes the freedesktop theme (one fixed-size directory per frame size) for every role/alias whose ICO is in `icoDirPath`.
bool generateTheme(const QString& root, QString* why) {
    const QString themeBase = root + QStringLiteral("/theme");
    const QString dir = themeBase + QLatin1Char('/') + themeName();
    removeTree(themeBase);
    if(!QDir().mkpath(dir)) return setWhy(why, QStringLiteral("cannot create ") + dir);
    ::chmod(QFile::encodeName(themeBase).constData(), 0700);
    ::chmod(QFile::encodeName(dir).constData(), 0700);
    QSet<int> sizes;
    QHash<QString, QVector<QImage>> decoded;
    const QStringList names = manifest().roles.keys();
    for(const QString& name : names) {
        const QString file = manifest().roles.value(name);
        auto it = decoded.find(file);
        if(it == decoded.end()) it = decoded.insert(file, decodeFrames(root + QStringLiteral("/ico/") + flatName(file)));
        for(const QImage& frame : std::as_const(it.value())) {
            if(frame.width() != frame.height() || frame.width() < 8 || frame.width() > 512) continue;
            const QString sub = QStringLiteral("%1x%1/all").arg(frame.width());
            const QString where = dir + QLatin1Char('/') + sub;
            if(!QDir().mkpath(where)) return setWhy(why, QStringLiteral("cannot create ") + where);
            if(!frame.save(where + QLatin1Char('/') + name + QStringLiteral(".png"), "PNG")) return setWhy(why, QStringLiteral("cannot write the theme"));
            sizes.insert(frame.width());
        }
    }
    if(sizes.isEmpty()) return setWhy(why, QStringLiteral("no ICO frame could be decoded (is the ico image plugin present?)"));
    QList<int> ordered = sizes.values();
    std::sort(ordered.begin(), ordered.end());
    QStringList dirs;
    for(int s : std::as_const(ordered)) dirs << QStringLiteral("%1x%1/all").arg(s);
    QByteArray index = "[Icon Theme]\nName=" + themeName().toUtf8() + "\nComment=Derived from the verified files the user downloaded; see icon-themes.md\nDirectories=" + dirs.join(QLatin1Char(',')).toUtf8() + "\n";
    for(int s : std::as_const(ordered)) index += QStringLiteral("\n[%1x%1/all]\nSize=%1\nType=Fixed\nContext=Places\n").arg(s).toUtf8();
    QFile f(dir + QStringLiteral("/index.theme"));
    if(!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return setWhy(why, QStringLiteral("cannot write index.theme"));
    f.write(index);
    f.close();
    QJsonObject state;
    state.insert(QStringLiteral("commit"), manifest().commit);
    state.insert(QStringLiteral("stamp"), rolesStamp());
    QFile s(root + QStringLiteral("/STATE.json"));
    if(!s.open(QIODevice::WriteOnly | QIODevice::Truncate)) return setWhy(why, QStringLiteral("cannot write STATE.json"));
    s.write(QJsonDocument(state).toJson());
    return true;
}

bool themeIsCurrent(const QString& root) {
    QFile s(root + QStringLiteral("/STATE.json"));
    if(!s.open(QIODevice::ReadOnly)) return false;
    const QJsonObject o = QJsonDocument::fromJson(s.read(4096)).object();
    return o.value(QStringLiteral("stamp")).toString() == rolesStamp() && QFile::exists(root + QStringLiteral("/theme/") + themeName() + QStringLiteral("/index.theme"));
}

}   // namespace

const FileEntry* Manifest::file(const QString& path) const {
    for(const FileEntry& f : files) if(f.path == path) return &f;
    return nullptr;
}

QString Manifest::urlFor(const QString& path) const {
    QStringList parts;
    for(const QString& seg : path.split(QLatin1Char('/'))) parts << QString::fromLatin1(QUrl::toPercentEncoding(seg));
    QString url = scheme + QStringLiteral("://") + host;
    if(port > 0) url += QLatin1Char(':') + QString::number(port);
    return url + basePath + parts.join(QLatin1Char('/'));
}

Manifest parseManifest(const QByteArray& json, QString* error) {
    Manifest m;
    const auto fail = [&](const QString& text) { if(error) *error = text; return Manifest(); };
    QJsonParseError pe;
    const QJsonObject o = QJsonDocument::fromJson(json, &pe).object();
    if(o.isEmpty()) return fail(QStringLiteral("manifest is not a JSON object"));
    if(o.value(QStringLiteral("schema")).toInt() != 1) return fail(QStringLiteral("unknown manifest schema"));
    m.repository = o.value(QStringLiteral("repository")).toString();
    m.commit = o.value(QStringLiteral("commit")).toString();
    m.scheme = o.value(QStringLiteral("scheme")).toString();
    m.host = o.value(QStringLiteral("host")).toString();
    m.basePath = o.value(QStringLiteral("base_path")).toString();
    m.maxFileBytes = qint64(o.value(QStringLiteral("max_file_bytes")).toDouble());
    m.maxTotalBytes = qint64(o.value(QStringLiteral("max_total_bytes")).toDouble());
    if(!hexOf(m.commit, 40)) return fail(QStringLiteral("commit is not a 40-digit hash"));
    if(m.scheme != QLatin1String("https")) return fail(QStringLiteral("only https"));
    if(m.host != QLatin1String(kAllowedHost)) return fail(QStringLiteral("host is not in the allow list"));
    if(m.basePath != QStringLiteral("/HaydenReeve/WindowsIcons/") + m.commit + QLatin1Char('/')) return fail(QStringLiteral("base path is not the pinned commit"));
    if(m.maxFileBytes <= 0 || m.maxFileBytes > 1024 * 1024 || m.maxTotalBytes <= 0 || m.maxTotalBytes > 16 * 1024 * 1024) return fail(QStringLiteral("limits out of range"));
    qint64 total = 0;
    QSet<QString> seen;
    for(const QJsonValue& v : o.value(QStringLiteral("files")).toArray()) {
        FileEntry f;
        const QJsonObject fo = v.toObject();
        f.path = fo.value(QStringLiteral("path")).toString();
        f.sha256 = fo.value(QStringLiteral("sha256")).toString();
        f.size = qint64(fo.value(QStringLiteral("size")).toDouble());
        if(!safePath(f.path) || seen.contains(f.path)) return fail(QStringLiteral("unsafe or duplicate path: ") + f.path);
        if(!hexOf(f.sha256, 64)) return fail(QStringLiteral("bad sha256 for ") + f.path);
        if(f.size < 22 || f.size > m.maxFileBytes) return fail(QStringLiteral("bad size for ") + f.path);
        seen.insert(f.path);
        total += f.size;
        m.files.append(f);
    }
    if(m.files.isEmpty() || total > m.maxTotalBytes) return fail(QStringLiteral("no files or total over the limit"));
    for(const QJsonValue& v : o.value(QStringLiteral("roles")).toArray()) {
        const QJsonObject ro = v.toObject();
        const QString name = ro.value(QStringLiteral("name")).toString();
        const QString file = ro.value(QStringLiteral("file")).toString();
        if(name.isEmpty() || !seen.contains(file)) return fail(QStringLiteral("role without a manifest file: ") + name);
        m.roleNames << name;
        m.roles.insert(name, file);
        for(const QJsonValue& a : ro.value(QStringLiteral("aliases")).toArray()) m.roles.insert(a.toString(), file);
    }
    // every file is used by a role: nothing is downloaded that the app does not draw
    QSet<QString> used;
    for(auto it = m.roles.cbegin(); it != m.roles.cend(); ++it) used.insert(it.value());
    for(const FileEntry& f : std::as_const(m.files)) if(!used.contains(f.path)) return fail(QStringLiteral("file without a role: ") + f.path);
    return m;
}

const Manifest& manifest() {
    if(g_testManifest.valid()) return g_testManifest;
    static const Manifest m = [] {
        QFile f(QStringLiteral(":/data/windows-icons-manifest.json"));
        if(!f.open(QIODevice::ReadOnly)) return Manifest();
        QString error;
        Manifest parsed = parseManifest(f.readAll(), &error);
        if(!parsed.valid()) qWarning("windows icons: the compiled-in manifest is invalid: %s", qPrintable(error));
        return parsed;
    }();
    return m;
}

QString sha256Hex(const QByteArray& data) {
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

static quint32 le32(const uchar* p) { return quint32(p[0]) | quint32(p[1]) << 8 | quint32(p[2]) << 16 | quint32(p[3]) << 24; }
static quint16 le16(const uchar* p) { return quint16(p[0] | p[1] << 8); }

bool validIco(const QByteArray& data, QString* why) {
    const auto* d = reinterpret_cast<const uchar*>(data.constData());
    const qint64 n = data.size();
    if(n < 22) return setWhy(why, QStringLiteral("too short for an ICO"));
    if(le16(d) != 0 || le16(d + 2) != 1) return setWhy(why, QStringLiteral("not an ICO header"));
    const int count = le16(d + 4);
    if(count < 1 || count > 64 || 6 + 16 * qint64(count) > n) return setWhy(why, QStringLiteral("bad ICO image count"));
    static const uchar png[8] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    for(int i = 0; i < count; ++i) {
        const uchar* e = d + 6 + 16 * i;
        const quint32 bytes = le32(e + 8), offset = le32(e + 12);
        if(bytes < 16 || offset < 6 + 16u * count || qint64(offset) + bytes > n) return setWhy(why, QStringLiteral("ICO frame outside the file"));
        const uchar* frame = d + offset;
        const bool isPng = bytes >= 8 && memcmp(frame, png, 8) == 0;
        const bool isBmp = le32(frame) == 40;   // BITMAPINFOHEADER
        if(!isPng && !isBmp) return setWhy(why, QStringLiteral("ICO frame is neither PNG nor BMP"));
    }
    return true;
}

QString themeName() { return QStringLiteral("win11-windows"); }

QString cacheRoot() {
    if(!g_testRoot.isEmpty()) return g_testRoot;
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/icons-windows");
}
QString icoDir() { return cacheRoot() + QStringLiteral("/ico"); }
QString themeRoot() { return cacheRoot() + QStringLiteral("/theme"); }
QString icoFileName(const QString& path) { return flatName(path); }

// Verifies `root` against the manifest; the caller decides what Absent / Invalid mean.
static CacheState verifyRoot(const QString& root, QString* why) {
    struct stat st;
    if(!statNoFollow(root, &st)) return CacheState::Absent;
    const auto invalid = [&](const QString& text) { if(why) *why = text; return CacheState::Invalid; };
    const Manifest& m = manifest();
    if(!m.valid()) return invalid(QStringLiteral("no manifest"));
    QString reason;
    const QString ico = root + QStringLiteral("/ico");
    if(!privateDirectory(root, &reason) || !privateDirectory(ico, &reason)) return invalid(reason);
    for(const FileEntry& f : m.files) {
        const QString path = ico + QLatin1Char('/') + flatName(f.path);
        if(!statNoFollow(path, &st)) return invalid(QStringLiteral("missing file ") + f.path);
        if(!S_ISREG(st.st_mode)) return invalid(QStringLiteral("not a regular file: ") + f.path);
        if(st.st_size != f.size) return invalid(QStringLiteral("size differs: ") + f.path);
        QFile file(path);
        if(!file.open(QIODevice::ReadOnly)) return invalid(QStringLiteral("unreadable: ") + f.path);
        const QByteArray data = file.read(m.maxFileBytes + 1);
        if(data.size() != f.size) return invalid(QStringLiteral("size differs: ") + f.path);
        if(sha256Hex(data) != f.sha256) return invalid(QStringLiteral("sha256 differs: ") + f.path);
        if(!validIco(data, &reason)) return invalid(reason + QStringLiteral(": ") + f.path);
    }
    return CacheState::Valid;
}

CacheState cacheState(QString* why) { return verifyRoot(cacheRoot(), why); }

bool removeCache() {
    unload();
    const QString root = cacheRoot();
    removeTree(root);
    struct stat st;
    return !statNoFollow(root, &st);
}

void discardStage(const QString& stageDir) {
    if(stageDir.contains(QStringLiteral(".stage-"))) removeTree(stageDir);   // only ever a directory makeStageDir() made
}

bool endpointAllowed(const Manifest& m) {
    if(m.scheme == QLatin1String("https") && m.host == QLatin1String(kAllowedHost) && m.port < 0) return true;
#ifdef EXPLORER_TEST_HOOKS
    if(g_testManifest.valid() && m.scheme == QLatin1String("http") && m.host == QLatin1String("127.0.0.1")) return true;
#endif
    return false;
}

QString makeStageDir() {
    const QString root = cacheRoot();
    const QString parent = QFileInfo(root).absolutePath();
    if(!QDir().mkpath(parent)) return {};
    const QString stage = root + QStringLiteral(".stage-") + QString::number(::getpid()) + QLatin1Char('-') + QString::number(QRandomGenerator::global()->generate(), 16);
    removeTree(stage);
    if(::mkdir(QFile::encodeName(stage).constData(), 0700) != 0) return {};
    if(::mkdir(QFile::encodeName(stage + QStringLiteral("/ico")).constData(), 0700) != 0) { removeTree(stage); return {}; }
    return stage;
}

bool writeStagedFile(const QString& stageDir, const FileEntry& entry, const QByteArray& data, QString* why) {
    const QString target = stageDir + QStringLiteral("/ico/") + flatName(entry.path);
    const QString tmp = target + QStringLiteral(".part");
    const int fd = ::open(QFile::encodeName(tmp).constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    if(fd < 0) return setWhy(why, QStringLiteral("cannot create ") + tmp);
    qint64 off = 0;
    while(off < data.size()) {
        const ssize_t w = ::write(fd, data.constData() + off, size_t(data.size() - off));
        if(w <= 0) { ::close(fd); ::unlink(QFile::encodeName(tmp).constData()); return setWhy(why, QStringLiteral("write failed")); }
        off += w;
    }
    ::fsync(fd);
    ::close(fd);
    if(::rename(QFile::encodeName(tmp).constData(), QFile::encodeName(target).constData()) != 0) { ::unlink(QFile::encodeName(tmp).constData()); return setWhy(why, QStringLiteral("rename failed")); }
    return true;
}

bool installStagedCache(const QString& stageDir, QString* why) {
    unload();
    if(!privateDirectory(stageDir, why)) { removeTree(stageDir); return false; }
    // The staged files must be exactly the manifest's: this is the last check before they become the cache.
    if(verifyRoot(stageDir, why) != CacheState::Valid) { if(why && why->isEmpty()) *why = QStringLiteral("staged files differ from the manifest"); removeTree(stageDir); return false; }
    const QString oldRoot = cacheRoot();
    const QString gen = generateTheme(stageDir, why) ? QString() : QStringLiteral("x");
    if(!gen.isEmpty()) { removeTree(stageDir); return false; }
    const QString old = oldRoot + QStringLiteral(".old-") + QString::number(::getpid());
    struct stat st;
    const bool hadOld = statNoFollow(oldRoot, &st);
    if(hadOld && ::rename(QFile::encodeName(oldRoot).constData(), QFile::encodeName(old).constData()) != 0) { removeTree(stageDir); return setWhy(why, QStringLiteral("cannot replace the old cache")); }
    if(::rename(QFile::encodeName(stageDir).constData(), QFile::encodeName(oldRoot).constData()) != 0) {
        if(hadOld) ::rename(QFile::encodeName(old).constData(), QFile::encodeName(oldRoot).constData());
        removeTree(stageDir);
        return setWhy(why, QStringLiteral("cannot move the new cache into place"));
    }
    if(hadOld) removeTree(old);
    return true;
}

bool load(QString* why, bool deleteIfInvalid) {
    unload();
    QString reason;
    const CacheState state = cacheState(&reason);
    if(state != CacheState::Valid) {
        if(why) *why = state == CacheState::Absent ? QStringLiteral("no downloaded icons") : reason;
        if(state == CacheState::Invalid && deleteIfInvalid) removeCache();
        return false;
    }
    if(!themeIsCurrent(cacheRoot()) && !generateTheme(cacheRoot(), &reason)) {
        if(why) *why = reason;
        if(deleteIfInvalid) removeCache();
        return false;
    }
    g_loaded = true;
    return true;
}

void unload() {
    g_loaded = false;
    g_frames.clear();
}

bool loaded() { return g_loaded; }

bool hasRole(const QString& name) { return g_loaded && manifest().roles.contains(name); }

QVector<QImage> frames(const QString& name) {
    if(!g_loaded) return {};
    const QString file = manifest().roles.value(name);
    if(file.isEmpty()) return {};
    auto it = g_frames.find(file);
    if(it == g_frames.end()) it = g_frames.insert(file, decodeFrames(icoDir() + QLatin1Char('/') + flatName(file)));
    return it.value();
}

QImage bestFrame(const QString& name, int side) {
    const QVector<QImage> all = frames(name);
    if(all.isEmpty() || side <= 0) return {};
    const QImage* pick = nullptr;
    for(const QImage& f : all) {
        if(f.width() >= side && (!pick || f.width() < pick->width())) pick = &f;
    }
    if(!pick) for(const QImage& f : all) if(!pick || f.width() > pick->width()) pick = &f;
    if(pick->width() == side && pick->height() == side) return *pick;
    return pick->scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

#ifdef EXPLORER_TEST_HOOKS
void setManifestForTest(const Manifest& m) { g_testManifest = m; unload(); }
void setCacheRootForTest(const QString& root) { g_testRoot = root; unload(); }
#endif

}   // namespace WindowsIcons
}   // namespace PCManFM
