// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorericons.h"
#include "explorericons_personal.h"
#include "exploreranimation.h"
#include "folder11_fixture.h"
#include <QApplication>
#include <QHash>
#include <QSet>
#include <array>
#include <cmath>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QProcess>
#include <QStandardPaths>
#include <QSvgRenderer>
#include <QScopeGuard>
#include <QDirIterator>
#include <QImage>
#include <QPainter>
#include <QTest>
#include <QTemporaryDir>
#include <sys/stat.h>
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
    void personalFolderThemeUsesOnlyLocalFolderRoles();
    void personalFolderThemeRejectsUnsafeOrUnreadableArtwork_data();
    void personalFolderThemeRejectsUnsafeOrUnreadableArtwork();
    void personalFolderThemeDoesNotFollowLinks();
    void validatorAcceptsSyntheticFilterMaskClipArt_data();
    void validatorAcceptsSyntheticFilterMaskClipArt();
    void validatorRejectsMaliciousOrUnfaithfulArt_data();
    void validatorRejectsMaliciousOrUnfaithfulArt();
    void qtHonoursAcceptedFilterAndMask();
    void qtMatchesReferenceRendererWithinDocumentedError();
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
bool putFile(const QString& path, const QByteArray& data) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QString personalThemeProbe(bool expectActive) {
    QIcon persistentFolder = QIcon::fromTheme(QStringLiteral("folder"));
    for(const bool dark : {false, true}) {
        setScheme(dark);
        ExplorerIcons::installTheme();
        const auto active = qApp->property("grektoFolder11PersonalActive");
        if(!active.isValid() || active.toBool() != expectActive) return QStringLiteral("unexpected Folder11 About status");
        if(QIcon::fallbackThemeName() != ExplorerIcons::themeName(dark)) return QStringLiteral("Fluent fallback no longer follows the palette");
        if(expectActive != QIcon::themeName().startsWith(QStringLiteral("grekto-folder11-personal")))
            return QStringLiteral("unexpected active Qt theme");
        if(!expectActive && QIcon::themeName() != ExplorerIcons::themeName(dark)) return QStringLiteral("Fluent is not the default");

        const auto image = [](QIcon icon) { return icon.pixmap(32, 32).toImage(); };
        const QImage folder = image(QIcon::fromTheme(QStringLiteral("folder")));
        if(folder.isNull() || folder != image(persistentFolder) || folder != image(QIcon::fromTheme(QStringLiteral("inode-directory"))))
            return QStringLiteral("GIO directory aliases did not resolve together");
        if(expectActive && (folder.pixelColor(16, 16) != QColor(0xff, 0xaf, 0x69) || folder.pixelColor(0, 0).alpha() != 0))
            return QStringLiteral("expected personal folder pixels with transparent margins");
        if(expectActive && image(ExplorerIcons::icon(QStringLiteral("folder"))) != folder)
            return QStringLiteral("the app's explicit folder icon did not use the personal artwork");
        if(expectActive) {
            const auto icon = QIcon::fromTheme(QStringLiteral("folder"));
            if(icon.pixmap(16, 16).toImage().pixelColor(8, 8) != QColor(0x4b, 0xbf, 0xa1))
                return QStringLiteral("valid 16 px variant was not preferred");
            if(icon.pixmap(24, 24).toImage().pixelColor(12, 12) != QColor(0xff, 0xaf, 0x69))
                return QStringLiteral("invalid 24 px variant did not fall back to the role's base");
            for(const auto& name : {QStringLiteral("downloads"), QStringLiteral("folder-download"), QStringLiteral("folder-downloads"),
                                    QStringLiteral("pictures"), QStringLiteral("folder-pictures"), QStringLiteral("videos"), QStringLiteral("folder-videos")}) {
                if(image(QIcon::fromTheme(name)).pixelColor(16, 16) != QColor(0x4b, 0xbf, 0xa1))
                    return QStringLiteral("missing personal place or same-document gradient: ") + name;
            }
        } else if(folder != image(QIcon(ExplorerIcons::resourcePath(QStringLiteral("folder"), dark)))) {
            return QStringLiteral("unusable artwork replaced the Fluent folder");
        }

        for(const auto& name : {QStringLiteral("copy"), QStringLiteral("text-x-generic"), QStringLiteral("folder-music"), QStringLiteral("folder-templates")}) {
            if(image(QIcon::fromTheme(name)) != image(QIcon(ExplorerIcons::resourcePath(name, dark))))
                return QStringLiteral("unexpected override: ") + name;
        }
    }
    return {};
}

