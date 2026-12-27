# ExplorerQt: architecture and reference

## Scope

ExplorerQt is a real fork of `lxqt/pcmanfm-qt`, based on tag **2.4.1** (`39f315d3d375c73af92e2c5c855373ad142fb38e`). It is neither a web interface nor a new file manager with `QFileSystemModel` replacing the existing engine: Qt 6 and `libfm-qt` keep the pages, history, models, clipboard and file operations, and the Explorer interface is built on top of them in `pcmanfm/`. How much of the original code survives, measured with `git blame`, is in [ORIGIN.md](ORIGIN.md).

The executable is `explorerqt` (package, desktop entry and D-Bus name `explorerqt` / `org.grekto.ExplorerQt`). The name does not imply any affiliation with Microsoft or LXQt. The interface code is the project's own; the default icons are the MIT glyphs of the open-source `microsoft/fluentui-system-icons` repository (third-party; see "Fluent icons" below). No Windows font, icon, library, brand image or other proprietary resource is extracted or distributed.

## Fluent icons

* Origin: `microsoft/fluentui-system-icons` tag 1.1.346, commit `67e6dec1ee956af3ab4c746a2b3bb6a2e5520a44`, MIT license (c) Microsoft Corporation. The SVGs are in `icons/fluent/svg/` (unmodified copies); the hashes and origin of every file are in `icons/fluent/manifest.json`, the license text in `icons/fluent/LICENSE`, the notice in `icons/fluent/NOTICE`. `scripts/fetch_fluent_icons.py` downloads and verifies them (fixed URL and SHA; `--check` is offline).
* Ours: `icons/fluent/mapping.json` (usage name plus freedesktop aliases to file, with `approximate`/`reason` where Fluent has no exact glyph), `icons/fluent/palette.json` (color per category, light and dark) and `scripts/build_fluent_theme.py`, which deterministically generates the `win11-fluent` and `win11-fluent-dark` themes (the #212121 fill is replaced by the palette color).
* CMake generates the themes at configure time and embeds them in the `fluent_icons` Qt resource; `Application::init()` registers the resource and sets the theme (and fallback) before any view is created, inside the process only (the user's theme settings are not touched). `ExplorerIcons` resolves the chrome's usage names to those SVGs; `ThemedSvgEngine` picks the light or dark variant, produces the Disabled state at 0.36 opacity and implements `scaledPixmap()`.

## Windows icon theme (optional)

Selected in Preferences (`[Appearance] IconTheme=fluent|windows`). Per role: the project's own redrawn SVGs (`icons/clean`, a Qt resource used only by this theme), else an icon from the Hayden package downloaded on demand after a notice (HTTPS, pinned commit, sha256 table in `pcmanfm/data/windows-icons-manifest.json`; stored in `~/.local/share/explorerqt/icons-windows`), else Fluent; `PreferDownloadedIcons=true` swaps the first two. The Windows icons are never in the repository or the packages. Role-to-source mapping, legal notes and gaps: [fidelity/icon-themes.md](fidelity/icon-themes.md), [fidelity/icons-clean.md](fidelity/icons-clean.md).

## Isolation limits

- The file manager already configured on the system stays the default handler of `inode/directory`.
- ExplorerQt never queues for `org.freedesktop.FileManager1` and installs no activation file for it. It asks for the name (replace, allow replacement, no queue) only while the user has made it the default for folders, and gives it back when it quits ([fidelity/show-items.md](fidelity/show-items.md)).
- It installs no autostart entry, no generic D-Bus activation and no MIME associations.
- Its settings and single-instance service have their own names (`~/.config/explorerqt`, `org.grekto.ExplorerQt`).
- The desktop backend, wallpaper changes, session daemon, automounting and autorun of the upstream project are not part of this application.
- No `gsettings set`, no applet changes, no Win+E shortcut, no replacement of system package files.
- Tests that write use their own temporary folders and never touch personal data.

`scripts/check-isolation.py` records and verifies local metadata, including the owner of the FileManager1 service, the folder handler, active applets, the default file manager's desktop-icon settings and hashes of MIME association files. The real baseline lives in `.state/`, which Git ignores (do not overwrite an existing baseline).

## Visual reference

The look was measured against one Windows 11 installation (Explorer in Portuguese, `DisplayVersion=26H2`, build `26300.9711`), observed on 2026-10-30. It is the project's specific reference, not a claim about every stable Windows 11 release. Measured on a 1104x642 window crop:

| Region | Height |
|---|---:|
| Tabs and window controls | 40 px |
| Back, forward, up, refresh, address, search | 49 px |
| New, operations, Sort, View, more | 47 px |
| Status bar | 24 px |

Sampled colors (light theme):

| Surface | Color |
|---|---|
| Inactive tab background | `#e8e8e8` |
| Navigation | `#f8f8f8` |
| Address field | `#fdfdfd` |
| Commands, content, sidebar, status | `#ffffff` |
| Horizontal divider | `#d6d6d6` |

Reference captures are never used as application resources.

## Address bar clipping

The bar uses the real `PathBar` segments. If the viewport limit cuts an ancestor, a visible and clickable fragment can remain after the ellipsis; the menu includes that ancestor, and no mask removes the clickable area without removing the widget from the focus chain. The keyboard test checks that Tab reveals the segment and Space navigates; this is not the same as an accessibility audit with a screen reader.

In RTL, the interface layer converts the viewport's physical offset to the logical scroll direction. This fixes revealing the active segment after the path/layout update of libfm-qt, without changing its backend. A segment wider than the viewport still needs scrolling to read the rest. The menu is closed if the position, visible area or direction used to open it become stale, even without a change in the scroll bar value.

## Not implemented

ExplorerQt does not simulate OneDrive or a Microsoft account, or drive letters; the filter box searches only the open folder. Wayland is untested. Each milestone must compile, open and have its controls actually exercised: a good-looking screenshot does not prove that copying, renaming or navigating works (see [VERIFICATION.md](VERIFICATION.md)).
