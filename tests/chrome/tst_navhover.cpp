// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Hover / pressed plates of the address row (Voltar, Avançar, Subir, Atualizar and the breadcrumb parts) and the end of the address bar of the
// places that are not folders, against the Windows 11 VM measurements of .state/p8/w32-ref/hover-plates.md and address-bar-by-folder.md
// (docs/fidelity/address-hover.md). The pointer is the REAL one: QTest::mouseMove/mousePress on the QWindow go through the platform event path
// (enter/leave, :hover, :pressed); the widget overloads of QTest deliver synthetic events and would not light a QSS plate.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorerchrome.h"
#include "exploreranimation.h"
#include "explorerbreadcrumb.h"
#include "exploreraddressicon.h"
#include <QtTest>
#include <QDir>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QImage>
#include <QWindow>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/core/folderconfig.h>
#include <csignal>

using namespace Qt::StringLiterals;

namespace {
QPalette paletteFor(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
// The Windows overlay, as a fraction of the colour behind it (hover-plates.md): dark = white 6 % hover / 4 % pressed, light = black 3.6 % / 2.4 %.
QColor expected(const QColor& behind, bool dark, bool pressed) {
    const double a = dark ? (pressed ? 0.04 : 0.06) : (pressed ? 0.024 : 0.036);
    const auto ch = [&](int c) { return dark ? c + (255 - c) * a : c * (1.0 - a); };
    return QColor(qRound(ch(behind.red())), qRound(ch(behind.green())), qRound(ch(behind.blue())));
}
int worst(const QColor& a, const QColor& b) { return qMax(qAbs(a.red() - b.red()), qMax(qAbs(a.green() - b.green()), qAbs(a.blue() - b.blue()))); }
int delta(const QColor& a, const QColor& b) { return worst(a, b); }
}   // namespace

class NavHoverTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    QString shots_ = qEnvironmentVariable("NAVHOVER_SHOTS");
    using WinPtr = std::unique_ptr<PCManFM::MainWindow>;
    qreal dpr_ = 1.0;
    QString dir(const QString& rel) const { return root_.filePath(rel); }
    static QString desktopDir() { return qEnvironmentVariable("HOME") + u"/Mesa"_s; }
    WinPtr openAt(bool dark, const QString& where) {
        QApplication::setPalette(paletteFor(dark));
        const Fm::FilePath path = where.startsWith(u'/') ? Fm::FilePath::fromLocalPath(where.toUtf8().constData()) : Fm::FilePath::fromUri(where.toUtf8().constData());
        WinPtr w(new PCManFM::MainWindow(path));
        w->resize(1280, 700); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(500);
        dpr_ = w->devicePixelRatio();
        return w;
    }
    // ---- the real pointer ----
    static void pointerAt(PCManFM::MainWindow* w, const QPoint& winPos) {
        QTest::mouseMove(w->windowHandle(), winPos + QPoint(2, 0)); QTest::qWait(20);
        QTest::mouseMove(w->windowHandle(), winPos); QTest::qWait(70);
    }
    static void park(PCManFM::MainWindow* w) { pointerAt(w, QPoint(700, 420)); QTest::mouseMove(w->windowHandle(), QPoint(720, 430)); QTest::qWait(60); }
    QImage grab(PCManFM::MainWindow* w, const QString& name = QString()) {
        QCoreApplication::processEvents();
        const QImage im = w->grab().toImage().convertToFormat(QImage::Format_RGB32);
        if(!shots_.isEmpty() && !name.isEmpty()) { QDir().mkpath(shots_); im.save(shots_ + u'/' + name + u".png"_s); }
        return im;
    }
    // logical window coordinates -> a pixel of the grab
    QColor at(const QImage& im, double lx, double ly) const { return im.pixelColor(qFloor(lx * dpr_), qFloor(ly * dpr_)); }
    // the bounding box (logical px, doubles) of the pixels that differ from the resting grab by >= thr inside `region` (logical)
    QRectF changedBox(const QImage& rest, const QImage& hov, const QRect& region, int thr = 5) const {
        int x0 = 1 << 30, y0 = 1 << 30, x1 = -1, y1 = -1;
        const QRect pr(qFloor(region.left() * dpr_), qFloor(region.top() * dpr_), qCeil(region.width() * dpr_), qCeil(region.height() * dpr_));
        for(int y = qMax(0, pr.top()); y <= pr.bottom() && y < rest.height(); ++y)
            for(int x = qMax(0, pr.left()); x <= pr.right() && x < rest.width(); ++x)
                if(worst(QColor(rest.pixel(x, y)), QColor(hov.pixel(x, y))) >= thr) { x0 = qMin(x0, x); y0 = qMin(y0, y); x1 = qMax(x1, x); y1 = qMax(y1, y); }
        if(x1 < 0) return {};
        return QRectF(x0 / dpr_, y0 / dpr_, (x1 - x0 + 1) / dpr_, (y1 - y0 + 1) / dpr_);
    }
    // the first rows' left indent of the plate (the radius): physical px from the plate's left edge to the first changed pixel, rows 0..2
    int indentOfRow(const QImage& rest, const QImage& hov, const QRectF& box, int row, int thr = 5) const {
        const int y = qRound(box.top() * dpr_) + row, x0 = qRound(box.left() * dpr_);
        for(int x = x0; x < x0 + int(box.width() * dpr_); ++x)
            if(worst(QColor(rest.pixel(x, y)), QColor(hov.pixel(x, y))) >= thr) return x - x0;
        return -1;
    }
    static QToolButton* button(PCManFM::MainWindow* w, const char* name) { return w->findChild<QToolButton*>(QString::fromLatin1(name)); }
    static QRect rectIn(PCManFM::MainWindow* w, QWidget* child) { return QRect(child->mapTo(w, QPoint()), child->size()); }
    static Fm::PathBar* barOf(PCManFM::MainWindow* w) { return w->findChild<Fm::PathBar*>(); }
    static QList<QToolButton*> segmentsOf(PCManFM::MainWindow* w) {
        QList<QToolButton*> out;
        auto* layout = barOf(w)->findChild<QScrollArea*>()->widget()->layout();
        for(int i = 0; i < layout->count(); ++i) if(auto* b = qobject_cast<QToolButton*>(layout->itemAt(i)->widget())) if(b->isVisible()) out << b;
        return out;
    }
    static QRect segRect(PCManFM::MainWindow* w, QToolButton* seg) { return rectIn(w, seg); }
    // a window with Voltar AND Avançar enabled: c -> b -> a (Subir twice), then Voltar once
    void enableBackAndForward(PCManFM::MainWindow* w) {
        auto* up = button(w, "explorerUp"); QVERIFY(up);
        up->click(); QTest::qWait(500); up->click(); QTest::qWait(500);
        auto* back = button(w, "explorerBack"); QVERIFY(back); QTRY_VERIFY(back->isEnabled());
        back->click(); QTest::qWait(500);
        QTRY_VERIFY(button(w, "explorerForward")->isEnabled());
        QTRY_VERIFY(back->isEnabled());
    }
    static QString themeName(bool dark) { return dark ? u"dark"_s : u"light"_s; }
    static void themes() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        QVERIFY(QDir().mkpath(dir(u"a/b/c/d"_s)));
    }
    void cleanup() { QApplication::setPalette(paletteFor(false)); QCoreApplication::processEvents(); }

    // ---- the four buttons: the plate is the 32x32 UIA rectangle, radius ~4, no border, translucent over the row, centred on the glyph ----
    void buttonPlatesAre32x32WithRadiusAndTheMeasuredOverlay_data() { themes(); }
    void buttonPlatesAre32x32WithRadiusAndTheMeasuredOverlay() {
        QFETCH(bool, dark);
        auto w = openAt(dark, dir(u"a/b/c"_s));
        enableBackAndForward(w.get());
        auto* nav = w->findChild<QToolBar*>(u"explorerNavigation"_s); QVERIFY(nav);
        const QRect row(nav->mapTo(w.get(), QPoint()), nav->size());   // the 48 px row + its 1 px divider
        for(const char* name : {"explorerBack", "explorerForward", "explorerUp", "explorerRefresh"}) {
            auto* b = button(w.get(), name); QVERIFY2(b && b->isEnabled(), name);
            const QRect br = rectIn(w.get(), b);
            const QRect region = br.adjusted(-8, -8, 8, 8);
            park(w.get());
            const QImage rest = grab(w.get());
            pointerAt(w.get(), br.center());
            const QImage hov = grab(w.get(), u"hover-"_s + QString::fromLatin1(name) + u"-"_s + themeName(dark));
            const QRectF plate = changedBox(rest, hov, region);
            const QString what = QString::fromLatin1(name) + u" "_s + themeName(dark) + u" dpr "_s + QString::number(dpr_);
            qInfo().noquote() << what << u"plate x %1 y %2 w %3 h %4 (button %5,%6 %7x%8)"_s.arg(plate.x()).arg(plate.y()).arg(plate.width()).arg(plate.height()).arg(br.x()).arg(br.y()).arg(br.width()).arg(br.height());
            QVERIFY2(!plate.isEmpty(), qPrintable(what + u": no plate"_s));
            const double tol = 1.0 / dpr_ + 0.01;   // one physical pixel (the plate edge falls between pixels at 150 %)
            QVERIFY2(qAbs(plate.width() - 32) <= tol && qAbs(plate.height() - 32) <= tol, qPrintable(what + u": plate %1 x %2, want 32 x 32"_s.arg(plate.width()).arg(plate.height())));
            // centred in the 48 px row (Windows: the plate starts 8 px under the row's top) and on the glyph
            QVERIFY2(qAbs(plate.top() - row.top() - 8) <= tol, qPrintable(what + u": plate top %1 below the row top, want 8"_s.arg(plate.top() - row.top())));
            // glyph ink at rest: pixels far from the row colour inside the button
            const QColor rowBg = at(rest, br.left() + 1, br.top() + 1);
            double ix0 = 1e9, iy0 = 1e9, ix1 = -1, iy1 = -1;
            for(int y = qFloor(br.top() * dpr_); y < qCeil(br.bottom() * dpr_); ++y)
                for(int x = qFloor(br.left() * dpr_); x < qCeil(br.right() * dpr_); ++x)
                    if(delta(QColor(rest.pixel(x, y)), rowBg) > 60) { ix0 = qMin(ix0, double(x)); iy0 = qMin(iy0, double(y)); ix1 = qMax(ix1, double(x)); iy1 = qMax(iy1, double(y)); }
            QVERIFY2(ix1 > 0, qPrintable(what + u": no glyph ink"_s));
            const QPointF ink((ix0 + ix1 + 1) / 2 / dpr_, (iy0 + iy1 + 1) / 2 / dpr_);
            qInfo().noquote() << what << u"ink %1..%2 x %3..%4 centre %5,%6; plate centre %7,%8"_s.arg(ix0 / dpr_).arg((ix1 + 1) / dpr_).arg(iy0 / dpr_).arg((iy1 + 1) / dpr_).arg(ink.x()).arg(ink.y()).arg(plate.center().x()).arg(plate.center().y());
            QVERIFY2(qAbs(ink.x() - plate.center().x()) <= 1.5 && qAbs(ink.y() - plate.center().y()) <= 1.5, qPrintable(what + u": the plate is not centred on the glyph"_s));
            // colour: a point of the plate away from the glyph and from the corners
            const QPointF probe(plate.left() + 4, plate.top() + 16);
            const QColor behind = at(rest, probe.x(), probe.y());
            const QColor got = at(hov, probe.x(), probe.y());
            QVERIFY2(worst(got, expected(behind, dark, false)) <= 2, qPrintable(what + u": hover %1 over %2, want %3 (+-2)"_s.arg(got.name(), behind.name(), expected(behind, dark, false).name())));
            // radius: the corner pixel is not plate, the pixels one radius along the edges are
            const QColor corner = at(hov, plate.left() + 0.4 / dpr_, plate.top() + 0.4 / dpr_);
            QVERIFY2(delta(corner, behind) * 4 < delta(got, behind) * 3 + 1 && delta(corner, behind) <= qMax(1, delta(got, behind) / 2), qPrintable(what + u": square corner (no radius)"_s));
            const int indent0 = indentOfRow(rest, hov, plate, 0);
            QVERIFY2(indent0 >= int(1 * dpr_ + 0.5) && indent0 <= int(3 * dpr_ + 1.5), qPrintable(what + u": top row starts %1 px in, want ~2 logical px (radius 4)"_s.arg(indent0)));
            const QColor along = at(hov, plate.left() + 4 + 0.4 / dpr_, plate.top() + 0.4 / dpr_);
            QVERIFY2(worst(along, expected(behind, dark, false)) <= 3, qPrintable(what + u": the top edge must be filled 4 px past the corner"_s));
            // pressed: 4 % / 2.4 %, same rectangle; released OUTSIDE (nothing is triggered)
            QTest::mousePress(w->windowHandle(), Qt::LeftButton, {}, br.center()); QTest::qWait(80);
            const QImage pr = grab(w.get(), u"pressed-"_s + QString::fromLatin1(name) + u"-"_s + themeName(dark));
            const QColor pgot = at(pr, probe.x(), probe.y());
            QVERIFY2(worst(pgot, expected(behind, dark, true)) <= 2, qPrintable(what + u": pressed %1 over %2, want %3 (+-2)"_s.arg(pgot.name(), behind.name(), expected(behind, dark, true).name())));
            const QRectF pplate = changedBox(rest, pr, region, dark ? 3 : 3);
            QVERIFY2(qAbs(pplate.width() - 32) <= tol && qAbs(pplate.height() - 32) <= tol, qPrintable(what + u": pressed plate %1 x %2, want 32 x 32"_s.arg(pplate.width()).arg(pplate.height())));
            QTest::mouseMove(w->windowHandle(), QPoint(720, 430)); QTest::qWait(40);
            QTest::mouseRelease(w->windowHandle(), Qt::LeftButton, {}, QPoint(720, 430)); QTest::qWait(60);
        }
    }

    // Windows: a disabled button lights nothing.
    void aDisabledButtonLightsNothing_data() { themes(); }
    void aDisabledButtonLightsNothing() {
        QFETCH(bool, dark);
        auto w = openAt(dark, dir(u"a/b/c"_s));
        auto* back = button(w.get(), "explorerBack"); QVERIFY(back); QVERIFY(!back->isEnabled());
        const QRect br = rectIn(w.get(), back);
        park(w.get());
        const QImage rest = grab(w.get());
        pointerAt(w.get(), br.center());
        const QImage hov = grab(w.get());
        QVERIFY2(changedBox(rest, hov, br.adjusted(-8, -8, 8, 8), 3).isEmpty(), "a disabled Voltar must not paint a plate");
    }

    // ---- the breadcrumb: text plate and chevron plate are separate, the outline (same colour) surrounds the whole control ----
    void crumbPartsLightSeparatelyAndTheControlIsOutlined_data() { themes(); }
    void crumbPartsLightSeparatelyAndTheControlIsOutlined() {
        QFETCH(bool, dark);
        auto w = openAt(dark, dir(u"a/b/c"_s));
        const auto segs = segmentsOf(w.get()); QVERIFY(segs.size() >= 3);
        // b: a middle crumb; c: the last one (its folder has a sub-folder, so it carries the chevron too: Windows lights it like the others)
        for(QToolButton* seg : {segs[segs.size() - 2], segs[segs.size() - 1]}) {
            const QString what = seg->text() + u" "_s + themeName(dark) + u" dpr "_s + QString::number(dpr_);
            const QRect sr = segRect(w.get(), seg);
            QVERIFY2(seg->property("explorerChevron").toBool(), qPrintable(what + u": no chevron"_s));
            const int gy = sr.top() + 4, gh = 24;                        // the group: 24 of the 32 px
            const int split = sr.right() + 1 - 24;                       // text plate | chevron plate
            const QRect region = sr.adjusted(-6, -6, 6, 6);
            for(const bool onChevron : {false, true}) {
                park(w.get());
                const QImage rest = grab(w.get());
                pointerAt(w.get(), QPoint(onChevron ? sr.right() - 12 : sr.left() + 5, sr.center().y()));
                const QImage hov = grab(w.get(), u"crumb-"_s + seg->text() + (onChevron ? u"-chev-"_s : u"-text-"_s) + themeName(dark));
                const QRectF box = changedBox(rest, hov, region);
                const double tol = 1.0 / dpr_ + 0.01;
                QVERIFY2(!box.isEmpty(), qPrintable(what + u": nothing lit"_s));
                // the outline surrounds the WHOLE control, whichever part is hovered
                QVERIFY2(qAbs(box.left() - sr.left()) <= tol && qAbs(box.right() - (sr.right() + 1)) <= tol && qAbs(box.top() - gy) <= tol && qAbs(box.height() - gh) <= tol,
                         qPrintable(what + u": lit box %1,%2 %3x%4, want %5,%6 %7x%8"_s.arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height()).arg(sr.left()).arg(gy).arg(sr.width()).arg(gh)));
                const QPointF textIn(sr.left() + 3, gy + 12), chevIn(split + 3, gy + 12), topText(sr.left() + 20, gy + 0.5), topChev(split + 12, gy + 0.5), rightEdge(sr.right() + 1 - 0.5, gy + 12);
                const auto lit = [&](const QPointF& p) { return worst(at(hov, p.x(), p.y()), expected(at(rest, p.x(), p.y()), dark, false)) <= 2; };
                // the 1 px outline is 1.5 physical px at 150 %: a pixel that is only half covered is still the outline (>= 45 % of the overlay, never more than it)
                const auto outline = [&](const QPointF& p) {
                    const int d = delta(at(hov, p.x(), p.y()), at(rest, p.x(), p.y())), e = delta(expected(at(rest, p.x(), p.y()), dark, false), at(rest, p.x(), p.y()));
                    return d * 100 >= e * 45 - 50 && d <= e + 2;
                };
                const auto unlit = [&](const QPointF& p) { return delta(at(hov, p.x(), p.y()), at(rest, p.x(), p.y())) <= 1; };
                QVERIFY2(lit(onChevron ? chevIn : textIn), qPrintable(what + u": the hovered part is not filled"_s));
                QVERIFY2(unlit(onChevron ? textIn : chevIn), qPrintable(what + u": the other part must stay unfilled (separate plates)"_s));
                QVERIFY2(outline(topText) && outline(topChev) && outline(rightEdge), qPrintable(what + u": the 1 px outline (same colour) must run round the whole control"_s));
                // where the two plates meet: the text plate ends 24 px before the control's end
                const QPointF justText(split - 2, gy + 12), justChev(split + 1, gy + 12);
                QVERIFY2(lit(onChevron ? justChev : justText) && unlit(onChevron ? justText : justChev), qPrintable(what + u": the plates meet at %1"_s.arg(split)));
                // pressed: 4 % on the touched part, the other part keeps the outline only
                QTest::mousePress(w->windowHandle(), Qt::LeftButton, {}, QPoint(onChevron ? sr.right() - 12 : sr.left() + 5, sr.center().y())); QTest::qWait(70);
                const QImage pr = grab(w.get());
                const QPointF mine = onChevron ? chevIn : textIn;
                QVERIFY2(worst(at(pr, mine.x(), mine.y()), expected(at(rest, mine.x(), mine.y()), dark, true)) <= 2, qPrintable(what + u": pressed part is not 4 %"_s));
                QTest::mouseMove(w->windowHandle(), QPoint(720, 430)); QTest::qWait(40);
                QTest::mouseRelease(w->windowHandle(), Qt::LeftButton, {}, QPoint(720, 430)); QTest::qWait(60);
            }
        }
    }

    // The leading crumb of a place that is not a folder: the icon is inert, the chevron after it has its own 26x24 plate, the name is an ordinary crumb.
    void theFirstItemIconHasNoPlateButItsChevronHas_data() { themes(); }
    void theFirstItemIconHasNoPlateButItsChevronHas() {
        QFETCH(bool, dark);
        auto w = openAt(dark, u"computer:///"_s);
        const auto segs = segmentsOf(w.get()); QVERIFY(!segs.isEmpty());
        auto* seg = segs.first(); QVERIFY(seg->property("explorerLead").toBool());
        const QRect sr = segRect(w.get(), seg);
        const QRect region = sr.adjusted(-6, -6, 6, 6);
        park(w.get());
        const QImage rest = grab(w.get());
        for(const int x : {14, 20, 28, 36}) {   // the 16 px icon (13..29) and its cell (..38)
            pointerAt(w.get(), QPoint(sr.left() + x, sr.center().y()));
            const QImage hov = grab(w.get());
            QVERIFY2(changedBox(rest, hov, region, 3).isEmpty(), qPrintable(u"hovering the icon at +%1 must change nothing, changed %2"_s.arg(x).arg(changedBox(rest, hov, region, 3).width())));
            QTest::mousePress(w->windowHandle(), Qt::LeftButton, {}, QPoint(sr.left() + x, sr.center().y())); QTest::qWait(60);
            const QImage pr = grab(w.get());
            QVERIFY2(changedBox(rest, pr, region, 3).isEmpty(), qPrintable(u"pressing the icon at +%1 must change nothing"_s.arg(x)));
            QTest::mouseMove(w->windowHandle(), QPoint(720, 430)); QTest::qWait(30);
            QTest::mouseRelease(w->windowHandle(), Qt::LeftButton, {}, QPoint(720, 430)); QTest::qWait(60);
            park(w.get());
        }
        pointerAt(w.get(), QPoint(sr.left() + 51, sr.center().y()));
        const QImage hov = grab(w.get(), u"lead-chev-"_s + themeName(dark));
        const QRectF box = changedBox(rest, hov, region);
        const double tol = 1.0 / dpr_ + 0.01;
        QVERIFY2(qAbs(box.left() - (sr.left() + 38)) <= tol && qAbs(box.width() - 26) <= tol && qAbs(box.top() - (sr.top() + 4)) <= tol && qAbs(box.height() - 24) <= tol,
                 qPrintable(u"the chevron after the icon: plate %1,%2 %3x%4, want %5,%6 26x24"_s.arg(box.x()).arg(box.y()).arg(box.width()).arg(box.height()).arg(sr.left() + 38).arg(sr.top() + 4)));
        const QPointF in(sr.left() + 42, sr.top() + 8);
        QVERIFY2(worst(at(hov, in.x(), in.y()), expected(at(rest, in.x(), in.y()), dark, false)) <= 2, "the chevron plate colour");
    }

    // ---- the chevron after the last crumb: absent in Lixeira and Rede (and Início), present in Este Computador and the folders ----
    void theFinalChevronFollowsTheMeasuredTable_data() {
        QTest::addColumn<QString>("where"); QTest::addColumn<bool>("chevron"); QTest::addColumn<bool>("dark");
        for(const bool dark : {false, true}) {
            const QString t = dark ? u"-dark"_s : u"-light"_s;
            QTest::newRow(qPrintable(u"trash"_s + t)) << u"trash:///"_s << false << dark;
            QTest::newRow(qPrintable(u"network"_s + t)) << u"network:///"_s << false << dark;
            QTest::newRow(qPrintable(u"home"_s + t)) << u"home:///"_s << false << dark;
            QTest::newRow(qPrintable(u"computer"_s + t)) << u"computer:///"_s << true << dark;
        }
    }
    void theFinalChevronFollowsTheMeasuredTable() {
        QFETCH(QString, where); QFETCH(bool, chevron); QFETCH(bool, dark);
        auto w = openAt(dark, where);
        const auto segs = segmentsOf(w.get()); QVERIFY(segs.size() == 1);
        auto* seg = segs.first();
        QCOMPARE(seg->property("explorerChevron").toBool(), chevron);
        park(w.get());
        const QImage im = grab(w.get(), u"final-"_s + where.left(where.indexOf(u':')) + u"-"_s + themeName(dark));
        const QRect sr = segRect(w.get(), seg);
        const QColor bg = at(im, sr.right() + 20, sr.center().y());
        int ink = 0;   // pixels of the last 24 px of the control that are not the bar
        for(int y = qFloor((sr.top() + 8) * dpr_); y < qCeil((sr.bottom() - 8) * dpr_); ++y)
            for(int x = qFloor((sr.right() - 22) * dpr_); x < qCeil(sr.right() * dpr_); ++x) if(delta(QColor(im.pixel(x, y)), bg) > 40) ++ink;
        if(chevron) QVERIFY2(ink > 4, qPrintable(u"the chevron after %1 is missing"_s.arg(where)));
        // (without the chevron the name itself reaches the end of the control: only the property says that nothing follows it)
    }

    // ---- Subir out of the places that are not folders goes to the Área de Trabalho (UIA: «Até "Área de Trabalho"») ----
    void upFromAVirtualPlaceGoesToTheDesktop_data() {
        QTest::addColumn<QString>("where");
        for(const char* p : {"trash:///", "network:///", "home:///", "computer:///"}) QTest::newRow(p) << QString::fromLatin1(p);
    }
    void upFromAVirtualPlaceGoesToTheDesktop() {
        QFETCH(QString, where);
        auto w = openAt(false, where);
        auto* up = button(w.get(), "explorerUp"); QVERIFY(up);
        QVERIFY2(up->isEnabled(), "Subir is enabled in a place whose parent is the desktop");
        QVERIFY2(up->toolTip().contains(u"Mesa"_s), qPrintable(u"tooltip names the target: "_s + up->toolTip()));
        QVERIFY2(up->accessibleName().contains(u"Mesa"_s), qPrintable(u"accessible name names the target: "_s + up->accessibleName()));
        up->click();
        QTRY_VERIFY_WITH_TIMEOUT(w->currentPage() && w->currentPage()->path().isValid() && w->currentPage()->path().isNative(), 5000);
        QCOMPARE(QString::fromUtf8(w->currentPage()->path().localPath().get()), desktopDir());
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
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    // the desktop folder of this private profile (QStandardPaths reads user-dirs.dirs of XDG_CONFIG_HOME)
    if(!QDir().mkpath(config.path() + u"/Mesa"_s)) return 2;
    {
        QFile dirs(config.path() + u"/user-dirs.dirs"_s);
        if(!dirs.open(QIODevice::WriteOnly)) return 2;
        dirs.write((u"XDG_DESKTOP_DIR=\""_s + config.path() + u"/Mesa\"\n"_s).toUtf8());
    }
    qputenv("LC_ALL", "C.UTF-8");
    qunsetenv("LANGUAGE");
    PCManFM::Application app(argc, argv);
    app.init();
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(u"nav-hover-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    NavHoverTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_navhover.moc"
