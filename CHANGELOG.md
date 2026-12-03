# Changelog

All notable changes to ExplorerQt are listed here. ExplorerQt is a fork of PCManFM-Qt 2.4.1; the change log of the upstream project up to that point is kept unchanged in [CHANGELOG](CHANGELOG).

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses [Semantic Versioning](https://semver.org/).

## [Unreleased]

## [0.2.0] - 2026-11-30

Second release: a Windows 11 style Open / Save dialog, usable by other programs.

### Added

- **Open / Save / Select folder dialog in the Windows 11 style** (phase 1, `ExplorerFileDialog`, a `QFileDialog`-compatible class). Navigation bar with breadcrumbs and an address box, search box, navigation pane, details list, "File name" / "Type" footer with the Open/Save and Cancel buttons, an overwrite confirmation whose default answer is No, light and dark themes, and layouts checked with larger text, 1.5x/2x screen scaling and long translations. ExplorerQt uses it for its own file pickers. It does not browse remote locations (sftp/smb), keep a recent list or remember the last folder in this phase.
- **`explorerqt --file-dialog open|open-multiple|save|folder [options]`**: shows the dialog on its own, without opening a file manager window, for scripts and other programs (`--title`, `--dir`, `--name`, `--filter`, `--default-suffix`, `--multiple`, `--print0`, `--json`, ...; `--help` lists them). Exit code 0 = chosen (paths on stdout), 1 = cancelled, 2 = usage error. Nothing is written to the profile. The language is the application's: `EXPLORERQT_LANG`, else the language saved in the profile (Preferences > Language), else the desktop's.
- **Optional file chooser portal** (`explorerqt-portal`, off by default): lets Flatpak apps, GTK apps with `GTK_USE_PORTAL=1` and Qt apps using the portal theme show this dialog. It is opt-in and reversible: Preferences > "Outros aplicativos" (or `explorerqt-portal --enable`/`--disable`) edits only `~/.config/xdg-desktop-portal/portals.conf`. It needs **two data files under `/usr/share`** (`xdg-desktop-portal/portals/explorerqt.portal` and `dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service`): the `.deb` installs them, a per-user prefix needs one `sudo` from you (the program prints the command and never runs `sudo`). **Restart your session** (or `systemctl --user restart xdg-desktop-portal`) afterwards, because the portal reads its configuration at start only. If the dialog cannot be shown, the request is handed to the GTK backend. See [docs/INSTALL.md](docs/INSTALL.md).
- **164 new interface strings** (the dialog, its messages and the "Outros aplicativos" page) translated by AI into 50 languages. **Nobody has reviewed these translations**, like the rest of the machine-generated ones (see the 0.1.0 notes); English (`en`, `en_GB`) is written by the project. A language whose translation is partial still shows English for what is missing; Mapudungun (`arn`) still has none.

### Known limitations

See [docs/RELEASE_NOTES_0.2.0.md](docs/RELEASE_NOTES_0.2.0.md).

## [0.1.0] - 2026-11-29

First public release. Forked from PCManFM-Qt 2.4.1 (see [docs/ORIGIN.md](docs/ORIGIN.md) for how much of the code is original and how much is new).

### Added

- **Windows 11 Explorer interface** on Qt 6 Widgets: tabs with a title bar, address bar with breadcrumbs and a drop-down of sibling folders, search/filter box, command bar (New, cut, copy, paste, rename, share, delete, Sort, View, More), navigation sidebar with pinned folders, status bar with item and selection counts.
- **Light and dark themes** that follow the desktop setting live, or can be pinned in Preferences. Colors, spacing, hover states, scroll bars, focus rings and window corners were measured against a Windows 11 reference.
- **Views**: details (resizable, sortable columns whose widths persist per folder and globally), list, tiles, and four icon sizes; inline rename; a details pane.
- **Home page** (Quick access, Recent, Favorites, Shared) and a **This PC page** with drives and display modes.
- **Copy, move and delete dialogs** with progress, a speed graph, pause/resume, conflict resolution and clear error messages, built on a patched libfm-qt (10 local patches, `patches/libfm-qt/`).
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

[0.2.0]: https://github.com/Grekto-dev/ExplorerQt/releases/tag/v0.2.0
[0.1.0]: https://github.com/Grekto-dev/ExplorerQt/releases/tag/v0.1.0
