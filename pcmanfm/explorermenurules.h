// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Which rows a context menu has, and in which order: ONE table by (place, kind of item), measured on Windows 11 (docs/fidelity/context-menu-matrix.md).
// The table names rows; the menus own the actions (explorercontextmenu.cpp). A row the table names but that has no action for this target (no
// terminal configured, no program to mount an image, ...) is simply not there: a rule never makes a dead row.
#pragma once
#include <QList>
#include <QString>
#include <QStringList>

namespace PCManFM {
namespace ExplorerMenuRules {

enum class Place {
    Folder,         // a common folder, local or on a network share (measured: the same menu)
    Search,         // the results of the search box
    Trash,
    Network,        // the list of servers and shares (network:///): nothing can be created, renamed or removed there
    Computer,       // This PC (only its background; the drives have their own tables, explorercomputermenu.cpp)
    Home,           // the tiles and the recent files of the Home page: references, so no Cut, Delete or Rename
};
enum class Kind {
    File,           // the base: text, document, sound, video, script, link to a file...
    Unassociated,   // one file no program is associated with: "Abrir com" is the default row and there is no "Abrir"
    Files,          // several files that are not all pictures
    Picture,
    Pictures,
    Archive,
    DiskImage,
    Program,        // a binary with the executable bit: "Abrir com" right after "Abrir" (Windows has none)
    Font,
    Folder,
    Folders,
    FolderLink,
    Mixed,          // folders and files
    TrashItem,
    Background,
};
enum class Look { Modern, Classic };

// What the rule needs to know about the selection. Everything comes from what the list already read (no I/O).
struct Facts {
    int files = 0, folders = 0;
    bool trash = false;
    bool link = false;          // one item, a symbolic link
    bool associated = true;     // some program opens this type
    bool archive = false;       // the archiver extracts this type
    bool runnable = false;      // the executable bit is set (opening it runs it, or asks)
    QStringList mimes;          // of the files, one entry per different type
};
Kind kindOf(const Facts& facts);

bool isDiskImage(const QString& mime);
bool isFont(const QString& mime);

// The groups of rows (a separator goes between two groups that have rows). `extended` = the menu of Shift + right click.
const QList<QStringList>& rows(Place place, Kind kind, Look look, bool extended);
// Every line of the table, for the tests: the names it uses must exist and every place must have what it needs.
QStringList allRowNames();

}  // namespace ExplorerMenuRules
}  // namespace PCManFM
