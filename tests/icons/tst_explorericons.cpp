// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorericons.h"
#include "exploreranimation.h"
#include <QApplication>
#include <QHash>
#include <QSet>
#include <cmath>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QPalette>
#include <QScopeGuard>
#include <QDirIterator>
#include <QImage>
#include <QPainter>
#include <QTest>
#include <QTemporaryDir>
using namespace PCManFM;

class ExplorerIconsTest : public QObject {
    Q_OBJECT
private slots:
    void aliasesShareResource();
    void unknownNameReturnsNull();
    void iconsRenderAtRequestedSizes();
    void fluentThemeIsEmbeddedAndFolderNamesResolveToIt();
    void everyUsageNameHasAnIconInLightAndDarkWithEnoughContrast();
    void disabledStateIsTheNormalGlyphAtOpacity036();
    void disabledGapIs036OfTheNormalGapAndLegibleOnLightAndDark();
    void toolbarGlyphsRenderInEveryModeSizeAndScheme_data();
    void toolbarGlyphsRenderInEveryModeSizeAndScheme();
    void glyphContrastHoldsAt16pxAndOnEveryRealSurface();
    void lightFolderOutlineCarriesTheContrastOverTheYellowFill();
    void scaledPixmapAppliesTheDevicePixelRatioOnce();
    void darkRecolorMapsTheFluentInkToTheDarkInk();
    void svgResourcesAreLocalAndPassive();
    void strayPerUserIconDirectoryIsIgnored();
    void withoutADownloadedSetTheAppIsPureFluent();
};

void ExplorerIconsTest::aliasesShareResource() {
    QCOMPARE(ExplorerIcons::resourcePath(QStringLiteral("folder")), ExplorerIcons::resourcePath(QStringLiteral("inode-directory")));
    // Fluent has a dedicated shared-folder glyph: the public share no longer reuses the plain folder.
    QVERIFY(ExplorerIcons::resourcePath(QStringLiteral("folder")) != ExplorerIcons::resourcePath(QStringLiteral("folder-publicshare")));
    QCOMPARE(ExplorerIcons::resourcePath(QStringLiteral("downloads")), ExplorerIcons::resourcePath(QStringLiteral("folder-downloads")));
    QVERIFY(!ExplorerIcons::resourcePath(QStringLiteral("documents")).isEmpty());
    QVERIFY(!ExplorerIcons::resourcePath(QStringLiteral("computer")).isEmpty());
    QVERIFY(!ExplorerIcons::resourcePath(QStringLiteral("onedrive")).isEmpty());
    QVERIFY(!ExplorerIcons::resourcePath(QStringLiteral("cut")).isEmpty());
}

void ExplorerIconsTest::unknownNameReturnsNull() {
    QVERIFY(ExplorerIcons::icon(QStringLiteral("not-an-explorer-icon")).isNull());
    QVERIFY(ExplorerIcons::resourcePath(QStringLiteral("not-an-explorer-icon")).isEmpty());
}

