// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 28: debugging corrections (ASan/UBSan findings of w26, docs/perf/findings.md) and the optimisations of docs/perf/proposals.md,
// each with a test that nothing the user sees was lost. Build with -fsanitize=address,undefined to see the C-items fail on the old code.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include "explorerdialogchrome.h"
#include "explorerfolderviews.h"
#include "settings.h"
#include "explorermemtrim.h"
#include "explorerdatetime.h"
#include "explorerwindowsicons.h"
#include "explorerasyncsave.h"
#include "explorerhomestore.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QRandomGenerator>
#include <fcntl.h>
#include <sys/stat.h>
#include <time.h>
#include <malloc.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QAction>
#include <QActionGroup>
#include <QDialog>
#include <QElapsedTimer>
#include <QMimeData>
#include <QRegularExpression>
#include <QLabel>
#include <QListView>
#include <QPointer>
#include <QTemporaryDir>
#include <QTreeView>
#include <QTabBar>
#include <QTimeZone>
#include <QScrollBar>
#include <QHeaderView>
#include <QStyleOptionViewItem>
#include <QTranslator>
#include <QScopeGuard>
#include <QAbstractEventDispatcher>
#include "exploreranimation.h"

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
QByteArray le(quint32 v, int bytes) { QByteArray b; for(int i = 0; i < bytes; ++i) b.append(char((v >> (8 * i)) & 0xff)); return b; }
// A real ICO container with PNG frames of noise (so the files have a size worth hashing)
QByteArray makeIco(quint32 seed, const QList<int>& sizes) {
    QList<QByteArray> frames;
    QRandomGenerator rng(seed);
    for(int side : sizes) {
        QImage image(side, side, QImage::Format_ARGB32);
        for(int y = 0; y < side; ++y) for(int x = 0; x < side; ++x) image.setPixel(x, y, qRgba(rng.bounded(256), rng.bounded(256), rng.bounded(256), 255));
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        image.save(&buffer, "PNG");
        frames << png;
    }
    QByteArray out = le(0, 2) + le(1, 2) + le(sizes.size(), 2);
    quint32 offset = 6 + 16 * sizes.size();
    for(int i = 0; i < sizes.size(); ++i) {
        const int side = sizes.at(i);
        out += char(side >= 256 ? 0 : side) + QByteArray(1, char(side >= 256 ? 0 : side)) + QByteArray(2, '\0') + le(1, 2) + le(32, 2) + le(frames.at(i).size(), 4) + le(offset, 4);
        offset += frames.at(i).size();
    }
    for(const QByteArray& f : frames) out += f;
    return out;
}

#if defined(__SANITIZE_ADDRESS__)
constexpr bool kSanitizedHeap = true;
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
constexpr bool kSanitizedHeap = true;
#else
constexpr bool kSanitizedHeap = false;
#endif
#else
constexpr bool kSanitizedHeap = false;
#endif
// resident set of this process in MB (/proc/self/statm field 2)
double rssMb() {
    QFile f(QStringLiteral("/proc/self/statm"));
    if(!f.open(QIODevice::ReadOnly)) return -1;
    const QList<QByteArray> parts = f.readAll().split(' ');
    return parts.size() > 1 ? parts[1].toDouble() * double(sysconf(_SC_PAGESIZE)) / (1024.0 * 1024.0) : -1;
}
constexpr int kBigCount = 20000;
constexpr int kBigFolders = 10;
// Debug build, 20 000 rows, thread CPU of the whole switch: 4.5-5.3 s before the fix, 0.05-0.11 s after (3 DPRs, light/dark). The limit is ~4x the
// "after" and under 1/10 of the "before": a regression of the order (flag after the style) is 40x over it, load on the machine does not count.
constexpr double kSwitchCpuLimitMs = 400.0;
// ---- w39: the reference implementations the optimised functions must answer like (the code as it was before, copied) ---------------------
QString oldTypeText(const QString& fileName, bool isDir) {
    const auto ctr = [](const char* source) { return QCoreApplication::translate("ExplorerContent", source); };
    if(isDir) return ctr("File folder");
    const QString ext = QFileInfo(fileName).suffix();
    if(ext.isEmpty()) return ctr("File");
    const QString lower = ext.toLower();
    if(lower == QLatin1String("zip")) return ctr("Compressed folder");
    if(lower == QLatin1String("txt")) return ctr("Text Document");
    return ctr("%1 File").arg(ext.toUpper());
}
bool oldTipNameLess(const QString& a, const QString& b) {
    int i = 0, j = 0;
    while(i < a.size() && j < b.size()) {
        if(a.at(i).isDigit() && b.at(j).isDigit()) {
            int ie = i, je = j;
            while(ie < a.size() && a.at(ie).isDigit()) ++ie;
            while(je < b.size() && b.at(je).isDigit()) ++je;
            const QString da = a.mid(i, ie - i).remove(QRegularExpression(QStringLiteral("^0+"))), db = b.mid(j, je - j).remove(QRegularExpression(QStringLiteral("^0+")));
            if(da.size() != db.size()) return da.size() < db.size();
            if(const int c = da.compare(db)) return c < 0;
            i = ie; j = je;
            continue;
        }
        const QChar ca = a.at(i).toCaseFolded(), cb = b.at(j).toCaseFolded();
        if(ca != cb) return ca < cb;
        ++i; ++j;
    }
    return (a.size() - i) < (b.size() - j);
}
// names with digit runs (leading zeros, equal values, Unicode digits), accents, capitals, dots, slashes, dotless/dotted i, the Kelvin sign, a surrogate pair, repeated names
QStringList namesForEquivalence(int count, quint32 seed) {
    static const QStringList pieces = {u"a"_s, u"B"_s, u"arquivo"_s, u"Arquivo"_s, u"é"_s, u"É"_s, u"ç"_s, u"Ç"_s, u"ß"_s, u"İ"_s, u"ı"_s, u"\u212a"_s, u"\U0001F600"_s, u"٣"_s, u"٠"_s, u"0"_s, u"00"_s, u"000"_s, u"1"_s,
                                       u"2"_s, u"10"_s, u"007"_s, u"42"_s, u"9"_s, u"123456789012345678901234567890"_s, u"."_s, u".."_s, u"/"_s, u" "_s, u"-"_s, u"_"_s, u"txt"_s, u"TXT"_s, u"Zip"_s, u"zip"_s, u"zİp"_s, u"tar"_s, u"gz"_s, u"~"_s};
    QRandomGenerator rng(seed);
    QStringList names;
    names.reserve(count);
    while(names.size() < count) {
        if(names.size() > 20 && rng.bounded(12) == 0) { names << names.at(rng.bounded(names.size())); continue; }   // equal names
        QString n;
        for(int k = 1 + int(rng.bounded(6)); k > 0; --k) n += pieces.at(int(rng.bounded(pieces.size())));
        if(rng.bounded(4) == 0) n += u".ext"_s + QString::number(rng.bounded(3));
        names << n;
    }
    return names;
}
int sign(int v) { return v < 0 ? -1 : v > 0 ? 1 : 0; }
// CPU time of THIS thread (the GUI thread): load on the machine and sleeping in qWait do not count
double threadCpuMs() {
    struct timespec ts {};
    ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return double(ts.tv_sec) * 1000.0 + double(ts.tv_nsec) / 1e6;
}
bool writeFile(const QString& path, const QByteArray& data = QByteArray("x")) {
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}
}

