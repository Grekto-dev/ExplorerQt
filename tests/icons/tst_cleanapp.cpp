// SPDX-License-Identifier: GPL-2.0-or-later
// Production pcmanfm-core with BOTH icon sets embedded (EXPLORER_ICON_THEME=clean, the default of this branch) and the REAL
// icons/clean set: run-time selection (Appearance/IconSet, EXPLORER_ICON_SET), Fluent fallback for names without artwork,
// per-size variants, scheme ink, Disabled, live switching of a running window. Pixel-based; nothing lists icon names: it follows
// icons/clean/mapping.json, so it stays valid as new names/files arrive from further merges.
#include "application.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include "explorercontent.h"
#include "explorerstyle_nav.h"
#include "explorertokens.h"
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
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QSet>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>
#include <array>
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
    static const auto linear = [] {
        std::array<double, 256> values{};
        for(int v = 0; v < int(values.size()); ++v) {
            const double x = v / 255.0;
            values[v] = x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
        }
        return values;
    }();
    return 0.2126 * linear[qRed(c)] + 0.7152 * linear[qGreen(c)] + 0.0722 * linear[qBlue(c)];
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
    return icon.pixmap(QSize(size, size), 1.0, mode).toImage().convertToFormat(QImage::Format_ARGB32);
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
using Surface = std::pair<QString, QColor>;
constexpr double kMinimumContrast = 3.0;

QList<Surface> navigationSurfaces(bool dark) {
    const auto& nav = explorerNavTokens(dark);
    return {{QStringLiteral("nav"), nav.paneBackground}, {QStringLiteral("nav hover"), nav.hover},
            {QStringLiteral("nav selected (focus)"), nav.selectedFocus},
            {QStringLiteral("nav selected (blur)"), nav.selectedBlur}};
}

QList<Surface> actionSurfaces(bool dark) {
    const auto& chrome = ExplorerTokens::chrome(dark);
    // Retain the project's documented colour envelope; add current chrome paints.
    QList<Surface> result;
    for(const char* bg : dark ? std::array{"#202020", "#272727", "#2b2b2b", "#323232"}
                              : std::array{"#ffffff", "#f9f9f9", "#f3f3f3", "#e6e6e6"})
        result.append({QStringLiteral("documented"), QColor(QLatin1String(bg))});
    for(const auto& [name, bg] : {std::pair{"address", chrome.rowBg}, {"address hover", chrome.navHover},
                                  {"address pressed", chrome.navPressed}, {"commands", chrome.commandBg},
                                  {"commands hover", chrome.cmdHover}, {"commands pressed", chrome.cmdPressed}, {"menu", chrome.menuBg}, {"menu hover", chrome.menuHover}})
        result.append({QString::fromLatin1(name), QColor(QLatin1String(bg))});
    return result;
}

QImage composite(const QImage& icon, QColor background) {
    QImage pixels(icon.size(), QImage::Format_RGB32);
    pixels.fill(background);
    QPainter painter(&pixels);
    painter.drawImage(0, 0, icon);
    return pixels;
}

QList<Surface> itemSurfaces(bool dark) {
    const auto t = explorerContentTokens(dark);
    return {{QStringLiteral("page"), t.background}, {QStringLiteral("page hover"), t.hover},
            {QStringLiteral("page selected (focus)"), t.selectedActive},
            {QStringLiteral("page selected+hover"), t.selectedHover},
            {QStringLiteral("page selected (blur)"), t.selectedInactive}};
}

bool navAction(const QString& name) {
    return QStringList{QStringLiteral("chevron-right"), QStringLiteral("chevron-down"),
                       QStringLiteral("expand"), QStringLiteral("tree-expand"), QStringLiteral("collapse"),
                       QStringLiteral("pin"), QStringLiteral("pin-nav")}.contains(name);
}

