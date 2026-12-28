// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// p21: the filter of the column titles (docs/fidelity/column-filter.md). Real windows; the pointer and the keys go through the platform window.
// What matters most: an item the filter hides is never selected and no action (Delete, Cut, drag) reaches it.
// The Recycle Bin slot runs inside tests/nav/run-trashlive.sh (a private bin): tst_columnfilter theRecycleBin
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercolumnfilter.h"
#include "explorercomputerpage.h"
#include "explorercontent.h"
#include "explorerpopupwindow.h"
#include "explorerresetdefaults.h"
#include "preferencesdialog.h"
#include "explorerscroll.h"
#include "explorerfdparts.h"
#include "explorerfolderviews.h"
#include "explorermessagebox.h"
#include "explorersearchmodel.h"
#include "explorertheme.h"
#include "settings.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/foldermodel.h>
#include <QTranslator>
#include <QtTest>
#include <QBackingStore>
#include <qpa/qplatformbackingstore.h>
#include <QAbstractButton>
#include <QMessageBox>
#include <QPushButton>
#include <QClipboard>
#include <QCheckBox>
#include <QCursor>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QScopeGuard>
#include <QScrollBar>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTreeView>
#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
// This PC with made-up drives: the volumes of the machine are never read.
class FakeComputer : public ExplorerComputerSource {
public:
    using ExplorerComputerSource::ExplorerComputerSource;
    QList<ExplorerDriveEntry> list;
    QStringList ejected_;
    QList<ExplorerDriveEntry> entries() const override { return list; }
    void refresh() override { Q_EMIT changed(); }
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QString()); }
    void eject(const QString& id) override { ejected_ << id; }
    void setActive(bool) override {}
};
}

class ColumnFilterTest : public QObject {
    Q_OBJECT
    std::unique_ptr<QTemporaryDir> fixture_;
    using WinPtr = std::unique_ptr<MainWindow>;
    static constexpr int kName = Fm::FolderModel::ColumnFileName, kSize = Fm::FolderModel::ColumnFileSize,
                         kType = Fm::FolderModel::ColumnFileType, kDate = Fm::FolderModel::ColumnFileMTime;

    static Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
    QString dir() const { return fixture_->filePath(u"files"_s); }
    QString other() const { return fixture_->filePath(u"other"_s); }

    static void write(const QString& path, qint64 bytes, const QDateTime& when = QDateTime()) {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        QVERIFY(f.resize(bytes));
        if(when.isValid()) { f.flush(); QVERIFY(f.setFileTime(when, QFileDevice::FileModificationTime)); }
    }
    static QTreeView* treeOf(TabPage* page) { return qobject_cast<QTreeView*>(page->folderView()->childView()); }
    static QTreeView* treeOf(MainWindow& w) { return treeOf(w.currentPage()); }
    static ExplorerFolderProxy* proxyOf(QTreeView* tree) { return qobject_cast<ExplorerFolderProxy*>(tree->model()); }
    static ExplorerColumnFilterHeader* filterOf(QTreeView* tree) { return ExplorerColumnFilterHeader::of(tree->header()); }
    static ExplorerColumnFilterPopup* popupOf(QTreeView* tree) {
        auto* p = filterOf(tree) ? filterOf(tree)->popup() : nullptr;
        return p && p->isVisible() ? p : nullptr;
    }

    static QStringList shown(QTreeView* tree) {
        QStringList names;
        for(int r = 0; r < tree->model()->rowCount(); ++r) names << tree->model()->index(r, 0).data().toString();
        names.sort();
        return names;
    }
    static QStringList selected(TabPage* page) {
        QStringList names;
        for(const auto& f : page->selectedFiles()) names << QString::fromStdString(f->name());
        names.sort();
        return names;
    }
    QStringList onDisk() const { return QDir(dir()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden, QDir::Name); }

    WinPtr open(const QString& path, int rows) {
        WinPtr w(new MainWindow(fp(path)));
        w->resize(1100, 600);
        w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        w->activateWindow();
        for(int i = 0; i < 100 && !w->currentPage()->folderView()->childView(); ++i) QTest::qWait(20);
        if(!explorerApplyViewMode(w->currentPage(), "details")) return w;
        for(int i = 0; i < 500 && !(treeOf(*w) && treeOf(*w)->model() && treeOf(*w)->model()->rowCount() == rows); ++i) QTest::qWait(20);
        QTest::qWait(250);
        return w;
    }

    // ---- real input --------------------------------------------------------------------------------------------------------------------------
    static void press(QWidget* w, const QPoint& at, Qt::KeyboardModifiers mods = {}) {
        QWindow* window = w->window()->windowHandle();
        QTest::mousePress(window, Qt::LeftButton, mods, window->mapFromGlobal(w->mapToGlobal(at)));
    }
    static void release(QWidget* w, const QPoint& at, Qt::KeyboardModifiers mods = {}) {
        QWindow* window = w->window()->windowHandle();
        QTest::mouseRelease(window, Qt::LeftButton, mods, window->mapFromGlobal(w->mapToGlobal(at)));
    }
    static void click(QWidget* w, const QPoint& at, Qt::KeyboardModifiers mods = {}) { press(w, at, mods); release(w, at, mods); QTest::qWait(20); }

    // The arrow of `column` is pressed with the pointer: the list of its groups.
    static ExplorerColumnFilterPopup* openList(QTreeView* tree, int column) {
        auto* filter = filterOf(tree);
        if(!filter || !filter->hasArrow(column)) return nullptr;
        const QPoint at = filter->arrowRect(column).center();
        click(tree->header()->viewport(), at);
        QTest::qWait(30);
        return popupOf(tree);
    }
    static int rowOf(ExplorerColumnFilterPopup* popup, const QString& label) {
        for(int i = 0; i < popup->rowCount(); ++i)   // (a type also names the application that opens it: "PDF File (Document Viewer)")
            if(popup->row(i).label == label || popup->row(i).label.startsWith(label + u" ("_s)) return i;
        return -1;
    }
    static QStringList labels(ExplorerColumnFilterPopup* popup) {
        QStringList all;
        for(int i = 0; i < popup->rowCount(); ++i) all << popup->row(i).label;
        return all;
    }
    static bool check(ExplorerColumnFilterPopup* popup, const QString& label) {
        const int row = rowOf(popup, label);
        if(row < 0 || !popup->checkRect(row).isValid()) return false;
        click(popup, popup->checkRect(row).center());
        return true;
    }
    static void closeList(QTreeView* tree) {   // as a click outside: what is checked stays (Esc would undo it)
        if(auto* popup = popupOf(tree)) popup->hide();
        QTest::qWait(30);
    }
    static bool clickName(ExplorerColumnFilterPopup* popup, const QString& label) {
        const int row = rowOf(popup, label);
        if(row < 0) return false;
        click(popup, popup->rowRect(row).topLeft() + QPoint(70, 12));
        return true;
    }
    static void selectAllOf(QTreeView* tree) {
        tree->setFocus();
        QTest::keyClick(tree, Qt::Key_A, Qt::ControlModifier);
        QTest::qWait(260);
    }
    // the list is opened, `label` is checked (or unchecked) and the list closed
    static bool toggle(QTreeView* tree, int column, const QString& label) {
        auto* popup = openList(tree, column);
        if(!popup || !check(popup, label)) {
            qWarning() << "no group" << label << "in column" << column << (popup ? labels(popup) : QStringList());
            closeList(tree);
            return false;
        }
        closeList(tree);
        QTest::qWait(260);   // the view tells the selection 200 ms after it changes
        return true;
    }
    static QString typeOf(const QString& name) { return explorerTypeText(name, false); }
    static int widest(ExplorerColumnFilterPopup* popup) {
        int w = 0;
        for(const QString& label : labels(popup)) w = qMax(w, QFontMetrics(popup->font()).horizontalAdvance(label));
        return w;
    }
    static int groupCalls() {   // items classified so far (a test hook: the Release build has none)
#ifdef EXPLORER_TEST_HOOKS
        return explorerColumnGroupCallsForTests();
#else
        return 0;
#endif
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(QDir::home().mkpath(u"cf"_s));
        explorerSetComputerSourceFactory([](QObject* parent) {
            auto* c = new FakeComputer(parent);
            const auto drive = [c](const char* id, const QString& name, qint64 total, qint64 free) {
                ExplorerDriveEntry e;
                e.id = QString::fromLatin1(id); e.name = name; e.kind = ExplorerDriveEntry::Fixed; e.mounted = true;
                e.uri = u"file:///tmp/fx/"_s + e.id; e.total = total << 30; e.free = free << 30; e.fsType = u"NTFS"_s;
                c->list << e;
            };
            drive("a", u"alfa"_s, 90, 3);
            drive("m", u"mike"_s, 10, 9);
            drive("t", u"tango"_s, 50, 1);
            return static_cast<ExplorerComputerSource*>(c);
        });
    }
    void init() {
        ExplorerFolderViews::instance()->clear();
        fixture_.reset(new QTemporaryDir(QDir::homePath() + u"/cf/XXXXXX"_s));
        QVERIFY(fixture_->isValid());
        QDir d(fixture_->path());
        QVERIFY(d.mkdir(u"files"_s) && d.mkdir(u"other"_s));
        const QDateTime now = QDateTime::currentDateTime(), old = QDateTime(QDate(2001, 3, 4), QTime(10, 0));
        write(dir() + u"/alfa.txt"_s, 100, now);
        write(dir() + u"/bravo.txt"_s, 200, old);
        write(dir() + u"/kilo.txt"_s, 300, now);
        write(dir() + u"/lima.pdf"_s, 40000, now);
        write(dir() + u"/zulu.pdf"_s, 50000, old);
        write(dir() + u"/.hidden-alfa.txt"_s, 100, now);
        QVERIFY(QDir(dir()).mkdir(u"echo folder"_s));
        for(const char* n : {"one.txt", "two.txt"}) write(other() + u'/' + QString::fromLatin1(n), 10, now);
        QGuiApplication::clipboard()->clear();
    }
    void cleanup() {
        QCursor::setPos(0, 0);
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
        static_cast<Application*>(qApp)->settings().setShowHidden(false);
    }

