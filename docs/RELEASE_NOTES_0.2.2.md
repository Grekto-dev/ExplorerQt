# ExplorerQt 0.2.2 - release notes

Maintenance release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. It fixes the Cut, Copy and Paste buttons of the Windows 11 style context menu, which did nothing in 0.2.0 and 0.2.1, brings the icon row of that menu closer to the Windows 11 menu measured on the reference machine, and lets a second running ExplorerQt pick up a change of the context menu style made in another. The previous releases are described in [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-05.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.2.2_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.2.2_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.2.2` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself.

## What changed

### Added

- **The icon row of the Windows 11 style context menu has the buttons the reference has for what you right-click.** The row was measured on the Windows 11 reference machine (build 26300, Portuguese (Brazil), 100 %, light and dark): a file has Cut, Copy, Rename, **Share** and Delete; a folder has no Share; one folder while the clipboard holds files adds **Paste**; a mix of files and folders has four buttons; an item in the Recycle Bin has Cut and Delete; the folder background has no row, or only Paste while the clipboard holds files; and a drive in This Computer has **Copy** (the drive's folder goes to the clipboard; a volume cannot be renamed from there). **Share** opens the same Send to menu as the classic layout, under the button. Linux has no share sheet, so nothing else is offered, and the button appears only when every item is a local file and Send to has at least one destination. The classic menu is unchanged. [context-menu-modern-reference.md](fidelity/context-menu-modern-reference.md).

### Changed

- **The icon row has the measured geometry, colours and keyboard behavior:** a 339 px menu, a 58 px row, cells of 64 px (75 px for Share) with 1 px dividers, a 56 x 48 hover plate, a 16 px glyph, the measured light and dark colours, separate hover, pressed and keyboard-focus looks, and the Windows tips (`Cut (Ctrl+X)`). The Menu key focuses the first button, the arrows do not wrap, Tab closes the menu, Enter and Space act once. The list rows below the row have the measured 28 px pill. In the modern menus Paste is the button or nothing: it is no longer a list row that the menu editor can move.
- **The classic context menu choice follows the settings file across processes.** Unticking "Use classic context menus" in one running ExplorerQt now reaches another running instance of the same profile: its next context menu and its Folder Options read the saved choice (one `stat()` of the settings file per popup, no timer and no file watcher) instead of keeping the value loaded at start-up until a restart. A choice this process has made and not saved yet is never replaced by an older one from the file. [context-menu-reference.md](fidelity/context-menu-reference.md).

### Fixed

- **The Cut, Copy and Paste buttons of the icon row did nothing in 0.2.0 and 0.2.1.** Qt disconnects an action from its menu when the action is removed from the menu's list, and that also removed libfm's own connection of the action; the buttons then triggered actions that nobody was listening to, so nothing reached the clipboard and Paste pasted nothing. Rename and Delete worked, because the application connects those itself. The buttons now put the files on the clipboard (copy or cut) and paste into the folder or the folder background; tests click the real buttons.
- **A label longer than its cell is no longer cut off.** The cells are the measured width; in languages with longer words (German, Russian, Spanish...) the label was clipped at both ends. A cell now grows to the width of its label plus 4 px, and only when the label does not fit.
- **An action that does not apply is left out of the icon row instead of being shown greyed**, as on the reference: for example Cut, Rename and Delete in a read-only folder.
- **A lifetime bug in the Send to menu.** It walked the list of bookmarks while the list could have no other owner (no window open), so it could read a list that was already freed. It now keeps the list alive for the loop. No crash of the installed application was reported; a test found it.

### Tests and origin

- **367 CTest entries** (313 in a Release configuration, which does not compile the test hooks), against 364 (310) in 0.2.1. The three new entries run the icon row test at three scales; the other new tests of this release (the Cut / Copy / Paste buttons clicked for real, the drive menu, the settings reader, the Send to bookmarks) are new slots inside existing entries. The Release figure is the number of entries a Release configuration lists; it was counted by configuring, not from a Release build of this exact commit.
- **Origin of the code, measured again:** 69.1 % of the original PCManFM-Qt lines are still present and 83.1 % of today's application code (59,451 of 71,578 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## Known limitations

Please read these before filing a bug. The limitations of [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

**Platform**

- **X11 only.** Only the xcb platform is shipped and tested; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.

**Context menu (new in this release)**

- **The icon row is measured in one language.** The reference machine is Portuguese (Brazil) only, so the cell widths (64 px, 75 px for Share) are the ones of those labels; in English the Share cell stays 75 px although "Share" is shorter, and no other language was measured.
- **The width of the modern file menu is a fixed minimum of 339 px.** Windows sizes the menu to its widest label (a folder menu is 307 px, a folder with files on the clipboard 328 px, a Recycle Bin item 315 px, the background 277 px), so those menus are 10 to 32 px wider here.
- **The menu opened from the keyboard.** The Menu key opens the context menu with the focus on Cut. Shift+F10 did not open a context menu in the X server used for testing, and the application does not handle it itself; whether it works on a real desktop was not checked.
- **Pinned tiles, the navigation pane and the Recycle Bin icon have no icon row.** Windows gives them one (Copy, none, or Rename); their menus keep Copy as a row of the list.
- **The glyphs are the Fluent set, not the ones of Windows** (Rename and Copy are drawn slightly differently), the font is Selawik 12 px instead of Segoe UI Variable 14 px, and the key badges of Windows (O, C, R...) are replaced by an underline of libfm's own access key.
- **No acrylic surface, no shadow and no open or close animation.** The menu is opaque and appears at once. Placement flips the row to the bottom when the menu does not fit but does not model the slide-up of Windows.
- **A `settings.conf` edited by hand may not be re-read by another running process.** The other process reads the `ClassicContextMenu=` line as ExplorerQt writes it; a file written in another style (spaces around the `=`, or a value such as `1` or `True`) is not guaranteed to be picked up until that process restarts. Only the context menu style follows the file: a running instance still keeps every other setting it loaded, and `recent-files.conf`, `home.conf`, `folder-views.json` and `context-menu-editor.conf` are still written whole by every process.
- **The dark keyboard focus ring is a guess**; the reference gave only the light one. The menu was measured at 100 % scale; at 150 % and 200 % the logical geometry is tested, the pixels are not compared with the reference.

**Open / Save dialog and portal**

- **The portal was proven only in private sessions.** It was exercised in isolated desktop sessions started by the project's tests, with test clients. It has not been verified on a full everyday desktop session.

**Default file manager**

- **`org.freedesktop.FileManager1` is not implemented.** The default file manager button only changes the application for folders in `mimeapps.list`; "Show in folder" and similar commands of other programs do not open ExplorerQt.

**Interface**

- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand); the catalogues did not change in this release.

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder with a Tux-style penguin), both supplied by the project owner (GPL-2.0-or-later with the project). The Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
