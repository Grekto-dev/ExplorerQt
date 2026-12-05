// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerappicon.h"

namespace PCManFM {
namespace ExplorerAppIcon {

QString resourcePath() {
    return QStringLiteral(":/appicon/explorerqt.svg");
}

QIcon icon() {
    return QIcon(resourcePath());
}

}
}
