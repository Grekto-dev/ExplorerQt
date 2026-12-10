# ExplorerQt 0.3.2 - release notes

Patch release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. The tip of a folder now shows its size, counted in the background, and Send to > Compressed folder makes the ZIP archive without an archiver program. The previous releases are described in [RELEASE_NOTES_0.3.1.md](RELEASE_NOTES_0.3.1.md), [RELEASE_NOTES_0.3.0.md](RELEASE_NOTES_0.3.0.md), [RELEASE_NOTES_0.2.5.md](RELEASE_NOTES_0.2.5.md), [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-10.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.3.2_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.2_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.3.2` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself.

## What changed

### Added

- **Folder size in the item tip.** Rest the pointer on a folder: its tip shows `Size: calculating…`, then a growing partial sum such as `Size: 1.20 MB (calculating…)`, then the total. The count runs on one background thread at the lowest priority (nice 19, idle I/O class) and stops when the pointer leaves the item. It adds the apparent size of the files, as Windows does, counts a hard-linked file once, does not follow symbolic links and does not enter other file systems. Network and FUSE mounts, the Recycle Bin, Network and the other virtual places get no size line. The last 256 totals are kept in memory for 60 s. Measured (Debug build, warm disk cache): about 130-195 ms of CPU time per 100 000 files on the background thread, the count stops within 1.2 ms when cancelled, and a 16 ms timer of the interface thread never had more than 20.2 ms between two ticks during a count of 200 000 files.

### Fixed

- **Send to > Compressed folder did nothing without an archiver program** (`file-roller` by default, which the package does not depend on). Found in 0.3.1 on a clean Ubuntu 24.04; the same code is in 0.3.0 and 0.2.5, which were not run; earlier versions not checked. Send to > Compressed folder (classic and Windows 11 style context menus, navigation pane), Compress to… > ZIP file and the command bar's Compress to ZIP file now make `<first item>.zip` with the system `zip` tool, select it and open its name editor; a taken name gives `<name> (2).zip` instead of replacing a file or an error. Without `zip`, a message asks you to install the `zip` package. The archiver chosen in Preferences is used only by Compress to… > More options… (and libfm's Compress entry for items that are not local), and those entries appear only when it is installed.

### Tests and origin

- **386 CTest entries** (326 in a Release configuration, which does not compile the test hooks), 3 more than 0.3.1: `explorer-foldersize` (the count: links, hard links, sparse files, unreadable folders, other file systems, a FUSE server, 200 000 files with CPU time and cancel latency, the priority of the thread), `explorer-foldersize-tip` (the tip in the real window; it needs the test hooks, so a Release configuration does not have it) and `sendto-zip` (the archives made by Send to, Compress to and the command bar, read back with Python's `zipfile`). The Release figure was counted with `ctest -N` in a Release configuration (no test hooks) configured from this source; that tree was configured only, not built.
- **Origin of the code, measured again:** 68.9 % of the original PCManFM-Qt lines are still present (as at 0.3.1: no original line was removed) and 84.0 % of today's application code (63,255 of 75,337 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Rest the pointer on a large folder: the tip shows `Size: calculating…`, then a growing size, then the total; move the pointer away and back: the total shows at once.
- On a system without `file-roller`, right-click a file > Send to > Compressed folder: `<name>.zip` appears beside it with its name editor open; do it again: `<name> (2).zip`.

## Known limitations

Please read these before filing a bug. The limitations of [0.3.1](RELEASE_NOTES_0.3.1.md#known-limitations), [0.3.0](RELEASE_NOTES_0.3.0.md#known-limitations), [0.2.5](RELEASE_NOTES_0.2.5.md#known-limitations), [0.2.4](RELEASE_NOTES_0.2.4.md#known-limitations), [0.2.3](RELEASE_NOTES_0.2.3.md#known-limitations), [0.2.2](RELEASE_NOTES_0.2.2.md#known-limitations), [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

- **Folder size: the cost on a cold disk was not measured** (the numbers above are from a warm disk cache), **and a local disk that stops answering was not tested.** The sizes are counted one folder at a time: a count stuck on such a disk is left behind and another counting thread takes over, at most four times while the application runs; after that, the later counts wait until the disk answers. The interface thread makes no call on the folder, so the window does not wait for it.
- **Extract all and libfm's Extract entries still use the archiver chosen in Preferences**; without it installed they may do nothing, with no message.
- **The Compressed folder entry is shown even when `zip` is missing**; a message explains it when it is clicked.
- **The name of a second archive (`name (2).zip`) and the name editor opened after it were not compared with Windows.**
- **Opening the Send to submenu of the classic context menu still reads every mount** (a `statfs()` of each mounted file system, network shares included, on the interface thread).
- **Context menus do not fade, unlike Windows.** This is deliberate.
- **X11 only.** Only the xcb platform is shipped and tested for the windows; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.
- **Shift+F10 did not open a context menu in the X server used for testing**, and the application does not handle it itself; whether it works on a real desktop was not checked. The Menu key opens the context menu.
- **The fades that remain were checked through the window properties only**; the blended picture itself was not seen and the fades were not tried on a real Cinnamon desktop.
- **Submenus and command-bar drop-downs only fade.** Windows also reveals them from top to bottom; that part is not done. The menus of child folders that open from the chevrons of the address bar (made inside libfm-qt) do not fade.
- **The application icon at 16 px:** the penguin's face becomes a blot; it is legible from 24-32 px. The icon file keeps the comments of the owner's drawing, written in Portuguese: editing them would invalidate its C2PA content credentials.
- **New > Compressed (zipped) Folder:** opening the new empty ZIP with Extract all was not tested.
- **With "Keep a cache of thumbnails" off, every visit to a folder makes its thumbnails again** (as in 0.2.5).
- **A custom command on a very large selection** whose arguments exceed the system limit does not start; the message includes the system's reason in English ("Argument list too long") in every language.
- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand); the four new messages of this release are kept in English in Mapudungun, Luganda, Interlingue and Kabyle, and the languages with low confidence are listed in the [0.3.0 notes](RELEASE_NOTES_0.3.0.md#known-limitations).
- **The Windows 11 style context menu has declared omissions** (Windows rows that need Windows services); see [context-menu-modern-list.md](fidelity/context-menu-modern-list.md).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
