# Synchronous calls that block the window from opening (w19-trash)

## The defect

With a hung `gvfsd-trash` (a dead network share in `/etc/fstab` with `x-gvfs-show`: the daemon sits in `cifs_wait_for_server_reconnect`
in the kernel and never answers), `g_file_query_exists("trash:///")` never returns. Two such calls ran on the interface thread, before any window:

1. `Settings::Settings` (`supportTrash_(Fm::uriExists("trash:///"))`), in the constructor of `Application`, before `exec()`.
   Confirmed by the stack of whoever reproduced it: `main` -> `Application::Application` -> `Settings::Settings` -> `Fm::uriExists` -> `g_file_query_exists` ->
   `g_dbus_proxy_call_sync` -> `poll(timeout=-1)`.
2. `Fm::PlacesModel::createTrashItem` (libfm-qt, `placesmodel.cpp`), called by the constructor of `PlacesModel`, which the side panel
   (`Fm::SidePane`) creates with **every** `MainWindow`. This one did not appear in the original diagnosis and would hang the same way even with item 1 fixed
   (the window is built with `ui.setupUi`, before `show()`).

Both are of the same kind: *a question to the VFS, asked synchronously on the GUI thread, whose answer depends on a server that may not exist.*

## Fix (class of the defect)

| Piece | What changed |
|---|---|
| `Settings::supportTrash()` | Initial value `true` (see "Why `true`"), query on its own thread (`startTrashProbe()`, started by `Application` only in the primary instance). The GUI only keeps a 1.5 s `QTimer`, which cancels the `GCancellable` and keeps the provisional value. A late answer is still applied. `supportTrashResolved()` says whether there was an answer; `supportTrashChanged(bool)` is emitted when it differs from the provisional one. |
| `Application` | Connects `supportTrashChanged` to: hide/show `actionTrash` and run `MainWindow::updateFromSettings` in every open window (text/tooltip of "Mover para a Lixeira" (Move to Trash)/"Excluir" (Delete)). Windows created later read the already corrected value. |
| libfm-qt `PlacesModel` (patch `0004-places-trash-async.patch`) | The query runs on a GLib pool thread (`g_task_run_in_thread`). The constructor waits for the answer **at most 300 ms** (condition variable): with a healthy daemon (a few ms; ~100 ms on cold activation) the Trash row is already there when it returns, as before (no "jump" in the panel and no change to the tests that look at the panel right after creating the window); with a hung daemon the constructor proceeds after 300 ms and the row is added when (if) the answer arrives. Model destroyed midway: `QPointer`. `setShowTrash(false)` before the answer makes it unwanted. Requires rebuilding the overlay (see `patches/libfm-qt/README.md`). |
| Tabs from the previous session (`Application::doLaunchFiles`) | `StartupGuard::unresponsiveNativePaths` does a `stat()` of each saved tab on separate threads, with **one** common budget of 1.5 s (condition variable, no polling); the tab that does not respond is left out and the window opens with the others (or in the current folder). The launcher (`FileInfoJob` + nested loop) never waits for it again. |
| `kindFor` (address bar icon) | The test "is a link to Home" (`QFileInfo::exists` + `canonicalFilePath`) only runs when the mount table is known and the path is not on a remote mount (`CrumbIO::isRemoteMountCached`). |
| `Application::cleanPerFolderConfig` | Does not ask the filesystem about folders on a remote mount (or without a table): "absent" is not "nonexistent"; their settings stay. |

### Why `true` and not `false` as the provisional value

`useTrash()` returns `false` when `supportTrash_` is `false`, and then **Delete becomes permanent deletion**. Erring to that side loses data. Erring to the
`true` side costs little: `ExplorerFilePrompts::trashFiles` asks GIO for `access::can-trash` of each item, with a budget
(`kInteractiveBudgetMs`, on a worker thread), before calling libfm; an item that cannot go to the Trash, or an answer that did not arrive in time
(`TrashSupport::Unknown`), falls into the question "delete permanently?" (excluir permanentemente?) with No as the default, which already existed. The menu/bar show "Mover para a Lixeira"
until the answer arrives (a fraction of a second on a healthy system).

## Table of audited calls

"Blocks?" = can stop the GUI thread with a dead network mount (or with a hung `gvfsd-trash`) on the path of starting the application or opening a
window/tab. Lines in `pcmanfm/` are those of the commit that closes w19-trash.

