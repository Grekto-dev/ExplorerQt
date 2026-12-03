// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerterminal.h"
#include <QDir>
#include <QFileInfo>
#include <QProcess>

namespace PCManFM {

QStringList explorerFallbackTerminals() {
    return {QStringLiteral("x-terminal-emulator"), QStringLiteral("gnome-terminal"), QStringLiteral("konsole"), QStringLiteral("xfce4-terminal"),
            QStringLiteral("mate-terminal"), QStringLiteral("lxterminal"), QStringLiteral("qterminal"), QStringLiteral("alacritty"),
            QStringLiteral("kitty"), QStringLiteral("xterm")};
}

bool explorerProgramExists(const QString& program, const QString& path) {
    if(program.isEmpty()) return false;
    const auto runnable = [](const QString& file) {
        const QFileInfo fi(file);
        return fi.isFile() && fi.isExecutable();
    };
    if(program.contains(QLatin1Char('/'))) return program.startsWith(QLatin1Char('/')) && runnable(program);
    for(const QString& dir : path.split(QLatin1Char(':'))) {
        if(!dir.startsWith(QLatin1Char('/'))) continue;   // relative or empty entry: never resolved against any directory
        if(runnable(QDir(dir).filePath(program))) return true;
    }
    return false;
}

QString explorerChooseTerminal(const QString& configured, const QString& path) {
    const QString program = QProcess::splitCommand(configured.trimmed()).value(0);
    if(explorerProgramExists(program, path)) return configured;
    for(const QString& candidate : explorerFallbackTerminals()) {
        if(explorerProgramExists(candidate, path)) return candidate;
    }
    return QString();
}

}   // namespace PCManFM
