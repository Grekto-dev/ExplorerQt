// SPDX-License-Identifier: GPL-2.0-or-later
#include "application.h"
#include "explorertransferdialog.h"
#include "explorerasyncsave.h"
#include "explorerfdcli.h"
#include <QByteArray>
#include <QtGlobal>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/libfmqt.h>

// `--help` and `--version` only print text. Without a display (an SSH session, a container) Qt's default xcb platform cannot start and the
// process aborts before QCommandLineParser prints anything, so for those two requests a platform that needs no display is chosen, unless the
// caller chose one. Nothing else changes: the parser, the texts and the language are the ones of the normal start.
static bool onlyAsksForHelpOrVersion(int argc, char** argv) {
    for(int i = 1; i < argc; ++i) {
        const QByteArray arg(argv[i]);
        if(arg == "--") {
            return false;   // the rest are file names
        }
        if(arg == "-h" || arg == "--help" || arg == "--help-all" || arg == "-v" || arg == "--version") {
            return true;
        }
    }
    return false;
}

static void useAPlatformWithoutDisplayForHelp(int argc, char** argv) {
    if(qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")
       && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && onlyAsksForHelpOrVersion(argc, argv)) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
}

int main(int argc, char** argv) {
    // ensure that glib integration of Qt is not turned off
    // This fixes #168: https://github.com/lxqt/pcmanfm-qt/issues/168
    qunsetenv("QT_NO_GLIB");

    // `--file-dialog ...` (docs/fidelity/file-dialog-design.md 4.1): runs the common file dialog and exits, BEFORE the Application exists, so it
    // never registers the D-Bus service nor forwards anything to the primary instance (FD-5 fills ExplorerFdCli).
    if(ExplorerFdCli::wantsFileDialog(argc, argv)) {
        return ExplorerFdCli::runFileDialogCli(argc, argv);
    }

    useAPlatformWithoutDisplayForHelp(argc, argv);

    PCManFM::Application app(argc, argv);
    Fm::FileOperation::setDialogFactory(&createExplorerTransferDialog);

    PCManFM::ExplorerAsyncSave::setEnabled(true);   // w28 (B6): settings files are written by a writer thread (flushed at quit); tests keep writing synchronously
    app.init();
    return app.exec();
}
