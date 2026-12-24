// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerlibraries.h"
#include "application.h"
#include "explorerasyncsave.h"
#include "settings.h"

#include <libfm-qt6/core/filepath.h>

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QIconEngine>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPaintDevice>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QThread>
#include <atomic>
#include <memory>

namespace PCManFM {

namespace {

constexpr qint64 kMaxStateBytes = 64 * 1024;

QPointer<ExplorerLibraries> sInstance;
QString sProfile;
QString sDirectoryOverride;
// what other threads may read
QMutex sPathMutex;
std::array<QString, ExplorerLibraries::kCount> sCustomPaths;
std::atomic<bool> sLoaded{false};
std::atomic<bool> sHasIcons{false};
// GUI thread
std::array<QIcon, ExplorerLibraries::kCount> sIcons;
// (folder, picture) of the libraries that have their own, in the order shown: a paint compares strings, it reads nothing
QList<QPair<QString, QIcon>> sIconFolders;

QString profileOfThisProcess() {
    auto* app = qobject_cast<Application*>(QCoreApplication::instance());
    return app ? app->settings().profileName() : sProfile;
}

QString iconFolder(const QString& directory) { return directory + QStringLiteral("/library-icons"); }

// A chosen picture: rasterised at the size asked (SVG) or scaled smoothly from the closest image of the file (PNG, ICO), its shape kept,
// centred in the box. One engine for both so that the sidebar, the tab and the big icons of a file view all get a sharp picture.
class LibraryIconEngine final : public QIconEngine {
public:
    struct Art {
        QByteArray svg;
        QList<QImage> images;
        mutable QHash<quint64, QPixmap> cache;
    };
    explicit LibraryIconEngine(std::shared_ptr<const Art> art) : art_(std::move(art)) {}
    QIconEngine* clone() const override { return new LibraryIconEngine(art_); }
    QString key() const override { return QStringLiteral("explorer-library-icon"); }
    bool isNull() override { return false; }
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override { return size; }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
        painter->drawPixmap(rect.topLeft(), scaledPixmap(rect.size(), mode, state, dpr));
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return scaledPixmap(size, mode, state, 1.0); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode, QIcon::State, qreal scale) override {
        const QSize physical(qRound(size.width() * scale), qRound(size.height() * scale));
        if(physical.isEmpty() || physical.width() > 4096 || physical.height() > 4096) return {};
        const quint64 key = (quint64(physical.width()) << 40) | (quint64(physical.height()) << 16) | quint64(qRound(scale * 100));
        const auto hit = art_->cache.constFind(key);
        if(hit != art_->cache.cend()) return hit.value();
        QImage canvas(physical, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        QPainter p(&canvas);
        p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        if(!art_->svg.isEmpty()) {
            QSvgRenderer renderer(art_->svg);
            renderer.setAspectRatioMode(Qt::KeepAspectRatio);
            renderer.render(&p, QRectF(QPointF(0, 0), QSizeF(physical)));
        } else if(!art_->images.isEmpty()) {
            const int want = qMin(physical.width(), physical.height());
            const QImage* best = nullptr;
            for(const QImage& image : art_->images) {
                const int edge = qMax(image.width(), image.height());
                const int have = best ? qMax(best->width(), best->height()) : 0;
                if(!best || (have < want ? edge > have : (edge >= want && edge < have))) best = &image;
            }
            const QImage scaled = best->scaled(physical, Qt::KeepAspectRatio, Qt::SmoothTransformation);
            p.drawImage((physical.width() - scaled.width()) / 2, (physical.height() - scaled.height()) / 2, scaled);
        }
        p.end();
        QPixmap out = QPixmap::fromImage(canvas);
        out.setDevicePixelRatio(scale);
        if(art_->cache.size() > 32) art_->cache.clear();
        art_->cache.insert(key, out);
        return out;
    }
private:
    std::shared_ptr<const Art> art_;
};

// The kind is told by the content, never by the name of the file. An empty suffix = not a picture that is accepted.
QString decode(const QByteArray& data, LibraryIconEngine::Art& art) {
    if(data.isEmpty() || data.size() > ExplorerLibraries::kMaxIconBytes) return {};
    const bool png = data.startsWith("\x89PNG\r\n\x1a\n");
    const bool ico = data.size() > 6 && data.startsWith(QByteArray("\0\0\1\0", 4));
    if(png || ico) {
        QByteArray copy = data;
        QBuffer buffer(&copy);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer, png ? "png" : "ico");
        const int count = ico ? qBound(1, reader.imageCount(), 32) : 1;
        for(int i = 0; i < count; ++i) {
            if(ico && i > 0 && !reader.jumpToImage(i)) break;
            const QSize size = reader.size();   // asked before the pixels: a huge picture is refused without being decoded
            if(!size.isValid() || size.width() > ExplorerLibraries::kMaxIconEdge || size.height() > ExplorerLibraries::kMaxIconEdge) return {};
            const QImage image = reader.read();
            if(image.isNull()) return {};
            art.images.append(image);
        }
        return art.images.isEmpty() ? QString() : (png ? QStringLiteral("png") : QStringLiteral("ico"));
    }
    if(!data.contains("<svg")) return {};
    QSvgRenderer renderer(data);
    if(!renderer.isValid() || renderer.viewBoxF().isEmpty()) return {};
    art.svg = data;
    return QStringLiteral("svg");
}

QIcon iconFromData(const QByteArray& data) {
    auto art = std::make_shared<LibraryIconEngine::Art>();
    if(decode(data, *art).isEmpty()) return {};
    return QIcon(new LibraryIconEngine(std::move(art)));
}

// Only a regular file of a bounded size is opened: never a FIFO or a device.
QByteArray readBounded(const QString& file, qint64 limit) {
    const QFileInfo info(file);
    if(!info.isFile() || info.size() > limit) return {};
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? f.read(limit + 1) : QByteArray();
}

bool safeIconName(const QString& name) {
    static const QRegularExpression accepted(QStringLiteral("^[a-z]+-[0-9a-f]{12}\\.(svg|png|ico)$"));
    return accepted.match(name).hasMatch();
}

QByteArray toJson(const ExplorerLibraries::State& state) {
    QJsonArray order;
    QJsonObject libraries;
    for(const auto id : state.order) order.append(QLatin1String(ExplorerLibraries::key(id)));
    for(int i = 0; i < ExplorerLibraries::kCount; ++i) {
        const auto& library = state.libraries[i];
        QJsonObject o;
        if(!library.path.isEmpty()) o.insert(QStringLiteral("path"), library.path);
        if(library.shown) o.insert(QStringLiteral("visible"), *library.shown);
        if(!library.icon.isEmpty()) o.insert(QStringLiteral("icon"), library.icon);
        if(!o.isEmpty()) libraries.insert(QLatin1String(ExplorerLibraries::key(ExplorerLibraries::Id(i))), o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("order"), order);
    root.insert(QStringLiteral("libraries"), libraries);
    return QJsonDocument(root).toJson();
}

}  // namespace

ExplorerLibraries::ExplorerLibraries(QObject* parent) : QObject(parent) {}

const char* ExplorerLibraries::key(Id id) {
    static const char* const keys[kCount] = {"desktop", "downloads", "documents", "pictures", "music", "videos"};
    return keys[id];
}

int ExplorerLibraries::idOfKey(const QString& text) {
    for(int i = 0; i < kCount; ++i) if(text == QLatin1String(key(Id(i)))) return i;
    return -1;
}

QString ExplorerLibraries::name(Id id) {
    static const char* const names[kCount] = {
        QT_TRANSLATE_NOOP("PCManFM::ExplorerNav", "Área de Trabalho"), QT_TRANSLATE_NOOP("PCManFM::ExplorerNav", "Downloads"),
        QT_TRANSLATE_NOOP("PCManFM::ExplorerNav", "Documentos"), QT_TRANSLATE_NOOP("PCManFM::ExplorerNav", "Imagens"),
        QT_TRANSLATE_NOOP("PCManFM::ExplorerNav", "Músicas"), QT_TRANSLATE_NOOP("PCManFM::ExplorerNav", "Vídeos")};
    return QCoreApplication::translate("PCManFM::ExplorerNav", names[id]);
}

QList<ExplorerLibraries::Id> ExplorerLibraries::defaultOrder() { return {Downloads, Documents, Pictures, Music, Videos, Desktop}; }

QString ExplorerLibraries::defaultPath(Id id) {
    static constexpr QStandardPaths::StandardLocation locations[kCount] = {
        QStandardPaths::DesktopLocation, QStandardPaths::DownloadLocation, QStandardPaths::DocumentsLocation,
        QStandardPaths::PicturesLocation, QStandardPaths::MusicLocation, QStandardPaths::MoviesLocation};
    const QString dir = QStandardPaths::writableLocation(locations[id]);
    return dir.isEmpty() ? QString() : QDir::cleanPath(dir);
}

QString ExplorerLibraries::path(Id id) {
    // the first question on the GUI thread reads the file; a worker only reads what the GUI thread already published
    if(!sLoaded.load() && QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread()) instance();
    {
        QMutexLocker lock(&sPathMutex);
        if(!sCustomPaths[id].isEmpty()) return sCustomPaths[id];
    }
    return defaultPath(id);
}

bool ExplorerLibraries::isCustomPath(Id id) {
    if(!sLoaded.load() && QCoreApplication::instance() && QThread::currentThread() == QCoreApplication::instance()->thread()) instance();
    QMutexLocker lock(&sPathMutex);
    return !sCustomPaths[id].isEmpty();
}

bool ExplorerLibraries::isChosenFolder(const QString& dir) {
    if(dir.isEmpty()) return false;
    const QString clean = QDir::cleanPath(dir);
    for(int i = 0; i < kCount; ++i)
        if(isCustomPath(Id(i)) && path(Id(i)) == clean) return true;
    return false;
}

bool ExplorerLibraries::isMovedHere(const QString& dir) {
    if(dir.isEmpty()) return false;
    const QString clean = QDir::cleanPath(dir);
    for(int i = 0; i < kCount; ++i)
        if(isCustomPath(Id(i)) && path(Id(i)) == clean && instance()->state_.libraries[i].shown.value_or(true)) return true;
    return false;
}

bool ExplorerLibraries::unpinMovedHere(const QString& dir) {
    if(!isMovedHere(dir)) return false;
    const QString clean = QDir::cleanPath(dir);
    State next = instance()->state_;
    for(int i = 0; i < kCount; ++i)
        if(isCustomPath(Id(i)) && path(Id(i)) == clean) next.libraries[i].shown = false;
    instance()->apply(next);
    return true;
}

bool ExplorerLibraries::showMovedHere(const QString& dir) {
    if(dir.isEmpty()) return false;
    const QString clean = QDir::cleanPath(dir);
    for(int i = 0; i < kCount; ++i) {
        if(isCustomPath(Id(i)) && path(Id(i)) == clean && instance()->state_.libraries[i].shown == std::optional<bool>(false)) {
            instance()->setShown(Id(i), true);
            return true;
        }
    }
    return false;
}

bool ExplorerLibraries::hasCustomIcons() { return sHasIcons.load(std::memory_order_relaxed); }

QIcon ExplorerLibraries::customIcon(Id id) { return sIcons[id]; }

QIcon ExplorerLibraries::iconForPath(const QString& localPath) {
    if(!hasCustomIcons() || localPath.isEmpty()) return {};
    const QString clean = QDir::cleanPath(localPath);
    for(const auto& folder : std::as_const(sIconFolders))
        if(folder.first == clean) return folder.second;
    return {};
}

bool ExplorerLibraries::readIcon(const QString& file, Library& library, QString* error) {
    const QFileInfo info(file);
    const auto refuse = [error](const QString& why) { if(error) *error = why; return false; };
    if(!info.isFile()) return refuse(tr("Não foi possível ler o arquivo."));
    if(info.size() > kMaxIconBytes) return refuse(tr("O arquivo é grande demais (o limite é 1 MB)."));
    const QByteArray data = readBounded(file, kMaxIconBytes);
    LibraryIconEngine::Art art;
    const QString suffix = decode(data, art);
    if(suffix.isEmpty()) return refuse(tr("O arquivo não é uma imagem SVG, PNG ou ICO válida (PNG e ICO até 2048 × 2048 pixels)."));
    // the name carries a hash of the content: another picture is another file, never a stale one
    library.icon = QStringLiteral("icon-%1.%2").arg(QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex().left(12)), suffix);
    library.iconData = data;
    return true;
}

