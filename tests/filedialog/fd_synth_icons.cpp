// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Helper of the portal tests (portal/tests/test_profile.py): writes a SYNTHETIC "Windows" icon set (a solid colour per .ico, no Windows icon anywhere)
// into <data home>/explorerqt/icons-windows through the production install path, the manifest that matches it (EXPLORERQT_FD_TEST_ICONMANIFEST) and
// the colour of every role the dialog shows. Usage: fd_synth_icons <XDG_DATA_HOME> <out dir>. Needs a build with EXPLORER_TEST_HOOKS.
#include "explorerwindowsicons.h"
#include "synthetic_windows_set.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>
#include <unistd.h>

using namespace PCManFM;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QStringList args = app.arguments();
    if(args.size() != 3) {
        std::fputs("usage: fd_synth_icons <XDG_DATA_HOME> <out dir>\n", stderr);
        return 2;
    }
    const QString root = args.at(1) + QStringLiteral("/explorerqt/icons-windows");
    QDir().mkpath(args.at(1) + QStringLiteral("/explorerqt"));
    auto* set = new SyntheticWindows::Set(root);   // never destroyed: its destructor would delete the cache this process exists to leave behind
    if(!set->ok()) {
        std::fputs("fd_synth_icons: cannot write the synthetic set\n", stderr);
        return 1;
    }
    // the manifest of the real app with the size / sha256 of the synthetic files (the child verifies against it)
    QFile real(QStringLiteral(WINDOWS_ICONS_MANIFEST_JSON));
    if(!real.open(QIODevice::ReadOnly)) return 1;
    QJsonObject manifest = QJsonDocument::fromJson(real.readAll()).object();
    QJsonArray files = manifest.value(QStringLiteral("files")).toArray();
    for(int i = 0; i < files.size(); ++i) {
        QJsonObject f = files.at(i).toObject();
        const auto* e = WindowsIcons::manifest().file(f.value(QStringLiteral("path")).toString());
        if(!e) return 1;
        f.insert(QStringLiteral("size"), double(e->size));
        f.insert(QStringLiteral("sha256"), e->sha256);
        files.replace(i, f);
    }
    manifest.insert(QStringLiteral("files"), files);
    QJsonObject colours;
    for(const char* role : {"folder", "documents", "downloads", "pictures", "music", "videos", "desktop"})
        colours.insert(QString::fromLatin1(role), SyntheticWindows::colorFor(WindowsIcons::manifest().fileFor(QString::fromLatin1(role))).name());
    const auto write = [&](const QString& name, const QJsonObject& o) {
        QFile f(args.at(2) + QLatin1Char('/') + name);
        if(!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
        f.write(QJsonDocument(o).toJson());
        return true;
    };
    QDir().mkpath(args.at(2));
    if(!write(QStringLiteral("manifest.json"), manifest) || !write(QStringLiteral("colours.json"), colours)) return 1;
    std::fflush(nullptr);
    _exit(0);
}
