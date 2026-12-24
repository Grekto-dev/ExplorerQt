# ExplorerQt 0.4.0 - release notes

Minor release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. This PC gets a selection rectangle and the right-click menus of Windows 11, and Preferences gets a Libraries page. The previous releases are described in [RELEASE_NOTES_0.3.6.md](RELEASE_NOTES_0.3.6.md), [RELEASE_NOTES_0.3.5.md](RELEASE_NOTES_0.3.5.md), [RELEASE_NOTES_0.3.4.md](RELEASE_NOTES_0.3.4.md), [RELEASE_NOTES_0.3.3.md](RELEASE_NOTES_0.3.3.md), [RELEASE_NOTES_0.3.2.md](RELEASE_NOTES_0.3.2.md), [RELEASE_NOTES_0.3.1.md](RELEASE_NOTES_0.3.1.md), [RELEASE_NOTES_0.3.0.md](RELEASE_NOTES_0.3.0.md), [RELEASE_NOTES_0.2.5.md](RELEASE_NOTES_0.2.5.md), [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md), [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-24.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.4.0_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.4.0_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.4.0` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt, 12 patches), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts.

## What changed

### Added
- This PC: drag on the empty area to select several drives with a selection rectangle, in every view mode. Ctrl toggles, Shift adds, Esc cancels
  and the view scrolls when the drag reaches an edge.
- This PC: right-click menus for each kind of item (system disk, data disk, removable drive, optical drive, network share, several items),
  modern and classic, in the order of Windows 11. New rows: Copy, Rename (volume label through UDisks2, also F2), Format… (opens the
  system's disk tool), Create shortcut, Properties for unmounted volumes, Open in Terminal (Shift + right click).
- Navigation pane: Format… and Rename for disk volumes.
- Preferences has a new **Libraries** page for the six user folders of the navigation pane: change the location of each one (in ExplorerQt
  only; no file is moved and the system folders are not changed), show or hide it, reorder it (buttons or drag and drop), give it your own
  icon (SVG, PNG or ICO) and restore one library or everything to the defaults. The changes apply to every open window.

### Changed
- This PC (dark theme): in a multi-selection, the selected tiles other than the current one now use the accent border, as Windows 11 does.

### Fixed
- This PC: F2, Ctrl+C and Alt+Enter were taken by the window's file-list actions and never reached the drives.
- A library moved to a mount that no longer answers froze the application while it was starting at This PC, and again from the navigation
  pane, "Send to", shortcuts, Preferences and when it was opened. None of these waits on it now; a chosen folder that does not answer is
  reported instead of opened.
- This PC: F2 after a click on the empty area renamed the drive that only had the focus rectangle. F2 needs exactly one selected drive, and
  Enter, Alt+Enter and the Menu key ignore an unselected one.
- This PC: the rename box now sits on the drive's name in every view mode (it covered the usage bar) and its selected text can be read.
  Selected text in other text boxes of the window can be read in the light theme too.
- This PC: the shortcut of a drive opens it at once (it asked whether to open or execute it) and is made on the Desktop of the libraries.
- With a moved library at the root of a disk, "Pin to Quick access" on that disk added a second row.
- A library icon that names other files or expands without end (SVG) froze the application; such pictures are refused.
- Renaming or formatting a volume checks that it is still the same volume, not another one under the same device name.
- Two running processes of one profile no longer erase each other's library choices.
- Preferences, Libraries: Alt+C no longer means both "Move up" and Cancel.
- This PC: closing a tab with the rename box open confirms the name, as changing tabs does.

### Tests and origin

- **402 CTest entries** (337 in a Release configuration, which does not compile the test hooks).
- **Origin of the code, measured again:** 68.8 % of the original PCManFM-Qt lines are still present and 85.7 % of today's application code (72,125 of 84,201 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Open This PC and drag from the empty area over two drives: both are selected.
- Right-click each drive: the rows depend on the kind of drive; "Show more options" opens the classic menu.
- Open Preferences > Libraries, move Downloads to another folder, hide a library, change the order and press Apply; then press Restore defaults.

## Known limitations

Please read these before filing a bug. The limitations of [0.3.6](RELEASE_NOTES_0.3.6.md#known-limitations) and earlier releases still apply unless this list says otherwise. The new ones:

- **Renaming, formatting and ejecting volumes were tested with stand-ins only**, never against a real volume. Format… only opens the system's disk tool (`gnome-disks`), and the row is offered only when it is installed.
- **The right-click menus leave out what has no Linux equivalent** (BitLocker, Defender, Give access to, Restore previous versions, Include in library, Pin to Start, AutoPlay, Portable device). Differences from Windows: the system disk has no Format…, and its Rename and Copy rows are disabled; "Open in Terminal" is on Shift + right click; an empty optical drive offers Eject only.
- **The menu of a removable drive was measured on a Windows 11 drive without a file system**, so a formatted one may differ. A drive itself cannot be dragged.
- **The selection rectangle was not measured on Windows in Details and List views**, nor its automatic scrolling, Esc or the light theme.
- **A library location applies to ExplorerQt only.** Other programs and the system folders keep the previous one, and no file is moved.
- **A custom library icon** does not appear in This PC, in Properties or in the details pane, and in the address bar only on the first crumb.
- **X11 only**; Wayland is not tested. Only Ubuntu 24.04 (amd64) was tested with the binary package.
- **The translations are machine-generated and unreviewed.** Mapudungun has no translation, and Luganda, Interlingue and Kabyle show English for part of the text.

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the original code is left: [ORIGIN.md](ORIGIN.md).
