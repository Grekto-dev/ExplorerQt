// SPDX-License-Identifier: GPL-2.0-or-later
// "Show in folder" (docs/fidelity/show-items.md): org.freedesktop.FileManager1 on a PRIVATE session bus (the CTest entry runs under its own
// dbus-run-session) and the command-line path the Cinnamon desktop process uses (it starts the default application for folders with the
// FILE as argument). Private HOME/XDG tree built by main() before the first GLib call; the "viewer" that would open a file is a script that
// writes a marker: it must never run. No test hook is used.
#include "application.h"
#include "explorerfilemanager1.h"
#include "mainwindow.h"
#include "tabpage.h"

#include <libfm-qt6/core/folderconfig.h>

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusReply>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QtTest>

#include <sys/stat.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {

QString g_root;
QString P(const QString& rel) { return g_root + u'/' + rel; }

void writeFile(const QString& path, const QByteArray& bytes, bool exec = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(path));
    f.write(bytes);
    f.close();
    if(exec) ::chmod(QFile::encodeName(path).constData(), 0755);
}

QString uri(const QString& localPath) { return QUrl::fromLocalFile(localPath).toString(QUrl::FullyEncoded); }

QList<MainWindow*> mainWindows() {
    QList<MainWindow*> out;
    const auto tops = QApplication::topLevelWidgets();
    for(QWidget* w : tops) {
        if(auto* m = qobject_cast<MainWindow*>(w)) out << m;
    }
    return out;
}

void closeAllWindows() {
    const auto tops = QApplication::topLevelWidgets();
    for(QWidget* w : tops) {
        if(qobject_cast<MainWindow*>(w)) { w->close(); w->deleteLater(); }
    }
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QTest::qWait(50);
}

TabPage* pageFor(const QString& folder, MainWindow** owner = nullptr) {
    for(MainWindow* w : mainWindows()) {
        const auto pages = w->findChildren<TabPage*>();
        for(TabPage* p : pages) {
            if(p->path() && QString::fromUtf8(p->path().localPath().get()) == folder) {
                if(owner) *owner = w;
                return p;
            }
        }
    }
    return nullptr;
}

QStringList selectedNames(TabPage* page) {
    QStringList names;
    if(!page) return names;
    for(const auto& p : page->selectedFilePaths()) names << QString::fromUtf8(p.baseName().get());
    names.sort();
    return names;
}

QString nameOwner(const QDBusConnection& bus, const QString& name) {
    const QDBusReply<QString> r = bus.interface()->serviceOwner(name);
    return r.isValid() ? r.value() : QString();
}

}  // namespace

class ShowItemsTest : public QObject {
    Q_OBJECT

    Application* app() { return static_cast<Application*>(qApp); }
    QString dl() { return P(u"h/Downloads"_s); }
    QString other() { return P(u"h/Downloads/Outra pasta"_s); }
    QString marker() { return P(u"viewer-ran"_s); }

    void assertViewerNeverRan() {
        QTest::qWait(400);   // a launch is asynchronous (GIO spawns the program): give it the time to show up
        QVERIFY2(!QFile::exists(marker()), qPrintable(u"the file was OPENED instead of shown in its folder: "_s +
                                                     [this] { QFile f(marker()); f.open(QIODevice::ReadOnly); return QString::fromUtf8(f.readAll()); }()));
    }

private Q_SLOTS:
    void initTestCase() {
        QCOMPARE(QString::fromUtf8(g_get_user_config_dir()), P(u"h/.config"_s));   // never the real configuration
        QVERIFY2(QDBusConnection::sessionBus().isConnected(), "the entry must run under its own dbus-run-session");
        QVERIFY(app()->fileManager1());
        writeFile(dl() + u"/a b.exe"_s, "MZ fake program\n");
        writeFile(dl() + u"/a b.txt"_s, "text\n");
        writeFile(dl() + u"/Relatório final.txt"_s, "text\n");
        writeFile(other() + u"/x y.txt"_s, "text\n");
        for(int i = 0; i < 120; ++i) writeFile(dl() + u"/filler-%1.txt"_s.arg(i, 3, 10, QLatin1Char('0')), "f\n");
    }
    void init() { QFile::remove(marker()); closeAllWindows(); }
    void cleanup() {
        if(auto* fm = app()->fileManager1()) fm->release();
        for(QWidget* w : QApplication::topLevelWidgets())
            if(auto* d = qobject_cast<QDialog*>(w); d && d->isVisible()) d->reject();
        closeAllWindows();
        QVERIFY2(!QFile::exists(marker()), "a file was opened by the test");
    }