    void theGroups() {
        using namespace ExplorerFilterRules;
        QCOMPARE(nameGroup(u"alfa"_s).key, nameGroup(u"Eco"_s).key);
        QCOMPARE(nameGroup(u"Água"_s).key, nameGroup(u"alfa"_s).key);
        QVERIFY(nameGroup(u"alfa"_s).key != nameGroup(u"kilo"_s).key);
        const qint64 KB = 1024, MB = KB * KB, GB = MB * KB;   // the limits measured on the reference, to the byte
        for(const auto& [bytes, key] : {std::pair<qint64, QString>(0, u"empty"_s), {1, u"tiny"_s}, {16382, u"tiny"_s}, {16383, u"small"_s}, {MB, u"small"_s}, {MB + 1, u"medium"_s},
                                        {128 * MB, u"medium"_s}, {128 * MB + 1, u"large"_s}, {GB, u"large"_s}, {GB + 1, u"huge"_s}, {4 * GB, u"huge"_s}, {4 * GB + 1, u"giant"_s}})
            QCOMPARE(sizeGroup(quint64(bytes)).key, key);
        const Calendar c = Calendar::at(QDateTime(QDate(2026, 12, 23), QTime(12, 0)), Qt::Sunday);
        const auto at = [&](int y, int m, int d, int h = 12) { return dateGroup(QDateTime(QDate(y, m, d), QTime(h, 0)).toSecsSinceEpoch(), c).key; };
        QCOMPARE(at(2027, 1, 3, 0), u"future"_s);
        QCOMPARE(at(2027, 1, 2, 23), u"nextweek"_s);
        QCOMPARE(at(2026, 12, 28, 0), u"nextweek"_s);
        QCOMPARE(at(2026, 12, 24, 0), u"tomorrow"_s);
        QCOMPARE(at(2026, 12, 23, 0), u"today"_s);
        QCOMPARE(at(2026, 12, 22, 23), u"yesterday"_s);
        QCOMPARE(at(2026, 12, 20, 0), u"week"_s);
        QCOMPARE(at(2026, 12, 19), u"lastweek"_s);
        QCOMPARE(at(2026, 12, 2), u"month"_s);
        QCOMPARE(at(2026, 11, 30), u"lastmonth"_s);
        QCOMPARE(at(2026, 1, 2), u"year"_s);
        QCOMPARE(at(2025, 12, 31, 23), u"older"_s);
        QCOMPARE(at(2001, 6, 1), u"older"_s);
    }

    void theArrowOpensTheListUnderItAndDoesNotSort() {
        auto w = open(dir(), 6);
        QTreeView* tree = treeOf(*w);
        QVERIFY(tree && filterOf(tree));
        QHeaderView* h = tree->header();
        const int sortColumn = h->sortIndicatorSection();
        const Qt::SortOrder order = h->sortIndicatorOrder();
        for(const int column : {kName, kDate, kType, kSize}) QVERIFY2(filterOf(tree)->hasArrow(column), qPrintable(QString::number(column)));
        const QRect cell = filterOf(tree)->cellRect(kName), arrow = filterOf(tree)->arrowRect(kName);
        QVERIFY(arrow.right() < cell.right() && arrow.left() == cell.right() + 1 - 15);
        const int calls = groupCalls();
        const QSignalSpy pressedTitles(h, &QHeaderView::sectionPressed);
        press(h->viewport(), arrow.center());
        QTest::qWait(30);
        QCOMPARE(pressedTitles.size(), 0);   // the header never sees the press: no held-down colour, no sort
        QVERIFY2(!popupOf(tree), "the list opens when the button is let go");
        QCOMPARE(groupCalls(), calls);
        release(h->viewport(), arrow.center());
        QTRY_VERIFY(popupOf(tree));
        auto* popup = popupOf(tree);
        QCOMPARE(h->sortIndicatorSection(), sortColumn);
        QCOMPARE(h->sortIndicatorOrder(), order);
        // measured: the left border of the list is the line of the arrow (end of the column - 15), its top border the pixel under the titles
        QCOMPARE(popup->geometry().topLeft(), h->viewport()->mapToGlobal(QPoint(cell.right() - 15, 25)));
        // measured: rows of 21 with 2 above and below inside a 1 px border (21 n + 6), check box 13 x 13 at x 9, 4 into the row
        QCOMPARE(popup->listRect().height(), 21 * popup->rowCount() + 6);
        QCOMPARE(popup->rowRect(1), QRect(1, 3 + 21, popup->listRect().width() - 2, 21));
        QCOMPARE(popup->checkRect(0), QRect(9, 3 + 4, 13, 13));
        QCOMPARE(popup->listRect().width(), QFontMetrics(popup->font()).horizontalAdvance(u"A – E"_s) > 0 ? widest(popup) + 136 : 0);
        QCOMPARE(labels(popup), QStringList({u"A – E"_s, u"F – L"_s, u"S – Z"_s}));
        closeList(tree);
        QVERIFY(!popupOf(tree));
        // the title itself still sorts
        click(h->viewport(), QPoint(cell.left() + 40, cell.center().y()));
        QTRY_VERIFY(h->sortIndicatorOrder() != order);
    }

    void aCheckedGroupHidesTheRestAndTheCountsFollow() {
        auto w = open(dir(), 6);
        QTreeView* tree = treeOf(*w);
        QVERIFY(tree);
        const QString all = w->currentPage()->statusText(TabPage::StatusTextNormal);
        auto* popup = openList(tree, kName);
        QVERIFY(popup);
        QVERIFY(check(popup, u"A – E"_s));
        QCOMPARE(shown(tree), QStringList({u"alfa.txt"_s, u"bravo.txt"_s, u"echo folder"_s}));
        QVERIFY2(popupOf(tree) == popup, "the list stays open: more boxes can be checked");
        QVERIFY(check(popup, u"S – Z"_s));
        QCOMPARE(shown(tree).size(), 4);
        QVERIFY(check(popup, u"S – Z"_s));
        QCOMPARE(shown(tree).size(), 3);
        closeList(tree);
        QTest::qWait(100);
        QVERIFY(w->currentPage()->statusText(TabPage::StatusTextNormal) != all);
        QVERIFY(w->currentPage()->statusText(TabPage::StatusTextNormal).startsWith(u"3 "_s));
        QVERIFY(toggle(tree, kName, u"A – E"_s));
        QCOMPARE(shown(tree).size(), 6);
        QCOMPARE(w->currentPage()->statusText(TabPage::StatusTextNormal), all);
    }

    void columnsTheNameFilterAndHiddenFilesAddUp() {
        auto w = open(dir(), 6);
        QTreeView* tree = treeOf(*w);
        QVERIFY(toggle(tree, kType, typeOf(u"a.txt"_s)));
        QCOMPARE(shown(tree), QStringList({u"alfa.txt"_s, u"bravo.txt"_s, u"kilo.txt"_s}));
        // the list of another column offers only what the first one lets through; its own keeps every group
        auto* popup = openList(tree, kName);
        QVERIFY(popup);
        QCOMPARE(labels(popup), QStringList({u"A – E"_s, u"F – L"_s}));
        closeList(tree);
        popup = openList(tree, kType);
        QVERIFY(popup);
        QCOMPARE(popup->rowCount(), 3);
        closeList(tree);
        QVERIFY(toggle(tree, kName, u"A – E"_s));
        QCOMPARE(shown(tree), QStringList({u"alfa.txt"_s, u"bravo.txt"_s}));
        w->currentPage()->setFilterStr(u"br"_s);
        w->currentPage()->applyFilter();
        QCOMPARE(shown(tree), QStringList({u"bravo.txt"_s}));
        w->currentPage()->setFilterStr(QString());
        w->currentPage()->applyFilter();
        QCOMPARE(shown(tree).size(), 2);
        static_cast<Application*>(qApp)->settings().setShowHidden(true);
        w->currentPage()->setShowHidden(true);
        QTest::qWait(100);
        QCOMPARE(shown(tree), QStringList({u"alfa.txt"_s, u"bravo.txt"_s}));   // the hidden file starts with a dot: another group
        w->currentPage()->setShowHidden(false);
        QTest::qWait(100);
        QCOMPARE(shown(tree).size(), 2);
    }

