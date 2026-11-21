// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorericons.h"
#include "explorericons_personal.h"
#include <QCoreApplication>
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
#include <QVariant>
#include "exploreranimation.h"

static void initializeExplorerIconResources() {
    static const bool initialized = [] { Q_INIT_RESOURCE(explorer_icons); Q_INIT_RESOURCE(fluent_icons); return true; }();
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

// Picks the light or dark artwork for the effective colour scheme (dark SVGs are generated with the dark palette;
// artwork without a dark variant goes through recolorForDark). Disabled is the Normal glyph at 36 % opacity, so
// icons without a Disabled file never look enabled. The device pixel ratio is applied exactly once, by the inner
// QIcon, and passed through scaledPixmap().
class ThemedSvgEngine final : public QIconEngine {
public:
    ThemedSvgEngine(QIcon plain, QIcon dark) : plain_(std::move(plain)), dark_(std::move(dark)) {}
    QIconEngine* clone() const override { return new ThemedSvgEngine(plain_, dark_); }
    QString key() const override { return QStringLiteral("explorer-themed-svg"); }
    QString iconName() override { return plain_.name(); }
    bool isNull() override { return plain_.isNull(); }
    QSize actualSize(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return plain_.actualSize(size, mode, state); }
    QList<QSize> availableSizes(QIcon::Mode mode, QIcon::State state) override { return plain_.availableSizes(mode, state); }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override { return scaledPixmap(size, mode, state, 1.0); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override {
        const bool dark = ExplorerAnimation::darkMode();
        const quint64 key = (quint64(quint32(size.width())) << 40) | (quint64(quint32(size.height())) << 16)
                          | (quint64(quint32(qRound(scale * 100)) & 0xfff) << 4) | (quint64(mode) << 2) | (quint64(state) << 1) | quint64(dark);
        const auto hit = cache_.constFind(key);
        if(hit != cache_.cend()) return hit.value();
        const QIcon& source = (dark && !dark_.isNull()) ? dark_ : plain_;
        // The inner icon is asked for `size` at `scale` (it multiplies once); Disabled is made here, not by Qt.
        QPixmap base = source.pixmap(size, scale, mode == QIcon::Disabled ? QIcon::Normal : mode, state);
        if(dark && dark_.isNull()) {
            const qreal dpr = base.devicePixelRatio();
            base = QPixmap::fromImage(ExplorerIcons::recolorForDark(base.toImage()));
            base.setDevicePixelRatio(dpr);
        }
        if(mode == QIcon::Disabled && !base.isNull()) {
            QPixmap faded(base.size());
            faded.setDevicePixelRatio(base.devicePixelRatio());
            faded.fill(Qt::transparent);
            QPainter painter(&faded);
            painter.setOpacity(kDisabledOpacity);
            painter.drawPixmap(0, 0, base);
            painter.end();
            base = faded;
        }
        cache_.insert(key, base);
        return base;
    }
    void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const qreal dpr = painter->device() ? painter->device()->devicePixelRatio() : 1.0;
        painter->drawPixmap(rect, scaledPixmap(rect.size(), mode, state, dpr));
    }
private:
    QIcon plain_;
    QIcon dark_;
    mutable QHash<quint64, QPixmap> cache_;
};
}

QString ExplorerIcons::themeName(bool dark) {
    return dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent");
}

QString ExplorerIcons::resourcePath(const QString& name, bool dark) {
    const auto it = registry().constFind(name);
    if(it == registry().cend()) return {};
    return QStringLiteral(":/icons/") + themeName(dark) + QStringLiteral("/scalable/") + it.value() + QStringLiteral(".svg");
}

QString ExplorerIcons::resourcePath(const QString& name) {
    return resourcePath(name, false);
}

QIcon ExplorerIcons::icon(const QString& name) {
    const QString light = resourcePath(name, false);
    const QString dark = resourcePath(name, true);
    if(light.isEmpty() || !QFile::exists(light) || !QFile::exists(dark)) return {};
    if(QCoreApplication::instance() && QCoreApplication::instance()->property("grektoFolder11PersonalActive").toBool()
       && Folder11Personal::overrides(name)) {
        const QIcon local = QIcon::fromTheme(name);
        if(!local.isNull()) return QIcon(new ThemedSvgEngine(local, local));
    }
    return QIcon(new ThemedSvgEngine(QIcon(light), QIcon(dark)));
}

void ExplorerIcons::installTheme() {
    initializeExplorerIconResources();
    const QString personalPath = Folder11Personal::themePath();
    const bool active = !personalPath.isEmpty();
    QStringList paths = QIcon::themeSearchPaths();
    if(active && !paths.contains(personalPath)) {
        // Give the private cache and its embedded Fluent parent precedence in this process only.
        paths.removeAll(QStringLiteral(":/icons"));
        paths.prepend(QStringLiteral(":/icons"));
        paths.prepend(personalPath);
        QIcon::setThemeSearchPaths(paths);
    } else if(!paths.contains(QStringLiteral(":/icons"))) {
        paths << QStringLiteral(":/icons");
        QIcon::setThemeSearchPaths(paths);
    }
    const bool dark = ExplorerAnimation::darkMode();
    const QString fluent = themeName(dark);
    const QString theme = active ? Folder11Personal::themeName(dark) : fluent;
    if(QIcon::themeName() != theme) QIcon::setThemeName(theme);
    if(QIcon::fallbackThemeName() != fluent) QIcon::setFallbackThemeName(fluent);
    if(auto* app = QCoreApplication::instance()) app->setProperty("grektoFolder11PersonalActive", active);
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
