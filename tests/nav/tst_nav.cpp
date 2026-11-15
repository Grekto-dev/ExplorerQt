// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 "nav" front: pixel tests of the navigation pane and status bar against the Windows 11 measurements
// (.state/fidelity/reference/phase5/light-*/measurements.json; crops A10, A14, A16).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "exploreranimation.h"
#include "explorerstyle_nav.h"
#include "explorericons.h"
#include <QPainter>
#include <libfm-qt6/sidepane.h>
#include <libfm-qt6/folderview.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QTreeView>
#include <QStatusBar>
#include <QSplitter>
#include <QToolButton>
#include <QLabel>
#include <QScrollBar>
#include <QMenu>
#include <QAction>
#include <QImage>
#include <QScopeGuard>

using namespace PCManFM;

namespace {
QString hex(QRgb c) { return QStringLiteral("#%1").arg(c & 0xffffff, 6, 16, QLatin1Char('0')); }
}

class NavTest : public QObject {
    Q_OBJECT
    QString home_;

    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }

    // Depth-first walk of every row (top level and children), calling f(index).
    template<class F> static void walk(QAbstractItemModel* m, const QModelIndex& parent, F&& f) {
        for(int r = 0; r < m->rowCount(parent); ++r) { const QModelIndex idx = m->index(r, 0, parent); f(idx); walk(m, idx, f); }
    }
    // Returns the index (column 0) of the first row whose text is `text`.
    static QModelIndex findRow(QTreeView* view, const QString& text) {
        QModelIndex found;
        walk(view->model(), QModelIndex(), [&](const QModelIndex& i) { if(!found.isValid() && i.data().toString() == text) found = i; });
        return found;
    }
    static QStringList visibleTexts(QTreeView* view) {
        QStringList out;
        walk(view->model(), QModelIndex(), [&](const QModelIndex& i) {
            if(!view->isRowHidden(i.row(), i.parent()) && view->visualRect(i).height() > 0) out << i.data().toString(); });
        return out;
    }
    // The visible tree of the pane (falls back to the libfm view while the tree does not exist).
    static QTreeView* placesView(MainWindow& w) {
        auto* pane = w.findChild<Fm::SidePane*>();
        if(!pane) return nullptr;
        if(QTreeView* tree = explorerNavTree(pane)) return tree;
        return qobject_cast<QTreeView*>(pane->view());
    }
    static QTreeView* navTree(MainWindow& w) { auto* pane = w.findChild<Fm::SidePane*>(); return pane ? explorerNavTree(pane) : nullptr; }
    static QImage grabView(QTreeView* v) { return v->viewport()->grab().toImage().convertToFormat(QImage::Format_RGB32); }
    static bool showAndFocusPane(MainWindow& w, QTreeView* v) {
        w.resize(1104, 642); w.show();
        if(!QTest::qWaitForWindowExposed(&w)) return false;
        w.activateWindow(); QTest::qWait(50);
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(30);   // pointer away from the pane
        v->setFocus(); return true;
    }
    void makeFixture(QTemporaryDir& d) {
        QVERIFY(d.isValid());
        for(const char* n : {"a.txt", "b.txt", "c.txt"}) {
            QFile f(d.filePath(QString::fromLatin1(n))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(30720, 'x'));
        }
        QVERIFY(QDir(d.path()).mkdir(QStringLiteral("sub")));
    }

