// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// p20: Ctrl + mouse wheel changes the size of the icons, then the view mode (docs/fidelity/ctrl-wheel-zoom.md). Real wheel events through the native window
// (QTest::wheelEvent), real windows, offscreen. ctrl-wheel-zoom.json holds what was measured on Windows 11; the table of the app is checked against it.
// The Recycle Bin slot runs inside tests/nav/run-trashlive.sh (a private bin): tst_ctrlwheel theRecycleBin
#include "explorerhoverselect.h"
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercomputerpage.h"
#include "explorercontent.h"
#include "explorerfdcore.h"
#include "explorerfdmemory.h"
#include "explorerfdparts.h"
#include "explorerfdthumbs.h"
#include "explorerfolderviews.h"
#include "explorersearchmodel.h"
#include "explorerzoom.h"
#include "settings.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/folderitemdelegate.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/sidepane.h>
#include <QtTest>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCursor>
#include <QHoverEvent>
#include <QListView>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QMenu>
#include <QLineEdit>
#include <QTabBar>
#include <QToolButton>
#include <QTreeView>
#include <QWindow>
#include <functional>
#include <tuple>
#include <dlfcn.h>
#include <time.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

// Every layout of a list goes through here: libfm's list takes the function from the first library that has it, which is this program.
static int g_layouts = 0;
extern "C" __attribute__((visibility("default"), used)) void _ZN9QListView13doItemsLayoutEv(QListView* list) {   // QListView::doItemsLayout()
    static const auto real = reinterpret_cast<void (*)(QListView*)>(::dlsym(RTLD_NEXT, "_ZN9QListView13doItemsLayoutEv"));
    if(list->layoutMode() == QListView::SinglePass && list->model() && list->model()->rowCount() > 0) ++g_layouts;   // (a batch of one row costs nothing)
    real(list);
}

namespace {
double cpuMs() { timespec ts; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6; }
constexpr auto Ctrl = Qt::ControlModifier;
}

class CtrlWheelTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_;
    using WinPtr = std::unique_ptr<MainWindow>;
    static Settings& st() { return static_cast<Application*>(qApp)->settings(); }
    static ExplorerFolderViews& store() { return *ExplorerFolderViews::instance(); }
    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
    static View* viewOf(MainWindow& w) { return w.currentPage()->folderView(); }
    static QAbstractItemView* listOf(MainWindow& w) { return viewOf(w)->childView(); }

    WinPtr open(const QString& dir, const char* mode = nullptr) {
        WinPtr w(new MainWindow(fp(dir)));
        w->resize(1000, 640);
        w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        w->activateWindow();
        for(int i = 0; i < 300 && !(listOf(*w)->model() && listOf(*w)->model()->rowCount() > 0); ++i) QTest::qWait(20);
        QTest::qWait(100);
        if(mode) { explorerApplyViewMode(w->currentPage(), mode); QTest::qWait(60); }
        return w;
    }
    // the wheel over a widget, through its window, as the mouse does it
    static void wheel(QWidget* over, int units, Qt::KeyboardModifiers mods = Ctrl, QPoint at = QPoint(), QPoint pixels = QPoint(), Qt::ScrollPhase phase = Qt::NoScrollPhase) {
        QWidget* top = over->window();
        if(at.isNull()) at = over->rect().center();
        QTest::wheelEvent(top->windowHandle(), over->mapTo(top, at), QPoint(0, units), pixels, mods, phase);
    }
    // whole notches, each one done before the next
    static void roll(MainWindow& w, int notches, QPoint at = QPoint()) {
        for(int i = 0; i < qAbs(notches); ++i) { wheel(listOf(w)->viewport(), notches > 0 ? 120 : -120, Ctrl, at); QCoreApplication::processEvents(); }
    }
    static QString where(MainWindow& w) {   // "mode" or "mode@px"
        const char* id = w.currentPage()->explorerViewModeId();
        const int px = w.currentPage()->explorerViewIconPx();
        return QString::fromLatin1(id ? id : "?") + (px ? u'@' + QString::number(px) : QString());
    }
    static QString checkedRow(MainWindow& w) {
        const auto* group = w.findChild<QMenu*>(u"menu_View_2"_s);
        QStringList on;
        for(auto* a : group->actions()) if(a->isChecked() && explorerViewModeSpec(a->data().toByteArray().constData())) on << a->data().toString();
        return on.join(u',');
    }
    static QJsonObject onDisk(const QString& key) {
        QFile f(st().profileDir(st().profileName()) + u"/folder-views.json"_s);
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object().value(u"folders"_s).toObject().value(key).toObject() : QJsonObject();
    }
    static QStringList selectedNames(MainWindow& w) {
        QStringList out;
        for(const auto& f : w.currentPage()->selectedFiles()) out << f->displayName();
        out.sort();
        return out;
    }
    static QModelIndex named(MainWindow& w, const QString& name) {
        auto* m = listOf(w)->model();
        for(int r = 0; r < m->rowCount(); ++r) if(m->index(r, 0).data().toString() == name) return m->index(r, 0);
        return {};
    }
    QString few() const { return fixture_.filePath(u"few"_s); }
    QString many() const { return fixture_.filePath(u"many"_s); }
    QString photos() const { return fixture_.filePath(u"photos"_s); }

    static constexpr int kDwell = 200;
    struct OneClick {
        OneClick() { st().setSingleClick(true); st().setAutoSelectionDelay(kDwell); }
        ~OneClick() { st().setSingleClick(false); st().setAutoSelectionDelay(600); QCursor::setPos(0, 0); }
    };
    static QStringList selectedIn(QAbstractItemView* list) {
        QStringList out;
        for(const QModelIndex& i : list->selectionModel()->selectedIndexes()) if(i.column() == 0) out << i.data().toString();
        out.sort();
        return out;
    }
    static QStringList selectThree(QAbstractItemView* list) {
        const auto rows = qobject_cast<QTreeView*>(list) ? QItemSelectionModel::Rows : QItemSelectionModel::NoUpdate;
        list->setFocus();
        list->selectionModel()->clearSelection();
        for(const int r : {1, 3, 5}) list->selectionModel()->select(list->model()->index(r, 0), QItemSelectionModel::Select | rows);
        list->selectionModel()->setCurrentIndex(list->model()->index(5, 0), QItemSelectionModel::NoUpdate);
        return selectedIn(list);
    }
    static QPoint overItem(QAbstractItemView* list, int row) {
        const QRect r = list->visualRect(list->model()->index(row, 0));
        return list->viewport()->mapToGlobal(QPoint(r.left() + qMin(r.width(), 120) / 2, qobject_cast<QTreeView*>(list) ? r.center().y() : r.top() + qMin(r.height() / 2, 30)));
    }
    // what Qt sends by itself when things move under the pointer
    static void sameHover(QAbstractItemView* list) {
        const QPointF global = QCursor::pos(), local = list->viewport()->mapFromGlobal(global);
        QHoverEvent e(QEvent::HoverMove, local, global, local);
        QCoreApplication::sendEvent(list->viewport(), &e);
    }
    void restingPointerIn(const std::function<QAbstractItemView*()>& list, const QString& place) {
        for(const auto& c : QList<std::tuple<const char*, int, Qt::KeyboardModifiers>>{{"Ctrl + wheel up", 120, Ctrl}, {"Ctrl + wheel down", -120, Ctrl}, {"Shift + wheel", -120, Qt::ShiftModifier}, {"wheel", -120, Qt::NoModifier}, {"wheel back", 120, Qt::NoModifier}}) {
            const QString what = place + u", "_s + QLatin1String(std::get<0>(c));
            QCursor::setPos(list()->viewport()->mapToGlobal(list()->viewport()->rect().bottomRight() - QPoint(2, 2)));
            QTest::qWait(kDwell + 60);
            const QStringList want = selectThree(list());
            QCOMPARE(want.size(), 3);
            QCursor::setPos(overItem(list(), 8));   // it moved, and rests from now on
            QTest::qWait(30);
            for(int i = 0; i < 3; ++i) { wheel(list()->viewport(), std::get<1>(c), std::get<2>(c)); QTest::qWait(20); sameHover(list()); }
            QTest::qWait(kDwell * 3);
            sameHover(list());
            QTest::qWait(kDwell * 2);
            QVERIFY2(selectedIn(list()) == want, qPrintable(what + u": "_s + selectedIn(list()).join(u',')));
        }
        // things move without the wheel: another mode or size of the window, the keyboard, the scroll bar
        auto* bar = list()->verticalScrollBar()->maximum() > 0 ? list()->verticalScrollBar() : list()->horizontalScrollBar();
        const QStringList want = selectThree(list());
        QCursor::setPos(overItem(list(), 9));
        QTest::qWait(30);
        if(bar->maximum() > 0) { const int was = bar->value(); bar->setValue(was > 0 ? 0 : bar->maximum()); QVERIFY(bar->value() != was); }
        else { qInfo().noquote() << place << "has nothing to scroll"; wheel(list()->viewport(), -120, Qt::NoModifier); }
        sameHover(list());
        QTest::qWait(kDwell * 4);
        QVERIFY2(selectedIn(list()) == want, qPrintable(place + u", scroll bar: "_s + selectedIn(list()).join(u',')));
        if(bar->maximum() > 0) {   // there and back: the same item in the same place, but the pointer did not move since
            QCursor::setPos(overItem(list(), bar->value() == 0 ? 9 : list()->model()->rowCount() - 5));
            QTest::qWait(30);
            const int was = bar->value();
            bar->setValue(was > 0 ? was - 1 : was + 1);
            bar->setValue(was);
            QTest::qWait(kDwell * 4);
            QVERIFY2(selectedIn(list()) == want, qPrintable(place + u", there and back: "_s + selectedIn(list()).join(u',')));
        }
        // the pointer moves and rests: that still selects
        bar->setValue(0);
        QTest::qWait(50);
        QTest::keyRelease(list()->window()->windowHandle(), Qt::Key_Control, Qt::NoModifier);   // nothing is held
        QCOMPARE(QGuiApplication::keyboardModifiers(), Qt::KeyboardModifiers(Qt::NoModifier));
        const QString name = list()->model()->index(7, 0).data().toString();
        QCursor::setPos(overItem(list(), 7));
        QTRY_VERIFY2(selectedIn(list()) == QStringList{name}, qPrintable(place + u", moved: "_s + selectedIn(list()).join(u',')));
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        QDir d(fixture_.path());
        for(const char* n : {"few", "few/Pasta", "many", "photos"}) QVERIFY(d.mkdir(QString::fromLatin1(n)));
        const auto put = [](const QString& p) { QFile f(p); if(f.open(QIODevice::WriteOnly)) f.write("x"); };
        for(int i = 0; i < 12; ++i) put(few() + u"/item %1.txt"_s.arg(i, 2, 10, QLatin1Char('0')));
        for(int i = 0; i < 5000; ++i) put(many() + u"/arquivo %1.txt"_s.arg(i, 4, 10, QLatin1Char('0')));
        for(int i = 0; i < 60; ++i) {
            QImage img(640, 480, QImage::Format_RGB32);
            img.fill(QColor::fromHsv(i * 6, 200, 220));
            QVERIFY(img.save(photos() + u"/foto %1.png"_s.arg(i, 2, 10, QLatin1Char('0'))));
        }
    }
    void init() { store().clear(); st().setRememberFolderViews(true); st().setFolderViewDefault(Settings::factoryFolderViewDefault()); }

    // ---- the rule, against every number measured -------------------------------------------------------------------------------------------
    static QJsonObject measured() { QFile f(QStringLiteral(CTRL_WHEEL_JSON)); return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject(); }
    static QString asMeasured(const ExplorerZoom::Stop& s) {   // "icons 96", as the fixture says it (icons: the name below, small: beside)
        const auto below = QList<QByteArray>{"list", "details", "tiles", "content"};
        if(below.contains(s.mode)) return QString::fromLatin1(s.mode);
        return (ExplorerZoom::layoutOf(s) == "icons" ? u"icons "_s : u"small "_s) + QString::number(s.px);
    }
    static QString said(const QJsonValue& v) {
        const QString kind = v.toArray().at(0).toString();
        return kind == u"icons" || kind == u"small" ? kind + u' ' + QString::number(v.toArray().at(1).toInt()) : kind;
    }
    static QString stepped(const ExplorerZoom::Stop& from, int steps) { return asMeasured(ExplorerZoom::walk(from, steps, [](const QByteArray&) { return true; }).value_or(from)); }

    void theSequenceIsTheMeasuredOne() {
        const QJsonObject m = measured();
        QCOMPARE(m.value(u"notch"_s).toObject().size(), 241);
        QStringList wrong;
        const auto check = [&](const QString& what, const QString& is, const QString& want) { if(is != want) wrong << what + u": "_s + is + u", Windows "_s + want; };
        const auto notch = m.value(u"notch"_s).toObject();
        for(auto it = notch.begin(); it != notch.end(); ++it) {
            const int px = it.key().toInt();
            const ExplorerZoom::Stop from{ExplorerZoom::modeOfSize(px), px};
            check(it.key() + u" up"_s, stepped(from, 1), said(it.value().toArray().at(0)));
            check(it.key() + u" down"_s, stepped(from, -1), said(it.value().toArray().at(1)));
        }
        const auto named = m.value(u"named"_s).toObject();
        for(auto it = named.begin(); it != named.end(); ++it) {
            const ExplorerZoom::Stop from{it.key().toLatin1(), explorerViewModeSpec(it.key().toLatin1().constData())->windowsIconPx};
            check(it.key() + u" up"_s, stepped(from, 1), said(it.value().toObject().value(u"up"_s)));
            check(it.key() + u" down"_s, stepped(from, -1), said(it.value().toObject().value(u"down"_s)));
        }
        const auto way = [&](const char* key, ExplorerZoom::Stop from, int step) {
            const QJsonArray a = m.value(QLatin1String(key)).toArray();
            for(int i = 0; i < a.size(); ++i) check(QLatin1String(key) + u' ' + QString::number(i), stepped(from, i * step), said(a.at(i)));
            check(QLatin1String(key) + u" end"_s, stepped(from, int(a.size() + 5) * step), said(a.last()));   // it stops there
        };
        way("down_from_256", {"xl", 256}, -1);
        way("up_from_content", {"content", 32}, 1);
        QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(u"\n"_s)));
    }

    // Tiles and Content have no layout in folders: the way ends at Details
    void aModeFoldersDoNotHaveIsPassedOver() {
        const auto folders = [](const QByteArray& mode) { return explorerViewModeSpec(mode.constData())->available; };
        QVERIFY(!ExplorerZoom::walk({"details", 16}, -1, folders));
        QVERIFY(!ExplorerZoom::walk({"xl", 256}, 1, folders));
        QCOMPARE(ExplorerZoom::walk({"xl", 256}, -100, folders)->mode, QByteArray("details"));
        QCOMPARE(ExplorerZoom::walk({"details", 16}, 1, [](const QByteArray& mode) { return mode != "list"; })->mode, QByteArray("s"));
    }

    // every notch makes the icons on the screen bigger, also around "Large icons", which this application draws 10 % bigger than Windows
    void everyNotchChangesTheIconsOnScreen() {
        int last = 0;
        for(int p = 0; p <= ExplorerZoom::kPositions; p += 2) {
            const int px = ExplorerZoom::sizeAt(p), edge = View::iconEdgeBetween(px);
            QVERIFY2(edge > last, QByteArray::number(px).constData());
            last = edge;
        }
        QCOMPARE(View::iconEdgeBetween(48), 48);
        QVERIFY(View::iconEdgeBetween(95) < 106 && View::iconEdgeBetween(102) > 106);
        QCOMPARE(View::iconEdgeBetween(256), 256);
    }

    // ---- the wheel over a folder -----------------------------------------------------------------------------------------------------------
    void theWheelWalksTheWholeWayInAFolder() {
        auto w = open(few(), "xl");
        QPointer<QAbstractItemView> list = listOf(*w);
        const QJsonArray down = measured().value(u"down_from_256"_s).toArray();
        for(int i = 1; i < down.size(); ++i) {
            roll(*w, -1);
            const QString want = said(down.at(i));
            if(want == u"tiles" || want == u"content") { QCOMPARE(where(*w), u"details"_s); continue; }
            const int px = viewOf(*w)->nominalIconSize(viewOf(*w)->viewMode()).width();
            const QByteArray id = w->currentPage()->explorerViewModeId();
            QCOMPARE(asMeasured({id, px}), want);
            // the marked row: the biggest named size that is not bigger; the buttons of the status bar only for their own
            QCOMPARE(checkedRow(*w), want == u"list" || want == u"details" ? want : px >= 256 ? u"xl"_s : px >= 96 ? u"l"_s : px >= 48 ? u"m"_s : u"s"_s);
            QCOMPARE(w->findChild<QToolButton*>(u"explorerStatusLargeIcons"_s)->isChecked(), false);   // (96 is not on this way)
            QCOMPARE(w->findChild<QToolButton*>(u"explorerStatusDetails"_s)->isChecked(), want == u"details");
            QCOMPARE(viewOf(*w)->betweenModes(viewOf(*w)->viewMode()) ? View::iconEdgeBetween(px) : View::iconEdgeFor(viewOf(*w)->viewMode(), px), listOf(*w)->iconSize().width());
            auto* lv = qobject_cast<QListView*>(listOf(*w));
            QCOMPARE(lv != nullptr, want != u"details"_s);
            if(lv) {
                QCOMPARE(lv->viewMode() == QListView::IconMode, want.startsWith(u"icons"));   // the name under the icon / beside it
                QVERIFY2(list == lv, "the list was made again for a size");
            }
        }
        roll(*w, 60);
        QCOMPARE(where(*w), u"xl"_s);
        roll(*w, 1);
        QCOMPARE(where(*w), u"xl"_s);
    }

    void aPlainWheelScrollsAndChangesNothing() {
        auto w = open(many(), "l");
        auto* bar = listOf(*w)->verticalScrollBar();
        for(const auto mods : {Qt::KeyboardModifiers(Qt::NoModifier), Qt::KeyboardModifiers(Qt::ShiftModifier)}) {
            bar->setValue(0);
            for(int i = 0; i < 3; ++i) wheel(listOf(*w)->viewport(), -120, mods);
            QTRY_VERIFY(bar->value() > 0);
            QTest::qWait(300);   // (the smooth scroll of libfm)
            QCOMPARE(where(*w), u"l"_s);
        }
        // and Ctrl + wheel does not scroll at the end of the way either
        explorerApplyViewMode(w->currentPage(), "xl");
        QTest::qWait(100);
        bar->setValue(0);
        wheel(listOf(*w)->viewport(), 120);
        listOf(*w)->verticalScrollBar()->setValue(500);
        wheel(listOf(*w)->viewport(), 120);
        QTest::qWait(300);
        QCOMPARE(listOf(*w)->verticalScrollBar()->value(), 500);
    }

    void smallTurnsAddUpAndABigOneIsOneStep() {
        auto w = open(few(), "l");
        QWidget* vp = listOf(*w)->viewport();
        for(int i = 0; i < 3; ++i) wheel(vp, 30);
        QCoreApplication::processEvents();
        QCOMPARE(where(*w), u"l"_s);
        wheel(vp, 30);
        QTRY_COMPARE(where(*w), u"l@102"_s);
        wheel(vp, 90);
        wheel(vp, -30);   // the other way: what was left is forgotten
        wheel(vp, 60);
        wheel(vp, 30);
        QCoreApplication::processEvents();
        QCOMPARE(where(*w), u"l@102"_s);
        wheel(vp, 30);
        QTRY_COMPARE(where(*w), u"l@110"_s);
        wheel(vp, 600);   // one event, one step, as on Windows
        QTRY_COMPARE(where(*w), u"l@118"_s);
        // the wheel rested in between
        wheel(vp, 90);
        QTest::qWait(ExplorerZoom::Wheel::kRestMs + 100);
        wheel(vp, 90);
        QCoreApplication::processEvents();
        QCOMPARE(where(*w), u"l@118"_s);
    }

    void theOtherModifiersAndTheSidewaysWheel() {
        auto w = open(few(), "l");
        QWidget* vp = listOf(*w)->viewport();
        QWidget* top = w.get();
        const QPointF at = vp->mapTo(top, vp->rect().center());
        wheel(vp, 120, Ctrl | Qt::ShiftModifier);
        QTRY_COMPARE(where(*w), u"l@102"_s);
        QTest::wheelEvent(top->windowHandle(), at, QPoint(120, 0), {}, Ctrl | Qt::AltModifier);   // what Qt makes of the wheel with Alt
        QTRY_COMPARE(where(*w), u"l@110"_s);
        QTest::wheelEvent(top->windowHandle(), at, QPoint(120, 0), {}, Ctrl);
        for(const auto mods : {Qt::KeyboardModifiers(Qt::ShiftModifier), Qt::KeyboardModifiers(Qt::AltModifier)}) QTest::wheelEvent(top->windowHandle(), at, QPoint(0, 120), {}, mods);
        QTest::qWait(50);
        QCOMPARE(where(*w), u"l@110"_s);
    }

    // the row of "Small icons" and of the bigger ones grows with the icon, a pixel for a pixel
    void theRowsGrowWithTheIcon() {
        auto w = open(few(), "s");
        const auto row = [&] { return listOf(*w)->visualRect(listOf(*w)->model()->index(1, 0)).height(); };
        const int at16 = row();
        while(where(*w) != u"s@31"_s) {
            roll(*w, 1);
            QCOMPARE(row() - at16, listOf(*w)->iconSize().height() - 16);
        }
        roll(*w, 1);
        const int rest = row() - listOf(*w)->iconSize().height();
        while(where(*w) != u"xl"_s) {
            roll(*w, 1);
            QCOMPARE(row() - listOf(*w)->iconSize().height(), rest);
        }
    }

    void aTouchpadMakesOneStepPerNotchAndItsMomentumNone() {
        auto w = open(few(), "l");
        QWidget* vp = listOf(*w)->viewport();
        wheel(vp, 8, Ctrl, {}, QPoint(0, 1), Qt::ScrollBegin);
        for(int i = 0; i < 20; ++i) wheel(vp, 8, Ctrl, {}, QPoint(0, 1), Qt::ScrollUpdate);   // 160 units and the 8 of the beginning
        for(int i = 0; i < 100; ++i) wheel(vp, 60, Ctrl, {}, QPoint(0, 8), Qt::ScrollMomentum);
        QTest::qWait(50);
        QCOMPARE(where(*w), u"l@102"_s);
        wheel(vp, 100, Ctrl, {}, QPoint(0, 8), Qt::ScrollUpdate);   // (nothing is left of the gesture before)
        QTest::qWait(50);
        QCOMPARE(where(*w), u"l@102"_s);
    }

    // turns that arrive faster than the list is laid out all count
    void fastNotchesAreNotLost() {
        auto w = open(few(), "l");
        QWidget* vp = listOf(*w)->viewport();
        const QPointF at(vp->rect().center());
        for(int i = 0; i < 10; ++i) QCoreApplication::postEvent(vp, new QWheelEvent(at, vp->mapToGlobal(at), {}, QPoint(0, -120), Qt::NoButton, Ctrl, Qt::NoScrollPhase, false));
        QCoreApplication::processEvents();
        QTRY_COMPARE(viewOf(*w)->nominalIconSize(viewOf(*w)->viewMode()).width(), 47);
    }

    void whatWasLeftIsForgottenWithCtrl() {
        auto w = open(few(), "l");
        QWidget* vp = listOf(*w)->viewport();
        wheel(vp, 90);
        QTest::keyRelease(w->windowHandle(), Qt::Key_Control);
        wheel(vp, 90);
        QTest::qWait(30);
        QCOMPARE(where(*w), u"l"_s);
        wheel(vp, 30);
        QTRY_COMPARE(where(*w), u"l@102"_s);
    }

    // the pixels: every size of the way and the named ones, drawn bigger than the one before, also just after the notch (the old picture, scaled)
    void whatIsDrawnGrowsAtEveryNotch() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkdir(u"a pasta"_s));
        QImage img(900, 600, QImage::Format_RGB32);
        img.fill(QColor(230, 20, 20));
        QVERIFY(img.save(dir.filePath(u"b foto.png"_s)));
        QFile f(dir.filePath(u"c texto.txt"_s));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        auto w = open(dir.path(), "xl");
        const auto drawn = [&](int r) {   // the extent of what is drawn in the place of the icon, in pixels
            auto* list = listOf(*w);
            const QRect item = list->visualRect(list->model()->index(r, 0));
            const QImage shot = list->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32);
            const QRgb ground = shot.pixel(shot.width() - 3, shot.height() - 3);
            const bool below = viewOf(*w)->viewMode() != Fm::FolderView::CompactMode;
            const QRect place = below ? QRect(item.left(), item.top(), item.width(), list->iconSize().height() + 2) : QRect(item.left(), item.top(), list->iconSize().width() + 6, item.height());
            QRect ink;
            for(int y = place.top(); y <= place.bottom(); ++y)
                for(int x = place.left(); x <= place.right(); ++x) {
                    if(!shot.rect().contains(x, y)) continue;
                    const QColor c(shot.pixel(x, y)), g(ground);
                    if(qAbs(c.red() - g.red()) + qAbs(c.green() - g.green()) + qAbs(c.blue() - g.blue()) > 24) ink |= QRect(x, y, 1, 1);
                }
            return qMax(ink.width(), ink.height());
        };
        listOf(*w)->clearSelection();
        listOf(*w)->selectionModel()->clearCurrentIndex();
        const auto picture = [&] {
            const QRect item = listOf(*w)->visualRect(listOf(*w)->model()->index(1, 0));
            const QColor c = listOf(*w)->viewport()->grab().toImage().pixelColor(item.center().x(), item.top() + listOf(*w)->iconSize().height() / 2);
            return c.red() > 200 && c.green() < 60;
        };
        QTRY_VERIFY_WITH_TIMEOUT(picture(), 20000);
        QMap<int, QList<int>> at;    // size -> folder, picture, file
        const auto note = [&](const char* when) {
            const int px = viewOf(*w)->nominalIconSize(viewOf(*w)->viewMode()).width();
            const QList<int> now{drawn(0), drawn(1), drawn(2)};
            if(at.contains(px)) for(int i = 0; i < 3; ++i) QVERIFY2(qAbs(at[px][i] - now[i]) <= 1, qPrintable(QStringLiteral("%1 px, %2: item %3 is %4, was %5").arg(px).arg(QLatin1String(when)).arg(i).arg(now[i]).arg(at[px][i])));
            else at[px] = now;
        };
        QTest::qWait(400);
        note("xl");
        while(where(*w) != u"s@17"_s) { roll(*w, -1); note("just after the notch"); if(QTest::currentTestFailed()) return; }
        for(const char* id : {"m", "l"}) {   // the named sizes, which the way passes by, and a notch to both sides of them
            for(const int notch : {1, -1}) {
                explorerApplyViewMode(w->currentPage(), id);
                QTest::qWait(150);
                note(id);
                roll(*w, notch);
                note("beside a named size");
                QTest::qWait(400);   // the picture of its own size has arrived
                note("at rest");
                if(QTest::currentTestFailed()) return;
            }
        }
        QStringList wrong, table;
        for(auto it = std::next(at.cbegin()); it != at.cend(); ++it) {
            const auto before = std::prev(it);
            table << QStringLiteral("%1:%2/%3/%4").arg(it.key()).arg(it->at(0)).arg(it->at(1)).arg(it->at(2));
            for(int i = 0; i < 3; ++i) {
                const bool jump = it->at(i) > before->at(i) * 1.16 + 1.5;
                if(it->at(i) <= before->at(i) && it.key() >= 33) wrong << QStringLiteral("%1 -> %2 px: item %3 drawn %4 -> %5").arg(before.key()).arg(it.key()).arg(i).arg(before->at(i)).arg(it->at(i));
                if(jump) wrong << QStringLiteral("%1 -> %2 px: item %3 jumps %4 -> %5").arg(before.key()).arg(it.key()).arg(i).arg(before->at(i)).arg(it->at(i));
            }
        }
        for(int i = 0; i < table.size(); i += 12) qInfo().noquote() << (i ? "..." : "size:folder/picture/file") << table.mid(i, 12).join(u' ');
        for(const int px : {47, 48, 95, 96, 102, 239, 256}) QVERIFY2(at.contains(px), QByteArray::number(px).constData());
        QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(u"\n"_s)));
    }

    // ---- what stays ------------------------------------------------------------------------------------------------------------------------
    void theSelectionTheCurrentItemAndTheFocusStay() {
        auto w = open(few(), "m");
        auto* list = listOf(*w);
        list->setFocus();
        for(const char* n : {"item 03.txt", "item 07.txt"}) list->selectionModel()->select(named(*w, QString::fromLatin1(n)), QItemSelectionModel::Select);
        list->selectionModel()->setCurrentIndex(named(*w, u"item 07.txt"_s), QItemSelectionModel::NoUpdate);
        const QStringList want{u"item 03.txt"_s, u"item 07.txt"_s};
        QCOMPARE(selectedNames(*w), want);
        for(const int way : {-30, 60, -60}) {   // through Details, which is another view, and back
            for(int i = 0; i < qAbs(way); ++i) {
                roll(*w, way > 0 ? 1 : -1);
                QVERIFY2(selectedNames(*w) == want, qPrintable(where(*w) + u": "_s + selectedNames(*w).join(u',')));
                QCOMPARE(listOf(*w)->currentIndex().siblingAtColumn(0).data().toString(), u"item 07.txt"_s);
                QCOMPARE(QApplication::focusWidget(), listOf(*w));
            }
        }
        if(auto* tree = qobject_cast<QTreeView*>(listOf(*w))) QCOMPARE(tree->selectionModel()->selectedRows().size(), 2);   // whole rows
        else QFAIL("not in Details");
        // the keyboard goes on from the current item
        QTest::keyClick(listOf(*w), Qt::Key_Down);
        QCOMPARE(selectedNames(*w), QStringList{u"item 08.txt"_s});
    }

    void theFocusOfAnotherWidgetStays() {
        auto w = open(few(), "list");
        auto* box = w->findChild<QLineEdit*>(u"explorerSearch"_s);
        QVERIFY(box);
        box->setFocus();
        QTRY_VERIFY(box->hasFocus());
        roll(*w, -1);   // Details: a new view
        QCOMPARE(where(*w), u"details"_s);
        QVERIFY(box->hasFocus());
        roll(*w, 3);
        QVERIFY(box->hasFocus());
    }

    void aNameBeingEditedIsSaved() {
        auto w = open(few(), "l");
        auto* list = listOf(*w);
        list->setCurrentIndex(named(*w, u"item 02.txt"_s));
        list->edit(named(*w, u"item 02.txt"_s));
        QTest::qWait(50);
        QPointer<QTextEdit> editor = list->viewport()->findChild<QTextEdit*>();
        QVERIFY(editor);
        editor->setPlainText(u"outro nome.txt"_s);
        wheel(list->viewport(), 120, Ctrl, QPoint(list->viewport()->width() - 5, list->viewport()->height() - 5));
        QTRY_VERIFY(!editor);
        QTRY_VERIFY(QFile::exists(few() + u"/outro nome.txt"_s));
        QTRY_COMPARE(where(*w), u"l@102"_s);
        QVERIFY(QFile::rename(few() + u"/outro nome.txt"_s, few() + u"/item 02.txt"_s));
        QTRY_VERIFY(named(*w, u"item 02.txt"_s).isValid());
    }

    // the new name exists already: the question comes up, and the size does not change behind it, nor after the answer
    void aQuestionAboutTheNameStopsTheWheel() {
        auto w = open(few(), "l");
        auto* list = listOf(*w);
        list->setCurrentIndex(named(*w, u"item 02.txt"_s));
        list->edit(named(*w, u"item 02.txt"_s));
        QTest::qWait(50);
        QPointer<QTextEdit> editor = list->viewport()->findChild<QTextEdit*>();
        QVERIFY(editor);
        editor->setPlainText(u"item 03.txt"_s);
        int boxes = 0;
        QTimer answer;
        connect(&answer, &QTimer::timeout, this, [&] {
            QWidget* box = QApplication::activeModalWidget();
            if(!box) return;
            ++boxes;
            QCOMPARE(where(*w), u"l"_s);
            QTest::keyClick(box, Qt::Key_Escape);
        });
        answer.start(50);
        wheel(list->viewport(), 120, Ctrl, QPoint(list->viewport()->width() - 5, list->viewport()->height() - 5));
        QTest::qWait(300);
        QVERIFY(boxes > 0);
        QCOMPARE(where(*w), u"l"_s);
        QVERIFY(QFile::exists(few() + u"/item 02.txt"_s) && QFile::exists(few() + u"/item 03.txt"_s));
        if(editor) QTest::keyClick(editor, Qt::Key_Escape);
    }

    // everything of the list answers, nothing beside it does; the pointer decides
    void thePlacesOfTheWindow() {
        auto w = open(many(), "l");
        const auto change = [&](QWidget* over, QPoint at = QPoint()) {
            const QString before = where(*w);
            wheel(over, -120, Ctrl, at);
            QTest::qWait(20);
            return where(*w) != before;
        };
        auto* bar = listOf(*w)->verticalScrollBar();
        QVERIFY(bar->isVisible());
        const int value = bar->value();
        QVERIFY(change(bar));
        QCOMPARE(bar->value(), value);
        QVERIFY(change(viewOf(*w), QPoint(4, 200)));   // the margin
        QVERIFY(change(listOf(*w)->viewport(), QPoint(listOf(*w)->viewport()->width() - 2, 5)));
        w->findChild<QLineEdit*>(u"explorerSearch"_s)->setFocus();
        QVERIFY(change(listOf(*w)->viewport()));
        for(const char* name : {"explorerSearch", "explorerStatusDetails", "explorerView", "explorerTabs"}) {
            auto* other = w->findChild<QWidget*>(QString::fromLatin1(name));
            QVERIFY2(other && other->isVisible(), name);
            QVERIFY2(!change(other), name);
        }
        QVERIFY(!change(w->findChild<Fm::SidePane*>()));
        // a rubber band goes on scrolling
        const QPoint at = listOf(*w)->viewport()->rect().center();
        QWheelEvent band(at, listOf(*w)->viewport()->mapToGlobal(at), {}, QPoint(0, -120), Qt::LeftButton, Ctrl, Qt::NoScrollPhase, false);
        const QString before = where(*w);
        QCoreApplication::sendEvent(listOf(*w)->viewport(), &band);
        QTest::qWait(20);
        QCOMPARE(where(*w), before);
        explorerApplyViewMode(w->currentPage(), "details");
        QTest::qWait(50);
        auto* header = qobject_cast<QTreeView*>(listOf(*w))->header()->viewport();
        wheel(header, 120);
        QTRY_COMPARE(where(*w), u"list"_s);
    }

    // Windows: position' = (position + K) * row' / row - K, K = the viewport from the top of the first row down; whatever the pointer is on or is selected
    void theListScrollsWithTheSizeOfItsRows() {
        auto w = open(many(), "l");
        const auto row = [&] { return qobject_cast<Fm::FolderItemDelegate*>(listOf(*w)->itemDelegateForColumn(0))->itemSize().height(); };
        auto* bar = listOf(*w)->verticalScrollBar();
        const int k = listOf(*w)->viewport()->height();
        const QList<QPoint> pointers{{10, 10}, {400, 300}};
        for(const int notch : {1, -1, -1, 1, 1}) {
            for(const int from : {900, 20000, 61234}) {
                for(const QPoint& at : pointers) {
                    const QString before = where(*w);
                    bar->setValue(0);
                    bar->setValue(from);   // downwards
                    const int old = row();
                    roll(*w, notch, at);
                    QVERIFY(row() != old);
                    QCOMPARE(bar->value(), qRound((from + k) * double(row()) / old - k));
                    roll(*w, -notch, at);
                    QCOMPARE(where(*w), before == u"l"_s ? u"m@95"_s : before);   // (96 is not on the way back)
                }
            }
            roll(*w, notch);
        }
        bar->setValue(0);   // the top stays the top
        roll(*w, 3);
        QCOMPARE(bar->value(), 0);
        roll(*w, -3);
        QCOMPARE(bar->value(), 0);
        bar->setValue(bar->maximum());   // and the end is the end
        roll(*w, -1);
        QCOMPARE(bar->value(), bar->maximum());
    }

    // ... and around the top edge when the list was last scrolled up, or its scroll bar was dragged; a zoom is not a scrolling
    void theEdgeThatStaysIsTheOneOfTheLastScrolling() {
        auto w = open(many(), "l");
        const auto row = [&] { return qobject_cast<Fm::FolderItemDelegate*>(listOf(*w)->itemDelegateForColumn(0))->itemSize().height(); };
        auto* bar = listOf(*w)->verticalScrollBar();
        const int k = listOf(*w)->viewport()->height();
        const auto still = [&] { int v = -1; do { v = bar->value(); QTest::qWait(250); } while(bar->value() != v); };
        const auto check = [&](bool top, const char* what) {
            for(const int notch : {1, 1, -1, -1}) {   // one after the other: the edge stays the same one
                const int from = bar->value(), old = row(), reach = top ? 0 : k;
                roll(*w, notch);
                QVERIFY(row() != old);
                QVERIFY2(bar->value() == qRound((from + reach) * double(row()) / old - reach), what);
            }
        };
        const auto plain = [&](int units, int n) { for(int i = 0; i < n; ++i) { wheel(listOf(*w)->viewport(), units, Qt::NoModifier); QTest::qWait(20); } still(); };
        plain(-120, 6);
        QVERIFY(bar->value() > 0);
        check(false, "wheel down");
        plain(120, 1);
        QVERIFY(bar->value() > 0);
        check(true, "wheel up");
        listOf(*w)->setFocus();
        listOf(*w)->selectionModel()->setCurrentIndex(listOf(*w)->indexAt(listOf(*w)->viewport()->rect().center()), QItemSelectionModel::ClearAndSelect);
        still();
        QTest::keyClick(listOf(*w), Qt::Key_PageDown);
        QTest::keyClick(listOf(*w), Qt::Key_PageDown);
        still();
        check(false, "PageDown");
        const int down = bar->value();
        while(bar->value() >= down) { QTest::keyClick(listOf(*w), Qt::Key_PageUp); still(); }   // (the first one may only move the current item)
        QVERIFY(bar->value() > 0);
        check(true, "PageUp");
        plain(-120, 2);
        bar->setSliderDown(true);   // dragged DOWN
        bar->setSliderPosition(9000);
        bar->setSliderDown(false);
        QCOMPARE(bar->value(), 9000);
        check(true, "scroll bar");
        // the end of the folder: the list gets shorter, which is no scrolling up
        bar->setValue(bar->maximum());
        roll(*w, -4);
        QCOMPARE(bar->value(), bar->maximum());
        bar->setValue(bar->maximum() - 5000);   // up
        bar->setValue(bar->maximum() - 4000);   // down
        w->resize(w->width() + 150, w->height());
        QTest::qWait(100);
        const int from = bar->value(), old = row(), now = listOf(*w)->viewport()->height();
        roll(*w, 1);
        QCOMPARE(bar->value(), qRound((from + now) * double(row()) / old - now));
    }

    void anotherModeStartsAtTheTop() {
        auto w = open(many(), "m");
        roll(*w, -5);
        QCOMPARE(where(*w), u"s@33"_s);
        const auto bars = [&] { return listOf(*w)->verticalScrollBar()->value() + listOf(*w)->horizontalScrollBar()->value(); };
        const auto away = [&] { auto* l = listOf(*w); (l->verticalScrollBar()->maximum() > 0 ? l->verticalScrollBar() : l->horizontalScrollBar())->setValue(700); QVERIFY(bars() > 0); };
        for(const auto& step : QList<QPair<int, QString>>{{-1, u"s@31"_s}, {1, u"s@33"_s}}) { away(); roll(*w, step.first); QCOMPARE(where(*w), step.second); QCOMPARE(bars(), 0); }
        explorerApplyViewMode(w->currentPage(), "s");
        QTest::qWait(50);
        for(const auto& step : QList<QPair<int, QString>>{{-1, u"list"_s}, {-1, u"details"_s}, {1, u"list"_s}, {1, u"s"_s}}) { away(); roll(*w, step.first); QCOMPARE(where(*w), step.second); QCOMPARE(bars(), 0); }
    }

    // ... and stays there: libfm's list scrolls to its current item a moment after it became current
    void anotherModeStaysAtTheTopWithTheCurrentItemFarAway() {
        auto w = open(many(), "details");
        listOf(*w)->setFocus();
        QTest::keyClick(listOf(*w), Qt::Key_End);
        const QString last = listOf(*w)->currentIndex().siblingAtColumn(0).data().toString();
        QCOMPARE(last, u"arquivo 4999.txt"_s);
        for(const int notch : {1, 1, 1, -1, -1, -1, 1}) {
            if(notch < 0) listOf(*w)->horizontalScrollBar()->setValue(4000);
            const QString before = where(*w).section(u'@', 0, 0);
            roll(*w, notch);
            QTest::qWait(150);
            if(before != where(*w).section(u'@', 0, 0)) QVERIFY2(listOf(*w)->horizontalScrollBar()->value() + listOf(*w)->verticalScrollBar()->value() == 0, qPrintable(where(*w)));
            QCOMPARE(listOf(*w)->currentIndex().siblingAtColumn(0).data().toString(), last);
            QCOMPARE(selectedNames(*w), QStringList{last});
        }
        QCOMPARE(where(*w), u"s"_s);
        // the keyboard still brings the current item into view
        QTest::keyClick(listOf(*w), Qt::Key_Up);
        QTRY_VERIFY(listOf(*w)->viewport()->rect().intersects(listOf(*w)->visualRect(listOf(*w)->currentIndex())));
    }

    // ---- one click opens, resting the pointer selects (libfm) ------------------------------------------------------------------------------
    // Only a pointer that MOVED may select by resting: items that pass under a still one are not chosen by the user
    void aRestingPointerDoesNotSelectWhatPassesUnderIt() {
        const OneClick on;
        for(const char* id : {"l", "m", "s", "list", "details"}) {
            auto w = open(photos(), id);
            if(QByteArray(id) != "l" && QByteArray(id) != "m") { w->resize(620, 560); QTest::qWait(200); }   // there is something to scroll
            restingPointerIn([&] { return listOf(*w); }, QString::fromLatin1(id));
            if(QTest::currentTestFailed()) return;
        }
        auto w = open(photos(), "l");
        auto* box = w->findChild<QLineEdit*>(u"explorerSearch"_s);
        box->setFocus();
        QTest::keyClicks(box, u"foto"_s);
        QTRY_VERIFY(w->currentPage()->searchActive() && w->currentPage()->searchSession()->finished());
        QTRY_COMPARE(listOf(*w)->model()->rowCount(), 60);
        QTest::qWait(200);
        restingPointerIn([&] { return listOf(*w); }, u"search"_s);
    }
    // the menu changes the mode, the window its size
    void aRestingPointerAndAnotherLayout() {
        const OneClick on;
        auto w = open(photos(), "l");
        for(const char* id : {"list", "m", "details", "s", "xl"}) {
            const QStringList want = selectThree(listOf(*w));
            QCursor::setPos(overItem(listOf(*w), 6));
            QTest::qWait(30);
            explorerApplyViewMode(w->currentPage(), id);
            QTest::qWait(20);
            sameHover(listOf(*w));
            QTest::qWait(kDwell * 4);
            QVERIFY2(selectedIn(listOf(*w)) == want, qPrintable(QLatin1String(id) + u": "_s + selectedIn(listOf(*w)).join(u',')));
        }
        explorerApplyViewMode(w->currentPage(), "m");
        QTest::qWait(100);
        const QStringList want = selectThree(listOf(*w));
        QCursor::setPos(overItem(listOf(*w), 14));
        QTest::qWait(30);
        w->resize(w->width() - 170, w->height());
        QTest::qWait(30);
        sameHover(listOf(*w));
        QTest::qWait(kDwell * 4);
        QVERIFY2(selectedIn(listOf(*w)) == want, qPrintable(selectedIn(listOf(*w)).join(u',')));
    }
    // two hover events at one place, then the first step of the wheel: the timer of the zoom is not taken for the clock of libfm
    void theZoomKeepsItsOwnTimer() {
        const OneClick on;
        auto w = open(photos(), "m");
        auto* proxy = qobject_cast<ExplorerFolderProxy*>(listOf(*w)->model());
        QCursor::setPos(overItem(listOf(*w), 4));
        sameHover(listOf(*w));
        sameHover(listOf(*w));
        QVERIFY(w->currentPage()->zoomBy(3));   // (the items move, no event of the list comes in between)
        QVERIFY(proxy->holdingThumbnails());
        QTRY_VERIFY_WITH_TIMEOUT(!proxy->holdingThumbnails(), 3000);
    }
    // only the timer that libfm makes for a hover event, with our delay, is its clock
    void aTimerOfTheViewIsNotTheClock() {
        const OneClick on;
        auto w = open(photos(), "m");
        auto* list = listOf(*w);
        ExplorerHoverSelect hover(viewOf(*w));   // (a second one: the events reach it only here)
        hover.setDelay(kDwell);
        hover.watch(list);
        const auto at = [&](int row) { QCursor::setPos(overItem(list, row)); };
        const auto event = [&] { const QPointF p = QCursor::pos(); return QHoverEvent(QEvent::HoverMove, list->viewport()->mapFromGlobal(p), p, p); };
        at(4);
        const auto first = event();
        QVERIFY(hover.viewportEvent(list, &first));
        QTimer other(viewOf(*w));   // made meanwhile, with another delay
        other.setSingleShot(true);
        other.start(kDwell / 2);
        hover.handled();
        QTimer later(viewOf(*w));   // our delay, but libfm was done
        later.start(kDwell);
        QVERIFY(!hover.viewportEvent(list, &first));   // same place, and no clock
        QTest::qWait(kDwell);
        bool rang = false;
        other.start(kDwell / 2);
        connect(&other, &QTimer::timeout, this, [&] { rang = true; });
        QTRY_VERIFY_WITH_TIMEOUT(rang, 2000);
        later.start(kDwell);
        rang = false;
        connect(&later, &QTimer::timeout, this, [&] { rang = true; });
        QTRY_VERIFY_WITH_TIMEOUT(rang, 2000);
        // the clock: parking stops it
        at(5);
        const auto second = event();
        QVERIFY(hover.viewportEvent(list, &second));
        QTimer clock(viewOf(*w));
        clock.start(kDwell);
        hover.handled();
        QVERIFY(!hover.viewportEvent(list, &second));   // it runs already: libfm makes none
        hover.park();
        QVERIFY(!clock.isActive());
        QVERIFY(later.isActive());
    }
    // the menu of the right button closed with Esc: what was selected stays, wherever the pointer went meanwhile
    void aMenuThatClosesDoesNotSelect() {
        const OneClick on;
        for(const char* id : {"details", "m", "list"}) {
            auto w = open(photos(), id);
            auto* list = listOf(*w);
            for(const bool walks : {false, true}) for(const int open : {30, kDwell * 3}) {
                const QByteArray what = QByteArray(id) + (walks ? ", the pointer moves" : ", still") + ", open for " + QByteArray::number(open);
                QCursor::setPos(overItem(list, 9));
                QTest::qWait(kDwell * 3);
                const QStringList want = selectThree(list);
                QCOMPARE(want.size(), 3);
                QCursor::setPos(overItem(list, 3));   // one of the three
                QTest::qWait(20);
                bool shown = false;
                QTimer::singleShot(open, this, [&] {
                    QWidget* menu = QApplication::activePopupWidget();
                    shown = menu;
                    if(walks) QCursor::setPos(overItem(list, 7));
                    if(menu) QTest::keyClick(menu, Qt::Key_Escape);
                });
                const QPoint at = list->viewport()->mapFromGlobal(QCursor::pos());
                QContextMenuEvent ask(QContextMenuEvent::Mouse, at, QCursor::pos());
                QCoreApplication::sendEvent(list->viewport(), &ask);
                QTRY_VERIFY2(shown, what.constData());
                QTRY_VERIFY(!QApplication::activePopupWidget());
                sameHover(list);
                QTest::qWait(kDwell * 4);
                QVERIFY2(selectedIn(list) == want, qPrintable(QString::fromLatin1(what) + u": "_s + selectedIn(list).join(u',')));
            }
            // moved for real afterwards: that selects
            const QString name = list->model()->index(8, 0).data().toString();
            QCursor::setPos(overItem(list, 8));
            QTRY_COMPARE(selectedIn(list), QStringList{name});
        }
    }
    // the menu and the shortcuts keep what the wheel keeps, and the list gets the focus as ever
    void anotherModeOfTheMenuKeepsTheSelection() {
        auto w = open(photos(), "details");
        const auto pick = [&](const char* id) {
            for(QAction* a : w->findChild<QMenu*>(u"menu_View_2"_s)->actions()) if(a->data().toByteArray() == id) { a->trigger(); return true; }
            return false;
        };
        const QStringList want = selectThree(listOf(*w));
        QCOMPARE(want.size(), 3);
        const QString current = listOf(*w)->currentIndex().siblingAtColumn(0).data().toString();
        for(const char* id : {"l", "list", "details", "s", "m", "xl", "details", "list", "list", "l"}) {
            w->findChild<QLineEdit*>(u"explorerSearch"_s)->setFocus();
            QVERIFY(pick(id));
            QCOMPARE(where(*w), QString::fromLatin1(id));
            QVERIFY2(selectedIn(listOf(*w)) == want, id);
            QCOMPARE(selectedNames(*w), want);
            QCOMPARE(listOf(*w)->currentIndex().siblingAtColumn(0).data().toString(), current);
            QVERIFY(listOf(*w)->hasFocus());
            QVERIFY(!qobject_cast<ExplorerFolderProxy*>(listOf(*w)->model())->holdingThumbnails());   // the pictures come at once
            QTest::qWait(60);
            QCOMPARE(selectedNames(*w), want);
        }
        for(const char* id : {"actionDetailedList", "actionIconView", "actionCompactView", "actionThumbnailView", "actionDetailedList"}) {
            w->findChild<QAction*>(QString::fromLatin1(id))->trigger();
            QVERIFY2(selectedNames(*w) == want, id);
            QVERIFY(listOf(*w)->hasFocus());
        }
        QVERIFY(pick("l"));
        // nothing selected stays nothing
        listOf(*w)->selectionModel()->clearSelection();
        QVERIFY(pick("details"));
        QVERIFY(selectedNames(*w).isEmpty());
    }
    void aRestingPointerInTheOpenDialog() {
        const OneClick on;
        ExplorerFdParts parts;
        parts.view()->setAutoSelectionDelay(kDwell);
        parts.setMultiSelection(true);
        parts.resize(704, 400);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.setDirectory(photos());
        QTRY_COMPARE_WITH_TIMEOUT(parts.view()->model()->rowCount(), 60, 10000);
        for(const int row : {5, 4, 2}) {
            parts.viewMenu()->actions().at(row)->trigger();
            QTest::qWait(150);
            restingPointerIn([&] { return parts.view()->childView(); }, QStringLiteral("dialog, row %1").arg(row));
            if(QTest::currentTestFailed()) return;
        }
    }
    // three selected, the wheel, Delete: three files in the bin
    void deleteTakesWhatWasSelected() {
        if(qEnvironmentVariableIsEmpty("TRASHLIVE_HOME")) QSKIP("runs inside tests/nav/run-trashlive.sh");
        const OneClick on;
        st().setConfirmTrash(false);
        for(const auto mods : {Qt::KeyboardModifiers(Ctrl), Qt::KeyboardModifiers(Qt::NoModifier)}) {
            const QString dir = qEnvironmentVariable("HOME") + (mods ? u"/apagar-ctrl"_s : u"/apagar"_s);
            QVERIFY(QDir().mkpath(dir));
            for(int i = 0; i < 80; ++i) { QFile f(dir + u"/arq %1.txt"_s.arg(i, 2, 10, QLatin1Char('0'))); QVERIFY(f.open(QIODevice::WriteOnly)); }
            auto w = open(dir, "details");
            const QStringList want = selectThree(listOf(*w));
            QCursor::setPos(overItem(listOf(*w), 9));
            QTest::qWait(30);
            for(int i = 0; i < 5; ++i) { wheel(listOf(*w)->viewport(), mods ? 120 : -120, mods); QTest::qWait(20); sameHover(listOf(*w)); }
            QTest::qWait(kDwell * 4);
            QTest::keyClick(listOf(*w), Qt::Key_Delete);
            QTRY_VERIFY2_WITH_TIMEOUT(!QFile::exists(dir + u'/' + want.last()), qPrintable(where(*w) + u' ' + selectedNames(*w).join(u',') + (QApplication::activeModalWidget() ? u" box: "_s + QApplication::activeModalWidget()->windowTitle() : QString()) + (listOf(*w)->hasFocus() ? QString() : u" no focus"_s)), 15000);
            QTest::qWait(500);
            QStringList gone;
            for(int i = 0; i < 80; ++i) { const QString n = u"arq %1.txt"_s.arg(i, 2, 10, QLatin1Char('0')); if(!QFile::exists(dir + u'/' + n)) gone << n; }
            QCOMPARE(gone, want);
        }
    }

    // ---- remembered ------------------------------------------------------------------------------------------------------------------------
    void theSizeIsRememberedPerFolderAndWrittenOnce() {
        auto w = open(few(), "l");
        store().flush();
        roll(*w, 3);   // 96 -> 102 -> 110 -> 118
        QCOMPARE(where(*w), u"l@118"_s);
        QVERIFY(store().hasPendingWrite());
        QCOMPARE(onDisk(few()).value(u"px"_s).toInt(), 0);   // not at every notch
        w->currentPage()->chdir(fp(photos()));
        QTest::qWait(200);
        QCOMPARE(where(*w), QString::fromLatin1(Settings::factoryFolderViewDefault().mode));   // no default of the others
        w->currentPage()->chdir(fp(few()));
        QTest::qWait(200);
        QCOMPARE(where(*w), u"l@118"_s);
        QTRY_COMPARE(onDisk(few()).value(u"px"_s).toInt(), 118);
        QCOMPARE(onDisk(few()).value(u"mode"_s).toString(), u"l"_s);
        QVERIFY(!store().hasPendingWrite());
        // Preferences applied: the size of the folder stays
        w->currentPage()->updateFromSettings(st());
        QCOMPARE(viewOf(*w)->nominalIconSize(viewOf(*w)->viewMode()).width(), 118);
        // a choice in the menu forgets the size in between
        explorerApplyViewMode(w->currentPage(), "l");
        QCOMPARE(where(*w), u"l"_s);
        QVERIFY(!store().lookup(few())->iconPx);
        w->currentPage()->reload();
        QTest::qWait(100);
        QCOMPARE(viewOf(*w)->nominalIconSize(viewOf(*w)->viewMode()).width(), 96);
    }

    void closingRightAfterTheWheelLosesNothing() {
        auto w = open(few(), "l");
        roll(*w, 2);
        w.reset();
        store().flush();    // what aboutToQuit does
        store().reload();   // the next start
        w = open(few());
        QCOMPARE(where(*w), u"l@110"_s);
        QCOMPARE(listOf(*w)->iconSize().width(), View::iconEdgeBetween(110));
    }

    // 44 px: marked as "Small icons", laid out like the bigger ones; the same after closing, and after "Apply to Folders"
    void smallIconsWithTheNameBelowComeBack() {
        auto w = open(few(), "m");
        roll(*w, -1);
        const auto check = [&] {
            QCOMPARE(where(*w), u"s@44"_s);
            QCOMPARE(viewOf(*w)->viewMode(), Fm::FolderView::IconMode);
            QCOMPARE(listOf(*w)->iconSize().width(), 44);
            QCOMPARE(checkedRow(*w), u"s"_s);
        };
        check();
        w->currentPage()->updateFromSettings(st());
        check();
        w.reset();
        store().flush();
        store().reload();
        w = open(few());
        check();
        w->findChild<QToolButton*>(u"explorerStatusLargeIcons"_s)->click();   // the button: its own size again
        QCOMPARE(viewOf(*w)->nominalIconSize(viewOf(*w)->viewMode()).width(), 96);
        QCOMPARE(where(*w), u"l"_s);
        QVERIFY(w->findChild<QToolButton*>(u"explorerStatusLargeIcons"_s)->isChecked());
        w->findChild<QToolButton*>(u"explorerStatusLargeIcons"_s)->click();   // again: it stays pressed
        QVERIFY(w->findChild<QToolButton*>(u"explorerStatusLargeIcons"_s)->isChecked());
        roll(*w, 1);
        QVERIFY(!w->findChild<QToolButton*>(u"explorerStatusLargeIcons"_s)->isChecked());
        for(const char* id : {"xl", "m", "s", "list"}) {
            explorerApplyViewMode(w->currentPage(), id);
            QVERIFY2(!w->findChild<QToolButton*>(u"explorerStatusLargeIcons"_s)->isChecked(), id);
        }
        w->findChild<QToolButton*>(u"explorerStatusDetails"_s)->click();
        QCOMPARE(checkedRow(*w), u"details"_s);
        QVERIFY(w->findChild<QToolButton*>(u"explorerStatusDetails"_s)->isChecked());
        QCOMPARE(store().lookup(few())->iconPx, 0);
        st().setFolderViewDefault({"s", Fm::FolderModel::ColumnFileName, Qt::AscendingOrder, 44});
        store().clear();
        w->applyExplorerFolderDefaults(st(), false, true);
        check();
    }

    void withoutRememberingNothingIsWritten() {
        st().setRememberFolderViews(false);
        auto w = open(few(), "l");
        roll(*w, 2);
        QCOMPARE(where(*w), u"l@110"_s);
        QCOMPARE(store().size(), 0);
        QVERIFY(!store().hasPendingWrite());
    }

    // two tabs, then two processes (two stores over one file)
    void twoTabsAndTwoProcesses() {
        auto w = open(few(), "l");
        w->addTab(fp(photos()));
        QTest::qWait(300);
        explorerApplyViewMode(w->currentPage(), "m");
        roll(*w, 1);
        QCOMPARE(where(*w), u"m@50"_s);
        w->findChild<QTabBar*>(u"explorerTabs"_s)->setCurrentIndex(0);
        QTest::qWait(100);
        QCOMPARE(where(*w), u"l"_s);
        roll(*w, 1);
        QCOMPARE(store().lookup(photos())->iconPx, 50);
        QCOMPARE(store().lookup(few())->iconPx, 102);

        const QString file = fixture_.filePath(u"two.json"_s);
        ExplorerFolderViews a(file), b(file);
        a.rememberZoom(u"/x"_s, "l", 102);   // waits in A
        b.rememberZoom(u"/y"_s, "m", 50);    // waits in B
        ExplorerFolderViews::Columns columns;
        columns.widths.insert(1, 222);
        b.rememberColumns(u"/x"_s, columns);
        b.flush();
        QCOMPARE(a.lookup(u"/y"_s)->iconPx, 50);              // (this read the file again, while the size of /x still waited)
        QCOMPARE(a.lookup(u"/x"_s)->iconPx, 102);
        QCOMPARE(a.lookup(u"/x"_s)->mode, QByteArray("l"));
        a.rememberZoom(u"/x"_s, "l", 110);
        QCOMPARE(a.lookup(u"/y"_s)->iconPx, 50);              // A saw what B wrote
        QCOMPARE(a.lookup(u"/x"_s)->iconPx, 110);             // and kept its own waiting size
        QCOMPARE(a.lookup(u"/x"_s)->columns.widths.value(1), 222);   // beside the columns of B
        a.flush();
        b.reload();
        for(auto* s : {&a, &b}) {
            QCOMPARE(s->lookup(u"/x"_s)->iconPx, 110);
            QCOMPARE(s->lookup(u"/x"_s)->columns.widths.value(1), 222);
            QCOMPARE(s->lookup(u"/y"_s)->iconPx, 50);
        }
    }

    // the file of 0.5.0 is valid, a bad size is no size, and the file keeps the version 0.5.0 reads
    void theFileOfOlderVersions() {
        const QString file = fixture_.filePath(u"old.json"_s);
        const auto write = [&](const QByteArray& json) { QFile f(file); if(f.open(QIODevice::WriteOnly)) f.write(json); };
        write(R"({"version":2,"folders":{"/a":{"mode":"l","col":3,"ord":1,"t":5},"/b":{"mode":"m","px":9999,"t":5},"/c":{"mode":"m","px":"x","t":5},"/d":{"px":100,"col":1,"t":5},"/e":{"mode":"details","px":77,"t":5},"/f":{"mode":"l","px":77,"t":5},"/g":{"mode":"m","px":77,"t":5}}})");
        ExplorerFolderViews s(file);
        QCOMPARE(s.lookup(u"/a"_s)->mode, QByteArray("l"));
        QCOMPARE(s.lookup(u"/a"_s)->sortColumn, 3);
        for(const char* k : {"/a", "/b", "/c", "/d", "/e", "/f"}) QCOMPARE(s.lookup(QString::fromLatin1(k))->iconPx, 0);   // (77 px are medium icons)
        QCOMPARE(s.lookup(u"/g"_s)->iconPx, 77);
        s.rememberZoom(u"/h"_s, "list", 77);
        QCOMPARE(s.lookup(u"/h"_s)->iconPx, 0);
        s.rememberZoom(u"/a"_s, "l", 118);
        s.flush();
        QFile f(file);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QJsonObject root = QJsonDocument::fromJson(f.readAll()).object();
        QCOMPARE(root.value(u"version"_s).toInt(), 2);
        const QJsonObject a = root.value(u"folders"_s).toObject().value(u"/a"_s).toObject();
        QCOMPARE(a.value(u"mode"_s).toString(), u"l"_s);   // what 0.5.0 shows
        QCOMPARE(a.value(u"px"_s).toInt(), 118);
        QCOMPARE(a.value(u"col"_s).toInt(), 3);
        for(const char* k : {"/e", "/f"}) QVERIFY(!root.value(u"folders"_s).toObject().value(QString::fromLatin1(k)).toObject().contains(u"px"_s));
    }

    // 0.5.0 changes the mode of all folders and leaves the size it does not know: a size of another mode counts for nothing, and goes away
    void aSizeOfAnotherModeIsIgnored() {
        const QString file = Settings::profileDir(st().profileName()) + u"/settings.conf"_s;
        QVERIFY(st().save(st().profileName()));
        const auto back = qScopeGuard([&] { st().setFolderViewDefault(Settings::factoryFolderViewDefault()); st().save(st().profileName()); });
        const auto put = [&](const char* mode) { QSettings f(file, QSettings::IniFormat); f.setValue(u"FolderView/DefaultView"_s, QString::fromLatin1(mode)); f.setValue(u"FolderView/DefaultIconSize"_s, 77); };
        const auto onDisk = [&] { return QSettings(file, QSettings::IniFormat).contains(u"FolderView/DefaultIconSize"_s); };
        for(const char* mode : {"details", "list", "l", "s"}) {
            store().clear();
            put(mode);
            QVERIFY(st().load(st().profileName()));
            QCOMPARE(st().folderViewDefault().iconPx, 0);
            auto w = open(few());
            QCOMPARE(where(*w), QString::fromLatin1(mode));
            QCOMPARE(listOf(*w)->iconSize().width(), QByteArray(mode) == "l" ? View::iconEdgeFor(Fm::FolderView::ThumbnailMode, 96) : 16);
            QVERIFY(st().save(st().profileName()));
            QVERIFY(!onDisk());
        }
        put("m");
        QVERIFY(st().load(st().profileName()));
        QCOMPARE(st().folderViewDefault().iconPx, 77);
        // changed by another process while this one runs
        put("details");
        QCOMPARE(st().refreshFolderViewDefault().iconPx, 0);
        QCOMPARE(st().folderViewDefault().mode, QByteArray("details"));
        QVERIFY(st().save(st().profileName()));
        QVERIFY(!onDisk());
        st().setFolderViewDefault({"list", Fm::FolderModel::ColumnFileName, Qt::AscendingOrder, 77});
        QCOMPARE(st().folderViewDefault().iconPx, 0);
    }

    // the submenu of the classic menu of the right button marks what the menu View marks
    void theClassicMenuMarksTheMode() {
        const QList<QPair<int, const char*>> want{{16, "s"}, {38, "s"}, {47, "s"}, {48, "m"}, {72, "m"}, {95, "m"}, {96, "l"}, {126, "l"}, {255, "l"}, {256, "xl"}};
        for(const auto& [px, id] : want) {
            store().clear();
            const bool named = px == 16 || px == 48 || px == 96 || px == 256;
            if(named) store().remember(few(), id); else store().rememberZoom(few(), id, px);
            auto w = open(few());
            QCOMPARE(where(*w), QString::fromLatin1(id) + (named ? QString() : u'@' + QString::number(px)));
            QMenu menu;
            w->fillContextViewMenu(&menu);
            QStringList marked;
            for(const QAction* a : menu.actions()) if(a->isChecked()) marked << a->text();
            QCOMPARE(marked, QStringList{[&] { for(const QAction* a : w->findChild<QMenu*>(u"menu_View_2"_s)->actions()) if(a->data().toByteArray() == id) return a->text(); return QString(); }()});
        }
    }

    // "Apply to Folders" takes the size along; "Reset Folders" forgets it; the default is saved and read again
    void applyToFoldersTakesTheSize() {
        auto w = open(few(), "l");
        roll(*w, 4);
        QCOMPARE(where(*w), u"l@126"_s);
        auto* page = w->currentPage();
        st().setFolderViewDefault({page->nearestExplorerViewModeId(), Fm::FolderModel::ColumnFileName, Qt::AscendingOrder, page->explorerViewIconPx()});
        store().clear();
        w->applyExplorerFolderDefaults(st(), false, true);
        QCOMPARE(where(*w), u"l@126"_s);
        page->chdir(fp(photos()));
        QTest::qWait(200);
        QCOMPARE(where(*w), u"l@126"_s);
        QVERIFY(st().save(st().profileName()));
        QVERIFY(st().load(st().profileName()));
        QCOMPARE(st().folderViewDefault().iconPx, 126);
        st().setFolderViewDefault(Settings::factoryFolderViewDefault());
        store().clear();
        w->applyExplorerFolderDefaults(st(), false, true);
        QCOMPARE(where(*w), u"details"_s);
        QVERIFY(st().save(st().profileName()));
        QVERIFY(st().load(st().profileName()));
        QCOMPARE(st().folderViewDefault(), Settings::factoryFolderViewDefault());
    }

    // ---- the other places ------------------------------------------------------------------------------------------------------------------
    void thisPcWalksItsOwnModes() {
        auto w = open(few());
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(300);
        auto* page = w->findChild<ExplorerComputerPage*>();
        QVERIFY(page && page->isVisible());
        page->setModeId("xl");
        const auto turn = [&](int units, Qt::KeyboardModifiers mods = Ctrl) { wheel(page->viewport(), units, mods); QCoreApplication::processEvents(); return QByteArray(page->currentModeId()); };
        for(const char* id : {"l", "m", "s", "list", "details", "tiles", "content", "content"}) QCOMPARE(turn(-120), QByteArray(id));
        QCOMPARE(checkedRow(*w), u"content"_s);
        QCOMPARE(turn(-120, Qt::NoModifier), QByteArray("content"));
        for(const char* id : {"tiles", "details"}) QCOMPARE(turn(120), QByteArray(id));
        store().flush();
        QCOMPARE(onDisk(u"computer:///"_s).value(u"mode"_s).toString(), u"details"_s);
    }

    void theResultsOfASearch() {
        auto w = open(few(), "l");
        auto* box = w->findChild<QLineEdit*>(u"explorerSearch"_s);
        box->setFocus();
        QTest::keyClicks(box, u"item"_s);
        QTRY_VERIFY(w->currentPage()->searchActive() && w->currentPage()->searchSession()->finished());
        QTRY_COMPARE(listOf(*w)->model()->rowCount(), 12);
        store().flush();
        QCOMPARE(where(*w), u"l"_s);
        roll(*w, 1);
        QCOMPARE(where(*w), u"l@102"_s);
        roll(*w, -60);
        QCOMPARE(where(*w), u"details"_s);
        roll(*w, 2);
        QCOMPARE(where(*w), u"s"_s);
        QCOMPARE(listOf(*w)->model()->rowCount(), 12);
        QVERIFY(w->currentPage()->searchActive());
        QVERIFY(!store().hasPendingWrite());   // the folder that is searched keeps its own view
        box->clear();
        QTRY_VERIFY(!w->currentPage()->searchActive());
        QTRY_COMPARE(where(*w), u"l"_s);
        QCOMPARE(viewOf(*w)->viewMode(), Fm::FolderView::ThumbnailMode);
        QCOMPARE(viewOf(*w)->nominalIconSize(viewOf(*w)->viewMode()).width(), 96);
        QCOMPARE(checkedRow(*w), u"l"_s);
        QTRY_COMPARE(listOf(*w)->model()->rowCount(), 13);
        // the size of the results is not kept for the next search either, and leaving them for another folder takes it nowhere
        box->setFocus();
        QTest::keyClicks(box, u"item"_s);
        QTRY_VERIFY(w->currentPage()->searchActive() && w->currentPage()->searchSession()->finished());
        QTRY_COMPARE(listOf(*w)->model()->rowCount(), 12);
        QCOMPARE(where(*w), u"l"_s);
        roll(*w, 2);
        QCOMPARE(where(*w), u"l@110"_s);
        w->currentPage()->chdir(fp(photos()));
        QTRY_VERIFY(!w->currentPage()->searchActive());
        QTRY_COMPARE(where(*w), u"details"_s);
        w->currentPage()->chdir(fp(few()));
        QTRY_COMPARE(where(*w), u"l"_s);
        QVERIFY(!store().lookup(photos()));
        QCOMPARE(store().lookup(few())->iconPx, 0);
    }

    void anEmptyFolderStaysAsItIs() {
        QVERIFY(QDir().mkpath(fixture_.filePath(u"few/Pasta"_s)));
        auto w = open(few(), "l");
        w->currentPage()->chdir(fp(fixture_.filePath(u"few/Pasta"_s)));
        QTest::qWait(200);
        QCOMPARE(where(*w), u"details"_s);
        roll(*w, 3);
        QCOMPARE(where(*w), u"details"_s);
    }

    // the list of the Open / Save dialog
    static QString markedIn(const ExplorerFdParts& p) { for(int i = 0; i < 6; ++i) if(p.viewMenu()->actions().at(i)->isChecked()) return QStringList{u"xl"_s, u"l"_s, u"m"_s, u"s"_s, u"list"_s, u"details"_s}.at(i); return {}; }
    void theOpenDialogWalksTheSameWay() {
        ExplorerFdParts parts;
        parts.resize(704, 400);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.activateWindow();
        parts.setDirectory(few());
        QTRY_COMPARE(parts.view()->childView()->model() ? parts.view()->childView()->model()->rowCount() : 0, 13);
        const auto list = [&] { return parts.view()->childView(); };
        const auto turn = [&](int n) { for(int i = 0; i < qAbs(n); ++i) { wheel(list()->viewport(), n > 0 ? 120 : -120); QCoreApplication::processEvents(); } };
        list()->setFocus();
        list()->setCurrentIndex(list()->model()->index(5, 0));
        const QString name = list()->currentIndex().data().toString();
        turn(-1);
        QCOMPARE(markedIn(parts), u"details"_s);
        const QList<QPair<QString, int>> way{{u"list"_s, 16}, {u"s"_s, 16}, {u"s"_s, 18}, {u"s"_s, 20}, {u"s"_s, 22}, {u"s"_s, 23}};
        for(const auto& stop : way) {
            turn(1);
            QCOMPARE(markedIn(parts), stop.first);
            QCOMPARE(list()->iconSize().width(), stop.second);
            QCOMPARE(list()->currentIndex().data().toString(), name);
            QCOMPARE(list()->selectionModel()->selectedIndexes().size(), 1);
            QCOMPARE(QApplication::focusWidget(), list());
        }
        turn(60);
        QCOMPARE(list()->iconSize().width(), 256);
        QCOMPARE(markedIn(parts), u"xl"_s);
        turn(-1);
        QCOMPARE(list()->iconSize().width(), 239);
        turn(-60);
        QVERIFY(qobject_cast<QTreeView*>(list()));
        QCOMPARE(markedIn(parts), u"details"_s);
        QCOMPARE(list()->selectionModel()->selectedRows().size(), 1);
        QCOMPARE(list()->currentIndex().siblingAtColumn(0).data().toString(), name);
        QVERIFY(!list()->dragEnabled());
        // a plain wheel does not
        wheel(list()->viewport(), 120, Qt::NoModifier);
        QCoreApplication::processEvents();
        QVERIFY(qobject_cast<QTreeView*>(list()));
    }

    // per folder, apart from the application, in a file that only a turn of the wheel makes
    void theOpenDialogRemembersPerFolder() {
        QTemporaryDir profile;
        const QString file = ExplorerFdMemory::viewsFile(profile.path());
        QCOMPARE(file, profile.filePath(u"file-dialog-views.json"_s));
        const auto dialog = [&](const QString& memory) {
            auto parts = std::make_unique<ExplorerFdParts>();
            parts->resize(704, 400);
            parts->show();
            parts->setViewMemory(memory);
            parts->setDirectory(few());
            for(int i = 0; i < 200 && parts->view()->model()->rowCount() < 13; ++i) QTest::qWait(20);
            return parts;
        };
        const auto edge = [](const ExplorerFdParts& p) { return p.view()->childView()->iconSize().width(); };
        const auto turn = [](ExplorerFdParts& p, int n) { for(int i = 0; i < qAbs(n); ++i) { wheel(p.view()->childView()->viewport(), n > 0 ? 120 : -120); QCoreApplication::processEvents(); } };
        {
            auto parts = dialog(file);
            parts->setDirectory(photos());
            parts->viewMenu()->actions().at(4)->trigger();
            parts->viewMenu()->actions().at(5)->trigger();
            parts->flushViewMemory();
        }
        QCOMPARE(QDir(profile.path()).entryList(QDir::Files | QDir::Hidden), QStringList());   // opened, walked, the menu used: no file
        {
            auto parts = dialog(file);
            turn(*parts, 4);
            QCOMPARE(edge(*parts), 20);
            parts->setDirectory(photos());
            QCOMPARE(markedIn(*parts), u"details"_s);   // the other folder does not follow
            parts->goBack();
            QCOMPARE(edge(*parts), 20);
            QCOMPARE(markedIn(*parts), u"s"_s);
        }
        QCOMPARE(QDir(profile.path()).entryList(QDir::Files | QDir::Hidden), QStringList{u"file-dialog-views.json"_s});
        QCOMPARE(QFile::permissions(file) & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther), QFile::Permissions());
        QCOMPARE(store().size(), 0);   // nothing in the application's file
        {
            auto parts = dialog(file);
            QCOMPARE(edge(*parts), 20);
            parts->viewMenu()->actions().at(2)->trigger();   // the menu goes over it
        }
        QCOMPARE(edge(*dialog(file)), 48);
        {   // without a file: while the dialog is open
            auto parts = dialog(QString());
            QCOMPARE(markedIn(*parts), u"details"_s);
            turn(*parts, 3);
            parts->setDirectory(photos());
            QCOMPARE(markedIn(*parts), u"details"_s);
            parts->setDirectory(few());
            QCOMPARE(edge(*parts), 18);
        }
        QCOMPARE(markedIn(*dialog(QString())), u"details"_s);
        QCOMPARE(store().size(), 0);
        // an unsafe folder, a folder that is not there, something else in the place of the file
        QCOMPARE(ExplorerFdMemory::viewsFile(profile.filePath(u"none"_s)), QString());
        QCOMPARE(ExplorerFdMemory::viewsFile(QString()), QString());
        QVERIFY(QFile::remove(file) && QFile::link(u"/dev/null"_s, file));
        QCOMPARE(ExplorerFdMemory::viewsFile(profile.path()), QString());
        QVERIFY(QFile::remove(file));
        QVERIFY(QFile::setPermissions(profile.path(), QFile::Permissions(0x7077)));
        QCOMPARE(ExplorerFdMemory::viewsFile(profile.path()), QString());
        QVERIFY(QFile::setPermissions(profile.path(), QFile::Permissions(0x7000)));
    }

    void theDialogReadsThePicturesOnceTheWheelRests() {
#ifndef EXPLORER_TEST_HOOKS
        QSKIP("needs the test hooks");
#else
        ExplorerFd::setThumbnailsProvider([] { return true; });
        const auto off = qScopeGuard([] { ExplorerFd::setThumbnailsProvider({}); });
        ExplorerFdParts parts;
        parts.resize(704, 400);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.viewMenu()->actions().at(1)->trigger();
        parts.setDirectory(photos());
        auto* view = parts.view();
        QVERIFY(view->thumbnails());
        const auto pictures = [&] { int n = 0; for(int r = 0; r < 4; ++r) n += view->model()->index(r, 0).data(Qt::DecorationRole).metaType() == QMetaType::fromType<QImage>(); return n; };
        QTRY_COMPARE_WITH_TIMEOUT(pictures(), 4, 20000);
        QTRY_COMPARE_WITH_TIMEOUT(view->thumbnails()->stats().inflight + view->thumbnails()->stats().pending, 0, 20000);
        ExplorerFdThumbs::resetLogsForTests();
        const int edge = view->thumbnails()->edge();
        for(int i = 0; i < 5; ++i) {
            wheel(view->childView()->viewport(), 120);
            QCoreApplication::processEvents();
            view->childView()->viewport()->repaint();
            QTest::qWait(50);
            QCOMPARE(pictures(), 4);
            QCOMPARE(view->model()->index(0, 0).data(Qt::DecorationRole).value<QImage>().width(), view->childView()->iconSize().width());
            QCOMPARE(view->thumbnails()->edge(), edge);
            QCOMPARE(ExplorerFdThumbs::startedNamesForTests(), QStringList());
        }
        QTRY_COMPARE_WITH_TIMEOUT(view->thumbnails()->edge(), view->childView()->iconSize().width(), 3000);
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerFdThumbs::startedNamesForTests().size() >= 4, 20000);
        QCOMPARE(pictures(), 4);
