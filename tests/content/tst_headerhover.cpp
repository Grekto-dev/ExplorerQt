// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// p21: the title of the column under the pointer lights up, in every place that has column titles (docs/fidelity/hover-states.md, "Column titles").
// Real windows, the pointer moves through the platform window and the colours are read from what is ON SCREEN (the window's backing store): a
// repaint that is missing shows up here, which a grab() of the widget (it paints everything again) hides. The older test of the painting gave the
// style an invented "mouse over" state and stayed green while no title ever lit up in a window.
// The Recycle Bin slot runs inside tests/nav/run-trashlive.sh (a private bin): tst_headerhover theRecycleBin
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "exploreranimation.h"
#include "explorercomputerpage.h"
#include "explorercontent.h"
#include "explorerfdparts.h"
#include "explorerfolderviews.h"
#include "explorersearchmodel.h"
#include "explorertheme.h"
#include "settings.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/foldermodel.h>
#include <QtTest>
#include <QBackingStore>
#include <QCursor>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTreeView>
#include <QWindow>
#include <functional>
#include <qpa/qplatformbackingstore.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
class FakeComputer : public ExplorerComputerSource {
public:
    using ExplorerComputerSource::ExplorerComputerSource;
    QList<ExplorerDriveEntry> list;
    QList<ExplorerDriveEntry> entries() const override { return list; }
    void refresh() override { Q_EMIT changed(); }
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QString()); }
    void eject(const QString&) override {}
    void setActive(bool) override {}
};

int g_drives = 2;   // of the next This PC that is made

// The row of titles of one place: the widget that shows it and the title cells, from left to right, in its coordinates.
struct Bar {
    QWidget* vp = nullptr;
    QList<QRect> cells;
    QPoint in(int i) const { return cells.at(i).center(); }
};

// What Windows shows (header-hover.json)
const QJsonObject& measured() {
    static const QJsonObject all = [] { QFile f(QStringLiteral(HEADER_HOVER_JSON)); return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject(); }();
    return all;
}
struct Look {
    QColor background, headerDivider, headerHover, headerPressed, headerText;
    QList<QList<QColor>> corners;
};
Look look(bool dark) {
    const QJsonObject o = measured().value(dark ? u"dark"_s : u"light"_s).toObject();
    const auto c = [&](const char* key) { return QColor(o.value(QLatin1String(key)).toString()); };
    Look l{c("rest"), c("divider"), c("hover"), c("pressed"), c("text"), {}};
    for(const auto row : o.value(u"corners"_s).toArray()) { l.corners << QList<QColor>(); for(const auto cell : row.toArray()) l.corners.last() << QColor(cell.toString()); }
    return l;
}

// Counts what is painted (the device of a Paint event is the widget itself; a parent that repaints counts for itself only).
class PaintCounter : public QObject {
public:
    explicit PaintCounter(QWidget* w) : w_(w) { w->installEventFilter(this); }
    int events = 0;
    QRegion region;
    void reset() { events = 0; region = QRegion(); }
    bool eventFilter(QObject* o, QEvent* e) override {
        if(o == w_ && e->type() == QEvent::Paint) { ++events; region += static_cast<QPaintEvent*>(e)->region(); }
        return false;
    }
private:
    QWidget* w_;
};
}

class HeaderHoverTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_;
    using WinPtr = std::unique_ptr<MainWindow>;
    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
    static QTreeView* treeOf(MainWindow& w) { return qobject_cast<QTreeView*>(w.currentPage()->folderView()->childView()); }
    QString few() const { return fixture_.filePath(u"few"_s); }
    QString other() const { return fixture_.filePath(u"other"_s); }

    static void theme(bool dark) { ExplorerTheme::apply(dark ? ThemePreference::Dark : ThemePreference::Light); QTest::qWait(60); }
    // This platform looks for the window under the pointer with the pointer in device pixels and the window in logical ones: at 150 % and 200 % the
    // window has to be that much wider for its right part to be reached.
    static constexpr int kWide = 1000;
    static int roomy(int width) { return qCeil(width * qGuiApp->devicePixelRatio()); }
    WinPtr open(const QString& dir, int width = kWide) {
        WinPtr w(new MainWindow(fp(dir)));
        w->resize(width == kWide ? roomy(width) : width, 560);
        w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        w->activateWindow();
        for(int i = 0; i < 300 && !(treeOf(*w) && treeOf(*w)->model() && treeOf(*w)->model()->rowCount() > 0); ++i) QTest::qWait(20);
        settle([&] { return treeOf(*w); });
        return w;
    }

    static Bar barOf(QTreeView* tree) {
        Bar b;
        QHeaderView* h = tree->header();
        b.vp = h->viewport();
        for(int v = 0; v < h->count(); ++v) {
            const int l = h->logicalIndex(v);
            if(!h->isSectionHidden(l)) b.cells << QRect(h->sectionViewportPosition(l), 0, h->sectionSize(l), kCellHeight);
        }
        std::sort(b.cells.begin(), b.cells.end(), [](const QRect& a, const QRect& c) { return a.left() < c.left(); });
        return b;
    }
    static Bar barOf(ExplorerComputerPage* page) {
        Bar b;
        b.vp = page->viewport();
        const int margin = 14;   // of the rows: the first title begins at the edge of the list
        int x = margin - page->horizontalScrollBar()->value();
        const auto widths = page->columnWidths();
        // the divider is drawn after the width: the title is what lies between two dividers and its own one
        for(int i = 0; i < 4; ++i) { b.cells << QRect(QPoint(i ? x + 1 : x - margin, 0), QPoint(x + widths.value(i), kCellHeight - 1)); x += widths.value(i); }
        return b;
    }

    static constexpr int kCellHeight = 25;   // measured
    static void settle(const std::function<QTreeView*()>& tree) {   // the columns are laid out more than once after a folder opens
        QList<QRect> last;
        for(int i = 0, same = 0; i < 100 && same < 6; ++i) {
            QTest::qWait(30);
            const QList<QRect> now = tree() ? barOf(tree()).cells : QList<QRect>();
            same = !now.isEmpty() && now == last ? same + 1 : 0;
            last = now;
        }
    }
    static void pointAt(QWidget* w, const QPoint& at) { QCursor::setPos(w->mapToGlobal(at)); QTest::qWait(20); }
    static void pointOutside(QWidget* w) {
        QWidget* top = w->window();
        QCursor::setPos(top->mapToGlobal(QPoint(0, 0)) - QPoint(20, 0));
        QTest::qWait(20);
    }
    // the pixels of a widget as they are on the screen
    static QImage onScreen(QWidget* w) {
        QWidget* top = w->window();
        const QImage all = top->backingStore()->handle()->toImage();   // (QScreen::grabWindow cuts the window at a scale above 100 % on this platform)
        const qreal dpr = top->devicePixelRatioF();
        const QPointF at = w->mapTo(top, QPointF(0, 0)) * dpr;
        QImage part = all.copy(QRect(at.toPoint(), (QSizeF(w->size()) * dpr).toSize()));
        part.setDevicePixelRatio(dpr);
        return part;
    }
    static void shot(QWidget* w, const QString& name) {
        const QString dir = qEnvironmentVariable("HEADER_HOVER_SHOTS");
        if(!dir.isEmpty()) (void)onScreen(w->window()).save(dir + u'/' + name + u".png"_s);
    }
    static QString hex(const QColor& c) { return c.name(QColor::HexRgb); }
    static QColor pixel(const QImage& img, qreal x, qreal y) { const qreal d = img.devicePixelRatio(); return img.pixelColor(int(x * d), int(y * d)); }
    static bool near(const QColor& a, const QColor& b) { return qAbs(a.red() - b.red()) + qAbs(a.green() - b.green()) + qAbs(a.blue() - b.blue()) <= 24; }
    // "" when only the cell `lit` has the colour of the pointer (-1 = none). Read under the text; every divider is there but the one of that cell.
    static QString now(const Bar& b, int lit) {
        const QImage img = onScreen(b.vp);
        const Look t = look(ExplorerAnimation::darkMode());
        const qreal d = img.devicePixelRatio();
        QStringList wrong;
        for(int i = 0; i < b.cells.size(); ++i) {
            const QRect c = b.cells.at(i).intersected(b.vp->rect());
            // the line between the title and its arrow (p21, the column filter): drawn on the plate, 15 px before the divider
            const bool mirrored = b.vp->isRightToLeft() && qobject_cast<QHeaderView*>(b.vp->parentWidget());
            const int arrow = i != lit ? -10 : mirrored ? b.cells.at(i).left() + 14 : b.cells.at(i).right() - 15;
            for(const int y : {22, 23})
                for(int x = c.left() + 3; x <= c.right() - 3; x += 7) {
                    if(qAbs(x - arrow) <= 1) continue;
                    const QString is = hex(pixel(img, x, y)), want = hex(i == lit ? t.headerHover : t.background);
                    if(is != want) { wrong << u"cell %1 at %2,%3: %4, not %5"_s.arg(i).arg(x).arg(y).arg(is, want); x = c.right(); }
                }
            const int line = b.cells.at(i).right();
            if(line < 1 || line > b.vp->width() - 2) continue;
            bool drawn = false;
            for(int x = int((line - 0.5) * d); x <= int((line + 1) * d); ++x) drawn = drawn || near(img.pixelColor(x, int(22 * d)), t.headerDivider);
            if(drawn == (i == lit)) wrong << u"cell %1: %2 divider"_s.arg(i).arg(drawn ? u"a"_s : u"no"_s);
        }
        return wrong.join(u" | "_s);
    }
    static QString seen(const Bar& b, int lit) {   // (the window is painted a little after the event, more so on a busy machine)
        QString wrong = now(b, lit);
        for(int i = 0; i < 60 && !wrong.isEmpty(); ++i) { QTest::qWait(20); wrong = now(b, lit); }
        return wrong;
    }
    static bool reachable(const Bar& b, int i) {
        const QWidget* top = b.vp->window();
        return b.vp->rect().contains(b.in(i)) && b.vp->mapTo(top, b.in(i)).x() * top->devicePixelRatioF() < top->width();
    }
    static int lit(const Bar& b) {   // the cell the pointer is on
        const QPoint at = b.vp->mapFromGlobal(QCursor::pos());
        for(int i = 0; i < b.cells.size(); ++i)
            if(b.cells.at(i).contains(at)) return i > 0 && at.x() - b.cells.at(i).left() < b.vp->style()->pixelMetric(QStyle::PM_HeaderGripMargin) ? i - 1 : i;   // (the divider's side)
        return -1;
    }
    static void theCost(const Bar& b, QWidget* list, const QString& place) {
        pointAt(b.vp, b.in(0));
        PaintCounter titles(b.vp);
        std::unique_ptr<PaintCounter> rows(list ? new PaintCounter(list) : nullptr);
        for(int quiet = 0, i = 0; quiet < 15 && i < 300; ++i) { titles.reset(); if(rows) rows->reset(); QTest::qWait(30); quiet = titles.events || (rows && rows->events) ? 0 : quiet + 1; }
        for(int x = b.cells.at(0).left() + 20; x < b.cells.at(0).right() - 20; x += 3) { pointAt(b.vp, QPoint(x, 12)); }
        QTest::qWait(50);
        qInfo().noquote() << place << "inside one title: repaints" << titles.events;
        QCOMPARE(titles.events, 0);
        for(int i = 1; i < 4; ++i) {
            titles.reset();
            pointAt(b.vp, b.in(i));
            const QRegion two = QRegion(b.cells.at(i - 1).adjusted(0, 0, 0, 10)) + b.cells.at(i).adjusted(0, 0, 0, 10);
            qInfo().noquote() << place << "from title" << i - 1 << "to" << i << ": repaints" << titles.events << titles.region.boundingRect();
            QCOMPARE(titles.events, 1);
            QVERIFY(titles.region.subtracted(two).isEmpty());
        }
        if(rows) QCOMPARE(rows->events, 0);
    }
    // the pointer goes over every title and leaves by the list and by the outside of the window
    static void sweep(const std::function<Bar()>& bar, const QString& place) {
        pointOutside(bar().vp);
        const Bar b = bar();
        int met = 0;
        shot(b.vp, place + u" (rest)"_s);
        QVERIFY2(b.cells.size() >= 3, qPrintable(place));
        const QImage rest = onScreen(b.vp);
        QVERIFY2(seen(b, -1).isEmpty(), qPrintable(place + u", at rest: "_s + seen(b, -1)));
        for(int i = 0; i < b.cells.size(); ++i) {
            if(!reachable(b, i)) continue;
            ++met;
            pointAt(b.vp, b.in(i));
            if(i == 1) shot(b.vp, place);
            QVERIFY2(seen(b, i).isEmpty(), qPrintable(place + u", over title %1: "_s.arg(i) + seen(b, i)));
        }
        QVERIFY2(met >= (b.vp->devicePixelRatioF() == 1.0 ? 3 : 1), qPrintable(place + u": %1 titles"_s.arg(met)));
        pointAt(b.vp, QPoint(200, 200));   // down to the list
        QVERIFY2(seen(b, -1).isEmpty(), qPrintable(place + u", over the list: "_s + seen(b, -1)));
        int again = 0;
        while(!reachable(b, again)) ++again;
        pointAt(b.vp, b.in(again));
        QVERIFY2(seen(b, again).isEmpty(), qPrintable(place + u", back: "_s + seen(b, again)));
        pointOutside(b.vp);
        QVERIFY2(seen(b, -1).isEmpty(), qPrintable(place + u", outside the window: "_s + seen(b, -1)));
        const QRect strip(0, 0, b.vp->width(), kCellHeight);
        const qreal d = rest.devicePixelRatio();
        const QRect device(QPoint(0, 0), (QSizeF(strip.size()) * d).toSize());
        QVERIFY2(onScreen(b.vp).copy(device) == rest.copy(device), qPrintable(place + u": nothing of the pointer stays behind"_s));
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        QCOMPARE(measured().value(u"height"_s).toInt(), kCellHeight);
        for(const bool dark : {false, true}) QVERIFY(look(dark).headerHover.isValid() && look(dark).headerPressed.isValid() && look(dark).corners.size() == 2);
        QDir d(fixture_.path());
        for(const char* n : {"few", "other"}) QVERIFY(d.mkdir(QString::fromLatin1(n)));
        for(const QString& dir : {few(), other()})
            for(int i = 0; i < 12; ++i) { QFile f(dir + u"/item %1.txt"_s.arg(i, 2, 10, QLatin1Char('0'))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        explorerSetComputerSourceFactory([](QObject* parent) {
            auto* c = new FakeComputer(parent);
            for(int i = 0; i < g_drives; ++i) {
                const QChar n(u'c' + i);
                ExplorerDriveEntry e; e.id = n; e.name = u"Windows (%1:)"_s.arg(n.toUpper()); e.kind = ExplorerDriveEntry::Fixed; e.mounted = true;
                e.uri = u"file:///tmp/fx/"_s + e.id; e.total = 64LL << 30; e.free = 10LL << 30; e.fsType = u"NTFS"_s;
                c->list << e;
            }
            return static_cast<ExplorerComputerSource*>(c);
        });
    }
    void init() {
        ExplorerFolderViews::instance()->clear();
        auto& settings = static_cast<Application*>(qApp)->settings();
        settings.setCustomColumnWidths(Settings::defaultColumnWidths());   // (a column resized by another slot is the default of the next folder)
        settings.setHiddenColumns({});
        theme(false);
    }
    void cleanup() { QGuiApplication::setLayoutDirection(Qt::LeftToRight); QCursor::setPos(0, 0); }

    // ---- every place ---------------------------------------------------------------------------------------------------------------------
    void aFolderTheTabsTheModesTheThemesAndTheFolders() {
        auto w = open(few());
        const auto bar = [&] { return barOf(treeOf(*w)); };
        sweep(bar, u"folder"_s);
        if(QTest::currentTestFailed()) return;
        theme(true);
        sweep(bar, u"folder, dark"_s);
        if(QTest::currentTestFailed()) return;
        w->currentPage()->chdir(fp(other()));
        QTest::qWait(300);
        sweep(bar, u"another folder"_s);
        if(QTest::currentTestFailed()) return;
        for(const char* mode : {"l", "list"}) {
            QVERIFY(explorerApplyViewMode(w->currentPage(), mode));
            QTest::qWait(100);
            QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
            QTest::qWait(200);
            sweep(bar, u"back from "_s + QLatin1String(mode));
            if(QTest::currentTestFailed()) return;
        }
        theme(false);
        w->addTab(fp(few()));
        QTRY_VERIFY(treeOf(*w) && treeOf(*w)->model() && treeOf(*w)->model()->rowCount() == 12);
        QTest::qWait(200);
        sweep(bar, u"new tab"_s);
    }
    void theResultsOfASearch() {
        auto w = open(few());
        auto* box = w->findChild<QLineEdit*>(u"explorerSearch"_s);
        box->setFocus();
        QTest::keyClicks(box, u"item"_s);
        QTRY_VERIFY(w->currentPage()->searchActive() && w->currentPage()->searchSession()->finished());
        QTRY_COMPARE(treeOf(*w)->model()->rowCount(), 12);
        QTest::qWait(200);
        for(const bool dark : {false, true}) {
            theme(dark);
            sweep([&] { return barOf(treeOf(*w)); }, dark ? u"search, dark"_s : u"search"_s);
            if(QTest::currentTestFailed()) return;
        }
    }
    void thisPc() {
        auto w = open(few());
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(300);
        auto* page = w->findChild<ExplorerComputerPage*>();
        QVERIFY(page && page->isVisible());
        page->setModeId("details");
        QTest::qWait(100);
        for(const bool dark : {false, true}) {
            theme(dark);
            sweep([&] { return barOf(page); }, dark ? u"This PC, dark"_s : u"This PC"_s);
            if(QTest::currentTestFailed()) return;
        }
        // the titles are as high as the ones of a folder
        const auto rows = [](const Bar& b) {
            const QImage img = onScreen(b.vp);
            const qreal d = img.devicePixelRatio();
            int top = -1, bottom = -1;   // of "Nome" / "Name": a capital and no descender
            for(int y = int(6 * d); y < int(24 * d); ++y) for(int x = int((b.cells.at(0).left() + 12) * d); x < int((b.cells.at(0).left() + 60) * d); ++x)
                if(qAbs(img.pixelColor(x, y).lightness() - look(true).background.lightness()) > 60) { if(top < 0) top = y; bottom = y; }
            return QPoint(top, bottom);
        };
        const QPoint here = rows(barOf(page));
        w->chdir(fp(few()));
        settle([&] { return treeOf(*w); });
        QCOMPARE(here, rows(barOf(treeOf(*w))));
    }
    void theOpenDialog() {
        ExplorerFdParts parts;
        parts.resize(roomy(860), 400);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.setDirectory(few());
        const auto list = [&] { return qobject_cast<QTreeView*>(parts.view()->childView()); };
        QTRY_VERIFY(list() && list()->model() && list()->model()->rowCount() == 12);
        parts.view()->setUserColumnWidths({250, 144, 120, 80});   // (Name does not take the room that is left)
        QTest::qWait(200);
        for(const bool dark : {false, true}) {
            theme(dark);
            sweep([&] { return barOf(list()); }, dark ? u"dialog, dark"_s : u"dialog"_s);
            if(QTest::currentTestFailed()) return;
        }
        parts.viewMenu()->actions().at(1)->trigger();
        QTest::qWait(100);
        parts.viewMenu()->actions().at(5)->trigger();
        QTest::qWait(200);
        QVERIFY(list());
        sweep([&] { return barOf(list()); }, u"dialog, back from Large icons"_s);
    }
    // ---- the plate -----------------------------------------------------------------------------------------------------------------------
    // the whole cell, 25 px tall, over its own divider; the divider of the neighbour on the left stays
    void thePlateIsTheWholeCell() {
        auto w = open(few());
        for(const bool dark : {false, true}) {
            theme(dark);
            const Look t = look(dark);
            const Bar b = barOf(treeOf(*w));
            const QRect c = b.cells.at(1);
            pointAt(b.vp, b.in(0));
            pointAt(b.vp, b.in(1));
            QImage img = onScreen(b.vp);
            for(const int y : {3, 22}) {
                for(int x = c.left() + 1; x <= c.right(); ++x) if(qAbs(x - c.center().x()) > 6 && x != c.right() - 15) QVERIFY2(hex(pixel(img, x, y)) == hex(t.headerHover), qPrintable(u"%1,%2 %3"_s.arg(x).arg(y).arg(hex(pixel(img, x, y)))));
                QCOMPARE(hex(pixel(img, c.right() + 1, y)), hex(t.background));
            }
            if(img.devicePixelRatio() == 1.0)
                for(int y = 0; y < 2; ++y) for(int x = 0; x < 2; ++x)
                    for(const QPoint& at : {QPoint(c.left() + x, y), QPoint(c.right() - x, y), QPoint(c.left() + x, 24 - y), QPoint(c.right() - x, 24 - y)}) {
                        const QColor is = img.pixelColor(at), want = t.corners.at(y).at(x);
                        QVERIFY2(qAbs(is.red() - want.red()) <= 3 && qAbs(is.green() - want.green()) <= 3 && qAbs(is.blue() - want.blue()) <= 3,
                                 qPrintable(u"corner %1,%2: %3, Windows %4"_s.arg(at.x()).arg(at.y()).arg(hex(is), hex(want))));
                    }
            for(const int x : {c.left() + 4, c.right() - 4}) {
                QCOMPARE(hex(pixel(img, x, 0)), hex(t.headerHover));
                QCOMPARE(hex(pixel(img, x, 24)), hex(t.headerHover));
                QCOMPARE(hex(pixel(img, x, 26)), hex(t.background));
            }
            // held down: another colour, and the list is sorted by it once it is released
            QWindow* win = w->windowHandle();
            const QPoint at = b.vp->mapTo(w.get(), b.in(1));
            QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, at);
            QTest::qWait(20);
            img = onScreen(b.vp);
            QCOMPARE(hex(pixel(img, c.left() + 4, 23)), hex(t.headerPressed));
            QCOMPARE(hex(pixel(img, c.right(), 12)), hex(t.headerPressed));
            QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, at);
            QTest::qWait(50);
            QCOMPARE(treeOf(*w)->header()->sortIndicatorSection(), int(Fm::FolderModel::ColumnFileMTime));
            QVERIFY2(seen(b, 1).isEmpty(), qPrintable(seen(b, 1)));
        }
    }

    // The text has one colour, the pointer over it or not (compared with the same words painted in the measured colour: thin letters do not reach it)
    void theTextKeepsItsColour() {
        auto w = open(few());
        for(const bool dark : {false, true}) {
            theme(dark);
            const Look t = look(dark);
            QHeaderView* h = treeOf(*w)->header();
            const Bar b = barOf(treeOf(*w));
            for(const bool over : {false, true}) {
                if(over) pointAt(b.vp, b.in(1)); else pointOutside(b.vp);
                QVERIFY2(seen(b, over ? 1 : -1).isEmpty(), qPrintable(seen(b, over ? 1 : -1)));
                const QColor back = over ? t.headerHover : t.background;
                const auto farthest = [&](const QImage& img, const QRect& in) {
                    QColor best = back;
                    const auto far = [&](const QColor& c) { return qAbs(c.red() + c.green() + c.blue() - back.red() - back.green() - back.blue()); };
                    const qreal d = img.devicePixelRatio();
                    for(int y = int(in.top() * d); y < int(in.bottom() * d); ++y) for(int x = int(in.left() * d); x < int(in.right() * d); ++x) if(far(img.pixelColor(x, y)) > far(best)) best = img.pixelColor(x, y);
                    return (best.red() + best.green() + best.blue()) / 3;
                };
                const QRect c = b.cells.at(1);
                QImage words((QSizeF(c.size()) * w->devicePixelRatioF()).toSize(), QImage::Format_RGB32);
                words.setDevicePixelRatio(w->devicePixelRatioF());
                words.fill(back);
                { QPainter p(&words); p.setFont(h->font()); p.setPen(t.headerText); p.drawText(QRect(7, 0, c.width() - 15, 21), Qt::AlignLeft | Qt::AlignVCenter, h->model()->headerData(h->logicalIndexAt(b.in(1)), Qt::Horizontal).toString()); }
                const int is = farthest(onScreen(b.vp), c.adjusted(4, 7, -20, -4)), want = farthest(words, QRect(4, 7, c.width() - 24, 14));
                QVERIFY2(qAbs(is - want) <= 4, qPrintable(u"%1 %2: %3, painted in the measured colour %4"_s.arg(dark ? u"dark"_s : u"light"_s, over ? u"over"_s : u"rest"_s).arg(is).arg(want)));
            }
        }
    }
    // The first title begins at the edge of the list, 15 px to the left of the rows: what is there lights, sorts and shows the menu of the title.
    void theFirstTitleBeginsAtTheEdgeOfTheList() {
        auto w = open(few());
        QTreeView* tree = treeOf(*w);
        QWidget* list = tree->parentWidget();
        const int margin = tree->x();
        QCOMPARE(margin, 15);
        for(const bool dark : {false, true}) {
            theme(dark);
            const Look t = look(dark);
            const Bar b = barOf(tree);
            const auto edge = [&](const QColor& want) {   // "" = all of the margin has that colour
                QString wrong;
                for(int i = 0; i < 60; ++i) {
                    const QImage img = onScreen(list);
                    wrong.clear();
                    for(const int y : {3, 12, 22}) for(int x = 1; x < margin + 3; ++x) if(hex(pixel(img, x, y)) != hex(want)) wrong = u"%1,%2 %3, not %4"_s.arg(x).arg(y).arg(hex(pixel(img, x, y)), hex(want));
                    if(hex(pixel(img, 5, 27)) != hex(t.background)) wrong += u" under the titles"_s;
                    if(wrong.isEmpty()) break;
                    QTest::qWait(20);
                }
                return wrong;
            };
            pointOutside(b.vp);
            QVERIFY2(edge(t.background).isEmpty(), qPrintable(edge(t.background)));
            pointAt(b.vp, b.in(0));
            QVERIFY2(edge(t.headerHover).isEmpty(), qPrintable(edge(t.headerHover)));
            pointAt(b.vp, b.in(1));
            QVERIFY2(edge(t.background).isEmpty(), qPrintable(edge(t.background)));
            pointAt(list, QPoint(5, 12));
            QVERIFY2(edge(t.headerHover).isEmpty(), qPrintable(edge(t.headerHover)));
            QVERIFY2(seen(b, 0).isEmpty(), qPrintable(seen(b, 0)));
            const auto before = tree->header()->sortIndicatorOrder();
            const QPoint at = list->mapTo(w.get(), QPoint(5, 12));
            QTest::mousePress(w->windowHandle(), Qt::LeftButton, Qt::NoModifier, at);
            QVERIFY2(edge(t.headerPressed).isEmpty(), qPrintable(edge(t.headerPressed)));
            QTest::mouseRelease(w->windowHandle(), Qt::LeftButton, Qt::NoModifier, at);
            QTest::qWait(50);
            QCOMPARE(tree->header()->sortIndicatorSection(), int(Fm::FolderModel::ColumnFileName));
            QVERIFY(tree->header()->sortIndicatorOrder() != before);
            QVERIFY2(edge(t.headerHover).isEmpty(), qPrintable(edge(t.headerHover)));
            pointAt(list, QPoint(5, 200));
            QVERIFY2(edge(t.background).isEmpty(), qPrintable(edge(t.background)));
        }
        // no titles, no margin of theirs
        QVERIFY(explorerApplyViewMode(w->currentPage(), "l"));
        QTest::qWait(100);
        QVERIFY(!w->currentPage()->folderView()->findChild<QWidget*>(u"explorerHeaderMargin"_s));
        QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
        QTest::qWait(200);
        QCOMPARE(w->currentPage()->folderView()->findChildren<QWidget*>(u"explorerHeaderMargin"_s).size(), 1);
    }
    void theArrowOfTheFirstTitle() {
        const QJsonObject m = measured().value(u"arrow_of_the_first_title"_s).toObject();
        const QJsonArray column = m.value(u"column"_s).toArray();
        const int width = column.at(1).toInt() - column.at(0).toInt() + 1, apex = m.value(u"apex_x"_s).toInt() - column.at(0).toInt();
        auto w = open(few());
        QTreeView* tree = treeOf(*w);
        tree->header()->resizeSection(Fm::FolderModel::ColumnFileName, width - tree->x());
        QTest::qWait(100);
        pointOutside(tree);
        const QImage img = onScreen(tree->parentWidget());
        const qreal d = img.devicePixelRatio();
        double weight = 0, sum = 0;
        for(int x = int(100 * d); x < int(200 * d); ++x) for(int y = 0; y < int(5 * d); ++y) { const double ink = 255 - img.pixelColor(x, y).lightness(); weight += ink; sum += ink * x; }
        QVERIFY(weight > 0);
        QVERIFY2(qAbs(sum / weight / d - apex) <= 1.5, qPrintable(u"at %1, Windows %2"_s.arg(sum / weight / d).arg(apex)));
    }

    // ---- what moves ------------------------------------------------------------------------------------------------------------------------
    void theDividerIsStillThere() {
        auto w = open(few());
        QHeaderView* h = treeOf(*w)->header();
        Bar b = barOf(treeOf(*w));
        QWindow* win = w->windowHandle();
        const QPoint line(b.cells.at(1).right(), 12);
        pointAt(b.vp, b.in(1));
        QCOMPARE(b.vp->cursor().shape(), Qt::ArrowCursor);
        pointAt(b.vp, line);
        QCOMPARE(h->cursor().shape(), Qt::SplitHCursor);
        QVERIFY2(seen(b, 1).isEmpty(), qPrintable(seen(b, 1)));
        pointAt(b.vp, line + QPoint(3, 0));   // on the next title, but it is still this one that is resized
        QCOMPARE(h->cursor().shape(), Qt::SplitHCursor);
        QVERIFY2(seen(b, 1).isEmpty(), qPrintable(seen(b, 1)));
        pointAt(b.vp, line + QPoint(8, 0));
        QCOMPARE(h->cursor().shape(), Qt::ArrowCursor);
        QVERIFY2(seen(b, 2).isEmpty(), qPrintable(seen(b, 2)));
        pointAt(b.vp, line);
        const int was = b.cells.at(1).width();
        QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, b.vp->mapTo(w.get(), line));
        for(int i = 1; i <= 8; ++i) {
            QTest::mouseMove(win, b.vp->mapTo(w.get(), line + QPoint(i * 5, 0)));
            QTest::qWait(10);
            b = barOf(treeOf(*w));
            QVERIFY2(seen(b, 1).isEmpty(), qPrintable(u"dragging: "_s + seen(b, 1)));
        }
        QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, b.vp->mapTo(w.get(), line + QPoint(40, 0)));
        QTest::qWait(50);
        b = barOf(treeOf(*w));
        QCOMPARE(b.cells.at(1).width(), was + 40);
        QVERIFY2(seen(b, 1).isEmpty(), qPrintable(seen(b, 1)));
        // a double click fits the column: its title goes away from under the pointer
        pointAt(b.vp, QPoint(b.cells.at(0).right(), 12));
        h->resizeSection(h->logicalIndex(0), 60);
        QTest::qWait(50);
        b = barOf(treeOf(*w));
        const int under = lit(b);
        QVERIFY(under > 0);
        QVERIFY2(seen(b, under).isEmpty(), qPrintable(seen(b, under)));
    }
    void aColumnThatIsDragged() {
        auto w = open(few());
        QHeaderView* h = treeOf(*w)->header();
        Bar b = barOf(treeOf(*w));
        QWindow* win = w->windowHandle();
        const int moved = h->logicalIndexAt(b.in(1));
        QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, b.vp->mapTo(w.get(), b.in(1)));
        for(int i = 1; i <= 10; ++i) { QTest::mouseMove(win, b.vp->mapTo(w.get(), b.in(1) + (b.in(2) + QPoint(20, 0) - b.in(1)) * i / 10)); QTest::qWait(10); }
        QTest::qWait(60);
        const QImage held = onScreen(b.vp);
        QCOMPARE(hex(pixel(held, b.cells.at(1).left() + 3, 22)), hex(look(false).headerPressed));
        for(int x = 0; x < b.vp->width(); ++x) QVERIFY2(hex(pixel(held, x, 23)) != hex(look(false).headerHover), "held down, no other title lights up");
        QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, b.vp->mapTo(w.get(), b.in(2) + QPoint(20, 0)));
        QTest::qWait(300);
        QCOMPARE(h->visualIndex(moved), 2);
        b = barOf(treeOf(*w));
        QVERIFY2(seen(b, lit(b)).isEmpty(), qPrintable(seen(b, lit(b))));
        sweep([&] { return barOf(treeOf(*w)); }, u"after the drag"_s);
    }
    void theTitlesScrollUnderAPointerThatRests() {
        auto w = open(few(), 560);
        treeOf(*w)->header()->resizeSection(Fm::FolderModel::ColumnFileType, 500);
        QTest::qWait(100);
        auto* bar = treeOf(*w)->horizontalScrollBar();
        QVERIFY2(bar->maximum() > 150, qPrintable(QString::number(bar->maximum())));
        pointAt(barOf(treeOf(*w)).vp, QPoint(200, 12));
        QSet<int> met;
        for(const int to : {60, 150, bar->maximum(), 30, 0}) {
            bar->setValue(to);
            QTest::qWait(30);
            const Bar b = barOf(treeOf(*w));
            met << lit(b);
            QVERIFY2(seen(b, lit(b)).isEmpty(), qPrintable(u"at %1: "_s.arg(to) + seen(b, lit(b))));
        }
        QVERIFY(met.size() >= 2);
        // and with the pointer somewhere else nothing lights up
        pointAt(w.get(), QPoint(300, 5));
        bar->setValue(100);
        QTest::qWait(30);
        QVERIFY2(seen(barOf(treeOf(*w)), -1).isEmpty(), qPrintable(seen(barOf(treeOf(*w)), -1)));
    }
    void theMenuOfTheTitles() {
        if(qGuiApp->devicePixelRatio() != 1.0) QSKIP("this platform does not find a menu under the pointer at a scale above 100 %");
        auto w = open(few());
        const Bar b = barOf(treeOf(*w));
        pointAt(b.vp, b.in(1));
        QString during = u"no menu"_s, after;
        QTimer::singleShot(200, qApp, [&] {
            auto* menu = QApplication::activePopupWidget();
            if(!menu) return;
            pointAt(menu, menu->rect().center());
            during = seen(b, -1);
            menu->close();
        });
        Q_EMIT treeOf(*w)->header()->customContextMenuRequested(b.in(1));
        QTest::qWait(300);
        QVERIFY2(during.isEmpty(), qPrintable(during));
        sweep([&] { return barOf(treeOf(*w)); }, u"after the menu"_s);
    }
    void aWindowWithoutTheFocus() {
        auto w = open(few());
        QWidget front;
        front.setGeometry(w->x() + 100, w->y() + 300, 200, 100);
        front.show();
        QVERIFY(QTest::qWaitForWindowExposed(&front));
        front.activateWindow();
        QTRY_VERIFY(!w->isActiveWindow());
        sweep([&] { return barOf(treeOf(*w)); }, u"inactive"_s);
    }
    void rightToLeft() {
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);
        auto w = open(few());
        QVERIFY(treeOf(*w)->header()->isRightToLeft());
        for(const bool dark : {false, true}) {
            theme(dark);
            const auto bar = [&] { return barOf(treeOf(*w)); };
            sweep(bar, u"right to left"_s);
            if(QTest::currentTestFailed()) return;
            // sorting and resizing leave every divider there
            for(const int column : {Fm::FolderModel::ColumnFileSize, Fm::FolderModel::ColumnFileType, Fm::FolderModel::ColumnFileName}) {
                treeOf(*w)->sortByColumn(column, Qt::AscendingOrder);
                QTest::qWait(50);
                QVERIFY2(seen(bar(), -1).isEmpty(), qPrintable(u"sorted by %1: "_s.arg(column) + seen(bar(), -1)));
                treeOf(*w)->header()->resizeSection(column, treeOf(*w)->header()->sectionSize(column) + 13);
                QTest::qWait(50);
                QVERIFY2(seen(bar(), -1).isEmpty(), qPrintable(u"resized %1: "_s.arg(column) + seen(bar(), -1)));
            }
        }
    }

    // ---- with the wheel (docs/fidelity/wheel-scroll.md) ---------------------------------------------------------------------------------------
    // The pointer rests on a title and the wheel turns: a notch down moves the rows from anywhere over the titles, the tilted wheel moves the titles,
    // and the light goes to the one that ends up under the pointer.
    static void turnWheel(const Bar& b, const QPoint& at, const QPoint& angle) {
        QWidget* top = b.vp->window();
        QTest::wheelEvent(top->windowHandle(), b.vp->mapTo(top, at), angle);
        QTest::qWait(60);
    }
    static void theWheelOverTheTitlesOf(const std::function<Bar()>& bar, QScrollBar* down, QScrollBar* across, const QString& place) {
        QVERIFY2(down->maximum() > 0, qPrintable(place + u": nothing to scroll down"_s));
        QVERIFY2(across->maximum() > 150, qPrintable(place + u": the titles fit, %1"_s.arg(across->maximum())));
        const QPoint at(200, 12);
        pointOutside(bar().vp);
        pointAt(bar().vp, at);
        QVERIFY2(seen(bar(), lit(bar())).isEmpty(), qPrintable(place + u": "_s + seen(bar(), lit(bar()))));
        turnWheel(bar(), at, QPoint(0, -120));
        QVERIFY2(down->value() > 0, qPrintable(place + u": the notch over a title moved nothing"_s));
        QCOMPARE(across->value(), 0);
        QVERIFY2(seen(bar(), lit(bar())).isEmpty(), qPrintable(place + u", after a notch down: "_s + seen(bar(), lit(bar()))));
        QSet<int> met{lit(bar())};
        for(int i = 0; i < 40 && across->value() < across->maximum(); ++i) {
            turnWheel(bar(), at, QPoint(-120, 0));
            met << lit(bar());
            QVERIFY2(seen(bar(), lit(bar())).isEmpty(), qPrintable(place + u", titles at %1: "_s.arg(across->value()) + seen(bar(), lit(bar()))));
        }
        QVERIFY2(across->value() > 150, qPrintable(place + u": the tilted wheel left the titles at %1"_s.arg(across->value())));
        QVERIFY(met.size() >= 2);
    }
    void theWheelOverTheTitles() {
        if(qGuiApp->devicePixelRatio() != 1.0) QSKIP("the wheel and the light are the same at every scale; the sweeps above cover the scales");
        const QString many = fixture_.filePath(u"many"_s);
        QVERIFY(QDir().mkpath(many));
        for(int i = 0; i < 200; ++i) { QFile f(many + u"/item %1.txt"_s.arg(i, 3, 10, QLatin1Char('0'))); QVERIFY(f.open(QIODevice::WriteOnly)); }
        {
            auto w = open(many, 560);
            QTreeView* tree = treeOf(*w);
            tree->header()->resizeSection(Fm::FolderModel::ColumnFileType, 500);
            QTest::qWait(150);
            theWheelOverTheTitlesOf([&] { return barOf(tree); }, tree->verticalScrollBar(), tree->horizontalScrollBar(), u"folder"_s);
            if(QTest::currentTestFailed()) return;
            // the piece of the first title left of the header widget turns the list too
            auto* margin = w->currentPage()->folderView()->findChild<QWidget*>(u"explorerHeaderMargin"_s);
            QVERIFY(margin);
            tree->horizontalScrollBar()->setValue(0);
            tree->verticalScrollBar()->setValue(0);
            QTest::wheelEvent(w->windowHandle(), margin->mapTo(w.get(), margin->rect().center()), QPoint(0, -120));
            QTRY_VERIFY(tree->verticalScrollBar()->value() > 0);
        }
        {
            ExplorerFdParts parts;
            parts.resize(560, 400);
            parts.show();
            QVERIFY(QTest::qWaitForWindowExposed(&parts));
            parts.setDirectory(many);
            const auto list = [&] { return qobject_cast<QTreeView*>(parts.view()->childView()); };
            QTRY_VERIFY(list() && list()->model() && list()->model()->rowCount() == 200);
            parts.view()->setUserColumnWidths({250, 400, 120, 80});
            QTest::qWait(200);
            theWheelOverTheTitlesOf([&] { return barOf(list()); }, list()->verticalScrollBar(), list()->horizontalScrollBar(), u"dialog"_s);
            if(QTest::currentTestFailed()) return;
        }
        g_drives = 24;   // enough to scroll down
        const auto two = qScopeGuard([] { g_drives = 2; });
        auto w = open(few(), 560);
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(300);
        auto* page = w->findChild<ExplorerComputerPage*>();
        QVERIFY(page && page->isVisible());
        page->setModeId("details");
        page->setColumnWidths({{0, 400}, {1, 300}});   // the titles do not fit: something to scroll across
        QTest::qWait(150);
        theWheelOverTheTitlesOf([&] { return barOf(page); }, page->verticalScrollBar(), page->horizontalScrollBar(), u"This PC"_s);
    }

    // ---- the cost --------------------------------------------------------------------------------------------------------------------------
    void onlyTheTwoTitlesArePainted() {
        auto w = open(few());
        {
            QTreeView* tree = treeOf(*w);
            theCost(barOf(tree), tree->viewport(), u"folder"_s);
            if(QTest::currentTestFailed()) return;
        }
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(300);
        auto* page = w->findChild<ExplorerComputerPage*>();
        page->setModeId("details");
        QTest::qWait(100);
        theCost(barOf(page), nullptr, u"This PC"_s);
    }

    void theRecycleBin() {
        if(qEnvironmentVariableIsEmpty("TRASHLIVE_HOME")) QSKIP("runs inside tests/nav/run-trashlive.sh");
        const QString bin = qEnvironmentVariable("XDG_DATA_HOME") + u"/Trash"_s;
        QVERIFY(QDir().mkpath(bin + u"/files"_s) && QDir().mkpath(bin + u"/info"_s));
        QFile i(bin + u"/info/velho.txt.trashinfo"_s), f(bin + u"/files/velho.txt"_s);
        QVERIFY(i.open(QIODevice::WriteOnly) && f.open(QIODevice::WriteOnly));
        i.write("[Trash Info]\nPath=/home/u/velho.txt\nDeletionDate=2026-12-02T10:00:00\n");
        i.close(); f.close();
        auto w = open(few(), roomy(1200));
        w->chdir(Fm::FilePath::fromUri("trash:///"));
        QTRY_VERIFY_WITH_TIMEOUT(treeOf(*w)->model()->rowCount() > 0 && explorerIsTrashRoot(w->currentPage()->path()), 30000);
        QTest::qWait(300);
        for(const bool dark : {false, true}) {
            theme(dark);
            sweep([&] { return barOf(treeOf(*w)); }, dark ? u"Recycle Bin, dark"_s : u"Recycle Bin"_s);
            if(QTest::currentTestFailed()) return;
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    if(qEnvironmentVariableIsEmpty("TRASHLIVE_HOME")) {   // (there HOME, XDG_* and the D-Bus session are private already)
        qputenv("QT_QPA_PLATFORMTHEME", "");
        qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
        qputenv("HOME", config.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
        qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
        qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
        qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    }
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"header-hover-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    HeaderHoverTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_headerhover.moc"
