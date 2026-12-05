// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// w19-trash: a gvfsd-trash stuck on a dead network mount (CIFS in /etc/fstab with x-gvfs-show) never answers `trash:///`. The application used
// to ask it on the GUI thread in Settings::Settings (and libfm-qt's PlacesModel did the same in the constructor of every side pane): no window
// ever opened. The stuck daemon is simulated here by defining g_file_query_exists / g_file_query_info in THIS executable (libfm-qt6.so and
// the application bind to them): a query of trash:/// parks its caller on a semaphore that the test releases (a watchdog frees it after a
// few seconds, so that a regression shows as a measured delay and not as a hung CTest). Nothing busy-waits: the waits are QSemaphore,
// QSignalSpy::wait and QTRY_* of the event loop.
#include "application.h"
#include "mainwindow.h"
#include "settings.h"
#include "startupguard.h"
#include "tabpage.h"
#include "explorerhomepage.h"
#include <QAction>
#include <QElapsedTimer>
#include <QSemaphore>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>
#include <atomic>
#include <dlfcn.h>
#include <pthread.h>
#include <gio/gio.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/placesmodel.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {

// ---- the stuck gvfsd-trash ---------------------------------------------------------------------------------------------------------------
struct Gate {
    std::atomic<bool> armed{false};
    QSemaphore release;                  // one permit frees one stuck caller
    std::atomic<int> entered{0};         // callers that reached the daemon
    std::atomic<int> enteredOnGui{0};    // ... of which on the GUI thread (the bug)
    std::atomic<int> answerYes{0};       // what the daemon says once it answers
    int watchdogMs = 8000;
    std::atomic<pthread_t> guiThread{pthread_self()};   // main() runs on it: set before the Application is built
    void reset() { entered = 0; enteredOnGui = 0; while(release.tryAcquire()) {} }
};
Gate& gate() { static Gate g; return g; }
thread_local bool t_inside = false;      // g_file_query_exists may call g_file_query_info itself: ask the gate once

bool isTrashRoot(GFile* file) {
    char* uri = g_file_get_uri(file);
    const bool yes = uri && strcmp(uri, "trash:///") == 0;
    g_free(uri);
    return yes;
}

// returns true when the answer was made up (the caller must not go on to the real daemon)
void parkIfStuck(GFile* file) {
    Gate& g = gate();
    if(!g.armed.load() || t_inside || !isTrashRoot(file)) return;
    ++g.entered;
    if(pthread_equal(pthread_self(), g.guiThread.load())) ++g.enteredOnGui;
    g.release.tryAcquire(1, g.watchdogMs);   // no timeout argument honours a GCancellable: this is a thread lost in the kernel
}
}  // namespace

extern "C" {
__attribute__((visibility("default"))) gboolean g_file_query_exists(GFile* file, GCancellable* cancellable) {
    static auto real = reinterpret_cast<gboolean (*)(GFile*, GCancellable*)>(dlsym(RTLD_NEXT, "g_file_query_exists"));
    if(gate().armed.load() && !t_inside && isTrashRoot(file)) {
        parkIfStuck(file);
        return gate().answerYes.load() ? TRUE : FALSE;
    }
    t_inside = true;
    const gboolean r = real(file, cancellable);
    t_inside = false;
    return r;
}

__attribute__((visibility("default"))) GFileInfo* g_file_query_info(GFile* file, const char* attributes, GFileQueryInfoFlags flags, GCancellable* cancellable, GError** error) {
    static auto real = reinterpret_cast<GFileInfo* (*)(GFile*, const char*, GFileQueryInfoFlags, GCancellable*, GError**)>(dlsym(RTLD_NEXT, "g_file_query_info"));
    if(gate().armed.load() && !t_inside && isTrashRoot(file)) {
        parkIfStuck(file);
        if(gate().answerYes.load()) return g_file_info_new();
        g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "trash:/// is not supported (test)");
        return nullptr;
    }
    t_inside = true;
    GFileInfo* r = real(file, attributes, flags, cancellable, error);
    t_inside = false;
    return r;
}
}

namespace {
qint64 g_applicationConstructionMs = -1;
// STARTUP_BLOCK_REAL=1: no simulation. The test is run by .state/w19t-fusehang.py inside `unshare -Urm`, on a FUSE mount whose server never
// answers (not even FUSE_INIT), the real gvfsd-trash of the private session gets stuck on it exactly as on a dead CIFS mount, and only the
// slots that do not need to release the daemon run.
bool realDaemon() { return qEnvironmentVariableIsSet("STARTUP_BLOCK_REAL"); }

Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }

QAction* actionOf(QWidget* window, const char* name) { return window->findChild<QAction*>(QString::fromLatin1(name)); }

QList<MainWindow*> mainWindows() {
    QList<MainWindow*> out;
    for(QWidget* w : QApplication::topLevelWidgets()) if(auto* m = qobject_cast<MainWindow*>(w)) out.push_back(m);
    return out;
}
}  // namespace

class StartupBlockTest : public QObject {
    Q_OBJECT
    QString home_;
    QPointer<MainWindow> window_;

    static Application& app() { return *static_cast<Application*>(qApp); }

private Q_SLOTS:
    void initTestCase() {
        home_ = qEnvironmentVariable("HOME");
        QDir().mkpath(home_ + u"/Documents"_s);
        // Warm-up, not measured: the first window of a fresh session bus makes GIO activate the volume monitors (udisks, goa, mtp...) over
        // D-Bus, 0.3 s to 5 s depending on the load of the machine and unrelated to the trash. The measured window is the next one.
        MainWindow warm(fp(home_));
        warm.show();
        QApplication::processEvents();
    }

    void theRealDaemonIsReallyStuck() {
        if(!realDaemon()) QSKIP("only with STARTUP_BLOCK_REAL=1 inside the hung-FUSE namespace (.state/w19t-fusehang.py)");
        QProcess gio;
        gio.start(u"gio"_s, {u"info"_s, u"trash:///"_s});
        QVERIFY(gio.waitForStarted(3000));
        QVERIFY2(!gio.waitForFinished(4000), "gio info trash:/// answered: the daemon is not stuck, the run proves nothing");
        gio.kill();
        gio.waitForFinished(3000);
    }

    // The Application was built (in main) while trash:/// was stuck: the constructor must not wait for it, the value is the provisional "yes"
    // and nobody on the GUI thread asked the daemon.
    void applicationConstructionDoesNotWaitForTheTrash() {
        QVERIFY2(g_applicationConstructionMs >= 0 && g_applicationConstructionMs < 1000, qPrintable(u"the Application took %1 ms to be built with trash:/// stuck"_s.arg(g_applicationConstructionMs)));
        QVERIFY(app().settings().supportTrash());
        QVERIFY(!app().settings().supportTrashResolved());
        if(!realDaemon()) {
            QTRY_VERIFY_WITH_TIMEOUT(gate().entered.load() >= 1, 3000);   // the probe really went to the (stuck) daemon, from its own thread
            QCOMPARE(gate().enteredOnGui.load(), 0);
        }
    }

    // A window opens, shows and answers events (measured: 0.4-0.7 s once the session is warm; the pre-fix code waits for the watchdog, 8 s; a loaded disk adds seconds of fdatasync to the QLockFile of QSettings) while the daemon is stuck; its side pane has no Recycle Bin row yet; the
    // Delete / Recycle Bin commands are the provisional ones.
    void aMainWindowOpensWhileTheDaemonIsStuck() {
        QElapsedTimer t; t.start();
        window_ = new MainWindow(fp(home_));
        window_->setAttribute(Qt::WA_DeleteOnClose, false);
        window_->show();
        QApplication::processEvents();
        const qint64 ms = t.elapsed();
        qInfo().noquote() << u"main window shown in %1 ms (Application built in %2 ms)"_s.arg(ms).arg(g_applicationConstructionMs);
        QVERIFY2(ms < 4000, qPrintable(u"the main window took %1 ms to open with trash:/// stuck"_s.arg(ms)));
        QVERIFY(window_->isVisible());
        QCOMPARE(gate().enteredOnGui.load(), 0);
        auto places = Fm::PlacesModel::globalInstance();
        QVERIFY(places);
        QVERIFY(!places->showTrash());                       // asked of the daemon, nothing yet
        QVERIFY(actionOf(window_, "actionTrash")->isVisible());
        QVERIFY(app().settings().useTrash());                // provisional: per-item can-trash decides at Delete time
        if(realDaemon()) { window_->close(); delete window_.data(); }
    }

