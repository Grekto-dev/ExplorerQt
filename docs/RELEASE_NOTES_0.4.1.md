# ExplorerQt 0.4.1 - release notes

Patch release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. It fixes two defects: a file dragged into another program and let go at once was often not dropped, and a submenu on a second monitor could be cut the first time it opened. The previous releases are described in [RELEASE_NOTES_0.4.0.md](RELEASE_NOTES_0.4.0.md), [RELEASE_NOTES_0.3.6.md](RELEASE_NOTES_0.3.6.md), [RELEASE_NOTES_0.3.5.md](RELEASE_NOTES_0.3.5.md), [RELEASE_NOTES_0.3.4.md](RELEASE_NOTES_0.3.4.md), [RELEASE_NOTES_0.3.3.md](RELEASE_NOTES_0.3.3.md), [RELEASE_NOTES_0.3.2.md](RELEASE_NOTES_0.3.2.md), [RELEASE_NOTES_0.3.1.md](RELEASE_NOTES_0.3.1.md), [RELEASE_NOTES_0.3.0.md](RELEASE_NOTES_0.3.0.md), [RELEASE_NOTES_0.2.5.md](RELEASE_NOTES_0.2.5.md), [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md), [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-25.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.4.1_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.4.1_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.4.1` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt, 12 patches), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts.

## What changed

### Fixed
- Dragging a file into another program (a web browser in particular) and letting go at once now drops it. Before, the file was often not
  taken unless it was held still over the target for a moment. There were three causes: the app's own drag card could take the drag while
  the pointer was moving (this also affected quick drops inside the app); a browser's first answer to a drag is "no" and it was never
  asked again with a still pointer; and a release that came before the answer cancelled the drag. The measurements are in
  [drag-drop.md](fidelity/drag-drop.md).
- Released over another program at a place that does not accept files, the drag is now cancelled after up to half a second (two seconds
  for a program that does not answer at all).
- Menus on a second monitor: the first time a submenu opened there, it could show a single row (for example "Send to" or "New" in the
  classic context menu). Popups are now placed on their screen, whole, before they are shown.

### Tests and origin

- **CTEST_DEBUG CTest entries** (CTEST_RELEASE in a Release configuration, which does not compile the test hooks).
- **Origin of the code:** 68.8 % of the original PCManFM-Qt lines are still present and 85.7 % of today's application code (72,125 of 84,201 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Drag a file onto the upload area of a web page and let go as soon as the pointer is over it: the page receives the file.
- With two monitors, open the classic context menu on the second one and point at "Send to": the whole submenu is there the first time.

## Known limitations

Please read these before filing a bug. The limitations of [0.4.0](RELEASE_NOTES_0.4.0.md#known-limitations) and earlier releases still apply unless this list says otherwise. The new ones:

- **Dropping onto other programs was tested with Google Chrome 159 (Flatpak) and a test drop target, both in a nested X server with a synthetic pointer.** It was not tested with a real mouse in a real desktop session, nor with other programs.
- **A drag let go where nothing accepts it is not cancelled at once.** Over another program it is cancelled after up to 0.5 s, or 2 s if that program does not answer.
- **The drag fix was not tested with more than one screen or with a scale factor other than 100 %.**
- **The cut submenu was reproduced only on a monitor other than the primary one**, with monitors simulated for the tests; the fix was not tried on a physical two-monitor desktop.
- **X11 only**; Wayland is not tested. Only Ubuntu 24.04 (amd64) was tested with the binary package.
- **The translations are machine-generated and unreviewed.** This release adds no new messages.

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the original code is left: [ORIGIN.md](ORIGIN.md).
