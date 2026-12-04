# Default file manager (button in Preferences) — design, limits, proofs

Author: Grekto · wave 49 · branch `phase8/w49-defaultfm` · request: "um botão nas preferências pra definir o explorer como app padrão do sistema ou reverter" (a button in the preferences to set explorer as the system's default app, or revert).
Convention: **PROVEN** = a test exists that runs and passes (`tests/defaultfm/tst_defaultfm.cpp`, slot name between backticks) · **INFERRED** = my own deduction.

## 1. Decision

The installer still **does not touch** MIME (`docs/INSTALL.md`, `.deb` without maintainer scripts). The button is the only path that writes `mimeapps.list`; it is **opt-in** (nothing is written until the click + confirmation, Cancel is the box default) and **reversible**, like the file portal (`file-dialog-portal.md`): user level only (`~/.config`, `~/.local`), never `sudo`/`pkexec`, never `/usr` or `/etc`.

Where: Preferences › **Outros aplicativos** (Other applications), group **Gerenciador de arquivos padrão** (Default file manager), at the top of the page (`ExplorerDefaultFmBox`, `pcmanfm/explorerdefaultfmbox.*`; the GUI-free logic is in `pcmanfm/explorerdefaultfm.*`). It acts immediately, without waiting for OK, like Language and the portal.

## 2. What it writes and where

| Who | What | Where |
|---|---|---|
| `g_app_info_set_as_default_for_type` (GIO) | `inode/directory=explorerqt.desktop` in `[Default Applications]` **and** the id appended to `[Added Associations]` (GLib rewrites the whole file: comments are lost) | `$XDG_CONFIG_HOME/mimeapps.list` |
| the module, **before** calling GIO | a record of the previous state (`default-fm-backup.json`, mode 0600): the whole file (base64), the `inode/directory` lines in the three groups, who the effective default was and whether the entry was explicit, the SHA-256 before/after | `$XDG_STATE_HOME/explorerqt/` (`~/.local/state/explorerqt/`) |

Types: only **`inode/directory`** (`kTypes`). The ExplorerQt `.desktop` declares only that one; `application/x-gnome-saved-search` (saved search) and `x-directory/normal` (old name) are not served by the app, so they are not touched. The launcher id comes from `QGuiApplication::desktopFileName()` + `.desktop` (`explorerqt.desktop`, what the installer writes to `~/.local/share/applications/`).

## 3. Reverting

1. File still **identical to what GLib wrote** (the record's SHA-256): the old file comes back **byte for byte**; if it did not exist, the file is **removed**. **PROVEN** `settingWithoutAnEntryAndRevertingRemovesWhatWasCreated`, `withoutAMimeappsListAtAllTheFileIsRemovedAgain`, `anExplicitEntryComesBackExactly`, `twoRoundTripsLeaveNoResidue` (diff of the whole tree = empty).
2. File **changed afterwards** by another program: only the ExplorerQt lines are edited (line by line, the rest stays): the entry we created is **removed** (it does not become "the current app"); the id leaves `[Added Associations]` unless it was already there; the old record in `[Removed Associations]` comes back. **PROVEN** `aFileEditedAfterwardsKeepsTheEditAndLosesOnlyOurLines` (with and without a previous entry), `aRecordWithoutTheAfterHashStillReverts`.
3. Previous application **uninstalled**: the entry is removed, not written back. **PROVEN** `aPreviousApplicationThatIsGoneIsNotWrittenBack`.
4. **Another program changed the default** afterwards (it is no longer ExplorerQt): nothing is overwritten; a message says who the default is now; the record is discarded (nothing of ours is active). **PROVEN** `whenAnotherProgramChangedTheDefaultNothingIsOverwritten`, `whenOurDefaultIsStillThereButTheRecordIsStaleSettingAgainStartsFresh`.
5. Unreadable record: refuses without guessing (`anUnreadableRecordIsNotGuessedAt`). Two processes: `QLockFile`.

## 4. Refusals (nothing changes, the reason appears in a box)

| Case | Code | Why it is refused |
|---|---|---|
| read-only `mimeapps.list` | `mimeapps-readonly` | measured: GLib **replaces it by rename** (it becomes 0600) despite the `chmod a-w`; the `a-w` is a "do not touch" from the user. **PROVEN** `aReadOnlyMimeappsListIsRefusedWithItsReason` |
| `mimeapps.list` is a symbolic link (dotfiles) | `mimeapps-symlink` | measured: GLib replaces the link with a regular file. **PROVEN** `aSymlinkedMimeappsListIsNotReplacedByAFile` |
| folder without write permission / not a regular file / too large | `config-dir-unwritable`, `mimeapps-not-file`, `mimeapps-too-large` | `aFolderWithoutWritePermissionIsRefused` |
| `<desktop>-mimeapps.list` with `inode/directory` (higher priority than `mimeapps.list`) | `overridden` | measured: the choice would not take effect; the module checks the **effective** default after writing and undoes the attempt. **PROVEN** `aHigherPriorityFileUndoesTheAttempt` |
| no ExplorerQt launcher, or its program does not exist (copy running from the build / portable) | `not-installed` | button **disabled** with the hint. **PROVEN** `aCopyWithoutALauncherCannotBeSetAsTheDefault`, `aLauncherWhoseProgramIsGoneCannotBeSetEither`, `withoutALauncherTheButtonIsDisabledWithAHint` |

GIO failure: `gio-failed` (GLib message), the attempt is undone. Failure to store the record: `backup-failed`, and **nothing** is changed.

## 5. The state comes from the system

The button reads `g_app_info_get_default_for_type("inode/directory")` (what the other programs see), not a setting: when the page opens, after each action, and when `mimeapps.list` or the `.desktop` files change. The observation reuses the **single watcher** of `ExplorerAppIcons` (GFileMonitor over `mimeapps.list` and `applications/`, 400 ms window): it gained the signal `Notifier::associationsChanged()`; **no new inotify instance** (`theBoxAddsNoInotifyInstance`). An external change shows up in ~0.4 s (`anExternalChangeShowsWithinOneSecond`, 404 ms measured at the gate).

Button states: no launcher → disabled + hint · another app is the default → "Definir como gerenciador de arquivos padrão" (Set as the default file manager) · default set by this button → "Reverter ao gerenciador anterior" (Revert to the previous file manager) and the line "Antes deste botão:" (Before this button:) with the name read from the previous one's `.desktop` (or "escolha automática do sistema" (automatic system choice), "não está mais instalado" (no longer installed), "Nenhum" (None)) · ExplorerQt is the default but there is no record of ours → "Reverter…" disabled with the explanation.

## 6. What was left out

- **`org.freedesktop.FileManager1`**: the app does **not** implement it (`docs/ARCHITECTURE.md`: "does not register or queue for FileManager1"). So the button does **not** make the "Show in folder" of browsers and other apps open ExplorerQt, and the confirmation box says so. Implementing the service (and `~/.local/share/dbus-1/services/org.freedesktop.FileManager1.service`) is a round of its own: see `pcmanfm/org.freedesktop.FileManager1.xml` (only the interface skeleton).
- Nothing in `/etc/xdg`, `/usr/share/applications` or `defaults.list`.
- The Open/Save dialog has no Preferences: it does not have this button.

## 7. Tests

`tests/defaultfm` (private HOME/XDG created by `main()` before the first GLib call, fake `.desktop` files whose `Exec` only writes a marker — each slot checks that nobody was executed —, the test **refuses to run** if GLib's configuration folder is not inside the private tree): `defaultfm-dpr-1` (all the slots above, incl. the box through the page) and `defaultfm-textfit-dpr{1,1.5,2}-font{1,1.2,1.5}` (the box on the page in 6 states, light/dark, **in all the catalog languages** and mirrored). No test hook: the entry points also compile in the Release configuration.

Mutations (one switch at a time in the production code; each one rebuilds only `tst_defaultfm` and runs `defaultfm-dpr-1`; `.state/mut.py`, outside the repository): revert writes the "current" app instead of removing the entry → killed by `aFileEditedAfterwards…`, `aPreviousApplicationThatIsGone…` · whole-file path disabled → killed by `settingWithoutAnEntry…`, `anExplicitEntryComesBackExactly`, `twoRoundTripsLeaveNoResidue` · record without the previous state → killed by `aFileEditedAfterwards…`, `aRecordWithoutTheAfterHash…` and others · revert overwrites another program's default → `whenAnotherProgramChanged…` · read-only ignored → 3 slots · symlink accepted → `aSymlinkedMimeappsList…` · priority of `<desktop>-mimeapps.list` not checked → `aHigherPriorityFile…` · uninstalled previous app written back → `aPreviousApplicationThatIsGone…` · `[Added Associations]` not cleaned → 2 slots · state coming from the record instead of GIO → `anExternalChange…`, `anUnreadableRecord…`, `theBoxShows…` · no live update → `anExternalChangeShowsWithinOneSecond`. One **equivalent** survivor: writing the record only *after* the GIO call (and not before) gives the same observable result, because a failure to write the record undoes the file; the "record first" order is a defense against the process dying midway and is not observable without killing the process.
