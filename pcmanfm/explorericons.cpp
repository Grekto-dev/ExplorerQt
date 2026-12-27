// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorericons.h"
#include <QFile>
#include <QHash>
#include <QIconEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPaintDevice>
#include <QPixmap>
#include <QResource>
#include <QRgb>
#include <QSet>
#include <QStringList>
#include "exploreranimation.h"
#include "explorericonframe.h"
#include "explorerwindowsicons.h"

static void initializeExplorerIconResources() {
    static const bool initialized = [] {
        Q_INIT_RESOURCE(explorer_icons);
        Q_INIT_RESOURCE(fluent_icons);
        Q_INIT_RESOURCE(redrawn_icons);   // the project's own redrawn art (icons/clean), always compiled in: layer 2 of the Windows theme
        return true;
    }();
    Q_UNUSED(initialized)
}

namespace PCManFM {
namespace {
constexpr qreal kDisabledOpacity = 0.36;   // icons/fluent/palette.json "disabled_opacity"
constexpr int kFluentInk = 0x21;           // fill of every Fluent source glyph (#212121)
constexpr int kDarkInk = 0xeb;             // palette "action" colour of the dark scheme

// name -> "<context>/<canonical name>" (aliases share the canonical file), generated next to the themes (scripts/build_fluent_theme.py).
const QHash<QString, QString>& registry() {
    static const QHash<QString, QString> entries = [] {
        QHash<QString, QString> map;
        initializeExplorerIconResources();
        QFile file(QStringLiteral(":/icons/names.json"));
        if(!file.open(QIODevice::ReadOnly)) return map;
        const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
        for(auto it = object.constBegin(); it != object.constEnd(); ++it) map.insert(it.key(), it.value().toString());
        return map;
    }();
    return entries;
}

// The project's own redrawn art (icons/clean -> tools/icons/build_clean_theme.py, themes win11-redrawn[-dark], Inherits=win11-fluent[-dark]).
// name -> "<context>/<canonical name>" of the REDRAWN names only (redrawn-names.json) and alias -> canonical Fluent name for the aliases of
// names that were not redrawn (redrawn-aliases.json). Used while the Windows theme is in use; in Fluent only
// for the roles of redrawnInEveryTheme().
QHash<QString, QString> readJsonMap(const QString& path) {
    QHash<QString, QString> map;
    initializeExplorerIconResources();
    QFile file(path);
    if(!file.open(QIODevice::ReadOnly)) return map;
    const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
    for(auto it = object.constBegin(); it != object.constEnd(); ++it) map.insert(it.key(), it.value().toString());
    return map;
}
const QHash<QString, QString>& redrawnRegistry() { static const QHash<QString, QString> m = readJsonMap(QStringLiteral(":/icons/redrawn-names.json")); return m; }
const QHash<QString, QString>& redrawnFallbackAliases() { static const QHash<QString, QString> m = readJsonMap(QStringLiteral(":/icons/redrawn-aliases.json")); return m; }
QString redrawnThemeName(bool dark) { return dark ? QStringLiteral("win11-redrawn-dark") : QStringLiteral("win11-redrawn"); }

bool g_preferWindows = false;   // Settings Appearance/IconTheme (default fluent); EXPLORER_ICON_SET overrides it
bool g_preferDownloaded = false;   // Settings Appearance/PreferDownloadedIcons: the downloaded .ico before the project's drawing

// EXPLORER_ICON_SET=fluent|windows wins over the preference (tests, screenshots); anything else is ignored. `windows` still needs a loaded,
// verified cache: nothing here can make the app download.
bool windowsSetInUse() {
    if(!WindowsIcons::loaded()) return false;
    const QString env = qEnvironmentVariable("EXPLORER_ICON_SET").trimmed().toLower();
    if(env == QLatin1String("fluent")) return false;
    if(env == QLatin1String("windows")) return true;
    return g_preferWindows;
}

// The redrawn roles that belong to BOTH icon themes: Fluent has no glyph for them. "Open in Terminal" is the one coloured picture of the Windows menus; the others
// are the commands of the selection on the command bar, which showed a generic picture there (an image file, a refresh arrow, an archive) and this drawing in the menus.
bool redrawnInEveryTheme(const QString& name) {
    static const QSet<QString> roles = {
        QStringLiteral("terminal"), QStringLiteral("set-as-wallpaper"), QStringLiteral("rotate-left"), QStringLiteral("rotate-right"), QStringLiteral("extract-all"),
        QStringLiteral("recycle-empty"), QStringLiteral("recycle-restore-all"), QStringLiteral("recycle-restore-selected"), QStringLiteral("eject"), QStringLiteral("mount-image"),
    };
    return roles.contains(name);
}

// A role only the Windows set names (drive-system, recycle-bin-full...): the Fluent role that stands in for it when the Windows set is off.
QString fluentStandIn(const QString& name) {
    static const QHash<QString, QString> table = {
        {QStringLiteral("drive-system"), QStringLiteral("drive")}, {QStringLiteral("drive-network"), QStringLiteral("network")},
        {QStringLiteral("drive-network-disconnected"), QStringLiteral("network")}, {QStringLiteral("recycle-bin-empty"), QStringLiteral("delete")},
        {QStringLiteral("recycle-bin-full"), QStringLiteral("trash")}, {QStringLiteral("folder-with-items"), QStringLiteral("folder")},
        {QStringLiteral("folder-zip"), QStringLiteral("archive")}, {QStringLiteral("folder-contacts"), QStringLiteral("folder")},
        {QStringLiteral("folder-saved-games"), QStringLiteral("folder")}, {QStringLiteral("folder-links"), QStringLiteral("folder")},
        {QStringLiteral("folder-searches"), QStringLiteral("folder")}, {QStringLiteral("library-documents"), QStringLiteral("documents")},
        {QStringLiteral("library-pictures"), QStringLiteral("pictures")}, {QStringLiteral("library-music"), QStringLiteral("music")},
        {QStringLiteral("library-videos"), QStringLiteral("videos")}, {QStringLiteral("file-unknown"), QStringLiteral("unknown")},
        {QStringLiteral("file-zero"), QStringLiteral("document-generic")}, {QStringLiteral("file-config"), QStringLiteral("document-generic")},
        {QStringLiteral("file-lnk-overlay"), QStringLiteral("shortcut")}, {QStringLiteral("dialog-warning"), QStringLiteral("unknown")},
        {QStringLiteral("dialog-file-delete"), QStringLiteral("delete")},
    };
    return table.value(name);
}

struct RasterKey {
    QSize pixelBox;
    qreal dpr;
    QIcon::Mode mode;
    QIcon::State state;
    bool dark;
    int layer;   // 0 Fluent, 1 redrawn, 2 downloaded Windows icon
    quint64 epoch;   // IconFrame::epoch(): a theme change or a re-download drops what was framed before