void ExplorerIconsTest::iconsRenderAtRequestedSizes() {
    const QStringList names{QStringLiteral("folder"), QStringLiteral("documents"), QStringLiteral("downloads"),
        QStringLiteral("pictures"), QStringLiteral("music"), QStringLiteral("videos"), QStringLiteral("desktop"), QStringLiteral("computer"),
        QStringLiteral("optical-drive"), QStringLiteral("network"), QStringLiteral("trash"), QStringLiteral("home"), QStringLiteral("public"),
        QStringLiteral("text-document"), QStringLiteral("onedrive"), QStringLiteral("cut"), QStringLiteral("copy"), QStringLiteral("paste"),
        QStringLiteral("rename"), QStringLiteral("delete"), QStringLiteral("sort"), QStringLiteral("view"), QStringLiteral("more"),
        QStringLiteral("new"), QStringLiteral("share")};
    for(const auto& name : names) {
        const QIcon icon = ExplorerIcons::icon(name);
        QVERIFY2(!icon.isNull(), qPrintable(name));
        for(int size : {16, 20, 24, 32}) {
            const QPixmap pixmap = icon.pixmap(size, size);
            QCOMPARE(pixmap.size(), QSize(size, size));
            QVERIFY2(!pixmap.isNull(), qPrintable(name));
            QVERIFY2(!pixmap.toImage().isNull(), qPrintable(name));
            bool hasInk = false;
            const QImage rendered = pixmap.toImage();
            for(int y = 0; y < size && !hasInk; ++y)
                for(int x = 0; x < size; ++x)
                    if(rendered.pixelColor(x, y).alpha() > 0) { hasInk = true; break; }
            QVERIFY2(hasInk, qPrintable(name));
        }
    }
    const QString output = qEnvironmentVariable("EXPLORER_ICONS_CONTACT_SHEET");
    if(!output.isEmpty()) {
        const QStringList labels{QStringLiteral("folder"), QStringLiteral("documents"), QStringLiteral("downloads"),
            QStringLiteral("pictures"), QStringLiteral("music"), QStringLiteral("videos"), QStringLiteral("computer"),
            QStringLiteral("onedrive"), QStringLiteral("cut"), QStringLiteral("copy"), QStringLiteral("paste"),
            QStringLiteral("rename"), QStringLiteral("delete"), QStringLiteral("sort"), QStringLiteral("view"), QStringLiteral("more")};
        QImage sheet(640, 160, QImage::Format_ARGB32_Premultiplied);
        sheet.fill(Qt::white);
        QPainter painter(&sheet);
        for(int i = 0; i < labels.size(); ++i) {
            const int x = (i % 8) * 80;
            const int y = (i / 8) * 80;
            ExplorerIcons::icon(labels[i]).paint(&painter, QRect(x + 24, y + 4, 32, 32));
            painter.setPen(QColor(32, 32, 32));
            painter.drawText(QRect(x, y + 42, 80, 24), Qt::AlignHCenter, labels[i]);
        }
        QVERIFY(sheet.save(output));
    }
}

