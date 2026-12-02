// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Ejetar" of the command bar (wave 35), the plumbing: which drive the bar acts on (Este Computador selection / the folder and its parents), what the
// system says about it (canEject / canDisconnect of a FAKE source: no volume of the machine is ever touched), the action (source->eject(id), once, not
// blocking) and a failure of the operation (the tab's own box). The rule of WHERE and WHEN the button shows is checked against the measured matrix by
// tst_commandbarmodel; here the real window is driven.
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "explorercomputerpage.h"
#include "explorerejecttarget.h"
#include "explorerneterrors.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QToolBar>
#include <QToolButton>
#include <QUrl>
#include <csignal>
#include <gio/gio.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;
namespace NE = PCManFM::ExplorerNetErrors;

namespace {
// The drives of the fixture; every source made by the factory (the page's and the window's) answers with this list and records the ejects in the SAME counters.
struct World {
    QList<ExplorerDriveEntry> list;
    QStringList ejected;
    bool failing = false;
    int sources = 0;
} world;

class FakeSource : public ExplorerComputerSource {
public:
    explicit FakeSource(QObject* parent) : ExplorerComputerSource(parent) { ++world.sources; }
    QList<ExplorerDriveEntry> entries() const override { return world.list; }
    void refresh() override { Q_EMIT changed(); }
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QString()); }
    void eject(const QString& id) override {
        world.ejected << id;   // never anything real: the fake only records
        if(!world.failing) return;
        NE::Input in;
        in.operation = NE::Operation::Eject;
        in.code = G_IO_ERROR_BUSY;
        for(const ExplorerDriveEntry& e : std::as_const(world.list)) if(e.id == id) in.name = e.name;
        Q_EMIT operationFailed(in, {});
    }
};

ExplorerDriveEntry drive(const QString& id, const QString& name, ExplorerDriveEntry::Kind kind, const QString& dir, bool canEject, bool canDisconnect = false, bool system = false) {
    ExplorerDriveEntry e;
    e.id = id; e.name = name; e.kind = kind; e.mounted = true; e.canEject = canEject; e.canDisconnect = canDisconnect; e.system = system;
    e.total = 1000000000; e.free = 500000000;
    e.uri = QString::fromLatin1(QUrl::fromLocalFile(dir).toEncoded());
    return e;
}
Fm::FilePath fp(const QString& dir) { return Fm::FilePath::fromLocalPath(dir.toUtf8().constData()); }
}  // namespace