    friend bool operator==(const RasterKey& a, const RasterKey& b) noexcept {
        return a.pixelBox == b.pixelBox && a.dpr == b.dpr && a.mode == b.mode && a.state == b.state
            && a.dark == b.dark && a.layer == b.layer && a.epoch == b.epoch;
    }
    friend size_t qHash(const RasterKey& key, size_t seed) noexcept {
        return qHashMulti(seed, key.pixelBox.width(), key.pixelBox.height(), key.dpr,
                          int(key.mode), int(key.state), key.dark, key.layer, key.epoch);
    }
};

// Re-resolve the artwork for the current scheme/set, even on an existing QIcon.
// Disabled is still the Normal artwork at 36 % opacity.
class ThemedSvgEngine final : public QIconEngine {
public:
    explicit ThemedSvgEngine(QString name) : name_(std::move(name)) {}
    QIconEngine* clone() const override { return new ThemedSvgEngine(name_); }
    QString key() const override { return QStringLiteral("explorer-themed-svg"); }
    QString iconName() override { return {}; }   // not a theme icon: Qt must not re-resolve it by name
    bool isNull() override { return false; }     // ExplorerIcons::icon() only creates it for resolvable names
    QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return fileIcon(artPath()).actualSize(size, mode, state); }
    QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override { return fileIcon(artPath()).availableSizes(mode, state); }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return rasterize(size, mode, state, 1.0); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
        // QIcon passed a device-pixel size to this virtual before Qt 6.8.
        return rasterize(size, mode, state, scale);
#else
        return rasterize(size * scale, mode, state, scale);
#endif
    }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
        painter->drawPixmap(rect, rasterize(rect.size() * dpr, mode, state, dpr));
    }
