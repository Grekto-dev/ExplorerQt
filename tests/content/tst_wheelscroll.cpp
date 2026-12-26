// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The mouse wheel without Ctrl (docs/fidelity/wheel-scroll.md). Real wheel events through the native window (QTest::wheelEvent), real windows, offscreen.
// wheel-scroll.json holds what was measured on Windows 11; the rule and the lists of the application are checked against it.
#include "application.h"
#include "explorercomputerpage.h"
#include "explorercontent.h"
#include "explorerfdparts.h"
#include "explorerfolderviews.h"
#include "explorerhomepage.h"
#include "explorerscroll.h"
#include "explorerstyle_nav.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/folderitemdelegate.h>
#include <libfm-qt6/sidepane.h>
#include <QAbstractEventDispatcher>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListView>
#include <QPointingDevice>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QTreeView>
#include <QWindow>
#include <QtTest>
#include <qpa/qwindowsysteminterface.h>
#include <time.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;
using ExplorerScroll::Area;
using ExplorerScroll::Choice;

namespace {
double cpuMs() { timespec ts; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6; }
Choice own(int lines, bool page = false, bool smooth = false, int speed = Choice::kNormal) { return {true, lines, page, smooth, speed}; }
}

class WheelScrollTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_;
    using WinPtr = std::unique_ptr<MainWindow>;
    static Settings& st() { return static_cast<Application*>(qApp)->settings(); }
    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
    static QAbstractItemView* listOf(MainWindow& w) { return w.currentPage()->folderView()->childView(); }
    static bool columns(const QAbstractItemView* v) { const auto* l = qobject_cast<const QListView*>(v); return l && l->flow() == QListView::TopToBottom; }
    static QScrollBar* barOf(const QAbstractItemView* v) { return columns(v) ? v->horizontalScrollBar() : v->verticalScrollBar(); }
    static QScrollBar* barOf(MainWindow& w) { return barOf(listOf(w)); }
    static void use(const Choice& c) { st().setWheelScroll(c); static_cast<Application*>(qApp)->updateFromSettings(); }

    static void loaded(MainWindow& w, int rows) {
        for(int i = 0; i < 500 && !(listOf(w)->model() && listOf(w)->model()->rowCount() >= rows); ++i) QTest::qWait(20);
        QTest::qWait(100);
    }
    WinPtr open(const QString& dir, const char* mode, int height = 640) {
        WinPtr w(new MainWindow(fp(dir)));
        w->resize(1000, height);
        w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        w->activateWindow();
        loaded(*w, 1);
        explorerApplyViewMode(w->currentPage(), mode);
        QTest::qWait(60);
        return w;
    }
    // the wheel over a widget, through its window, as the mouse does it
    static void wheel(QWidget* over, int units, Qt::KeyboardModifiers mods = Qt::NoModifier, QPoint pixels = QPoint(), Qt::ScrollPhase phase = Qt::NoScrollPhase, QPoint at = QPoint()) {
        QWidget* top = over->window();
        if(at.isNull()) at = over->rect().center();
        QTest::wheelEvent(top->windowHandle(), over->mapTo(top, at), mods & Qt::AltModifier ? QPoint(units, 0) : QPoint(0, units), pixels, mods, phase);
    }
    static void wheel(MainWindow& w, int units) { wheel(listOf(w)->viewport(), units); }
    static int timersOf(MainWindow& w) { return int(QAbstractEventDispatcher::instance()->registeredTimers(Area::of(listOf(w))).size()); }
    static QJsonObject measured() { QFile f(QStringLiteral(WHEEL_SCROLL_JSON)); return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject(); }

    // the rows on the screen, as the widgets lay them out: [top, bottom[ of every row that is whole, in px of the viewport
    static QList<QPair<int, int>> wholeRows(const QAbstractItemView* v) {
        QList<QPair<int, int>> rows;
        const bool side = columns(v), details = qobject_cast<const QTreeView*>(v);
        const int extent = side ? v->viewport()->width() : v->viewport()->height();
        for(int i = 0; i < v->model()->rowCount(); ++i) {
            QRect r = v->visualRect(v->model()->index(i, 0));
            if(details) r.adjust(0, 2, 0, -2);   // the plate
            const QPair<int, int> row = side ? qMakePair(r.left(), r.right() + 1) : qMakePair(r.top(), r.bottom() + 1);
            if(row.first >= 0 && row.second <= extent && !rows.contains(row)) rows << row;
        }
        return rows;
    }
    QString many() const { return fixture_.filePath(u"many"_s); }
    QString other() const { return fixture_.filePath(u"other"_s); }
    QString photos() const { return fixture_.filePath(u"photos"_s); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        QDir d(fixture_.path());
        for(const char* n : {"many", "other"}) {
            QVERIFY(d.mkdir(QString::fromLatin1(n)));
            for(int i = 0; i < 600; ++i) { QFile f(d.filePath(u"%1/arquivo %2.txt"_s.arg(QString::fromLatin1(n)).arg(i, 4, 10, QLatin1Char('0')))); QVERIFY(f.open(QIODevice::WriteOnly)); }
        }
    }
    void init() { ExplorerFolderViews::instance()->clear(); use({}); }

    // ---- the rule, against every position measured ----------------------------------------------------------------------------------------
    void theRuleGivesTheMeasuredPositions() {
        const QJsonObject m = measured();
        QStringList wrong;
        int checked = 0;
        const auto sequences = m.value(u"sequences"_s).toArray();
        for(const auto& v : sequences) {
            const QJsonObject s = v.toObject();
            const QString mode = s.value(u"mode"_s).toString();
            if(mode == u"list") continue;
            const QJsonObject g = m.value(u"modes"_s).toObject().value(mode).toObject();
            const int margin = g.value(u"margin"_s).toInt(), item = g.value(u"item"_s).toInt(), pitch = g.value(u"pitch"_s).toInt(), lines = s.value(u"lines"_s).toInt();
            const ExplorerScroll::Units units{200, [=](int i) { return margin + i * pitch; }, [=](int i) { return margin + i * pitch + item; }};
            const QJsonArray at = s.value(u"positions"_s).toArray();
            const bool end = (at.size() > 1 && at.last() == at.at(at.size() - 2) && at.last().toInt() > 0) || s.contains(u"end"_s);   // the last notch did nothing
            for(int i = 1; i < at.size(); ++i) {
                const int from = at.at(i - 1).toInt(), to = at.at(i).toInt();
                // positions and heights were read to the px: a row can be a px in or out of the screen
                int got = 0;
                for(const int more : {1, 0, 2}) {
                    got = ExplorerScroll::destination(units, from, s.value(u"extent"_s).toInt() + more, end ? at.last().toInt() : 1000000, s.value(u"down"_s).toBool() ? 1 : -1, own(qMax(1, lines), lines < 0));
                    if(qAbs(got - to) <= 2) break;
                }
                ++checked;
                if(qAbs(got - to) > 2) wrong << u"%1, %2 px high, %3 lines: %4 -> %5, Windows %6"_s.arg(mode).arg(s.value(u"extent"_s).toInt()).arg(lines).arg(from).arg(got).arg(to);
            }
        }
        qInfo("%d steps", checked);
        QVERIFY(checked > 150);
        QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(u"\n"_s)));
    }
    // the List: a column a notch whatever its width, and all the whole ones for a screen
    void aColumnEndsUpAtTheLeft() {
        const QList<int> left{12, 159, 294, 429, 566, 700, 850};
        const ExplorerScroll::Units units{int(left.size()) * 10, [=](int i) { return left.at(i / 10); }, [=](int i) { return i / 10 + 1 < left.size() ? left.at(i / 10 + 1) : 990; }, true};
        const auto go = [&](int from, int notches, const Choice& c = {}) { return ExplorerScroll::destination(units, from, 300, 690, notches, c); };
        QCOMPARE(go(0, 1), 159);
        QCOMPARE(go(159, 1), 294);
        QCOMPARE(go(159, 2), 429);
        QCOMPARE(go(159, 1, own(10)), 294);
        QCOMPARE(go(159, 1, own(3, true)), 429);
        QCOMPARE(go(566, 1), 690);
        QCOMPARE(go(690, 1), 690);
        QCOMPARE(go(690, -1), 566);
        QCOMPARE(go(159, -1), 0);
        QCOMPARE(go(0, -1), 0);
    }
    void partsOfANotchAddUpAsMeasured() {
        const auto table = measured().value(u"fractions"_s).toArray();
        QVERIFY(table.size() >= 8);
        for(const auto& v : table) {
            ExplorerScroll::Notches n;
            const auto send = v.toObject().value(u"send"_s).toArray(), want = v.toObject().value(u"notches"_s).toArray();
            for(int i = 0; i < send.size(); ++i) QCOMPARE(n.feed(send.at(i).toInt()), want.at(i).toInt());
        }
    }

    // ---- a folder ---------------------------------------------------------------------------------------------------------------------------
    void aNotchInAFolder_data() {
        QTest::addColumn<QByteArray>("mode");
        QTest::addColumn<int>("height");
        for(const int h : {640, 420}) for(const char* m : {"xl", "l", "m", "s", "list", "details"}) QTest::newRow(qPrintable(u"%1 %2"_s.arg(QLatin1String(m)).arg(h))) << QByteArray(m) << h;
    }
    void aNotchInAFolder() {
        QFETCH(QByteArray, mode); QFETCH(int, height);
        auto w = open(many(), mode.constData(), height);
        auto* list = listOf(*w);
        auto* bar = barOf(*w);
        QVERIFY(bar->maximum() > 0);
        const bool side = columns(list);
        const int extent = side ? list->viewport()->width() : list->viewport()->height();
        const auto pitch = [&] { int a = -1, b = -1; for(int i = 0; b < 0; ++i) { const QRect r = list->visualRect(list->model()->index(i, 0)); const int at = side ? r.left() : r.top(); if(a < 0) a = at; else if(at > a) b = at; } return b - a; }();
        const int step = side ? 1 : qMax(1, qMin(3, int(wholeRows(list).size()) - 1));   // rows, as on Windows
        int before = bar->value();
        for(int i = 0; i < 4; ++i) {
            wheel(*w, -120);
            const int now = bar->value();   // at once: no frame in between, nothing running
            QCOMPARE(timersOf(*w), 0);
            const auto rows = wholeRows(list);
            QVERIFY(!rows.isEmpty() || step == 1);
            if(i > 0) QCOMPARE(now - before, step * pitch);
            else QVERIFY2(now > before && now - before <= step * pitch + 4, qPrintable(QString::number(now)));
            if(!rows.isEmpty()) { if(side) QCOMPARE(rows.first().first, 0); else QCOMPARE(rows.last().second, extent); }
            before = now;
        }
        for(int i = 0; bar->value() > 0 && i < 12; ++i) {
            wheel(*w, 120);
            const int now = bar->value();
            const auto rows = wholeRows(list);
            if(now > 0 && !rows.isEmpty()) QCOMPARE(rows.first().first, 0);
            if(i > 0 && now > 0) QCOMPARE(before - now, step * pitch);
            QVERIFY(now < before);
            before = now;
        }
        QCOMPARE(bar->value(), 0);
        wheel(*w, 120);
        QCOMPARE(bar->value(), 0);
        QTest::qWait(400);   // (what libfm used to do came later)
        QCOMPARE(bar->value(), 0);
        bar->setValue(bar->maximum() - 5);
        wheel(*w, -120);
        QCOMPARE(bar->value(), bar->maximum());
        wheel(*w, -120);
        QCOMPARE(bar->value(), bar->maximum());
    }
    // In one event as in several, also when they come faster than the frames
    void fastNotchesAddUp() {
        auto w = open(many(), "details");
        auto* bar = barOf(*w);
        wheel(*w, -120);
        const int start = bar->value();
        for(int i = 0; i < 6; ++i) wheel(*w, -120);
        QCOMPARE(bar->value(), start + 18 * 28);
        wheel(*w, -360);
        QCOMPARE(bar->value(), start + 27 * 28);
        const int whole = int(wholeRows(listOf(*w)).size());
        wheel(*w, -120 * 50);   // never more than what is on the screen, less a row
        QCOMPARE(bar->value(), start + (27 + whole - 1) * 28);
    }
    void theModifiersAndTheTilt() {
        auto w = open(many(), "details");
        auto* bar = barOf(*w);
        wheel(*w, -120);
        int at = bar->value();
        for(const auto mods : {Qt::ShiftModifier, Qt::AltModifier}) {
            wheel(listOf(*w)->viewport(), -120, mods);
            QCOMPARE(bar->value(), at += 84);
        }
        const int across = listOf(*w)->horizontalScrollBar()->value();
        QTest::wheelEvent(w->windowHandle(), listOf(*w)->viewport()->mapTo(w.get(), QPoint(100, 100)), QPoint(-120, 0));
        QCOMPARE(bar->value(), at);
        QVERIFY(listOf(*w)->horizontalScrollBar()->maximum() > 0 || listOf(*w)->horizontalScrollBar()->value() == across);
        explorerApplyViewMode(w->currentPage(), "list");
        QTest::qWait(100);
        wheel(*w, -120);
        at = barOf(*w)->value();
        QVERIFY(at > 0);
        QTest::wheelEvent(w->windowHandle(), listOf(*w)->viewport()->mapTo(w.get(), QPoint(100, 100)), QPoint(-120, 0));
        QTest::qWait(400);
        QCOMPARE(barOf(*w)->value(), at);
    }
    // the header, its empty part and the scroll bar scroll the list as well; the focus does not matter
    void thePointerDecides() {
        auto w = open(many(), "details");
        auto* tree = qobject_cast<QTreeView*>(listOf(*w));
        auto* bar = barOf(*w);
        wheel(*w, -120);
        int at = bar->value();
        for(QWidget* over : {tree->header()->viewport(), static_cast<QWidget*>(bar)}) {
            wheel(over, -120);
            QCOMPARE(bar->value(), at += 84);
        }
    }

    // ---- which device ----------------------------------------------------------------------------------------------------------------------
    // On X11 with libinput a plain wheel says pixelDelta 120 a notch
    void aMouseWithPixelDeltasIsAMouse() {
        auto w = open(many(), "details");
        auto* bar = barOf(*w);
        wheel(*w, -120);
        const int at = bar->value();
        wheel(listOf(*w)->viewport(), -120, Qt::NoModifier, QPoint(0, -120));
        QCOMPARE(bar->value(), at + 84);
        wheel(listOf(*w)->viewport(), -60, Qt::NoModifier, QPoint(0, -60));
        QCOMPARE(bar->value(), at + 84);
        wheel(listOf(*w)->viewport(), -60, Qt::NoModifier, QPoint(0, -60));
        QCOMPARE(bar->value(), at + 168);
    }
    void aTouchpadFollowsTheFinger() {
        use(own(3, false, true, Choice::kSlow));   // no glide over it either
        auto w = open(many(), "details");
        auto* bar = barOf(*w);
        wheel(listOf(*w)->viewport(), 0, Qt::NoModifier, QPoint(), Qt::ScrollBegin);
        int at = 0;
        for(const int px : {-3, -11, -40, -1, 7}) {
            wheel(listOf(*w)->viewport(), px * 2, Qt::NoModifier, QPoint(0, px), Qt::ScrollUpdate);
            QCOMPARE(bar->value(), at -= px);
            QCOMPARE(timersOf(*w), 0);
        }
        wheel(listOf(*w)->viewport(), 0, Qt::NoModifier, QPoint(), Qt::ScrollEnd);
        QCOMPARE(bar->value(), at);
        // a device that says it is one, without phases and pixels (X11): 120 of the angle are a notch, in as many parts as they come
        QPointingDevice pad(u"Pad"_s, 77, QInputDevice::DeviceType::TouchPad, QPointingDevice::PointerType::Finger, QInputDevice::Capability::Scroll, 2, 3);
        const QPoint local = listOf(*w)->viewport()->mapTo(w.get(), QPoint(100, 100));
        for(int i = 0; i < 12; ++i) {
            QWindowSystemInterface::handleWheelEvent(w->windowHandle(), 1000 + i, &pad, local, w->mapToGlobal(local), QPoint(), QPoint(0, -10));
            QCoreApplication::processEvents();
            QCOMPARE(bar->value(), at + (i + 1) * 7);
        }
    }

    // ---- the user's own numbers ------------------------------------------------------------------------------------------------------------
    void linesAndScreens() {
        auto w = open(many(), "details");
        auto* bar = barOf(*w);
        for(const int lines : {1, 5, 8}) {
            use(own(lines));
            wheel(*w, -120);
            const int at = bar->value();
            wheel(*w, -120);
            QCOMPARE(bar->value() - at, lines * 28);
            QCOMPARE(timersOf(*w), 0);
        }
        use(own(3, true));
        wheel(*w, -120);
        const int at = bar->value(), whole = int(wholeRows(listOf(*w)).size());
        QCOMPARE(wholeRows(listOf(*w)).first().first, 0);
        wheel(*w, -120);
        QCOMPARE(bar->value() - at, whole * 28);
        wheel(*w, 120);
        QCOMPARE(bar->value(), at);
    }
    // The glide: by the clock, straight, exact at the end, and nothing runs after it
    void theGlide_data() {
        QTest::addColumn<int>("speed");
        QTest::addColumn<int>("ms");
        QTest::newRow("slow") << int(Choice::kSlow) << 333;
        QTest::newRow("normal") << int(Choice::kNormal) << measured().value(u"page_glide_ms"_s).toInt();
        QTest::newRow("fast") << int(Choice::kFast) << 83;
    }
    void theGlide() {
        QFETCH(int, speed); QFETCH(int, ms);
        auto w = open(many(), "l");
        auto* bar = barOf(*w);
        wheel(*w, -120);
        const int start = bar->value();
        wheel(*w, -120);
        const int far = bar->value();
        QVERIFY(far > start + 100);
        bar->setValue(start);
        use(own(3, false, true, speed));
        QCOMPARE(ExplorerScroll::glideMs(st().wheelScroll()), ms);
        QList<QPair<qint64, int>> seen;
        QElapsedTimer clock;
        const auto spy = connect(bar, &QScrollBar::valueChanged, this, [&](int v) { seen << qMakePair(clock.elapsed(), v); });
        clock.start();
        wheel(*w, -120);
        QVERIFY(bar->value() < far);
        QCOMPARE(timersOf(*w), 1);
        QTRY_COMPARE(bar->value(), far);
        QTRY_COMPARE(timersOf(*w), 0);
        disconnect(spy);
        QVERIFY(seen.size() >= 2);
        int before = start;
        for(const auto& [t, v] : std::as_const(seen)) {
            QVERIFY(v > before && v <= far);
            before = v;
            if(v < far) QVERIFY2(v <= start + (far - start) * double(t + 2) / ms + 2, qPrintable(u"%1 at %2 ms"_s.arg(v).arg(t)));   // never ahead of the clock
        }
        QVERIFY(seen.last().first >= ms - 1);
    }
    void aSlowMachineArrivesInTime() {
        use(own(3, false, true));
        auto w = open(many(), "details");
        auto* bar = barOf(*w);
        wheel(*w, -120);
        QTRY_COMPARE(timersOf(*w), 0);
        const int at = bar->value();
        int frames = 0;
        const auto spy = connect(bar, &QScrollBar::valueChanged, this, [&] { ++frames; });
        wheel(*w, -120);
        QTest::qSleep(400);   // the thread is busy past the end
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        disconnect(spy);
        QCOMPARE(bar->value(), at + 84);
        QCOMPARE(frames, 1);
        QCOMPARE(timersOf(*w), 0);
    }
    void notchesDuringTheGlideAddUpAndTurnBack() {
        use(own(3, false, true));
        auto w = open(many(), "details");
        auto* bar = barOf(*w);
        wheel(*w, -120);
        QTRY_COMPARE(timersOf(*w), 0);
        const int at = bar->value();
        for(int i = 0; i < 5; ++i) { wheel(*w, -120); QTest::qWait(25); }
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(bar->value(), at + 5 * 84);
        // back in the middle: from where it was led to, as the jumps
        use(own(3));
        wheel(*w, -120); wheel(*w, 120);
        const int want = bar->value();
        bar->setValue(at + 5 * 84);
        use(own(3, false, true));
        wheel(*w, -120); QTest::qWait(30); wheel(*w, 120);
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(bar->value(), want);
    }

    // ---- what comes in between -------------------------------------------------------------------------------------------------------------
    void somethingElseDuringTheGlide() {
        use(own(8, false, true, Choice::kSlow));
        auto w = open(many(), "details");
        auto* bar = barOf(*w);
        const auto going = [&] { wheel(*w, -120); QTest::qWait(60); return timersOf(*w) == 1; };
        // the bar is moved
        QVERIFY(going());
        bar->setValue(3000);
        QCOMPARE(timersOf(*w), 0);
        QTest::qWait(400);
        QCOMPARE(bar->value(), 3000);
        // a press: what is under the pointer stays there
        QVERIFY(going());
        const int here = bar->value();
        QTest::mouseClick(listOf(*w)->viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(60, 100));
        QCOMPARE(timersOf(*w), 0);
        QTest::qWait(400);
        QCOMPARE(bar->value(), here);
        // the keyboard starts from the end of it
        listOf(*w)->setFocus();
        QVERIFY(going());
        QTest::keyClick(listOf(*w), Qt::Key_End);
        QVERIFY(bar->value() >= bar->maximum() - 1);   // (Qt shows the last row, a px short of the end)
        QTest::keyClick(listOf(*w), Qt::Key_Home);
        QTest::qWait(400);
        QCOMPARE(bar->value(), 0);
        QCOMPARE(timersOf(*w), 0);
        // the choice changes
        QVERIFY(going());
        use({});
        wheel(*w, -120);
        QCOMPARE(timersOf(*w), 0);
        const int at = bar->value();
        QTest::qWait(400);
        QCOMPARE(bar->value(), at);
    }
    void anotherFolderDuringTheGlide() {
        use(own(8, false, true, Choice::kSlow));
        auto w = open(many(), "details");
        wheel(*w, -120);
        QTest::qWait(60);
        QCOMPARE(timersOf(*w), 1);
        w->chdir(fp(other()));
        QTRY_COMPARE(listOf(*w)->model()->rowCount(), 600);
        QTest::qWait(500);
        QCOMPARE(barOf(*w)->value(), 0);
        QCOMPARE(timersOf(*w), 0);
    }
    void anotherModeTabOrWindowDuringTheGlide() {
        use(own(8, false, true, Choice::kSlow));
        auto w = open(many(), "details");
        const auto go = [&] { wheel(*w, -120); QTest::qWait(60); return timersOf(*w) == 1; };
        QVERIFY(go());
        explorerApplyViewMode(w->currentPage(), "l");   // another list
        QTest::qWait(500);
        QCOMPARE(barOf(*w)->value(), 0);
        QVERIFY(go());
        explorerApplyViewMode(w->currentPage(), "list");   // the same list, laid out in columns
        QTest::qWait(500);
        QCOMPARE(barOf(*w)->value(), 0);
        QCOMPARE(timersOf(*w), 0);
        // the tab goes out of sight: it is at the end when it comes back
        explorerApplyViewMode(w->currentPage(), "details");
        QTest::qWait(60);
        QVERIFY(go());
        QPointer<QAbstractItemView> list = listOf(*w);
        w->hide();
        QCOMPARE(int(QAbstractEventDispatcher::instance()->registeredTimers(Area::of(list)).size()), 0);
        QVERIFY(barOf(list)->value() >= 28);
        QCOMPARE(wholeRows(list).last().second, list->viewport()->height());
    }
    void theListGetsShorterDuringTheGlide() {
        const QString dir = fixture_.filePath(u"short"_s);
        QDir().mkpath(dir);
        for(int i = 0; i < 60; ++i) { QFile f(dir + u"/f%1"_s.arg(i, 2, 10, QLatin1Char('0'))); QVERIFY(f.open(QIODevice::WriteOnly)); }
        use(own(20, false, true, Choice::kSlow));
        auto w = open(dir, "details");
        auto* bar = barOf(*w);
        wheel(*w, -120);
        for(int i = 25; i < 60; ++i) QFile::remove(dir + u"/f%1"_s.arg(i, 2, 10, QLatin1Char('0')));
        QTRY_COMPARE(listOf(*w)->model()->rowCount(), 25);
        QTRY_COMPARE(timersOf(*w), 0);
        QVERIFY(bar->value() <= bar->maximum());
    }
    void ctrlDuringTheGlideCountsFromItsEnd() {
        const auto zoomed = [&](const Choice& c) {
            use(c);
            ExplorerFolderViews::instance()->clear();
            auto w = open(many(), "l");
            for(int i = 0; i < 4; ++i) wheel(*w, -120);
            wheel(listOf(*w)->viewport(), -120, Qt::ControlModifier);
            QTest::qWait(500);
            return barOf(*w)->value();
        };
        const int jumped = zoomed(own(3));
        QVERIFY(jumped > 0);
        QCOMPARE(zoomed(own(3, false, true, Choice::kSlow)), jumped);
    }
    void aNameBeingEditedKeepsTheList() {
        auto w = open(many(), "details");
        auto* list = listOf(*w);
        list->setFocus();
        list->setCurrentIndex(list->model()->index(2, 0));
        list->edit(list->model()->index(2, 0));
        const auto* delegate = qobject_cast<Fm::FolderItemDelegate*>(list->itemDelegateForColumn(0));
        QTRY_VERIFY(delegate->hasEditor());
        wheel(*w, -120);
        QCOMPARE(barOf(*w)->value(), 0);
        QVERIFY(delegate->hasEditor());
        QTest::keyClick(list->findChild<QLineEdit*>(), Qt::Key_Escape);
        QTRY_VERIFY(!delegate->hasEditor());
        wheel(*w, -120);
        QVERIFY(barOf(*w)->value() > 0);
    }
    void aSelectionRectangleGrowsWithTheWheel() {
        auto w = open(many(), "l");
        auto* list = listOf(*w);
        const QRect r = list->visualRect(list->model()->index(0, 0));
        const QPoint from(list->viewport()->width() - 4, 2), to(r.center().x(), r.center().y());
        QVERIFY(!explorerItemAt(list, from).isValid());
        QWindow* window = w->windowHandle();
        const auto at = [&](QPoint p) { return list->viewport()->mapTo(w.get(), p); };
        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, at(from));
        for(const QPoint p : {from + QPoint(-20, 10), to}) { QCursor::setPos(w->mapToGlobal(at(p))); QTest::mouseMove(window, at(p)); }
        QTest::qWait(50);
        const auto selected = [&] { return int(list->selectionModel()->selectedIndexes().size()); };
        const int before = selected();
        QVERIFY(before > 0);
        QTest::wheelEvent(window, at(to), QPoint(0, -120));
        QVERIFY(barOf(*w)->value() > 0);
        for(int i = 0; i < 3; ++i) QTest::wheelEvent(window, at(to), QPoint(0, -120));
        QVERIFY2(selected() > before, qPrintable(u"%1 then %2"_s.arg(before).arg(selected())));
        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, at(to));
    }

    // CPU of a notch, painting included: WHEEL_BENCH=<folder> [WHEEL_BENCH_NOTCHES=30]
    void bench() {
        const QString dir = qEnvironmentVariable("WHEEL_BENCH");
        if(dir.isEmpty()) QSKIP("set WHEEL_BENCH");
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"wheel-scroll-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    WheelScrollTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_wheelscroll.moc"
