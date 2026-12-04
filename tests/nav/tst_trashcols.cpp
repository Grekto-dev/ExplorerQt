// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 45: the Recycle Bin shows Explorer's six columns: Name | Original Location | Date Deleted | Size | Item type | Date modified
// (docs/fidelity/trash-columns.md). Real offscreen windows over a PRIVATE bin that ANOTHER process-like writer fills (the test writes the freedesktop
// Trash/files + Trash/info folders directly, like another program would); tests/nav/run-trashlive.sh makes HOME/XDG_DATA_HOME before the private D-Bus
// session starts, so gvfsd-trash serves that bin and never the user's. The test refuses to run anywhere else.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include "explorerdatetime.h"
#include "explorerfolderviews.h"
#include "explorertrashorigins.h"
#include "settings.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QDir>
#include <QHeaderView>
#include <QMenu>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeView>
#include <gio/gio.h>
#include <pwd.h>
#include <time.h>
#include <unistd.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;
using C = Fm::FolderModel;

namespace {
QString trashRoot() { return QString::fromLocal8Bit(qgetenv("XDG_DATA_HOME")) + u"/Trash"_s; }
qint64 threadCpuMs() { timespec ts; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return qint64(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000; }
}   // namespace

class TrashColumnsTest : public QObject {
    Q_OBJECT
    QTemporaryDir fx_{u"/dev/shm/tc-XXXXXX"_s};
    using WinPtr = std::unique_ptr<MainWindow>;
    // gvfsd-trash also lists the trash folders of the OTHER mounted volumes of this machine (read-only here: the test never writes outside its own
    // bin), so the bin can hold items that are not the test's. Every count and every list below looks at the test's own items only.
    static inline QSet<QString> mine_;

