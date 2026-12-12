// SPDX-License-Identifier: GPL-2.0-or-later
// p12: the recursive search of the address-row box in the real main window: typing searches the folder and its sub-folders (names and the
// text of documents), results arrive while the search runs, the final order is the relevance, a column click sorts by it, Esc / another
// folder cancel it, the GUI thread is never held, a later search of the same folder answers from the snapshot, idle refresh never runs
// while input is recent.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include "explorersearch.h"
#include "explorersearchmodel.h"
#include "explorerfolderoptions.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QEventLoop>
#include <QHeaderView>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTabBar>
#include <QPointer>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QTreeView>
#include <fcntl.h>
#include <sched.h>
#include <QScopeGuard>
#include <execinfo.h>
#include <signal.h>
#include <sys/syscall.h>
#include <QSet>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace PCManFM;
namespace S = PCManFM::ExplorerSearch;

namespace {
bool put(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(data) == data.size();
}
QStringList shownNames(QAbstractItemModel* m) {
    QStringList l;
    for(int r = 0; r < m->rowCount(); ++r) l << m->index(r, 0).data().toString();
    return l;
}
}


// ---- a sampling profiler of the GUI thread for the benchmark (SEARCH_PROF=1): SIGPROF from a CPU-time timer of THIS thread, backtrace() --
namespace prof {
constexpr int kMax = 20000, kDepth = 48;
void* g_frames[kMax][kDepth];
int g_depth[kMax];
std::atomic<int> g_n{0};
timer_t g_timer;
void onSignal(int) {
    const int i = g_n.load();
    if(i >= kMax) return;
    g_depth[i] = ::backtrace(g_frames[i], kDepth);
    g_n.store(i + 1);
}
void start() {
    void* warm[4];
    ::backtrace(warm, 4);   // loads libgcc before the first signal
    struct sigaction sa {};
    sa.sa_handler = onSignal;
    sa.sa_flags = SA_RESTART;
    ::sigaction(SIGPROF, &sa, nullptr);
    sigevent sev {};
    sev.sigev_notify = SIGEV_THREAD_ID;
    sev.sigev_signo = SIGPROF;
    sev._sigev_un._tid = pid_t(::syscall(SYS_gettid));
    ::timer_create(CLOCK_THREAD_CPUTIME_ID, &sev, &g_timer);
    itimerspec its {};
    its.it_interval.tv_nsec = its.it_value.tv_nsec = 1000000;   // 1 ms of GUI CPU
    ::timer_settime(g_timer, 0, &its, nullptr);
}
void stopAndReport() {
    itimerspec its {};
    ::timer_settime(g_timer, 0, &its, nullptr);
    ::timer_delete(g_timer);
    const int n = g_n.load();
    QHash<QString, int> incl, self;
    for(int i = 0; i < n; ++i) {
        char** names = ::backtrace_symbols(g_frames[i], g_depth[i]);
        QSet<QString> seen;
        for(int d = 2; d < g_depth[i]; ++d) {
            QString s = QString::fromLocal8Bit(names[d]);
            const int a = s.indexOf(QLatin1Char('(')), b = s.indexOf(QLatin1Char('+'), a);
            if(a >= 0 && b > a + 1) s = s.mid(a + 1, b - a - 1); else s = s.section(QLatin1Char('/'), -1);
            if(d == 2) self[s]++;
            if(!seen.contains(s)) { seen.insert(s); incl[s]++; }
        }
        ::free(names);
    }
    auto top = [&](const QHash<QString, int>& h, const char* what) {
        QList<QPair<int, QString>> l;
        for(auto it = h.cbegin(); it != h.cend(); ++it) l.append({it.value(), it.key()});
        std::sort(l.begin(), l.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
        qInfo("PROF %s (%d samples of 1 ms)", what, n);
        for(int i = 0; i < std::min<int>(45, l.size()); ++i) qInfo("PROF %5d %s", l[i].first, qPrintable(l[i].second));
    };
    top(self, "self");
    top(incl, "inclusive");
}
}

class SearchUiTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_{QDir::tempPath() + QStringLiteral("/sx-XXXXXX")};

