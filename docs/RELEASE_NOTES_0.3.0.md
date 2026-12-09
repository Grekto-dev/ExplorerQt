# ExplorerQt 0.3.0 - release notes

Feature release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. The "New" submenu now has the Windows 11 rows, menus and tool tips fade in with the durations measured on Windows 11, the application has a new icon, and the icon-view selection plate, the file types of the Open / Save dialog and the custom context-menu commands were fixed. The previous releases are described in [RELEASE_NOTES_0.2.5.md](RELEASE_NOTES_0.2.5.md), [RELEASE_NOTES_0.2.4.md](RELEASE_NOTES_0.2.4.md), [RELEASE_NOTES_0.2.3.md](RELEASE_NOTES_0.2.3.md), [RELEASE_NOTES_0.2.2.md](RELEASE_NOTES_0.2.2.md), [RELEASE_NOTES_0.2.1.md](RELEASE_NOTES_0.2.1.md), [RELEASE_NOTES_0.2.0.md](RELEASE_NOTES_0.2.0.md) and [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-09.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.3.0_amd64.deb` for Ubuntu 24.04 (amd64): `sudo apt install ./explorerqt_0.3.0_amd64.deb`
  - Tested on Ubuntu 24.04 only. Linux Mint 22 is based on it but was not tested directly. Ubuntu 22.04 does not install (its libraries are too old for the package's dependencies).
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.3.0` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself.

## What changed

### Added

- **The Windows 11 "New" submenu**, in the modern and the classic context menu and on the New button of the command bar: Folder, Shortcut, then Bitmap image, Text Document and Compressed (zipped) Folder, each with its icon, followed by your templates (the `XDG_TEMPLATES_DIR` folder) after a separator when you have any. Each row creates the item at once and opens the name editor; nothing existing is overwritten or followed (a symbolic link with the same name included), and a taken name gets " (2)", " (3)".
  - **Bitmap image** is a valid 1 x 1 white BMP (58 bytes). Windows creates an empty file here, but image viewers on Linux refuse to open an empty `.bmp`, so the new file is the smallest valid one.
  - **Compressed (zipped) Folder** is an empty ZIP archive of 22 bytes, as Windows writes it.
  - **Shortcut** opens a one-page **Create Shortcut** dialog (location with **Browse...**, then the name). It makes the same symbolic link as **Create shortcut** of the classic menu. A target that does not exist and an internet address (`https://`, `sftp://`, any `scheme:`) are refused with a warning; nothing is created, fetched or launched.
- **Menus and tool tips fade in, as on Windows 11.** Durations measured frame by frame on a Windows 11 virtual machine: context menus 155 ms, submenus 225 ms, command-bar drop-downs 216 ms (and a 204 ms fade out, which does not delay the chosen command or catch the next click), the address bar's flyout of hidden folders 216 ms, tool tips 188 ms. Other popups close at once, as on Windows. Submenus open after 400 ms of hover. Only the opacity changes, so the fades need a compositor; nothing animates without one, outside X11, or when the desktop's "enable animations" setting (Cinnamon or GNOME) is off. `EXPLORER_ANIMATIONS=0` turns the fades off, `EXPLORER_ANIMATIONS=1` forces them on. Windows and dialogs are left to the window manager. Measured cost on one core: about 0.6-0.9 ms of CPU per context menu (Debug build), and nothing runs while no popup is shown.

### Changed

- **New application icon:** a yellow folder whose blue handle, with two eyes and a beak, forms a penguin's face (menu, launcher, taskbar, window, About page, file dialog, README). The package installs the owner's file byte for byte with its C2PA content credentials. QtSvg 6.8 does not draw clip paths, so the program itself uses a copy whose clip is flattened into plain shapes (`tools/icons/derive_app_icon_qt.py`); it looks the same.
- **The New menu of libfm-qt is gone** from the context menus; its "Blank File" row is replaced by Text Document.
- **The file-transfer window no longer fades in by itself**; the window manager animates windows.
- **Translations:** 83 more messages in 49 languages: the 22 texts of the New submenu and the Create Shortcut dialog, and 61 older texts that had never been translated and showed in English (command-bar buttons such as Rotate left, Rotate right, Eject, Optimize, Format, Set as background, Extract all and Restore with their tooltips, picture rotation and desktop background messages, the portal profile texts, the tooltip of the Up button).

### Fixed

- **Icon views: the selection, hover and focus plate covers the whole label.** A name that wraps at its spaces onto three lines ran below the plate, and in Medium icons a long word could stick out of the 74 px plate at its sides. The plate now lays the label out exactly as it is drawn. A cache of at most 2,048 label sizes makes painting cheaper than before the fix (CPU time on one core, Debug build, repeated labels: repaint 1.7 -> 0.8 ms, 7,700 pointer positions 14 -> 1.5 ms). Found in 0.2.5; not checked in earlier versions.
- **Open / Save dialog:** file types sent by GTK applications and browsers as case-insensitive patterns showed as `*.svg (*.[sS][vV][gG])`; they show as `*.svg` now. Only the shown text changed: the filter returned to the application and the matching are the same. Found in 0.2.5.
- **Custom context-menu commands:** a command started from a folder that is not local (Recycle Bin, `sftp://`, This PC) now runs in the home folder, not in the folder the application was started from; a folder whose name is not valid UTF-8 gets the right message ("The folder name is not valid UTF-8 and cannot be passed to the command safely.") instead of "does not exist"; a command started without "Wait for it to finish and show failures" gets `/dev/null` as its input instead of the file manager's own; and the context-menu editor no longer drops a trailing empty argument or the trailing space of a working folder of an imported command when another field is edited. These were in the 0.2.5 code; earlier versions were not checked.
- **New from a template** no longer gives the file its extension twice (`New Note.txt`, not `New Note.txt.txt`, for a template `Note.txt`). Found in 0.2.5.

### Tests and origin

- **383 CTest entries** (324 in a Release configuration, which does not compile the test hooks), six more than 0.2.5 (377 and 319): `popupanim-policy` and `popupanim-widgets` (the fades), `fd-filter-label` (the file types of the Open / Save dialog), `menu-config-commands` (custom commands run as real processes), `app-icon-derived` (the copy of the icon that QtSvg draws) and, in the Debug configuration only, `newmenu` (the New submenu and the Create Shortcut dialog, which uses a test hook). The Release figure was counted with `ctest -N` in a Release configuration (no test hooks) configured from this source; that tree was configured only, not built. The other new tests are inside existing entries (the icon-view plate in `explorer-hover`, the About page, packaging, public docs).
- **Origin of the code, measured again:** 68.9 % of the original PCManFM-Qt lines are still present (as at 0.2.5: no original line was removed) and 83.8 % of today's application code (62,291 of 74,373 lines) was written after the fork. [ORIGIN.md](ORIGIN.md).

## What to check

- Right-click the background of a folder > New: Folder, Shortcut, Bitmap image, Text Document, Compressed (zipped) Folder. Make a Bitmap image and open it in an image viewer; make a Compressed (zipped) Folder and list it with `unzip -l`; put a file in your templates folder and see it after the separator.
- New > Shortcut: type a path that exists (a link is made), one that does not (a warning, nothing made) and `https://example.com` (refused).
- On a desktop with a compositor, open a context menu, a submenu and a command-bar drop-down and watch them fade in; start the application with `EXPLORER_ANIMATIONS=0` and see them appear at once.
- In Large icons, select a file whose name wraps onto three lines: the plate covers all three.
- Open a file chooser of a browser with the portal option on: the type box shows `*.svg`, not `*.[sS][vV][gG]`.
- Add a custom command that opens a terminal and use it in the Recycle Bin: the terminal starts in your home folder.

## Known limitations

Please read these before filing a bug. The limitations of [0.2.5](RELEASE_NOTES_0.2.5.md#known-limitations), [0.2.4](RELEASE_NOTES_0.2.4.md#known-limitations), [0.2.3](RELEASE_NOTES_0.2.3.md#known-limitations), [0.2.2](RELEASE_NOTES_0.2.2.md#known-limitations), [0.2.1](RELEASE_NOTES_0.2.1.md#known-limitations), [0.2.0](RELEASE_NOTES_0.2.0.md#known-limitations) and [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise. The main ones:

- **X11 only.** Only the xcb platform is shipped and tested for the windows; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 (amd64), and only that system was tested.** Linux Mint 22 is not tested; Ubuntu 22.04 does not install. Other distributions build from source.
- **Shift+F10 did not open a context menu in the X server used for testing**, and the application does not handle it itself; whether it works on a real desktop was not checked. The Menu key opens the context menu.
- **The fades were checked through the window properties only.** In a private X server with a stand-in compositor, the opacity of the menus went from 0 to 1 in the measured time; the blended picture itself was not seen (no real compositor was used) and the fades were not tried on a real Cinnamon desktop. The durations come from a virtual machine that composed only about 17-25 frames per second, so each is uncertain by about one frame.
- **Submenus and command-bar drop-downs only fade.** Windows also reveals them from top to bottom; that part is not done. The menus of child folders that open from the chevrons of the address bar (made inside libfm-qt) do not fade.
- **The new icon at 16 px:** the penguin's face becomes a blot; it is legible from 24-32 px.
- **The icon file keeps the comments of the owner's drawing, written in Portuguese:** editing them would invalidate its C2PA content credentials.
- **Compressed (zipped) Folder:** opening the new empty ZIP with Extract all was not tested.
- **With "Keep a cache of thumbnails" off, every visit to a folder makes its thumbnails again** (as in 0.2.5).
- **A custom command on a very large selection** whose arguments exceed the system limit does not start; the message includes the system's reason in English ("Argument list too long") in every language.
- **The translations are machine-generated and unreviewed** (English and Portuguese (Brazil) are written by hand). The new texts have low confidence in Asturian (ast), Welsh (cy), Esperanto (eo), Basque (eu), Filipino (fil), Irish (ga), Icelandic (is), Georgian (ka), Kazakh (kk), Occitan (oc), Sinhala (si) and Uyghur (ug), and the term for "Bitmap image" in Lithuanian (lt); they need a native speaker. They are shown in English in Mapudungun (arn), Luganda (lg), Interlingue (ie) and Kabyle (kab).
- **The Windows 11 style context menu has declared omissions** (Windows rows that need Windows services); see [context-menu-modern-list.md](fidelity/context-menu-modern-list.md).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1), the Tux drawing of the system drive and the application icon (a folder whose blue handle forms a penguin's face; its C2PA content credentials record that the file was produced with Claude, by Anthropic, at the owner's request), both supplied by the project owner (GPL-2.0-or-later with the project). The eyes and beak of the icon follow the Tux drawing; the Tux mascot was created by Larry Ewing (credit as a courtesy). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