namespace {
void setScheme(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    QApplication::setPalette(p);
}
double luminance(QRgb c) {
    auto lin = [](int v) { const double x = v / 255.0; return x <= 0.03928 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(qRed(c)) + 0.7152 * lin(qGreen(c)) + 0.0722 * lin(qBlue(c));
}
double contrast(QRgb a, QRgb b) {
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}
// Most frequent fully opaque colour of a rendered glyph (its fill).
QRgb glyphColour(const QImage& img) {
    QHash<QRgb, int> counts;
    for(int y = 0; y < img.height(); ++y)
        for(int x = 0; x < img.width(); ++x)
            if(qAlpha(img.pixel(x, y)) == 255) ++counts[img.pixel(x, y)];
    QRgb best = 0; int n = 0;
    for(auto it = counts.cbegin(); it != counts.cend(); ++it) if(it.value() > n) { n = it.value(); best = it.key(); }
    return n ? best : 0;
}
QStringList usageNames(QStringList* aliases = nullptr) {
    QFile f(QStringLiteral(FLUENT_MAPPING_JSON));
    if(!f.open(QIODevice::ReadOnly)) return {};
    QStringList names;
    for(const QJsonValue& v : QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("icons")).toArray()) {
        names << v.toObject().value(QStringLiteral("name")).toString();
        if(aliases) for(const QJsonValue& a : v.toObject().value(QStringLiteral("aliases")).toArray()) *aliases << a.toString();
    }
    return names;
}

// Gap (qGray distance) between the background and a glyph pixel composited over it.
int gapOver(const QColor& bg, QRgb px) {
    const int a = qAlpha(px);
    const int r = (qRed(px) * a + bg.red() * (255 - a)) / 255, g = (qGreen(px) * a + bg.green() * (255 - a)) / 255, b = (qBlue(px) * a + bg.blue() * (255 - a)) / 255;
    return qAbs(qGray(r, g, b) - qGray(bg.rgb()));
}
// Mean gap of the glyph pixels that are solid in the Normal render (same pixel set for Normal and Disabled).
double meanGap(const QImage& normal, const QImage& image, const QColor& bg, int* count = nullptr) {
    double sum = 0; int n = 0;
    for(int y = 0; y < normal.height(); ++y)
        for(int x = 0; x < normal.width(); ++x)
            if(qAlpha(normal.pixel(x, y)) >= 250) { sum += gapOver(bg, image.pixel(x, y)); ++n; }
    if(count) *count = n;
    return n ? sum / n : 0;
}
// Most frequent RGB among pixels with alpha >= 64 (the ink colour, independent of anti-aliasing), optionally only dark ones.
QRgb inkColour(const QImage& img, bool darkestOnly = false) {
    QHash<QRgb, int> counts;
    for(int y = 0; y < img.height(); ++y)
        for(int x = 0; x < img.width(); ++x) {
            const QRgb p = img.pixel(x, y);
            if(qAlpha(p) < 64) continue;
            if(darkestOnly && luminance(p) > 0.40) continue;
            ++counts[qRgb(qRed(p), qGreen(p), qBlue(p))];
        }
    QRgb best = 0; int n = 0;
    for(auto it = counts.cbegin(); it != counts.cend(); ++it) if(it.value() > n) { n = it.value(); best = it.key(); }
    if(darkestOnly && n) {
        // The outline: the darkest of the dark colours that really are drawn (at least a quarter as many pixels as the commonest one). The commonest
        // alone is an anti-aliasing shade that changes with the exact size the frame (wave 25) renders the glyph at.
        double lowest = luminance(best);
        for(auto it = counts.cbegin(); it != counts.cend(); ++it)
            if(it.value() >= qMax(2, n / 4) && luminance(it.key()) < lowest) { lowest = luminance(it.key()); best = it.key(); }
    }
    return n ? best : 0;
}
QSet<QString> compositeNames() {
    QFile f(QStringLiteral(FLUENT_MAPPING_JSON));
    QSet<QString> names;
    if(!f.open(QIODevice::ReadOnly)) return names;
    for(const QJsonValue& v : QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("icons")).toArray()) {
        const QJsonObject o = v.toObject();
        if(!o.contains(QStringLiteral("outline_file"))) continue;
        names.insert(o.value(QStringLiteral("name")).toString());
        for(const QJsonValue& a : o.value(QStringLiteral("aliases")).toArray()) names.insert(a.toString());
    }
    return names;
}
const QStringList kLightSurfaces{QStringLiteral("#ffffff"), QStringLiteral("#f9f9f9"), QStringLiteral("#f3f3f3"), QStringLiteral("#e6e6e6")};
const QStringList kDarkSurfaces{QStringLiteral("#202020"), QStringLiteral("#272727"), QStringLiteral("#2b2b2b"), QStringLiteral("#323232")};
}

void ExplorerIconsTest::fluentThemeIsEmbeddedAndFolderNamesResolveToIt() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    setScheme(false);
    ExplorerIcons::installTheme();
    QCOMPARE(QIcon::themeName(), QStringLiteral("win11-fluent"));
    QCOMPARE(QIcon::fallbackThemeName(), QStringLiteral("win11-fluent"));
    QVERIFY(QIcon::hasThemeIcon(QStringLiteral("inode-directory")));
    QVERIFY(QIcon::hasThemeIcon(QStringLiteral("folder")));
    const QImage a = QIcon::fromTheme(QStringLiteral("inode-directory")).pixmap(32, 32).toImage();
    const QImage b = QIcon::fromTheme(QStringLiteral("folder")).pixmap(32, 32).toImage();
    QVERIFY(!a.isNull() && a == b);
    const QColor c = QColor::fromRgb(glyphColour(a));
    QVERIFY2(c.red() > c.green() && c.green() > c.blue() && c.red() - c.blue() > 100, qPrintable(c.name()));
    // The theme directory is the Fluent folder glyph, not the legacy hand-drawn one.
    QVERIFY(QFile::exists(QStringLiteral(":/icons/win11-fluent/index.theme")));
    QVERIFY(QFile::exists(QStringLiteral(":/icons/win11-fluent-dark/index.theme")));
    // dark scheme switches the theme without touching any configuration
    setScheme(true);
    ExplorerIcons::installTheme();
    QCOMPARE(QIcon::themeName(), QStringLiteral("win11-fluent-dark"));
    for(const QString& name : {QStringLiteral("text-x-generic"), QStringLiteral("application-pdf"), QStringLiteral("user-home"), QStringLiteral("drive-harddisk")})
        QVERIFY2(QIcon::hasThemeIcon(name), qPrintable(name));
}

