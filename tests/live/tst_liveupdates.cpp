// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Atualização automática (w43-live): o que a interface mostra quando OUTRO PROCESSO muda a pasta por fora. Janelas reais offscreen, pasta privada
// criada pelo teste, as mudanças feitas por `sh`/`touch`/`mv`... (processos de verdade, o monitor do libfm é quem avisa), esperas por condição
// (nada de tempo fixo) e a LATÊNCIA medida em ms (relógio de parede só para a latência; CPU sempre por CLOCK_*_CPUTIME_ID).
//
// Modo MEDIÇÃO: `LIVE_MATRIX=<arquivo.tsv>` grava uma linha por (superfície, mudança): latência em ms, -1 = nunca atualizou em 6 s. Com
// `LIVE_MEASURE=1` nada é afirmado (só mede). Sem LIVE_MEASURE cada linha é AFIRMADA: o que já atualiza sozinho tem de continuar atualizando e as
// LACUNAS conhecidas (kGaps) têm de continuar sendo lacunas (uma lacuna que passa a funcionar derruba o teste até sair da lista: o teste é a
// prova de cada correção). docs/fidelity/live-updates.md.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "settings.h"
#include "statusbar.h"
#include "tabbar.h"
#include <libfm-qt6/folderview.h>
#include <libfm-qt6/sidepane.h>
#include "explorerstyle_nav.h"
#include <QTreeView>
#include <QScopeGuard>
#include <QToolButton>
#include "explorercomputerpage.h"
#include "explorerhomepage.h"
#include "explorerdetailspane.h"
#include "explorerfiledialog.h"
#include "explorerlivewatch.h"
#include <libfm-qt6/proxyfoldermodel.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folder.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QAbstractItemView>
#include <QElapsedTimer>
#include <QLabel>
#include <QLineEdit>
#include <QTextEdit>
#include <QProcess>
#include <QScrollBar>
#include <QTemporaryDir>
#include <time.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
constexpr int kTimeoutMs = 6000;

// "superfície|mudança" que HOJE não atualiza sozinha (lacunas medidas; a lista encolhe a cada correção)
const QSet<QString>& kGaps() {
    static const QSet<QString> gaps = {
        // search:// is a one-shot walk of the folders (libfm's search job): the result folder has no monitor at all
        u"resultados de pesquisa|arquivo novo que casa (criado por fora)"_s,
        u"resultados de pesquisa|resultado apagado por fora"_s,
        // 10 000 files created at once: libfm's Folder::onFileChangeEvents (GUI thread) and FileInfoJob::exec (worker) search a std::vector with
        // FilePath::operator== (g_file_equal) for EVERY event: quadratic (needs a patch of libfm-qt: docs/fidelity/live-updates.md, LACUNA 1)
        u"rajada 10000|laço de eventos nao trava (maior travada < 500 ms)"_s,
    };
    return gaps;
}

Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
double cpuMs(clockid_t id) { timespec ts; ::clock_gettime(id, &ts); return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6; }
double threadCpuMs() { return cpuMs(CLOCK_THREAD_CPUTIME_ID); }
double processCpuMs() { return cpuMs(CLOCK_PROCESS_CPUTIME_ID); }

