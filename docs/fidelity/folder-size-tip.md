# Folder size in the item tip (p11)

Request of the project owner: the size of a folder appears every time the pointer rests on it, even if it has to grow while it is
added up, as long as it costs as little as possible and never blocks anything.

Labels: **MEASURED** (reference VM, w17), **CHOICE** (a decision of this project), **TESTED** (a test pins it; the test is named).

## 1. What the tip shows

The tip of a folder keeps the measured Windows 11 order (w17, `docs/fidelity/hover-states.md`): creation date, size, up to three
folder names, up to three file names. Only the size line changed:

| State | English | Portuguese (source) |
|---|---|---|
| nothing counted yet | `Size: calculating…` | `Tamanho: calculando…` |
| counting (partial sum, grows) | `Size: 1.20 GB (calculating…)` | `Tamanho: 1,20 GB (calculando…)` |
| done | `Size: 1.23 GB` | `Tamanho: 1,23 GB` |
| a previous total is known, the folder is recounted | `Size: 1.23 GB (calculating…)` (the old total, replaced only by the new total) | idem |
| empty folder | no size line (`Empty folder` alone, as before) | |
| remote/pseudo file system, Recycle Bin, virtual places | no size line | |

The size uses the same formatter as the rest of the tip (`explorerInfoTipSize`: "N bytes" below 1 KB, then three significant digits).

- **MEASURED (w17)**: Windows shows the size line only when it can add the folder up quickly; for a large folder it leaves the line out.
- **CHOICE**: here the line is always there and grows while it is counted, because the owner asked for it. The word "calculating" in
  parentheses tells a partial sum from a total; Windows has no such state, so the wording is plain en-US (`tools/i18n/en_catalog.py`)
  and batch 20 (`tools/i18n/batches/p11-foldersize-batch20.json`, ids 1996-1997) gives the other languages the word of their file properties.
- **TESTED** (`explorer-foldersize-tip`, `sizeGrowsInPlaceThenShowsTheTotal`): on a slowed-down 20 000-file folder the tip went
  `calculando…` -> `831 bytes (calculando…)` -> ... -> `19,2 KB (calculando…)` -> `19,5 KB`, in the SAME tip widget, at the same position,
  with the measured box height (15 px per line + 5) at every step, at most 4 updates a second. A second hover shows the total at once
  from the cache, without a walk.

Before this change the tip added the tree up on the tip's own probe thread with a 70 ms / 20 000-entry budget and dropped the line when the
budget ran out. That bounded walk is gone; the item's `ToolTipRole` text no longer contains a size line (the line is added only when the
tip is shown, `explorerShowItemTip`).

## 2. How it is counted (`pcmanfm/explorerfoldersize.{h,cpp}`)

- ONE worker thread for the whole process (`pthread`, detached, 256 KiB stack), created on the first folder hover and then parked on a
  wait condition: no timer, no wakeup while nobody hovers a folder. It runs at nice 19 (`setpriority` on its tid) in the idle I/O class
  (`ioprio_set`, `IOPRIO_CLASS_IDLE`). **TESTED** (`serviceRunsOneLowPriorityWorkerThatSleepsAtRest`: nice 19, I/O class 3, state S,
  0 context switches in 1 s at rest, still one thread after six requests).
- One count at a time: a new request cancels the running and the pending one. Cancelling = an atomic flag checked before every directory
  entry. **TESTED**: 28 us-1.2 ms from the cancel to the walk's return (`twoHundredThousandFilesCostAndCancel`,
  `serviceCancelStopsTheWalkWithin50ms`, `leavingTheItemCancelsTheCount`; bound 50 ms).
- The walk: `open` of the hovered folder (it may itself be reached through a link: it is shown as a folder), then
  `fdopendir`/`readdir`/`fstatat(AT_SYMLINK_NOFOLLOW | AT_NO_AUTOMOUNT)`/`openat(O_NOFOLLOW | O_DIRECTORY)` below it, at most 128 open
  directories (deeper levels are walked later from their path).
  - symbolic links are never followed (a loop or a link to a huge tree costs nothing); a link, FIFO, socket or device counts as an item
    without bytes; **TESTED** (`walkAddsTheTreeUpWithoutFollowingLinks`: link to a file, link outside, `.` and `..` loops, a FIFO).
  - another file system (st_dev differs from the hovered folder's) is not entered: **TESTED** (`anotherFileSystemIsNotEntered`: `/dev`
    with a 100 GiB sparse file in `/dev/shm`).
  - **CHOICE**: a hard-linked file counts once per count (like `du`), so two names of one file do not double the total.
  - **CHOICE**: the APPARENT size (`st_size`), what the Windows "Size" line shows: a sparse 1 GiB file counts 1 GiB.
  - a sub-folder that cannot be read (permission denied, vanished) is skipped and the rest is added up: **TESTED**
    (`unreadableFolderIsSkippedAndCounted`); names that are not UTF-8 are walked as bytes (**TESTED**).
