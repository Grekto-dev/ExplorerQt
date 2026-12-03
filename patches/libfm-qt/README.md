# libfm-qt progress-dialog seam overlay

- Upstream: libfm-qt 2.4.0, Git revision `4294f29ed314388f1f6d051ae0128320354e417a`.
- Patch: `0001-opt-in-progress-dialog.patch`, `0002-cooperative-local-copy-pause.patch` and `0003-file-operation-data-safety.patch`, `0004-places-trash-async.patch`, `0005-runtime-data-dir.patch`, `0006-foldermodel-hash-index.patch` and `0007-folder-event-queues.patch` (unified diffs against `src/`; apply in order).
- License: LGPL-2.1-or-later; unmodified upstream text is `LICENSE.LGPL-2.1` (SHA-256 `b3aa400aca6d2ba1f0bd03bd98d03d1fe7489a3bbb26969d72016360af8a5c9d`). Modified upstream files retain their original copyright/license notices. See the upstream checkout for AUTHORS and remaining notices.
- No SDK source or installed files are patched in place. `scripts/fidelity/build-libfm-overlay.sh` validates origin revision and hashes, copies to ignored `.state/overlay-source`, applies every patch of this folder, in name order, then builds/installs under `.state/libfm-overlay-*`.
- Patch 0002 keeps the pause/cancel gate in a `std::shared_ptr` that `Job::requestCancellation()` retains (together with the `GCancellable`) BEFORE waking the worker, so a QThreadPool autoDelete Job destroyed mid-call is never touched afterwards. The caller must still keep the Job alive until the call is entered. Regression: `tests/transfer/tst_job_cancel_lifetime.cpp` (needs `MALLOC_PERTURB_` and `GLIBC_TUNABLES=glibc.malloc.tcache_count=0`; CTest sets both).
- Patch 0002 adds checkpoint-based pause only for a single native regular-file COPY using `g_file_copy()` progress callbacks; it does not cover MOVE/LINK, directories, remote providers, or other job types. `LIBFM_QT_COOPERATIVE_COPY_PAUSE_API` is the compile-time capability/API marker. The overlay changes ABI: rebuild the application and any binary consumers against it; do not combine its headers with the SDK library.

```text
a90f13cc3e31d76ae173dc4b1af1897eb899c30c172a6d54576768787919e10f  src/fileoperation.h
aa4b6559c24c6307acf7a0720d63c639b842e8011b5107470733f11a3dd463f4  src/fileoperation.cpp
034b2de12c103c2d40ae7f3389655f9a4ef952059f431d70fbf4289beea33050  src/fileoperationdialog.h
6e60550d8cf3770484702b17c76a01b87b862a18ba9b03e461d8419b115d3c1e  src/core/job.h
e4783407320e82211b420118664e4df8bf76cbc016944df5176ac4616f6ae877  src/core/job.cpp
600ab7c6eb2fd5cb3e42fb92f46d37875b650f1f14848b90db4ebc23e0a9bda1  src/core/filetransferjob.h
49992c168502c59958a961432de5ee1fd5b126b6d0a566dc9a9793e820b1edaa  src/core/filetransferjob.cpp
13b15cae27e411e2955f44749cb00f64054e4dc4cdc1609473abcdbdc325d9e3  src/placesmodel.h
2c1b8ee62a75aab8453a3284ec8ac5b54d52cb90cd75359164aba342ff91f0bb  src/placesmodel.cpp
4997bfe58f1ffcccdeae40ad3c96481c4ccf97a7dfd0835e9f1c30186fad9424  src/libfmqtglobals.h
acea3dcdbcc6170d4af1647ff00bde37eb69818a7c1be23b716ff50ac2ac2531  src/utilities.cpp
57aae0bd1d79955e08703ef2c15dbb7c4515dd99a7b48cd9af684c42433ee08f  src/core/untrashjob.cpp
```

The patch adds an opt-in dialog factory; default construction remains upstream. It makes dialog presentation methods virtual and adds a pointer-response error signal for Qt queued delivery while preserving the pre-existing reference signal for source-level compatibility. This is an ABI change: rebuild the application and any binary consumers against the overlay; do not combine its headers with the SDK library.

