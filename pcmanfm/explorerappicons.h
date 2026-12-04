// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The icon of a file follows the application the user chose to open its type with, as in the Windows file manager (docs/fidelity/app-file-icons.md,
// measured in the reference VM): the icon of the default application REPLACES the icon of the type (no badge, no page under it); a type with no
// application (or with an application that is gone) keeps the generic icon of the current theme; folders, drives, shortcuts, programs and desktop
// entries are never touched, and a picture or video thumbnail stays what libfm made.
//
// The same answer feeds the application name that follows the label of the type in the Type column (appNameFor).
//
// The cost is paid once per MIME TYPE, never per file:
//   * the default application of a type (g_app_info_get_default_for_type: ~65 us a call) is resolved in ONE batch on a worker thread, for every type
//     the views have asked about since the last batch (a folder of 50 000 files has a few dozen types);
//   * the answer (the application's icon spec: its candidate files in the SYSTEM icon theme, found by walking that theme's directories once) is cached
//     by MIME type; the pixmaps are decoded at the first paint of each size and cached in the icon;
//   * the GUI thread only does a hash lookup per painted row. A type that is not resolved yet paints the generic icon and the views are told to repaint
//     (Notifier::changed) when the batch lands.
// The cache follows the user's choices with nothing polled: ONE set of GFileMonitors (the shared inotify of GIO, so no new inotify instance) on
// mimeapps.list and on the applications directories re-resolves the known types, coalesced, and only repaints when an icon really changed.
#include <QIcon>
#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>

namespace Fm { class FileInfo; }

namespace PCManFM {
namespace ExplorerAppIcons {

class Notifier : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
Q_SIGNALS:
    void changed();        // some type got another icon (or its first one): the views repaint the icon column
    void namesChanged();   // some type got another application NAME (or its first one): the Type column and the order by it follow
    // mimeapps.list or an applications directory changed (same watchers, same 400 ms coalescing window as the icon re-resolution): whoever shows
    // the default application of a type (Preferences > Other apps > Default file manager) reads it again. Emitted even when no icon changed.
    void associationsChanged();
};

// The application icon of `info`'s type, or a null icon when the file keeps the icon of its type (not eligible, no application, not resolved yet).
QIcon forFile(const Fm::FileInfo& info);

// The name of the default application of `info`'s type as its .desktop file says it (Name=, translated by the system), or an empty string when the
// file keeps the plain label of its type (not eligible, no application, not resolved yet). The Type column adds it to the label of the type, as the
// Windows file manager does for an application that registers a description for its types (\"AVI Video File (VLC)\", measured in the reference VM:
// docs/fidelity/app-file-icons.md, part 3). Same eligibility, same once-per-type cache and same watchers as forFile: nothing is asked per file.
QString appNameFor(const Fm::FileInfo& info);

// The thumbnail of a VIDEO whose type has an application icon, as the reference draws it for a classic program: the picture at its own size,
// centred, with the application's icon as a stamp on its lower right corner (a 16 px icon up to a 64 px picture, 24 up to 128, 48 beyond: the
// frames the Windows file manager picked for the medium / large / extra large views). A null icon: not a video, no application icon yet; the caller
// draws the thumbnail as before (pictures never get a stamp).
QIcon stampThumbnail(const Fm::FileInfo& info, const QImage& thumbnail);

// One per process; created with the first forFile call (or here), lives as long as the application.
Notifier* notifier();

// The name of the icon theme of the desktop. Remembered before the application installs its own generated theme (ExplorerIcons::installTheme) so
// that the icons of other programs come from the user's theme, not from ours. Names starting with "win11-" are ours and are ignored.
void rememberSystemTheme(const QString& themeName);

#ifdef EXPLORER_TEST_HOOKS
void setEnabledForTests(bool on);                 // false: forFile answers a null icon (the same binary, with and without the feature)
void resetForTests();                             // forget every type and answer; keeps the watchers
void setSystemThemeForTests(const QString& name);
void setInvalidateDelayMsForTests(int ms);        // coalescing window of the watcher events (default 400)
int resolutionCountForTests();                    // g_app_info_get_default_for_type calls since the start of the process
int batchCountForTests();                         // worker batches started
int pendingForTests();                            // types waiting for a batch or in flight
int watchCountForTests();                         // GFileMonitors the singleton holds
QStringList watchedDirsForTests();                // the existing directory every monitor's inotify watch sits on (never a missing one: GIO would poll it)
QStringList waitingForTests();                    // "<existing ancestor>/<name>" of the directories that do not exist yet and are waited for
int knownTypesForTests();
bool ineligibleForTests(const QString& mimeName); // the types that never get an application icon
void invalidateForTests();                        // what a watcher event does, without the delay
// What the index.theme reader makes of a file: one "rel|size|scale|min|max|threshold|type" per application directory (in lookup order), then one
// "inherits:<name>" per parent theme. Empty list: no file / no keys. (tests/appicons compares it with the first reader, kept there as the reference)
QStringList parseIndexThemeForTests(const QString& path);
#endif

}   // namespace ExplorerAppIcons
}   // namespace PCManFM
