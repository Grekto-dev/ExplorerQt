# Packaging and publishing (Release, `.deb`, GitHub, stable install)

This page covers the **Release** recipe, the `.deb` package, the GitHub workflow and the stable install that does not depend on a worktree.
What was proven here, and what only the GitHub runner can prove, is listed under "Proof and limits" at the end.

## 1. Release recipe

```bash
./scripts/build.sh Release \
    --overlay-prefix .state/libfm-overlay-release --build-dir .state/build-release --install-dir .state/install-release
# options: --no-heavy-tests (already implied by Release), --targets "explorerqt tst_a tst_b" (only these targets), --reuse-overlay
# EXPLORERQT_JOBS=N sets the parallelism (default 2); in CI = number of cores.
```

- **Flags:** `-O2 -DNDEBUG` and nothing else (no `-g`), set explicitly in `CMAKE_C/CXX_FLAGS_RELEASE` of the app **and** of libfm-qt (they do not rely on CMake's default `-O3`).
  The app carries no debug symbols; the prefix assembler still splits/strips whatever is left (`strip --strip-unneeded`) and the `.deb` is built with `--without-debug`.
- **No test hooks:** in `Release`, `build.sh` turns on `-DEXPLORER_TEST_HOOKS=OFF` (the hook for downloading the Windows icons never ships in a distributed binary)
  and `-DENABLE_HEAVY_TRANSFER_TESTS=OFF` (the 2 GiB test that the overlay script runs at the end is also skipped: `LIBFMQT_OVERLAY_SKIP_TESTS=1`).
  Consequence: the tests that use the hooks (`tests/icons` — `windows-icons`, `windows-theme`... —, `explorer-properties` and `explorer-w28perf`, which come with `if(EXPLORER_TEST_HOOKS)`)
  do not exist in a Release build, and `ctest -N` on the Release build lists fewer entries; the full gate is still Debug/RelWithDebInfo with hooks. `build.sh Release` builds `all` (proven).
- **Compiled-in install prefix:** Release is configured with `CMAKE_INSTALL_PREFIX=/opt/explorerqt` (the binary's last data path) and is only *installed* into `--install-dir`
  (`cmake --install --prefix`): no worktree/runner path ends up embedded (checked in 8-bit and in UTF-16 by `verify-deb.sh`).
- **libfm-qt:** `scripts/fidelity/build-libfm-overlay.sh` builds commit **4294f29** (source hashes checked) and applies **all**
  `patches/libfm-qt/NNNN-*.patch` files, in name order (a new patch, such as 0006, does not require editing the script; the log lists each patch applied).
  Private libraries: `lib/libfm-qt6.so.17.0.0` with the data in `share/libfm-qt6` (found at run time, patch 0005).
- Build paths do not leak: `-ffile-prefix-map` in libfm; `scripts/fidelity/check-private-libfm-runtime.py` rejects any embedded host path.

## 2. Runtime decision: private Qt and libfm-qt in `/opt/explorerqt`

| Item | Choice | Why |
|---|---|---|
| **Qt** | **Official 6.8.3, bundled** (the libraries/plugins the app uses, ICU 73) in `/opt/explorerqt/lib` and `plugins` | `CMakeLists.txt` requires Qt ≥ 6.6; **Ubuntu 24.04 has Qt 6.4.2** (it does not build) and Debian 13 has 6.8.2 (it would build, but it is not what was tested). The robust option is the one the app was developed and tested with: a single Qt, identical on every distribution, with no dependence on the system's ABI/plugins. Cost: ≈ 45 MiB more; Qt security updates require a new package. |
| **libfm-qt** | **private and patched** (patches 0001..N) in `/opt/explorerqt/lib` | the app depends on the patches (opt-in dialog, cooperative pause, safe data, asynchronous Trash, relocatable data directory, hash index). It is not in ldconfig: it **does not conflict** with a system `libfm-qt` (different SONAME/directory; the app does not load it). |
| Location | `/opt/explorerqt/{bin,libexec,lib,plugins,share}` + `/usr/bin/explorerqt` (link) | relocatable through `DT_RPATH $ORIGIN/..` + `qt.conf` (same prefix as the user install, proven by `scripts/verify-relocation.py`). `/opt` is the FHS place for a package that ships its own libraries; the tests (`user-packaging-contract`) and the relocation proof were written for this layout, which is why it does **not** go to `/usr/lib/explorerqt`. |
| glib, libxcb, GL, fontconfig, freetype, harfbuzz, dbus, libmenu-cache, GTK3 (theme plugin) | **from the system** (`Depends:`) | system libraries with a stable ABI; glib/gio **must** be the system one (GIO/GVfs modules). |

## 3. The `.deb`

```bash
./scripts/make-portable-prefix.sh --prefix /tmp/prefix/explorerqt --install-dir .state/install-release --overlay .state/libfm-overlay-release
./scripts/make-deb.sh --prefix /tmp/prefix/explorerqt --out dist --without-debug     # explorerqt_0.3.5_amd64.deb
./scripts/verify-deb.sh dist/explorerqt_0.3.5_amd64.deb [--xserver Xephyr|Xvfb]       # without installing, without root
```

- **Metadata:** `Package: explorerqt`, `Version: 1:0.3.5` (the `1:` epoch already existed in earlier revisions; the file name does not carry it), `Architecture: amd64`,
  `Replaces:` and `Conflicts:` with the package under the previous name (see `docs/INSTALL.md`), `Homepage`, no maintainer scripts (no default MIME handler, autostart or `update-alternatives`).
- **Depends:** `libc6 (>= X)`/`libstdc++6 (>= Y)` **derived from the symbols** of the ELF files (`scripts/elf_requirements.py`), plus the system libraries
  that the ELF files/plugins ask for (`libglib2.0-0t64 (>= 2.80)`, `libmenu-cache3`, `libxcb-*`, `libxkbcommon*`, `libgl1`, `libegl1`, `libopengl0`, `libgssapi-krb5-2`, `libfontconfig1`, `libfreetype6`, `libharfbuzz0b`, `libpng16-16t64`, `zlib1g`, `libdbus-1-3`).
  `dpkg-shlibdeps` is not usable (the private `.so` files belong to no package): the list is explicit and **checked**: `verify-deb.sh` extracts the package, runs a clean `ldd` on every ELF,
  maps each system library to its package (`dpkg -S`) and requires it to be in the **recursive union** of `Depends` (`apt-cache depends --recurse`);
  the `DebPackage` test checks that every name exists in `apt-cache`. `Recommends: libgtk-3-0t64, libjpeg-turbo8, gvfs, zip, poppler-utils` (`zip` only for Compress to > ZIP file: without it that row shows "The zip program was not found." and everything else works, so it is recommended, not required; `poppler-utils` = `pdftotext`, used by the search box to read the text of PDFs: without it PDFs are found by name only, see docs/fidelity/search.md). `poppler-utils` also gives `pdfinfo`, which fills the PDF rows of Properties > Details (title, authors, pages). `Suggests: ffmpeg` (`ffprobe` fills the audio/video rows of Properties > Details: length, frame size and rate, bit rates, channels, tags; it is only suggested because the package pulls about 100 MB of codec libraries, and apt does not install Suggests by default. Without it the app's own header parsers still give the length, frame size and rate, channels and sample rate of MP4/MOV/M4A, MKV/WebM, MP3, FLAC, Ogg/Opus and WAV; only the tags and the video bit rates stay empty; see docs/fidelity/properties-details.md).
- **Portal backend (user opt-in):** `/opt/explorerqt/libexec/explorerqt-portal` + two **inert** files `/usr/share/xdg-desktop-portal/portals/explorerqt.portal` and
  `/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service` (`Exec=/opt/explorerqt/libexec/explorerqt-portal --backend`), **without** maintainer scripts, `portals.conf`, `/etc` or a systemd unit:
  only the user turns them on (`explorerqt-portal --enable`). `verify-deb.sh` checks the content and the absence of everything else. The `.deb` also keeps `/opt/explorerqt/share/explorerqt/portal/` (an executable `portal-system-files.sh` + the two templates): `install-stable.sh --from-deb` only unpacks `/opt/explorerqt`, and without that folder the rootless copy would have neither the `sudo` command shown in Preferences ("Other apps") nor a way to copy the two files into `/usr/share` (the "Install system files" button in Preferences, via polkit, **never** runs the script or reads the templates in this folder: the constant `sh -c` that root runs already carries the text of the two files, which a test compares byte for byte with these templates; see `docs/fidelity/file-dialog-portal.md` §10.1). `verify-deb.sh` checks the three files under `/opt` and that the templates match the ones in `/usr/share`; `tests/test_user_packaging.py` (`RootlessInstallFromDeb`) runs the script FROM the rootless copy. Details: `docs/fidelity/file-dialog-portal.md`.
- **Extra content:** `.desktop` (`Exec=/opt/explorerqt/bin/explorerqt %U`, `MimeType=inode/directory;` only for "Open with", it does **not** become the default), the project's original SVG icon,
  the **man page** `explorerqt.1.gz` (generated from `explorerqt.1.in`), a Debian-format `copyright` (`packaging/debian-copyright`) and the license texts in `/usr/share/doc/explorerqt/`:
  GPL-2 for the app, LGPL-2.1 for libfm-qt, LGPL-3/GPL-3 for Qt, ICU, **Fluent UI System Icons (MIT)**, **Selawik (SIL OFL 1.1)**, BSD-3 for the Qt translations and `THIRD_PARTY_NOTICES.md`.
- **What does NOT go in:** no Windows icon (`.ico`) and no Segoe/proprietary font; **the Hayden/WindowsIcons icon pack is not packaged**: the user downloads it on demand, after a warning, with
  the sha256 of every file checked (`docs/fidelity/icon-themes.md`); only the hash table exists in the binary. Selawik and Fluent (both from Microsoft, but free: OFL and MIT) ship with their licenses, embedded in the binary as Qt resources.
- Corresponding source for Qt (LGPL-3): <https://download.qt.io/archive/qt/6.8/6.8.3/single/qt-everywhere-src-6.8.3.tar.xz>; the source of the app and of the patched libfm-qt is in the release's source tarball.

## 4. GitHub workflow (`.github/workflows/build-deb.yml`)

Triggers: `push` of a `v*.*.*` tag and `workflow_dispatch` (fields `tag` and `publish`). Runner `ubuntu-24.04`, `timeout-minutes: 150`, `permissions: contents: write` (only to create the release),
no secrets other than `GITHUB_TOKEN`, actions pinned by SHA (checkout v7.0.1, cache v6.1.0, upload-artifact v7.0.2). Steps:

1. checks that the tag is `v<EXPLORERQT_VERSION>` (`CMakeLists.txt`); 2. dependencies via `apt` (composite action `.github/actions/setup-build`, which `ci.yml` also uses);
3. `scripts/ci/setup-deps.sh`: Qt 6.8.3 through `aqtinstall==3.3.0` (requirements with **hashes**, `.deps/Qt` cache), lxqt-build-tools/menu-data and libfm-qt at the exact commits (checked), CI `.deps/env.sh`;
4. **assets with hash verification:** `fetch_fluent_icons.py --check`/`fetch_selawik.py --check`, then **downloads again** from the pinned commits (hash per file) and requires `git diff --exit-code` (what is in the repository = what upstream serves);
5. `scripts/build.sh Release` (pinned libfm-qt + patches and the app + all the tests that exist without hooks; `--targets` would be partial and breaks `i18n-catalogues`, which installs the tree); 6. offscreen **smoke test** (`--version` and 15 s of running in a private D-Bus session);
7. **CTest** of the subset (`CTEST_SUBSET`: 28 offscreen GUI tests + 10 contract tests + `private-libfm-*`; `explorer-properties` only exists with hooks); 8. prefix + `.deb`; 9. `verify-deb.sh --xserver Xvfb`, **really installs the `.deb`** (`apt-get install ./…deb`), `explorerqt --version`;
10. source tarball (`git archive`), `SHA256SUMS`, workflow artifact, and `gh release create`/`upload --clobber` (notes from `docs/RELEASE_NOTES_<version>.md` if it exists, otherwise generated; versions containing `-` are *pre-releases*).

`ci.yml`: on every push/PR, a **Debug** build of only the app and 8 quick test targets, plus the contract tests (without `user-packaging-contract`, which needs the full prefix).

## 5. Stable install without a worktree (`scripts/install-stable.sh`)

```bash
./scripts/install-stable.sh                       # from .state/install-release + .state/libfm-overlay-release
./scripts/install-stable.sh --from-deb explorerqt_0.3.5_amd64.deb     # or from the .deb (dpkg-deb -x; no root)
./scripts/install-stable.sh --from-prefix DIR     # or from a make-portable-prefix.sh prefix
./scripts/install-stable.sh --dry-run             # only shows the plan
./scripts/install-stable.sh --rollback            # goes back to `previous`
# options: --profile NAME  --keep N  --dest-root DIR  --applications-dir DIR  --version V  --git-sha S
```

Layout under `~/.local/opt/explorerqt/`: `<version>-<sha>/` (relocatable prefix + `SHA256SUMS` + `STABLE-INSTALL.json`), `current` and `previous` (links), `bin/explorerqt` (a launcher that runs `current/bin/explorerqt`),
`backups/` (the `.desktop` files that were replaced). It writes `~/.local/share/applications/explorerqt.desktop` by atomic swap (`rename`), with `Exec="<launcher>" [--profile P] %U`, `Icon=<svg from current>`;
it **preserves the current `.desktop`'s `--profile`** (or uses `--profile NAME`). Idempotent (same content = nothing to do; same name with different content = `<name>.2`), with `flock`, keeps the `N` newest versions (≥ 2).
It **does not touch** `~/.local/bin`, MIME, `mimeapps.list`, or the `.desktop` of any other program; it refuses destinations inside the repository/worktrees. It validates: `desktop-file-validate`, `SHA256SUMS`, absence of host paths in the ELF files (`check-private-libfm-runtime`),
`ldd` under `env -i` (libfm-qt6 and Qt inside the prefix), offscreen `--version` with a private HOME.

See also: `SHA256SUMS` (regular files, `sha256sum -c`) and `SYMLINKS` inside each version. `--fetch-missing-libs`: if the *host* lacks a `Depends` library
(here: `libmenu-cache3`, without root), the script downloads the package (`apt-get download`), extracts it with `dpkg-deb -x` and copies the `.so` to `<version>/lib` (the binary already looks for it in `$ORIGIN/../lib`),
recording it in `STABLE-INSTALL.json`. Without the option, the install fails **before** writing anything, saying what is missing.

## 6. Worktree cleanup

Internal plan, outside the repository: `.state/w29-cleanup-plan.sh` (dry run by default) and `.state/w29-cleanup-plan.md`. The actual removal requires the stable install to be active.

## 7. Proof and limits

See the delivery report (w29-pack) and `.state/w29p-progress.md`. What **only** the runner proves: the `apt-get install` of the exact list, `aqtinstall` on 24.04, the runner's `cmake` 3.28,
the actions' SHAs and the `GITHUB_TOKEN` permissions, the total time and the upload of the assets to the release.