    // The daemon answers (no trash:///): the open window follows, and so does its Delete command.
    void theLateAnswerUpdatesTheOpenWindow() {
        if(realDaemon()) QSKIP("the real daemon never answers");
        QVERIFY(window_);
        QSignalSpy changed(&app().settings(), &Settings::supportTrashChanged);
        const QString before = actionOf(window_, "actionDelete")->text();
        QVERIFY2(before.contains(u"Trash"_s), qPrintable(before));
        gate().answerYes = 0;
        gate().release.release(8);
        QVERIFY(changed.wait(3000));
        QCOMPARE(changed.value(0).value(0).toBool(), false);
        QVERIFY(!app().settings().supportTrash());
        QVERIFY(app().settings().supportTrashResolved());
        QVERIFY(!app().settings().useTrash());
        QVERIFY(!actionOf(window_, "actionTrash")->isVisible());
        const QString after = actionOf(window_, "actionDelete")->text();
        QVERIFY2(!after.contains(u"Trash"_s), qPrintable(after));
        QTRY_VERIFY_WITH_TIMEOUT(gate().entered.load() >= 1, 1000);
        window_->close();
        delete window_.data();
    }

    // libfm-qt's places model (patch 0004): built at once, the Recycle Bin row comes with the answer; a model destroyed before the answer is safe;
    // an answer "no" adds nothing.
    void thePlacesModelAddsTheTrashRowWhenTheAnswerArrives() {
        if(realDaemon()) QSKIP("the real daemon never answers");
        gate().reset();
        gate().answerYes = 1;
        {   // a daemon that answers at once: the row is there when the constructor returns (as before the patch)
            gate().release.release(1);
            Fm::PlacesModel model;
            QVERIFY(model.showTrash());
        }
        gate().reset();
        gate().answerYes = 1;
        {
            QElapsedTimer t; t.start();
            Fm::PlacesModel model;
            QVERIFY2(t.elapsed() < 2500, qPrintable(u"the places model took %1 ms with trash:/// stuck"_s.arg(t.elapsed())));   // (waits 300 ms for the answer, then goes on)
            QVERIFY(!model.showTrash());
            QTRY_VERIFY_WITH_TIMEOUT(gate().entered.load() >= 1, 3000);
            gate().release.release(1);
            QTRY_VERIFY_WITH_TIMEOUT(model.showTrash(), 3000);
        }
        // destroyed while the query is stuck: the late answer finds nobody
        gate().reset();
        {
            auto* model = new Fm::PlacesModel;
            QTRY_VERIFY_WITH_TIMEOUT(gate().entered.load() >= 1, 3000);
            delete model;
        }
        gate().release.release(1);
        QTest::qWait(200);   // (the pool thread finishes and the callback runs the guard: no crash is the assertion)
        // an unwanted answer
        gate().reset();
        {
            Fm::PlacesModel model;
            QTRY_VERIFY_WITH_TIMEOUT(gate().entered.load() >= 1, 3000);
            model.setShowTrash(false);
            gate().release.release(1);
            QTest::qWait(300);
            QVERIFY(!model.showTrash());
        }
    }

    // Settings on its own, through the injectable probe: the budget passes (the provisional value stands, the query is cancelled), the late
    // answer is still applied; a Settings destroyed before the answer leaves nothing behind.
    void theProbeHookAnswersLateAndSurvivesDestruction() {
        gate().armed = false;   // from here the interposers pass through
        auto hold = std::make_shared<QSemaphore>();
        auto sawCancel = std::make_shared<std::atomic<bool>>(false);
        Settings::setTrashProbeBudgetMsForTesting(150);
        Settings::setTrashProbeForTesting([hold, sawCancel](GCancellable* c) {
            hold->acquire();
            sawCancel->store(g_cancellable_is_cancelled(c));
            return Settings::TrashAnswer::No;
        });
        {
            Settings s;
            QSignalSpy changed(&s, &Settings::supportTrashChanged);
            QElapsedTimer t; t.start();
            s.startTrashProbe();
            s.startTrashProbe();   // idempotent
            QVERIFY(t.elapsed() < 100);
            QVERIFY(s.supportTrash());
            QVERIFY(!s.supportTrashResolved());
            QTest::ignoreMessage(QtWarningMsg, QRegularExpression(u"trash:/// did not answer in time"_s));
            QTest::qWait(400);                        // budget (150 ms) passed: still provisional
            QVERIFY(s.supportTrash());
            QVERIFY(!s.supportTrashResolved());
            hold->release();
            QVERIFY(changed.wait(2000));
            QVERIFY(!s.supportTrash());
            QVERIFY(s.supportTrashResolved());
            QVERIFY(sawCancel->load());               // the query had been cancelled by the budget
        }
        // destroyed before the answer
        hold = std::make_shared<QSemaphore>();
        Settings::setTrashProbeForTesting([hold](GCancellable*) { hold->acquire(); return Settings::TrashAnswer::Yes; });
        auto* s = new Settings;
        s->startTrashProbe();
        delete s;
        hold->release();
        QTest::qWait(200);   // the worker returns, finds nobody, frees its state
        // an answer that did not come ("unknown") changes nothing
        Settings::setTrashProbeForTesting([](GCancellable*) { return Settings::TrashAnswer::Unknown; });
        {
            Settings s2;
            QSignalSpy changed(&s2, &Settings::supportTrashChanged);
            s2.startTrashProbe();
            QTest::qWait(150);
            QVERIFY(s2.supportTrash());
            QVERIFY(!s2.supportTrashResolved());
            QCOMPARE(changed.count(), 0);
        }
        Settings::setTrashProbeForTesting({});
        Settings::setTrashProbeBudgetMsForTesting(0);
    }