Patch 0003 (data safety, audit FO-01..FO-07; regression: `tests/transfer/tst_fileops_safety.cpp`, CTest `fileops-safety`):
- Overwriting a NATIVE file (also when the existence probe is inconclusive) copies into a short private `.fm-<hex>.partial` sibling (exclusive create; a name collision picks another name) and renames it over the destination only when complete, so a failed write/ENOSPC leaves the original intact and the temp is removed on every exit path. A destination that is a symlink is REPLACED by the new regular file (as GIO did before the overlay); the link's target — even outside the folder or on another filesystem — is never written. The temp is created next to the destination's own path (no `realpath`) and renamed over it. The destination's `rwx` bits (`& 0777`) win over the source's (so private content can end up more permissive, as with `cp`); setuid/setgid/sticky are never carried over, and `chmod` is applied only to a regular temp file (a symlink source is copied as a link and its target's mode is never touched). Not preserved: owner/ACL/xattrs/SELinux context of the old file, and hardlinks to it (the other names keep the old content). Needs room for two copies (clear error on ENOSPC, original kept). In a folder where no sibling can be created (read-only/sticky) it falls back to the previous GIO in-place replace (which refuses with its own error there). Non-native destinations (smb/sftp/mtp) keep the plain in-place `g_file_copy(OVERWRITE)`: no FO-01 protection there.
- A destination is removed after a failed/cancelled copy only when the existence query returned `G_IO_ERROR_NOT_FOUND` explicitly before the copy AND the copy was not an OVERWRITE retry (exclusive create, so the file is provably ours); any other query error means "unknown" and nothing is deleted (the unreachable `err.reset()`-before-check cleanup in `handleError` is gone).
- Copy into the same folder creates `Nome - Cópia`, `Nome - Cópia (2)`…; move into the same folder is a silent no-op.
- Vanished source (copy/move) and missing destination folder (restore from trash) now emit a MODERATE error instead of failing silently.
- The "delete permanently instead of trash?" prompt defaults to No (also Escape).
- `UntrashJob` forwards the move subjob's `errorRequested` (the dialog only listens to that signal), so restore errors are really shown.
- `FileOperation::hadErrors()` (ABI addition; true only for severity >= MODERATE, i.e. what the dialog shows); `pasteFilesFromClipboard()` clears a cut selection only after the move finished without errors/cancel and the clipboard is unchanged.
- Not done: FO-05 (folder-over-folder move merge; "Ignorar" on a folder).

Patch 0004 (startup, docs/fidelity/startup-blocking.md): `Fm::PlacesModel`'s constructor asked `g_file_query_exists("trash:///")` ON THE GUI THREAD. With a gvfsd-trash that never answers (a dead network mount listed in /etc/fstab), the constructor of the side pane, i.e. the construction of every main window, never returned. The query now runs on a GLib pool thread (`g_task_run_in_thread`); the constructor waits for the answer at most 300 ms (condition variable): a healthy gvfsd-trash answers in a few ms, so the Trash row (at the same place, after Desktop) is there when the constructor returns, as before; with a stuck daemon the constructor goes on and the row is inserted from the callback of the task when (if) the answer is "yes" and a model destroyed meanwhile is protected by a `QPointer`. `setShowTrash(false)` before the answer makes it unwanted. Until the answer arrives `showTrash()` is false.

Patch 0005 (self-contained installation, w20; regression: `tests/libfmdata` CTest `libfm-data-dir`, `tests/test_embedded_paths.py` CTest `private-libfm-embedded-paths`, and `scripts/fidelity/check-private-libfm-runtime.py`): upstream bakes the absolute INSTALL PREFIX of the build into the binary (`LIBFM_QT_DATA_DIR`) and reads `terminals.list`, `archivers.list` and `translations/` from it. A private copy built in a worktree therefore lost them as soon as that worktree was removed. Now `core/datadir_p.h` resolves the directory at run time from the location of the loaded `libfm-qt6.so` (`dladdr`): **`<dir of the .so>/../share/libfm-qt6`**, which is the layout of the overlay prefix (`<prefix>/lib` + `<prefix>/share/libfm-qt6`) and of the portable prefix (`scripts/portable_prefix.py` copies the data there). The compiled-in `LIBFM_QT_DATA_DIR` is only the fallback and is now the system path `/usr/share/libfm-qt6` (never the build prefix). `scripts/fidelity/build-libfm-overlay.sh` also builds with `-ffile-prefix-map` so no source/build/prefix path of the worktree stays in the `.so` (asserts, debug info); `check-private-libfm-runtime.py` FAILS when the `.so` embeds a host path (`/home/...`, `/mnt/...`, ...) that is not inside the package. Moving or copying the overlay prefix (or the portable prefix) to another place keeps working with no rebuild.

```text
da601e59469176578f9385e8ae5d4d4edbca2aca1ba045b5b67f691876137fc7  src/core/terminal.cpp
709c40dd6cf13478c770442960b2c6224ed01bc59eadaf3dc488e1da4b0129a8  src/core/archiver.cpp
14d67a8370cae51bcac32cbe458451e8c3252293caeb7eb876a4192f8035bded  src/libfmqt.cpp
41d445b8294423cdfa54ea41ff6fe2953130720fe1b87a2db4f203e54f1ded54  src/CMakeLists.txt
```

Patch 0006 (performance, w28, docs/perf/proposals.md B1; regression: `tests/libfmdata/tst_foldermodelindex.cpp`, CTest `libfm-foldermodel-index`): `Fm::FolderModel::findItemByFileInfo()` scanned the whole item list for every thumbnail that arrived (`onThumbnailLoaded`) and for every changed file (`onFilesChanged`): O(n^2) for a folder of 50 000 files (65 % of the CPU of opening one in a Release build, 86 % in Debug). The model now keeps a hash index `FileInfo* -> row` that answers exactly what the scan answered (the FIRST row whose info is that pointer; nothing for a pointer that is not shown): appended rows are added, a replaced info swaps its key, `removeAll()` empties it, a removed row (the rows behind it move up) drops it and the next lookup rebuilds it in one pass, and a pointer shown twice (never produced by `Fm::Folder`, but not impossible in a virtual folder) switches the index off for that model (the old linear scan) until `removeAll()`. No file is read or written differently and no signal changes; the class gains private members (an ABI change like the other patches: rebuild the application against the overlay).

```text
0b01584cca6c7f1122686e8a6310d8358dc51ab7b9058f758dd77c1463e534f6  src/foldermodel.h
561ae4dba62b09271f14e017e582b40449810ae876762ff7e2598f6c35cbdcf5  src/foldermodel.cpp
```

Patch 0007 (performance, w45, docs/fidelity/live-updates.md LACUNAS 1; regression: `tests/libfmdata/tst_folderevents.cpp`, CTest `libfm-folder-events`): `Fm::Folder` kept the monitor events it had not processed yet (files to add, to update, to delete) in three `std::vector<FilePath>` and ran `std::find` (`g_file_equal` per element) over them for EVERY event, plus a `std::remove` for every re-created or deleted file: a folder that gets N events at once cost O(N^2). Another process creating 10 000 files froze the window ~4 s (47x the CPU of 1 000 files; main thread, Debug, one core: 5.4 s). The three queues are now `Fm::PathQueue` (`core/pathqueue_p.h`, a private header like `jobpausegate_p.h`): an insertion-ordered list with a hash index over its nodes (`contains`/`append`/`erase` in O(1), the walk in insertion order). The behaviour is the one of the vectors: a path is queued once, the order is the order of the first queuing, deleting takes every copy out and keeps the order of the others, the deletion loop of `processPendingChanges()` still keeps the names the folder does not list yet. No thread, no timer, no signal changes; the class gets different private members (an ABI change like the others: rebuild the application against the overlay). Measured (real app, one core, Debug, 2000-file folder, CPU time of the main thread): 1 000 files 56-93 ms -> 27-40 ms, 10 000 files 4.7-5.4 s -> 0.17-0.19 s, 20 000 files 17.0 s -> 0.28 s.

```text
2150bf36510de4fc43ff5315ada701201c8ff21874931c58a67c7fe809581e06  src/core/folder.h
271b55799b99cc5f0ae97e425f3578a2caba0d267370d271af1e2fa77ceda370  src/core/folder.cpp
```