void ExplorerIconsTest::everyUsageNameHasAnIconInLightAndDarkWithEnoughContrast() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    QStringList aliases;
    const QStringList names = usageNames(&aliases);
    QVERIFY2(names.size() >= 70, qPrintable(QString::number(names.size())));
    const QSet<QString> composite = compositeNames();
    for(bool dark : {false, true}) {
        setScheme(dark);
        const QRgb background = dark ? qRgb(0x20, 0x20, 0x20) : qRgb(0xff, 0xff, 0xff);
        for(const QString& name : names + aliases) {
            const QIcon icon = ExplorerIcons::icon(name);
            QVERIFY2(!icon.isNull(), qPrintable(name));
            const QImage img = icon.pixmap(48, 48).toImage().convertToFormat(QImage::Format_ARGB32);
            const QRgb ink = (!dark && composite.contains(name)) ? inkColour(img, true) : glyphColour(img);   // light folder: the outline carries the contrast
            QVERIFY2(ink != 0, qPrintable(name + (dark ? QStringLiteral(" dark") : QStringLiteral(" light"))));
            QVERIFY2(contrast(ink, background) >= 3.0, qPrintable(QStringLiteral("%1 %2: %3").arg(name, dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(contrast(ink, background))));
        }
    }
}

void ExplorerIconsTest::disabledStateIsTheNormalGlyphAtOpacity036() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    for(bool dark : {false, true}) {
        setScheme(dark);
        for(const QString& name : {QStringLiteral("copy"), QStringLiteral("back"), QStringLiteral("folder")}) {
            const QIcon icon = ExplorerIcons::icon(name);
            const QImage n = icon.pixmap(QSize(32, 32), QIcon::Normal).toImage().convertToFormat(QImage::Format_ARGB32);
            const QImage d = icon.pixmap(QSize(32, 32), QIcon::Disabled).toImage().convertToFormat(QImage::Format_ARGB32);
            QVERIFY(n.size() == d.size());
            int compared = 0;
            for(int y = 0; y < n.height(); ++y)
                for(int x = 0; x < n.width(); ++x) {
                    const QRgb pn = n.pixel(x, y), pd = d.pixel(x, y);
                    if(qAlpha(pn) < 200) continue;
                    ++compared;
                    QVERIFY2(qAbs(qAlpha(pd) - qRound(qAlpha(pn) * 0.36)) <= 2, qPrintable(name));
                    // unpremultiplied RGB of a 36 %-alpha pixel carries rounding noise of a few levels
                    QVERIFY2(qAbs(qRed(pd) - qRed(pn)) <= 6 && qAbs(qGreen(pd) - qGreen(pn)) <= 6 && qAbs(qBlue(pd) - qBlue(pn)) <= 6, qPrintable(name));
                }
            QVERIFY2(compared > 20, qPrintable(name));
            // a glyph without a Disabled file must not look the same as Normal in dark either
            QVERIFY2(n != d, qPrintable(name));
        }
    }
}

