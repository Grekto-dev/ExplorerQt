// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The mouse wheel without Ctrl (docs/fidelity/wheel-scroll.md). Real wheel events through the native window (QTest::wheelEvent), real windows, offscreen.
// wheel-scroll.json holds what was measured on Windows 11; the rule and the lists of the application are checked against it.
#include "application.h"
#include "explorercomputerpage.h"
#include "explorercontent.h"
#include "explorerdetailspane.h"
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
#include <libfm-qt6/core/bookmarks.h>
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
#include <QStringListModel>
#include <QTreeView>
#include <QWindow>
#include <QtTest>
#include <qpa/qwindowsysteminterface.h>
#include <sys/inotify.h>
#include <time.h>
#include <unistd.h>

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
    int steps_ = 0, moved_ = 0;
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
        QCOMPARE(listOf(*w)->horizontalScrollBar()->value(), across);
        w->resize(620, 640);   // the columns are wider than the list now
        QTRY_VERIFY(listOf(*w)->horizontalScrollBar()->maximum() > 20);
        QTest::wheelEvent(w->windowHandle(), listOf(*w)->viewport()->mapTo(w.get(), QPoint(100, 100)), QPoint(-120, 0));
        QVERIFY(listOf(*w)->horizontalScrollBar()->value() > 0);
        QCOMPARE(bar->value(), at);
        w->resize(1000, 640);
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
        QTest::newRow("slow") << int(Choice::kSlow) << 334;
        QCOMPARE(ExplorerScroll::glideMs({}), 0);   // as on Windows: the lists jump, the newer pages glide
        QCOMPARE(ExplorerScroll::glideMs({}, true), measured().value(u"pages"_s).toObject().value(u"glide_ms"_s).toInt());
        QCOMPARE(ExplorerScroll::kPagePart, measured().value(u"pages"_s).toObject().value(u"part_of_height"_s).toDouble());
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
        QTest::keyClick(listOf(*w), Qt::Key_Shift);
        QCOMPARE(timersOf(*w), 0);
        QCOMPARE(wholeRows(listOf(*w)).last().second, listOf(*w)->viewport()->height());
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
        auto shown = open(other(), "details");   // loaded already: its rows are there at once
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
    void otherContentOfTheSameLengthDuringTheGlide() {   // nothing moves the bar then
        use(own(8, false, true, Choice::kSlow));
        QStringList names;
        for(int i = 0; i < 600; ++i) names << QString::number(i);
        QStringListModel model(names);
        QListView list;
        list.setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        list.setModel(&model);
        list.resize(300, 400);
        Area::watch(&list);
        list.show();
        QVERIFY(QTest::qWaitForWindowExposed(&list));
        wheel(list.viewport(), -120);
        QTest::qWait(60);
        QVERIFY(Area::of(&list)->gliding());
        model.setStringList(names);
        QVERIFY(!Area::of(&list)->gliding());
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
    void theEndComesNearerWhileItGlidesBack() {
        use(own(8, false, true, Choice::kSlow));
        auto w = open(many(), "details");
        auto* bar = barOf(*w);
        bar->setValue(bar->maximum());
        wheel(*w, 120);
        QTest::qWait(30);
        const int far = bar->maximum();
        w->resize(w->width(), w->height() + 80);
        QCoreApplication::sendPostedEvents();
        QCOMPARE(bar->maximum(), far - 80);
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(wholeRows(listOf(*w)).first().first, 0);
        QVERIFY(bar->value() < far - 180);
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

    // ---- a page: PageDown, PageUp, the track of the scroll bar -------------------------------------------------------------------------------
private:
    static int selectedRows(QAbstractItemView* v) { QSet<int> rows; for(const auto& i : v->selectionModel()->selectedIndexes()) rows.insert(i.row()); return int(rows.size()); }
    static void focusRow(QAbstractItemView* v, int row) { v->window()->activateWindow(); (void)QTest::qWaitForWindowActive(v->window()); v->setFocus(); v->selectionModel()->setCurrentIndex(v->model()->index(row, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows); }
    // through the window system: Qt asks it whether Shift is held
    static void press(QAbstractItemView* v, Qt::Key key, Qt::KeyboardModifiers mods = {}) { QTest::keyClick(v->window()->windowHandle(), key, mods); }
    static QPoint inTheTrack(const QScrollBar* bar, bool after) {
        const bool across = bar->orientation() == Qt::Horizontal;
        const int length = across ? bar->width() : bar->height(), at = after ? length - 40 : 40;
        return across ? QPoint(at, bar->height() / 2) : QPoint(bar->width() / 2, at);
    }
private Q_SLOTS:
    void aPageKeyInDetails() {
        auto w = open(many(), "details");
        auto* list = listOf(*w);
        auto* bar = barOf(*w);
        const int whole = int(wholeRows(list).size());
        const auto row = [&] { return list->currentIndex().row(); };
        focusRow(list, 0);
        press(list, Qt::Key_PageDown);   // only the focus, to the last whole row
        QCOMPARE(row(), whole - 1);
        QCOMPARE(selectedRows(list), 1);
        QTest::qWait(250);
        QCOMPARE(bar->value(), 0);
        QElapsedTimer clock;
        clock.start();
        press(list, Qt::Key_PageDown);
        QCOMPARE(row(), 2 * (whole - 1));          // at once
        QCOMPARE(selectedRows(list), 1);
        QVERIFY(list->selectionModel()->isRowSelected(row(), {}));
        QCOMPARE(timersOf(*w), 1);
        QCOMPARE(bar->value(), 0);                 // the list comes after it
        QTRY_COMPARE(timersOf(*w), 0);
        QVERIFY(clock.elapsed() >= 166);
        QCOMPARE(list->visualRect(list->currentIndex()).bottom(), wholeRows(list).last().second + 1);
        QCOMPARE(wholeRows(list).last().second, list->viewport()->height());
        const int one = bar->value();
        for(int i = 0; i < 3; ++i) { press(list, Qt::Key_PageDown); QTest::qWait(60); }   // they add up
        QCOMPARE(row(), 5 * (whole - 1));
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(bar->value(), one + 3 * (whole - 1) * 28);
        const int four = bar->value();
        press(list, Qt::Key_PageDown);   // the wheel on the way: to another place, from the end of the page
        QTest::qWait(30);
        wheel(*w, -120);
        QCOMPARE(timersOf(*w), 1);
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(bar->value(), four + (whole - 1 + 3) * 28);
        press(list, Qt::Key_PageUp);     // up: the first whole row, then a page
        QTest::qWait(250);
        QCOMPARE(bar->value(), four + (whole + 2) * 28);
        QCOMPARE(list->visualRect(list->currentIndex()).top() + 2, wholeRows(list).first().first);
        const int top = row();
        press(list, Qt::Key_PageUp);
        QCOMPARE(row(), top - (whole - 1));
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(wholeRows(list).first().first, 0);
        QCOMPARE(list->visualRect(list->currentIndex()).top(), -2);
        for(const auto key : {Qt::Key_End, Qt::Key_Home, Qt::Key_Down}) {   // these jump
            press(list, key);
            QCOMPARE(timersOf(*w), 0);
        }
        for(int i = 0; i < 60; ++i) press(list, Qt::Key_PageDown);
        QCOMPARE(row(), 599);
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(bar->value(), bar->maximum());
        for(int i = 0; i < 60; ++i) press(list, Qt::Key_PageUp);
        QCOMPARE(row(), 0);
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(bar->value(), 0);
    }
    void aPageKeyAndTheSelection_data() {
        QTest::addColumn<QByteArray>("mode");
        for(const char* m : {"details", "l", "m", "tiles", "content", "s", "list"}) QTest::newRow(m) << QByteArray(m);
    }
    void aPageKeyAndTheSelection() {
        QFETCH(QByteArray, mode);
        auto w = open(many(), mode.constData());
        auto* list = listOf(*w);
        auto* bar = barOf(*w);
        const auto row = [&] { return list->currentIndex().row(); };
        focusRow(list, 1);
        press(list, Qt::Key_PageDown, Qt::ShiftModifier);
        const int first = row();
        QVERIFY(first > 1);
        QCOMPARE(bar->value(), 0);
        QCOMPARE(selectedRows(list), first);           // 1 ... first
        press(list, Qt::Key_PageDown, Qt::ShiftModifier);
        const int second = row();
        QVERIFY(second > first);
        QCOMPARE(selectedRows(list), second);          // before the list has moved
        QCOMPARE(timersOf(*w), 1);
        QCOMPARE(bar->value(), 0);
        QCoreApplication::processEvents();             // libfm scrolls to the current item here, in List and small icons
        QCOMPARE(timersOf(*w), 1);
        QTRY_COMPARE(timersOf(*w), 0);
        const int there = bar->value();
        QVERIFY(there > 0);
        QVERIFY(list->viewport()->rect().contains(list->visualRect(list->currentIndex()).center()));
        QTest::qWait(100);
        QCOMPARE(bar->value(), there);
        QVERIFY(!bar->signalsBlocked());
        press(list, Qt::Key_PageUp, Qt::ShiftModifier);
        press(list, Qt::Key_PageUp, Qt::ShiftModifier);
        QCOMPARE(selectedRows(list), qAbs(row() - 1) + 1);
        QTRY_COMPARE(timersOf(*w), 0);
        press(list, Qt::Key_Down, Qt::ShiftModifier);  // Qt goes on from the same place
        QVERIFY(list->selectionModel()->isSelected(list->model()->index(1, 0)));
        QCOMPARE(selectedRows(list), qAbs(row() - 1) + 1);
        press(list, Qt::Key_PageDown);       // without Shift: one
        QCOMPARE(selectedRows(list), 1);
        QVERIFY(list->selectionModel()->isSelected(list->currentIndex()));
    }
    // Ctrl moves the current item alone. (In the main window Ctrl+PageDown is the next tab.)
    void aPageKeyInTheOpenDialog() {
        ExplorerFdParts parts;
        parts.resize(700, 420);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.setDirectory(many());
        auto* list = parts.view()->childView();
        QTRY_VERIFY(list->model() && list->model()->rowCount() == 600);
        QTest::qWait(100);
        focusRow(list, 0);
        press(list, Qt::Key_PageDown, Qt::ControlModifier);   // one file only is to be opened
        QCOMPARE(selectedRows(list), 1);
        QVERIFY(list->selectionModel()->isSelected(list->currentIndex()));
        list->setSelectionMode(QAbstractItemView::ExtendedSelection);
        focusRow(list, 0);
        const auto timers = [&] { return int(QAbstractEventDispatcher::instance()->registeredTimers(Area::of(list)).size()); };
        const int whole = int(wholeRows(list).size());
        for(int i = 1; i <= 2; ++i) {
            press(list, Qt::Key_PageDown, Qt::ControlModifier);
            QCOMPARE(list->currentIndex().row(), i * (whole - 1));
            QVERIFY(list->selectionModel()->isRowSelected(0, {}));
            QCOMPARE(selectedRows(list), 1);
        }
        QCOMPARE(timers(), 1);
        QTRY_COMPARE(timers(), 0);
        QCOMPARE(wholeRows(list).last().second, list->viewport()->height());
    }
    void theTrackOfTheScrollBar() {
        auto w = open(many(), "details");
        auto* list = listOf(*w);
        auto* bar = barOf(*w);
        const int whole = int(wholeRows(list).size());
        QElapsedTimer clock;
        clock.start();
        QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, inTheTrack(bar, true));
        QCOMPARE(timersOf(*w), 1);
        QCOMPARE(bar->value(), 0);
        QTRY_COMPARE(timersOf(*w), 0);
        QVERIFY(clock.elapsed() >= 166);
        QCOMPARE(wholeRows(list).first().first, 0);              // the next row at the top
        const int one = bar->value();
        QVERIFY(qAbs(one - whole * 28) <= 8);                    // (with the margin above the first row)
        for(int i = 0; i < 2; ++i) QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, inTheTrack(bar, true));
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(bar->value(), one + 2 * whole * 28);
        // held: the second page after 440 ms, then one after the other
        const auto repeats = [&] { QList<int> ms; for(const auto& t : QAbstractEventDispatcher::instance()->registeredTimers(bar)) ms << int(t.interval); return ms; };
        const int from = bar->value();
        QTest::mousePress(bar, Qt::LeftButton, Qt::NoModifier, inTheTrack(bar, true));
        QVERIFY(repeats().contains(440));
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(bar->value(), from + whole * 28);
        QTRY_VERIFY(bar->value() > from + 3 * whole * 28);
        QTest::mouseRelease(bar, Qt::LeftButton, Qt::NoModifier, inTheTrack(bar, true));
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(wholeRows(list).first().first, 0);
        QCOMPARE((bar->value() - one) % (whole * 28), 0);
        const int before = bar->value();
        QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, QPoint(bar->width() / 2, 20));
        QTRY_COMPARE(timersOf(*w), 0);
        QCOMPARE(bar->value(), before - whole * 28);
        // columns
        explorerApplyViewMode(w->currentPage(), "list");
        QTest::qWait(100);
        auto* across = barOf(*w);
        QCOMPARE(across->orientation(), Qt::Horizontal);
        across->setValue(0);
        QTest::mouseClick(across, Qt::LeftButton, Qt::NoModifier, inTheTrack(across, true));
        QCOMPARE(timersOf(*w), 1);
        QTRY_COMPARE(timersOf(*w), 0);
        QVERIFY(across->value() > listOf(*w)->viewport()->width() / 3 && across->value() <= listOf(*w)->viewport()->width());
    }
    void aPageFollowsTheChoice() {
        auto w = open(many(), "details");
        auto* list = listOf(*w);
        auto* bar = barOf(*w);
        const int whole = int(wholeRows(list).size());
        use(own(3));                               // not smooth
        focusRow(list, whole - 1);
        press(list, Qt::Key_PageDown);
        QCOMPARE(timersOf(*w), 0);
        const int at = bar->value();
        QVERIFY(at > 0);
        QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, inTheTrack(bar, true));
        QCOMPARE(timersOf(*w), 0);
        QVERIFY(bar->value() > at);
        use(own(3, false, true, Choice::kSlow));
        QElapsedTimer clock;
        clock.start();
        QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, inTheTrack(bar, true));
        QCOMPARE(timersOf(*w), 1);
        QTRY_COMPARE(timersOf(*w), 0);
        QVERIFY(clock.elapsed() >= 333);
    }

    // ---- the other areas ----------------------------------------------------------------------------------------------------------------------
    // Rows of 32 px: 96 a notch, and the 6 px above the first one with the first
    void theNavigationPane() {
        bookmarks();
        auto w = open(many(), "details", 420);
        QTreeView* tree = explorerNavTree(w->findChild<Fm::SidePane*>());
        QVERIFY(tree);
        auto* bar = tree->verticalScrollBar();
        QTRY_VERIFY(bar->maximum() > 110);
        const int list = barOf(*w)->value();
        const QModelIndex fourth = tree->indexBelow(tree->indexBelow(tree->indexBelow(tree->model()->index(0, 0))));
        wheel(tree->viewport(), -120);
        QCOMPARE(int(QAbstractEventDispatcher::instance()->registeredTimers(Area::of(tree)).size()), 0);
        if(bar->value() < bar->maximum()) QCOMPARE(tree->visualRect(fourth).bottom() + 1, 32);   // the fourth row is at the top
        QVERIFY(bar->value() >= 102);
        for(int i = 0; i < 9; ++i) wheel(tree->viewport(), -120);
        QCOMPARE(bar->value(), bar->maximum());
        for(int i = 0; i < 9; ++i) wheel(tree->viewport(), 120);
        QCOMPARE(bar->value(), 0);
        QCOMPARE(barOf(*w)->value(), list);   // only the pane under the pointer
        wheel(*w, -120);
        QVERIFY(barOf(*w)->value() > 0);
        QCOMPARE(bar->value(), 0);
    }
    // 15 % of the height a notch, any part of it, gliding; back from where it is
