// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Not a test: renders, for every role of tools/icons/role_sources.py --json, the three layers side by side and what the Windows theme
// really draws, as PNGs, for the local table (.state/p8/final-shots-w16/tabela-icones.html). Needs the verified download:
//   dump_role_table <roles.json> <out dir> <icons-windows cache dir>
// The cache is verified against the compiled-in manifest (the real sha256) before anything is drawn. Nothing here is part of a package.
#include "explorericons.h"
#include "explorerwindowsicons.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <cstdio>

using namespace PCManFM;

namespace {
QPalette palette(bool dark) {
    QPalette p;
    p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
    p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
    return p;
}
QString fromNames(const QString& names, const QString& role) {
    QFile f(names);
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object().value(role).toString() : QString();
}
QImage redrawn(const QString& role, bool dark, int side) {
    const QString file = fromNames(QStringLiteral(":/icons/redrawn-names.json"), role);
    if(file.isEmpty()) return {};
    const QString theme = QStringLiteral(":/icons/") + (dark ? QStringLiteral("win11-redrawn-dark") : QStringLiteral("win11-redrawn")) + QLatin1Char('/');
    const QString sized = theme + QString::number(side) + QLatin1Char('x') + QString::number(side) + QLatin1Char('/') + file + QStringLiteral(".svg");
    return QIcon(QFile::exists(sized) ? sized : theme + QStringLiteral("scalable/") + file + QStringLiteral(".svg")).pixmap(side, side).toImage();
}
QImage fluent(const QString& role, bool dark, int side) {
    const QString file = fromNames(QStringLiteral(":/icons/names.json"), role);
    if(file.isEmpty()) return {};
    return QIcon(QStringLiteral(":/icons/") + (dark ? QStringLiteral("win11-fluent-dark") : QStringLiteral("win11-fluent")) + QStringLiteral("/scalable/") + file + QStringLiteral(".svg")).pixmap(side, side).toImage();
}
void save(const QImage& image, const QString& dir, const QString& role, const char* kind, bool dark, int side) {
    if(!image.isNull()) image.save(QStringLiteral("%1/%2__%3__%4__%5.png").arg(dir, role, QLatin1String(kind), dark ? QStringLiteral("dark") : QStringLiteral("light")).arg(side));
}
}   // namespace

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    if(argc < 4) { std::fprintf(stderr, "usage: dump_role_table <roles.json> <out dir> <icons-windows dir>\n"); return 2; }
    QFile in(QString::fromLocal8Bit(argv[1]));
    if(!in.open(QIODevice::ReadOnly)) return 2;
    const QJsonArray roles = QJsonDocument::fromJson(in.readAll()).object().value(QStringLiteral("roles")).toArray();
    const QString out = QString::fromLocal8Bit(argv[2]);
    QDir().mkpath(out);
    WindowsIcons::setCacheRootForTest(QString::fromLocal8Bit(argv[3]));
    QString why;
    if(!WindowsIcons::load(&why, false)) { std::fprintf(stderr, "cache refused: %s\n", qPrintable(why)); return 3; }
    std::printf("cache verified (%lld files)\n", qint64(WindowsIcons::manifest().files.size()));
    int drawn = 0;
    for(const bool windows : {false, true}) {
        ExplorerIcons::setWindowsSetPreferred(windows);
        for(const bool dark : {false, true}) {
            QApplication::setPalette(palette(dark));
            ExplorerIcons::installTheme();
            for(const QJsonValue& v : roles) {
                const QString role = v.toObject().value(QStringLiteral("role")).toString();
                for(const int side : {32, 64}) {
                    if(windows) {   // what the Windows theme really draws for the role, through the app's own engine
                        const QIcon icon = ExplorerIcons::icon(role);
                        if(!icon.isNull()) { save(icon.pixmap(side, side).toImage(), out, role, "result", dark, side); ++drawn; }
                    } else {        // the layers on their own (independent of the engine's choice)
                        save(fluent(role, dark, side), out, role, "fluent", dark, side);
                        save(redrawn(role, dark, side), out, role, "redrawn", dark, side);
                        if(!dark && WindowsIcons::hasRole(role)) save(WindowsIcons::bestFrame(role, side), out, role, "hayden", false, side);
                    }
                }
            }
        }
    }
    std::printf("result images: %d\n", drawn);
    return 0;
}
