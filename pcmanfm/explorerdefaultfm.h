// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// "Gerenciador de arquivos padrão" (Preferences > Outros aplicativos): make ExplorerQt the application the system opens folders with, or put the
// previous one back (docs/fidelity/default-file-manager.md). QtCore + GIO, no GUI.
//
// What it writes (USER level only: never sudo/pkexec, never /usr or /etc):
//  * `<config home>/mimeapps.list`, through g_app_info_set_as_default_for_type for each type in kTypes (inode/directory). GLib writes the type in
//    [Default Applications] AND appends the application to [Added Associations]; it rewrites the whole file (comments are lost).
//  * the record of what was there before: `<state home>/explorerqt/default-fm-backup.json` (the whole old file, the old lines of the type in the
//    three groups, the application that was the default before and whether the entry was explicit, and the hash of the file after our change).
// Rules (each one has a test in tests/defaultfm):
//  * nothing is written until the user asks; the record is written BEFORE the system file and the system file is put back if the change did not
//    take effect (a desktop-specific `<desktop>-mimeapps.list` with a higher priority; GIO error);
//  * the state shown is the one GIO resolves (g_app_info_get_default_for_type), not a setting of ours;
//  * revert: when the file is still exactly what GLib wrote, the old file comes back BYTE FOR BYTE (or the file is removed when there was none);
//    otherwise only OUR lines of the type are edited (the entry we created is REMOVED, never replaced by "the current app"); a type whose default
//    is no longer ExplorerQt (another program changed it) is NOT touched and is reported; a previous application that is gone is not written back;
//  * a read-only mimeapps.list, a symlinked one (GLib would replace the link by a regular file), an unwritable directory: refused, nothing changed.
//  * the ExplorerQt launcher (`<desktop file name>.desktop`) must exist and its program must exist: a copy run from a build tree has neither.
#include <QString>
#include <QStringList>

namespace ExplorerDefaultFm {

// The MIME types a default file manager is chosen for. inode/directory only: ExplorerQt has no saved-search handler, and its launcher declares
// inode/directory alone.
extern const char* const kTypes[];   // null-terminated
constexpr const char* kFolderType = "inode/directory";

// Where the module looks and writes. The mimeapps.list path follows GLib (g_get_user_config_dir), which reads the environment once: tests set the
// environment before the first GLib call, then only the state directory and the application id are injected.
struct Environment {
    QString mimeappsPath;   // <config home>/mimeapps.list
    QString stateDir;       // $XDG_STATE_HOME/explorerqt   <- default-fm-backup.json and the lock
    QString appId;          // "<desktop file name>.desktop" of this application (explorerqt.desktop)
    static Environment fromEnvironment();
};

struct AppRef {
    QString id;           // "x.desktop", empty = none
    QString name;         // read from the .desktop NOW (localized); empty when it is not installed
    bool installed = false;
    bool valid() const { return !id.isEmpty(); }
};

enum class State {
    NotInstalled,    // no usable launcher of ExplorerQt: nothing can be set (problem says why)
    NotDefault,      // another application (or none) is the default for folders
    DefaultSetHere,  // ExplorerQt is the default and the record of the previous one exists: it can be reverted
    DefaultOutside,  // ExplorerQt is the default but not through this module: nothing to revert
};

struct Status {
    State state = State::NotDefault;
    QString problem;      // NotInstalled: "no-desktop-file" | "exec-missing" (detail = the program)
    QString detail;
    AppRef self;          // the launcher of ExplorerQt
    AppRef current;       // what GIO answers now for inode/directory
    AppRef previous;      // from the record (DefaultSetHere): the application that was the default before
    bool previousExplicit = false;   // it was written in [Default Applications] (else it was the system's own choice)
    bool staleRecord = false;        // NotDefault but a record exists: another program changed the default after us
    QString mimeappsPath;
};

Status status(const Environment& env);

enum class Outcome { Done, NoChange, Refused, Error };

// `code` is a stable identifier (the page translates it); `detail` carries a path/name/message, never a sentence.
//   Done:     set, reverted, reverted-partly (notRestored lists the types whose default belongs to another program now)
//   NoChange: already-default, no-record, changed-by-others (every type was changed by another program: the record is dropped)
//   Refused:  not-installed (detail = problem code), mimeapps-readonly, mimeapps-symlink, mimeapps-not-file, mimeapps-too-large, config-dir-unwritable,
//             busy (another process is changing it), record-unreadable
//   Error:    backup-failed, gio-failed (detail = GIO message), overridden (detail = the files that win), write-failed
struct Result {
    Outcome outcome = Outcome::NoChange;
    QString code;
    QString detail;
    QStringList notRestored;
    bool ok() const { return outcome == Outcome::Done; }
};

Result setAsDefault(const Environment& env);
Result revert(const Environment& env);

// Pure text helpers (tested on their own): the lines of a mimeapps.list.
namespace MimeappsText {
// Raw value (after the `=`, trimmed) of the LAST `key` in `group`; null when there is none.
QString value(const QByteArray& file, const QString& group, const QString& key, bool* found = nullptr);
// A copy with `key` of `group` set (value) or removed (value null). Every other byte stays; a missing group is appended.
QByteArray with(const QByteArray& file, const QString& group, const QString& key, const QString& value, bool remove);
QStringList ids(const QString& rawList);   // "a.desktop;b.desktop;" -> [a.desktop, b.desktop]
}

}  // namespace ExplorerDefaultFm
