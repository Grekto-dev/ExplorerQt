// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Debugging 4 (exploratory QA): deleting FROM OUTSIDE the folder a tab shows used to close the tab and, with a single tab, the window and the application
// (`closeOnUnmount` is true by default and `TabPage::onFolderRemoved` applied it to the deleted folder as well). Like Windows 11 Explorer, the
// window does NOT close: the tab goes to the nearest existing ancestor. Real offscreen windows, the folder deleted by an `rm -rf` process (libfm's
// monitor does the notifying), waits on conditions (QTRY), no fixed sleeps. docs/fidelity/folder-removed.md.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "settings.h"
#include "tabbar.h"
#include "startupguard.h"
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QProcess>
#include <QElapsedTimer>
#include <QScopeGuard>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
QString local(const Fm::FilePath& p) { return p ? QString::fromUtf8(p.localPath().get()) : QString(); }
// a window whose last tab was closed has no current page: the RED run must FAIL on that, not crash
// (the window deletes itself when it closes: it is watched through a QPointer)
using Win = QPointer<MainWindow>;
QString here(const Win& w) { return !w ? u"(window gone)"_s : w->currentPage() ? local(w->currentPage()->path()) : u"(no tab)"_s; }
bool loaded(const Win& w) { return w && w->currentPage() && w->currentPage()->folder() && w->currentPage()->folder()->isLoaded(); }

// "from outside": another process, like the QA run that found the bug
bool removeFromOutside(const QString& path) {
    QProcess rm;
    rm.start(u"rm"_s, {u"-rf"_s, u"--"_s, path});
    return rm.waitForFinished(20000) && rm.exitStatus() == QProcess::NormalExit && rm.exitCode() == 0;
}
void touch(const QString& file) { QFile f(file); f.open(QIODevice::WriteOnly); f.write("x"); }
}  // namespace

class FolderRemovedTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_{QDir::tempPath() + u"/frm-XXXXXX"_s};
    int counter_ = 0;

    QString make(const QString& rel) {   // a fresh private tree per slot: root/<n>/<rel>
        const QString base = root_.filePath(QString::number(counter_));
        QDir().mkpath(base + u'/' + rel);
        return base + u'/' + rel;
    }
    QList<Win> opened_;
    Win open(const QString& dir) {
        Win w(new MainWindow(fp(dir)));
        opened_ << w;
        w->resize(1000, 640);
        w->show();
        w->activateWindow();
        [&] { QVERIFY(QTest::qWaitForWindowExposed(w.data())); }();
        return w;
    }
    static TabBar* tabsOf(const Win& w) { return w ? w->findChild<TabBar*>() : nullptr; }
    // the window shows what the tab shows: path, title, address bar
    static void verifyCoherent(const Win& w, const QString& want) {
        QVERIFY(w && w->isVisible());
        TabPage* page = w->currentPage();
        QVERIFY(page);
        QCOMPARE(local(page->path()), want);
        QCOMPARE(w->windowTitle(), QFileInfo(want).fileName());
        auto* bar = w->findChild<Fm::PathBar*>();
        QVERIFY(bar);
        QCOMPARE(local(bar->path()), want);
    }
    static bool noErrorBox() {
        for(QWidget* x : QApplication::topLevelWidgets())
            if(x->isVisible() && qobject_cast<QMessageBox*>(x)) return false;
        return true;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        auto& s = static_cast<Application*>(qApp)->settings();
        QVERIFY2(s.closeOnUnmount(), "the default (the one of the QA run) is the one that used to close the window");
    }
    void init() { ++counter_; }
    void cleanup() { for(Win& w : opened_) delete w.data(); opened_.clear(); }

    // the QA scenario: ONE tab, the folder of the window is removed from outside
    void oneTabGoesToTheParentAndTheWindowStays() {
        const QString base = make(u"a"_s);              // root/<n>/a
        const QString vanish = base + u"/vanish"_s;
        QDir().mkpath(vanish);
        touch(vanish + u"/f.txt"_s);
        auto w = open(vanish);
        QTRY_COMPARE(here(w), vanish);
        QTRY_VERIFY(loaded(w));
                QVERIFY(removeFromOutside(vanish));
        QTRY_COMPARE_WITH_TIMEOUT(here(w), base, 8000);
        QVERIFY(w);
        QTRY_VERIFY(loaded(w));
        verifyCoherent(w, base);
        QCOMPARE(tabsOf(w)->count(), 1);
        QVERIFY(noErrorBox());
    }

    // two tabs on the same folder: neither tab closes, both go to the parent
    void twoTabsOnTheSameFolder() {
        const QString base = make(u"a"_s);
        const QString vanish = base + u"/vanish"_s;
        QDir().mkpath(vanish);
        auto w = open(vanish);
        QTRY_VERIFY(loaded(w));
        w->addTab(fp(vanish));
        QCOMPARE(tabsOf(w)->count(), 2);
        QTRY_VERIFY(loaded(w));
        QVERIFY(removeFromOutside(vanish));
        QTRY_COMPARE_WITH_TIMEOUT(here(w), base, 8000);
        tabsOf(w)->setCurrentIndex(0);
        QTRY_COMPARE_WITH_TIMEOUT(here(w), base, 8000);
        QCOMPARE(tabsOf(w)->count(), 2);
        verifyCoherent(w, base);
        QVERIFY(noErrorBox());
    }

    // one tab in the removed folder, the other in a sub-folder of it: both go to the first ancestor that exists
    void aTabInASubfolderOfTheRemovedOneFollows() {
        const QString base = make(u"a"_s);
        const QString vanish = base + u"/vanish"_s;
        const QString sub = vanish + u"/deep/er"_s;
        QDir().mkpath(sub);
        auto w = open(vanish);
        QTRY_VERIFY(loaded(w));
        w->addTab(fp(sub));
        QTRY_VERIFY(loaded(w));
        QCOMPARE(here(w), sub);
        QVERIFY(removeFromOutside(vanish));
        QTRY_COMPARE_WITH_TIMEOUT(here(w), base, 8000);
        tabsOf(w)->setCurrentIndex(0);
        QTRY_COMPARE_WITH_TIMEOUT(here(w), base, 8000);
        QCOMPARE(tabsOf(w)->count(), 2);
        QTRY_VERIFY(loaded(w));
        verifyCoherent(w, base);
        QVERIFY(noErrorBox());
    }

    // the parent goes too (several levels at once): the next one above that still exists
    void theParentIsRemovedToo() {
        const QString top = make(u"keep"_s);
        const QString gone = top + u"/x/y"_s;
        const QString deep = gone + u"/z/w"_s;
        QDir().mkpath(deep);
        auto w = open(deep);
        QTRY_VERIFY(loaded(w));
        QVERIFY(removeFromOutside(top + u"/x"_s));
        QTRY_COMPARE_WITH_TIMEOUT(here(w), top, 8000);
        QTRY_VERIFY(loaded(w));
        verifyCoherent(w, top);
        QCOMPARE(tabsOf(w)->count(), 1);
        QVERIFY(noErrorBox());
    }

    // the folder goes while it is still being opened: the tab ends on a folder that exists, the window stays, no error box left over
    void removedWhileLoading() {
        const QString base = make(u"a"_s);
        const QString big = base + u"/big"_s;
        QDir().mkpath(big);
        for(int i = 0; i < 3000; ++i) touch(big + u"/file-"_s + QString::number(i));
        auto w = open(base);
        QTRY_VERIFY(loaded(w));
        QVERIFY(w); w->chdir(fp(big));
        QVERIFY(removeFromOutside(big));   // the listing may be anywhere between "not started" and "done"
        QTRY_COMPARE_WITH_TIMEOUT(here(w), base, 10000);
        QTRY_VERIFY(loaded(w));
        QVERIFY(w && w->isVisible());
        QCOMPARE(tabsOf(w)->count(), 1);
    }

    // the other value of Preferences (\"go to the home folder\" on unmount) is about the UNMOUNT too: a removed folder goes to its ancestor, not home
    void theHomeChoiceOfUnmountDoesNotDecideARemoval() {
        auto& settings = static_cast<Application*>(qApp)->settings();
        const auto restore = qScopeGuard([&settings] { settings.setCloseOnUnmount(true); });
        settings.setCloseOnUnmount(false);
        const QString base = make(u"a"_s);
        const QString vanish = base + u"/vanish"_s;
        QDir().mkpath(vanish);
        auto w = open(vanish);
        QTRY_VERIFY(loaded(w));
        QVERIFY(removeFromOutside(vanish));
        QTRY_COMPARE_WITH_TIMEOUT(here(w), base, 8000);
        QTRY_VERIFY(loaded(w));
        verifyCoherent(w, base);
    }

    // an ancestor that does not answer a stat() (dead network mount) never freezes the window nor receives the tab: the next one above it does
    void aSilentAncestorIsSkippedWithinTheBudget() {
        const QString top = make(u"top"_s);
        const QString silent = top + u"/silent"_s;
        const QString vanish = silent + u"/vanish"_s;
        QDir().mkpath(vanish);
        auto w = open(vanish);
        QTRY_VERIFY(loaded(w));
        const QByteArray silentPath = QFile::encodeName(silent);
        StartupGuard::setStatHookForTesting([silentPath](const QByteArray& p) { if(p == silentPath) QThread::msleep(1500); });
        const auto reset = qScopeGuard([] { StartupGuard::setStatHookForTesting({}); });
        QElapsedTimer clock;
        clock.start();
        QVERIFY(removeFromOutside(vanish));
        QTRY_COMPARE_WITH_TIMEOUT(here(w), top, 8000);
        QVERIFY2(clock.elapsed() < 1400, qPrintable(u"waited for the silent ancestor: %1 ms"_s.arg(clock.elapsed())));
        QTRY_VERIFY(loaded(w));
        verifyCoherent(w, top);
        QThread::msleep(1200);   // let the detached stat worker finish before the hook (and the fixture) go away
    }

    // eject/unmount is another event with its own rule (docs/fidelity/eject-commandbar.md): with "close the tab" it still closes it
    void unmountKeepsItsOwnRule() {
        const QString base = make(u"a"_s);
        const QString dir = base + u"/vol"_s;
        QDir().mkpath(dir);
        auto w = open(base);
        w->addTab(fp(dir));
        QCOMPARE(tabsOf(w)->count(), 2);
        TabPage* page = w->currentPage();
        QTRY_VERIFY(page->folder() && page->folder()->isLoaded());
        QPointer<TabPage> p(page);
        auto folder = page->folder();
        Q_EMIT folder->unmount();
        QTRY_VERIFY(!p);                       // the "close the tab" option of Preferences still closes the tab of an unmounted volume
        QCOMPARE(tabsOf(w)->count(), 1);
        QVERIFY(w && w->isVisible());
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
    app.settings().load(u"folder-removed-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    FolderRemovedTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_folderremoved.moc"
