// SPDX-License-Identifier: GPL-2.0-or-later
#include "application.h"
#include "explorertransferdialog.h"
#include "explorerasyncsave.h"
#include "explorerfdcli.h"
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/libfmqt.h>

int main(int argc, char** argv) {
    // ensure that glib integration of Qt is not turned off
    // This fixes #168: https://github.com/lxqt/pcmanfm-qt/issues/168
    qunsetenv("QT_NO_GLIB");

    // `--file-dialog ...` (docs/fidelity/file-dialog-design.md 4.1): runs the common file dialog and exits, BEFORE the Application exists, so it
    // never registers the D-Bus service nor forwards anything to the primary instance (FD-5 fills ExplorerFdCli).
    if(ExplorerFdCli::wantsFileDialog(argc, argv)) {
        return ExplorerFdCli::runFileDialogCli(argc, argv);
    }

    PCManFM::Application app(argc, argv);
    Fm::FileOperation::setDialogFactory(&createExplorerTransferDialog);

    PCManFM::ExplorerAsyncSave::setEnabled(true);   // w28 (B6): settings files are written by a writer thread (flushed at quit); tests keep writing synchronously
    app.init();
    return app.exec();
}