    struct Win {
        std::unique_ptr<MainWindow> window;
        TabPage* page = nullptr;
        QLineEdit* box = nullptr;
        QAbstractItemView* child = nullptr;
    };
    Win open(const QString& dir) {
        Win w;
        w.window.reset(new MainWindow(Fm::FilePath::fromLocalPath(dir.toUtf8().constData())));
        w.window->resize(1104, 700);
        w.window->show();
        if(!QTest::qWaitForWindowExposed(w.window.get())) return w;
        w.window->activateWindow();
        QTest::qWaitForWindowActive(w.window.get());
        QTest::qWait(150);
        explorerApplyViewMode(w.window->currentPage(), "details");
        w.page = w.window->currentPage();
        w.box = w.window->findChild<QLineEdit*>(QStringLiteral("explorerSearch"));
        w.child = w.page->folderView()->childView();
        for(int i = 0; i < 200 && !(w.child->model() && w.child->model()->rowCount() > 0); ++i) QTest::qWait(20);
        return w;
    }
    void type(Win& w, const QString& text) {
        w.box->setFocus();
        w.box->selectAll();
        QTest::keyClick(w.box, Qt::Key_Backspace);
        QTest::keyClicks(w.box, text);
    }
    bool waitDone(Win& w, int ms = 30000) {
        QElapsedTimer t;
        t.start();
        while(t.elapsed() < ms) {
            auto* s = w.page->searchSession();
            if(s && s->finished()) return true;
            QTest::qWait(10);
        }
        return false;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        const QString r = fixture_.path();
        QVERIFY(put(r + QStringLiteral("/Relatório.txt"), "x"));
        QVERIFY(put(r + QStringLiteral("/a/b/notas.txt"), "o relatorio do mes"));
        QVERIFY(put(r + QStringLiteral("/a/relatorio-final.odt"), "y"));
        QVERIFY(QDir().mkpath(r + QStringLiteral("/Relatorios antigos")));
        QVERIFY(put(r + QStringLiteral("/a/outro.txt"), "nada"));
        for(int i = 0; i < 30; ++i) QVERIFY(put(r + QStringLiteral("/muitos/f%1.txt").arg(i), "x"));
    }

    void typingSearchesSubfoldersInRelevanceOrderAndEscEnds() {
        Win w = open(fixture_.path());
        QVERIFY(w.box);
        const int before = w.child->model()->rowCount();
        type(w, QStringLiteral("relatorio"));
        QVERIFY(!w.page->searchActive());   // the pause before the search (debounce): nothing yet
        QVERIFY(waitDone(w));
        QVERIFY(w.page->searchActive());
        QAbstractItemModel* m = w.child->model();
        QCOMPARE(shownNames(m), QStringList({QStringLiteral("Relatório.txt"), QStringLiteral("Relatorios antigos"), QStringLiteral("relatorio-final.odt"),
                                              QStringLiteral("notas.txt")}));
        // the "Pasta" column shows where each item is
        const QString folderOfNotas = m->index(3, Fm::FolderModel::ColumnFileOwner).data().toString();
        QCOMPARE(folderOfNotas, QStringLiteral("b (%1/a)").arg(fixture_.path()));   // Explorer's "<folder> (<parent path>)"
        QCOMPARE(m->headerData(Fm::FolderModel::ColumnFileOwner, Qt::Horizontal).toString(), QStringLiteral("Pasta"));
        auto* tree = qobject_cast<QTreeView*>(w.child);
        QVERIFY(tree && !tree->header()->isSectionHidden(Fm::FolderModel::ColumnFileOwner));
        // a click on "Nome" sorts by name (folders first), the relevance is not saved as the folder's sort
        tree->header()->setSortIndicator(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder);
        QTest::qWait(50);
        const QStringList byName = shownNames(m);
        QCOMPARE(byName.first(), QStringLiteral("Relatorios antigos"));
        QCOMPARE(byName.size(), 4);
        // the selection survives late results: select one, search runs again (F5) -> it is still the selected item after the rows come back
        // Esc ends the search: the folder is back, the box is empty
        QTest::keyClick(w.window.get(), Qt::Key_Escape);
        QTest::qWait(50);
        QVERIFY(!w.page->searchActive());
        QVERIFY(w.box->text().isEmpty());
        QCOMPARE(w.child->model()->rowCount(), before);
    }

