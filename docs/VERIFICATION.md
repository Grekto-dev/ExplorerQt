# First milestone verification

Environment exercised: Linux Mint, X11, Qt 6.8.3, libfm-qt 2.4.0.
The visual reference is the VM described in ARCHITECTURE.md. This is an initial
functional milestone, not a claim of parity with Explorer.

## Build and install

- `./scripts/build.sh Debug` configured, built and installed the executable.
- Every entry of the install manifest ended up in `.state/install`.
- `./scripts/install-dev.sh` installed only the three development links of its
  own: launcher, desktop entry and icon, inside `~/.local`.
- The installed launcher answered `--version`; the desktop entry was validated
  and exercised with `gio launch` in a real startup.
- The single-instance interface exports only the fork's identity; it does not
  export desktop operations and does not assume `org.freedesktop.FileManager1`.

## Automated tests

With the local SDK, at the checkout root:

```bash
source .deps/env.sh
cmake --build .state/build --target test --parallel 1
```

All four suites passed: `explorer-ui`, `isolation-contract`,
`packaging-contract` and `cli-boundary`.

The Qt tests use the real window and models: toolbar hierarchy and
dimensions, icons, reparented tabs, history, per-tab filter, Escape,
maximize/restore, clipboard and real copy/paste/rename operations.
The install tests cover idempotence, prefixes with spaces and colons,
conflicting files and the absence of a partial install after a conflict.
The desktop/daemon/wallpaper CLI options and unsafe profiles were
rejected with a non-zero exit code.

## Native flow with XTEST

In an isolated Xephyr display, with its own window manager:

```bash
source .deps/env.sh
DISPLAY=:9 dbus-run-session -- /usr/bin/python3 tests/e2e_x11.py \
  --binary .state/install/bin/explorerqt
```

These were verified with the X server's real mouse and keyboard:

1. New-tab button and closing with Ctrl+W.
2. Inline rename with F2.
3. Copy/paste, comparing the file content.
4. Cut/paste, confirming the source was removed.
5. Folder creation with Ctrl+Shift+N.
6. Native move through the title bar drawn by the application.
7. Native resize from the window corner.

The tests create only their own temporary folders and settings.
Results and captures stay in `.state/` and are not published in Git.
Some isolated D-Bus sessions emitted GVFS/FUSE/portal warnings during
startup/shutdown of the test environment; this was not presented
as evidence of validated accessibility or portal integration.

## Environment protection and attribution