class CommandBarEjectTest : public QObject {
    Q_OBJECT
    QTemporaryDir fx_{QDir::tempPath() + u"/ej-XXXXXX"_s};
    using WinPtr = std::unique_ptr<MainWindow>;
    QString dir(const char* name) const { return fx_.filePath(QString::fromLatin1(name)); }
    WinPtr open(const QString& path, int width = 1440) {
        WinPtr w(new MainWindow(path.contains(u":///"_s) ? Fm::FilePath::fromUri(path.toUtf8().constData()) : fp(path)));
        w->resize(width, 642); w->show();
        (void)QTest::qWaitForWindowExposed(w.get());
        QTest::qWait(500);
        return w;
    }
    static QToolButton* eject(MainWindow& w) { return w.findChild<QToolButton*>(u"explorerEject"_s); }
    static bool shown(MainWindow& w) { auto* b = eject(w); return b && b->isVisibleTo(&w); }
    static void navigate(MainWindow& w, const QString& path) { w.chdir(fp(path)); QTest::qWait(500); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fx_.isValid());
        for(const char* d : {"usb", "usb/sub", "cdrom", "internal", "internal/sub", "share", "plain", "sys", "sys/sub"}) QVERIFY(QDir().mkpath(dir(d)));
        explorerSetComputerSourceFactory([](QObject* parent) -> ExplorerComputerSource* { return new FakeSource(parent); });
        explorerSetEjectSourceFactory([](QObject* parent) -> ExplorerComputerSource* { return new FakeSource(parent); });
    }
    void init() {
        world = World();
        world.list = {
            drive(u"root"_s, u"Sistema de arquivos"_s, ExplorerDriveEntry::Fixed, dir("sys"), false, false, true),
            drive(u"vol:usb"_s, u"HD Externo"_s, ExplorerDriveEntry::Removable, dir("usb"), true),
            drive(u"vol:cd"_s, u"Unidade de CD"_s, ExplorerDriveEntry::Optical, dir("cdrom"), true),
            drive(u"vol:int"_s, u"Disco interno"_s, ExplorerDriveEntry::Fixed, dir("internal"), false),
            drive(u"mnt:share"_s, u"compartilhado"_s, ExplorerDriveEntry::Network, dir("share"), false, true),
        };
    }
    void cleanupTestCase() { explorerSetComputerSourceFactory({}); explorerSetEjectSourceFactory({}); }

    // ---- the pure resolver --------------------------------------------------------------------------------------------------------------------------------
    void theFolderResolvesToTheDeepestDriveRoot_data() {
        QTest::addColumn<QString>("folder");
        QTest::addColumn<QString>("id");        // "" = no drive
        QTest::addColumn<bool>("atRoot");
        QTest::addColumn<bool>("ejectable");
        QTest::addColumn<bool>("disconnectable");
        QTest::newRow("usb-root") << u"usb"_s << u"vol:usb"_s << true << true << false;
        QTest::newRow("usb-sub") << u"usb/sub"_s << u"vol:usb"_s << false << true << false;
        QTest::newRow("cd") << u"cdrom"_s << u"vol:cd"_s << true << true << false;
        QTest::newRow("network") << u"share"_s << u"mnt:share"_s << true << false << true;
        QTest::newRow("internal-fixed") << u"internal/sub"_s << QString() << false << false << false;   // a fixed disk is not removable media
        QTest::newRow("system") << u"sys/sub"_s << QString() << false << false << false;
        QTest::newRow("elsewhere") << u"plain"_s << QString() << false << false << false;
    }
    void theFolderResolvesToTheDeepestDriveRoot() {
        QFETCH(QString, folder); QFETCH(QString, id); QFETCH(bool, atRoot); QFETCH(bool, ejectable); QFETCH(bool, disconnectable);
        const auto t = ExplorerEjectTarget::ofFolder(world.list, fp(dir(folder.toUtf8().constData())));
        QCOMPARE(t.drives.size(), id.isEmpty() ? 0 : 1);
        if(!id.isEmpty()) QCOMPARE(t.drives.first().id, id);
        QCOMPARE(t.onMedia, !id.isEmpty());
        QCOMPARE(t.atRoot, atRoot);
        QCOMPARE(t.ejectable, ejectable);
        QCOMPARE(t.disconnectable, disconnectable);
    }
    void aNestedDriveWinsOverTheOneThatContainsIt() {
        world.list << drive(u"vol:nested"_s, u"Cartão"_s, ExplorerDriveEntry::Removable, dir("usb/sub"), true);
        QCOMPARE(ExplorerEjectTarget::ofFolder(world.list, fp(dir("usb/sub"))).drives.first().id, u"vol:nested"_s);
        QCOMPARE(ExplorerEjectTarget::ofFolder(world.list, fp(dir("usb"))).drives.first().id, u"vol:usb"_s);
    }
    void anUnmountedOrUnrootedEntryIsNeverATarget() {
        world.list[1].mounted = false;
        QVERIFY(!ExplorerEjectTarget::ofFolder(world.list, fp(dir("usb"))).onMedia);
        world.list[1].mounted = true; world.list[1].uri.clear();
        QVERIFY(!ExplorerEjectTarget::ofFolder(world.list, fp(dir("usb"))).onMedia);
        QVERIFY(!ExplorerEjectTarget::ofFolder(world.list, Fm::FilePath()).onMedia);
    }
    void theSelectionIsEjectableOnlyWhenEveryDriveIs() {
        QVERIFY(ExplorerEjectTarget::ofSelection({world.list[1]}).ejectable);
        QVERIFY(ExplorerEjectTarget::ofSelection({world.list[1], world.list[2]}).ejectable);
        QVERIFY(!ExplorerEjectTarget::ofSelection({world.list[1], world.list[3]}).ejectable);
        QVERIFY(!ExplorerEjectTarget::ofSelection({world.list[0]}).ejectable);
        QVERIFY(!ExplorerEjectTarget::ofSelection({}).ejectable);
        QVERIFY(ExplorerEjectTarget::ofSelection({world.list[4]}).disconnectable);
        QVERIFY(!ExplorerEjectTarget::ofSelection({world.list[4]}).ejectable);
        QVERIFY(!ExplorerEjectTarget::ofSelection({world.list[4], world.list[1]}).disconnectable);
    }

    void theVolumeRuleFollowsGioButAlsoTakesARemovableUsbDisk_data() {
        QTest::addColumn<bool>("canEject"); QTest::addColumn<bool>("removable"); QTest::addColumn<bool>("mounted"); QTest::addColumn<bool>("canUnmount"); QTest::addColumn<bool>("want");
        QTest::newRow("optical-or-card") << true << true << true << true << true;
        QTest::newRow("usb-hdd-without-poweroff (can_eject=0, is_removable=1)") << false << true << true << true << true;   // the user's external disk as GIO reports it
        QTest::newRow("internal-ssd") << false << false << true << true << false;
        QTest::newRow("removable-but-not-mounted") << false << true << false << false << false;
        QTest::newRow("removable-busy-mount-that-cannot-unmount") << false << true << true << false << false;
        QTest::newRow("eject-wins-even-unmounted") << true << false << false << false << true;
    }
    void theVolumeRuleFollowsGioButAlsoTakesARemovableUsbDisk() {
        QFETCH(bool, canEject); QFETCH(bool, removable); QFETCH(bool, mounted); QFETCH(bool, canUnmount); QFETCH(bool, want);
        QCOMPARE(explorerVolumeEjectable(canEject, removable, mounted, canUnmount), want);
    }

    // ---- the real window ----------------------------------------------------------------------------------------------------------------------------------
    void insideAnEjectableDriveTheBarHasEjetarAndOnlyThere() {
        auto w = open(dir("plain"));
        QVERIFY(eject(*w));
        QVERIFY(!shown(*w));
        navigate(*w, dir("usb"));
        QVERIFY(shown(*w));
        QVERIFY(eject(*w)->isEnabled());
        QCOMPARE(eject(*w)->text(), u"Ejetar"_s);
        navigate(*w, dir("usb/sub"));
        QVERIFY(shown(*w));
        navigate(*w, dir("internal"));
        QVERIFY(!shown(*w));
        navigate(*w, dir("sys/sub"));
        QVERIFY(!shown(*w));
        navigate(*w, dir("cdrom"));
        QVERIFY(shown(*w));
    }
    void theButtonEjectsTheDriveOnceThroughTheSourceAndDoesNotBlock() {
        auto w = open(dir("usb"));
        QVERIFY(shown(*w));
        QElapsedTimer t; t.start();
        eject(*w)->click();
        QVERIFY2(t.elapsed() < 400, "the click returns at once: the operation is asynchronous");
        QCOMPARE(world.ejected, QStringList{u"vol:usb"_s});
    }
    void aDriveThatCannotBeEjectedGivesNoButton() {
        world.list[1].canEject = false;
        auto w = open(dir("usb"));
        QVERIFY(!shown(*w));
        eject(*w)->click();   // hidden, but a stray click (a shortcut) must not eject anything either
        QVERIFY(world.ejected.isEmpty());
    }
    void thisComputerEjectsTheSelectedDrivesOnly() {
        auto w = open(u"computer:///"_s);
        auto* page = w->currentPage()->computerPage();
        QVERIFY(page);
        QVERIFY(!shown(*w));                                   // nothing selected
        page->setCurrentId(u"vol:usb"_s);
        QTest::qWait(150);
        QVERIFY(shown(*w));
        page->setCurrentId(u"vol:int"_s);                       // a fixed disk
        QTest::qWait(150);
        QVERIFY(!shown(*w));
        page->setCurrentId(u"root"_s);
        QTest::qWait(150);
        QVERIFY(!shown(*w));
        page->setCurrentId(u"vol:usb"_s);
        QTest::qWait(150);
        QVERIFY(shown(*w));
        eject(*w)->click();
        QCOMPARE(world.ejected, QStringList{u"vol:usb"_s});
    }
    void aFailedEjectIsShownByTheTabAndNeverCrashes() {
        world.failing = true;
        auto w = open(dir("usb"));
        QVERIFY(shown(*w));
        auto* presenter = w->currentPage()->errorPresenter();
        const int before = presenter->shown();
        eject(*w)->click();
        QCOMPARE(presenter->shown(), before + 1);
        QVERIFY(presenter->box());
        presenter->closeBox();
        QCOMPARE(world.ejected.size(), 1);
    }
    void theSourceOfTheWindowIsMadeOnlyForAFolderAndOnlyOnce() {
        const int before = world.sources;
        auto w = open(u"home:///"_s);
        QCOMPARE(world.sources, before);      // Início: no drive source
        navigate(*w, dir("plain"));
        QCOMPARE(world.sources, before + 1);
        navigate(*w, dir("usb"));
        navigate(*w, dir("plain"));
        QCOMPARE(world.sources, before + 1);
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
    std::signal(SIGTERM, SIG_DFL);
    app.settings().load(u"commandbar-eject-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    CommandBarEjectTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_commandbareject.moc"