// An opaque dot (or a patch of antialiasing) does not make a glyph legible. Require a
// visible feature covering half the long dimension of the glyph. Disconnected
// designs (lists, ellipses and grid cells) can use distributed pixels: in coloured
// art an isolated pixel never counts. A text sheet needs one connected silhouette
// on both axes; an individual line or a fold is not the page.
struct RasterContrast {
    const QRect visible;
    const int minPixels;
    const bool bothAxes;
    const bool colored;

    bool readable(const QImage& pixels, QColor bg, double ratio) const {
        const int w = pixels.width(), h = pixels.height();
        QList<bool> remaining(w * h, false);
        for(int y = 0; y < h; ++y) for(int x = 0; x < w; ++x)
            remaining[y * w + x] = contrast(pixels.pixel(x, y), bg.rgb()) >= ratio;
        QRect supported;
        qsizetype count = 0;
        for(int i = 0; i < remaining.size(); ++i) {
            if(!remaining[i]) continue;
            QList<int> component{i};
            QRect bounds;
            remaining[i] = false;
            for(qsizetype j = 0; j < component.size(); ++j) {
                const int at = component[j], x = at % w, y = at / w;
                bounds |= QRect(x, y, 1, 1);
                for(int yy = qMax(0, y - 1); yy <= qMin(h - 1, y + 1); ++yy)
                    for(int xx = qMax(0, x - 1); xx <= qMin(w - 1, x + 1); ++xx) {
                        const int next = yy * w + xx;
                        if(!remaining[next]) continue;
                        remaining[next] = false;
                        component.append(next);
                    }
            }
            if(bothAxes && component.size() >= minPixels && 2 * bounds.width() >= visible.width() && 2 * bounds.height() >= visible.height())
                return true;
            if(!bothAxes && (!colored || component.size() >= 2)) {
                supported |= bounds;
                count += component.size();
            }
        }
        return !bothAxes && count >= minPixels && 2 * qMax(supported.width(), supported.height()) >= qMax(visible.width(), visible.height());
    }

    double measure(const QImage& pixels, QColor bg) const {
        double lo = 1.0, hi = 21.0;
        for(int i = 0; i < 14; ++i) {
            const double mid = (lo + hi) / 2;
            if(readable(pixels, bg, mid)) lo = mid; else hi = mid;
        }
        return lo;
    }
};

