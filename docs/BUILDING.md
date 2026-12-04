# Building and development environment

## Dependencies and SDK

The project requires Qt **6.6 or later**, libfm-qt **2.4** and lxqt-build-tools **2.4**, with CMake and Ninja. The `scripts/build.sh` script creates a **private overlay** of libfm-qt inside `.state/libfm-overlay-prefix`, applying versioned patches and validating the SHA-256 of the upstream sources before building. The active system installation, `.deps/prefix` and the overlays of other worktrees are left untouched.

In this checkout, the build SDK lives in `.deps/`: Qt 6.8.3 (`linux_gcc_64`), libfm-qt 2.4.0, lxqt-build-tools 2.4.0, lxqt-menu-data 2.4.0, CMake 4.4.4 and Ninja 1.13.2, with additional development libraries extracted under `.deps/sysroot`. `.deps/env.sh` sets up the tool and runtime paths. These files are local to this checkout; to provision another environment, see `.deps/BUILD_NOTES.md` (if available) and obtain exactly the libfm-qt revision the script expects.

## Build, CTest and isolated execution

From the repository root:

```bash
./scripts/build.sh                 # RelWithDebInfo; overlay and app in .state
./scripts/build.sh Debug --overlay-prefix "$PWD/.state/libfm-overlay-prefix"
uv tool run --from cmake ctest --test-dir .state/build --output-on-failure
./scripts/run.sh [fixture-path]
```

`build.sh` uses at most two jobs for the private dependency and two for the app, tests Pillow/Xlib in `/usr/bin/python3` before configuring, selects that interpreter explicitly and includes the real transfer tests. Without disk space, the interpreter or the dependencies, it fails with an explanation; the suite is never skipped to produce a false green. CTest is provided by the CMake package (via `uv tool run --from cmake`), even when `ctest` is not on its own in the `PATH`.

The overlay and the app are installed only into `.state/libfm-overlay-prefix` and `.state/install`. `run.sh` puts the overlay first in `LD_LIBRARY_PATH` and validates, without running `main`, the physical artifact configured in `share/explorerqt/private-libfm-runtime.txt`: the file must be inside that prefix, its SONAME (read with `readelf`) must physically point to it, and the binary's `ldd` must resolve to the same file; an external SONAME link or another library winning the search prevents startup. To use another private prefix, pass `--overlay-prefix PATH` to `build.sh` and export `LIBFMQT_OVERLAY_PREFIX=PATH` before `run.sh`; **PATH must be inside the `.state/` of this worktree**. The scripts refuse prefixes outside it and do not remove shared overlays, `/usr`, `.deps/prefix` or the overlays of other worktrees.

**A single build flavor.** Wave 15 removed the "clean" icon theme and the `EXPLORER_ICON_THEME` option: there is only the embedded Fluent theme (build directory `.state/build-fluent`, `.state/w5a-configure.sh fluent`, `.state/gate.sh`, `ctest-par.sh <worktree> fluent 3`). The "Windows" theme is downloaded at run time (none of its icons enter the build); it requires `Qt6::Network` (already linked) and, for the local test server with synthetic icons, `-DEXPLORER_TEST_HOOKS=ON` (defaults to the same value as `BUILD_TESTING`; **turn it off** in distributed builds: `-DBUILD_TESTING=OFF` already does that). See `docs/fidelity/icon-themes.md`.

## Source guards, paths and ABI selection

Before any `mkdir`, removal or extraction of the overlay,
`scripts/fidelity/overlay-preflight.py` checks the four destinations (extracted
source, library build, installed prefix and test build). It rejects `.state`
itself as a destination, `..`, symlinks in the destination or its ancestors,
escapes from the physical `.state` of this worktree, overlap between
destinations and overlap with the SDK source. `build.sh` also validates its
own build/install directories before rebuilding the overlay. Do not
canonicalize an argument beforehand to hide a symlink. This is a guard against
unsafe static configuration; it is not a sandbox against another, hostile
process swapping filesystem entries during the build.

The extraction uses `git archive` of the full revision
`4294f29ed314388f1f6d051ae0128320354e417a`, not `cp` of the checkout. The
pinned hashes are computed over the blobs of that revision; ignored files,
untracked files and local changes do not enter the overlay. The upstream
`LICENSE` (LGPL) and `AUTHORS` are preserved. No operation writes to `.deps`.

