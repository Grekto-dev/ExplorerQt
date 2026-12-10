// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Rounded corners of the REAL main window: pixels of the four corners (transparent / outside the arc, 1 px border inside), radius per DPR,
// shadow margin and visible frame, maximized = square, the opaque-mask fallback, light/dark, and the user's switch back to square corners.
// DPR comes from QT_SCALE_FACTOR (CTest runs 1, 1.5 and 2). The window's own chrome mode is forced with EXPLORER_WINDOW_CHROME /
// EXPLORER_WINDOW_SHADOW (what the real display decides on X11 is covered by tests/run_main_window_x11.sh).
#include "application.h"
#include "mainwindow.h"
#include "settings.h"
#include "exploreranimation.h"
#include "explorertokens.h"
#include "explorerwindowshape.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QDir>
#include <QElapsedTimer>
#include <QResizeEvent>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QScreen>
#include <QTemporaryDir>
#include <QWindow>
#include <QtTest>
#include <cmath>
#include <memory>

using namespace PCManFM;
using ExplorerWindowShape::kRadius;
using ExplorerWindowShape::kShadowMargin;

namespace {
QPalette darkPalette() {
    QPalette d;
    d.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); d.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
    d.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); d.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
    return d;
}
QPalette lightPalette() {
    QPalette l; l.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0)); l.setColor(QPalette::WindowText, Qt::black);
    l.setColor(QPalette::Base, Qt::white); l.setColor(QPalette::Text, Qt::black);
    return l;
}
qreal dprNow() { return qEnvironmentVariable("QT_SCALE_FACTOR", QStringLiteral("1")).toDouble(); }

// Scoped environment + profile setting for one window.
struct Chrome {
    QByteArray oldChrome, oldShadow;
    bool hadChrome, hadShadow;
    Chrome(const char* mode, const char* shadow, bool rounded = true) {
        hadChrome = qEnvironmentVariableIsSet("EXPLORER_WINDOW_CHROME"); oldChrome = qgetenv("EXPLORER_WINDOW_CHROME");
        hadShadow = qEnvironmentVariableIsSet("EXPLORER_WINDOW_SHADOW"); oldShadow = qgetenv("EXPLORER_WINDOW_SHADOW");
        if(mode) qputenv("EXPLORER_WINDOW_CHROME", mode); else qunsetenv("EXPLORER_WINDOW_CHROME");
        if(shadow) qputenv("EXPLORER_WINDOW_SHADOW", shadow); else qunsetenv("EXPLORER_WINDOW_SHADOW");
        static_cast<Application*>(qApp)->settings().setRoundedWindowCorners(rounded);
    }
    ~Chrome() {
        if(hadChrome) qputenv("EXPLORER_WINDOW_CHROME", oldChrome); else qunsetenv("EXPLORER_WINDOW_CHROME");
        if(hadShadow) qputenv("EXPLORER_WINDOW_SHADOW", oldShadow); else qunsetenv("EXPLORER_WINDOW_SHADOW");
        static_cast<Application*>(qApp)->settings().setRoundedWindowCorners(true);
    }
};

// Leading pixels of the scanline starting at (x0,y0) going (dx,dy) whose alpha is below `limit`.
int leadingRun(const QImage& im, int x0, int y0, int dx, int dy, int limit, int maxSteps) {
    int n = 0;
    while(n < maxSteps) {
        const int x = x0 + dx * n, y = y0 + dy * n;
        if(x < 0 || y < 0 || x >= im.width() || y >= im.height() || qAlpha(im.pixel(x, y)) >= limit) break;
        ++n;
    }
    return n;
}
int colorDistance(QRgb a, QRgb b) { return qAbs(qRed(a) - qRed(b)) + qAbs(qGreen(a) - qGreen(b)) + qAbs(qBlue(a) - qBlue(b)); }
QRgb tokenRgb(const char* hex) { return QColor(QLatin1String(hex)).rgb(); }

// The per-pixel shadow of before w28 (copied verbatim from explorerwindowshape.cpp at 599cb8a6): the oracle of the row/column version.
QImage referenceShadow(const QSize& logical, qreal dpr, int margin, int radius) {
    constexpr qreal kShadowAlpha = 0.45, kShadowTau = 7.0, kShadowOffset = 4.0;
    const QSize px(qRound(logical.width() * dpr), qRound(logical.height() * dpr));
    QImage img(px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    img.setDevicePixelRatio(dpr);
    if(margin <= 0) return img;
    const qreal m = margin * dpr, r = radius * dpr, off = kShadowOffset * dpr;
    const qreal x0 = m, y0 = m, x1 = px.width() - m, y1 = px.height() - m;
    const qreal cx = (x0 + x1) / 2, cy = (y0 + y1) / 2 + off, hx = (x1 - x0) / 2, hy = (y1 - y0) / 2;
    const qreal tail = kShadowAlpha * std::exp(-margin / kShadowTau);
    const qreal corner = r + 2;
    for(int y = 0; y < px.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
        const bool rowInside = y >= y0 + corner && y < y1 - corner;
        for(int x = 0; x < px.width(); ++x) {
            if(rowInside && x >= x0 + corner && x < x1 - corner) { x = int(std::ceil(x1 - corner)) - 1; continue; }   // (ceil: the old floor() looped forever on a fractional edge; the pixels are the same)
            const bool inFrame = x >= x0 && x < x1 && y >= y0 && y < y1;
            if(inFrame && !((x < x0 + corner || x >= x1 - corner) && (y < y0 + corner || y >= y1 - corner))) continue;
            const qreal qx = std::fabs(x + 0.5 - cx) - (hx - r), qy = std::fabs(y + 0.5 - cy) - (hy - r);
            const qreal sd = std::hypot(std::max(qx, 0.0), std::max(qy, 0.0)) + std::min(std::max(qx, qy), 0.0) - r;
            const qreal a = std::clamp(kShadowAlpha * std::exp(-std::max(sd, 0.0) / dpr / kShadowTau) - tail, 0.0, kShadowAlpha);
            line[x] = qRgba(0, 0, 0, int(a * 255 + 0.5));
        }
    }
    return img;
}
}  // namespace

