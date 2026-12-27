# ExplorerQt 0.7.0 - release notes

Minor release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. The Details view now filters by column, the mouse wheel scrolls as on Windows 11, and one button puts every option back to default. The previous release is described in [RELEASE_NOTES_0.6.0.md](RELEASE_NOTES_0.6.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-27.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.7.0_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.7.0_amd64.deb`
  - The binary package is built for Ubuntu 24.04. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.7.0` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt, 12 patches), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts.

## After updating

- **The mouse wheel behaves differently**: it moves whole rows at once instead of gliding. Your own numbers, and smooth scrolling, are in **Preferences > Display > Mouse wheel scrolling**. If you had "Disable smooth scrolling" on, you now have *Custom*, 3 lines, not smooth.
- **With the Windows icon theme, the project's own drawings are shown instead of the downloaded icons** where both exist. To keep the downloaded ones, tick **Prefer the downloaded icons** in Preferences. Nothing is deleted or downloaded again.
- **In the dark theme a filtered column has no mark**, as on Windows: the status bar only gives the count of what is shown. If you want the check mark, tick **Mark the filtered column in the dark theme** in Preferences > Display.

## What changed

### Added
- **Filter by column in the Details view**, as on Windows 11: the arrow on a column title opens a list of groups with check boxes (name ranges, dates, types,
  sizes), in folders, search results, the Recycle Bin, This PC and the Open / Save dialog. What the filter hides is never selected, so Delete, Cut and drag
  cannot reach it. As on Windows, in the dark theme a filtered column carries no mark. In folder windows, Tab from the list reaches the column titles (arrows
  walk them, Down opens the filter, Space sorts). Details: [column-filter.md](fidelity/column-filter.md).
- **Preferences > Display > "Mark the filtered column in the dark theme"**, off by default: beyond Windows, it puts the check mark of a filtered column in
  the dark theme too, in every window, in This PC and in the Open / Save dialog.
- In This PC, a click on a column title of the Details view sorts by it (Name, Type, Total Size, Free space).
- **Preferences > Reset everything…** puts every option back to its default, in all open windows at once: Preferences, Folder Options and how the
  libraries appear. It asks first, with the focus on Cancel. Rounded window corners, full file names and the dimming of hidden items change completely
  only after a restart. Two boxes, not ticked, also forget the view of each folder and delete the customizations of the context menu. The language, your
  files, favorites, pinned folders, recent items and downloaded icons stay, and so do the default file manager and the integration with other
  applications. The settings as they were are copied to a `backup-…` folder of the profile first (the last three are kept). Details:
  [reset-defaults.md](fidelity/reset-defaults.md).
- **Rotate right is a button of the command bar**, right after Rotate left, and a disk image (.iso) has a **Mount** button.
- The 55 new messages are translated into the other languages by machine, unreviewed; the partial ones (Interlingue, Kabyle, Luganda) can still show English
  for some of them.

### Changed
- **The mouse wheel scrolls as on Windows 11** in the lists of files: three rows a notch (one column in List), at once, with a whole row at the edge. The
  navigation pane, This PC and the Open / Save dialog follow the same rules; Home, the details pane and the suggestions of the address bar glide by 15 % of
  their height. The smooth scrolling of 0.6.0 took 0.3 s a notch, longer on a busy machine. Details: [wheel-scroll.md](fidelity/wheel-scroll.md).
- PageDown, PageUp and the track of the scroll bar glide by a page in the lists of files, as on Windows.
- Preferences > Display > "Mouse wheel scrolling" has your own numbers: lines per notch or one screen, smooth or not, and the speed. It replaces "Disable
  smooth scrolling"; if you had that on, the list still scrolls without animation.
- The buttons of the command bar follow the kind of file as measured on Windows (GIF and WebP only offer Set as background, SVG and ICO neither that nor
  Rotate, one or several archives offer Extract all), and in a narrow window one button at a time goes to "···", only when it does not fit.
- The icons of the commands of the selection (set as background, rotate, extract, mount, Recycle Bin, eject) were redrawn, the same drawing on the bar,
  in "···" and in the context menus, in both icon themes.
- **In the Windows icon theme the project's own drawings now come before the downloaded icons.** A new box in Preferences, "Prefer the downloaded icons"
  (off; enabled once icons were downloaded), brings the old order back.
