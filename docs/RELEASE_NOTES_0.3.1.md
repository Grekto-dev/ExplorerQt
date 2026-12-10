# ExplorerQt 0.3.1 - release notes

Patch release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. Context menus now open at once, without a fade, and the classic context menu no longer reads every mount at each right click. The previous releases are described in [RELEASE_NOTES_0.3.0.md](RELEASE_NOTES_0.3.0.md), [RELEASE_NOTES_0.2.5.md](RELEASE_NOTES_0.2.5.md), [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-09.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.3.1_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.1_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.3.1` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself.

## What changed

### Changed

- **Context menus open at once.** The right-click menus (files, folders, folder background, navigation pane, This PC, tabs, the menu shown after a drag and drop; Windows 11 style and classic) and every submenu opened from them no longer fade in. Windows fades them in over about 155 ms; ExplorerQt does not, by decision, for speed on old hardware. Measured on one core (Debug build, private X server with a stand-in compositor, median of 5 runs): from the right click to a fully visible menu 136-137 ms -> 7-10 ms, CPU time per right click 24-26 -> 22-24 ms. The fade only ran with a compositor; without one, 0.3.0 already showed the menu at once. The menus opened by a button (command-bar drop-downs, the "..." menu, the corner menu, the menus of the Open / Save dialog) and their submenus, the address bar's flyout of hidden folders and tool tips still fade.
- **Window backdrop:** a repaint under the file list no longer rebuilds the rounded outline of the window each time; the pixels are the same.

### Fixed

- **Classic context menu: "Send to" no longer reads every mount at each right click.** Its rows come from a `statfs()` of every mounted file system, network shares (CIFS, NFS) included, and the classic menu made them at every right click on a file or folder. They are now made when the Send to row is highlighted or its submenu opens, as the Windows 11 style menu already did. Found in 0.3.0; the same code was already in 0.2.5.

### Tests and origin

- **383 CTest entries** (324 in a Release configuration, which does not compile the test hooks), the same number as 0.3.0: the new checks are inside existing entries (`explorer-ctxmenu-modernlist` for the context menus without a fade and the Send to rows read only when the submenu opens, `popupanim-policy` and `popupanim-widgets` for the menus that keep their fades, `explorer-windowshape-dpr-1` and its DPR variants for the window backdrop, public docs). The Release figure was counted with `ctest -N` in a Release configuration (no test hooks) configured from this source; that tree was configured only, not built.
- **Origin of the code, measured again:** 68.9 % of the original PCManFM-Qt lines are still present (as at 0.3.0: no original line was removed) and 83.8 % of today's application code (62,354 of 74,436 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- On a desktop with a compositor, right-click a file, a folder and the background of a folder: the menu appears at once, and so do its submenus. A command-bar drop-down (Sort, View) still fades in.
- With the classic context menu and a network share mounted, right-click a file: the menu opens without waiting for the share; Send to lists the drives when it opens.

## Known limitations

Please read these before filing a bug. The limitations of [0.3.0](RELEASE_NOTES_0.3.0.md#known-limitations), [0.2.5](RELEASE_NOTES_0.2.5.md#known-limitations), [0.2.4](RELEASE_NOTES_0.2.4.md#known-limitations), [0.2.3](RELEASE_NOTES_0.2.3.md#known-limitations), [0.2.2](RELEASE_NOTES_0.2.2.md#known-limitations), [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

- **Opening the Send to submenu of the classic context menu still reads every mount** (a `statfs()` of each mounted file system, network shares included, on the interface thread): only the moment moved, from the right click to the opening of the submenu.
- **Context menus do not fade, unlike Windows.** This is deliberate; the menu shown after a drag and drop lost its fade as well.
- **X11 only.** Only the xcb platform is shipped and tested for the windows; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.
- **Shift+F10 did not open a context menu in the X server used for testing**, and the application does not handle it itself; whether it works on a real desktop was not checked. The Menu key opens the context menu.
- **The fades that remain were checked through the window properties only.** In a private X server with a stand-in compositor, the opacity of the menus went from 0 to 1 in the measured time; the blended picture itself was not seen (no real compositor was used) and the fades were not tried on a real Cinnamon desktop. The durations come from a virtual machine that composed only about 17-25 frames per second, so each is uncertain by about one frame.
- **Submenus and command-bar drop-downs only fade.** Windows also reveals them from top to bottom; that part is not done. The menus of child folders that open from the chevrons of the address bar (made inside libfm-qt) do not fade.
- **The application icon at 16 px:** the penguin's face becomes a blot; it is legible from 24-32 px. The icon file keeps the comments of the owner's drawing, written in Portuguese: editing them would invalidate its C2PA content credentials.
- **Compressed (zipped) Folder:** opening the new empty ZIP with Extract all was not tested.
- **With "Keep a cache of thumbnails" off, every visit to a folder makes its thumbnails again** (as in 0.2.5).
- **A custom command on a very large selection** whose arguments exceed the system limit does not start; the message includes the system's reason in English ("Argument list too long") in every language.
- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand); the languages with low confidence are listed in the [0.3.0 notes](RELEASE_NOTES_0.3.0.md#known-limitations).
- **The Windows 11 style context menu has declared omissions** (Windows rows that need Windows services); see [context-menu-modern-list.md](fidelity/context-menu-modern-list.md).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