QByteArray checkPersonalTheme(const QString& config, bool expectActive) {
    QProcess process;
    auto env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("XDG_CONFIG_HOME"), config);
    env.insert(QStringLiteral("QT_QPA_PLATFORMTHEME"), QString());
    process.setProcessEnvironment(env);
    process.start(QCoreApplication::applicationFilePath(),
                  {QStringLiteral("--folder11-probe"), expectActive ? QStringLiteral("yes") : QStringLiteral("no")});
    if(!process.waitForFinished(10000)) return process.errorString().toUtf8();
    if(process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return "Folder11 probe exited with code " + QByteArray::number(process.exitCode()) + ": " + process.readAllStandardError();
    return {};
}
}

void ExplorerIconsTest::personalFolderThemeUsesOnlyLocalFolderRoles() {
    QTemporaryDir profile;
    QVERIFY(profile.isValid());
    const QString pack = profile.filePath(QStringLiteral("win11-explorer-qt/folder11-personal"));
    QVERIFY(QDir().mkpath(pack));
    const QByteArray plain(kSyntheticFolder);
    const QByteArray gradient = QByteArray(kSyntheticFolder).replace("<rect", "<defs><linearGradient id=\"custom\"><stop offset=\"0\" stop-color=\"#4bbfa1\"/><stop offset=\"1\" stop-color=\"#4bbfa1\"/></linearGradient></defs><rect")
        .replace("#ffaf69", "url(#custom)");
    QVERIFY(putFile(pack + QStringLiteral("/folder.svg"), plain));
    QVERIFY(putFile(pack + QStringLiteral("/folder-16.svg"), gradient));
    QVERIFY(putFile(pack + QStringLiteral("/folder-24.svg"), "<svg>invalid"));
    QVERIFY(putFile(pack + QStringLiteral("/downloads.svg"), gradient));
    QVERIFY(putFile(pack + QStringLiteral("/pictures.svg"), gradient));
    QVERIFY(putFile(pack + QStringLiteral("/videos.svg"), gradient));
    // Even valid SVG input cannot replace toolbar or document icons.
    QVERIFY(putFile(pack + QStringLiteral("/copy.svg"), plain));
    QVERIFY(putFile(pack + QStringLiteral("/text-x-generic.svg"), plain));
    QVERIFY(putFile(pack + QStringLiteral("/folder-templates.svg"), plain));
    const auto error = checkPersonalTheme(profile.path(), true);
    QVERIFY2(error.isEmpty(), error.constData());
}

void ExplorerIconsTest::personalFolderThemeRejectsUnsafeOrUnreadableArtwork_data() {
    QTest::addColumn<QByteArray>("asset");
    const QByteArray svg(kSyntheticFolder);
    const auto add = [&](const QByteArray& element) { return QByteArray(svg).replace("</svg>", QByteArray(element + "</svg>")); };
    QTest::newRow("empty") << QByteArray();
    QTest::newRow("oversize") << QByteArray(QByteArray(128 * 1024, ' ') + svg);
    QTest::newRow("not-svg") << QByteArray("<not-svg/>" + svg);
    QTest::newRow("doctype") << QByteArray("<!DOCTYPE svg>" + svg);
    QTest::newRow("xml-stylesheet") << QByteArray("<?xml-stylesheet href='https://invalid.example/dark.css'?>" + svg);
    QTest::newRow("entity") << QByteArray("<!DOCTYPE svg [<!ENTITY marker SYSTEM 'file:///not-a-fixture'>]>" + add("&marker;"));
    QTest::newRow("script") << add("<script/>");
    QTest::newRow("event-attribute") << QByteArray(svg).replace("<rect", "<rect onload='nope()'");
    QTest::newRow("foreign-element") << add("<foreignObject/>");
    QTest::newRow("image") << add("<image href='https://invalid.example/image.png'/>");
    QTest::newRow("use-even-local") << add("<use href='#shape'/>");
    QTest::newRow("inline-css") << QByteArray(svg).replace("<rect", "<rect style='fill:red'");
    QTest::newRow("external-paint") << QByteArray(svg).replace("#ffaf69", "url(https://invalid.example/fill.svg#paint)");
    QTest::newRow("missing-gradient") << QByteArray(svg).replace("#ffaf69", "url(#missing)");
    QTest::newRow("too-deep") << add(QByteArray("<g>").repeated(16) + QByteArray("</g>").repeated(16));
    QTest::newRow("too-many-nodes") << add(QByteArray("<rect/>").repeated(1536));
    QTest::newRow("huge-coordinate") << QByteArray(svg).replace("x=\"4\"", "x=\"1e9\"");
    QTest::newRow("opaque-plate") << add("<rect width='32' height='32' fill='#273852'/>");
    QTest::newRow("low-contrast") << QByteArray(svg).replace("#ffaf69", "#273852");
}

