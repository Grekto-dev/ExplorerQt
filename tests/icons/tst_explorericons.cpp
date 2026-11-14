// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorericons.h"
#include "exploreranimation.h"
#include <QApplication>
#include <QHash>
#include <cmath>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QScopeGuard>
#include <QDirIterator>
#include <QImage>
#include <QPainter>
#include <QTest>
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
    void scaledPixmapAppliesTheDevicePixelRatioOnce();
    void darkRecolorMapsTheFluentInkToTheDarkInk();
    void svgResourcesAreLocalAndPassive();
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
    for(bool dark : {false, true}) {
        setScheme(dark);
        const QRgb background = dark ? qRgb(0x20, 0x20, 0x20) : qRgb(0xff, 0xff, 0xff);
        for(const QString& name : names + aliases) {
            const QIcon icon = ExplorerIcons::icon(name);
            QVERIFY2(!icon.isNull(), qPrintable(name));
            const QImage img = icon.pixmap(48, 48).toImage().convertToFormat(QImage::Format_ARGB32);
            const QRgb ink = glyphColour(img);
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
    // legacy theme (window-close, onedrive) plus both generated Fluent themes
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
    QVERIFY(count >= 29); // legacy set kept as fallback (window-close, onedrive, ...)
}

QTEST_MAIN(ExplorerIconsTest)
#include "tst_explorericons.moc"
