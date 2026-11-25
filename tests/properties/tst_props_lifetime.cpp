// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Process lifetime with Propriedades open (docs/fidelity/properties-reference.md, "Janela avulsa"): Properties is a window of its own,
// so the application must stay alive while one is open even after the last file-manager window is closed, and must quit as soon as
// that last Properties window goes. Unlike the QtTest suites this binary keeps Qt's DEFAULT quitOnLastWindowClosed(true) and runs the
// real event loop (QCoreApplication::exec): lastWindowClosed/quit are only acted on inside exec().
//   tst_props_lifetime with      main + Properties open, close main  -> alive; close Properties -> exits by itself
//   tst_props_lifetime control   main only, close main               -> exits by itself (proves the probe can see an exit at all)
#include "application.h"
#include "explorerproperties.h"
#include "mainwindow.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <QWidget>
#include <gio/gio.h>
#include <cstdio>

using namespace PCManFM;

static std::shared_ptr<const Fm::FileInfo> infoFor(const QString& path) {
    GFile* gf = g_file_new_for_path(QFile::encodeName(path).constData());
    GFileInfo* gi = g_file_query_info(gf, "*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
    Fm::GFileInfoPtr ptr{gi, false};
    auto fi = std::make_shared<Fm::FileInfo>(ptr, Fm::FilePath::fromLocalPath(QFile::encodeName(path).constData()));
    g_object_unref(gf);
    return fi;
}

static int fail(const char* what) {
    std::fprintf(stderr, "FAIL: %s\n", what);
    return 1;
}

int main(int argc, char** argv) {
    const bool control = argc > 1 && QByteArray(argv[1]) == "control";
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    for(auto [k, v] : {std::pair{"HOME", "home"}, {"XDG_CONFIG_HOME", "config"}, {"XDG_DATA_HOME", "data"}, {"XDG_CACHE_HOME", "cache"},
                       {"XDG_STATE_HOME", "state"}, {"XDG_RUNTIME_DIR", "runtime"}}) {
        const auto d = isolated.filePath(QString::fromLatin1(v));
        if(!QDir().mkpath(d)) return 2;
        qputenv(k, d.toUtf8());
    }
    QFile::setPermissions(isolated.filePath(QStringLiteral("runtime")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=" + isolated.filePath(QStringLiteral("no-bus")).toUtf8()));
    if(qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("EXPLORER_ICON_SET");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    // NOT touched on purpose: app.setQuitOnLastWindowClosed(false) is what the QtTest suites do, and it would hide the property under test.
    if(!app.quitOnLastWindowClosed()) return fail("quitOnLastWindowClosed is not the Qt default (true) in this process");
    Fm::FolderConfig::init(isolated.filePath(QStringLiteral("folders.conf")).toUtf8().constData());

    const QString file = isolated.filePath(QStringLiteral("alvo.txt"));
    QFile f(file);
    if(!f.open(QIODevice::WriteOnly)) return 2;
    f.write("x");
    f.close();

    bool aboutToQuit = false;
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [&] { aboutToQuit = true; });
    auto* main = new MainWindow(Fm::FilePath::fromLocalPath(isolated.path().toUtf8().constData()));
    main->show();
    QPointer<QDialog> props;
    if(!control) {
        Fm::FileInfoList list;
        list.push_back(infoFor(file));
        props = showExplorerProperties(list, main);
        if(!props) return fail("showExplorerProperties returned nothing");
    }
    int verdict = -1;   // set by the scenario; the watchdog turns a hang into a failure
    QElapsedTimer clock;
    clock.start();
    QTimer::singleShot(500, &app, [&] {
        if(!control && !props->isVisible()) { verdict = fail("Properties is not visible"); QCoreApplication::exit(1); return; }
        delete main;   // the last file-manager window goes away
        QTimer::singleShot(900, &app, [&] {
            if(control) return;   // the control is expected to have exited by now
            if(aboutToQuit) { verdict = fail("the application quit while a Properties window was still open"); QCoreApplication::exit(1); return; }
            if(!props || !props->isVisible()) { verdict = fail("the Properties window vanished with the file-manager window"); QCoreApplication::exit(1); return; }
            std::printf("alive after the last file-manager window closed, Properties still open (%lld ms)\n", clock.elapsed());
            props->close();   // the last window of the process: now it must quit by itself
        });
    });
    QTimer::singleShot(9000, &app, [&] { verdict = fail("the application did not quit when its last window was closed"); QCoreApplication::exit(1); });
    const int rc = QCoreApplication::exec();
    if(verdict >= 0) return verdict;
    if(rc != 0) return rc;
    if(!aboutToQuit) return fail("exec() returned without aboutToQuit");
    if(clock.elapsed() >= 9000) return fail("exited only through the watchdog");
    std::printf("%s: exited by itself after the last window closed (%lld ms)\n", control ? "control" : "with", clock.elapsed());
    return 0;
}