#endif
    }

    void theRecycleBin() {
        if(qEnvironmentVariableIsEmpty("TRASHLIVE_HOME")) QSKIP("runs inside tests/nav/run-trashlive.sh");
        const QString bin = qEnvironmentVariable("XDG_DATA_HOME") + u"/Trash"_s;
        QVERIFY(QDir().mkpath(bin + u"/files"_s) && QDir().mkpath(bin + u"/info"_s));
        QFile i(bin + u"/info/velho.txt.trashinfo"_s), f(bin + u"/files/velho.txt"_s);
        QVERIFY(i.open(QIODevice::WriteOnly) && f.open(QIODevice::WriteOnly));
        i.write("[Trash Info]\nPath=/home/u/velho.txt\nDeletionDate=2026-12-02T10:00:00\n");
        i.close(); f.close();
        auto w = open(few());
        w->chdir(Fm::FilePath::fromUri("trash:///"));
        QTRY_VERIFY_WITH_TIMEOUT(listOf(*w)->model()->rowCount() > 0 && explorerIsTrashRoot(w->currentPage()->path()), 30000);
        QCOMPARE(where(*w), u"details"_s);
        roll(*w, 3);
        QCOMPARE(where(*w), u"s@18"_s);
        roll(*w, -4);   // 17, 16, List, Details
        QCOMPARE(where(*w), u"details"_s);
        QVERIFY(qobject_cast<ExplorerFolderProxy*>(listOf(*w)->model())->trashOrigins());
    }

    // ---- the pictures and the time ---------------------------------------------------------------------------------------------------------
    void onlyTheFinalSizeIsLoadedAndThePicturesNeverGo() {
        auto w = open(photos(), "l");
        auto* proxy = qobject_cast<ExplorerFolderProxy*>(listOf(*w)->model());
        const auto pictures = [&] {
            int n = 0;
            for(int r = 0; r < 8; ++r) {
                const QImage img = proxy->index(r, 0).data(Qt::DecorationRole).value<QIcon>().pixmap(QSize(300, 300)).toImage();
                n += !img.isNull() && img.pixelColor(img.rect().center()).hsvSaturation() > 150 && qAbs(img.pixelColor(img.rect().center()).hsvHue() - r * 6) < 8;
            }
            return n;
        };
        QTRY_COMPARE_WITH_TIMEOUT(pictures(), 8, 20000);
        QMap<int, int> loaded;
        connect(qobject_cast<Fm::FolderModel*>(proxy->sourceModel()), &Fm::FolderModel::thumbnailLoaded, this, [&](const QModelIndex&, int size) { ++loaded[size]; });
        for(int i = 0; i < 8; ++i) {
            roll(*w, 1);
            listOf(*w)->viewport()->repaint();
            QCOMPARE(pictures(), 8);   // the ones that are there, at the new size
            QTest::qWait(30);
        }
        const int px = viewOf(*w)->nominalIconSize(viewOf(*w)->viewMode()).width();
        QCOMPARE(px, 168);
        loaded.remove(96);   // (a picture of before that arrived late)
        QCOMPARE(loaded.keys(), QList<int>());
        QTRY_VERIFY_WITH_TIMEOUT(loaded.value(px) >= 8, 20000);
        QCOMPARE(loaded.keys(), QList<int>{px});
        QCOMPARE(pictures(), 8);
        QVERIFY(!proxy->holdingThumbnails());
    }

    // a notch is one layout of the list, also into another mode, and the notches that wait are one together
    void oneLayoutPerStep() {
        auto w = open(photos(), "details");
        QTest::qWait(300);
        QStringList wrong;
        QSize room = listOf(*w)->viewport()->size();
        const auto step = [&](const char* what) {
            QTest::qWait(ExplorerZoom::Wheel::kNotch);   // whatever a step leaves for later
            const int want = qobject_cast<QListView*>(listOf(*w)) ? 1 : 0;
            const QSize now = listOf(*w)->viewport()->size();   // a scroll bar that comes or goes leaves another room: laid out for it once more
            if(g_layouts != want + (want && now != room ? 1 : 0) && g_layouts != want) wrong << QStringLiteral("%1 to %2: %3 layouts, %4x%5 -> %6x%7").arg(QLatin1String(what), where(*w)).arg(g_layouts).arg(room.width()).arg(room.height()).arg(now.width()).arg(now.height());
            room = now;
        };
        for(const bool focused : {true, false}) {
            if(focused) listOf(*w)->setFocus(); else w->findChild<QLineEdit*>(u"explorerSearch"_s)->setFocus();
            for(int i = 0; i < 14; ++i) { g_layouts = 0; roll(*w, 1); step("up"); }
            QCOMPARE(where(*w), u"s@41"_s);
            for(int i = 0; i < 16; ++i) { g_layouts = 0; roll(*w, -1); step("down"); }
            QCOMPARE(where(*w), u"details"_s);
        }
        const auto post = [&](int n) {
            QWidget* vp = listOf(*w)->viewport();
            const QPointF at(vp->rect().center());
            for(int i = 0; i < n; ++i) QCoreApplication::postEvent(vp, new QWheelEvent(at, vp->mapToGlobal(at), {}, QPoint(0, 120), Qt::NoButton, Ctrl, Qt::NoScrollPhase, false));
            g_layouts = 0;
            QCoreApplication::processEvents();
        };
        post(10);
        QTRY_COMPARE(where(*w), u"s@31"_s);
        step("ten at once");
        // the menu too
        for(const char* id : {"details", "list", "l", "s", "xl"}) { room = listOf(*w)->viewport()->size(); g_layouts = 0; explorerApplyViewMode(w->currentPage(), id); step(id); }
        QVERIFY2(wrong.isEmpty(), qPrintable(wrong.join(u"\n"_s)));
    }

    // A picture that arrives is painted; it does not lay the whole list out again. Every other change of a file still does.
    void aPictureThatArrivesIsOnlyPainted() {
        for(const char* id : {"list", "s"}) {
            auto w = open(photos(), "details");
            auto* proxy = qobject_cast<ExplorerFolderProxy*>(listOf(*w)->model());
            int arrived = 0;
            connect(qobject_cast<Fm::FolderModel*>(proxy->sourceModel()), &Fm::FolderModel::thumbnailLoaded, this, [&] { ++arrived; });
            explorerApplyViewMode(w->currentPage(), id);
            if(id[0] == 's') roll(*w, 6);
            auto* list = qobject_cast<QListView*>(listOf(*w));
            QVERIFY(list);
            g_layouts = arrived = 0;
            const auto hue = [&](int r) {   // of the picture as it is on the screen
                const QRect item = list->visualRect(proxy->index(r, 0));
                return list->viewport()->grab(QRect(item.left(), item.top(), list->iconSize().width() + 8, item.height())).toImage().pixelColor(list->iconSize().width() / 2 + 4, item.height() / 2);
            };
            QTRY_VERIFY_WITH_TIMEOUT(arrived >= 10, 20000);
            QTRY_VERIFY_WITH_TIMEOUT([&] { for(int r = 1; r < 10; ++r) { const QColor c = hue(r); if(c.hsvSaturation() < 150 || qAbs(c.hsvHue() - r * 6) > 8) return false; } return true; }(), 20000);
            QTest::qWait(300);
            QVERIFY2(g_layouts <= 1, qPrintable(QStringLiteral("%1: %2 layouts for %3 pictures").arg(QLatin1String(id)).arg(g_layouts).arg(arrived)));
            const auto rects = [&] { QList<QRect> out; for(int r = 0; r < proxy->rowCount(); ++r) out << list->visualRect(proxy->index(r, 0)); return out; };
            const auto was = rects();
            list->doItemsLayout();
            QCOMPARE(rects(), was);   // nothing had moved
            // a longer name does change the layout
            const QString longName = photos() + u"/foto 00 com um nome bem mais comprido do que os outros todos.png"_s;
            QVERIFY(QFile::rename(photos() + u"/foto 00.png"_s, longName));
            const auto back = qScopeGuard([&] { QFile::rename(longName, photos() + u"/foto 00.png"_s); });
            QTRY_VERIFY_WITH_TIMEOUT(list->visualRect(named(*w, QFileInfo(longName).fileName())).width() > was.first().width(), 10000);
        }
        QTest::qWait(300);
    }

    void aPictureThatArrivesInTheDialogIsOnlyPainted() {
        ExplorerFd::setThumbnailsProvider([] { return true; });
        const auto off = qScopeGuard([] { ExplorerFd::setThumbnailsProvider({}); });
        ExplorerFdParts parts;
        parts.resize(704, 400);
        parts.show();
        QVERIFY(QTest::qWaitForWindowExposed(&parts));
        parts.setDirectory(photos());
        auto* view = parts.view();
        QTRY_COMPARE_WITH_TIMEOUT(view->model()->rowCount(), 60, 10000);
        QTest::qWait(300);
        for(int i = 0; i < 7; ++i) {
            g_layouts = 0;
            wheel(view->childView()->viewport(), 120);
            QCoreApplication::processEvents();
            QTest::qWait(60);
            QVERIFY2(g_layouts == 1 || (i == 0 && g_layouts == 2), qPrintable(QStringLiteral("notch %1: %2 layouts").arg(i).arg(g_layouts)));
        }
        g_layouts = 0;
        const auto pictures = [&] { int n = 0; for(int r = 0; r < 4; ++r) n += view->model()->index(r, 0).data(Qt::DecorationRole).metaType() == QMetaType::fromType<QImage>(); return n; };
        QTRY_COMPARE_WITH_TIMEOUT(view->thumbnails()->edge(), view->childView()->iconSize().width(), 3000);
        QTRY_COMPARE_WITH_TIMEOUT(pictures(), 4, 20000);
        QTest::qWait(300);
        QVERIFY2(g_layouts <= 1, QByteArray::number(g_layouts).constData());
    }

    // ten notches at once end exactly as ten slow ones: size, selection, current item, focus, the place of the items and what is painted
    void fastEndsAsSlow() {
        struct End { QString view; QStringList selected; QString current; bool focused; QList<QRect> rects; QImage shot; };
        const auto run = [&](const char* from, int notches, bool fast) {
            store().clear();
            auto w = open(photos(), from);
            auto* list = listOf(*w);
            list->setFocus();
            list->selectionModel()->select(list->model()->index(3, 0), QItemSelectionModel::ClearAndSelect | (qobject_cast<QTreeView*>(list) ? QItemSelectionModel::Rows : QItemSelectionModel::NoUpdate));
            list->selectionModel()->setCurrentIndex(list->model()->index(4, 0), QItemSelectionModel::NoUpdate);
            QWidget* vp = list->viewport();
            if(fast) {
                const QPointF at(vp->rect().center());
                for(int i = 0; i < qAbs(notches); ++i) QCoreApplication::postEvent(vp, new QWheelEvent(at, vp->mapToGlobal(at), {}, QPoint(0, notches > 0 ? 120 : -120), Qt::NoButton, Ctrl, Qt::NoScrollPhase, false));
                QCoreApplication::processEvents();
            }
            else for(int i = 0; i < qAbs(notches); ++i) { roll(*w, notches > 0 ? 1 : -1); QTest::qWait(250); }   // (longer than the rest of the wheel)
            const auto own = [&] {   // every picture on the screen is the one of this size
                auto* proxy = qobject_cast<ExplorerFolderProxy*>(listOf(*w)->model());
                auto* source = qobject_cast<Fm::FolderModel*>(proxy->sourceModel());
                for(int r = 0; r < proxy->rowCount(); ++r) {
                    if(!listOf(*w)->visualRect(proxy->index(r, 0)).intersects(listOf(*w)->viewport()->rect())) continue;
                    const auto* item = source->itemFromIndex(proxy->mapToSource(proxy->index(r, 0)));
                    if(std::none_of(item->thumbnails.cbegin(), item->thumbnails.cend(), [&](const auto& t) { return t.size == proxy->thumbnailSize() && t.status == Fm::FolderModelItem::ThumbnailLoaded; })) return false;
                }
                return !proxy->holdingThumbnails();
            };
            QTest::qWait(View::kZoomSettleMs + 100);
            for(int i = 0; i < 200 && !own(); ++i) QTest::qWait(20);
            QTest::qWait(200);
            End e{where(*w) + (own() ? QString() : u" without its pictures"_s), selectedNames(*w), listOf(*w)->currentIndex().siblingAtColumn(0).data().toString(), QApplication::focusWidget() == listOf(*w), {}, listOf(*w)->viewport()->grab().toImage()};
            for(int r = 0; r < listOf(*w)->model()->rowCount(); ++r) e.rects << listOf(*w)->visualRect(listOf(*w)->model()->index(r, 0));
            return e;
        };
        for(const auto& c : QList<QPair<QByteArray, int>>{{"details", 10}, {"details", 14}, {"m", -12}, {"xl", -20}}) {
            run(c.first.constData(), c.second, false);   // (the first time the pictures are made from the files, then from the thumbnail cache)
            const End slow = run(c.first.constData(), c.second, false), fast = run(c.first.constData(), c.second, true);
            QCOMPARE(fast.view, slow.view);
            QCOMPARE(fast.selected, slow.selected);
            QCOMPARE(fast.selected.size(), 1);
            QCOMPARE(fast.current, slow.current);
            QVERIFY(fast.focused && slow.focused);
            QVERIFY(!fast.view.contains(u"without"_s));
            QCOMPARE(fast.rects, slow.rects);
            if(const QString to = qEnvironmentVariable("CTRL_WHEEL_SHOTS"); !to.isEmpty()) { fast.shot.save(to + u"/fast-"_s + QString::fromLatin1(c.first) + u".png"_s); slow.shot.save(to + u"/slow-"_s + QString::fromLatin1(c.first) + u".png"_s); }
            QVERIFY2(fast.shot == slow.shot, qPrintable(QString::fromLatin1(c.first) + QString::number(c.second)));
        }
    }

    void theTimeOfTenNotches_data() {
        QTest::addColumn<QString>("dir");
        QTest::addColumn<QByteArray>("from");
        QTest::addColumn<int>("way");
        QTest::newRow("5000 files, from large icons") << many() << QByteArray("l") << -1;
        QTest::newRow("5000 files, through the list to Details") << many() << QByteArray("s") << -1;
        QTest::newRow("5000 files, from Details") << many() << QByteArray("details") << 1;
        QTest::newRow("pictures, from Details") << photos() << QByteArray("details") << 1;
        QTest::newRow("pictures") << photos() << QByteArray("l") << 1;
    }
    void theTimeOfTenNotches() {
        QFETCH(QString, dir); QFETCH(QByteArray, from); QFETCH(int, way);
        auto w = open(dir, from.constData());
        QTest::qWait(1500);
        double worst = 0, sum = 0;
        for(int i = 0; i < 10; ++i) {
            const double t = cpuMs();
            wheel(listOf(*w)->viewport(), way * 120);
            QCoreApplication::processEvents();
            listOf(*w)->viewport()->repaint();
            const double used = cpuMs() - t;
            sum += used;
            worst = qMax(worst, used);
        }
        qInfo("CPU of the GUI thread per notch: %.1f ms on average, %.1f ms at most", sum / 10, worst);
        QVERIFY2(worst < 400, QByteArray::number(worst).constData());   // (Debug build, loaded machine)
    }

};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    const bool privateBin = !qEnvironmentVariableIsEmpty("TRASHLIVE_HOME");   // HOME, XDG_* and the D-Bus session are private already
    if(!privateBin) {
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
    app.settings().load(u"ctrl-wheel-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    CtrlWheelTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_ctrlwheel.moc"