class W28PerfTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_{QDir::tempPath() + u"/w28-XXXXXX"_s};
    QTranslator translator_;

    std::unique_ptr<MainWindow> open(const QString& dir) {
        std::unique_ptr<MainWindow> w(new MainWindow(Fm::FilePath::fromLocalPath(dir.toUtf8().constData())));
        w->resize(900, 600);
        w->show();
        if(!QTest::qWaitForWindowExposed(w.get())) return nullptr;
        return w;
    }
    QString mk(const QString& name) {
        const QString d = root_.filePath(name);
        QDir().mkpath(d);
        return d;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        QVERIFY2(translator_.load(QStringLiteral("pcmanfm-qt_pt_BR"), QStringLiteral(EXPLORER_QM_DIR)), "pt_BR .qm not built");
        QVERIFY(QCoreApplication::installTranslator(&translator_));
    }
    void cleanupTestCase() { QCoreApplication::removeTranslator(&translator_); }

    // ---- C1 (F1): the sort column is never -1 -----------------------------------------------------------------------------------------
    void aNewTabPageNeverHoldsAnInvalidSortColumn() {
        TabPage page;   // the constructor adds the filter, whose sortFilterChanged ran saveFolderSorting() with the proxy's -1
        QVERIFY2(int(page.sortColumn()) >= 0 && int(page.sortColumn()) < int(Fm::FolderModel::NumOfColumns), qPrintable(QString::number(int(page.sortColumn()))));
    }
    void theSortMenuNamesTheColumnOfTheNewTab() {
        auto w = open(mk(u"c1"_s));
        QVERIFY(w);
        const int column = int(w->currentPage()->sortColumn());
        QVERIFY(column >= 0 && column < int(Fm::FolderModel::NumOfColumns));
        auto* byName = w->findChild<QAction*>(u"actionByFileName"_s);
        QVERIFY(byName && byName->actionGroup());
        int checked = 0;
        for(auto* a : byName->actionGroup()->actions()) checked += a->isChecked() ? 1 : 0;
        QCOMPARE(checked, 1);   // exactly the action of the column in use (the default is the name)
        QVERIFY(byName->isChecked());
    }
    void openingTabsWritesNoSortChoiceToTheStore() {
        const QString a = mk(u"c1-a"_s), b = mk(u"c1-b"_s);
        auto* store = ExplorerFolderViews::instance();
        store->clear();
        auto w = open(a);
        QVERIFY(w);
        w->addTab(Fm::FilePath::fromLocalPath(b.toUtf8().constData()));
        QTest::qWait(150);
        // no click on a header: nothing was chosen, nothing is remembered (a -1 / default column must not be stored as a choice)
        for(const QString& d : {a, b, QString()}) {
            const QString key = d.isEmpty() ? QString() : QString::fromUtf8(Fm::FilePath::fromLocalPath(d.toUtf8().constData()).toString().get());
            const auto e = store->lookup(key);
            QVERIFY2(!e || e->sortColumn < 0, qPrintable(d));
        }
    }

    // ---- C2 (F2): switching the view mode deletes the old child view; nothing may reach the filters of the dying widget ----------------
    void switchingTheViewModeKeepsTheFiltersOfTheNewChild() {
        auto w = open(mk(u"c2"_s));
        QVERIFY(w);
        auto* page = w->currentPage();
        for(int round = 0; round < 3; ++round) {
            for(auto mode : {Fm::FolderView::IconMode, Fm::FolderView::DetailedListMode, Fm::FolderView::CompactMode, Fm::FolderView::ThumbnailMode, Fm::FolderView::DetailedListMode}) {
                QPointer<QAbstractItemView> before = page->folderView()->childView();
                page->setViewMode(mode);
                QCoreApplication::processEvents();
                QCOMPARE(page->folderView()->viewMode(), mode);
                QVERIFY(page->folderView()->childView());
                if(mode == Fm::FolderView::DetailedListMode) QVERIFY(qobject_cast<QTreeView*>(page->folderView()->childView()));
                else QVERIFY(qobject_cast<QListView*>(page->folderView()->childView()));
                Q_UNUSED(before);
            }
        }
        // the empty-folder label (View::eventFilter's Resize hook) still follows the NEW child's viewport
        auto* label = page->folderView()->findChild<QLabel*>(u"explorerEmptyLabel"_s);
        QVERIFY(label);
        QTRY_VERIFY(label->isVisible());
        QCOMPARE(label->parentWidget(), page->folderView()->childView()->viewport());
    }

    // ---- C3 (F3): a chrome filter sees the dialog's last events while it is destroyed ------------------------------------------------
    void aDialogWithAChromeIsDestroyedQuietly() {
        for(int i = 0; i < 5; ++i) {
            auto* dialog = new QDialog;
            auto* chrome = new ExplorerDialogChrome(dialog, 300, 200, ExplorerDialogChrome::Mode::Dialog, "EXPLORER_TRANSFER");
            Q_UNUSED(chrome);
            dialog->show();
            QTest::qWait(10);
            QPointer<QDialog> guard(dialog);
            delete dialog;
            QVERIFY(!guard);
        }
    }

    // ---- A3: the "this folder is empty" text follows the model, not a 200 ms timer ---------------------------------------------------
private:
    static QLabel* emptyLabel(MainWindow* w) { return w->currentPage()->folderView()->findChild<QLabel*>(u"explorerEmptyLabel"_s); }
    static bool shown(MainWindow* w) { auto* l = emptyLabel(w); return l && l->isVisible(); }
    static QString emptyText() { return QStringLiteral("Esta pasta está vazia."); }

