# ExplorerQt 0.2.4 - release notes

Small release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. Three rows of Folder Options moved from the General tab to the View tab, and the `.deb` package now recommends the `zip` package that Compress to > ZIP file needs. Nothing else changed since 0.2.3. The previous releases are described in [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-07.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.2.4_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.2.4_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.2.4` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself.

## What changed

### Changed

- **Folder Options: three rows moved from the General tab to the View tab.** They are the status bar checkbox ("Show item count and free space in the status bar"), the icon theme row and the classic context menu row (with "Customize…"). The controls and what they do are the same; "Restore Defaults" of the View tab now resets them.
- **The `.deb` recommends the `zip` package.** Compress to > ZIP file runs the external `zip` program; without it the row shows "The zip program was not found." and creates nothing. `zip` is a recommended package, not a dependency: `apt install ./explorerqt_0.2.4_amd64.deb` installs it unless recommended packages are turned off in apt, `dpkg -i` does not, and a machine without it works as before, with that one row reporting the missing program.

### Tests and origin

- **374 CTest entries** (317 in a Release configuration, which does not compile the test hooks), the same numbers as 0.2.3: no entry was added or removed. The test that requires `zip` in `Recommends` and not in `Depends` is a new test inside the existing packaging entry, and the checks of this release's changelog entry and notes are new tests inside the public-docs entry. The Release figure is the number of entries 0.2.3 had in a Release configuration, carried over because no entry changed; it was not counted again from a Release build of this commit.
- **Origin of the code, measured again:** 69.1 % of the original PCManFM-Qt lines are still present and 83.3 % of today's application code (60,689 of 72,814 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Open Folder Options and look for the three rows above on the View tab (and not on the General tab); change them, press Restore Defaults on the View tab and see them go back to their defaults.
- On a machine where `zip` is installed, Compress to > ZIP file creates the archive; after `sudo apt remove zip` the same row shows "The zip program was not found.".
- `dpkg -s explorerqt` lists `zip` under `Recommends`.

## Known limitations

Please read these before filing a bug. The limitations of [0.2.3](RELEASE_NOTES_0.2.3.md#known-limitations), [0.2.2](RELEASE_NOTES_0.2.2.md#known-limitations), [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

- **X11 only.** Only the xcb platform is shipped and tested for the windows; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.
- **Shift+F10 did not open a context menu in the X server used for testing**, and the application does not handle it itself; whether it works on a real desktop was not checked. The Menu key opens the context menu.
- **The Windows 11 style context menu has declared omissions** (Windows rows that need Windows services); see [context-menu-modern-list.md](fidelity/context-menu-modern-list.md).
- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder with a Tux-style penguin), both supplied by the project owner (GPL-2.0-or-later with the project). The Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