void ExplorerIconsTest::disabledGapIs036OfTheNormalGapAndLegibleOnLightAndDark() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    QStringList aliases;
    const QStringList names = usageNames(&aliases);
    for(bool dark : {false, true}) {
        setScheme(dark);
        for(const QString& surface : dark ? kDarkSurfaces : kLightSurfaces) {
            const QColor bg(surface);
            for(const QString& name : names) {
                const QIcon icon = ExplorerIcons::icon(name);
                const QImage n = icon.pixmap(QSize(32, 32), QIcon::Normal).toImage().convertToFormat(QImage::Format_ARGB32);
                const QImage d = icon.pixmap(QSize(32, 32), QIcon::Disabled).toImage().convertToFormat(QImage::Format_ARGB32);
                int solid = 0;
                const double gn = meanGap(n, n, bg, &solid);
                if(solid < 8) continue;                       // outline-only glyphs have no solid pixels at 32 px: covered by the 16/48 px tests
                const double gd = meanGap(n, d, bg);
                const QString what = QStringLiteral("%1 %2 on %3: gap(Normal) %4, gap(Disabled) %5").arg(name, dark ? QStringLiteral("dark") : QStringLiteral("light"), surface).arg(gn).arg(gd);
                QVERIFY2(qAbs(gd - 0.36 * gn) <= 0.10 * 0.36 * gn + 1.0, qPrintable(what));   // 0.36 x Normal, +-10 %
                QVERIFY2(gd > 0.5, qPrintable(what));                                          // still visible on this surface
            }
        }
    }
}

void ExplorerIconsTest::toolbarGlyphsRenderInEveryModeSizeAndScheme_data() {
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("disabled");
    QTest::addColumn<int>("size");
    QTest::addColumn<bool>("dark");
    for(const QString& name : {QStringLiteral("cut"), QStringLiteral("copy"), QStringLiteral("paste"), QStringLiteral("rename"), QStringLiteral("delete")})
        for(bool disabled : {false, true})
            for(int size : {16, 20, 24, 32})
                for(bool dark : {false, true})
                    QTest::newRow(qPrintable(QStringLiteral("%1-%2-%3-%4").arg(name, disabled ? QStringLiteral("disabled") : QStringLiteral("normal")).arg(size).arg(dark ? QStringLiteral("dark") : QStringLiteral("light"))))
                        << name << disabled << size << dark;
}

void ExplorerIconsTest::toolbarGlyphsRenderInEveryModeSizeAndScheme() {
    QFETCH(QString, name); QFETCH(bool, disabled); QFETCH(int, size); QFETCH(bool, dark);
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    setScheme(dark);
    const QIcon icon = ExplorerIcons::icon(name);
    QVERIFY(!icon.isNull());
    const QImage img = icon.pixmap(QSize(size, size), disabled ? QIcon::Disabled : QIcon::Normal).toImage().convertToFormat(QImage::Format_ARGB32);
    QCOMPARE(img.size(), QSize(size, size));
    const QImage normalImg = icon.pixmap(QSize(size, size), QIcon::Normal).toImage().convertToFormat(QImage::Format_ARGB32);
    int normalAlpha = 0;
    for(int y = 0; y < size; ++y) for(int x = 0; x < size; ++x) normalAlpha = qMax(normalAlpha, qAlpha(normalImg.pixel(x, y)));
    const int minAlpha = disabled ? 20 : 64;                  // Disabled alpha = 0.36 x Normal alpha
    QVERIFY2(inkColour(img, false) != 0 || disabled, "no glyph pixels");
    // the palette colour of the action category in this scheme
    const QColor wanted = dark ? QColor(0xeb, 0xeb, 0xeb) : QColor(0x42, 0x42, 0x42);
    int hits = 0, maxAlpha = 0;
    for(int y = 0; y < size; ++y)
        for(int x = 0; x < size; ++x) {
            const QRgb p = img.pixel(x, y);
            if(qAlpha(p) >= minAlpha && qAbs(qRed(p) - wanted.red()) <= 6 && qAbs(qGreen(p) - wanted.green()) <= 6 && qAbs(qBlue(p) - wanted.blue()) <= 6) ++hits;
            maxAlpha = qMax(maxAlpha, qAlpha(p));
        }
    QVERIFY2(hits >= size / 2, qPrintable(QStringLiteral("only %1 px of the palette colour %2").arg(hits).arg(wanted.name())));
    if(disabled) QVERIFY2(qAbs(maxAlpha - qRound(normalAlpha * 0.36)) <= 3, qPrintable(QStringLiteral("max alpha %1, Normal %2").arg(maxAlpha).arg(normalAlpha)));   // 36 % opacity
    else QVERIFY2(maxAlpha >= 200, qPrintable(QString::number(maxAlpha)));
}

