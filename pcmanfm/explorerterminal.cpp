// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerterminal.h"
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <glib.h>
#include <cerrno>

namespace PCManFM {

namespace {

// A command line split like libfm splits the terminal setting (g_shell_parse_argv: quotes and backslashes, but no shell)
QStringList splitCommandLine(const QString& line) {
    QStringList out;
    const QByteArray utf8 = line.trimmed().toUtf8();
    int argc = 0;
    char** argv = nullptr;
    if(utf8.isEmpty() || !g_shell_parse_argv(utf8.constData(), &argc, &argv, nullptr)) return out;
    for(int i = 0; i < argc; ++i) out << QString::fromUtf8(argv[i]);
    g_strfreev(argv);
    return out;
}

// How each known emulator is told where to start (sources and test status: docs/fidelity/open-in-terminal.md)
struct DirOption {
    const char* kind;
    const char* option;          // what is added
    bool joined;                 // "--option=<dir>" (true) or "--option" "<dir>" (false)
    const char* spellings[3];    // what counts as "the user already chose a directory" (long forms also as --option=...)
};
constexpr DirOption kDirOptions[] = {
    {"win11terminal", "-d", false, {"-d", "--working-directory", nullptr}},
    {"gnome-terminal", "--working-directory", true, {"--working-directory", nullptr, nullptr}},
    {"konsole", "--workdir", false, {"--workdir", nullptr, nullptr}},
    {"xfce4-terminal", "--working-directory", true, {"--working-directory", nullptr, nullptr}},
    {"mate-terminal", "--working-directory", true, {"--working-directory", nullptr, nullptr}},
    {"lxterminal", "--working-directory", true, {"--working-directory", nullptr, nullptr}},
    {"qterminal", "-w", false, {"-w", "--workdir", nullptr}},
    {"alacritty", "--working-directory", false, {"--working-directory", nullptr, nullptr}},
    {"kitty", "--directory", false, {"-d", "--directory", nullptr}},
    {"terminator", "--working-directory", true, {"--working-directory", nullptr, nullptr}},
    {"tilix", "-w", false, {"-w", "--working-directory", nullptr}},
};

const DirOption* dirOptionOf(const QString& kind) {
    for(const DirOption& o : kDirOptions) {
        if(kind == QLatin1String(o.kind)) return &o;
    }
    return nullptr;
}

}   // namespace

QStringList explorerFallbackTerminals() {
    return {QStringLiteral("x-terminal-emulator"), QStringLiteral("gnome-terminal"), QStringLiteral("konsole"), QStringLiteral("xfce4-terminal"),
            QStringLiteral("mate-terminal"), QStringLiteral("lxterminal"), QStringLiteral("qterminal"), QStringLiteral("alacritty"),
            QStringLiteral("kitty"), QStringLiteral("xterm")};
}

QString explorerResolveProgram(const QString& program, const QString& path) {
    if(program.isEmpty()) return QString();
    const auto runnable = [](const QString& file) {
        const QFileInfo fi(file);
        return fi.isFile() && fi.isExecutable();
    };
    if(program.contains(QLatin1Char('/'))) return program.startsWith(QLatin1Char('/')) && runnable(program) ? program : QString();
    for(const QString& dir : path.split(QLatin1Char(':'))) {
        if(!dir.startsWith(QLatin1Char('/'))) continue;   // relative or empty entry: never resolved against any directory
        const QString file = QDir(dir).filePath(program);
        if(runnable(file)) return file;
    }
    return QString();
}

bool explorerProgramExists(const QString& program, const QString& path) {
    return !explorerResolveProgram(program, path).isEmpty();
}

QString explorerChooseTerminal(const QString& configured, const QString& path) {
    const QString program = splitCommandLine(configured).value(0);
    if(explorerProgramExists(program, path)) return configured;
    for(const QString& candidate : explorerFallbackTerminals()) {
        if(explorerProgramExists(candidate, path)) return candidate;
    }
    return QString();
}

QString explorerTerminalKind(const QString& absoluteProgram) {
    const QFileInfo own(absoluteProgram);
    const QString canonical = own.canonicalFilePath();   // every link followed: x-terminal-emulator -> /etc/alternatives/... -> the real file
    const QString target = canonical.isEmpty() ? own.fileName() : QFileInfo(canonical).fileName();
    if(dirOptionOf(target)) return target;
    if(dirOptionOf(own.fileName())) return own.fileName();   // e.g. /usr/bin/kitty -> /opt/kitty.app/bin/kitty-0.x
    return target;
}

QStringList explorerTerminalDirArguments(const QString& kind, const QString& dir) {
    const DirOption* o = dirOptionOf(kind);
    if(!o || dir.isEmpty()) return {};
    const QString option = QLatin1String(o->option);
    if(o->joined) return {option + QLatin1Char('=') + dir};
    return {option, dir};
}

bool explorerTerminalHasDirArgument(const QString& kind, const QStringList& arguments) {
    const DirOption* o = dirOptionOf(kind);
    if(!o) return false;
    for(const QString& arg : arguments) {
        // what follows is the program the terminal runs, not an option of the terminal
        if(arg == QLatin1String("-e") || arg == QLatin1String("-x") || arg == QLatin1String("--") || arg == QLatin1String("--command")
           || arg == QLatin1String("--execute"))
            break;
        for(const char* s : o->spellings) {
            if(!s) continue;
            const QString spelling = QLatin1String(s);
            if(arg == spelling) return true;
            if(spelling.startsWith(QLatin1String("--")) && arg.startsWith(spelling + QLatin1Char('='))) return true;
        }
    }
    return false;
}

QStringList explorerTerminalExecArguments(const QString& kind, const QStringList& argv) {
    if(argv.isEmpty()) return {};
    if(kind == QLatin1String("gnome-terminal")) return QStringList{QStringLiteral("--")} + argv;
    if(kind == QLatin1String("xfce4-terminal") || kind == QLatin1String("mate-terminal") || kind == QLatin1String("terminator"))
        return QStringList{QStringLiteral("-x")} + argv;
    if(kind == QLatin1String("kitty")) return argv;
    return QStringList{QStringLiteral("-e")} + argv;
}

ExplorerTerminalCommand explorerTerminalCommand(const QString& chosen, const QString& dir, const QString& path, const QStringList& run) {
    ExplorerTerminalCommand command;
    QStringList argv = splitCommandLine(chosen);
    if(argv.isEmpty()) return command;
    command.program = explorerResolveProgram(argv.takeFirst(), path);
    if(command.program.isEmpty()) return command;
    const QString kind = explorerTerminalKind(command.program);
    // right after the program: an option placed after the user's own arguments could land behind his "-e <program>"
    if(!explorerTerminalHasDirArgument(kind, argv)) command.arguments = explorerTerminalDirArguments(kind, dir);
    command.arguments += argv;
    command.arguments += explorerTerminalExecArguments(kind, run);   // last: everything after it belongs to the program
    return command;
}

bool explorerStartTerminal(const QString& chosen, const QString& dir, QString* error, const QString& path, const QStringList& run) {
    const ExplorerTerminalCommand command = explorerTerminalCommand(chosen, dir, path, run);
    if(command.program.isEmpty()) {
        if(error) *error = splitCommandLine(chosen).value(0, chosen) + QStringLiteral(": ") + QString::fromUtf8(g_strerror(ENOENT));
        return false;
    }
    QProcess process;
    process.setProgram(command.program);
    process.setArguments(command.arguments);
    process.setWorkingDirectory(dir);   // a folder that cannot be entered fails the start: never the home folder instead
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PWD"), dir);   // shells keep the folder's name as shown (a link is not replaced by its target)
    process.setProcessEnvironment(env);
    // its own session (it outlives this window and the terminal it may have been started from), no file descriptor of the app, default signals
    process.setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession | QProcess::UnixProcessFlag::CloseFileDescriptors
                                     | QProcess::UnixProcessFlag::ResetSignalHandlers);
    if(process.startDetached()) return true;
    if(error) *error = process.errorString();
    return false;
}

