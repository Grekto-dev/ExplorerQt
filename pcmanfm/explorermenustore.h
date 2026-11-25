// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Persistence of the context-menu customisation: one JSON file in the profile's configuration directory
// (<config>/win11-explorer-qt/<profile>/context-menu.json), written atomically (QSaveFile) with the previous file kept as .bak.
// Reading is tolerant: a missing, oversized, malformed or invalid file gives the factory menu plus a warning, never an exception and
// never a menu without its standard entries. The broken file is left in place until the user saves again (then it becomes the .bak).
#include "explorermenuconfig.h"

namespace PCManFM {
namespace ExplorerMenuStore {

struct LoadResult {
    ExplorerMenuConfig::Config config;   // always usable and normalised
    QStringList warnings;                // pt-BR, for a banner / the log
    bool exists = false;
    bool corrupt = false;                // the file existed but was not used (config is the factory menu)
};

// Identity of the file's content at this moment: lets the editor notice that another window/process rewrote it meanwhile.
struct Fingerprint {
    bool exists = false;
    qint64 size = -1;
    QByteArray hash;                                    // SHA-256 of the content
    bool operator==(const Fingerprint&) const = default;
};
Fingerprint fingerprint(const QString& path);
// The file read ONCE: the configuration the application uses AND the fingerprint of the very bytes it was made from (the editor registers the latter
// as "what I opened"; two separate reads would let a write in between be registered as already seen). Also refreshes the shared cache.
struct Snapshot {
    LoadResult load;
    Fingerprint fingerprint;
};
Snapshot snapshot();

QString filePath();                                     // the override, else the active profile's file
void setFilePathOverride(const QString& path);          // tests; empty restores the default
LoadResult load(const QString& path);
bool save(const QString& path, const ExplorerMenuConfig::Config& config, QString* error = nullptr);

// The configuration the menus use. Cached; re-read when the file's size or time changes (so every window follows an Apply at once).
const ExplorerMenuConfig::Config& current();
QStringList currentWarnings();
bool currentFileCorrupt();
// Normalises, validates, writes the file and updates the cache. False (with `error`) leaves everything as it was.
// `written` (optional) receives the fingerprint of the bytes that were written.
bool setCurrent(const ExplorerMenuConfig::Config& config, QString* error = nullptr, Fingerprint* written = nullptr);
void invalidate();                                      // forget the cache (next current() re-reads)
bool isCustomized();                                    // current() differs from the factory menu

}  // namespace ExplorerMenuStore
}  // namespace PCManFM
