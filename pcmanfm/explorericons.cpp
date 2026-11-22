// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorericons.h"
#include <QFile>
#include <QHash>
#include <QIconEngine>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPaintDevice>
#include <QPixmap>
#include <QResource>
#include <QRgb>
#include <QStringList>
#include "exploreranimation.h"

static void initializeExplorerIconResources() {
    static const bool initialized = [] {
        Q_INIT_RESOURCE(explorer_icons);
        Q_INIT_RESOURCE(fluent_icons);
#ifdef EXPLORER_ICON_THEME_CLEAN
        Q_INIT_RESOURCE(clean_icons);   // -DEXPLORER_ICON_THEME=clean: hand-drawn clean-room theme in front of Fluent
#endif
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

bool g_preferClean = true;   // Settings Appearance/IconSet (default clean); EXPLORER_ICON_SET overrides it

#ifdef EXPLORER_ICON_THEME_CLEAN
// The clean-room theme (icons/clean, tools/icons/build_clean_theme.py) only holds the names that were redrawn; everything
// else resolves to Fluent (Inherits=win11-fluent[-dark] for the theme lookup, registry() for resourcePath()/icon()).
bool cleanThemeAvailable() {
    static const bool available = [] {
        initializeExplorerIconResources();
        return QFile::exists(QStringLiteral(":/icons/win11-clean/index.theme")) && QFile::exists(QStringLiteral(":/icons/win11-clean-dark/index.theme"));
    }();
    return available;
}

// name -> "<context>/<canonical name>" of the redrawn names (generated next to the clean themes as clean-names.json).
const QHash<QString, QString>& cleanRegistry() {
    static const QHash<QString, QString> entries = [] {
        QHash<QString, QString> map;
        if(!cleanThemeAvailable()) return map;
        QFile file(QStringLiteral(":/icons/clean-names.json"));
        if(!file.open(QIODevice::ReadOnly)) return map;
        const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
        for(auto it = object.constBegin(); it != object.constEnd(); ++it) map.insert(it.key(), it.value().toString());
        return map;
    }();
    return entries;
}

// alias of a name that is not redrawn -> its canonical name (clean-aliases.json): window-close, drive-removable... have no Fluent
// entry of their own but their canonical name (close, usb) does.
const QHash<QString, QString>& cleanFallbackAliases() {
    static const QHash<QString, QString> entries = [] {
        QHash<QString, QString> map;
        if(!cleanThemeAvailable()) return map;
        QFile file(QStringLiteral(":/icons/clean-aliases.json"));
        if(!file.open(QIODevice::ReadOnly)) return map;
        const QJsonObject object = QJsonDocument::fromJson(file.readAll()).object();
        for(auto it = object.constBegin(); it != object.constEnd(); ++it) map.insert(it.key(), it.value().toString());
        return map;
    }();
    return entries;
}
#else
bool cleanThemeAvailable() { return false; }
#endif

// EXPLORER_ICON_SET=clean|fluent wins over the preference (tests, screenshots); anything else is ignored.
bool cleanSetInUse() {
    if(!cleanThemeAvailable()) return false;
    const QString env = qEnvironmentVariable("EXPLORER_ICON_SET").trimmed().toLower();
    if(env == QLatin1String("fluent")) return false;
    if(env == QLatin1String("clean")) return true;
    return g_preferClean;
}

struct RasterKey {
    QSize pixelBox;
    qreal dpr;
    QIcon::Mode mode;
    QIcon::State state;
    bool dark;
    bool clean;

    friend bool operator==(const RasterKey& a, const RasterKey& b) noexcept {
        return a.pixelBox == b.pixelBox && a.dpr == b.dpr && a.mode == b.mode && a.state == b.state
            && a.dark == b.dark && a.clean == b.clean;
    }
    friend size_t qHash(const RasterKey& key, size_t seed) noexcept {
        return qHashMulti(seed, key.pixelBox.width(), key.pixelBox.height(), key.dpr,
                          int(key.mode), int(key.state), key.dark, key.clean);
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
    QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return fileIcon(ExplorerIcons::resourcePath(name_, false)).actualSize(size, mode, state); }
    QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override { return fileIcon(ExplorerIcons::resourcePath(name_, false)).availableSizes(mode, state); }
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
    QPixmap rasterize(const QSize& pixelBox, QIcon::Mode mode, QIcon::State state, qreal dpr) {
        if(pixelBox.isEmpty()) return {};
        const bool dark = ExplorerAnimation::darkMode();
        const bool clean = ExplorerIcons::cleanSetActive();
        // The resource variant is a function of name_ (per engine), the scheme/set and the fitted physical size.
        // The cached pixmap also carries DPR metadata, so keep the exact value even for identical physical boxes.
        const RasterKey key{pixelBox, dpr, mode, state, dark, clean};
        const auto hit = cache_.constFind(key);
        if(hit != cache_.cend()) return hit.value();
        // The bundled canvases are square; match the variant to the edge that actually limits the raster.
        const int pixels = qMin(pixelBox.width(), pixelBox.height());
        const QString darkPath = ExplorerIcons::resourcePath(name_, true, pixels);
        const QString lightPath = ExplorerIcons::resourcePath(name_, false, pixels);
        const bool darkArt = dark && !darkPath.isEmpty() && QFile::exists(darkPath);
        const QString path = dark ? darkPath : lightPath;
        const bool recolor = dark && !darkArt && !lightPath.isEmpty();
        const QString& source = recolor ? lightPath : path;
        // Render at 1× into the already physical box; never let the inner engine apply DPR again.
        const auto baseMode = mode == QIcon::Disabled ? QIcon::Normal : mode;
        QPixmap base = source.isEmpty() ? QPixmap() : fileIcon(source).pixmap(pixelBox, 1.0, baseMode, state);
        if(base.isNull()) return base;
        if(recolor) base = QPixmap::fromImage(ExplorerIcons::recolorForDark(base.toImage()));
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

bool ExplorerIcons::cleanSetAvailable() { return cleanThemeAvailable(); }
bool ExplorerIcons::cleanSetActive() { return cleanSetInUse(); }
void ExplorerIcons::setCleanSetPreferred(bool clean) { g_preferClean = clean; }
bool ExplorerIcons::hasCleanArt(const QString& name) {
#ifdef EXPLORER_ICON_THEME_CLEAN
    if(name.isEmpty() || !cleanSetInUse()) return false;
    const auto redrawn = cleanRegistry().constFind(name);
    if(redrawn == cleanRegistry().cend()) return false;
    for(const bool dark : {false, true}) {
        const QString path = QStringLiteral(":/icons/") + themeName(dark) + QStringLiteral("/scalable/") + redrawn.value() + QStringLiteral(".svg");
        if(!QFile::exists(path)) return false;
    }
    return true;
#else
    Q_UNUSED(name)
    return false;
#endif
}
QString ExplorerIcons::iconSetName() { return cleanSetInUse() ? QStringLiteral("clean") : QStringLiteral("fluent"); }

QString ExplorerIcons::themeName(bool dark) {
    if(cleanSetInUse()) return dark ? QStringLiteral("win11-clean-dark") : QStringLiteral("win11-clean");
    return dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent");
}

QString ExplorerIcons::resourcePath(const QString& name, bool dark, int pixelSize) {
#ifdef EXPLORER_ICON_THEME_CLEAN
    if(cleanSetInUse()) {
        const auto redrawn = cleanRegistry().constFind(name);
        if(redrawn != cleanRegistry().cend()) {
            const QString base = QStringLiteral(":/icons/") + themeName(dark) + QLatin1Char('/');
            if(pixelSize > 0) {   // hand-hinted variant for exactly this size (NxN/<ctx>/<canonical>.svg), else scalable
                const QString sized = base + QString::number(pixelSize) + QLatin1Char('x') + QString::number(pixelSize) + QLatin1Char('/') + redrawn.value() + QStringLiteral(".svg");
                if(QFile::exists(sized)) return sized;
            }
            const QString path = base + QStringLiteral("scalable/") + redrawn.value() + QStringLiteral(".svg");
            if(QFile::exists(path)) return path;
        }
    }
#endif
    const QString fluentTheme = dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent");
    auto it = registry().constFind(name);
#ifdef EXPLORER_ICON_THEME_CLEAN
    if(it == registry().cend() && cleanSetInUse()) {   // an alias the Fluent set does not know: go through its canonical name
        const auto canonical = cleanFallbackAliases().constFind(name);
        if(canonical != cleanFallbackAliases().cend()) it = registry().constFind(canonical.value());
    }
#endif
    if(it == registry().cend()) return {};
    return QStringLiteral(":/icons/") + fluentTheme + QStringLiteral("/scalable/") + it.value() + QStringLiteral(".svg");
}

QString ExplorerIcons::resourcePath(const QString& name, bool dark) {
    return resourcePath(name, dark, 0);
}

QString ExplorerIcons::resourcePath(const QString& name) {
    return resourcePath(name, false, 0);
}

QIcon ExplorerIcons::icon(const QString& name) {
    const QString light = resourcePath(name, false);
    const QString dark = resourcePath(name, true);
    if(light.isEmpty() || !QFile::exists(light) || !QFile::exists(dark)) return {};
    return QIcon(new ThemedSvgEngine(name));
}

void ExplorerIcons::installTheme() {
    initializeExplorerIconResources();
    QStringList paths = QIcon::themeSearchPaths();
    if(!paths.contains(QStringLiteral(":/icons"))) {   // in-process only: no configuration is touched
        paths << QStringLiteral(":/icons");
        QIcon::setThemeSearchPaths(paths);
    }
    const QString theme = themeName(ExplorerAnimation::darkMode());
    if(QIcon::themeName() != theme) QIcon::setThemeName(theme);
    if(QIcon::fallbackThemeName() != theme) QIcon::setFallbackThemeName(theme);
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
