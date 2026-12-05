# Automatic refresh of folders and files (w43-live)

Request: «mudanças nas pastas e arquivos aparecem automaticamente, sem precisar recarregar a página e sem que isso consuma muitos recursos do sistema,
sobretudo em hardware antigo» (changes to folders and files appear automatically, without needing to reload the page and without consuming many system resources,
especially on old hardware). First MEASURE WHAT ALREADY UPDATES BY ITSELF (libfm-qt + inotify), then fix only what is missing and belongs to the app.

Everything below was measured with `tests/live/tst_liveupdates.cpp` (CTest `live-updates`, `live-updates-noinotify`, `live-updates-nowatches`, `live-updates-fuse`): real offscreen windows, private folder,
**another process** (`sh`, `touch`, `mv`, `ln`, `chmod`, `head -c >>`, `seq | xargs touch`, our own FUSE server) makes the change, the test waits for the CONDITION (never for a fixed time)
and measures the latency in ms (wall clock only for latency; CPU always by `CLOCK_THREAD_CPUTIME_ID`/`CLOCK_PROCESS_CPUTIME_ID`). `LIVE_MEASURE=1 LIVE_MATRIX=<file.tsv>` only measures and writes the matrix;
without `LIVE_MEASURE` each row is ASSERTED: what updates keeps updating and the known gaps (`kGaps` in the test) stay gaps (a gap that starts working fails the test until it leaves the list).
Machine with load ~7-10 (other agents), Debug (-O0), `taskset` on 1 core for the CPU measurements; `-1` = did not update within 6 s.

## What libfm-qt already does (code reading + measurement)

* `Fm::Folder` attaches a `GFileMonitor` (inotify) to the directory (`g_file_monitor_directory(..., WATCH_MOUNTS)`). Each event (CREATED/CHANGED/ATTRIBUTE_CHANGED/DELETED) goes into a queue
  (`paths_to_add/update/del`); a `QTimer(0)` (`processPendingChanges`) launches ONE `FileInfoJob` for the whole batch and emits `filesAdded/filesChanged/filesRemoved` (one signal per batch,
  not per file) → `FolderModel` → view. GIO's 800 ms limit applies only to `CHANGES_DONE_HINT`, which libfm ignores: the `CHANGED` events go out immediately. Measured: **2 to 16 ms** from the end of the external command to the screen.
* `Folder` is shared (cache by path): several tabs on the same folder use THE SAME object (inactive tab: 0 ms, no extra cost).
* Full reload (`Folder::reload`): F5/«Atualizar» (Refresh) (`TabPage::reload`), a `CREATED` event of the folder itself, mounting/unmounting under the folder, and folders WITHOUT a monitor after renaming (`explorerrenameprompts.cpp`).
  The app had no other reload (not even on focus).
* Inactive/minimized window: nothing changes in libfm (the model is updated the same way, for free); offscreen does not really minimize (the row records this).
* The cache flag is the sharing of the `Folder` itself; there is no reload on focus.

## Table: surface × change → updates by itself? (latency ms; before the fixes = HEAD 539d186b)

Typical latencies (range of 3-6 repetitions). «=» = same as the row of the first surface.