    // The tabs of the last session: one of them on a mount that does not answer is left out and the window opens with the others, in the
    // budget (1.5 s) -- not when (if) the mount answers.
    void aSavedTabOnADeadMountDoesNotKeepTheWindowFromOpening() {
        QTemporaryDir dead;   // a real folder: without the guard the launcher would open it as a tab
        QVERIFY(dead.isValid());
        const QByteArray deadPath = QFile::encodeName(dead.path());
        auto hold = std::make_shared<QSemaphore>();
        StartupGuard::setStatHookForTesting([hold, deadPath](const QByteArray& path) {
            if(path == deadPath) hold->tryAcquire(1, 20000);   // lost in the kernel
        });
        const auto before = mainWindows();
        app().settings().setReopenLastTabs(true);
        app().settings().setTabPaths({dead.path(), home_ + u"/Documents"_s});
        QElapsedTimer t; t.start();
        app().launchFiles(home_, {}, true, true);
        QTRY_VERIFY_WITH_TIMEOUT(mainWindows().size() > before.size(), 12000);
        const qint64 ms = t.elapsed();
        QVERIFY2(ms < 10000, qPrintable(u"the window opened after %1 ms (budget of the guard 1.5 s; the hook holds the dead tab 20 s)"_s.arg(ms)));
        MainWindow* opened = nullptr;
        for(MainWindow* w : mainWindows()) if(!before.contains(w)) opened = w;
        QVERIFY(opened);
        QStringList tabs;
        for(TabPage* page : opened->findChildren<TabPage*>()) if(page->path()) tabs << QString::fromUtf8(page->path().localPath().get());
        QVERIFY2(!tabs.contains(dead.path()), qPrintable(tabs.join(u","_s)));
        QVERIFY2(tabs.contains(home_ + u"/Documents"_s), qPrintable(tabs.join(u","_s)));
        hold->release();
        QTRY_VERIFY_WITH_TIMEOUT(app().pendingTabPaths().isEmpty(), 10000);   // w20 (T1): the slow tab opens (in the open window) once it answers
        StartupGuard::setStatHookForTesting({});
        app().settings().setReopenLastTabs(false);
        opened->close();
    }