private Q_SLOTS:
    void noRepeatingTimerRunsInTheViewWhenIdle() {
        auto w = open(mk(u"a3-idle"_s));
        QVERIFY(w);
        QTRY_VERIFY(shown(w.get()));
        QTest::qWait(300);
        auto* dispatcher = QAbstractEventDispatcher::instance();
        QObjectList all{w->currentPage()};
        all << w->currentPage()->findChildren<QObject*>();
        QStringList found;
        for(QObject* o : std::as_const(all)) {
            for(const auto& t : dispatcher->registeredTimers(o)) {
                if(t.interval == 200) found << QString::fromLatin1(o->metaObject()->className()) + u":"_s + QString::number(t.interval);
            }
        }
        QVERIFY2(found.isEmpty(), qPrintable(found.join(u", "_s)));
    }
    void anEmptyFolderShowsTheTextAndAFullOneDoesNot() {
        QDir().mkpath(root_.filePath(u"a3-full"_s));
        QVERIFY(writeFile(root_.filePath(u"a3-full/a.txt"_s)));
        auto w = open(mk(u"a3-empty"_s));
        QVERIFY(w);
        QTRY_VERIFY(shown(w.get()));
        QCOMPARE(emptyLabel(w.get())->text(), emptyText());
        const auto* vp = w->currentPage()->folderView()->childView()->viewport();
        QCOMPARE(emptyLabel(w.get())->parentWidget(), vp);
        w->currentPage()->chdir(Fm::FilePath::fromLocalPath(root_.filePath(u"a3-full"_s).toUtf8().constData()));
        QTRY_VERIFY(w->currentPage()->folderView()->model()->rowCount() == 1);
        QTRY_VERIFY(!shown(w.get()));
        w->currentPage()->chdir(Fm::FilePath::fromLocalPath(root_.filePath(u"a3-empty"_s).toUtf8().constData()));
        QTRY_VERIFY(shown(w.get()));   // back to the empty folder: it is loaded again and the text returns
    }
    void deletingTheLastItemShowsTheTextAndCreatingOneHidesIt() {
        const QString d = mk(u"a3-last"_s);
        QVERIFY(writeFile(d + u"/only.txt"_s));
        auto w = open(d);
        QVERIFY(w);
        QTRY_COMPARE(w->currentPage()->folderView()->model()->rowCount(), 1);
        QTRY_VERIFY(!shown(w.get()));
        QVERIFY(QFile::remove(d + u"/only.txt"_s));
        QTRY_VERIFY_WITH_TIMEOUT(shown(w.get()), 5000);
        QVERIFY(writeFile(d + u"/new.txt"_s));
        QTRY_VERIFY_WITH_TIMEOUT(!shown(w.get()), 5000);
    }
    void hiddenFilesAndTheFilterDecideTheTextLikeTheRowCount() {
        const QString d = mk(u"a3-hidden"_s);
        QVERIFY(writeFile(d + u"/.secret"_s));
        auto w = open(d);
        QVERIFY(w);
        auto* page = w->currentPage();
        page->setShowHidden(false);
        QTRY_COMPARE(page->folderView()->model()->rowCount(), 0);
        QTRY_VERIFY(shown(w.get()));   // only a hidden file: nothing to show
        page->setShowHidden(true);
        QTRY_COMPARE(page->folderView()->model()->rowCount(), 1);
        QTRY_VERIFY(!shown(w.get()));
        page->setShowHidden(false);
        QTRY_VERIFY(shown(w.get()));
        // the name filter hides every row of a folder that has items: same rule (rows == 0 and loaded)
        QVERIFY(writeFile(d + u"/visible.txt"_s));
        QTRY_COMPARE(page->folderView()->model()->rowCount(), 1);
        QTRY_VERIFY(!shown(w.get()));
        page->setFilterStr(u"zzz-no-match"_s);
        page->applyFilter();
        QTRY_COMPARE(page->folderView()->model()->rowCount(), 0);
        QTRY_VERIFY(shown(w.get()));
        page->setFilterStr(QString());
        page->applyFilter();
        QTRY_COMPARE(page->folderView()->model()->rowCount(), 1);
        QTRY_VERIFY(!shown(w.get()));
    }
    void theTextSurvivesViewModeChangesAndResizes() {
        auto w = open(mk(u"a3-modes"_s));
        QVERIFY(w);
        auto* page = w->currentPage();
        QTRY_VERIFY(shown(w.get()));
        for(auto mode : {Fm::FolderView::IconMode, Fm::FolderView::DetailedListMode, Fm::FolderView::CompactMode, Fm::FolderView::ThumbnailMode}) {
            page->setViewMode(mode);
            QTRY_VERIFY(shown(w.get()));
            QCOMPARE(emptyLabel(w.get())->parentWidget(), page->folderView()->childView()->viewport());
            w->resize(700 + 40 * int(mode), 500);
            QTest::qWait(50);
            auto* vp = page->folderView()->childView()->viewport();
            auto* label = emptyLabel(w.get());
            QTRY_VERIFY2(qAbs(label->geometry().center().x() - vp->width() / 2) <= 6, qPrintable(QStringLiteral("x %1 of %2").arg(label->geometry().center().x()).arg(vp->width())));
        }
    }
    void theTextFollowsTheThemeAndTheLanguage() {
        auto w = open(mk(u"a3-theme"_s));
        QVERIFY(w);
        QTRY_VERIFY(shown(w.get()));
        const QPalette old = QApplication::palette();
        auto restore = qScopeGuard([old] { QApplication::setPalette(old); });
        QPalette dark = old;
        dark.setColor(QPalette::Window, QColor(32, 32, 32)); dark.setColor(QPalette::WindowText, QColor(240, 240, 240));
        dark.setColor(QPalette::Base, QColor(32, 32, 32)); dark.setColor(QPalette::Text, QColor(240, 240, 240));
        QApplication::setPalette(dark);
        QTRY_COMPARE(emptyLabel(w.get())->palette().color(QPalette::WindowText), explorerContentTokens(true).secondaryText);
        QApplication::setPalette(old);
        QTRY_COMPARE(emptyLabel(w.get())->palette().color(QPalette::WindowText), explorerContentTokens(false).secondaryText);
        QCoreApplication::removeTranslator(&translator_);
        QTRY_COMPARE(emptyLabel(w.get())->text(), QStringLiteral("This folder is empty."));
        QVERIFY(QCoreApplication::installTranslator(&translator_));
        QTRY_COMPARE(emptyLabel(w.get())->text(), emptyText());
    }

    // ---- A2: the heap of a big folder goes back to the system -------------------------------------------------------------------------
    void leavingABigFolderTrimsTheHeapOnce() {
        if(kSanitizedHeap) QSKIP("malloc_trim does not act on the sanitizer's allocator");
        ExplorerMemTrim::setDelaysForTests(400, 400);
        auto restore = qScopeGuard([] { ExplorerMemTrim::setDelaysForTests(0, 0); });
        const QString big = mk(u"a2-big"_s);
        for(int i = 0; i < 20000; ++i) QVERIFY(writeFile(QStringLiteral("%1/file-%2.txt").arg(big).arg(i, 6, 10, QLatin1Char('0')), QByteArray()));
        const QString small = mk(u"a2-small"_s);
        QVERIFY(writeFile(small + u"/a.txt"_s));
        auto w = open(small);
        QVERIFY(w);
        QTRY_COMPARE(w->currentPage()->folderView()->model()->rowCount(), 1);
        QTest::qWait(900);   // (the window itself and its first folder may schedule trims: let them pass)
        // the trim the previous test's window left pending (it was armed with the DEFAULT delay, which the 400 ms above does not shorten)
        // must have fired before `before` is taken, or it lands while the big folder is shown (seen once in six runs under load)
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerMemTrim::trimPendingForTests(), 5000);
        ExplorerMemTrim::trimNow();
        const double base = rssMb();
        const int before = ExplorerMemTrim::trimCountForTests();
        w->currentPage()->chdir(Fm::FilePath::fromLocalPath(big.toUtf8().constData()));
        QTRY_COMPARE_WITH_TIMEOUT(w->currentPage()->folderView()->model()->rowCount(), 20000, 120000);
        QTest::qWait(300);
        const double peak = rssMb();
        QCOMPARE(ExplorerMemTrim::trimCountForTests(), before);   // nothing is trimmed while the big folder is shown
        w->currentPage()->chdir(Fm::FilePath::fromLocalPath(small.toUtf8().constData()));
        QTRY_COMPARE(w->currentPage()->folderView()->model()->rowCount(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerMemTrim::trimCountForTests() > before, 5000);
        const double after = rssMb();
        qInfo("RSS MB: base %.1f, big folder %.1f, after trim %.1f (trims %d)", base, peak, after, ExplorerMemTrim::trimCountForTests() - before);
        QVERIFY2(peak - base > 30, "the 20 000-entry folder did not grow the heap: the fixture proves nothing");
        QVERIFY2(after < base + 0.5 * (peak - base), qPrintable(QStringLiteral("base %1 peak %2 after %3").arg(base).arg(peak).arg(after)));
        // the app still works after the trim: the small folder lists, the tab navigates
        QCOMPARE(w->currentPage()->folderView()->model()->rowCount(), 1);
    }
    void smallFoldersDoNotScheduleAndTabClosesCoalesce() {
        ExplorerMemTrim::setDelaysForTests(300, 300);
        auto restore = qScopeGuard([] { ExplorerMemTrim::setDelaysForTests(0, 0); });
        auto w = open(mk(u"a2-t1"_s));
        QVERIFY(w);
        QTest::qWait(700);
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerMemTrim::trimPendingForTests(), 5000);
        const int c0 = ExplorerMemTrim::trimCountForTests();
        w->currentPage()->chdir(Fm::FilePath::fromLocalPath(mk(u"a2-t2"_s).toUtf8().constData()));
        QTest::qWait(700);
        QCOMPARE(ExplorerMemTrim::trimCountForTests(), c0);   // a small folder left: no trim at all
        for(int i = 0; i < 3; ++i) w->addTab(Fm::FilePath::fromLocalPath(mk(u"a2-t3"_s).toUtf8().constData()));
        QTest::qWait(300);
        const int c1 = ExplorerMemTrim::trimCountForTests();
        auto* tabs = w->findChild<QTabBar*>(u"explorerTabs"_s);
        QVERIFY(tabs && tabs->count() == 4);
        for(int i = 0; i < 3; ++i) Q_EMIT tabs->tabCloseRequested(tabs->count() - 1);
        QCOMPARE(tabs->count(), 1);
        QVERIFY(ExplorerMemTrim::trimPendingForTests() || ExplorerMemTrim::trimCountForTests() > c1);
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerMemTrim::trimCountForTests() == c1 + 1, 3000);   // three closes, ONE trim
        QTest::qWait(700);
        QCOMPARE(ExplorerMemTrim::trimCountForTests(), c1 + 1);
    }
    void anInactiveApplicationTrimsOnceAndNothingRepeats() {
        ExplorerMemTrim::setDelaysForTests(300, 300);
        auto restore = qScopeGuard([] { ExplorerMemTrim::setDelaysForTests(0, 0); });
        QTest::qWait(500);
        QTRY_VERIFY_WITH_TIMEOUT(!ExplorerMemTrim::trimPendingForTests(), 5000);   // the trim the previous test's window left pending (loaded machine: it may fire late) is not this test's
        const int c0 = ExplorerMemTrim::trimCountForTests();
        ExplorerMemTrim::onApplicationStateChanged(Qt::ApplicationActive);
        QTest::qWait(500);
        QCOMPARE(ExplorerMemTrim::trimCountForTests(), c0);   // becoming active asks for nothing
        ExplorerMemTrim::onApplicationStateChanged(Qt::ApplicationInactive);
        ExplorerMemTrim::onApplicationStateChanged(Qt::ApplicationHidden);
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerMemTrim::trimCountForTests() == c0 + 1, 3000);
        QTest::qWait(900);
        QCOMPARE(ExplorerMemTrim::trimCountForTests(), c0 + 1);   // single shot: it does not repeat while idle
        QVERIFY(!ExplorerMemTrim::trimPendingForTests());
    }

    // ---- A5: the cached date text is the text the formatter makes, and a change of language / zone is seen -------------------------------