    // The owner's report: the desktop process starts `explorerqt file:///.../a%20b.exe`; the program used to be opened.
    void aFileArgumentIsShownSelectedInItsFolderAndNeverOpened_data() {
        QTest::addColumn<QString>("argument");
        QTest::addColumn<QString>("name");
        QTest::newRow("uri with %20 (.exe)") << u"@uri:a b.exe"_s << u"a b.exe"_s;
        QTest::newRow("uri with %20 (.txt)") << u"@uri:a b.txt"_s << u"a b.txt"_s;
        QTest::newRow("uri with an accent") << u"@uri:Relatório final.txt"_s << u"Relatório final.txt"_s;
        QTest::newRow("absolute path") << u"@path:a b.txt"_s << u"a b.txt"_s;
    }
    void aFileArgumentIsShownSelectedInItsFolderAndNeverOpened() {
        QFETCH(QString, argument);
        QFETCH(QString, name);
        const QString local = dl() + u'/' + argument.section(u':', 1);
        const QString arg = argument.startsWith(u"@uri:"_s) ? uri(local) : local;
        if(argument.startsWith(u"@uri:"_s)) QVERIFY2(arg.contains(u"%20"_s), qPrintable(arg));
        app()->launchFiles(P(u"h"_s), {arg}, false, false);
        QTRY_VERIFY_WITH_TIMEOUT(selectedNames(pageFor(dl())) == QStringList{name}, 10000);
        QVERIFY2(!pageFor(local), "the file itself was opened as a location");
        assertViewerNeverRan();
    }

    // A folder argument keeps opening the folder itself (not its parent).
    void aFolderArgumentStillOpensTheFolder() {
        app()->launchFiles(P(u"h"_s), {uri(other())}, false, false);
        QTRY_VERIFY_WITH_TIMEOUT(pageFor(other()) != nullptr, 10000);
        QVERIFY(selectedNames(pageFor(other())).isEmpty());
    }

