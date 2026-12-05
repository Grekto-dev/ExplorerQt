# ExplorerQt 0.2.1 - release notes

Maintenance release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. It fixes a settings bug, makes the item tip show the whole name of a cut label, and has a new application icon. The previous releases are described in [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-05.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.2.1_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.2.1_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.2.1` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself.

## What changed

### Added

- **A new application icon: a folder with a penguin.** It replaces the folder with a blue arrow in the menu entry, the launcher, the taskbar, the window, the About page and the title of the Open / Save dialog. The window and the About page used the folder of the icon theme before; they now use the icon that ships inside the program, the same SVG the package installs, so it does not depend on the icon theme. The penguin is a Tux-style rendition supplied by the project owner (see the attribution below).

### Changed

- **The item tip starts with the complete file name when the label is cut with an ellipsis.** In the icon views and in the Name column of Details, pointing at an item whose label is cut shows the whole name as the first lines of the tip, wrapped at word boundaries (and anywhere inside a name with no spaces) to 399 px; the other lines of the tip wrap at the same width. Names that fit get the usual tip. The Windows File Explorer was measured doing exactly this: it does **not** make the label bigger when an item is selected or pointed at, it shows the name in the tip. ExplorerQt does the same and does not grow the label either. The decision is made for the one item under the pointer, when the tip is requested; nothing runs per item while painting, scrolling or selecting all. [icon-label-expand.md](fidelity/icon-label-expand.md).

### Fixed

- **A second running ExplorerQt could undo a choice made in another, for example "Use classic context menus" in Folder Options.** Every process kept its own copy of the settings and wrote all of them when it saved, so a process that had loaded the old value (a second session, a window opened before the change) put it back when it saved or quit, and the next start read it again. Reproduced with two instances of one profile: the file went from `ClassicContextMenu=false` back to `true`. A save now writes only the keys that process changed since it last read or wrote the file, plus the keys the file lacks and the ones the loader normalised or migrated. [context-menu-reference.md](fidelity/context-menu-reference.md).
- **`explorerqt --help` named the upstream program** in the descriptions of `--daemon-mode` and `--quit`; they now say ExplorerQt, in every language that translates them.

### Tests and origin

- **364 CTest entries** (310 in a Release configuration, which does not compile the test hooks), the same number as in 0.2.0: the tests of this release are new slots inside existing entries (item tip, settings writer, application icon, `--help`, naming).
- **Origin of the code, measured again:** 69.1 % of the original PCManFM-Qt lines are still present and 83.0 % of today's application code (59,011 of 71,138 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## Known limitations

Please read these before filing a bug. The limitations of [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

**Platform**

- **X11 only.** Only the xcb platform is shipped and tested; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64).** Other distributions build from source.

**Open / Save dialog and portal**

- **The portal was proven only in private sessions.** It was exercised in isolated desktop sessions started by the project's tests, with test clients. It has not been verified on a full everyday desktop session.

**Default file manager**

- **`org.freedesktop.FileManager1` is not implemented.** The default file manager button only changes the application for folders in `mimeapps.list`; "Show in folder" and similar commands of other programs do not open ExplorerQt.

**New in this release**

- **The reference Windows does not expand the selected label; older builds did, and that is not replicated.** On the Windows 11 reference machine (build 26300) a selected, focused or pointed-at label keeps its ellipsis in every icon view; only the tip shows the name. Windows builds older than that expanded the label of the selected item. ExplorerQt does not do it, so it is not the same as those builds.
- **The settings fix covers `settings.conf` only.** `recent-files.conf`, `home.conf`, `folder-views.json` and `context-menu-editor.conf` are still written whole by every process, so two instances can still overwrite each other's changes in those files. A running instance also keeps the settings it loaded until it restarts: it no longer overwrites the file, but it does not watch it.
- **`explorerqt --help` still shows phrases inherited from the upstream program:** options that ExplorerQt does not support (desktop manager, wallpaper, daemon mode, which answer "Unsupported option") and, in the `Usage:` line, the path of the program inside the package.
- **The tip is not shown for keyboard focus**, and the tip delay is the one of Qt (700 ms), not the 1.2-1.6 s measured on Windows.

**Interface**

- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand); the catalogues did not change in this release except for the two option descriptions above.

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder with a Tux-style penguin), both supplied by the project owner (GPL-2.0-or-later with the project). The Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