class WindowCornersTest : public QObject {
    Q_OBJECT
    using WinPtr = std::unique_ptr<MainWindow>;
    QTemporaryDir dir_;

    WinPtr open(const QPalette& pal = lightPalette()) {
        QApplication::setPalette(pal);
        WinPtr w(new MainWindow(Fm::FilePath::fromLocalPath(dir_.path().toUtf8().constData())));
        w->resize(ExplorerWindowShapeController::outerSize(w.get(), QSize(1104, 642)));
        w->show();
        QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(300);
        return w;
    }
    static QImage shotOf(QWidget* w) { return w->grab().toImage().convertToFormat(QImage::Format_ARGB32); }

    // Four corners of the visible frame (device px): row by row, the transparent run before the arc must match a circle of radius R.
    static void verifyCorners(const QImage& shot, int originDev, qreal dpr, const char* what, int cornerAlphaMax = 0, int outsideLimit = 128) {
        const int R = qRound(kRadius * dpr);
        const int frameW = shot.width() - 2 * originDev, frameH = shot.height() - 2 * originDev;
        struct C { int x, y, dx, dy; const char* n; };
        const C corners[] = {{originDev, originDev, 1, 1, "TL"}, {originDev + frameW - 1, originDev, -1, 1, "TR"},
                             {originDev, originDev + frameH - 1, 1, -1, "BL"}, {originDev + frameW - 1, originDev + frameH - 1, -1, -1, "BR"}};
        for(const C& c : corners) {
            QVERIFY2(qAlpha(shot.pixel(c.x, c.y)) <= cornerAlphaMax, qPrintable(QStringLiteral("%1 %2: the very corner pixel is see-through (alpha %3)").arg(QLatin1String(what), QLatin1String(c.n)).arg(qAlpha(shot.pixel(c.x, c.y)))));
            for(int row = 0; row < R; ++row) {
                const int run = leadingRun(shot, c.x, c.y + c.dy * row, c.dx, 0, outsideLimit, R + 2);
                const double expected = R - std::sqrt(double(R) * R - (R - row - 0.5) * (R - row - 0.5));   // pixel centres left of the arc
                QVERIFY2(qAbs(run - expected) <= 1.2, qPrintable(QStringLiteral("%1 %2 row %3 (R=%4 device px): transparent run %5, circle says %6")
                    .arg(QLatin1String(what), QLatin1String(c.n)).arg(row).arg(R).arg(run).arg(expected)));
            }
            // anti-aliased: the arc has partially covered pixels, not a staircase of 0/255 only
            bool partial = false;
            for(int i = 0; i < 2 * R && !partial; ++i) { const int a = qAlpha(shot.pixel(c.x + c.dx * i, c.y + c.dy * (i / 2))); partial = a > 0 && a < 255; }
            QVERIFY2(partial, qPrintable(QStringLiteral("%1 %2: the arc is anti-aliased").arg(QLatin1String(what), QLatin1String(c.n))));
        }
    }
    // One device-pixel border on the four straight edges (exact token colour), the next pixel in is not border, and along the diagonal the
    // first clearly visible pixel of the arc (alpha >= 96) is border-coloured.
    static void verifyBorder(const QImage& shot, int originDev, qreal dpr, bool dark) {
        const QRgb border = tokenRgb(ExplorerTokens::chrome(dark).windowBorder);
        const int R = qRound(kRadius * dpr);
        const int x0 = originDev, y0 = originDev, x1 = shot.width() - originDev - 1, y1 = shot.height() - originDev - 1;
        const int mx = shot.width() / 2, my = shot.height() / 2;
        // exact at whole DPRs; at 150 % the stroke is 2/3 of a logical pixel in float and the scan converter's 8-bit coverage leaves
        // #8194a2 for #7f93a1 on the bottom row (measured: 4 of 765), the same on both themes
        const int tolerance = dpr == std::floor(dpr) ? 0 : 4;
        for(const QPoint& p : {QPoint(mx, y0), QPoint(mx, y1), QPoint(x0, my), QPoint(x1, my)})
            QVERIFY2(colorDistance(shot.pixel(p), border) <= tolerance, qPrintable(QStringLiteral("border pixel at %1,%2: %3 vs %4").arg(p.x()).arg(p.y()).arg(QColor(shot.pixel(p)).name(), QColor(border).name())));
        // floor(DPR) device pixels wide (1 at 100 % and 150 %, 2 at 200 %), crisp: the first pixel past it is content, not border
        const int past = int(std::floor(dpr));
        QVERIFY2(colorDistance(shot.pixel(mx, y0 + past), border) > 12, "the border ring ends after floor(DPR) device pixels (top)");
        QVERIFY2(colorDistance(shot.pixel(x0 + past, my), border) > 12, "the border ring ends after floor(DPR) device pixels (left)");
        QVERIFY2(colorDistance(shot.pixel(x1 - past, my), border) > 12, "the border ring ends after floor(DPR) device pixels (right)");
        QVERIFY2(colorDistance(shot.pixel(mx, y1 - past), border) > 12, "the border ring ends after floor(DPR) device pixels (bottom)");
        for(int i = 1; i < past; ++i) QCOMPARE(colorDistance(shot.pixel(mx, y0 + i), border), 0);   // ...and solid across it
        // The ring follows the arc: scanning each row of the corner from the outside, the first clearly visible pixel (alpha >= 200) is ring; on at
        // least one row it is (nearly) the border colour (a 1 px ring on a diagonal is split between two pixels, so no single row is guaranteed).
        const QRgb inner = shot.pixel(x0 + R + 4, y0 + int(std::ceil(dpr)) + 2);   // the title strip right under the top border, past the arc
        int best = 1 << 20, bestRow = -1;
        for(int row = 0; row < R; ++row) {
            for(int i = 0; i < R + 3; ++i) {
                const QRgb p = shot.pixel(x0 + i, y0 + row);
                if(qAlpha(p) < 200) continue;
                if(colorDistance(p, border) < best) { best = colorDistance(p, border); bestRow = row; }
                break;
            }
        }
        QVERIFY2(bestRow >= 0, "no visible pixel on the arc of the corner");
        QVERIFY2(best * 100 <= colorDistance(border, inner) * 40, qPrintable(QStringLiteral("the arc's ring: nearest first-visible pixel to the border %1 is %2 away (row %3; content %4)")
            .arg(QColor(border).name()).arg(best).arg(bestRow).arg(QColor(inner).name())));
        return;
        QFAIL("no opaque pixel on the diagonal of the corner");
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY(dir_.isValid()); }
    void init() { static_cast<Application*>(qApp)->settings().setLastWindowMaximized(false); }   // an earlier window's state is remembered by the profile
    void cleanup() { QApplication::setPalette(lightPalette()); static_cast<Application*>(qApp)->settings().setLastWindowMaximized(false); QTest::qWait(20); }