    // Clean-system test of 0.3.5: `explorerqt '/root/D/nao existe.exe'` (or its file:// URI) ended in "no such file or directory" and opened
    // nothing. A missing FILE whose folder exists opens that folder without a selection, as ShowItems does with a missing item; nothing runs.
    void aMissingFileArgumentOpensItsFolderWithoutSelection_data() {
        QTest::addColumn<QString>("argument");
        QTest::newRow("uri with %20 (.exe)") << u"@uri:nao existe.exe"_s;
        QTest::newRow("uri without an extension") << u"@uri:sumiu"_s;
        QTest::newRow("absolute path (.exe)") << u"@path:nao existe.exe"_s;
    }
    void aMissingFileArgumentOpensItsFolderWithoutSelection() {
        QFETCH(QString, argument);
        const QString local = dl() + u'/' + argument.section(u':', 1);
        QVERIFY(!QFileInfo::exists(local));
        const QString arg = argument.startsWith(u"@uri:"_s) ? uri(local) : local;
        QTimer::singleShot(6000, qApp, [] {   // an error box (the old behaviour) must not hold the slot in its own loop
            for(QWidget* w : QApplication::topLevelWidgets())
                if(auto* d = qobject_cast<QDialog*>(w); d && d->isVisible()) d->reject();
        });
        app()->launchFiles(P(u"h"_s), {arg}, false, false);
        QTRY_VERIFY_WITH_TIMEOUT(pageFor(dl()) != nullptr, 10000);
        QTest::qWait(300);
        QVERIFY(selectedNames(pageFor(dl())).isEmpty());
        QVERIFY2(!pageFor(local), "the missing item itself was opened as a location");
        for(QWidget* w : QApplication::topLevelWidgets()) {
            QVERIFY2(!(qobject_cast<QDialog*>(w) && w->isVisible()), qPrintable(u"an error box opened: "_s + w->windowTitle()));
        }
        assertViewerNeverRan();
    }
    // The second instance validates before forwarding: a missing file in an existing folder is forwarded (rc 0), a missing folder
    // ("Pasta digitada errada", no extension) and a file whose folder is missing too keep "no such file or directory".
    void theCommandLineForwardsAMissingFileOnlyWhenItsFolderExists() {
        bool missing = false;
        QCOMPARE(Application::validateCliPaths({dl() + u"/nao existe.exe"_s}, P(u"h"_s), &missing), QStringList{dl() + u"/nao existe.exe"_s});
        QVERIFY(!missing);
        missing = false;
        QVERIFY(Application::validateCliPaths({P(u"h/sem-pasta/nao existe.exe"_s)}, P(u"h"_s), &missing).isEmpty());
        QVERIFY(missing);
        missing = false;
        QVERIFY(Application::validateCliPaths({dl() + u"/Pasta digitada errada"_s}, P(u"h"_s), &missing).isEmpty());
        QVERIFY(missing);
    }

    void defaultForFoldersIsWhatGioAnswers() {
        QVERIFY(ExplorerFileManager1::isDefaultForFolders(u"explorerqt.desktop"_s));
        QVERIFY(!ExplorerFileManager1::isDefaultForFolders(u"other-fm.desktop"_s));
        QVERIFY(!ExplorerFileManager1::isDefaultForFolders(QString()));
    }

    void notTheDefaultNeverAsksForTheName() {
        auto* fm = app()->fileManager1();
        QCOMPARE(fm->claim(QDBusConnection::sessionBus(), false), ExplorerFileManager1::Claim::NotDefault);
        QVERIFY(nameOwner(QDBusConnection::sessionBus(), QLatin1String(ExplorerFileManager1::kName)).isEmpty());
    }

    // An owner that allows replacement (what a file manager that wants to be replaceable does): ExplorerQt takes the name, serves ShowItems
    // with the items selected in two folders, and gives the name back when it lets it go.
    void replaceableOwnerIsReplacedAndGetsTheNameBack() {
        QDBusConnection fake = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"fakeOwner"_s);
        QVERIFY(fake.isConnected());
        const QString name = QLatin1String(ExplorerFileManager1::kName);
        QCOMPARE(fake.interface()->registerService(name, QDBusConnectionInterface::QueueService, QDBusConnectionInterface::AllowReplacement).value(),
                 QDBusConnectionInterface::ServiceRegistered);
        QCOMPARE(nameOwner(QDBusConnection::sessionBus(), name), fake.baseService());

        auto* fm = app()->fileManager1();
        QCOMPARE(fm->claim(QDBusConnection::sessionBus(), true), ExplorerFileManager1::Claim::Owner);
        QCOMPARE(nameOwner(QDBusConnection::sessionBus(), name), QDBusConnection::sessionBus().baseService());