private:
    void bookmarks() {   // enough of them for a scroll bar
        if(Fm::Bookmarks::globalInstance()->items().size() >= 20) return;
        for(int i = 0; i < 30; ++i) {
            QVERIFY(QDir(fixture_.path()).mkdir(u"b%1"_s.arg(i)));
            Fm::Bookmarks::globalInstance()->insert(fp(fixture_.filePath(u"b%1"_s.arg(i))), u"Favorito %1"_s.arg(i), 0);
        }
    }
    void aPage(QAbstractScrollArea* area) {
        auto* bar = area->verticalScrollBar();
        const int extent = area->viewport()->height();
        QVERIFY2(bar->maximum() > extent / 2, qPrintable(QString::number(bar->maximum())));
        const auto timers = [&] { return int(QAbstractEventDispatcher::instance()->registeredTimers(Area::of(area)).size()); };
        const auto px = [&](double notches) { return qRound(0.15 * extent * notches); };
        bar->setValue(0);
        QElapsedTimer clock;
        clock.start();
        wheel(area->viewport(), -120);
        QCOMPARE(timers(), 1);
        QTRY_COMPARE(timers(), 0);
        QVERIFY(clock.elapsed() >= 259);
        QCOMPARE(bar->value(), px(1));
        wheel(area->viewport(), -40);
        QTRY_COMPARE(timers(), 0);
        QCOMPARE(bar->value(), px(1 + 1 / 3.));
        for(int i = 0; i < 160; ++i) wheel(area->viewport(), -1);   // a fine wheel loses nothing
        QTRY_COMPARE(timers(), 0);
        QVERIFY(qAbs(bar->value() - px(1 + 2 * 2 / 3. + 1 / 3.)) <= 1);
        bar->setValue(0);
        for(int i = 0; i < 3; ++i) { wheel(area->viewport(), -120); QTest::qWait(30); }
        const int here = bar->value();
        QVERIFY(here > 0);
        wheel(area->viewport(), 120);   // back
        QTRY_COMPARE(timers(), 0);
        QVERIFY2(bar->value() <= here && bar->value() >= qMax(0, here - px(1) - 1), qPrintable(u"%1 from %2"_s.arg(bar->value()).arg(here)));
        // the user's own numbers
        use(own(2));
        bar->setValue(0);
        wheel(area->viewport(), -120);
        QCOMPARE(timers(), 0);
        QCOMPARE(bar->value(), qMin(bar->maximum(), 2 * bar->singleStep()));
        use(own(2, true));
        bar->setValue(0);
        wheel(area->viewport(), -120);
        QCOMPARE(bar->value(), qMin(bar->maximum(), extent));
        use({});
    }