At the time of the first milestone, the local baseline confirmed that these stayed the same (the current situation is in "Phase 2 / Known limitations"): the default handler for
folders (the default manager's `.desktop`), the FileManager1 service owner, the
Cinnamon applets, the default manager's desktop-icons option and the MIME association files.
`LICENSE`, `AUTHORS` and the content of `README.upstream.md` were compared
with the upstream base and preserved. The upstream README even keeps its original
whitespace, to preserve it byte for byte.

For the first milestone, there were independent reviews of the code/UI and of the scripts/documentation with
no blocking findings. No packages, tags or releases were published.

## Not yet covered

Wayland, full accessibility, all inherited options, complex
network/mount operations, Trash restore, recovery after failures
or extensive file conflicts. Sidebar, menus, dialogs, dark theme
and special pages remain as later rebuild work.

## Phase 2 (integration candidate `phase2/integration-r2`)

This section records what was exercised after the first milestone. It is **not a
claim of parity with Windows Explorer.**

### Exercised in this integration

- Clean build (`./scripts/build.sh Debug`) of the private libfm-qt overlay and of the
  application, followed by **CTest 18/18**: isolation/package/CLI contracts,
  Qt UI, SVGs, evidence harness, overlay/CMake guards, X11
  wrapper safety, the heavy transfer test (a real 2 GiB copy on Linux, with hash,
  pause with ACK, cancellation; it only exists with `ENABLE_HEAVY_TRANSFER_TESTS=ON`,
  which `build.sh` turns on, and requires ≥12 GiB free) and `job-cancel-lifetime`.
- `ldd` of the test binaries and of the application resolves `libfm-qt6.so.17` in the
  private overlay of this tree; `scripts/fidelity/check-private-libfm-runtime.py`
  checks the physical artifact, the SONAME and the `ldd` without running `main`
  (outputs: `.state/r3/evidence/ldd.txt` and `runtime-check.txt`, in the integration
  tree, not versioned).
- Six native cases in a dedicated Xephyr (ownership, Qt routing, input
  cleanup, XTEST Ctrl/Shift/empty/DND gestures, a comparison of those gestures with the
  measured reference — not general parity — and alpha compositing of the selection
  rectangle) and the seven checks of `tests/e2e_x11.py` with the installed executable.
- Per-round isolation: `scripts/check-isolation.py save` before and `verify`
  after the native round (`.state/r3/native-*/before.json`); verify passed
  (folder handler, FileManager1 owner, Cinnamon applets,
  default manager desktop and MIME equal **to the snapshot taken before the round**). This
  is not a comparison with the original baseline: see Known limitations. The
  earlier rounds (17/17) appear only in the coordinator's notes, with no persisted log.
- Review status: backend (`f588d10`), evidence, UI and build passed
  independent review after correction cycles (the build review left one
  documentation finding that was fixed without a new review); the integration delta
  was reviewed and rejected over this documentation, which was corrected afterwards. There is no
  independent review of the complete integrated diff.

### Security and reliability fixes in this phase

- Cancelling an `Fm::Job` does not access the job after waking the worker
  (`requestCancellation()` holds the pause gate and the `GCancellable` first);
  deterministic regression in `tests/transfer/tst_job_cancel_lifetime.cpp`.
  The caller is still responsible for keeping the `Job` alive until it enters the call.
- The controller emits `cancellationRequested` once under reentrancy.
- Build fixture/log outputs, canonical prefix passed to CTest and
  physical SONAME validation before starting the application.
- The harness output plan rejects collisions (including file/directory
  ancestry); unknown `input_events` and manifest-format routing
  follow the declared schema.
- X11 tests do not depend on `TMPDIR`; the effective Qt route is bound to the
  dedicated display before any input.

### Known limitations (unresolved)

- **Windows transfer controls were not observed**: More
  details, pause, resume and cancel in the reference; in the Windows VM only
  live progress and the hash of 2 and 4 GiB copies were measured. Pause behavior on Linux
  is cooperative, restricted to COPY of a regular local file, and is not compared
  with Windows.
- Reference refresh rate unknown (captures at ~15 fps);
  `equality_eligible=false` and `equivalence=not_evaluated` in the reports.
  Animation curves were not reproduced.
- Escape during the selection rectangle, edges/autoscroll and unobserved icon states
  still have no reference.
- Stability of the native selection test: two old runs had zero
  items on the first selection, with no demonstrated cause; the runs of this round
  passed.
- **Isolation against the original baseline (2026-10-30) fails today**, and also
  against the resume baseline (2026-10-31): `check-isolation.py verify`
  points at the FileManager1 owner (`:1.57` → `:1.54`), the list of Cinnamon
  applets, `.config/mimeapps.list` and `.config/<default-manager>/desktop-metadata`
  (outputs: `.state/r3/evidence/isolation-vs-*.txt`). Cause **not determined**.
  Only observed: `mimeapps.list` has an mtime of 2026-11-04, `desktop-metadata`
  of 2026-11-13 17:13, the default handler for `inode/directory` is still
  the default manager's `.desktop`, and the rounds of this integration passed against their
  own snapshots. The baselines were not replaced.
- Wayland, the `.deb` package and full public reproducibility were not
  validated.

## Phase 4 (operation safety, navigation, UI and packaging)

Integration of the `backend-safety`, `crash-nav`, `ui-quick` and `packaging` fronts
(candidate `phase4/integration4`, 2026-11-14).

- **Measured in the final integration** (build `scripts/build.sh Debug`): build 0,
  heavy test 25/25 and `ctest --parallel 1` 21/21. An earlier run failed
  in `transfer-controller-heavy` (pause ACK at 7.25 s against the 5 s
  limit) with the machine under load; repeated in isolation it passed 3/3. The cause is that the
  pause point only occurs between `copy_file_range` calls (up to 2 GiB), so
  the test stays load-sensitive until a block-wise copy loop exists.
- **Portable prefix** assembled in a scratch directory: relocation proof PASS
  (zero accesses to the original prefix) and `scripts/verify-xcb.sh` PASS in a dedicated
  Xephyr (`:31`, owner verified through `/proc/PID/exe`; xcb window mapped).
- **Isolation**: `check-isolation.py verify` against the pre-publication
  snapshot passed at ~13:20 on 2026-11-14. Repeated at ~14:07 (before the push),
  it failed only on `.config/<default-manager>/desktop-metadata`, with mtime 13:54: the content
  changed in the Trash icon's `<prefix>-icon-position-timestamp` (a key that only the
  default manager writes), with the default manager's desktop process of the user's session running and a new
  process of the same manager. This is consistent with the default manager itself rewriting the file, but
  authorship was **not proven**; the snapshot was not replaced. Default directory handler,
  FileManager1 owner, Cinnamon applets and `mimeapps.list` remained the same. The
  divergence against the original baseline described in Phase 2 still has no assigned cause.
- **Independent reviews (static)**: each front went through 2 to 6 cycles;
  the final approvals are `review4-p4-backend-safety`, `review4-p4-packaging`,
  `review2-p4-ui-quick` and `review6-p4-crash-nav`. Static review does not replace
  manual testing.
- **Known limitations**: a `.desktop` of type Link with a `menu://` URL opened
  through `BasicFileLauncher::shortcutTargetPaths` is not filtered (it would require a patch to
  libfm); `PlainText` was not applied to libfm's own dialogs; the
  `op->wait()` with NOT_MOUNTED has no test (it requires a real GVFS); real ENOSPC,
  remote destinations, hardlinks and xattr were not tested; disabled icon
  identical to the normal one in the dark theme for SVGs without their own version; HiDPI not
  bit-identical in the light theme; the dark-scheme test with a light palette is
  skipped on offscreen; ICU license text checked only by sha256 against
  upstream 73.2; `.deb` not installed in a clean container (it does not catch
  libraries loaded by `dlopen`); Wayland not tested.
