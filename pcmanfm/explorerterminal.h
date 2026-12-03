// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Abrir no Terminal": which terminal emulator to start (Debug 6, QA2 F2).
//
// The profile's default terminal is "xterm", which most desktops do not have installed. The configured command is used when its program exists;
// otherwise the first installed one of a fixed list of well-known emulators is started INSTEAD, without touching what the user configured. A
// program is looked up only in the ABSOLUTE entries of PATH (the terminal starts in the shown folder, where a file named like it could be planted).
#ifndef PCMANFM_EXPLORERTERMINAL_H
#define PCMANFM_EXPLORERTERMINAL_H

#include <QString>
#include <QStringList>

namespace PCManFM {

// x-terminal-emulator, gnome-terminal, konsole, xfce4-terminal, mate-terminal, lxterminal, qterminal, alacritty, kitty, xterm
QStringList explorerFallbackTerminals();
// True when `program` (a bare name, or an absolute path) names an executable file: a bare name is searched in the absolute entries of `path` (PATH syntax)
bool explorerProgramExists(const QString& program, const QString& path = QString::fromLocal8Bit(qgetenv("PATH")));
// What to start: `configured` when the program of its first word exists (the user's choice always wins); else the first fallback that exists;
// else an empty string. `path` is the PATH to look in.
QString explorerChooseTerminal(const QString& configured, const QString& path = QString::fromLocal8Bit(qgetenv("PATH")));

}   // namespace PCManFM

#endif