- Partial sums are published every 64 entries; the tip reads them 40 ms after it appears and then every 250 ms (a single-shot timer that
  runs only while a count of the hovered folder is in progress).

## 3. Never blocking the GUI

- The GUI thread makes no system call on the folder (not even a `stat` of the hovered folder): it reads `/proc/self/mountinfo` (kernel
  memory) to rule out remote mounts by path, and everything else happens on the worker.
- The tip follows the count only while it is up: the pointer leaving the item or the view, the tip hiding, a model reset/layout change or
  the view's destruction stop it (cancel + no timer, no event filter, no connection left). **TESTED** (`leavingTheItemCancelsTheCount`:
  worker idle 0 ms after the Leave, no wakeup of the worker in the next second).
- The size line is added only once the tip's own short listing answered (it lists names or says `Empty folder`): when that listing
  runs out of its time budget (a very slow disk) the tip keeps the date alone, as before, rather than a size that could stand for an
  empty folder.
- **TESTED** (`helpEventOverAFifoReturnsAtOnce` in tst_hover, all three DPRs): the tip over a FIFO returns at once.
- **TESTED** (`guiStaysResponsiveAndRestCostsNothing`, 200 000 files): a 16 ms GUI timer was never late (largest gap 16.5-20.2 ms); wakeups of the
  GUI thread in 3 s at rest: 3 before the hover, 1 after it.

## 4. What is not counted

- **CHOICE**: remote and pseudo file systems are not walked and get NO size line (the least surprising choice: a "calculating…" that would
  cost network round trips, or a "not calculated" line on every share, would be noise). Remote = CIFS/SMB/SMB2, NFS, 9p, AFS, Ceph, Lustre,
  Coda, GPFS, BeeGFS, and every FUSE mount except `fuseblk` (local NTFS/exFAT): rclone, sshfs, gvfsd-fuse, s3fs... Decided twice: by the
  mount table on the GUI side (no call on the folder) and by `fstatfs` magic on the worker. Pseudo = proc, sysfs, cgroup, debugfs, tracefs,
  autofs and friends. **TESTED** (`kindByMagicAndMountTable`, `pseudoFileSystemIsNotWalked`, `fuseServerIsNotWalked`: a real FUSE server of
  `tests/live/fuse_ns.py` in `unshare -Urm`, the walk says Remote and reads nothing while a listing of the same mount works;
  `remoteAndEmptyFoldersHaveNoLine` in the window).
- URIs that are not `file:` (Recycle Bin `trash:///`, `network:///`, `computer:///`, `sftp://`...) have no size line: no local path.
- **CHOICE**: This PC lists drives and places that have no local folder path of their own in the view: their tip is unchanged (no size line).
- **CHOICE**: `/` is counted like any other local folder, on its own file system only (no `/proc`, `/sys`, no other mounted disk).
- The file dialog does not use this tip (its items show a plain tooltip with the cut name only), so it is unchanged.

## 5. Cache

**CHOICE**: an in-memory LRU of 256 totals (path -> bytes, files, folders, folder mtime/ctime, dev/ino, time of the count; a few KB).
Why: hovering back and forth over the same folders is the common case, and a known total shown at once is better than a number that
restarts from zero. A cached total is trusted without a walk for 60 s when the folder itself (mtime/ctime/inode, checked by `fstat` on the
worker) did not change; otherwise it is shown at once with "(calculating…)" while the folder is recounted, and replaced only by the new total
(never by a smaller partial sum). No inotify (recursive or not), no persistence. **TESTED** (`serviceCacheAnswersAtOnceAndRevalidates`).

## 6. Cost (measured)

All numbers: Debug build, warm page cache, this machine (loaded by other builds).

| What | Number |
|---|---|
| walk of 200 000 files (200 folders), worker thread CPU (`taskset -c 0` and in the ctest run) | 262-391 ms (about 130-195 ms per 100 000 files) |
| GUI thread CPU, one hover of the 200 000-file folder until the total (incl. the test's 16 ms probe timer) | 9.0-25.1 ms |
| GUI thread CPU, first show of the tip | 1.8-3.6 ms |
| cancel -> walk returned | 28 us-1.2 ms |
| GUI thread wakeups in 3 s at rest, before / after a hover | 3 / 1 |