    // ---- with a compositor (translucent window), no shadow margin: the window IS the frame
    void translucentCornersLightAndDark_data() { QTest::addColumn<bool>("dark"); QTest::newRow("claro") << false; QTest::newRow("escuro") << true; }
    void translucentCornersLightAndDark() {
        QFETCH(bool, dark);
        Chrome env("translucent", "0");
        auto w = open(dark ? darkPalette() : lightPalette());
        QVERIFY(w->testAttribute(Qt::WA_TranslucentBackground));
        auto* shape = ExplorerWindowShapeController::of(w.get());
        QVERIFY(shape);
        QCOMPARE(shape->chrome(), ExplorerWindowShape::Chrome::Translucent);
        QCOMPARE(shape->margin(), 0);
        const qreal dpr = w->devicePixelRatioF();
        QCOMPARE(dpr, dprNow());
        const QImage shot = shotOf(w.get());
        QCOMPARE(shot.size(), QSize(qRound(w->width() * dpr), qRound(w->height() * dpr)));
        verifyCorners(shot, 0, dpr, dark ? "escuro" : "claro");
        verifyBorder(shot, 0, dpr, dark);
        QCOMPARE(qAlpha(shot.pixel(shot.width() / 2, shot.height() / 2)), 255);
    }

    // ---- with the shadow margin: the visible frame is inset, the margin carries the shadow, the corner squares keep a shadow too
    void shadowMarginAndVisibleFrame() {
        Chrome env("translucent", "1");
        auto w = open();
        auto* shape = ExplorerWindowShapeController::of(w.get());
        QVERIFY(shape);
        const int m = kShadowMargin;
        QCOMPARE(shape->margin(), m);
        QCOMPARE(ExplorerWindowShapeController::visibleFrame(w.get()), QRect(m, m, w->width() - 2 * m, w->height() - 2 * m));
        QCOMPARE(ExplorerWindowShapeController::visibleSize(w.get()), QSize(1104, 642));
        // (what the tab drag uses to decide that a tab left the window: the visible frame in global coordinates, not the shadow margin)
        QCOMPARE(ExplorerWindowShapeController::visibleFrameGlobal(w.get()), QRect(w->mapToGlobal(QPoint(m, m)), QSize(1104, 642)));
        QVERIFY(!ExplorerWindowShapeController::visibleFrameGlobal(w.get()).contains(w->mapToGlobal(QPoint(m / 2, w->height() / 2))));   // a point in the margin is outside
        QCOMPARE(w->contentsMargins().left(), m + 1);   // content inside margin + 1 px border
        QVERIFY(w->minimumWidth() >= 760 + 2 * m && w->minimumHeight() >= 420 + 2 * m);
        const qreal dpr = w->devicePixelRatioF();
        const QImage shot = shotOf(w.get());
        const int od = qRound(m * dpr);
        verifyCorners(shot, od, dpr, "com margem", 120, 200);   // the corner square carries the shadow: see-through enough, never the window
        verifyBorder(shot, od, dpr, false);
        auto alphaAt = [&](double lx, double ly) { return qAlpha(shot.pixel(qRound(lx * dpr), qRound(ly * dpr))); };
        const double midX = w->width() / 2.0, midY = w->height() / 2.0;
        QCOMPARE(alphaAt(0, 0), 0);                                  // outer corner of the margin: clear
        QCOMPARE(alphaAt(midX, 0), 0);
        const int left3 = alphaAt(m - 3, midY), left12 = alphaAt(m - 12, midY), left20 = alphaAt(m - 20, midY);
        QVERIFY2(left3 > 40 && left3 < 140, qPrintable(QStringLiteral("shadow 3 px from the edge: alpha %1").arg(left3)));
        QVERIFY2(left3 > left12 && left12 > left20 && left20 >= 0, qPrintable(QStringLiteral("fades outwards: %1 > %2 > %3").arg(left3).arg(left12).arg(left20)));
        const int top3 = alphaAt(midX, m - 3), bottom3 = alphaAt(midX, w->height() - m + 2);
        QVERIFY2(top3 < left3 && bottom3 > left3, qPrintable(QStringLiteral("the source sits a little low: top %1 < side %2 < bottom %3").arg(top3).arg(left3).arg(bottom3)));
        // the part of each corner square outside the arc still carries the shadow (no light notch at the corner)
        const int notch = alphaAt(m + 0.5, m + 0.5);
        QVERIFY2(notch > 40, qPrintable(QStringLiteral("corner square keeps the shadow: alpha %1").arg(notch)));
        QCOMPARE(alphaAt(midX, midY), 255);
    }