- The Recycle Bin (empty and full), the user folder, the network drive, Network and the shortcut mark were redrawn from written descriptions.
- The arrow of a symbolic link sits in the bottom left corner of the icon, as on Windows, in every view and in the Open / Save dialog. In the Windows icon
  theme a broken link shows that arrow only.
- New neutral drawings, made from scratch, for the audio, video, picture and PowerShell script icons of the project's own icon set; audio and video are no
  longer the same drawing, and their 16 and 32 px variants are the ones painted at those sizes.

### Fixed
- **The title of a column lights up under the pointer, as on Windows 11**, in folders, search results, the Recycle Bin, This PC and the Open / Save dialog.
  The colors (at rest, under the pointer and held down), the size of the highlight and the text were measured again. Details:
  [hover-states.md](fidelity/hover-states.md).
- Right to left, repainting a column title no longer erases the line next to it.
- Opening Preferences and pressing OK no longer empties a list of recent files or searches that is kept while its option is 0.

### Tests and origin

- **445 CTest entries** (364 in a Release configuration, which does not compile the test hooks).
- **Origin of the code:** 68.3 % of the original PCManFM-Qt lines are still present and 86.9 % of today's application code (79,697 of 91,670 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- In Details, rest the pointer on a column title: it lights up and shows a small arrow. Open it and tick a group: only those items stay, and the selection is cleared. Press Esc to undo.
- Turn the wheel over a folder with many files: the list moves by whole rows.
- Select one JPEG or PNG picture: Rotate left and Rotate right are both on the command bar when the window is wide enough.
- Open **Preferences > Reset everything…** and cancel: nothing changes.

## Known limitations

Please read these before filing a bug. The limitations of [0.6.0](RELEASE_NOTES_0.6.0.md#known-limitations) and earlier releases still apply unless this list says otherwise. The new ones:

- **In the dark theme nothing shows that items are filtered out** until the list of the column is opened (unless you turn on the mark in Preferences). A filter stays in the view modes that have no titles.
- **The filter differs from Windows in places**: in search results it filters instead of leaving the search, Home and End do not tick boxes, and there is no "Calculating filters..." row. The date groups were measured on Windows on one day of the week (a Saturday), and the This PC group for drives over 80 GB was not measured. The keyboard reaches the column titles in folder windows only. The list was not tried on two real monitors. [column-filter.md](fidelity/column-filter.md).
- **A column divider is grabbed 4 px on each side** (on Windows, from the divider to 9 px on its right), and a dragged column moves on release.
- **Touchpads and high resolution wheels were tested only with simulated events**, not with real hardware, and touchpads were not measured on Windows. Small icons scroll a column a notch, because they flow in columns here. [wheel-scroll.md](fidelity/wheel-scroll.md).
- **The command bar has no Burn button** for disk images and cannot mount `.vhdx` files; Set as background takes one picture at a time.
- **An Open / Save dialog already open in another program** does not follow a change of **Prefer the downloaded icons**; the next one does.
- **The column titles and the wheel were measured on Windows at a scale of 100 % only**, on one reference machine.

Still true from 0.6.0, among others:

- **In folders the Ctrl + wheel sizes end at Details**, and This PC moves through its named views only.
- **Rows of small icons are further apart than on Windows.**
- **The Open / Save dialog remembers a size only when it was opened with `--remember-key`**, as the file chooser portal does.
- **In right-to-left languages the address bar sometimes does not scroll to the current folder** after a click on an earlier folder of a very long path.
- **A pinned folder on a mount that does not answer keeps the Open / Save dialog from opening**, and the application from starting.
- **Some context menus were not measured on Windows**, and the rows without a Linux equivalent are left out or adapted ([context-menu-matrix.md](fidelity/context-menu-matrix.md)). Mount needs `gnome-disk-image-mounter`.
- **X11 only**; Wayland is not tested. The binary package is for Ubuntu 24.04 (amd64).
- **The translations are machine-generated and unreviewed.** In Hindi and Sinhala with the font at 150 %, the check boxes of Preferences are too low for their text (19 px where it needs 23.9); this is older than this release and also affects boxes that were already there.

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the original code is left: [ORIGIN.md](ORIGIN.md).