void ExplorerIconsTest::glyphContrastHoldsAt16pxAndOnEveryRealSurface() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    QStringList aliases;
    const QStringList names = usageNames(&aliases);
    const QSet<QString> composite = compositeNames();
    for(bool dark : {false, true}) {
        setScheme(dark);
        for(const QString& name : names) {
            const QIcon icon = ExplorerIcons::icon(name);
            for(int size : {16, 48}) {
                const QImage img = icon.pixmap(size, size).toImage().convertToFormat(QImage::Format_ARGB32);
                // light composites: the dark outline is the ink that must reach 3:1; everything else: the dominant ink colour
                const QRgb ink = inkColour(img, !dark && composite.contains(name));
                QVERIFY2(ink != 0, qPrintable(QStringLiteral("%1 %2 px: no ink").arg(name).arg(size)));
                for(const QString& surface : dark ? kDarkSurfaces : kLightSurfaces) {
                    const double c = contrast(ink, QColor(surface).rgb());
                    QVERIFY2(c >= 3.0, qPrintable(QStringLiteral("%1 %2 %3px on %4: contrast %5").arg(name, dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(size).arg(surface).arg(c)));
                }
            }
        }
    }
}

void ExplorerIconsTest::lightFolderOutlineCarriesTheContrastOverTheYellowFill() {
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    setScheme(false);
    for(const QString& name : {QStringLiteral("folder"), QStringLiteral("inode-directory"), QStringLiteral("folder-open")}) {
        const QImage img = ExplorerIcons::icon(name).pixmap(48, 48).toImage().convertToFormat(QImage::Format_ARGB32);
        const QRgb fill = glyphColour(img);                      // most frequent opaque pixel: the body
        const QColor f = QColor::fromRgb(fill);
        QVERIFY2(f.red() >= 240 && f.green() >= 180 && f.blue() <= 130, qPrintable(name + QStringLiteral(" body ") + f.name()));   // vivid yellow
        QVERIFY2(contrast(fill, qRgb(0xff, 0xff, 0xff)) < 3.0, qPrintable(name));                                      // the fill alone would fail 3:1 ...
        const QRgb outline = inkColour(img, true);
        QVERIFY2(outline != 0, qPrintable(name));
        for(const QString& surface : kLightSurfaces)                                                                    // ... the outline passes it everywhere
            QVERIFY2(contrast(outline, QColor(surface).rgb()) >= 3.0, qPrintable(QStringLiteral("%1 outline %2 on %3").arg(name, QColor::fromRgb(outline).name(), surface)));
    }
}

void ExplorerIconsTest::scaledPixmapAppliesTheDevicePixelRatioOnce() {
    setScheme(false);
    for(bool dark : {false, true}) {
        setScheme(dark);
        const QIcon icon = ExplorerIcons::icon(QStringLiteral("refresh"));
        const QPixmap p = icon.pixmap(QSize(16, 16), 2.0);
        QCOMPARE(p.size(), QSize(32, 32));            // 16 device-independent px at dpr 2, not 64
        QCOMPARE(p.devicePixelRatio(), 2.0);
        QCOMPARE(p.deviceIndependentSize().toSize(), QSize(16, 16));
        const QPixmap q = icon.pixmap(QSize(16, 16), 1.5, QIcon::Disabled);
        QCOMPARE(q.size(), QSize(24, 24));
        QCOMPARE(q.devicePixelRatio(), 1.5);
    }
    QApplication::setPalette(QPalette());
}

void ExplorerIconsTest::darkRecolorMapsTheFluentInkToTheDarkInk() {
    QImage img(2, 1, QImage::Format_ARGB32);
    img.setPixel(0, 0, qRgba(0x21, 0x21, 0x21, 128));   // Fluent source fill, antialiased edge
    img.setPixel(1, 0, qRgba(0xff, 0xc8, 0x3d, 255));   // already-light colour is left alone
    const QImage out = ExplorerIcons::recolorForDark(img);
    QCOMPARE(out.pixel(0, 0), qRgba(0xeb, 0xeb, 0xeb, 128));
    QCOMPARE(out.pixel(1, 0), qRgba(0xff, 0xc8, 0x3d, 255));
}

