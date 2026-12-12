# ExplorerQt 0.3.4 - release notes

Patch release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. File operations can now be undone and redone with Ctrl+Z / Ctrl+Y, the rename editor has its own Ctrl+Z / Ctrl+Y, a refused name that is dismissed keeps the old name, and Open in Terminal starts the terminal in the folder. The previous releases are described in [RELEASE_NOTES_0.3.3.md](RELEASE_NOTES_0.3.3.md), [RELEASE_NOTES_0.3.2.md](RELEASE_NOTES_0.3.2.md), [RELEASE_NOTES_0.3.1.md](RELEASE_NOTES_0.3.1.md), [RELEASE_NOTES_0.3.0.md](RELEASE_NOTES_0.3.0.md), [RELEASE_NOTES_0.2.5.md](RELEASE_NOTES_0.2.5.md), [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-12.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.3.4_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.4_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.3.4` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt, now with 12 patches), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself.

## What changed

### Added

- **Undo and Redo of file operations (Ctrl+Z / Ctrl+Y).** Rename (a multi-rename is one step), move, copy, New items (compressed folders included) and moving to the Recycle Bin. The modern and classic background context menus show **Undo** / **Redo** rows that name the operation (for example **Undo Rename**), and the command bar's "···" menu starts with **Undo** / **Redo**. Undoing a copy or a new item moves it to the Recycle Bin; undoing a deletion restores the item from it. Nothing is overwritten: if an item changed or its old place is taken, a message says so and that entry is dropped. **A difference from Windows, asked by the owner:** an entry is undone only while the active tab shows one of the folders it involved; Windows undoes from any folder. One history for all windows, in memory only, at most 50 entries. Measured (Debug build, one CPU core): 0.004 ms of CPU per recorded rename; copying 1000 files costs the same with and without the recording; the background context menu takes 1.81-1.85 ms of interface-thread CPU with an empty history and 1.93-2.20 ms with the undo row.
- **Ctrl+Z / Ctrl+Y in the rename editor**, in every view mode: a run of typed characters, a run of erased characters and a paste are one step each; undoing past the start stays on the original name. While the editor has the focus these shortcuts never undo a file operation.

### Changed

- **A refused name that is dismissed keeps the old name** (a difference from Windows, asked by the owner). When a box refuses the typed name (name taken, a declined `name (2)` suggestion, a declined folder merge or extension change, a name that is too long, a file in use) and it is answered with No, Cancel or OK, Esc, its close button or by minimizing the window, the edit ends and the item keeps its previous name. Windows keeps the editor open. The **Rename** and **Rename File** boxes now close with Esc and their close button.
- **Executable scripts and programs marked `Terminal=true` run in the user's terminal**: a script with the exec bit and a `#!` line runs in the terminal of Open in Terminal, in its folder, instead of in the background, and so do desktop entries with `Terminal=true`. Programs still run directly; a file without the exec bit or `#!` is opened, not run.
- **libfm-qt patch 0012:** a default terminal missing from libfm-qt's list runs itself with `-e` instead of a hard-coded `xterm -e`; `x-terminal-emulator` and `win11terminal` are added to the list.

### Fixed

- **Open in Terminal opened the home folder with terminals that ignore the folder they are started in** (win11terminal as `x-terminal-emulator`, for example). The app now follows `x-terminal-emulator` to the real program and passes that terminal's own folder option, without a shell. Found in 0.3.3; every earlier release started the terminal the same way (libfm-qt's launcher, which gives the folder only as the working directory).
- **Open with a program marked `Terminal=true` (htop, vim, nano...) failed when the terminal was not in libfm-qt's list**, also as the default application of a file type: libfm-qt ran `xterm`, missing on most desktops. Found in 0.3.3; the same code was in every earlier release.
- **Tools > Open in Terminal (F4) on a place without a local folder** (Recycle Bin, This PC, Network) started the terminal in the application's working directory, usually the home folder; it is now disabled there. Found in 0.3.3; the same code was in every earlier release.

### Tests and origin