QIcon ExplorerLibraries::iconOf(const Library& library) {
    if(library.icon.isEmpty()) return {};
    if(!library.iconData.isEmpty()) return iconFromData(library.iconData);
    return iconFromData(readBounded(iconFolder(directory()) + u'/' + library.icon, kMaxIconBytes));
}

QString ExplorerLibraries::placeOf(const QString& localPath) {
    return QString::fromUtf8(Fm::FilePath::fromLocalPath(QFile::encodeName(localPath).constData()).toString().get());
}

QString ExplorerLibraries::directory() {
    if(!sDirectoryOverride.isEmpty()) return sDirectoryOverride;
    if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) return app->settings().profileDir(app->settings().profileName());
    return Settings::profileDir(sProfile.isEmpty() ? QStringLiteral("default") : sProfile);
}

void ExplorerLibraries::setProfile(const QString& profile) {
    sProfile = profile;
    if(sInstance) instance();
}

#ifdef EXPLORER_TEST_HOOKS
void ExplorerLibraries::setDirectoryForTests(const QString& directoryForTests) {
    sDirectoryOverride = directoryForTests;
    instance()->load();
    Q_EMIT instance()->changed();
}
#endif

ExplorerLibraries* ExplorerLibraries::instance() {
    if(!sInstance) {
        sInstance = new ExplorerLibraries(QCoreApplication::instance());
        sInstance->load();
    } else if(sDirectoryOverride.isEmpty() && sInstance->loadedProfile_ != profileOfThisProcess()) {
        sInstance->load();   // the application loaded another profile since the first question
    }
    return sInstance;
}