void ExplorerIconsTest::personalFolderThemeRejectsUnsafeOrUnreadableArtwork() {
    QFETCH(QByteArray, asset);
    QTemporaryDir profile;
    QVERIFY(profile.isValid());
    const QString pack = profile.filePath(QStringLiteral("win11-explorer-qt/folder11-personal"));
    QVERIFY(QDir().mkpath(pack));
    QVERIFY(putFile(pack + QStringLiteral("/folder.svg"), asset));
    // Optional variants, art using non-allowlisted names and a user-supplied index cannot turn the theme on.
    QVERIFY(putFile(pack + QStringLiteral("/folder-16.svg"), kSyntheticFolder));
    QVERIFY(putFile(pack + QStringLiteral("/folder11.svg"), kSyntheticFolder));
    QVERIFY(putFile(pack + QStringLiteral("/index.theme"), "[Icon Theme]\nName=Not trusted\n"));
    const auto error = checkPersonalTheme(profile.path(), false);
    QVERIFY2(error.isEmpty(), error.constData());
}

void ExplorerIconsTest::personalFolderThemeDoesNotFollowLinks() {
    QTemporaryDir outside, profile;
    QVERIFY(outside.isValid() && profile.isValid());
    const QString pack = profile.filePath(QStringLiteral("win11-explorer-qt/folder11-personal"));
    const auto assertFluent = [&] {
        const auto error = checkPersonalTheme(profile.path(), false);
        QVERIFY2(error.isEmpty(), error.constData());
    };
    assertFluent(); // No pack: no changes to the shipped theme.
    QVERIFY(QDir().mkpath(pack));
    const QString privateFile = outside.filePath(QStringLiteral("folder.svg"));
    QVERIFY(putFile(privateFile, kSyntheticFolder));
    const QString asset = pack + QStringLiteral("/folder.svg");
    QVERIFY(QFile::link(privateFile, asset));
    assertFluent();
    QVERIFY(QFile::remove(asset));
    QCOMPARE(::mkfifo(QFile::encodeName(asset).constData(), 0600), 0);
    assertFluent();
    QVERIFY(QFile::remove(asset));
    QVERIFY(QDir().rmdir(pack));
    QVERIFY(QFile::link(outside.path(), pack));
    assertFluent();
    QVERIFY(QFile::remove(pack));
    const QString app = profile.filePath(QStringLiteral("win11-explorer-qt"));
    QVERIFY(QDir().rmdir(app));
    QVERIFY(QDir().mkpath(outside.filePath(QStringLiteral("folder11-personal"))));
    QVERIFY(putFile(outside.filePath(QStringLiteral("folder11-personal/folder.svg")), kSyntheticFolder));
    QVERIFY(QFile::link(outside.path(), app));
    assertFluent();
}