        // The caller is another connection (the browser / the portal): the call goes through the bus by NAME.
        QDBusConnection caller = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"caller"_s);
        QDBusMessage call = QDBusMessage::createMethodCall(name, QLatin1String(ExplorerFileManager1::kPath), name, u"ShowItems"_s);
        call << QStringList{uri(dl() + u"/a b.exe"_s), uri(dl() + u"/Relatório final.txt"_s), uri(other() + u"/x y.txt"_s),
                            uri(dl() + u"/not here.txt"_s)}
             << QString();
        QDBusPendingCall pending = caller.asyncCall(call);
        QTRY_VERIFY_WITH_TIMEOUT(selectedNames(pageFor(dl())) == (QStringList{u"Relatório final.txt"_s, u"a b.exe"_s}), 10000);
        QTRY_VERIFY_WITH_TIMEOUT(selectedNames(pageFor(other())) == QStringList{u"x y.txt"_s}, 10000);
        MainWindow* w1 = nullptr;
        MainWindow* w2 = nullptr;
        pageFor(dl(), &w1);
        pageFor(other(), &w2);
        QVERIFY2(w1 && w1 == w2, "one window, a tab per folder");
        QTRY_VERIFY(pending.isFinished());
        QVERIFY2(!pending.isError(), qPrintable(pending.error().message()));
        assertViewerNeverRan();

        // ShowFolders opens the folder itself.
        QDBusMessage folders = QDBusMessage::createMethodCall(name, QLatin1String(ExplorerFileManager1::kPath), name, u"ShowFolders"_s);
        folders << QStringList{uri(P(u"h"_s))} << QString();
        caller.asyncCall(folders);
        QTRY_VERIFY_WITH_TIMEOUT(pageFor(P(u"h"_s)) != nullptr, 10000);

        // Only the interface's three methods are exported on that path.
        QDBusMessage probe = QDBusMessage::createMethodCall(name, QLatin1String(ExplorerFileManager1::kPath), u"org.grekto.ExplorerQt.Application"_s, u"quit"_s);
        QVERIFY(caller.call(probe, QDBus::Block, 5000).type() == QDBusMessage::ErrorMessage);

        fm->release();
        QTRY_COMPARE(nameOwner(QDBusConnection::sessionBus(), name), fake.baseService());   // handed back by the bus
        fake.interface()->unregisterService(name);
        QDBusConnection::disconnectFromBus(u"fakeOwner"_s);
        QDBusConnection::disconnectFromBus(u"caller"_s);
        QTRY_VERIFY(nameOwner(QDBusConnection::sessionBus(), name).isEmpty());
    }

    // An owner that did NOT allow replacement (the Cinnamon desktop process asks with no flags): it keeps the name, ExplorerQt does not queue.
    void ownerThatDoesNotAllowReplacementKeepsTheName() {
        QDBusConnection fake = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"fakeOwner2"_s);
        const QString name = QLatin1String(ExplorerFileManager1::kName);
        QCOMPARE(fake.interface()->registerService(name, QDBusConnectionInterface::QueueService, QDBusConnectionInterface::DontAllowReplacement).value(),
                 QDBusConnectionInterface::ServiceRegistered);
        auto* fm = app()->fileManager1();
        QCOMPARE(fm->claim(QDBusConnection::sessionBus(), true), ExplorerFileManager1::Claim::Busy);
        QVERIFY(!fm->ownsName());
        QCOMPARE(nameOwner(QDBusConnection::sessionBus(), name), fake.baseService());
        // not even queued: when the owner goes away, the name is free (nobody inherits it)
        fake.interface()->unregisterService(name);
        QTRY_VERIFY(nameOwner(QDBusConnection::sessionBus(), name).isEmpty());
        QDBusConnection::disconnectFromBus(u"fakeOwner2"_s);
    }

    // Start-up path of the real program: GIO lookup on a worker thread, then the name.
    void startUpClaimsTheNameWhenExplorerQtIsTheDefault() {
        auto* fm = app()->fileManager1();
        QSignalSpy done(fm, &ExplorerFileManager1::claimFinished);
        fm->claimWhenDefaultAsync(QDBusConnection::sessionBus(), u"explorerqt.desktop"_s);
        QTRY_COMPARE(done.size(), 1);
        QCOMPARE(done.at(0).at(0).value<ExplorerFileManager1::Claim>(), ExplorerFileManager1::Claim::Owner);
        QCOMPARE(nameOwner(QDBusConnection::sessionBus(), QLatin1String(ExplorerFileManager1::kName)), QDBusConnection::sessionBus().baseService());
        fm->release();
        QTRY_VERIFY(nameOwner(QDBusConnection::sessionBus(), QLatin1String(ExplorerFileManager1::kName)).isEmpty());
        // another program is the default: the lookup answers no and nothing is asked
        QSignalSpy done2(fm, &ExplorerFileManager1::claimFinished);
        fm->claimWhenDefaultAsync(QDBusConnection::sessionBus(), u"other-fm.desktop"_s);
        QTRY_COMPARE(done2.size(), 1);
        QCOMPARE(done2.at(0).at(0).value<ExplorerFileManager1::Claim>(), ExplorerFileManager1::Claim::NotDefault);
    }
};

