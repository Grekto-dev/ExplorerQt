# ExplorerQt 0.3.6 - release notes

Patch release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. The arrows of the address bar now list the sub-folders of remote and user-space mounts too, a click on an earlier crumb drops the crumbs ahead (at the owner's request; Windows keeps them), and five defects found while testing 0.3.5 are fixed. The previous releases are described in [RELEASE_NOTES_0.3.5.md](RELEASE_NOTES_0.3.5.md), [RELEASE_NOTES_0.3.4.md](RELEASE_NOTES_0.3.4.md), [RELEASE_NOTES_0.3.3.md](RELEASE_NOTES_0.3.3.md), [RELEASE_NOTES_0.3.2.md](RELEASE_NOTES_0.3.2.md), [RELEASE_NOTES_0.3.1.md](RELEASE_NOTES_0.3.1.md), [RELEASE_NOTES_0.3.0.md](RELEASE_NOTES_0.3.0.md), [RELEASE_NOTES_0.2.5.md](RELEASE_NOTES_0.2.5.md), [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-14.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.3.6_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.6_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.3.6` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt, 12 patches), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself. Its dependencies did not change.

## What changed

### Changed

- **A click on an earlier crumb of the address bar drops the crumbs ahead.** The bar ends at the folder you clicked, as it already did after Back, Forward, Up or a typed path, and it changes right away, before the folder has been listed. Windows keeps the crumbs of the folder you left after such a click (measured); this is the owner's choice, recorded as a difference in [docs/fidelity/address-bar-behavior.md](fidelity/address-bar-behavior.md) (D11).

### Fixed

- **The arrow after a folder of a remote or user-space mount did nothing** (an rclone Google Drive, sshfs, gvfs, NFS, CIFS, and network locations such as `smb://`, `sftp://` and `mtp://`): only local folders had a sub-folder list. The arrow now opens the list like a local one: "Loading…" at once, the sub-folders when the folder answers (read on a background thread, never by the window; in the tests the list opens in under 50 ms over a folder that takes 700 ms to answer), "The folder did not respond (timed out)" after 6 seconds for a mount that hangs. Closing the list cancels the read. Found in 0.3.5; every earlier release had the same rule, which kept remote folders without a list to protect the window from hung mounts.
- **A missing file given on the command line opened nothing**: `explorerqt /path/setup.exe` (or its `file://` URI) for a file that no longer exists failed with "no such file or directory". When its folder exists, the folder now opens without a selection, as `ShowItems` already did. A plain path counts as a file only when its last part has an extension, so a mistyped folder name keeps its error. Found in 0.3.5; earlier releases refused a missing path the same way.
- **Properties > Details did not see `ffprobe` or `pdfinfo` installed while the app was running**: the lookup in `PATH` was made once per process. It is made again, on the worker thread, at every opening of a Properties dialog. Found in 0.3.5, where the Details tab was introduced.
- **"Open with" missed applications whose `.desktop` file sits in a folder without a current `mimeinfo.cache`** (an entry added by hand to `~/.local/share/applications`): GIO does not return them until `update-desktop-database` writes the index. Those folders, and only those, are now read for their `MimeType=` keys; the submenu and the first page of the chooser list such applications. With every folder indexed the extra cost is two `stat()` calls per data folder. Found in 0.3.5; the same code was in every earlier release.
- **The Undo and Redo rows of the command bar's "···" menu had no glyph.** They show the Fluent "Arrow Undo" and "Arrow Redo" icons now, light and dark. Introduced in 0.3.4 with those rows; the same code was in 0.3.5.
- **Documentation:** the context-menu **Customize...** button is on the **View** tab of Folder Options; the 0.3.5 notes and changelog said General (both corrected).

### Tests and origin

- **399 CTest entries** (337 in a Release configuration, which does not compile the test hooks), 1 more than 0.3.5: `openwith` (in both configurations, in a private home with hand-made `.desktop` files: GIO alone misses the applications of a folder without a current index, the chooser lists every application that declares the type, the "Open with" submenu shows them and opening one starts it with the file, and the lookup only reads the folders that need it). The rest are new or changed functions of existing tests: `explorer-addressbar-flyout` (a FUSE folder's arrow lists its sub-folders, GIO locations are listed on the worker, a slow remote folder shows "Loading…" at once and then fills, a hung one says it timed out, closing the list leaves no thread behind, local folders keep their rules), `explorer-addressbar` and `explorer-chrome` (a click or Space on an earlier crumb drops the crumbs ahead, and the bar follows the click before the folder is listed), `showitems` and `cli-boundary` (a missing file argument opens its folder only when the folder exists), `properties-filedetails` (a tool installed while the app runs is used at the next opening), `undo` (the glyphs of the "···" rows at three pixel ratios, light and dark) and `public-docs`. Both figures were counted with `ctest -N` in configurations of this source that were configured only, not built.
- **Origin of the code, measured again:** 68.8 % of the original PCManFM-Qt lines are still present (the same as at 0.3.5) and 85.2 % of today's application code (69,342 of 81,417 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Mount a remote folder (an rclone or sshfs mount, or a share opened through the sidebar) and open it: the arrow after its name and after each folder inside it shows "Loading…" and then the sub-folders.
- Open a folder two levels deep and click the first crumb of the address bar: the bar ends at the folder you clicked.
- Run `explorerqt ~/Downloads/missing.pdf` for a file that does not exist: the Downloads folder opens, with nothing selected.
- Open the Properties of a song, install `ffmpeg` without closing the app, and open its Properties again: Details now shows its tags.
- Create a new folder, then open the "···" menu of the command bar: the Undo row has its arrow glyph.
- Put a `.desktop` file that declares `text/plain` in `~/.local/share/applications` without running `update-desktop-database`, then right-click a `.txt` file: "Open with" lists that application.

## Known limitations

Please read these before filing a bug. The limitations of [0.3.5](RELEASE_NOTES_0.3.5.md#known-limitations), [0.3.4](RELEASE_NOTES_0.3.4.md#known-limitations), [0.3.3](RELEASE_NOTES_0.3.3.md#known-limitations), [0.3.2](RELEASE_NOTES_0.3.2.md#known-limitations), [0.3.1](RELEASE_NOTES_0.3.1.md#known-limitations), [0.3.0](RELEASE_NOTES_0.3.0.md#known-limitations), [0.2.5](RELEASE_NOTES_0.2.5.md#known-limitations), [0.2.4](RELEASE_NOTES_0.2.4.md#known-limitations), [0.2.3](RELEASE_NOTES_0.2.3.md#known-limitations), [0.2.2](RELEASE_NOTES_0.2.2.md#known-limitations), [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

- **The sub-folder lists of remote folders were not tested against real smb, sftp or mtp servers, nor clicked in the window on a real rclone mount.** The automated tests simulate the mount through the mount table and a slow or hung folder through test hooks, and list GIO locations through `file://`.
- **The list of a remote folder may be up to 30 seconds old when it is opened again**: a FUSE or gvfs server can keep a folder's modification time while the other side changes, so a cached list is trusted for 30 seconds only, then read again. This rule is not covered by a test.
- **The Open / Save dialog lists the sub-folders of a remote folder in its address bar but still refuses to enter remote folders**, as in earlier releases.
- **A click on an earlier crumb drops the crumbs ahead, unlike Windows**, which keeps them. This is the owner's choice.
- **The Undo and Redo glyphs are the Fluent ones in the Windows icon theme too**: the Windows icon set the project uses has no undo or redo glyph, and no redrawn one was made.
- **"Open with" adds the applications of unindexed folders only when every selected file has the same type**; for a mixed selection the submenu keeps GIO's common list.
- **The Details values are read-only**, EXE and DLL files show their version rows empty, and without `ffprobe` the tags and the video bit rates stay empty (see the 0.3.5 notes).
- **Context menus do not fade, unlike Windows.** This is deliberate.
- **X11 only.** Only the xcb platform is shipped and tested for the windows; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.
- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand); this release adds no new messages, and the languages with low confidence are listed in the [0.3.0 notes](RELEASE_NOTES_0.3.0.md#known-limitations).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the original code is left: [ORIGIN.md](ORIGIN.md).
