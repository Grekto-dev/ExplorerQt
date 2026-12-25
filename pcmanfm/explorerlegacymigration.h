// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
//
// First-run migration of the data of the app's former name ("win11-explorer-qt") to ExplorerQt's own folders. COPY ONLY: the old folders are never
// moved, changed or deleted (the previous build may still be installed and keeps using them). The copy is idempotent (nothing happens once the new
// folder exists), never overwrites, does not follow symbolic links inside the tree, keeps the permission bits of every file (home.conf is 0600; the
// setuid / setgid / sticky bits are not carried over) and lands in a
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
    int failed = 0;        // copies / folders that could not be made (a subset of what `skipped` tells)
    QStringList skipped;   // human readable reasons (symlinks, special files, copy errors, over budget)
    QStringList notes;     // things that were done but worth saying: a root that is a symbolic link was followed, a name that is not UTF-8 was copied as it is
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
// (the thumbnail/menu caches under ~/.cache are regenerated, not migrated). `maxBytes` bounds the TOTAL bytes copied by one call (config and data
// together): a file that would go past it is skipped (and listed in `skipped`) while the rest is still copied.
// A source folder that is itself a symbolic link (a dotfiles manager) is followed ONCE when its target is a folder of the user; links inside the
// tree are never followed. The temporary folder is made by mkdtemp next to the destination, so a name planted beforehand is never used.
Report migrate(const Roots& roots, qint64 maxBytes = Q_INT64_C(256) * 1024 * 1024);
// For a process that is not the application (the file dialog of other programs) and is about to create the folder of the profile: migrate() leaves an
// existing folder alone, so the settings of the former name are brought over first or never. The configuration only: the data is left for the
// application, which looks at each of the two by itself. True when something was copied; one lstat() when the folder exists.
bool migrateConfigBeforeFirstWrite();
// Writes what happened to the log: one line (qInfo) when something was copied, and the skipped / failed items (qWarning, at most 20 lines).
void logReport(const Report& report);

// The Roots of the running user (QStandardPaths::ConfigLocation / GenericDataLocation).
Roots currentRoots();

} // namespace ExplorerLegacyMigration
} // namespace PCManFM
