# ExplorerQt 0.3.3 - release notes

Patch release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. The search box now searches sub-folders and the text of documents, a slow click renames, the rename editor of the icon views shows the whole name, and the Open/Save dialog that another program asks for is listed under that program on the taskbar. The previous releases are described in [RELEASE_NOTES_0.3.2.md](RELEASE_NOTES_0.3.2.md), [RELEASE_NOTES_0.3.1.md](RELEASE_NOTES_0.3.1.md), [RELEASE_NOTES_0.3.0.md](RELEASE_NOTES_0.3.0.md), [RELEASE_NOTES_0.2.5.md](RELEASE_NOTES_0.2.5.md), [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-10.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.3.3_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.3_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.3.3` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself. It now also recommends `poppler-utils` (`pdftotext`, used by the search to read the text of PDFs).

## What changed

### Added

- **Recursive search from the search box.** In a local folder, type in the box of the address row: the folder and every sub-folder are searched by name and by the text inside documents (plain text and source files, PDF through `pdftotext`, DOCX/XLSX/PPTX, ODT/ODS/ODP, EPUB, RTF). Case and accents are ignored and several words must all be found. Results appear while the search runs, ranked by relevance (exact name, then folders, then file names, then text matches; nearer folders first), with a **Folder** column; a click on a column sorts by it. **No items match your search.** when nothing is found. Esc, a new key or another folder cancels the search at once. The context menu of a result has **Open file location**. On This PC, Home, the Recycle Bin and network locations the box still filters the shown items by name; remote and FUSE folders are searched by name only. The search runs at low priority (names at nice 10, document text at nice 19 in the idle I/O class, one document at a time), and nothing of it runs when no search is active.
- **Faster repeated searches, without an index or a background service.** Folder Options > Search > **Faster searches**: **Keep the text of documents for faster searches** (on by default, 256 MB at most by default, **Clear**) keeps the text already read from documents in `~/.cache/explorerqt/search`; **Update searched folders in the background when the computer is idle** (off by default) refreshes only recently searched folders after 5 minutes without input and stops at the first key or mouse move. A second search of the same folder in a session rereads only the sub-folders that changed. Measured (Debug build, one CPU core, warm disk cache, 100 000 files in 5 000 folders): 282 ms of CPU time for a search by name only; 3.58 s for the first search with document text; 322 ms for the same search again. In the window, 97 600 results took 5.0 s with 1.01 s of CPU time on the interface thread, and a 16 ms timer of that thread never had more than 43 ms between two ticks.
- **Slow click to rename.** A single click on the name of the item that is already the only selected one opens the rename editor once the double-click time has passed; a double click still opens the item. The option to open items with a single click turns it off.

### Changed

- **The Open/Save dialog that another program asks for is listed under that program on the taskbar** (X11), as a window of its own inside its group, instead of as a separate ExplorerQt window. The portal backend now passes the caller's `x11:` parent window (`explorerqt --file-dialog --parent-xid N`); the dialog stays over the caller's window and carries the caller's `WM_CLASS`, application id and icon, while its process id stays ExplorerQt's own. Without a parent window nothing changes.
- **The rename editor of the icon views shows the whole name** (Extra large, Large and Medium icons). It is as wide as the item's highlight and exactly as tall as the lines of the name (one line for a just created `New folder`, which used to get the whole label area); a long name grows downwards over the items below without moving the grid, and the box follows the text while you type.
- **Details view:** adding many rows (search results, big folders) costs less, because Qt's relayout after each insertion no longer looks every row up in the folder model.

### Fixed

- **Submenus of the classic context menu appeared first as a one-row strip** (Sort by, New, View, Send to opened by hovering). Found in 0.3.2; introduced in 0.3.1, when the context menus stopped fading (the fade of 0.3.0 hid it).
- **Icon views: the empty space under a short name is background.** A rubber band drawn only there, or a click there with a slight hand movement, no longer selects the items above it; the item is exactly its highlight (icon and name) for hover, clicks, drags, the tip, the context menu and drops. Found in 0.3.2; the rubber band selected by grid cell in every earlier release.

### Tests and origin

- **395 CTest entries** (334 in a Release configuration, which does not compile the test hooks), 9 more than 0.3.2: `explorer-search-engine` (matching, the relevance order, every text extractor, timeouts and cancel, links, other file systems, a FUSE server, the text cache and the folder snapshot), `explorer-search-ui` (the box of the real window, 100 000 streamed results with the interface thread's CPU time per timer tick; it needs the test hooks, so a Release configuration does not have it), `explorer-rename-editor-dpr-1`, `-1.5` and `-2` (the editor's size and the slow click), `explorer-hitplate-dpr-1`, `-1.5` and `-2` (hover, clicks, menus and the rubber band on the item's highlight) and `fd-taskbar-group-xephyr` (the dialog's X11 properties in a private X server with Metacity). The submenu fix is a new function of the existing `explorer-ctxmenu` tests. The Release figure was counted with `ctest -N` in a Release configuration (no test hooks) configured from this source; that tree was configured only, not built.
- **Origin of the code, measured again:** 68.9 % of the original PCManFM-Qt lines are still present (as at 0.3.2) and 84.5 % of today's application code (65,851 of 77,936 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- In a folder with documents, type a word that is inside one of them in the search box: the document is listed with its folder in the **Folder** column; press Esc: the folder comes back. Search again: the results come back faster.
- Select one item in Large icons, wait a moment and click its name once: the rename editor opens. Rename an item with a long name: the editor shows the whole name over the items below.
- Ask for an Open dialog from a program that uses the desktop portal (Firefox, for example): the dialog is listed in that program's group on the taskbar.
- In the classic context menu, hover Sort by, New and View: each submenu appears whole.

## Known limitations

Please read these before filing a bug. The limitations of [0.3.2](RELEASE_NOTES_0.3.2.md#known-limitations), [0.3.1](RELEASE_NOTES_0.3.1.md#known-limitations), [0.3.0](RELEASE_NOTES_0.3.0.md#known-limitations), [0.2.5](RELEASE_NOTES_0.2.5.md#known-limitations), [0.2.4](RELEASE_NOTES_0.2.4.md#known-limitations), [0.2.3](RELEASE_NOTES_0.2.3.md#known-limitations), [0.2.2](RELEASE_NOTES_0.2.2.md#known-limitations), [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

- **The search was not compared with Windows**: the search of the Windows 11 File Explorer was not measured on the reference machine for this release. The ranking is this project's own, the text of the Folder column follows Explorer from memory, there is no progress bar in the address bar and no text snippets of the matches.
- **Old binary Office documents (`.doc`, `.xls`, `.ppt`) and scanned PDFs (pictures of text) are searched by name only.**
- **Search results do not follow later file changes**: a deleted result stays in the list until the next search (F5 runs it again).
- **A click on a column while about 100 000 results are shown sorts them on the interface thread**, so the window waits once while it sorts, as in a folder of that size.
- **A search from `/` stays on the root file system**: other mounts, a separate `/home` among them, are not entered.
- **The search was measured on a warm disk cache only**; its cost on a cold disk was not measured.
- **The new rename editor is only in Extra large, Large and Medium icons**; Small icons, List and Details keep their one-line editor. The editor was measured on a Windows recording in Large icons only: its width in Medium and Extra large icons follows the highlight measured earlier, and stopping at the bottom of the visible list is this project's choice.
- **The taskbar grouping of the Open/Save dialog was proven in a private X server with the Metacity window manager standing in for Cinnamon's**, not on a real Cinnamon desktop. It uses a private Qt interface tied to the bundled Qt 6.8.3. On Wayland no parent window is passed and the dialog stays an ExplorerQt window; the dialog still opens centred on the screen.
- **The submenu fix was checked in a private X server with a compositing window manager**, not on a real Cinnamon desktop.
- **Opening the Send to submenu of the classic context menu still reads every mount** (a `statfs()` of each mounted file system, network shares included, on the interface thread).
- **Context menus do not fade, unlike Windows.** This is deliberate.
- **X11 only.** Only the xcb platform is shipped and tested for the windows; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.
- **Shift+F10 did not open a context menu in the X server used for testing**, and the application does not handle it itself; whether it works on a real desktop was not checked. The Menu key opens the context menu.
- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand); of the 13 new messages of this release, Mapudungun keeps all in English, Luganda and Interlingue 12 and Kabyle 11, and the languages with low confidence are listed in the [0.3.0 notes](RELEASE_NOTES_0.3.0.md#known-limitations).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