| Call | Where | Blocked? | Fix / status |
|---|---|---|---|
| `Fm::uriExists("trash:///")` | `settings.cpp:57` before w19 (constructor of `Settings`) | **Yes** (cause of the defect) | Fixed: asynchronous query, provisional value, signal (`Settings::startTrashProbe`). |
| `g_file_query_exists("trash:///")` | libfm-qt `placesmodel.cpp` (`createTrashItem`, in the constructor; one per window) | **Yes** (would hang the `MainWindow`) | Fixed: patch 0004 (pool thread + callback). |
| `g_file_monitor_directory("trash:///")` | libfm-qt `placesmodel.cpp` (`addTrashItem`) | Only if the daemon accepted the query and then hung | Kept, but now only after the query has answered "yes"; outside the constructor. |
| `g_volume_monitor_get()` / `_get_volumes()` / `_get_mounts()` | libfm-qt `placesmodel.cpp` (constructor), `explorercomputersource.cpp:275` | No (in-memory list of the local monitor + volume daemons, which are not the `gvfsd-trash`; does not `stat` the mount point) | Documented. Not verified live with a dead CIFS (no `sudo` nor test mount). |
| `g_file_query_filesystem_info_async` (space of each drive) | `explorercomputersource.cpp:134` | No (asynchronous, with `GCancellable`) | Already correct. |
| `QStorageInfo` (free space of the status bar) | `explorerfreespace.cpp:89` | No (worker thread with a watchdog that abandons the stuck thread; test `statusinfo-*`) | Already correct. |
| `lstat`/`realpath`/`stat`/`opendir` of the breadcrumb | `explorerbreadcrumb.cpp:365,399,409` | No (worker + watchdog + mount table: does not touch a remote mount) | Already correct. |
| `QFileInfo(path).isFile()` of the image dimensions | `explorerdetailspane.cpp` (`imageDimensions`, called at line 844 on a worker thread) | No | Already correct. |
| `QFileInfo::exists` + `canonicalFilePath` (address bar icon, on every navigation) | `exploreraddressicon.cpp:138` (`kindFor`) | **Yes**: opening/restoring a tab inside `/mnt/<dead>/...` stopped the GUI at the `stat` | Fixed: only runs outside a remote mount and with the table known. |
| `QDir(g).exists()` per entry of `dir-settings.conf` | `application.cpp:549` (`cleanPerFolderConfig`, action "Limpar configurações de pastas" (Clear folder settings), confirmed by the user) | **Yes**, at the time of the action | Fixed: skips a remote mount/unknown table and keeps the entry. |
| `FileInfoJob` + `QEventLoop::exec()` of `BasicFileLauncher::launchPaths` | libfm-qt (used by `Launcher::launchPaths`, which `doLaunchFiles` calls) | The window only appears after **all** paths answer | Tabs from the previous session: fixed (`StartupGuard`). Explicit command-line arguments (and the cwd, when it is a dead target): **not changed** — it is the user's request; see "Gaps". |
| `QFileInfo(absolute).exists()` | `application.cpp:716` (`validateCliPaths`, only in the command-line process) | Only if the user passed a path on a dead mount | Documented (the shell does the same `stat`). |
| `QFileInfo::exists(literal)` | `application.cpp:778` (`normalizeTypedPath`, only when the typed text has spaces at the ends) | Only for a path typed on a dead mount | Documented. |
| `QFileInfo(pathStr).isDir()` | `launcher.cpp:475` (`launchedPaths`, only with "recent files" on, after opening a file) | Only for a path on a dead mount that the user just opened | Documented. |
| `Fm::uriExists("admin:///")` + `MountOperation::wait()` | `tabpage.cpp:1385,1390` (`canOpenAdmin`, action "Abrir como administrador" (Open as administrator)) | Yes, on purpose: waits for the user's password (polkit) | Documented; does not depend on `/mnt` nor on `gvfsd-trash`. The action is explicit; the snippet's original comment explains why the query is synchronous. |
| `g_file_query_info(...)` of the root of a local mount ("Propriedades" (Properties) in This PC) | `tabpage.cpp:1454` | Only by explicit action and only on a local drive (network ones do not offer Properties) | Documented. |
| `mountOnStartup_`, `autoRun_`, `mountRemovable_` | `settings.cpp`; `application.cpp` (`initVolumeManager`, `autoMountVolume`, `onVolumeAdded`) | No: they are only configuration keys; the volume manager functions are empty | Documented. |
| `QFileSystemWatcher` | `application.cpp` (`initWatch`) | No: only exists under LXQt and watches `user-dirs.dirs` in `~/.config` | Documented. |
| `g_unix_mount_points` / `g_unix_mounts_get` / `QStorageInfo::mountedVolumes()` | — | Are not called by the application | — |
| `ExplorerFilePrompts::trashSupport` (`access::can-trash`) | `explorerfileprompts.cpp:556` | No (worker thread, budget; an answer that did not come = `Unknown`) | Already correct; it is the safety net of the provisional value. |
| `Fm::Folder` / `FolderModel` (folder listing) | libfm-qt (`DirListJob`, worker thread) | No | Already correct. |

## Test