    // ---- maximized / full screen: square corners, no margin, border kept; coming back restores the rounded frame (no leftovers)
    void maximizedAndFullScreenAreSquare() {
        Chrome env("translucent", "1");
        auto w = open();
        auto* shape = ExplorerWindowShapeController::of(w.get());
        QCOMPARE(shape->margin(), kShadowMargin);
        QVERIFY(!shape->square());
        for(Qt::WindowState state : {Qt::WindowMaximized, Qt::WindowFullScreen}) {
            w->setWindowState(state);
            QTRY_VERIFY2(shape->square(), "square once maximized / full screen");
            QTRY_COMPARE(shape->margin(), 0);
            QCOMPARE(w->contentsMargins().left(), 1);
            QCOMPARE(w->minimumSize(), QSize(760, 420));
            QCOMPARE(ExplorerWindowShapeController::visibleFrame(w.get()), w->rect());
            QTest::qWait(100);
            const QImage shot = shotOf(w.get());
            const qreal dpr = w->devicePixelRatioF();
            const QRgb border = tokenRgb(ExplorerTokens::chrome(false).windowBorder);
            for(const QPoint& p : {QPoint(0, 0), QPoint(shot.width() - 1, 0), QPoint(0, shot.height() - 1), QPoint(shot.width() - 1, shot.height() - 1)})
                QVERIFY2(qAlpha(shot.pixel(p)) == 255 && colorDistance(shot.pixel(p), border) == 0, qPrintable(QStringLiteral("square corner at %1,%2 is the opaque border (dpr %3)").arg(p.x()).arg(p.y()).arg(dpr)));
            w->setWindowState(Qt::WindowNoState);
            QTRY_VERIFY(!shape->square());
            QCOMPARE(shape->margin(), kShadowMargin);
            QCOMPARE(w->contentsMargins().left(), kShadowMargin + 1);
        }
        // tiled (the window manager says so with _GTK_EDGE_CONSTRAINTS): same as maximized
        shape->setTiled(true);
        QVERIFY(shape->square());
        QCOMPARE(shape->margin(), 0);
        shape->setTiled(false);
        QVERIFY(!shape->square());
        QCOMPARE(shape->margin(), kShadowMargin);
    }

    // ---- the window size the user chose (and the one saved) is the VISIBLE one
    void sizeSettingIsTheVisibleSize() {
        Chrome env("translucent", "1");
        auto& settings = static_cast<Application*>(qApp)->settings();
        auto w = open();
        w->resize(ExplorerWindowShapeController::outerSize(w.get(), QSize(1000, 600)));
        QTest::qWait(50);
        QVERIFY(settings.rememberWindowSize());
        QCOMPARE(QSize(settings.windowWidth(), settings.windowHeight()), QSize(1000, 600));
        QCOMPARE(w->size(), QSize(1000 + 2 * kShadowMargin, 600 + 2 * kShadowMargin));
    }

