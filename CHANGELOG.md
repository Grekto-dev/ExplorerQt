# Changelog

All notable changes to ExplorerQt are listed here. ExplorerQt is a fork of PCManFM-Qt 2.4.1; the change log of the upstream project up to that point is kept unchanged in [CHANGELOG](CHANGELOG).

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.8.0] - 2026-12-28

Minor release: a library can be given a name of your own, one check box brings back the smooth scrolling of 0.6.0, and Preferences lists its pages in a new order. The [release notes](docs/RELEASE_NOTES_0.8.0.md) say what to expect after updating and what is known not to work.

### Added
- **A library can be given a name of your own** (Preferences > Libraries > Name, or F2 on the list): the navigation pane, tabs, window titles, Home,
  menus and the Open / Save dialog show it. Only the displayed name changes; the folder on disk is not renamed or moved. "Rename" (menu or F2) on
  a library's row of the navigation pane or on its Home tile edits that same name in place. An empty name, "Restore this library", "Restore
  defaults" and "Reset everything" bring the usual names back. Typing a library's name in the address bar opens its folder. Details:
  [libraries.md](docs/fidelity/libraries.md).
- **Preferences > Display > Mouse wheel scrolling > "Smooth scrolling"**, off by default: the wheel, PageDown, PageUp and the track of the scroll bar
  behave as before the Windows 11 rule (the wheel slides, the pages jump), in every area and in the Open / Save dialog. The other choices of the group
  wait, with their values. Details: [wheel-scroll.md](docs/fidelity/wheel-scroll.md).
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
- **Tests and origin statistics:** 446 CTest entries (364 in a Release configuration); 68.3 % of the original PCManFM-Qt lines are still present ([ORIGIN.md](docs/ORIGIN.md)).

### Known limitations