`tests/startup/tst_startupblock.cpp` (CTest `startup-block`). The hung `gvfsd-trash` is simulated by defining `g_file_query_exists`/`g_file_query_info`
in the executable itself (the calls of libfm-qt and of the application resolve to them): a query to `trash:///` waits on a `QSemaphore` that the test
releases (a 3.5 s watchdog releases it by itself, so that the regression shows up as a measured delay, not as a hung CTest). No busy-wait.

- the `Application` is constructed with the daemon hung: it must take < 1 s, `supportTrash()` provisional `true`, no query on the GUI thread;
- a `MainWindow` opens and appears in < 1 s; the Trash is not yet in the side panel; the late "no" answer hides `actionTrash`, changes the text
  of Delete and emits the signal;
- the `PlacesModel` is constructed without waiting, gains the Trash row with the "yes" answer, does not break if destroyed with the query pending and ignores an
  answer when `setShowTrash(false)` came before;
- the `Settings` probe by hook: an expired budget keeps the provisional value and cancels the query; a late answer is applied; `Settings` destroyed before the
  answer leaves nothing behind; "Unknown" changes nothing;
- saved tab on a mount that does not respond: the window opens in < 3 s without it.

RED/GREEN measured in w19-trash (the watchdog is 3.5 s; "ms" = time until the application is up):

| Variant | Result |
|---|---|
| RED 1: `supportTrash_ = Fm::uriExists("trash:///")` back in the constructor of `Settings` | `Application` took **3513 ms** (3.5 s watchdog of the first version of the test) to be constructed; the following slots fail in cascade |
| RED 2: overlay without patch 0004 (that of `p6-integration`) | `MainWindow` took **8047 ms** to open (= the watchdog); `PlacesModel` took **8001 ms** |
| RED 4 (**real** hung daemon, below): the same RED 1 | `Application` took **25049 ms** (the default 25 s timeout of D-Bus calls; the `poll(-1)` of the original diagnosis was the wait for that timeout) and **ended with `supportTrash_ = false`**: the Trash was silently turned off and Delete became permanent deletion |
| RED 3: guard of the saved tabs turned off (`if(false && ...)`) | the dead mount's tab is reopened (`tabs` contains the path) |
| GREEN, real hung daemon | `Application` in 15 ms, `MainWindow` open in 350-780 ms after warm-up, `gio info trash:///` confirmed hung (> 4 s) in the same test process |
| GREEN | 9 slots (+1 that only runs in real mode), ~5 s in total; construction of `Application` and `MainWindow` in milliseconds, no query on the GUI thread |

### Reproduction with a real daemon (no root)

`tests/startup/hung_fuse_ns.py` enters a user and mount namespace (`unshare -Urm`) and mounts a FUSE whose server **never answers**, not even
`FUSE_INIT` (just open `/dev/fuse` and mount with `fd=`; no libfuse). Any `stat()` on the mount point hangs, as on a dead CIFS. The session
bus (and with it the `gvfsd-trash`, which scans the mounts) is started **inside** the namespace: `gio info trash:///` really starts to hang (confirmed:
`rc=124` with `timeout 8`). The CTest `startup-block-real-fuse` (`tests/startup/run_real_hung_fuse.sh`) runs the same executable with `STARTUP_BLOCK_REAL=1` (without the
simulation; only the slots that do not need to release the daemon) and exits with 77 (skipped) where there is no user namespace or `/dev/fuse`.

## Known gaps

- Explicit command-line arguments and the current directory pointing to a dead mount still wait for libfm's `FileInfoJob` (no window until
  the answer). Fixing it would require changing `BasicFileLauncher::launchPaths` (libfm), out of scope.
- The first window of a new D-Bus session makes GIO activate the volume monitors (udisks, goa, mtp...) synchronously on the GUI thread
  (`g_volume_monitor_get()` in `PlacesModel`/This PC): 0.3 to 5 s depending on the load, unrelated to the Trash (also measured without the hung FUSE).
  In a normal login those daemons already exist. The test warms up the session before measuring.
- `PlacesModel` creates the `trash:///` file monitor (`g_file_monitor_directory`) on the GUI thread after the "yes" answer; if the daemon accepts the
  query and then hangs, that stretch may still wait.
- The `trash:///` query is not redone after a timeout (the provisional value `true` holds until a new application); the late answer is applied.

## Recommendation (system, outside the code)

In `/etc/fstab`, `x-gvfs-show` makes GVfs list and watch the mount point (per-volume Trash included). For a network mount that goes
offline: `x-gvfs-hide` (or without `x-gvfs-show`), `x-systemd.automount` + `x-systemd.idle-timeout=60` and `soft`/`echo_interval`/`nofail` in the
CIFS options, so that the kernel returns an error instead of waiting forever. Then, `killall gvfsd-trash` (or log out and back in).