private:
    // The SVG that stands for this role while no downloaded icon is used: the redrawn art when that layer has it, else Fluent.
    QString artPath() const {
        QString path = ExplorerIcons::resourcePath(name_, false);
        if(path.isEmpty()) { const QString stand = fluentStandIn(name_); if(!stand.isEmpty()) path = ExplorerIcons::resourcePath(stand, false); }
        return path;
    }
    QPixmap rasterize(const QSize& pixelBox, QIcon::Mode mode, QIcon::State state, qreal dpr) {
        if(pixelBox.isEmpty()) return {};
        const bool dark = ExplorerAnimation::darkMode();
        // Three layers, in this order (docs/fidelity/icon-themes.md): the user's downloaded Windows icon, the project's redrawn art, Fluent.
        const bool windows = ExplorerIcons::hasWindowsArt(name_);
        const bool redrawn = !windows && ExplorerIcons::hasRedrawnArt(name_);
        // The resource variant is a function of name_ (per engine), the scheme/theme and the fitted physical size.
        // The cached pixmap also carries DPR metadata, so keep the exact value even for identical physical boxes.
        const RasterKey key{pixelBox, dpr, mode, state, dark, windows ? 2 : redrawn ? 1 : 0, IconFrame::epoch()};
        const auto hit = cache_.constFind(key);
        if(hit != cache_.cend()) return hit.value();
        // The bundled canvases are square; match the variant to the edge that actually limits the raster.
        const int pixels = qMin(pixelBox.width(), pixelBox.height());
        QImage hayden;   // the user's downloaded icon: coloured, the same in both schemes; the best frame of the ICO for this size
        if(windows) hayden = WindowsIcons::bestFrame(name_, pixels);   // nothing decodable: the role falls to the next layer
        const bool useHayden = !hayden.isNull();
        const bool redrawnFallback = !redrawn && ExplorerIcons::hasRedrawnArt(name_);   // a downloaded icon that could not be decoded
        const QString stand = fluentStandIn(name_);
        const QString& fluentName = ExplorerIcons::resourcePath(name_, false).isEmpty() && !stand.isEmpty() ? stand : name_;
        const bool useRedrawn = redrawn || redrawnFallback;
        const IconFrame::Category category = IconFrame::categoryOf(name_);
        // A small page keeps the drawing made by hand for 32 px, also where the frame below redraws it a little smaller (32) or where there is none
        // for the exact size (20, 24): the large art has hairlines, and a page of text lines came out blank. The text document is nothing but
        // its lines, so it keeps that drawing up to the 48 px of Medium icons and Tiles, and takes the 16 px one, with fewer lines, at 20.
        const bool textPage = useRedrawn && redrawnRegistry().value(name_) == QLatin1String("mimetypes/text-document");
        const int handDrawn = useRedrawn && category == IconFrame::Category::Sheet && pixels > 16 && pixels <= (textPage ? 48 : 32) ? (textPage && pixels < 24 ? 16 : 32) : 0;
        // One layer's picture of this role at a device-pixel `side` (normal mode; Disabled is applied once at the end).
        const auto layerImage = [&](int side) -> QImage {
            if(useHayden) return side == pixels ? hayden : WindowsIcons::bestFrame(name_, side);
            // redrawn: the hand-hinted variant for exactly this device-pixel size when there is one (<name>@16 ...), else the scalable art
            const int art = handDrawn ? handDrawn : side;
            const QString darkPath = useRedrawn ? ExplorerIcons::resourcePath(name_, true, art) : ExplorerIcons::resourcePath(fluentName, true);
            const QString lightPath = useRedrawn ? ExplorerIcons::resourcePath(name_, false, art) : ExplorerIcons::resourcePath(fluentName, false);
            const bool darkArt = dark && !darkPath.isEmpty() && QFile::exists(darkPath);
            const QString path = dark ? darkPath : lightPath;
            const bool recolor = dark && !darkArt && !lightPath.isEmpty();
            const QString& source = recolor ? lightPath : path;
            // Render at 1× into the already physical box; never let the inner engine apply DPR again.
            QPixmap px = source.isEmpty() ? QPixmap() : fileIcon(source).pixmap(QSize(side, side), 1.0, QIcon::Normal, state);
            if(px.isNull()) return {};
            QImage img = px.toImage();
            return recolor ? ExplorerIcons::recolorForDark(img) : img;
        };
        // THE seam of the icon sizes (docs/fidelity/icon-sizing.md): whichever layer answered, a file / folder / drive role is fitted to the
        // standard frame of its category here, after the layers and before anything is painted; the sources are never modified.
        QImage image;
        if(category != IconFrame::Category::None && IconFrame::enabled()) {
            // Process-wide, because ExplorerIcons::icon() makes a new engine at every call: the framed picture of a role at a size is made once per theme epoch.
            const QString framedKey = QStringLiteral("%1|%2|%3|%4|%5|%6").arg(name_).arg(pixels).arg(dark).arg(key.layer).arg(int(state)).arg(key.epoch);
            static QMutex framedMutex;
            static QHash<QString, QImage> framed;
            {
                QMutexLocker lock(&framedMutex);
                const auto found = framed.constFind(framedKey);
                if(found != framed.cend()) image = found.value();
            }
            if(image.isNull()) {
                image = IconFrame::normalize(layerImage, category, pixels);
                QMutexLocker lock(&framedMutex);
                if(framed.size() > 4096) framed.clear();
                framed.insert(framedKey, image);
            }
        } else if(useHayden) {
            image = hayden;
        } else {
            // not framed: the layer as it is (a non-square box keeps its aspect)
            const int w = pixelBox.width(), h = pixelBox.height();
            if(w == h) image = layerImage(w);
            else {
                const QString darkPath = useRedrawn ? ExplorerIcons::resourcePath(name_, true, pixels) : ExplorerIcons::resourcePath(fluentName, true);
                const QString lightPath = useRedrawn ? ExplorerIcons::resourcePath(name_, false, pixels) : ExplorerIcons::resourcePath(fluentName, false);
                const bool darkArt = dark && !darkPath.isEmpty() && QFile::exists(darkPath);
                const QString path = dark ? darkPath : lightPath;
                const bool recolor = dark && !darkArt && !lightPath.isEmpty();
                const QString& source = recolor ? lightPath : path;
                const QPixmap px = source.isEmpty() ? QPixmap() : fileIcon(source).pixmap(pixelBox, 1.0, QIcon::Normal, state);
                if(!px.isNull()) image = recolor ? ExplorerIcons::recolorForDark(px.toImage()) : px.toImage();
            }
        }
        if(image.isNull()) return {};
        QPixmap base = QPixmap::fromImage(image);
        if(mode == QIcon::Disabled) {
            QPixmap faded(base.size());
            faded.fill(Qt::transparent);
            QPainter painter(&faded);
            painter.setOpacity(kDisabledOpacity);
            painter.drawPixmap(0, 0, base);
            painter.end();
            base = faded;
        }
        base.setDevicePixelRatio(dpr);
        if(cache_.size() > 512) cache_.clear();
        cache_.insert(key, base);
        return base;
    }

    const QIcon& fileIcon(const QString& path) const {
        auto it = files_.find(path);
        if(it == files_.end()) it = files_.insert(path, QIcon(path));
        return it.value();
    }
    QString name_;
    mutable QHash<QString, QIcon> files_;
    QHash<RasterKey, QPixmap> cache_;
};
}

