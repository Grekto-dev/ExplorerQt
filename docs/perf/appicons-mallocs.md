<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Per-default-application icon: where the extra mallocs came from (w49)

Request: the Release bench of `f5ee10ff` (the "the file's icon follows the type's default application" feature, `pcmanfm/explorerappicons.*`) showed,
against the previous version, +13 % mallocs at startup (310.15 k → 351.63 k), +14 % in the Open/Save dialog, +11…+32 % when scrolling in Details and
+2.5 MB of RSS. CPU had not gotten worse. Here: the cause of each malloc, what was changed, what was measured and what was discarded.

## How it was measured

* **mallocs** = `malloc+calloc+realloc` per thread (`LD_PRELOAD` shim, only arms in an `explorerqt*` process; deterministic: ±0.5 k between runs),
  on the same debug binary with the feature on/off (`EXPLORER_APPICONS_OFF=1`, which only exists with the test hooks) and on Release
  (w38's `bench/`, `W38_BIN=<prefix>/bin/explorerqt`, private prefix, `taskset` on one core, median of 5).
* **where from**: the same shim records the backtrace of **every** call (depth 40); symbols from the debug binary; inclusive count per function,
  on minus off.
* **CPU** = the bench's process CPU (`utime+stime`); in the unit test, `CLOCK_THREAD_CPUTIME_ID`. The host was under load 8–17 (other agents):
  startup CPU has ±15 % noise; **mallocs and anonymous RSS do not**.
* Release "before" and "after" compared with the **same libraries** (the "after" prefix is the "before" with only `libexec/explorerqt` swapped): two copies
  of the same `.so` have different pages in cache and the mapped-file RSS varies ±2 MB between copies (seen: a +2.1 MB "regression" that was only cache).

## Proven cause (startup, `small` folder, Debug, same binary; total 346.87 k on × 305.97 k off = **+40.9 k**)

| origin | thread | mallocs | proof |
|---|---|---|---|
| `readIni` + `themeChain`: reading the system theme's `index.theme` (hicolor, ~600 lines) with `QHash<QString,QHash<QString,QString>>`, one `QString` per line/key/value | worker | **14.0 k** (+0.7 k tables) | backtrace: 13,994 samples in `readIni`; today 0.29 k for a 120-directory theme (3.56 k before) |
| `g_app_info_get_default_for_type`: the process's 1st call loads the `mimeinfo.cache` of all application folders | worker | **15.0 k** | isolated C program: 1st call 16.6 k mallocs / 4.5 ms, the following ones 0.3–0.7 k / 0.1–0.2 ms per type |
| `findCandidates`: one `QString` + `QFile::exists` per probe (directories × roots × 2 extensions) | worker | 1.2 k | backtrace; today `stat()` on a buffer, only the file found becomes a `QString` |
| `AppIconEngine::render`: 1 SVG per distinct application at the 1st draw (5 types → 5 SVGs at 16 px, 1× each: `W49_TRACE` trace) | GUI | **7.5 k** | `QSvgRenderer::load` = 1.5 k per file; there is no repeated rendering |
| `Hub::finish` (icons ready, `dataChanged`), constructor + 5 GIO monitors | GUI | 0.95 k + 0.24 k | backtrace |

* **Scrolling (Details)**: nothing is allocated per painted row. Scrolling forward to rows not yet seen costs per **new type**: 0.3–0.7 k (GIO) +
  1.5 k (1 SVG at the 1st draw) + 1 repaint when the batch arrives (~4.5 k in Debug for ~25 rows, which Qt would do anyway). Going back over already
  seen rows, 100 clicks (1 k folder, same binary, low load): **16,554 on × 16,354 off (+1.2 %)**. The "+11…+32 %" of the bench was the one-time
  cost of the types that show up while scrolling (`d1k`: forward 23.2 k on × 22.0 k off; `big50k` with `.png/.pdf/.mp3`: more types, more one-time cost).
  **This part did not change** with w49 (forward measures 27.3 k before × 27.8 k after under load 9–17): it is the minimum cost of resolving and drawing each new type.
  Under load Qt coalesces wheel clicks and the scroll count drops by half: compare only measurements made in the same host state.
* **RSS**: anonymous memory (`smaps`, Release, same libraries) 19,680 kB → 17,836 kB (−1.8 MB): the `index.theme` reader's temporary tables stayed
  in the worker thread's arena (inferred: it goes away together with the reader; the total RSS changed −1.6 MB in the bench).
* **Idle (new finding, not in the request)**: GIO answers a monitor on a directory that **does not exist** (`$XDG_DATA_HOME/applications` of a profile
  without its own applications, `/usr/local/share/applications`, a missing `XDG_CONFIG_DIRS` entry) with `inotify_add_watch` again **every ~4 s,
  forever**: `strace` of an idle window showed the `gmain` thread waking every 4 s to fail twice (and the main thread along with it, through Qt's
  glib dispatcher). It is the bench's "new wake-up" (`idle` 1.65 → 2.60 wake-ups/s).

## What changed

| file | change |
|---|---|
| `pcmanfm/explorerappicons.cpp` (`readIndexTheme`, `keysOf`, `valueOf`, `applicationDirs`) | `index.theme` read into **one** buffer; sections are *views* (`QByteArrayView`); only the application directories become `QString`; same results (see tests) |
| `pcmanfm/explorerappicons.cpp` (`findCandidates`, `existsUtf8`) | probes by `stat()` on a single reused `QByteArray` |
| `pcmanfm/explorerappicons.cpp` (`Hub::watch`, `clearWatches`, `onMonitor`, `invalidate`) | a monitor is **never** on a nonexistent directory: it stays on the deepest existing ancestor and waits for the missing entry; when it appears, the monitors are rebuilt and the known types reviewed once |
| `tests/appicons/tst_appicons_theme.cpp` (new, `appicons-theme`) | the old reader (literal copy) as reference: 14 hard files + the 85 themes of `/usr/share/icons` give the same answer; malloc count (290 × 3,562) and thread CPU on the real hicolor |
| `tests/appicons/tst_appicons.cpp` | `aMissingDirectoryIsWaitedForFromItsParentNotPolled`, `aDirectoryThatAppearsLaterIsPickedUp` (red by mutation with the old behavior) |

## Before × after (Release, same libraries, median of 5; single core)

| scenario | before (`f5ee10ff`) | after | |
|---|---|---|---|
| startup: mallocs | 352.36 k | **337.53 k** | −4.2 % (−14.8 k; the whole feature cost +41 k: +26 k remain = GIO 15 k + SVG 7.5 k + rest, see above) |
| startup: CPU | 0.21 s (0.19…0.24) | 0.18 s (0.14…0.22) | **within load noise** (load 7–9): I do not claim a CPU gain at startup; the reader's work was ~1 ms on the worker thread |
| startup: RSS | 70.72 MB | 69.11 MB | −1.6 MB |
| Open/Save dialog: mallocs | 337.29 k | **322.78 k** | −4.3 % |
| dialog: RSS | 62.00 MB | 60.39 MB | −1.6 MB |
| dialog: CPU | 0.25 s (0.21…0.25) | 0.24 s (0.18…0.27) | noise |
| idle: `gmain` thread wake-ups in 30 s | 9 | **1** | the 4 s polling is gone; main thread 18–26 → 7–9 in 30 s |
| reading hicolor's `index.theme`, thread CPU, `-O2`, best of 200 | 0.970 ms | **0.366 ms** | 2.6× (Adwaita: 0.060 → 0.014 ms). At `-O0` (Debug) the new reader is *slower* (4.6 × 2.8 ms: `QByteArrayView` inline without optimization), so there is no unit CPU test |

## What was NOT done (and why)

* **Resolving the default application without GIO** (reading `mimeapps.list`/`mimeinfo.cache` with `memmem` and avoiding the 15 k of the 1st call): it would reimplement GIO's
  precedence order (per-desktop lists, removed/added associations, parent types, aliases); risk of changing the application choice to gain
  4 % once per process. The same cost would be paid at the first file open. GIO kept.
* **SVG cache across sizes / across engines**: in the measured scenario there is 1 rendering per application and size, with no repetition (5 renders, 5 distinct
  files). Nothing to gain; keeping the `QSvgRenderer` alive would cost memory.
* **Arming the monitors only after the 1st draw / creating the `Hub` on demand**: the whole constructor (5 monitors) costs 0.24 k mallocs (0.07 %); what really cost
  was the polling of the missing directory, fixed at the cause.
* **`dataChanged` only for the rows whose type changed**: it would require sweeping the 50,000 rows at every batch to save a repaint of ~25 rows.
* **Delaying the batch (>0 ms) to coalesce types while scrolling**: it would change the instant the icon appears; no measured gain at idle.
* **Per-row composed icon cache**: drawing is already a per-type lookup without allocation (+200 mallocs in 100 clicks going back over known rows).
