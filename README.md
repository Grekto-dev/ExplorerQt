# ExplorerQt

**ExplorerQt** is a native Linux file manager that looks and behaves like the Windows 11 File Explorer. It is written in C++ with Qt 6 Widgets and is a fork of [PCManFM-Qt](https://github.com/lxqt/pcmanfm-qt) (LXQt), built on [libfm-qt](https://github.com/lxqt/libfm-qt).

> **Independent project.** ExplorerQt is not affiliated with, sponsored by or endorsed by Microsoft. "Windows" and "Explorer" are trademarks of Microsoft Corporation, used here only to say which look the program imitates. No asset taken from Windows is distributed with it (see [Windows icons](#windows-icons)); the bundled Fluent icons and Selawik font are Microsoft's open-source releases under the MIT and SIL OFL licenses.

Current version: **0.2.0** (0.1.0 was the first public release). Project page: <https://github.com/Grekto-dev/ExplorerQt>

![ExplorerQt, light theme](docs/images/explorerqt-light.png)

| Dark theme with the details pane | Home page |
|---|---|
| ![ExplorerQt, dark theme with the details pane](docs/images/explorerqt-dark-details.png) | ![ExplorerQt Home page](docs/images/explorerqt-home-light.png) |

## Features

- Tabs, an address bar with breadcrumbs, a navigation sidebar, a command bar and context menus laid out like the Windows 11 Explorer.
- Light and dark themes that follow the desktop setting live, or can be pinned in Preferences.
- Details, list, tiles and icon views with persistent column widths, inline rename, a details pane and a status bar.
- Home page (Quick access, Recent, Favorites, Shared) and a This PC page with drives.
- Copy, move and delete dialogs with progress, pause and conflict handling; a Properties window (General, Details, Security).
- Folder Options and a customizable context menu.
- Everything runs on top of the libfm-qt models (GLib/GIO): mounts, trash, MIME types and the "Open with" list are the desktop's own.
- It does **not** register itself as the default folder handler, does not replace your file manager or desktop session, and installs no services or autostart entries. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) lists these isolation limits, and `scripts/check-isolation.py` can verify them on your machine.
- The filter box searches the open folder only (it is not a recursive search).

## Install

Binary builds are published on the [Releases](https://github.com/Grekto-dev/ExplorerQt/releases) page.

**`.deb` package** (Ubuntu 24.04 / Linux Mint 22, amd64):

```bash
sudo apt install ./explorerqt_0.2.0_amd64.deb
explorerqt
```

The package ships its own Qt 6.8 and a patched libfm-qt under `/opt/explorerqt`, the `/usr/bin/explorerqt` command, a menu entry and an icon.

**Per-user prefix, no root:** build the application, then use `scripts/make-portable-prefix.sh` and `scripts/install-user.sh` as described in [docs/INSTALL.md](docs/INSTALL.md).

Only the X11 (xcb) platform is shipped and tested. Wayland is untested.

If you ran an earlier build under its former name (`win11-explorer-qt`), the first run **copies** (never moves or deletes) its settings and downloaded-icon cache to `~/.config/explorerqt` and `~/.local/share/explorerqt`, once, if the new folders do not exist yet.

## Open / Save dialog

ExplorerQt has its own Windows 11-style Open, Save and Select folder dialog, used by the application itself. It can also be shown on its own for scripts: `explorerqt --file-dialog open|open-multiple|save|folder [--title T] [--dir D] [--name N] [--filter F] [--json] ...` (`--help` lists the options; exit code 0 = chosen, paths on stdout, 1 = cancelled, 2 = usage error; nothing is stored). Phase 1 browses local folders only (no sftp/smb, no recent list).

## File chooser portal (optional, off by default)

Other applications that ask the desktop portal for an open/save dialog (Flatpak apps, GTK apps started with `GTK_USE_PORTAL=1`, Qt apps with the `xdgdesktopportal` platform theme) can use ExplorerQt's dialog instead of the GTK one. This is **opt-in and reversible**: the `.deb` only ships an inactive backend (`/opt/explorerqt/libexec/explorerqt-portal`) and two small data files under `/usr/share`; nothing changes until you run `explorerqt-portal --enable`, which writes only `~/.config/xdg-desktop-portal/portals.conf` (a backup of an existing file is kept, `--disable` restores it) and tells you to restart the portal yourself. The same switch is in Preferences, page "Outros aplicativos" ("Usar este diálogo em outros aplicativos"), which shows the real state and, when the system files are missing, has an "Instalar arquivos do sistema" button that asks for your password in the system's own polkit window (`pkexec`; it runs only a fixed system script, reads nothing from your home folder, and asks you to confirm first; the system window cannot prove who asked for it, so type the password only after clicking the button in ExplorerQt), plus the exact command to copy for a terminal. It never runs `sudo`, never turns the option on by itself and never restarts the portal. If ExplorerQt's dialog cannot be shown, the request is handed to the GTK backend. Details, limits and what is not proven: [docs/fidelity/file-dialog-portal.md](docs/fidelity/file-dialog-portal.md) (Portuguese).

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

The app has two icon themes, chosen in **Preferences** and in **Folder Options > General** (applied live in every window; stored as `[Appearance] IconTheme=fluent|windows` in `settings.conf`):

- **Fluent** (default): the [Fluent UI System Icons](https://github.com/microsoft/fluentui-system-icons) by Microsoft, **MIT** licensed and built into the program (notices in `icons/fluent/LICENSE`, `icons/fluent/NOTICE` and [packaging/THIRD_PARTY_NOTICES.md](packaging/THIRD_PARTY_NOTICES.md)).
- **Windows** (optional, three layers per role): an icon from the downloaded Hayden package where one exists; otherwise **the project's own redrawn icons** (`icons/clean`, hand-drawn SVGs, built into the program and used only by this theme); otherwise Fluent.

The Windows icons are property of Microsoft. They are **not part of this software, are not in this repository and are not redistributed in any package.** Only if you choose the Windows theme and accept the notice, the program downloads a small subset (about 40 `.ico` files) onto your own computer from a third-party repository that declares no license ([HaydenReeve/WindowsIcons](https://github.com/HaydenReeve/WindowsIcons), pinned commit `9442e3e`), over HTTPS, checking the sha256 of every file against a table built into the program. Using them is at your own risk and for personal use. If anything fails, or the validated cache is missing, the whole app stays on Fluent. **Remove downloaded icons** deletes everything. Details, the role-to-file mapping and the known gaps: [docs/fidelity/icon-themes.md](docs/fidelity/icon-themes.md).

## Languages

English is the default language (the app opens in English whatever the system locale is; pick another in **Preferences > Language**). The app ships **52 translations** (48 complete and 4 partial: Filipino, Interlingue, Kabyle and Luganda show English for the strings not translated yet), **all machine-generated and not reviewed by native speakers**; English (UK) and Portuguese (Brazil) are maintained by hand. The Mapudungun catalogue (`arn`) has no translation yet, so that language is not offered. Mistakes are likely, and corrections are very welcome: see [Translations in CONTRIBUTING.md](CONTRIBUTING.md#translations).

## Origin and credits

ExplorerQt is a **fork of [PCManFM-Qt](https://github.com/lxqt/pcmanfm-qt) 2.4.1** (LXQt project; authors: Hong Jen Yee (PCMan), the LXQt team, tsujan and many others, see [AUTHORS](AUTHORS)) and uses [libfm-qt](https://github.com/lxqt/libfm-qt) 2.4.0 as its library, with 10 local patches (`patches/libfm-qt/`). This repository keeps the complete upstream git history, so every upstream author keeps their attribution. The upstream README is preserved in [README.upstream.md](README.upstream.md) and the upstream change log in [CHANGELOG](CHANGELOG).

How much of the original code is left was **measured** with `git blame -w -M -C` over the application sources (`pcmanfm/*.cpp|h|ui`); method and full numbers are in [docs/ORIGIN.md](docs/ORIGIN.md) and [docs/origin-stats.json](docs/origin-stats.json), and in the app under *About > Origin and credits* (figures measured at commit `9e57d33326`):

- **82.4 %** of the current application code (56,584 of 68,711 lines) was written after the fork, and 17.6 % of today's lines still come from PCManFM-Qt;
- **69.1 %** of the original PCManFM-Qt 2.4.1 lines (12,127 of 17,542) are still present. The other 30.9 % are gone: 25.2 % (4,422 lines) were in 10 upstream files that were removed whole (PCManFM-Qt's desktop-manager mode, which ExplorerQt never compiled, and its old About page) and 5.7 % (1,002 lines) were removed or rewritten inside files that remain. Earlier versions of this file said 94.6 %, a measurement taken before that dead code and the desktop mode were removed; [docs/ORIGIN.md](docs/ORIGIN.md) explains the drop file by file. ExplorerQt remains a derivative of PCManFM-Qt and the attribution above is unchanged;
- 174 test files with 85,670 lines, 348 CTest entries (upstream had no automated tests at the fork point).

## License

- ExplorerQt: **GPL-2.0-or-later** (GPL v2 text in [LICENSE](LICENSE), like PCManFM-Qt).
- libfm-qt: LGPL-2.1-or-later. Qt 6: LGPL-3.0-only (dynamically linked and replaceable). Fluent UI System Icons: MIT (c) Microsoft. Selawik font: SIL OFL 1.1 (c) Microsoft. Full notices: [packaging/THIRD_PARTY_NOTICES.md](packaging/THIRD_PARTY_NOTICES.md).

## More documentation

[Installation](docs/INSTALL.md) · [Architecture](docs/ARCHITECTURE.md) · [Building](docs/BUILDING.md) · [Verification](docs/VERIFICATION.md) · [Release notes 0.2.0](docs/RELEASE_NOTES_0.2.0.md) ([0.1.0](docs/RELEASE_NOTES_0.1.0.md)) · [Changelog](CHANGELOG.md) · [Security](SECURITY.md) · [Code of conduct](CODE_OF_CONDUCT.md). The notes under `docs/fidelity/` are the project's engineering log (measurements and design decisions, mostly in Brazilian Portuguese).