bool ExplorerIcons::windowsSetActive() { return windowsSetInUse(); }
void ExplorerIcons::setWindowsSetPreferred(bool windows) { g_preferWindows = windows; }
bool ExplorerIcons::windowsSetPreferred() { return g_preferWindows; }
void ExplorerIcons::setDownloadedIconsPreferred(bool preferred) { g_preferDownloaded = preferred; }
bool ExplorerIcons::downloadedIconsPreferred() { return g_preferDownloaded; }
bool ExplorerIcons::hasRedrawnArt(const QString& name) {
    if(name.isEmpty() || !(windowsSetInUse() || redrawnInEveryTheme(name))) return false;
    const auto redrawn = redrawnRegistry().constFind(name);
    if(redrawn == redrawnRegistry().cend()) return false;
    for(const bool dark : {false, true})
        if(!QFile::exists(QStringLiteral(":/icons/") + redrawnThemeName(dark) + QStringLiteral("/scalable/") + redrawn.value() + QStringLiteral(".svg"))) return false;
    return true;
}
QString ExplorerIcons::redrawnArtPath(const QString& name, bool dark) {
    const auto redrawn = redrawnRegistry().constFind(name);
    if(redrawn == redrawnRegistry().cend()) return {};
    const QString path = QStringLiteral(":/icons/") + redrawnThemeName(dark) + QStringLiteral("/scalable/") + redrawn.value() + QStringLiteral(".svg");
    return QFile::exists(path) ? path : QString();
}
bool ExplorerIcons::hasWindowsArt(const QString& name) {
    return !name.isEmpty() && windowsSetInUse() && WindowsIcons::hasRole(name) && (g_preferDownloaded || !hasRedrawnArt(name));
}
QString ExplorerIcons::iconSetName() { return windowsSetInUse() ? QStringLiteral("windows") : QStringLiteral("fluent"); }

