// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 26 (user): "a mudança na largura da barra lateral esquerda e nas colunas deve ser persistente". Real offscreen windows, the production
// paths and real mouse events on the splitter handle / the header of the details view; "closing the app" = windows gone, the store dropped from
// memory and Settings re-read from their file. W26W_MUTATE_NOWRITE=1 switches the writing off (the RED mutation: every persistence slot fails).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include "explorerfolderviews.h"
#include "explorercomputerpage.h"
#include "explorerhomepage.h"
#include "explorerhomesource.h"
#include "explorerhomestore.h"
#include "explorertheme.h"
#include "settings.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QHeaderView>
#include <QMenu>
#include <QSplitter>
#include <QTemporaryDir>
#include <QTreeView>
#include <QJsonDocument>
#include <QJsonObject>

using namespace PCManFM;
using namespace Qt::StringLiterals;
using Cols = ExplorerFolderViews::Columns;

namespace {
class FakeHome : public ExplorerHomeSource {
public:
    using ExplorerHomeSource::ExplorerHomeSource;
    ExplorerHomeSnapshot snap;
    ExplorerHomeSnapshot snapshot() const override { return snap; }
    void refresh() override { Q_EMIT changed(); }
    void setActive(bool) override {}
    bool isPinned(const QString&) const override { return false; }
    void setPinned(const QString&, bool) override {}
};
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
}

class WidthsPersistTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_;
    QStringList dirs_;
    ExplorerHomeStore* homeStore_ = nullptr;
    static Fm::FilePath fp(const QString& p) { return p.contains(u"://"_s) ? Fm::FilePath::fromUri(p.toUtf8().constData()) : Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
    static Settings& st() { return static_cast<Application*>(qApp)->settings(); }
    static QString storeFile() { return st().profileDir(st().profileName()) + u"/folder-views.json"_s; }
    static QString settingsFile() { return st().profileDir(st().profileName()) + u"/settings.conf"_s; }
    std::unique_ptr<MainWindow> open(const QString& dir, int width = 1000) {
        std::unique_ptr<MainWindow> w(new MainWindow(fp(dir)));
        w->resize(width, 640);
        w->show();
        QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(200);
        return w;
    }
    // "close the app and start it again": windows gone, memory dropped, everything re-read from the files (what a kill leaves)
    void restart(std::unique_ptr<MainWindow>& w) {
        w.reset();
        QCoreApplication::processEvents();
        ExplorerFolderViews::instance()->reload();
        st().load(st().profileName());
    }
    static QSplitter* splitterOf(MainWindow& w) { return w.findChild<QSplitter*>(u"splitter"_s); }
    static int paneWidth(MainWindow& w) { return splitterOf(w)->widget(0)->width(); }
    static QTreeView* treeOf(MainWindow& w) { return qobject_cast<QTreeView*>(w.currentPage()->folderView()->childView()); }
    // real mouse events (press, steps, release) delivered to the widget the user would hit
    static void drag(QWidget* target, QPoint from, QPoint to, int steps = 6) {
        const QPoint origin = target->mapToGlobal(QPoint(0, 0));   // fixed up front: the target itself moves while it is dragged (a splitter handle)
        const auto ev = [&](QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons bs) {
            QMouseEvent e(t, QPointF(p), QPointF(origin + p), b, bs, Qt::NoModifier);
            QApplication::sendEvent(target, &e);
        };
        ev(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        for(int i = 1; i <= steps; ++i) { ev(QEvent::MouseMove, from + (to - from) * i / steps, Qt::NoButton, Qt::LeftButton); QCoreApplication::processEvents(); }
        ev(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    }
    static void dragHandle(MainWindow& w, int dx) {
        QWidget* h = splitterOf(w)->handle(1);
        const QPoint c(h->width() / 2, h->height() / 2);
        drag(h, c, c + QPoint(dx, 0));
    }
    static int storedNavWidth() { return QSettings(settingsFile(), QSettings::IniFormat).value(u"Window/NavPaneWidth"_s, 0).toInt(); }
    static void details(MainWindow& w) { QVERIFY(explorerApplyViewMode(w.currentPage(), "details")); QTest::qWait(250); }
    static QPoint dividerOf(QHeaderView* h, int logical) { return QPoint(h->sectionViewportPosition(logical) + h->sectionSize(logical) - 1, h->height() / 2); }
    static void dragDivider(QTreeView* t, int logical, int dx) { QWidget* vp = t->header()->viewport(); const QPoint p = dividerOf(t->header(), logical); drag(vp, p, p + QPoint(dx, 0)); }
    static int sz(MainWindow& w, int logical) { return treeOf(w)->header()->sectionSize(logical); }
    void goTo(MainWindow& w, int i) { w.currentPage()->chdir(fp(dirs_.at(i))); QTest::qWait(350); }
    // the header menu of the details view, driven through its real path: pick the row of `logical`'s title
    static void toggleColumnInMenu(MainWindow& w, int logical) {
        QTreeView* t = treeOf(w);
        const QString title = t->model()->headerData(logical, Qt::Horizontal, Qt::DisplayRole).toString();
        QTimer::singleShot(150, qApp, [title] {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!menu) return;
            for(QAction* a : menu->actions()) if(a->text() == title) { a->trigger(); break; }
            menu->close();
        });
        Q_EMIT t->header()->customContextMenuRequested(QPoint(5, 5));   // blocks in the menu's exec() until the timer closed it
        QTest::qWait(250);
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        for(const char* n : {"A", "B", "C", "D"}) {
            QDir(fixture_.path()).mkdir(QString::fromLatin1(n));
            dirs_ << fixture_.filePath(QString::fromLatin1(n));
            for(const char* f : {"b.txt", "a.txt", "c.png", "a-rather-long-file-name-for-fitting.txt"}) { QFile x(dirs_.last() + u'/' + QString::fromLatin1(f)); x.open(QIODevice::WriteOnly); x.write("x"); }
        }
        homeStore_ = new ExplorerHomeStore(fixture_.filePath(u"home.conf"_s), this);
        ExplorerHomeStore::setInstance(homeStore_);
        explorerSetHomeSourceFactory([](QObject* parent) {
            auto* h = new FakeHome(parent);
            for(int i = 0; i < 12; ++i) {
                ExplorerHomeFile f;
                f.name = u"recent-file-%1.txt"_s.arg(i); f.uri = u"file:///fx/"_s + f.name; f.location = u"user/some/folder"_s; f.mime = u"text/plain"_s;
                f.accessed = QDateTime(QDate(2026, 11, 26), QTime(11, 57), QTimeZone::UTC).addSecs(-i * 60); f.size = 10;
                h->snap.recent << f;
            }
            return static_cast<ExplorerHomeSource*>(h);
        });
        explorerSetComputerSourceFactory([](QObject* parent) {
            auto* c = new FakeComputer(parent);
            for(const char* n : {"c", "d"}) {
                ExplorerDriveEntry e; e.id = QString::fromLatin1(n); e.name = u"Windows (%1:)"_s.arg(QString::fromLatin1(n).toUpper()); e.kind = ExplorerDriveEntry::Fixed; e.mounted = true;
                e.uri = u"file:///tmp/fx/"_s + e.id; e.total = 64LL << 30; e.free = 10LL << 30; e.fsType = u"NTFS"_s;
                c->list << e;
            }
            return static_cast<ExplorerComputerSource*>(c);
        });
        if(qEnvironmentVariableIntValue("W26W_MUTATE_NOWRITE")) { ExplorerFolderViews::setWritingEnabled(false); MainWindow::setNavWidthPersistenceEnabled(false); }
    }
    void init() {
        ExplorerFolderViews::instance()->clear();
        QFile::remove(storeFile() + u".bak"_s);
        st().setRememberFolderViews(true);
        st().setExplorerViewModeDefault({});
        st().setNavPaneWidth(0);
        st().setCustomColumnWidths(Settings::defaultColumnWidths());   // the previous slot's resizes also went to Settings (libfm's own global list)
        st().setHiddenColumns({});
        st().setViewMode(Fm::FolderView::DetailedListMode);
        st().save();
    }

    // ---- the navigation pane --------------------------------------------------------------------------------------------------------------
    void dragTheDividerAndTheWidthComesBackAfterARestart() {
        auto w = open(dirs_.at(0));
        const int before = paneWidth(*w);
        QCOMPARE(before, 158);   // Windows' default, nothing chosen yet
        dragHandle(*w, +70);
        const int after = paneWidth(*w);
        QVERIFY2(qAbs(after - (before + 70)) <= 3, qPrintable(u"%1 -> %2"_s.arg(before).arg(after)));   // the 1 px line sits 2 px inside its 5 px hit area
        QTRY_COMPARE_WITH_TIMEOUT(storedNavWidth(), after, 1500);   // written by itself (no close), the app may be killed
        restart(w);
        w = open(dirs_.at(0));
        QVERIFY2(qAbs(paneWidth(*w) - after) <= 1, qPrintable(u"restored %1, saved %2"_s.arg(paneWidth(*w)).arg(after)));
    }
    // Guard (user report "cannot resize the left bar"): the MAIN window's divider is a 1 px line with a 5 px catch area; the pointer is delivered by the
    // platform window to whatever is under it (QTest's widget overloads would hand the event to the widget they are given), at both edges of the area.
    void theMainDividerCatchesTheRealPointerAcrossItsWholeFiveByFiveArea() {
        auto w = open(dirs_.at(0));
        if(w->devicePixelRatioF() != 1.0) QSKIP("real pointer events are asserted at DPR 1 (the offscreen screen of the scaled runs is 800x600 device px)");
        QWidget* h = splitterOf(*w)->handle(1);
        QVERIFY(h->width() >= 5);
        QCOMPARE(h->cursor().shape(), Qt::SplitHCursor);
        QWindow* win = w->windowHandle();
        QVERIFY(win);
        for(int px : {0, h->width() / 2, h->width() - 1}) {
            const int before = paneWidth(*w);
            const QPoint from = h->mapTo(w.get(), QPoint(px, h->height() / 2));
            QCOMPARE(QApplication::widgetAt(w->mapToGlobal(from)), h);
            QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, from);
            for(int i = 1; i <= 6; ++i) { QTest::mouseMove(win, from + QPoint(10 * i, 0)); QCoreApplication::processEvents(); }
            QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, from + QPoint(60, 0));
            QCoreApplication::processEvents();
            QVERIFY2(qAbs(paneWidth(*w) - (before + 60)) <= 3, qPrintable(u"px %1: %2 -> %3"_s.arg(px).arg(before).arg(paneWidth(*w))));
            QTRY_COMPARE_WITH_TIMEOUT(storedNavWidth(), paneWidth(*w), 1500);
        }
    }
    void aDragThatEndsRightBeforeClosingIsFlushedByTheClose() {
        auto w = open(dirs_.at(0));
        dragHandle(*w, -40);
        const int after = paneWidth(*w);
        w->close();   // < 300 ms after the release
        QCOMPARE(storedNavWidth(), after);
        restart(w);
        w = open(dirs_.at(0));
        QVERIFY(qAbs(paneWidth(*w) - after) <= 1);
    }
    void limitsAreAHundredPixelsAndHalfTheWindow() {
        auto w = open(dirs_.at(0), 1000);
        dragHandle(*w, -600);
        QCOMPARE(paneWidth(*w), MainWindow::navPaneMinWidth());
        dragHandle(*w, +1500);
        QVERIFY2(paneWidth(*w) <= MainWindow::navPaneMaxWidth(w->width()), qPrintable(QString::number(paneWidth(*w))));
        QVERIFY(paneWidth(*w) >= MainWindow::navPaneMaxWidth(w->width()) - 2);
        // a saved width that does not fit is brought inside, never trusted (hand-edited file, other screen)
        st().setNavPaneWidth(5000); st().save(); restart(w);
        w = open(dirs_.at(0), 1000);
        QVERIFY(paneWidth(*w) <= MainWindow::navPaneMaxWidth(w->width()));
    }
    void aWindowResizeKeepsThePaneWidthAndHidingAndShowingBringsItBack() {
        auto w = open(dirs_.at(0));
        dragHandle(*w, +50);
        const int chosen = paneWidth(*w);
        w->resize(1400, 700);
        QTest::qWait(200);
        QVERIFY2(qAbs(paneWidth(*w) - chosen) <= 1, "a window resize must keep the pane's width");
        QTRY_COMPARE_WITH_TIMEOUT(storedNavWidth(), chosen, 1500);   // and a resize is not a choice: nothing else was written
        auto* act = w->findChild<QAction*>(u"actionSidePane"_s);
        QVERIFY(act);
        act->trigger(); QTest::qWait(100);
        QVERIFY(splitterOf(*w)->widget(0)->isHidden());
        act->trigger(); QTest::qWait(150);
        QVERIFY2(qAbs(paneWidth(*w) - chosen) <= 1, qPrintable(u"%1 vs %2"_s.arg(paneWidth(*w)).arg(chosen)));
    }
    void theLastChangeOfAnyWindowWins() {
        auto a = open(dirs_.at(0));
        auto b = open(dirs_.at(1));
        dragHandle(*a, +30);
        const int fromA = paneWidth(*a);
        dragHandle(*b, +90);
        const int fromB = paneWidth(*b);
        QVERIFY(fromA != fromB);
        QTRY_COMPARE_WITH_TIMEOUT(storedNavWidth(), fromB, 1500);
        auto c = open(dirs_.at(2));
        QVERIFY(qAbs(paneWidth(*c) - fromB) <= 1);
    }
    void aCorruptSavedWidthFallsBackToTheDefault() {
        st().setNavPaneWidth(0); st().save();
        { QSettings ini(settingsFile(), QSettings::IniFormat); ini.setValue(u"Window/NavPaneWidth"_s, -7); ini.sync(); }
        st().load(st().profileName());
        QCOMPARE(st().navPaneWidth(), 0);
        auto w = open(dirs_.at(0));
        QCOMPARE(paneWidth(*w), 158);
    }

    // ---- the columns of the details view -----------------------------------------------------------------------------------------------------
    void widthsComeBackPerFolderAndTheLastChangeIsTheDefaultOfTheOthers() {
        auto w = open(dirs_.at(0));
        details(*w);
        const int c = Fm::FolderModel::ColumnFileSize;
        dragDivider(treeOf(*w), c, +45);
        const int sizeA = sz(*w, c);
        QTest::qWait(400);
        goTo(*w, 1);
        details(*w);
        QCOMPARE(sz(*w, c), sizeA);   // no folder choice yet: the default is the last choice anywhere
        dragDivider(treeOf(*w), c, -30);
        const int sizeB = sz(*w, c);
        QVERIFY(sizeA != sizeB);
        QTest::qWait(400);
        restart(w);
        w = open(dirs_.at(0));
        QVERIFY2(qAbs(sz(*w, c) - sizeA) <= 1, qPrintable(u"A: %1 vs %2"_s.arg(sz(*w, c)).arg(sizeA)));
        goTo(*w, 1);
        QVERIFY2(qAbs(sz(*w, c) - sizeB) <= 1, qPrintable(u"B: %1 vs %2"_s.arg(sz(*w, c)).arg(sizeB)));
        goTo(*w, 0);
        QVERIFY2(qAbs(sz(*w, c) - sizeA) <= 1, "back in A: its own width, not B's");
        goTo(*w, 3);   // never visited: the last choice (B's)
        QVERIFY2(qAbs(sz(*w, c) - sizeB) <= 1, qPrintable(u"D: %1 vs %2"_s.arg(sz(*w, c)).arg(sizeB)));
    }
    void rememberingOffKeepsOnlyTheDefault() {
        st().setRememberFolderViews(false);
        auto w = open(dirs_.at(0));
        details(*w);
        dragDivider(treeOf(*w), Fm::FolderModel::ColumnFileSize, +33);
        const int sizeA = sz(*w, Fm::FolderModel::ColumnFileSize);
        QTest::qWait(400);
        QVERIFY(!ExplorerFolderViews::instance()->columnsFor(dirs_.at(0)));
        QVERIFY(ExplorerFolderViews::instance()->defaultColumns(u"details"_s).widths.contains(Fm::FolderModel::ColumnFileSize));
        restart(w);
        w = open(dirs_.at(2));
        QVERIFY(qAbs(sz(*w, Fm::FolderModel::ColumnFileSize) - sizeA) <= 1);
    }
    void theDividerSurvivesAKillTooNotJustAClose() {
        auto w = open(dirs_.at(0));
        details(*w);
        dragDivider(treeOf(*w), Fm::FolderModel::ColumnFileType, +25);
        const int want = sz(*w, Fm::FolderModel::ColumnFileType);
        // the app is killed ~400 ms after the release: the file already holds it, with no close and no aboutToQuit
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        QFile f(storeFile()); QVERIFY(f.open(QIODevice::ReadOnly));
        const auto root = QJsonDocument::fromJson(f.readAll()).object();
        QCOMPARE(root.value(u"version"_s).toInt(), 2);
        const int onDisk = root.value(u"folders"_s).toObject().value(dirs_.at(0)).toObject().value(u"cw"_s).toObject().value(QString::number(Fm::FolderModel::ColumnFileType)).toInt();
        QCOMPARE(onDisk, want);
        QVERIFY(!(QFileInfo(storeFile()).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::WriteGroup | QFileDevice::WriteOther)));
    }
    void anAutoFitByDoubleClickPersistsToo() {
        auto w = open(dirs_.at(0));
        details(*w);
        QTreeView* t = treeOf(*w);
        const int c = Fm::FolderModel::ColumnFileName;
        dragDivider(t, c, +200);   // far wider than the longest name
        const int wide = sz(*w, c);
        QTest::qWait(300);
        QWidget* vp = t->header()->viewport();
        QTest::mouseDClick(vp, Qt::LeftButton, {}, dividerOf(t->header(), c));
        QTest::qWait(500);
        const int fitted = sz(*w, c);
        QVERIFY2(fitted < wide, qPrintable(u"double click did not fit: %1 -> %2"_s.arg(wide).arg(fitted)));
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        restart(w);
        w = open(dirs_.at(0));
        QVERIFY2(qAbs(sz(*w, c) - fitted) <= 1, qPrintable(u"%1 vs %2"_s.arg(sz(*w, c)).arg(fitted)));
    }
    void aMovedColumnKeepsItsWidthAndItsPlace() {
        auto w = open(dirs_.at(0));
        details(*w);
        QTreeView* t = treeOf(*w);
        QHeaderView* h = t->header();
        const int type = Fm::FolderModel::ColumnFileType, date = Fm::FolderModel::ColumnFileMTime;
        QCOMPARE(h->visualIndex(date), 1);
        QCOMPARE(h->visualIndex(type), 2);
        dragDivider(t, type, +30);
        const int typeW = sz(*w, type), dateW = sz(*w, date);
        // drag the Tipo header over the Data header (a real header drag)
        const QPoint from(h->sectionViewportPosition(type) + typeW / 2, h->height() / 2);
        const QPoint to(h->sectionViewportPosition(date) + dateW / 4, h->height() / 2);
        drag(h->viewport(), from, to, 10);
        QTest::qWait(400);
        QCOMPARE(h->visualIndex(type), 1);
        QCOMPARE(h->visualIndex(date), 2);
        QVERIFY2(qAbs(sz(*w, type) - typeW) <= 1 && qAbs(sz(*w, date) - dateW) <= 1, "the widths must travel with their columns");
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        restart(w);
        w = open(dirs_.at(0));
        h = treeOf(*w)->header();
        QCOMPARE(h->visualIndex(type), 1);
        QCOMPARE(h->visualIndex(date), 2);
        QCOMPARE(h->visualIndex(Fm::FolderModel::ColumnFileName), 0);
        QVERIFY(qAbs(sz(*w, type) - typeW) <= 1 && qAbs(sz(*w, date) - dateW) <= 1);
        // another folder has its own order (the default order of the last change is the one it takes, B was never moved to anything else)
        goTo(*w, 1);
        details(*w);
        QCOMPARE(treeOf(*w)->header()->visualIndex(Fm::FolderModel::ColumnFileName), 0);
    }
    void aHiddenColumnStaysHiddenAndTheRightOneIsHidden() {
        auto w = open(dirs_.at(0));
        details(*w);
        QHeaderView* h = treeOf(*w)->header();
        const int type = Fm::FolderModel::ColumnFileType;
        QVERIFY(!h->isSectionHidden(type));
        toggleColumnInMenu(*w, type);
        QVERIFY2(h->isSectionHidden(type), "Tipo was asked to hide");
        for(int other : {int(Fm::FolderModel::ColumnFileName), int(Fm::FolderModel::ColumnFileMTime), int(Fm::FolderModel::ColumnFileSize)})
            QVERIFY2(!h->isSectionHidden(other), qPrintable(u"column %1 hidden by mistake"_s.arg(other)));
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        restart(w);
        w = open(dirs_.at(0));
        h = treeOf(*w)->header();
        QVERIFY(h->isSectionHidden(type));
        QVERIFY(!h->isSectionHidden(Fm::FolderModel::ColumnFileMTime));
        toggleColumnInMenu(*w, type);   // shown again
        QVERIFY(!h->isSectionHidden(type));
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        restart(w);
        w = open(dirs_.at(0));
        QVERIFY(!treeOf(*w)->header()->isSectionHidden(type));
    }
    void aCorruptOrFutureFileIsIgnoredAndKeptAsBackup() {
        const QString f = storeFile();
        const QByteArray future = R"({"version":9,"folders":{"/x":{"mode":"xl"}},"mystery":[1,2,3]})";
        for(const QByteArray& junk : {future, QByteArray("{not json at all"), QByteArray(), QByteArray("[1,2]"), QByteArray(R"({"version":2,"folders":{"/y":{"cw":{"2":"wide","x":3},"co":"no","ch":[1,"a"]}}})")}) {
            QFile::remove(f + u".bak"_s);
            { QFile o(f); QVERIFY(o.open(QIODevice::WriteOnly | QIODevice::Truncate)); o.write(junk); }
            ExplorerFolderViews::instance()->reload();
            auto w = open(dirs_.at(0));   // no crash, defaults
            QVERIFY(w->currentPage());
            details(*w);
            dragDivider(treeOf(*w), Fm::FolderModel::ColumnFileSize, +10);
            QTest::qWait(450);
            w.reset();
            if(junk == future) {   // the later release's file is not destroyed
                QFile b(f + u".bak"_s); QVERIFY(b.open(QIODevice::ReadOnly)); QCOMPARE(b.readAll(), junk);
            }
            QFile n(f); QVERIFY(n.open(QIODevice::ReadOnly));
            QCOMPARE(QJsonDocument::fromJson(n.readAll()).object().value(u"version"_s).toInt(), 2);   // and ours is valid again
        }
    }
    void aVersionOneFileKeepsItsModesAndSorts() {
        const QString f = storeFile();
        { QFile o(f); QVERIFY(o.open(QIODevice::WriteOnly | QIODevice::Truncate));
          o.write(QJsonDocument(QJsonObject{{u"version"_s, 1}, {u"folders"_s, QJsonObject{{dirs_.at(2), QJsonObject{{u"mode"_s, u"xl"_s}, {u"col"_s, 3}, {u"ord"_s, 1}, {u"t"_s, 1.0e12}}}}}}).toJson()); }
        ExplorerFolderViews::instance()->reload();
        const auto e = ExplorerFolderViews::instance()->lookup(dirs_.at(2));
        QVERIFY(e);
        QCOMPARE(e->mode, QByteArray("xl"));
        QCOMPARE(e->sortColumn, 3);
        QVERIFY(e->columns.isEmpty());
    }
    void redefinirPastasForgetsTheColumnsToo() {
        auto w = open(dirs_.at(0));
        details(*w);
        const int c = Fm::FolderModel::ColumnFileSize;
        const int original = sz(*w, c);
        dragDivider(treeOf(*w), c, +50);
        QVERIFY(sz(*w, c) != original);
        QTest::qWait(400);
        QVERIFY(ExplorerFolderViews::instance()->columnsFor(dirs_.at(0)));
        ExplorerFolderViews::instance()->clear();   // what Opções de Pasta > Redefinir Pastas calls
        QVERIFY(!ExplorerFolderViews::instance()->columnsFor(dirs_.at(0)));
        QVERIFY(ExplorerFolderViews::instance()->defaultColumns(u"details"_s).isEmpty());
        QFile f(storeFile()); QVERIFY(f.open(QIODevice::ReadOnly));
        const auto root = QJsonDocument::fromJson(f.readAll()).object();
        QVERIFY(root.value(u"folders"_s).toObject().isEmpty());
        QVERIFY(!root.contains(u"defaults"_s));
    }

    void redefinirPastasPutsTheOpenViewBackToTheFactoryWidths() {
        auto w = open(dirs_.at(0));
        details(*w);
        const int c = Fm::FolderModel::ColumnFileSize;
        const int factory = sz(*w, c);
        dragDivider(treeOf(*w), c, +60);
        QVERIFY(sz(*w, c) > factory + 50);
        QTest::qWait(400);
        // what Opções de Pasta > Redefinir Pastas does (explorerfolderoptions.cpp apply())
        ExplorerFolderViews::instance()->clear();
        st().setCustomColumnWidths(Settings::defaultColumnWidths());
        st().setHiddenColumns({});
        w->applyExplorerFolderDefaults(st(), false, true);
        QTest::qWait(300);
        QCOMPARE(sz(*w, c), factory);
        QVERIFY(!ExplorerFolderViews::instance()->columnsFor(dirs_.at(0)));
    }

    // Evidence (W26W_SHOTS=<dir>): the window grabbed before the restart and after it, light and dark; the two pictures must be the same.
    void capturesBeforeAndAfterARestart() {
        const QString dir = qEnvironmentVariable("W26W_SHOTS");
        if(dir.isEmpty()) QSKIP("W26W_SHOTS not set");
        QDir().mkpath(dir);
        const QString tag = QString::number(qApp->devicePixelRatio()) + u"x"_s;
        for(const bool dark : {false, true}) {
            ExplorerTheme::apply(dark ? ThemePreference::Dark : ThemePreference::Light);
            ExplorerFolderViews::instance()->clear(); st().setNavPaneWidth(0); st().setRememberFolderViews(true); st().save();
            auto w = open(dirs_.at(0));
            details(*w);
            dragHandle(*w, +70);
            dragDivider(treeOf(*w), Fm::FolderModel::ColumnFileSize, +45);
            dragDivider(treeOf(*w), Fm::FolderModel::ColumnFileName, -40);
            QTest::qWait(500);
            QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
            const QString name = (dark ? u"dark-"_s : u"light-"_s) + tag;
            const QImage before = w->grab().toImage();
            QVERIFY(before.save(dir + u"/"_s + name + u"-before.png"_s));
            restart(w);
            w = open(dirs_.at(0));
            QTest::qWait(400);
            const QImage after = w->grab().toImage();
            QVERIFY(after.save(dir + u"/"_s + name + u"-after.png"_s));
            QCOMPARE(after.size(), before.size());
            qint64 diff = 0;
            for(int y = 0; y < before.height(); ++y) for(int x = 0; x < before.width(); ++x) if(before.pixel(x, y) != after.pixel(x, y)) ++diff;
            qInfo() << name << "pixels that differ before/after the restart:" << diff << "of" << before.width() * before.height();
            QCOMPARE(diff, qint64(0));
        }
        ExplorerTheme::apply(ThemePreference::System);
    }

    // ---- Início (Recentes) and Este Computador (Detalhes) draw their own columns ----------------------------------------------------------------
    void theRecentesColumnsAreResizableAndPersist() {
        auto w = open(u"home:///"_s, 1500);
        TabPage* tab = w->currentPage();
        QTRY_VERIFY(tab->isHomePage());
        ExplorerHomePage* page = tab->homePage();
        QTRY_VERIFY(page->dividerAtForTest(QPoint(page->dateColumnX() - 8, page->columnHeaderRect().center().y())) == 0);
        const QMap<int, int> before = page->columnWidths();
        QWidget* vp = page->viewport();
        const QPoint d0(page->dateColumnX() - 8, page->columnHeaderRect().center().y());
        drag(vp, d0, d0 + QPoint(70, 0));
        const QMap<int, int> after = page->columnWidths();
        QVERIFY2(qAbs(after.value(0) - (before.value(0) + 70)) <= 1, qPrintable(u"%1 -> %2"_s.arg(before.value(0)).arg(after.value(0))));
        QCOMPARE(after.value(1), before.value(1));
        const QPoint d1(page->dateColumnX() + after.value(1) - 8, page->columnHeaderRect().center().y());
        drag(vp, d1, d1 + QPoint(-40, 0));
        const QMap<int, int> twice = page->columnWidths();
        QVERIFY2(qAbs(twice.value(1) - (after.value(1) - 40)) <= 1, qPrintable(u"%1 -> %2"_s.arg(after.value(1)).arg(twice.value(1))));
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        restart(w);
        w = open(u"home:///"_s, 1500);
        QTRY_VERIFY(w->currentPage()->isHomePage());
        const QMap<int, int> back = w->currentPage()->homePage()->columnWidths();
        QVERIFY2(qAbs(back.value(0) - twice.value(0)) <= 1 && qAbs(back.value(1) - twice.value(1)) <= 1, qPrintable(u"%1/%2 vs %3/%4"_s.arg(back.value(0)).arg(back.value(1)).arg(twice.value(0)).arg(twice.value(1))));
        // double click on the divider fits the column to its content; that persists too
        ExplorerHomePage* again = w->currentPage()->homePage();
        const QPoint e0(again->dateColumnX() - 8, again->columnHeaderRect().center().y());
        QTest::mouseDClick(again->viewport(), Qt::LeftButton, {}, e0);
        const int fitted = again->columnWidths().value(0);
        QVERIFY2(fitted != back.value(0), "the double click changed nothing");
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        restart(w);
        w = open(u"home:///"_s, 1500);
        QTRY_VERIFY(w->currentPage()->isHomePage());
        QVERIFY(qAbs(w->currentPage()->homePage()->columnWidths().value(0) - fitted) <= 1);
    }
    void theComputerDetailsColumnsAreResizableAndPersist() {
        auto w = open(u"computer:///"_s);
        TabPage* tab = w->currentPage();
        QTRY_VERIFY(tab->isComputerPage());
        ExplorerComputerPage* page = tab->computerPage();
        QVERIFY(page->setModeId("details"));
        QTest::qWait(150);
        const QMap<int, int> before = page->columnWidths();
        QCOMPARE(before.value(1), 200);
        const QPoint d(14 + before.value(0) + before.value(1) - 0, 10);   // the right edge of Tipo
        drag(page->viewport(), d, d + QPoint(55, 0));
        const QMap<int, int> after = page->columnWidths();
        QVERIFY2(qAbs(after.value(1) - (before.value(1) + 55)) <= 1, qPrintable(u"%1 -> %2"_s.arg(before.value(1)).arg(after.value(1))));
        QCOMPARE(after.value(0), before.value(0));
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        restart(w);
        w = open(u"computer:///"_s);
        QTRY_VERIFY(w->currentPage()->isComputerPage());
        QVERIFY(w->currentPage()->computerPage()->setModeId("details"));
        QVERIFY(qAbs(w->currentPage()->computerPage()->columnWidths().value(1) - after.value(1)) <= 1);
        // the double click on a divider fits the column
        ExplorerComputerPage* again = w->currentPage()->computerPage();
        const QPoint e(14 + again->columnWidths().value(0), 10);
        QTest::mouseDClick(again->viewport(), Qt::LeftButton, {}, e);
        QVERIFY(again->columnWidths().value(0) != 145);
        const int fitted = again->columnWidths().value(0);
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerFolderViews::instance()->hasPendingWrite(), 1500);
        restart(w);
        w = open(u"computer:///"_s);
        QTRY_VERIFY(w->currentPage()->isComputerPage());
        QVERIFY(qAbs(w->currentPage()->computerPage()->columnWidths().value(0) - fitted) <= 1);
    }

    // ---- the store itself --------------------------------------------------------------------------------------------------------------------
    void theStoreClampsCapsAndDropsTheOldest() {
        const QString file = fixture_.filePath(u"cap.json"_s);
        {
            ExplorerFolderViews s(file);
            Cols c; c.widths.insert(0, 5); c.widths.insert(1, 99999); c.widths.insert(70, 100); c.widths.insert(-3, 100); c.order = {0, 0, 1, 99}; c.hidden = {2, 2, 500};
            QVERIFY(s.rememberColumns(u"/a"_s, c));
            const Cols got = *s.columnsFor(u"/a"_s);
            QCOMPARE(got.widths.value(0), ExplorerFolderViews::kMinColumnWidth);
            QCOMPARE(got.widths.value(1), ExplorerFolderViews::kMaxColumnWidth);
            QVERIFY(!got.widths.contains(70) && !got.widths.contains(-3));
            QCOMPARE(got.order, (QList<int>{0, 1}));
            QCOMPARE(got.hidden, (QList<int>{2}));
            s.flush();
        }
        ExplorerFolderViews s(file);
        for(int i = 0; i < ExplorerFolderViews::kMaxEntries + 300; ++i) {
            Cols c; c.widths.insert(0, 100 + (i % 50));
            s.rememberColumns(u"/many/%1"_s.arg(i), c);
        }
        QVERIFY2(s.size() <= ExplorerFolderViews::kMaxEntries, qPrintable(QString::number(s.size())));
        QVERIFY(s.columnsFor(u"/many/%1"_s.arg(ExplorerFolderViews::kMaxEntries + 299)));   // the newest stay
        QVERIFY(!s.columnsFor(u"/many/0"_s));                                                 // the oldest went
        s.flush();
        ExplorerFolderViews again(file);
        QVERIFY(again.size() <= ExplorerFolderViews::kMaxEntries);
        QVERIFY(again.columnsFor(u"/many/%1"_s.arg(ExplorerFolderViews::kMaxEntries + 299)));
    }
    void theStoreDebouncesColumnsButWritesChoicesAtOnce() {
        const QString file = fixture_.filePath(u"debounce.json"_s);
        QFile::remove(file);
        ExplorerFolderViews s(file);
        Cols c; c.widths.insert(0, 200);
        QVERIFY(s.rememberColumns(u"/d"_s, c));
        QVERIFY(s.hasPendingWrite());
        QVERIFY(!QFileInfo::exists(file));            // 300 ms debounce: a drag is not a hundred disk writes
        c.widths.insert(0, 210); s.rememberColumns(u"/d"_s, c);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(file), 1500);
        QVERIFY(!s.hasPendingWrite());
        QVERIFY(s.remember(u"/e"_s, "xl"));            // a mode choice is on disk at once
        QVERIFY(!s.hasPendingWrite());
        c.widths.insert(0, 230); s.rememberColumns(u"/d"_s, c);
        s.flush();                                      // aboutToQuit / close
        ExplorerFolderViews again(file);
        QCOMPARE(again.columnsFor(u"/d"_s)->widths.value(0), 230);
        QCOMPARE(again.lookup(u"/e"_s)->mode, QByteArray("xl"));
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
    app.settings().load(u"widths-persist-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    WidthsPersistTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_widthspersist.moc"