bool explorerRunInTerminal(const QStringList& argv, const QString& dir, const QString& configured, QString* error, const QString& path) {
    const QString chosen = explorerChooseTerminal(configured, path);
    if(chosen.isEmpty()) {
        if(error) error->clear();
        return false;
    }
    return explorerStartTerminal(chosen, dir, error, path, argv);
}

QStringList explorerDesktopEntryArgv(const QString& exec, const QString& name, const QString& desktopFile) {
    QStringList out;
    for(const QString& arg : splitCommandLine(exec)) {
        // Desktop Entry Specification, "The Exec key": no file is given here, so the file codes vanish; %c/%k are expanded, %i is dropped
        if(arg == QLatin1String("%c")) { out << name; continue; }
        if(arg == QLatin1String("%k")) { out << desktopFile; continue; }
        if(arg.size() == 2 && arg.at(0) == QLatin1Char('%') && arg.at(1) != QLatin1Char('%')) continue;
        QString expanded;
        for(int i = 0; i < arg.size(); ++i) {
            if(arg.at(i) == QLatin1Char('%') && i + 1 < arg.size()) {
                const QChar code = arg.at(++i);
                if(code == QLatin1Char('%')) expanded += QLatin1Char('%');
                else if(code == QLatin1Char('c')) expanded += name;
                else if(code == QLatin1Char('k')) expanded += desktopFile;
                continue;   // any other code inside a word: removed
            }
            expanded += arg.at(i);
        }
        out << expanded;
    }
    return out;
}

}   // namespace PCManFM