int main(int argc, char** argv) {
    const QString base = QFileInfo(u"/dev/shm"_s).isWritable() ? u"/dev/shm"_s : QDir::tempPath();
    QTemporaryDir root(base + u"/p14si-XXXXXX"_s);
    if(!root.isValid()) return 2;
    g_root = root.path();
    for(const char* d : {"h/.config", "h/.cache", "h/.local/share/applications", "h/.local/state", "sys/applications", "bin"}) QDir().mkpath(P(QString::fromLatin1(d)));
    // the shared MIME database, read only, so that a.exe / a.txt get their real types (and a "default application" to be opened with)
    QFile::link(u"/usr/share/mime"_s, P(u"sys/mime"_s));
    {
        QFile f(P(u"bin/viewer"_s));
        f.open(QIODevice::WriteOnly);
        f.write(QByteArray("#!/bin/sh\nprintf '%s\\n' \"$@\" >> '") + QFile::encodeName(P(u"viewer-ran"_s)) + "'\n");
        f.close();
        ::chmod(QFile::encodeName(P(u"bin/viewer"_s)).constData(), 0755);
        QFile a(P(u"h/.local/share/applications/fake-viewer.desktop"_s));
        a.open(QIODevice::WriteOnly);
        a.write("[Desktop Entry]\nType=Application\nName=Fake Viewer\nExec=" + QFile::encodeName(P(u"bin/viewer"_s)) +
                " %U\nMimeType=text/plain;application/x-ms-dos-executable;application/x-msdownload;application/octet-stream;\n");
        a.close();
        QFile e(P(u"h/.local/share/applications/explorerqt.desktop"_s));
        e.open(QIODevice::WriteOnly);
        e.write("[Desktop Entry]\nType=Application\nName=ExplorerQt\nExec=/bin/true %U\nMimeType=inode/directory;\n");
        e.close();
        QFile m(P(u"h/.config/mimeapps.list"_s));
        m.open(QIODevice::WriteOnly);
        m.write("[Default Applications]\ninode/directory=explorerqt.desktop\ntext/plain=fake-viewer.desktop\n"
                "application/x-ms-dos-executable=fake-viewer.desktop\napplication/x-msdownload=fake-viewer.desktop\n"
                "application/octet-stream=fake-viewer.desktop\n");
        m.close();
    }
    qputenv("HOME", P(u"h"_s).toUtf8());
    qputenv("XDG_CONFIG_HOME", P(u"h/.config"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", P(u"h/.cache"_s).toUtf8());
    qputenv("XDG_DATA_HOME", P(u"h/.local/share"_s).toUtf8());
    qputenv("XDG_STATE_HOME", P(u"h/.local/state"_s).toUtf8());
    qputenv("XDG_DATA_DIRS", P(u"sys"_s).toUtf8());
    qputenv("XDG_CONFIG_DIRS", P(u"none"_s).toUtf8());
    qputenv("XDG_CURRENT_DESKTOP", "X-Showitemstest");
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("GIO_USE_VFS", "local");
    qputenv("EXPLORERQT_LANG", "system");
    qunsetenv("LANGUAGE");
    qRegisterMetaType<PCManFM::ExplorerFileManager1::Claim>();
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("showitems-test"));
    Fm::FolderConfig::init(P(u"folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    ShowItemsTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_showitems.moc"