    // ---- without a compositor: opaque window shaped by a region (never see-through, never black), jagged but not square
    void maskWithoutCompositor() {
        Chrome env("mask", nullptr);
        auto w = open();
        QVERIFY(!w->testAttribute(Qt::WA_TranslucentBackground));
        auto* shape = ExplorerWindowShapeController::of(w.get());
        QCOMPARE(shape->chrome(), ExplorerWindowShape::Chrome::Mask);
        QCOMPARE(shape->margin(), 0);
        const QRegion mask = w->mask();
        QVERIFY(!mask.isEmpty());
        const int W = w->width(), H = w->height();
        QVERIFY(!mask.contains(QPoint(0, 0)) && !mask.contains(QPoint(W - 1, 0)) && !mask.contains(QPoint(0, H - 1)) && !mask.contains(QPoint(W - 1, H - 1)));
        QVERIFY(!mask.contains(QPoint(1, 1)));
        QVERIFY(mask.contains(QPoint(kRadius, kRadius)) && mask.contains(QPoint(W / 2, 0)) && mask.contains(QPoint(0, H / 2)) && mask.contains(QPoint(W - 1, H / 2)));
        QCOMPARE(mask.boundingRect(), QRect(QPoint(0, 0), w->size()));
        // radius ~ 8 logical px: the mask leaves the square corner out down to (about) the circle
        int firstInRow0 = 0;
        while(!mask.contains(QPoint(firstInRow0, 0)) && firstInRow0 < W) ++firstInRow0;
        QVERIFY2(firstInRow0 >= 4 && firstInRow0 <= 6, qPrintable(QString::number(firstInRow0)));
        // the corner pixels the mask keeps are opaque window (no black corner is possible: the visual has no alpha)
        const QImage shot = shotOf(w.get());
        QCOMPARE(qAlpha(shot.pixel(shot.width() / 2, 0)), 255);
        // maximized: the shape is gone
        w->setWindowState(Qt::WindowMaximized);
        QTRY_VERIFY(w->mask().isEmpty());
        w->setWindowState(Qt::WindowNoState);
        QTRY_VERIFY(!w->mask().isEmpty());
    }

    // ---- the user asked for square corners (Settings::roundedWindowCorners false) or the display says so: today's look, untouched
    void squareCornersOnRequest() {
        for(bool viaSetting : {true, false}) {
            Chrome env(viaSetting ? "translucent" : "plain", "1", !viaSetting);   // the setting wins over a compositor; "plain" forces it
            auto w = open();
            auto* shape = ExplorerWindowShapeController::of(w.get());
            QVERIFY(shape);
            QCOMPARE(shape->chrome(), ExplorerWindowShape::Chrome::Plain);
            QVERIFY(!w->testAttribute(Qt::WA_TranslucentBackground));
            QVERIFY(w->mask().isEmpty());
            QCOMPARE(shape->margin(), 0);
            QCOMPARE(w->contentsMargins().left(), 1);
            QVERIFY(!w->findChild<QWidget*>(QStringLiteral("explorerWindowCorners")));
            const QImage shot = shotOf(w.get());
            const QRgb border = tokenRgb(ExplorerTokens::chrome(false).windowBorder);
            for(const QPoint& p : {QPoint(0, 0), QPoint(shot.width() - 1, shot.height() - 1)}) QCOMPARE(colorDistance(shot.pixel(p), border), 0);
        }
    }

    // ---- what the compositor actually receives: the real backing store, after partial repaints over the corners
    void cornersSurvivePartialRepaints() {
        Chrome env("translucent", "0");
        auto w = open();
        QWindow* handle = w->windowHandle();
        QVERIFY(handle);
        auto grabNative = [&] { return handle->screen()->grabWindow(handle->winId()).toImage().convertToFormat(QImage::Format_ARGB32); };
        QImage before = grabNative();
        // (grabWindow() answers in device pixels on some platforms and in logical ones on others: the checks below work in either)
        const qreal dprNowF = w->devicePixelRatioF();
        const bool sizeOk = !before.isNull() && (before.size() == QSize(qRound(w->width() * dprNowF), qRound(w->height() * dprNowF)) || before.size() == w->size());
        if(!sizeOk)
            QSKIP(qPrintable(QStringLiteral("this QPA platform cannot read a window back (got %1x%2 for a %3x%4 window at dpr %5)").arg(before.width()).arg(before.height()).arg(w->width()).arg(w->height()).arg(w->devicePixelRatioF())));
        const qreal dpr = w->devicePixelRatioF();
        // invalidate only small regions around each corner and in the middle of the edges, several times
        for(int round = 0; round < 3; ++round) {
            w->update(QRect(0, 0, 40, 40)); w->update(QRect(w->width() - 40, 0, 40, 40));
            w->update(QRect(0, w->height() - 40, 40, 40)); w->update(QRect(w->width() - 40, w->height() - 40, 40, 40));
            QTest::qWait(60);
        }
        const QImage after = grabNative();
        QCOMPARE(after.size(), before.size());
        const int R = qRound(kRadius * (before.width() == w->width() ? 1.0 : dpr)), box = 3 * R;
        // grabWindow() hands back the backing store without its alpha: a see-through pixel reads black. The corner squares must be
        // identical after the partial repaints (nothing the content painted may remain outside the arc), and be that black.
        for(const QPoint& o : {QPoint(0, 0), QPoint(after.width() - box, 0), QPoint(0, after.height() - box), QPoint(after.width() - box, after.height() - box)}) {
            QCOMPARE(after.copy(QRect(o, QSize(box, box))), before.copy(QRect(o, QSize(box, box))));
        }
        if(after.width() == qRound(w->width() * dprNowF) && dprNowF == 1.0) {   // (a down-scaled read-back blends the see-through pixels with their neighbours)
            QCOMPARE(QColor(after.pixel(0, 0)).red() + QColor(after.pixel(0, 0)).green() + QColor(after.pixel(0, 0)).blue(), 0);
            QCOMPARE(QColor(after.pixel(after.width() - 1, after.height() - 1)).red(), 0);
        }
        QVERIFY2(QColor(after.pixel(after.width() / 2, 0)).red() + QColor(after.pixel(after.width() / 2, 0)).green() > 0, "the border row is painted");
    }

