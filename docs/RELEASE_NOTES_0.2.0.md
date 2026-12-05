# ExplorerQt 0.2.0 - release notes

Second release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. The first release is described in [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md); the complete list of changes is the [changelog](../CHANGELOG.md). Released 2026-12-04.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Download

Attached to the release:

- `explorerqt_0.2.0_amd64.deb` for Ubuntu 24.04 / Linux Mint 22 (amd64): `sudo apt install ./explorerqt_0.2.0_amd64.deb`
  - SHA-256: listed in the `SHA256SUMS` file attached to the release (check with `sha256sum -c SHA256SUMS`)
- Source: the repository tag `v0.2.0` (the release also carries a source tarball and a `SHA256SUMS` file). Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

The package installs under `/opt/explorerqt` (its own Qt 6.8 and the patched libfm-qt), adds the `explorerqt` command, a menu entry and an icon, and has no maintainer scripts: it changes no default application and starts nothing by itself.

## Highlights

- A Windows 11 style **Open / Save / Select folder dialog**, which other programs can use through an opt-in file chooser portal, and which `explorerqt --file-dialog` can show on its own.
- **Folders update by themselves** when another program changes them.
- **Icons and the Type column follow the default application** of each file type, and the **Recycle Bin has the six Windows columns**.
- An opt-in, reversible **default file manager** button.
- **Switching to Details in a folder of 50,000 files costs 0.05 s of CPU instead of 9.41 s.**
- Interface texts that no longer name Windows or Microsoft products, a Tux drawing for the system drive, and the application called "ExplorerQt" in every language.

## What is new

### Added

