// SPDX-License-Identifier: GPL-2.0-or-later
// p11: the "Tamanho" (Size) line of a folder's item tip in the real main window: it appears on hover, grows while ExplorerFolderSize counts,
// ends with the total, is updated in place (same tip widget, same position, <= 4 updates a second), stops when the pointer leaves, never
// slows the GUI thread down, and leaves nothing awake afterwards. DPR 1 only (the real pointer; see tst_hover for the box at other DPRs).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "explorercontent.h"
#include "explorerfoldersize.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QEventLoop>
#include <QHeaderView>
#include <QHelpEvent>
#include <QLabel>
#include <QPainter>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QToolTip>
#include <QTranslator>
#include <QTreeView>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

using namespace PCManFM;

namespace {
qint64 threadCpuNs() {
    timespec ts{};
    ::clock_gettime(CLOCK_THREAD_CPUTIME_ID, &ts);
    return qint64(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}
QByteArray taskFile(long tid, const char* name) {
    QFile f(QStringLiteral("/proc/self/task/%1/%2").arg(tid).arg(QLatin1String(name)));
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
// context switches of a thread (voluntary + involuntary): every wakeup of a sleeping thread is one
quint64 switches(long tid) {
    quint64 n = 0;
    for(const QByteArray& l : taskFile(tid, "status").split('\n'))
        if(l.startsWith("voluntary_ctxt_switches:") || l.startsWith("nonvoluntary_ctxt_switches:")) n += l.mid(l.indexOf(':') + 1).trimmed().toULongLong();
    return n;
}
bool makeTree(const QString& root, int dirs, int filesPerDir) {
    for(int d = 0; d < dirs; ++d) {
        const QByteArray dir = QFile::encodeName(root) + "/d" + QByteArray::number(d);
        if(::mkdir(dir.constData(), 0755) != 0) return false;
        for(int f = 0; f < filesPerDir; ++f) {
            const QByteArray file = dir + QByteArray("/f") + QByteArray::number(f);
            const int fd = ::open(file.constData(), O_WRONLY | O_CREAT | O_CLOEXEC, 0644);
            if(fd < 0 || ::ftruncate(fd, 1) != 0) return false;
            ::close(fd);
        }
    }
    return true;
}
QWidget* visibleTip() {
    for(QWidget* t : QApplication::topLevelWidgets()) if(t->isVisible() && t->inherits("QTipLabel")) return t;
    return nullptr;
}
QStringList tipLines(QWidget* tip) {
    auto* label = qobject_cast<QLabel*>(tip);
    if(!label) return {};
    QTextDocument doc;
    doc.setHtml(label->text());
    return doc.toPlainText().split(QLatin1Char('\n'));
}
QString sizeLineOf(const QStringList& lines) {
    for(const QString& l : lines) if(l.startsWith(QLatin1String("Tamanho: "))) return l;
    return QString();
}
// runs the event loop for `ms` without QTest::qWait's own 10 ms polling (that would be wakeups of the test, not of the app)
void idle(int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}
}

class FolderSizeTipTest : public QObject {
    Q_OBJECT
    QTranslator translator_;
    QTemporaryDir fixture_;
    const QLocale pt_{QLocale::Portuguese, QLocale::Brazil};
    long guiTid_ = 0;

    struct Win {
        std::unique_ptr<MainWindow> window;
        View* view = nullptr;
        QAbstractItemView* child = nullptr;
    };
    Win open() {
        Win w;
        w.window.reset(new MainWindow(Fm::FilePath::fromLocalPath(fixture_.path().toUtf8().constData())));
        w.window->resize(1104, 700);
        w.window->show();
        if(!QTest::qWaitForWindowExposed(w.window.get())) return w;
        w.window->activateWindow();
        QTest::qWaitForWindowActive(w.window.get());
        QTest::qWait(150);
        if(!explorerApplyViewMode(w.window->currentPage(), "details")) return w;
        w.view = w.window->currentPage()->folderView();
        w.child = w.view->childView();
        for(int i = 0; i < 400 && !(w.view->model() && w.view->model()->rowCount() >= 4); ++i) QTest::qWait(25);
        QTest::qWait(250);
        return w;
    }
    QPoint namePoint(const Win& w, const QString& name) const {
        auto* tree = qobject_cast<QTreeView*>(w.child);
        for(int r = 0; r < w.view->model()->rowCount(); ++r) {
            const QModelIndex idx = w.view->model()->index(r, 0);
            if(idx.data().toString() != name) continue;
            const QRect cell = tree->visualRect(idx);
            return QPoint(tree->header()->sectionViewportPosition(Fm::FolderModel::ColumnFileName) + 40, cell.center().y());
        }
        return QPoint(-1, -1);
    }
    // the real pointer goes over the item; the tip comes from Qt's own wake-up timer (the ToolTip help event of the platform path) or, when
    // the offscreen platform does not deliver it in time, from the same help event sent by hand
    QWidget* hover(Win& w, const QString& name, bool* realWakeUp = nullptr) {
        QToolTip::hideText();
        for(int i = 0; i < 100 && visibleTip(); ++i) QTest::qWait(10);   // Qt hides a tip after a short delay: never read the previous one
        const QPoint pos = namePoint(w, name);
        if(pos.x() < 0) return nullptr;
        QTest::mouseMove(w.child->viewport(), pos);
        QElapsedTimer t;
        t.start();
        while(t.elapsed() < 1500 && !visibleTip()) QTest::qWait(10);
        if(realWakeUp) *realWakeUp = visibleTip() != nullptr;
        if(!visibleTip()) {
            QHelpEvent ev(QEvent::ToolTip, pos, w.child->viewport()->mapToGlobal(pos));
            QApplication::sendEvent(w.child->viewport(), &ev);
        }
        return visibleTip();
    }
    void away(Win& w) {
        QTest::mouseMove(w.window.get(), QPoint(300, 8));
        QEvent leave(QEvent::Leave);
        QCoreApplication::sendEvent(w.child->viewport(), &leave);
    }
    void shot(Win& w, QWidget* tip, const QString& file) {
        const QString dir = qEnvironmentVariable("FOLDERSIZE_SHOTS");
        if(dir.isEmpty() || !tip) return;
        QImage img = w.window->grab().toImage();
        QPainter p(&img);
        p.drawPixmap(w.window->mapFromGlobal(tip->pos()), tip->grab());
        p.end();
        img.save(dir + QLatin1Char('/') + file);
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        guiTid_ = long(::syscall(SYS_gettid));
        QDir d(fixture_.path());
        for(const char* n : {"grande", "media", "vazia", "rede"}) QVERIFY(d.mkdir(QString::fromUtf8(n)));
        QElapsedTimer t;
        t.start();
        QVERIFY(makeTree(d.filePath(QStringLiteral("grande")), 200, 1000));   // 200 000 files of 1 byte
        QVERIFY(makeTree(d.filePath(QStringLiteral("media")), 20, 1000));     // 20 000
        QFile f(d.filePath(QStringLiteral("rede/dado.bin")));
        QVERIFY(f.open(QIODevice::WriteOnly) && f.write(QByteArray(100, 'x')) == 100);
        f.close();
        qInfo("fixtures (220 000 files) made in %lld ms", t.elapsed());
        QLocale::setDefault(pt_);
        QVERIFY2(translator_.load(QStringLiteral("pcmanfm-qt_pt_BR"), QStringLiteral(EXPLORER_QM_DIR)), "pt_BR .qm not built");
        QVERIFY(QCoreApplication::installTranslator(&translator_));
    }
    void cleanup() {
        ExplorerFolderSize::setBatchDelayUsForTests(0);
        ExplorerFolderSize::setMountInfoForTests(QByteArray());
        QToolTip::hideText();
    }

    // the line appears at once ("calculando…"), grows with partial sums, ends with the total, all in the SAME tip at the SAME place
    void sizeGrowsInPlaceThenShowsTheTotal() {
        auto w = open();
        QVERIFY(w.child && w.view->model()->rowCount() >= 4);
        ExplorerFolderSize::clearCacheForTests();
        ExplorerFolderSize::setBatchDelayUsForTests(4000);   // a slow disk: ~315 batches x 4 ms
        const int updates0 = explorerFolderSizeTipUpdatesForTests();
        bool real = false;
        QElapsedTimer clock;
        QWidget* tip = hover(w, QStringLiteral("media"), &real);
        clock.start();
        QVERIFY2(tip, "no tip over the folder");
        qInfo("tip from Qt's own wake-up timer: %s", real ? "yes" : "no (help event sent by hand)");
        const QPoint where = tip->pos();
        const QString total = QStringLiteral("Tamanho: ") + explorerInfoTipSize(20000, pt_);
        QStringList seen;
        QString shotPartial;
        while(clock.elapsed() < 20000) {
            QWidget* now = visibleTip();
            QVERIFY2(now == tip, "the tip was hidden or replaced while the size grew");
            QCOMPARE(now->pos(), where);   // updated in place: never moved
            const QStringList lines = tipLines(now);
            QVERIFY2(lines.size() >= 2 && lines.at(0).startsWith(QStringLiteral("Data da criação: ")), qPrintable(lines.join(QLatin1Char('|'))));
            const QString line = lines.at(1);   // right under the creation date, as in Explorer
            QVERIFY2(line.startsWith(QLatin1String("Tamanho: ")), qPrintable(lines.join(QLatin1Char('|'))));
            QCOMPARE(now->height(), 15 * int(lines.size()) + 5);   // the measured box, whatever the line says
            if(seen.isEmpty() || seen.last() != line) {
                seen << line;
                if(line.contains(QStringLiteral("(calculando…)")) && shotPartial.isEmpty()) { shotPartial = line; shot(w, now, QStringLiteral("1-partial.png")); }
            }
            if(line == total) break;
            QTest::qWait(16);
        }
        const qint64 ms = clock.elapsed();
        qInfo("lines seen in %lld ms: %s", ms, qPrintable(seen.join(QStringLiteral(" | "))));
        QCOMPARE(seen.last(), total);
        shot(w, tip, QStringLiteral("2-total.png"));
        int partial = 0;
        for(const QString& l : seen) if(l.contains(QStringLiteral("(calculando…)"))) ++partial;
        QVERIFY2(partial >= 2, "the size did not grow on screen");
        QVERIFY2(seen.first() == QStringLiteral("Tamanho: calculando…") || seen.first().endsWith(QStringLiteral("(calculando…)")), qPrintable(seen.first()));
        const int updates = explorerFolderSizeTipUpdatesForTests() - updates0;
        QVERIFY2(updates <= 1 + int(ms / 250) + 1, qPrintable(QStringLiteral("%1 updates in %2 ms").arg(updates).arg(ms)));   // <= 4 a second
        // done: nothing left running
        QVERIFY(!explorerFolderSizeTipActiveForTests());
        QVERIFY(!explorerFolderSizeTipTimerActiveForTests());
        QTRY_VERIFY(ExplorerFolderSize::workerIdleForTests());
        // hovering it again shows the total at once (cache), without a walk
        const quint64 walks = ExplorerFolderSize::walksStartedForTests();
        QToolTip::hideText();
        for(int i = 0; i < 100 && visibleTip(); ++i) QTest::qWait(10);
        QHelpEvent ev(QEvent::ToolTip, namePoint(w, QStringLiteral("media")), w.child->viewport()->mapToGlobal(namePoint(w, QStringLiteral("media"))));
        QApplication::sendEvent(w.child->viewport(), &ev);
        QVERIFY(visibleTip());
        QCOMPARE(sizeLineOf(tipLines(visibleTip())), total);
        QTRY_VERIFY(ExplorerFolderSize::workerIdleForTests());
        QCOMPARE(ExplorerFolderSize::walksStartedForTests(), walks);
    }

    // the pointer leaves the item: the count stops within 50 ms, the worker sleeps, no timer or filter is left
    void leavingTheItemCancelsTheCount() {
        auto w = open();
        QVERIFY(w.child && w.view->model()->rowCount() >= 4);
        ExplorerFolderSize::clearCacheForTests();
        ExplorerFolderSize::setBatchDelayUsForTests(1000);
        QVERIFY(hover(w, QStringLiteral("grande")));
        QTRY_VERIFY_WITH_TIMEOUT(sizeLineOf(tipLines(visibleTip())).contains(QStringLiteral("KB (calculando…)")), 10000);
        QVERIFY(explorerFolderSizeTipActiveForTests());
        QVERIFY(!ExplorerFolderSize::workerIdleForTests());
        const qint64 before = ExplorerFolderSize::lastCancelLatencyNsForTests();
        QElapsedTimer t;
        t.start();
        away(w);
        QVERIFY(!explorerFolderSizeTipActiveForTests());
        QVERIFY(!explorerFolderSizeTipTimerActiveForTests());
        while(!ExplorerFolderSize::workerIdleForTests() && t.elapsed() < 2000) ::usleep(500);
        const qint64 idleMs = t.elapsed();
        const qint64 latency = ExplorerFolderSize::lastCancelLatencyNsForTests();
        qInfo("leave -> worker idle in %lld ms; walk returned %lld us after the cancel", idleMs, latency / 1000);
        QVERIFY(latency != before);
        QVERIFY2(latency >= 0 && latency <= 50LL * 1000 * 1000, QByteArray::number(latency).constData());
        QVERIFY2(idleMs <= 50, QByteArray::number(idleMs).constData());
        // the worker sleeps: no wakeup in a second
        const long tid = ExplorerFolderSize::workerTidForTests();
        const quint64 s0 = switches(tid);
        idle(1000);
        QCOMPARE(switches(tid), s0);
    }

    // a remote folder (CIFS by the mount table) and an empty one have no size line; nothing is walked
    void remoteAndEmptyFoldersHaveNoLine() {
        auto w = open();
        QVERIFY(w.child && w.view->model()->rowCount() >= 4);
        const quint64 walks = ExplorerFolderSize::walksStartedForTests();
        ExplorerFolderSize::setMountInfoForTests("25 1 252:1 / / rw - ext4 /dev/root rw\n90 25 0:60 / " + QFile::encodeName(fixture_.filePath(QStringLiteral("rede")))
                                                 + " rw - cifs //srv/share rw\n");
        QWidget* tip = hover(w, QStringLiteral("rede"));
        QVERIFY(tip);
        QStringList lines = tipLines(tip);
        QVERIFY2(sizeLineOf(lines).isEmpty() && lines.join(QLatin1Char('\n')).contains(QStringLiteral("Arquivos: dado.bin")), qPrintable(lines.join(QLatin1Char('|'))));
        QVERIFY(!explorerFolderSizeTipActiveForTests());
        tip = hover(w, QStringLiteral("vazia"));
        QVERIFY(tip);
        lines = tipLines(tip);
        QVERIFY2(sizeLineOf(lines).isEmpty() && lines.contains(QStringLiteral("Pasta vazia")), qPrintable(lines.join(QLatin1Char('|'))));
        QTRY_VERIFY(ExplorerFolderSize::workerIdleForTests());
        QCOMPARE(ExplorerFolderSize::walksStartedForTests(), walks);
    }

    // 200 000 files: a 16 ms GUI timer is never late by more than 50 ms; the GUI thread's CPU for the whole hover; wakeups at rest
    // before and after are the same
    void guiStaysResponsiveAndRestCostsNothing() {
        auto w = open();
        QVERIFY(w.child && w.view->model()->rowCount() >= 4);
        QToolTip::hideText();
        idle(1500);   // let the window settle (icons, layout)
        const quint64 r0 = switches(guiTid_);
        idle(3000);
        const quint64 restBefore = switches(guiTid_) - r0;
        ExplorerFolderSize::clearCacheForTests();
        // the GUI thread's own CPU for one hover of the 200 000-file folder, from the help event to the total
        const QPoint pos = namePoint(w, QStringLiteral("grande"));
        const QString total = QStringLiteral("Tamanho: ") + explorerInfoTipSize(200000, pt_);
        QElapsedTimer beat;
        qint64 maxGap = 0, last = 0;
        QTimer timer;
        timer.setTimerType(Qt::PreciseTimer);
        QObject::connect(&timer, &QTimer::timeout, &timer, [&] { const qint64 n = beat.nsecsElapsed(); maxGap = qMax(maxGap, n - last); last = n; });
        const qint64 cpu0 = threadCpuNs();
        QHelpEvent ev(QEvent::ToolTip, pos, w.child->viewport()->mapToGlobal(pos));
        QApplication::sendEvent(w.child->viewport(), &ev);
        const qint64 cpuShow = threadCpuNs() - cpu0;
        QVERIFY(visibleTip());
        beat.start();
        timer.start(16);
        QElapsedTimer clock;
        clock.start();
        while(clock.elapsed() < 60000 && sizeLineOf(tipLines(visibleTip())) != total) {
            QEventLoop loop;
            QTimer::singleShot(16, &loop, &QEventLoop::quit);
            loop.exec();
            if(!visibleTip()) break;
        }
        timer.stop();
        const qint64 cpuHover = threadCpuNs() - cpu0;
        const qint64 wallMs = clock.elapsed();
        QCOMPARE(sizeLineOf(tipLines(visibleTip())), total);
        qInfo("200 000 files: total on screen after %lld ms; GUI thread CPU %.2f ms for the whole hover (%.2f ms for the first show, incl. the "
              "16 ms probe timer); largest gap of the 16 ms timer %.1f ms",
              wallMs, cpuHover / 1e6, cpuShow / 1e6, maxGap / 1e6);
        QVERIFY2(maxGap <= 66LL * 1000 * 1000, qPrintable(QStringLiteral("16 ms timer late by %1 ms").arg((maxGap - 16000000) / 1e6)));
        QVERIFY(!explorerFolderSizeTipTimerActiveForTests());
        QToolTip::hideText();
        idle(1500);
        const quint64 r1 = switches(guiTid_);
        idle(3000);
        const quint64 restAfter = switches(guiTid_) - r1;
        qInfo("GUI thread wakeups in 3 s at rest: before the hover %llu, after it %llu", restBefore, restAfter);
        QVERIFY2(restAfter <= restBefore + 3, "something kept waking the GUI thread after the hover");
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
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
    FolderSizeTipTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_foldersizetip.moc"