    // ---- the transparent shadow margin is click-through but for a thin resize band (Windows 11: ~8 px outside the visible frame) ----
    void onlyAThinBandOfTheShadowMarginResizes() {
        Chrome env("translucent", "1");
        auto w = open();
        auto* shape = ExplorerWindowShapeController::of(w.get());
        QVERIFY(shape && shape->margin() == kShadowMargin);
        const int m = kShadowMargin, W = w->width(), H = w->height(), midX = W / 2, midY = H / 2;
        using E = Qt::Edges;
        // outside the visible frame: 20 px out is click-through, 8 px (the band) resizes, 9 px does not
        QCOMPARE(shape->resizeEdgesAt(QPoint(m - 20, midY)), E());
        QCOMPARE(shape->resizeEdgesAt(QPoint(m - 9, midY)), E());
        QCOMPARE(shape->resizeEdgesAt(QPoint(m - ExplorerWindowShape::kResizeOutside, midY)), E(Qt::LeftEdge));
        QCOMPARE(shape->resizeEdgesAt(QPoint(m - 1, midY)), E(Qt::LeftEdge));
        QCOMPARE(shape->resizeEdgesAt(QPoint(W - m + ExplorerWindowShape::kResizeOutside - 1, midY)), E(Qt::RightEdge));
        QCOMPARE(shape->resizeEdgesAt(QPoint(W - m + ExplorerWindowShape::kResizeOutside, midY)), E());
        QCOMPARE(shape->resizeEdgesAt(QPoint(midX, m - 20)), E());
        QCOMPARE(shape->resizeEdgesAt(QPoint(midX, m - 4)), E(Qt::TopEdge));
        QCOMPARE(shape->resizeEdgesAt(QPoint(midX, H - m + 7)), E(Qt::BottomEdge));
        QCOMPARE(shape->resizeEdgesAt(QPoint(midX, H - m + 20)), E());
        QCOMPARE(shape->resizeEdgesAt(QPoint(m - 3, m - 3)), E(Qt::LeftEdge | Qt::TopEdge));
        QCOMPARE(shape->resizeEdgesAt(QPoint(W - m + 3, H - m + 3)), E(Qt::RightEdge | Qt::BottomEdge));
        QCOMPARE(shape->resizeEdgesAt(QPoint(m - 20, m - 20)), E());   // the far corner of the margin
        QCOMPARE(shape->resizeEdgesAt(QPoint(m - 20, midY + 50)), E());
        // inside: five px, as before
        QCOMPARE(shape->resizeEdgesAt(QPoint(m + 4, midY)), E(Qt::LeftEdge));
        QCOMPARE(shape->resizeEdgesAt(QPoint(m + 5, midY)), E());
        QCOMPARE(shape->resizeEdgesAt(QPoint(W - m - 5, midY)), E(Qt::RightEdge));
        QCOMPARE(shape->resizeEdgesAt(QPoint(W - m - 6, midY)), E());
        QCOMPARE(shape->resizeEdgesAt(QPoint(midX, midY)), E());
        // what the display server is told to deliver to the window: the frame plus the band, nothing of the far margin
        const QRect frame = ExplorerWindowShapeController::visibleFrame(w.get());
        const int b = ExplorerWindowShape::kResizeOutside;
        QCOMPARE(shape->inputRect(), frame.adjusted(-b, -b, b, b));
    }
    void theResizeCursorFollowsTheBandNotTheWholeMargin() {
        Chrome env("translucent", "1");
        auto w = open();
        const int m = kShadowMargin, midY = w->height() / 2;
        QTest::mouseMove(w.get(), QPoint(m - 20, midY)); QTest::qWait(20);
        QCOMPARE(w->cursor().shape(), Qt::ArrowCursor);
        QTest::mouseMove(w.get(), QPoint(m - 4, midY)); QTest::qWait(20);
        QCOMPARE(w->cursor().shape(), Qt::SizeHorCursor);
        QTest::mouseMove(w.get(), QPoint(m - 20, midY)); QTest::qWait(20);
        QCOMPARE(w->cursor().shape(), Qt::ArrowCursor);
    }
    void squareWindowsTakeInputEverywhere() {
        Chrome env("translucent", "1");
        auto w = open();
        w->setWindowState(Qt::WindowFullScreen);
        QTest::qWait(100);
        auto* shape = ExplorerWindowShapeController::of(w.get());
        QCOMPARE(shape->margin(), 0);
        QCOMPARE(shape->inputRect(), w->rect());
    }

