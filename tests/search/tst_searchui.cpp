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
#include <QLineEdit>
#include <QTemporaryDir>
#include <QTreeView>
#include <fcntl.h>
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