`cmake/PrivateLibfm.cmake` explicitly invalidates `fm-qt6_DIR` before the
Config search restricted to the requested prefix. Besides the configuration
file, it checks the imported shared target, the physical paths of all the
advertised imported locations and the locations actually resolved by
`LOCATION_<CONFIG>` for each generator configuration (or `LOCATION` without a
build type). This includes `MAP_IMPORTED_CONFIG_<CONFIG>` and the
`CMAKE_MAP_IMPORTED_CONFIG_<CONFIG>` defaults/cache, even when the destination
is not listed in `IMPORTED_CONFIGURATIONS`. Resolution is left to CMake
itself, preserving the order and the empty entries of the mappings. Primary
references:
[LOCATION](https://cmake.org/cmake/help/latest/prop_tgt/LOCATION_CONFIG.html),
[MAP_IMPORTED_CONFIG](https://cmake.org/cmake/help/latest/prop_tgt/MAP_IMPORTED_CONFIG_CONFIG.html)
and `cmTarget::GetMappedConfig` in `Source/cmTarget.cxx` of CMake v3.18.0.
The libfm includes exposed by the target (including system includes) and each
file/directory of the installed tree are validated physically. Each entry is
checked before its contents are enumerated: subdirectory symlinks that escape
are refused without walking the external tree. This covers the headers
`core/job.h`, `core/fileoperationjob.h`, `core/filetransferjob.h` and their
internal dependencies, not just the sentinels. Dependencies such as GLib can
still come from the SDK. Both `LIBFMQT_SOURCE_DIR` (legacy name) and
`LIBFMQT_INCLUDE_DIR` must now be the installed headers directory inside the
prefix itself: `PREFIX/include/libfm-qt6`. Do not mix the internal headers of
the checkout with a library from another build. The harness's independent
configuration is protected by the same module through
`CMAKE_PROJECT_<name>_INCLUDE`, without changing the harness code.

Each accepted configure writes `private-libfm-selection.txt` into the build,
with the config, the real library per configuration and the selected header
directories. Changing `--overlay-prefix` reconfigures this selection even with
a stale cache. The runtime guard in `run.sh` is an additional defense, not a
substitute for these validations.

Reproducible regressions (only sandboxes owned by the task under `.state`,
mock clones/copies and sentinels; never point a destructive test at the real
SDK):

```bash
/usr/bin/python3 tests/test_overlay_safety.py -v
/usr/bin/python3 tests/test_private_libfm_guards.py -v
/usr/bin/python3 tests/test_private_libfm_fixture_safety.py -v
/usr/bin/python3 tests/test_private_libfm_runtime.py -v
/usr/bin/python3 tests/test_private_libfm_cmake.py -v
uv tool run --from cmake ctest --test-dir .state/build --output-on-failure
```

The `test_private_libfm_cmake.py` test requires an already built overlay. In
CTest, the configured `LIBFMQT_OVERLAY_PREFIX` is passed explicitly as
`L4_TEST_PREFIX`, without depending on that variable in the shell. For a
standalone run with a custom prefix, use
`L4_TEST_PREFIX="$PWD/.state/overlay-custom" /usr/bin/python3 tests/test_private_libfm_cmake.py -v`.
The copy, the probe sources and the builds live in an exclusive temporary
directory `private-libfm-*` inside `.state`, removed on exit, including on
failures. The physical paths of the copy and of the cleanup must not coincide
with or overlap the input (as ancestor, descendant or symlink alias). No fixed
prefix or input overlay is removed. The logs of the cache test persist in
`.state/authorized-build/private-libfm-*/`. The separate safety test uses only
its own markers in a sandbox, including the collision with the old name
`cache-test-prefix`, and runs CTest with only one existing custom prefix.
The cache test configures with a stale `fm-qt6_DIR` in the SDK and then
with a cache pointing at the previous overlay. A minimal compiled consumer
calls the new API `FileOperation::setDialogFactory`, relinks after the switch
and checks with `dladdr` the real path of the loaded library, also recording
`ldd`, without opening a GUI.
The five tests for overlay, package, fixtures, runtime and cache are registered in CTest; each one writes its persistent logs to its own directory under `.state/` (`authorized-build/` for the cache, `build-safety-logs/` for the package guards, `runtime-safety-logs/` for the runtime), or to `.state/libfm-logs-*` when that name physically collides with the input overlay.
The negative package fixtures check config and library through symlinks,
external generic/per-config location, target/default/cache mappings in
single- and multi-config, individual headers and subdirectories through
symlinks. Both selection tests create their log directories, without relying
on a previous run. Optional mutations `FM_GUARD_MUTATION=map` and
`FM_GUARD_MUTATION=headers` remove only the corresponding guard in the copy of
the module used by the fixtures and must leave their negative tests red.
The source tests verify that hidden/untracked files and a dirty `AUTHORS` are not copied,
preserving the exact `LICENSE` of the pin.

The hash-validated overlay harness and the applied patches live in `patches/libfm-qt/` and `scripts/fidelity/build-libfm-overlay.sh`. The cooperative pause API is only offered for a local copy of a regular file with the GIO checkpoint; the other modes keep the transfer presentation without a pause button. Cancellation remains the real cancellation of `Fm::FileOperation`.

Heavy tests materialize real files (including 2 GiB and, in the visual pause test, 4 GiB), check free space before writing and validate destination/progress/ACK. Do not use the heavy suite on a disk with less than 12 GiB free. `EXPLORER_TRANSFER_UI_SCREENSHOT=/path/file.png` writes the capture of the dialog observed by QtTest. The running application used for visual proof must use an isolated Xephyr display and a private D-Bus session; never `:0` and never the Windows VM.

The SDK configuration includes the absolute local paths defined by `.deps/env.sh`; this SDK is not relocatable. No build/run in this procedure installs system dependencies or changes the default file manager.


## Stable installation (daily use)

`scripts/build.sh RelWithDebInfo` (the default) builds the app **and** the libfm-qt overlay optimized (`LIBFMQT_OVERLAY_BUILD_TYPE` follows the type; `Debug` remains available). The relocatable prefix, the user shortcut and the relocation proof are described in [INSTALL.md](INSTALL.md): `scripts/make-portable-prefix.sh`, `scripts/install-user.sh`, `scripts/verify-relocation.py`.


Packaging for daily use (relocatable prefix, `.deb`, requirements such as `patchelf` pinned by version/hash, and network access): `docs/INSTALL.md`.
