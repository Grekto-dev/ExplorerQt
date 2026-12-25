// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Libraries pointing into a mount that never answers (docs/fidelity/libraries.md, startup-blocking.md): nothing the user does next to a
// library (start at This PC, Home, the address bar, the pane, its menus, Send to, Up, Preferences, a disk shortcut) may wait on it.
// The mount is real: a FUSE file system without a server (tests/startup/hung_fuse_ns.py) in a user namespace; any stat() on it blocks for
// ever. The parent runs this same program inside it and names the step the child never finished. Skipped without user namespaces.
//   direct  the library is a folder of the dead mount (at start-up the mount table is not read yet: it does not look remote)
//   link    the library is a link in HOME into the dead mount (it never looks remote)
#include "application.h"
#include "explorercontextmenu.h"
#include "explorercomputerpage.h"
#include "explorerfiledialog.h"
#include "explorerhomepage.h"
#include "explorernavmenu.h"
#include "explorerlibraries.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "tabpage.h"

#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/folderconfig.h>

#include <QContextMenuEvent>
#include <QDialog>
#include <QDropEvent>
#include <QMimeData>
#include <QMenu>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QtTest>

#include <csignal>
#include <cstdio>
#include <gio/gio.h>
#include <memory>
#include <sys/stat.h>
#include <unistd.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {

void step(const char* name) {
    std::printf("STEP %s\n", name);
    std::fflush(stdout);
}

void put(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if(f.open(QIODevice::WriteOnly)) f.write(data);
}

Fm::FileInfoList infoOf(const QString& path) {
    Fm::FileInfoList out;
    const auto p = Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData());
    if(GFileInfo* gi = g_file_query_info(p.gfile().get(), "standard::*,unix::*,access::*,time::*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr)) {
        out.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, p, p.parent()));
    }
    return out;
}

// closes whatever popup is up, after it had the time to do its work
void closePopupsSoon(int ms = 250) {
    QTimer::singleShot(ms, qApp, [] {
        while(QWidget* popup = QApplication::activePopupWidget()) popup->close();
    });
}

// This PC with one disk (the host's volumes are never read)
class OneDisk : public ExplorerComputerSource {
public:
    using ExplorerComputerSource::ExplorerComputerSource;
    QList<ExplorerDriveEntry> entries() const override {
        ExplorerDriveEntry e;
        e.id = e.name = u"Disco"_s;
        e.mounted = true;
        e.uri = u"file:///"_s;
        e.total = 1LL << 30;
        e.free = 1LL << 29;
        return {e};
    }
    void refresh() override { Q_EMIT changed(); }
    void open(const QString&, std::function<void(const QString&, const QString&)> done) override { done(QString(), QString()); }
    void eject(const QString&) override {}
};