    // P-05: the raw Shape request is sent only when the X server answered QueryExtension("SHAPE") with present = 1 (xcb closes the whole
    // connection on a request for an extension the server lacks). The decision, without a server.
    void theRawShapeRequestNeedsTheExtensionOnTheServer_data() {
        QTest::addColumn<bool>("onX11"); QTest::addColumn<bool>("known"); QTest::addColumn<bool>("present"); QTest::addColumn<bool>("allowed");
        QTest::newRow("x11, server has SHAPE") << true << true << true << true;
        QTest::newRow("x11, server lacks SHAPE") << true << true << false << false;
        QTest::newRow("x11, no answer from the server") << true << false << false << false;
        QTest::newRow("x11, no answer yet but present set") << true << false << true << false;
        QTest::newRow("not X11 (offscreen, Wayland)") << false << true << true << false;
        QTest::newRow("not X11, nothing known") << false << false << false << false;
    }
    void theRawShapeRequestNeedsTheExtensionOnTheServer() {
        QFETCH(bool, onX11); QFETCH(bool, known); QFETCH(bool, present); QFETCH(bool, allowed);
        QCOMPARE(ExplorerWindowShape::shapeRequestAllowed(onX11, known, present), allowed);
    }
    // Off X11 (this run is offscreen) setInputRect is a quiet no-op and the window keeps taking input in its whole rect.
    void setInputRectIsANoOpOffX11() {
        auto w = open();
        QTest::qWait(50);
        ExplorerWindowShape::setInputRect(w.get(), QRect(0, 0, 10, 10));
        QVERIFY(w->isVisible());
    }

    // ---- cost: no window-sized image without a margin, one lookup of the controller per window ---------------------------------------
    void withoutAMarginNoShadowImageIsAllocated() {
        {
            Chrome env("translucent", "0");
            auto w = open();
            auto* shape = ExplorerWindowShapeController::of(w.get());
            QVERIFY(shape->shadowImageSizeForTests().isEmpty());
            for(int i = 0; i < 5; ++i) { w->resize(1200 + 30 * i, 700); QTest::qWait(10); }
            QVERIFY2(shape->shadowImageSizeForTests().isEmpty(), "a resize allocated a shadow image although there is no shadow");
        }
        Chrome env("translucent", "1");
        auto w = open();
        QVERIFY(!ExplorerWindowShapeController::of(w.get())->shadowImageSizeForTests().isEmpty());
    }
    void theControllerIsLookedUpOncePerWindow() {
        Chrome env("translucent", "1");
        auto w = open();
        ExplorerWindowShapeController::of(w.get());
        const int before = ExplorerWindowShapeController::lookupScansForTests();
        for(int i = 0; i < 1000; ++i) QVERIFY(ExplorerWindowShapeController::of(w.get()));
        QVERIFY2(ExplorerWindowShapeController::lookupScansForTests() - before <= 1, "of() walked the children of the window on every call");
        QWidget plain;
        QVERIFY(!ExplorerWindowShapeController::of(&plain));
    }

    // ---- another screen scale (dragged between monitors): the shadow and the published extents follow without any Resize ---------------
    void movingToAScreenWithAnotherScaleRebuildsTheShadowAndRepublishesTheExtents() {
        Chrome env("translucent", "1");
        auto w = open();
        auto* shape = ExplorerWindowShapeController::of(w.get());
        const qreal d0 = w->devicePixelRatioF();
        QCOMPARE(shape->shadowImageDprForTests(), d0);
        const auto expectedSize = [&](qreal d) { return QSize(qRound(w->width() * d), qRound(w->height() * d)); };
        QCOMPARE(shape->shadowImageSizeForTests(), expectedSize(d0));
        int published = shape->extentsPublishCountForTests();
        shape->setDevicePixelRatioForTests(d0 * 2);
        QEvent change(QEvent::DevicePixelRatioChange);
        QCoreApplication::sendEvent(w.get(), &change);
        QCOMPARE(shape->shadowImageDprForTests(), d0 * 2);
        QCOMPARE(shape->shadowImageSizeForTests(), expectedSize(d0 * 2));
        QVERIFY2(shape->extentsPublishCountForTests() > published, "_GTK_FRAME_EXTENTS (device pixels) was not republished");
        // the other route: the window's screen changed
        published = shape->extentsPublishCountForTests();
        shape->setDevicePixelRatioForTests(d0);
        Q_EMIT w->windowHandle()->screenChanged(w->screen());
        QCOMPARE(shape->shadowImageDprForTests(), d0);
        QCOMPARE(shape->shadowImageSizeForTests(), expectedSize(d0));
        QVERIFY(shape->extentsPublishCountForTests() > published);
        // and the window still paints a shadow at that scale: the pixel next to the frame is translucent, the far margin clear
        const QImage shot = shotOf(w.get());
        QCOMPARE(qAlpha(shot.pixel(0, 0)), 0);
        QVERIFY(qAlpha(shot.pixel(qRound((kShadowMargin - 3) * d0), shot.height() / 2)) > 20);
    }