private Q_SLOTS:
    void initTestCase() {
        home_ = qEnvironmentVariable("HOME");
        for(const char* n : {"Downloads", "Documents", "Pictures", "Music", "Videos", "Desktop"}) QDir().mkpath(home_ + QLatin1Char('/') + QString::fromLatin1(n));
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
    }

    // ---- status text rules (pure) ----
    void statusTotalTextFollowsWindowsPluralisation() {
        QCOMPARE(explorerStatusTotalText(0), QStringLiteral("0 itens"));
        QCOMPARE(explorerStatusTotalText(1), QStringLiteral("1 item"));
        QCOMPARE(explorerStatusTotalText(14), QStringLiteral("14 itens"));
    }
    void statusSelectionTextCountsAndTotalSize() {
        QCOMPARE(explorerStatusSelectionText(1, 92160, true), QStringLiteral("1 item selecionado  90,0 KB"));   // contract example
        QCOMPARE(explorerStatusSelectionText(3, 1572864, true), QStringLiteral("3 itens selecionados  1,50 MB"));
        QCOMPARE(explorerStatusSelectionText(2, 0, false), QStringLiteral("2 itens selecionados"));           // a folder is included: no size
        QCOMPARE(explorerStatusSelectionText(1, 512, true), QStringLiteral("1 item selecionado  512 bytes"));
        QCOMPARE(explorerStatusSelectionText(0, 0, true), QString());
    }
    void sizeFormatUsesThreeSignificantDigits() {
        QCOMPARE(explorerFormatSize(0), QStringLiteral("0 bytes"));
        QCOMPARE(explorerFormatSize(1024), QStringLiteral("1,00 KB"));
        QCOMPARE(explorerFormatSize(12595), QStringLiteral("12,3 KB"));
        QCOMPARE(explorerFormatSize(130 * 1024), QStringLiteral("130 KB"));
        QCOMPARE(explorerFormatSize(5LL * 1024 * 1024 * 1024), QStringLiteral("5,00 GB"));
    }

    void networkFilesystemsAreRecognised() {
        for(const char* fs : {"cifs", "smb3", "smbfs", "nfs", "nfs4", "fuse.sshfs", "davfs", "fuse.davfs2", "9p", "afs", "ncpfs", "fuse.rclone", "ceph", "glusterfs", "fuse.gvfsd-fuse"})
            QVERIFY2(explorerIsNetworkFilesystem(fs, "x"), fs);
        QVERIFY(explorerIsNetworkFilesystem("fuseblk", "//server/share"));          // device spelled like a UNC / host:path share
        QVERIFY(explorerIsNetworkFilesystem("fuse", "host:/export"));
        for(const char* fs : {"ext4", "btrfs", "xfs", "vfat", "exfat", "ntfs", "ntfs3", "fuseblk", "tmpfs", "iso9660", "udf"})
            QVERIFY2(!explorerIsNetworkFilesystem(fs, "/dev/sdb1"), fs);
    }

    void driveRoleFollowsGioIconNamesAndRemovability() {
        QCOMPARE(explorerDriveRole({QStringLiteral("drive-harddisk-solidstate"), QStringLiteral("drive-harddisk")}, false), QStringLiteral("drive"));
        QCOMPARE(explorerDriveRole({QStringLiteral("drive-removable-media-usb"), QStringLiteral("drive-removable-media")}, true), QStringLiteral("usb"));
        QCOMPARE(explorerDriveRole({QStringLiteral("drive-harddisk-usb"), QStringLiteral("drive-harddisk")}, true), QStringLiteral("usb"));
        QCOMPARE(explorerDriveRole({QStringLiteral("drive-optical")}, true), QStringLiteral("optical-drive"));
        QCOMPARE(explorerDriveRole({QStringLiteral("media-optical-cd-audio"), QStringLiteral("media-optical")}, false), QStringLiteral("optical-drive"));
        QCOMPARE(explorerDriveRole({}, false), QStringLiteral("drive"));
    }

    // ---- navigation pane ----
    void paneHasMeasuredWidthAndNoGroupHeaders() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        auto* pane = w.findChild<Fm::SidePane*>();
        QCOMPARE(pane->width(), kExplorerNavPaneWidth);
        QCOMPARE(view->iconSize(), QSize(kExplorerNavIconSize, kExplorerNavIconSize));
        QAbstractItemModel* m = view->model();
        QVERIFY(m->rowCount() >= 2);
        for(int r = 0; r < m->rowCount(); ++r) {       // no group header rows ("Places"/"Devices"/"Bookmarks"): every top-level row is a real 32 px item
            const QString t = m->index(r, 0).data().toString();
            QVERIFY2(t != QStringLiteral("Places") && t != QStringLiteral("Devices") && t != QStringLiteral("Bookmarks") && t != QStringLiteral("Marcadores"), qPrintable(t));
            QVERIFY2(view->visualRect(m->index(r, 0)).height() >= kExplorerNavItemHeight, qPrintable(t));
        }
    }
    void itemsUseWindowsNamesAndOrder() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QStringList t = visibleTexts(view);
        const QStringList want{QStringLiteral("Início"), QStringLiteral("Downloads"), QStringLiteral("Documentos"), QStringLiteral("Imagens"),
                               QStringLiteral("Músicas"), QStringLiteral("Vídeos"), QStringLiteral("Área de Trabalho")};
        int last = -1;
        for(const QString& n : want) { const int i = t.indexOf(n); QVERIFY2(i > last, qPrintable(n + QStringLiteral(" in ") + t.join(QLatin1Char('|')))); last = i; }
        const int pc = t.indexOf(QStringLiteral("Este Computador")), net = t.indexOf(QStringLiteral("Rede"));
        QVERIFY2(pc > last && net > pc, qPrintable(t.join(QLatin1Char('|'))));
        QVERIFY(!t.contains(QStringLiteral("Applications")) && !t.contains(QStringLiteral("Aplicativos")));
    }
    void everyItemIs32PxHighAndComputerStartsAGroupDivider() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex dl = findRow(view, QStringLiteral("Downloads")), doc = findRow(view, QStringLiteral("Documentos"));
        QVERIFY(dl.isValid() && doc.isValid());
        QCOMPARE(view->visualRect(dl).height(), kExplorerNavItemHeight);
        QCOMPARE(view->visualRect(doc).y() - view->visualRect(dl).y(), kExplorerNavItemHeight);
        const QModelIndex pc = findRow(view, QStringLiteral("Este Computador")), prev = findRow(view, QStringLiteral("Área de Trabalho"));
        QVERIFY(pc.isValid() && prev.isValid());
        // measured pitch from the last pinned item to "Este Computador" is 65 px (32 + 33 divider); Trash sits in between
        const QModelIndex trash = findRow(view, QStringLiteral("Lixeira"));
        const QModelIndex before = trash.isValid() ? trash : prev;
        QCOMPARE(view->visualRect(pc).bottom() - view->visualRect(before).bottom(), kExplorerNavItemHeight + kExplorerNavDividerExtra);
    }
    void selectionColoursFollowKeyboardFocus() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex doc = findRow(view, QStringLiteral("Documentos")); QVERIFY(doc.isValid());
        view->setCurrentIndex(doc);
        const QRect r = view->visualRect(doc);
        const QPoint probe(10, r.center().y());
        QTRY_VERIFY(view->hasFocus());
        QCOMPARE(hex(grabView(view).pixel(probe)), QStringLiteral("#cce8ff"));          // with focus
        w.currentPage()->folderView()->childView()->setFocus();
        QTRY_VERIFY(!view->hasFocus());
        QCOMPARE(hex(grabView(view).pixel(probe)), QStringLiteral("#d9d9d9"));          // without focus
        QCOMPARE(hex(grabView(view).pixel(QPoint(10, view->visualRect(findRow(view, QStringLiteral("Imagens"))).center().y()))), QStringLiteral("#ffffff"));
    }
    void hoverPaintsMeasuredColourAndPaneIsWhite() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex img = findRow(view, QStringLiteral("Imagens")); QVERIFY(img.isValid());
        const QRect r = view->visualRect(img);
        QTest::mouseMove(view->viewport(), QPoint(60, r.center().y()));
        QTRY_COMPARE(hex(grabView(view).pixel(QPoint(10, r.center().y()))), QStringLiteral("#e5f3ff"));
        QCOMPARE(hex(grabView(view).pixel(QPoint(10, view->visualRect(findRow(view, QStringLiteral("Músicas"))).center().y()))), QStringLiteral("#ffffff"));
        // 32 rows of hover: just inside the top and bottom edge, none just outside
        const QImage img2 = grabView(view);
        QCOMPARE(hex(img2.pixel(QPoint(60, r.top()))), QStringLiteral("#e5f3ff"));
        QCOMPARE(hex(img2.pixel(QPoint(60, r.bottom()))), QStringLiteral("#e5f3ff"));
        QCOMPARE(hex(img2.pixel(QPoint(60, r.bottom() + 1))), QStringLiteral("#ffffff"));
    }
    void iconsAre16pxAtTheMeasuredColumn() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex dl = findRow(view, QStringLiteral("Downloads")); QVERIFY(dl.isValid());
        const QRect r = view->visualRect(dl);
        const QImage img = grabView(view);
        int minX = 999, maxX = -1, minY = 999, maxY = -1;
        for(int y = r.top(); y <= r.bottom(); ++y) for(int x = 28; x < 54; ++x) {
            if(img.pixel(x, y) != qRgb(255, 255, 255)) { minX = qMin(minX, x); maxX = qMax(maxX, x); minY = qMin(minY, y); maxY = qMax(maxY, y); }
        }
        QVERIFY2(maxX >= 0, "icon not painted");
        QVERIFY2(minX >= 37 && maxX <= 52, qPrintable(QStringLiteral("icon x %1..%2").arg(minX).arg(maxX)));   // measured 38..53 in the crop (pane starts at 1)
        QVERIFY2(maxY - minY + 1 <= kExplorerNavIconSize && maxY - minY + 1 >= 10, qPrintable(QStringLiteral("icon h %1").arg(maxY - minY + 1)));
        // text starts at the measured column (~55) and nothing is painted in the chevron column when the pane is not hovered
        int textX = 999; for(int y = r.top(); y <= r.bottom(); ++y) for(int x = 54; x < 100; ++x) if(img.pixel(x, y) != qRgb(255, 255, 255)) textX = qMin(textX, x);
        QVERIFY2(textX >= 55 && textX <= 60, qPrintable(QString::number(textX)));
    }
    // Replaces tst_explorer::placesDelegatePaintsReplacementNotModelArtwork (it exercised the removed ExplorerPlacesDelegate
    // on a foreign flat model): same property on the real places view - the Fluent replacement is painted, the model is not mutated.
    void placesDelegatePaintsFluentReplacementNotModelArtwork() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QList<QPair<QString, QString>> rows{{QStringLiteral("Downloads"), QStringLiteral("downloads")}, {QStringLiteral("Documentos"), QStringLiteral("documents")},
            {QStringLiteral("Imagens"), QStringLiteral("pictures")}, {QStringLiteral("Músicas"), QStringLiteral("music")}, {QStringLiteral("Vídeos"), QStringLiteral("videos")},
            {QStringLiteral("Área de Trabalho"), QStringLiteral("desktop")}, {QStringLiteral("Este Computador"), QStringLiteral("computer")}, {QStringLiteral("Rede"), QStringLiteral("network")},
            {QStringLiteral("Lixeira"), QStringLiteral("trash")}, {QStringLiteral("Início"), QStringLiteral("home")}};
        for(const auto& [label, role] : rows) {
            const QModelIndex idx = findRow(view, label);
            if(!idx.isValid()) { QVERIFY2(label == QStringLiteral("Lixeira") || label == QStringLiteral("Área de Trabalho"), qPrintable(label)); continue; }
            const qint64 before = idx.data(Qt::DecorationRole).value<QIcon>().cacheKey();
            const QImage got = grabView(view);
            const QRect r = view->visualRect(idx);
            const int top = r.bottom() + 1 - kExplorerNavItemHeight + (kExplorerNavItemHeight - kExplorerNavIconSize) / 2;
            const QRect box(36, top, kExplorerNavIconSize, kExplorerNavIconSize);
            QImage want(got.size(), QImage::Format_RGB32); want.fill(Qt::white);
            { QPainter p(&want); ExplorerIcons::icon(role).paint(&p, box, Qt::AlignCenter, QIcon::Normal); }
            if(got.copy(box) != want.copy(box)) { got.copy(box).save(QStringLiteral("/home/pedro/.hermes/cache/scratch/nav/got_%1.png").arg(role)); want.copy(box).save(QStringLiteral("/home/pedro/.hermes/cache/scratch/nav/want_%1.png").arg(role)); }
            QVERIFY2(got.copy(box) == want.copy(box), qPrintable(label + QStringLiteral(" box %1,%2 row %3..%4").arg(box.x()).arg(box.y()).arg(r.top()).arg(r.bottom())));
            QCOMPARE(idx.data(Qt::DecorationRole).value<QIcon>().cacheKey(), before);
        }
    }
    void clickingAPlaceChangesDirectory() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex doc = findRow(view, QStringLiteral("Documentos")); QVERIFY(doc.isValid());
        QTest::mouseClick(view->viewport(), Qt::LeftButton, {}, QPoint(60, view->visualRect(doc).center().y()));
        const QString want = QDir(home_).filePath(QStringLiteral("Documents"));
        QTRY_COMPARE_WITH_TIMEOUT(QString::fromUtf8(w.currentPage()->path().localPath().get()), want, 4000);
    }
    void contextMenuOfAPlaceStillOffersOpenInNewTab() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex doc = findRow(view, QStringLiteral("Documentos")); QVERIFY(doc.isValid());
        view->setCurrentIndex(doc);
        QStringList actions;
        QTimer::singleShot(300, [&] {
            for(QMenu* menu : w.findChildren<QMenu*>()) {
                if(!menu->isVisible()) continue;
                for(QAction* a : menu->actions()) actions << a->text();
                menu->close();
            }
        });
        const QPoint pos(60, view->visualRect(doc).center().y());
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, view->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(view->viewport(), &ev);
        QTest::qWait(450);
        QVERIFY2(!actions.isEmpty(), "no context menu appeared");
        QVERIFY2(actions.join(QLatin1Char('|')).contains(QStringLiteral("Nova Aba"), Qt::CaseInsensitive) && actions.join(QLatin1Char('|')).contains(QStringLiteral("Nova Janela"), Qt::CaseInsensitive),
                 qPrintable(actions.join(QLatin1Char('|'))));
    }
    // ---- round 2: real tree with expanders (A10) ----
    void paneIsATreeWithOnlyWindowsTopLevelItemsAndDrivesInsideThisComputer() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY2(tree, "no explorerNavTree in the side pane");
        QCOMPARE(tree->objectName(), QStringLiteral("explorerNavTree"));
        QVERIFY(showAndFocusPane(w, tree));
        QAbstractItemModel* m = tree->model();
        QStringList top; for(int r = 0; r < m->rowCount(); ++r) top << m->index(r, 0).data().toString();
        const int home = top.indexOf(QStringLiteral("Início")), dl = top.indexOf(QStringLiteral("Downloads")), pc = top.indexOf(QStringLiteral("Este Computador")),
                  net = top.indexOf(QStringLiteral("Rede")), trash = top.indexOf(QStringLiteral("Lixeira"));
        QVERIFY2(home == 0 && dl == 1 && pc > dl && net == pc + 1, qPrintable(top.join(QLatin1Char('|'))));
        if(trash >= 0) QVERIFY2(trash < pc, "Lixeira stays with the pinned group, before the divider");
        QVERIFY2(!top.contains(QStringLiteral("Places")) && !top.contains(QStringLiteral("Devices")) && !top.contains(QStringLiteral("Bookmarks")), qPrintable(top.join(QLatin1Char('|'))));
        const QModelIndex pcIdx = findRow(tree, QStringLiteral("Este Computador"));
        QVERIFY2(m->rowCount(pcIdx) >= 1, "Este Computador has no children (personal folder / drives)");
        QVERIFY2(!tree->isExpanded(pcIdx), "collapsed by default (A10-default)");
        for(int r = 0; r < m->rowCount(); ++r) QCOMPARE(tree->visualRect(m->index(r, 0)).height() > 0, true);
    }
    void chevronAppearsOnlyWhilePointerIsOverThePaneAndRotatesOnExpand() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador")); QVERIFY(pc.isValid());
        const QRect r = tree->visualRect(pc);
        const int cy = r.bottom() + 1 - kExplorerNavItemHeight / 2;
        const QRect box(kExplorerNavChevronX - 8, cy - 8, 16, 16);
        const auto inkIn = [&](const QImage& img) { int n = 0; for(int y = box.top(); y <= box.bottom(); ++y) for(int x = box.left(); x <= box.right(); ++x) if(QColor(img.pixel(x, y)).lightness() < 200) ++n; return n; };
        QCOMPARE(inkIn(grabView(tree)), 0);                                  // pointer outside the pane: no chevron
        QTest::mouseMove(tree->viewport(), QPoint(100, 5)); QTest::qWait(30);
        QTRY_VERIFY(inkIn(grabView(tree)) > 5);                              // pointer over the pane: chevron is drawn
        const QImage collapsed = grabView(tree);
        // collapsed "›" is taller than wide, expanded "ˇ" wider than tall (A10: 5x9 vs 10x6 px of ink)
        const auto bounds = [&](const QImage& img) { int x0 = 99999, x1 = -1, y0 = 99999, y1 = -1; for(int y = box.top(); y <= box.bottom(); ++y) for(int x = box.left(); x <= box.right(); ++x) if(QColor(img.pixel(x, y)).lightness() < 200) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); } return QSize(x1 - x0 + 1, y1 - y0 + 1); };
        QVERIFY2(bounds(collapsed).height() > bounds(collapsed).width(), qPrintable(QStringLiteral("%1x%2").arg(bounds(collapsed).width()).arg(bounds(collapsed).height())));
        tree->setExpanded(pc, true); QTest::qWait(30);
        const QImage open = grabView(tree);
        QVERIFY2(bounds(open).width() > bounds(open).height(), qPrintable(QStringLiteral("%1x%2").arg(bounds(open).width()).arg(bounds(open).height())));
    }
    void clickingTheChevronExpandsWithoutNavigatingAndChildrenAreIndented() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QString before = QString::fromUtf8(w.currentPage()->path().localPath().get());
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador")); QVERIFY(pc.isValid());
        const QRect r = tree->visualRect(pc);
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, QPoint(kExplorerNavChevronX, r.bottom() + 1 - kExplorerNavItemHeight / 2));
        QTRY_VERIFY(tree->isExpanded(pc));
        QTest::qWait(300);
        QCOMPARE(QString::fromUtf8(w.currentPage()->path().localPath().get()), before);   // the chevron never navigates
        const QModelIndex child = tree->model()->index(0, 0, pc); QVERIFY(child.isValid());
        const QRect cr = tree->visualRect(child);
        QCOMPARE(cr.height(), kExplorerNavItemHeight);
        QTest::mouseMove(tree->viewport(), QPoint(100, 5)); QTest::qWait(30);
        const QImage img = grabView(tree);
        int minX = 999; for(int y = cr.top(); y <= cr.bottom(); ++y) for(int x = 28; x < 54 + kExplorerNavChildIndent; ++x) if(QColor(img.pixel(x, y)).lightness() < 235 && x > kExplorerNavChevronX + kExplorerNavChildIndent + 8) minX = qMin(minX, x);
        QVERIFY2(minX >= 36 + kExplorerNavChildIndent && minX <= 36 + kExplorerNavChildIndent + 2, qPrintable(QString::number(minX)));   // icon of a child starts 8 px right of the top-level ones
        tree->setExpanded(pc, false); QTest::qWait(30);
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, QPoint(kExplorerNavChevronX, r.bottom() + 1 - kExplorerNavItemHeight / 2));
        QTRY_VERIFY(tree->isExpanded(pc));
    }
    void clickingTheLabelOfAChildNavigatesAndKeyboardArrowsExpand() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador")); QVERIFY(pc.isValid());
        tree->setCurrentIndex(pc); QTest::keyClick(tree, Qt::Key_Right);
        QTRY_VERIFY(tree->isExpanded(pc));
        QTest::keyClick(tree, Qt::Key_Left);
        QTRY_VERIFY(!tree->isExpanded(pc));
        tree->setExpanded(pc, true); QTest::qWait(30);
        const QModelIndex child = tree->model()->index(0, 0, pc);
        const QString name = child.data().toString();
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, QPoint(80, tree->visualRect(child).center().y()));
        QTRY_COMPARE_WITH_TIMEOUT(QString::fromUtf8(w.currentPage()->path().localPath().get()), home_, 4000);   // the personal folder is the first child
        QVERIFY(!name.isEmpty());
    }
    void networkChevronFollowsItsMountsAndSelectionFollowsTheCurrentFolder() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QModelIndex net = findRow(tree, QStringLiteral("Rede")), pc = findRow(tree, QStringLiteral("Este Computador")); QVERIFY(net.isValid() && pc.isValid());
        for(int i = 0; i < tree->model()->rowCount(net); ++i) QCOMPARE(tree->model()->index(i, 0, net).data(Qt::UserRole + 100).toString(), QStringLiteral("network"));
        for(int i = 0; i < tree->model()->rowCount(pc); ++i) QVERIFY(tree->model()->index(i, 0, pc).data(Qt::UserRole + 100).toString() != QStringLiteral("network"));
        // the chevron is drawn for "Rede" exactly when it has mounts below it (the result depends on the machine's mounts, the rule does not)
        QTest::mouseMove(tree->viewport(), QPoint(100, 5)); QTest::qWait(30);
        const QRect r = tree->visualRect(net); const int cy = r.bottom() + 1 - kExplorerNavItemHeight / 2;
        const QImage img = grabView(tree); int ink = 0;
        for(int y = cy - 8; y <= cy + 8; ++y) for(int x = kExplorerNavChevronX - 8; x <= kExplorerNavChevronX + 8; ++x) if(QColor(img.pixel(x, y)).lightness() < 200) ++ink;
        QCOMPARE(ink > 5, tree->model()->hasChildren(net));
        w.chdir(fp(QDir(home_).filePath(QStringLiteral("Documents"))));
        QTRY_VERIFY_WITH_TIMEOUT(tree->currentIndex().isValid() && tree->currentIndex().data().toString() == QStringLiteral("Documentos"), 4000);
    }

    void scrollBarOfThePaneIs16pxWideWithTheMeasuredColours() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        QVERIFY(explorerNavStyleSheet(false).contains(QStringLiteral("#f0f0f0")) && explorerNavStyleSheet(false).contains(QStringLiteral("#858585")));
        QVERIFY(explorerNavStyleSheet(false).contains(QStringLiteral("16px")));
        QCOMPARE(view->verticalScrollBar()->sizeHint().width(), 16);
    }
    // Evidence only (skipped unless NAV_SHOT_DIR is set): 1104x642 window grabs of /tmp/mk-ref, light and dark.
    void saveScreenshots() {
        const QString dir = qEnvironmentVariable("NAV_SHOT_DIR");
        if(dir.isEmpty()) QSKIP("NAV_SHOT_DIR not set");
        QDir().mkpath(dir);
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        for(bool dark : {false, true}) {
            if(dark) {
                QPalette pal; pal.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); pal.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
                pal.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); pal.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0)); QApplication::setPalette(pal);
            }
            MainWindow w(fp(QStringLiteral("/tmp/mk-ref"))); auto* view = placesView(w); QVERIFY(view);
            QVERIFY(showAndFocusPane(w, view));
            QTRY_VERIFY_WITH_TIMEOUT(w.currentPage()->folderView()->childView()->model() && w.currentPage()->folderView()->childView()->model()->rowCount() > 0, 4000);
            auto* fv = w.currentPage()->folderView()->childView();
            fv->selectionModel()->select(fv->model()->index(5, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            const QModelIndex dl = findRow(view, QStringLiteral("Início")); if(dl.isValid()) view->setCurrentIndex(dl);
            w.currentPage()->folderView()->childView()->setFocus();
            QTest::qWait(700);
            w.grab().save(QStringLiteral("%1/nav-%2.png").arg(dir, dark ? QStringLiteral("dark") : QStringLiteral("light")));
            // expanded "Este Computador" with the pointer over the pane (chevrons visible), as A10-expandido-hover-seta
            const QModelIndex pc = findRow(view, QStringLiteral("Este Computador"));
            if(pc.isValid()) {
                view->setExpanded(pc, true);
                QTest::mouseMove(view->viewport(), QPoint(100, view->visualRect(pc).center().y() - 40)); QTest::qWait(200);
                view->verticalScrollBar()->setValue(view->verticalScrollBar()->maximum()); QTest::qWait(100);
                w.grab().save(QStringLiteral("%1/nav-%2-expanded-hover.png").arg(dir, dark ? QStringLiteral("dark") : QStringLiteral("light")));
            }
        }
    }
    void darkSchemeStaysLegible() {
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); dark.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        dark.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); dark.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
        QApplication::setPalette(dark);
        QVERIFY(ExplorerAnimation::darkMode());
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* view = placesView(w); QVERIFY(view);
        QVERIFY(showAndFocusPane(w, view));
        const QModelIndex doc = findRow(view, QStringLiteral("Documentos")); QVERIFY(doc.isValid());
        view->setCurrentIndex(doc);
        const QImage img = grabView(view);
        const QRect r = view->visualRect(doc);
        QVERIFY(QColor(img.pixel(QPoint(10, view->visualRect(findRow(view, QStringLiteral("Imagens"))).center().y()))).lightness() < 90);   // pane is dark
        const QColor sel(img.pixel(QPoint(10, r.center().y())));
        QVERIFY2(sel.lightness() < 120 && sel != QColor(0xcc, 0xe8, 0xff), qPrintable(sel.name()));
        // text pixels are far lighter than the selection fill
        int maxL = 0; for(int y = r.top(); y <= r.bottom(); ++y) for(int x = 55; x < 110; ++x) maxL = qMax(maxL, QColor(img.pixel(x, y)).lightness());
        QVERIFY2(maxL - sel.lightness() > 100, qPrintable(QString::number(maxL)));
        // the status bar is dark too and its glyph/text are legible
        auto* sb = w.findChild<QStatusBar*>();
        const QImage sbImg = sb->grab().toImage().convertToFormat(QImage::Format_RGB32);
        QVERIFY(QColor(sbImg.pixel(sbImg.width() / 2, sbImg.height() / 2)).lightness() < 90);
    }

    // ---- status bar ----
    void statusBarIs24PxWhiteWithNoFreeSpace() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
        auto* sb = w.findChild<QStatusBar*>(); QVERIFY(sb);
        QCOMPARE(sb->height(), kExplorerStatusBarHeight);
        const QImage img = sb->grab().toImage().convertToFormat(QImage::Format_RGB32);
        QCOMPARE(hex(img.pixel(img.width() / 2, 12)), QStringLiteral("#ffffff"));
        QCOMPARE(hex(img.pixel(img.width() / 2, 0)), QStringLiteral("#ffffff"));      // measured: no divider line at the top of the bar
        for(auto* l : sb->findChildren<QLabel*>()) {
            const QString t = l->text();
            QVERIFY2(!t.contains(QStringLiteral("Free space"), Qt::CaseInsensitive) && !t.contains(QStringLiteral("livre"), Qt::CaseInsensitive), qPrintable(t));
        }
    }
    void statusBarShowsTotalThenSelectionWithSize() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
        auto* total = w.findChild<QLabel*>(QStringLiteral("explorerStatusTotal")); QVERIFY(total);
        auto* sel = w.findChild<QLabel*>(QStringLiteral("explorerStatusSelection")); QVERIFY(sel);
        QTRY_COMPARE_WITH_TIMEOUT(total->text(), QStringLiteral("4 itens"), 4000);
        QVERIFY(!sel->isVisible());
        auto* fv = w.currentPage()->folderView();
        QTRY_VERIFY(fv->childView()->model()->rowCount() == 4);
        // select one file: "1 item selecionado  30,0 KB"
        const QModelIndex first = fv->childView()->model()->index(1, 0);   // folders sort first: row 0 = sub, row 1 = a.txt
        fv->childView()->selectionModel()->select(first, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTRY_COMPARE_WITH_TIMEOUT(sel->text(), QStringLiteral("1 item selecionado  30,0 KB"), 4000);
        QTRY_VERIFY(sel->isVisible());
        QCOMPARE(total->text(), QStringLiteral("4 itens"));
        // folder included: no size
        fv->childView()->selectionModel()->select(fv->childView()->model()->index(0, 0), QItemSelectionModel::Select | QItemSelectionModel::Rows);
        QTRY_COMPARE_WITH_TIMEOUT(sel->text(), QStringLiteral("2 itens selecionados"), 4000);
        fv->childView()->selectionModel()->clearSelection();
        QTRY_VERIFY_WITH_TIMEOUT(!sel->isVisible(), 4000);
    }
    // A03/A14 (Windows, 1104x642 crop, bar top y=618): text ink starts x=16, rows 624..632 (bar top + 6..14), divider #f7f7f7 at x=65
    // 11 px after the last ink column of "14 itens" (x=54) and 12 px before the first ink column of the selection text (x=77).
    void statusTextAndDividerSitOnTheMeasuredPixels() {
        QTemporaryDir fx; makeFixture(fx);   // 4 entries + 10 = the "14 itens" of the reference
        for(int i = 0; i < 10; ++i) { QFile f(fx.filePath(QStringLiteral("extra%1.txt").arg(i))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(1024, 'x')); }
        MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
        auto* sel = w.findChild<QLabel*>(QStringLiteral("explorerStatusSelection")); QVERIFY(sel);
        auto* fv = w.currentPage()->folderView();
        QTRY_VERIFY(fv->childView()->model()->rowCount() == 14);
        fv->childView()->selectionModel()->select(fv->childView()->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTRY_VERIFY_WITH_TIMEOUT(sel->isVisible(), 4000); QTest::qWait(100);
        auto* sb = w.findChild<QStatusBar*>(); QVERIFY(sb);
        const int top = sb->mapTo(&w, QPoint(0, 0)).y();
        const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
        const auto dark = [&](int x) { for(int y = top + 2; y < top + 22; ++y) if(QColor(img.pixel(x, y)).lightness() < 160) return true; return false; };
        int first = -1; for(int x = 5; x < 300 && first < 0; ++x) if(dark(x)) first = x;
        QVERIFY2(first >= 15 && first <= 17, qPrintable(QStringLiteral("first ink x=%1").arg(first)));
        int lastTotal = first; for(int x = first; x < 300 && x - lastTotal < 8; ++x) if(dark(x)) lastTotal = x;      // gap > 8 px = end of the first label
        int div = -1; for(int x = lastTotal + 1; x < 300 && div < 0; ++x) if(img.pixel(x, top + 12) == qRgb(0xf7, 0xf7, 0xf7)) div = x;
        QVERIFY2(div >= 0 && div - lastTotal == 11, qPrintable(QStringLiteral("divider x=%1 lastInk=%2").arg(div).arg(lastTotal)));
        int second = -1; for(int x = div + 1; x < 400 && second < 0; ++x) if(dark(x)) second = x;
        QVERIFY2(second - div == 12, qPrintable(QStringLiteral("second ink x=%1 divider=%2").arg(second).arg(div)));
        int rowTop = -1; for(int y = top; y < top + 24 && rowTop < 0; ++y) for(int x = first; x <= lastTotal; ++x) if(QColor(img.pixel(x, y)).lightness() < 160) { rowTop = y; break; }
        QVERIFY2(rowTop - top >= 5 && rowTop - top <= 6, qPrintable(QStringLiteral("ink top at bar+%1").arg(rowTop - top)));
        int d0 = -1, d1 = -1; for(int y = top; y < top + 24; ++y) if(img.pixel(div, y) == qRgb(0xf7, 0xf7, 0xf7)) { if(d0 < 0) d0 = y; d1 = y; }
        QCOMPARE(d1 - d0 + 1, 12);
        QVERIFY2(d0 - top >= 5 && d0 - top <= 6, qPrintable(QStringLiteral("divider top at bar+%1").arg(d0 - top)));   // measured y 623..634 on a bar starting at 618
    }
    // A14-sem-selecao (Windows): the divider after "14 itens" is there even with nothing selected (x=65, 12 px, #f7f7f7);
    // A03 (with a selection): a second one trails the selection text (ink ends x=217, divider x=229).
    void statusDividersFollowEachTextEvenWithoutSelection() {
        QTemporaryDir fx; makeFixture(fx);
        for(int i = 0; i < 10; ++i) { QFile f(fx.filePath(QStringLiteral("extra%1.txt").arg(i))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray(1024, 'x')); }
        MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
        auto* fv = w.currentPage()->folderView();
        QTRY_VERIFY(fv->childView()->model()->rowCount() == 14);
        QTRY_COMPARE_WITH_TIMEOUT(w.findChild<QLabel*>(QStringLiteral("explorerStatusTotal"))->text(), QStringLiteral("14 itens"), 4000);
        QTest::qWait(150);
        auto* sb = w.findChild<QStatusBar*>(); QVERIFY(sb);
        const int top = sb->mapTo(&w, QPoint(0, 0)).y();
        const auto dividers = [&] {
            const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32); QList<int> xs;
            for(int x = 0; x < 400; ++x) { int n = 0; for(int y = top; y < top + 24; ++y) if(img.pixel(x, y) == qRgb(0xf7, 0xf7, 0xf7)) ++n; if(n == 12) xs << x; }
            return xs; };
        QCOMPARE(dividers().size(), 1);                              // no selection: one divider after the total
        QCOMPARE(dividers().first(), 65);
        fv->childView()->selectionModel()->select(fv->childView()->model()->index(1, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        auto* sel = w.findChild<QLabel*>(QStringLiteral("explorerStatusSelection"));
        QTRY_VERIFY_WITH_TIMEOUT(sel->isVisible(), 4000); QTest::qWait(150);
        const QList<int> two = dividers();
        QCOMPARE(two.size(), 2);                                     // selection: divider after the total AND after the selection text
        const QImage img = w.grab().toImage().convertToFormat(QImage::Format_RGB32);
        int lastInk = -1; for(int x = two[0] + 1; x < two[1]; ++x) for(int y = top + 2; y < top + 22; ++y) if(QColor(img.pixel(x, y)).lightness() < 160) { lastInk = x; break; }
        QVERIFY2(two[1] - lastInk >= 11 && two[1] - lastInk <= 12, qPrintable(QStringLiteral("trailing divider %1, last ink %2").arg(two[1]).arg(lastInk)));
    }
    void modeButtonsReflectAndChangeTheViewMode() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); QVERIFY(showAndFocusPane(w, placesView(w)));
        auto* sb = w.findChild<QStatusBar*>();
        auto* details = sb->findChild<QToolButton*>(QStringLiteral("explorerStatusDetails")); QVERIFY(details);
        auto* large = sb->findChild<QToolButton*>(QStringLiteral("explorerStatusLargeIcons")); QVERIFY(large);
        QCOMPARE(details->size(), QSize(kExplorerStatusButtonSize, kExplorerStatusButtonSize));
        QCOMPARE(large->size(), QSize(kExplorerStatusButtonSize, kExplorerStatusButtonSize));
        QVERIFY(!details->toolTip().isEmpty() && !large->toolTip().isEmpty() && details->toolTip() != large->toolTip());
        QVERIFY(large->x() > details->x() && large->x() - details->x() == kExplorerStatusButtonSize);     // adjacent, details first
        QVERIFY2(sb->width() - (large->mapTo(sb, QPoint(0, 0)).x() + large->width()) <= 6, "buttons hug the right edge (measured margin 5)");
        QTest::mouseClick(details, Qt::LeftButton);
        QTRY_VERIFY(details->property("explorerActive").toBool());
        QVERIFY(!large->property("explorerActive").toBool());
        const auto pix = [&](QToolButton* b, int x, int y) { return hex(b->grab().toImage().convertToFormat(QImage::Format_RGB32).pixel(x, y)); };
        // measured (A14): active = #0078d4 1px border, #e5f3fb fill, #555555 glyph (details lines at y 8/11/14/17, x 7..18)
        QCOMPARE(pix(details, 0, 12), QStringLiteral("#0078d4"));
        QCOMPARE(pix(details, 3, 12), QStringLiteral("#e5f3fb"));
        QCOMPARE(pix(details, 10, 8), QStringLiteral("#555555"));
        QCOMPARE(pix(details, 10, 11), QStringLiteral("#555555"));
        QCOMPARE(pix(details, 10, 14), QStringLiteral("#555555"));
        QCOMPARE(pix(details, 10, 17), QStringLiteral("#555555"));
        QCOMPARE(pix(details, 10, 9), QStringLiteral("#e5f3fb"));
        QCOMPARE(pix(large, 3, 12), QStringLiteral("#ffffff"));           // inactive: no fill, no border
        QCOMPARE(pix(large, 0, 12), QStringLiteral("#ffffff"));
        QCOMPARE(pix(large, 6, 9), QStringLiteral("#555555"));            // large-icons glyph: left edge of the frame (x 6, y 6..15)
        QCOMPARE(pix(large, 10, 17), QStringLiteral("#555555"));          // underline at y 17
        QTest::mouseClick(large, Qt::LeftButton);
        QTRY_VERIFY(large->property("explorerActive").toBool());
        QVERIFY(!details->property("explorerActive").toBool());
        QCOMPARE(w.currentPage()->viewMode(), Fm::FolderView::IconMode);
        QCOMPARE(pix(large, 0, 12), QStringLiteral("#0078d4"));
        QCOMPARE(pix(details, 0, 12), QStringLiteral("#ffffff"));
        QTest::mouseClick(details, Qt::LeftButton);
        QTRY_COMPARE(w.currentPage()->viewMode(), Fm::FolderView::DetailedListMode);
    }

    // ---- round 3: health of the engine behind the tree (no double connection, no second tree), scroll, pins, dark ----
    void clickEmitsChdirOnceAndModeRoundTripKeepsASingleTree() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        auto* pane = w.findChild<Fm::SidePane*>();
        int count = 0;
        QObject::connect(pane, &Fm::SidePane::chdirRequested, pane, [&](int, const Fm::FilePath&) { ++count; });
        const auto clickDocs = [&](QTreeView* t) {
            count = 0;
            const QModelIndex doc = findRow(t, QStringLiteral("Documentos")); QVERIFY(doc.isValid());
            QTest::mouseClick(t->viewport(), Qt::LeftButton, {}, QPoint(80, t->visualRect(doc).center().y()));
            QTest::qWait(250);
            QCOMPARE(count, 1);                                  // one click = one request (the hidden libfm view is not wired twice)
        };
        clickDocs(tree);
        // directory-tree mode and back: the places tree is rebuilt exactly once
        pane->setMode(Fm::SidePane::ModeDirTree); QTest::qWait(100);
        QVERIFY2(!explorerNavTree(pane), "the places tree must be hidden in directory-tree mode");
        pane->setMode(Fm::SidePane::ModePlaces); QTest::qWait(150);
        QCOMPARE(pane->findChildren<QTreeView*>(QStringLiteral("explorerNavTree")).size(), 1);
        auto* again = explorerNavTree(pane); QVERIFY(again);
        QVERIFY2(!qobject_cast<QTreeView*>(pane->view())->isVisible(), "libfm PlacesView stays hidden behind the tree");
        w.chdir(fp(fx.path())); QTest::qWait(150);
        clickDocs(again);
        // every node maps back to the libfm model (open/mount/eject/hide run there)
        walk(again->model(), QModelIndex(), [&](const QModelIndex& i) { QVERIFY2(i.data(Qt::UserRole + 102).value<QPersistentModelIndex>().isValid(), qPrintable(i.data().toString())); });
    }
    void paneScrollThumbIsThinWhenIdleAndWidensOnHover() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        w.resize(1104, 300); w.show(); QVERIFY(QTest::qWaitForWindowExposed(&w)); w.activateWindow();
        tree->setFocus(); QTest::qWait(100);
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador")); tree->setExpanded(pc, true);
        auto* sb = tree->verticalScrollBar();
        QTRY_VERIFY(sb->isVisible() && sb->maximum() > 0);
        QCOMPARE(sb->width(), 16);
        QTest::mouseMove(w.currentPage()->folderView()->childView()->viewport(), QPoint(5, 5)); QTest::qWait(80);
        const auto shot = [&] { return sb->grab().toImage().convertToFormat(QImage::Format_RGB32); };
        QImage idle = shot();
        QCOMPARE(hex(idle.pixel(8, 8)), QStringLiteral("#858585"));       // thin thumb (2 px) centred on the 16 px track
        QCOMPARE(hex(idle.pixel(7, 8)), QStringLiteral("#858585"));
        QCOMPARE(hex(idle.pixel(5, 8)), QStringLiteral("#f0f0f0"));
        QCOMPARE(hex(idle.pixel(10, 8)), QStringLiteral("#f0f0f0"));
        QTest::mouseMove(sb, QPoint(8, 8)); QTest::qWait(150);
        QImage hov = shot();
        QCOMPARE(hex(hov.pixel(5, 8)), QStringLiteral("#858585"));        // 6 px thumb while the pointer is over the track
        QCOMPARE(hex(hov.pixel(10, 8)), QStringLiteral("#858585"));
        QCOMPARE(hex(hov.pixel(3, 8)), QStringLiteral("#f0f0f0"));
    }
    void onlyPinnedItemsCarryAPinAndTheChevronStaysOffUntilHover() {
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        const QImage img = grabView(tree);
        const auto pinInk = [&](const QString& name) { const QRect r = tree->visualRect(findRow(tree, name)); int n = 0;
            const int cy = r.bottom() + 1 - kExplorerNavItemHeight / 2;
            for(int y = cy - 8; y <= cy + 8; ++y) for(int x = tree->viewport()->width() - 22; x < tree->viewport()->width(); ++x) if(QColor(img.pixel(x, y)).lightness() < 170) ++n; return n; };
        QVERIFY(pinInk(QStringLiteral("Downloads")) > 4);
        QVERIFY(pinInk(QStringLiteral("Documentos")) > 4);
        QCOMPARE(pinInk(QStringLiteral("Início")), 0);
        QCOMPARE(pinInk(QStringLiteral("Rede")), 0);
        // order: Início, pinned..., divider, Este Computador, Rede
        const QRect pc = tree->visualRect(findRow(tree, QStringLiteral("Este Computador")));
        const QRect dl = tree->visualRect(findRow(tree, QStringLiteral("Downloads")));
        QVERIFY(pc.top() > dl.top());
        QCOMPARE(hex(img.pixel(40, pc.top() + kExplorerNavDividerExtra / 2)), hex(explorerNavTokens(false).divider.rgb()));
    }
    void darkTreeChevronPinAndDividerAreLegible() {
        const QPalette original = QApplication::palette();
        const auto restore = qScopeGuard([&] { QApplication::setPalette(original); });
        QPalette dark;
        dark.setColor(QPalette::Window, QColor(0x20, 0x20, 0x20)); dark.setColor(QPalette::WindowText, QColor(0xf0, 0xf0, 0xf0));
        dark.setColor(QPalette::Base, QColor(0x2b, 0x2b, 0x2b)); dark.setColor(QPalette::Text, QColor(0xf0, 0xf0, 0xf0));
        QApplication::setPalette(dark);
        QTemporaryDir fx; makeFixture(fx);
        MainWindow w(fp(fx.path())); auto* tree = navTree(w); QVERIFY(tree);
        QVERIFY(showAndFocusPane(w, tree));
        QTest::mouseMove(tree->viewport(), QPoint(100, 5)); QTest::qWait(60);
        const QImage img = grabView(tree);
        const QModelIndex pc = findRow(tree, QStringLiteral("Este Computador"));
        const QRect r = tree->visualRect(pc); const int cy = r.bottom() + 1 - kExplorerNavItemHeight / 2;
        int light = 0; for(int y = cy - 8; y <= cy + 8; ++y) for(int x = kExplorerNavChevronX - 8; x <= kExplorerNavChevronX + 8; ++x) if(QColor(img.pixel(x, y)).lightness() > 150) ++light;
        QVERIFY2(light > 5, "chevron must be light ink on the dark pane");
        const QRect dl = tree->visualRect(findRow(tree, QStringLiteral("Downloads"))); int pin = 0;
        for(int y = dl.center().y() - 8; y <= dl.center().y() + 8; ++y) for(int x = tree->viewport()->width() - 22; x < tree->viewport()->width(); ++x) if(QColor(img.pixel(x, y)).lightness() > 120) ++pin;
        QVERIFY2(pin > 4, "pin must be light on the dark pane");
        const QColor div(img.pixel(40, r.top() + kExplorerNavDividerExtra / 2));
        QVERIFY2(div.lightness() > QColor(img.pixel(40, r.top() + 3)).lightness() + 10, qPrintable(div.name()));
        // text of an ordinary row is light, icon is not black
        const QRect dr = tree->visualRect(findRow(tree, QStringLiteral("Imagens"))); int maxText = 0, maxIcon = 0;
        for(int y = dr.top(); y <= dr.bottom(); ++y) { for(int x = 55; x < 110; ++x) maxText = qMax(maxText, QColor(img.pixel(x, y)).lightness()); for(int x = 36; x < 52; ++x) maxIcon = qMax(maxIcon, QColor(img.pixel(x, y)).lightness()); }
        QVERIFY2(maxText > 180 && maxIcon > 120, qPrintable(QStringLiteral("%1 %2").arg(maxText).arg(maxIcon)));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/.local/share")).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("nav-test"));
    const auto folderConfig = (home.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    NavTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_nav.moc"