    // Measured: a change of filter clears the selection, and taking the filter off does not bring it back.
    void whatIsHiddenIsNeverSelected() {
        auto w = open(dir(), 6);
        TabPage* page = w->currentPage();
        QTreeView* tree = treeOf(*w);
        selectAllOf(tree);
        QCOMPARE(selected(page).size(), 6);
        QVERIFY(toggle(tree, kType, typeOf(u"a.pdf"_s)));
        QCOMPARE(selected(page), QStringList());
        QVERIFY2(!page->statusText(TabPage::StatusTextSelectedFiles).contains(u"6 "_s), qPrintable(page->statusText(TabPage::StatusTextSelectedFiles)));
        selectAllOf(tree);
        QCOMPARE(selected(page), QStringList({u"lima.pdf"_s, u"zulu.pdf"_s}));
        QVERIFY(toggle(tree, kType, typeOf(u"a.pdf"_s)));
        QCOMPARE(shown(tree).size(), 6);
        QCOMPARE(selected(page), QStringList());
    }

    void cutDragAndDeleteReachOnlyWhatIsShown() {
        auto w = open(dir(), 6);
        TabPage* page = w->currentPage();
        QTreeView* tree = treeOf(*w);
        selectAllOf(tree);
        QVERIFY(toggle(tree, kType, typeOf(u"a.pdf"_s)));
        selectAllOf(tree);
        // Cut
        QTest::keyClick(tree, Qt::Key_X, Qt::ControlModifier);
        const auto pasted = [] {
            QStringList names;
            for(const QUrl& u : QGuiApplication::clipboard()->mimeData()->urls()) names << u.fileName();
            names.sort();
            return names;
        };
        QTRY_COMPARE(pasted(), QStringList({u"lima.pdf"_s, u"zulu.pdf"_s}));
        // Drag: what the view hands to another program is the data of the selected indexes
        std::unique_ptr<QMimeData> drag(tree->model()->mimeData(tree->selectionModel()->selectedRows()));
        QVERIFY(drag);
        QStringList dragged;
        for(const QUrl& u : drag->urls()) dragged << u.fileName();
        dragged.sort();
        QCOMPARE(dragged, QStringList({u"lima.pdf"_s, u"zulu.pdf"_s}));
        // Delete for good, with the real question answered
        auto* answer = new QTimer(w.get());
        connect(answer, &QTimer::timeout, this, [answer] {
            auto* box = qobject_cast<ExplorerMessageBox*>(QApplication::activeModalWidget());
            if(!box) return;
            answer->stop();
            QTest::qWait(500);   // the box ignores input for a moment after it opens
            box->button(QMessageBox::Yes)->click();
        });
        answer->start(100);
        QTest::keyClick(tree, Qt::Key_Delete, Qt::ShiftModifier);
        QTRY_VERIFY_WITH_TIMEOUT(!QFile::exists(dir() + u"/lima.pdf"_s) && !QFile::exists(dir() + u"/zulu.pdf"_s), 8000);
        QTest::qWait(500);
        QCOMPARE(onDisk(), QStringList({u".hidden-alfa.txt"_s, u"alfa.txt"_s, u"bravo.txt"_s, u"echo folder"_s, u"kilo.txt"_s}));
    }

    void filesMadeAndRenamedWhileFiltered() {
        auto w = open(dir(), 6);
        TabPage* page = w->currentPage();
        QTreeView* tree = treeOf(*w);
        QVERIFY(toggle(tree, kType, typeOf(u"a.txt"_s)));
        QCOMPARE(shown(tree).size(), 3);
        write(dir() + u"/new.txt"_s, 5);
        write(dir() + u"/new.pdf"_s, 5);
        QTRY_VERIFY_WITH_TIMEOUT(shown(tree).contains(u"new.txt"_s), 8000);
        QVERIFY(!shown(tree).contains(u"new.pdf"_s));
        // a selected item renamed out of the filter leaves the list and the selection
        tree->setFocus();
        QTest::keyClick(tree, Qt::Key_A, Qt::ControlModifier);
        QTRY_COMPARE(selected(page).size(), 4);
        QVERIFY(QFile::rename(dir() + u"/alfa.txt"_s, dir() + u"/alfa.pdf"_s));
        QTRY_VERIFY_WITH_TIMEOUT(!shown(tree).contains(u"alfa.txt"_s) && !shown(tree).contains(u"alfa.pdf"_s), 8000);
        QTest::qWait(300);
        QCOMPARE(selected(page), QStringList({u"bravo.txt"_s, u"kilo.txt"_s, u"new.txt"_s}));
        // the folder read again keeps the filter
        page->reload();
        QTest::qWait(600);
        QTRY_COMPARE(shown(tree), QStringList({u"bravo.txt"_s, u"kilo.txt"_s, u"new.txt"_s}));
    }

    // The new layout reuses the places the rows had: it must give the order a fresh sort gives, also after the folder changed under the filter.
    void theOrderSurvivesTheFilter() {
        auto w = open(dir(), 6);
        QTreeView* tree = treeOf(*w);
        const auto inOrder = [&] {
            QStringList names;
            for(int r = 0; r < tree->model()->rowCount(); ++r) names << tree->model()->index(r, 0).data().toString();
            return names;
        };
        for(const auto& [column, order] : {std::pair(kName, Qt::DescendingOrder), std::pair(kSize, Qt::AscendingOrder), std::pair(kSize, Qt::DescendingOrder)}) {
            tree->sortByColumn(column, order);
            QTest::qWait(60);
            const QStringList before = inOrder();
            QVERIFY(toggle(tree, kType, typeOf(u"a.txt"_s)));
            QStringList texts = before;
            texts.removeIf([](const QString& n) { return !n.endsWith(u".txt"_s); });
            QCOMPARE(inOrder(), texts);
            QVERIFY(toggle(tree, kType, typeOf(u"a.txt"_s)));
            QCOMPARE(inOrder(), before);
        }
        tree->sortByColumn(kName, Qt::AscendingOrder);
        QVERIFY(toggle(tree, kType, typeOf(u"a.txt"_s)));
        write(dir() + u"/charlie.pdf"_s, 5);
        write(dir() + u"/charlie.txt"_s, 5);
        QTRY_VERIFY_WITH_TIMEOUT(inOrder().contains(u"charlie.txt"_s), 8000);
        QTest::qWait(200);
        QVERIFY(toggle(tree, kType, typeOf(u"a.txt"_s)));
        QCOMPARE(inOrder(), QStringList({u"echo folder"_s, u"alfa.txt"_s, u"bravo.txt"_s, u"charlie.pdf"_s, u"charlie.txt"_s, u"kilo.txt"_s, u"lima.pdf"_s, u"zulu.pdf"_s}));
    }

    void anotherFolderDropsTheFilterAndTabsAreApart() {
        auto w = open(dir(), 6);
        TabPage* first = w->currentPage();
        QVERIFY(toggle(treeOf(first), kType, typeOf(u"a.pdf"_s)));
        QCOMPARE(treeOf(first)->model()->rowCount(), 2);
        w->addTab(fp(dir()));
        QTRY_VERIFY(w->currentPage() != first && treeOf(*w));
        QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
        QTRY_COMPARE(treeOf(*w)->model()->rowCount(), 6);
        QCOMPARE(treeOf(first)->model()->rowCount(), 2);
        first->chdir(fp(other()));
        QTRY_COMPARE(treeOf(first)->model()->rowCount(), 2);
        QVERIFY(!proxyOf(treeOf(first))->hasColumnFilter());
        first->chdir(fp(dir()));
        QTRY_COMPARE(treeOf(first)->model()->rowCount(), 6);
        QVERIFY(!proxyOf(treeOf(first))->hasColumnFilter());
    }

