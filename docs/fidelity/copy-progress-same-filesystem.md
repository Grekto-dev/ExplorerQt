# Copy progress stuck at 0% (same filesystem) — diagnosis

QA of the installed app: title "0% concluído" (0% complete) with 2.27 GB of 5.37 GB already copied (a sparse file); in another sample "39%"; a copy of 3 files went 0→33→66%, that is,
per file and not per byte.

## Root cause (proven; it is NOT the app's patch)

`Fm::FileTransferJob` computes progress by bytes (`FileOperationJob::progress()` = (bytes of finished files + bytes of the current file) / total) and feeds the
"bytes of the current file" only from the `g_file_copy()` callback. GIO 2.80 (the system glib), for a local source and destination ON THE SAME filesystem, makes **a single**
`copy_file_range(fd_in, fd_out, len = whole file)` and calls the callback **once**, at the end, with 100%. Across different filesystems (`EXDEV`) it falls back to 1 MiB `splice` and
calls the callback every MiB.

Measured (300 MiB files, deleted afterwards; sources in `.state/p8/w40-debug4/`):

| scenario | `g_file_copy` directly | `Fm::FileTransferJob::progress()` (app overlay) |
|---|---|---|
| ext4 → ext4, dense | 1 callback (100%), `strace`: `copy_file_range(…, 314572800)` | 0% until done, then 100% |
| ext4 → ext4, sparse | 1 callback | 0% until done, then 100% |
| tmpfs → ext4 | 301 callbacks, `copy_file_range` = EXDEV, then 1 MiB `splice` | 64.7% in the middle of the copy |

The call is the same as in the original libfm-qt (`copyRegularFile` already used `g_file_copy` with `gfileCopyProgressCallback`; the `0003-file-operation-data-safety` patch only puts the copy
into a temporary file `.fm-xxxxxxxx.partial` when overwriting and does not change the progress). What stops at 39% is a copy across filesystems or a file that fell back to `splice`.

Effects that come from the same cause (inferred from the same `strace`, not measured on a large file): the Pause button (patch 0002, `waitWhilePaused()` is only called inside the callback) and
Cancel only act when the system call returns, that is, at the end of the file, in a local copy on the same filesystem.

## Original plan (the "Complete" fix was applied: see "Fix applied" at the end)

In `FileTransferJob::copyRegularFile` (new patch `0007-…`), for regular native source and destination:
1. **Minimal**: while `g_file_copy` blocks, a lightweight thread polls `statx(destination or .partial).stx_size` every ~250 ms and calls `setCurrentFileProgress(total, size)`. It only gives
   per-byte progress (bar, %, speed, remaining time); Pause/Cancel still act only at the end of the file.
2. **Complete**: for the same filesystem, copy the contents in 8 MiB blocks with `copy_file_range` (cancellation and pause between blocks, exact progress; reflink
   stays instantaneous through the `FICLONE` attempt) and leave `g_file_copy` only for metadata (`G_FILE_COPY_ALL_METADATA` is not separable: reapply permissions, mtime,
   xattrs). More code and a new data-safety audit (0003).
Test (to be written with the fix): the `job.cpp` from `.state/p8/w40-debug4/` as a QtTest test with the new overlay; since copying 300 MiB in the page cache takes ~0.1 s, the test must
use a test seam (injectable size probe/`statx` and a simulated blocking `g_file_copy`) to see `progress()` grow before the end; RED = overlay without the patch.

App-only alternative (without libfm): have the app's own dialog (`ExplorerTransferDialog`) probe the destination size by name (`destination folder/source name`); discarded as
fragile (conflict with "keep both", overwrite via `.partial`, automatic renaming).

## Fix applied (w45, patch `patches/libfm-qt/0008-copy-in-blocks.patch`)

`FileTransferJob::copyFileData()` itself copies, in 8 MiB blocks (`copy_file_range` per block; 1 MiB `pread`/`pwrite` if the kernel/FS does not offer it), the regular file with content, from a local source and
destination **on the same `st_dev`**; after each block it calls `setCurrentFileProgress()`, and BEFORE each block it checks the pause gate (`waitWhilePaused()`) and cancellation. The whole-file `FICLONE`
(what GIO does on btrfs) is still tried first; metadata (mode, dates, xattrs) goes through `g_file_copy_attributes()` with the same flags as GIO, errors ignored as in GIO. Everything else stays in the
previous `g_file_copy()`: another filesystem (which already had per-MiB progress), an existing destination, `OVERWRITE` (the return to "replace in place" from 0003), a symbolic link (copied as a link), a size-0 file,
remote providers and any failure to open/create (the errors/EXISTS are GIO's). The destination is created exclusively (`O_EXCL|O_NOFOLLOW`) and a failed/cancelled copy removes it again if the name is still the file
created there; a copy over an existing file still goes to `.fm-xxxxxxxx.partial` (0003), which also goes through the new copier, and Cancel in the middle leaves the original intact and deletes the `.partial`.

| measurement (ext4 → ext4, 300 MiB dense, warm cache, 1 core, 9 alternating runs, Debug, median) | before | after |
|---|---|---|
| wall time | 108.4 ms | 106.4 ms |
| thread CPU | 107.9 ms | 105.9 ms |
| throughput | 2,766 MiB/s | 2,819 MiB/s |
| `progress()` samples between 10 and 90% (256 MiB file, 1 ms polling) | **0** (0 → 100%) | **25** of 34 (steps of 3.1% = 8 MiB) |
| Cancel with the file at ~15% | only at the end of the file; partial stays until done | stops in **8 ms**; nothing is left in the folder (not even `.partial`) |
| Pause at ~9% | only at the end of the file | stops at once (one sample of bytes written: 25,165,824 and the same 500 ms later) |

`strace` (100 MiB): 13 × `copy_file_range(…, 8388608)` + 1 `ioctl(FICLONE)` = `EOPNOTSUPP` (ext4) and then the `utimensat` of the metadata.
Test: `tests/transfer/tst_copy_progress.cpp` (CTest `libfm-copy-progress`; ~800 MiB temporary, deleted; skips the "in the middle of the file" slices if the FS clones instantly): RED without the patch = the 6 slices
"in the middle of the file" (progress, pause, cancel, cancel during pause, cancel overwrite, several files by byte); the equivalence slices (mode/date/xattr == `g_file_copy`, sparse, link, existing, EFBIG,
another filesystem) pass with and without the patch. Mutations: without `g_file_copy_attributes` → 5 metadata slices fail; without the pause gate → the pause fails; without `setCurrentFileProgress` → the progress fails;
without the partial's `unlink` → no slice fails (equivalent mutant: the caller already deletes the destination when the earlier query said "does not exist"; the `unlink` covers only the "unknown" case).