QString ExplorerIcons::themeName(bool dark) {
    if(windowsSetInUse()) return g_preferDownloaded ? WindowsIcons::themeName() : redrawnThemeName(dark);
    return dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent");
}

QString ExplorerIcons::resourcePath(const QString& name, bool dark, int pixelSize) {
    // Windows theme (and `terminal` in both): a redrawn name resolves to the project's own art; every other name stays Fluent.
    if(hasRedrawnArt(name)) {
        const QString base = QStringLiteral(":/icons/") + redrawnThemeName(dark) + QLatin1Char('/');
        const QString file = redrawnRegistry().value(name);
        if(pixelSize > 0) {   // hand-hinted variant for exactly this size (NxN/<ctx>/<canonical>.svg), else scalable
            const QString sized = base + QString::number(pixelSize) + QLatin1Char('x') + QString::number(pixelSize) + QLatin1Char('/') + file + QStringLiteral(".svg");
            if(QFile::exists(sized)) return sized;
        }
        return base + QStringLiteral("scalable/") + file + QStringLiteral(".svg");
    }
    const QString fluentTheme = dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent");
    auto it = registry().constFind(name);
    if(it == registry().cend() && windowsSetInUse()) {   // an alias Fluent does not know (drive-removable...): through its canonical name
        const auto canonical = redrawnFallbackAliases().constFind(name);
        if(canonical != redrawnFallbackAliases().cend()) it = registry().constFind(canonical.value());
    }
    if(it == registry().cend()) return {};
    return QStringLiteral(":/icons/") + fluentTheme + QStringLiteral("/scalable/") + it.value() + QStringLiteral(".svg");
}

QString ExplorerIcons::resourcePath(const QString& name, bool dark) { return resourcePath(name, dark, 0); }

QString ExplorerIcons::resourcePath(const QString& name) {
    return resourcePath(name, false, 0);
}