- **An Open / Save / Select folder dialog in the Windows 11 style.** Breadcrumb address bar, search box, resizable navigation pane, details list, "File name" / "Type" footer, Open/Save and Cancel buttons, an overwrite confirmation whose default answer is No, "Hide folders" in the Save dialog, light and dark themes. It is a `QFileDialog`-compatible class and ExplorerQt uses it for its own file pickers. Sizes and spacing were measured on a Windows 11 dialog (it opens at 981x690 and remembers its size, pane and column widths per caller); the layout is also checked with larger text, 1.5x and 2x screen scaling, right-to-left languages and long translations. Details: [file-dialog-design.md](fidelity/file-dialog-design.md), [file-dialog-compare.md](fidelity/file-dialog-compare.md).
- **`explorerqt --file-dialog open|open-multiple|save|folder [options]`.** Shows only the dialog, for scripts and other programs (`--title`, `--dir`, `--name`, `--filter`, `--default-suffix`, `--multiple`, `--print0`, `--json`, `--remember-key`, ...; `--help` lists them). Exit code 0 = chosen (paths on stdout), 1 = cancelled, 2 = usage error. It writes nothing to your profile, starts no main window and does not use the single-instance service. It speaks the language of the application (`EXPLORERQT_LANG`, else the language saved in Preferences, else the desktop's) and draws the icon theme and the light/dark choice you made in the application.
- **An optional file chooser portal, off by default.** `explorerqt-portal` lets applications that use the XDG file chooser portal show this dialog, with the icons, dark mode and language of your ExplorerQt profile. You turn it on in Preferences > Other apps (or `explorerqt-portal --enable`) and turn it off the same way; it only edits `~/.config/xdg-desktop-portal/portals.conf`. It needs two small data files under `/usr/share`: the `.deb` installs them (inert until you opt in), and a per-user install gets them from an *Install system files* button in Preferences that asks for your password in the system's polkit window (a fixed script, nothing read from your home folder; the program never runs `sudo` itself). The portal reads its configuration only when it starts, so log out and in (or `systemctl --user restart xdg-desktop-portal`) after changing it. If the dialog cannot be shown, the request is handed to the GTK backend. Details: [INSTALL.md](INSTALL.md), [file-dialog-portal.md](fidelity/file-dialog-portal.md).
- **Automatic folder updates.** Files created, deleted, renamed, changed or linked by another program appear in the open folder without reloading, in every view, with a filter or a sort active, in several tabs of the same folder, and in the Open / Save dialog; a burst of changes is applied in a few batches. The Home page follows recent and opened files and deleted Quick access folders, This PC re-reads the free space when you come back to it, the arrow after the last breadcrumb follows new sub-folders, and the sidebar follows bookmarks added by other programs. No timer runs on a local folder (the idle cost stays at 0.00 ms of CPU per second); folders on FUSE/NFS/SMB and systems that refuse inotify are looked at every 8 s, then 16 s, then 32 s, only while visible. In the test suite the screen follows the other program in 2-16 ms. [live-updates.md](fidelity/live-updates.md).
- **A Recycle Bin with six columns**: Name, Original Location, Date Deleted, Size, Item type and Date modified (the widths measured on Windows 11 are the defaults), only in `trash:///`. The original location is read once, asynchronously, per load (20,000 items: 67 ms of CPU in the callbacks). The sidebar shows the empty or the full bin and follows it live. [trash-columns.md](fidelity/trash-columns.md).
- **File icons and the Type column follow the default application.** Measured on a Windows 11 reference, the File Explorer shows the icon of the application that opens a type instead of the type's own icon, writes "<type> (<application>)" in the Type column, and stamps the application icon on video thumbnails. ExplorerQt does the same with the default application of the MIME type (`mimeapps.list` and the `.desktop` files): the type is resolved once per MIME type (27 resolutions for 50,000 files of 30 extensions), off the interface thread, and a change of association shows up in about half a second. Folders, shortcuts, programs and types without an application keep the theme icon. [app-file-icons.md](fidelity/app-file-icons.md).
- **A default file manager button** (Preferences > Other apps > *Default file manager*). It sets ExplorerQt as the application for folders (`inode/directory`) in your own `mimeapps.list` and puts the previous state back: byte for byte when the file was not changed since, line by line when another program edited it, without overwriting a default that another program set meanwhile. It asks first (Cancel is the default answer), never uses root, never touches `/etc` or `/usr`, and refuses with a reason when the file is read-only or a symbolic link, or when a higher-priority desktop file would override it. [default-file-manager.md](fidelity/default-file-manager.md).
- **A command bar that follows the folder and the selection**, built from a rule tested against a matrix measured on the Windows 11 reference; an **Eject** button for removable drives; **Rotate left / right** for pictures (JPEG by its EXIF orientation, PNG/BMP by pixels, written atomically) and **Set as desktop background** (through the desktop's own tool, without a shell, asynchronously, copying nothing). [commandbar-by-folder.md](fidelity/commandbar-by-folder.md), [image-actions.md](fidelity/image-actions.md).
- **A Language page in Preferences** in the language in use; changing language asks "restart now / later" (Esc = later). The Sort menu marks the sorted column and direction with the Windows-style dot.
- **Translations.** The catalogue grew from 1,312 messages per language in 0.1.0 to 1,571, **all machine-translated and unreviewed** except English (`en`, `en_GB`) and Portuguese (Brazil), which are written by hand. 52 machine translations are shipped: 49 complete and 3 partial (Interlingue, Kabyle, Luganda); Mapudungun has none. Per-language counts: [i18n-translations.md](i18n-translations.md).
- **Tests**: 364 CTest entries (310 in a Release configuration, which does not compile the test hooks), against 241 in 0.1.0.

### Changed

- **Neutral interface texts.** 25 messages no longer call your system "Windows" or mention Microsoft products (OneDrive, Cortana, "Microsoft account"); the About description no longer names Windows 11. The trademark notice, the credits and the name of the optional "Windows" icon theme stay. [brand-text.md](fidelity/brand-text.md).
- **The application name is "ExplorerQt" in every language** (the desktop entry no longer has a translated name).
- **Windows icon theme**: the system drive is a Tux drawing supplied by the project owner, and the Windows logo file left the download list (40 files instead of 41). [icon-themes.md](fidelity/icon-themes.md).
- **libfm-qt patches: 6 to 10.** 0007 hash-indexed event queues in `Fm::Folder`, 0008 same-filesystem copy in 8 MiB blocks, 0009 batch removal in `FolderModel`, 0010 no `access::can-trash` query per file. They are the project's work on top of libfm-qt (LGPL-2.1-or-later): [patches/libfm-qt/README.md](../patches/libfm-qt/README.md).
- **Sort by Type** orders by the text the column shows. *Home* sits 7 px lower in the navigation pane (user request); the address bar hover plates are 32x32 with radius 4; the first breadcrumb item is at the same x in every folder.
- **Dead code removed**: PCManFM-Qt's desktop-manager mode (never compiled in ExplorerQt), 52 unused settings accessors, 14 never-called functions and 80 translation messages of the removed dialogs. After it, 69.1 % of the original PCManFM-Qt lines are still present: [ORIGIN.md](ORIGIN.md).
- **Start-up** no longer walks `/usr/share/zoneinfo` to read the time zone and opens only the translation of the language in use.

### Fixed

- **Copy progress stuck at 0 % inside one filesystem, and Pause/Cancel acting only at the end of a file**: the copy now runs in 8 MiB blocks (patch 0008). On a 256 MiB file the progress gives 25 samples between 10 % and 90 % (none before), Cancel at about 15 % stops in 8 ms leaving nothing behind, and the speed is unchanged. [copy-progress-same-filesystem.md](fidelity/copy-progress-same-filesystem.md).
- **An open folder deleted by another program closed the window and quit the application** when it was the only tab. Each tab now goes to the nearest existing parent. [folder-removed.md](fidelity/folder-removed.md).
- **A new or renamed item was selected once per column** outside the Details view.
- **AddressSanitizer + UBSan round: 6 findings fixed** (a heap use-after-free when a rename editor was freed inside its own box, an input shield leaked at every file dialog opening, two undefined-behaviour downcasts of widgets being destroyed, two defects in tests). [asan-round.md](fidelity/asan-round.md).
- **QA fixes**: Sort > Type; *Open in Terminal* falls back to another installed terminal emulator; mnemonic underlines in menus appear only after a key press; GLib error texts and the Recycle Bin restore box speak the application's language; Arabic size combos read "48 x 48"; a German and a Japanese string; clicking outside the "Open with" chooser closes it; the empty header area right of the last column has the colour of the sections in the dark theme. [debug6-qa2.md](fidelity/debug6-qa2.md), [header-empty-area.md](fidelity/header-empty-area.md).
- **The application-icon watchers** no longer sit on a directory that does not exist (GIO polled it every 4 s), and the `···` menu is placed before it is shown ([dropdown-first-open.md](fidelity/dropdown-first-open.md); see the limitations).

### Performance

Release build, one CPU core, CPU time, median of 5 runs, folders on tmpfs; before = a development build of 0.2.0 from before the performance work. Full table and method: [perf/release-0.2.0-bench.md](perf/release-0.2.0-bench.md).

| Scenario | Before | After |
|---|---|---|
| Switch to Details in a folder of 50,000 files | 9.41 s | 0.05 s |
| Same, 10,000 files | 1.78 s | 0.02 s |
| Open a folder of 50,000 files in Details | 3.25 s | 2.86 s (not a change beyond the variation) |
| Sort 50,000 by name | 0.70 s | 0.69 s |
| Start-up to an idle window | 0.17 s | 0.16 s (not a change beyond the variation) |

Other measured changes (Debug build, test suite, [live-updates.md](fidelity/live-updates.md)): another program creating 10,000 files at once used to freeze the window for 4,132 ms at worst and now for 149 ms (main-thread CPU 3,022 ms to 289 ms); deleting 10,000 files takes 0.09 s instead of 9.7 s (patches 0007, 0009, 0010).

## Known limitations

Please read these before filing a bug. The limitations of [0.1.0](RELEASE_NOTES_0.1.0.md) still apply unless this list says otherwise, in particular that the optional Windows icon theme is your choice and your risk.

**Platform**

- **X11 only.** Only the xcb platform is shipped and tested; Wayland is not tested.
- **The binary package targets Ubuntu 24.04 / Linux Mint 22 (amd64).** Other distributions build from source.

**Open / Save dialog and portal**

- **The portal was proven only in private sessions.** It was exercised in isolated desktop sessions started by the project's tests, with test clients. It has not been verified on a full everyday desktop session.
- **Firefox, Electron and GTK 4 applications are not tested.** They may or may not use the portal dialog; if one misbehaves, turn the portal off in Preferences.
- **No remote locations in the dialog.** `sftp://`, `smb://` and similar places are not browsable from it. There is no recent-files list and the last folder is not remembered.
- **Two buttons of the Windows dialog are omitted:** the preview pane button and the `?` help button.
- **The Save dialog's file type label** reads "Save as type:" in English and "Tipo:" in Portuguese (as the Windows dialog measured here); other languages show their translation of the Open label.

**Default file manager and file icons**

- **`org.freedesktop.FileManager1` is not implemented.** The default file manager button only changes the application for folders in `mimeapps.list`; "Show in folder" and similar commands of browsers and other programs do not open ExplorerQt, and the confirmation box says so.
- **The application icon is read from the desktop's icon theme when ExplorerQt starts**; changing the system icon theme while it runs does not refresh the icons until the next association event. The application name in the Type column comes from the `.desktop` file in the system's language, not the language chosen in ExplorerQt, and a long name is cut in the dialog's narrow Type column. Whether the Windows File Explorer sorts that column by the displayed text could not be confirmed on the reference machine.

**Live updates and large folders**

- **A picture rewritten by another program within the same second keeps its old thumbnail** (the modification time has a resolution of one second), and `search://` results do not update by themselves.
- **Big bursts are still heavy.** Another program renaming 10,000 files at once leaves the window busy for 5.5-10.3 s of main-thread CPU (Debug build, one core), and creating 10,000 files shows them all after 4.9 s in the test; the window no longer freezes, but it is not fast.
- **Opening, sorting and leaving a folder of 50,000 files were not made faster:** 2.86 s to open it in Details and 2.03 s to leave it in the Release bench; it uses about 5.4 KB of memory per entry (276 MB for 50,000 files, 288 MB still held after leaving it).
- **A folder deleted from outside** takes the tab to the nearest existing parent, which is how the Windows File Explorer is known to behave; this was not measured on the reference machine.

**Interface**

- **The cut-off `···` menu on first opening was never reproduced.** A user reported the drop-down of the command bar cut off the first time it is opened; three rounds of tests (several compositors in private sessions, the Release build, the user's settings) found no difference between the first and second opening, only an intermediate window configuration, which was removed. The real GPU and desktop of the report were not covered. If it still happens, please attach the output of `xwininfo -root -tree` and `xprop -root _NET_WORKAREA` taken while the menu is open ([dropdown-first-open.md](fidelity/dropdown-first-open.md)).
- **Hindi at 150 % text size**: some buttons are tight.
- **The look was measured on one Windows 11 reference machine** (one language, 100 % scale); other desktops' themes, fonts and scales can differ.
- **The translations are machine-generated and unreviewed.** The Interlingue, Kabyle and Luganda translations are partial and show English for what is missing (82 %, 50 % and 27 % translated); in the 49 complete languages 7 of the 1,571 messages still show English; Mapudungun has none. Corrections are welcome ([CONTRIBUTING.md](../CONTRIBUTING.md#translations)).

**Testing**

- **The timing microbenchmark `appicons-dpr-2` is unstable under machine load.** Timing tests were not relaxed to hide it; run them on an idle machine.
- **The sanitizer round covered the memory-heavy and lifetime-heavy tests, not all of them**, and ThreadSanitizer was not run. One 30-minute idle run of an AddressSanitizer build ended by itself between minute 10 and 15 without a report (probably a signal from outside, not confirmed, not reproduced). [asan-round.md](fidelity/asan-round.md), [perf/findings.md](perf/findings.md).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT), the Selawik font (SIL OFL 1.1) and the Tux drawing of the system drive, supplied by the project owner (GPL-2.0-or-later with the project). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