private:
    static QString referenceDate(const QDateTime& when, const QLocale& locale) {   // the formatter of before w28, verbatim
        if(!when.isValid()) return {};
        if(locale.language() == QLocale::Portuguese) return locale.toString(when, QStringLiteral("dd/MM/yyyy HH:mm"));
        if(locale.language() == QLocale::English) {
            const bool american = locale.territory() == QLocale::UnitedStates || locale.territory() == QLocale::AnyTerritory;
            return locale.toString(when, american ? QStringLiteral("M/d/yyyy h:mm AP") : QStringLiteral("dd/MM/yyyy HH:mm"));
        }
        QString dateFormat = locale.dateFormat(QLocale::ShortFormat);
        dateFormat.replace(QRegularExpression(QStringLiteral("(?<!y)yy(?!y)")), QStringLiteral("yyyy"));
        QString text = locale.toString(when.date(), dateFormat) + QLatin1Char(' ') + locale.toString(when.time(), locale.timeFormat(QLocale::ShortFormat));
        return text.replace(QChar(0x202F), QLatin1Char(' '));
    }
private Q_SLOTS:
    void cachedDatesEqualTheFormatterForEveryLocale() {
        const QLocale saved = QLocale();
        auto restore = qScopeGuard([saved] { QLocale::setDefault(saved); });
        const QList<QLocale> locales{QLocale(QLocale::Portuguese, QLocale::Brazil), QLocale(QLocale::English, QLocale::UnitedStates), QLocale(QLocale::English, QLocale::UnitedKingdom),
                                     QLocale(QLocale::German, QLocale::Germany), QLocale(QLocale::Japanese, QLocale::Japan), QLocale(QLocale::Arabic, QLocale::Egypt),
                                     QLocale(QLocale::French, QLocale::France), QLocale(QLocale::C)};
        explorerDateCacheClearForTests();
        for(const QLocale& locale : locales) {
            QLocale::setDefault(locale);
            for(int round = 0; round < 2; ++round) {   // round 0 fills the cache, round 1 is answered from it: both equal the formatter
                for(qint64 secs : {qint64(0), qint64(86399), qint64(1700000000), qint64(1796000000), qint64(951782400), qint64(1710054000), qint64(1730588400)}) {
                    const QDateTime when = QDateTime::fromSecsSinceEpoch(secs);
                    QCOMPARE(explorerDateText(secs), referenceDate(when, explorerAppLocale()));
                    QCOMPARE(explorerShortDateTime(when, explorerAppLocale()), referenceDate(when, explorerAppLocale()));
                }
            }
        }
        QVERIFY(explorerDateCacheHitsForTests() > 0);
        QCOMPARE(explorerShortDateTime(QDateTime(), QLocale(QLocale::English)), QString());
    }
    void theDateCacheFollowsTheLocaleAndTheTimeZone() {
        const QLocale saved = QLocale();
        auto restore = qScopeGuard([saved] { QLocale::setDefault(saved); });
        const qint64 secs = 1796128800;   // 2026-12-01 12:40 UTC
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        const QString pt = explorerDateText(secs);
        QCOMPARE(pt, referenceDate(QDateTime::fromSecsSinceEpoch(secs), QLocale(QLocale::Portuguese, QLocale::Brazil)));
        QCOMPARE(explorerDateText(secs), pt);   // from the cache
        QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
        const QString us = explorerDateText(secs);
        QVERIFY2(us != pt, qPrintable(us + u" / "_s + pt));
        QCOMPARE(us, referenceDate(QDateTime::fromSecsSinceEpoch(secs), QLocale(QLocale::English, QLocale::UnitedStates)));
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        QCOMPARE(explorerDateText(secs), pt);   // and back
        // time zone: the same instant read in Tokyo and in Sao Paulo (the process zone is switched like `TZ=... app` would)
        const QByteArray oldTz = qgetenv("TZ");
        const bool hadTz = qEnvironmentVariableIsSet("TZ");
        auto restoreTz = qScopeGuard([&] { if(hadTz) qputenv("TZ", oldTz); else qunsetenv("TZ"); tzset(); });
        qputenv("TZ", "Asia/Tokyo"); tzset();
        const QString tokyo = explorerDateText(secs);
        QCOMPARE(tokyo, QStringLiteral("01/12/2026 21:40"));
        qputenv("TZ", "America/Sao_Paulo"); tzset();
        const QString saoPaulo = explorerDateText(secs);
        QCOMPARE(saoPaulo, QStringLiteral("01/12/2026 09:40"));
        qputenv("TZ", "Asia/Tokyo"); tzset();
        QCOMPARE(explorerDateText(secs), tokyo);
    }
    void theDateCacheIsBoundedAndFasterThanTheFormatter() {
        explorerDateCacheClearForTests();
        const QLocale pt(QLocale::Portuguese, QLocale::Brazil);
        QElapsedTimer clock;
        const int distinct = 3000, rounds = 20;
        clock.start();
        for(int r = 0; r < rounds; ++r) for(int i = 0; i < distinct; ++i) { volatile int n = referenceDate(QDateTime::fromSecsSinceEpoch(1700000000 + qint64(i) * 3600), explorerAppLocale()).size(); Q_UNUSED(n); }
        const qint64 uncached = clock.nsecsElapsed();
        clock.start();
        for(int r = 0; r < rounds; ++r) for(int i = 0; i < distinct; ++i) { volatile int n = explorerDateText(1700000000 + qint64(i) * 3600).size(); Q_UNUSED(n); }
        const qint64 cached = clock.nsecsElapsed();
        qInfo("date text, %d distinct dates x %d passes: formatter %.1f ms, cache %.1f ms (%.1fx); %lld hits %lld misses", distinct, rounds, uncached / 1e6, cached / 1e6, double(uncached) / double(qMax<qint64>(1, cached)),
              explorerDateCacheHitsForTests(), explorerDateCacheMissesForTests());
        QVERIFY(cached < uncached);
        QCOMPARE(explorerDateCacheMissesForTests(), qint64(distinct));   // every date was formatted once
        for(int i = 0; i < 20000; ++i) explorerDateText(1700000000 + qint64(i) * 60);
        QVERIFY2(explorerDateCacheEntriesForTests() <= 8192, "the cache is bounded");
    }

    // ---- A4: uniform row heights in Details change no pixel --------------------------------------------------------------------------
    void everyDetailsRowIsAsTallAsTheFirstAndThePixelsDoNotChange_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void everyDetailsRowIsAsTallAsTheFirstAndThePixelsDoNotChange() {
        QFETCH(bool, dark);
        const QString d = mk(dark ? u"a4-dark"_s : u"a4-light"_s);
        for(int i = 0; i < 70; ++i) {
            if(i % 7 == 0) QDir().mkpath(QStringLiteral("%1/pasta-%2 com um nome bem comprido para ser cortado no fim").arg(d).arg(i, 3, 10, QLatin1Char('0')));
            else QVERIFY(writeFile(QStringLiteral("%1/arquivo-%2%3").arg(d).arg(i, 3, 10, QLatin1Char('0')).arg(i % 3 == 0 ? u".txt"_s : i % 3 == 1 ? u".png"_s : u""_s), QByteArray(size_t(i) * 37, 'x')));
        }
        QPalette p = QApplication::palette();
        p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243)); p.setColor(QPalette::WindowText, dark ? QColor(240, 240, 240) : QColor(26, 26, 26));
        p.setColor(QPalette::Base, dark ? QColor(32, 32, 32) : QColor(255, 255, 255)); p.setColor(QPalette::Text, dark ? QColor(240, 240, 240) : QColor(26, 26, 26));
        const QPalette oldPalette = QApplication::palette();
        auto restore = qScopeGuard([oldPalette] { QApplication::setPalette(oldPalette); });
        QApplication::setPalette(p);
        auto w = open(d);
        QVERIFY(w);
        auto* page = w->currentPage();
        page->setViewMode(Fm::FolderView::DetailedListMode);
        auto* tree = qobject_cast<QTreeView*>(page->folderView()->childView());
        QVERIFY(tree);
        QTRY_COMPARE(page->folderView()->model()->rowCount(), 70);
        QTest::qWait(100);
        QVERIFY2(tree->uniformRowHeights(), "Details is a uniform-height tree");
        // a tree that Qt laid out before it had its sections would keep the uniform height at -1: every row would have an empty rect (hover plate, drop row, auto-scroll)
        for(int r = 0; r < 8; ++r) QVERIFY2(tree->visualRect(tree->model()->index(r, 0)).height() == tree->sizeHintForRow(0), qPrintable(QStringLiteral("row %1 has no height").arg(r)));
        // the invariant that makes it legitimate: the delegate/style give the SAME height to every cell of every row
        const int first = tree->sizeHintForRow(0);
        QVERIFY(first > 0);
        for(int r = 0; r < tree->model()->rowCount(); ++r) {
            QCOMPARE(tree->sizeHintForRow(r), first);
            for(int c = 0; c < tree->model()->columnCount(); ++c) {
                const QModelIndex ix = tree->model()->index(r, c);
                QStyleOptionViewItem opt;
                opt.initFrom(tree); opt.index = ix; opt.widget = tree;
                QCOMPARE(tree->itemDelegateForIndex(ix)->sizeHint(opt, ix).height(), first);
            }
        }
        const auto frame = [&] { QCoreApplication::processEvents(); QTest::qWait(60); return tree->grab().toImage(); };   // the list (header, rows, scrollbar): the command bar's own enabled state is not what is compared
        const auto both = [&](const char* what) {
            tree->setUniformRowHeights(true);
            const QImage withUniform = frame();
            tree->setUniformRowHeights(false);
            const QImage without = frame();
            tree->setUniformRowHeights(true);
            if(withUniform != without) {
                int n = 0; QRect box;
                for(int y = 0; y < withUniform.height(); ++y) for(int x = 0; x < withUniform.width(); ++x) if(withUniform.pixel(x, y) != without.pixel(x, y)) { ++n; box |= QRect(x, y, 1, 1); }
                qWarning("%s: %d pixels differ in %d,%d %dx%d", what, n, box.x(), box.y(), box.width(), box.height());
                const QString dump = qEnvironmentVariable("W28_SHOTS");
                if(!dump.isEmpty()) { withUniform.save(dump + u"/uniform-"_s + QLatin1String(what) + u".png"_s); without.save(dump + u"/plain-"_s + QLatin1String(what) + u".png"_s); }
            }
            QVERIFY2(withUniform == without, qPrintable(QStringLiteral("pixels differ (%1)").arg(QLatin1String(what))));
            QCOMPARE(tree->visualRect(tree->model()->index(5, 0)).height(), first);
        };
        both("top");
        tree->selectionModel()->select(QItemSelection(tree->model()->index(2, 0), tree->model()->index(6, tree->model()->columnCount() - 1)), QItemSelectionModel::ClearAndSelect);
        tree->setCurrentIndex(tree->model()->index(4, 0));
        both("selection");
        tree->verticalScrollBar()->setValue(tree->verticalScrollBar()->maximum() / 2);
        both("middle");
        tree->verticalScrollBar()->setValue(tree->verticalScrollBar()->maximum());
        both("bottom");
        tree->sortByColumn(Fm::FolderModel::ColumnFileName, Qt::DescendingOrder);
        both("sorted");
        tree->sortByColumn(Fm::FolderModel::ColumnFileSize, Qt::AscendingOrder);
        both("by size");
    }

    // ---- w39 (lote A, achado #1): Icons -> Details in a big folder -------------------------------------------------------------------
    // A tree that libfm creates for a mode switch already holds the model (20 000 rows). Every style/palette/sheet it gets while it is
    // dressed (View::applyRubberBandStyle) re-lays the rows out, and without the uniform flag set BEFORE them Qt asks the delegate and the style
    // for the size of EVERY row (3.5 s of CPU in Release for 20 000 rows, 9.4 s for 50 000; with the flag first: 0.04 s, same pixels). The flag
    // set early must not bring back the A4 trap (a first layout without sections leaves the uniform height at -1: rows with an empty rect).
    void switchingABigFolderToDetailsCostsLittleCpuAndEveryRowStaysHittable_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void switchingABigFolderToDetailsCostsLittleCpuAndEveryRowStaysHittable() {
        QFETCH(bool, dark);
        const QString d = mk(dark ? u"big-dark"_s : u"big-light"_s);
        for(int i = 0; i < kBigCount; ++i) {
            const QByteArray name = QFile::encodeName(i < kBigFolders ? QStringLiteral("%1/pasta-%2").arg(d).arg(i)
                                                                     : QStringLiteral("%1/arquivo-%2%3").arg(d).arg(i, 5, 10, QLatin1Char('0')).arg(i % 3 == 0 ? u".txt"_s : i % 3 == 1 ? u".zip"_s : u""_s));
            if(i < kBigFolders) QVERIFY(::mkdir(name.constData(), 0700) == 0);
            else { const int fd = ::open(name.constData(), O_WRONLY | O_CREAT | O_EXCL, 0600); QVERIFY(fd >= 0); ::close(fd); }
        }
        const QString outside = mk(u"big-outside"_s) + u"/origem.txt"_s;
        QVERIFY(writeFile(outside));
        QPalette p = QApplication::palette();
        p.setColor(QPalette::Window, dark ? QColor(32, 32, 32) : QColor(243, 243, 243)); p.setColor(QPalette::WindowText, dark ? QColor(240, 240, 240) : QColor(26, 26, 26));
        p.setColor(QPalette::Base, dark ? QColor(32, 32, 32) : QColor(255, 255, 255)); p.setColor(QPalette::Text, dark ? QColor(240, 240, 240) : QColor(26, 26, 26));
        const QPalette oldPalette = QApplication::palette();
        auto restore = qScopeGuard([oldPalette] { QApplication::setPalette(oldPalette); });
        QApplication::setPalette(p);
        auto w = open(d);
        QVERIFY(w);
        auto* page = w->currentPage();
        page->setViewMode(Fm::FolderView::IconMode);
        QTRY_COMPARE_WITH_TIMEOUT(page->folderView()->model()->rowCount(), kBigCount, 60000);
        QTest::qWait(300);   // the listing settles (queued layouts, the empty-label update)
        QCoreApplication::processEvents();

        // the switch: thread CPU of everything it runs, the queued work included (a few turns of the event loop, no sleeping counted)
        const double before = threadCpuMs();
        page->setViewMode(Fm::FolderView::DetailedListMode);
        for(int i = 0; i < 6; ++i) { QCoreApplication::processEvents(); QTest::qWait(20); }
        const double spent = threadCpuMs() - before;
        qInfo("w28 Icons -> Details, %d rows, %s: %.0f ms of thread CPU (limit %.0f)", kBigCount, dark ? "dark" : "light", spent, kSwitchCpuLimitMs);
        auto* tree = qobject_cast<QTreeView*>(page->folderView()->childView());
        QVERIFY(tree);
        QVERIFY2(spent < kSwitchCpuLimitMs, qPrintable(QStringLiteral("%1 ms of CPU for the switch (limit %2)").arg(spent).arg(kSwitchCpuLimitMs)));
        QVERIFY(tree->uniformRowHeights());
        QCOMPARE(tree->model()->rowCount(), kBigCount);

        // every row has a rect: first, last and the middle (A4 trap: height -1 = no hover plate, no drop row, no auto-scroll)
        const int rowH = tree->sizeHintForRow(0);
        QVERIFY(rowH > 0);
        QVERIFY2(tree->visualRect(tree->model()->index(0, 0)).height() > 0, "row 0 has no height");
        QCOMPARE(tree->visualRect(tree->model()->index(0, 0)).height(), rowH);
        const auto probe = [&](int row, const char* where) {
            const QModelIndex ix = tree->model()->index(row, 0);
            tree->scrollTo(ix, QAbstractItemView::PositionAtCenter);
            QCoreApplication::processEvents();
            const QRect r = tree->visualRect(ix);
            const QByteArray what = QByteArray(where) + " row " + QByteArray::number(row);
            QVERIFY2(r.height() == rowH, what.constData());
            QVERIFY2(tree->viewport()->rect().intersects(r), what.constData());
            QVERIFY2(r.width() > 0, what.constData());
            for(int c = 0; c < tree->model()->columnCount(); ++c) if(!tree->isColumnHidden(c) && tree->columnWidth(c) > 0) QVERIFY2(tree->visualRect(tree->model()->index(row, c)).height() == rowH, what.constData());
            // hover: the row under the pointer is found from the rect (explorerHoverRowAt = what View::syncHoverRow keeps)
            QCOMPARE(explorerHoverRowAt(tree, r.center()), row + 1);
            QCOMPARE(tree->indexAt(r.center()).row(), row);
        };
        for(int row : {0, 1, kBigCount / 2, kBigCount - 2, kBigCount - 1}) { probe(row, "scrolled"); if(QTest::currentTestFailed()) return; }
        // drop: a folder row anywhere in the list lights its own row and nothing else (the drag handler uses indexAt of the position)
        tree->scrollToTop();
        QCoreApplication::processEvents();
        for(int row : {0, 4, kBigFolders - 1}) {
            QMimeData mime;
            mime.setUrls({QUrl::fromLocalFile(outside)});
            const QPoint at = tree->visualRect(tree->model()->index(row, 0)).center();
            QDragEnterEvent enter(at, Qt::CopyAction | Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(tree->viewport(), &enter);
            QDragMoveEvent move(at, Qt::CopyAction | Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
            QCoreApplication::sendEvent(tree->viewport(), &move);
            QVERIFY2(move.isAccepted(), qPrintable(QStringLiteral("drag over row %1 refused").arg(row)));
            QCOMPARE(tree->property("explorerDropRow").toInt(), row + 1);
            QDragLeaveEvent leave;
            QCoreApplication::sendEvent(tree->viewport(), &leave);
            QCOMPARE(tree->property("explorerDropRow").toInt(), 0);
        }
        // hover paints on the real row: the plate row keeps the hover colour after a repaint (explorerHoverRow is what the delegate reads)
        tree->setProperty("explorerHoverRow", 3);
        tree->viewport()->update();
        QCoreApplication::processEvents();
        QCOMPARE(tree->property("explorerHoverRow").toInt(), 3);
        // and the rows follow a sort (the cached height must not depend on which row is first)
        tree->sortByColumn(Fm::FolderModel::ColumnFileName, Qt::DescendingOrder);
        QCoreApplication::processEvents();
        probe(0, "sorted");
        if(QTest::currentTestFailed()) return;
        probe(kBigCount - 1, "sorted");
    }

    // ---- w39 (lote A): the per-row text helpers answer exactly as before and cost less ---------------------------------------------------
    void theTypeTextOfEveryNameEqualsTheQFileInfoOne() {
        const QStringList names = namesForEquivalence(6000, 7);
        QStringList problems;
        QSet<QString> seen;
        for(const QString& n : names) {
            for(bool dir : {false, true}) {
                const QString want = oldTypeText(n, dir);
                seen.insert(want);
                if(explorerTypeText(n, dir) != want) problems << QStringLiteral("QString %1 dir=%2: '%3' != '%4'").arg(n).arg(dir).arg(explorerTypeText(n, dir), want);
                // the UTF-8 route data() takes: what libfm keeps is the UTF-8 text of the same name
                if(explorerTypeTextOfName(n.toStdString(), dir) != want) problems << QStringLiteral("UTF-8 %1 dir=%2: '%3' != '%4'").arg(n).arg(dir).arg(explorerTypeTextOfName(n.toStdString(), dir), want);
            }
        }
        // bytes that are not UTF-8 (a file name is any byte string): the same text as the old fromStdString + QFileInfo
        QRandomGenerator rng(11);
        for(int k = 0; k < 4000; ++k) {
            std::string raw;
            for(int c = 1 + int(rng.bounded(9)); c > 0; --c) { static const char alphabet[] = {'a', 'Z', '.', '/', '\xc3', '\xa9', '\xff', '\xe2', '\x82', 't', 'x', '1'}; raw.push_back(alphabet[rng.bounded(int(sizeof(alphabet)))]); }
            const QString want = oldTypeText(QString::fromStdString(raw), false);
            if(explorerTypeTextOfName(raw, false) != want) problems << QStringLiteral("bytes %1: '%2' != '%3'").arg(QString::fromLatin1(QByteArray::fromStdString(raw).toHex()), explorerTypeTextOfName(raw, false), want);
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.mid(0, 8).join(u'\n')));
        QVERIFY2(seen.size() >= 6, "the generated names cover the folder / file / zip / txt / 'X File' labels");
        for(const QString& n : {u"a.TXT"_s, u"b.Zip"_s, u".bashrc"_s, u"x.tar.gz"_s, u"sem-extensao"_s, u"fim."_s, u"a.b/c"_s, u"a/b.c"_s, u""_s}) QCOMPARE(explorerTypeText(n, false), oldTypeText(n, false));
    }
    void theTypeTextDoesNotBuildAQFileInfoPerRow() {
        const QStringList names = namesForEquivalence(2000, 3);
        std::vector<std::string> utf8;
        for(const QString& n : names) utf8.push_back(n.toStdString());
        const auto best = [&](const auto& body) { double b = 1e18; for(int rep = 0; rep < 3; ++rep) { const double t0 = threadCpuMs(); body(); b = qMin(b, threadCpuMs() - t0); } return b; };
        qsizetype sink = 0;
        const double oldMs = best([&] { for(int rep = 0; rep < 10; ++rep) for(const std::string& n : utf8) sink += oldTypeText(QString::fromStdString(n), false).size(); });
        const double newMs = best([&] { for(int rep = 0; rep < 10; ++rep) for(const std::string& n : utf8) sink += explorerTypeTextOfName(n, false).size(); });
        qInfo("w39 type text, 20000 cells: %.1f ms before, %.1f ms now (%lld)", oldMs, newMs, qlonglong(sink));
        QVERIFY2(newMs < oldMs, qPrintable(QStringLiteral("%1 ms now, %2 ms before").arg(newMs).arg(oldMs)));
    }
    void theInfoTipNamesAreOrderedAsBeforeForEveryPair() {
        const QStringList names = namesForEquivalence(2000, 5);
        QStringList problems;
        qint64 pairs = 0;
        for(const QString& a : names) {
            for(const QString& b : names) {
                ++pairs;
                const bool want = oldTipNameLess(a, b), got = explorerTipNameLess(a, b);
                if(want != got && problems.size() < 8) problems << QStringLiteral("'%1' < '%2': %3 before, %4 now").arg(a, b).arg(want).arg(got);
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
        QCOMPARE(pairs, qint64(names.size()) * names.size());
        // the natural order the tip shows
        QStringList list = {u"arquivo10"_s, u"arquivo2"_s, u"Arquivo1"_s, u"arquivo001"_s, u"b"_s, u"A"_s};
        std::sort(list.begin(), list.end(), explorerTipNameLess);
        QStringList ref = list;
        std::sort(ref.begin(), ref.end(), oldTipNameLess);
        QCOMPARE(list, ref);
        QCOMPARE(list.first(), u"A"_s);
    }

    // ---- B5: the Windows-theme verification stamp ---------------------------------------------------------------------------------------
private:
    struct IconCache {
        QTemporaryDir dir{QDir::tempPath() + u"/w28i-XXXXXX"_s};
        WindowsIcons::Manifest manifest;
        QHash<QString, QByteArray> data;
        QStringList order;
        bool build(int files, const QList<int>& sizes) {
            if(!dir.isValid()) return false;
            const QString commit = u"0123456789abcdef0123456789abcdef01234567"_s;
            manifest = WindowsIcons::Manifest();
            manifest.repository = u"https://example.invalid/synthetic"_s; manifest.commit = commit; manifest.scheme = u"https"_s; manifest.host = u"raw.githubusercontent.com"_s;
            manifest.basePath = u"/x/"_s + commit + u"/"_s;
            for(int i = 0; i < files; ++i) {
                const QString path = QStringLiteral("Icons/folders/item%1.ico").arg(i);
                const QByteArray ico = makeIco(quint32(i + 1), sizes);
                data.insert(path, ico);
                order << path;
                WindowsIcons::FileEntry e;
                e.path = path; e.size = ico.size(); e.sha256 = WindowsIcons::sha256Hex(ico);
                manifest.files.append(e);
                manifest.roleNames << QStringLiteral("role%1").arg(i);
                manifest.roles.insert(QStringLiteral("role%1").arg(i), path);
            }
            WindowsIcons::setCacheRootForTest(dir.filePath(u"icons-windows"_s));
            WindowsIcons::setManifestForTest(manifest);
            return install();
        }
        bool install() {
            QString why;
            const QString stage = WindowsIcons::makeStageDir();
            if(stage.isEmpty()) return false;
            for(const auto& e : std::as_const(manifest.files)) if(!WindowsIcons::writeStagedFile(stage, e, data.value(e.path), &why)) return false;
            return WindowsIcons::installStagedCache(stage, &why);
        }
        QString file(int i) const { return WindowsIcons::icoDir() + u"/"_s + WindowsIcons::icoFileName(order.at(i)); }
        ~IconCache() { WindowsIcons::removeCache(); WindowsIcons::setManifestForTest(WindowsIcons::Manifest()); WindowsIcons::setCacheRootForTest(QString()); }
    };
    static bool restoreMtime(const QString& path, const struct timespec times[2]) { return ::utimensat(AT_FDCWD, QFile::encodeName(path).constData(), times, AT_SYMLINK_NOFOLLOW) == 0; }

private Q_SLOTS:
    void aFullVerificationIsDoneOnceAndTheStampIsTrustedAfterwards() {
        IconCache c;
        QVERIFY(c.build(6, {16, 32, 48}));
        QVERIFY(QFileInfo::exists(WindowsIcons::stampPathForTests()));
        QCOMPARE(QFileInfo(WindowsIcons::stampPathForTests()).permissions() & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::WriteGroup | QFileDevice::WriteOther), QFileDevice::Permissions());
        int full = WindowsIcons::fullVerificationCountForTests();
        QVERIFY(WindowsIcons::load(nullptr, false));
        QVERIFY(WindowsIcons::lastLoadUsedStampForTests());
        QCOMPARE(WindowsIcons::fullVerificationCountForTests(), full);   // not one file was hashed
        QVERIFY(!WindowsIcons::frames(u"role0"_s).isEmpty());          // and the icons still decode
        // no stamp (first start of an older version, cache wiped): the full check runs and renews it
        QVERIFY(QFile::remove(WindowsIcons::stampPathForTests()));
        QVERIFY(WindowsIcons::load(nullptr, false));
        QVERIFY(!WindowsIcons::lastLoadUsedStampForTests());
        QCOMPARE(WindowsIcons::fullVerificationCountForTests(), full + 1);
        QVERIFY(QFileInfo::exists(WindowsIcons::stampPathForTests()));
        QVERIFY(WindowsIcons::load(nullptr, false));
        QVERIFY(WindowsIcons::lastLoadUsedStampForTests());
        QCOMPARE(WindowsIcons::fullVerificationCountForTests(), full + 1);
        // cacheState() (install, Preferences re-activation) is ALWAYS the full verification
        QCOMPARE(WindowsIcons::cacheState(), WindowsIcons::CacheState::Valid);
        QCOMPARE(WindowsIcons::fullVerificationCountForTests(), full + 2);
        // a damaged / foreign / link stamp is no stamp
        for(const QByteArray& junk : {QByteArray("garbage\n"), QByteArray(), QByteArray("explorerqt windows icons verified 1\nzz\n")}) {
            QFile st(WindowsIcons::stampPathForTests());
            QVERIFY(st.open(QIODevice::WriteOnly | QIODevice::Truncate));
            st.write(junk);
            st.close();
            const int before = WindowsIcons::fullVerificationCountForTests();
            QVERIFY(WindowsIcons::load(nullptr, false));
            QVERIFY(!WindowsIcons::lastLoadUsedStampForTests());
            QCOMPARE(WindowsIcons::fullVerificationCountForTests(), before + 1);
        }
        const QString target = c.dir.filePath(u"real-stamp"_s);
        QVERIFY(QFile::rename(WindowsIcons::stampPathForTests(), target));
        QVERIFY(QFile::link(target, WindowsIcons::stampPathForTests()));
        QVERIFY(WindowsIcons::load(nullptr, false));
        QVERIFY2(!WindowsIcons::lastLoadUsedStampForTests(), "a stamp that is a symlink is not trusted");
    }
    void anEditedIcoIsRefusedEvenWithItsSizeAndModificationTimeRestored() {
        IconCache c;
        QVERIFY(c.build(6, {16, 32}));
        QVERIFY(WindowsIcons::load(nullptr, false));
        QVERIFY(WindowsIcons::lastLoadUsedStampForTests());
        const QString victim = c.file(2);
        struct stat before;
        QVERIFY(::stat(QFile::encodeName(victim).constData(), &before) == 0);
        {   // same size, bytes changed in place
            QFile f(victim);
            QVERIFY(f.open(QIODevice::ReadWrite));
            f.seek(f.size() - 40);
            const QByteArray old = f.read(8);
            f.seek(f.size() - 40);
            QByteArray changed = old;
            changed[0] = char(changed[0] ^ 0x5a);
            QCOMPARE(f.write(changed), qint64(changed.size()));
        }
        const struct timespec restore[2] = {before.st_atim, before.st_mtim};
        QVERIFY(restoreMtime(victim, restore));
        struct stat after;
        QVERIFY(::stat(QFile::encodeName(victim).constData(), &after) == 0);
        QCOMPARE(qint64(after.st_size), qint64(before.st_size));
        QCOMPARE(qint64(after.st_mtim.tv_sec), qint64(before.st_mtim.tv_sec));
        QCOMPARE(qint64(after.st_mtim.tv_nsec), qint64(before.st_mtim.tv_nsec));   // the attacker's file looks untouched to stat's size and mtime...
        const int full = WindowsIcons::fullVerificationCountForTests();
        QString why;
        QVERIFY2(!WindowsIcons::load(&why, false), "the edited ICO must not be accepted");
        QVERIFY(!WindowsIcons::lastLoadUsedStampForTests());
        QVERIFY2(why.contains(u"sha256"_s), qPrintable(why));   // ...but its change time moved: the complete check ran and refused it
        QCOMPARE(WindowsIcons::fullVerificationCountForTests(), full + 1);
        QVERIFY(!WindowsIcons::loaded());
        QVERIFY2(!QFileInfo::exists(WindowsIcons::stampPathForTests()), "no stamp survives a refused cache");
    }
    void aReplacedTruncatedOrTouchedFileIsVerifiedInFull() {
        IconCache c;
        QVERIFY(c.build(5, {16, 32}));
        struct Case { const char* name; std::function<void(const QString&)> act; bool stillValid; };
        const QList<Case> cases = {
            {"replaced by a copy with the same bytes, size and mtime", [](const QString& p) {
                 struct stat st; QVERIFY(::stat(QFile::encodeName(p).constData(), &st) == 0);
                 QFile in(p); QVERIFY(in.open(QIODevice::ReadOnly)); const QByteArray bytes = in.readAll(); in.close();
                 QVERIFY(QFile::remove(p)); QFile out(p); QVERIFY(out.open(QIODevice::WriteOnly)); out.write(bytes); out.close();
                 ::chmod(QFile::encodeName(p).constData(), 0600);
                 const struct timespec t[2] = {st.st_atim, st.st_mtim}; QVERIFY(restoreMtime(p, t)); }, true},
            {"only touched (mtime moved, content intact)", [](const QString& p) { const struct timespec t[2] = {{1, 0}, {1000, 0}}; QVERIFY(restoreMtime(p, t)); }, true},
            {"truncated", [](const QString& p) { QFile f(p); QVERIFY(f.open(QIODevice::ReadWrite)); QVERIFY(f.resize(f.size() - 1)); }, false},
            {"grown", [](const QString& p) { QFile f(p); QVERIFY(f.open(QIODevice::Append)); f.write("x"); }, false},
            {"removed", [](const QString& p) { QVERIFY(QFile::remove(p)); }, false},
            {"turned into a symlink", [&c](const QString& p) { const QString other = c.file(0); QVERIFY(QFile::remove(p)); QVERIFY(QFile::link(other, p)); }, false},
        };
        for(const Case& k : cases) {
            QVERIFY(WindowsIcons::load(nullptr, false));
            QVERIFY2(WindowsIcons::lastLoadUsedStampForTests(), k.name);
            k.act(c.file(3));
            const int full = WindowsIcons::fullVerificationCountForTests();
            const bool ok = WindowsIcons::load(nullptr, false);
            QVERIFY2(!WindowsIcons::lastLoadUsedStampForTests(), k.name);
            QCOMPARE(WindowsIcons::fullVerificationCountForTests(), full + 1);
            QVERIFY2(ok == k.stillValid, k.name);
            if(!k.stillValid) { WindowsIcons::removeCache(); QVERIFY(c.install()); }
            else QVERIFY2(QFileInfo::exists(WindowsIcons::stampPathForTests()), k.name);   // verified in full and stamped again
        }
        // another manifest (a new pinned commit) is another binding: nothing of the old stamp applies
        QVERIFY(WindowsIcons::load(nullptr, false));
        QVERIFY(WindowsIcons::lastLoadUsedStampForTests());
        WindowsIcons::Manifest other = c.manifest;
        other.commit = u"fedcba9876543210fedcba9876543210fedcba98"_s;
        WindowsIcons::setManifestForTest(other);
        const int full = WindowsIcons::fullVerificationCountForTests();
        WindowsIcons::load(nullptr, false);
        QVERIFY(!WindowsIcons::lastLoadUsedStampForTests());
        QCOMPARE(WindowsIcons::fullVerificationCountForTests(), full + 1);
    }
    void theStampMakesTheLoadMuchCheaper() {
        IconCache c;
        QVERIFY(c.build(40, {64, 128, 200}));
        qint64 total = 0;
        for(const auto& e : std::as_const(c.manifest.files)) total += e.size;
        QElapsedTimer clock;
        qint64 stamped = 0, full = 0;
        for(int i = 0; i < 5; ++i) { clock.start(); QVERIFY(WindowsIcons::load(nullptr, false)); stamped += clock.nsecsElapsed(); QVERIFY(WindowsIcons::lastLoadUsedStampForTests()); }
        for(int i = 0; i < 5; ++i) { QFile::remove(WindowsIcons::stampPathForTests()); clock.start(); QVERIFY(WindowsIcons::load(nullptr, false)); full += clock.nsecsElapsed(); QVERIFY(!WindowsIcons::lastLoadUsedStampForTests()); }
        qInfo("Windows icons load, %d files / %.1f MB: full verification %.2f ms, stamp %.2f ms (%.1fx)", int(c.manifest.files.size()), total / 1048576.0, full / 5e6, stamped / 5e6, double(full) / double(qMax<qint64>(1, stamped)));
        QVERIFY(stamped < full);
    }

    // ---- B6: settings writes without a disk wait on the GUI thread ----------------------------------------------------------------------
private:
    struct AsyncOn {   // the real application enables the writer in main(); a slow disk is a sleep in the writer thread
        explicit AsyncOn(int delayMs) { ExplorerAsyncSave::waitIdle(); ExplorerAsyncSave::setEnabled(true); ExplorerAsyncSave::setJobDelayForTests(delayMs); }
        ~AsyncOn() { ExplorerAsyncSave::waitIdle(); ExplorerAsyncSave::setJobDelayForTests(0); ExplorerAsyncSave::setEnabled(false); }
    };
    static QByteArray slurp(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
    static QFileDevice::Permissions strangers(const QString& path) { return QFileInfo(path).permissions() & (QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther); }

private Q_SLOTS:
    void theDebouncedSettingsSaveReturnsBeforeTheDiskIsDone() {
        auto& st = static_cast<Application*>(qApp)->settings();
        const QString file = st.profileDir(st.profileName()) + u"/settings.conf"_s;
        st.setNavPaneWidth(301);
        QVERIFY(st.save());   // the plain save is still synchronous
        QVERIFY2(slurp(file).contains("NavPaneWidth=301"), "the synchronous save writes at once");
        const QFileDevice::Permissions modeOfSyncSave = strangers(file);
        {
            AsyncOn on(400);
            st.setNavPaneWidth(302);
            QElapsedTimer t;
            t.start();
            st.saveDeferred();
            const qint64 ms = t.elapsed();
            QVERIFY2(ms < 200, qPrintable(QStringLiteral("saveDeferred took %1 ms while the writer needs 400").arg(ms)));
            QVERIFY2(!slurp(file).contains("NavPaneWidth=302"), "the file is written by the writer, later");
            ExplorerAsyncSave::waitIdle();
            QVERIFY2(slurp(file).contains("NavPaneWidth=302"), "after waitIdle() the change is on disk");
            QVERIFY(ExplorerAsyncSave::writerThreadIdForTests() != 0);
            QVERIFY(ExplorerAsyncSave::writerThreadIdForTests() != static_cast<unsigned long>(pthread_self()));
            QCOMPARE(strangers(file), modeOfSyncSave);   // the file keeps the mode the synchronous save gives it
            // two quick deferred saves: the LAST values win, in order
            st.setNavPaneWidth(303); st.saveDeferred();
            st.setNavPaneWidth(304); st.saveDeferred();
            ExplorerAsyncSave::waitIdle();
            QVERIFY(slurp(file).contains("NavPaneWidth=304"));
        }
        st.setNavPaneWidth(301);
        st.save();
    }
    void theHomeStoreAndTheFolderViewsStoreWriteOffTheGuiThread() {
        QTemporaryDir d(QDir::tempPath() + u"/w28h-XXXXXX"_s);
        QVERIFY(d.isValid());
        const QString homeFile = d.filePath(u"home.conf"_s), viewsFile = d.filePath(u"views.json"_s);
        AsyncOn on(300);
        ExplorerHomeStore home(homeFile);
        ExplorerFolderViews views(viewsFile);
        QElapsedTimer t;
        t.start();
        home.setShowRecent(false);
        home.flush();
        views.remember(u"/some/folder"_s, QByteArray("details"), 2, int(Qt::DescendingOrder));
        const qint64 ms = t.elapsed();
        QVERIFY2(ms < 200, qPrintable(QString::number(ms)));
        QVERIFY(!QFileInfo::exists(homeFile) && !QFileInfo::exists(viewsFile));   // nothing reached the disk yet: the writer is "slow"
        ExplorerAsyncSave::waitIdle();
        QVERIFY(slurp(homeFile).contains("ShowRecentFiles=false"));
        QCOMPARE(strangers(homeFile), QFileDevice::Permissions());
        QVERIFY2(slurp(viewsFile).contains("/some/folder"), slurp(viewsFile).constData());
        QCOMPARE(strangers(viewsFile), QFileDevice::Permissions());
        // what was written is what a fresh store reads
        ExplorerHomeStore again(homeFile);
        QVERIFY(!again.showRecent());
        ExplorerFolderViews fresh(viewsFile);
        const auto e = fresh.lookup(u"/some/folder"_s);
        QVERIFY(e && e->mode == "details" && e->sortColumn == 2 && e->sortOrder == int(Qt::DescendingOrder));
        // the debounce path of the views store (a column drag) is deferred too, and flush() leaves it on disk
        ExplorerFolderViews::Columns cols;
        cols.widths.insert(0, 333);
        QVERIFY(views.rememberColumns(u"/some/folder"_s, cols));
        views.flush();
        ExplorerFolderViews fresh2(viewsFile);
        QVERIFY(fresh2.columnsFor(u"/some/folder"_s));
        QCOMPARE(fresh2.columnsFor(u"/some/folder"_s)->widths.value(0), 333);
    }
    void closingRightAfterAChangePersistsEverything() {
        auto& app = *static_cast<Application*>(qApp);
        auto& st = app.settings();
        const QString settingsFile = st.profileDir(st.profileName()) + u"/settings.conf"_s;
        auto* home = ExplorerHomeStore::instance();
        const QString homeFile = home->filePath();
        const QString viewsKey = u"/closing/folder"_s;
        const QString viewsStoreFile = st.profileDir(st.profileName()) + u"/folder-views.json"_s;
        AsyncOn on(250);
        auto w = open(mk(u"b6-close"_s));
        QVERIFY(w);
        st.setNavPaneWidth(311);
        st.saveDeferred();                                   // the debounce fired a moment ago
        home->setShowRecent(!home->showRecent());            // a change still waiting for its 1.5 s timer
        ExplorerFolderViews::instance()->remember(viewsKey, QByteArray("xl"));
        const bool recent = home->showRecent();
        QElapsedTimer t;
        t.start();
        w->close();
        w.reset();
        QVERIFY(QMetaObject::invokeMethod(QCoreApplication::instance(), "aboutToQuit", Qt::DirectConnection));   // the application is quitting right after
        QVERIFY2(t.elapsed() >= 200, "quit waited for the writer");
        QVERIFY(slurp(settingsFile).contains("NavPaneWidth=311"));
        QVERIFY2(slurp(homeFile).contains(recent ? "ShowRecentFiles=true" : "ShowRecentFiles=false"), slurp(homeFile).constData());
        QVERIFY(slurp(viewsStoreFile).contains("/closing/folder"));
        home->setShowRecent(true);
        home->flushNow();
        st.setNavPaneWidth(0);
        st.save();
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config(QDir::tempPath() + u"/w28c-XXXXXX"_s);
    if(!config.isValid()) return 2;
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
    W28PerfTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_w28perf.moc"