namespace {
QImage renderSvg(const QByteArray& svg, int side) {
    QSvgRenderer renderer(svg);
    QImage image(side, side, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    renderer.render(&painter);
    return image;
}
QByteArray svgWith(const QByteArray& body) {
    return QByteArray(R"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 32 32">)") + body + "</svg>";
}
}

void ExplorerIconsTest::validatorAcceptsSyntheticFilterMaskClipArt_data() {
    QTest::addColumn<QByteArray>("svg");
    QTest::newRow("feOffset") << QByteArray(kSynthFilterOffset);
    QTest::newRow("feGaussianBlur") << QByteArray(kSynthFilterBlur);
    QTest::newRow("filter-chain-flood-blend-matrix-composite-merge") << QByteArray(kSynthFilterChain);
    QTest::newRow("mask-with-gradient") << QByteArray(kSynthMask);
    QTest::newRow("mask-type-alpha-and-multiply") << QByteArray(kSynthMaskAlphaMultiply);
    QTest::newRow("redundant-clipPath") << QByteArray(kSynthRedundantClip);
}

void ExplorerIconsTest::validatorAcceptsSyntheticFilterMaskClipArt() {
    QFETCH(QByteArray, svg);
    QString why;
    const QByteArray out = Folder11Personal::validatedSvg(svg, &why);
    QVERIFY2(!out.isEmpty(), qPrintable(why));
    QVERIFY(!out.contains("http://") || out.contains("www.w3.org/2000/svg"));
    QVERIFY(!out.contains("href") && !out.contains("@import") && !out.contains("data:") && !out.contains("file:"));
    QSvgRenderer renderer(out);
    QVERIFY(renderer.isValid());
}

void ExplorerIconsTest::validatorRejectsMaliciousOrUnfaithfulArt_data() {
    QTest::addColumn<QByteArray>("svg");
    QTest::addColumn<QString>("reasonPart");
    const auto filter = [](const QByteArray& primitives, const QByteArray& attrs = {}) {
        return svgWith("<defs><filter id=\"f\"" + attrs + ">" + primitives + "</filter></defs><rect width=\"8\" height=\"8\" filter=\"url(#f)\"/>");
    };
    QTest::newRow("feImage-external-href") << filter("<feImage href=\"https://invalid.example/x.png\"/>") << QStringLiteral("feImage");
    // Qt 6.8.3 ignores feMorphology (measured: 55 % of the pixels off vs rsvg), so accepting it would show degraded art.
    QTest::newRow("feMorphology-qt-ignores") << filter("<feMorphology operator=\"dilate\" radius=\"2\"/>") << QStringLiteral("feMorphology");
    QTest::newRow("xlink-href-on-gradient") << QByteArray(R"x(<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 32 32"><defs><linearGradient id="g" xlink:href="https://invalid.example/g.svg#a"/></defs><rect width="8" height="8" fill="url(#g)"/></svg>)x") << QStringLiteral("namespace");
    QTest::newRow("filter-url-external") << svgWith("<rect width=\"8\" height=\"8\" filter=\"url(https://invalid.example/f.svg#f)\"/>") << QStringLiteral("atributo");
    QTest::newRow("filter-url-file") << svgWith("<rect width=\"8\" height=\"8\" filter=\"url(file:///etc/passwd#f)\"/>") << QStringLiteral("atributo");
    QTest::newRow("mask-url-data") << svgWith("<rect width=\"8\" height=\"8\" mask=\"url(data:image/svg+xml;base64,AAAA)\"/>") << QStringLiteral("atributo");
    QTest::newRow("clip-url-external") << svgWith("<rect width=\"8\" height=\"8\" clip-path=\"url(http://invalid.example/c#c)\"/>") << QStringLiteral("atributo");
    QTest::newRow("style-element-import") << svgWith("<style>@import url(https://invalid.example/a.css);</style>") << QStringLiteral("não permitido");
    QTest::newRow("style-attr-external-url") << svgWith("<rect width=\"8\" height=\"8\" style=\"fill:url(https://invalid.example/p#p)\"/>") << QStringLiteral("style");
    QTest::newRow("style-attr-mask-type-plus-url") << svgWith("<mask id=\"m\" style=\"mask-type:alpha;background:url(x)\"><rect width=\"8\" height=\"8\"/></mask><rect width=\"8\" height=\"8\" mask=\"url(#m)\"/>") << QStringLiteral("style");
    QTest::newRow("style-attr-import") << svgWith("<g style=\"@import url(x)\"><rect width=\"8\" height=\"8\"/></g>") << QStringLiteral("style");
    QTest::newRow("mask-cycle-self") << svgWith("<mask id=\"a\"><rect width=\"8\" height=\"8\" mask=\"url(#a)\"/></mask><rect width=\"8\" height=\"8\" mask=\"url(#a)\"/>") << QStringLiteral("ciclo");
    QTest::newRow("mask-cycle-two") << svgWith("<mask id=\"a\"><rect width=\"8\" height=\"8\" mask=\"url(#b)\"/></mask><mask id=\"b\"><rect width=\"8\" height=\"8\" mask=\"url(#a)\"/></mask><rect width=\"8\" height=\"8\" mask=\"url(#a)\"/>") << QStringLiteral("ciclo");
    {
        // Each level references the next one 8 times: 8^8 = 16M instances from ~70 elements.
        QByteArray bomb;
        for(int level = 0; level < 8; ++level) {
            bomb += QByteArray("<mask id=\"m") + QByteArray::number(level) + "\">";
            for(int i = 0; i < 8; ++i) bomb += level < 7 ? QByteArray("<rect width=\"8\" height=\"8\" mask=\"url(#m") + QByteArray::number(level + 1) + ")\"/>" : QByteArray("<rect width=\"8\" height=\"8\"/>");
            bomb += "</mask>";
        }
        QTest::newRow("exponential-mask-expansion") << svgWith(bomb + "<rect width=\"8\" height=\"8\" mask=\"url(#m0)\"/>") << QStringLiteral("expansão");
    }
    QTest::newRow("filter-in-BackgroundImage") << filter("<feBlend in=\"BackgroundImage\" in2=\"SourceGraphic\"/>") << QStringLiteral("entrada");
    QTest::newRow("filter-in-forward-result") << filter("<feOffset in=\"later\" dx=\"1\"/><feOffset result=\"later\" dx=\"1\"/>") << QStringLiteral("entrada");
    QTest::newRow("filter-id-type-confusion") << svgWith("<defs><linearGradient id=\"g\"><stop offset=\"0\" stop-color=\"#fff\"/></linearGradient></defs><rect width=\"8\" height=\"8\" filter=\"url(#g)\"/>") << QStringLiteral("tipo");
    QTest::newRow("missing-filter") << svgWith("<rect width=\"8\" height=\"8\" filter=\"url(#nope)\"/>") << QStringLiteral("inexistente");
    QTest::newRow("duplicate-id") << svgWith("<defs><filter id=\"f\"><feOffset/></filter><filter id=\"f\"><feOffset/></filter></defs>") << QStringLiteral("duplicado");
    QTest::newRow("huge-stdDeviation") << filter("<feGaussianBlur stdDeviation=\"1e6\"/>") << QStringLiteral("atributo");
    QTest::newRow("nan-offset") << filter("<feOffset dx=\"nan\"/>") << QStringLiteral("atributo");
    QTest::newRow("composite-k-out-of-range") << filter("<feComposite operator=\"arithmetic\" k1=\"1e9\"/>") << QStringLiteral("atributo");
    QTest::newRow("unknown-blend-mode") << filter("<feBlend mode=\"url(x)\"/>") << QStringLiteral("atributo");
    QTest::newRow("matrix-too-many-values") << filter("<feColorMatrix type=\"matrix\" values=\"" + QByteArray("1 ").repeated(40) + "\"/>") << QStringLiteral("atributo");
    QTest::newRow("too-many-primitives") << filter(QByteArray("<feOffset/>").repeated(33)) << QStringLiteral("primitivas");
    QTest::newRow("script-in-filter") << filter("<script/>") << QStringLiteral("não permitido");
    QTest::newRow("hostile-id") << svgWith("<defs><filter id=\"a)b\"><feOffset/></filter></defs>") << QStringLiteral("id");
    // Qt 6.8.3 ignores clip-path; a clip that really clips would render degraded, so it is rejected with that reason.
    QTest::newRow("effective-clip-path-qt-ignores") << QByteArray(kSynthEffectiveClip) << QStringLiteral("ignora clip-path");
    QTest::newRow("clip-with-transform") << svgWith("<defs><clipPath id=\"c\"><rect width=\"32\" height=\"32\" transform=\"translate(9 9)\"/></clipPath></defs><rect width=\"32\" height=\"32\" clip-path=\"url(#c)\"/>") << QStringLiteral("ignora clip-path");
}

void ExplorerIconsTest::validatorRejectsMaliciousOrUnfaithfulArt() {
    QFETCH(QByteArray, svg);
    QFETCH(QString, reasonPart);
    QString why;
    const QByteArray out = Folder11Personal::validatedSvg(svg, &why);
    QVERIFY2(out.isEmpty(), "must be rejected");
    QVERIFY2(why.contains(reasonPart), qPrintable(why));
}

void ExplorerIconsTest::qtHonoursAcceptedFilterAndMask() {
    // Qt 6.8.3 really applies these primitives (feOffset moves the rect, blur softens it, mask hides the right half).
    const auto alphaAt = [](const QImage& i, int x, int y) { return qAlpha(i.pixel(x, y)); };
    const QImage moved = renderSvg(Folder11Personal::validatedSvg(kSynthFilterOffset), 32);
    QCOMPARE(alphaAt(moved, 5, 5), 0);
    QVERIFY(alphaAt(moved, 12, 12) > 250);
    QCOMPARE(alphaAt(moved, 24, 24), 0);
    const QImage blurred = renderSvg(Folder11Personal::validatedSvg(kSynthFilterBlur), 32);
    QVERIFY(alphaAt(blurred, 16, 16) > 150);
    QVERIFY(alphaAt(blurred, 10, 16) > 20 && alphaAt(blurred, 10, 16) < 235);  // soft edge, not a hard rect
    QCOMPARE(alphaAt(blurred, 2, 2), 0);
    const QImage masked = renderSvg(Folder11Personal::validatedSvg(kSynthMask), 32);
    QVERIFY(alphaAt(masked, 4, 16) > 250);
    QCOMPARE(alphaAt(masked, 28, 16), 0);
    // Redundant clip does not change the art.
    const QImage clipped = renderSvg(Folder11Personal::validatedSvg(kSynthRedundantClip), 32);
    QVERIFY(alphaAt(clipped, 16, 16) > 250);
    QCOMPARE(alphaAt(clipped, 1, 1), 0);
}

// Documented metric: over white, per pixel mean of |dR|,|dG|,|dB| (MAE, 0..255) and the share of pixels with any channel off by >32.
// Gate (docs/fidelity/icons.md): MAE <= 4 and bad32 <= 8 % at 128 px. rsvg-convert is the reference; skipped when absent.
void ExplorerIconsTest::qtMatchesReferenceRendererWithinDocumentedError() {
    const QString rsvg = QStandardPaths::findExecutable(QStringLiteral("rsvg-convert"));
    if(rsvg.isEmpty()) QSKIP("rsvg-convert ausente");
    const struct { const char* name; const char* svg; double maxMae, maxBad; } cases[] = {
        {"offset", kSynthFilterOffset, 0.5, 0.5}, {"blur", kSynthFilterBlur, 1.5, 1.0},
        {"filter-chain", kSynthFilterChain, 4.0, 8.0}, {"mask", kSynthMask, 0.5, 0.5},
        {"redundant-clip", kSynthRedundantClip, 0.5, 0.5},
    };
    for(const auto& c : cases) {
        const QByteArray accepted = Folder11Personal::validatedSvg(c.svg);
        QVERIFY2(!accepted.isEmpty(), c.name);
        QProcess process;
        process.start(rsvg, {QStringLiteral("-w"), QStringLiteral("128"), QStringLiteral("-h"), QStringLiteral("128")});
        QVERIFY(process.waitForStarted());
        process.write(accepted);
        process.closeWriteChannel();
        QVERIFY(process.waitForFinished(20000));
        QImage ref = QImage::fromData(process.readAllStandardOutput(), "PNG").convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QVERIFY2(!ref.isNull() && ref.size() == QSize(128, 128), c.name);
        const QImage qt = renderSvg(accepted, 128);
        double sum = 0;
        long bad = 0;
        for(int y = 0; y < 128; ++y) for(int x = 0; x < 128; ++x) {
            const auto over = [](QRgb p) { const double a = qAlpha(p) / 255.0; return std::array<double, 3>{qRed(p) / (a ? a : 1) * a + 255 * (1 - a), qGreen(p) / (a ? a : 1) * a + 255 * (1 - a), qBlue(p) / (a ? a : 1) * a + 255 * (1 - a)}; };
            const QRgb pq = qt.pixel(x, y), pr = ref.pixel(x, y);
            // pixel() un-premultiplies; recompute over white from straight colour.
            const auto a = over(pq), b = over(pr);
            double worst = 0, mean = 0;
            for(int k = 0; k < 3; ++k) { worst = std::max(worst, std::abs(a[k] - b[k])); mean += std::abs(a[k] - b[k]) / 3; }
            sum += mean;
            if(worst > 32) ++bad;
        }
        const double mae = sum / (128 * 128), badPct = 100.0 * bad / (128 * 128);
        qInfo().noquote() << QStringLiteral("fidelidade %1: MAE=%2 bad32=%3%").arg(QLatin1String(c.name)).arg(mae, 0, 'f', 3).arg(badPct, 0, 'f', 3);
        QVERIFY2(mae <= c.maxMae, c.name);
        QVERIFY2(badPct <= c.maxBad, c.name);
    }
}

int main(int argc, char** argv) {
    const bool probe = argc == 3 && QByteArray(argv[1]) == "--folder11-probe";
    QTemporaryDir config;
    if(!probe) {
        if(!config.isValid()) return 2;
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    }
    QApplication app(argc, argv);
    if(probe) {
        ExplorerIcons::installTheme();
        const QString error = personalThemeProbe(QByteArray(argv[2]) == "yes");
        if(error.isEmpty()) return 0;
        qCritical().noquote() << error;
        return 1;
    }
    ExplorerIconsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_explorericons.moc"
