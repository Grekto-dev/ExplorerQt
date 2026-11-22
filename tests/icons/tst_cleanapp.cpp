// SPDX-License-Identifier: GPL-2.0-or-later
// Production pcmanfm-core with BOTH icon sets embedded (EXPLORER_ICON_THEME=clean, the default of this branch) and the REAL
// icons/clean set: run-time selection (Appearance/IconSet, EXPLORER_ICON_SET), Fluent fallback for names without artwork,
// per-size variants, scheme ink, Disabled, live switching of a running window. Pixel-based; nothing lists icon names: it follows
// icons/clean/mapping.json, so it stays valid as new names/files arrive from further merges.
#include "application.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/core/mimetype.h>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QSet>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>
#include <cmath>
#include <utility>
using namespace PCManFM;

class TestApplication : public Application {
public:
    using Application::Application;
    bool parseArgs() { return parseCommandLineArgs(); }   // what exec() runs after init(): loads the profile, applies the icon set
};
static TestApplication* g_app = nullptr;

namespace {
void setScheme(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    QApplication::setPalette(p);
    ExplorerIcons::installTheme();
}
double luminance(QRgb c) {
    auto lin = [](int v) { const double x = v / 255.0; return x <= 0.03928 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(qRed(c)) + 0.7152 * lin(qGreen(c)) + 0.0722 * lin(qBlue(c));
}
double contrast(QRgb a, QRgb b) {
    const double la = luminance(a), lb = luminance(b);
    return (qMax(la, lb) + 0.05) / (qMin(la, lb) + 0.05);
}
// Most frequent RGB among pixels with alpha >= 64 (the ink colour, independent of anti-aliasing).
QRgb inkColour(const QImage& img) {
    QHash<QRgb, int> counts;
    for(int y = 0; y < img.height(); ++y)
        for(int x = 0; x < img.width(); ++x) {
            const QRgb p = img.pixel(x, y);
            if(qAlpha(p) < 64) continue;
            ++counts[qRgb(qRed(p), qGreen(p), qBlue(p))];
        }
    QRgb best = 0; int n = 0;
    for(auto it = counts.cbegin(); it != counts.cend(); ++it) if(it.value() > n) { n = it.value(); best = it.key(); }
    return n ? best : 0;
}
QImage render(const QIcon& icon, int size, QIcon::Mode mode = QIcon::Normal) {
    return icon.pixmap(QSize(size, size), mode).toImage().convertToFormat(QImage::Format_ARGB32);
}
QImage renderFile(const QString& path, int size) {
    return QIcon(path).pixmap(QSize(size, size)).toImage().convertToFormat(QImage::Format_ARGB32);
}
QJsonObject readJson(const char* path) {
    QFile f(QString::fromUtf8(path));
    if(!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
struct Entry { QString name, category, context; QStringList aliases; bool colored, drawn; QList<int> sizes; bool fluentFallback; QString fillLight, fillDark; };
QList<Entry> cleanEntries() {
    QList<Entry> list;
    for(const QJsonValue& v : readJson(CLEAN_MAPPING_JSON).value(QStringLiteral("icons")).toArray()) {
        const QJsonObject o = v.toObject();
        Entry e{o.value(QStringLiteral("name")).toString(), o.value(QStringLiteral("category")).toString(), o.value(QStringLiteral("context")).toString(), {},
                o.value(QStringLiteral("colored")).toBool(), !o.value(QStringLiteral("file")).toString().isEmpty(), {}, o.value(QStringLiteral("fluent_fallback")).toBool(),
                o.value(QStringLiteral("fill_light")).toString(), o.value(QStringLiteral("fill_dark")).toString()};
        for(const QJsonValue& a : o.value(QStringLiteral("aliases")).toArray()) e.aliases << a.toString();
        for(const QJsonValue& s : o.value(QStringLiteral("sizes")).toArray()) e.sizes << s.toInt();
        list << e;
    }
    return list;
}
// Monochrome clean glyphs known to sit under the 3:1 rule on the light page: `pin` keeps the measured grey #959FA6 (2.70:1 on white).
// The test fails when one of them starts passing (remove it here) and when a new one fails (fix the artwork or decide here, explicitly).
const QSet<QString> kKnownLowContrast{QStringLiteral("pin")};
const QStringList kLightSurfaces{QStringLiteral("#ffffff"), QStringLiteral("#f9f9f9"), QStringLiteral("#f3f3f3"), QStringLiteral("#e6e6e6")};
const QStringList kDarkSurfaces{QStringLiteral("#202020"), QStringLiteral("#272727"), QStringLiteral("#2b2b2b"), QStringLiteral("#323232")};
}

class CleanAppTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void init() {
        qunsetenv("EXPLORER_ICON_SET");
        ExplorerIcons::setCleanSetPreferred(true);
        QApplication::setPalette(QPalette());
    }
    void cleanup() {
        qunsetenv("EXPLORER_ICON_SET");
        ExplorerIcons::setCleanSetPreferred(true);
        QApplication::setPalette(QPalette());
        QList<QPointer<PreferencesDialog>> dialogs;   // the --show-pref dialog parseArgs() leaves behind
        for(QWidget* w : QApplication::topLevelWidgets())
            if(auto* d = qobject_cast<PreferencesDialog*>(w)) dialogs << d;
        for(const auto& d : dialogs) delete d.data();
    }

    void bothSetsAreInTheBinaryAndCleanIsTheDefault() {
        QVERIFY(QFile::exists(QStringLiteral(":/icons/win11-clean/index.theme")));
        QVERIFY(QFile::exists(QStringLiteral(":/icons/win11-clean-dark/index.theme")));
        QVERIFY(QFile::exists(QStringLiteral(":/icons/win11-fluent/index.theme")));
        QVERIFY(QFile::exists(QStringLiteral(":/icons/win11-fluent-dark/index.theme")));
        QVERIFY(ExplorerIcons::cleanSetAvailable());
        QVERIFY(ExplorerIcons::cleanSetActive());
        QCOMPARE(ExplorerIcons::iconSetName(), QStringLiteral("clean"));
        for(bool dark : {false, true}) {
            setScheme(dark);
            QCOMPARE(QIcon::themeName(), dark ? QStringLiteral("win11-clean-dark") : QStringLiteral("win11-clean"));
            QCOMPARE(QIcon::fallbackThemeName(), QIcon::themeName());
        }
    }

    void selectionByPreferenceAndByEnvironment() {
        setScheme(false);
        const QString clean = ExplorerIcons::resourcePath(QStringLiteral("back"));
        QVERIFY2(clean.startsWith(QStringLiteral(":/icons/win11-clean/")), qPrintable(clean));
        ExplorerIcons::setCleanSetPreferred(false);                      // Appearance/IconSet=fluent
        QVERIFY(!ExplorerIcons::cleanSetActive());
        QCOMPARE(ExplorerIcons::iconSetName(), QStringLiteral("fluent"));
        ExplorerIcons::installTheme();
        QVERIFY(ExplorerIcons::resourcePath(QStringLiteral("back")).startsWith(QStringLiteral(":/icons/win11-fluent/")));
        QCOMPARE(QIcon::themeName(), QStringLiteral("win11-fluent"));
        qputenv("EXPLORER_ICON_SET", "clean");                          // the environment wins over the preference ...
        QVERIFY(ExplorerIcons::cleanSetActive());
        qputenv("EXPLORER_ICON_SET", "fluent");                         // ... in both directions
        ExplorerIcons::setCleanSetPreferred(true);
        QVERIFY(!ExplorerIcons::cleanSetActive());
        qputenv("EXPLORER_ICON_SET", "nonsense");                       // unknown values are ignored
        QVERIFY(ExplorerIcons::cleanSetActive());
        ExplorerIcons::setCleanSetPreferred(false);
        QVERIFY(!ExplorerIcons::cleanSetActive());
    }

    void everyNameOfTheMappingHasCleanArtOrAFluentFallbackInBothSchemes() {
        const QList<Entry> entries = cleanEntries();
        QVERIFY(entries.size() > 100);
        int drawn = 0, fallback = 0;
        QStringList knownThemeGaps;
        for(bool dark : {false, true}) {
            setScheme(dark);
            for(const Entry& e : entries) {
                for(const QString& n : QStringList{e.name} + e.aliases) {
                    const QString path = ExplorerIcons::resourcePath(n, dark);
                    if(e.drawn) {
                        QVERIFY2(path.startsWith(QStringLiteral(":/icons/") + ExplorerIcons::themeName(dark) + QLatin1Char('/')), qPrintable(n + QLatin1Char(' ') + path));
                        if(!dark) ++drawn;
                    } else if(e.fluentFallback) {
                        QVERIFY2(path.contains(QStringLiteral("win11-fluent")), qPrintable(n + QLatin1Char(' ') + path));
                        if(!dark) ++fallback;
                    } else {
                        continue;   // new name without artwork and no Fluent glyph: nothing to show yet (documented gap)
                    }
                    const QIcon icon = ExplorerIcons::icon(n);
                    QVERIFY2(!icon.isNull(), qPrintable(n));
                    QVERIFY2(inkColour(render(icon, 32)) != 0, qPrintable(n));
                    // the theme lookup used by libfm/Qt views resolves it too (Inherits=win11-fluent[-dark] for the fallback)
                    // Qt's theme lookup (used by libfm/QIcon::fromTheme) only finds names that a theme directory has: an alias of a name
                    // without clean art that Fluent does not list (window-minimize, drive-removable...) is reachable through
                    // ExplorerIcons::icon() only. Those are the documented exception.
                    const bool aliasOfFallback = !e.drawn && n != e.name && !QIcon::hasThemeIcon(n);
                    if(aliasOfFallback) { if(!dark) knownThemeGaps << n; }
                    else if(e.context != QLatin1String("status")) QVERIFY2(QIcon::hasThemeIcon(n), qPrintable(n + QStringLiteral(" (theme)")));
                }
            }
        }
        QVERIFY2(drawn > 100 && fallback > 0, qPrintable(QStringLiteral("drawn %1 fallback %2").arg(drawn).arg(fallback)));
        qInfo().noquote() << "aliases reachable only through ExplorerIcons::icon() (not by QIcon::fromTheme):" << knownThemeGaps.join(QLatin1Char(' '));
        QVERIFY(ExplorerIcons::icon(QStringLiteral("not-an-explorer-icon")).isNull());   // an unknown name stays unknown
    }

    void namesWithoutArtworkFallBackToTheMatchingFluentGlyph() {
        int checked = 0;
        for(bool dark : {false, true}) {
            setScheme(dark);
            for(const Entry& e : cleanEntries()) {
                if(e.drawn || !e.fluentFallback) continue;
                ++checked;
                const QString path = ExplorerIcons::resourcePath(e.name, dark);
                QVERIFY2(path.startsWith(QStringLiteral(":/icons/") + (dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent")) + QStringLiteral("/scalable/")), qPrintable(e.name + path));
                qputenv("EXPLORER_ICON_SET", "fluent");
                QCOMPARE(ExplorerIcons::resourcePath(e.name, dark), path);   // identical to what the Fluent set gives
                qunsetenv("EXPLORER_ICON_SET");
            }
        }
        QVERIFY2(checked > 0, "the merged tree is expected to still have names that fall back to Fluent");
    }

    void sizeVariantsAreChosenByTheRequestedPixelSize() {
        // Names with @16/@32 artwork: asking for 16 px gives the @16 file, 32 px the @32 file, 48 (or no variant) the base file.
        int names = 0;
        for(bool dark : {false, true}) {
            setScheme(dark);
            const QString theme = ExplorerIcons::themeName(dark);
            for(const Entry& e : cleanEntries()) {
                if(!e.drawn || e.sizes.isEmpty()) continue;
                const QIcon icon = ExplorerIcons::icon(e.name);
                QVERIFY2(!icon.isNull(), qPrintable(e.name));
                const QString base = ExplorerIcons::resourcePath(e.name, dark);
                QVERIFY2(base.startsWith(QStringLiteral(":/icons/") + theme + QStringLiteral("/scalable/")), qPrintable(base));
                if(!dark) ++names;
                for(int size : e.sizes) {
                    const QString sized = ExplorerIcons::resourcePath(e.name, dark, size);
                    QVERIFY2(sized.contains(QStringLiteral("/%1x%1/").arg(size)), qPrintable(e.name + QLatin1Char(' ') + sized));
                    QVERIFY2(QFile::exists(sized), qPrintable(sized));
                    QCOMPARE(render(icon, size), renderFile(sized, size));                          // pixels: really the @N artwork
                }
                for(int size : {20, 24, 48, 64}) {
                    if(e.sizes.contains(size)) continue;
                    QCOMPARE(ExplorerIcons::resourcePath(e.name, dark, size), base);               // no variant: the scalable file
                    QCOMPARE(render(icon, size), renderFile(base, size));
                }
            }
        }
        QVERIFY2(names > 20, qPrintable(QString::number(names)));
        // hand-hinted 16 px art is not the scaled-down base
        setScheme(false);
        const QIcon folder = ExplorerIcons::icon(QStringLiteral("folder"));
        QVERIFY(render(folder, 16) != renderFile(ExplorerIcons::resourcePath(QStringLiteral("folder"), false), 16));
        QCOMPARE(render(folder, 16), renderFile(QStringLiteral(":/icons/win11-clean/16x16/places/folder.svg"), 16));
        QCOMPARE(render(folder, 48), renderFile(QStringLiteral(":/icons/win11-clean/scalable/places/folder.svg"), 48));
    }

    void library48UsesHintedArtworkAtOneX() {
        for(bool dark : {false, true}) {
            setScheme(dark);
            int count = 0;
            for(const Entry& e : cleanEntries()) {
                if(!e.name.startsWith(QLatin1String("library-"))) continue;
                ++count;
                const QString path = ExplorerIcons::resourcePath(e.name, dark, 48);
                const QImage want = renderFile(path, 48);
                QVERIFY2(path.contains(QLatin1String("/48x48/")) && !want.isNull(), qPrintable(e.name + path));
                QVERIFY2(want != renderFile(ExplorerIcons::resourcePath(e.name, dark), 48), qPrintable(e.name));
                const auto atOneX = [](const QIcon& icon) {
                    return icon.pixmap(QSize(48, 48), 1.0);
                };
                const auto direct = atOneX(ExplorerIcons::icon(e.name));
                const auto themed = atOneX(QIcon::fromTheme(e.name));
                QCOMPARE(direct.devicePixelRatio(), 1.0);
                QCOMPARE(themed.devicePixelRatio(), 1.0);
                QVERIFY2(direct.toImage().convertToFormat(QImage::Format_ARGB32) == want, qPrintable(e.name));
                QVERIFY2(themed.toImage().convertToFormat(QImage::Format_ARGB32) == want, qPrintable(e.name));
            }
            QCOMPARE(count, 4);
        }
    }

    void mimeNamesAndFluentFallbackAliasesResolveToTheExpectedPixels() {
        for(bool dark : {false, true}) {
            setScheme(dark);
            for(const auto& [alias, canonical] : {
                    std::pair{QStringLiteral("application-pdf"), QStringLiteral("pdf")},
                    std::pair{QStringLiteral("application-zip"), QStringLiteral("archive")},
                    std::pair{QStringLiteral("application-octet-stream"), QStringLiteral("unknown")},
                    std::pair{QStringLiteral("image-x-generic"), QStringLiteral("image")}}) {
                const QString path = ExplorerIcons::resourcePath(canonical, dark, 32);
                QVERIFY2(path.startsWith(QLatin1String(":/icons/win11-clean")), qPrintable(canonical + path));
                const auto want = renderFile(path, 32);
                QVERIFY(!want.isNull());
                QCOMPARE(render(ExplorerIcons::icon(alias), 32), want);
                QCOMPARE(render(QIcon::fromTheme(alias), 32), want);
            }
            for(const auto& [mime, canonical] : {
                    std::pair{"application/pdf", "pdf"}, std::pair{"application/zip", "archive"},
                    std::pair{"application/octet-stream", "unknown"}, std::pair{"image/png", "image"}}) {
                const auto type = Fm::MimeType::fromName(mime);
                QVERIFY2(type && type->icon(), mime);
                const auto want = renderFile(ExplorerIcons::resourcePath(QString::fromLatin1(canonical), dark, 32), 32);
                const auto got = render(type->icon()->qicon(), 32);
                QVERIFY2(!want.isNull() && got == want, mime);
            }
            const QString open = QStringLiteral("open"), usb = QStringLiteral("usb");
            const auto inherited = ExplorerIcons::resourcePath(open, dark, 32);
            QVERIFY2(inherited.contains(QLatin1String("/win11-fluent")), qPrintable(inherited));
            QVERIFY(QIcon::hasThemeIcon(open));
            QCOMPARE(render(QIcon::fromTheme(open), 32), renderFile(inherited, 32));
            const auto usbPath = ExplorerIcons::resourcePath(usb, dark, 32);
            QVERIFY2(usbPath.contains(QLatin1String("/win11-fluent")), qPrintable(usbPath));
            const auto usbPixels = renderFile(usbPath, 32);
            QVERIFY(!usbPixels.isNull());
            for(const auto& alias : {QStringLiteral("drive-removable-media"), QStringLiteral("drive-removable"), QStringLiteral("media-removable")})
                QCOMPARE(render(ExplorerIcons::icon(alias), 32), usbPixels);
        }
    }

    void sizeVariantsFollowTheDevicePixelRatio() {
        setScheme(false);
        const QIcon folder = ExplorerIcons::icon(QStringLiteral("folder"));
        // 16 logical px at 2x = 32 device px: the @32 file, rendered once at 32x32 with devicePixelRatio 2
        const QPixmap hi = folder.pixmap(QSize(16, 16), 2.0);
        QCOMPARE(hi.size(), QSize(32, 32));
        QCOMPARE(hi.devicePixelRatio(), 2.0);
        QImage hiImage = hi.toImage().convertToFormat(QImage::Format_ARGB32);
        hiImage.setDevicePixelRatio(1.0);
        QCOMPARE(hiImage, renderFile(QStringLiteral(":/icons/win11-clean/32x32/places/folder.svg"), 32));
        const QPixmap lo = folder.pixmap(QSize(16, 16), 1.0);
        QCOMPARE(lo.size(), QSize(16, 16));
        QCOMPARE(lo.toImage().convertToFormat(QImage::Format_ARGB32), renderFile(QStringLiteral(":/icons/win11-clean/16x16/places/folder.svg"), 16));
        // the Qt theme lookup (what libfm views use) gives the same variants
        QCOMPARE(QIcon::fromTheme(QStringLiteral("folder")).pixmap(16, 16).toImage().convertToFormat(QImage::Format_ARGB32), lo.toImage().convertToFormat(QImage::Format_ARGB32));
        QCOMPARE(QIcon::fromTheme(QStringLiteral("inode-directory")).pixmap(32, 32).toImage().convertToFormat(QImage::Format_ARGB32), renderFile(QStringLiteral(":/icons/win11-clean/32x32/places/folder.svg"), 32));
        // paint() takes the ratio from the device
        QImage target(64, 64, QImage::Format_ARGB32_Premultiplied);
        target.setDevicePixelRatio(2.0);
        target.fill(Qt::transparent);
        QPainter painter(&target);
        folder.paint(&painter, QRect(0, 0, 16, 16));
        painter.end();
        QImage corner = target.copy(0, 0, 32, 32).convertToFormat(QImage::Format_ARGB32);
        corner.setDevicePixelRatio(1.0);
        const QImage want = renderFile(QStringLiteral(":/icons/win11-clean/32x32/places/folder.svg"), 32);
        int worst = 0;
        for(int y = 0; y < 32; ++y) for(int x = 0; x < 32; ++x) {
            const QRgb a = corner.pixel(x, y), b = want.pixel(x, y);
            worst = qMax(worst, qMax(qMax(qAbs(qRed(a) - qRed(b)), qAbs(qGreen(a) - qGreen(b))), qMax(qAbs(qBlue(a) - qBlue(b)), qAbs(qAlpha(a) - qAlpha(b)))));
        }
        QVERIFY2(worst <= 2, qPrintable(QStringLiteral("painted at dpr 2 differs from the @32 file by up to %1").arg(worst)));   // premultiplied rounding only
    }

    void monochromeGlyphsTakeTheSchemeInkAndKeepTheContrast() {
        const QJsonObject palette = readJson(CLEAN_PALETTE_JSON);
        int mono = 0;
        QSet<QString> weak, knownLow;
        QStringList belowMinimum;
        for(bool dark : {false, true}) {
            setScheme(dark);
            const QString scheme = dark ? QStringLiteral("dark") : QStringLiteral("light");
            for(const Entry& e : cleanEntries()) {
                if(!e.drawn) continue;
                for(int size : {16, 48}) {
                    const QImage img = render(ExplorerIcons::icon(e.name), size);
                    const QRgb ink = inkColour(img);
                    QVERIFY2(ink != 0, qPrintable(QStringLiteral("%1 %2 %3px: no ink").arg(e.name, scheme).arg(size)));
                    if(!e.colored) {
                        QString want = dark ? e.fillDark : e.fillLight;
                        if(want.isEmpty()) want = palette.value(QStringLiteral("overrides")).toObject().value(e.name).toObject().value(scheme).toString();
                        if(want.isEmpty()) want = palette.value(QStringLiteral("categories")).toObject().value(e.category).toObject().value(scheme).toString();
                        QVERIFY2(!want.isEmpty(), qPrintable(e.name));
                        const QColor got = QColor::fromRgb(ink), expect(want);                        // currentColor -> the scheme's ink (±2: premultiplied alpha rounding)
                        QVERIFY2(qAbs(got.red() - expect.red()) <= 2 && qAbs(got.green() - expect.green()) <= 2 && qAbs(got.blue() - expect.blue()) <= 2,
                                 qPrintable(QStringLiteral("%1 %2 %3px: ink %4, palette %5").arg(e.name, scheme).arg(size).arg(got.name(), expect.name())));
                        if(size == 16 && !dark) ++mono;
                        // Hard rule (icons/clean/palette.json: backgrounds + min_contrast): 3:1 on the scheme's page background. The other
                        // real surfaces are reported, not asserted: measured reference greys (expand, chevrons, pin) sit below 3:1 on the
                        // darker panels, which is a fidelity-vs-project-rule decision for the icon authors.
                        const QString page = palette.value(QStringLiteral("backgrounds")).toObject().value(scheme).toString();
                        const double minContrast = palette.value(QStringLiteral("min_contrast")).toDouble(3.0);
                        const double onPage = contrast(ink, QColor(page).rgb());
                        if(kKnownLowContrast.contains(e.name)) {   // listed, visible and self-expiring: it must still be under the rule, else drop it from the list
                            QVERIFY2(onPage < minContrast || dark, qPrintable(QStringLiteral("%1 now passes %2:1 (%3): remove it from kKnownLowContrast").arg(e.name).arg(minContrast).arg(onPage)));
                            knownLow << QStringLiteral("%1(%2 %3px: %4)").arg(e.name, scheme).arg(size).arg(onPage, 0, 'f', 2);
                        } else {
                            if(onPage < minContrast)
                                belowMinimum << QStringLiteral("%1 %2 %3px on %4: %5").arg(e.name, scheme).arg(size).arg(page).arg(onPage);
                        }
                        for(const QString& surface : dark ? kDarkSurfaces : kLightSurfaces)
                            if(contrast(ink, QColor(surface).rgb()) < minContrast) weak << QStringLiteral("%1(%2 on %3: %4)").arg(e.name, scheme, surface).arg(contrast(ink, QColor(surface).rgb()), 0, 'f', 2);
                    } else {
                        // coloured art keeps its own colours: it only has to be visible on the scheme's surface (composited over it)
                        double best = 0;
                        const QColor bg = dark ? QColor(0x20, 0x20, 0x20) : QColor(Qt::white);
                        for(int y = 0; y < img.height(); ++y) for(int x = 0; x < img.width(); ++x) {
                            const QRgb px = img.pixel(x, y);
                            const int a = qAlpha(px);
                            if(a < 32) continue;   // hidden-item art (folder-hidden) is deliberately translucent
                            const QRgb over = qRgb((qRed(px) * a + bg.red() * (255 - a)) / 255, (qGreen(px) * a + bg.green() * (255 - a)) / 255, (qBlue(px) * a + bg.blue() * (255 - a)) / 255);
                            best = qMax(best, contrast(over, bg.rgb()));
                        }
                        if(best < 1.2)
                            belowMinimum << QStringLiteral("%1 %2 %3px: best contrast %4 (<1.2)").arg(e.name, scheme).arg(size).arg(best);
                    }
                }
            }
        }
        QVERIFY2(mono > 5, qPrintable(QString::number(mono)));
        if(!knownLow.isEmpty()) qInfo().noquote() << "KNOWN below 3:1 on the page background (measured grey kept by the icon author, to be decided):" << QStringList(knownLow.begin(), knownLow.end()).join(QLatin1Char(' '));
        if(!weak.isEmpty()) qInfo().noquote() << "monochrome glyphs under 3:1 on a secondary surface:" << QStringList(weak.begin(), weak.end()).join(QLatin1Char(' '));
        QVERIFY2(belowMinimum.isEmpty(), qPrintable(belowMinimum.join(QStringLiteral("; "))));
    }

    void colouredArtWithoutADarkFileIsTheSameInTheDarkScheme() {
        int same = 0, coloured = 0;
        for(const Entry& e : cleanEntries()) {
            if(!e.drawn || !e.colored) continue;
            ++coloured;
            setScheme(false);
            const QImage light = render(ExplorerIcons::icon(e.name), 48);
            setScheme(true);
            const QImage dark = render(ExplorerIcons::icon(e.name), 48);
            const bool darkFile = QFile::exists(QStringLiteral(":/icons/win11-clean-dark/scalable/%1/%2.svg").arg(e.context, e.name));
            QVERIFY2(darkFile, qPrintable(e.name));   // the dark theme always carries the name (a copy of the light file when no .dark was drawn)
            if(light == dark) ++same;                 // no .dark variant: identical pixels, i.e. no automatic recolouring of drawn art
        }
        QVERIFY2(coloured > 10 && same > 10, qPrintable(QStringLiteral("%1 coloured, %2 identical in dark").arg(coloured).arg(same)));
    }

    void disabledIsTheNormalGlyphAt036() {
        for(bool dark : {false, true}) {
            setScheme(dark);
            for(const QString& name : {QStringLiteral("back"), QStringLiteral("folder"), QStringLiteral("copy")}) {
                const QIcon icon = ExplorerIcons::icon(name);
                const QImage n = render(icon, 32), d = render(icon, 32, QIcon::Disabled);
                int maxN = 0, maxD = 0;
                for(int y = 0; y < 32; ++y) for(int x = 0; x < 32; ++x) { maxN = qMax(maxN, qAlpha(n.pixel(x, y))); maxD = qMax(maxD, qAlpha(d.pixel(x, y))); }
                QVERIFY2(maxN >= 200, qPrintable(name));
                QVERIFY2(qAbs(maxD - qRound(maxN * 0.36)) <= 3, qPrintable(QStringLiteral("%1: %2 vs %3").arg(name).arg(maxD).arg(maxN)));
            }
        }
    }

    void anIconCreatedBeforeFollowsTheSetAndTheScheme() {
        setScheme(false);
        const QIcon icon = ExplorerIcons::icon(QStringLiteral("back"));   // created once, like the toolbar's
        const QImage cleanLight = render(icon, 32);
        ExplorerIcons::setCleanSetPreferred(false);
        ExplorerIcons::installTheme();
        const QImage fluentLight = render(icon, 32);
        QVERIFY(cleanLight != fluentLight);
        qputenv("EXPLORER_ICON_SET", "fluent");
        QCOMPARE(fluentLight, render(ExplorerIcons::icon(QStringLiteral("back")), 32));   // same as a fresh Fluent icon
        qunsetenv("EXPLORER_ICON_SET");
        ExplorerIcons::setCleanSetPreferred(true);
        ExplorerIcons::installTheme();
        QCOMPARE(render(icon, 32), cleanLight);
        setScheme(true);
        const QImage cleanDark = render(icon, 32);
        QVERIFY(cleanDark != cleanLight);
        QVERIFY(contrast(inkColour(cleanDark), qRgb(0x20, 0x20, 0x20)) >= 3.0);
    }

    void settingsKeyDefaultsToCleanAndRoundTrips() {
        Settings settings;
        QVERIFY(settings.cleanIconSet());
        const QString profile = QStringLiteral("clean-roundtrip");
        const QString file = settings.profileDir(profile) + QStringLiteral("/settings.conf");
        QFile::remove(file);
        settings.load(profile);
        QVERIFY(settings.cleanIconSet());                                // no file: the default
        settings.setCleanIconSet(false);
        QVERIFY(settings.save(profile));
        QCOMPARE(QSettings(file, QSettings::IniFormat).value(QStringLiteral("Appearance/IconSet")).toString(), QStringLiteral("fluent"));
        Settings loaded;
        loaded.load(profile);
        QVERIFY(!loaded.cleanIconSet());
        loaded.setCleanIconSet(true);
        QVERIFY(loaded.save(profile));
        QCOMPARE(QSettings(file, QSettings::IniFormat).value(QStringLiteral("Appearance/IconSet")).toString(), QStringLiteral("clean"));
        { QSettings s(file, QSettings::IniFormat); s.setValue(QStringLiteral("Appearance/IconSet"), QStringLiteral("garbage")); }
        loaded.setCleanIconSet(false);
        loaded.load(profile);
        QVERIFY2(loaded.cleanIconSet(), "an unknown value keeps the default (clean)");
        { QSettings s(file, QSettings::IniFormat); s.remove(QStringLiteral("Appearance/IconSet")); }
        loaded.setCleanIconSet(false);
        loaded.load(profile);
        QVERIFY2(loaded.cleanIconSet(), "a missing key means clean");
    }

    void startupAppliesTheSavedPreferenceAndTheEnvironmentStillWins() {
        const QString profile = QStringLiteral("clean-ui-test");
        const QString file = g_app->settings().profileDir(profile) + QStringLiteral("/settings.conf");
        QVERIFY(QDir().mkpath(g_app->settings().profileDir(profile)));
        for(bool dark : {false, true}) {
            setScheme(dark);
            { QSettings conf(file, QSettings::IniFormat); conf.setValue(QStringLiteral("Appearance/IconSet"), QStringLiteral("fluent")); }
            g_app->parseArgs();                                           // Appearance/IconSet=fluent in the saved profile
            QVERIFY(!g_app->settings().cleanIconSet());
            QCOMPARE(QIcon::themeName(), dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent"));
            qputenv("EXPLORER_ICON_SET", "clean");                        // the environment wins over the saved preference
            QVERIFY(ExplorerIcons::cleanSetActive());
            qunsetenv("EXPLORER_ICON_SET");
            { QSettings conf(file, QSettings::IniFormat); conf.remove(QStringLiteral("Appearance/IconSet")); }
            g_app->parseArgs();                                           // no key: the default of this branch, clean
            QVERIFY(g_app->settings().cleanIconSet());
            QCOMPARE(QIcon::themeName(), dark ? QStringLiteral("win11-clean-dark") : QStringLiteral("win11-clean"));
            { QSettings conf(file, QSettings::IniFormat); conf.setValue(QStringLiteral("Appearance/IconSet"), QStringLiteral("fluent")); }
            qputenv("EXPLORER_ICON_SET", "clean");
            g_app->parseArgs();
            QCOMPARE(QIcon::themeName(), dark ? QStringLiteral("win11-clean-dark") : QStringLiteral("win11-clean"));
            qunsetenv("EXPLORER_ICON_SET");
        }
        QFile::remove(file);
        g_app->settings().load(profile);
        g_app->setCleanIconSet(true);
    }

    void applyingTheSetChangesARunningWindowLive() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QDir sub(root.path());
        for(const char* name : {"Documentos", "Imagens"}) QVERIFY(sub.mkdir(QString::fromLatin1(name)));
        for(const char* file : {"a.pdf", "b.txt", "c.zip", "d.png"}) { QFile f(sub.filePath(QString::fromLatin1(file))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        for(bool dark : {false, true}) {
            setScheme(dark);
            g_app->setCleanIconSet(true);
            MainWindow window(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
            window.resize(900, 560);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto* view = window.currentPage()->folderView();
            QTRY_COMPARE(view->model()->rowCount(), 6);
            QTest::qWait(300);
            const QImage cleanShot = window.grab().toImage();
            const QImage cleanList = view->childView()->viewport()->grab().toImage();
            QVERIFY(g_app->settings().cleanIconSet());
            g_app->setCleanIconSet(false);          // the checkbox / Appearance/IconSet=fluent
            QVERIFY(!g_app->settings().cleanIconSet());
            QVERIFY(QIcon::themeName().startsWith(QStringLiteral("win11-fluent")));
            QTest::qWait(300);
            const QImage fluentShot = window.grab().toImage();
            const QImage fluentList = view->childView()->viewport()->grab().toImage();
            QVERIFY2(cleanShot != fluentShot, "the window chrome did not change with the icon set");
            QVERIFY2(cleanList != fluentList, "the file list icons did not change with the icon set (libfm icons were not refreshed)");
            g_app->setCleanIconSet(true);
            QTest::qWait(300);
            QVERIFY(QIcon::themeName().startsWith(QStringLiteral("win11-clean")));
            QCOMPARE(view->childView()->viewport()->grab().toImage(), cleanList);   // back to the very same pixels
            QCOMPARE(window.grab().toImage(), cleanShot);
        }
    }

    // Evidence only (CLEAN_APP_LIST_DIR=<folder> CLEAN_APP_SHOT_DIR=<out>): the real window listing that folder in the clean and in
    // the Fluent set, light and dark, in the details list and in the large-icon view, plus a side-by-side composite.
    void savesCleanVersusFluentScreenshots() {
        const QString dir = qEnvironmentVariable("CLEAN_APP_LIST_DIR"), out = qEnvironmentVariable("CLEAN_APP_SHOT_DIR");
        if(dir.isEmpty() || out.isEmpty()) QSKIP("evidence run only");
        g_app->settings().setShowThumbnails(false);
        for(bool dark : {false, true}) {
            for(int mode = 0; mode < 2; ++mode) {
                QImage shots[2];
                for(int set = 0; set < 2; ++set) {
                    setScheme(dark);
                    g_app->setCleanIconSet(set == 0);
                    MainWindow window(Fm::FilePath::fromLocalPath(dir.toUtf8().constData()));
                    window.resize(1104, 642);
                    window.show();
                    QVERIFY(QTest::qWaitForWindowExposed(&window));
                    auto* view = window.currentPage()->folderView();
                    QTRY_VERIFY(view->model()->rowCount() > 0);
                    if(mode == 1) view->setViewMode(Fm::FolderView::IconMode);
                    QTest::qWait(700);
                    shots[set] = window.grab().toImage();
                    const QString base = QStringLiteral("%1/%2-%3-%4").arg(out, set == 0 ? QStringLiteral("clean") : QStringLiteral("fluent"), dark ? QStringLiteral("dark") : QStringLiteral("light"), mode == 0 ? QStringLiteral("list") : QStringLiteral("icons"));
                    QVERIFY(shots[set].save(base + QStringLiteral(".png")));
                    if(mode != 0) continue;
                    const auto shotMenu = [&](const QString& buttonName, const QString& suffix) -> QMenu* {
                        auto* button = window.findChild<QToolButton*>(buttonName);
                        if(!button || !button->menu()) return nullptr;
                        auto* menu = button->menu();
                        menu->popup(button->mapToGlobal(QPoint(0, button->height())));
                        QTest::qWait(100);
                        if(!menu->isVisible() || !menu->grab().save(base + suffix)) return nullptr;
                        menu->hide();
                        return menu;
                    };
                    QVERIFY(shotMenu(QStringLiteral("explorerView"), QStringLiteral("-view-menu.png")));
                    auto* more = shotMenu(QStringLiteral("explorerMore"), QStringLiteral("-more-menu.png"));
                    QVERIFY(more);
                    QAction* options = nullptr;
                    for(QAction* action : more->actions()) {
                        if(action->text() == QStringLiteral("Opções")) options = action;
                    }
                    QVERIFY(options);
                    options->trigger();
                    auto* dialog = window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
                    QVERIFY(dialog);
                    QVERIFY(QTest::qWaitForWindowExposed(dialog));
                    QVERIFY(dialog->grab().save(base + QStringLiteral("-options.png")));
                    dialog->close();

                }
                QImage both(shots[0].width() + shots[1].width(), qMax(shots[0].height(), shots[1].height()), QImage::Format_ARGB32);
                both.fill(Qt::gray);
                QPainter painter(&both);
                painter.drawImage(0, 0, shots[0]);
                painter.drawImage(shots[0].width(), 0, shots[1]);
                painter.end();
                QVERIFY(both.save(QStringLiteral("%1/side-by-side-%2-%3.png").arg(out, dark ? QStringLiteral("dark") : QStringLiteral("light"), mode == 0 ? QStringLiteral("list") : QStringLiteral("icons"))));
            }
        }
        g_app->setCleanIconSet(true);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qunsetenv("EXPLORER_ICON_SET");
    const QByteArray noBus = QByteArray("unix:path=") + QByteArray((config.path() + QStringLiteral("/no-session-bus")).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", noBus);
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + QStringLiteral("/data")).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + QStringLiteral("/cache")).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + QStringLiteral("/state")).toUtf8());
    QByteArray a0 = argv[0], a1 = "-p", a2 = "clean-ui-test", a3 = "--show-pref", a4 = "display";   // no file window: the preferences dialog
    char* appArgv[] = {a0.data(), a1.data(), a2.data(), a3.data(), a4.data(), nullptr};
    int appArgc = 5;
    TestApplication app(appArgc, appArgv);
    g_app = &app;
    app.init();
    app.settings().load(QStringLiteral("clean-ui-test"));
    const auto folderConfig = (config.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    CleanAppTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_cleanapp.moc"