// Paths absolute and clean (the XDG folder itself = not customised), every library once in the order, unknown names dropped.
ExplorerLibraries::State ExplorerLibraries::normalized(State state) {
    for(int i = 0; i < kCount; ++i) {
        Library& library = state.libraries[i];
        if(!library.path.isEmpty()) {
            library.path = QDir::isAbsolutePath(library.path) ? QDir::cleanPath(library.path) : QString();
            if(library.path == defaultPath(Id(i))) library.path.clear();
        }
        if(library.icon.isEmpty()) library.iconData.clear();
    }
    QList<Id> order;
    for(const Id id : std::as_const(state.order)) if(int(id) >= 0 && int(id) < kCount && !order.contains(id)) order << id;
    for(const Id id : defaultOrder()) if(!order.contains(id)) order << id;
    state.order = order;
    return state;
}

void ExplorerLibraries::load() {
    ExplorerAsyncSave::waitIdle();   // a write still queued is what must be read
    loadedProfile_ = profileOfThisProcess();
    loadedFrom_ = directory();
    State state;
    const QByteArray text = readBounded(loadedFrom_ + QStringLiteral("/libraries.json"), kMaxStateBytes);
    const QJsonObject root = QJsonDocument::fromJson(text).object();
    QList<Id> order;
    const QJsonArray orderArray = root.value(QStringLiteral("order")).toArray();
    for(const auto& value : orderArray)
        if(const int id = idOfKey(value.toString()); id >= 0) order << Id(id);
    state.order = order;
    const QJsonObject libraries = root.value(QStringLiteral("libraries")).toObject();
    for(int i = 0; i < kCount; ++i) {
        const QJsonObject o = libraries.value(QLatin1String(key(Id(i)))).toObject();
        Library& library = state.libraries[i];
        library.path = o.value(QStringLiteral("path")).toString();
        if(o.value(QStringLiteral("visible")).isBool()) library.shown = o.value(QStringLiteral("visible")).toBool();
        const QString icon = o.value(QStringLiteral("icon")).toString();
        if(safeIconName(icon)) library.icon = icon;
    }
    state_ = normalized(state);
    publish();
}