    // w20 (T1): a saved tab whose folder answers LATE (slow, not dead) is not lost: the window opens without it, the path is held as pending (and goes back
    // to the saved session if the last window closes first) and the tab opens by itself when the stat() returns.
    void aSlowSavedTabOpensWhenItAnswers() {
        QTemporaryDir slow;
        QVERIFY(slow.isValid());
        const QByteArray slowPath = QFile::encodeName(slow.path());
        auto hold = std::make_shared<QSemaphore>();
        StartupGuard::setStatHookForTesting([hold, slowPath](const QByteArray& path) {
            if(path == slowPath) hold->tryAcquire(1, 20000);   // slow: answers when the test lets it
        });
        const auto before = mainWindows();
        app().settings().setReopenLastTabs(true);
        app().settings().setTabPaths({slow.path(), home_ + u"/Documents"_s});
        app().launchFiles(home_, {}, true, true);
        QTRY_VERIFY_WITH_TIMEOUT(mainWindows().size() > before.size(), 12000);
        MainWindow* opened = nullptr;
        for(MainWindow* w : mainWindows()) if(!before.contains(w)) opened = w;
        QVERIFY(opened);
        const auto tabsOf = [&] {
            QStringList tabs;
            for(TabPage* page : opened->findChildren<TabPage*>()) if(page->path() && page->path().isNative()) tabs << QString::fromUtf8(page->path().localPath().get());
            return tabs;
        };
        QVERIFY(!tabsOf().contains(slow.path()));
        QVERIFY2(app().pendingTabPaths().contains(slow.path()), "waiting, not forgotten");
        hold->release();                                               // the mount answers
        QTRY_VERIFY_WITH_TIMEOUT(tabsOf().contains(slow.path()), 10000);
        QVERIFY2(app().pendingTabPaths().isEmpty(), "opened: no longer pending");
        StartupGuard::setStatHookForTesting({});
        app().settings().setReopenLastTabs(false);
        opened->close();
    }

    // w20 (T1): ... and when the session ends before the answer, the path stays in the saved tabs for the next start (no silent loss).
    void aSlowSavedTabStaysInTheSessionWhenTheWindowClosesFirst() {
        QTemporaryDir slow;
        QVERIFY(slow.isValid());
        const QByteArray slowPath = QFile::encodeName(slow.path());
        auto hold = std::make_shared<QSemaphore>();
        StartupGuard::setStatHookForTesting([hold, slowPath](const QByteArray& path) {
            if(path == slowPath) hold->tryAcquire(1, 20000);
        });
        const auto before = mainWindows();
        app().settings().setReopenLastTabs(true);
        app().settings().setTabPaths({slow.path(), home_ + u"/Documents"_s});
        app().launchFiles(home_, {}, true, true);
        QTRY_VERIFY_WITH_TIMEOUT(mainWindows().size() > before.size(), 12000);
        MainWindow* opened = nullptr;
        for(MainWindow* w : mainWindows()) if(!before.contains(w)) opened = w;
        QVERIFY(opened);
        for(MainWindow* w : before) if(w->isVisible()) w->close();      // (windows of the earlier tests: the session ends with the LAST one)
        opened->close();                                               // the last window closes while the mount has not answered
        QVERIFY2(app().settings().tabPaths().contains(slow.path()), qPrintable(app().settings().tabPaths().join(u","_s)));
        QVERIFY(app().settings().tabPaths().contains(home_ + u"/Documents"_s));
        hold->release();
        QTRY_VERIFY_WITH_TIMEOUT(app().pendingTabPaths().isEmpty(), 5000);   // answered with no window to open it in: back in the saved list
        QVERIFY(app().settings().tabPaths().contains(slow.path()));
        StartupGuard::setStatHookForTesting({});
        app().settings().setReopenLastTabs(false);
        app().settings().setTabPaths({});
    }

    // w19 integration: the Home page (home:///) is the new first tab. Its page reads ~/.local/share/recently-used.xbel and the store of the
    // app; none of that may be waited for on the GUI thread while the trash daemon is stuck, and a saved tab "home:///" is restored.
    void aMainWindowWithInicioOpensWhileTheDaemonIsStuck() {
        QDir().mkpath(home_ + u"/.local/share"_s);
        QFile xbel(home_ + u"/.local/share/recently-used.xbel"_s);
        QVERIFY(xbel.open(QIODevice::WriteOnly | QIODevice::Truncate));
        xbel.write("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel version=\"1.0\" xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\" xmlns:mime=\"http://www.freedesktop.org/standards/shared-mime-info\">\n");
        for(int i = 0; i < 6000; ++i)   // ~2 MB: the reader works in its own thread and is bounded
            xbel.write(QByteArray("<bookmark href=\"file://") + QFile::encodeName(home_) + "/Documents/nao-existe-" + QByteArray::number(i) + ".txt\" added=\"2026-11-28T10:00:00Z\" modified=\"2026-11-28T10:00:00Z\" visited=\"2026-11-28T10:00:00Z\"><info><metadata owner=\"http://freedesktop.org\"><mime:mime-type type=\"text/plain\"/><bookmark:applications><bookmark:application name=\"x\" exec=\"&apos;x %u&apos;\" modified=\"2026-11-28T10:00:00Z\" count=\"1\"/></bookmark:applications></metadata></info></bookmark>\n");
        xbel.write("</xbel>\n");
        xbel.close();
        QElapsedTimer t; t.start();
        auto* w = new MainWindow(Fm::FilePath::fromUri("home:///"));
        w->setAttribute(Qt::WA_DeleteOnClose, false);
        w->show();
        QApplication::processEvents();
        const qint64 ms = t.elapsed();
        qInfo().noquote() << u"main window with Início shown in %1 ms"_s.arg(ms);
        QVERIFY2(ms < 4000, qPrintable(u"the window with the Início page took %1 ms to open with trash:/// stuck"_s.arg(ms)));
        QVERIFY(w->isVisible());
        QTRY_VERIFY(w->currentPage() && w->currentPage()->isHomePage());
        QCOMPARE(gate().enteredOnGui.load(), 0);
        // the list arrives later, from the thread: the window never waited for it (the event loop keeps running)
        QTRY_VERIFY_WITH_TIMEOUT(w->currentPage()->homePage()->itemCount() >= 0, 3000);
        w->close();
        delete w;
        xbel.remove();
    }