private Q_SLOTS:
    void home() {
        bookmarks();
        MainWindow w(Fm::FilePath::fromUri("home:///"));
        w.resize(700, 420);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* page = w.findChild<ExplorerHomePage*>();
        QVERIFY(page);
        QTRY_VERIFY(page->verticalScrollBar()->maximum() > 200);
        aPage(page);
    }
    void theDetailsPane() {
        auto w = open(many(), "details", 330);
        st().setDetailsPaneVisible(true);
        auto* pane = w->findChild<ExplorerDetailsPane*>();
        QVERIFY(pane);
        pane->setPaneVisible(true);
        listOf(*w)->selectionModel()->setCurrentIndex(listOf(*w)->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        auto* area = pane->findChild<QScrollArea*>(u"explorerDetailsScroll"_s);
        QTRY_VERIFY(area->verticalScrollBar()->maximum() > 150);
        aPage(area);
        pane->setPaneVisible(false);
    }
    void theListOfTheOpenDialog() {
        ExplorerFdParts parts;
        parts.resize(700, 420);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.setDirectory(many());
        auto* list = parts.view()->childView();
        QTRY_VERIFY(list->model() && list->model()->rowCount() == 600);
        QTest::qWait(100);
        wheel(list->viewport(), -120);
        const int at = list->verticalScrollBar()->value();
        QVERIFY(at > 56 && at <= 84);
        QCOMPARE(wholeRows(list).last().second, list->viewport()->height());
        wheel(list->viewport(), -120);
        QCOMPARE(list->verticalScrollBar()->value(), at + 84);
        QTest::qWait(400);
        QCOMPARE(list->verticalScrollBar()->value(), at + 84);
        QTreeView* tree = explorerNavTree(parts.findChild<Fm::SidePane*>());
        QVERIFY(tree && Area::of(tree));
    }

    // ---- Preferences -------------------------------------------------------------------------------------------------------------------------
private:
    struct Prefs {
        PreferencesDialog dialog{u"display"_s};
        template<class T> T* find(const char* name) const { return dialog.findChild<T*>(QString::fromLatin1(name)); }
        void press(QDialogButtonBox::StandardButton b) { QTest::mouseClick(dialog.findChild<QDialogButtonBox*>()->button(b), Qt::LeftButton); }
        Prefs() { dialog.setAttribute(Qt::WA_DeleteOnClose, false); dialog.show(); (void)QTest::qWaitForWindowExposed(&dialog); }
    };
    static QString conf() { return st().profileDir(st().profileName()) + u"/settings.conf"_s; }
    // the line of the file, not through a QSettings: they share what they hold
    static QString onDisk(const char* key) {
        QFile f(conf());
        if(!f.open(QIODevice::ReadOnly)) return u"?"_s;
        bool group = false;
        const auto lines = f.readAll().split('\n');
        for(const QByteArray& line : lines) {
            if(line.startsWith('[')) group = line == "[FolderView]";
            else if(group && line.startsWith(QByteArray(QByteArray(key) + '='))) return QString::fromUtf8(line.mid(qstrlen(key) + 1));
        }
        return {};
    }
private Q_SLOTS:
    void everyOptionCountsAtOnceInEveryWindow() {
        auto a = open(many(), "details"), b = open(other(), "details");
        const auto notch = [&](MainWindow& w) { barOf(w)->setValue(0); wheel(w, -120); QTRY_COMPARE_WITH_TIMEOUT(timersOf(w), 0, 3000); const int at = barOf(w)->value(); wheel(w, -120); steps_ = timersOf(w); QTRY_COMPARE_WITH_TIMEOUT(timersOf(w), 0, 3000); moved_ = barOf(w)->value() - at; };
        const auto both = [&](int px, bool glides, const char* what) {
            for(MainWindow* w : {a.get(), b.get()}) {
                notch(*w);
                QVERIFY2(moved_ == px && (steps_ == 1) == glides, qPrintable(u"%1: %2 px, %3"_s.arg(QLatin1String(what)).arg(moved_).arg(steps_)));
            }
        };
        Prefs p;
        auto *windows = p.find<QRadioButton>("wheelWindows"), *custom = p.find<QRadioButton>("wheelCustom");
        auto *unit = p.find<QComboBox>("wheelUnit"), *speed = p.find<QComboBox>("wheelSpeed");
        auto* lines = p.find<QSpinBox>("wheelLines");
        auto* smooth = p.find<QCheckBox>("wheelSmooth");
        QVERIFY(windows && custom && unit && speed && lines && smooth);
        QVERIFY(!p.find<QCheckBox>("noScrollPerPixel"));
        const auto click = [](QAbstractButton* button) { QTest::mouseClick(button, Qt::LeftButton, Qt::NoModifier, QPoint(8, button->height() / 2)); };
        QVERIFY(windows->isChecked() && windows->isVisible());
        for(QWidget* one : {static_cast<QWidget*>(unit), static_cast<QWidget*>(lines), static_cast<QWidget*>(smooth), static_cast<QWidget*>(speed)}) QVERIFY(!one->isEnabled());
        both(84, false, "as on Windows");

        click(custom);
        QVERIFY(custom->isChecked() && unit->isEnabled() && lines->isEnabled() && smooth->isEnabled() && speed->isEnabled());
        lines->setValue(5);
        both(84, false, "not applied yet");
        p.press(QDialogButtonBox::Apply);
        both(140, true, "5 lines");
        QCOMPARE(st().wheelScroll(), own(5, false, true));
        QCOMPARE(onDisk("WheelScroll"), u"custom"_s);
        QCOMPARE(onDisk("WheelLines"), u"5"_s);

        speed->setCurrentIndex(speed->findData(int(Choice::kSlow)));
        p.press(QDialogButtonBox::Apply);
        QCOMPARE(ExplorerScroll::glideMs(ExplorerScroll::choice()), 334);
        QCOMPARE(onDisk("WheelSpeed"), u"0"_s);

        click(smooth);
        QVERIFY(!smooth->isChecked() && !speed->isEnabled());
        p.press(QDialogButtonBox::Apply);
        both(140, false, "not smooth");
        QCOMPARE(onDisk("ScrollPerPixel"), u"false"_s);   // what an older version of the application goes by

        unit->setCurrentIndex(unit->findData(true));
        QVERIFY(!lines->isEnabled());
        p.press(QDialogButtonBox::Apply);
        const int whole = int(wholeRows(listOf(*a)).size());
        both(whole * 28, false, "a screen");

        click(windows);
        p.press(QDialogButtonBox::Ok);
        both(84, false, "as on Windows again");
        QCOMPARE(onDisk("WheelScroll"), QString());
        QCOMPARE(onDisk("ScrollPerPixel"), u"true"_s);
        Prefs again;   // shows what is in force, and remembers the numbers
        QVERIFY(again.find<QRadioButton>("wheelWindows")->isChecked());
        QCOMPARE(again.find<QSpinBox>("wheelLines")->value(), 5);
    }
    void whoTurnedTheOldOptionOffKeepsIt() {
        const auto file = [](const QByteArray& body) { QDir().mkpath(st().profileDir(u"old"_s)); QFile f(st().profileDir(u"old"_s) + u"/settings.conf"_s); return f.open(QIODevice::WriteOnly) && f.write("[FolderView]\n" + body) > 0; };
        const auto read = [] { Settings s; s.load(u"old"_s); return s.wheelScroll(); };
        QVERIFY(file("ScrollPerPixel=false\n"));
        QCOMPARE(read(), own(3));
        QVERIFY(file("ScrollPerPixel=true\n"));
        QCOMPARE(read(), Choice());
        QVERIFY(file("RememberViews=true\n"));
        QCOMPARE(read(), Choice());
        QVERIFY(file("ScrollPerPixel=false\nWheelScroll=custom\nWheelLines=7\nWheelSmooth=true\n"));
        QCOMPARE(read(), own(7, false, true));
        QVERIFY(file("WheelScroll=custom\nWheelLines=999\nWheelSpeed=-4\n"));
        QCOMPARE(read(), own(Choice::kMaxLines, false, true, Choice::kSlow));
        QVERIFY(file("WheelScroll=custom\nWheelLines=many\nWheelSpeed=\n"));
        QCOMPARE(read(), own(3, false, true));
        // it goes on after a save, also when something else of it is changed, and can be undone
        QVERIFY(file("ScrollPerPixel=false\n"));
        { Settings s; s.load(u"old"_s); s.setShowHidden(true); QVERIFY(s.save(u"old"_s)); }
        QCOMPARE(read(), own(3));
        { Settings s; s.load(u"old"_s); s.setWheelScroll(own(6)); QVERIFY(s.save(u"old"_s)); }
        QCOMPARE(read(), own(6));
        { Settings s; s.load(u"old"_s); s.setWheelScroll({}); QVERIFY(s.save(u"old"_s)); }
        QCOMPARE(read(), Choice());
    }
    // Another process of the profile, with its own copy of the settings: it saves something else and must not undo the choice, whichever way it went
    void anotherProcessDoesNotUndoIt() {
        for(const bool migrated : {false, true}) {
            QDir().mkpath(st().profileDir(u"two"_s));
            QFile f(st().profileDir(u"two"_s) + u"/settings.conf"_s);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(migrated ? "[FolderView]\nScrollPerPixel=false\n" : "[FolderView]\nScrollPerPixel=true\n");
            f.close();
            Settings mine, theirs;
            mine.load(u"two"_s);
            theirs.load(u"two"_s);
            for(const Choice& c : {own(9, true, true, Choice::kFast), Choice(), own(4)}) {
                mine.setWheelScroll(c);
                QVERIFY(mine.save(u"two"_s));
                theirs.setShowHidden(!theirs.showHidden());
                QVERIFY(theirs.save(u"two"_s));
                Settings now;
                now.load(u"two"_s);
                QCOMPARE(now.wheelScroll(), c);
            }
            (void)theirs.refreshClassicContextMenu();   // as Preferences does when it opens
            QCOMPARE(theirs.wheelScroll(), own(4));
            theirs.setWheelScroll(own(2));
            mine.setWheelScroll(own(7));
            QVERIFY(mine.save(u"two"_s));
            (void)theirs.refreshClassicContextMenu();   // a choice that is not saved yet stays
            QCOMPARE(theirs.wheelScroll(), own(2));
        }
    }

    // ---- "Rolagem suave" (Preferences): everything as up to 0.6.0 -------------------------------------------------------------------------------
private:
    static Choice classic() { Choice c; c.classic = true; return c; }
    // One notch (or anything else that scrolls), watched: where the bar ends, how long it took to get there and in how many places it was seen
    struct Run { int px = 0, places = 0; qint64 ms = 0; };
    static Run watch(QScrollBar* bar, const std::function<void()>& act) {
        const int from = bar->value();
        int places = 0;
        qint64 last = 0;
        QElapsedTimer clock;
        const auto counting = QObject::connect(bar, &QScrollBar::valueChanged, bar, [&] { ++places; last = clock.elapsed(); });
        clock.start();
        act();
        int seen = -1;
        while(clock.elapsed() < 2500 && (places != seen || clock.elapsed() - last < 150 || clock.elapsed() < 450)) { seen = places; QTest::qWait(10); }
        QObject::disconnect(counting);
        return {bar->value() - from, places, last};
    }
    static QByteArray text(const Run& r) { return u"%1 px, %2 places, %3 ms"_s.arg(r.px).arg(r.places).arg(r.ms).toUtf8(); }
private Q_SLOTS:
    // The distances and the shapes measured on the installed 0.6.0 (docs/fidelity/wheel-scroll.md, "Before")
    void aNotchWithSmoothScrolling_data() {
        QTest::addColumn<QByteArray>("mode");
        QTest::addColumn<int>("px");      // 0: one column
        QTest::newRow("details") << QByteArray("details") << 81;
        QTest::newRow("extra large") << QByteArray("xl") << 157;
        QTest::newRow("large") << QByteArray("l") << 164;
        QTest::newRow("medium") << QByteArray("m") << 318;
        QTest::newRow("small") << QByteArray("s") << 0;
        QTest::newRow("list") << QByteArray("list") << 0;
    }
    void aNotchWithSmoothScrolling() {
        QFETCH(QByteArray, mode); QFETCH(int, px);
        use(classic());
        const auto restore = qScopeGuard([] { use({}); });
        auto w = open(many(), mode.constData());
        auto* list = listOf(*w);
        QScrollBar* bar = barOf(list);
        QTRY_VERIFY(bar->maximum() > 700);
        int column = 0;
        if(!px) {
            for(int i = 1; !column && i < list->model()->rowCount(); ++i) column = list->visualRect(list->model()->index(i, 0)).left() - list->visualRect(list->model()->index(0, 0)).left();
            QVERIFY(column > 0);
        }
        for(const int turn : {-120, -120, 120}) {
            const Run r = watch(bar, [&] { wheel(*w, turn); });
            // (a column is where libfm's fractions of a notch add up to: within a few px of one)
            QVERIFY2(px ? qAbs(r.px) == px : qAbs(qAbs(r.px) - column) <= column / 10, text(r).constData());
            QVERIFY2((r.px > 0) == (turn < 0) && r.places >= 5 && r.ms >= 250, text(r).constData());   // it slides
            QCOMPARE(timersOf(*w), 0);   // nothing of ours runs
        }
        if(!px) {   // over the scroll bar itself, as in 0.6.0: Qt's three steps of the bar, at once
            bar->setValue(0);
            const Run r = watch(bar, [&] { wheel(bar, -120); });
            QVERIFY2(r.px == 3 * bar->singleStep() && r.places == 1, text(r).constData());
        }
    }
    // PageDown, PageUp and the track jump; the newer pages and the pane go by the steps of Qt
    void thePagesAndTheOtherAreasWithSmoothScrolling() {
        bookmarks();
        use(classic());
        const auto restore = qScopeGuard([] { use({}); });
        auto w = open(many(), "details", 420);
        auto* list = listOf(*w);
        QScrollBar* bar = barOf(list);
        list->setFocus();
        list->setCurrentIndex(list->model()->index(0, 0));
        const auto key = [&](Qt::Key k) { QTest::keyClick(w->windowHandle(), k); };
        key(Qt::Key_PageDown);                              // to the last row on the screen
        Run r = watch(bar, [&] { key(Qt::Key_PageDown); });
        QVERIFY2(r.px > 100 && r.places == 1, text(r).constData());
        QCOMPARE(timersOf(*w), 0);
        r = watch(bar, [&] { QTest::mouseClick(bar, Qt::LeftButton, Qt::NoModifier, QPoint(bar->width() / 2, bar->height() - 30)); });
        QVERIFY2(r.px == bar->pageStep() && r.places == 1, text(r).constData());
        QCOMPARE(timersOf(*w), 0);

        QTreeView* tree = explorerNavTree(w->findChild<Fm::SidePane*>());
        QVERIFY(tree);
        QCOMPARE(tree->verticalScrollMode(), QAbstractItemView::ScrollPerItem);
        QScrollBar* side = tree->verticalScrollBar();
        QTRY_VERIFY(side->maximum() >= 3);
        side->setValue(0);
        r = watch(side, [&] { wheel(tree->viewport(), -120); });
        QVERIFY2(r.px == 3 && r.places == 1, text(r).constData());    // rows
    }
    void theNewerPagesWithSmoothScrolling() {
        bookmarks();
        use(classic());
        const auto restore = qScopeGuard([] { use({}); });
        const auto threeSteps = [&](QAbstractScrollArea* area) {
            QScrollBar* bar = area->verticalScrollBar();
            bar->setValue(0);
            const Run r = watch(bar, [&] { wheel(area->viewport(), -120); });
            QVERIFY2(r.px == qMin(bar->maximum(), qMin(3 * bar->singleStep(), bar->pageStep())) && r.places == 1, text(r).constData());
            QCOMPARE(int(QAbstractEventDispatcher::instance()->registeredTimers(Area::of(area)).size()), 0);
        };
        MainWindow w(Fm::FilePath::fromUri("home:///"));
        w.resize(700, 420);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
        auto* page = w.findChild<ExplorerHomePage*>();
        QVERIFY(page);
        QTRY_VERIFY(page->verticalScrollBar()->maximum() > 200);
        threeSteps(page);

        auto other = open(many(), "details", 330);
        auto* pane = other->findChild<ExplorerDetailsPane*>();
        QVERIFY(pane);
        pane->setPaneVisible(true);
        listOf(*other)->selectionModel()->setCurrentIndex(listOf(*other)->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        auto* area = pane->findChild<QScrollArea*>(u"explorerDetailsScroll"_s);
        QTRY_VERIFY(area->verticalScrollBar()->maximum() > 150);
        threeSteps(area);
        pane->setPaneVisible(false);
    }
    void theOpenDialogWithSmoothScrolling() {
        use(classic());
        const auto restore = qScopeGuard([] { use({}); });
        ExplorerFdParts parts;
        parts.resize(700, 420);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.setDirectory(many());
        auto* list = parts.view()->childView();
        QTRY_VERIFY(list->model() && list->model()->rowCount() == 600);
        QTest::qWait(100);
        const Run r = watch(list->verticalScrollBar(), [&] { wheel(list->viewport(), -120); });
        QVERIFY2(r.px >= 75 && r.px <= 84 && r.places >= 5 && r.ms >= 250, text(r).constData());
    }
    // The box itself: off to begin with; ticked, the rest of the group waits with what it holds; OK / Apply, every window; unticked, as it was
    void theSmoothScrollingBox() {
        auto a = open(many(), "details"), b = open(other(), "details");
        Prefs p;
        auto *box = p.find<QCheckBox>("wheelClassic"), *smooth = p.find<QCheckBox>("wheelSmooth");
        auto *windows = p.find<QRadioButton>("wheelWindows"), *custom = p.find<QRadioButton>("wheelCustom");
        auto *unit = p.find<QComboBox>("wheelUnit"), *speed = p.find<QComboBox>("wheelSpeed");
        auto* lines = p.find<QSpinBox>("wheelLines");
        QVERIFY(box && smooth && windows && custom && unit && speed && lines);
        QVERIFY(box->isVisible() && !box->isChecked() && box->isEnabled());
        QCOMPARE(box->text(), QCoreApplication::translate("PCManFM::PreferencesDialog", "Rolagem suave"));
        QVERIFY2(box->text() != smooth->text(), "two boxes of one name");
        QVERIFY(box->mapTo(&p.dialog, QPoint()).y() < windows->mapTo(&p.dialog, QPoint()).y());
        const auto click = [](QAbstractButton* button) { QTest::mouseClick(button, Qt::LeftButton, Qt::NoModifier, QPoint(8, button->height() / 2)); };
        const QList<QWidget*> rest{windows, custom, unit, lines, smooth, speed};
        const auto enabled = [&] { int n = 0; for(QWidget* one : rest) n += one->isEnabled(); return n; };
        click(custom);
        lines->setValue(5);
        click(smooth);
        QVERIFY(!smooth->isChecked());
        smooth->setChecked(true);
        QCOMPARE(enabled(), 6);
        click(box);
        QVERIFY(box->isChecked());
        QCOMPARE(enabled(), 0);
        QVERIFY(custom->isChecked() && lines->value() == 5 && smooth->isChecked());   // nothing is lost
        QVERIFY2(!ExplorerScroll::choice().classic, "nothing before OK / Apply");
        p.press(QDialogButtonBox::Apply);
        QCOMPARE(onDisk("SmoothScrolling"), u"true"_s);
        QCOMPARE(onDisk("WheelLines"), u"5"_s);
        QCOMPARE(onDisk("WheelScroll"), u"custom"_s);
        for(MainWindow* w : {a.get(), b.get()}) {
            barOf(*w)->setValue(0);
            const Run r = watch(barOf(*w), [&] { wheel(*w, -120); });
            QVERIFY2(r.px == 81 && r.places >= 5, text(r).constData());
            QTreeView* tree = explorerNavTree(w->findChild<Fm::SidePane*>());
            QCOMPARE(tree->verticalScrollMode(), QAbstractItemView::ScrollPerItem);
        }
        Prefs again;
        QVERIFY(again.find<QCheckBox>("wheelClassic")->isChecked() && !again.find<QRadioButton>("wheelCustom")->isEnabled());

        click(box);
        QCOMPARE(enabled(), 6);
        p.press(QDialogButtonBox::Ok);
        QCOMPARE(onDisk("SmoothScrolling"), QString());
        QCOMPARE(st().wheelScroll(), own(5, false, true));
        for(MainWindow* w : {a.get(), b.get()}) {
            barOf(*w)->setValue(0);
            wheel(*w, -120);
            QCOMPARE(timersOf(*w), 1);   // ours again
            QTRY_COMPARE(timersOf(*w), 0);
            const int first = barOf(*w)->value();
            wheel(*w, -120);
            QTRY_COMPARE(timersOf(*w), 0);
            QCOMPARE(barOf(*w)->value() - first, 140);
            QCOMPARE(explorerNavTree(w->findChild<Fm::SidePane*>())->verticalScrollMode(), QAbstractItemView::ScrollPerPixel);
        }
        use({});
    }
    // who comes from 0.6.0 has it off, whatever was chosen there
    void theBoxIsOffForWhoComesFromBefore() {
        for(const char* body : {"ScrollPerPixel=true\n", "ScrollPerPixel=false\n", ""}) {
            QDir().mkpath(st().profileDir(u"old"_s));
            QFile f(st().profileDir(u"old"_s) + u"/settings.conf"_s);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QByteArray("[FolderView]\n") + body);
            f.close();
            Settings s;
            s.load(u"old"_s);
            QVERIFY2(!s.wheelScroll().classic, body);
        }
        // ticked by one who had turned the old option off: smooth all the same, and the numbers stay for later
        Settings s;
        s.load(u"old"_s);
        Choice c = own(3);
        s.setWheelScroll(c);
        c.classic = true;
        s.setWheelScroll(c);
        QVERIFY(s.save(u"old"_s));
        Settings now;
        now.load(u"old"_s);
        QCOMPARE(now.wheelScroll(), c);
        QVERIFY(now.scrollPerPixel());
    }
    // the file changes under this process (another one of the profile saved it): every window follows
    void anotherProcessTicksItAndThisOneFollows() {
        if(const int fd = inotify_init1(IN_CLOEXEC); fd >= 0) ::close(fd);
        else QSKIP("no inotify instance is left on this machine");
        auto w = open(many(), "details");
        st().save();
        QTest::qWait(300);
        const auto restore = qScopeGuard([] { use({}); });
        Settings theirs;
        theirs.load(st().profileName());
        theirs.setWheelScroll(classic());
        QVERIFY(theirs.save());
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerScroll::choice().classic, 8000);
        const Run r = watch(barOf(*w), [&] { wheel(*w, -120); });
        QVERIFY2(r.px == 81 && r.places >= 5, text(r).constData());
        theirs.setWheelScroll({});
        QVERIFY(theirs.save());
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerScroll::choice().classic, 8000);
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
