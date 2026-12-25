// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The context-menu actions that belong to one kind of file: mount a disk image, install a font for this user. Neither asks for administrator rights
// and neither works on the GUI thread (a program of the system, a copy job).
#pragma once
#include <QString>
#include <libfm-qt6/core/filepath.h>

class QWidget;

namespace PCManFM {
namespace ExplorerFileActions {

// "Montar": the disk image mounter of the desktop (gnome-disk-image-mounter: read-only, through udisks, the image appears as a drive). No program, no row.
bool canMountImages();
void mountImage(QWidget* parent, const QString& path);

// "Instalar": copies the font to the fonts folder of the user (of a link, the font it leads to). False for a file that is already there.
QString userFontsDir();
bool canInstallFont(const Fm::FilePath& font);
void installFont(QWidget* parent, const Fm::FilePath& font);

}  // namespace ExplorerFileActions
}  // namespace PCManFM
