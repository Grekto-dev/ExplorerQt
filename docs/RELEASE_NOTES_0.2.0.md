# ExplorerQt 0.2.0 - release notes

Second release of ExplorerQt, a native Linux file manager with the look and behavior of the Windows 11 File Explorer, forked from PCManFM-Qt 2.4.1 (LXQt) and built on Qt 6 and libfm-qt. The first release is described in [RELEASE_NOTES_0.1.0.md](RELEASE_NOTES_0.1.0.md).

ExplorerQt is an independent project. It is not affiliated with, sponsored by or endorsed by Microsoft; "Windows" and "Explorer" are trademarks of Microsoft Corporation.

## What is new

- **An Open / Save / Select folder dialog in the Windows 11 style.** Breadcrumb address bar, search box, navigation pane, details list, "File name" / "File type" footer, Open/Save and Cancel buttons, an overwrite confirmation whose default answer is No, "Hide folders" in the Save dialog, light and dark themes. It is a `QFileDialog`-compatible class and ExplorerQt uses it for its own file pickers. Sizes and spacing were measured on a Windows 11 dialog; the layout is also checked with larger text, 1.5x and 2x screen scaling, right-to-left languages and long translations (the window grows with the navigation pane in languages whose labels are longer, so the list keeps its width).
- **`explorerqt --file-dialog open|open-multiple|save|folder [options]`.** Shows only the dialog, for scripts and other programs (`--title`, `--dir`, `--name`, `--filter`, `--default-suffix`, `--multiple`, `--print0`, `--json`, ...; `--help` lists them). Exit code 0 = chosen (paths on stdout), 1 = cancelled, 2 = usage error. It writes nothing to your profile, starts no main window and does not use the single-instance service. It speaks the language of the application: `EXPLORERQT_LANG`, else the language saved in Preferences, else the desktop's.
- **An optional file chooser portal, off by default.** `explorerqt-portal` lets applications that use the XDG file chooser portal show this dialog. You turn it on in Preferences > "Outros aplicativos" (or `explorerqt-portal --enable`) and turn it off the same way; it only edits `~/.config/xdg-desktop-portal/portals.conf`. It needs two small data files under `/usr/share`: the `.deb` installs them (inert until you opt in), and a per-user install gets them from a button in Preferences that asks for your password in the system's polkit window (or from one `sudo` command the program prints; the program never runs `sudo` itself). The portal reads its configuration only when it starts, so log out and in (or `systemctl --user restart xdg-desktop-portal`) after changing it. If the dialog cannot be shown, the request is handed to the GTK backend. Details: [INSTALL.md](INSTALL.md).
- **164 new interface strings** (the dialog, its messages and the "Outros aplicativos" page) in 50 languages, written by an AI model. **Nobody has reviewed them.** English (`en`, `en_GB`) is written by the project.

## Download

Attached to the release:

- `explorerqt_0.2.0_amd64.deb` for Ubuntu 24.04 / Linux Mint 22 (amd64): `sudo apt install ./explorerqt_0.2.0_amd64.deb`
- Source: the repository tag. Build instructions: [BUILDING.md](BUILDING.md) and [INSTALL.md](INSTALL.md).

## Known limitations

Please read these before filing a bug. The limitations of [0.1.0](RELEASE_NOTES_0.1.0.md) still apply, in particular: Wayland is not tested, the translations are machine-generated and unreviewed, and the optional Windows icon theme is your choice and your risk.

- **The portal was proven only in a private session.** It was exercised only in isolated desktop sessions started by the project's tests, with test clients. It has not been verified on a full everyday desktop session.
- **Firefox, Electron and GTK 4 applications are not tested.** They may or may not use the portal dialog; if one misbehaves, turn the portal off in Preferences.
- **No remote locations in the dialog.** `sftp://`, `smb://` and similar places are not browsable from the Open/Save dialog. There is no recent-files list and the last folder is not remembered in this release.
- **Two buttons of the Windows dialog are omitted:** the preview pane button and the `?` help button.
- **The Save dialog's file type label** reads "Save as type:" in English and "Tipo:" in Portuguese (as the Windows dialog measured here); other languages show their translation of the Open label until a translation of the Save label exists.
- **The translations of the new strings are unreviewed.** A language whose translation is partial (Filipino, Interlingue, Kabyle, Luganda) shows English for what is missing; Mapudungun has none. Corrections are welcome ([CONTRIBUTING.md](../CONTRIBUTING.md#translations)).

## Licenses and attribution

ExplorerQt is GPL-2.0-or-later. It includes code from PCManFM-Qt (LXQt, GPL-2.0-or-later) by Hong Jen Yee (PCMan), the LXQt team, tsujan and many contributors (see [AUTHORS](../AUTHORS)), and links libfm-qt (LGPL-2.1-or-later) and Qt 6 (LGPL-3.0). Bundled: Fluent UI System Icons (MIT) and the Selawik font (SIL OFL 1.1). Full notices: [THIRD_PARTY_NOTICES.md](../packaging/THIRD_PARTY_NOTICES.md). How much of the code is original: [ORIGIN.md](ORIGIN.md).