QRect visibleBounds(const QImage& icon) {
    QRect bounds;
    for(int y = 0; y < icon.height(); ++y) for(int x = 0; x < icon.width(); ++x)
        if(qAlpha(icon.pixel(x, y)) >= 32) bounds |= QRect(x, y, 1, 1);
    return bounds;
}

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
        QCOMPARE(render(folder, 48), renderFile(QStringLiteral(":/icons/win11-clean/48x48/places/folder.svg"), 48));   // one whole pixel row of lip (QtSvg draws the 4 unit lip as a sub-pixel line)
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
        QCOMPARE(palette.value(QStringLiteral("min_contrast")).toDouble(), kMinimumContrast);
        int mono = 0;
        QStringList belowMinimum;
        for(bool dark : {false, true}) {
            setScheme(dark);
            const QString scheme = dark ? QStringLiteral("dark") : QStringLiteral("light");
            for(const Entry& e : cleanEntries()) {
                if(!e.drawn || e.colored) continue;
                ++mono;
                const auto overrides = palette.value(QStringLiteral("overrides")).toObject();
                QString want = overrides.value(e.name).toObject().value(scheme).toString();
                if(want.isEmpty()) want = dark ? e.fillDark : e.fillLight;
                if(want.isEmpty()) want = palette.value(QStringLiteral("categories")).toObject().value(e.category).toObject().value(scheme).toString();
                QVERIFY2(!want.isEmpty(), qPrintable(e.name));
                for(int size : {16, 48}) {
                    const QColor got = QColor::fromRgb(inkColour(render(ExplorerIcons::icon(e.name), size))), expect(want);
                    QVERIFY2(qAbs(got.red() - expect.red()) <= 2 && qAbs(got.green() - expect.green()) <= 2 && qAbs(got.blue() - expect.blue()) <= 2,
                             qPrintable(QStringLiteral("%1 %2 %3px: ink %4, palette %5").arg(e.name, scheme).arg(size).arg(got.name(), expect.name())));
                    auto surfaces = actionSurfaces(dark);
                    if(navAction(e.name)) surfaces += navigationSurfaces(dark);
                    for(const auto& [surface, bg] : surfaces) {
                        const double ratio = contrast(got.rgb(), bg.rgb());
                        if(ratio < kMinimumContrast)
                            belowMinimum << QStringLiteral("%1 %2 %3px %4 %5: %6").arg(e.name, scheme).arg(size).arg(surface, bg.name()).arg(ratio, 0, 'f', 3);
                    }
                }
            }
        }
        QVERIFY(mono > 5);
        QVERIFY2(belowMinimum.isEmpty(), qPrintable(belowMinimum.join(QStringLiteral("\n"))));
    }

    void cleanArtworkKeepsAReadableShapeOnItsSurfaces() {
        QStringList failures;
        const bool report = qEnvironmentVariableIsSet("CLEAN_CONTRAST_REPORT");
        for(bool dark : {false, true}) {
            setScheme(dark);
            const char* scheme = dark ? "dark" : "light";
            for(const Entry& e : cleanEntries()) {
                if(!e.drawn) continue;
                const bool place = e.context == QLatin1String("places") || e.category == QLatin1String("place") || e.category == QLatin1String("folder");
                const bool item = place || e.context == QLatin1String("mimetypes");
                const bool text = e.name == QLatin1String("text-document");
                QList<Surface> surfaces = item ? itemSurfaces(dark) : actionSurfaces(dark);
                if(place || navAction(e.name)) surfaces += navigationSurfaces(dark);
                if(place && e.context == QLatin1String("actions")) surfaces += actionSurfaces(dark);
                QList<int> sizes = item ? QList<int>{16, 32, 48} : QList<int>{16, 18, 20, 48};
                for(int size : e.sizes) if(!sizes.contains(size)) sizes << size;
                const QIcon icon = ExplorerIcons::icon(e.name);
                for(int size : sizes) {
                    const QImage img = render(icon, size);
                    const QRect bounds = visibleBounds(img);
                    QVERIFY2(!bounds.isEmpty(), qPrintable(e.name));
                    const RasterContrast rule{bounds, e.colored ? 4 : 3, text, e.colored};
                    QSet<QRgb> tested;
                    for(const auto& [surface, bg] : surfaces) {
                        if(tested.contains(bg.rgb())) continue;
                        tested.insert(bg.rgb());
                        const QImage pixels = composite(img, bg);
                        const bool readable = rule.readable(pixels, bg, kMinimumContrast);
                        if(!readable || report) {
                            const QString row = QStringLiteral("%1,%2,%3,%4,%5,%6").arg(e.name, QString::fromLatin1(scheme)).arg(size)
                                .arg(surface, bg.name()).arg(rule.measure(pixels, bg), 0, 'f', 3);
                            if(report) qInfo().noquote() << "CONTRAST" << row;
                            if(!readable) failures << row;
                        }
                    }
                }
            }
        }
        QVERIFY2(failures.isEmpty(), qPrintable(failures.join(QStringLiteral("\n"))));
    }

    void textDocumentKeepsMultipleInkLinesAtHintedSizes() {
        for(bool dark : {false, true}) {
            setScheme(dark);
            const auto mime = Fm::MimeType::fromName("text/plain");
            QVERIFY(mime && mime->icon());
            for(int size : {16, 32}) {
                const QImage paper = render(mime->icon()->qicon(), size);
                QCOMPARE(paper, render(ExplorerIcons::icon(QStringLiteral("text-document")), size));
                const int blank = size == 16 ? 3 : 5;
                int lines = 0;
                bool previous = false;
                // Compare the central horizontal text stems to blank paper on the
                // same scanline, not to the desktop or to the contrasting outline.
                for(int y = size / 4; y < size - 3; ++y) {
                    const QRgb face = paper.pixel(blank, y);
                    int run = 0;
                    bool stem = false;
                    for(int x = size / 3; x < size * 5 / 8; ++x) {
                        const QRgb ink = paper.pixel(x, y);
                        run = qAlpha(ink) == 255 && contrast(ink, face) >= kMinimumContrast ? run + 1 : 0;
                        stem |= run >= 3;
                    }
                    if(stem && !previous) ++lines;
                    previous = stem;
                }
                QVERIFY2(lines >= 2, qPrintable(QStringLiteral("text/plain %1 %2px: %3 distinct lines at 3:1")
                                        .arg(dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(size).arg(lines)));
            }
        }
    }

    void folderOptionsIllustrationsAreReadableOnTheRealLightPane() {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        QStringList failures;
        for(bool dark : {false, true}) {
            setScheme(dark);
            g_app->setCleanIconSet(true);
            MainWindow window(Fm::FilePath::fromLocalPath(root.path().toUtf8().constData()));
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            auto* more = window.findChild<QToolButton*>(QStringLiteral("explorerMore"));
            QVERIFY(more && more->menu());
            QAction* options = nullptr;
            for(auto* action : more->menu()->actions())
                if(action->text() == QStringLiteral("Opções")) options = action;
            QVERIFY(options && options->isEnabled());
            options->trigger();
            auto* dialog = window.findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
            QVERIFY(dialog && QTest::qWaitForWindowExposed(dialog));
            const auto shot = dialog->grab().toImage();
            QSet<QString> seen;
            for(auto* glyph : dialog->findChildren<QLabel*>(QStringLiteral("folderOptionsGlyph"))) {
                if(!glyph->isVisible()) continue;
                const QString name = glyph->property("iconName").toString();
                seen.insert(name);
                QCOMPARE(glyph->pixmap().size(), QSize(27, 27));
                const QImage art = glyph->pixmap().toImage().convertToFormat(QImage::Format_ARGB32);
                // The pane is always light: the illustration is the LIGHT-scheme artwork under both schemes (never the dark art)
                const QString lightFile = ExplorerIcons::resourcePath(name, false, 32);
                QVERIFY2(lightFile.contains(QStringLiteral("win11-clean/")) || lightFile.contains(QStringLiteral("win11-fluent/")), qPrintable(lightFile));
                QCOMPARE(art, renderFile(lightFile, 27));
                const QRect region(glyph->mapTo(dialog, QPoint()), glyph->size());
                const QImage pixels = shot.copy(region);
                const QColor bg(QStringLiteral("#f7f7f7"));
                QCOMPARE(pixels.pixelColor(0, 0), bg);
                const RasterContrast rule{visibleBounds(art), 4, name == QLatin1String("text-document"), true};
                const bool readable = rule.readable(pixels, bg, kMinimumContrast);
                const bool report = qEnvironmentVariableIsSet("CLEAN_CONTRAST_REPORT");
                if(!readable || report) {
                    const QString row = QStringLiteral("%1,%2,27,Options,%3,%4").arg(name, dark ? QStringLiteral("dark") : QStringLiteral("light"), bg.name())
                        .arg(rule.measure(pixels, bg), 0, 'f', 3);
                    if(report) qInfo().noquote() << "CONTRAST" << row;
                    if(!readable) failures << row;
                }
            }
            QCOMPARE(seen, (QSet<QString>{QStringLiteral("folder"), QStringLiteral("text-document"), QStringLiteral("documents")}));
            dialog->close();
        }
        QVERIFY2(failures.isEmpty(), qPrintable(failures.join(QStringLiteral("\n"))));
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
