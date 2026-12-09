// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// The icon of the APPLICATION itself (a folder whose blue handle is a penguin's face): the window icon of every window, the logo of the About
// page and the title icon of the file dialog. It is the picture the packages install as share/icons/hicolor/scalable/apps/explorerqt.svg
// (packaging/icons/explorerqt.svg), compiled into the executable as packaging/icons/qt/explorerqt.svg (the same drawing with its clip path
// flattened, because QtSvg skips clip paths), so a window shows the same picture whether or not the icon was installed into an icon theme. The folder / file icons of the icon themes (Fluent, redrawn, Windows) are a different thing and never used here.
#pragma once

#include <QIcon>
#include <QString>

namespace PCManFM {
namespace ExplorerAppIcon {

QString resourcePath();   // ":/appicon/explorerqt.svg"
QIcon icon();             // never null while the Qt SVG icon engine is available

}
}
