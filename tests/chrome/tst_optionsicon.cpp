// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 21: the gear of the "Opções" item of the "···" menu against the Windows 11 one measured in the VM
// (.state/p8/w19-ref/3-botao-mais/{dark,light}/: 16x16 ink box at (515,328) of 03-more-menu-folder-nosel / 83-more-menu-folder).
// Windows draws the Segoe Fluent "Settings" glyph: a plain 8-tooth gear OUTLINE (1 px stroke, ink box 16x16, no outer circle)
// and an accent ring (6x6 px, 20 px of ink) in the middle. Fluent (the app's own painter) and the Windows theme's redrawn art
// (icons/clean/svg/settings*.svg, read straight from the compiled resource tree) must both draw it.
#include "application.h"
#include "mainwindow.h"
#include "explorerchrome.h"
#include "exploreranimation.h"
#include "explorertokens.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QDir>
#include <QIcon>
#include <QImage>
#include <QMenu>
#include <QTemporaryDir>
#include <QToolButton>
#include <cmath>
#include <csignal>

using namespace Qt::StringLiterals;

namespace {
// The measured ink (alpha x 9) of the gear in the 16x16 box, mean of the dark and the light capture, ring zone blank (r < 4.6 px).
const char* const kMeasured[16] = {
    "0000006996000000", "0000028107200000", "0022046005501300", "0488782001878750",
    "1810100000010181", "4600000000000064", "1850000000000581", "0080000000000810",
    "0080000000000800", "0760000000000571", "4600000000000064", "1810100000010181",
    "0578881001888750", "0032045005502300", "0000027117200000", "0000007996000000"};
constexpr double kMeasuredCoverage = 53.1;   // sum of the alpha over r > 4.6 px
constexpr int kMeasuredRingPixels = 20;      // accent pixels (both captures)

QPalette paletteFor(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
double luminance(const QColor& c) {
    auto lin = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * lin(c.redF()) + 0.7152 * lin(c.greenF()) + 0.0722 * lin(c.blueF());
}
double contrast(const QColor& a, const QColor& b) {
    const double x = luminance(a), y = luminance(b);
    return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05);
}

// What a gear image says about itself. Coordinates are LOGICAL pixels of the 16-unit box (centre 8,8); `dpr` device pixels per unit.
struct Gear {
    QImage image;
    double dpr = 1;
    double cx() const { return 8.0; }
    static bool isAccent(const QColor& c) { return c.alpha() > 0 && (qMax(c.red(), qMax(c.green(), c.blue())) - qMin(c.red(), qMin(c.green(), c.blue()))) > 40; }
    double radiusOf(int x, int y) const { return std::hypot((x + 0.5) / dpr - 8.0, (y + 0.5) / dpr - 8.0); }
    double alphaAt(int x, int y) const { return qAlpha(image.pixel(x, y)) / 255.0; }
    // alpha of the neutral (ink) pixels outside the accent ring zone
    double inkAlpha(int x, int y) const {
        const QColor c = image.pixelColor(x, y);
        return (isAccent(c) || radiusOf(x, y) <= 4.6) ? 0.0 : c.alphaF();
    }
    double coverage() const {   // in units of 1x pixels
        double sum = 0;
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) sum += inkAlpha(x, y);
        return sum / (dpr * dpr);
    }
    QRectF inkBox() const {   // logical bounding box of the ink (alpha >= 0.15)
        int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x)
            if(inkAlpha(x, y) >= 0.15) { x0 = qMin(x0, x); y0 = qMin(y0, y); x1 = qMax(x1, x); y1 = qMax(y1, y); }
        if(x1 < 0) return {};
        return QRectF(x0 / dpr, y0 / dpr, (x1 + 1 - x0) / dpr, (y1 + 1 - y0) / dpr);
    }
    int ringPixels() const {   // accent pixels, in 1x pixels
        int n = 0;
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) n += isAccent(image.pixelColor(x, y)) && image.pixelColor(x, y).alpha() >= 26;
        return qRound(n / (dpr * dpr));
    }
    QPointF ringCentre() const {
        double sx = 0, sy = 0, n = 0;
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x)
            if(isAccent(image.pixelColor(x, y)) && image.pixelColor(x, y).alpha() >= 26) { sx += x + 0.5; sy += y + 0.5; ++n; }
        return n ? QPointF(sx / n / dpr, sy / n / dpr) : QPointF();
    }
    double maxRadius() const {
        double r = 0;
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) if(inkAlpha(x, y) >= 0.15) r = qMax(r, radiusOf(x, y));
        return r;
    }
    // Strongest ink in the annulus the outline lives in: a pixel of the outline is a pixel with alpha > 0.15 there.
    double inkOutside(double rMin) const {
        double worst = 0;
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) if(radiusOf(x, y) >= rMin) worst = qMax(worst, inkAlpha(x, y));
        return worst;
    }
    double inkInside(double rMin, double rMax) const {   // mean alpha in an annulus (the gear is an outline: its body is hollow)
        double sum = 0, n = 0;
        for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) {
            const double r = radiusOf(x, y);
            if(r >= rMin && r <= rMax) { sum += inkAlpha(x, y); ++n; }
        }
        return n ? sum / n : 0;
    }
    // Teeth = bumps of the outer extent of the ink: for each of 360 directions the farthest ink (alpha >= 0.25) from the centre, smoothed over +-4 degrees;
    // a tooth is a run above the middle of that profile. A circle has no bumps (flat profile: 0), a 16-point star has 16.
    int teeth() const {
        constexpr int N = 360;
        QList<double> reach(N, 0.0);
        for(int i = 0; i < N; ++i) {
            const double a = i * M_PI / 180.0;
            for(double r = 8.9; r >= 4.6; r -= 0.05) {
                const int x = int((8.0 + r * std::cos(a)) * dpr), y = int((8.0 - r * std::sin(a)) * dpr);
                if(x < 0 || y < 0 || x >= image.width() || y >= image.height()) continue;
                if(inkAlpha(x, y) >= 0.25) { reach[i] = r; break; }
            }
        }
        QList<double> smooth(N, 0.0);
        for(int i = 0; i < N; ++i) { double s = 0; for(int k = -4; k <= 4; ++k) s += reach[(i + k + N) % N]; smooth[i] = s / 9; }
        const double lo = *std::min_element(smooth.begin(), smooth.end()), hi = *std::max_element(smooth.begin(), smooth.end());
        if(hi - lo < 0.8) return 0;   // no relief: a circle
        const double mid = (lo + hi) / 2;
        int runs = 0;
        for(int i = 0; i < N; ++i) runs += smooth[i] > mid && !(smooth[(i + N - 1) % N] > mid);
        return runs;
    }
    // 3x3 blurred 1x map correlation with the measured gear (only meaningful at dpr 1)
    double correlationWithMeasured() const {
        auto blur = [](const QVector<double>& m) {
            QVector<double> o(256);
            for(int y = 0; y < 16; ++y) for(int x = 0; x < 16; ++x) {
                double s = 0, w = 0;
                for(int dy = -1; dy <= 1; ++dy) for(int dx = -1; dx <= 1; ++dx) {
                    const int xx = x + dx, yy = y + dy;
                    if(xx < 0 || yy < 0 || xx > 15 || yy > 15) continue;
                    const double k = (dx ? 1 : 2) * (dy ? 1 : 2);
                    s += k * m[yy * 16 + xx]; w += k;
                }
                o[y * 16 + x] = s / w;
            }
            return o;
        };
        QVector<double> mine(256), ref(256);
        for(int y = 0; y < 16; ++y) for(int x = 0; x < 16; ++x) { mine[y * 16 + x] = inkAlpha(x, y); ref[y * 16 + x] = (kMeasured[y][x] - '0') / 9.0; }
        mine = blur(mine); ref = blur(ref);
        double mm = 0, mr = 0;
        for(int i = 0; i < 256; ++i) { mm += mine[i]; mr += ref[i]; }
        mm /= 256; mr /= 256;
        double sxy = 0, sxx = 0, syy = 0;
        for(int i = 0; i < 256; ++i) { sxy += (mine[i] - mm) * (ref[i] - mr); sxx += (mine[i] - mm) * (mine[i] - mm); syy += (ref[i] - mr) * (ref[i] - mr); }
        return sxx > 0 && syy > 0 ? sxy / std::sqrt(sxx * syy) : 0;
    }
};