    static Settings& st() { return static_cast<Application*>(qApp)->settings(); }
    // what another program writes when it trashes a file: the file, and its .trashinfo with the percent-encoded original path
    // Like trash-cli and the others do it: the info file first, then the file MOVED into files/ (gvfsd-trash expects links and unlinks there, not writes);
    // both are written next to the bin and renamed into place.
    static void putRaw(const QString& name, const QByteArray& info, const QByteArray& content) {
        const QString staging = QString::fromLocal8Bit(qgetenv("XDG_DATA_HOME")) + u"/staging"_s;
        QVERIFY2(QDir().mkpath(trashRoot() + u"/files"_s) && QDir().mkpath(trashRoot() + u"/info"_s) && QDir().mkpath(staging), "private Trash folders");
        mine_.insert(name);
        QFile i(staging + u"/i"_s); QVERIFY(i.open(QIODevice::WriteOnly | QIODevice::Truncate)); i.write(info); i.close();
        QVERIFY(QFile::rename(staging + u"/i"_s, trashRoot() + u"/info/"_s + name + u".trashinfo"_s));
        QFile f(staging + u"/f"_s); QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate)); f.write(content); f.close();
        QVERIFY(QFile::rename(staging + u"/f"_s, trashRoot() + u"/files/"_s + name));
    }
    static void putInTrash(const QString& name, const QByteArray& origPath, const QString& deletionDate = u"2026-12-02T10:00:00"_s, const QByteArray& content = "x") {
        putRaw(name, "[Trash Info]\nPath=" + QUrl::toPercentEncoding(QString::fromUtf8(origPath), "/") + "\nDeletionDate=" + deletionDate.toUtf8() + "\n", content);
    }
    static void takeOutOfTrash(const QString& name) { mine_.remove(name); QFile::remove(trashRoot() + u"/files/"_s + name); QFile::remove(trashRoot() + u"/info/"_s + name + u".trashinfo"_s); }
    static void emptyPrivateBin() {
        mine_.clear();
        for(const QString& sub : {u"files"_s, u"info"_s}) {
            QDir d(trashRoot() + u'/' + sub);
            for(const QString& e : d.entryList(QDir::Files | QDir::NoDotAndDotDot)) d.remove(e);
        }
    }
    static qint64 epochOf(const QString& iso) { return QDateTime::fromString(iso, Qt::ISODate).toSecsSinceEpoch(); }   // gvfs reads a zone-less DeletionDate as local time

    WinPtr open(const QString& where) {
        WinPtr w(new MainWindow(where.contains(u"://"_s) ? Fm::FilePath::fromUri(where.toUtf8().constData()) : Fm::FilePath::fromLocalPath(where.toUtf8().constData())));
        w->resize(1200, 640); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(250);
        return w;
    }
    // the window on the Recycle Bin in Details; the folder has rows once the model holds `rows`
    WinPtr openTrash(int rows) {
        WinPtr w = open(fx_.path());
        w->chdir(Fm::FilePath::fromUri("trash:///"));
        [&] { QTRY_VERIFY_WITH_TIMEOUT(w->currentPage() && explorerIsTrashRoot(w->currentPage()->path()), 6000); }();
        explorerApplyViewMode(w->currentPage(), "details");
        QTest::qWait(250);
        if(rows >= 0) { auto* m = modelOf(*w); [&] { QTRY_COMPARE_WITH_TIMEOUT(ours(m), rows, 10000); }(); }
        return w;
    }
    static QTreeView* treeOf(MainWindow& w) { return qobject_cast<QTreeView*>(w.currentPage()->folderView()->childView()); }
    static ExplorerFolderProxy* modelOf(MainWindow& w) { return qobject_cast<ExplorerFolderProxy*>(treeOf(w)->model()); }
    static int rowNamed(QAbstractItemModel* m, const QString& name) {
        for(int r = 0; r < m->rowCount(); ++r) if(m->index(r, 0).data().toString() == name) return r;
        return -1;
    }
    static int ours(QAbstractItemModel* m) { int n = 0; for(int r = 0; r < m->rowCount(); ++r) n += mine_.contains(m->index(r, 0).data().toString()); return n; }
    static QStringList column(QAbstractItemModel* m, int col) {   // the test's own rows, in the model's order
        QStringList out;
        for(int r = 0; r < m->rowCount(); ++r) if(mine_.contains(m->index(r, 0).data().toString())) out << m->index(r, col).data().toString();
        return out;
    }
    static QStringList names(QAbstractItemModel* m) { return column(m, 0); }
    // the visible sections in visual order, by logical id
    static QList<int> visibleColumns(QTreeView* t) {
        QList<int> out;
        for(int v = 0; v < t->header()->count(); ++v) { const int l = t->header()->logicalIndex(v); if(!t->header()->isSectionHidden(l)) out << l; }
        return out;
    }
    static QPoint dividerOf(QHeaderView* h, int logical) { return QPoint(h->sectionViewportPosition(logical) + h->sectionSize(logical) - 1, h->height() / 2); }
    static void drag(QWidget* target, QPoint from, QPoint to, int steps = 6) {
        const QPoint origin = target->mapToGlobal(QPoint(0, 0));
        const auto ev = [&](QEvent::Type t, QPoint p, Qt::MouseButton b, Qt::MouseButtons bs) { QMouseEvent e(t, QPointF(p), QPointF(origin + p), b, bs, Qt::NoModifier); QApplication::sendEvent(target, &e); };
        ev(QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        for(int i = 1; i <= steps; ++i) { ev(QEvent::MouseMove, from + (to - from) * i / steps, Qt::NoButton, Qt::LeftButton); QCoreApplication::processEvents(); }
        ev(QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton);
    }
    static void dragDivider(QTreeView* t, int logical, int dx) { QWidget* vp = t->header()->viewport(); const QPoint p = dividerOf(t->header(), logical); drag(vp, p, p + QPoint(dx, 0)); }
    void restart(WinPtr& w) {
        w.reset();
        QCoreApplication::processEvents();
        ExplorerFolderViews::instance()->reload();
        st().load(st().profileName());
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fx_.isValid());
        // wake gvfsd-trash (dbus-activated, ~1 s idle, 25 s on a loaded machine) before the first slot's waits start
        GFile* gf = g_file_new_for_uri("trash:///");
        GFileInfo* info = g_file_query_info(gf, G_FILE_ATTRIBUTE_TRASH_ITEM_COUNT, G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
        if(info) g_object_unref(info);
        g_object_unref(gf);
        QFile f(fx_.path() + u"/plain.txt"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x");
    }
    void init() { emptyPrivateBin(); ExplorerFolderViews::instance()->clear(); }
    void cleanup() { emptyPrivateBin(); }

    // the six columns, in Explorer's order, with Explorer's widths (VM: header dividers of the Recycle Bin) and names
    void theHeaderHasTheSixColumnsOfTheLixeira() {
        putInTrash(u"a.txt"_s, "/home/u/Docs/a.txt");
        putInTrash(u"b.txt"_s, "/home/u/b.txt");
        auto w = openTrash(2);
        QTreeView* t = treeOf(*w);
        QCOMPARE(visibleColumns(t), (QList<int>{C::ColumnFileName, C::ColumnFileOwner, C::ColumnFileDTime, C::ColumnFileSize, C::ColumnFileType, C::ColumnFileMTime}));
        QAbstractItemModel* m = t->model();
        const auto title = [&](int logical) { return m->headerData(logical, Qt::Horizontal, Qt::DisplayRole).toString(); };
        QCOMPARE(title(C::ColumnFileName), u"Name"_s);                 // no catalogue installed: the English sources (the pt_BR ones are in the i18n tests)
        QCOMPARE(title(C::ColumnFileOwner), u"Local Original"_s);
        QCOMPARE(title(C::ColumnFileDTime), u"Data de Exclusão"_s);
        QCOMPARE(title(C::ColumnFileSize), u"Size"_s);
        QCOMPARE(title(C::ColumnFileType), u"Tipo de item"_s);
        QCOMPARE(title(C::ColumnFileMTime), u"Date modified"_s);
        const QList<int> want{226, 240, 160, 80, 120, 144};
        const QList<int> ids{C::ColumnFileName, C::ColumnFileOwner, C::ColumnFileDTime, C::ColumnFileSize, C::ColumnFileType, C::ColumnFileMTime};
        for(int i = 0; i < ids.size(); ++i) QVERIFY2(qAbs(t->header()->sectionSize(ids.at(i)) - want.at(i)) <= 1, qPrintable(u"section %1 is %2 px, Explorer's is %3"_s.arg(ids.at(i)).arg(t->header()->sectionSize(ids.at(i))).arg(want.at(i))));
        // an ordinary folder keeps its own order, names and hidden columns
        w->chdir(Fm::FilePath::fromLocalPath(fx_.path().toUtf8().constData()));
        QTRY_VERIFY_WITH_TIMEOUT(!explorerIsTrashRoot(w->currentPage()->path()) && treeOf(*w) && modelOf(*w)->rowCount() == 1, 6000);
        explorerApplyViewMode(w->currentPage(), "details");
        QTest::qWait(300);
        QCOMPARE(visibleColumns(treeOf(*w)), (QList<int>{C::ColumnFileName, C::ColumnFileMTime, C::ColumnFileType, C::ColumnFileSize}));
        QCOMPARE(modelOf(*w)->headerData(C::ColumnFileType, Qt::Horizontal).toString(), u"Type"_s);
        QVERIFY2(modelOf(*w)->trashOrigins() == nullptr, "an ordinary folder has no enumerator");
    }

    // accents, spaces, percent-encoded characters, an item that sat in the root, an item without a recorded path
    void theValuesAreRight() {
        const QString d1 = u"2026-12-02T10:41:00"_s, d2 = u"2026-12-01T23:05:30"_s;
        putInTrash(u"Relatório ação.txt"_s, QStringLiteral("/home/u/Documentos com espaço/Relatório ação.txt").toUtf8(), d1, "12345");
        putInTrash(u"c100.txt"_s, "/tmp/100% sure/#x?/c100.txt", d2);
        putInTrash(u"raiz.txt"_s, "/raiz.txt", d1);
        putRaw(u"semcaminho.txt"_s, "[Trash Info]\nDeletionDate=2026-12-02T10:41:00\n", "x");   // an info file without a Path= line (another program's): nothing to show
        auto w = openTrash(4);
        auto* m = modelOf(*w);
        QTRY_VERIFY_WITH_TIMEOUT(m->trashOrigins() && m->trashOrigins()->isLoaded(), 8000);
        const auto text = [&](const QString& n, int col) { const int r = rowNamed(m, n); return r < 0 ? QStringLiteral("<no row>") : m->index(r, col).data().toString(); };
        QTRY_COMPARE_WITH_TIMEOUT(text(u"Relatório ação.txt"_s, C::ColumnFileOwner), u"/home/u/Documentos com espaço"_s, 4000);
        QCOMPARE(text(u"Relatório ação.txt"_s, C::ColumnFileDTime), explorerDateText(epochOf(d1)));
        QCOMPARE(text(u"c100.txt"_s, C::ColumnFileOwner), u"/tmp/100% sure/#x?"_s);
        QCOMPARE(text(u"c100.txt"_s, C::ColumnFileDTime), explorerDateText(epochOf(d2)));
        QCOMPARE(text(u"raiz.txt"_s, C::ColumnFileOwner), u"/"_s);
        QCOMPARE(text(u"Relatório ação.txt"_s, C::ColumnFileSize), explorerSizeText(5));
        QTRY_VERIFY_WITH_TIMEOUT(rowNamed(m, u"semcaminho.txt"_s) >= 0, 4000);
        QCOMPARE(text(u"semcaminho.txt"_s, C::ColumnFileOwner), QString());   // no recorded path: an empty cell (and it does not loop asking again)
        const int runs = m->trashOrigins()->runsStarted();
        QTest::qWait(900);
        QCOMPARE(m->trashOrigins()->runsStarted(), runs);
        // a column's text is never taken from libfm's own owner / group: the user name of the files must not leak into "Local Original"
        const struct passwd* pw = getpwuid(getuid());
        QVERIFY(!pw || text(u"raiz.txt"_s, C::ColumnFileOwner) != QString::fromLocal8Bit(pw->pw_name));
    }

    // "Local Original" sorts by text (case-insensitive, natural), "Data de Exclusão" by date; both ways; persisted per folder
    void sortingFollowsTheTextAndTheDate() {
        putInTrash(u"n1.txt"_s, "/home/u/b/n1.txt", u"2026-12-03T10:00:00"_s);
        putInTrash(u"n2.txt"_s, "/home/u/A/n2.txt", u"2026-12-01T10:00:00"_s);
        putInTrash(u"n3.txt"_s, "/home/u/dir10/n3.txt", u"2026-12-02T10:00:00"_s);
        putInTrash(u"n4.txt"_s, "/home/u/dir9/n4.txt", u"2026-12-04T10:00:00"_s);
        putInTrash(u"n5.txt"_s, "/home/u/b/n5.txt", u"2026-11-30T10:00:00"_s);   // same folder as n1: the name breaks the tie
        auto w = openTrash(5);
        auto* m = modelOf(*w);
        QTRY_VERIFY_WITH_TIMEOUT(m->trashOrigins() && m->trashOrigins()->isLoaded(), 8000);
        QTRY_VERIFY2_WITH_TIMEOUT(!column(m, C::ColumnFileOwner).contains(QString()) && m->trashOrigins()->size() >= 5, qPrintable(u"origins: %1 names, %2 runs, running %3; texts %4"_s.arg(m->trashOrigins()->size()).arg(m->trashOrigins()->runsStarted()).arg(m->trashOrigins()->isRunning()).arg(column(m, C::ColumnFileOwner).join(u'|'))), 4000);
        w->currentPage()->sort(C::ColumnFileOwner, Qt::AscendingOrder);
        QTRY_COMPARE_WITH_TIMEOUT(names(m), (QStringList{u"n2.txt"_s, u"n1.txt"_s, u"n5.txt"_s, u"n4.txt"_s, u"n3.txt"_s}), 4000);   // A < b < dir9 < dir10 (natural)
        w->currentPage()->sort(C::ColumnFileOwner, Qt::DescendingOrder);
        QTRY_COMPARE_WITH_TIMEOUT(names(m), (QStringList{u"n3.txt"_s, u"n4.txt"_s, u"n5.txt"_s, u"n1.txt"_s, u"n2.txt"_s}), 4000);   // exactly the reverse (the tie of /home/u/b too)
        w->currentPage()->sort(C::ColumnFileDTime, Qt::AscendingOrder);
        QTRY_COMPARE_WITH_TIMEOUT(names(m), (QStringList{u"n5.txt"_s, u"n2.txt"_s, u"n3.txt"_s, u"n1.txt"_s, u"n4.txt"_s}), 4000);
        w->currentPage()->sort(C::ColumnFileDTime, Qt::DescendingOrder);
        QTRY_COMPARE_WITH_TIMEOUT(names(m), (QStringList{u"n4.txt"_s, u"n1.txt"_s, u"n3.txt"_s, u"n2.txt"_s, u"n5.txt"_s}), 4000);
        // the choice is the folder's (folder-views.json), like in any other folder
        w->currentPage()->sort(C::ColumnFileOwner, Qt::DescendingOrder);
        const auto stored = ExplorerFolderViews::instance()->lookup(u"trash:///"_s);
        QVERIFY(stored && stored->sortColumn == C::ColumnFileOwner && stored->sortOrder == int(Qt::DescendingOrder));
        // the Sort menu of the Recycle Bin names them as Explorer does; an ordinary folder keeps the libfm ones
        QTest::qWait(300);
        QAction* owner = w->findChild<QAction*>(u"actionByOwner"_s);
        QAction* dtime = w->findChild<QAction*>(u"actionByDTime"_s);
        QVERIFY(owner && dtime);
        QCOMPARE(owner->text(), u"Local Original"_s);
        QCOMPARE(dtime->text(), u"Data de Exclusão"_s);
        QVERIFY(dtime->isVisible());
        QVERIFY(owner->isChecked());
        w->chdir(Fm::FilePath::fromLocalPath(fx_.path().toUtf8().constData()));
        QTRY_VERIFY_WITH_TIMEOUT(!explorerIsTrashRoot(w->currentPage()->path()), 6000);
        QTest::qWait(400);
        QVERIFY2(owner->text() != u"Local Original"_s, "an ordinary folder is sorted by Proprietário, not by Local Original");
    }

    // another program trashes a file while the Recycle Bin is open: the new row shows its folder within a moment, and sits where the sort puts it
    void anItemThatArrivesLaterGetsItsLocation() {
        putInTrash(u"first.txt"_s, "/home/u/m/first.txt");
        auto w = openTrash(1);
        auto* m = modelOf(*w);
        QTRY_VERIFY_WITH_TIMEOUT(m->trashOrigins() && m->trashOrigins()->isLoaded(), 8000);
        w->currentPage()->sort(C::ColumnFileOwner, Qt::AscendingOrder);
        QTRY_COMPARE_WITH_TIMEOUT(m->index(rowNamed(m, u"first.txt"_s), C::ColumnFileOwner).data().toString(), u"/home/u/m"_s, 4000);
        const int runs = m->trashOrigins()->runsStarted();
        putInTrash(u"late.txt"_s, "/home/u/a/late.txt");
        QTRY_COMPARE_WITH_TIMEOUT(ours(m), 2, 10000);
        QTRY_COMPARE_WITH_TIMEOUT(m->index(rowNamed(m, u"late.txt"_s), C::ColumnFileOwner).data().toString(), u"/home/u/a"_s, 6000);
        QVERIFY2(m->trashOrigins()->runsStarted() > runs, "the new item asked for one more enumeration");
        QTRY_COMPARE_WITH_TIMEOUT(names(m), (QStringList{u"late.txt"_s, u"first.txt"_s}), 4000);   // /home/u/a sorts before /home/u/m
        // a burst of new items is one more answer, not one per item
        const int before = m->trashOrigins()->runsStarted();
        for(int i = 0; i < 30; ++i) putInTrash(u"burst%1.txt"_s.arg(i), QByteArray("/home/u/z/burst") + QByteArray::number(i) + ".txt");
        QTRY_COMPARE_WITH_TIMEOUT(ours(m), 32, 15000);
        QTRY_VERIFY_WITH_TIMEOUT(column(m, C::ColumnFileOwner).count(u"/home/u/z"_s) == 30, 8000);
        QVERIFY2(m->trashOrigins()->runsStarted() - before <= 6, qPrintable(u"%1 enumerations for a burst of 30"_s.arg(m->trashOrigins()->runsStarted() - before)));
    }

    // an empty Recycle Bin: the header is there, nothing is listed, the enumeration ends, nothing is asked again and again
    void anEmptyLixeiraStillHasItsHeader() {
        auto w = openTrash(0);
        QTreeView* t = treeOf(*w);
        QCOMPARE(visibleColumns(t), (QList<int>{C::ColumnFileName, C::ColumnFileOwner, C::ColumnFileDTime, C::ColumnFileSize, C::ColumnFileType, C::ColumnFileMTime}));
        auto* m = modelOf(*w);
        QTRY_VERIFY_WITH_TIMEOUT(m->trashOrigins() && m->trashOrigins()->isLoaded() && !m->trashOrigins()->isRunning(), 8000);
        QCOMPARE(m->trashOrigins()->size(), m->rowCount());   // whatever other volumes' bins hold, nothing of the test's
        QCOMPARE(ours(m), 0);
        QTest::qWait(600);
        QCOMPARE(m->trashOrigins()->runsStarted(), 1);
    }

    // restoring (what "Restaurar" does to the folders) removes the row; the others keep their text
    void aRestoredItemLeavesAndTheOthersKeepTheirValues() {
        putInTrash(u"keep.txt"_s, "/home/u/keep/keep.txt");
        putInTrash(u"gone.txt"_s, "/home/u/gone/gone.txt");
        auto w = openTrash(2);
        auto* m = modelOf(*w);
        QTRY_VERIFY_WITH_TIMEOUT(!column(m, C::ColumnFileOwner).contains(QString()), 6000);
        QStringList both = column(m, C::ColumnFileOwner);
        both.sort();
        QCOMPARE(both, (QStringList{u"/home/u/gone"_s, u"/home/u/keep"_s}));
        takeOutOfTrash(u"gone.txt"_s);
        QTRY_COMPARE_WITH_TIMEOUT(ours(m), 1, 10000);
        QCOMPARE(names(m), (QStringList{u"keep.txt"_s}));
        QCOMPARE(m->index(rowNamed(m, u"keep.txt"_s), C::ColumnFileOwner).data().toString(), u"/home/u/keep"_s);
        // and the real "Restaurar" path of the app: Fm::FileOperation is out of this test (it asks libfm), the folders above are what it changes
    }

    // widths, order and hidden columns of the Recycle Bin are remembered per folder, in a default set of their own, and never leak into the other folders
    void theLixeiraColumnsAreRememberedAndDoNotChangeTheOtherFolders() {
        putInTrash(u"a.txt"_s, "/home/u/a.txt");
        putInTrash(u"b.txt"_s, "/home/u/b.txt");
        auto* store = ExplorerFolderViews::instance();
        const auto before = store->defaultColumns(u"details"_s);
        auto w = openTrash(2);
        QTreeView* t = treeOf(*w);
        const int owner = t->header()->sectionSize(C::ColumnFileOwner);
        dragDivider(t, C::ColumnFileOwner, +60);
        QTRY_VERIFY_WITH_TIMEOUT(qAbs(t->header()->sectionSize(C::ColumnFileOwner) - (owner + 60)) <= 2, 2000);
        // move "Data de Exclusão" before "Local Original", as a drag of its header would
        t->header()->moveSection(t->header()->visualIndex(C::ColumnFileDTime), t->header()->visualIndex(C::ColumnFileOwner));
        QTest::qWait(500);
        store->flush();
        const auto saved = store->columnsFor(u"trash:///"_s);
        QVERIFY(saved);
        QCOMPARE(saved->order.mid(0, 3), (QList<int>{C::ColumnFileName, C::ColumnFileDTime, C::ColumnFileOwner}));
        QVERIFY(qAbs(saved->widths.value(C::ColumnFileOwner) - (owner + 60)) <= 2);
        QVERIFY2(!store->defaultColumns(u"trash"_s).isEmpty(), "the Lixeira keeps its own default set");
        QCOMPARE(store->defaultColumns(u"details"_s), before);   // the other folders' default is untouched
        const int ownerNow = t->header()->sectionSize(C::ColumnFileOwner);
        restart(w);
        w = openTrash(2);
        t = treeOf(*w);
        QCOMPARE(visibleColumns(t).mid(0, 3), (QList<int>{C::ColumnFileName, C::ColumnFileDTime, C::ColumnFileOwner}));
        QVERIFY2(qAbs(t->header()->sectionSize(C::ColumnFileOwner) - ownerNow) <= 2, qPrintable(u"restored %1, saved %2"_s.arg(t->header()->sectionSize(C::ColumnFileOwner)).arg(ownerNow)));
        // an ordinary folder opened after that has the Windows order and none of the Recycle Bin's
        w->chdir(Fm::FilePath::fromLocalPath(fx_.path().toUtf8().constData()));
        QTRY_VERIFY_WITH_TIMEOUT(!explorerIsTrashRoot(w->currentPage()->path()) && treeOf(*w) && modelOf(*w)->rowCount() == 1, 6000);
        explorerApplyViewMode(w->currentPage(), "details");
        QTest::qWait(300);
        QCOMPARE(visibleColumns(treeOf(*w)), (QList<int>{C::ColumnFileName, C::ColumnFileMTime, C::ColumnFileType, C::ColumnFileSize}));
        // hiding a Recycle Bin column hides it there only
        w->chdir(Fm::FilePath::fromUri("trash:///"));
        QTRY_VERIFY_WITH_TIMEOUT(explorerIsTrashRoot(w->currentPage()->path()) && ours(modelOf(*w)) == 2, 6000);
        explorerApplyViewMode(w->currentPage(), "details");
        QTest::qWait(300);
        t = treeOf(*w);
        const QString title = t->model()->headerData(C::ColumnFileSize, Qt::Horizontal, Qt::DisplayRole).toString();
        QTimer::singleShot(150, qApp, [title] {
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!menu) return;
            for(QAction* a : menu->actions()) if(a->text() == title) { a->trigger(); break; }
            menu->close();
        });
        Q_EMIT t->header()->customContextMenuRequested(QPoint(5, 5));
        QTest::qWait(300);
        QVERIFY(!visibleColumns(t).contains(C::ColumnFileSize));
        w->chdir(Fm::FilePath::fromLocalPath(fx_.path().toUtf8().constData()));
        QTRY_VERIFY_WITH_TIMEOUT(!explorerIsTrashRoot(w->currentPage()->path()) && treeOf(*w) && modelOf(*w)->rowCount() == 1, 6000);
        explorerApplyViewMode(w->currentPage(), "details");
        QTest::qWait(300);
        QVERIFY2(visibleColumns(treeOf(*w)).contains(C::ColumnFileSize), "Tamanho stays visible in an ordinary folder");
        QCOMPARE(store->defaultColumns(u"details"_s).hidden, before.hidden);
    }

    // 20 000 items: the enumeration is batched (no callback holds the GUI thread for long), cheap in CPU, and the sort by the column is a few
    // integer compares per pair, not a string compare
    void twentyThousandItems() {
        const int n = 20000;
        const QString files = trashRoot() + u"/files"_s, info = trashRoot() + u"/info"_s;
        const QString staging = QString::fromLocal8Bit(qgetenv("XDG_DATA_HOME")) + u"/staging"_s;
        QVERIFY(QDir().mkpath(files) && QDir().mkpath(info) && QDir().mkpath(staging));
        for(int i = 0; i < n; ++i) {
            const QString name = u"item%1.dat"_s.arg(i, 5, 10, QLatin1Char('0'));
            mine_.insert(name);
            QFile t(staging + u"/i"_s); QVERIFY(t.open(QIODevice::WriteOnly | QIODevice::Truncate));
            t.write(QByteArray("[Trash Info]\nPath=/home/u/pasta%20") + QByteArray::number(i % 37) + "/" + name.toUtf8() + "\nDeletionDate=2026-12-02T10:00:00\n"); t.close();
            QVERIFY(QFile::rename(staging + u"/i"_s, info + u'/' + name + u".trashinfo"_s));
            QFile f(staging + u"/f"_s); QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate)); f.close();
            QVERIFY(QFile::rename(staging + u"/f"_s, files + u'/' + name));
        }
        auto w = openTrash(-1);
        auto* m = modelOf(*w);
        QElapsedTimer phase; phase.start();
        QTRY_VERIFY_WITH_TIMEOUT(m->rowCount() >= n, 120000);   // (counting the test's own rows is O(n) data() calls: once, not per poll)
        qInfo("20k: rows after %lld ms", phase.elapsed());
        QCOMPARE(ours(m), n);
        QTRY_VERIFY_WITH_TIMEOUT(m->trashOrigins() && m->trashOrigins()->isLoaded() && !m->trashOrigins()->isRunning() && m->trashOrigins()->size() >= n, 60000);
        qInfo("20k: first enumeration done after %lld ms (%d runs)", phase.elapsed(), m->trashOrigins()->runsStarted());
        auto* o = m->trashOrigins();
        // measured runs with the rows already there: the GUI thread keeps turning (10 ms heartbeat) while they run. Best of three: a loaded machine
        // stalls the loop for reasons of its own, a synchronous enumeration (0.3 s idle) would stall every run.
        qint64 bestGap = 1 << 30, cbCpuMs = 0, maxCallbackMs = 0, threadMs = 0, wallMs = 0, controlGap = 1 << 30, controlCpuMs = 0;
        for(int run = 0; run < 3; ++run) {   // the control: the same heartbeat over an idle half second (what this machine / this 20 000-row view stalls by itself)
            QElapsedTimer clock; clock.start();
            qint64 last = 0, maxGap = 0;
            QTimer beat; beat.setInterval(10);
            QObject::connect(&beat, &QTimer::timeout, [&] { const qint64 now = clock.elapsed(); maxGap = qMax(maxGap, now - last); last = now; });
            const qint64 cpu0 = threadCpuMs();
            beat.start();
            QTest::qWait(700);
            beat.stop();
            if(maxGap < controlGap) { controlGap = maxGap; controlCpuMs = threadCpuMs() - cpu0; }
        }
        for(int run = 0; run < 3; ++run) {
            QElapsedTimer clock; clock.start();
            qint64 last = 0, maxGap = 0;
            QTimer beat; beat.setInterval(10);
            QObject::connect(&beat, &QTimer::timeout, [&] { const qint64 now = clock.elapsed(); maxGap = qMax(maxGap, now - last); last = now; });
            const qint64 cpuBefore = o->callbackCpuNs(), cpu0 = threadCpuMs();
            beat.start();
            o->start();
            QTRY_VERIFY_WITH_TIMEOUT(!o->isRunning(), 60000);
            beat.stop();
            if(maxGap < bestGap) { bestGap = maxGap; wallMs = clock.elapsed(); threadMs = threadCpuMs() - cpu0; cbCpuMs = (o->callbackCpuNs() - cpuBefore) / 1000000; }
            maxCallbackMs = qMax<qint64>(maxCallbackMs, o->callbackMaxCpuNs() / 1000000);
        }
        qInfo("20k enumeration (best of 3): wall %lld ms, callbacks %lld ms CPU (longest of all %lld ms), GUI thread %lld ms CPU, max heartbeat gap %lld ms; idle control: gap %lld ms, GUI thread %lld ms CPU in 700 ms", wallMs, cbCpuMs, maxCallbackMs, threadMs, bestGap, controlGap, controlCpuMs);
        QVERIFY2(maxCallbackMs < 60, qPrintable(u"one callback took %1 ms of the GUI thread"_s.arg(maxCallbackMs)));
        QVERIFY2(cbCpuMs < 1500, qPrintable(u"the enumeration cost %1 ms of CPU"_s.arg(cbCpuMs)));
        QVERIFY2(bestGap < qMax<qint64>(100, controlGap) + 100, qPrintable(u"the event loop stalled %1 ms in the best of three runs while the enumeration ran (idle: %2 ms)"_s.arg(bestGap).arg(controlGap)));
        // sorting by the column
        QElapsedTimer sorting; sorting.start();
        const qint64 s0 = threadCpuMs();
        w->currentPage()->sort(C::ColumnFileOwner, Qt::AscendingOrder);
        QTRY_VERIFY_WITH_TIMEOUT(m->sortColumn() == C::ColumnFileOwner, 5000);
        qInfo("20k sort by Local Original: %lld ms wall, %lld ms thread CPU", sorting.elapsed(), threadCpuMs() - s0);
        QVERIFY2(threadCpuMs() - s0 < 8000, "sorting 20 000 items by Local Original must stay cheap");
        const QStringList sorted = names(m), texts = column(m, C::ColumnFileOwner);
        QVERIFY2(texts.count(QString()) == 0, qPrintable(u"%1 of %2 rows have no Local Original (table %3 names, %4 runs, sort column %5)"_s.arg(texts.count(QString())).arg(texts.size()).arg(o->size()).arg(o->runsStarted()).arg(m->sortColumn())));
        QCOMPARE(texts.first(), u"/home/u/pasta 0"_s);
        QCOMPARE(texts.last(), u"/home/u/pasta 36"_s);
        QCOMPARE(sorted.first(), u"item00000.dat"_s);                    // the tie inside one folder: by name
        QCOMPARE(sorted.last(), u"item19979.dat"_s);                     // 36 + 37 * 539, the last of the last folder
    }
};

