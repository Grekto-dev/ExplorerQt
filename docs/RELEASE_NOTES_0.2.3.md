# ExplorerQt 0.2.3 - release notes

Feature release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. The Windows 11 style context menu now has the Windows 11 list of rows below its icon row, with a "Show more options" row that opens the classic menu of the same item; the Open / Save dialog (the one other programs open through the portal and the one `explorerqt --file-dialog` opens) shows thumbnails; some context menu rows that did nothing work; and `--version` and `--help` work on a machine without a display. The previous releases are described in [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-06.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.2.3_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.2.3_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.2.3` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself.

## What changed

### Added

- **The list of the Windows 11 style context menu is a copy of the Windows 11 list.** It applies when "Use classic context menus" is off. Until 0.2.2 only the icon row (Cut, Copy, Rename, Share, Delete) followed Windows; the list below it was the classic list. It was measured on the Windows 11 reference machine (build 26300, Portuguese (Brazil), 100 %, light and dark) for a text file, a picture, an archive, a program, a shortcut, a folder, two files, a mix, the folder background, the Recycle Bin, and a drive. It has, per target: Open, Open with, Open in new tab / new window, Send to, Extract All, Pin to Quick access, Compress to (ZIP file, More options), Copy as path, Properties, the default text editor and Open in Terminal for files and folders; View, Sort by, New, Properties and Open in Terminal on the folder background; Set as desktop background and Rotate for pictures where the operation exists. Rows have the measured 16 px icons, shortcuts at the right (Enter, Ctrl+Shift+C, Alt+Enter), submenu chevrons, order, separators and heights, and the menu is as wide as its widest label and shortcut. Keys are shown only where they work. Entries of Windows that have no working equivalent on Linux are left out, not drawn dead; the table of what was kept, mapped or left out, and why, is in [context-menu-modern-list.md](fidelity/context-menu-modern-list.md).
- **Show more options.** The last row (also Shift+F10 while the menu is open) opens the classic menu of the same item at the point of the click, so what the short list does not name (Cut, Copy, Paste, Delete, Rename, Create shortcut, Refresh...) is one click away. The classic layout itself is unchanged.
- **Thumbnails in the Open / Save dialog**, in every view mode (extra large, large, medium, small icons, List and Details). Until 0.2.2 the dialog showed only the icon of the file type. The picture has the size of the icon of the mode and replaces the type icon when it is ready. Only the rows on the screen and one screen around them are read; a row that scrolls away has its request withdrawn; one worker (two on a machine with two or more cores) reads at low priority; at most 16 MiB (1,024 pictures) are kept. The dialog follows the "show thumbnails" option, the size limits and "local files only" of the profile, also when another program opens it through the portal; with the option off it reads nothing from the thumbnail cache. Opening a folder of 50,000 files costs the same CPU time as before. Video and PDF thumbnails come from the external thumbnailers installed on the system, as in the main window, so what is shown depends on what is installed; libfm waits for such a program without a limit, so the dialog gives up on one after 15 seconds, remembers the file as failed and goes on with the others. [file-dialog-parts.md](fidelity/file-dialog-parts.md#11-thumbnails).

### Changed

- **Cost of the new list.** The menu is built at every right click, so its cost was measured (CPU time of one menu on one core, Debug build): building it takes 1.05 to 1.35 times what the 0.2.2 menu took, 1.8 ms against 1.5 ms for a file, and showing and closing it 1.11 to 1.18 times. The submenus (Send to, Compress to, View) are filled when they open, and the default text editor, the wallpaper capability and the icons are looked up once instead of at every right click. A machine whose only Send to destination is a mounted volume (no Desktop, no Documents, no bookmark, no archiver) no longer gets the Send to row in this list. [Section 8 of the document](fidelity/context-menu-modern-list.md#8-popup-cost).
- **Alt+Enter with nothing selected** opens the properties of the current folder. It did nothing before; the folder background's Properties row now shows that key and it works.
- **Translations.** The four new menu texts (Show more options, ZIP file, More options..., Compress to...) are translated in 51 languages; Luganda and Mapudungun show English.

### Fixed

- **Rows of the context menus that did nothing.** Qt's `QMenu::removeAction()` cuts the connection libfm had given a row, and the menu code takes every row out and puts it back when it arranges the list. Checked by clicking each row in the installed 0.2.2 (nothing happened): with "Use classic context menus" on, Open, Cut, Copy and Paste (on a folder and on the folder background), Select all and Show hidden files did nothing; with a customised menu order (the menu editor), Copy as path, the default text editor and Create shortcut did nothing in the classic menu and Open did nothing in the Windows 11 style menu. In 0.2.2 the Windows 11 style menu with the default order was not affected (Open, Properties, the Cut, Copy, Rename, Delete and Paste buttons, Select all and Show hidden files worked), and Delete, Rename and Properties worked in the classic menu. The rest was found before the release, while testing the new list: the new default list goes through the same code, so Open in it would have done nothing, and "Show more options" opens the classic menu. Restore, Extract all, Pin to Quick access and Refresh were fixed on the same grounds but were not checked in 0.2.2. A test now presses every row of the real menu in a real window.
- **`--version` and `--help` on a machine without a display** (an SSH session, a container) aborted with a core dump before printing: Qt's X11 platform plugin cannot start without a display. They now print and exit with status 0. Starting the application itself still needs a display.

### Tests and origin

- **374 CTest entries** (317 in a Release configuration, which does not compile the test hooks), against 367 (313) in 0.2.2. The seven new entries are the test of the Windows 11 list against the reference (at three scales), the test that presses every row of the real menu with the mouse, and the thumbnails of the file dialog (at three scales); the test of the command line without a display is a new test inside the existing command-line entry. The Release figure is the number of entries a Release configuration lists; it was counted by configuring, not from a Release build of this exact commit.
- **Origin of the code, measured again:** 69.1 % of the original PCManFM-Qt lines are still present and 83.4 % of today's application code (60,709 of 72,834 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## Known limitations

Please read these before filing a bug. The limitations of [0.2.2](RELEASE_NOTES_0.2.2.md#known-limitations), [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

**Platform**

- **X11 only.** Only the xcb platform is shipped and tested for the windows; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.
- **Starting the application needs a display.** Only `--version` and `--help` work without one.

**Context menu (new in this release)**

- **The Windows list has declared omissions.** Windows rows that need Windows services (Send to My Phone, AI actions, Favorites, Copilot, Pin to Start, the Windows apps of the picture menu, BitLocker, Format..., Run as administrator, Open file location, Group by) are not in the list. The measured Windows list is a copy of what the reference machine showed (build 26300); an older Windows 11 may differ.
- **Share and Send to appear only when there is a destination** (a Desktop or Documents folder, a bookmark, or an archiver that can create archives; Share also needs local files). Linux has no share sheet; Share opens the Send to menu.
- **The cell widths of the icon row and the list widths were calibrated in one language.** The reference machine is Portuguese (Brazil) only; other languages use the same cell widths, and a label longer than its cell makes the cell grow.
- **Only the menus of files, folders, the folder background and the Recycle Bin have the new list.** The menus of drives in This Computer, of pinned tiles and of the navigation pane do not have it; they keep their own rows.
- **The size of the menu differs from the reference where a row is left out and by the font.** A menu is shorter by the omitted rows (32 px each), and narrower where the widest Windows label is one of them: a picture 339 px wide against 408 px, an item of the Recycle Bin 281 against 315, a mix of files and folders 303 against 317. The folder background is 281 px against 277: the fonts (Selawik 12 px against Segoe UI Variable), not a row or a padding. The glyphs are the Fluent set, not the ones of Windows.
- **No acrylic surface, no shadow and no open or close animation.** The menu is opaque and appears at once. The pressed colour of a list row and the disabled icon colour of Empty Recycle Bin were not measured. At 150 % and 200 % scale the logical geometry is tested; the pixels are not compared with the reference.
- **The menu opened from the keyboard.** The Menu key opens the context menu. Shift+F10 did not open a context menu in the X server used for testing, and the application does not handle it itself; whether it works on a real desktop was not checked. (Shift+F10 inside an open menu, to reach Show more options, works.)
- **Setting a picture as the desktop background works only where the desktop offers a way to do it** (GNOME settings, Plasma, Xfce); elsewhere the row is not shown. The result of the check is kept for 20 seconds.
- **A `settings.conf` edited by hand may not be re-read by another running process** (as in 0.2.2).

**Open / Save dialog and portal**

- **Thumbnails of videos and PDF files** need the external thumbnailers of the system (the same ones the main window uses); without them the icon of the type stays. A thumbnailer that does not answer in 15 seconds is given up for that dialog.
- **The portal was proven only in private sessions.** It was exercised in isolated desktop sessions started by the project's tests, with test clients. It has not been verified on a full everyday desktop session.

**Default file manager**

- **`org.freedesktop.FileManager1` is not implemented.** The default file manager button only changes the application for folders in `mimeapps.list`; "Show in folder" and similar commands of other programs do not open ExplorerQt.

**Interface**

- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand). The four new menu texts are translated in 51 languages; Luganda and Mapudungun show English.

**Tests**

- **A few timing tests are sensitive to the load of the machine** (the benchmarks of the application icons and of the navigation pane's trash columns): they can fail on a machine that is busy and pass when it is idle.

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder with a Tux-style penguin), both supplied by the project owner (GPL-2.0-or-later with the project). The Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