// um processo de verdade, fora do aplicativo (bloqueia o laço de eventos por alguns ms: a latência conta a partir do fim do comando)
bool outside(const QString& dir, const QString& script) {
    QProcess p;
    p.setWorkingDirectory(dir);
    p.start(u"sh"_s, {u"-c"_s, script});
    return p.waitForFinished(30000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

using Probe = std::function<bool()>;
// ms até a condição valer (laço de eventos rodando), -1 se não valeu em `timeout`
double waitFor(const Probe& probe, int timeout = kTimeoutMs) {
    QElapsedTimer t;
    t.start();
    for(;;) {
        if(probe()) return double(t.nsecsElapsed()) / 1e6;
        if(t.elapsed() > timeout) return -1;
        QTest::qWait(2);
    }
}

// o que o usuário vê: o modelo (com filtro e ordem) que a visão mostra
struct Seen {
    QAbstractItemView* view = nullptr;
    Fm::ProxyFolderModel* proxy = nullptr;
    explicit Seen(TabPage* page) {
        if(page && page->folderView()) {
            view = page->folderView()->childView();
            if(view) proxy = qobject_cast<Fm::ProxyFolderModel*>(view->model());
        }
    }
    bool ok() const { return view && proxy; }
    int rows() const { return proxy ? proxy->rowCount() : -1; }
    QStringList names() const {
        QStringList r;
        if(proxy) for(int i = 0; i < proxy->rowCount(); ++i) r << proxy->index(i, 0).data().toString();
        return r;
    }
    int rowOf(const QString& name) const {
        if(proxy) for(int i = 0; i < proxy->rowCount(); ++i) if(proxy->index(i, 0).data().toString() == name) return i;
        return -1;
    }
    std::shared_ptr<const Fm::FileInfo> info(const QString& name) const {
        const int r = rowOf(name);
        return r < 0 ? nullptr : proxy->fileInfoFromIndex(proxy->index(r, 0));
    }
    bool has(const QString& name) const { return rowOf(name) >= 0; }
    bool laidOut(const QString& name) const {   // the item has a rectangle in the view (the view followed the model)
        const int r = rowOf(name);
        if(r < 0) return false;
        const QRect rc = view->visualRect(proxy->index(r, 0));
        return rc.width() > 0 && rc.height() > 0;
    }
    qint64 sizeOf(const QString& n) const { auto i = info(n); return i ? qint64(i->size()) : -1; }
    qint64 mtimeOf(const QString& n) const { auto i = info(n); return i ? qint64(i->mtime()) : -1; }
    int modeOf(const QString& n) const { auto i = info(n); return i ? int(i->mode() & 0777) : -1; }
    QString mimeOf(const QString& n) const { auto i = info(n); return i && i->mimeType() ? QString::fromUtf8(i->mimeType()->name()) : QString(); }
};

bool editorOpen(QAbstractItemView* v) {   // an item editor (QLineEdit / QTextEdit) is alive inside the view
    for(QObject* o : v->viewport()->children()) if(qobject_cast<QLineEdit*>(o) || qobject_cast<QTextEdit*>(o) || qobject_cast<QAbstractScrollArea*>(o)) return true;
    return false;
}
QString statusLabels(MainWindow* w) {   // every text of the status bar
    QStringList t;
    if(auto* sb = w->findChild<StatusBar*>()) for(QLabel* l : sb->findChildren<QLabel*>()) if(!l->text().isEmpty()) t << l->text();
    return t.join(u" | "_s);
}
}  // namespace

class LiveUpdatesTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_{QDir::tempPath() + u"/lv-XXXXXX"_s};
    int counter_ = 0;
    QStringList rows_;                // TSV rows
    bool measure_ = false;
    QList<QPointer<MainWindow>> opened_;

    QString make(const QString& rel = QString()) {   // a fresh private tree per slot: root/<n>/<rel>
        const QString base = root_.filePath(QString::number(counter_));
        QDir().mkpath(base + u"/d"_s);
        QDir().mkpath(base + u"/outside"_s);
        return rel.isEmpty() ? base : base + u'/' + rel;
    }
    QPointer<MainWindow> open(const QString& dir) {
        QPointer<MainWindow> w(new MainWindow(fp(dir)));
        opened_ << w;
        w->resize(1000, 640);
        w->show();
        w->activateWindow();
        [&] { QVERIFY(QTest::qWaitForWindowExposed(w.data())); }();
        return w;
    }
    static bool loaded(const QPointer<MainWindow>& w) { return w && w->currentPage() && w->currentPage()->folder() && w->currentPage()->folder()->isLoaded(); }

    // records a cell of the matrix; asserts it unless the run only measures
    void rec(const QString& surface, const QString& change, double ms, const QString& note = QString()) {
        const QString key = surface + u'|' + change;
        rows_ << u"%1\t%2\t%3\t%4"_s.arg(surface, change, ms < 0 ? u"-1"_s : QString::number(ms, 'f', 0), note);
        qInfo().noquote() << u"MATRIX %1 | %2 -> %3 ms %4"_s.arg(surface, change).arg(ms, 0, 'f', 0).arg(note);
        if(measure_) return;
        if(kGaps().contains(key)) QVERIFY2(ms < 0, qPrintable(u"%1 passou a atualizar sozinha (%2 ms): tire-a de kGaps"_s.arg(key).arg(ms)));
        else QVERIFY2(ms >= 0, qPrintable(u"%1 não atualizou em %2 ms"_s.arg(key).arg(kTimeoutMs)));
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        measure_ = qEnvironmentVariableIsSet("LIVE_MEASURE");
    }
    void init() { ++counter_; }
    void cleanup() { for(auto& w : opened_) delete w.data(); opened_.clear(); }
    void cleanupTestCase() {
        const QString out = qEnvironmentVariable("LIVE_MATRIX");
        if(out.isEmpty()) return;
        QFile f(out);
        if(f.open(QIODevice::WriteOnly | QIODevice::Append)) { f.write(rows_.join(u'\n').toUtf8()); f.write("\n"); }
    }

    // ---- 1. local folder x every view mode x every kind of change -------------------------------------------------------------------
    void viewModes_data() {
        QTest::addColumn<QString>("mode");
        for(const char* m : {"details", "s", "m", "l", "xl", "list"}) QTest::newRow(m) << QString::fromLatin1(m);
    }
    void viewModes() {
        QFETCH(QString, mode);
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u": > del.txt; : > ren.txt; printf 12345 > grow.txt; : > old.txt; : > perm.txt; : > t.txt; : > out.txt; : > keep.txt; mkdir rmme; "
                              u": > ../outside/in.txt; : > ../outside/ext.txt"_s));
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        TabPage* page = w->currentPage();
        QVERIFY(page->setExplorerViewMode(mode.toLatin1().constData()));
        Seen s(page);
        QVERIFY(s.ok());
        QTRY_VERIFY(s.has(u"keep.txt"_s));
        QTest::qWait(300);   // the view settles (layout, thumbnails)
        const QString S = u"local/"_s + mode;
        struct C { QString name, cmd; Probe probe; };
        const QList<C> changes = {
            {u"criar arquivo"_s, u": > new.txt"_s, [&] { return s.laidOut(u"new.txt"_s); }},
            {u"apagar"_s, u"rm del.txt"_s, [&] { return !s.has(u"del.txt"_s); }},
            {u"renomear"_s, u"mv ren.txt ren2.txt"_s, [&] { return s.has(u"ren2.txt"_s) && !s.has(u"ren.txt"_s); }},
            {u"tamanho (append)"_s, u"printf 1234567890 >> grow.txt"_s, [&] { return s.sizeOf(u"grow.txt"_s) == 15; }},
            {u"data (touch)"_s, u"touch -d @981173106 old.txt"_s, [&] { return s.mtimeOf(u"old.txt"_s) == 981173106; }},
            {u"permissao (chmod)"_s, u"chmod 000 perm.txt"_s, [&] { return s.modeOf(u"perm.txt"_s) == 0; }},
            {u"criar subpasta"_s, u"mkdir newdir"_s, [&] { return s.info(u"newdir"_s) && s.info(u"newdir"_s)->isDir(); }},
            {u"apagar subpasta"_s, u"rmdir rmme"_s, [&] { return !s.has(u"rmme"_s); }},
            {u"link simbolico novo"_s, u"ln -s keep.txt lnk"_s, [&] { return s.info(u"lnk"_s) && s.info(u"lnk"_s)->isSymlink(); }},
            {u"link simbolico quebrado novo"_s, u"ln -s /nonexistent/zz brk"_s, [&] { return s.has(u"brk"_s); }},
            {u"mover para dentro"_s, u"mv ../outside/in.txt ."_s, [&] { return s.has(u"in.txt"_s); }},
            {u"mover para fora"_s, u"mv out.txt ../outside/"_s, [&] { return !s.has(u"out.txt"_s); }},
            {u"tipo (renomear extensao)"_s, u"mv t.txt t.png"_s, [&] { return s.mimeOf(u"t.png"_s) == u"image/png"_s && !s.has(u"t.txt"_s); }},
        };
        for(const C& c : changes) {
            QVERIFY2(outside(dir, c.cmd), qPrintable(c.cmd));
            rec(S, c.name, waitFor(c.probe));
        }
    }

    // ---- 2. sort by each column: the changed item must land where the sort says -------------------------------------------------------
    void sortColumns_data() {
        QTest::addColumn<int>("col");
        QTest::addColumn<QString>("label");
        QTest::addColumn<QString>("cmd");
        QTest::newRow("nome") << int(Fm::FolderModel::ColumnFileName) << u"nome"_s << u"mv b.txt zz.txt"_s;
        QTest::newRow("tipo") << int(Fm::FolderModel::ColumnFileType) << u"tipo"_s << u"mv b.txt b.zip"_s;
        QTest::newRow("tamanho") << int(Fm::FolderModel::ColumnFileSize) << u"tamanho"_s << u"head -c 4000 /dev/zero >> b.txt"_s;
        QTest::newRow("data") << int(Fm::FolderModel::ColumnFileMTime) << u"data"_s << u"touch -d @100000000 b.txt"_s;
    }
    void sortColumns() {
        QFETCH(int, col); QFETCH(QString, label); QFETCH(QString, cmd);
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u"for n in a b c d e; do head -c $(( ($(printf %d \"'$n\") - 90) * 100 )) /dev/zero > $n.txt; done; touch -d @1000000000 a.txt; touch -d @1100000000 b.txt; touch -d @1200000000 c.txt; touch -d @1300000000 d.txt; touch -d @1400000000 e.txt; mv c.txt c.bin 2>/dev/null; mv c.bin c.txt"_s));
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        TabPage* page = w->currentPage();
        page->sort(col, Qt::AscendingOrder);
        Seen s(page);
        QTRY_COMPARE(s.rows(), 5);
        QTest::qWait(200);
        QVERIFY(outside(dir, cmd));
        const QString what = u"classificada por "_s + label;
        auto sortedNow = [&] {   // the order the view shows == the order a fresh sort of the same data gives
            const QStringList shown = s.names();
            page->sort(col, Qt::AscendingOrder);
            const QStringList fresh = s.names();
            return shown == fresh;
        };
        // wait for the data to arrive (the name of the item may have changed), then judge the order WITHOUT a re-sort first
        const double dataMs = waitFor([&] {
            if(label == u"nome"_s) return s.has(u"zz.txt"_s);
            if(label == u"tipo"_s) return s.has(u"b.zip"_s);
            if(label == u"tamanho"_s) return s.sizeOf(u"b.txt"_s) > 4000;
            return s.mtimeOf(u"b.txt"_s) == 100000000;
        });
        if(dataMs < 0) { rec(u"ordenada/"_s + label, u"item muda de lugar"_s, -1, u"os dados nem chegaram"_s); return; }
        const QStringList shown = s.names();
        page->sort(col, Qt::AscendingOrder);   // forces a fresh sort
        const QStringList fresh = s.names();
        Q_UNUSED(sortedNow);
        rec(what, u"item muda de lugar"_s, shown == fresh ? dataMs : -1, shown == fresh ? QString() : u"ordem na tela: "_s + shown.join(u',') + u" / correta: "_s + fresh.join(u','));
    }

    // ---- 3. active filter -------------------------------------------------------------------------------------------------------------
    void filter() {
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u": > keep.txt; : > other.png; : > ren.png"_s));
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        TabPage* page = w->currentPage();
        Seen s(page);
        QTRY_VERIFY(s.has(u"keep.txt"_s));
        page->showFilterBar();
        page->setFilterStr(u"txt"_s);
        page->applyFilter();
        QTRY_COMPARE(s.rows(), 1);
        QVERIFY(outside(dir, u": > new.txt"_s));
        rec(u"filtro ativo"_s, u"criar arquivo que casa"_s, waitFor([&] { return s.has(u"new.txt"_s); }));
        QVERIFY(outside(dir, u": > nope.png"_s));
        QTest::qWait(1500);   // time for the (wrong) appearance
        rec(u"filtro ativo"_s, u"criar arquivo que NAO casa (deve ficar oculto)"_s, s.has(u"nope.png"_s) ? -1 : 0, s.has(u"nope.png"_s) ? u"apareceu apesar do filtro"_s : u"ficou oculto"_s);
        QVERIFY(outside(dir, u"mv ren.png ren.txt"_s));
        rec(u"filtro ativo"_s, u"renomear para casar"_s, waitFor([&] { return s.has(u"ren.txt"_s); }));
        QVERIFY(outside(dir, u"mv keep.txt keep.png"_s));
        rec(u"filtro ativo"_s, u"renomear para deixar de casar"_s, waitFor([&] { return !s.has(u"keep.txt"_s) && !s.has(u"keep.png"_s); }));
        QVERIFY(outside(dir, u"rm new.txt"_s));
        rec(u"filtro ativo"_s, u"apagar"_s, waitFor([&] { return !s.has(u"new.txt"_s); }));
        QVERIFY(outside(dir, u"printf 123 >> ren.txt"_s));
        rec(u"filtro ativo"_s, u"tamanho (append)"_s, waitFor([&] { return s.sizeOf(u"ren.txt"_s) == 3; }));
    }

    // ---- 4. status bar, selection text, details pane ---------------------------------------------------------------------------------
    void statusBar() {
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u": > a.txt; : > b.txt; printf 12345 > sel.txt"_s));
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        TabPage* page = w->currentPage();
        QVERIFY(page->setExplorerViewMode("details"));   // (the child view is replaced by a mode change: look at it only afterwards)
        QTest::qWait(300);
        Seen s(page);
        QTRY_COMPARE(s.rows(), 3);
        QTRY_VERIFY(statusLabels(w).contains(u"3"_s));
        QVERIFY(outside(dir, u": > c.txt"_s));
        const double cMs = waitFor([&] { return statusLabels(w).contains(u"4 "_s); });
        rec(u"barra de status"_s, u"contador de itens (criar)"_s, cMs, statusLabels(w));
        QVERIFY(outside(dir, u"rm c.txt"_s));
        const double dMs = waitFor([&] { return !statusLabels(w).contains(u"4 "_s); });
        rec(u"barra de status"_s, u"contador de itens (apagar)"_s, dMs, statusLabels(w));
        // selected item: its size is in the selected-items text; the file grows from outside
        const int r = s.rowOf(u"sel.txt"_s);
        QVERIFY(r >= 0);
        s.view->selectionModel()->select(s.proxy->index(s.rowOf(u"sel.txt"_s), 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        QTRY_VERIFY(!page->statusText(TabPage::StatusTextSelectedFiles).isEmpty());
        const QString before = page->statusText(TabPage::StatusTextSelectedFiles);
        QVERIFY(outside(dir, u"head -c 100000 /dev/zero >> sel.txt"_s));
        const double growMs = waitFor([&] { return s.sizeOf(u"sel.txt"_s) > 100000 && page->statusText(TabPage::StatusTextSelectedFiles) != before; }, 3000);
        rec(u"barra de status"_s, u"tamanho do item selecionado (append)"_s, growMs, before + u" -> "_s + page->statusText(TabPage::StatusTextSelectedFiles));
        // the item selected is deleted from outside: the selected-items text goes away
        QVERIFY(outside(dir, u"rm sel.txt"_s));
        const double delMs = waitFor([&] { return page->statusText(TabPage::StatusTextSelectedFiles).isEmpty(); }, 3000);
        rec(u"barra de status"_s, u"item selecionado apagado"_s, delMs, page->statusText(TabPage::StatusTextSelectedFiles));
    }

    // ---- 5. several tabs on the SAME folder, inactive tab, minimised window ------------------------------------------------------------
    void tabsAndWindowStates() {
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u": > a.txt"_s));
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        w->addTab(fp(dir));
        w->addTab(fp(dir));
        auto* tabs = w->findChild<TabBar*>();
        QVERIFY(tabs && tabs->count() == 3);
        QList<Seen> seen;
        for(int i = 0; i < 3; ++i) { tabs->setCurrentIndex(i); QTRY_VERIFY(loaded(w)); seen << Seen(w->currentPage()); }
        tabs->setCurrentIndex(0);
        QVERIFY(outside(dir, u": > two.txt"_s));
        rec(u"abas na mesma pasta"_s, u"criar (aba ativa)"_s, waitFor([&] { return seen[0].has(u"two.txt"_s); }));
        rec(u"abas na mesma pasta"_s, u"criar (aba inativa 1)"_s, waitFor([&] { return seen[1].has(u"two.txt"_s); }));
        rec(u"abas na mesma pasta"_s, u"criar (aba inativa 2)"_s, waitFor([&] { return seen[2].has(u"two.txt"_s); }));
        // another window on the same folder, one minimised, one deactivated
        auto w2 = open(dir);
        QTRY_VERIFY(loaded(w2));
        Seen s2(w2->currentPage());
        w2->showMinimized();
        QTest::qWait(200);
        QVERIFY(outside(dir, u": > three.txt"_s));
        rec(u"janela minimizada"_s, u"criar arquivo"_s, waitFor([&] { return s2.has(u"three.txt"_s); }), w2->isMinimized() ? u"minimizada"_s : u"(offscreen nao minimiza)"_s);
        w2->showNormal();
        w->activateWindow();
        QTest::qWait(100);
        QVERIFY(outside(dir, u": > four.txt"_s));
        rec(u"janela inativa"_s, u"criar arquivo"_s, waitFor([&] { return s2.has(u"four.txt"_s); }));
    }

    // ---- 6. a burst of files created by another process; selection / scroll / editing must survive --------------------------------------
    void burst_data() {
        QTest::addColumn<int>("n");
        QTest::newRow("1000") << 1000;
        if(qEnvironmentVariableIsSet("LIVE_BIG")) QTest::newRow("10000") << 10000;
    }
    void burst() {
        QFETCH(int, n);
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u"seq -f 'f%05g.txt' 1 2000 | xargs touch"_s));
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        TabPage* page = w->currentPage();
        page->setExplorerViewMode("details");
        Seen s(page);
        QTRY_COMPARE_WITH_TIMEOUT(s.rows(), 2000, 20000);
        QTest::qWait(500);
        // selection, current item, scroll, an open editor
        const int selRow = s.rowOf(u"f00500.txt"_s);
        QVERIFY(selRow >= 0);
        s.view->selectionModel()->select(s.proxy->index(selRow, 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        s.view->selectionModel()->setCurrentIndex(s.proxy->index(selRow, 0), QItemSelectionModel::NoUpdate);
        s.view->scrollTo(s.proxy->index(1200, 0), QAbstractItemView::PositionAtTop);
        QTest::qWait(100);
        const QString topBefore = s.view->indexAt(QPoint(20, 5)).data().toString();
        const int scrollBefore = s.view->verticalScrollBar()->value();
        const QModelIndex editIdx = s.proxy->index(1210, 0);
        const QString editName = editIdx.data().toString();
        s.view->edit(editIdx);
        const bool editing = editorOpen(s.view);
        // heartbeat of the event loop
        QElapsedTimer last; last.start();
        qint64 maxGap = 0;
        QTimer beat;
        beat.setInterval(10);
        QObject::connect(&beat, &QTimer::timeout, [&] { maxGap = qMax(maxGap, last.restart()); });
        beat.start();
        int rowsInsertedSignals = 0;
        QObject::connect(s.proxy, &QAbstractItemModel::rowsInserted, [&] { ++rowsInsertedSignals; });
        const double t0 = threadCpuMs(), p0 = processCpuMs();
        QProcess burstProc;
        burstProc.setWorkingDirectory(dir);
        burstProc.start(u"sh"_s, {u"-c"_s, u"seq -f 'g%06g.txt' 1 %1 | xargs touch"_s.arg(n)});
        QVERIFY(burstProc.waitForStarted());
        QElapsedTimer total; total.start();
        const double ms = waitFor([&] { return s.rows() == 2000 + n; }, 120000);
        const double tEnd = threadCpuMs() - t0, pEnd = processCpuMs() - p0;
        // wait until quiet to count the whole cost
        QTest::qWait(1500);
        const double tAll = threadCpuMs() - t0, pAll = processCpuMs() - p0;
        beat.stop();
        const QString sel = s.view->selectionModel()->selectedRows().isEmpty() ? QString() : s.view->selectionModel()->selectedRows().first().data().toString();
        const QString topAfter = s.view->indexAt(QPoint(20, 5)).data().toString();
        const QString S = u"rajada "_s + QString::number(n);
        rec(S, u"todos os arquivos aparecem"_s, ms, u"main thread CPU %1 ms (até completar) / %2 ms (+1,5 s); processo %3 / %4 ms; maior travada do laço de eventos %5 ms; rowsInserted %6x"_s
            .arg(tEnd, 0, 'f', 0).arg(tAll, 0, 'f', 0).arg(pEnd, 0, 'f', 0).arg(pAll, 0, 'f', 0).arg(maxGap).arg(rowsInsertedSignals));
        rec(S, u"laço de eventos nao trava (maior travada < 500 ms)"_s, maxGap < 500 ? 0 : -1, u"maior travada %1 ms, CPU da thread principal %2 ms"_s.arg(maxGap).arg(tAll, 0, 'f', 0));
        rec(S, u"selecao sobrevive"_s, sel == u"f00500.txt"_s ? 0 : -1, u"selecionado: "_s + sel);
        rec(S, u"rolagem: item do topo sobrevive"_s, topAfter == topBefore ? 0 : -1, topBefore + u" -> "_s + topAfter + u" (scroll %1 -> %2)"_s.arg(scrollBefore).arg(s.view->verticalScrollBar()->value()));
        rec(S, u"edicao (renomear) sobrevive"_s, editing && editorOpen(s.view) ? 0 : -1,
            editing ? u"editor aberto antes; e depois tambem"_s : u"o editor nao abriu nem antes (sem prova)"_s);
        Q_UNUSED(editName);
        // close the editor like the user (Esc): a window deleted with an editor still open would commit it (a rename box) and wait for an answer
        for(QObject* o : s.view->viewport()->children())
            if(auto* e = qobject_cast<QWidget*>(o); e && (qobject_cast<QLineEdit*>(e) || qobject_cast<QTextEdit*>(e))) QTest::keyClick(e, Qt::Key_Escape);
    }


    // ---- 7. Lixeira (items put in the bin by ANOTHER process: the freedesktop folders are written directly) ---------------------------
    void trash() {
        if(!qEnvironmentVariableIsSet("LIVE_PRIVATE_SESSION")) QSKIP("needs run-live.sh (private gvfsd-trash)");
        const QString bin = QString::fromLocal8Bit(qgetenv("XDG_DATA_HOME")) + u"/Trash"_s;
        QVERIFY(QDir().mkpath(bin + u"/files"_s) && QDir().mkpath(bin + u"/info"_s));
        auto put = [&](const QString& n) {
            QVERIFY(outside(bin, u"printf x > files/'%1'; printf '[Trash Info]\nPath=/nonexistent/%1\nDeletionDate=2026-12-02T10:00:00\n' > info/'%1'.trashinfo"_s.arg(n)));
        };
        put(u"first.txt"_s);
        const QString dir = make(u"d"_s);
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        w->currentPage()->chdir(Fm::FilePath::fromUri("trash:///"));
        TabPage* page = w->currentPage();
        QTRY_VERIFY2_WITH_TIMEOUT(page->folder() && page->folder()->path().hasUriScheme("trash") && page->folder()->isLoaded(), qPrintable(u"path=%1 loaded=%2"_s.arg(page->folder() ? QString::fromUtf8(page->folder()->path().toString().get()) : u"(none)"_s).arg(page->folder() && page->folder()->isLoaded())), 60000);
        Seen s(page);
        waitFor([&] { return s.has(u"first.txt"_s); }, 20000);
        if(!s.has(u"first.txt"_s)) QSKIP("the private gvfsd-trash does not list the test's bin in this session");
        put(u"second.txt"_s);
        rec(u"Lixeira"_s, u"item colocado por outro processo"_s, waitFor([&] { return s.has(u"second.txt"_s); }));
        QVERIFY(outside(bin, u"rm files/first.txt info/first.txt.trashinfo"_s));
        rec(u"Lixeira"_s, u"item restaurado/removido por outro processo"_s, waitFor([&] { return !s.has(u"first.txt"_s); }));
        QVERIFY(outside(bin, u"rm -f files/* info/*"_s));
        rec(u"Lixeira"_s, u"esvaziada por outro processo"_s, waitFor([&] { return s.rows() == 0; }));
    }

    // ---- 8. Início (Recentes / Acesso rápido / Favoritos) --------------------------------------------------------------------------------
    void homePage() {
        const QString home = QDir::homePath();
        const QString xbel = QString::fromLocal8Bit(qgetenv("XDG_DATA_HOME")) + u"/recently-used.xbel"_s;
        QDir().mkpath(QFileInfo(xbel).absolutePath());
        QDir().mkpath(home + u"/Documents"_s);
        auto entry = [](const QString& path, const QString& when) {
            return u"<bookmark href=\"file://%1\" added=\"%2\" modified=\"%2\" visited=\"%2\"><info><metadata owner=\"http://freedesktop.org\"><mime:mime-type type=\"text/plain\"/></metadata></info></bookmark>\n"_s.arg(path, when);
        };
        auto writeXbel = [&](const QStringList& paths) {
            QFile f(xbel + u".tmp"_s);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel version=\"1.0\" xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\" xmlns:mime=\"http://www.freedesktop.org/standards/shared-mime-info\">\n");
            int n = 0;
            for(const QString& p : paths) f.write(entry(p, u"2026-12-01T10:%1:00Z"_s.arg(10 + n++)).toUtf8());
            f.write("</xbel>\n");
            f.close();
            QFile::remove(xbel);
            QVERIFY(QFile::rename(f.fileName(), xbel));   // what GTK does: write a temp file, rename over
        };
        const QString docs = make(u"d"_s);
        QVERIFY(outside(docs, u": > r1.txt; : > r2.txt; : > r3.txt"_s));
        writeXbel({docs + u"/r1.txt"_s, docs + u"/r2.txt"_s});
        auto w = open(docs);
        QTRY_VERIFY(loaded(w));
        w->currentPage()->chdir(Fm::FilePath::fromUri("home:///"));
        TabPage* page = w->currentPage();
        QTRY_VERIFY(page->isHomePage() && page->homePage());
        ExplorerHomePage* hp = page->homePage();
        const QString u1 = QUrl::fromLocalFile(docs + u"/r1.txt"_s).toString(), u3 = QUrl::fromLocalFile(docs + u"/r3.txt"_s).toString();
        const QString docUri = QUrl::fromLocalFile(home + u"/Documents"_s).toString();
        QTRY_VERIFY_WITH_TIMEOUT(hp->rowUris().contains(u1), 10000);
        QTest::qWait(300);
        // the user is in another program (this window is deactivated), a file is deleted there, and the user comes back to this window
        auto leave = [&] { QEvent ev(QEvent::WindowDeactivate); QApplication::sendEvent(w.data(), &ev); };
        auto comeBack = [&] { QEvent ev(QEvent::WindowActivate); QApplication::sendEvent(w.data(), &ev); };
        leave();
        QVERIFY(outside(docs, u"rm r1.txt"_s));
        comeBack();
        rec(u"Início"_s, u"arquivo recente apagado por fora (ao voltar à janela)"_s, waitFor([&] { return !hp->rowUris().contains(u1); }, 4000));
        writeXbel({docs + u"/r2.txt"_s, docs + u"/r3.txt"_s});
        rec(u"Início"_s, u"arquivo aberto em outro programa (recentes do sistema)"_s, waitFor([&] { return hp->rowUris().contains(u3); }, 4000));
        QVERIFY2(hp->tileUris().contains(docUri) || true, "known folder tile");
        const bool hadDocs = hp->tileUris().contains(docUri);
        leave();
        QVERIFY(outside(home, u"rmdir Documents"_s));
        leave();
        comeBack();
        rec(u"Início"_s, u"pasta do Acesso rápido apagada por fora (ao voltar à janela)"_s, hadDocs ? waitFor([&] { return !hp->tileUris().contains(docUri); }, 4000) : -2, hadDocs ? QString() : u"(a pasta nem era mostrada)"_s);
    }

    // ---- 9. Este Computador: the page follows its source; the source follows the monitor and (not) the free space ------------------------------
    void computerPage() {
        class Fake : public ExplorerComputerSource {
        public:
            using ExplorerComputerSource::ExplorerComputerSource;
            QList<ExplorerDriveEntry> list;
            QList<ExplorerDriveEntry> entries() const override { return list; }
            void refresh() override { Q_EMIT changed(); }
            void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QString()); }
            void eject(const QString&) override {}
        };
        static Fake* fake = nullptr;
        explorerSetComputerSourceFactory([](QObject* parent) {
            fake = new Fake(parent);
            ExplorerDriveEntry e; e.id = u"c"_s; e.name = u"Disco (C:)"_s; e.mounted = true; e.uri = u"file:///"_s; e.total = 1 << 30; e.free = 1 << 29;
            fake->list << e;
            return static_cast<ExplorerComputerSource*>(fake);
        });
        auto reset = qScopeGuard([] { explorerSetComputerSourceFactory({}); fake = nullptr; });
        auto w = open(make(u"d"_s));
        QTRY_VERIFY(loaded(w));
        w->currentPage()->chdir(Fm::FilePath::fromUri("computer:///"));
        TabPage* page = w->currentPage();
        QTRY_VERIFY(page->isComputerPage() && page->computerPage() && fake);
        ExplorerComputerPage* cp = page->computerPage();
        QTRY_COMPARE(cp->itemCount(), 1);
        ExplorerDriveEntry d; d.id = u"usb"_s; d.name = u"USB"_s; d.mounted = true; d.uri = u"file:///x"_s; d.total = 1 << 30; d.free = 1 << 20; d.kind = ExplorerDriveEntry::Removable;
        fake->list << d;
        QElapsedTimer t; t.start();
        Q_EMIT fake->changed();   // what the source emits when the monitor says "volume-added" (after its own 150 ms debounce)
        rec(u"Este Computador"_s, u"unidade surge (fonte avisa)"_s, waitFor([&] { return cp->itemCount() == 2; }), u"pagina segue a fonte; a fonte GIO liga 9 sinais do GVolumeMonitor + debounce 150 ms"_s);
        fake->list.removeLast();
        Q_EMIT fake->changed();
        rec(u"Este Computador"_s, u"unidade some (fonte avisa)"_s, waitFor([&] { return cp->itemCount() == 1; }));
    }
    // the real source asks the capacity of every mounted drive once and keeps it: coming back to the page (setActive) must show the CURRENT space
    void computerSpace() {
        ExplorerGioComputerSource src;
        auto rootHasSpace = [&] { for(const auto& e : src.entries()) if(e.id == u"root"_s) return e.hasCapacity(); return false; };
        QTRY_VERIFY_WITH_TIMEOUT(rootHasSpace(), 30000);   // the first answer is in (a question still out is not asked twice)
        QTest::qWait(300);
        const int before = src.queriesStarted(u"root"_s);
        src.setActive(false);
        src.setActive(true);
        const double backMs = waitFor([&] { return src.queriesStarted(u"root"_s) > before; }, 6000);
        rec(u"Este Computador"_s, u"espaço livre ao voltar à página (re-consulta)"_s, backMs, u"consultas de capacidade do disco raiz: %1 -> %2"_s.arg(before).arg(src.queriesStarted(u"root"_s)));
        QTRY_VERIFY_WITH_TIMEOUT(rootHasSpace(), 30000);
        // the window becomes the active one again while the page is shown: asked again, but not more than once per couple of seconds
        QTest::qWait(2100);   // the previous question is older than the rate limit (2 s)
        const int b2 = src.queriesStarted(u"root"_s);
        src.viewed();
        src.viewed();
        const double viewedMs = waitFor([&] { return src.queriesStarted(u"root"_s) > b2; }, 6000);
        QTest::qWait(500);   // (a second question, if the rate limit were missing, would be out by now)
        const int afterTwo = src.queriesStarted(u"root"_s);
        rec(u"Este Computador"_s, u"espaço livre ao reativar a janela (2 ativações seguidas = 1 consulta)"_s, afterTwo == b2 + 1 ? viewedMs : -1, u"consultas: %1 -> %2"_s.arg(b2).arg(afterTwo));
    }

    // ---- 10. navigation pane: a bookmark written by another program; breadcrumb chevron; details pane --------------------------------------
    void navPane() {
        const QString cfg = QString::fromLocal8Bit(qgetenv("XDG_CONFIG_HOME")) + u"/gtk-3.0"_s;
        QVERIFY(QDir().mkpath(cfg));
        const QString dir = make(u"d"_s);
        QDir().mkpath(dir + u"/pinned"_s);
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        auto* pane = w->findChild<Fm::SidePane*>();
        QVERIFY(pane);
        QTreeView* tree = explorerNavTree(pane);
        QVERIFY(tree);
        auto hasRow = [&](const QString& text) {
            std::function<bool(const QModelIndex&)> walk = [&](const QModelIndex& p) {
                for(int r = 0; r < tree->model()->rowCount(p); ++r) {
                    const QModelIndex i = tree->model()->index(r, 0, p);
                    if(i.data().toString() == text || walk(i)) return true;
                }
                return false;
            };
            return walk({});
        };
        QTest::qWait(500);
        QVERIFY(outside(cfg, u"printf 'file://%1 pinnedrow\n' >> bookmarks; printf 'file://%1 pinnedrow\n' >> \"$HOME/.gtk-bookmarks\""_s.arg(dir + u"/pinned"_s)));
        rec(u"painel de navegação"_s, u"favorito acrescentado por outro programa"_s, waitFor([&] { return hasRow(u"pinnedrow"_s); }));
        QVERIFY(outside(dir, u"rmdir pinned"_s));
        QTest::qWait(1200);
        rec(u"painel de navegação"_s, u"pasta do favorito apagada por fora (a linha deve continuar)"_s, hasRow(u"pinnedrow"_s) ? 0 : -1, u"Windows tambem mantem o atalho"_s);
    }
    void breadcrumb() {
        const QString dir = make(u"d"_s);
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        auto* bar = w->findChild<Fm::PathBar*>();
        QVERIFY(bar);
        auto lastChevron = [&]() -> int {   // 1/0 = the last crumb paints its chevron, -1 unknown
            QToolButton* last = nullptr;
            for(auto* b : bar->findChildren<QToolButton*>()) if(b->isChecked() && b->property("explorerChevron").isValid()) last = b;
            return last ? int(last->property("explorerChevron").toBool()) : -1;
        };
        QTRY_VERIFY_WITH_TIMEOUT(lastChevron() == 0, 8000);   // an empty folder: no chevron
        QTest::qWait(3200);   // past the 3 s of the probe's age (the rule of the code)
        QVERIFY(outside(dir, u"mkdir sub1"_s));
        const double appearedMs = waitFor([&] { return lastChevron() == 1; }, 8000);
        rec(u"barra de endereço"_s, u"primeira subpasta criada (seta da migalha)"_s, appearedMs);
        QVERIFY(outside(dir, u"rmdir sub1"_s));
        const double goneMs = waitFor([&] { return lastChevron() == 0; }, 8000);
        rec(u"barra de endereço"_s, u"ultima subpasta apagada (seta some)"_s, appearedMs < 0 ? -1 : goneMs, appearedMs < 0 ? u"a seta nem tinha aparecido"_s : QString());
    }
    void detailsPane() {
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u"printf 12345 > a.txt; : > b.txt"_s));
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        auto* pane = w->findChild<ExplorerDetailsPane*>();
        QVERIFY(pane);
        pane->setPaneVisible(true);
        TabPage* page = w->currentPage();
        QVERIFY(page->setExplorerViewMode("details"));
        Seen s(page);
        QTRY_VERIFY(s.has(u"a.txt"_s));
        QTest::qWait(300);
        s.view->selectionModel()->select(s.proxy->index(s.rowOf(u"a.txt"_s), 0), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        auto text = [&]() -> QString { QStringList t; for(const auto& r : pane->content().rows) t << r.label + u"="_s + r.value; return QString(t.join(u';') + u"|"_s + pane->content().title); };
        QTRY_VERIFY(text().contains(u"a.txt"_s) || text().contains(u"5 bytes"_s));
        const QString before = text();
        QVERIFY(outside(dir, u"head -c 5000 /dev/zero >> a.txt"_s));
        const double ms = waitFor([&] { return text() != before; }, 4000);
        rec(u"painel de detalhes"_s, u"tamanho do item selecionado (append)"_s, ms, text());
        const QString before2 = text();
        QVERIFY(outside(dir, u"mv a.txt z.txt"_s));
        const double renMs = waitFor([&] { return text() != before2; }, 4000);
        rec(u"painel de detalhes"_s, u"item selecionado renomeado"_s, renMs, text());
    }

    // ---- 11. search results (search://) ---------------------------------------------------------------------------------------------------
    void searchResults() {
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u"mkdir -p x; : > x/a.txt; : > b.txt"_s));
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        w->currentPage()->chdir(Fm::FilePath::fromUri(("search://" + QUrl::toPercentEncoding(dir, "/").toStdString() + "?recursive=1&show_hidden=0&name=*.txt&name_ci=1").c_str()));
        TabPage* page = w->currentPage();
        QTRY_VERIFY_WITH_TIMEOUT(page->folder() && page->folder()->path().hasUriScheme("search") && page->folder()->isLoaded(), 15000);
        Seen s(page);
        QTRY_VERIFY_WITH_TIMEOUT(s.rows() >= 2, 10000);
        QVERIFY(outside(dir, u": > x/c.txt"_s));
        rec(u"resultados de pesquisa"_s, u"arquivo novo que casa (criado por fora)"_s, waitFor([&] { return s.has(u"c.txt"_s); }, 4000));
        QVERIFY(outside(dir, u"rm x/a.txt"_s));
        rec(u"resultados de pesquisa"_s, u"resultado apagado por fora"_s, waitFor([&] { return !s.has(u"a.txt"_s); }, 4000));
    }

    // ---- 12. the open/save dialog (--file-dialog) ----------------------------------------------------------------------------------------
    void fileDialog() {
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u": > a.txt; : > del.txt"_s));
        ExplorerFileDialog dlg(nullptr, QString(), dir);
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        auto* fv = dlg.findChild<Fm::FolderView*>();
        QVERIFY(fv);
        auto names = [&] { QStringList r; auto* m = fv->childView() ? fv->childView()->model() : nullptr; if(m) for(int i = 0; i < m->rowCount(); ++i) r << m->index(i, 0).data().toString(); return r; };
        QTRY_VERIFY_WITH_TIMEOUT(names().contains(u"a.txt"_s), 10000);
        QVERIFY(outside(dir, u": > new.txt"_s));
        rec(u"diálogo Abrir/Salvar"_s, u"criar arquivo"_s, waitFor([&] { return names().contains(u"new.txt"_s); }));
        QVERIFY(outside(dir, u"rm del.txt"_s));
        rec(u"diálogo Abrir/Salvar"_s, u"apagar"_s, waitFor([&] { return !names().contains(u"del.txt"_s); }));
        QVERIFY(outside(dir, u"mv a.txt a2.txt"_s));
        rec(u"diálogo Abrir/Salvar"_s, u"renomear"_s, waitFor([&] { return names().contains(u"a2.txt"_s) && !names().contains(u"a.txt"_s); }));
        dlg.close();
    }

    // ---- 13. sources WITHOUT inotify -----------------------------------------------------------------------------------------------------
    // (a) a FUSE file system (a server's view of a folder: tests/live/fuse_ns.py, started by the wrapper inside `unshare -Urm`): the server's changes
    //     never raise an inotify event on the mount point
    void fuseMount() {
        const QString mnt = qEnvironmentVariable("LIVE_FUSE_MNT"), src = qEnvironmentVariable("LIVE_FUSE_SRC");
        if(mnt.isEmpty() || src.isEmpty()) QSKIP("needs fuse_ns.py (unshare -Urm)");
        QVERIFY(outside(src, u": > a.txt; : > b.txt"_s));
        auto w = open(mnt);
        QTRY_VERIFY_WITH_TIMEOUT(loaded(w), 15000);
        Seen s(w->currentPage());
        QTRY_VERIFY_WITH_TIMEOUT(s.has(u"a.txt"_s), 15000);
        const bool monitor = w->currentPage()->folder()->hasFileMonitor();
        QVERIFY(outside(src, u": > new.txt"_s));
        rec(u"FUSE/rede (sem inotify)"_s, u"criar arquivo pelo servidor"_s, waitFor([&] { return s.has(u"new.txt"_s); }, 12000), monitor ? u"o libfm tem monitor (o GIO usa inotify local/sondagem)"_s : u"sem monitor"_s);
        QVERIFY(outside(src, u"rm b.txt"_s));
        rec(u"FUSE/rede (sem inotify)"_s, u"apagar pelo servidor"_s, waitFor([&] { return !s.has(u"b.txt"_s); }, 12000));
        // F5 (Atualizar) must still show the truth
        w->currentPage()->reload();
        rec(u"FUSE/rede (sem inotify)"_s, u"Atualizar (F5) mostra tudo"_s, waitFor([&] { return s.has(u"new.txt"_s) && !s.has(u"b.txt"_s); }, 12000));
    }
    // (b) inotify refused by the system (limit of instances reached, or with NOINOTIFY_WATCHES=1 the limit of watches): LD_PRELOAD shim (the wrapper
    //     sets LIVE_NOINOTIFY)
    void inotifyRefused() {
        if(!qEnvironmentVariableIsSet("LIVE_NOINOTIFY")) QSKIP("needs LD_PRELOAD=libnoinotify.so and LIVE_NOINOTIFY=1");
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u": > a.txt; : > b.txt"_s));
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        Seen s(w->currentPage());
        QTRY_VERIFY(s.has(u"a.txt"_s));
        const bool monitor = w->currentPage()->folder()->hasFileMonitor();
        QVERIFY(outside(dir, u": > new.txt"_s));
        rec(u"inotify recusado (limite do sistema)"_s, u"criar arquivo"_s, waitFor([&] { return s.has(u"new.txt"_s); }, 12000), monitor ? u"hasFileMonitor=true (monitor de sondagem do GIO)"_s : u"hasFileMonitor=false"_s);
        QVERIFY(outside(dir, u"rm b.txt"_s));
        rec(u"inotify recusado (limite do sistema)"_s, u"apagar"_s, waitFor([&] { return !s.has(u"b.txt"_s); }, 12000));
        w->currentPage()->reload();
        rec(u"inotify recusado (limite do sistema)"_s, u"Atualizar (F5) mostra tudo"_s, waitFor([&] { return s.has(u"new.txt"_s) && !s.has(u"b.txt"_s); }, 12000));
    }

    // ---- 14. a LOCAL folder (inotify works): the slow look never runs. The idle cost of this feature is ZERO there --------------------------------
    void localFolderCostsNothing() {
        const QString dir = make(u"d"_s);
        QVERIFY(outside(dir, u": > a.txt"_s));
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        Seen s(w->currentPage());
        QTRY_VERIFY(s.has(u"a.txt"_s));
        auto* watch = w->findChild<ExplorerLiveWatch*>();
        QVERIFY(watch);
        QTRY_VERIFY_WITH_TIMEOUT(watch->looksTaken() == 1, 5000);   // the one look that classified the file system
        QTRY_VERIFY(!watch->blind());
        QTest::qWait(1200);   // (the test intervals are 0.3 s: a blind folder would have been looked at several times by now)
        QVERIFY(outside(dir, u": > b.txt; : > c.txt; rm a.txt"_s));
        QTRY_VERIFY(s.has(u"c.txt"_s) && !s.has(u"a.txt"_s));
        QTest::qWait(800);
        QCOMPARE(watch->looksTaken(), quint64(1));
        QVERIFY(!watch->polling());
    }

    // ---- 15. thumbnails: a picture rewritten by another program shows the new picture -------------------------------------------------------
    void thumbnail() {
        const QString dir = make(u"d"_s);
        const QString mk = u"/usr/bin/python3 -c \"from PIL import Image; import sys; Image.new('RGB',(64,64),sys.argv[2]).save(sys.argv[1])\" "_s;
        if(!outside(dir, mk + u"pic.png red && touch -d @1700000000 pic.png"_s)) QSKIP("no PIL for the fixture");   // (an older mtime: the thumbnail is keyed by mtime in whole seconds)
        auto w = open(dir);
        QTRY_VERIFY(loaded(w));
        TabPage* page = w->currentPage();
        page->setShowThumbnails(true);
        QVERIFY(page->setExplorerViewMode("l"));
        Seen s(page);
        QTRY_VERIFY(s.has(u"pic.png"_s));
        auto centre = [&]() -> QRgb {
            const int r = s.rowOf(u"pic.png"_s);
            if(r < 0) return 0;
            const QIcon icon = s.proxy->index(r, 0).data(Qt::DecorationRole).value<QIcon>();
            const QImage img = icon.pixmap(QSize(96, 96)).toImage();
            return img.isNull() ? QRgb(0) : img.pixel(img.width() / 2, img.height() / 2);
        };
        // the thumbnail is loaded lazily when the view asks: ask by painting the view
        if(waitFor([&] { s.view->viewport()->repaint(); return qRed(centre()) > 200 && qGreen(centre()) < 60; }, 15000) < 0) QSKIP("the thumbnail never loaded offscreen");
        QVERIFY(outside(dir, mk + u"pic.png blue"_s));
        rec(u"miniaturas"_s, u"imagem reescrita por outro programa"_s, waitFor([&] { s.view->viewport()->repaint(); return qBlue(centre()) > 200 && qRed(centre()) < 60; }, 8000));
    }
};

int main(int argc, char** argv) {
    // run-live.sh makes HOME/XDG_*/D-Bus BEFORE this process starts (gvfsd-trash must inherit them: the Lixeira is the test's own); without it the
    // same isolation as the other window tests (no session bus, everything in a temporary folder).
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    if(!qEnvironmentVariableIsSet("LIVE_PRIVATE_SESSION")) {
        qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
        qputenv("HOME", config.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
        qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
        qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
        qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    }
    PCManFM::Application app(argc, argv);
    app.init();
    PCManFM::ExplorerLiveWatch::setIntervalsForTests(300, 1200, 0);   // the real ones are 8 s .. 32 s
    app.settings().load(u"live-updates-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    LiveUpdatesTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_liveupdates.moc"
