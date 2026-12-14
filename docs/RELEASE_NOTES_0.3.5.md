# ExplorerQt 0.3.5 - release notes

Patch release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. Properties > Details now lists the rows Windows 11 shows for each kind of file, **Edit in text editor** appears only on text files by default, and "Show in folder" from other programs opens the folder with the file selected instead of opening the file. The previous releases are described in [RELEASE_NOTES_0.3.4.md](RELEASE_NOTES_0.3.4.md), [RELEASE_NOTES_0.3.3.md](RELEASE_NOTES_0.3.3.md), [RELEASE_NOTES_0.3.2.md](RELEASE_NOTES_0.3.2.md), [RELEASE_NOTES_0.3.1.md](RELEASE_NOTES_0.3.1.md), [RELEASE_NOTES_0.3.0.md](RELEASE_NOTES_0.3.0.md), [RELEASE_NOTES_0.2.5.md](RELEASE_NOTES_0.2.5.md), [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-14.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.3.5_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.5_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.3.5` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt, 12 patches), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself. It now suggests `ffmpeg` (not installed by default).

## What changed

### Added

- **Properties > Details by file type**, with the groups, order and value formats measured on Windows 11 ([docs/fidelity/properties-details.md](fidelity/properties-details.md)): photos get Description, Origin, Image, Camera, Advanced photo and GPS (from EXIF); videos get frame size, frame rate, length and the audio stream; music gets length, bit rate, channels, sample rate and its tags; PDF, Office Open XML and OpenDocument files get title, authors, pages and word counts when the file states them; fonts get their name, version, copyright and embedding rights; every other file gets the File group. Several selected files also get a Details tab, with "(multiple values)" where they differ. The values are read from the file headers on a worker thread, so the window opens at once and the values arrive after it. Measured (Debug build, one CPU core, interface-thread CPU, best of 3): the Properties of a 4K JPEG cost 0.8 ms more than those of a text file (10.0 vs 9.2 ms), of a 1 GB MP4 1.2 ms more; the values of the 1 GB MP4 arrive about 56 ms after the window opened.
- **Show only on compatible files**, a check box on the row of **Edit in text editor** in the context-menu editor (Folder Options > General > Customize...), stored with the menu and applied to every window after Apply.

### Changed

- **Edit in text editor appears only on text files by default** (a MIME type that is or inherits from `text/plain`, or an empty file; every selected file must be one). Existing menu configurations get the new default too. To show it on every file again, as before and as Windows shows Edit in Notepad, untick **Show only on compatible files** on that row of the context-menu editor and Apply.
- **ExplorerQt answers `org.freedesktop.FileManager1` while it is the default file manager**: it asks for the name only while it is the default application for folders, takes it only when nobody owns it or the current owner allows replacement, never queues and installs no activation file. `ShowItems` opens each parent folder in a tab of one window with the items selected; nothing is ever opened or run. The confirmation of *Set as default* says how "Show in folder" behaves now.
- **`Suggests: ffmpeg`**: `ffprobe` adds the tags and the video bit rates to the Details tab. Without it the app's own parsers of MP4/MOV/M4A, Matroska/WebM, MP3, FLAC, Ogg/Opus and WAV still give the length, frame size and rate, channels and sample rate.

### Fixed

- **"Show in folder" in other programs (the Downloads list of a web browser, for example) opened the file itself instead of its folder** when ExplorerQt was the default application for folders. On the Cinnamon desktop the request goes to the desktop process, which starts the default application for folders with the file as its argument, and ExplorerQt opened every file argument with the file's own application. A file given on the command line now opens its folder with the item selected; it is never opened or run. Found in 0.3.4; the same code was in every earlier release.
- **Properties decoded the whole picture on the interface thread** (images up to 20 MB, for the resolution and bit depth of the Details tab): +33 ms of interface-thread CPU for a 4K JPEG. Only the headers are read now, on a worker thread. Found in 0.3.4; the same code was in every earlier release.

### Tests and origin

- **398 CTest entries** (336 in a Release configuration, which does not compile the test hooks), 2 more than 0.3.4: `showitems` (in both configurations: on its own session bus, file arguments given as URIs with `%20` or accents and as paths end selected in their folder while a recording stand-in viewer is never started, a folder argument still opens the folder, the name is never asked for when ExplorerQt is not the default, a stand-in owner that allows replacement is replaced and gets the name back, `ShowItems` of four items in two folders selects them in one window with two tabs, an owner that refuses replacement keeps the name) and `properties-filedetails` (with the test hooks: the measured lists and value formats of each type, the own parsers without `ffprobe`, missing tools, corrupt files, closing the window during extraction, the window opening before the values, and the interface-thread cost of big files). The rest are new or changed functions of existing tests: `explorer-ctxmenu`, `explorer-ctxmenu-modernlist`, `menu-config-model` and `menu-config-editor` (the **Edit in text editor** rule in real menus, the option in the editor and its file), `explorer-properties`, `defaultfm-*` and `isolation-contract`. Both figures were counted with `ctest -N` in configurations of this source that were configured only, not built.
- **Origin of the code, measured again:** 68.8 % of the original PCManFM-Qt lines are still present (one tenth of a point less than at 0.3.4) and 85.1 % of today's application code (69,075 of 81,150 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Open the Properties of a photo taken with a camera and choose Details: the Camera, Advanced photo and GPS rows show its EXIF values. Do the same with a video and a song (install `ffmpeg` to also see their tags).
- Right-click a photo: **Edit in text editor** is not offered; right-click a `.txt` or a script: it is. Untick **Show only on compatible files** in the context-menu editor and Apply: the photo offers it again.
- Make ExplorerQt the default file manager (Preferences > Other apps > Default file manager), download a file in a web browser and choose its "Show in folder": ExplorerQt opens the Downloads folder with the file selected, and the file is not opened.

## Known limitations

Please read these before filing a bug. The limitations of [0.3.4](RELEASE_NOTES_0.3.4.md#known-limitations), [0.3.3](RELEASE_NOTES_0.3.3.md#known-limitations), [0.3.2](RELEASE_NOTES_0.3.2.md#known-limitations), [0.3.1](RELEASE_NOTES_0.3.1.md#known-limitations), [0.3.0](RELEASE_NOTES_0.3.0.md#known-limitations), [0.2.5](RELEASE_NOTES_0.2.5.md#known-limitations), [0.2.4](RELEASE_NOTES_0.2.4.md#known-limitations), [0.2.3](RELEASE_NOTES_0.2.3.md#known-limitations), [0.2.2](RELEASE_NOTES_0.2.2.md#known-limitations), [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

- **The Details values are read-only.** Windows lets the user edit the title, tags, rating and camera fields; ExplorerQt does not. The **Remove Properties and Personal Information** link and its dialog are not offered.
- **EXE and DLL files show the rows of their version resource empty**: the resources of Windows programs are not read. People (photo tags) and Image ID beyond the EXIF tag are not read either.
- **Without `ffprobe`** (package `ffmpeg`, only suggested) the tags (title, artist, album, year, genre...) and the video bit rates stay empty, and so do the media rows of the containers the app does not parse itself (AVI, WMV/WMA, MPEG streams).
- **The English labels of the Details rows are inferred**: the Windows 11 used for the measurements is in Brazilian Portuguese, so the English names are the Windows en-US names of the same properties, not measured. Files on network or FUSE file systems and more than 64 selected files get the File rows only.
- **Edit in text editor is hidden on non-text files by default, unlike Windows**, which shows Edit in Notepad on a photo or a song too. The check box above brings that back.
- **The whole "Show in folder" chain of Chrome (desktop portal, the Cinnamon desktop process, ExplorerQt) was traced in the sources and in the owner of the name on a live session bus, but not clicked end to end on a real desktop**; the tests drive ExplorerQt on a private bus with stand-in owners.
- **ExplorerQt does not take `org.freedesktop.FileManager1` when its current owner does not allow replacement** (the Cinnamon desktop process does not). There "Show in folder" works only because that owner forwards the request to the default application for folders. ExplorerQt holds the name only while it runs.
- **"Show in folder" opens a new window** (or reuses the last one in single window mode), where Windows reuses a window that already shows the folder (not measured); activation tokens are ignored, so the window may open behind the browser on some window managers.
- **Opening the Send to submenu of the classic context menu still reads every mount** (a `statfs()` of each mounted file system, network shares included, on the interface thread).
- **Context menus do not fade, unlike Windows.** This is deliberate.
- **X11 only.** Only the xcb platform is shipped and tested for the windows; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.
- **Shift+F10 did not open a context menu in the X server used for testing**, and the application does not handle it itself; whether it works on a real desktop was not checked. The Menu key opens the context menu.
- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand); the 162 new messages of this release are kept in English in Mapudungun, Luganda, Interlingue and Kabyle, and the languages with low confidence are listed in the [0.3.0 notes](RELEASE_NOTES_0.3.0.md#known-limitations).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