int runChild(int argc, char** argv) {
    const QString dead = QString::fromLocal8Bit(argv[2]) + u"/lib"_s;
    const bool viaLink = qstrcmp(argv[3], "link") == 0;
    const QString home = qEnvironmentVariable("HOME");
    QDir().mkpath(home + u"/Downloads"_s);
    QDir().mkpath(home + u"/Documents"_s);
    QDir().mkpath(home + u"/Desktop"_s);
    put(home + u"/work/a.txt"_s, "a");
    QString base = dead;
    if(viaLink) {
        base = home + u"/morto"_s;
        if(::symlink(QFile::encodeName(dead).constData(), QFile::encodeName(base).constData()) != 0) return 3;
    }

    explorerSetComputerSourceFactory([](QObject* parent) { return new OneDisk(parent); });
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("libhung"));
    Fm::FolderConfig::init((home + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    // the six libraries chosen by the user, each a folder of the dead mount
    QByteArray json = "{\"version\":1,\"libraries\":{";
    for(int i = 0; i < ExplorerLibraries::kCount; ++i) {
        const char* key = ExplorerLibraries::key(ExplorerLibraries::Id(i));
        json += (i ? ",\"" : "\"") + QByteArray(key) + "\":{\"path\":\"" + QFile::encodeName(base) + "/" + key + "\"}";
    }
    json += "}}";
    const QString profile = Settings::profileDir(app.settings().profileName());
    put(profile + u"/libraries.json"_s, json);
    step("load the libraries");
    ExplorerLibraries::setDirectoryForTests(profile);

    step("window at This PC");
    auto* w = new MainWindow(Fm::FilePath::fromUri("computer:///"));
    w->resize(1100, 760);
    w->show();
    QTest::qWait(1500);   // the mount table is read in the background: the second half of the steps runs with it known

    step("virtual places and back");
    w->chdir(Fm::FilePath::fromUri("network:///"));
    QTest::qWait(300);
    w->chdir(Fm::FilePath::fromUri("computer:///"));
    QTest::qWait(600);

    step("Home page");
    w->chdir(Fm::FilePath::fromUri("home:///"));
    QTest::qWait(1500);

    step("Home page: Properties of a library tile");
    if(auto* page = w->findChild<ExplorerHomePage*>(); page && page->showProperties) {
        page->showProperties({QUrl::fromLocalFile(base + u"/documents"_s).toString()});
        QTest::qWait(900);
        for(QWidget* top : QApplication::topLevelWidgets())
            if(qobject_cast<QDialog*>(top) && top->isVisible()) top->close();
    }
    else return 11;

    step("places of the leading chevron");
    bool lead = false;
    for(QToolButton* b : w->findChildren<QToolButton*>()) {
        if(!b->property("explorerLead").toBool() || !b->isVisible()) continue;
        closePopupsSoon(400);
        QTest::mouseClick(b, Qt::LeftButton);
        QTest::qWait(600);
        lead = true;
        break;
    }
    if(!lead) return 9;
    w->chdir(Fm::FilePath::fromLocalPath(QFile::encodeName(home + u"/work"_s).constData()));
    QTest::qWait(600);

    step("context menu of each library on the pane");
    auto* nav = w->findChild<QTreeView*>(u"explorerNavTree"_s);
    if(!nav) return 4;
    int menus = 0;
    for(int i = 0; i < ExplorerLibraries::kCount; ++i) {
        const QString name = ExplorerLibraries::name(ExplorerLibraries::Id(i));
        for(int r = 0; r < nav->model()->rowCount(); ++r) {
            const QModelIndex index = nav->model()->index(r, 0);
            if(index.data().toString() != name) continue;
            QRect rect = nav->visualRect(index);
            rect.setTop(rect.bottom() + 1 - 32);
            closePopupsSoon();
            QContextMenuEvent ev(QContextMenuEvent::Mouse, rect.center(), nav->viewport()->mapToGlobal(rect.center()));
            QApplication::sendEvent(nav->viewport(), &ev);
            QTest::qWait(400);
            ++menus;
        }
    }
    std::printf("MENUS %d\n", menus);

    // the actions of a library's menu that look at the folder
    app.settings().setTerminal(u"/bin/true"_s);
    app.settings().setClassicContextMenu(true);   // Send to is a row of the classic menu of the pane
    using Cmd = ExplorerNavMenu::Cmd;
    const QPair<const char*, Cmd> actions_[] = {{"menu of a library: Open in Terminal", Cmd::Terminal},
                                                {"menu of a library: Properties", Cmd::Properties},
                                                {"menu of a library: New folder", Cmd::NewFolder},
                                                {"menu of a library: Send to > Compressed folder", Cmd::SendTo}};
    int triggered = 0;
    for(const auto& wanted : actions_) {
        step(wanted.first);
        for(int r = 0; r < nav->model()->rowCount(); ++r) {
            const QModelIndex index = nav->model()->index(r, 0);
            if(index.data().toString() != ExplorerLibraries::name(ExplorerLibraries::Documents)) continue;
            QRect rect = nav->visualRect(index);
            rect.setTop(rect.bottom() + 1 - 32);
            QContextMenuEvent ev(QContextMenuEvent::Mouse, rect.center(), nav->viewport()->mapToGlobal(rect.center()));
            QApplication::sendEvent(nav->viewport(), &ev);
            QTest::qWait(200);
            auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!menu) return 10;
            QList<QAction*> all = menu->actions();
            for(int i = 0; i < all.size(); ++i) {
                QAction* a = all.at(i);
                const bool is = a->property("explorerNavCmd").toInt() == int(wanted.second) && a->property("explorerNavCmd").isValid();
                if(a->menu() && wanted.second == Cmd::NewFolder) { all << a->menu()->actions(); continue; }
                if(!is) continue;
                if(wanted.second == Cmd::SendTo) {
                    if(auto* zip = a->menu()->findChild<QAction*>(u"explorerSendToCompress"_s)) { zip->trigger(); ++triggered; }
                }
                else { a->trigger(); ++triggered; }
                break;
            }
            menu->close();
            QTest::qWait(900);
            for(QWidget* top : QApplication::topLevelWidgets())
                if(qobject_cast<QDialog*>(top) && top->isVisible()) top->close();
        }
    }
    std::printf("ACTIONS %d\n", triggered);

    step("drop a file on a library of the pane");
    for(int r = 0; r < nav->model()->rowCount(); ++r) {
        const QModelIndex index = nav->model()->index(r, 0);
        if(index.data().toString() != ExplorerLibraries::name(ExplorerLibraries::Pictures)) continue;
        QRect rect = nav->visualRect(index);
        rect.setTop(rect.bottom() + 1 - 32);
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(home + u"/work/a.txt"_s)});
        const Qt::DropActions allowed = Qt::CopyAction;
        QDragEnterEvent enter(rect.center(), allowed, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(nav->viewport(), &enter);
        QDragMoveEvent move(rect.center(), allowed, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(nav->viewport(), &move);
        closePopupsSoon(600);
        QDropEvent drop(rect.center(), allowed, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(nav->viewport(), &drop);
        QTest::qWait(1500);
    }

    step("Send to submenu");
    ExplorerContextMenu::hasSendToTargets();
    const auto files = infoOf(home + u"/work/a.txt"_s);
    if(files.empty()) return 5;
    QMenu parent(w);
    QMenu* send = ExplorerContextMenu::buildSendToMenu(&parent, files);
    if(!send) return 6;

    step("Send to > Desktop (shortcut)");
    QList<QAction*> actions = send->actions();
    if(actions.size() < 2) return 7;
    actions.at(0)->trigger();
    QTest::qWait(500);

    step("Send to > Documents (copy)");
    actions.at(1)->trigger();
    QTest::qWait(1500);

    step("click Desktop on the pane");
    for(int r = 0; r < nav->model()->rowCount(); ++r) {
        const QModelIndex index = nav->model()->index(r, 0);
        if(index.data().toString() != ExplorerLibraries::name(ExplorerLibraries::Desktop)) continue;
        QRect rect = nav->visualRect(index);
        rect.setTop(rect.bottom() + 1 - 32);
        QTest::mouseClick(nav->viewport(), Qt::LeftButton, {}, rect.center());
    }
    QTest::qWait(3500);   // the click was not waited for; a moment later the window says the folder does not answer
    if(!w->findChild<QDialog*>(u"explorerNotAnswering"_s)) return 14;
    for(QDialog* box : w->findChildren<QDialog*>(u"explorerNotAnswering"_s)) box->close();

    step("Up from This PC");
    w->chdir(Fm::FilePath::fromUri("computer:///"));
    QTest::qWait(400);
    w->currentPage()->up();
    QTest::qWait(1000);

    step("Preferences > Libraries: choose a folder, then OK");
    w->chdir(Fm::FilePath::fromUri("computer:///"));
    auto* dialog = new PreferencesDialog(u"libraries"_s);
    dialog->show();
    QTest::qWait(400);
    auto* list = dialog->findChild<QTreeWidget*>(u"librariesList"_s);
    auto* browse = dialog->findChild<QPushButton*>(u"libraryBrowse"_s);
    if(!list || !browse) return 8;
    ExplorerFileDialog::setScriptForTesting([](ExplorerFileDialog& d) { d.reject(); });
    for(int r = 0; r < list->topLevelItemCount(); ++r) {
        list->setCurrentItem(list->topLevelItem(r));
        browse->click();
        QTest::qWait(100);
    }
    ExplorerFileDialog::setScriptForTesting({});
    dialog->accept();
    QTest::qWait(500);

    step("a second window at Home");
    auto* second = new MainWindow(Fm::FilePath::fromUri("home:///"));
    second->show();
    QTest::qWait(1500);

    step("disk shortcut on the Desktop");
    {
        w->chdir(Fm::FilePath::fromUri("computer:///"));
        QTest::qWait(600);
        auto* page = w->findChild<ExplorerComputerPage*>();
        if(!page || page->visibleIds().isEmpty()) return 12;
        std::unique_ptr<QMenu> menu(page->buildContextMenu(page->visibleIds().first(), true));
        auto* shortcut = menu->findChild<QAction*>(u"explorerComputerShortcut"_s);
        if(!shortcut) return 13;
        shortcut->trigger();
        QTest::qWait(900);
    }

    step("DONE");
    std::fflush(stdout);
    ::_exit(0);   // the workers stuck on the mount die with the process
}

}  // namespace

class LibrariesHungTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void nothingWaitsOnADeadLibrary_data() {
        QTest::addColumn<QString>("variant");
        QTest::newRow("folder of the dead mount") << u"direct"_s;
        QTest::newRow("link into the dead mount") << u"link"_s;
    }
    void nothingWaitsOnADeadLibrary() {
        QFETCH(QString, variant);
        QProcess probe;
        probe.start(u"unshare"_s, {u"-Urm"_s, u"true"_s});
        if(!probe.waitForFinished(5000) || probe.exitCode() != 0 || !QFile::exists(u"/dev/fuse"_s)) QSKIP("no user namespaces or no /dev/fuse");
        QTemporaryDir root{QDir::tempPath() + u"/lh-XXXXXX"_s};
        QVERIFY(root.isValid());
        const QString home = root.path() + u"/h"_s, mnt = root.path() + u"/mnt"_s;
        QVERIFY(QDir().mkpath(home) && QDir().mkpath(mnt));
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(u"HOME"_s, home);
        env.insert(u"XDG_CONFIG_HOME"_s, home + u"/.config"_s);
        env.insert(u"XDG_CACHE_HOME"_s, home + u"/.cache"_s);
        env.insert(u"XDG_DATA_HOME"_s, home + u"/.local/share"_s);
        env.insert(u"XDG_STATE_HOME"_s, home + u"/.local/state"_s);
        env.insert(u"GIO_USE_VOLUME_MONITOR"_s, u"unix"_s);
        env.insert(u"LC_ALL"_s, u"C.UTF-8"_s);
        env.insert(u"EXPLORERQT_LANG"_s, u"system"_s);
        env.remove(u"LANGUAGE"_s);
        QProcess child;
        child.setProcessEnvironment(env);
        child.setProcessChannelMode(QProcess::MergedChannels);
        child.setChildProcessModifier([] { ::setpgid(0, 0); });   // so that the whole tree can be ended by number
        child.start(u"unshare"_s, {u"-Urm"_s, u"python3"_s, QStringLiteral(HUNG_FUSE_SCRIPT), mnt, u"dbus-run-session"_s, u"--"_s,
                                   QCoreApplication::applicationFilePath(), u"--child"_s, mnt, variant});
        QVERIFY(child.waitForStarted());
        QByteArray out;
        QElapsedTimer clock;
        clock.start();
        while(clock.elapsed() < 90000 && !out.contains("STEP DONE\n") && child.state() != QProcess::NotRunning) {
            child.waitForReadyRead(200);
            out += child.readAll();
        }
        const bool done = out.contains("STEP DONE\n");
        ::kill(-pid_t(child.processId()), SIGKILL);
        child.waitForFinished(5000);
        out += child.readAll();
        QByteArray last = "(none)";
        int menus = -1, actions = -1;
        for(const QByteArray& line : out.split('\n')) {
            if(line.startsWith("STEP ")) last = line.mid(5);
            if(line.startsWith("MENUS ")) menus = line.mid(6).toInt();
            if(line.startsWith("ACTIONS ")) actions = line.mid(8).toInt();
        }
        if(!done) qWarning().noquote() << QString::fromUtf8(out.right(3000));
        QVERIFY2(done, QByteArray("the GUI thread is stuck on a library of a dead mount, at the step: " + last).constData());
        QVERIFY2(menus >= 5, "the libraries have no rows on the pane: nothing was tried on them");
        QCOMPARE(actions, 4);
    }
};

int main(int argc, char** argv) {
    if(argc > 3 && qstrcmp(argv[1], "--child") == 0) return runChild(argc, argv);
    QCoreApplication app(argc, argv);
    LibrariesHungTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_libhung.moc"
