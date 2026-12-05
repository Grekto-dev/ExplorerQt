// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Opt-in of the ExplorerQt FileChooser portal backend (docs/fidelity/file-dialog-portal.md). QtCore only: no GUI, no D-Bus.
//
// What "on" means: ONE file of the user, `<config home>/xdg-desktop-portal/[<desktop>-]portals.conf`, whose
// `org.freedesktop.impl.portal.FileChooser` line starts with `explorerqt`. The package (or `scripts/portal-system-files.sh`) installs two
// inert files under /usr/share; this module never writes outside the user's config/state directories and never restarts anything.
//
// Facts measured in tools/portal-spike and docs/fidelity/file-dialog-portal-spike.md that this code respects:
//  * the user's portals.conf REPLACES the system one (no merge): the new file starts as a COPY of the one the portal uses now
//    (default=, Secret=, ...), and only the FileChooser line is changed;
//  * the portal reads its configuration only at start: enable()/disable() return `restartHint`, they never restart the portal;
//  * an unknown `explorerqt.portal` makes the portal use the next name of the list: the line is `explorerqt;<previous list>`.
//
// Safety rules (each has a test): a file the user already had is NEVER overwritten without a verified backup; a file changed by anybody after
// our write (SHA-256 differs from the one we recorded) is never edited; symlinked targets are refused (they would be replaced by a regular
// file); everything is written atomically (QSaveFile); two processes serialise on a lock file.
#include <QString>
#include <QStringList>

namespace ExplorerPortalOptIn {

// Every directory the module looks at or writes is here, so a test (or the preferences page) can point it at a sandbox.
struct Dirs {
    QString configHome;       // $XDG_CONFIG_HOME   (default ~/.config)       <- the only place the module writes the portal config
    QStringList configDirs;   // $XDG_CONFIG_DIRS   (default /etc/xdg)
    QString sysConfDir;       // /etc
    QString dataHome;         // $XDG_DATA_HOME     (default ~/.local/share)
    QStringList dataDirs;     // $XDG_DATA_DIRS     (default /usr/local/share:/usr/share)
    QString dataDir;          // /usr/share
    QStringList serviceDirs;  // session bus service directories (data home, data dirs, /usr/share: dbus-1/services)
    QString portalDir;        // where the portal reads *.portal: /usr/share/xdg-desktop-portal/portals (1.20 reads only this one)
    QString stateDir;         // $XDG_STATE_HOME/explorerqt/portal-optin    <- backup + record of what we wrote
    QStringList desktops;     // XDG_CURRENT_DESKTOP, lower case, split at ':'

