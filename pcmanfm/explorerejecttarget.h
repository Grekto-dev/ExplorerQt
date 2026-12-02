// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Which drive(s) "Ejetar" of the command bar acts on, from the drive entries of a computer source (GIO volumes/mounts, or a fake in the tests):
//   * Este Computador: the drive(s) selected on the page;
//   * a folder: the drive whose root is the folder or contains it (the longest root wins).
// Pure: no widgets, no GIO. The decision "can the system eject it" is the entry's canEject / canDisconnect (g_volume_can_eject, g_mount_can_eject,
// network mount); nothing here mounts, unmounts or ejects.
#pragma once

#include "explorercomputerpage.h"

#include <libfm-qt6/core/filepath.h>

#include <QList>

namespace PCManFM {
namespace ExplorerEjectTarget {

struct Target {
    QList<ExplorerDriveEntry> drives;   // the drive(s) the action would take (all of them eject / disconnect)
    bool ejectable = false;             // every one of them can be ejected (and there is at least one)
    bool disconnectable = false;        // every one of them is a network mount that can be disconnected
    bool onMedia = false;               // the folder is on (or inside) a drive that is not the system one; Este Computador: something is selected
    bool atRoot = false;                // the folder is the root of that drive
};

// Este Computador: `selected` = the entries of the selected tiles.
Target ofSelection(const QList<ExplorerDriveEntry>& selected);
// A folder: `entries` = all the entries of the source. The system volume (ExplorerDriveEntry::system) and entries without a root are never a target.
Target ofFolder(const QList<ExplorerDriveEntry>& entries, const Fm::FilePath& folder);

}  // namespace ExplorerEjectTarget
}  // namespace PCManFM