Gear gearOf(const QIcon& icon, double dpr, QIcon::Mode mode = QIcon::Normal) {
    Gear g;
    g.dpr = dpr;
    g.image = icon.pixmap(QSize(16, 16), dpr, mode).toImage().convertToFormat(QImage::Format_ARGB32);
    return g;
}
Gear gearOfSvg(const QString& file, double dpr) {
    Gear g;
    g.dpr = dpr;
    const int side = qRound(16 * dpr);
    g.image = QIcon(file).pixmap(QSize(side, side)).toImage().convertToFormat(QImage::Format_ARGB32);
    return g;
}
QString redrawnFile(bool dark) {
    return QStringLiteral(":/icons/") + (dark ? QStringLiteral("win11-redrawn-dark") : QStringLiteral("win11-redrawn")) + QStringLiteral("/scalable/actions/settings.svg");
}
}   // namespace

class OptionsIconTest : public QObject {
    Q_OBJECT
    QTemporaryDir folder_;
    QString shots_ = qEnvironmentVariable("OPTIONS_ICON_SHOTS");
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    WinPtr open() {
        QDir(folder_.path()).mkdir(u"Documentos"_s);
        WinPtr w(new PCManFM::MainWindow(Fm::FilePath::fromLocalPath(folder_.path().toUtf8().constData())));
        w->resize(1104, 642); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(200);
        return w;
    }
    QIcon optionsIcon(PCManFM::MainWindow* w) {
        auto* more = w->findChild<QToolButton*>(u"explorerMore"_s);
        if(!more || !more->menu()) return {};
        for(QAction* a : more->menu()->actions()) if(a->text() == u"Opções"_s) return a->icon();
        return {};
    }
    void save(const Gear& g, const QString& name) {
        if(shots_.isEmpty()) return;
        QDir().mkpath(shots_);
        g.image.save(shots_ + u'/' + name + u".png"_s);
    }
    // The checks shared by the two layers.
    void checkAgainstWindows(const Gear& g, const QString& where, bool atOneX) {
        const QRectF box = g.inkBox();
        QVERIFY2(box.width() >= 15.0 && box.width() <= 16.3 && box.height() >= 15.0 && box.height() <= 16.3, qPrintable(where + u" bbox %1x%2 (Windows: 16x16)"_s.arg(box.width()).arg(box.height())));
        QVERIFY2(qAbs(box.center().x() - 8.0) <= 0.5 && qAbs(box.center().y() - 8.0) <= 0.5, qPrintable(where + u" centre"_s));
        // The VM bitmap is hinted: at 1x its thin stroke keeps 53 px of ink; the vector gear (1 unit stroke) keeps the same at 1x and, geometrically, ~20 % more
        // at higher ratios (the stroke of Windows grows with the scale too).
        const double cov = g.coverage();
        QVERIFY2(cov >= kMeasuredCoverage * (atOneX ? 0.8 : 0.9) && cov <= kMeasuredCoverage * (atOneX ? 1.25 : 1.45), qPrintable(where + u" coverage %1 (Windows %2)"_s.arg(cov).arg(kMeasuredCoverage)));
        // plain gear: no circle around it. Nothing beyond the tooth tips (the box corners are the only place beyond r = 8), the body between ring and roots is hollow
        QVERIFY2(g.inkOutside(8.55) < 0.06, qPrintable(where + u" ink outside the tooth tips: %1"_s.arg(g.inkOutside(8.55))));
        QVERIFY2(g.maxRadius() <= 8.5 && g.maxRadius() >= 7.7, qPrintable(where + u" tooth tips at r=%1 (Windows 8.3)"_s.arg(g.maxRadius())));
        QVERIFY2(g.inkInside(3.9, 4.9) < 0.12, qPrintable(where + u" body not hollow: %1"_s.arg(g.inkInside(3.9, 4.9))));
        if(g.dpr >= 2.0) QVERIFY2(g.teeth() == 8,   // the 16 px raster is too coarse for a radial test (its tips are checked by the box, radius and correlation)
                                   qPrintable(where + u" teeth %1 (Windows: 8)"_s.arg(g.teeth())));
        const int ring = g.ringPixels();
        QVERIFY2(ring >= kMeasuredRingPixels - 6 && ring <= kMeasuredRingPixels + 14, qPrintable(where + u" ring pixels %1 (Windows %2)"_s.arg(ring).arg(kMeasuredRingPixels)));
        QVERIFY2(qAbs(g.ringCentre().x() - 8.0) <= 0.3 && qAbs(g.ringCentre().y() - 8.0) <= 0.3, qPrintable(where + u" ring centre"_s));
        if(atOneX) {
            const double corr = g.correlationWithMeasured();
            QVERIFY2(corr >= 0.75, qPrintable(where + u" correlation with the measured pixels %1"_s.arg(corr)));
        }
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY(folder_.isValid()); }