    // From the environment. With EXPLORER_TEST_HOOKS builds only: EXPLORERQT_PORTAL_SYSROOT=<dir> moves the fixed /etc and /usr/share
    // (and the portal/service lookup) below <dir>, so a test never needs the real ones.
    static Dirs fromEnvironment();
};

constexpr const char* kPortalName = "explorerqt";                                  // name of explorerqt.portal (without suffix)
constexpr const char* kBusName = "org.freedesktop.impl.portal.desktop.explorerqt";
constexpr const char* kFileChooserKey = "org.freedesktop.impl.portal.FileChooser";
constexpr const char* kRestartCommand = "systemctl --user restart xdg-desktop-portal";

enum class Mode {
    Disabled,          // no record of ours (the portal behaves as before)
    Enabled,           // our record exists and the file still has exactly the bytes we wrote
    ModifiedByOthers,  // our record exists, the file does not match the hash we wrote: we refuse to touch it
    Stale,             // our record exists but the file is back to what it was before (or gone): nothing of ours is active
};

// The files the package/the script put under /usr/share. All three must be there, and the backend must exist, for the opt-in to work.
struct Health {
    bool portalFile = false;     // <portalDir>/explorerqt.portal
    bool serviceFile = false;    // <serviceDirs>/org.freedesktop.impl.portal.desktop.explorerqt.service
    bool backendExecutable = false;  // the program named by Exec= in that .service
    QString portalPath, servicePath, backendPath;
    bool ok() const { return portalFile && serviceFile && backendExecutable; }
};

struct Status {
    Mode mode = Mode::Disabled;
    Health health;
    QString effectiveConf;     // the file the portal uses today (first hit of the documented search order), empty when none
    QString targetConf;        // the file we edit (or would edit) in the user's config directory
    QString recordedTarget;    // from our record, when there is one
    bool baseSourceChanged = false;  // Enabled, and the system file we copied from has changed since
    QString problem;           // stable code when something is wrong, else empty (see Result::code)
    QString profile;           // profile of the app that turned the option on (valid name) or empty: the dialog of the other apps uses it
};

enum class Outcome { Done, NoChange, Refused, Error };

// `code` is a stable identifier (tests and the preferences page translate it); `detail` carries paths/values, never a sentence.
//   Done:      enabled, disabled
//   NoChange:  already-enabled, not-enabled, forgotten
//   Refused:   files-not-installed, modified-by-others, target-is-symlink, target-unreadable, target-too-large, config-dir-not-a-directory,
//              file-chooser-none, no-record, stale-record, busy
//   Error:     backup-failed, write-failed, state-write-failed, state-corrupt, restore-failed
struct Result {
    Outcome outcome = Outcome::Error;
    QString code;
    QString detail;
    QString path;          // the file written / restored / removed, when any
    bool restartNeeded = false;   // true when the portal must be restarted for the change to take effect
};

// Search order of the portal (portals.conf(5), measured with `xdg-desktop-portal -v`): for each location [config home, config dirs, /etc,
// data home, data dirs, /usr/share] and in it each `<desktop>-portals.conf` (desktops in XDG_CURRENT_DESKTOP order) and then `portals.conf`.
QStringList searchOrder(const Dirs& dirs);
QString effectiveConf(const Dirs& dirs);  // first existing file of searchOrder(), or empty

Status status(const Dirs& dirs);
// `profile`: name of the profile of the app that turns the option on, recorded so that the dialog opened for OTHER applications reads the same
// settings.conf (icon theme, light/dark, language). An invalid name (see isValidProfileName) is not recorded: the dialog then uses the default
// profile, as before. Empty = nothing recorded.
Result enable(const Dirs& dirs, const QString& profile = QString());
// Migration of an option that was turned on before the profile was recorded (and the way to change it later): writes ONLY the profile into our
// record. portals.conf, the backup and every hash stay exactly as they are. Refused (nothing written) without a live record of ours.
//   Done: profile-updated   NoChange: already-enabled (same profile already recorded)   Refused: invalid-profile, no-record, not-enabled (stale record)
//   Error: state-corrupt, state-write-failed, busy. A record whose portals.conf was changed by others is still updated: that file is not touched.
Result setProfile(const Dirs& dirs, const QString& profile);
// What the BACKEND reads at every request (read only; a regular file only; never a lock, never a write): the recorded profile, or an empty string
// when there is no record, it is unreadable/corrupt or the name is not valid.
QString recordedProfile(const Dirs& dirs);
// The names the app accepts for --profile, stricter on the edges: 1..64 of [A-Za-z0-9_-], not starting with '-' (the value must never look like an
// option), nothing else (no '/', '..', blank, newline).
bool isValidProfileName(const QString& name);
Result disable(const Dirs& dirs);
// Drops our record (and the backup) WITHOUT touching the portals.conf: for ModifiedByOthers / Stale after the user took care of the file.
Result forget(const Dirs& dirs);

// Pure helpers (exposed for tests).
// New text of a portals.conf with the FileChooser line made `explorerqt;<previous>`; empty QByteArray + `*error` set when refused
// (file-chooser-none). `previous` of the line (or, without it, of `default=`) is kept after our name; none of them: `gtk;`.
QByteArray withFileChooser(const QByteArray& text, QString* error);
QString codeText(const QString& code);   // one plain sentence per code, for command line use; pt-BR source, translated through the "ExplorerPortalOptIn" catalogue when the process has one installed
// The same sentence in English, whatever catalogue is installed: what the command line (explorerqt-portal) prints, since English is the default
// language of the app and the command line has no translator. An unknown code is returned as it is.
QString codeTextEnglish(const QString& code);

}  // namespace ExplorerPortalOptIn