    void theListByKeysAndPointer() {
        auto w = open(dir(), 6);
        QTreeView* tree = treeOf(*w);
        auto* popup = openList(tree, kName);
        QVERIFY(popup);
        QCOMPARE(popup->currentRow(), 0);
        QTest::keyClick(popup, Qt::Key_Down);
        QTest::keyClick(popup, Qt::Key_Space);
        QCOMPARE(shown(tree), QStringList({u"kilo.txt"_s, u"lima.pdf"_s}));
        QTest::keyClick(popup, Qt::Key_End);
        QCOMPARE(popup->currentRow(), popup->rowCount() - 1);
        QTest::keyClick(popup, Qt::Key_Escape);
        QTRY_VERIFY(!popupOf(tree));
        QCOMPARE(shown(tree).size(), 6);   // measured: Esc undoes what was checked since the list opened
        QCOMPARE(filterOf(tree)->focusSection(), kName);   // and the column keeps the frame
        // another column takes it away
        const QRect date = filterOf(tree)->cellRect(kDate);
        click(tree->header()->viewport(), QPoint(date.left() + 30, date.center().y()));
        QCOMPARE(filterOf(tree)->focusSection(), -1);
        // a click outside keeps what was checked
        popup = openList(tree, kName);
        QVERIFY(popup && check(popup, u"A – E"_s));
        press(popup, QPoint(-30, 200));
        QTest::qWait(50);
        QVERIFY(!popupOf(tree));
        QCOMPARE(shown(tree).size(), 3);
        // Esc undoes back to what there was when it opened, not to nothing
        popup = openList(tree, kName);
        QVERIFY(popup && check(popup, u"F – L"_s));
        QCOMPARE(shown(tree).size(), 5);
        QTest::keyClick(popup, Qt::Key_Escape);
        QCOMPARE(shown(tree).size(), 3);
        // the name of a group picks it alone and closes the list
        popup = openList(tree, kName);
        QVERIFY(popup && clickName(popup, u"S – Z"_s));
        QTest::qWait(50);
        QVERIFY(!popupOf(tree));
        QCOMPARE(shown(tree), QStringList({u"zulu.pdf"_s}));
        // Enter with something checked closes and keeps it, wherever the highlight is (measured)
        popup = openList(tree, kName);
        QVERIFY(popup);
        QCOMPARE(popup->rowCount(), 3);   // its own column keeps every group
        QCOMPARE(popup->currentRow(), 0);
        QTest::keyClick(popup, Qt::Key_Return);
        QTRY_VERIFY(!popupOf(tree));
        QCOMPARE(shown(tree), QStringList({u"zulu.pdf"_s}));
        // a letter goes to its group; with none checked Enter takes the highlighted one alone
        popup = openList(tree, kName);
        QVERIFY(popup && check(popup, u"S – Z"_s));
        QCOMPARE(shown(tree).size(), 6);
        QTest::keyClicks(popup, u"f"_s);
        QCOMPARE(popup->currentRow(), rowOf(popup, u"F – L"_s));
        QTest::keyClick(popup, Qt::Key_Return);
        QTRY_VERIFY(!popupOf(tree));
        QCOMPARE(shown(tree), QStringList({u"kilo.txt"_s, u"lima.pdf"_s}));
        // measured: a click outside also does its work: on a row it selects it
        popup = openList(tree, kName);
        QVERIFY(popup);
        const QRect row = tree->visualRect(tree->model()->index(1, 0));
        press(popup, popup->mapFromGlobal(tree->viewport()->mapToGlobal(row.center())));
        QTRY_VERIFY(!popupOf(tree));
        QTRY_COMPARE(tree->selectionModel()->selectedRows().size(), 1);
        QCOMPARE(tree->selectionModel()->selectedRows().first().row(), 1);
        tree->clearSelection();
        // a press on the arrow that opened the list closes it and opens nothing
        popup = openList(tree, kDate);
        QVERIFY(popup);
        QWidget* titles = tree->header()->viewport();
        const QPoint arrow = filterOf(tree)->arrowRect(kDate).center();
        press(popup, popup->mapFromGlobal(titles->mapToGlobal(arrow)));   // (the list is gone with the press: the release is the titles')
        release(titles, arrow);
        QTest::qWait(100);
        QVERIFY(!popupOf(tree));
    }

    // Measured: Back and Forward bring the filter of that entry back; Up or going to the folder again do not.
    void theHistoryBringsTheFilterBack() {
        const QString inner = dir() + u"/echo folder"_s;
        write(inner + u"/in.txt"_s, 3);
        auto w = open(dir(), 6);
        TabPage* page = w->currentPage();
        QVERIFY(toggle(treeOf(*w), kType, typeOf(u"a.pdf"_s)));
        page->chdir(fp(inner));
        QTRY_COMPARE(treeOf(*w)->model()->rowCount(), 1);
        QVERIFY(!proxyOf(treeOf(*w))->hasColumnFilter());
        page->backward();
        QTRY_COMPARE(treeOf(*w)->model()->rowCount(), 2);
        QVERIFY(proxyOf(treeOf(*w))->hasColumnFilter());
        page->forward();
        QTRY_COMPARE(treeOf(*w)->model()->rowCount(), 1);
        page->up();
        QTRY_COMPARE(treeOf(*w)->model()->rowCount(), 6);
        QVERIFY(!proxyOf(treeOf(*w))->hasColumnFilter());
        // a long walk: the history drops its oldest entries and the filters stay with theirs
        QVERIFY(toggle(treeOf(*w), kType, typeOf(u"a.pdf"_s)));
        for(int i = 0; i < 12; ++i) { page->chdir(fp(i % 2 ? dir() : other())); QTest::qWait(40); }
        page->chdir(fp(inner));
        QTRY_COMPARE(treeOf(*w)->model()->rowCount(), 1);
        for(int i = 0; i < 9; ++i) { page->backward(); QTest::qWait(60); QVERIFY2(!proxyOf(treeOf(*w))->hasColumnFilter(), qPrintable(QString::number(i))); }
    }

    void theViewModesKeepTheFilter() {
        auto w = open(dir(), 6);
        QVERIFY(toggle(treeOf(*w), kType, typeOf(u"a.pdf"_s)));
        QVERIFY(explorerApplyViewMode(w->currentPage(), "l"));
        QTest::qWait(300);
        QCOMPARE(w->currentPage()->folderView()->childView()->model()->rowCount(), 2);
        QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
        QTest::qWait(300);
        QCOMPARE(treeOf(*w)->model()->rowCount(), 2);
    }

    // The files a filter asked for can leave the folder: the list is then empty, with the folder's own words, and only the filtered column opens.
    void anEmptyResult() {
        auto w = open(dir(), 6);
        QTreeView* tree = treeOf(*w);
        QVERIFY(toggle(tree, kType, typeOf(u"a.pdf"_s)));
        QVERIFY(QFile::remove(dir() + u"/lima.pdf"_s) && QFile::remove(dir() + u"/zulu.pdf"_s));
        QTRY_COMPARE_WITH_TIMEOUT(tree->model()->rowCount(), 0, 8000);
        auto* label = w->findChild<QLabel*>(u"explorerEmptyLabel"_s);
        QTRY_VERIFY(label && label->isVisible());
        QVERIFY(!openList(tree, kName));
        auto* popup = openList(tree, kType);
        QVERIFY(popup);
        QCOMPARE(popup->rowCount(), 2);   // the groups there are; the checked one, with nothing left, is not listed
        QVERIFY(check(popup, typeOf(u"a.txt"_s)));
        QCOMPARE(shown(tree).size(), 3);   // the box redid the filter of the column with what the list shows
    }

    // The command bar hears of a selection the filter cleared.
    void theCommandBarFollowsTheClearedSelection() {
        auto w = open(dir(), 6);
        QTreeView* tree = treeOf(*w);
        const auto enabled = [&](const char* name) {
            auto* b = w->findChild<QAbstractButton*>(QString::fromLatin1(name));
            return b && b->isEnabled();
        };
        QTRY_VERIFY(!enabled("explorerCopy"));
        selectAllOf(tree);
        QTRY_VERIFY(enabled("explorerCopy") && enabled("explorerCut") && enabled("explorerDelete"));
        QVERIFY(toggle(tree, kType, typeOf(u"a.pdf"_s)));
        QTRY_VERIFY2(!enabled("explorerCopy") && !enabled("explorerCut") && !enabled("explorerDelete"), "the bar still offers the hidden files");
    }

    // docs/fidelity/wheel-scroll.md meets the filter: the wheel over the list of groups is its own, and a filtered folder scrolls and pages among what is shown.
    void theWheelAndThePageKeys() {
        for(int i = 0; i < 90; ++i) write(dir() + u"/f.e%1"_s.arg(i, 2, 10, QLatin1Char('0')), 1);
        auto w = open(dir(), 96);
        QTreeView* tree = treeOf(*w);
        const auto wheel = [](QWidget* over, const QPoint& at) {
            QWindow* window = over->window()->windowHandle();
            QTest::wheelEvent(window, window->mapFromGlobal(over->mapToGlobal(at)), QPoint(0, -120));
            QTest::qWait(60);
        };
        auto* popup = openList(tree, kType);
        QVERIFY(popup);
        auto* bar = popup->findChild<QScrollBar*>();
        QVERIFY(bar && bar->isVisible() && bar->maximum() > 20);
        QVERIFY(tree->verticalScrollBar()->maximum() > 0);
        const auto restore = qScopeGuard([] { ExplorerScroll::setChoice({}); });
        wheel(popup, popup->rowRect(2).center());
        QCOMPARE(bar->value(), qMax(1, QApplication::wheelScrollLines()));
        QCOMPARE(tree->verticalScrollBar()->value(), 0);
        ExplorerScroll::Choice own;
        own.custom = true;
        own.lines = 7;
        ExplorerScroll::setChoice(own);
        bar->setValue(0);
        wheel(popup, popup->rowRect(2).center());
        QCOMPARE(bar->value(), 7);
        QCOMPARE(tree->verticalScrollBar()->value(), 0);
        own.classic = true;   // "Rolagem suave" goes over the user's numbers here too
        ExplorerScroll::setChoice(own);
        bar->setValue(0);
        wheel(popup, popup->rowRect(2).center());
        QCOMPARE(bar->value(), qMax(1, QApplication::wheelScrollLines()));
        ExplorerScroll::setChoice({});
        closeList(tree);

        QVERIFY(toggle(tree, kName, ExplorerFilterRules::nameGroup(u"kilo"_s).label));   // the 90, kilo and lima
        QCOMPARE(shown(tree).size(), 92);
        const int pitch = tree->visualRect(tree->model()->index(1, 0)).top() - tree->visualRect(tree->model()->index(0, 0)).top();
        QVERIFY(pitch > 0);
        wheel(tree->viewport(), tree->viewport()->rect().center());
        const int one = tree->verticalScrollBar()->value();
        wheel(tree->viewport(), tree->viewport()->rect().center());
        QCOMPARE(tree->verticalScrollBar()->value() - one, 3 * pitch);
        tree->verticalScrollBar()->setValue(0);
        tree->setFocus();
        tree->setCurrentIndex(tree->model()->index(0, 0));
        for(int i = 0; i < 12; ++i) { QTest::keyClick(tree, Qt::Key_PageDown); QTest::qWait(260); }
        QCOMPARE(tree->currentIndex().row(), 91);
        QTRY_COMPARE(tree->verticalScrollBar()->value(), tree->verticalScrollBar()->maximum());
        QCOMPARE(selected(w->currentPage()), QStringList({tree->model()->index(91, 0).data().toString()}));
    }