    // Fluent (the default theme): the app's own painter behind the Opções row of the "···" menu, light and dark, 1x / 1.5x / 2x.
    void fluentOptionsGearIsTheMeasuredWindowsOne() {
        auto w = open();
        for(const bool dark : {false, true}) {
            QApplication::setPalette(paletteFor(dark));
            QVERIFY(PCManFM::ExplorerAnimation::darkMode() == dark);
            const QIcon icon = optionsIcon(w.get());
            QVERIFY(!icon.isNull());
            for(const double dpr : {1.0, 1.5, 2.0, 4.0}) {
                const QString where = u"fluent %1 dpr %2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr);
                const Gear g = gearOf(icon, dpr);
                QCOMPARE(g.image.size(), QSize(qRound(16 * dpr), qRound(16 * dpr)));
                save(g, u"fluent-%1-%2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr));
                checkAgainstWindows(g, where, dpr == 1.0);
            }
        }
        QApplication::setPalette(paletteFor(false));
    }
    // 3:1 of the ink and of the ring against the menu fill of the scheme (dark #2c2c2c, light #f9f9f9) and Disabled keeps the shape.
    void fluentOptionsGearHasContrast() {
        auto w = open();
        for(const bool dark : {false, true}) {
            QApplication::setPalette(paletteFor(dark));
            const QColor menuFill = dark ? QColor(0x2c, 0x2c, 0x2c) : QColor(0xf9, 0xf9, 0xf9);
            const Gear g = gearOf(optionsIcon(w.get()), 4.0);
            double bestInk = 0, bestRing = 0;
            for(int y = 0; y < g.image.height(); ++y) for(int x = 0; x < g.image.width(); ++x) {
                const QColor c = g.image.pixelColor(x, y);
                if(c.alpha() < 250) continue;
                const double k = contrast(c, menuFill);
                if(Gear::isAccent(c)) bestRing = qMax(bestRing, k); else if(g.radiusOf(x, y) > 4.6) bestInk = qMax(bestInk, k);
            }
            QVERIFY2(bestInk >= 3.0, qPrintable(u"ink contrast %1 (%2)"_s.arg(bestInk).arg(dark)));
            QVERIFY2(bestRing >= 3.0, qPrintable(u"ring contrast %1 (%2)"_s.arg(bestRing).arg(dark)));
        }
        QApplication::setPalette(paletteFor(false));
    }
    // Windows theme, layer 2 (no Hayden file is a Segoe Fluent glyph: its settings.ico is a coloured application icon): the redrawn SVG of the resource tree.
    void redrawnOptionsGearIsTheMeasuredWindowsOne() {
        for(const bool dark : {false, true}) for(const double dpr : {1.0, 1.5, 2.0, 4.0}) {
            const Gear g = gearOfSvg(redrawnFile(dark), dpr);
            QVERIFY2(!g.image.isNull() && g.coverage() > 1, qPrintable(redrawnFile(dark)));
            const QString where = u"redrawn %1 dpr %2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr);
            save(g, u"redrawn-%1-%2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(dpr));
            checkAgainstWindows(g, where, dpr == 1.0);
        }
    }
    // The same glyph in both layers: a theme switch must not make the item jump.
    void bothLayersDrawTheSameGear() {
        auto w = open();
        for(const bool dark : {false, true}) {
            QApplication::setPalette(paletteFor(dark));
            for(const double dpr : {1.0, 2.0}) {
                const Gear f = gearOf(optionsIcon(w.get()), dpr), r = gearOfSvg(redrawnFile(dark), dpr);
                QVERIFY2(qAbs(f.coverage() - r.coverage()) <= 0.15 * r.coverage(), qPrintable(u"coverage %1 vs %2"_s.arg(f.coverage()).arg(r.coverage())));
                QVERIFY2(qAbs(f.maxRadius() - r.maxRadius()) <= 0.35, qPrintable(u"radius %1 vs %2"_s.arg(f.maxRadius()).arg(r.maxRadius())));
                QCOMPARE(f.ringPixels() / 4, r.ringPixels() / 4);
            }
        }
        QApplication::setPalette(paletteFor(false));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(u"options-icon-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    OptionsIconTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_optionsicon.moc"