QIcon ExplorerIcons::icon(const QString& name) {
    const QString light = resourcePath(name, false);
    const QString dark = resourcePath(name, true);
    if(!light.isEmpty() && QFile::exists(light) && QFile::exists(dark)) return QIcon(new ThemedSvgEngine(name));
    // A role only the Windows set knows (drive-system...): an icon while that set is on; the Fluent stand-in keeps a QIcon made then valid
    // after a live switch back (the engine re-resolves at every paint).
    if(light.isEmpty() && windowsSetInUse() && WindowsIcons::hasRole(name)) return QIcon(new ThemedSvgEngine(name));
    // The two states of the Recycle Bin exist in every theme (Fluent: the outline / the filled Delete glyph, see fluentStandIn): the places that
    // show the bin follow its state by asking for one of them at every paint.
    if(light.isEmpty() && (name == QLatin1String("recycle-bin-empty") || name == QLatin1String("recycle-bin-full"))) return QIcon(new ThemedSvgEngine(name));
    return {};
}

void ExplorerIcons::installTheme() {
    initializeExplorerIconResources();
    IconFrame::bumpEpoch();   // what the frame normaliser measured belongs to the previous theme
    QStringList paths = QIcon::themeSearchPaths();
    if(!paths.contains(QStringLiteral(":/icons"))) {   // in-process only: no configuration is touched
        paths << QStringLiteral(":/icons");
        QIcon::setThemeSearchPaths(paths);
    }
    const bool dark = ExplorerAnimation::darkMode();
    const QString fluent = dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent");
    const QString theme = themeName(dark);
    if(windowsSetInUse()) {   // the generated freedesktop theme of the verified download, in front of Fluent (roles without a Windows icon)
        paths = QIcon::themeSearchPaths();
        const QString root = WindowsIcons::themeRoot();
        paths.removeAll(root);
        paths << root;
        QIcon::setThemeSearchPaths(paths);   // always set: a re-downloaded theme has the same name, Qt must look again
    }
    if(QIcon::themeName() != theme) QIcon::setThemeName(theme);
    // Windows: win11-redrawn[-dark] (Inherits win11-windows, the downloaded icons, then win11-fluent[-dark]). With "prefer downloaded icons":
    // win11-windows -> the redrawn theme -> Fluent. Fluent mode: Fluent only.
    const QString fallback = !windowsSetInUse() || !g_preferDownloaded ? fluent : redrawnThemeName(dark);
    if(QIcon::fallbackThemeName() != fallback) QIcon::setFallbackThemeName(fallback);
}

QImage ExplorerIcons::recolorForDark(const QImage& source) {
    QImage img = source.convertToFormat(QImage::Format_ARGB32);
    constexpr int wantedY = 175, darkY = 140, neutralSpread = 40;
    for(int y = 0; y < img.height(); ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        for(int x = 0; x < img.width(); ++x) {
            const QRgb px = line[x];
            const int r = qRed(px), g = qGreen(px), b = qBlue(px);
            if(qAlpha(px) == 0) continue;
            if(r == kFluentInk && g == kFluentInk && b == kFluentInk) { line[x] = qRgba(kDarkInk, kDarkInk, kDarkInk, qAlpha(px)); continue; }
            const int luma = (r * 299 + g * 587 + b * 114) / 1000;
            if(luma >= darkY) continue;
            // Other neutral dark strokes take the dark-theme ink; dark accents are lightened until legible.
            if(qMax(r, qMax(g, b)) - qMin(r, qMin(g, b)) < neutralSpread) { line[x] = qRgba(kDarkInk, kDarkInk, kDarkInk, qAlpha(px)); continue; }
            const qreal t = qreal(wantedY - luma) / qreal(255 - luma);
            line[x] = qRgba(r + qRound((255 - r) * t), g + qRound((255 - g) * t), b + qRound((255 - b) * t), qAlpha(px));
        }
    }
    return img;
}
}
