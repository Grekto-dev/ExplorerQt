# ExplorerQt 0.1.0 - release notes

First public release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt.

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## Highlights

- The Explorer interface: tabs, breadcrumb address bar, command bar, sidebar, details pane, status bar, Home and This PC pages, Properties, Folder Options.
- Light and dark themes that follow the desktop live.
- Copy, move and delete dialogs with progress, pause and conflict handling.
- Default icons are Fluent UI System Icons (MIT). An optional "Windows" icon theme downloads icons onto your own computer, only after your confirmation (see below).
- English by default (the language is chosen in Preferences), plus 52 translations (4 of them partial; Mapudungun has none yet).
- Does not replace your file manager, does not become the default folder handler, no autostart and no services.
- At the time of this release about 73 % of the application code was new since the fork, and about 95 % of the original PCManFM-Qt lines were still there (method: [ORIGIN.md](ORIGIN.md)). Later versions removed dead code and the unused PCManFM-Qt desktop mode: the current measurement, about 69 % of the original lines still present, is in [ORIGIN.md](ORIGIN.md). The complete upstream history is preserved in this repository.

## Download

Attached to the release:

- `explorerqt_0.1.0_amd64.deb` for Ubuntu 24.04 / Linux Mint 22 (amd64): `sudo apt install ./explorerqt_0.1.0_amd64.deb`
- Source: the repository tag. Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

## Known limitations

Please read these before filing a bug.

- **Early release.** Expect rough edges. Only the Windows 11 build used as the visual reference was compared; other Windows versions may look different.
- **Wayland is not tested.** Only the X11 (xcb) platform plugin is shipped. It may run through XWayland, but this has not been verified.
- **Translations are machine-generated and unreviewed.** All 52 translations (48 complete, 4 partial: Filipino, Interlingue, Kabyle and Luganda, which show English for what is missing) were produced with AI and no native speaker has checked them. Corrections are welcome ([CONTRIBUTING.md](../CONTRIBUTING.md#translations)).
- **Windows icons on demand.** The optional Windows icon theme downloads a small set of `.ico` files from a third-party repository that declares no license. They are property of Microsoft, are not included in the source or the packages, and their use is your choice and your risk. The project's own redrawn icons are drawn by hand and are used by this theme only; their resemblance to Microsoft's art is a legal risk accepted by the project owner. The default Fluent theme has none of this.
- **Not everything in the Windows Explorer exists.** There is no OneDrive or Microsoft account integration and no drive letters. The filter box searches only the open folder (it is not a recursive search).
- **Packaging.** The `.deb` targets Ubuntu 24.04 / Linux Mint 22 on amd64 and needs a glibc and GLib at least as new as those; other distributions and architectures are untested. The package bundles Qt 6.8.3 and ICU 73.
- **Platform.** Opening a file with no associated application ("Open with > other") depends on the system `libmenu-cache3` and its daemon; this path was not exercised on a clean system.

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT) and the Selawik font (SIL OFL 1.1). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md).