// The paths for every thread and the pictures, read once here: no paint ever opens a file.
void ExplorerLibraries::publish() {
    {
        QMutexLocker lock(&sPathMutex);
        for(int i = 0; i < kCount; ++i) sCustomPaths[i] = state_.libraries[i].path;
    }
    bool any = false;
    for(int i = 0; i < kCount; ++i) {
        Library& library = state_.libraries[i];
        QIcon icon;
        if(!library.icon.isEmpty()) {
            icon = iconFromData(!library.iconData.isEmpty() ? library.iconData : readBounded(iconFolder(loadedFrom_) + u'/' + library.icon, kMaxIconBytes));
            if(icon.isNull()) library.icon.clear();   // the stored copy is gone or damaged: the standard icon
        }
        library.iconData.clear();
        sIcons[i] = icon;
        any = any || !icon.isNull();
    }
    sLoaded.store(true);
    sIconFolders.clear();
    for(const Id id : std::as_const(state_.order))
        if(!sIcons[id].isNull()) sIconFolders.append({path(id), sIcons[id]});
    sHasIcons.store(any, std::memory_order_relaxed);
}

void ExplorerLibraries::setShown(Id id, bool shown) {
    State next = state_;
    next.libraries[id].shown = shown;
    apply(next);
}

void ExplorerLibraries::apply(const State& requested, const QStringList& unhide) {
    const State next = normalized(requested);
    if(next == state_ && unhide.isEmpty()) return;
    QStringList places = unhide;
    for(int i = 0; i < kCount; ++i) {
        const Library& before = state_.libraries[i];
        const Library& after = next.libraries[i];
        if(after.shown == std::optional<bool>(true) && (before.shown != after.shown || before.path != after.path)) {
            const QString dir = after.path.isEmpty() ? defaultPath(Id(i)) : after.path;
            places << placeOf(dir);
        }
    }
    const bool stateChanged = next != state_;
    state_ = next;
    QList<QPair<QString, QByteArray>> pictures;
    for(const Library& library : std::as_const(state_.libraries))
        if(!library.icon.isEmpty() && !library.iconData.isEmpty()) pictures.append({library.icon, library.iconData});
    publish();
    // A process without an Application (the file dialog of other programs) never writes the profile: what is switched off on its pane
    // lasts as long as that dialog, as the hidden places do.
    if(stateChanged && (qobject_cast<Application*>(QCoreApplication::instance()) || !sDirectoryOverride.isEmpty())) {
        const QString folder = loadedFrom_;
        const State written = state_;
        ExplorerAsyncSave::run([folder, written, pictures] {
            const QString json = folder + QStringLiteral("/libraries.json");
            const QString icons = iconFolder(folder);
            QStringList used;
            for(const Library& library : written.libraries) if(!library.icon.isEmpty()) used << library.icon;
            if(!pictures.isEmpty()) QDir().mkpath(icons);
            for(const auto& picture : pictures) {
                QSaveFile f(icons + u'/' + picture.first);
                if(f.open(QIODevice::WriteOnly)) { f.write(picture.second); f.commit(); }
            }
            if(written == State()) QFile::remove(json);   // standard libraries: no file, like a profile that never had one
            else {
                QDir().mkpath(folder);
                QSaveFile f(json);
                if(f.open(QIODevice::WriteOnly)) { f.write(toJson(written)); f.commit(); }
            }
            const QStringList stored = QDir(icons).entryList(QDir::Files);
            for(const QString& file : stored) if(safeIconName(file) && !used.contains(file)) QFile::remove(icons + u'/' + file);
            if(used.isEmpty()) QDir().rmdir(icons);
        });
    }
    if(!places.isEmpty()) {
        if(auto* app = qobject_cast<Application*>(QCoreApplication::instance()))
            for(const QString& place : std::as_const(places)) app->settings().setHiddenPlace(place, false);
        Q_EMIT placesShown(places);
    }
    Q_EMIT changed();
}

}  // namespace PCManFM
