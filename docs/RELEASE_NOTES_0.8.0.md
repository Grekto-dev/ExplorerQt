# ExplorerQt 0.8.0 - release notes

Minor release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. A library can now be given a name of your own, one check box brings back the smooth scrolling of 0.6.0, and Preferences lists its pages in a new order. The previous release is described in [RELEASE_NOTES_0.7.0.md](RELEASE_NOTES_0.7.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-28.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.8.0_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.8.0_amd64.deb`
  - The binary package is built for Ubuntu 24.04. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.8.0` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt, 12 patches), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts.

## After updating

- **The mouse wheel does not change**: the new **Smooth scrolling** box is off. Tick it in **Preferences > Display > Mouse wheel scrolling** if you liked the scrolling of 0.6.0 better.
- The box that was called "Smooth scrolling" among the custom choices is now **Animate scrolling**. Your choice is kept.
- **Preferences lists its pages in a new order**, starting with User Interface and Display.
- Your libraries keep their usual names until you give one.

## What changed

### Added
- **A library can be given a name of your own** (Preferences > Libraries > Name, or F2 on the list): the navigation pane, tabs, window titles, Home,
  menus and the Open / Save dialog show it. Only the displayed name changes; the folder on disk is not renamed or moved. "Rename" (menu or F2) on
  a library's row of the navigation pane or on its Home tile edits that same name in place. An empty name, "Restore this library", "Restore
  defaults" and "Reset everything" bring the usual names back. Typing a library's name in the address bar opens its folder. Details:
  [libraries.md](fidelity/libraries.md).
- **Preferences > Display > Mouse wheel scrolling > "Smooth scrolling"**, off by default: the wheel, PageDown, PageUp and the track of the scroll bar
  behave as before the Windows 11 rule (the wheel slides, the pages jump), in every area and in the Open / Save dialog. The other choices of the group
  wait, with their values. Details: [wheel-scroll.md](fidelity/wheel-scroll.md).
- The 8 new messages are translated into the other languages by machine, unreviewed; the partial ones (Interlingue, Kabyle, Luganda) can still show
  English for some of them.

### Changed
- The pages of Preferences are listed in a new order: User Interface, Display, Thumbnail, Language, Behavior, Folders, Libraries, Volume, Other apps,
  Advanced.
- The box of the custom wheel scrolling that was called "Smooth scrolling" is now "Animate scrolling"; the same setting.
- The list of Preferences > Libraries has taller rows: its check boxes no longer touch each other.

### Fixed
- **A screen reader or another accessibility tool no longer crashes ExplorerQt.** With one attached (AT-SPI, on by default on many desktops),
  moving or switching off a library in Preferences > Libraries and pressing Apply could end the program: a fault of Qt 6.8 with trees that
  changed. Found in 0.7.0.
- **F2 with the keyboard on a row of the navigation pane no longer renames the file selected in the list.** Found in 0.7.0; older releases did the same.
- ExplorerQt no longer crashes when "Reset everything" in another of its processes arrives while the folder or icon chooser of Preferences >
  Libraries is open. Found in 0.7.0.
- For those who run the test suite: two tests empty the Recycle Bin for real, and it also listed the bins of the machine's other volumes
  (`$topdir/.Trash-$uid`), so they could permanently delete files there. They now skip in that case. The application itself was not affected.

### Tests and origin

- **446 CTest entries** (364 in a Release configuration, which does not compile the test hooks).
- **Origin of the code:** 68.3 % of the original PCManFM-Qt lines are still present and 87.0 % of today's application code (80,406 of 92,380 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- In **Preferences > Libraries**, give Downloads another name and press Apply: the navigation pane and the tab show it, and the folder on disk keeps its name.
- On Home, choose "Rename" on a library's Quick access tile: only the displayed name changes.
- If you use a screen reader: move a library up or down in **Preferences > Libraries** and press Apply; the program stays open.
- Tick **Smooth scrolling** and turn the wheel over a folder with many files: the list slides. Untick it: the list moves by whole rows again.

## Known limitations

Please read these before filing a bug. The limitations of [0.7.0](RELEASE_NOTES_0.7.0.md#known-limitations) and earlier releases still apply unless this list says otherwise. The new ones:

- **In a window, F2 right after a click on a library's row of the navigation pane does not rename it**: the click hands the keyboard to the file list, so F2 acts on the list. Use "Rename" in the row's menu, or reach the pane with the keyboard.
- **A library's own name is a displayed name only**: the address bar's path, file listings, history and file paths go on showing the real folder name.
- **The Open / Save dialog was not tried from another application through the file chooser portal** with a renamed library.
- **The accessibility crash was checked with a script that asks as a screen reader does** (AT-SPI), not with Orca or another screen reader.
- **Smooth scrolling was compared with 0.6.0 in a nested X server with simulated wheel events**, not with real hardware; This PC had too few drives there to scroll.

Still true from 0.7.0, among others:

- **In the dark theme nothing shows that items are filtered out** until the list of the column is opened (unless you turn on the mark in Preferences).
- **Touchpads and high resolution wheels were tested only with simulated events**, not with real hardware.
- **A pinned folder on a mount that does not answer keeps the Open / Save dialog from opening**, and the application from starting.
- **X11 only**; Wayland is not tested. The binary package is for Ubuntu 24.04 (amd64).
- **The translations are machine-generated and unreviewed.**

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the original code is left: [ORIGIN.md](ORIGIN.md).