    void manyGroupsScroll() {
        for(int i = 0; i < 60; ++i) write(dir() + u"/f.e%1"_s.arg(i, 2, 10, QLatin1Char('0')), 1);
        auto w = open(dir(), 66);
        QTreeView* tree = treeOf(*w);
        auto* popup = openList(tree, kType);
        QVERIFY(popup);
        QVERIFY(popup->rowCount() > 60);
        auto* bar = popup->findChild<QScrollBar*>();
        QVERIFY(bar && bar->isVisible());
        QVERIFY(popup->screen()->availableGeometry().contains(popup->listRect().translated(popup->pos())));
        const int last = popup->rowCount() - 1;
        QVERIFY(!popup->rowRect(last).isValid());
        QTest::keyClick(popup, Qt::Key_End);
        QVERIFY(popup->rowRect(last).isValid());
        QTest::keyClick(popup, Qt::Key_Space);
        QVERIFY(popup->row(last).checked);
        QVERIFY(!shown(tree).isEmpty() && shown(tree).size() < 6);
    }

    void atTheEdgeOfTheScreenAndRightToLeft() {
        auto w = open(dir(), 6);
        QTreeView* tree = treeOf(*w);
        const QRect screen = w->screen()->availableGeometry();
        w->move(screen.right() - 500, screen.top());
        QTest::qWait(100);
        const int last = kSize;
        auto* popup = openList(tree, last);
        if(popup) {
            QVERIFY2(screen.contains(popup->listRect().translated(popup->pos())), qPrintable(u"%1,%2 %3x%4"_s.arg(popup->x()).arg(popup->y()).arg(popup->width()).arg(popup->height())));
            closeList(tree);
        }
        w.reset();
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);
        w = open(dir(), 6);
        tree = treeOf(*w);
        QHeaderView* h = tree->header();
        QVERIFY(h->isRightToLeft());
        const QRect cell = filterOf(tree)->cellRect(kName), arrow = filterOf(tree)->arrowRect(kName);
        QVERIFY(arrow.center().x() < cell.center().x() && arrow.left() >= cell.left());
        popup = openList(tree, kName);
        QVERIFY(popup);
        QCOMPARE(popup->x() + popup->listRect().width(), h->viewport()->mapToGlobal(QPoint(cell.left() + 15, 25)).x());
        QVERIFY(popup->checkRect(0).center().x() > popup->width() / 2);
        QVERIFY(check(popup, u"F – L"_s));
        QCOMPARE(shown(tree).size(), 2);
    }

    void longNamesAreCutAtTheLargestWidth() {
        auto w = open(dir(), 6);
        const QString russian = u"Приложение для просмотра переносимых документов с очень длинным названием "_s.repeated(3);
        const QString german = u"Zusammengesetztes Dokumentbetrachtungsprogrammdateiformat "_s.repeated(3);
        auto* popup = new ExplorerColumnFilterPopup(w.get());
        popup->setRows({{u"ru"_s, russian, false}, {u"de"_s, german, false}});
        const QRect screen = w->screen()->availableGeometry();
        popup->popupAt(screen.topRight() + QPoint(-40, 100), 25, QRect());
        QTest::qWait(50);
        QCOMPARE(popup->listRect().width(), 520);
        QCOMPARE(popup->listRect().height(), 2 * 21 + 6);
        QVERIFY(screen.contains(popup->listRect().translated(popup->pos())));
        delete popup;
    }

    // The list is as wide as its widest name (up to 520): no name of a group is cut in any of the languages of the build.
    void theGroupNamesFitInEveryLanguage() {
        const char* sources[] = {"Outros", "Vazio (0 KB)", "Minúsculo (0 a 16 KB)", "Pequeno (16 KB a 1 MB)", "Médio (1 a 128 MB)", "Grande (128 MB a 1 GB)",
            "Enorme (1 a 4 GB)", "Gigante (superior a 4 GB)", "Não Especificado", "Alguma data futura", "Próxima semana", "Amanhã", "Hoje", "Ontem",
            "Anteriormente nesta semana", "Semana passada", "Anteriormente neste mês", "Último mês", "Anteriormente neste ano", "Há muito tempo",
            "0 - 16 GB", "16 GB - 80 GB", "Mais de 80 GB", "%1% - %2% livres"};
        const QStringList files = QDir(QStringLiteral(APP_QM_DIR)).entryList({u"pcmanfm-qt_*.qm"_s}, QDir::Files);
        QVERIFY2(files.size() >= 50, qPrintable(QString::number(files.size())));
        auto w = open(dir(), 6);
        const QScreen* screen = w->screen();
        QStringList cut;
        for(const QString& file : files) {
            QTranslator translator;
            QVERIFY2(translator.load(QStringLiteral(APP_QM_DIR) + u'/' + file), qPrintable(file));
            QCoreApplication::installTranslator(&translator);
            const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
            QVector<ExplorerColumnFilterPopup::Row> rows;
            for(const char* source : sources) {
                QString label = QCoreApplication::translate("PCManFM::ExplorerColumnFilter", source);
                if(label.contains(u"%2"_s)) label = label.arg(90).arg(100);
                rows.push_back({label, label, false});
            }
            auto* popup = new ExplorerColumnFilterPopup(w.get());
            popup->setRows(rows);
            popup->popupAt(screen->availableGeometry().topLeft() + QPoint(10, 10), 25, QRect());
            const QFontMetrics metrics(popup->font());
            const int room = popup->listRect().width() - 61 - 8 - (rows.size() > (popup->listRect().height() - 6) / 21 ? 16 : 0);   // as painted
            for(const auto& row : std::as_const(rows))
                if(metrics.horizontalAdvance(row.label) > room) cut << u"%1: %2 (%3 > %4)"_s.arg(file, row.label).arg(metrics.horizontalAdvance(row.label)).arg(room);
            delete popup;
        }
        QVERIFY2(cut.isEmpty(), qPrintable(cut.join(u'\n')));
    }

    // CTest explorer-column-filter-second-monitor gives two screens: a popup on the second one must not come up as a 30 px strip.
    void onTheSecondMonitor() {
        if(QGuiApplication::screens().size() < 2) QSKIP("needs two screens: CTest entry explorer-column-filter-second-monitor");
        ExplorerPopupWindow::install();   // as Application does
        const QRect second = QGuiApplication::screens().at(1)->availableGeometry();
        auto w = open(dir(), 6);
        w->move(second.left() + 40, second.top() + 40);
        QTest::qWait(200);
        QCOMPARE(w->screen(), QGuiApplication::screens().at(1));
        auto* popup = openList(treeOf(*w), kName);
        QVERIFY(popup);
        QTest::qWait(100);
        QCOMPARE(popup->listRect().height(), popup->rowCount() * 21 + 6);
        QCOMPARE(popup->windowHandle()->geometry(), popup->geometry());
        QVERIFY(second.contains(popup->geometry()));
    }

    // Measured: the list does not open upwards at the bottom of the screen: it gets shorter, then moves up over the titles.
    void atTheBottomOfTheScreen() {
        for(int i = 0; i < 60; ++i) write(dir() + u"/f.e%1"_s.arg(i, 2, 10, QLatin1Char('0')), 1);
        auto w = open(dir(), 66);
        const QRect screen = w->screen()->availableGeometry();
        QTreeView* tree = treeOf(*w);
        w->move(screen.left(), screen.bottom() - 330);
        QTest::qWait(150);
        auto* popup = openList(tree, kType);
        QVERIFY(popup);
        const int titlesBottom = tree->header()->viewport()->mapToGlobal(QPoint(0, 25)).y();
        const QRect list = popup->listRect().translated(popup->pos());
        QCOMPARE(list.bottom(), list.top() + list.height() - 1);
        QVERIFY2(list.bottom() <= screen.bottom(), qPrintable(u"%1 > %2"_s.arg(list.bottom()).arg(screen.bottom())));
        const int fit = (screen.bottom() + 1 - titlesBottom - 6) / 21;
        QCOMPARE(list.height(), 21 * qMax(fit, 9) + 6);
        if(fit >= 9) QCOMPARE(list.top(), titlesBottom);
        else QCOMPARE(list.bottom(), screen.bottom());
        closeList(tree);
        w->move(screen.left(), screen.bottom() - 200);   // no room for 9 rows under the titles
        QTest::qWait(150);
        popup = openList(tree, kType);
        if(popup) {
            const QRect low = popup->listRect().translated(popup->pos());
            QCOMPARE(low.height(), 21 * 9 + 6);
            QCOMPARE(low.bottom(), screen.bottom());
        }
    }

    // Measured: Tab from the list reaches the titles, Left / Right walk them around, Down opens the filter, Space and Enter sort.
    void theKeyboardReachesTheTitles() {
        auto w = open(dir(), 6);
        QTreeView* tree = treeOf(*w);
        QHeaderView* h = tree->header();
        tree->setFocus();
        QTest::qWait(50);
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), static_cast<QWidget*>(h));
        const int first = filterOf(tree)->focusSection();
        QVERIFY(first >= 0);
        QList<int> walk;
        for(int i = 0; i < h->count() - h->hiddenSectionCount(); ++i) {
            QTest::keyClick(h, Qt::Key_Right);
            walk << filterOf(tree)->focusSection();
        }
        QCOMPARE(walk.last(), first);
        QCOMPARE(QSet<int>(walk.cbegin(), walk.cend()).size(), walk.size());
        QTest::keyClick(h, Qt::Key_Left);
        const int left = filterOf(tree)->focusSection();
        QCOMPARE(left, walk.at(walk.size() - 2));
        QTest::keyClick(h, Qt::Key_Down);
        QTRY_VERIFY(popupOf(tree));
        QTest::keyClick(popupOf(tree), Qt::Key_Space);
        QVERIFY(proxyOf(tree)->hasColumnFilter());
        QTest::keyClick(popupOf(tree), Qt::Key_Escape);
        QTRY_VERIFY(!popupOf(tree));
        QVERIFY(!proxyOf(tree)->hasColumnFilter());
        QVERIFY(tree->hasFocus());   // to the list, not back to the titles
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QCOMPARE(QApplication::focusWidget(), static_cast<QWidget*>(h));
        QCOMPARE(filterOf(tree)->focusSection(), left);   // the column used last
        QTest::keyClick(h, Qt::Key_Space);
        QCOMPARE(h->sortIndicatorSection(), left);
        QCOMPARE(h->sortIndicatorOrder(), Qt::AscendingOrder);
        QVERIFY(tree->hasFocus());
        QCOMPARE(filterOf(tree)->focusSection(), -1);
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QTest::keyClick(h, Qt::Key_Return);
        QCOMPARE(h->sortIndicatorOrder(), Qt::DescendingOrder);
        QCOMPARE(tree->model()->rowCount(), 6);
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QTest::keyClick(h, Qt::Key_Tab, Qt::ShiftModifier);
        QVERIFY(tree->hasFocus());
        QCOMPARE(filterOf(tree)->focusSection(), -1);
    }

    // Measured: a filtered title shows a check mark in the light theme and NOTHING in the dark one (the strip keeps the colour of the titles,
    // under the pointer too).
    void theTitleOfAFilteredColumn() {
        for(const bool dark : {false, true}) {
            ExplorerTheme::apply(dark ? ThemePreference::Dark : ThemePreference::Light);
            auto w = open(dir(), 6);
            QTreeView* tree = treeOf(*w);
            QVERIFY(toggle(tree, kName, u"A – E"_s));
            QHeaderView* h = tree->header();
            auto* filter = filterOf(tree);
            click(h->viewport(), QPoint(filter->cellRect(kDate).left() + 30, 12));   // the frame goes away
            QTest::qWait(400);
            const QRect cell = filter->cellRect(kName);
            const QColor back = explorerContentTokens(dark).background;
            const auto inks = [&](bool* allBack) {
                const QImage image = h->viewport()->grab().toImage();
                const qreal k = image.devicePixelRatio();
                int black = 0;
                *allBack = true;
                for(int y = 2; y < 23; ++y)
                    for(int x = cell.right() - 14; x < cell.right() - 1; ++x) {
                        const QColor c = image.pixelColor(int((x + 0.5) * k), int((y + 0.5) * k));
                        if(c.red() < 60 && c.green() < 60 && c.blue() < 60) ++black;
                        if(c != back) *allBack = false;
                    }
                return black;
            };
            for(const bool over : {false, true}) {
                const QPoint at(over ? cell.left() + 40 : cell.left() + 40, over ? 12 : 200);
                QCursor::setPos(h->viewport()->mapToGlobal(at));
                QTest::mouseMove(w->windowHandle(), w->mapFromGlobal(h->viewport()->mapToGlobal(at)));
                QTest::qWait(120);
                bool allBack = false;
                const int black = inks(&allBack);
                if(dark) QVERIFY2(allBack, over ? "dark, pointer: the strip of the arrow shows something" : "dark: the strip of the arrow shows something");
                else QVERIFY2(black >= 8, qPrintable(u"light: no check mark (%1 dark pixels)"_s.arg(black)));
                if(over) {   // the pointer is really lighting the title
                    const QImage image = h->viewport()->grab().toImage();
                    QVERIFY(image.pixelColor(int((cell.left() + 4.5) * image.devicePixelRatio()), int(4.5 * image.devicePixelRatio())) != back);
                }
            }
            closeList(tree);
        }
        ExplorerTheme::apply(ThemePreference::System);
    }

    // Preferences > Display: the check mark of a filtered column in the dark theme (off as on Windows). A real click on the box and on Apply; the pixels
    // are the ones already on the screen (nothing is grabbed again), in a folder window, This PC and the Open dialog.
    void theMarkOfTheDarkThemeIsAnOption() {
        auto* app = static_cast<Application*>(qApp);
        const auto system = qScopeGuard([] { ExplorerTheme::apply(ThemePreference::System); });
        const auto onScreen = [](QWidget* w) {
            QWidget* top = w->window();
            const QImage all = top->backingStore()->handle()->toImage();
            const qreal dpr = top->devicePixelRatioF();
            const QPointF at = w->mapTo(top, QPointF(0, 0)) * dpr;
            QImage part = all.copy(QRect(at.toPoint(), (QSizeF(w->size()) * dpr).toSize()));
            part.setDevicePixelRatio(dpr);
            return part;
        };
        // pixels of the arrow's strip (the 13 px before the divider) that `is` takes; `other` counts what is not `back`
        const auto count = [&](QWidget* vp, int right, const std::function<bool(const QColor&)>& is) {
            const QImage image = onScreen(vp);
            const qreal k = image.devicePixelRatio();
            int n = 0;
            for(int y = 3; y < 22; ++y)
                for(int x = right - 13; x < right - 1; ++x)
                    if(is(image.pixelColor(int((x + 0.5) * k), int((y + 0.5) * k)))) ++n;
            return n;
        };
        const auto white = [](const QColor& c) { return c.red() > 190 && c.green() > 190 && c.blue() > 190; };
        const auto black = [](const QColor& c) { return c.red() < 60 && c.green() < 60 && c.blue() < 60; };
        const auto conf = [&] {
            QFile f(app->settings().profileDir(app->settings().profileName()) + u"/settings.conf"_s);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        QVERIFY(!app->settings().darkFilterMark());

        ExplorerTheme::apply(ThemePreference::Dark);
        auto folder = open(dir(), 6);
        QTreeView* tree = treeOf(*folder);
        QVERIFY(toggle(tree, kName, u"A – E"_s));
        click(tree->header()->viewport(), QPoint(filterOf(tree)->cellRect(kDate).left() + 30, 12));   // the frame goes away
        WinPtr pc(new MainWindow(Fm::FilePath::fromUri("computer:///")));
        pc->resize(1100, 600);
        pc->show();
        (void)QTest::qWaitForWindowExposed(pc.get());
        ExplorerComputerPage* page = nullptr;
        QTRY_VERIFY((page = pc->findChild<ExplorerComputerPage*>()) && page->itemCount() == 3);
        QVERIFY(page->setModeId("details"));
        QTest::qWait(200);
        const int pcRight = 14 + page->columnWidths().value(0);
        click(page->viewport(), QPoint(pcRight - 9, 12));
        const auto pcList = [&] {
            auto* p = page->findChild<ExplorerColumnFilterPopup*>();
            return p && p->isVisible() ? p : nullptr;
        };
        QTRY_VERIFY(pcList());
        QVERIFY(check(pcList(), u"A – E"_s));   // (not inside QTRY_VERIFY: it evaluates twice, and the box would be unchecked again)
        QCOMPARE(page->itemCount(), 1);
        pcList()->hide();
        ExplorerFdParts parts;
        parts.resize(800, 500);
        parts.show();
        (void)QTest::qWaitForWindowExposed(&parts);
        parts.setDirectory(dir());
        QTreeView* dialog = nullptr;
        QTRY_VERIFY((dialog = parts.view()->findChild<QTreeView*>()) && dialog->model()->rowCount() == 6);
        QTest::qWait(200);
        QVERIFY(toggle(dialog, kName, u"A – E"_s));
        click(dialog->header()->viewport(), QPoint(filterOf(dialog)->cellRect(kName).right() + 40, 12));
        QCursor::setPos(0, 0);
        QTest::qWait(300);

        const auto titles = [&] {
            return QList<QPair<QWidget*, int>>{{tree->header()->viewport(), filterOf(tree)->cellRect(kName).right()},
                                               {page->viewport(), pcRight},
                                               {dialog->header()->viewport(), filterOf(dialog)->cellRect(kName).right()}};
        };
        const auto marked = [&](bool on, const std::function<bool(const QColor&)>& ink) {
            const auto all = titles();
            for(int i = 0; i < all.size(); ++i) {
                const int n = count(all[i].first, all[i].second, ink);
                if(on ? n < 8 : n != 0) return QString(u"title %1: %2 pixels of the mark"_s.arg(i).arg(n));
            }
            return QString();
        };
        QCOMPARE(marked(false, white), QString());

        app->preferences(u"display"_s);
        PreferencesDialog* preferences = nullptr;
        QTRY_VERIFY([&] {
            const auto tops = QApplication::topLevelWidgets();
            for(QWidget* top : tops) if(auto* p = qobject_cast<PreferencesDialog*>(top); p && p->isVisible()) preferences = p;
            return preferences != nullptr;
        }());
        const QPointer<PreferencesDialog> guard = preferences;
        const auto closeDialog = qScopeGuard([&] { if(guard) delete guard.data(); });
        auto* box = preferences->findChild<QCheckBox*>(u"darkFilterMark"_s);
        QVERIFY(box && box->isVisible() && !box->isChecked());
        const auto apply = [&] {
            auto* b = preferences->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply);
            click(b, b->rect().center());
            QTest::qWait(300);
        };
        click(box, QPoint(8, box->height() / 2));
        QVERIFY(box->isChecked());
        QCOMPARE(marked(false, white), QString());   // waits for Apply, like the rest of the page
        apply();
        QVERIFY(app->settings().darkFilterMark() && conf().contains("DarkFilterMark=true"));
        QCOMPARE(marked(true, white), QString());

        // under the pointer the title is lit (the plate) and the mark stays
        {
            const QRect cell = filterOf(tree)->cellRect(kName);
            const QPoint at(cell.left() + 40, 12);
            folder->activateWindow();
            QCursor::setPos(tree->header()->viewport()->mapToGlobal(at));
            QTest::mouseMove(folder->windowHandle(), folder->mapFromGlobal(tree->header()->viewport()->mapToGlobal(at)));
            QTest::qWait(150);
            const QImage image = onScreen(tree->header()->viewport());
            QVERIFY(image.pixelColor(int((cell.left() + 4.5) * image.devicePixelRatio()), int(4.5 * image.devicePixelRatio())) != explorerContentTokens(true).background);
            QVERIFY(count(tree->header()->viewport(), cell.right(), white) >= 8);
            QCursor::setPos(0, 0);
        }

        // another process of the profile that saves does not undo it
        {
            Settings other;
            other.load(app->settings().profileName());
            QVERIFY(other.darkFilterMark());
            other.setDarkFilterMark(false);
            QVERIFY(other.save());
            QVERIFY(!conf().contains("DarkFilterMark"));
            other.setDarkFilterMark(true);
            QVERIFY(other.save());
            Settings stale;
            stale.load(app->settings().profileName());
            other.setDarkFilterMark(false);
            QVERIFY(other.save());
            QVERIFY(stale.save());
            QVERIFY2(!conf().contains("DarkFilterMark"), "a process that changed nothing wrote its old value back");
        }
        apply();   // nothing was changed in this window: the other process's "off" stays
        QVERIFY(!conf().contains("DarkFilterMark"));

        // light: the mark is there with the option on and off
        for(const bool on : {false, true}) {
            box->setChecked(!on);
            apply();
            box->setChecked(on);
            apply();
            ExplorerTheme::apply(ThemePreference::Light);
            QTest::qWait(300);
            QCOMPARE(marked(true, black), QString());
        }
        ExplorerTheme::apply(ThemePreference::Dark);
        QTest::qWait(300);
        QCOMPARE(marked(true, white), QString());
        click(box, QPoint(8, box->height() / 2));
        apply();
        QCOMPARE(marked(false, white), QString());

        // Reset everything turns it off, in every window at once
        click(box, QPoint(8, box->height() / 2));
        apply();
        QCOMPARE(marked(true, white), QString());
        QVERIFY(ExplorerResetDefaults::run({}).done);
        QVERIFY(!app->settings().darkFilterMark() && !box->isChecked() && !conf().contains("DarkFilterMark"));
        ExplorerTheme::apply(ThemePreference::Dark);
        QTest::qWait(300);
        QCOMPARE(marked(false, white), QString());
    }

    void nothingIsClassifiedWithoutAFilter() {
        const int before = groupCalls();
        auto w = open(dir(), 6);
        w->currentPage()->chdir(fp(other()));
        QTRY_COMPARE(treeOf(*w)->model()->rowCount(), 2);
        write(other() + u"/three.txt"_s, 3);
        QTRY_COMPARE_WITH_TIMEOUT(treeOf(*w)->model()->rowCount(), 3, 8000);
        QCOMPARE(groupCalls(), before);
    }

    void theResultsOfASearch() {
        auto w = open(dir(), 6);
        auto* box = w->findChild<QLineEdit*>(u"explorerSearch"_s);
        QVERIFY(box);
        box->setFocus();
        QTest::keyClicks(box, u"l"_s);
        QTRY_VERIFY(w->currentPage()->searchActive() && w->currentPage()->searchSession()->finished());
        QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
        QTest::qWait(400);
        QTreeView* tree = treeOf(*w);
        QVERIFY(tree && tree->model()->rowCount() > 2);
        QVERIFY(toggle(tree, kType, typeOf(u"a.pdf"_s)));
        QCOMPARE(shown(tree), QStringList({u"lima.pdf"_s, u"zulu.pdf"_s}).filter(u"l"_s));
        box->clear();
        QTRY_VERIFY(!w->currentPage()->searchActive());
        QTRY_COMPARE(treeOf(*w)->model()->rowCount(), 6);
    }

    void theOpenDialog() {
        ExplorerFdParts parts;
        parts.resize(800, 500);
        parts.show();
        (void)QTest::qWaitForWindowExposed(&parts);
        parts.activateWindow();
        parts.setDirectory(dir());
        QTreeView* tree = nullptr;
        QTRY_VERIFY((tree = parts.view()->findChild<QTreeView*>()) && tree->model()->rowCount() == 6);
        QTest::qWait(200);
        QVERIFY(filterOf(tree));
        QVERIFY(toggle(tree, kName, u"A – E"_s));
        QCOMPARE(shown(tree).size(), 3);
        // measured: here (and not in a folder window) the address gets one more piece, the name of the group
        auto* crumb = parts.findChild<QLabel*>(u"explorerFdFilterCrumb"_s);
        QVERIFY(crumb);
        QTRY_VERIFY(crumb->isVisible() && crumb->text().contains(u"A – E"_s));
        QVERIFY(crumb->parentWidget()->rect().contains(crumb->geometry()));
        parts.setDirectory(other());
        QTRY_VERIFY(!crumb->isVisible());
        QTRY_COMPARE(tree->model()->rowCount(), 2);
    }

    void theRecycleBin() {
        if(qEnvironmentVariableIsEmpty("TRASHLIVE_HOME")) QSKIP("runs inside tests/nav/run-trashlive.sh");
        const QString bin = qEnvironmentVariable("XDG_DATA_HOME") + u"/Trash"_s;
        QVERIFY(QDir().mkpath(bin + u"/files"_s) && QDir().mkpath(bin + u"/info"_s));
        const auto put = [&](const QString& name, const QString& from, const QString& when) {
            write(bin + u"/files/"_s + name, 10);
            QFile i(bin + u"/info/"_s + name + u".trashinfo"_s);
            QVERIFY(i.open(QIODevice::WriteOnly));
            i.write(u"[Trash Info]\nPath=%1/%2\nDeletionDate=%3\n"_s.arg(from, name, when).toUtf8());
        };
        const QString today = QDateTime::currentDateTime().toString(u"yyyy-MM-ddTHH:mm:ss"_s);
        put(u"a.txt"_s, u"/home/u/one"_s, today);
        put(u"b.txt"_s, u"/home/u/two"_s, u"2001-02-03T10:00:00"_s);
        WinPtr w(new MainWindow(Fm::FilePath::fromUri("trash:///")));
        w->resize(1100, 600);
        w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(300);
        QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
        QTRY_VERIFY_WITH_TIMEOUT(treeOf(*w) && treeOf(*w)->model()->rowCount() == 2, 30000);   // gvfs takes its time on a loaded machine
        QTest::qWait(500);
        QTreeView* tree = treeOf(*w);
        QVERIFY(toggle(tree, Fm::FolderModel::ColumnFileOwner, u"/home/u/two"_s));
        QCOMPARE(shown(tree), QStringList({u"b.txt"_s}));
        QVERIFY(toggle(tree, Fm::FolderModel::ColumnFileOwner, u"/home/u/two"_s));
        QCOMPARE(shown(tree).size(), 2);
        auto* popup = openList(tree, Fm::FolderModel::ColumnFileDTime);
        QVERIFY(popup);
        QCOMPARE(labels(popup), QStringList({u"Há muito tempo"_s, u"Hoje"_s}));   // oldest first, as measured
        QVERIFY(check(popup, u"Hoje"_s));
        QCOMPARE(shown(tree), QStringList({u"a.txt"_s}));
    }

    void thisPcSortsByItsTitles() {
        WinPtr w(new MainWindow(Fm::FilePath::fromUri("computer:///")));
        w->resize(1100, 600);
        w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        w->activateWindow();
        ExplorerComputerPage* page = nullptr;
        QTRY_VERIFY((page = w->findChild<ExplorerComputerPage*>()) && page->itemCount() == 3);
        QVERIFY(page->setModeId("details"));
        QTest::qWait(200);
        QWidget* vp = page->viewport();
        const auto widths = page->columnWidths();
        const auto title = [&](int i) {
            int x = 14;
            for(int k = 0; k < i; ++k) x += widths.value(k);
            return QPoint(x + 30, 12);
        };
        const auto ids = [&] { return page->visibleIds().join(u' '); };
        QCOMPARE(ids(), u"a m t"_s);
        press(vp, title(2));
        QCOMPARE(page->sortKey(), ExplorerComputerPage::Sort::Name);   // not before it is let go
        release(vp, title(2));
        QTest::qWait(30);
        QCOMPARE(page->sortKey(), ExplorerComputerPage::Sort::TotalSize);
        QCOMPARE(page->sortOrder(), Qt::AscendingOrder);
        QCOMPARE(ids(), u"m t a"_s);
        QTest::qWait(QApplication::doubleClickInterval() + 50);
        click(vp, title(2));
        QCOMPARE(page->sortOrder(), Qt::DescendingOrder);
        QCOMPARE(ids(), u"a t m"_s);
        click(vp, title(3));
        QCOMPARE(page->sortKey(), ExplorerComputerPage::Sort::FreeSpace);
        QCOMPARE(ids(), u"t a m"_s);
        click(vp, title(0));
        QCOMPARE(page->sortKey(), ExplorerComputerPage::Sort::Name);
        QCOMPARE(page->sortOrder(), Qt::AscendingOrder);
        click(vp, title(1));
        QCOMPARE(page->sortKey(), ExplorerComputerPage::Sort::Type);
        // let go somewhere else: nothing changes
        press(vp, title(0));
        release(vp, QPoint(title(0).x(), 200));
        QCOMPARE(page->sortKey(), ExplorerComputerPage::Sort::Type);
    }

    void thisPcFiltersItsDrives() {
        WinPtr w(new MainWindow(Fm::FilePath::fromUri("computer:///")));
        w->resize(1100, 600);
        w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        w->activateWindow();
        ExplorerComputerPage* page = nullptr;
        QTRY_VERIFY((page = w->findChild<ExplorerComputerPage*>()) && page->itemCount() == 3);
        QVERIFY(page->setModeId("details"));
        QTest::qWait(200);
        QWidget* vp = page->viewport();
        const auto widths = page->columnWidths();
        const auto arrow = [&](int i) {   // 15 px before the divider that closes the column
            int x = 14;
            for(int k = 0; k <= i; ++k) x += widths.value(k);
            return QPoint(x - 9, 12);
        };
        const auto popup = [&] {
            auto* p = page->findChild<ExplorerColumnFilterPopup*>();
            return p && p->isVisible() ? p : nullptr;
        };
        const auto key = page->sortKey();
        const auto order = page->sortOrder();
        page->selectAll();
        click(vp, arrow(0));
        QTRY_VERIFY(popup());
        QCOMPARE(page->sortKey(), key);
        QCOMPARE(page->sortOrder(), order);
        QCOMPARE(labels(popup()), QStringList({u"A – E"_s, u"M – R"_s, u"S – Z"_s}));
        QVERIFY(check(popup(), u"M – R"_s));
        QCOMPARE(page->visibleIds(), QStringList({u"m"_s}));
        QCOMPARE(page->selectedIds(), QStringList());
        QVERIFY(check(popup(), u"M – R"_s));
        QCOMPARE(page->itemCount(), 3);
        QVERIFY(check(popup(), u"S – Z"_s));
        QCOMPARE(page->itemCount(), 1);
        QTest::keyClick(popup(), Qt::Key_Escape);
        QTRY_VERIFY(!popup());
        QCOMPARE(page->itemCount(), 3);
        click(vp, arrow(2));
        QTRY_VERIFY(popup());
        QCOMPARE(labels(popup()), QStringList({u"0 - 16 GB"_s, u"16 GB - 80 GB"_s, u"Mais de 80 GB"_s}));
        QTest::keyClick(popup(), Qt::Key_Escape);
        QTRY_VERIFY(!popup());
        click(vp, arrow(3));
        QTRY_VERIFY(popup());
        QCOMPARE(labels(popup()), QStringList({u"0% - 9% livres"_s, u"90% - 100% livres"_s}));
        QTest::keyClick(popup(), Qt::Key_Escape);
        QTRY_VERIFY(!popup());
        click(vp, arrow(0));
        QTRY_VERIFY(popup() && check(popup(), u"A – E"_s));
        // leaving This PC forgets it
        w->currentPage()->chdir(fp(dir()));
        QTRY_VERIFY(!page->isActive());
        w->currentPage()->chdir(Fm::FilePath::fromUri("computer:///"));
        QTRY_COMPARE(page->itemCount(), 3);
    }

    // Release measurement: COLUMNFILTER_BENCH=10000,50000
    void aBigFolder() {
        const QStringList sizes = qEnvironmentVariable("COLUMNFILTER_BENCH").split(u',', Qt::SkipEmptyParts);
        if(sizes.isEmpty()) QSKIP("set COLUMNFILTER_BENCH=10000,50000");
        for(const QString& n : sizes) {
            const int count = n.toInt();
            const QString big = fixture_->filePath(u"big"_s + n);
            QVERIFY(QDir().mkpath(big));
            static const char* const ext[] = {"txt", "pdf", "png", "odt", "zip"};
            for(int i = 0; i < count; ++i) write(big + u"/%1 item %2.%3"_s.arg(QChar(u'a' + i % 26)).arg(i).arg(QLatin1String(ext[i % 5])), i % 3 ? 100 : 40000);
            WinPtr w(new MainWindow(fp(big)));
            w->resize(1100, 700);
            w->show();
            QVERIFY(explorerApplyViewMode(w->currentPage(), "details"));
            QTRY_VERIFY_WITH_TIMEOUT(treeOf(*w) && treeOf(*w)->model()->rowCount() == count, 120000);
            QTest::qWait(1500);
            QTreeView* tree = treeOf(*w);
            auto* filter = filterOf(tree);
            const auto paintNow = [&](QWidget* what) { what->repaint(); QCoreApplication::processEvents(); };
            const auto clock = [&](const char* what, const std::function<void()>& work) {
                QElapsedTimer t;
                t.start();
                work();
                qInfo("%d items: %-28s %6.1f ms", count, what, t.nsecsElapsed() / 1e6);
            };
            for(const auto& [column, what] : {std::pair(kName, "name"), std::pair(kType, "type"), std::pair(kDate, "date"), std::pair(kSize, "size")}) {
                clock(QByteArray(QByteArray("open the list, ") + what).constData(), [&] { filter->open(column); paintNow(filter->popup()); });
                auto* popup = filter->popup();
                QVERIFY(popup && popup->rowCount() > 0);
                clock(QByteArray(QByteArray("check a box, ") + what).constData(), [&] { popup->toggle(0); paintNow(tree->viewport()); });
                clock(QByteArray(QByteArray("uncheck, ") + what).constData(), [&] { popup->toggle(0); paintNow(tree->viewport()); });
                popup->hide();
                QTest::qWait(300);
            }
            tree->selectAll();
            QTest::qWait(500);
            filter->open(kType);
            auto* popup = filter->popup();
            clock("check, everything selected", [&] { popup->toggle(0); paintNow(tree->viewport()); });
            clock("uncheck, a fifth selected", [&] { popup->toggle(0); paintNow(tree->viewport()); });
            popup->hide();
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
    app.settings().load(u"column-filter-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    ColumnFilterTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_columnfilter.moc"
