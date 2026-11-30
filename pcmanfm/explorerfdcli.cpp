// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfdcli.h"

#include <cstdio>
#include <cstring>

// L0 SCAFFOLD (batch FD-5 fills this file).

namespace ExplorerFdCli {

Parsed parseArguments(const QStringList&) {
    Parsed p;
    p.ok = false;
    p.error = QStringLiteral("--file-dialog: not implemented");
    return p;
}

bool wantsFileDialog(int argc, char** argv) {
    for(int i = 1; i < argc; ++i) {
        if(std::strcmp(argv[i], "--") == 0) {
            return false;
        }
        if(std::strcmp(argv[i], "--file-dialog") == 0 || std::strncmp(argv[i], "--file-dialog=", 14) == 0) {
            return true;
        }
    }
    return false;
}

QByteArray formatResult(const Request&, bool, const QStringList&, const QString&) { return QByteArray(); }

int runFileDialogCli(const QStringList&) {
    std::fputs("explorerqt: --file-dialog: not implemented\n", stderr);
    return UsageError;
}

int runFileDialogCli(int&, char**) {
    std::fputs("explorerqt: --file-dialog: not implemented\n", stderr);
    return UsageError;
}

}  // namespace ExplorerFdCli