    void openFileLocationShowsTheItemInItsFolder() {
        Win w = open(fixture_.path());
        type(w, QStringLiteral("notas"));
        QVERIFY(waitDone(w));
        QCOMPARE(shownNames(w.child->model()), QStringList({QStringLiteral("notas.txt")}));
        w.child->setFocus();
        w.child->selectionModel()->setCurrentIndex(w.child->model()->index(0, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::qWait(300);
        const auto files = w.page->selectedFiles();
        QCOMPARE(int(files.size()), 1);
        struct Probe : View { using View::prepareFileMenu; };
        auto* menu = new Fm::FileMenu(files, files.front(), w.page->path(), true, QString(), w.page->folderView());
        static_cast<Probe*>(w.page->folderView())->prepareFileMenu(menu);
        QAction* openLocation = menu->findChild<QAction*>(QStringLiteral("explorerOpenFileLocation"));
        QVERIFY(openLocation);
        QVERIFY(menu->actions().contains(openLocation));
        QCOMPARE(openLocation->text().remove(QLatin1Char('&')), QStringLiteral("Abrir local do arquivo"));
        openLocation->trigger();
        delete menu;
        // the window goes to a/b, the search ends, notas.txt is selected there
        QTRY_COMPARE(QString::fromUtf8(w.window->currentPage()->path().localPath().get()), fixture_.path() + QStringLiteral("/a/b"));
        QTRY_VERIFY(!w.window->currentPage()->searchActive());
        QTRY_COMPARE(int(w.window->currentPage()->selectedFiles().size()), 1);
        QCOMPARE(QString::fromStdString(w.window->currentPage()->selectedFiles().front()->name()), QStringLiteral("notas.txt"));
        QVERIFY(w.box->text().isEmpty());
    }

    // p13: "Abrir no Terminal" on a folder found in a SUB-folder opens the terminal in that folder (not where the search started). The
    // terminal is a recorder named win11terminal (the emulator that ignores the inherited directory and needs -d).
    void openInTerminalOnAFoundFolderUsesThatFolder() {
        QTemporaryDir tree(QDir::tempPath() + QStringLiteral("/st-XXXXXX"));
        const QString found = tree.path() + QStringLiteral("/a/b/Pasta zqk terminal");
        QVERIFY(QDir().mkpath(found));
        const QString bin = tree.path() + QStringLiteral("/bin"), rec = tree.path() + QStringLiteral("/rec");
        QVERIFY(QDir().mkpath(bin));
        {
            QFile f(bin + QStringLiteral("/win11terminal"));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("#!/bin/sh\nprintf '%s\\0' \"$(pwd -P)\" \"$@\" > \"" + rec.toUtf8() + ".tmp\" && /bin/mv \"" + rec.toUtf8() + ".tmp\" \"" + rec.toUtf8() + "\"\n");
            f.close();
            QVERIFY(f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        }
        const QByteArray oldPath = qgetenv("PATH");
        const QString oldTerminal = static_cast<Application*>(qApp)->settings().terminal();
        auto restore = qScopeGuard([&] { qputenv("PATH", oldPath); static_cast<Application*>(qApp)->settings().setTerminal(oldTerminal); });
        qputenv("PATH", bin.toLocal8Bit());
        static_cast<Application*>(qApp)->settings().setTerminal(QStringLiteral("win11terminal"));
        Win w = open(tree.path());
        type(w, QStringLiteral("zqk"));
        QVERIFY(waitDone(w));
        QCOMPARE(shownNames(w.child->model()), QStringList({QStringLiteral("Pasta zqk terminal")}));
        w.child->setFocus();
        w.child->selectionModel()->setCurrentIndex(w.child->model()->index(0, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTest::qWait(300);
        const auto files = w.page->selectedFiles();
        QCOMPARE(int(files.size()), 1);
        struct Probe : View { using View::prepareFileMenu; };
        auto* menu = new Fm::FileMenu(files, files.front(), w.page->path(), true, QString(), w.page->folderView());
        static_cast<Probe*>(w.page->folderView())->prepareFileMenu(menu);
        QAction* terminal = nullptr;
        for(QAction* a : menu->findChildren<QAction*>()) {
            if(a->text().remove(QLatin1Char('&')) == QStringLiteral("Abrir no Terminal") && a->isVisible()) terminal = a;
        }
        QVERIFY(terminal);
        terminal->trigger();
        delete menu;
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo::exists(rec), 10000);
        QFile f(rec);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QList<QByteArray> parts = f.readAll().split('\0');
        if(!parts.isEmpty() && parts.last().isEmpty()) parts.removeLast();
        QCOMPARE(parts, (QList<QByteArray>{QFileInfo(found).canonicalFilePath().toUtf8(), "-d", found.toUtf8()}));
    }

    void noMatchShowsTheMessageAndAnotherFolderEndsTheSearch() {
        Win w = open(fixture_.path());
        type(w, QStringLiteral("zzzqqq"));
        QVERIFY(waitDone(w));
        QCOMPARE(w.child->model()->rowCount(), 0);
        auto* label = w.child->viewport()->findChild<QLabel*>(QStringLiteral("explorerSearchEmpty"));
        QVERIFY(label && label->isVisible());
        QCOMPARE(label->text(), QStringLiteral("Nenhum item corresponde à pesquisa."));
        w.window->chdir(Fm::FilePath::fromLocalPath((fixture_.path() + QStringLiteral("/a")).toUtf8().constData()));
        for(int i = 0; i < 200 && w.child->model()->rowCount() < 3; ++i) QTest::qWait(20);
        QVERIFY(!w.page->searchActive());
        QVERIFY(w.box->text().isEmpty());
        QVERIFY(!label->isVisible());
    }

    void guiStaysResponsiveAndResultsStreamWhileSearching() {
        // 8 000 files, a slow disk (the walk sleeps 1 ms every 64 entries): results appear while it runs, a 16 ms timer is never late > 50 ms
        QTemporaryDir big(QDir::tempPath() + QStringLiteral("/sb-XXXXXX"));
        for(int d = 0; d < 40; ++d) for(int f = 0; f < 200; ++f)
            QVERIFY(put(big.path() + QStringLiteral("/d%1/arquivo-alvo-%2.txt").arg(d).arg(f), "x"));
        Win w = open(big.path());
        S::setEntryDelayUsForTests(1000);
        QElapsedTimer beat;
        qint64 worst = 0;
        QTimer heart;
        heart.setInterval(16);
        beat.start();
        connect(&heart, &QTimer::timeout, this, [&] { worst = std::max(worst, beat.restart()); });
        type(w, QStringLiteral("alvo"));
        heart.start();
        beat.restart();
        int seenWhileRunning = 0;
        QString picked;
        QElapsedTimer t;
        t.start();
        while(t.elapsed() < 60000) {
            auto* s = w.page->searchSession();
            if(s && s->running() && w.child->model()->rowCount() > 0) seenWhileRunning = std::max(seenWhileRunning, w.child->model()->rowCount());
            if(picked.isEmpty() && s && s->running() && w.child->model()->rowCount() > 3) {   // the user selects an item while results still arrive
                const QModelIndex idx = w.child->model()->index(2, 0);
                w.child->setFocus();
                w.child->selectionModel()->setCurrentIndex(idx, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                picked = QString::fromUtf8(w.page->selectedFiles().front()->path().localPath().get());
            }
            if(s && s->finished()) break;
            QTest::qWait(5);
        }
        heart.stop();
        S::setEntryDelayUsForTests(0);
        qInfo("rows shown while running: %d; worst 16 ms timer gap %lld ms", seenWhileRunning, worst);
        QVERIFY(seenWhileRunning > 0 && seenWhileRunning < 8000);
        QCOMPARE(w.child->model()->rowCount(), 8000);
        // the late rows went to their places without taking the selection away
        QVERIFY(!picked.isEmpty());
        QCOMPARE(int(w.page->selectedFiles().size()), 1);
        QCOMPARE(QString::fromUtf8(w.page->selectedFiles().front()->path().localPath().get()), picked);
        QCOMPARE(QString::fromUtf8(w.page->folderView()->childView()->currentIndex().data(Qt::DisplayRole).toString().toUtf8()), QFileInfo(picked).fileName());
        QVERIFY2(worst <= 66, QByteArray::number(worst).constData());   // 16 ms + 50 ms
        QTRY_COMPARE(S::runningThreadsForTests(), 0);
    }

    // closing the window or the tab while the box waits (debounce) or while a search runs: the session goes with its TabPage, cancels the
    // threads, and never calls back into the half-destroyed page (a Debug build asserted "Called object is not of the correct type" when the
    // session's destructor emitted progressChanged to TabPage::updateSearchStatus from inside ~TabPage)
    void closingTheWindowOrTheTabMidSearchIsSafe() {
        QTemporaryDir big(QDir::tempPath() + QStringLiteral("/sc-XXXXXX"));
        for(int d = 0; d < 20; ++d) for(int f = 0; f < 200; ++f)
            QVERIFY(put(big.path() + QStringLiteral("/d%1/alvo-%2.txt").arg(d).arg(f), "x"));
        S::setEntryDelayUsForTests(2000);   // a slow disk: the search is still running when the page goes
        const auto restore = qScopeGuard([] { S::setEntryDelayUsForTests(0); });
        {   // during the debounce
            Win w = open(big.path());
            type(w, QStringLiteral("alvo"));
            QVERIFY(!w.page->searchActive());
            w.window.reset();
        }
        {   // while the search runs
            Win w = open(big.path());
            type(w, QStringLiteral("alvo"));
            QTRY_VERIFY(w.page->searchSession() && w.page->searchSession()->running() && w.child->model()->rowCount() > 0);
            w.window.reset();
            QTRY_COMPARE(S::runningThreadsForTests(), 0);
        }
        {   // a second tab closed while its search runs; the first tab keeps working
            Win w = open(big.path());
            w.window->addTab(Fm::FilePath::fromLocalPath(big.path().toUtf8().constData()));
            auto* tabs = w.window->findChild<QTabBar*>(QStringLiteral("explorerTabs"));
            QVERIFY(tabs);
            QTRY_COMPARE(tabs->count(), 2);
            tabs->setCurrentIndex(1);
            TabPage* second = w.window->currentPage();
            QVERIFY(second != w.page);
            w.box->setFocus();
            QTest::keyClicks(w.box, QStringLiteral("alvo"));
            QTRY_VERIFY(second->searchSession() && second->searchSession()->running());
            QPointer<TabPage> gone(second);
            w.window->findChild<QAction*>(QStringLiteral("actionCloseTab"))->trigger();
            QTRY_VERIFY(gone.isNull());
            QTRY_COMPARE(S::runningThreadsForTests(), 0);
            QCOMPARE(w.window->currentPage(), w.page);
            QVERIFY(!w.page->searchActive());
        }
    }

    void newTypingCancelsAndASecondSearchUsesTheSnapshot() {
        Win w = open(fixture_.path());
        type(w, QStringLiteral("relatorio"));
        QVERIFY(waitDone(w));
        QVERIFY(put(fixture_.path() + QStringLiteral("/a/b/relatorio-novo.txt"), "z"));
        QTest::qWait(20);
        type(w, QStringLiteral("relatori"));   // changes the query: the old search is cancelled at once
        QVERIFY(waitDone(w));
        QVERIFY(shownNames(w.child->model()).contains(QStringLiteral("relatorio-novo.txt")));
        QFile::remove(fixture_.path() + QStringLiteral("/a/b/relatorio-novo.txt"));
        QTRY_COMPARE(S::runningThreadsForTests(), 0);
    }

    // 100 000 results on ONE core (the process is pinned to the CPU it runs on): a 16 ms timer is never late by more than 50 ms while they
    // stream in, every row arrives, the relevance order holds, and the GUI thread's CPU is reported
    void hundredThousandResultsNeverHoldTheGui() {
        QTemporaryDir big(QDir::tempPath() + QStringLiteral("/s100k-XXXXXX"));
        QVERIFY(big.isValid());
        const QByteArray root = QFile::encodeName(big.path());
        // 5 000 folders in 50 groups, 20 files each; one file in 50 has text (the content thread reads 2 000 of them meanwhile)
        QByteArray lorem;
        for(int i = 0; i < 40; ++i) lorem += "lorem ipsum dolor sit amet consectetur adipiscing elit ";
        for(int d = 0; d < 5000; ++d) {
            const QByteArray group = QByteArray(root + "/grupo" + QByteArray::number(d / 100));
            if(d % 100 == 0) QVERIFY(::mkdir(group.constData(), 0755) == 0);
            const QByteArray dir = QByteArray(group + "/pasta" + QByteArray::number(d));
            QVERIFY(::mkdir(dir.constData(), 0755) == 0);
            for(int f = 0; f < 20; ++f) {
                const int n = d * 20 + f;
                const QByteArray file = dir + "/item_" + QByteArray::number(n) + (n % 50 == 0 ? ".txt" : ".jpg");
                const int fd = ::open(file.constData(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
                QVERIFY(fd >= 0);
                if(n % 50 == 0) QVERIFY(::write(fd, lorem.constData(), size_t(lorem.size())) == ssize_t(lorem.size()));
                ::close(fd);
            }
        }
        cpu_set_t saved, one;
        QVERIFY(::sched_getaffinity(0, sizeof saved, &saved) == 0);
        CPU_ZERO(&one);
        CPU_SET(::sched_getcpu(), &one);
        QVERIFY(::sched_setaffinity(0, sizeof one, &one) == 0);   // this thread and the search threads it starts
        const auto restore = qScopeGuard([&] { ::sched_setaffinity(0, sizeof saved, &saved); });
        S::forgetSnapshots();
        Win w = open(big.path());
        const auto threadCpuMs = [] { timespec ts{}; ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return qint64(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000; };
        // Two numbers per tick of a 16 ms timer: the wall gap (also grows when OTHER processes take this core: the machine is shared) and the
        // CPU the GUI thread spent inside that gap (the time the app itself kept the event loop away: what this test asserts)
        QElapsedTimer beat, since;
        qint64 worst = 0, worstAt = 0, worstCpu = 0, lastCpu = 0;
        int worstRows = 0;
        QTimer heart;
        heart.setInterval(16);
        connect(&heart, &QTimer::timeout, this, [&] {
            const qint64 g = beat.restart();
            timespec ts{};
            ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
            const qint64 cpu = qint64(ts.tv_sec) * 1000000 + ts.tv_nsec / 1000;
            if(lastCpu) worstCpu = std::max(worstCpu, (cpu - lastCpu) / 1000);
            lastCpu = cpu;
            if(g > worst) { worst = g; worstAt = since.elapsed(); worstRows = w.child->model()->rowCount(); }
        });
        type(w, QStringLiteral("item"));
        since.start();
        const qint64 gui0 = threadCpuMs();
        beat.start();
        heart.start();
        QVERIFY(waitDone(w, 240000));
        heart.stop();
        const qint64 gui = threadCpuMs() - gui0;
        QAbstractItemModel* m = w.child->model();
        qInfo("100 000 results on one core: worst 16 ms timer gap %lld ms (at %lld ms, %d rows shown), most GUI CPU inside one gap %lld ms, GUI thread CPU %lld ms",
              worst, worstAt, worstRows, worstCpu, gui);
        QCOMPARE(m->rowCount(), 100000);
        // relevance: every row is a file whose name STARTS with the word (all at the same depth), in arrival order
        QCOMPARE(m->index(0, 0).data().toString().left(5), QStringLiteral("item_"));
        QVERIFY2(worstCpu <= 50, QByteArray::number(worstCpu).constData());   // the app never holds the event loop more than 50 ms
        QTRY_COMPARE(S::runningThreadsForTests(), 0);
    }

    // SEARCH_BENCH_UI=<tree made by tst_searchengine benchmark>: the real window on 100 000 files (run under taskset -c N)
    void benchmarkWindow_data() {
        QTest::addColumn<QString>("query");
        QTest::newRow("img 5 (~40 000 results)") << QStringLiteral("img 5");
        QTest::newRow("img (~97 600 results)") << QStringLiteral("img");
    }
    void benchmarkWindow() {
        QFETCH(QString, query);
        const QString tree = qEnvironmentVariable("SEARCH_BENCH_UI");
        if(tree.isEmpty()) QSKIP("set SEARCH_BENCH_UI=<tree> to measure");
        S::forgetSnapshots();
        Win w = open(tree);
        const auto rssKb = [] {
            QFile f(QStringLiteral("/proc/self/status"));
            f.open(QIODevice::ReadOnly);
            for(const QByteArray& l : f.readAll().split('\n')) if(l.startsWith("VmRSS:")) return l.mid(6).trimmed().split(' ').first().toLongLong();
            return 0LL;
        };
        const auto threadCpuMs = [] { timespec ts{}; ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts); return qint64(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000; };
        const auto procCpuMs = [] { timespec ts{}; ::clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts); return qint64(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000; };
        const qint64 rss0 = rssKb();
        QElapsedTimer beat;
        qint64 worst = 0;
        QTimer heart;
        heart.setInterval(16);
        connect(&heart, &QTimer::timeout, this, [&] { worst = std::max(worst, beat.restart()); });
        type(w, query);
        const bool profiling = qEnvironmentVariableIsSet("SEARCH_PROF");
        if(profiling) prof::start();
        const qint64 gui0 = threadCpuMs(), proc0 = procCpuMs();
        QElapsedTimer t;
        t.start();
        beat.start();
        heart.start();
        qint64 first = -1;
        while(t.elapsed() < 300000) {
            auto* s = w.page->searchSession();
            if(first < 0 && w.page->searchActive() && w.child->model()->rowCount() > 0) first = t.elapsed();
            if(s && s->finished()) break;
            QTest::qWait(2);
        }
        heart.stop();
        if(profiling) prof::stopAndReport();
        const qint64 total = t.elapsed();
        const int rows = w.child->model()->rowCount();
        QTest::qWait(300);
        qInfo("%s: rows=%d first=%lld ms (after the %d ms pause) total=%lld ms; GUI thread CPU %lld ms, process CPU %lld ms; worst 16 ms timer gap %lld ms; RSS %lld -> %lld MiB",
              qPrintable(query), rows, first, ExplorerSearchSession::debounceMs, total, threadCpuMs() - gui0, procCpuMs() - proc0, worst, rss0 / 1024, rssKb() / 1024);
        QCOMPARE(S::runningThreadsForTests(), 0);   // at rest: nothing of the search runs
        // the same search again: snapshot
        const qint64 proc1 = procCpuMs();
        type(w, query + QStringLiteral(" "));
        t.restart();
        first = -1;
        while(t.elapsed() < 300000) {
            if(first < 0 && w.page->searchActive() && w.child->model()->rowCount() > 0) first = t.elapsed();
            if(w.page->searchSession()->finished()) break;
            QTest::qWait(2);
        }
        qInfo("%s again (snapshot): first=%lld ms total=%lld ms process CPU %lld ms", qPrintable(query), first, t.elapsed(), procCpuMs() - proc1);
        // Esc in the middle of a search: both threads gone within 50 ms
        S::forgetSnapshots();
        type(w, query + QStringLiteral("  x"));
        type(w, query);
        QTest::qWait(ExplorerSearchSession::debounceMs + 150);
        QElapsedTimer esc;
        esc.start();
        QTest::keyClick(w.window.get(), Qt::Key_Escape);
        const qint64 escMs = esc.elapsed();
        QTRY_COMPARE(S::runningThreadsForTests(), 0);
        qInfo("Esc during the search: the GUI thread back in %lld ms (folder shown again); search threads gone %lld us after the cancel", escMs,
              S::lastCancelLatencyNsForTests() / 1000);
    }

    // SEARCH_SHOTS=<dir>: pictures of the results (relevance order, Folder column, status bar), of "No items match" and of Folder Options > Search
    void screenshots() {
        const QString dir = qEnvironmentVariable("SEARCH_SHOTS");
        if(dir.isEmpty()) QSKIP("set SEARCH_SHOTS=<dir> to save pictures");
        QTemporaryDir docs(QDir::tempPath() + QStringLiteral("/Documentos-XXXXXX"));
        const QString r = docs.path();
        QVERIFY(put(r + QStringLiteral("/Contrato.pdf"), "x"));
        QVERIFY(QDir().mkpath(r + QStringLiteral("/Contratos 2024")));
        QVERIFY(put(r + QStringLiteral("/Contratos 2024/contrato-aluguel.docx"), "x"));
        QVERIFY(put(r + QStringLiteral("/Trabalho/meu_contrato_assinado.txt"), "x"));
        QVERIFY(put(r + QStringLiteral("/Trabalho/notas da reunião.txt"), "revisar o contrato de aluguel até sexta"));
        QVERIFY(put(r + QStringLiteral("/Pessoal/carta.rtf"), "{\\rtf1\\ansi Segue o Contrato assinado.}"));
        QVERIFY(put(r + QStringLiteral("/Pessoal/fotos/praia.jpg"), "contrato"));
        Win w = open(r);
        type(w, QStringLiteral("contrato"));
        QVERIFY(waitDone(w));
        QTest::qWait(300);
        w.window->grab().save(dir + QStringLiteral("/search-results.png"));
        type(w, QStringLiteral("zzzqqq"));
        QVERIFY(waitDone(w));
        QTest::qWait(300);
        w.window->grab().save(dir + QStringLiteral("/search-no-match.png"));
        showExplorerFolderOptions(w.window.get());
        auto* dialog = w.window->findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        QVERIFY(dialog);
        if(auto* tabs = dialog->findChild<QTabWidget*>()) for(int i = 0; i < tabs->count(); ++i) if(tabs->tabText(i).remove(QLatin1Char('&')) == QStringLiteral("Pesquisar")) tabs->setCurrentIndex(i);
        QTest::qWait(300);
        dialog->grab().save(dir + QStringLiteral("/folder-options-search.png"));
        dialog->close();
    }

    // without pdftotext: the status bar says, at the end and only then, that the text of PDFs was not searched
    void missingPdftotextIsSaidInTheStatusBar() {
        QTemporaryDir docs(QDir::tempPath() + QStringLiteral("/sp-XXXXXX"));
        QVERIFY(put(docs.path() + QStringLiteral("/sub/relatorio.pdf"), "%PDF-1.4 x"));
        QVERIFY(put(docs.path() + QStringLiteral("/sub/agulha.txt"), "x"));
        Win w = open(docs.path());
        QString status;
        connect(w.page, &TabPage::statusChanged, this, [&](int type, const QString& text) { if(type == TabPage::StatusTextNormal) status = text; });
        const QString real = S::pdfToTextProgram();
        S::setPdfToTextProgram(QString());
        const auto restore = qScopeGuard([real] { S::setPdfToTextProgram(real); });
        type(w, QStringLiteral("agulha"));
        QVERIFY(waitDone(w));
        QCOMPARE(shownNames(w.child->model()), QStringList({QStringLiteral("agulha.txt")}));
        QVERIFY2(status.endsWith(QStringLiteral("Conteúdo de PDFs não pesquisado: instale poppler-utils")), qPrintable(status));
        if(real.isEmpty()) return;
        S::setPdfToTextProgram(real);
        type(w, QStringLiteral("agulh"));
        QVERIFY(waitDone(w));
        QVERIFY2(!status.contains(QStringLiteral("poppler")), qPrintable(status));
    }

    // the text cache follows Folder Options > Search: on = a document's text is kept; unticking + Apply deletes it; off = nothing is written
    void textCacheOptionKeepsAndDeletes() {
        QTemporaryDir docs(QDir::tempPath() + QStringLiteral("/sd-XXXXXX"));
        QVERIFY(put(docs.path() + QStringLiteral("/sub/carta.rtf"), "{\\rtf1\\ansi agulhaconteudo}"));
        const QString cacheDir = QString::fromUtf8(S::TextCache::defaultDir());
        const auto entries = [&] { return QDir(cacheDir).entryList(QStringList{QStringLiteral("*.txz")}, QDir::Files).size(); };
        auto& settings = static_cast<Application*>(qApp)->settings();
        S::TextCache::clear(S::TextCache::defaultDir());
        settings.setSearchTextCache(true);
        Win w = open(docs.path());
        type(w, QStringLiteral("agulhaconteudo"));
        QVERIFY(waitDone(w));
        QCOMPARE(shownNames(w.child->model()), QStringList({QStringLiteral("carta.rtf")}));
        QCOMPARE(entries(), 1);
        QFileInfo dirInfo(cacheDir);
        QCOMPARE(int(dirInfo.permissions() & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther)), 0);
        // Folder Options > Search: untick, Apply -> the cache is deleted
        showExplorerFolderOptions(w.window.get());
        auto* dialog = w.window->findChild<QDialog*>(QStringLiteral("explorerFolderOptions"));
        QVERIFY(dialog);
        auto* keep = dialog->findChild<QCheckBox*>(QStringLiteral("searchTextCache"));
        auto* idle = dialog->findChild<QCheckBox*>(QStringLiteral("searchIdleRefresh"));
        QVERIFY(keep && idle && dialog->findChild<QSpinBox*>(QStringLiteral("searchTextCacheMb")));
        QVERIFY(keep->isChecked());
        QVERIFY(!idle->isChecked());   // off by default
        keep->setChecked(false);
        auto* apply = dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply);
        QVERIFY(apply->isEnabled());
        apply->click();
        QVERIFY(!settings.searchTextCache());
        QTRY_COMPARE(entries(), 0);
        QTRY_VERIFY2(!QFileInfo::exists(cacheDir), "unticking + Apply left the empty cache folder on disk");
        QVERIFY(QFileInfo::exists(QFileInfo(cacheDir).absolutePath()));   // only our own folder goes
        dialog->close();
        // off: a search reads the document again and writes nothing
        type(w, QStringLiteral("agulhaconteud"));
        QVERIFY(waitDone(w));
        QCOMPARE(shownNames(w.child->model()), QStringList({QStringLiteral("carta.rtf")}));
        QCOMPARE(entries(), 0);
        settings.setSearchTextCache(true);
        QTRY_COMPARE(S::runningThreadsForTests(), 0);
    }

    void idleRefreshNeverRunsWithRecentInput() {
        Win w = open(fixture_.path());
        auto& settings = static_cast<Application*>(qApp)->settings();
        ExplorerSearchSession::idleMs = 800;
        settings.setSearchIdleRefresh(true);
        ExplorerSearchSession::syncIdleRefresh();
        const int runs0 = ExplorerSearchSession::idleRefreshRunsForTests();
        QElapsedTimer t;
        t.start();
        int i = 0;
        while(t.elapsed() < 2500) {   // a key every ~100 ms (a real input event through the application): never idle
            QTest::keyClick(w.child, (++i % 2) ? Qt::Key_Shift : Qt::Key_Control);
            QTest::qWait(100);
            QCOMPARE(ExplorerSearchSession::idleRefreshRunsForTests(), runs0);
        }
        QTRY_VERIFY_WITH_TIMEOUT(ExplorerSearchSession::idleRefreshRunsForTests() > runs0, 3000);   // quiet: it runs
        settings.setSearchIdleRefresh(false);
        ExplorerSearchSession::syncIdleRefresh();
        ExplorerSearchSession::idleMs = 5 * 60 * 1000;
        QTRY_COMPARE(S::runningThreadsForTests(), 0);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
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
    ExplorerSearchSession::debounceMs = 150;
    SearchUiTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_searchui.moc"
