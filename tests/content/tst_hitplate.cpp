// SPDX-License-Identifier: GPL-2.0-or-later
// p12 (hit area of an icon-mode item, found in 0.3.2): the item IS its plate (icon + the label really drawn). The cell of libfm's grid is as
// tall as the longest label it can hold, so under a short label there is empty space that belongs to the background, as in Windows:
// no hover, a click there clears the selection, a right click gives the background menu, no item tip, and a rubber band drawn only there
// selects nothing; a band that touches a plate selects that item; a press anywhere on the plate (also beside the icon, outside libfm's
// icon+label hit test) is a press on the item. Real offscreen MainWindow, real pointer events (QTest on the viewport's window).
// DPR 1 / 1.5 / 2 from CTest (QT_SCALE_FACTOR with a 1920x1080-logical offscreen screen, so events are not clipped).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QListView>
#include <QImage>
#include <QHelpEvent>
#include <QToolTip>
#include <QMenu>
#include <QScopeGuard>
#include <QStandardItemModel>
#include <ctime>
#include "settings.h"

using namespace PCManFM;

namespace {
bool writeFile(const QString& path, qint64 bytes) {
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return false;
    f.write(QByteArray(int(bytes), 'x'));
    return true;
}
QString r2s(const QRect& r) { return QStringLiteral("(%1,%2 %3x%4)").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); }
QString p2s(const QPoint& p) { return QStringLiteral("(%1,%2)").arg(p.x()).arg(p.y()); }
}

class HitPlateTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_;

    struct Win {
        std::unique_ptr<MainWindow> window;
        View* view = nullptr;
        QListView* list = nullptr;
    };
    Win open(bool dark, const char* mode) {
        Win w;
        QPalette p = QApplication::palette();
        p.setColor(QPalette::Base, dark ? QColor(32, 32, 32) : QColor(255, 255, 255));
        p.setColor(QPalette::Text, dark ? QColor(240, 240, 240) : QColor(26, 26, 26));
        p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
        QApplication::setPalette(p);
        w.window.reset(new MainWindow(Fm::FilePath::fromLocalPath(fixture_.path().toUtf8().constData())));
        w.window->resize(1104, 760);
        w.window->show();
        if(!QTest::qWaitForWindowExposed(w.window.get())) return w;
        w.window->activateWindow();
        QTest::qWaitForWindowActive(w.window.get());
        QTest::qWait(150);
        if(!explorerApplyViewMode(w.window->currentPage(), mode)) return w;
        w.view = w.window->currentPage()->folderView();
        w.list = qobject_cast<QListView*>(w.view->childView());
        QTest::qWait(250);
        return w;
    }
    static QModelIndex byName(const Win& w, const QString& name) {
        auto* m = w.view->model();
        for(int r = 0; r < m->rowCount(); ++r)
            if(m->index(r, 0).data(Qt::DisplayRole).toString() == name) return m->index(r, 0);
        return QModelIndex();
    }
    // a point of the empty space under a short label: below the plate, inside the item's own cell
    static QPoint underLabel(const Win& w, const QModelIndex& idx) {
        const QRect plate = explorerCellPlateRect(w.list, idx), cell = w.list->visualRect(idx);
        return QPoint(plate.center().x(), (plate.bottom() + cell.bottom()) / 2 + 1);
    }
    static QWidget* vp(const Win& w) { return w.list->viewport(); }
    void park(const Win& w) { QTest::mouseMove(vp(w), QPoint(vp(w)->width() - 3, vp(w)->height() - 3)); QTest::qWait(20); }
    static QStringList selectedNames(const Win& w) {
        QStringList out;
        for(const QModelIndex& i : w.list->selectionModel()->selectedIndexes()) if(i.column() == 0) out << i.data(Qt::DisplayRole).toString();
        out.sort();
        return out;
    }
    static void modes() {
        QTest::addColumn<bool>("dark");
        QTest::addColumn<QString>("mode");
        for(const bool dark : {false, true})
            for(const char* m : {"xl", "l", "m"})
                QTest::newRow(qPrintable(QStringLiteral("%1-%2").arg(QLatin1String(dark ? "dark" : "light"), QLatin1String(m)))) << dark << QString::fromLatin1(m);
    }
    // the cell must be taller than the plate of the short label, or the fixture proves nothing
    // the item the user meant: the cell under the point when its plate contains it (the test's own reading of "the item is its plate")
    static QModelIndex plateItemAt(const Win& w, const QPoint& p) {
        const QModelIndex idx = w.list->QListView::indexAt(p);
        return idx.isValid() && explorerCellPlateRect(w.list, idx).contains(p) ? idx : QModelIndex();
    }
    static QPoint iconCentre(const Win& w, const QModelIndex& idx) {
        const QRect cell = w.list->visualRect(idx);
        return QPoint(cell.center().x(), cell.top() + 3 + w.list->iconSize().height() / 2);
    }
    static bool hasGap(const Win& w, const QModelIndex& idx) {
        return w.list->visualRect(idx).bottom() - explorerCellPlateRect(w.list, idx).bottom() >= 6;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        QDir d(fixture_.path());
        QVERIFY(d.mkdir(QStringLiteral("Alfa")));
        for(const char* n : {"a.mp3", "b.mp3", "Untitled.mp3", "reference_A1.mp3", "WanGP.json"}) QVERIFY(writeFile(d.filePath(QString::fromUtf8(n)), 4096));
        QVERIFY(writeFile(d.filePath(QStringLiteral("Gravação de tela 2026-12-10 133520 relatório final da reunião.mp4")), 100));
        QImage img(256, 180, QImage::Format_RGB32);
        img.fill(QColor(30, 90, 200));
        QVERIFY(img.save(d.filePath(QStringLiteral("foto-azul.png"))));
    }

    // hover, item tip and libfm's/our hit test: the space under a short label is background
    void emptySpaceUnderAShortLabelIsBackground_data() { modes(); }
    void emptySpaceUnderAShortLabelIsBackground() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        auto w = open(dark, mode.toLatin1().constData());
        QVERIFY(w.list);
        QTRY_VERIFY(byName(w, QStringLiteral("a.mp3")).isValid());
        for(const QString& name : {QStringLiteral("a.mp3"), QStringLiteral("Alfa"), QStringLiteral("foto-azul.png")}) {
            const QModelIndex idx = byName(w, name);
            QVERIFY2(hasGap(w, idx), qPrintable(name + r2s(w.list->visualRect(idx)) + r2s(explorerCellPlateRect(w.list, idx))));
            const QPoint gap = underLabel(w, idx);
            QVERIFY2(!plateItemAt(w, gap).isValid(), qPrintable(name + QStringLiteral(": the item answers at ") + p2s(gap)));
            QTest::mouseMove(vp(w), gap);
            QTest::qWait(40);
            QCOMPARE(w.list->property("explorerHoverRow").toInt(), 0);
            QHelpEvent help(QEvent::ToolTip, gap, vp(w)->mapToGlobal(gap));
            QCoreApplication::sendEvent(vp(w), &help);
            QTest::qWait(30);
            QVERIFY2(!QToolTip::isVisible(), qPrintable(name + QStringLiteral(": an item tip under the label: ") + QToolTip::text()));
            // on the label itself the item still answers
            const QRect plate = explorerCellPlateRect(w.list, idx);
            QTest::mouseMove(vp(w), QPoint(plate.center().x(), plate.bottom() - 3));
            QTest::qWait(40);
            QCOMPARE(w.list->property("explorerHoverRow").toInt(), idx.row() + 1);
            QToolTip::hideText();
        }
        park(w);
    }

    // a click under the label clears the selection, also when the hand moves a pixel or two between press and release (a real mouse does)
    void clickUnderTheLabelDeselects_data() { modes(); }
    void clickUnderTheLabelDeselects() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        auto w = open(dark, mode.toLatin1().constData());
        QVERIFY(w.list);
        QTRY_VERIFY(byName(w, QStringLiteral("a.mp3")).isValid());
        const QModelIndex a = byName(w, QStringLiteral("a.mp3"));
        QVERIFY(hasGap(w, a));
        const QPoint icon = iconCentre(w, a);
        for(const QPoint jitter : {QPoint(0, 0), QPoint(2, 1), QPoint(-3, 2)}) {
            QTest::mouseClick(vp(w), Qt::LeftButton, {}, icon);
            QTRY_COMPARE(selectedNames(w), QStringList{QStringLiteral("a.mp3")});
            QTest::qWait(450);   // not a double click
            const QPoint gap = underLabel(w, a);
            QTest::mousePress(vp(w), Qt::LeftButton, {}, gap);
            QTest::mouseMove(vp(w), gap + jitter);
            QTest::mouseRelease(vp(w), Qt::LeftButton, {}, gap + jitter);
            QTest::qWait(30);
            QVERIFY2(selectedNames(w).isEmpty(), qPrintable(QStringLiteral("jitter %1: still selected: %2").arg(p2s(jitter), selectedNames(w).join(QLatin1Char(',')))));
            QTest::qWait(450);
        }
        park(w);
    }

    // rubber band only in the empty space between two rows: nothing; a band that reaches a label: that item
    void bandSelectsOnlyThePlatesItTouches_data() { modes(); }
    void bandSelectsOnlyThePlatesItTouches() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        auto w = open(dark, mode.toLatin1().constData());
        QVERIFY(w.list);
        QTRY_VERIFY(byName(w, QStringLiteral("a.mp3")).isValid());
        const QModelIndex a = byName(w, QStringLiteral("a.mp3")), b = byName(w, QStringLiteral("b.mp3"));
        QVERIFY(hasGap(w, a) && hasGap(w, b));
        const QRect ca = w.list->visualRect(a), cb = w.list->visualRect(b);
        QVERIFY2(ca.top() == cb.top() && cb.left() > ca.left(), "a.mp3 and b.mp3 side by side");
        const QPoint from = underLabel(w, a);
        const QPoint to(underLabel(w, b).x(), from.y() + 2);
        QTest::mousePress(vp(w), Qt::LeftButton, {}, from);
        for(int i = 1; i <= 6; ++i) QTest::mouseMove(vp(w), from + (to - from) * i / 6);
        QTest::qWait(20);
        const QStringList during = selectedNames(w);
        QTest::mouseRelease(vp(w), Qt::LeftButton, {}, to);
        QTest::qWait(30);
        QVERIFY2(during.isEmpty(), qPrintable(QStringLiteral("band in the gap selected during the drag: ") + during.join(QLatin1Char(','))));
        QVERIFY2(selectedNames(w).isEmpty(), qPrintable(QStringLiteral("band in the gap selected: ") + selectedNames(w).join(QLatin1Char(','))));
        QTest::qWait(450);
        // a band from the gap that reaches a's label (only a's column): a
        const QRect pa = explorerCellPlateRect(w.list, a);
        const QPoint onLabel(pa.center().x() + 4, pa.bottom() - 3);
        QTest::mousePress(vp(w), Qt::LeftButton, {}, from);
        for(int i = 1; i <= 6; ++i) QTest::mouseMove(vp(w), from + (onLabel - from) * i / 6);
        QTest::qWait(20);
        QCOMPARE(selectedNames(w), QStringList{QStringLiteral("a.mp3")});
        QTest::mouseRelease(vp(w), Qt::LeftButton, {}, onLabel);
        QTest::qWait(30);
        QCOMPARE(selectedNames(w), QStringList{QStringLiteral("a.mp3")});
        // the band shrinks back into the gap: the item leaves the selection again (narrowed while dragging, not only at the end)
        QTest::qWait(450);
        QTest::mousePress(vp(w), Qt::LeftButton, {}, from);
        QTest::mouseMove(vp(w), onLabel);
        QTest::qWait(20);
        QCOMPARE(selectedNames(w), QStringList{QStringLiteral("a.mp3")});
        QTest::mouseMove(vp(w), QPoint(onLabel.x(), from.y() + 3));
        QTest::mouseRelease(vp(w), Qt::LeftButton, {}, QPoint(onLabel.x(), from.y() + 3));
        QTest::qWait(30);
        QVERIFY2(selectedNames(w).isEmpty(), qPrintable(selectedNames(w).join(QLatin1Char(','))));
        park(w);
    }

    // a press on the plate beside the icon (outside libfm's icon/label hit test) is a press on the item: selects; a double click opens;
    // a right click gives the item's menu
    void thePlateBesideTheIconIsTheItem_data() { modes(); }
    void thePlateBesideTheIconIsTheItem() {
        QFETCH(bool, dark);
        QFETCH(QString, mode);
        auto w = open(dark, mode.toLatin1().constData());
        QVERIFY(w.list);
        QTRY_VERIFY(byName(w, QStringLiteral("Alfa")).isValid());
        const QModelIndex alfa = byName(w, QStringLiteral("Alfa"));
        const QRect plate = explorerCellPlateRect(w.list, alfa);
        const QPoint side(plate.left() + 2, iconCentre(w, alfa).y());
        QVERIFY2(!w.list->indexAt(side).isValid(), qPrintable(QStringLiteral("libfm answers beside the icon at ") + p2s(side) + r2s(plate)));   // precondition
        QCOMPARE(plateItemAt(w, side), QModelIndex(alfa));
        QTest::mouseClick(vp(w), Qt::LeftButton, {}, side);
        QTRY_COMPARE(selectedNames(w), QStringList{QStringLiteral("Alfa")});
        QTest::qWait(450);
        // right click: the menu of the item (the clicked signal carries the item); on the empty space under the label: the background's
        std::shared_ptr<const Fm::FileInfo> got;
        int clicks = 0;
        auto c = connect(w.view, &Fm::FolderView::clicked, this, [&](int type, const std::shared_ptr<const Fm::FileInfo>& info) {
            if(type == Fm::FolderView::ContextMenuClick) { got = info; ++clicks; }
        });
        auto guard = qScopeGuard([&] { disconnect(c); });
        QTimer closer;
        connect(&closer, &QTimer::timeout, [] { if(auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget())) m->close(); });
        closer.start(50);
        QTest::mouseClick(vp(w), Qt::LeftButton, {}, underLabel(w, byName(w, QStringLiteral("a.mp3"))));   // clear
        QTest::qWait(450);
        const auto rightClick = [&](const QPoint& p) {
            const int before = clicks;
            QTest::mousePress(vp(w), Qt::RightButton, {}, p);   // Qt makes the context menu event of a right press
            QTest::qWait(60);
            if(clicks == before) {
                QContextMenuEvent ce(QContextMenuEvent::Mouse, p, vp(w)->mapToGlobal(p));
                QCoreApplication::sendEvent(vp(w), &ce);
            }
            QTest::mouseRelease(vp(w), Qt::RightButton, {}, p);
            QTest::qWait(120);
        };
        rightClick(iconCentre(w, alfa));   // on the icon (libfm's own hit test): one menu, the item's
        QCOMPARE(clicks, 1);
        QVERIFY(got && got->displayName() == QStringLiteral("Alfa"));
        got.reset();
        rightClick(side);                  // beside the icon, on the plate: one menu (not two), the item's
        QCOMPARE(clicks, 2);
        QVERIFY2(got && got->displayName() == QStringLiteral("Alfa"), "the right click beside the icon is the item's menu");
        rightClick(underLabel(w, alfa));   // under the label: the background's
        QCOMPARE(clicks, 3);
        QVERIFY2(!got, "the right click under the label is the background menu");
        QVERIFY(selectedNames(w).isEmpty());
        closer.stop();
        QTest::qWait(450);
        // a double click under the label opens nothing; beside the icon it opens the folder
        int doubles = 0;
        connect(w.list, &QAbstractItemView::doubleClicked, this, [&](const QModelIndex&) { ++doubles; });
        const QPoint gap = underLabel(w, alfa);
        QTest::mouseClick(vp(w), Qt::LeftButton, {}, gap);   // QTest's double click is the second press only (offscreen): the first one comes first
        QTest::mouseDClick(vp(w), Qt::LeftButton, {}, gap);
        QTest::qWait(100);
        QCOMPARE(doubles, 0);
        QTest::qWait(450);
        QTest::mouseClick(vp(w), Qt::LeftButton, {}, side);
        QTest::mouseDClick(vp(w), Qt::LeftButton, {}, side);
        QCOMPARE(doubles, 1);
        QTRY_VERIFY(QString::fromUtf8(w.window->currentPage()->path().toString().get()).endsWith(QStringLiteral("/Alfa")));
        QTest::qWait(100);
        // the view now shows Alfa: no index of the fixture is valid any more
    }

    // manual: P12_BAND_BENCH=1, taskset -c 0. CPU of one band move over 2 000 items (QListView's own band + the plate narrowing)
    void benchBand2000() {
        if(qEnvironmentVariableIsEmpty("P12_BAND_BENCH")) QSKIP("manual bench");
        QStandardItemModel model;
        for(int i = 0; i < 2000; ++i) {
            auto* it = new QStandardItem(QStringLiteral("Gravando 2026-12-09 0859%1 relatório final.mp4").arg(i, 2, 10, QLatin1Char('0')));
            it->setSizeHint(QSize(116, 132));
            model.appendRow(it);
        }
        QListView list;
        list.setViewMode(QListView::IconMode);
        list.setResizeMode(QListView::Adjust);
        list.setUniformItemSizes(true);
        list.setIconSize(QSize(96, 96));
        list.setGridSize(QSize(116, 132));
        list.setMovement(QListView::Static);
        list.setSelectionMode(QAbstractItemView::ExtendedSelection);
        list.setModel(&model);
        const bool plate = qEnvironmentVariableIntValue("P12_BAND_BENCH") != 2;
        auto* sm = new ExplorerPlateSelectionModel(&list, &model);
        if(plate) list.setSelectionModel(sm);
        // what View::routePointer does for the band: the model learns the press and every move before QListView sees them
        struct BandFeed : QObject {
            ExplorerPlateSelectionModel* m;
            explicit BandFeed(ExplorerPlateSelectionModel* model) : m(model) {}
            bool eventFilter(QObject*, QEvent* e) override {
                if(e->type() == QEvent::MouseButtonPress) m->beginBand(static_cast<QMouseEvent*>(e)->position().toPoint(), false);
                else if(e->type() == QEvent::MouseMove) m->moveBand(static_cast<QMouseEvent*>(e)->position().toPoint());
                else if(e->type() == QEvent::MouseButtonRelease) m->endBand();
                return false;
            }
        } feed(sm);
        if(plate) list.viewport()->installEventFilter(&feed);
        list.resize(1100, 700);
        list.show();
        QVERIFY(QTest::qWaitForWindowExposed(&list));
        const auto cpu = [] { timespec ts; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6; };
        double best = 1e9;
        for(int rep = 0; rep < 5; ++rep) {
            const double t0 = cpu();
            QTest::mousePress(list.viewport(), Qt::LeftButton, {}, QPoint(2, 2));
            for(int i = 1; i <= 50; ++i) QTest::mouseMove(list.viewport(), QPoint(2 + i * 21, 2 + i * 13), 0);
            QTest::mouseRelease(list.viewport(), Qt::LeftButton, {}, QPoint(1052, 652));
            best = std::min(best, (cpu() - t0) / 50);
        }
        qInfo("P12BENCH %s band move %.3f ms CPU (whole window band, %lld selected)", plate ? "plate" : "cell", best, (long long)list.selectionModel()->selectedIndexes().size());
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    const QByteArray noBus = QByteArray("unix:path=") + QByteArray((config.path() + QStringLiteral("/no-session-bus")).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", noBus);
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + QStringLiteral("/data")).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + QStringLiteral("/cache")).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + QStringLiteral("/state")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("ui-test"));
    const auto folderConfig = (config.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    HitPlateTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_hitplate.moc"
