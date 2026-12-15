// SPDX-License-Identifier: GPL-2.0-or-later
// "Open with" of a file whose handlers were added by hand (clean-system test of 0.3.4): two .desktop files in ~/.local/share/applications
// declare text/plain, but that folder has no mimeinfo.cache (nobody ran update-desktop-database), so GIO's g_app_info_get_all_for_type()
// does not list them; the submenu showed only "Other Applications" and the chooser "No installed app declares support for this file type".
// Private HOME/XDG tree built by main() before the first GLib call; the "editor" is a script that writes a marker.
#include "application.h"
#include "explorerchooser.h"
#include "launcher.h"

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/filemenu.h>

#include <QAction>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QTemporaryDir>
#include <QtTest>

#include <gio/gio.h>
#include <ctime>
#include <limits>
#include <sys/stat.h>
#include <utime.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {

QString g_root;
QString P(const QString& rel) { return g_root + u'/' + rel; }

bool writeFile(const QString& path, const QByteArray& bytes, bool exec = false) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(bytes);
    f.close();
    if(exec) ::chmod(QFile::encodeName(path).constData(), 0755);
    return true;
}

QByteArray desktop(const char* name, const QString& exec, const char* types, const char* extra = "") {
    return QByteArray("[Desktop Entry]\nType=Application\nName=") + name + "\nExec=" + exec.toUtf8() + " %f\nMimeType=" + types + "\n" + extra;
}

QStringList idsOf(const QList<ExplorerChooser::AppPtr>& apps) {
    QStringList ids;
    for(const auto& a : apps) ids << QString::fromUtf8(g_app_info_get_id(a.get()));
    return ids;
}

QStringList gioIds(const char* type) {
    QStringList ids;
    GList* all = g_app_info_get_all_for_type(type);
    for(GList* l = all; l; l = l->next) ids << QString::fromUtf8(g_app_info_get_id(G_APP_INFO(l->data)));
    g_list_free_full(all, g_object_unref);
    return ids;
}

}  // namespace

class OpenWithTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void initTestCase() {
        QCOMPARE(QString::fromUtf8(g_get_user_data_dir()), P(u"h/.local/share"_s));   // never the real applications
    }

    // The cause, measured: GIO alone (no mimeinfo.cache in the user's folder; a stale one in a system folder) lists only the indexed app.
    void gioAloneMissesTheAppsOfUnindexedFolders() {
        const QStringList ids = gioIds("text/plain");
        QVERIFY2(ids.contains(u"p15-indexed.desktop"_s), qPrintable(ids.join(u' ')));
        for(const char* id : {"p15-fakeedit.desktop", "p15-fakehtop.desktop", "p15-late.desktop"})
            if(ids.contains(QString::fromLatin1(id))) QSKIP("this GLib lists applications of unindexed folders by itself: nothing to prove here");
    }

    void theChooserListsEveryAppThatDeclaresTheType() {
        const QStringList ids = idsOf(ExplorerChooser::appsForType(u"text/plain"_s));
        for(const char* id : {"p15-indexed.desktop", "p15-fakeedit.desktop", "p15-fakehtop.desktop", "p15-late.desktop", "p15-sub.desktop"})
            QVERIFY2(ids.count(QString::fromLatin1(id)) == 1, qPrintable(QString::fromLatin1(id) + u" in "_s + ids.join(u' ')));
        QVERIFY2(!ids.contains(u"p15-png.desktop"_s), "an app for another type was listed");
        QVERIFY2(!ids.contains(u"p15-hidden.desktop"_s), "a NoDisplay app was listed");
        QVERIFY2(!ids.contains(u"p15-gone.desktop"_s), "an app whose program is missing was listed");
        // a subtype: text/x-csrc is a text/plain, so a text/plain handler is offered for it (as GIO does for indexed apps)
        QVERIFY(idsOf(ExplorerChooser::appsForType(u"text/x-csrc"_s)).contains(u"p15-fakeedit.desktop"_s));
        // an indexed, current folder is not read again: its own unindexed lookup returns nothing from it
        QVERIFY(!idsOf(ExplorerChooser::unindexedAppsForType(u"text/plain"_s)).contains(u"p15-indexed.desktop"_s));
    }

    void theOpenWithSubmenuShowsThemAndOpensTheFile() {
        const QString file = P(u"docs/nota.txt"_s);
        QVERIFY(writeFile(file, "hello\n"));
        const Fm::FilePath path = Fm::FilePath::fromLocalPath(file.toUtf8().constData());
        GFileInfo* gi = g_file_query_info(path.gfile().get(), "*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
        QVERIFY(gi);
        Fm::FileInfoList infos;
        infos.push_back(std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path, path.parent()));
        QCOMPARE(QString::fromUtf8(infos.front()->mimeType()->name()), u"text/plain"_s);
        Fm::FileMenu menu(infos, infos.front(), path.parent());
        Launcher::guardFileMenu(&menu, nullptr);
        QMenu* sub = menu.openWithMenuAction()->menu();
        QVERIFY(sub);
        QStringList rows;
        QAction* fakeEdit = nullptr;
        for(QAction* a : sub->actions()) {
            if(a->isSeparator()) { rows << u"--"_s; continue; }
            rows << QString(a->text()).remove(u'&');
            if(rows.last() == u"FakeEdit"_s) fakeEdit = a;
        }
        const QString seen = rows.join(u'|');
        for(const QString& name : {u"P15 Indexed"_s, u"FakeEdit"_s, u"FakeHtop"_s, u"P15 Late"_s})
            QVERIFY2(rows.count(name) == 1, qPrintable(name + u" in "_s + seen));
        // every application row comes before the divider of "Other Applications" (the last row)
        QVERIFY2(rows.size() >= 6 && rows.at(rows.size() - 2) == u"--"_s, qPrintable(seen));
        QVERIFY(fakeEdit);
        fakeEdit->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(P(u"edit-ran"_s)), 5000);
        QFile marker(P(u"edit-ran"_s));
        QVERIFY(marker.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(marker.readAll()).trimmed(), file);
    }

    // Cost per menu/chooser opening, CPU time of this thread: with the fixture's two unindexed folders (7 files read), then with every folder
    // indexed and current (the common case: only the stat() of each data folder).
    static qint64 bestCpuNs(int calls) {
        qint64 best = std::numeric_limits<qint64>::max();
        for(int round = 0; round < 3; ++round) {
            timespec a{}, b{};
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &a);
            for(int i = 0; i < calls; ++i) (void)ExplorerChooser::unindexedAppsForType(u"image/png"_s);
            clock_gettime(CLOCK_THREAD_CPUTIME_ID, &b);
            best = qMin<qint64>(best, (b.tv_sec - a.tv_sec) * 1000000000LL + (b.tv_nsec - a.tv_nsec));
        }
        return best / calls;
    }
    void theLookupCostIsSmallAndOnlyPaidForUnindexedFolders() {
        const qint64 unindexed = bestCpuNs(100);
        const QString userIndex = P(u"h/.local/share/applications/mimeinfo.cache"_s), staleIndex = P(u"sys2/applications/mimeinfo.cache"_s);
        QVERIFY(writeFile(userIndex, "[MIME Cache]\n"));
        QVERIFY(writeFile(staleIndex, "[MIME Cache]\n"));   // now newer than its folder
        QTest::qWait(1100);
        QVERIFY(writeFile(userIndex, "[MIME Cache]\n"));
        QVERIFY(writeFile(staleIndex, "[MIME Cache]\n"));
        QVERIFY(ExplorerChooser::unindexedAppsForType(u"text/plain"_s).isEmpty());   // every folder indexed: nothing is read
        const qint64 indexed = bestCpuNs(1000);
        QFile::remove(userIndex);
        qInfo("p15: unindexedAppsForType per opening: %.1f us CPU with 2 unindexed folders (7 files), %.1f us with every folder indexed",
              unindexed / 1000.0, indexed / 1000.0);
        QVERIFY(unindexed < 20000000);   // 20 ms: the failure line (Debug, loaded machine)
        QVERIFY(indexed < 1000000);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated(QDir::tempPath() + QStringLiteral("/ow-XXXXXX"));
    if(!isolated.isValid()) return 2;
    g_root = isolated.path();
    for(auto [k, v] : {std::pair{"HOME", "h"}, {"XDG_CONFIG_HOME", "h/.config"}, {"XDG_DATA_HOME", "h/.local/share"}, {"XDG_CACHE_HOME", "h/.cache"},
                       {"XDG_STATE_HOME", "h/.local/state"}, {"XDG_RUNTIME_DIR", "run"}}) {
        if(!QDir().mkpath(P(QString::fromLatin1(v)))) return 2;
        qputenv(k, P(QString::fromLatin1(v)).toUtf8());
    }
    QFile::setPermissions(P(u"run"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    // the "editor": writes the file it was given into a marker; any other program is a no-op that exists
    const QString edit = P(u"bin/fakeedit"_s), noop = P(u"bin/noop"_s);
    writeFile(edit, QByteArray("#!/bin/sh\nprintf '%s\\n' \"$1\" > '") + P(u"edit-ran"_s).toUtf8() + "'\n", true);
    writeFile(noop, "#!/bin/sh\nexit 0\n", true);
    // 1. the user's folder, as the clean test left it: no mimeinfo.cache
    const QString user = P(u"h/.local/share/applications"_s);
    writeFile(user + u"/p15-fakeedit.desktop"_s, desktop("FakeEdit", edit, "text/plain;application/x-shellscript;", "Terminal=false\n"));
    writeFile(user + u"/p15-fakehtop.desktop"_s, desktop("FakeHtop", noop, "text/plain;", "Terminal=true\n"));
    writeFile(user + u"/p15-png.desktop"_s, desktop("P15 Png", noop, "image/png;"));
    writeFile(user + u"/p15-hidden.desktop"_s, desktop("P15 Hidden", noop, "text/plain;", "NoDisplay=true\n"));
    writeFile(user + u"/p15-gone.desktop"_s, desktop("P15 Gone", P(u"bin/not-installed"_s), "text/plain;"));
    writeFile(user + u"/p15-sub.desktop"_s, desktop("P15 Sub", noop, "text/x-csrc;text/plain;"));
    writeFile(P(u"h/.config/mimeapps.list"_s), "[Default Applications]\ntext/plain=p15-fakeedit.desktop\n");
    // 2. a system folder with a current index
    const QString indexed = P(u"sys1/applications"_s);
    writeFile(indexed + u"/p15-indexed.desktop"_s, desktop("P15 Indexed", noop, "text/plain;"));
    writeFile(indexed + u"/mimeinfo.cache"_s, "[MIME Cache]\ntext/plain=p15-indexed.desktop;\n");
    // 3. a system folder whose index is older than a file added later
    const QString stale = P(u"sys2/applications"_s);
    writeFile(stale + u"/mimeinfo.cache"_s, "[MIME Cache]\n");
    const utimbuf old{time(nullptr) - 3600, time(nullptr) - 3600};
    ::utime(QFile::encodeName(stale + u"/mimeinfo.cache"_s).constData(), &old);
    writeFile(stale + u"/p15-late.desktop"_s, desktop("P15 Late", noop, "text/plain;"));
    // the MIME database of the system (read only), without its applications
    QDir().mkpath(P(u"mimedb"_s));
    QFile::link(QStringLiteral("/usr/share/mime"), P(u"mimedb/mime"_s));
    qputenv("XDG_DATA_DIRS", (P(u"sys1"_s) + u':' + P(u"sys2"_s) + u':' + P(u"mimedb"_s)).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=" + P(u"no-bus"_s).toUtf8()));
    qputenv("GIO_USE_VOLUME_MONITOR", "unix");
    qputenv("LC_ALL", "C.UTF-8");
    if(!qEnvironmentVariable("QT_QPA_PLATFORM").startsWith(QLatin1String("offscreen"))) qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("LANGUAGE");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.settings().load(QStringLiteral("openwith-test"));
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init(P(u"folders.conf"_s).toUtf8().constData());
    OpenWithTest t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_openwith.moc"
