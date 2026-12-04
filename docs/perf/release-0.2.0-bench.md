<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Performance of 0.2.0: before and after the performance work

This page records the numbers quoted by the 0.2.0 release notes and the changelog. It compares two builds of ExplorerQt with the same bench, on one CPU core. The raw outputs of the bench (one JSON and one Markdown table per run, plus profiles) are kept outside the repository, in the maintainer's working folder; the figures below are copied from the two tables listed under "Sources".

## Method and limits

- **CPU time of the process** (`utime + stime` of `/proc/PID/stat`) with the application pinned to a single core (`taskset`), **median of 5 repetitions** (minimum..maximum in the table). Wall-clock time is not used: the machine was shared with other jobs (host load 6-18 while "before" ran, 2.5 at the end of "after").
- **Count of `malloc`/`calloc`/`realloc` calls** (an `LD_PRELOAD` shim) as a deterministic substitute for instruction counts: `perf` is not usable on the machine (`perf_event_paranoid=4`, no root).
- Both builds are **Release** (`-O2 -DNDEBUG`) with the optimized libfm-qt overlay. "Before" is a development build of 0.2.0 made before the performance work (not a published release); "after" is a Release build of the 0.2.0 candidate made after it.
- Every scenario runs in a private X session with a private HOME, D-Bus and trash. Folders are on **tmpfs** (`/dev/shm`), so `statx`/`getdents` are cheap; on a hard disk or a network share the folder of 50,000 entries costs more I/O, not more CPU. `d1k`, `d10k`, `d50k` hold sparse files with accented names and no pictures/PDFs/MP3s (no thumbnails); `mixed50k` has 50,000 entries with empty `.png`, `.jpg`, `.pdf` and `.mp3` files.
- Not measured: hard disk, network, other languages and DPR (only pt-BR, Fluent theme, DPR 1), the user's real profile, GPU.

## What changed and what did not

| Scenario (CPU seconds, median of 5; minimum..maximum) | Before | After |
|---|---|---|
| **Back to Details view in a folder of 50,000 files** | **9.41** (8.98..9.69) | **0.05** (0.04..0.06) |
| Same, folder with 50,000 mixed entries | 5.09 (4.70..5.84) | 0.04 (0.04..0.06) |
| Same, 10,000 files | 1.78 (1.72..2.37) | 0.02 (0.02..0.03) |
| Same, 1,000 files | 0.18 (0.15..0.25) | 0.01 (0.01..0.02) |
| Open a folder of 50,000 files in Details | 3.25 (2.86..3.34) | 2.86 (2.79..2.87) |
| Open 10,000 / 1,000 files in Details | 0.62 / 0.14 | 0.60 / 0.14 |
| Sort 50,000 by size / date / name | 0.26 / 0.30 / 0.70 | 0.27 / 0.27 / 0.69 |
| Select all in 50,000 | 0.21 | 0.21 |
| Leave the 50,000-file folder for a small one | 2.03 (1.86..2.54) | 2.03 (1.95..2.07) |
| RSS after leaving the 50,000-file folder | 298 MB | 288 MB |
| Start-up to an idle, painted window (warm) | 0.17 (0.16..0.21) | 0.16 (0.16..0.17) |
| Open the Open / Save dialog in its own process | 0.20 | 0.19 |
| Idle, 10 s, window focused | 0.00 ms CPU/s | 0.00 ms CPU/s |

Reading the table honestly: **one scenario improved a great deal** (switching view mode in a big folder, 9.41 s to 0.05 s, about 190 times less CPU, with a pixel-identical screenshot). The rows around it did not change beyond the run-to-run variation (the "before" ranges overlap the "after" ones, or differ by a few hundredths of a second); opening, sorting and leaving a 50,000-file folder are as slow as before (see "Known limitations" in the release notes). The memory per entry is unchanged (about 5.4 KB per file, 275 MB for 50,000 files).

## Where the 9.41 s went and what fixed it

`View::applyRubberBandStyle` switched on `QTreeView::setUniformRowHeights(true)` after `setStyle` and the content theme. The `QTreeView` that libfm-qt creates on a view-mode switch already has the model (50,000 rows), and each of those two steps re-laid it out, asking the delegate and the style for the height of every row (and the model for a thumbnail of every file). The flag is now set first. Evidence in the commit `ca7cea08` (profile: 65 % of the time in the style functions; an experiment that only turned the flag on earlier gave 8.5 s to 0.04 s and a pixel-identical screenshot) and its test (20,000 entries, Icons to Details under 400 ms of thread CPU, plus the geometry of the rows).

## Sources

- Before: `before.md`, the bench of the development build of 0.2.0 (commit `d84541e`) installed at the time, 5 repetitions per row, 2026-12-03.
- After: `after39.md`, the bench of the 0.2.0 candidate Release build, 5 repetitions per row, 2026-12-04.
- Earlier measurements (Debug and Release builds, before any of these changes): [baseline.md](baseline.md) and [findings.md](findings.md).
