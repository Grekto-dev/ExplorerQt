# Installing ExplorerQt

ExplorerQt installs in one of two ways: the `.deb` package (system-wide, needs root) or a **relocatable per-user prefix** (default `~/.local/opt/explorerqt/`, no root). Both are independent of the development tree (`.deps/`, `.state/`). The menu entry and the `explorerqt` command point at the installed copy.

## Install the `.deb` (Ubuntu 24.04 / Linux Mint 22, amd64)

Download `explorerqt_0.2.0_amd64.deb` from the [Releases](https://github.com/Grekto-dev/ExplorerQt/releases) page and run:

```bash
sudo apt install ./explorerqt_0.2.0_amd64.deb
```

The package puts the application in `/opt/explorerqt/`, a link at `/usr/bin/explorerqt`, a desktop entry (`Exec=/opt/explorerqt/bin/...`) and the icon in `/usr/share/icons`. It has no maintainer scripts: no `update-alternatives`, no default MIME handler, no autostart. License texts are in `/usr/share/doc/explorerqt/` together with a Debian-format `copyright`.

The `Version:` field is `1:0.2.0`: the epoch `1:` is permanent, so later versions keep ordering above any earlier package build; the file name has no epoch. `EXPLORERQT_VERSION` in `CMakeLists.txt` is the single source of the version (About page, `--version`, man page and package). A pre-release such as `0.2.0-preview.1` becomes `0.2.0~preview.1` in the package so that it sorts before `0.2.0`.

To build the `.deb` yourself from an existing build:

```bash
./scripts/make-deb.sh --prefix "$HOME/.local/opt/explorerqt" --out .state/deb [--without-debug]
```

(about 53 MiB with debug symbols). `Depends:` is explicit and checked by `tests/deb_completeness.py` against the ELF files; the `libc6` and `libstdc++6` floors are derived from the symbols the binaries need (`scripts/elf_requirements.py`). The `.deb` does not carry its own `libmenu-cache`; it uses the system `libmenu-cache3` and its daemon.

## Build requirements (the machine that assembles the prefix)

- A finished `./scripts/build.sh RelWithDebInfo` (see [BUILDING.md](BUILDING.md)).
- `python3`, `ldd`, `readelf`, `objdump`, `objcopy`, `strip` (binutils), `dpkg-deb` (only for the `.deb`), `desktop-file-utils` (`update-desktop-database`, `desktop-file-validate`); `unshare` (util-linux) and `strace` are optional and used by the relocation proof.
- **`patchelf`**: the assembler uses the system `patchelf` if it is in `/usr/bin` or `/bin` (the caller's `PATH` is not consulted; `sudo apt install patchelf`; Ubuntu 24.04 / Mint 22 ship 0.18.0) and records its path, version and sha256 in `BUNDLED.txt`. Without it, it installs the pinned `patchelf==0.19.3.0` (manylinux x86_64 wheel, hash-checked via `uv pip install --require-hashes -r scripts/requirements-packaging.txt`) into `.state/tools/`; that needs `uv` and the network the first time. Offline: install patchelf with apt, or copy a verified binary to `.state/tools/patchelf-0.19.3.0/bin/patchelf`. Nothing is downloaded when the application runs.

## Per-user prefix step by step

```bash
# 1) optimized build (RelWithDebInfo; the libfm-qt overlay is optimized too)
./scripts/build.sh RelWithDebInfo
# 2) assemble the prefix (writes ONLY into the chosen prefix; about 1 s)
./scripts/make-portable-prefix.sh --prefix "$HOME/.local/opt/explorerqt"
# 3) prove the prefix is relocatable (copies it to a path with spaces/accents, env -i, temporary HOME,
#    offscreen, a poisoned LD_LIBRARY_PATH, the dev tree AND the original prefix hidden by tmpfs in a
#    `unshare -rm` mount namespace; any sight of the original prefix in maps/LD_DEBUG/strace fails)
./scripts/verify-relocation.py "$HOME/.local/opt/explorerqt"
#    optional real xcb run (the caller starts its own Xephyr; the script refuses :0/:1 and checks the
#    socket owners):
./scripts/verify-xcb.sh "$HOME/.local/opt/explorerqt" :27
# 4) user shortcut (idempotent; --dry-run shows what it would do; --uninstall removes it)
./scripts/install-user.sh --prefix "$HOME/.local/opt/explorerqt" --dry-run
./scripts/install-user.sh --prefix "$HOME/.local/opt/explorerqt"
```

`install-user.sh` creates exactly three files: `~/.local/bin/explorerqt` (a link to the prefix wrapper), `~/.local/share/applications/explorerqt.desktop` (a real file with an absolute, quoted and escaped `Exec=`) and `~/.local/share/icons/hicolor/scalable/apps/explorerqt.svg`. It refuses to overwrite files that are not its own, validates everything before writing, and `--uninstall` removes only what it recognizes. It runs only `update-desktop-database -q ~/.local/share/applications` (`--no-desktop-db` skips it), which GLib/GTK need to list the app in "Open with". It never runs `xdg-mime` and never touches `mimeapps.list`, autostart or your session's file manager (the only thing that ever writes `mimeapps.list` is the button *Preferences > Outros aplicativos > Gerenciador de arquivos padrão*, which you press yourself and which can put the previous default back: `docs/fidelity/default-file-manager.md`). The desktop entry declares `MimeType=inode/directory;` only so the app appears in "Open with"; it does **not** become the default. If `mimeapps.list` has no explicit default, the order of the cache may elect this app for `inode/directory`; check your desktop's default after installing. There is a "New window" action (`-n`).

**Updating** = repeat steps 1-2. `make-portable-prefix.sh` assembles the new prefix in a sibling directory (`.<name>.new.<pid>`), self-verifies it, and only then swaps it in with `rename` (the old one becomes `.<name>.prev` and is removed at the end); if any step fails, the prefix in use stays intact. **Close the app before updating**: the old prefix is deleted at the end and a running instance would lose the plugins and translations it loads on demand. **Swap window**: the swap is two consecutive `rename` calls, so for a few milliseconds the prefix path does not exist; if the process is killed exactly then (SIGKILL, power loss), only `.<name>.prev` (and `.<name>.new.<pid>`) exist. **Recovery**: `mv .<name>.prev <name>` (back to the previous prefix) or `mv .<name>.new.<pid> <name>` (if the self-verification had already passed); the next `make-portable-prefix.sh` also reverts an orphan `.prev` by itself and removes `.new.<pid>` of dead processes. A `.prev` is deleted only if it carries a valid `.explorerqt-prefix` marker. The script replaces only a directory with a valid marker, resolves the destination physically (symlinks) and refuses a destination in or containing `.deps`, `.state`, `.git`, the repository, the install dir or the overlay.

## File chooser portal (optional)

The `.deb` installs `libexec/explorerqt-portal` plus two inert data files (`/usr/share/xdg-desktop-portal/portals/explorerqt.portal` and `/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service`). They change nothing by themselves. To let other applications use ExplorerQt's open/save dialog through the desktop portal:

```bash
/opt/explorerqt/libexec/explorerqt-portal --status     # what would be written, and whether the system files are complete
/opt/explorerqt/libexec/explorerqt-portal --enable     # writes only ~/.config/xdg-desktop-portal/portals.conf (existing file backed up)
systemctl --user restart xdg-desktop-portal             # or log out and in: the portal reads its configuration at start only
/opt/explorerqt/libexec/explorerqt-portal --disable    # undo (then restart the portal again)
```

For a per-user prefix the two data files must be copied by an administrator once. Easiest: Preferences > "Outros aplicativos" > "Instalar arquivos do sistema" asks for your password in the system's polkit window (`pkexec`; one password; it runs only `/usr/bin/sh` with a fixed script that generates the two files itself, as root, from texts it carries and checks the destinations again, or a second fixed script for "Remover arquivos do sistema"; it reads no file of yours and never runs anything from `~/.local/opt`; the system window shows the command but cannot prove who asked for it, so type the password only after clicking the button in ExplorerQt's own window; the two files are for every user of the computer and point to this installation). The same thing from a terminal: `~/.local/opt/explorerqt/current/share/explorerqt/portal/portal-system-files.sh install --prefix ~/.local/opt/explorerqt/current` prints the exact `sudo` commands and asks before running them (`remove` undoes it); the page also shows that command with a copy button and uses it as the fallback when there is no polkit agent. The page does the enable/disable too and updates itself after the install. The program never restarts the portal and refuses to edit a `portals.conf` that somebody else changed after it wrote it. Design, limits and what is unproven: [fidelity/file-dialog-portal.md](fidelity/file-dialog-portal.md) (Portuguese).

## Prefix layout

```
bin/explorerqt        sh wrapper (finds itself, strips QT_PLUGIN_PATH/QT_QPA_PLATFORM_PLUGIN_PATH, runs libexec/ with -style Fusion)
libexec/explorerqt    ELF (DT_RPATH $ORIGIN/../lib) + qt.conf (Prefix=.., Plugins=plugins, Libraries=lib)
libexec/explorerqt-portal   ELF, the optional file chooser portal backend and its opt-in command line (see "File chooser portal")
lib/                  private libfm-qt6 (overlay with cooperative pause; its data in share/libfm-qt6 next to lib/), Qt 6.8.3
                      (Core DBus Gui Network Svg Widgets XcbQpa), ICU 73, libmenu-cache.so.3 (user prefix only), all with DT_RPATH $ORIGIN
lib/debug/*.debug     separate symbols (binaries are stripped with .gnu_debuglink)
plugins/              platforms (xcb, offscreen, minimal), xcbglintegrations, platformthemes (gtk3, xdg-portal), imageformats, iconengines, tls, platforminputcontexts
share/                desktop template, icon, translations, licenses, BUNDLED.txt (exact list of bundled vs system libraries)
```

`lib/debug` is not a default gdb path: use `set debug-file-directory <prefix>/lib/debug` (and `set substitute-path` if needed). You can delete `lib/debug` with no effect other than losing symbols.

No `LD_LIBRARY_PATH`, `QT_PLUGIN_PATH` or `QT_STYLE_OVERRIDE` is exported: the bundled libraries are found through **DT_RPATH** (`patchelf --force-rpath`, which beats an inherited `LD_LIBRARY_PATH`) and `qt.conf`. Limit: an `LD_LIBRARY_PATH` with a development glib/sysroot can still shadow system libraries that are NOT bundled (measured: 6 libraries; `verify-relocation.py` records them). The wrapper strips the two Qt plugin variables so the bundled Qt 6.8 never loads plugins of another Qt; programs the explorer launches do not inherit any variable of the app (proven by `verify-relocation.py`, which starts the app with a poisoned environment and reads `/proc/<pid>/environ`).

## First run after the rename: settings migration

Earlier builds were called `win11-explorer-qt`. The package, binary (`explorerqt`), desktop entry (`explorerqt.desktop`), window class (`StartupWMClass=explorerqt`), D-Bus name (`org.grekto.ExplorerQt`) and data folders changed; **an old installation, if present, is not touched** (both can coexist; remove the old one whenever you like: `apt remove win11-explorer-qt`, or `install-user.sh --uninstall` from the old prefix).

On the **first run** of `explorerqt`, if `~/.config/explorerqt` does not exist and `~/.config/win11-explorer-qt` does, the old contents (all profiles, and `Grekto/win11-explorer-qt/transfer-dialog.conf`) are **copied** to `~/.config/explorerqt`; likewise `~/.local/share/Grekto/win11-explorer-qt` (the cache of already downloaded Windows icons) becomes `~/.local/share/explorerqt`. Rules: it never moves, changes or deletes the old data; never overwrites; does not follow symlinks; keeps each file's permissions (`home.conf` stays 0600); copies into a temporary sibling and renames it at the end (a crash never leaves a half-made folder); it is idempotent. Thumbnail and menu-icon caches in `~/.cache` are rebuilt, not copied. Code: `pcmanfm/explorerlegacymigration.*`; test: CTest `legacy-migration`.

## Icons: Fluent (default) and Windows (optional)

The package carries only the **Fluent** icons (MIT). The "Windows" theme in Preferences downloads, **onto the user's computer and only after a notice the user accepts**, about 40 `.ico` files from the third-party repository HaydenReeve/WindowsIcons (HTTPS, pinned commit, sha256 of each file checked) into `~/.local/share/explorerqt/icons-windows`. No Windows icon is part of the package, and "Remove downloaded icons" (or deleting that folder) returns to Fluent. The network is used only for this download (no telemetry); HTTPS uses the system OpenSSL through the prefix's `plugins/tls`. Details and notices: `docs/fidelity/icon-themes.md` and `packaging/THIRD_PARTY_NOTICES.md`.

## Licenses and notices (redistribution)

The prefix and the `.deb` redistribute Qt 6.8.3 (LGPL-3.0/GPL-3.0), ICU 73.2, a patched libfm-qt (LGPL-2.1+) and, in the user prefix, `libmenu-cache.so.3`. The license texts, `THIRD_PARTY_NOTICES.md` (components, versions, the Qt source URL, the source offer and the **replace/relink note**: the libraries are replaceable `.so` files in `lib/`) are installed under `share/doc/explorerqt/` (prefix) and `/usr/share/doc/explorerqt/` (`.deb`); the assembler and `make-deb.sh` refuse to run without them. The Qt and ICU binaries are the official ones with only the RPATH changed by patchelf.

## What comes from the system

Resolved by the host loader (full list in `share/explorerqt/BUNDLED.txt`): glibc 2.39 or newer (built on Linux Mint 22 / Ubuntu 24.04), libstdc++/libgcc, **GLib/GIO/GObject 2.80** (older versions are untested), libxkbcommon, libxcb-* (including `libxcb-cursor0`, which Qt 6.5+ needs for xcb), X11/GL/EGL, fontconfig/freetype/harfbuzz, GTK3 (only for the `qgtk3` theme plugin), libdbus, libpng/jpeg/zlib. Bundled: Qt 6.8.3 (the system has only 6.4.2 and the project needs 6.6 or newer), ICU 73, the patched libfm-qt6 and, in the user prefix only, `libmenu-cache.so.3`.

Size: the prefix is about 75 MiB of runtime plus 54 MiB of symbols in `lib/debug`.

## Known limits

1. Opening a file with no associated application ("Open with > other") depends on `libmenu-cache3` and its `menu-cached` daemon: the library bundled in the **user prefix** looks for the fixed path `/usr/lib/menu-cache/menu-cached`, which does not exist on the host. Install the system package (`sudo apt install libmenu-cache3`). The `.deb` uses the system library; whether the daemon is found on a clean Ubuntu install has not been exercised.
2. libfm-qt data (terminals, archivers, translations) is resolved at run time from where the loaded `libfm-qt6.so` is (`patches/libfm-qt/0005-runtime-data-dir.patch`), so a prefix can be copied or renamed without rebuilding.
3. Wayland is untested (the Wayland platform plugin is not bundled; only xcb). The assembler and the check fail if `plugins/platforms/libqxcb.so` is missing or has an unresolved dependency. The automatic proof runs `offscreen`; a real xcb run is `scripts/verify-xcb.sh PREFIX :N` in your own Xephyr.
4. A system glib older than 2.80 is untested. The bundled Qt and ICU add about 45 MiB.
