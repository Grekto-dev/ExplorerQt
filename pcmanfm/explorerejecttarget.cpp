// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerejecttarget.h"

namespace PCManFM {
namespace ExplorerEjectTarget {

Target ofSelection(const QList<ExplorerDriveEntry>& selected) {
    Target t;
    t.drives = selected;
    t.onMedia = !selected.isEmpty();
    bool allEject = !selected.isEmpty(), allDisconnect = !selected.isEmpty();
    for(const ExplorerDriveEntry& e : selected) {
        allEject = allEject && e.canEject && !e.canDisconnect;
        allDisconnect = allDisconnect && e.canDisconnect;
    }
    t.ejectable = allEject;
    t.disconnectable = allDisconnect;
    return t;
}

Target ofFolder(const QList<ExplorerDriveEntry>& entries, const Fm::FilePath& folder) {
    Target t;
    if(!folder) return t;
    const ExplorerDriveEntry* best = nullptr;
    int bestLength = -1;
    bool bestIsRoot = false;
    for(const ExplorerDriveEntry& e : entries) {
        if(e.system || !e.mounted || e.uri.isEmpty()) continue;
        const Fm::FilePath root = Fm::FilePath::fromUri(e.uri.toUtf8().constData());
        if(!root) continue;
        const bool same = root == folder;
        if(!same && !root.isParentOf(folder)) continue;
        const int length = int(qstrlen(root.toString().get()));   // the deepest root is the drive the folder is really on
        if(length > bestLength) { best = &e; bestLength = length; bestIsRoot = same; }
    }
    if(!best) return t;
    // only drives that are removable media or network mounts count as "media": a fixed disk mounted under /media is not one
    const bool media = best->canEject || best->canDisconnect || best->kind == ExplorerDriveEntry::Removable || best->kind == ExplorerDriveEntry::Optical
                       || best->kind == ExplorerDriveEntry::Network;
    if(!media) return t;
    t.drives << *best;
    t.onMedia = true;
    t.atRoot = bestIsRoot;
    t.ejectable = best->canEject && !best->canDisconnect;
    t.disconnectable = best->canDisconnect;
    return t;
}

}  // namespace ExplorerEjectTarget
}  // namespace PCManFM