int main(int argc, char** argv) {
    // The private bin must be the one gvfsd-trash serves (see tests/nav/run-trashlive.sh): anything else = refuse (the real bin must never be touched).
    const QByteArray iso = qgetenv("TRASHLIVE_HOME");
    const passwd* pw = getpwuid(getuid());
    const QByteArray bus = qgetenv("DBUS_SESSION_BUS_ADDRESS");
    const bool ok = !iso.isEmpty() && qgetenv("HOME") == iso && qgetenv("XDG_DATA_HOME").startsWith(QByteArray(iso).append('/')) && !bus.isEmpty()
                    && bus != qgetenv("TRASHLIVE_INHERITED_BUS") && (!pw || iso != QByteArray(pw->pw_dir));
    if(!ok) {
        fprintf(stderr, "tst_trashcols: refusing to run outside tests/nav/run-trashlive.sh (HOME, XDG_DATA_HOME and the D-Bus session must be the private ones)\n");
        return 2;
    }
    qunsetenv("EXPLORER_ICON_SET");
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"trashcols-test"_s);
    // The app sorts by the chosen language's collation; under the C locale (what a bare CTest session has) QCollator has no numeric mode at all: pin one.
    QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
    const QByteArray folderConfig = QByteArray(iso) + "/folders.conf";
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    TrashColumnsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_trashcols.moc"