See [docs/RELEASE_NOTES_0.8.0.md](docs/RELEASE_NOTES_0.8.0.md#known-limitations).

## [0.7.0] - 2026-12-27

Minor release: the Details view filters by column, the mouse wheel scrolls as on Windows 11, and one button puts every option back to default. The [release notes](docs/RELEASE_NOTES_0.7.0.md) say what to expect after updating and what is known not to work.

### Added
- **Filter by column in the Details view**, as on Windows 11: the arrow on a column title opens a list of groups with check boxes (name ranges, dates, types,
  sizes), in folders, search results, the Recycle Bin, This PC and the Open / Save dialog. What the filter hides is never selected, so Delete, Cut and drag
  cannot reach it. As on Windows, in the dark theme a filtered column carries no mark. In folder windows, Tab from the list reaches the column titles (arrows
  walk them, Down opens the filter, Space sorts). Details: [column-filter.md](docs/fidelity/column-filter.md).
- **Preferences > Display > "Mark the filtered column in the dark theme"**, off by default: beyond Windows, it puts the check mark of a filtered column in
  the dark theme too, in every window, in This PC and in the Open / Save dialog.
- In This PC, a click on a column title of the Details view sorts by it (Name, Type, Total Size, Free space).
- **Preferences > Reset everything…** puts every option back to its default, in all open windows at once: Preferences, Folder Options and how the
  libraries appear. It asks first, with the focus on Cancel. Rounded window corners, full file names and the dimming of hidden items change completely
  only after a restart. Two boxes, not ticked, also forget the view of each folder and delete the customizations of the context menu. The language, your
  files, favorites, pinned folders, recent items and downloaded icons stay, and so do the default file manager and the integration with other
  applications. The settings as they were are copied to a `backup-…` folder of the profile first (the last three are kept). Details:
  [reset-defaults.md](docs/fidelity/reset-defaults.md).
- **Rotate right is a button of the command bar**, right after Rotate left, and a disk image (.iso) has a **Mount** button.
- The 55 new messages are translated into the other languages by machine, unreviewed; the partial ones (Interlingue, Kabyle, Luganda) can still show English
  for some of them.

### Changed
- **The mouse wheel scrolls as on Windows 11** in the lists of files: three rows a notch (one column in List), at once, with a whole row at the edge. The
  navigation pane, This PC and the Open / Save dialog follow the same rules; Home, the details pane and the suggestions of the address bar glide by 15 % of
  their height. The smooth scrolling of 0.6.0 took 0.3 s a notch, longer on a busy machine. Details: [wheel-scroll.md](docs/fidelity/wheel-scroll.md).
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
  [hover-states.md](docs/fidelity/hover-states.md).
- Right to left, repainting a column title no longer erases the line next to it.
- Opening Preferences and pressing OK no longer empties a list of recent files or searches that is kept while its option is 0.
- **Tests and origin statistics:** 445 CTest entries (364 in a Release configuration); 68.3 % of the original PCManFM-Qt lines are still present ([ORIGIN.md](docs/ORIGIN.md)).

### Known limitations

See [docs/RELEASE_NOTES_0.7.0.md](docs/RELEASE_NOTES_0.7.0.md#known-limitations).

## [0.6.0] - 2026-12-26

Minor release: Ctrl + mouse wheel changes the size of the icons, as on Windows 11. It also fixes a selection that could change by itself with single-click opening. The [release notes](docs/RELEASE_NOTES_0.6.0.md) say what to expect after updating and what is known not to work.

### Added
- **Ctrl + mouse wheel changes the size of the icons, as on Windows 11**: from 256 down to 16 px in the same steps, then List and Details. It works in
  folders, search results, the Recycle Bin, This PC and the Open / Save dialog, with the pointer anywhere over the list. The selection and the focus
  stay as they are. Measurements and differences: [ctrl-wheel-zoom.md](docs/fidelity/ctrl-wheel-zoom.md).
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
- **Tests and origin statistics:** 426 CTest entries (353 in a Release configuration); 68.3 % of the original PCManFM-Qt lines are still present ([ORIGIN.md](docs/ORIGIN.md)).

### Known limitations

See [docs/RELEASE_NOTES_0.6.0.md](docs/RELEASE_NOTES_0.6.0.md#known-limitations).

## [0.5.0] - 2026-12-25

Minor release: context menus that follow Windows 11 by place and by kind of item, a default view for the folders you have not adjusted, and Folder Options with the layout of the Windows 11 window. The [release notes](docs/RELEASE_NOTES_0.5.0.md) say what to expect after updating and what is known not to work.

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
  [context-menu-matrix.md](docs/fidelity/context-menu-matrix.md).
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
- **Tests and origin statistics:** 424 CTest entries (352 in a Release configuration); 68.3 % of the original PCManFM-Qt lines are still present ([ORIGIN.md](docs/ORIGIN.md)).

### Known limitations

See [docs/RELEASE_NOTES_0.5.0.md](docs/RELEASE_NOTES_0.5.0.md#known-limitations).

## [0.4.1] - 2026-12-25

Patch release: a file dragged into another program and let go at once is now dropped, and a submenu on a second monitor is whole the first time it opens. The [release notes](docs/RELEASE_NOTES_0.4.1.md) list what is known not to work.

### Fixed
- Dragging a file into another program (a web browser in particular) and letting go at once now drops it. Before, the file was often not
  taken unless it was held still over the target for a moment: the app's own drag card could take the drag while the pointer was moving
  (this also affected quick drops inside the app), a browser's first answer to a drag is "no" and it was never asked again with a still
  pointer, and a release that came before the answer cancelled the drag. Released over another program at a place that does not accept
  files, the drag is now cancelled after up to half a second (two seconds for a program that does not answer at all).
- Menus on a second monitor: the first time a submenu opened there, it could show a single row (for example "Send to" or "New" in the
  classic context menu). Popups are now placed on their screen, whole, before they are shown.
- **Tests and origin statistics:** 404 CTest entries (338 in a Release configuration); 68.8 % of the original PCManFM-Qt lines are still present ([ORIGIN.md](docs/ORIGIN.md)).

### Known limitations

See [docs/RELEASE_NOTES_0.4.1.md](docs/RELEASE_NOTES_0.4.1.md#known-limitations).

## [0.4.0] - 2026-12-24

Minor release: a selection rectangle and the Windows 11 right-click menus in This PC, and a new Libraries page in Preferences. The [release notes](docs/RELEASE_NOTES_0.4.0.md) list what is known not to work.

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
- **Tests and origin statistics:** 402 CTest entries (337 in a Release configuration); 68.8 % of the original PCManFM-Qt lines are still present ([ORIGIN.md](docs/ORIGIN.md)).

### Known limitations

See [docs/RELEASE_NOTES_0.4.0.md](docs/RELEASE_NOTES_0.4.0.md#known-limitations).

## [0.3.6] - 2026-12-14

Patch release: the arrows of the address bar list the sub-folders of remote and user-space mounts too, a click on an earlier crumb now drops the crumbs ahead (at the owner's request; Windows keeps them), and five defects found while testing 0.3.5 are fixed. The [release notes](docs/RELEASE_NOTES_0.3.6.md) list what is known not to work.

### Changed

- **A click on an earlier crumb of the address bar drops the crumbs ahead.** The bar now ends at the folder you clicked, as it already did after Back, Forward, Up or a typed path; a click or Space on a crumb changes the bar right away, before the folder has been listed. Windows keeps the crumbs of the folder you left after such a click (measured); the owner asked for this behavior, and [docs/fidelity/address-bar-behavior.md](docs/fidelity/address-bar-behavior.md) records the difference (D11).
- **Tests and origin statistics:** 399 CTest entries (337 in a Release configuration), 1 more than 0.3.5; measured again for this release, 68.8 % of the original PCManFM-Qt lines are still present and 85.2 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).

### Fixed

- **The arrow after a folder of a remote or user-space mount did nothing.** Folders of FUSE mounts (an rclone Google Drive, sshfs, gvfs), of NFS and CIFS shares and network locations such as `smb://`, `sftp://` and `mtp://` had a separator without a sub-folder list; only local folders had one. Their arrow now opens the list like a local one: "Loading…" at once, the sub-folders when the folder answers (read on a background thread, never by the window; in the tests the list opens in under 50 ms over a folder that takes 700 ms to answer), and "The folder did not respond (timed out)" after 6 seconds for a mount that hangs. Closing the list cancels the read. Hidden folders are listed only when hidden items are shown; the last crumb of a remote folder is still never probed in advance. Found in 0.3.5; every earlier release had the same rule, which kept remote folders without a list to protect the window from hung mounts.
- **A missing file given on the command line opened nothing.** `explorerqt /path/setup.exe` (or its `file://` URI) for a file that no longer exists failed with "no such file or directory" (exit code 1). When its folder exists, the folder now opens without a selection, as `org.freedesktop.FileManager1` `ShowItems` already did with a missing item ([docs/fidelity/show-items.md](docs/fidelity/show-items.md)). A `file://` URI counts as a file whatever its name; a plain path only when its last part has an extension, so a mistyped folder name keeps its error; with no folder either, the error stays. Found in 0.3.5; earlier releases refused a missing path the same way.
- **Properties > Details did not see `ffprobe` or `pdfinfo` installed while the app was running.** The lookup of the two programs in `PATH` was made once for the life of the process, so installing `ffmpeg` with the app open gave no tags or bit rates until a restart. The lookup is made again, on the worker thread and at most once per program, at every opening of a Properties dialog ([docs/fidelity/properties-details.md](docs/fidelity/properties-details.md)). Found in 0.3.5, where the Details tab was introduced.
- **"Open with" missed applications whose `.desktop` file sits in a folder without a current `mimeinfo.cache`** (an entry added by hand to `~/.local/share/applications`, for example): GIO does not return them for a type until `update-desktop-database` writes the index, so the submenu showed only "Other Applications" and the chooser found no application for the type. Those folders, and only those, are now read for their `MimeType=` keys, and the submenu (for a selection of one type) and the first page of the chooser list such applications; with every folder indexed the extra cost is two `stat()` calls per data folder. Found in 0.3.5; the same code was in every earlier release.
- **The Undo and Redo rows of the command bar's "···" menu had no glyph.** They now show the Fluent "Arrow Undo" and "Arrow Redo" icons, light and dark, at the size of the other rows ([docs/fidelity/undo.md](docs/fidelity/undo.md)). Introduced in 0.3.4 with those rows; the same code was in 0.3.5.
- **Documentation:** the context-menu **Customize...** button is on the **View** tab of Folder Options, not on General as the 0.3.5 notes and changelog said (both corrected).

### Known limitations

See [docs/RELEASE_NOTES_0.3.6.md](docs/RELEASE_NOTES_0.3.6.md#known-limitations).

## [0.3.5] - 2026-12-14

Patch release: Properties > Details lists the rows Windows 11 shows for each kind of file, **Edit in text editor** appears only on text files by default, and "Show in folder" from other programs opens the folder with the file selected instead of opening the file. The [release notes](docs/RELEASE_NOTES_0.3.5.md) list what is known not to work.

### Added

- **Properties > Details by file type.** The Details tab lists the rows Windows 11 shows for each kind of file, in the same groups, order and value formats (measured on a Windows 11 reference machine; see [docs/fidelity/properties-details.md](docs/fidelity/properties-details.md)):
  - photos (JPEG, TIFF, WebP, HEIC...): Description, Origin, Image, Camera, Advanced photo and GPS, read from EXIF; PNG the same list without Subject; GIF, BMP and ICO only Image (dimensions, bit depth);
  - videos (MP4, MOV, MKV, WebM, AVI...): frame width and height, frame rate, length and the audio stream; music (MP3, FLAC, M4A, WAV, Ogg, Opus...): length, bit rate, channels, sample rate and the tags;
  - PDF (with `pdfinfo` of poppler-utils), Office Open XML and OpenDocument files: title, authors, pages and word counts when the file states them; fonts (TTF, OTF, TTC): name, version, copyright and embedding rights; EXE/DLL: the rows of their version resource (empty, see the release notes); every other file: the File group (name, type, folder path, size, dates, attributes, owner, computer).
  - Selecting several files now also gives a Details tab: the rows every file has, with "(multiple values)" where they differ.
  - The values are read from the file headers on a worker thread: the tab opens at once with the File rows and the other values arrive after it. Files on network or FUSE file systems and more than 64 selected files get the File rows only. With `ffprobe` (package `ffmpeg`, see Changed) the audio and video rows also get the tags and the video bit rates; without it the app's own parsers of MP4/MOV/M4A, Matroska/WebM, MP3, FLAC, Ogg/Opus and WAV give the length, frame size and rate, channels and sample rate.
  - Measured (Debug build, one CPU core, interface-thread CPU, best of 3): opening the Properties of a 4K JPEG costs 0.8 ms more than a text file (10.0 vs 9.2 ms), of a 1 GB MP4 1.2 ms more; the values of the 1 GB MP4 arrive about 56 ms after the window opened (with `ffprobe`).
- **Show only on compatible files**, a check box on the row of **Edit in text editor** in the context-menu editor (Folder Options > View > Customize...). It is stored with the menu (`onlyCompatibleFiles` in `context-menu.json`), takes effect at the next menu of every window after Apply, and follows Undo/Redo and **Restore default** of the editor.

### Changed

- **Edit in text editor appears only on text files by default.** With **Show only on compatible files** on (the default, also for existing menu configurations) the entry is shown only when every selected file is text: a MIME type that is or inherits from `text/plain` (source code, scripts, JSON, XML, SVG, YAML, logs...) or an empty file. Images, audio, video, PDFs, office documents, archives and programs no longer offer it; folders in the selection do not count. To get the old behavior back (the entry on every file, as Windows shows Edit in Notepad), untick **Show only on compatible files** on that row of the context-menu editor and Apply. Same rule in the classic menu and the Windows 11 style menu. The decision uses the type the app already knows: no file read and no `stat` when the menu opens.
- **ExplorerQt answers `org.freedesktop.FileManager1` while it is the default file manager** (`ShowItems`, `ShowFolders`, `ShowItemProperties`). It asks for the name only while the system says ExplorerQt is the default application for folders (the *Default file manager* button of Preferences asks right after *Set as default* and gives the name back after *Revert*), takes it only when nobody owns it or the current owner allows replacement, never queues for it and installs no activation file. `ShowItems` opens each parent folder in a tab of one window with the items selected; a missing item leaves its folder open with nothing selected; nothing is ever opened or run. The confirmation of *Set as default* now describes this instead of saying the service is not offered ([docs/fidelity/show-items.md](docs/fidelity/show-items.md)).
- **The package suggests `ffmpeg`** (`Suggests: ffmpeg`): its `ffprobe` fills the tags and the video bit rates of Properties > Details. It is only suggested because it pulls about 100 MB of codec libraries; apt does not install Suggests by default.
- **Tests and origin statistics:** 398 CTest entries (336 in a Release configuration), 2 more than 0.3.4; measured again for this release, 68.8 % of the original PCManFM-Qt lines are still present and 85.1 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).

### Fixed

- **"Show in folder" in other programs (the Downloads list of a web browser, for example) opened the file itself instead of its folder** when ExplorerQt was the default application for folders. On the Cinnamon desktop the request reaches the desktop process, which starts the default application for folders with the FILE as its argument, and ExplorerQt opened every file argument with the file's own application. A file given on the command line (a path or a `file://` URI) now opens its folder with the item selected and scrolled into view; it is never opened or run. Folders given on the command line open as before. Found in 0.3.4; the same code was in every earlier release.
- **Properties decoded the whole picture on the interface thread** to fill the Details tab of an image up to 20 MB (for its resolution and bit depth): +33 ms of interface-thread CPU for a 4K JPEG. The new Details tab reads only the headers, on a worker thread. Found in 0.3.4; the same code was in every earlier release.

### Known limitations

See [docs/RELEASE_NOTES_0.3.5.md](docs/RELEASE_NOTES_0.3.5.md#known-limitations).

## [0.3.4] - 2026-12-12

Patch release: Undo and Redo of file operations (Ctrl+Z / Ctrl+Y), Ctrl+Z / Ctrl+Y inside the rename editor, a refused name that is dismissed keeps the old name, and Open in Terminal starts the terminal in the folder. The [release notes](docs/RELEASE_NOTES_0.3.4.md) list what is known not to work.

### Added

- **Undo and Redo of file operations (Ctrl+Z / Ctrl+Y).** Rename (a multi-rename is one step), move, copy, New items (folder, text file, bitmap, template, compressed folder, also through Send to > Compressed (zipped) folder and Compress to ZIP file) and moving to the Recycle Bin can be undone and redone, from the keyboard or from the **Undo** / **Redo** rows of the modern and classic background context menus, which name the operation (for example **Undo Rename**, Ctrl+Z), and the **Undo** / **Redo** rows at the top of the command bar's "···" menu.
  - Undoing a copy or a new item moves it to the Recycle Bin, never a permanent deletion; undoing a move to the Recycle Bin restores the item from it. Nothing is overwritten: if an item changed or its old place is taken, the app shows a message (**Item Not Found**, or **Cannot undo** when the name is taken) and drops that entry only.
  - **A difference from Windows, asked by the owner:** an entry is undone or redone only while the active tab shows one of the folders it involved (the item's folder; for a move or copy, the source or the destination folder). Elsewhere Ctrl+Z and Ctrl+Y do nothing and the menu rows are absent; Windows undoes from any folder.
  - One history for all windows, kept in memory only (never written to disk), at most 50 entries. Permanent deletion and operations on remote folders are not recorded. Text fields (address bar, search box, rename editor) keep their own Ctrl+Z.
  - Measured (Debug build, one CPU core): recording a rename costs 0.004 ms of CPU per item; copying 1000 files costs the same CPU with and without the recording (the difference is smaller than the spread between runs); the background context menu takes 1.81-1.85 ms of interface-thread CPU from the right click to its display with an empty history and 1.93-2.20 ms with the undo row.
- **Ctrl+Z / Ctrl+Y in the rename editor.** In every view mode Ctrl+Z undoes the last change of the text and Ctrl+Y or Ctrl+Shift+Z redo it: a run of typed characters, a run of erased characters and a paste are one step each, a refused character is no step, and undoing past the start stays on the name the editor opened with. While the editor has the focus these shortcuts do not reach the window, so they never undo a file operation.

### Changed

- **A refused name that is dismissed keeps the old name** (a difference from Windows, asked by the owner). When a typed name is refused through a box (the name is taken, including a declined `name (2)` suggestion; a declined folder merge; a declined extension change; a name that is too long; a file in use) and the box is answered with No, Cancel or OK, Esc, its close button or by minimizing the window, the edit now ends and the item keeps its previous name; nothing is renamed. Before, the editor stayed open, as in Windows. The **Rename** (extension) and **Rename File** boxes now close with Esc and their close button (as No), and minimizing the window while a name is being edited cancels the edit. A new folder whose name is refused this way keeps its default name.
- **Executable scripts and programs marked `Terminal=true` run in the user's terminal.** Opening a script with the exec bit and a `#!` line (`.sh`, `.py`...) runs it in the terminal used by Open in Terminal, in the script's folder, instead of in the background, and so do both **Execute** and **Execute in Terminal** of libfm's box for such a script, and desktop entries with `Terminal=true`. Programs (ELF, AppImage) still run directly as before, and a file without the exec bit or without `#!` is opened with its application, never run.
- **libfm-qt patch 0012:** a default terminal that is not in libfm-qt's list of terminals runs itself with `-e` instead of a hard-coded `xterm -e`, and `x-terminal-emulator` and `win11terminal` are added to the list. The libfm-qt overlay now has 12 patches ([patches/libfm-qt/README.md](patches/libfm-qt/README.md)).
- **Tests and origin statistics:** 396 CTest entries (335 in a Release configuration), 1 more than 0.3.3; measured again for this release, 68.9 % of the original PCManFM-Qt lines are still present and 84.7 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).

### Fixed

- **Open in Terminal opened the home folder with terminals that ignore the folder they are started in**, such as win11terminal, which Debian, Ubuntu and Mint can use as `x-terminal-emulator`. The app now follows `x-terminal-emulator` to the real program and passes that terminal's own folder option (win11terminal `-d`, gnome-terminal and xfce4-terminal `--working-directory=`, konsole `--workdir` and others; see [docs/fidelity/open-in-terminal.md](docs/fidelity/open-in-terminal.md)), without a shell, so folder names with spaces, accents, quotes or `$` arrive unchanged. A configured terminal command that already chooses a folder is left as it is. Found in 0.3.3; every earlier release started the terminal the same way (libfm-qt's launcher, which gives the folder only as the working directory).
- **Open with a program marked `Terminal=true` (htop, vim, nano...) failed when the terminal was not in libfm-qt's list**, also when that program is the default application of a file type: libfm-qt ran `xterm`, missing on most desktops, for any terminal it did not know, and the app gave it the configured terminal even when it was not installed. The app now gives libfm-qt the terminal that is really there and patch 0012 runs it. Found in 0.3.3; the same code was in every earlier release.
- **Tools > Open in Terminal (F4) on a place without a local folder** (Recycle Bin, This PC, Network) started the terminal in the application's own working directory, usually the home folder. It is now disabled there. Found in 0.3.3; the same code was in every earlier release.

### Known limitations

See [docs/RELEASE_NOTES_0.3.4.md](docs/RELEASE_NOTES_0.3.4.md#known-limitations).

## [0.3.3] - 2026-12-10

Patch release: the search box searches sub-folders and the text of documents, a slow click renames, the rename editor of the icon views shows the whole name, and the Open/Save dialog asked by another program is listed under that program on the taskbar. The [release notes](docs/RELEASE_NOTES_0.3.3.md) list what is known not to work.

### Added

- **Recursive search from the search box.** In a local folder the box of the address row now searches the folder and every sub-folder, by name and by the text inside documents: plain text and source files, PDF through `pdftotext` (when `poppler-utils` is installed), DOCX/XLSX/PPTX, ODT/ODS/ODP, EPUB and RTF. Case and accents are ignored, and several words must all be found.
  - Results appear while the search runs, ranked by relevance: exact name first, then folders, then file names, then text matches, nearer folders first inside each group. A **Folder** column shows where each result is; a click on a column sorts by it. **No items match your search.** when nothing is found; the status bar shows `Searching… N items` while it runs.
  - Esc, a new key, an empty box or another folder cancels the search at once. On This PC, Home, the Recycle Bin and network locations the box still filters the shown items by name. Remote and FUSE folders (SMB, NFS, sshfs, rclone...) are searched by name only: the text of a remote file is never read. Symbolic links are not followed and other file systems are not entered.
  - **Open file location** in the context menu of a result: the same window goes to the item's folder and selects it.
  - When a search meets PDFs and `pdftotext` is not installed, the status bar says at the end `Content of PDFs not searched: install poppler-utils`.
  - The search runs on two threads at low priority (names at nice 10; document text at nice 19 in the idle I/O class, one document and at most one extractor program at a time). With no search running there is no search thread and no timer.
- **Faster repeated searches, without an index.** The Search tab of Folder Options gets a **Faster searches** group:
  - **Keep the text of documents for faster searches** (on by default, with a size limit, 256 MB by default, and a **Clear** button): the text already read from PDF, Office, OpenDocument, EPUB and RTF documents is kept in `~/.cache/explorerqt/search`, and a document is read again only when it changed. Unticking the option and applying deletes that cache.
  - **Update searched folders in the background when the computer is idle** (off by default): after 5 minutes without keyboard or mouse input, the recently searched folders are checked again and their new or changed documents are read into the cache; the first key or mouse move stops it.
  - A second search of the same folder in a session starts from the folder listing of the first one (kept in memory, not on disk) and reads again only the sub-folders that changed.
  - Measured (Debug build, everything on one CPU core, warm disk cache, 100 000 files in 5 000 folders with 2 000 text files, 200 PDFs and 200 DOCX): a search by name only took 282 ms of CPU time; the first search with document text took 3.58 s (623 ms of CPU in the application and 2.7 s in `pdftotext`); the same search again, with the kept text and the folder listing, took 322 ms. In the window, 97 600 results took 5.0 s to appear, with 1.01 s of CPU time on the interface thread, and a 16 ms timer of that thread never had more than 43 ms between two ticks.
- **Slow click to rename.** A single click on the name of the item that is already the only selected one opens the rename editor once the double-click time has passed. A double click still opens the item; a click on the icon, a click on one of several selected items or the click that activates the window does not rename. The option to open items with a single click turns it off.

### Changed

- **The Open/Save dialog that another program asks for is listed under that program on the taskbar** (X11), as a window of its own inside the program's group, instead of as a separate ExplorerQt window. With the desktop portal's `x11:` parent window, which the portal backend now passes, or `explorerqt --file-dialog --parent-xid N`, the dialog stays over the caller's window and carries the caller's `WM_CLASS`, application id and icon; its process id stays ExplorerQt's own. Without a parent window (Wayland, or none given) nothing changes.
- **The rename editor of the icon views (Extra large, Large and Medium icons) shows the whole name.** As in Windows 11 it is as wide as the item's highlight, keeps the label's line positions and is exactly as tall as the lines of the name: one line for a short name such as the `New folder` just created (it used to fill the whole label area of the item); a long name grows downwards over the items below without moving the grid, and the box follows the text while you type. It stops at the bottom of the visible list, where the rest scrolls inside the box. Before, the editor kept the size of the item and cut the end of a long name.
- **Details view:** rows give their item flags without a lookup in the folder model and say that they have no children, so the full relayout that Qt does after rows are added costs less (search results and big folders).
- **The package recommends `poppler-utils`** (`pdftotext`, used by the search to read the text of PDFs); without it PDFs are found by name only.
- **Tests and origin statistics:** 395 CTest entries (334 in a Release configuration), 9 more than 0.3.2; measured again for this release, 68.9 % of the original PCManFM-Qt lines are still present and 84.5 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).

### Fixed

- **Submenus of the classic context menu appeared first as a one-row strip.** A submenu opened by hovering its row (Sort by, New, View, Send to) was moved to its place with the size of its first, empty layout before it got its real size. Found in 0.3.2; introduced in 0.3.1, when the context menus stopped fading (the fade of 0.3.0 hid that frame).
- **Icon views (Extra large, Large and Medium icons): the empty space under a short name is background.** A rubber band drawn only there no longer selects the items above it, and a click there, even with a slight hand movement, no longer selects them. The item is now exactly its highlight (icon and name) for hover, clicks, double clicks, drags, the item tip, the context menu and drops, so a click on the highlight beside the icon selects the item. Found in 0.3.2; the rubber band selected by grid cell in every earlier release.

### Known limitations

See [docs/RELEASE_NOTES_0.3.3.md](docs/RELEASE_NOTES_0.3.3.md#known-limitations).

## [0.3.2] - 2026-12-10

Patch release: the tip of a folder shows its size, counted in the background, and Send to > Compressed folder works without an archiver program. The [release notes](docs/RELEASE_NOTES_0.3.2.md) list what is known not to work.

### Added

- **Folder size in the item tip.** Resting the pointer on a folder now always shows a `Size:` line in its tip (under `Date created`). It reads `Size: calculating…`, then a growing partial sum such as `Size: 1.20 MB (calculating…)`, and ends with the total; the tip is updated in place, at most four times a second. Before, the line appeared only when the whole folder could be added up within 70 ms.
  - The count runs on one background thread at the lowest priority (nice 19, idle I/O class) and stops when the pointer leaves the item. It adds the apparent size of the files (the size the Windows "Size" line shows), counts a hard-linked file once, does not follow symbolic links and does not enter other file systems.
  - No size line, nothing counted: network and FUSE mounts (SMB/CIFS, NFS, sshfs, rclone, gvfs...; local NTFS/exFAT disks mounted through `fuseblk` are counted), pseudo file systems, the Recycle Bin, Network and the other virtual places.
  - The last 256 totals are kept in memory: a folder hovered again shows its total at once. That total is trusted for 60 s when the folder itself did not change; otherwise it is shown with "(calculating…)" while the folder is counted again.
  - Measured (Debug build, warm disk cache, this project's test suite): about 130-195 ms of CPU time per 100 000 files on the background thread; the count stops 28 µs-1.2 ms after it is cancelled; during a count of 200 000 files a 16 ms timer of the interface thread never had more than 20.2 ms between two ticks.

### Changed

- **Tests and origin statistics:** 386 CTest entries (326 in a Release configuration), 3 more than 0.3.1; measured again for this release, 68.9 % of the original PCManFM-Qt lines are still present and 84.0 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).

### Fixed

- **Send to > Compressed folder did nothing without an archiver program.** It called the archiver chosen in Preferences (`file-roller` by default), which the package does not depend on (it recommends `zip`); without it the row did nothing and showed no message. Found in 0.3.1 on a clean Ubuntu 24.04; the same code is in 0.3.0 and 0.2.5, which were not run; earlier versions not checked. Send to > Compressed folder (classic and Windows 11 style context menus, navigation pane), Compress to… > ZIP file and the command bar's Compress to ZIP file now share one implementation that makes the archive with the system `zip` tool (no shell, no archiver), as `<first item>.zip` beside the items, then selects it and opens its name editor. A taken name gives `<name> (2).zip`, `<name> (3).zip`...: nothing is replaced, and the command bar no longer refuses with an error. When `zip` is missing, a message asks the user to install the `zip` package and nothing is created.
- **The archiver chosen in Preferences is used only by Compress to… > More options…** and by libfm's own Compress entry for items that are not local; both appear only when that archiver is installed, and a message says so if it is gone when the entry is clicked.

### Known limitations

See [docs/RELEASE_NOTES_0.3.2.md](docs/RELEASE_NOTES_0.3.2.md#known-limitations).

## [0.3.1] - 2026-12-09

Patch release: context menus open at once, and the classic context menu no longer reads every mount at each right click. The [release notes](docs/RELEASE_NOTES_0.3.1.md) list what is known not to work.

### Changed

- **Tests and origin statistics:** 383 CTest entries (324 in a Release configuration), as in 0.3.0; measured again for this release, 68.9 % of the original PCManFM-Qt lines are still present and 83.8 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).
- **Context menus open at once, without a fade (a deliberate difference from Windows).** The right-click menus (files, folders, folder background, navigation pane, This PC, tabs, the menu shown after a drag and drop; Windows 11 style and classic) and every submenu opened from them (New, Open with, Send to, View, Sort by, Group by, the Send to menu of the Share row) no longer fade in. Windows fades them in over about 155 ms; ExplorerQt skips that fade for speed on old hardware. Measured on one core (Debug build, private X server with a stand-in compositor, median of 5 runs): from the right click to a fully visible menu 136-137 ms -> 7-10 ms, CPU time per right click 24-26 -> 22-24 ms. The fade only ran with a compositor; without one, 0.3.0 already showed the menu at once. The menus opened by a button (command-bar drop-downs, the "..." menu, the corner menu, the menus of the Open / Save dialog) and their submenus, the address bar's flyout of hidden folders and tool tips keep their fades.
- **Window backdrop:** a repaint under the file list (a hovered item, a menu closing over it) no longer rebuilds the rounded outline of the window each time; the pixels are the same.

### Fixed

- **Classic context menu: "Send to" no longer reads every mount at each right click.** Its rows come from a `statfs()` of every mounted file system, network shares (CIFS, NFS) included, on the interface thread, and the classic menu made them at every right click on a file or folder. They are now made when the Send to row is highlighted or its submenu opens, as the Windows 11 style menu already did; the entry appears under the same conditions as before. Found in 0.3.0; the same code was already in 0.2.5.

### Known limitations

See [docs/RELEASE_NOTES_0.3.1.md](docs/RELEASE_NOTES_0.3.1.md#known-limitations).

## [0.3.0] - 2026-12-09

Feature release: the Windows 11 "New" submenu, fades of menus and tool tips with the durations measured on Windows 11, a new application icon, and fixes of the icon-view selection plate, the file types of the Open / Save dialog and the custom context-menu commands. The [release notes](docs/RELEASE_NOTES_0.3.0.md) list what is known not to work.

### Added

- **The Windows 11 "New" submenu.** Folder and Shortcut, a separator, then Bitmap image, Text Document and Compressed (zipped) Folder, each with its icon; the user's templates (the `XDG_TEMPLATES_DIR` folder) follow after another separator when there are any. One builder makes it for the modern and the classic background menu, the classic menu of a selected folder (which creates inside that folder) and the New button of the command bar. Each row creates the item at once and opens the name editor. Creation is exclusive: an existing name (a symbolic link too, dangling or not) is never followed nor overwritten, and a taken name gets " (2)", " (3)". In a folder the user cannot write to, the rows are disabled. Default names: `New folder`, `New Bitmap image.bmp`, `New Text Document.txt` (empty), `New Compressed (zipped) Folder.zip`, and `New <template name>` for a template.
  - **Bitmap image** is a valid 1 x 1 white BMP (24 bits, 58 bytes), not an empty file: Windows writes 0 bytes, but image viewers on Linux and Qt's own reader refuse an empty `.bmp`.
  - **Compressed (zipped) Folder** is an empty ZIP archive: only the 22-byte end-of-central-directory record, as Windows writes it (Python's `zipfile` and `unzip -l` open it).
  - **Shortcut** opens a one-page **Create Shortcut** dialog (Windows has a two-page wizard): the location of the item, with **Browse...**, and the name of the shortcut. It makes the same kind of shortcut as **Create shortcut** of the classic menu: a symbolic link to the absolute target (`~/` and a path relative to the folder are resolved, `file://` is accepted). A target that does not exist is refused with a warning and nothing is created. An internet address (`https://`, `sftp://`, any `scheme:`) is refused too: nothing is fetched, launched or written for it.
- **Fades of menus and tool tips, as measured on Windows 11.** Context menus (155 ms), submenus (225 ms), the command-bar drop-downs (216 ms), the address bar's flyout of hidden folders (216 ms) and tool tips (188 ms) fade in; the durations are the medians of a frame-by-frame capture of a Windows 11 virtual machine. Only the window opacity changes (the compositor blends it; the menu is not repainted at each frame). The command-bar drop-downs also fade out (204 ms) through an input-transparent picture of the menu, so the chosen command runs at once and the next click goes to the window below; the other popups close at once, as on Windows. Submenus open after 400 ms of hover (the Windows `MenuShowDelay`).
  - Nothing animates without a compositor, outside X11, or when the desktop's `enable-animations` setting (`org.cinnamon.desktop.interface` or `org.gnome.desktop.interface`, when the schema exists) is off; a change of that setting is followed without restarting. `EXPLORER_ANIMATIONS=0` turns the fades off and `EXPLORER_ANIMATIONS=1` forces them on.
  - Windows and dialogs are left to the window manager (the app animates no top-level window).
  - Cost, measured in CPU time on one core (Debug build, private X server): 100 context menus took 202-231 ms with the fades off and 288-293 ms with them on, about 0.6-0.9 ms more per menu. No timer and no animation object is alive while nothing is shown.

### Changed

- **Tests and origin statistics:** 383 CTest entries (324 in a Release configuration); measured again for this release, 68.9 % of the original PCManFM-Qt lines are still present and 83.8 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).
- **New application icon:** a yellow folder whose blue handle, with two eyes and a beak, forms a penguin's face, in the menu entry, launcher, taskbar, window, About page, the file dialog (`explorerqt --file-dialog` and the portal) and at the top of the README. The packages install the owner's file byte for byte, including its C2PA content credentials (they record that the file was produced with Claude, by Anthropic, at the owner's request). QtSvg 6.8 does not draw clip paths, so the program compiles in a copy whose clip is flattened into plain shapes (`tools/icons/derive_app_icon_qt.py`, checked by the `app-icon-derived` test); librsvg draws both files alike. `install-user.sh` recognises the new icon by its sha256 on reinstall and `--uninstall`, as well as the two earlier icons.
- **The New menu of libfm-qt is no longer shown;** its "Blank File" row is replaced by Text Document.
- **The file-transfer window no longer fades in by itself:** windows are animated by the window manager only.
- **Translations:** 83 more messages in 49 languages: the 22 texts of the New submenu and the Create Shortcut dialog, and 61 older texts that no translation batch had covered and that showed in English until now (command-bar buttons such as Collection, Rotate left, Rotate right, Eject, Optimize, Format, Set as background, Extract all and Restore, with their tooltips; the messages of picture rotation and of the desktop background; the texts of the portal profile; the tooltip of the Up button). Machine-generated; see the release notes for the languages with low confidence. Mapudungun, Luganda, Interlingue and Kabyle keep these texts in English.

### Fixed

- **Icon views (Extra large, Large and Medium icons): the selection, hover and focus plate covers the whole label.** The plate was sized with a different line wrap from the one libfm-qt uses to draw the label, so a name that wraps at its spaces onto three lines ran below the plate, and in Medium icons a long word could stick out of the 74 px plate at its sides. The plate now lays the label out exactly as it is drawn; in Medium icons it is wider than 74 px only when a word of the name does not fit. The size of each laid-out label is kept in a cache of at most 2,048 labels, so painting the plates costs less than before the fix (CPU time on one core, Debug build, repeated labels: a repaint with every plate visible 1.7 -> 0.8 ms, following the pointer over 7,700 positions 14 -> 1.5 ms; a label seen for the first time costs one layout). Found in 0.2.5; not checked in earlier versions.
- **Open / Save dialog: file types of GTK applications and browsers.** A filter sent as a case-insensitive pattern (through the portal or `--file-dialog`) was shown as `*.svg (*.[sS][vV][gG])`; the type box now shows `*.svg`, a named filter shows `<name> (*.svg)`, and details that only repeat the name are not shown twice. Only the shown text changed: the filter returned to the application and the case-insensitive matching are the same. Found in 0.2.5.
- **Custom context-menu commands** (found by a new test battery that runs real processes and compares their arguments, working folder and environment byte for byte):
  - A command started from a folder that is not local (the Recycle Bin, `sftp://` locations, This PC) ran in the folder the application itself had been started from; it now runs in the home folder.
  - A command started in a folder whose name is not valid UTF-8 reported that the working folder does not exist; it now says "The folder name is not valid UTF-8 and cannot be passed to the command safely."
  - A command started without "Wait for it to finish and show failures" could read the file manager's own standard input; it now gets `/dev/null`, like a waited command.
  - In the context-menu editor, editing any field of an imported command dropped a trailing empty argument and trimmed a working folder whose name ends with a space; only the fields that were changed are read back now.
  These defects were in the 0.2.5 code; earlier versions were not checked.
- **New from a template gave the extension twice:** a template `Note.txt` made `New Note.txt.txt`; it now makes `New Note.txt`. Found in 0.2.5.

### Known limitations

See [docs/RELEASE_NOTES_0.3.0.md](docs/RELEASE_NOTES_0.3.0.md#known-limitations).

## [0.2.5] - 2026-12-08

Release with a new option for the thumbnail cache, a change in what typing a letter does in a folder, and a fix of the address bar. The [release notes](docs/RELEASE_NOTES_0.2.5.md) list what is known not to work.

### Added

- **Option "Keep a cache of thumbnails"** (Folder Options > View > advanced settings; setting `CacheEnabled` in the `[Thumbnail]` section of `settings.conf`). It is ticked by default, which is how the application always worked. The cache is the standard one of the system, `~/.cache/thumbnails`, which other programs use too. The option applies to the main window and to the Open / Save dialog (including `explorerqt --file-dialog`); a dialog that is already open keeps the value it started with. With the box unticked nothing is read from or written to the cache, and thumbnails still appear, but they are made again at every visit to a folder, so they take longer to appear in a folder with many pictures, PDFs or videos (slower on purpose: that is what turning the cache off means). Unticking the box and pressing Apply or OK asks first (the box starts on "Cancel", and Cancel changes nothing), then deletes the cache: only regular files named `<32 hex digits>.png` in `normal`, `large`, `x-large` and `xx-large`, and the failure markers of ExplorerQt described below. **Thumbnails that other programs made in those folders are deleted as well**, and they will have to make them again. Other `fail/` folders, other file names, sub-folders and links are not touched, and links are not followed. The deletion runs on a low-priority thread after the setting is saved. Ticking the box again lets the cache fill again; "Restore Defaults" of the View tab ticks it (and deletes nothing).
- **Failed thumbnails are remembered.** When a file was read but no decoder or thumbnailer could make a picture of it (a damaged PDF, a video the system thumbnailer cannot open), ExplorerQt writes the freedesktop failure marker `thumbnails/fail/explorerqt/<md5 of the URI>.png` (a 1x1 PNG with `Thumb::URI` and `Thumb::MTime`) and does not run the thumbnailer again for that file until its modification time changes. Nothing is marked for a file over the size limit, an unreadable file, a cancelled request or a type that has no thumbnailer installed, and the `fail/` folders of other programs are never read. With the cache option off no marker is read or written; unticking the option deletes the markers too, so the application tries those files again. This needs libfm-qt patch 0011: the libfm-qt overlay now has 11 patches (`patches/libfm-qt/README.md`).

### Changed

- **Tests and origin statistics:** 377 CTest entries (319 in a Release configuration); measured again for this release, 68.9 % of the original PCManFM-Qt lines are still present and 83.5 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).
- **Typing a letter in a folder** no longer opens the filter bar. It selects the first item whose name starts with that letter; the same letter again goes to the next item that starts with it (back to the first after the last); different letters typed within 1 s of each other form a prefix, and after 1 s without typing the search starts over. Case and accents are ignored. The filter is still there: the "Show/Focus Filter Bar" menu item, the search box of the toolbar (Ctrl+E) and the "Permanent filter bar" menu item (Ctrl+B). Backspace still goes up one folder. The Open / Save dialog was not changed.

### Fixed

- **Address bar after going back.** After entering a sub-folder and coming back (Back button, Alt+Left, Forward, Up, a typed path, the navigation pane), the list and the tab showed the folder you came back to but the address bar still ended at the sub-folder you had left. Now the bar shows the current folder after all of these, in the main window and in the Open / Save dialog. Clicking an earlier crumb of the bar still keeps the crumbs ahead of it, as Windows does. Found in 0.2.4; not checked in earlier versions.

### Known limitations

See [docs/RELEASE_NOTES_0.2.5.md](docs/RELEASE_NOTES_0.2.5.md#known-limitations).

## [0.2.4] - 2026-12-07

Small release: three rows of Folder Options moved to another tab, and the `.deb` now recommends the `zip` package that Compress to > ZIP file needs. Nothing else changed; the [release notes](docs/RELEASE_NOTES_0.2.4.md) list what is known not to work.

### Changed

- **Tests and origin statistics:** 374 CTest entries (317 in a Release configuration); measured again for this release, 69.1 % of the original PCManFM-Qt lines are still present and 83.3 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).
- **Folder Options:** the status bar checkbox ("Show item count and free space in the status bar"), the icon theme row and the classic context menu row (with "Customize…") moved from the "General" tab to the "View" tab. Same controls, same behaviour; "Restore Defaults" of the View tab now resets them.
- **The `.deb` recommends the `zip` package.** Compress to > ZIP file runs the external `zip` program, and a machine without it showed "The zip program was not found." and created nothing. `zip` is now in `Recommends` of the package: `sudo apt install ./explorerqt_0.2.4_amd64.deb` installs it too (unless recommended packages are turned off in apt), and `dpkg -i` does not. It is a recommended package, not a dependency: without `zip` everything else works and only that one row shows the message above. The message itself did not change.

### Known limitations

See [docs/RELEASE_NOTES_0.2.4.md](docs/RELEASE_NOTES_0.2.4.md#known-limitations).

## [0.2.3] - 2026-12-06

Feature release: the Windows 11 style context menu now has the Windows 11 list of rows, not only the icon row, and the Open / Save dialog shows thumbnails. It also fixes rows of the context menus that did nothing and makes `--version` and `--help` work on a machine without a display. The [release notes](docs/RELEASE_NOTES_0.2.3.md) list what is known not to work.

### Added

- **The list of the Windows 11 style context menu is a copy of the Windows 11 list** when "Use classic context menus" is off ([context-menu-modern-list.md](docs/fidelity/context-menu-modern-list.md)). Until 0.2.2 only the icon row followed Windows; the list below it was the classic list. Now it has the rows of the reference for each target: Open, Open with, Open in new tab / window, Send to, Extract All, Pin to Quick access, Compress to > ZIP file / More options, Copy as path, Properties, the default text editor and Open in Terminal for files and folders; View, Sort by, New, Properties and Open in Terminal on the folder background; Set as desktop background and Rotate for pictures where the operation exists. Each row has its 16 px icon, the shortcut at the right (12 px, its own colour), the submenu chevron, and the order, separators and heights measured on the reference; the menu is as wide as its widest label and shortcut, as Windows lays it out (in Arabic and Hebrew the shortcut keeps its air at the left edge). Windows entries that have no working equivalent on Linux (Send to My Phone, AI actions, Favorites, Copilot, Pin to Start, BitLocker, Format...) are left out instead of being drawn dead; the table of what was kept, mapped or left out, with the reason, is in the document.
- **Show more options**, the last row (also Shift+F10 while the menu is open), opens the classic menu of the same target at the point of the click, so everything the short list does not name (Cut, Copy, Paste, Delete, Rename, Create shortcut, Refresh...) is one click away. The classic layout itself is unchanged.
- **The menu shows the keys the application really has** (Enter, Ctrl+Shift+C = Copy full path, Alt+Enter = Properties) and only where they work: with several items selected, Copy as path copies every path, quoted, and shows no key (the key copies one path). Alt+Enter with nothing selected now opens the properties of the current folder; it did nothing before, and the folder background's Properties row shows that key.
- **The file dialog shows thumbnails in every view mode** (extra large, large, medium, small icons, List, Details). It is the dialog that other programs open through the portal and the one `explorerqt --file-dialog` opens; until 0.2.2 it showed only the icon of the file type. The picture has the size of the icon of the mode and replaces the type icon when it is ready. Only the rows on the screen and one screen around them are read, a row that scrolls out has its request withdrawn, one worker (two on a machine with two or more cores) reads them at low priority, and at most 16 MiB (1,024 pictures) are kept. The dialog follows the "show thumbnails" option, the size limits and "local files only" of the profile; with the option off it reads nothing from the thumbnail cache. Opening a folder of 50,000 files costs the same CPU time as before ([file-dialog-parts.md](docs/fidelity/file-dialog-parts.md#11-thumbnails)). Video and PDF thumbnails come from the external thumbnailers of the system, as in the main window; libfm waits for such a program without a limit, so the dialog gives up on a job after 15 seconds, remembers the file as failed, stops asking that type, and gives the pool one more thread for each abandoned worker (at most four, then no more external thumbnailers in that dialog); pictures keep coming. Tested with a real fake thumbnailer that sleeps.

### Changed

- **Tests and origin statistics:** 374 CTest entries (317 in a Release configuration); measured again for this release, 69.1 % of the original PCManFM-Qt lines are still present and 83.4 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).
- **Cost of the new menu list.** The menu is built when the right-click happens, so its cost was measured (CPU time of one menu on one core, Debug build, [section 8 of the document](docs/fidelity/context-menu-modern-list.md#8-popup-cost)): the new list costs 1.05 to 1.35 times what the 0.2.2 menu (icon row + the classic list) cost to build, 1.8 ms against 1.5 ms for a file, 2.3 against 2.2 ms for a picture, 1.8 against 1.5 ms for a folder, and 1.11 to 1.18 times to show and close. To keep it there, Send to, Compress to and View list their rows when the submenu opens, and the default text editor, the wallpaper capability (kept for 20 seconds) and the icons are looked up once instead of at every right click. One consequence: a machine whose only Send to destination is a mounted volume (no Desktop, no Documents, no bookmark, no archiver) no longer gets the Send to row in the modern list.
- **The new menu texts are translated in 51 languages** (Show more options, ZIP file, More options..., Compress to...); Luganda and Mapudungun show English.

### Fixed

- **Rows of the context menus that did nothing.** Qt's `QMenu::removeAction()` cuts the connection libfm had given a row, and the menu code takes every row out and puts it back when it arranges the list. Checked by clicking each row in the installed 0.2.2 (nothing happened): with "Use classic context menus" on, Open, Cut, Copy and Paste (on a folder and on the folder background), Select all and Show hidden files did nothing; with a customised menu order (the menu editor), Copy as path, the default text editor and Create shortcut did nothing in the classic menu and Open did nothing in the Windows 11 style menu. In 0.2.2 the Windows 11 style menu with the default order was not affected: Open, Properties, the Cut, Copy, Rename, Delete and Paste buttons, Select all and Show hidden files worked, and Delete, Rename and Properties worked in the classic menu. The rest of this fix was found before the release, while testing the new list: the new default list goes through the same code, so Open in it would have done nothing, and "Show more options" opens the classic menu. Restore, Extract all, Pin to Quick access and Refresh were fixed on the same grounds but were not checked in 0.2.2. Every row is now pressed with the mouse in a real window by a test.
- **`--version` and `--help` work without a display** (an SSH session, a container). They used to abort with a core dump because Qt's default X11 platform plugin could not start before the options were read; they now print and exit with status 0. With a display, or with `QT_QPA_PLATFORM` set, nothing changes. Starting the application itself still needs a display.

### Known limitations

See [docs/RELEASE_NOTES_0.2.3.md](docs/RELEASE_NOTES_0.2.3.md#known-limitations).

## [0.2.2] - 2026-12-05

Maintenance release: the Cut, Copy and Paste buttons in the icon row of the Windows 11 style context menu did nothing in 0.2.0 and 0.2.1 and work now; the icon row follows the menu measured on the Windows 11 reference machine; and a second running ExplorerQt picks up a change of "Use classic context menus" made in another. The [release notes](docs/RELEASE_NOTES_0.2.2.md) list what is known not to work.

### Added

- **The icon row of the Windows 11 style context menu has the buttons the reference has for what you right-click** ([context-menu-modern-reference.md](docs/fidelity/context-menu-modern-reference.md)): **Share** for files (it opens the same Send to menu as the classic layout and is offered only when that menu has a destination), **Paste** for a folder while the clipboard holds files and for the folder background, Cut and Delete for an item in the Recycle Bin, and **Copy** for a drive in This Computer (the drive's folder goes to the clipboard). The classic menu is unchanged.

### Changed

- **The icon row has the geometry, colours and keyboard behaviour measured on the reference:** a 339 px menu, a 58 px row, 1 px dividers, a 56 x 48 hover plate, a 16 px glyph, the light and dark colours, separate hover, pressed and keyboard-focus looks, the Windows tips (`Cut (Ctrl+X)`), and keys that behave as measured (the Menu key focuses the first button, the arrows do not wrap, Tab closes the menu). The list rows of those menus have the measured 28 px pill. Differences that remain are listed in the [reference](docs/fidelity/context-menu-modern-reference.md#9-what-the-implementation-does-decisions-and-what-is-still-different) and the release notes.
- **The classic context menu choice follows the saved file across processes.** Unticking "Use classic context menus" in one running ExplorerQt now reaches another running instance of the same profile: its next context menu and its Folder Options read the saved choice (one `stat()` of the settings file per popup) instead of keeping the value loaded at start-up until a restart ([context-menu-reference.md](docs/fidelity/context-menu-reference.md)).
- **Tests and origin statistics:** 367 CTest entries (313 in a Release configuration); measured again for this release, 69.1 % of the original PCManFM-Qt lines are still present and 83.1 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).

### Fixed

- **The Cut, Copy and Paste buttons of the icon row did nothing in 0.2.0 and 0.2.1.** Qt disconnects an action from its menu when the action is removed from the menu's list, and that also removed libfm's own connection of the action; the buttons then triggered actions that nobody was listening to. They now put the files on the clipboard and paste them into the folder (Rename and Delete were not affected).
- A button whose label is longer than its cell (German, Russian, Spanish...) is no longer cut off at both ends: the cell grows to the width of the label. The measured cell widths are kept where the label fits.
- An action that does not apply (Cut, Rename and Delete in a read-only folder) is left out of the icon row instead of being shown greyed, as on the reference.
- A lifetime bug in the Send to menu: it walked the bookmarks list while nothing else owned the bookmarks, so with no other owner (for example no window open) it could read a list that was already freed. It now keeps the list alive for the loop. No crash of the installed application was reported; a test found it.

### Known limitations

See [docs/RELEASE_NOTES_0.2.2.md](docs/RELEASE_NOTES_0.2.2.md#known-limitations).

## [0.2.1] - 2026-12-05

Maintenance release: a settings bug that undid the "Use classic context menus" choice, the item tip that shows the whole name of a cut label, and a new application icon (a folder with a penguin). The [release notes](docs/RELEASE_NOTES_0.2.1.md) list what is known not to work.

### Added

- **A new application icon:** a folder with a penguin replaces the folder with a blue arrow in the menu, launcher, taskbar, window, About page and file dialog; the packages install the same SVG. The window and the About page now use the icon that ships inside the program, not the folder of the icon theme.

### Changed

- **The item tip starts with the complete file name when the label is cut with an ellipsis** (icon views and Details), wrapped to 399 px like the Windows File Explorer does; its other lines wrap at the same width. The label itself does not grow on selection or hover: the reference does not either ([icon-label-expand.md](docs/fidelity/icon-label-expand.md)).
- **Tests and origin statistics:** 364 CTest entries (310 in a Release configuration); measured again for this release, 69.1 % of the original PCManFM-Qt lines are still present and 83.0 % of today's application code is new ([ORIGIN.md](docs/ORIGIN.md)).

### Fixed

- A second running instance of a profile no longer puts its old settings back when it saves, which undid choices such as unticking "Use classic context menus"; a save now writes only the keys the saving process changed ([context-menu-reference.md](docs/fidelity/context-menu-reference.md)).
- The Open / Save dialog that other programs get (`explorerqt --file-dialog`, and through it the file chooser portal) showed the window manager's generic picture on the window and a plain yellow folder in its title; it now carries the application icon (the folder with a penguin) on both, unless the caller sets an icon of its own.
- The descriptions of `--daemon-mode` and `--quit` in `explorerqt --help` named PCManFM-Qt; they now name ExplorerQt, in every language that translates them (only the program name changed in the translations).

### Known limitations

See [docs/RELEASE_NOTES_0.2.1.md](docs/RELEASE_NOTES_0.2.1.md#known-limitations).

## [0.2.0] - 2026-12-04

Second release. The headline is a Windows 11 style Open / Save dialog that other programs can use; the release also adds automatic folder updates, a six-column Recycle Bin, file icons that follow the default application, an opt-in default file manager button, a measured speed-up of the Details view in big folders, four more libfm-qt patches and a long list of fixes. The numbers below come from the documents linked next to them; the [release notes](docs/RELEASE_NOTES_0.2.0.md) list what is known not to work.

### Added

- **Open / Save / Select folder dialog in the Windows 11 style** (`ExplorerFileDialog`, a `QFileDialog`-compatible class). Navigation bar with breadcrumbs and an address box, search box, resizable navigation pane, details list, "File name" / "Type" footer with the Open/Save and Cancel buttons, an overwrite confirmation whose default answer is No, light and dark themes, and layouts checked with larger text, 1.5x/2x screen scaling and long translations. It opens at 981x690 and remembers its size, pane and column widths per caller. ExplorerQt uses it for its own file pickers. It does not browse remote locations (sftp/smb) or keep a recent list. Design and measurements: [file-dialog-design.md](docs/fidelity/file-dialog-design.md), [file-dialog-compare.md](docs/fidelity/file-dialog-compare.md).
- **`explorerqt --file-dialog open|open-multiple|save|folder [options]`**: shows the dialog on its own, without opening a file manager window, for scripts and other programs (`--title`, `--dir`, `--name`, `--filter`, `--default-suffix`, `--multiple`, `--print0`, `--json`, `--remember-key`, ...; `--help` lists them). Exit code 0 = chosen (paths on stdout), 1 = cancelled, 2 = usage error. Nothing is written to the profile. It follows the application's language (`EXPLORERQT_LANG`, else the language saved in Preferences, else the desktop's), icon theme and light/dark choice, reading them only.
- **Optional file chooser portal** (`explorerqt-portal`, off by default): lets Flatpak apps, GTK apps with `GTK_USE_PORTAL=1` and Qt apps using the portal theme show this dialog, with the profile of the user's ExplorerQt (icons, dark mode, language). It is opt-in and reversible: Preferences > Other apps (or `explorerqt-portal --enable`/`--disable`) edits only `~/.config/xdg-desktop-portal/portals.conf`. It needs two data files under `/usr/share` that the `.deb` installs (inert until you opt in); with a per-user prefix the same page has an *Install system files* button that asks for your password in the system's polkit window (a fixed script run by `pkexec`, nothing read from your home folder, never `sudo`). If the dialog cannot be shown, the request is handed to the GTK backend. See [docs/INSTALL.md](docs/INSTALL.md) and [file-dialog-portal.md](docs/fidelity/file-dialog-portal.md).
- **Folders update by themselves** when another program creates, deletes, renames, changes or links files, with no polling on local folders (libfm-qt's inotify monitor; the delay measured from the end of the other command to the screen is 2-16 ms in the test suite). Also live: the Home page (recent files, opened files, deleted Quick access folders), the free space of This PC, the arrow after the last breadcrumb, the Recycle Bin and bookmarks. Folders on FUSE/NFS/SMB, or on a system that refuses inotify, are looked at slowly (8 s, then 16 s, then 32 s) and only while visible. [live-updates.md](docs/fidelity/live-updates.md).
- **Recycle Bin with the six columns of the Windows one**: Name, Original Location, Date Deleted, Size, Item type and Date modified, with their own default widths and order, only in `trash:///`. The sidebar row shows the empty or full bin and follows it live. [trash-columns.md](docs/fidelity/trash-columns.md).
- **File icons and the Type column follow the default application** of each file type, as the Windows File Explorer does (measured on a Windows 11 reference): the icon is the one of the application that opens the type; the Type column reads "<type> (<application>)"; a video keeps its thumbnail, with the application icon as a stamp in the corner. Folders, shortcuts, programs and files without a default application keep the theme icon. Changes to `mimeapps.list` or to `.desktop` files show up in about half a second. [app-file-icons.md](docs/fidelity/app-file-icons.md).
- **Default file manager button** (Preferences > Other apps > *Default file manager*): sets ExplorerQt as the application for folders (`inode/directory`) in your `mimeapps.list`, and puts the previous state back, byte for byte when the file was not changed in between. Opt-in (nothing is written before you confirm; Cancel is the default answer), user level only (no root), and it refuses, with the reason, when it cannot do it safely. It does **not** implement `org.freedesktop.FileManager1`: "Show in folder" of other programs does not open ExplorerQt. [default-file-manager.md](docs/fidelity/default-file-manager.md).
- **Command bar that follows the folder and the selection**, by a rule tested against a matrix measured on the Windows 11 reference; an **Eject** button for removable drives; **Rotate left/right** (JPEG by its EXIF orientation, PNG/BMP by pixels, atomic write) and **Set as desktop background** (through the desktop's own tool; no shell, asynchronous, nothing copied) for pictures. [commandbar-by-folder.md](docs/fidelity/commandbar-by-folder.md), [image-actions.md](docs/fidelity/image-actions.md).
- **Language page of Preferences** written in the language in use; changing the language asks "restart now / later" (Esc = later).
- **The Sort menu marks the sorted column and direction** with the Windows-style dot (6x6 px).
- **Translations**: the catalogue grew from 1,312 messages per language in 0.1.0 to 1,571 (the dialog and the portal page, the default file manager box, the Recycle Bin columns, the reworded texts, the QA fixes), machine-translated into the shipped languages; **nobody has reviewed these translations**. 49 languages are complete, Interlingue, Kabyle and Luganda are partial, Mapudungun has none ([docs/i18n-translations.md](docs/i18n-translations.md)). English (`en`, `en_GB`) and Portuguese (Brazil) are written by hand.
- **Test suite**: 364 CTest entries (310 in a Release configuration, which does not compile the test hooks), against 241 in 0.1.0.

### Changed

- **Neutral interface texts.** 25 interface messages no longer call the user's system "Windows" or mention Microsoft products (OneDrive, Cortana, "Microsoft account"); the About description no longer cites Windows 11. The trademark notice, the credits and the name of the optional "Windows" icon theme stay. [brand-text.md](docs/fidelity/brand-text.md).
- **The application is called "ExplorerQt" in every language**: the desktop entry no longer carries a translated name.
- **Windows icon theme:** the system drive icon is now a Tux drawing supplied by the project owner, and the Windows logo file left the download list (41 to 40 files). [icon-themes.md](docs/fidelity/icon-themes.md).
- **libfm-qt patches: 6 to 10** (`patches/libfm-qt/`): 0007 hash-indexed event queues in `Fm::Folder`, 0008 same-filesystem copy in 8 MiB blocks, 0009 batch removal in `FolderModel`, 0010 no `access::can-trash` query per file in `FileInfoJob`.
- **Sort by Type** orders by the text the column shows.
- **Look**: *Home* sits 7 px lower in the navigation pane (user request); the address bar hover plates are 32x32 with radius 4; the first breadcrumb item is at the same x in every folder; *Eject* has 14 px more left padding.
- **The PCManFM-Qt desktop-manager mode**, which ExplorerQt never compiled, was removed together with 52 unused settings accessors, 14 never-called functions and 80 translation messages of the removed dialogs. The origin statistics were measured again: [docs/ORIGIN.md](docs/ORIGIN.md).
- **Start-up** no longer walks `/usr/share/zoneinfo` to read the time zone and opens only the translation of the language in use.

### Fixed

- **Copy progress stuck at 0 % inside one filesystem**, and Pause/Cancel acting only at the end of a file there: the copy now runs in 8 MiB blocks (libfm-qt patch 0008). Measured on a 256 MiB file: 25 progress samples between 10 % and 90 % (none before); Cancel at about 15 % stops in 8 ms and leaves nothing behind; throughput unchanged (2,766 and 2,819 MiB/s, Debug). [copy-progress-same-filesystem.md](docs/fidelity/copy-progress-same-filesystem.md).
- **An open folder deleted by another program closed the window and quit the application** when it was the only tab: each tab now goes to the nearest existing parent. [folder-removed.md](docs/fidelity/folder-removed.md).
- **A newly created or renamed item was selected once per column** outside the Details view.
- **AddressSanitizer + UBSan round: 6 findings fixed** (a heap use-after-free when a rename editor was freed inside its own box, an input shield leaked at every file dialog opening, two undefined-behaviour downcasts of widgets being destroyed, and two defects in tests). [asan-round.md](docs/fidelity/asan-round.md).
- **QA fixes**: Sort > Type; *Open in Terminal* falls back to another installed terminal emulator; menu mnemonic underlines appear only after a key press; GLib error texts and the Recycle Bin restore box speak the application's language; Arabic size combos read "48 x 48"; a German and a Japanese string; clicking outside the "Open with" chooser closes it. [debug6-qa2.md](docs/fidelity/debug6-qa2.md).
- **The empty area of the column header** to the right of the last column has the colour of the sections in the dark theme. [header-empty-area.md](docs/fidelity/header-empty-area.md).
- **The `···` menu** is placed before it is shown, so X receives one geometry (the cut-off menu seen on first opening was never reproduced; see the known limitations). [dropdown-first-open.md](docs/fidelity/dropdown-first-open.md).
- The application-icon watchers no longer sit on a directory that does not exist (GIO polled it every 4 s).

### Performance

All figures are from [docs/perf/release-0.2.0-bench.md](docs/perf/release-0.2.0-bench.md) (Release build, one core, CPU time, median of 5) unless another source is named.

- **Switching to the Details view in a folder of 50,000 files: 9.41 s to 0.05 s of CPU** (10,000 files: 1.78 s to 0.02 s). Opening, sorting and leaving such a folder were not changed.
- **A burst of 10,000 new files** created by another program: main-thread CPU 3,022 ms to 289 ms and the longest event-loop stall 4,132 ms to 149 ms (libfm-qt patches 0007, 0009 and 0010; Debug build, test suite; [live-updates.md](docs/fidelity/live-updates.md)). **Deleting 10,000 files**: 9.7 s to 0.09 s (patch 0009).
- The idle cost stays at 0.00 ms of CPU per second with the live updates and the application-icon watcher on.

### Known limitations

See [docs/RELEASE_NOTES_0.2.0.md](docs/RELEASE_NOTES_0.2.0.md#known-limitations).

## [0.1.0] - 2026-11-29

First release. Forked from PCManFM-Qt 2.4.1 (see [docs/ORIGIN.md](docs/ORIGIN.md) for how much of the code is original and how much is new).

### Added

- **Windows 11 Explorer interface** on Qt 6 Widgets: tabs with a title bar, address bar with breadcrumbs and a drop-down of sibling folders, search/filter box, command bar (New, cut, copy, paste, rename, share, delete, Sort, View, More), navigation sidebar with pinned folders, status bar with item and selection counts.
- **Light and dark themes** that follow the desktop setting live, or can be pinned in Preferences. Colors, spacing, hover states, scroll bars, focus rings and window corners were measured against a Windows 11 reference.
- **Views**: details (resizable, sortable columns whose widths persist per folder and globally), list, tiles, and four icon sizes; inline rename; a details pane.
- **Home page** (Quick access, Recent, Favorites, Shared) and a **This PC page** with drives and display modes.
- **Copy, move and delete dialogs** with progress, a speed graph, pause/resume, conflict resolution and clear error messages, built on a patched libfm-qt (6 local patches, `patches/libfm-qt/`).
- **Properties window** (General, Details, Security) including file attributes and the "allow executing as a program" switch.
- **Folder Options** dialog, delete-confirmation preferences and a **customizable context menu**.
- **Drag and drop** between tabs, windows and folders with the Explorer's drop menu and animations.
- **Icon themes**: Fluent (MIT, built in, default) and an optional Windows theme made of icons downloaded on demand after a notice plus the project's own redrawn icons (see the README).
- **Selawik** (SIL OFL) as the interface font and Fluent UI System Icons (MIT) as the default icons.
- **52 translations** (48 complete and 4 partial: fil, ie, kab, lg; machine-generated, not reviewed; Mapudungun `arn` has none yet), a language selector in Preferences and English as the default; the About page lists the origin of the code and the credits.
- **Packaging**: a self-contained per-user prefix (`scripts/make-portable-prefix.sh`, `scripts/install-user.sh`) and a `.deb` for Ubuntu 24.04 / Linux Mint 22 (amd64) with Qt 6.8 and the patched libfm-qt under `/opt/explorerqt`.
- **Test suite**: 241 CTest entries (Qt Test and Python) covering behavior, pixels, translations, licenses, naming and packaging.

### Changed

- The application, package, binary, desktop entry and D-Bus name are `explorerqt`; settings live in `~/.config/explorerqt` and downloaded icons in `~/.local/share/explorerqt`. Settings of the former name are copied once on first run, never moved or deleted.

### Safety

- Does not register as the default folder handler, does not claim `org.freedesktop.FileManager1`, and installs no autostart entry or service.
- The only network access is the optional download of Windows icons, after your confirmation, over HTTPS with pinned sha256 checksums.

### Known limitations

See [docs/RELEASE_NOTES_0.1.0.md](docs/RELEASE_NOTES_0.1.0.md).

[0.2.1]: https://github.com/Grekto-dev/ExplorerQt/releases/tag/v0.2.1
[0.2.0]: https://github.com/Grekto-dev/ExplorerQt/releases/tag/v0.2.0
[0.1.0]: https://github.com/Grekto-dev/ExplorerQt/releases/tag/v0.1.0