    // ---- w28 A6: the shadow is rebuilt only when its geometry changes, and the faster image is the old image ------------------------
    void theShadowImageIsByteForByteTheOldPerPixelOne() {
        const QSize sizes[] = {QSize(400, 300), QSize(1152, 690), QSize(777, 513), QSize(180, 90)};
        QElapsedTimer clock;
        qint64 oldNs = 0, newNs = 0;
        for(const qreal dpr : {1.0, 1.5, 2.0}) {
            for(const QSize& size : sizes) {
                for(const int radius : {kRadius, 0}) {
                    for(const int margin : {kShadowMargin, 0, 9}) {
                        clock.start();
                        const QImage ref = referenceShadow(size, dpr, margin, radius);
                        oldNs += clock.nsecsElapsed();
                        clock.start();
                        const QImage now = ExplorerWindowShape::shadowImageForTests(size, dpr, margin, radius);
                        newNs += clock.nsecsElapsed();
                        QVERIFY2(ref.size() == now.size() && ref.format() == now.format(), "same image geometry");
                        QVERIFY2(ref == now, qPrintable(QStringLiteral("shadow differs: %1x%2 dpr %3 margin %4 radius %5").arg(size.width()).arg(size.height()).arg(dpr).arg(margin).arg(radius)));
                    }
                }
            }
        }
        qInfo("shadow image build: per-pixel %.1f ms, rows/columns %.1f ms (%.1fx)", oldNs / 1e6, newNs / 1e6, double(oldNs) / double(qMax<qint64>(1, newNs)));
        QVERIFY(newNs < oldNs);
    }
    // Every repaint under a see-through child (hover of a cell, a context menu closing over the list) repaints the backdrop under it: its rounded
    // paths (and the boolean intersection with the title strip) depend only on the frame and the radius, so a repaint must not rebuild them.
    void aRepaintOfTheBackdropRebuildsNoPath() {
        Chrome env("translucent", "1");
        auto w = open();
        auto* shape = ExplorerWindowShapeController::of(w.get());
        QVERIFY(shape);
        auto* backdrop = w->findChild<QWidget*>(QStringLiteral("explorerWindowBackdrop"));
        QVERIFY(backdrop);
        backdrop->repaint();
        const int built = shape->backdropPathBuildsForTests();
        QVERIFY(built >= 1);
        for(int i = 0; i < 20; ++i) backdrop->repaint(QRect(40 + i, 120, 96, 96));   // a cell-sized dirty rect, like a hover / right click
        QVERIFY2(shape->backdropPathBuildsForTests() == built, qPrintable(QStringLiteral("%1 path rebuilds for 20 repaints of the same frame").arg(shape->backdropPathBuildsForTests() - built)));
        w->resize(w->size() + QSize(13, 7));
        QTest::qWait(80);
        backdrop->repaint();
        QCOMPARE(shape->backdropPathBuildsForTests(), built + 1);   // a new frame: exactly one new pair of paths
    }
    void aResizeToTheSameSizeOrAStateEventBuildsNoNewShadow() {
        Chrome env("translucent", "1");
        auto w = open();
        auto* shape = ExplorerWindowShapeController::of(w.get());
        QVERIFY(shape);
        const int built = shape->shadowBuildCountForTests();
        QVERIFY(built >= 1);
        QResizeEvent same(w->size(), w->size());
        QCoreApplication::sendEvent(w.get(), &same);
        QWindowStateChangeEvent state(w->windowState());
        QCoreApplication::sendEvent(w.get(), &state);
        QEvent style(QEvent::StyleChange);
        QCoreApplication::sendEvent(w.get(), &style);
        QTest::qWait(50);
        QCOMPARE(shape->shadowBuildCountForTests(), built);   // same size, same scale, same margin: the image is kept
        const QSize old = w->size();
        w->resize(old + QSize(17, 9));
        QTest::qWait(80);
        QCOMPARE(shape->shadowBuildCountForTests(), built + 1);   // a new size: exactly one new image
        QCOMPARE(shape->shadowImageSizeForTests(), QSize(qRound(w->width() * w->devicePixelRatioF()), qRound(w->height() * w->devicePixelRatioF())));
        w->resize(old);
        QTest::qWait(80);
        QCOMPARE(shape->shadowBuildCountForTests(), built + 2);
        // the corners still paint right after the mask is no longer rebuilt on every state event
        verifyCorners(shotOf(w.get()), qRound(kShadowMargin * w->devicePixelRatioF()), w->devicePixelRatioF(), "after same-size events", 120, 200);   // as shadowMarginAndVisibleFrame: the corner square carries the shadow
    }

    // ---- two windows (-n): each has its own shape, closing one leaves the other intact
    void severalWindowsKeepTheirOwnShape() {
        Chrome env("translucent", "0");
        auto a = open();
        auto b = open();
        QVERIFY(ExplorerWindowShapeController::of(a.get()) && ExplorerWindowShapeController::of(b.get()));
        QVERIFY(ExplorerWindowShapeController::of(a.get()) != ExplorerWindowShapeController::of(b.get()));
        a.reset();
        QTest::qWait(30);
        const QImage shot = shotOf(b.get());
        QCOMPARE(qAlpha(shot.pixel(0, 0)), 0);
        QCOMPARE(qAlpha(shot.pixel(shot.width() / 2, shot.height() / 2)), 255);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("windowshape-test"));
    Fm::FolderConfig::init((home.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    WindowCornersTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_windowshape.moc"