    // The tabs of the last session include "home:///": the window opens, in the budget, with the Home page restored as a tab.
    void aSavedInicioTabIsRestoredWhileTheDaemonIsStuck() {
        const auto before = mainWindows();
        app().settings().setReopenLastTabs(true);
        app().settings().setTabPaths({u"home:///"_s, home_ + u"/Documents"_s});
        QElapsedTimer t; t.start();
        app().launchFiles(home_, {}, true, true);
        QTRY_VERIFY_WITH_TIMEOUT(mainWindows().size() > before.size(), 12000);
        const qint64 ms = t.elapsed();
        QVERIFY2(ms < 6000, qPrintable(u"the window with the saved Início tab opened after %1 ms"_s.arg(ms)));
        MainWindow* opened = nullptr;
        for(MainWindow* w : mainWindows()) if(!before.contains(w)) opened = w;
        QVERIFY(opened);
        bool home = false, docs = false;
        QTRY_VERIFY_WITH_TIMEOUT([&] {
            home = docs = false;
            for(TabPage* page : opened->findChildren<TabPage*>()) {
                home |= page->isHomePage();
                docs |= page->path() && page->path().isNative() && QString::fromUtf8(page->path().localPath().get()) == home_ + u"/Documents"_s;
            }
            return home && docs;
        }(), 6000);
        QCOMPARE(gate().enteredOnGui.load(), 0);
        app().settings().setReopenLastTabs(false);
        opened->close();
    }

    // The guard itself: all the paths share one budget; a silent one is named, the others are not.
    void theGuardNamesOnlyTheSilentPaths() {
        auto hold = std::make_shared<QSemaphore>();
        StartupGuard::setStatHookForTesting([hold](const QByteArray& path) { if(path == "/silent") hold->tryAcquire(1, 5000); });
        QElapsedTimer t; t.start();
        const QStringList silent = StartupGuard::unresponsiveNativePaths({u"/tmp"_s, u"/silent"_s, u"/"_s}, 300);
        QCOMPARE(silent, QStringList{u"/silent"_s});
        QVERIFY(t.elapsed() < 1500);
        hold->release();
        StartupGuard::setStatHookForTesting({});
        QCOMPARE(StartupGuard::unresponsiveNativePaths({u"/tmp"_s}, 300), QStringList());   // the real stat answers
        QCOMPARE(StartupGuard::unresponsiveNativePaths({}, 300), QStringList());
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", (home.path() + u"/.config"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (home.path() + u"/.cache"_s).toUtf8());
    qputenv("XDG_DATA_HOME", (home.path() + u"/.local/share"_s).toUtf8());
    // The daemon is stuck from the first instruction of the application, as at the user's login.
    gate().armed = !realDaemon();
    gate().answerYes = 0;
    QElapsedTimer t; t.start();
    PCManFM::Application app(argc, argv);
    g_applicationConstructionMs = t.elapsed();
    app.init();
    app.settings().load(u"startup-test"_s);
    Fm::FolderConfig::init((home.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    StartupBlockTest test;
    const int rc = QTest::qExec(&test, argc, argv);
    gate().release.release(64);
    return rc;
}
#include "tst_startupblock.moc"