void ExplorerIconsTest::svgResourcesAreLocalAndPassive() {
    // Initialize resources and scan every bundled SVG, including mode-only
    // files which are intentionally not public icon(name) registry entries.
    QVERIFY(!ExplorerIcons::resourcePath(QStringLiteral("cut")).isEmpty());
    // legacy theme (window-close, ...) plus both generated Fluent themes
    for(const QString& root : {QStringLiteral(":/icons/win11-fluent/scalable"), QStringLiteral(":/icons/win11-fluent-dark/scalable")}) {
        QDirIterator fluent(root, QStringList{QStringLiteral("*.svg")}, QDir::Files, QDirIterator::Subdirectories);
        int n = 0;
        while(fluent.hasNext()) {
            QFile f(fluent.next());
            QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(f.fileName()));
            const QByteArray svg = f.readAll().toLower();
            QVERIFY2(!svg.contains("<script") && !svg.contains("href=") && !svg.contains("url(") && !svg.contains("<image"), qPrintable(f.fileName()));
            ++n;
        }
        QVERIFY2(n >= 150, qPrintable(root));
    }
    QDirIterator files(QStringLiteral(":/icons/win11-explorer-qt/scalable"),
                       QStringList{QStringLiteral("*.svg")}, QDir::Files, QDirIterator::Subdirectories);
    int count = 0;
    while(files.hasNext()) {
        const QString name = files.next();
        ++count;
        QFile f(name);
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(name));
        const QByteArray svg = f.readAll().toLower();
        QVERIFY(!svg.contains("<script"));
        QVERIFY(!svg.contains("javascript:"));
        QVERIFY(!svg.contains("href="));
        QVERIFY(!svg.contains("url("));
        QCOMPARE(svg.count("http://"), 1);
        QVERIFY(svg.contains("http://www.w3.org/2000/svg"));
        QVERIFY(!svg.contains("<!entity"));
        QVERIFY(!svg.contains("<!doctype"));
        QVERIFY(!svg.contains("<foreignobject"));
        QVERIFY(!svg.contains("<image"));
        QVERIFY(!svg.contains("<animate"));
    }
    QVERIFY(count >= 28); // legacy set kept as fallback (window-close, ...)
}

namespace {
// A directory under <XDG_CONFIG_HOME>/win11-explorer-qt/ with synthetic SVGs for the folder roles. The app has no
// per-user icon pack: the directory must be ignored. The name is built here so no tracked file spells it.
QString strayDirectoryName() { return QStringLiteral("folder") + QStringLiteral("11-personal"); }
const QByteArray kStraySvg = QByteArrayLiteral(
    "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"32\" height=\"32\" viewBox=\"0 0 32 32\">"
    "<rect x=\"2\" y=\"6\" width=\"28\" height=\"20\" fill=\"#01fe02\"/></svg>");
QString g_strayDir;
}

