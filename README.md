<p align="center"><img src="packaging/icons/explorerqt.svg" width="96" height="96" alt="ExplorerQt icon"></p>

# ExplorerQt

**ExplorerQt** is a native Linux file manager that looks and behaves like the Windows 11 File Explorer. It is written in C++ with Qt 6 Widgets and is a fork of [PCManFM-Qt](https://github.com/lxqt/pcmanfm-qt) (LXQt), built on [libfm-qt](https://github.com/lxqt/libfm-qt).

> **Independent project.** ExplorerQt is not affiliated with, sponsored by or endorsed by Microsoft. "Windows" and "Explorer" are trademarks of Microsoft Corporation, used here only to say which look the program imitates. No asset taken from Windows is distributed with it (see [Windows icons](#windows-icons)); the bundled Fluent icons and Selawik font are Microsoft's open-source releases under the MIT and SIL OFL licenses.

**Status:** version **0.8.0**, the twentieth tagged release (0.7.0, 0.6.0, 0.5.0, 0.4.1, 0.4.0, 0.3.6, 0.3.5, 0.3.4, 0.3.3, 0.3.2, 0.3.1, 0.3.0, 0.2.5, 0.2.4, 0.2.3, 0.2.2, 0.2.1, 0.2.0 and 0.1.0 came before it). It works on X11 desktops, but it is a young project with rough edges: read [Known limitations](#known-limitations) before relying on it. Project page: <https://github.com/Grekto-dev/ExplorerQt>

![ExplorerQt, light theme](docs/images/explorerqt-light.png)

| Dark theme with the details pane | Home page |
|---|---|
| ![ExplorerQt, dark theme with the details pane](docs/images/explorerqt-dark-details.png) | ![ExplorerQt Home page](docs/images/explorerqt-home-light.png) |

## Features

- Tabs, an address bar with breadcrumbs, a navigation sidebar, a command bar and context menus laid out like the Windows 11 Explorer. The command bar follows the folder and the selection (for example *Empty Recycle Bin* and *Restore* in the Recycle Bin, *Eject* on removable drives, *Rotate* and *Set as desktop background* on pictures).
- Light and dark themes that follow the desktop setting live, or can be pinned in Preferences.
- Details, list, tiles and icon views with persistent column widths, inline rename, a details pane and a status bar.
- Ctrl + mouse wheel changes the size of the icons, in the steps of Windows 11, and each folder remembers its own ([how it works](docs/fidelity/ctrl-wheel-zoom.md)).
- Column titles that light up under the pointer and filter the Details view by groups, as on Windows 11 ([how it works](docs/fidelity/column-filter.md)).
- The mouse wheel scrolls in the rows of Windows 11, with your own numbers from Preferences, or smoothly as before with one check box ([how it works](docs/fidelity/wheel-scroll.md)).
- A library (Desktop, Downloads, Documents, Pictures, Music, Videos) can be given a name of your own; the folder on disk keeps its name ([how it works](docs/fidelity/libraries.md)).
- **Reset everything…** in Preferences puts every option back to its default, after asking and after saving a copy of the settings ([details](docs/fidelity/reset-defaults.md)).
- Home page (Quick access, Recent, Favorites, Shared) and a This PC page with drives.
- Folders update by themselves when another program creates, renames or deletes files (inotify through GIO; no polling on local folders).
- Files get the icon, and the Type column the name, of the application that opens them by default, as the Windows File Explorer does; thumbnails are kept.
- The Recycle Bin shows the six columns of the Windows one (Name, Original Location, Date Deleted, Size, Item type, Date modified).
- Copy, move and delete dialogs with progress, pause and conflict handling; a Properties window (General, Details, Security).
- A Windows 11 style Open / Save / Select folder dialog, usable from the command line and, optionally, by other applications ([below](#open--save-dialog)).
- Folder Options, a default view for the folders you have not adjusted, and a customizable context menu.
- Everything runs on top of the libfm-qt models (GLib/GIO): mounts, trash, MIME types and the "Open with" list are the desktop's own.
- It does **not** register itself as the default folder handler on its own, does not replace your file manager or desktop session, and installs no services or autostart entries. An opt-in button in Preferences (*Other apps > Default file manager*) can make it the default for folders and put the previous choice back; only while it is the default does it ask for `org.freedesktop.FileManager1` (the service behind "Show in folder" of other programs), never queuing for it and giving it back when it quits. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) lists these isolation limits, and `scripts/check-isolation.py` can verify them on your machine.
- In local folders the search box searches the sub-folders too, by name and by the text of documents; in This PC, Home, the Recycle Bin and network locations it only filters the items shown, by name.

## Install

Binary builds are published on the [Releases](https://github.com/Grekto-dev/ExplorerQt/releases) page, with the SHA-256 of each file in the release notes.

**`.deb` package** (Ubuntu 24.04 / Linux Mint 22, amd64):

```bash
sudo apt install ./explorerqt_0.8.0_amd64.deb
explorerqt
```

The package ships its own Qt 6.8 and a patched libfm-qt under `/opt/explorerqt`, the `/usr/bin/explorerqt` command, a menu entry and an icon. It has no maintainer scripts and does not change any default application.

**Per-user prefix, no root:** build the application, then use `scripts/make-portable-prefix.sh` and `scripts/install-user.sh` as described in [docs/INSTALL.md](docs/INSTALL.md).

Only the X11 (xcb) platform is shipped and tested. Wayland is untested.

If you ran an earlier build under its former name (`win11-explorer-qt`), the first run **copies** (never moves or deletes) its settings and downloaded-icon cache to `~/.config/explorerqt` and `~/.local/share/explorerqt`, once, if the new folders do not exist yet.

## Open / Save dialog

ExplorerQt has its own Windows 11-style Open, Save and Select folder dialog, used by the application itself. It can also be shown on its own for scripts: `explorerqt --file-dialog open|open-multiple|save|folder [--title T] [--dir D] [--name N] [--filter F] [--json] ...` (`--help` lists the options; exit code 0 = chosen, paths on stdout, 1 = cancelled, 2 = usage error; nothing is stored in your profile). It browses local folders only (no sftp/smb, no recent list).

### File chooser portal (optional, off by default)

Other applications that ask the desktop portal for an open/save dialog (Flatpak apps, GTK apps started with `GTK_USE_PORTAL=1`, Qt apps with the `xdgdesktopportal` platform theme) can use ExplorerQt's dialog instead of the GTK one. This is **opt-in and reversible**: the `.deb` only ships an inactive backend (`/opt/explorerqt/libexec/explorerqt-portal`) and two small data files under `/usr/share`; nothing changes until you run `explorerqt-portal --enable`, which writes only `~/.config/xdg-desktop-portal/portals.conf` (a backup of an existing file is kept, `--disable` restores it) and tells you to restart the portal yourself. The same switch is in Preferences, page **Other apps** (*Use this dialog in other apps*), which shows the real state and, when the system files are missing, has an *Install system files* button that asks for your password in the system's own polkit window (`pkexec`; it runs only a fixed system script, reads nothing from your home folder, and asks you to confirm first; the system window cannot prove who asked for it, so type the password only after clicking the button in ExplorerQt), plus the exact command to copy for a terminal. It never runs `sudo`, never turns the option on by itself and never restarts the portal. If ExplorerQt's dialog cannot be shown, the request is handed to the GTK backend. Details, limits and what is not proven: [docs/fidelity/file-dialog-portal.md](docs/fidelity/file-dialog-portal.md).

## Build from source

Requirements: Qt 6.6 or newer, libfm-qt 2.4, lxqt-build-tools 2.4, CMake and Ninja. [docs/BUILDING.md](docs/BUILDING.md) describes the verified development setup; there is no one-step bootstrap for a fresh checkout yet.

```bash
./scripts/build.sh            # RelWithDebInfo; installs into .state/install
./scripts/build.sh Debug      # debugging alternative
./scripts/run.sh              # runs the installed binary (explorerqt)
```

Optionally, `./scripts/install-dev.sh` creates development links (launcher, menu entry, icon) in your user scope (`~/.local`); `--prefix DIR` uses another directory. It does not touch MIME associations, defaults, autostart or system files.

Contributing and the test suite: [CONTRIBUTING.md](CONTRIBUTING.md) and [docs/VERIFICATION.md](docs/VERIFICATION.md).

## Windows icons

The app has two icon themes, chosen in **Preferences > Display** (applied live in every window; stored as `[Appearance] IconTheme=fluent|windows` in `settings.conf`):

- **Fluent** (default): the [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons) by Microsoft, **MIT** licensed and built into the program (notices in `icons/fluent/LICENSE`, `icons/fluent/NOTICE` and [packaging/THIRD_PARTY_NOTICES.md](packaging/THIRD_PARTY_NOTICES.md)).
- **Windows** (optional, three layers per role): **the project's own redrawn icons** (`icons/clean`, hand-drawn SVGs, built into the program and used only by this theme) where they exist; otherwise an icon from the downloaded Hayden package; otherwise Fluent. **Prefer the downloaded icons** in Preferences puts the downloaded ones first. The system drive of this theme is a Tux drawing supplied by the project owner, not the Windows logo.

The Windows icons are property of Microsoft. They are **not part of this software, are not in this repository and are not redistributed in any package.** Only if you choose the Windows theme and accept the notice, the program downloads a small subset (40 `.ico` files) onto your own computer from a third-party repository that declares no license ([HaydenReeve/WindowsIcons](https://github.com/HaydenReeve/WindowsIcons), pinned commit `9442e3e`), over HTTPS, checking the sha256 of every file against a table built into the program. Using them is at your own risk and for personal use. If anything fails, or the validated cache is missing, the whole app stays on Fluent. **Remove downloaded icons** deletes everything. Details, the role-to-file mapping and the known gaps: [docs/fidelity/icon-themes.md](docs/fidelity/icon-themes.md).

## Languages

English is the default language: the app opens in English whatever the system locale is, until you pick another one in **Preferences > Language**. The app ships **52 translations** (49 complete and 3 partial: Interlingue, Kabyle and Luganda show English for the strings not translated yet), **all machine-generated and not reviewed by native speakers**; English (UK) and Portuguese (Brazil) are maintained by hand. The Mapudungun catalogue (`arn`) has no translation yet, so that language is not offered. Mistakes are likely, and corrections are very welcome: see [Translations in CONTRIBUTING.md](CONTRIBUTING.md#translations). Per-language counts: [docs/i18n-translations.md](docs/i18n-translations.md).

## Known limitations

The full list, with the reasons, is in the [0.8.0 release notes](docs/RELEASE_NOTES_0.8.0.md#known-limitations). The ones that matter most:

- X11 only; Wayland is untested.
- Dropping files onto other programs was tested with Google Chrome 159 (Flatpak) and a test target in a nested X server, not with a real mouse in a real desktop session nor with other programs; a drag let go over another program that does not accept it is cancelled after up to 0.5 s (2 s if the program does not answer).
- The translations are machine-generated and unreviewed.
- The file chooser portal was proven only in isolated test sessions, not on a full everyday desktop session; Firefox, Electron and GTK 4 applications are untested.
- "Show in folder" from other programs opens ExplorerQt only after it was made the default file manager, and only when the request reaches it: through the program that owns `org.freedesktop.FileManager1` forwarding it to the default (the Cinnamon desktop does), or by ExplorerQt owning that name while it runs (when the current owner allows it). See [show-items.md](docs/fidelity/show-items.md).
- The look was measured against one Windows 11 reference machine (100 % scale); other desktops' themes and fonts can differ.
- The context menus have the rows of Windows 11 for each place and kind of item, but leave out or adapt the ones that have no working equivalent on Linux (Microsoft Defender, Copilot, Print...). A share of a remote server, the computers of the Network view and the submenus outside a common folder were not measured on Windows. The lists are in [context-menu-matrix.md](docs/fidelity/context-menu-matrix.md).
- Ctrl + mouse wheel was not tried with a real touchpad or high resolution wheel, only with simulated events.
- In the dark theme a filtered column has no mark, as on Windows, unless you turn it on in Preferences.
- Mounting a disk image from its menu needs `gnome-disk-image-mounter`.
- A pinned folder on a mount that does not answer keeps the Open / Save dialog from opening and the application from starting.
- Opening a folder of 50,000 files in Details view costs about 2.9 s of CPU on one core (Release build, files on tmpfs; the measurements are in the [0.2.0 release notes](docs/RELEASE_NOTES_0.2.0.md)).

## Origin and credits

ExplorerQt is a **fork of [PCManFM-Qt](https://github.com/lxqt/pcmanfm-qt) 2.4.1** (LXQt project; authors: Hong Jen Yee (PCMan), the LXQt team, tsujan and many others, see [AUTHORS](AUTHORS)) and uses [libfm-qt](https://github.com/lxqt/libfm-qt) 2.4.0 as its library, with 12 local patches (`patches/libfm-qt/`). This repository keeps the complete upstream git history, so every upstream author keeps their attribution. The upstream README is preserved in [README.upstream.md](README.upstream.md) and the upstream change log in [CHANGELOG](CHANGELOG).

How much of the original code is left was **measured** with `git blame -w -M -C` over the application sources (`pcmanfm/*.cpp|h|ui`); method and full numbers are in [docs/ORIGIN.md](docs/ORIGIN.md) and [docs/origin-stats.json](docs/origin-stats.json), and in the app under *About > Origin and credits* (figures measured at commit `36b340e30f`):

- **86.9 %** of the current application code (79,697 of 91,670 lines) was written after the fork, and 13.1 % of today's lines still come from PCManFM-Qt;
- **68.3 %** of the original PCManFM-Qt 2.4.1 lines (11,973 of 17,542) are still present. The other 31.7 % are gone: 25.2 % (4,422 lines) were in 10 upstream files that were removed whole (PCManFM-Qt's desktop-manager mode, which ExplorerQt never compiled, and its old About page) and 6.6 % (1,156 lines) were removed or rewritten inside files that remain. Earlier versions of this file said 94.6 %, a measurement taken before that dead code and the desktop mode were removed; [docs/ORIGIN.md](docs/ORIGIN.md) explains the drop file by file. ExplorerQt remains a derivative of PCManFM-Qt and the attribution above is unchanged;
- 222 test files with 119,150 lines, 445 CTest entries (364 in a Release configuration, which does not compile the test hooks; upstream had no automated tests at the fork point).

## License

- ExplorerQt: **GPL-2.0-or-later** (GPL v2 text in [LICENSE](LICENSE), like PCManFM-Qt).
- libfm-qt: LGPL-2.1-or-later. Qt 6: LGPL-3.0-only (dynamically linked and replaceable). Fluent UI System Icons: MIT (c) Microsoft. Selawik font: SIL OFL 1.1 (c) Microsoft. Full notices: [packaging/THIRD_PARTY_NOTICES.md](packaging/THIRD_PARTY_NOTICES.md).

## More documentation

[Installation](docs/INSTALL.md) · [Architecture](docs/ARCHITECTURE.md) · [Building](docs/BUILDING.md) · [Verification](docs/VERIFICATION.md) · [Release notes 0.8.0](docs/RELEASE_NOTES_0.8.0.md) ([0.7.0](docs/RELEASE_NOTES_0.7.0.md), [0.6.0](docs/RELEASE_NOTES_0.6.0.md), [0.5.0](docs/RELEASE_NOTES_0.5.0.md), [0.4.1](docs/RELEASE_NOTES_0.4.1.md), [0.4.0](docs/RELEASE_NOTES_0.4.0.md), [0.3.6](docs/RELEASE_NOTES_0.3.6.md), [0.3.5](docs/RELEASE_NOTES_0.3.5.md), [0.3.4](docs/RELEASE_NOTES_0.3.4.md), [0.3.3](docs/RELEASE_NOTES_0.3.3.md), [0.3.2](docs/RELEASE_NOTES_0.3.2.md), [0.3.1](docs/RELEASE_NOTES_0.3.1.md), [0.3.0](docs/RELEASE_NOTES_0.3.0.md), [0.2.5](docs/RELEASE_NOTES_0.2.5.md), [0.2.4](docs/RELEASE_NOTES_0.2.4.md), [0.2.3](docs/RELEASE_NOTES_0.2.3.md), [0.2.2](docs/RELEASE_NOTES_0.2.2.md), [0.2.1](docs/RELEASE_NOTES_0.2.1.md), [0.2.0](docs/RELEASE_NOTES_0.2.0.md), [0.1.0](docs/RELEASE_NOTES_0.1.0.md)) · [Changelog](CHANGELOG.md) · [Security](SECURITY.md) · [Code of conduct](CODE_OF_CONDUCT.md). The notes under `docs/fidelity/` and `docs/perf/` are the project's engineering log (measurements and design decisions).
