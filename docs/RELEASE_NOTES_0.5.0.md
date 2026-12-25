# ExplorerQt 0.5.0 - release notes

Minor release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. The context menus follow Windows 11 by place and by kind of item, you can choose the default view of folders, and Folder Options has the layout of the Windows 11 window. It also fixes a menu that could act on the wrong file (first item under [Fixed](#fixed)). The previous releases are described in [RELEASE_NOTES_0.4.1.md](RELEASE_NOTES_0.4.1.md), [RELEASE_NOTES_0.4.0.md](RELEASE_NOTES_0.4.0.md), [RELEASE_NOTES_0.3.6.md](RELEASE_NOTES_0.3.6.md), [RELEASE_NOTES_0.3.5.md](RELEASE_NOTES_0.3.5.md), [RELEASE_NOTES_0.3.4.md](RELEASE_NOTES_0.3.4.md), [RELEASE_NOTES_0.3.3.md](RELEASE_NOTES_0.3.3.md), [RELEASE_NOTES_0.3.2.md](RELEASE_NOTES_0.3.2.md), [RELEASE_NOTES_0.3.1.md](RELEASE_NOTES_0.3.1.md), [RELEASE_NOTES_0.3.0.md](RELEASE_NOTES_0.3.0.md), [RELEASE_NOTES_0.2.5.md](RELEASE_NOTES_0.2.5.md), [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md), [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-25.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.5.0_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.5.0_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.5.0` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt, 12 patches), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts.

## After updating

- **Folders you never adjusted open in Details, by name.** Until 0.4.1 they took the last view and sort used in any folder. The folders you adjusted keep their view and sort; where you had changed only one of the two, the other is the default.
- **If you used Apply to Folders in 0.4.1, choose again**, with the same button or in Preferences > Folders. 0.4.1 stored that choice in the same place as the last view used, so the update cannot tell them apart and starts at Details, by name.
- **Options that left Folder Options:**

  | Option | Now in |
  |---|---|
  | Show item count and free space in the status bar | Preferences > User Interface |
  | Use classic context menus, and **Customize…** | Preferences > User Interface |
  | Open new tabs in | Preferences > User Interface |
  | Icon theme | Preferences > Display |

- **Rows that now need Shift + right click:** Select all and Show hidden files and folders on the empty area; Open with and New on a folder. Ctrl+A and Ctrl+H work as before.

## What changed

### Added
- Preferences > Folders: the default view, sort and order of the folders you have not adjusted, with **Restore default**.
- Context menus: Add to Favorites / Remove from Favorites on files; Open file location on symbolic links (goes to the target and selects it); Mount on
  disk images (needs `gnome-disk-image-mounter`); in the classic menu, Install on fonts (for the current user) and Set as desktop background and
  Rotate on pictures; a menu on the empty area of search results.
- Open / Save dialog: the menu of the navigation pane can pin and unpin. The change shows in the main window at once.
- Preferences > User Interface: **Restore default** for the status bar, the context menus and what new tabs open.
- Home: Ctrl+C copies the selected items.

### Changed
- **Context menus follow Windows 11 by place and by kind of item**, in the modern and in the classic look: common, read-only and network folders,
  search results, Home, This PC, the Recycle Bin and the navigation pane. What was measured, adapted and left out is in
  [context-menu-matrix.md](fidelity/context-menu-matrix.md).
  - Shift + right click opens the classic menu at once. Select all and Show hidden files and folders (empty area), and Open with and New (on a
    folder), now show only that way.
  - What cannot be done to an item (Cut, Delete or Rename in a read-only folder, Paste on a folder with nothing to paste) is left out instead of
    shown grey.
  - A file that no program opens has Open with as its first row.
  - Home: folders and recent files have the rows of the file menus, also for several selected items. Cut, Delete and Rename are never there.
  - Navigation pane: with the classic menus off, it has the Windows 11 menu.
- **Changing the view or the sort inside a folder no longer changes the other folders.** After the update, folders you never adjusted open in
  Details, by name; the folders you adjusted keep their view.
- Apply to Folders also takes the sort of the current folder; Reset Folders goes back to the default chosen in Preferences.
- Folder Options has the size, tabs, groups and settings tree of the Windows 11 window and no longer grows with long captions. It follows the light
  or dark theme.
- The status bar information and the classic context menus with **Customize…** moved from Folder Options to Preferences > User Interface. The icon
  theme and "Open new tabs in", which were in both windows, are in Preferences only. The Preferences tab is now the link "Open Preferences…".
- Recycle Bin: opening an item shows its properties instead of opening the file.
- Create shortcut in a folder that cannot be written offers to put the shortcut on the Desktop.
- Home: Enter opens all the selected items; opening more than 20 at once asks first, as in a folder.
- New icon for Open in Terminal, drawn from scratch from measurements of the Windows 11 menus, and one for Unpin from Quick access.

### Removed
- Folder Options: two rows that could never be used, "Show libraries" (see Preferences > Libraries) and "Search with a virtual assistant and the
  cloud".

### Fixed
- **A menu opened with Shift + right click could act on the wrong item.** In 0.4.1 and earlier, if another item was selected, the menu was for that
  item and not for the one under the pointer: Delete, for example, sent the other file to the Recycle Bin. With nothing selected, the menu of the empty area opened.
  The same happened with Ctrl. The menu is now always for the item under the pointer, or for the whole selection when that item is part of it.
- Open / Save dialog: libraries unpinned from the navigation pane came back there, the text had another font, and an open dialog did not follow
  changes. Its pane is now the one of the main window, also in the dialog other programs get.
- Two running processes could undo each other's folder views, pinned folders and unpinned places.
- After the last pinned folder was removed, a program started later could keep its pins in another file than the ones already open.
- Pinning a folder while the bookmarks file cannot be written no longer shows it as pinned; a message names the file.
- Preferences says when the settings could not be saved, and stays open so that you can try again.
- Apply to Folders and Reset Folders revealed the Date created, Owner and Group columns, which are hidden by default.
- Search: showing hidden files takes effect on the results at once, and Open file location selects a result that is in the searched folder itself.
- Open in Terminal had no icon in several menus with the Fluent icon theme.
- A command of your own placed right after Open in the modern context menu could end up further down.

### Tests and origin

- **CTEST_DEBUG CTest entries** (CTEST_RELEASE in a Release configuration, which does not compile the test hooks).
- **Origin of the code:** 68.8 % of the original PCManFM-Qt lines are still present and 85.7 % of today's application code (72,560 of 84,636 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Select a file, then Shift + right click another one: the menu, and what it does, is for the second file.
- Open Preferences > Folders, choose another view and press Apply: the open folders you never adjusted change, the others stay.
- Right-click a file, a folder and the empty area in a common folder, in Home and in the Recycle Bin: the rows differ by place.
- Unpin a folder in the Open / Save dialog: it leaves the main window too.

## Known limitations

Please read these before filing a bug. The limitations of [0.4.1](RELEASE_NOTES_0.4.1.md#known-limitations) and earlier releases still apply unless this list says otherwise. The new ones:

- **Some menus were not measured on Windows:** a share of a really remote server (the reference shared a folder with itself), the computers of the Network view, the submenus outside a common folder, and on Home the files that are not text, a folder in Favorites and the Shared tab. They have the rows of the closest measured kind, or the ones they had.
- **Rows without a Linux equivalent are left out** (Microsoft Defender, Give access to, Restore previous versions, Copilot, Print, Pin to Start, Cast to Device, Run as administrator and others). Some are adapted: Send to in place of Share with, the default text editor in place of Notepad, Open before Mount on a disk image, Install for the current user only, and Open with kept on programs, where Windows has none. The full lists are in [context-menu-matrix.md](fidelity/context-menu-matrix.md).
- **Mount needs `gnome-disk-image-mounter`** (package `gnome-disk-utility`); without it the row is not shown. It was tested with a stand-in for that program, not by mounting a real image.
- **A pinned folder on a mount that does not answer still keeps the Open / Save dialog from opening**, and the application from starting, as in earlier releases. A library on such a mount does not.
- **The navigation pane of the Open / Save dialog always has the classic menu**, and pinned folders are reordered in the main window only.
- **The default view is one for all folders.** Windows opens folders of pictures in large icons and sorts Downloads by date; here they follow the same default as the others.
- **Folder Options in the dark theme has colors of our own** (Windows keeps that window light), and the options this app does not support are shown disabled, with the reason in the tooltip.
- **The new menus were tried in a nested X server with a synthetic pointer**, not in a real desktop session, nor with two monitors or a scale factor other than 100 %.
- **X11 only**; Wayland is not tested. Only Ubuntu 24.04 (amd64) was tested with the binary package.
- **The translations are machine-generated and unreviewed**, the texts added in this release included. Mapudungun has no translation, and Luganda, Interlingue and Kabyle show English for part of the text.

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the original code is left: [ORIGIN.md](ORIGIN.md).
