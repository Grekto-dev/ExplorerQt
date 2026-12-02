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
QPalette paletteFor(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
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
        QFile a(dir("usb") + u"/a.txt"_s); QVERIFY(a.open(QIODevice::WriteOnly)); a.write("x"); a.close();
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
    static void selectNames(MainWindow& w, const QStringList& names) {
        auto* view = w.currentPage()->folderView()->childView();
        view->selectionModel()->clearSelection();
        for(const QString& n : names) {
            for(int i = 0; i < view->model()->rowCount(); ++i) {
                const QModelIndex idx = view->model()->index(i, 0);
                if(idx.data().toString() == n) view->selectionModel()->select(idx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
            }
        }
        QTest::qWait(450);   // FolderView announces the selection after a short timer
    }
    void insideAnEjectableDriveTheBarHasEjetarOnlyAtTheRootWithNothingSelected() {
        auto w = open(dir("plain"));
        QVERIFY(eject(*w));
        QVERIFY(!shown(*w));
        navigate(*w, dir("usb"));
        QVERIFY(shown(*w));
        QVERIFY(eject(*w)->isEnabled());
        QCOMPARE(eject(*w)->text(), u"Ejetar"_s);
        QCOMPARE(eject(*w)->toolTip(), u"Ejetar ou remover a unidade ou dispositivo selecionado."_s);
        selectNames(*w, {u"a.txt"_s});
        QVERIFY(!shown(*w));                                   // VM: one item selected in the root, no Ejetar
        selectNames(*w, {u"sub"_s});
        QVERIFY(!shown(*w));
        selectNames(*w, {});
        QVERIFY(shown(*w));
        navigate(*w, dir("usb/sub"));
        QVERIFY(!shown(*w));                                   // a sub-folder of the drive: no Ejetar
        navigate(*w, dir("internal"));
        QVERIFY(!shown(*w));                                   // a fixed disk
        navigate(*w, dir("sys"));
        QVERIFY(!shown(*w));
        navigate(*w, dir("share"));
        QVERIFY(!shown(*w));                                   // a network share: Windows has no Ejetar there either
        navigate(*w, dir("cdrom"));
        QVERIFY(shown(*w));
    }
    void theButtonSitsBetweenVisualizarAndMoreWithTheTwoDividers() {
        auto w = open(dir("usb"));
        QVERIFY(shown(*w));
        auto* view = w->findChild<QToolButton*>(u"explorerView"_s);
        auto* more = w->findChild<QToolButton*>(u"explorerMore"_s);
        auto* bar = w->findChild<QToolBar*>(u"explorerCommands"_s);
        const int viewRight = view->mapTo(bar, QPoint()).x() + view->width();
        const int ejectLeft = eject(*w)->mapTo(bar, QPoint()).x(), ejectRight = ejectLeft + eject(*w)->width();
        const int moreLeft = more->mapTo(bar, QPoint()).x();
        QVERIFY(ejectLeft > viewRight && ejectRight < moreLeft);
        // a divider in between, as at the other two (Novo | ... | Classificar): the gap across the divider is the one the bar already has after Excluir
        auto* sort = w->findChild<QToolButton*>(u"explorerSort"_s);
        auto* del = w->findChild<QToolButton*>(u"explorerDelete"_s);
        const int dividerGap = sort->mapTo(bar, QPoint()).x() - (del->mapTo(bar, QPoint()).x() + del->width());
        QCOMPARE(ejectLeft - viewRight, dividerGap);
        QCOMPARE(moreLeft - ejectRight, dividerGap);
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
    void thisComputerEjectsExactlyOneSelectedEjectableDrive() {
        auto w = open(u"computer:///"_s);
        auto* page = w->currentPage()->computerPage();
        QVERIFY(page);
        const auto settle = [] { QTest::qWait(150); };
        QVERIFY(!shown(*w));                                   // nothing selected
        page->setCurrentId(u"vol:usb"_s); settle();
        QVERIFY(shown(*w));
        page->setCurrentId(u"vol:cd"_s); settle();
        QVERIFY(shown(*w));
        page->setCurrentId(u"vol:int"_s); settle();             // a fixed disk
        QVERIFY(!shown(*w));
        page->setCurrentId(u"root"_s); settle();                // the system volume
        QVERIFY(!shown(*w));
        page->setCurrentId(u"mnt:share"_s); settle();           // a network drive
        QVERIFY(!shown(*w));
        page->selectAll(); settle();                            // several drives, some ejectable
        QVERIFY(!shown(*w));
        page->clearSelection(); settle();
        QVERIFY(!shown(*w));
        page->setCurrentId(u"vol:usb"_s); settle();
        QVERIFY(shown(*w));
        eject(*w)->click();
        QCOMPARE(world.ejected, QStringList{u"vol:usb"_s});
    }
    void theMoreMenuGetsDimmedOtimizarAndFormatarForAUsbDiskOnly() {
        const auto texts = [](MainWindow& w) {
            QStringList out;
            auto* menu = w.findChild<QToolButton*>(u"explorerMore"_s)->menu();
            menu->aboutToShow();
            for(auto* a : menu->actions()) if(a->isVisible() && !a->isSeparator()) out << a->text() + (a->isEnabled() ? QString() : u"(off)"_s);
            return out;
        };
        auto w = open(dir("usb"));
        const QStringList usb = texts(*w);
        QVERIFY2(usb.contains(u"Otimizar(off)"_s) && usb.contains(u"Formatar(off)"_s), qPrintable(usb.join(u"|"_s)));
        QVERIFY(!usb.contains(u"Ejetar"_s));                    // 1440 px: Ejetar is on the bar
        navigate(*w, dir("cdrom"));                              // an optical drive: Ejetar yes, Otimizar / Formatar no
        QVERIFY(shown(*w));
        QVERIFY(!texts(*w).contains(u"Otimizar(off)"_s));
        navigate(*w, dir("usb/sub"));
        QVERIFY(!texts(*w).contains(u"Otimizar(off)"_s));
    }
    void aNarrowWindowMovesEjetarToTheTopOfTheMoreMenu() {
        auto w = open(dir("usb"), 860);
        QVERIFY(!shown(*w));                                   // below ~910 px the button leaves the bar first
        auto* menu = w->findChild<QToolButton*>(u"explorerMore"_s)->menu();
        menu->aboutToShow();
        QStringList texts;
        for(auto* a : menu->actions()) if(a->isVisible() && !a->isSeparator()) texts << a->text();
        QCOMPARE(texts.value(0), u"Ejetar"_s);
        QVERIFY(menu->actions().value(0)->isEnabled());
        w->resize(1440, 642); QTest::qWait(250);
        QVERIFY(shown(*w));
        menu->aboutToShow();
        texts.clear();
        for(auto* a : menu->actions()) if(a->isVisible() && !a->isSeparator()) texts << a->text();
        QVERIFY(!texts.contains(u"Ejetar"_s));
    }
    void afterASuccessfulEjectTheTabInsideTheDriveGoesToEsteComputador() {
        auto w = open(dir("usb"));
        QVERIFY(shown(*w));
        // the fake source ends the ejection like GIO does: the drive's root goes with the signal
        auto* source = w->findChild<ExplorerComputerSource*>();
        QVERIFY(source);
        Q_EMIT source->ejected(world.list[1].uri);
        QTRY_VERIFY(w->currentPage()->isComputerPage());
        navigate(*w, dir("plain"));
        Q_EMIT source->ejected(world.list[1].uri);               // another drive's tab is left alone
        QTest::qWait(200);
        QVERIFY(!w->currentPage()->isComputerPage());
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
    // EJECT_SHOTS=<dir>: captures of the bar (light/dark) with a FAKE removable drive: selected in Este Computador, and inside its root; the Windows ones are in
    // .state/p8/w33-ref/full/cb-*-pc-usb.png and cb-*-usb-root-none.png
    void capturesOfTheBar() {
        const QString dirOut = qEnvironmentVariable("EJECT_SHOTS");
        if(dirOut.isEmpty()) QSKIP("EJECT_SHOTS not set");
        QDir().mkpath(dirOut);
        for(bool dark : {false, true}) {
            QApplication::setPalette(paletteFor(dark));
            const QString tag = dark ? u"dark"_s : u"light"_s;
            {
                auto w = open(u"computer:///"_s, 1440);
                w->currentPage()->computerPage()->setCurrentId(u"vol:usb"_s);
                QTest::qWait(300);
                w->grab().save(dirOut + u"/eject-pc-usb-"_s + tag + u"-full.png"_s);
                w->findChild<QToolBar*>(u"explorerCommands"_s)->grab().save(dirOut + u"/eject-pc-usb-"_s + tag + u".png"_s);
            }
            {
                auto w = open(dir("usb"), 1440);
                w->grab().save(dirOut + u"/eject-usb-root-"_s + tag + u"-full.png"_s);
                w->findChild<QToolBar*>(u"explorerCommands"_s)->grab().save(dirOut + u"/eject-usb-root-"_s + tag + u".png"_s);
                w->resize(860, 642); QTest::qWait(300);
                auto* menu = w->findChild<QToolButton*>(u"explorerMore"_s)->menu();
                menu->aboutToShow();
                menu->adjustSize(); menu->grab().save(dirOut + u"/eject-more-narrow-"_s + tag + u".png"_s);
            }
        }
        QApplication::setPalette(paletteFor(false));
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