| Surface | create | delete | rename | append (size) | touch (date) | chmod | create/delete subfolder | new / broken link | move in / out | rename extension (type/icon) |
|---|---|---|---|---|---|---|---|---|---|---|
| Details | 5-8 | 3-5 | 4-9 | 5-10 | 4-7 | 4-6 | 6-7 / 2-5 | 6-9 / 5-8 | 5-8 / 13-16 | 3-12 |
| Small icons (`s`), medium (`m`), large (`l`), huge (`xl`) | = | = | = | = | = | = | = | = | = | = |
| List | = | = | = | = | = | = | = | = | = | = |
| Tiles / Content | only exist in This PC (folders do not have these modes: `explorerViewModeSpec`, «NOT AVAILABLE») | | | | | | | | | |
| Folder with an active filter | 8-14 (matches) / stays hidden (does not match) | 2-8 | 5-8 (enters) / 2 (leaves) | 5 | – | – | – | – | – | – |
| Folder sorted by Name / Type / Size / Date | the item moves to the right place in 4-6 ms in each of the 4 columns (compared with a fresh reorder) | | | | | | | | | |
| Open/Save dialog (`--file-dialog`) | 12 | 2 | 9 | – | – | – | – | – | – | – |
| Trash (items placed by another process, 1st activation of `gvfsd-trash` slow) | 13 | 3 | – | – | – | – | – | – | – | – |
| Several tabs on the SAME folder | active 7-12; inactive 0 | | | | | | | | | |
| Inactive / minimized window | 5-9 | | | | | | | | | |
| Thumbnails (image rewritten by another program) | 12-14 (mtime in whole seconds: a rewrite in the SAME second keeps the old thumbnail) | | | | | | | | | |
| Details pane (selected item grows / is renamed) | 6-7 / 6 | | | | | | | | | |
| Status bar | counter +1: 8-10 · −1: 2-7 | | | | | | | | | |
| Status bar: «N itens selecionados  tamanho» (N items selected  size) | size of the selected item that grows: 5 ms · selected item deleted: ~300 ms (libfm's 200 ms delay to announce the selection) | | | | | | | | | |
| Navigation pane | bookmark added by another program (`gtk-3.0/bookmarks`): 3 ms; bookmark's folder deleted: the row stays (Windows also keeps the shortcut) | | | | | | | | | |
| This PC (the app's fake source, `tests/computer` has the examples) | drive appears/disappears when the source notifies: 0 ms (the GIO source connects 9 `GVolumeMonitor` signals + 150 ms debounce) | | | | | | | | | |

### Gaps measured at HEAD (all `-1`, 6 s) and what changed

| Surface | Change | Before | After |
|---|---|---|---|
| Home | recent file deleted by another program | **-1** (only updated when touching pinned/favorites) | 2-3 ms on returning to the window |
| Home | file opened in another program (`recently-used.xbel`) | **-1** | ~125 ms (1 `GFileMonitor` on the xbel, only with the page shown) |
| Home | Quick access folder deleted from outside | **-1** | 2 ms on returning to the window |
| This PC | free/used space (the GIO source kept the capacity forever) | **-1** (1→1 queries) | re-query on returning to the page and on reactivating the window (at most 1 per 2 s); the old number stays on screen until the new one arrives |
| Address bar | chevron of the last crumb when the 1st subfolder appears / the last disappears | **-1** (only on the next layout, 3 s later) | ~245 ms (no polling: libfm's notice reopens the probe; 1 `stat` of the mtime in a worker) |
| Folder on FUSE/sshfs/NFS/SMB (change made by the server) | create / delete | **-1 / -1** (F5 shows it in 10 ms) | 0.3-0.6 s in the test (test intervals 0.3 s); in real use 8 s → 16 s → 32 s |
| System refuses inotify (instance limit: `Unable to find default local file monitor type`; or watch limit: GIO creates the monitor and it never fires) | create / delete | **-1 / -1** (only `qDebug`, no warning) | 0.3-0.6 s in the test (both cases) |

Still gaps (§ GAPS): `search://` search results (-1/-1). The burst of 10,000 files is no longer a gap (w45, libfm-qt patches `0007`, `0009`, `0010`: section «Burst»).

## Burst (another process creates N files at once; folder of 2,000 items open in Details, 1 core)

| N | all appear | main-thread CPU (until complete / +1.5 s) | process CPU | longest event-loop stall | `rowsInserted` batches |
|---|---|---|---|---|---|
| 1,000 | 575-1,363 ms | 64-129 ms / 76-151 ms | 305-709 ms | **29-37 ms** | 2-3 |
| 10,000 | 8,692 ms | **3,022 ms** / 3,037 ms | 5,734 ms | **4,132 ms** (the window freezes for 4 s) | 3 |

**After (w45; `tst_liveupdates burst`, same script; patches `0007-folder-event-queues` + `0009-foldermodel-batch-remove` + `0010-fileinfojob-no-can-trash`):**

| N | all appear | main-thread CPU (until complete / +1.5 s) | process CPU | longest event-loop stall | `rowsInserted` batches |
|---|---|---|---|---|---|
| 1,000 | 981 ms | 66 ms / 90 ms | 575 / 599 ms | **19 ms** | 2 |
| 10,000 | 4,949 ms | **289 ms** / 315 ms | 2,787 ms | **149 ms** (before 4,132 ms) | 3 |

The row `rajada 10000|laço de eventos nao trava` (burst 10000|event loop does not freeze) left `kGaps` and is now asserted on every run (the 10,000 row no longer depends on `LIVE_BIG=1`).

Measured with the real app separately (`.state/p8/w45/burst_cpu.py`: `explorerqt` Debug offscreen, ONE core, private HOME/bus, folder of 2,000 items; main-thread CPU by `schedstat`, not wall clock; 3 alternating before/after rounds, same binary, only `libfm-qt6.so` changes):

| another process does | before (main-thread CPU) | after (patches 0007+0009) | process CPU before → after |
|---|---|---|---|
| creates 1,000 | 65-98 ms | 27-55 ms | 0.55-0.87 s → 0.50-0.76 s |
| creates 10,000 | 5.2-6.5 s | **0.20-0.24 s** | 9.9-12.6 s → 5.6-5.8 s (0010: → 2.5-2.9 s) |
| creates 20,000 | 9.8-13.0 s | **0.56-0.66 s** | 17.9-19.5 s → 11.8-16.4 s |
| deletes 10,000 (2,000 remain) | 9.7-17.2 s | **0.09-0.16 s** | 9.7-17.2 s → 0.11-0.18 s |
| renames 10,000 (delete + create) | 15.6-20.2 s | 5.5-10.3 s (the rest is painting and the `FileInfoJob`) | 20.8-26.2 s → 10.3-17.3 s |
| `touch` on 10,000 existing | 1.6 s | 0.12 s | 5.9-6.4 s → 4.2-5.4 s |

Fixes (libfm-qt, 1 patch per topic): **0007** replaces the three `std::vector<FilePath>` of `Fm::Folder` (files to add/update/delete) with queues with a hash index (`Fm::PathQueue`);
**0009** makes `FolderModel::onFilesRemoved` remove a batch in one pass and in blocks of consecutive rows (a linear search + a middle `erase` + a `rowsRemoved` per file: O(n²));
**0010** removes `access::can-trash` from `FileInfoJob`'s per-file query (in a folder outside the trash's filesystem, GIO re-read the mount table for every file: ~45% of the worker). What remains of the process's
CPU in a creation burst is the `FileInfoJob` (statx + MIME type of 10,000 files, in a worker; Release is ~10× smaller).

After the burst of 1,000 and of 10,000: the **selection** (one selected and current file), the **scroll** (same top item, identical `scroll`) and the **open rename editor** survive.
libfm merges the burst into 2-3 row insertions (not one per file): the app does NOT need its own UI timer.

**Where the 3 s of the 10,000 burst go** (SIGPROF 1 kHz sampler, real app, `explorerqt` Debug, folder of 2,000 + 10,000 created): 45.6% of the samples are in
`Fm::Folder::onFileChangeEvents` → `std::find` over `paths_to_add/update/del` (`std::vector<FilePath>`) with `FilePath::operator==` (`g_file_equal`), **for EACH event**:
quadratic (64 ms for 1,000 → 3,022 ms for 10,000 = 47× for 10× more). Another ~39% is the linear work of the `FileInfoJob` (statx of 10,000 files, in a worker).
(It was libfm-qt code: fixed by patch `0007`, see above.)

## Idle cost (real offscreen app, 1 core, folder of 50,000 files + tabs of 5 files)

`tests/live/idle_cost.py` (one folder of 50,000 empty files + N-1 folders of 5 files, one tab each, `taskset` on core 3, 10 s idle after the CPU goes quiet; CPU = `utime+stime` of `/proc/PID/stat`,
wakeups = context switches of all threads; offscreen: without Xephyr's X, hence ~0.2/s instead of the ~3/s of the w38 bench with Xephyr; what matters is BEFORE × AFTER). Debug (-O0).

| tabs | before: CPU ms/s | before: wakeups/s | after: CPU ms/s | after: wakeups/s | inotify watches (= open folders) | RSS | threads / fds |
|---|---|---|---|---|---|---|---|
| 1 | 0.0 | 0.2 | **0.0** | **0.2** | 2 | 258 MB | 8 / 18 |
| 10 | 0.0 | 0.2-0.3 | **0.0** | **0.2** | 11 | 262 MB | 8 / 18 |
| 50 | 0.0 (one sample 1.0) | 0.2-0.5 | **0.0** | **0.2-0.4** | 51 | 282 MB | 8 / 18 |

Idle stays at 0 ms/s and with no new wakeups: there is no timer on a local folder (`ExplorerLiveWatch` only turns the timer on for a blind folder). The watches are 1 per open folder (libfm), which the app already did.

Burst of 10,000 files in the real app (folder of 50,000, total process CPU until quiet, 3 alternating repetitions, machine with load 11-15 and the full CTest running):
before 9.8 / 11.8 / 15.2 s; after 14.4 / 13.9 / 15.7 s. The variation between repetitions of the SAME binary (±50%) is larger than any difference: the app neither gains nor loses here (the changes only run 2-3 times per burst, on each
`statusChanged`). The burst of 1,000 on the main thread: before 64-129 ms, after 90-99 ms (+1.5 s of calm: 111-118 ms). Wakeups during the burst ~2,000-3,300/s (libfm alternates between the interface thread and those of the `FileInfoJob` by
`BlockingQueuedConnection`; that is libfm's: see GAP 1).

## What was fixed in the app (cheapest design, no polling where there is inotify)

1. **Home** (`explorerhomesource.cpp`, `explorerhomepage.cpp`, `tabpage.cpp`, `mainwindow.cpp`): while the page is SHOWN, a `GFileMonitor` on the `recently-used.xbel` file (the
   SAME inotify instance the process already uses: the per-user limit is 128 instances and this machine has already exhausted it; a `QFileSystemWatcher` would use one more) schedules the re-read (the 120 ms debounce that already existed); nothing stays on with the page hidden. On returning to the window (`WindowActivate`) the page re-reads (a
   worker does the `stat`s of the rows; coalesced by the existing logic). No timer.
2. **This PC** (`explorercomputersource.cpp`): the capacity was queried ONCE per drive and kept forever. Now `setActive(true)` and the window's reactivation mark the
   capacities as stale and ask again (asynchronous, at most 1 round per 2 s; the old value stays on screen until the new one arrives: no flicker).
3. **Address bar** (`explorerbreadcrumb.cpp`): the arrow of the last crumb («has a subfolder?») was only re-asked on a new layout. Now libfm's content notice (the same one that updates the
   status bar) schedules ONE re-ask in 250 ms (one mtime `stat` in a worker; nothing runs while nothing changes; burst = one question).
4. **Folders without a useful monitor** (`explorerlivewatch.*`, 1 per window): only looks at the folder of the visible tab of an ACTIVE window, shown and not minimized.
   * A LOCAL folder with inotify costs **1 `statx`+`statfs` in a worker on opening** (to classify the filesystem) and **nothing afterwards** (no timer: proven by `looksTaken()==1` after
     changes and after 2 s, in test `localFolderCostsNothing`).
   * «Blind» = the monitor failed (`hasFileMonitor()==false`: inotify refused), OR no inotify instance of THIS process holds a watch on the directory (read from `/proc/self/fdinfo`, in the worker;
     this is what happens with the watch limit: GIO creates the monitor and it never fires; re-checked once 1.5 s later before concluding), OR the filesystem is one where the other side changes without notice (FUSE, NFS, SMB/CIFS, 9p, Ceph, AFS...,
     decided by `statfs`, in a worker: a dead mount hangs the worker, never the interface; at most 3 live workers). Then, a `statx` of the directory's mtime (a short worker, a detached `pthread` like the
     app's other queries) every **8 s**, doubling (16, 32 s) while nothing changes, going back to 8 s when something changed; if the mtime changed, `Folder::reload()`. Stopped while the window is inactive,
     minimized, or hidden; on returning to the window it looks immediately (at most 1 per 2 s). **No option** (there is no new text, 0 i18n): where it is not needed, it does not exist.
   * Declared limits: the DIRECTORY's mtime only changes on create/delete/rename; a file that only grows on a remote server is not seen (F5). `/proc` and `/sys` do not notify and are not probed.
   * Not tested: `sftp://`/`smb://` through GVfs (no network in this environment): they are non-native folders, outside the probing; the gvfs daemons have their own monitor.

## Remaining GAPS (by importance to the user)

1. ~~Burst of 10,000+ files freezes the window ~4 s~~ — **solved in w45** (libfm-qt patches `0007`, `0009`, `0010`; measurements in section «Burst»): the longest event-loop stall went from 4,132 ms to 149 ms
   and the main-thread CPU from 3.0 s to 0.29 s (10,000 files). What remains is the linear work of the `FileInfoJob` on a separate thread (on ONE core it still competes with the window).
2. **Search results (`search://`)** do not stay live: the result of `FileSearchDialog` is a single sweep (libfm's search job has no monitor). Product decision (Windows updates the
   search in progress): re-running the search on receiving the notice of any root folder would cost a recursive sweep per event.
3. **Home open and window ACTIVE**: a file deleted by another program only disappears on returning to the window (there is no monitor per file/pinned folder: it would be 1 watch per row).
4. **Symbolic link whose target was deleted**: the «broken link» icon does not change (inotify does not notify the link's folder). F5.
5. **FUSE/NFS/SMB**: a file that only GROWS on the server, and attributes, do not change the directory's mtime: F5 (limit of the cheap probing, described above).
6. Thumbnail of an image rewritten in the same second as the previous one (mtime in whole seconds, the thumbnail cache's rule).
7. No visible warning when inotify is refused (only `qDebug`): the folder now stays live through the slow probing; a warning would require new text in 53 languages (owner's decision).

## How to reproduce

```
.state/w31-build.sh tst_liveupdates explorerqt
LIVE_MEASURE=1 LIVE_MATRIX=/tmp/m.tsv .state/live-run.sh               # measures everything (W43_PIN=3 pins the core)
.state/w31-run.sh '^live-updates'                                       # the 3 CTests: asserts
tests/live/idle_cost.py <explorerqt> <overlay/lib> --tabs 1,10,50 --files 50000 --cpu 3 [--burst 10000]
```

`tests/live/fuse_ns.py` mounts, inside `unshare -Urm`, a minimal FUSE that SHOWS a folder (changes made in it never generate an event at the mount point); `tests/live/noinotify.c` is an
`LD_PRELOAD` whose `inotify_init*` fails with `EMFILE` (instances exhausted) or, with `NOINOTIFY_WATCHES=1`, whose `inotify_add_watch` fails with `ENOSPC` (watches exhausted). None touches the real HOME, trash, or devices.
