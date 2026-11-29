// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// First-run migration of the data of the app's former name ("win11-explorer-qt") to ExplorerQt's own folders. COPY ONLY: the old folders are never
// moved, changed or deleted (the previous build may still be installed and keeps using them). The copy is idempotent (nothing happens once the new
// folder exists), never overwrites, does not follow symbolic links, keeps the permission bits of every file (home.conf is 0600) and lands in a
// private temporary sibling first that is renamed into place, so a crash half way never leaves a partial "new" folder.
#pragma once

#include <QString>
#include <QStringList>

namespace PCManFM {
namespace ExplorerLegacyMigration {

struct Roots {
    QString configHome;   // XDG_CONFIG_HOME   (~/.config)
    QString dataHome;     // XDG_DATA_HOME     (~/.local/share)
};

struct Report {
    bool configCopied = false;
    bool dataCopied = false;
    int files = 0;
    qint64 bytes = 0;
    QStringList skipped;   // human readable reasons (symlinks, special files, copy errors, over budget)
};

// Names (single source for the code, the tests and docs/ORIGIN.md).
const char* oldName();    // "win11-explorer-qt"
const char* newName();    // "explorerqt"
const char* oldOrgName(); // "Grekto"

// True for the desktop ids that ARE this application: the current one and the former one (when the previous build is still installed and the
// user's default folder handler is its entry, a folder opened from the desktop must not be handed to "another file manager").
bool isOwnDesktopId(const char* desktopId);

// Copies, when `<configHome>/explorerqt` does not exist and `<configHome>/win11-explorer-qt` does:
//   config: <configHome>/win11-explorer-qt/**  and  <configHome>/Grekto/win11-explorer-qt/** (transfer-dialog.conf) -> <configHome>/explorerqt/**
// and, when `<dataHome>/explorerqt` does not exist:
//   data:   <dataHome>/Grekto/win11-explorer-qt/** (the downloaded Windows icon cache) and <dataHome>/win11-explorer-qt/** -> <dataHome>/explorerqt/**
// (the thumbnail/menu caches under ~/.cache are regenerated, not migrated). `maxBytes` bounds each copy; a bigger tree is left where it is.
Report migrate(const Roots& roots, qint64 maxBytes = Q_INT64_C(256) * 1024 * 1024);

// The Roots of the running user (QStandardPaths::ConfigLocation / GenericDataLocation).
Roots currentRoots();

} // namespace ExplorerLegacyMigration
} // namespace PCManFM
