// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Abrir no Terminal": which terminal emulator to start (Debug 6, QA2 F2) and how to make it start in the folder (docs/fidelity/open-in-terminal.md).
//
// The profile's default terminal is "xterm", which most desktops do not have installed. The configured command is used when its program exists;
// otherwise the first installed one of a fixed list of well-known emulators is started INSTEAD, without touching what the user configured. A
// program is looked up only in the ABSOLUTE entries of PATH (the terminal starts in the shown folder, where a file named like it could be planted).
//
// The working directory alone is not enough: some emulators ignore the directory they were started in and open the home folder (the
// Debian/Ubuntu `x-terminal-emulator` can point at one of them), so a known emulator also gets its own "start in this folder" option. The
// command is started without a shell: the folder name reaches the terminal as one argument, byte for byte.
#ifndef PCMANFM_EXPLORERTERMINAL_H
#define PCMANFM_EXPLORERTERMINAL_H

#include <QString>
#include <QStringList>

namespace PCManFM {

// x-terminal-emulator, gnome-terminal, konsole, xfce4-terminal, mate-terminal, lxterminal, qterminal, alacritty, kitty, xterm
QStringList explorerFallbackTerminals();
// True when `program` (a bare name, or an absolute path) names an executable file: a bare name is searched in the absolute entries of `path` (PATH syntax)
bool explorerProgramExists(const QString& program, const QString& path = QString::fromLocal8Bit(qgetenv("PATH")));
// The absolute path of that executable file (same rules), or an empty string
QString explorerResolveProgram(const QString& program, const QString& path = QString::fromLocal8Bit(qgetenv("PATH")));
// What to start: `configured` when the program of its first word exists (the user's choice always wins); else the first fallback that exists;
// else an empty string. `path` is the PATH to look in.
QString explorerChooseTerminal(const QString& configured, const QString& path = QString::fromLocal8Bit(qgetenv("PATH")));

// Which emulator an executable really is: the file name of its final target when that is a known emulator (x-terminal-emulator ->
// /etc/alternatives/x-terminal-emulator -> win11terminal), else its own file name when that is known, else the target's file name.
QString explorerTerminalKind(const QString& absoluteProgram);
// The arguments that make emulator `kind` start in `dir`; none for the emulators that start in the directory they inherit (xterm, urxvt, st,
// the Debian *.wrapper scripts, anything unknown)
QStringList explorerTerminalDirArguments(const QString& kind, const QString& dir);
// True when `arguments` (what follows the program in a configured command) already choose a working directory for emulator `kind`
bool explorerTerminalHasDirArgument(const QString& kind, const QStringList& arguments);

struct ExplorerTerminalCommand {
    QString program;          // absolute path (empty: the command cannot be started)
    QStringList arguments;    // the folder option first, then the arguments the user configured
};
// The arguments that make emulator `kind` run the program `argv` (one argument each, no shell), placed after all its other options:
// `-e` (win11terminal, konsole, alacritty, xterm, x-terminal-emulator and unknown ones: the Debian x-terminal-emulator convention), `--`
// (gnome-terminal), `-x` (xfce4-terminal, mate-terminal, terminator), nothing (kitty: the program is positional)
QStringList explorerTerminalExecArguments(const QString& kind, const QStringList& argv);
// The command line `chosen` (split like libfm does, g_shell_parse_argv: no shell is ever run) completed so that it starts in `dir` and,
// when `run` is not empty, runs that program in it
ExplorerTerminalCommand explorerTerminalCommand(const QString& chosen, const QString& dir, const QString& path = QString::fromLocal8Bit(qgetenv("PATH")),
                                                const QStringList& run = {});
// Starts it detached in its own session, with working directory and PWD = `dir`. False (and `error`) when it could not be started.
bool explorerStartTerminal(const QString& chosen, const QString& dir, QString* error, const QString& path = QString::fromLocal8Bit(qgetenv("PATH")),
                           const QStringList& run = {});
// Runs the program `argv` in the terminal the user gets for "Open in Terminal" (`configured`, else the first installed fallback), in `dir`.
// False with an empty `error` when no terminal is installed.
bool explorerRunInTerminal(const QStringList& argv, const QString& dir, const QString& configured, QString* error,
                           const QString& path = QString::fromLocal8Bit(qgetenv("PATH")));
// The program line of a desktop entry (`Exec`, desktop-entry field codes removed or expanded, no files), split without a shell; empty when
// it has none. `desktopFile` is the entry's own path (%k).
QStringList explorerDesktopEntryArgv(const QString& exec, const QString& name, const QString& desktopFile);

}   // namespace PCManFM

#endif
