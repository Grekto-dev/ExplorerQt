# ExplorerQt 0.6.0 - release notes

Minor release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. Ctrl + mouse wheel now changes the size of the icons, in the steps of Windows 11. It also fixes a selection that could change by itself with single-click opening (first item under [Fixed](#fixed)). The previous release is described in [RELEASE_NOTES_0.5.0.md](RELEASE_NOTES_0.5.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-26.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.6.0_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.6.0_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.6.0` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt, 12 patches), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts.

## After updating

- **The Large icons button of the status bar now shows icons of 96 px.** Until 0.5.0 it showed 48 px. For the old size choose Medium icons in the View menu, or turn the wheel with Ctrl held.
- **Ctrl + wheel over the files no longer scrolls**; it changes the size. The wheel alone scrolls as before.
- Your folders keep the view they had.

## What changed

### Added
- **Ctrl + mouse wheel changes the size of the icons, as on Windows 11**: from 256 down to 16 px in the same steps, then List and Details. It works in
  folders, search results, the Recycle Bin, This PC and the Open / Save dialog, with the pointer anywhere over the list. The selection and the focus
  stay as they are. Measurements and differences: [ctrl-wheel-zoom.md](fidelity/ctrl-wheel-zoom.md).
- Each folder remembers its exact size, and **Apply to Folders** takes the size along. The Open / Save dialog keeps its own sizes, apart from the main
  window.

### Changed
- The Large icons button of the status bar shows icons of 96 px, as on Windows, and is pressed only at that size. It used to show 48 px.
- In Small icons, rows grow with the icon when it is bigger than 16 px, also when that size comes from Preferences.

### Fixed
- **With "Single-click to open an item" on, turning the wheel could change what was selected, and Delete then took the wrong files.** The file that
  stopped under a pointer you had not moved was selected: in place of your selection, or added to it while Ctrl was held. This happens in 0.5.0, and
  probably in earlier versions, which have the same code. The pointer now has to move before resting it selects anything, also in the Open / Save
  dialog. The default, double-click to open, was not affected.
- Another view mode picked from the menu, with a shortcut or in the status bar keeps the selected files. Switching to or from Details used to drop
  them.
- With "Single-click to open an item" on, closing a menu with Esc could leave only the file under the pointer selected.
- Folders with many pictures in List and Small icons: each thumbnail that arrived laid out the whole list again, and the pictures of the entire folder
  were loaded. Now only the ones on the screen are.
- This PC: with Tiles or Content shown, the View menu also marked a second view.
- The Open / Save dialog that other programs get did not remember its size, position and columns when the profile folder was writable by your own
  private group (mode 775, which Linux Mint and Ubuntu create by default).

### Tests and origin

- **426 CTest entries** (353 in a Release configuration, which does not compile the test hooks).
- **Origin of the code:** 68.3 % of the original PCManFM-Qt lines are still present and 86.4 % of today's application code (76,355 of 88,337 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Hold Ctrl and turn the wheel over a folder: away from you the icons grow, towards you they shrink and end in List and Details. Leave the folder and come back: the size is the same.
- Select some files, turn the wheel with and without Ctrl: the same files stay selected.
- Click the Large icons button of the status bar: icons of 96 px, and the button stays pressed.

## Known limitations

Please read these before filing a bug. The limitations of [0.5.0](RELEASE_NOTES_0.5.0.md#known-limitations) and earlier releases still apply unless this list says otherwise. The new ones:

- **In folders the sequence ends at Details.** Windows goes on to Tiles and Content, which folders do not have here.
- **This PC moves through its named views only**, one per notch, without the sizes in between.
- **While a menu is open, or while you draw a selection rectangle, Ctrl + wheel does not change the size.** On Windows it does.
- **Touchpads and high resolution wheels were tested only with simulated events**, not with real hardware. Two monitors, network folders and the Save dialog were not tested, and Windows was measured at a scale of 100 % only.
- **Rows of small icons (around 35 px) are further apart than on Windows**: room is kept for three lines of name, also when the names are short.
- **The Open / Save dialog remembers a size only when it was opened with `--remember-key`**, as the file chooser portal does; otherwise the size lasts while the dialog is open. The folders where you turned the wheel are then listed in `file-dialog-views.json`, in your profile.
- **In right-to-left languages the address bar sometimes does not scroll to the current folder** after a click on an earlier folder of a very long path. It was seen on a machine under heavy load, in 0.4.1 and in 0.5.0, and is not fixed.

Still true from 0.5.0, among others:

- **A pinned folder on a mount that does not answer keeps the Open / Save dialog from opening**, and the application from starting.
- **Some context menus were not measured on Windows**, and the rows without a Linux equivalent are left out or adapted ([context-menu-matrix.md](fidelity/context-menu-matrix.md)). Mount needs `gnome-disk-image-mounter`.
- **X11 only**; Wayland is not tested. Only Ubuntu 24.04 (amd64) was tested with the binary package.
- **The translations are machine-generated and unreviewed.** This release adds no new messages.

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the original code is left: [ORIGIN.md](ORIGIN.md).
