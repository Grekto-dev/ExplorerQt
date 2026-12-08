# ExplorerQt 0.2.5 - release notes

Small release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. A new option controls the thumbnail cache, typing a letter in a folder selects an item instead of opening the filter bar, and the address bar shows the current folder after Back, Forward and Up. The previous releases are described in [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-08.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.2.5_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.2.5_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.2.5` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself.

## What changed

### Added

- **Option "Keep a cache of thumbnails"** (Folder Options > View > advanced settings). It is ticked by default, which is how the application always worked. The cache is the standard one of the system, `~/.cache/thumbnails`, shared with other programs, and the option applies to the main window and to the Open / Save dialog (a dialog that is already open keeps the value it started with). With the box unticked nothing is read from or written to the cache: thumbnails still appear, but they are made again at every visit to a folder, so they take longer to appear (on purpose). Unticking the box and pressing Apply or OK asks first (the box starts on "Cancel"), then deletes the cache: only the files named `<32 hex digits>.png` in `normal`, `large`, `x-large` and `xx-large` and the failure markers of ExplorerQt. **Thumbnails that other programs made in those folders are deleted too**, and those programs have to make them again. "Restore Defaults" of the View tab ticks the box and deletes nothing.
- **Failed thumbnails are remembered.** A file that was read but that no decoder or thumbnailer could make a picture of (a damaged PDF, a video the system thumbnailer cannot open) gets a freedesktop failure marker in `~/.cache/thumbnails/fail/explorerqt/` and is not tried again at every visit; it is tried again when the file changes. Nothing is marked for a file over the size limit, an unreadable file, a cancelled request or a type with no thumbnailer installed. This needs libfm-qt patch 0011; the libfm-qt overlay now has 11 patches ([patches/libfm-qt/README.md](../patches/libfm-qt/README.md)).

### Changed

- **Typing a letter in a folder selects an item; it no longer opens the filter bar.** It selects the first item whose name starts with that letter, the same letter again goes to the next one (back to the first after the last), and different letters typed within 1 s of each other form a prefix. Case and accents are ignored. The filter is still there: the "Show/Focus Filter Bar" menu item, the search box of the toolbar (Ctrl+E) and the "Permanent filter bar" menu item (Ctrl+B). The Open / Save dialog did not change.

### Fixed

- **Address bar after Back, Forward, Up or a typed path.** The bar went on naming the sub-folder you had just left; it now shows the current folder, in the main window and in the Open / Save dialog. Clicking an earlier crumb still keeps the crumbs ahead of it, as Windows does. Found in 0.2.4; not checked in earlier versions.
- **Folder Options, "Use classic context menus".** Since 0.2.4 moved this row to the View tab, the dialog showed the value read when the application started, so a change made by another running ExplorerQt did not appear in it. It reads the settings file when the dialog opens again.

### Tests and origin

- **377 CTest entries** (319 in a Release configuration, which does not compile the test hooks), three more than 0.2.4 (374 and 317): `typeahead-ui` (typing a letter in a folder), `libfm-thumb-cache` (the cache switch and the failure markers of libfm-qt patch 0011) and, in the Debug configuration only, `thumbcache-purge` (the deletion of the cache, which uses test hooks). The Release figure was counted with `ctest -N` in a Release configuration (no test hooks) configured from this source; that tree was configured only, not built. The other new tests are inside existing entries (Folder Options, the file dialog thumbnails, the address bar, public docs).
- **Origin of the code, measured again:** 68.9 % of the original PCManFM-Qt lines are still present (it was 69.1 %: the type-ahead replaced the code that sent typed keys to the filter bar, 43 lines) and 83.5 % of today's application code (61,243 of 73,325 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Folder Options > View: untick "Keep a cache of thumbnails", press Apply, and see the question that starts on "Cancel"; Cancel leaves the box ticked and deletes nothing. Confirm, and `~/.cache/thumbnails/normal` has no `.png` files left; open a folder with pictures and see that the thumbnails are made again (slower than with the cache on).
- Tick the box again, visit a folder of pictures twice and see that the second visit is fast (the thumbnails were written to `~/.cache/thumbnails`).
- In a folder, type `d` and see the first item that starts with `d` selected, with no filter bar; type `d` again for the next one; type `do` quickly for the first item that starts with `do`. Ctrl+E still filters.
- Open a sub-folder, press Back (or Alt+Left, or Up) and look at the address bar: it ends at the folder you are in. Click an earlier crumb: the crumbs after it stay.

## Known limitations

Please read these before filing a bug. The limitations of [0.2.4](RELEASE_NOTES_0.2.4.md#known-limitations), [0.2.3](RELEASE_NOTES_0.2.3.md#known-limitations), [0.2.2](RELEASE_NOTES_0.2.2.md#known-limitations), [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

- **X11 only.** Only the xcb platform is shipped and tested for the windows; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.
- **Shift+F10 did not open a context menu in the X server used for testing**, and the application does not handle it itself; whether it works on a real desktop was not checked. The Menu key opens the context menu.
- **With "Keep a cache of thumbnails" off, every visit to a folder makes its thumbnails again.** That is slower, on purpose. Unticking the option also deletes the thumbnails other programs keep in `~/.cache/thumbnails`.
- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand). The five texts of the new option (the box, its tooltip and the confirmation box) have low confidence in some languages and need a native speaker: Asturian (ast), Welsh (cy), Irish (ga), Occitan (oc), Basque (eu), Filipino (fil), Esperanto (eo), Georgian (ka), Kazakh (kk), Sinhala (si) and Uyghur (ug). They are shown in English in Mapudungun (arn), Luganda (lg), Interlingue (ie) and Kabyle (kab).
- **The Windows 11 style context menu has declared omissions** (Windows rows that need Windows services); see [context-menu-modern-list.md](fidelity/context-menu-modern-list.md).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder with a Tux-style penguin), both supplied by the project owner (GPL-2.0-or-later with the project). The Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
