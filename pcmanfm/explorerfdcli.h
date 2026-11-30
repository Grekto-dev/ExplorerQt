// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// `explorerqt --file-dialog open|open-multiple|save|folder [options]`: the CLI of the common file dialog (docs/fidelity/file-dialog-design.md 4.1).
//
//   --title T  --dir D  --name N  --filter "Text (*.txt *.md);;All (*)"  --selected-filter F  --default-suffix txt
//   --no-confirm-overwrite  --hide-filter-details  --accept-label L  --parent-xid N  --print0 | --json
//
// Output: one path per line (--print0: NUL separated; --json: {"accepted":true,"files":[...],"filter":"..."}).
// Exit code: 0 = accepted, 1 = cancelled, 2 = usage error. No side effects: no main window, no history, no primary-instance lookup.
//
// L0 SCAFFOLD (batch FD-5 fills explorerfdcli.cpp): runFileDialogCli() only reports "not implemented" and returns UsageError.
//
// ENTRY POINT (FD-5 owns it, the hook is already in place): pcmanfm/pcmanfm.cpp main() calls
//     if(ExplorerFdCli::wantsFileDialog(argc, argv)) return ExplorerFdCli::runFileDialogCli(argc, argv);
// BEFORE `PCManFM::Application app(argc, argv)`. That is earlier than parseCommandLineArgs() in application.cpp and earlier than the
// Application constructor, which registers the D-Bus service `org.grekto.ExplorerQt` and forwards the command line to the primary
// instance: the file dialog mode never touches either. (application.cpp needs NO hunk.) Consequence for FD-5: runFileDialogCli(argc, argv)
// must create its own QApplication and give it the app's look (ProxyStyle, ExplorerDialogSkin::install, ExplorerMessageBoxFilter, translations,
// ExplorerFd::setEnvironment); the overload taking a QStringList runs in an ALREADY existing QApplication (tests drive that one).
#include <QByteArray>
#include <QString>
#include <QStringList>

namespace ExplorerFdCli {

enum ExitCode { Accepted = 0, Cancelled = 1, UsageError = 2 };

enum class Mode { Open, OpenMultiple, Save, Folder };
enum class OutputFormat { Lines, Print0, Json };

struct Request {
    Mode mode = Mode::Open;
    QString title, dir, name, filter, selectedFilter, defaultSuffix, acceptLabel;
    bool noConfirmOverwrite = false;
    bool hideFilterDetails = false;
    qulonglong parentXid = 0;
    OutputFormat format = OutputFormat::Lines;
};

struct Parsed {
    bool ok = false;
    Request request;
    QString error;      // one line, for stderr, when !ok
};

// Argv WITHOUT argv[0]; the first element is "--file-dialog" (or "--file-dialog=<mode>"). Limits on length / count are part of the contract.
Parsed parseArguments(const QStringList& args);

// True when argv contains `--file-dialog` before a bare `--`. Cheap, no Qt object is created.
bool wantsFileDialog(int argc, char** argv);

// Bytes written to stdout for a finished dialog (cancelled: empty for Lines / Print0, {"accepted":false,...} for Json).
QByteArray formatResult(const Request& request, bool accepted, const QStringList& files, const QString& selectedFilter);

// Runs inside an existing QApplication; returns the exit code and writes stdout / stderr itself.
int runFileDialogCli(const QStringList& args);

// Process entry (see ENTRY POINT): creates the QApplication, runs, returns the exit code.
int runFileDialogCli(int& argc, char** argv);

}  // namespace ExplorerFdCli