- **396 CTest entries** (335 in a Release configuration, which does not compile the test hooks), 1 more than 0.3.3: `undo` (every recorded operation undone and redone on real files with libfm-qt's jobs and a private Recycle Bin, the folder rule, a changed or replaced item refused without loss, no overwrite, a refused or cancelled rename that records nothing, the "···" rows, Send to > Compressed folder, one history for two windows, and Ctrl+Z / Ctrl+Y of a real window with the focus in the address box, the search box or the rename editor). The rest are new functions of existing tests: `explorer-terminal` (recording stand-in terminals: the folder option of each emulator, folder names a shell would mangle, every entry point of a real window, scripts, desktop entries and Open with programs marked `Terminal=true`), `rename-dpr-*` (each refusal box dismissed in four ways, the editor's Ctrl+Z / Ctrl+Y), `explorer-rename-editor-dpr-*` and `explorer-search-ui` (Open in Terminal on a found folder). The Release figure was counted with `ctest -N` in a Release configuration (no test hooks) configured from this source; that tree was configured only, not built.
- **Origin of the code, measured again:** 68.9 % of the original PCManFM-Qt lines are still present (as at 0.3.3) and 84.7 % of today's application code (66,980 of 79,058 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Rename a file, then press Ctrl+Z in the same folder: the old name comes back; Ctrl+Y renames it again. Copy a file into another folder and choose **Undo Copy** in the background context menu: the copy goes to the Recycle Bin.
- Rename a file to the name of another file and answer No in the **Rename File** box: the editor closes and the file keeps its name.
- With win11terminal (or another terminal of the table in [docs/fidelity/open-in-terminal.md](fidelity/open-in-terminal.md)) as `x-terminal-emulator`, choose Open in Terminal on a folder: the terminal starts in that folder.
- Double-click an executable script (choose Execute if a box asks): it runs in the terminal, in its folder.

## Known limitations

Please read these before filing a bug. The limitations of [0.3.3](RELEASE_NOTES_0.3.3.md#known-limitations), [0.3.2](RELEASE_NOTES_0.3.2.md#known-limitations), [0.3.1](RELEASE_NOTES_0.3.1.md#known-limitations), [0.3.0](RELEASE_NOTES_0.3.0.md#known-limitations), [0.2.5](RELEASE_NOTES_0.2.5.md#known-limitations), [0.2.4](RELEASE_NOTES_0.2.4.md#known-limitations), [0.2.3](RELEASE_NOTES_0.2.3.md#known-limitations), [0.2.2](RELEASE_NOTES_0.2.2.md#known-limitations), [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

- **Undo works only inside a folder the operation involved**, by the owner's choice; Windows undoes from any folder. The history lives in memory only (it is gone when the application ends) and keeps at most 50 entries; the depth of Windows' history was not measured.
- **Not recorded for Undo:** permanent deletion, links and any operation on a remote folder (SMB, SFTP, MTP...). When an item changed, ExplorerQt drops only that entry, where Windows offers Try Again and, after Cancel, drops the whole history.
- **The English texts of Undo (the menu rows, Item Not Found, Cannot undo) are inferred**: the Windows 11 used for the measurements has only the Brazilian Portuguese texts, which were measured.
- **A dismissed refusal keeps the old name, unlike Windows.** This is deliberate. Minimizing the window was tested offscreen (Qt's window state change); the minimize of a real window manager was not exercised.
- **Only win11terminal was started for real** (once, by hand, offscreen): the folder options of gnome-terminal and xfce4-terminal were read from their help and man pages and tested with stand-in programs; konsole, mate-terminal, lxterminal, qterminal, alacritty, kitty, terminator and tilix are not installed here and were not tested. lxterminal, qterminal and tilix take a program after `-e` as one string in their documentation, so a script path with spaces may be split there (not tested).
- **Open in Terminal no longer reads the `desktop_id`, `launch` and `custom_args` keys of libfm-qt's `terminals.list`**: the configured command is started as written, plus the folder option.
- **Opening the Send to submenu of the classic context menu still reads every mount** (a `statfs()` of each mounted file system, network shares included, on the interface thread).
- **Context menus do not fade, unlike Windows.** This is deliberate.
- **X11 only.** Only the xcb platform is shipped and tested for the windows; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.
- **Shift+F10 did not open a context menu in the X server used for testing**, and the application does not handle it itself; whether it works on a real desktop was not checked. The Menu key opens the context menu.
- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand); the 14 new messages of this release are kept in English in Mapudungun, Luganda, Interlingue and Kabyle, and the languages with low confidence are listed in the [0.3.0 notes](RELEASE_NOTES_0.3.0.md#known-limitations).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