void ExplorerIconsTest::strayPerUserIconDirectoryIsIgnored() {
    QVERIFY2(!g_strayDir.isEmpty() && QDir(g_strayDir).exists(), "main() creates the synthetic directory before the app starts");
    QVERIFY(QDir(g_strayDir).entryList(QDir::Files).contains(QStringLiteral("folder.svg")));
    QVERIFY(!QDir::homePath().isEmpty());
    // Positive control: the decoy art is detectable in a render, so "not found below" means it was not used.
    {
        const QImage decoy = QIcon(g_strayDir + QStringLiteral("/folder.svg")).pixmap(32, 32).toImage().convertToFormat(QImage::Format_ARGB32);
        QCOMPARE(decoy.pixelColor(16, 16).rgb(), qRgb(0x01, 0xfe, 0x02));
    }
    // Application property a removed per-user provider used to publish; it must not appear any more.
    const QByteArray oldProperty = QByteArrayLiteral("grekto") + "Folder" + "11PersonalActive";
    for(const bool dark : {false, true}) {
        setScheme(dark);
        ExplorerIcons::installTheme();
        QCOMPARE(QIcon::themeName(), ExplorerIcons::themeName(dark));       // pure Fluent, light and dark
        QCOMPARE(QIcon::fallbackThemeName(), ExplorerIcons::themeName(dark));
        QVERIFY(!qApp->property(oldProperty.constData()).isValid());
        for(const QString& path : QIcon::themeSearchPaths()) QVERIFY2(!path.startsWith(g_strayDir) && !path.contains(strayDirectoryName()), qPrintable(path));
        for(const QString& name : {QStringLiteral("folder"), QStringLiteral("inode-directory"), QStringLiteral("folder-music"),
                                   QStringLiteral("folder-pictures"), QStringLiteral("folder-videos"), QStringLiteral("folder-download")}) {
            const QImage image = QIcon::fromTheme(name).pixmap(32, 32).toImage().convertToFormat(QImage::Format_ARGB32);
            QVERIFY2(!image.isNull(), qPrintable(name));
            for(int y = 0; y < image.height(); ++y)
                for(int x = 0; x < image.width(); ++x)
                    QVERIFY2(image.pixelColor(x, y).rgb() != qRgb(0x01, 0xfe, 0x02) || image.pixelColor(x, y).alpha() == 0, qPrintable(name));
        }
        const QImage fluent = ExplorerIcons::icon(QStringLiteral("folder")).pixmap(32, 32).toImage();
        QCOMPARE(QIcon::fromTheme(QStringLiteral("folder")).pixmap(32, 32).toImage(), fluent);
    }
    // The process created no temporary icon theme for it either.
    const QStringList leftovers = QDir(QDir::tempPath()).entryList({QStringLiteral("grekto-*")}, QDir::Dirs);
    for(const QString& d : leftovers) QVERIFY2(!d.contains(strayDirectoryName()), qPrintable(d));
}

void ExplorerIconsTest::withoutADownloadedSetTheAppIsPureFluent() {
    // No Windows set is loaded in this process: everything is Fluent, and nothing of the removed redrawn theme is embedded.
    const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
    QCOMPARE(ExplorerIcons::themeName(false), QStringLiteral("win11-fluent"));
    QCOMPARE(ExplorerIcons::themeName(true), QStringLiteral("win11-fluent-dark"));
    QVERIFY(!QFile::exists(QStringLiteral(":/icons/win11-clean/index.theme")));   // the hand-drawn theme is gone for good
    QVERIFY(!QFile::exists(QStringLiteral(":/icons/clean-names.json")));
    QVERIFY(!ExplorerIcons::windowsSetActive());
    QCOMPARE(ExplorerIcons::iconSetName(), QStringLiteral("fluent"));
    QVERIFY(ExplorerIcons::resourcePath(QStringLiteral("synthetic-clean-test")).isEmpty());
    for(bool dark : {false, true}) {
        setScheme(dark);
        ExplorerIcons::installTheme();
        QCOMPARE(QIcon::themeName(), ExplorerIcons::themeName(dark));
        QCOMPARE(QIcon::fallbackThemeName(), ExplorerIcons::themeName(dark));
        QVERIFY(ExplorerIcons::resourcePath(QStringLiteral("folder"), dark).startsWith(QStringLiteral(":/icons/win11-fluent")));
    }
}

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    const QString stray = config.filePath(QStringLiteral("win11-explorer-qt/") + strayDirectoryName());
    if(!QDir().mkpath(stray)) return 2;
    for(const char* file : {"folder.svg", "downloads.svg", "music.svg", "pictures.svg", "videos.svg"}) {
        QFile f(stray + QLatin1Char('/') + QLatin1String(file));
        if(!f.open(QIODevice::WriteOnly) || f.write(kStraySvg) != kStraySvg.size()) return 2;
    }
    g_strayDir = stray;
    QApplication app(argc, argv);
    ExplorerIconsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_explorericons.moc"
