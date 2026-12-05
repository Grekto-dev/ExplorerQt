# Performance baseline (w26) — installed Debug × Release

> **w28:** section 8 below brings the "after" column (w28 Debug × installed Debug). Sections 0–7 are the original w26 measurement.

A **measurement-only** phase: no production code was changed. Measured commit: `phase8/int d4b2130d` (installed in `p8-int/.state/install`, sha256 `124f054b…`).
How to reproduce each measurement: `tools/perf/README.md`. Raw data (CSV/JSON/logs/profiles): `.state/p8/w26-perf/` (not versioned; the numbers below are copies).

## 0. How to read this

* **Machine**: 12 cores, 31 GB, shared with other agents (4 builds + VM). Load average recorded per CSV row (`load_before/load_after`): 8–18 in the startup/memory rounds, 4–9 in the final ones. Therefore the **wall-clock time** numbers are noisy; those of **CPU consumed** (`cpu_s`, `cpu_pct`) and of **wake-ups** are barely affected by load and are the ones that support the conclusions. Debug and Release were always measured in the same run chain (alternating), each configuration with **5 repetitions** → median / p90.
* `perf record/stat` **does not work** here (`perf_event_paranoid=4`, no root); valgrind/heaptrack do not exist. Substitutes: a SIGPROF sampler through `LD_PRELOAD` (`tools/perf/w26shim.c` + `symprof.py`), `/proc/PID/{smaps_rollup,status,task/*}`, `strace -f -tt -T`, `LD_DEBUG=statistics`, glibc `malloc_info/mallinfo2`.
* Three binaries compared (`pflib.BINS`):
  * **Debug (installed)**: `CMAKE_BUILD_TYPE=Debug`, `-g` without `-O` (= `-O0`), libfm-qt6 also Debug.
  * **Release app (relapp)**: app `-O2 -DNDEBUG -ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,--as-needed`, but with the overlay's **Debug** libfm-qt6 (what happens if only the app's `CMAKE_BUILD_TYPE` is changed).
  * **Full Release (relfull)**: the same app + Release libfm-qt6 (`LIBFMQT_OVERLAY_BUILD_TYPE=Release`). **It is what the `.deb` needs.**
* Environment of each measurement: private Xephyr (`:17x`), metacity, private `dbus-daemon`, private HOME/XDG/trash, fixtures in `/dev/shm/w26p-fx`. "Small" folder = 45 entries; `big50k` = 50,000 entries (50 folders + 49,950 **empty** files — 20% fake `.png/.jpg`, see §7 "limitations"); `img2000` = 2,000 PNG 96×72.

## 1. Summary Debug × Release (medians)

| metric | Installed Debug | Full Release | gain |
|---|---|---|---|
| App binary (file) | 63.1 MB (49.5 MB just of `.debug_*`) | **6.1 MB** | 10.3× smaller |
| libfm-qt6.so | 38.9 MB | **2.5 MB** | 15.7× smaller |
| Startup → list painted, **warm**, clean profile, Fluent theme | 0.48 s (p90 0.58) | **0.30 s** (p90 0.44) | −38% |
| Startup → list painted, **cold** (page cache of app+libs evicted, new bus) | 0.87 s (p90 0.97) | **0.47 s** (p90 0.72) | −46% |
| CPU spent until idle (startup, warm) | 0.43 s | **0.25 s** | −42% |
| RSS just opened | 70 MB (PSS 43, anon 17) | 67 MB (PSS 41) | −4% |
| Open a folder of 50,000 entries until idle (CPU) | **40.1 s** (p90 46.3) | **9.6 s** (p90 14.4) | 4.2× |
| Same folder, switch to Compact mode (CPU) | 34.2 s | 8.4 s | 4.1× |
| Details: scroll 200 wheel clicks (CPU) | 2.83 s | 1.90 s | 1.5× |
| Large icons: scroll 200 clicks (CPU) | 1.14 s | 0.44 s | 2.6× |
| Sort 50,000 (name/type/date/size, CPU) | 2.2–2.8 s | 1.6–1.9 s | 1.3–1.5× |
| CPU at idle (focused window) | 0.033% | 0.033% | = |
| Wake-ups at idle | 5.0–5.6 /s | 5.0–5.6 /s | = |
| RSS with 50,000 entries | 280 MB | 278 MB | = (RSS does not depend on the build type) |
| GUI tests (subset) | — | **28/28 pass** (§5) | — |

Two conclusions already visible: (1) **Release matters a lot for large folders and for startup**, but **it does not change memory or idle** (those depend on the code); (2) **just changing the app's build is not enough**: `relapp` (Release app + Debug libfm) opens the 50,000 folder in ~58 s, the same as Debug; the 4× gain only comes with **libfm-qt6 also in Release** (mem.py: `big50k-open` 61 s Debug / 58 s relapp / 16 s relfull).

## 2. Startup time (`tools/perf/startup.py`, 5 repetitions, `startup.csv`)

`t_map` = exec → first visible window of the app; `t_list` = first frame equal to the final one (list populated and painted); `t_cpuidle` = last instant at which the process still used ≥ 20 ms of CPU per 200 ms. Columns in s, median / p90. Cold = new session (new bus, no gvfs, empty `$XDG_CACHE_HOME` caches) + `posix_fadvise(DONTNEED)` on the binary and on every `.so` of `ldd`.

| profile | icon theme | mode | binary | t_map | t_list | t_cpuidle | CPU s | RSS MB | load |
|---|---|---|---|---|---|---|---|---|---|
| fresh | Fluent | warm | Debug | 0.41 / 0.47 | 0.48 / 0.58 | 0.64 / 0.69 | 0.43 | 70 | 13.9 |
| fresh | Fluent | warm | Release app | 0.23 / 0.28 | 0.29 / 0.33 | 0.45 / 0.94 | 0.24 | 66 | 11.5 |
| fresh | Fluent | warm | **Full Release** | 0.27 / 0.40 | 0.30 / 0.44 | 0.48 / 0.62 | 0.25 | 66 | 10.3 |
| fresh | Fluent | cold | Debug | 0.78 / 0.90 | 0.87 / 0.97 | 1.05 / 1.81 | 0.54 | 67 | 13.8 |
| fresh | Fluent | cold | Release app | 0.54 / 2.92* | 0.66 / 2.99* | 0.96 / 3.13* | 0.26 | 66 | 10.7 |
| fresh | Fluent | cold | **Full Release** | 0.42 / 0.68 | 0.47 / 0.72 | 0.64 / 0.89 | 0.27 | 66 | 10.4 |
| fresh | Windows (Hayden cache) | cold | Debug | 0.56 / 0.69 | 0.63 / 0.79 | 0.77 / 0.91 | 0.39 | 73 | 10.6 |
| fresh | Windows | cold | Full Release | 0.47 / 0.58 | 0.55 / 0.67 | 0.68 / 0.79 | 0.36 | 71 | 9.6 |
| **copied user profile** (real settings) | Windows | warm | Debug | 0.31 / 0.44 | 0.80 / 1.05 | 0.62 / 1.75 | 0.43 | 80 | 12.0 |
| copied user profile | Windows | warm | Full Release | 0.30 / 0.31 | 0.68 / 0.73 | 0.52 / 0.54 | 0.33 | 77 | 10.1 |

\* one outlier of ~3 s in one of the 5 repetitions (disk/load); the median is the reliable column. The Windows theme costs ≈ +0.1 s of CPU at startup (§2.2).
The "list painted" of the user's profile arrives later than `t_map` (0.3 → 0.7–0.8 s) because the saved tabs/state reopen after the window.

### 2.1 What is touched at startup (`starttrace.py`, strace -f, Debug, locale pt_BR, small folder, 6 s)

* **8,818 `openat`** (6,487 failed), 5,045 `newfstatat`, 781 `readlink`, 525 `access`; **184** distinct `.so` opened; 14 `connect` (7× to the session D-Bus bus, 4× `gvfsd/socket-*`, 2× `nscd`).
  Almost all the failed `openat` are the `.so` search through the development `LD_LIBRARY_PATH` (overlay + SDK + sysroot + Qt: 5,396 failed, repeated in the 11 child processes) — **an artifact of the dev environment, it does not exist in a `.deb`** (short RUNPATH).
* **Only 3 `.qm` catalogs opened** (`pcmanfm-qt_pt_BR`, `libfm-qt_pt_BR`, `qtbase_pt_BR`), of the 128 installed (8.5 MB on disk). **The app already loads only the active language** — the "loads all 128" hypothesis is false. (A cost on disk/package, not on RAM/startup.)
* **10 `execve` of external thumbnailers** (`xapp-mp3-thumbnailer`, `xreader-thumbnailer`) during startup in a 45-item folder shown in **Details** (there are fake `.pdf`/`.mp3`): libfm asks for document thumbnails even when the view does not show thumbnails (`Fm::Thumbnailer::run` = 2.7–5.2% of the startup CPU).
* `ld.so`: app relocations ≈ 23 thousand, ~25 M cycles ≈ **8 ms (≈1.5% of startup)** — negligible (`-fvisibility=hidden` is already on; `-z now/-Wl,-O1,--hash-style=gnu` would yield <2 ms).
* Icon/theme files: 82 `.svg` and 41 `.ico` looked up and **not found** (probes of the system theme and of the Hayden cache, Fluent theme active), 218 failed `png/jpg` (the GTK theme's icon index looked up in each directory).

### 2.2 Startup decomposition by CPU (SIGPROF 1 kHz, `startprof.py`, 0.25–0.40 s of CPU)

| stage (attributed to the 1st app/libfm function on the stack) | Fluent, fresh profile | Windows, user profile |
|---|---|---|
| `Ui_MainWindow::setupUi` (construction of the `.ui`'s actions/menus/widgets) | **14.5%** | 11.8% |
| `MainWindow::setupExplorerChrome` | 5.3% | 4.2% |
| window shadow (`makeShadow` + `ExplorerWindowShapeController::rebuildShadow`) | **6.5%** | 3.4% (+ `rebuildShadow` 5%) |
| `Application::Application` (settings, translators, libfm) | 3.1% | 2.0% |
| `PlacesModel` (libfm: GVolumeMonitor/trash) | 3.1% | — |
| `Fm::Thumbnailer::run` (exec of thumbnailers) | 2.7% | 2.2% |
| `setupExplorerNav` + `NavTree::applyStyle` | 4.2% | — |
| Windows theme: `WindowsIcons::sha256Hex` + `decodeFrames` (re-reads and **re-hashes/decodes the `.ico`** of the Hayden cache) | — | **12.6%** |
| by module: libc 25–30%, QtGui 19–25%, QtCore 18%, **fontconfig 7–8%** | | |

Style sheet (`W26_QSS`, hook on `QWidget::setStyleSheet`): **35 calls**, 31 distinct (widget, sheet) pairs, **4 identical reapplications**; 29,432 UTF‑16 units in total (largest sheet 6,135 = the `MainWindow`'s `explorerStyleSheet()`; 10 calls of 763 = bar buttons). Measured parse cost: small at startup (`QStyleSheetStyle` does not appear at the top); the sheet **reapplied on every theme switch** and the content one (`explorerApplyContentTheme`, `applyRubberBandStyle`) is what weighs on mode switches (§4).

## 3. Memory (`tools/perf/mem.py`, 1 session per binary; `mem-*.csv`)

RSS / PSS in MB (Debug | Full Release). `anon` = heap+stacks (what belongs only to the process).

| step | Debug RSS | Debug PSS | Debug anon | Release RSS | Release PSS |
|---|---|---|---|---|---|
| just opened (small folder) | 70 | 43 | 17 | 68 | 42 |
| after navigating 50 folders | 70 | 57 | 18 | 68 | 55 |
| with 8 tabs | 74 | 61 | 22 | 71 | 59 |
| Home page | 74 | 61 | 22 | 71 | 59 |
| folder of **50,000** entries (Details) | **280** | 259 | 228 | 278 | 252 |
| + select all | 284 | 263 | 232 | 283 | 257 |
| Icons / Thumbnails / Compact / Details (50,000) | 278–279 | 251–257 | ~226 | 276–278 | 250 |
| folder of 2,000 images with thumbnails | 280 | 267 | 228 | 271 | 243 |
| after closing the 7 extra tabs | 273 | 260 | 221 | 271 | 243 |
| back to the small folder | 273 | 260 | 221 | 271 | 243 |
| **after `malloc_trim(0)`** | **83** | 70 | 31 | **77** | 50 |

* **Cost per entry ≈ 4.2 KB of heap** (228 MB anon / 50,000): FileInfo + GFileInfo + QString + icon per item. It is the app's largest consumption.
* **Memory does not go back to the OS**: after leaving the large folder the RSS stays at 273 MB with only **16 MB in use** (`mallinfo2`: arena 224 MB, `uordblks` 16 MB, `fordblks` 208 MB). `malloc_trim(0)` returns **190 MB** (273 → 83 MB) at no perceptible cost → fragmentation of glibc's main heap, not a leak.
* Between tabs/navigations: +0.03 MB per folder navigated (50 folders: +1.4 MB), +0.6 MB per tab opened. No visible unbounded growth in those flows.
* Idle: after the `malloc_trim` the RSS stayed at **84.0 MB at 5 and at 10 min** (PSS 55→48 MB, anon 28.1 MB, 6 threads, 23 fds): **no growth at rest**. The 30 min round **did not complete**: the app quit by itself (`aboutToQuit`, no crash) between 10 and 15 min — see `findings.md`, Gaps.
* Caches (code read): `ExplorerFileIcon::fromInfo` 2,048 entries (clears everything on overflow), the `framed` cache of framed icons 4,096 images (clears everything), `ExplorerIcons` 512 pixmaps, the address glyph's `renderCache` unbounded (key by type+size: small), `inkBoxOnCanvas` unbounded (keys by role/DPR: small), `severityPixmap` unbounded (finite keys). No large unbounded cache; `QPixmapCache` is never adjusted (Qt default 10 MB). libfm thumbnails: 2,001 PNG in `$XDG_CACHE_HOME/thumbnails` after `img2000`, plus 1 `mkdir` entry per file (§7).

## 4. Workload (`tools/perf/workload.py`, 5 repetitions; `workload-*.csv`; SIGPROF profile per scenario)

Seconds of app CPU (median / p90) and wall-clock time (median) until the view stops changing **and** the CPU is idle for 1 s.

| scenario (50,000 entries, except where stated) | Debug CPU | Release CPU | wall D → R | ratio |
|---|---|---|---|---|
| open folder (Details) | 40.1 / 46.3 | 9.6 / 14.4 | 40.5 → 10.0 | 4.2× |
| select all (Ctrl+A) | 0.19 / 0.21 | 0.14 / 0.19 | 0.47 → 0.47 | 1.4× |
| scroll 200 clicks (Details) | 2.83 / 2.95 | 1.90 / 2.52 | 2.97 → 2.08 | 1.5× |
| switch to Icons | 0.17 / 0.23 | 0.12 / 0.14 | 0.26 → 0.24 | 1.4× |
| scroll 200 clicks (Icons) | 1.14 / 1.29 | 0.44 / 0.50 | 1.35 → 0.50 | 2.6× |
| switch to Thumbnails | 0.17 / 0.18 | 0.10 / 0.15 | 0.24 → 0.24 | 1.7× |
| switch to **Compact** | **34.2 / 39.4** | **8.4 / 14.1** | 34.5 → 8.4 | 4.1× |
| switch to **Details** | **7.9 / 8.7** | **5.5 / 6.6** | 8.2 → 5.7 | 1.4× |
| sort by size / type / date / name | 2.2 / 2.8 / 2.3 / 2.4 | 1.7 / 1.9 / 1.7 / 1.6 | 2.3–2.8 → 1.6–2.1 | 1.3–1.5× |
| resize the window ×20 | 0.52 | 0.47 | 1.63 → 1.64 | 1.1× |
| folder of 2,000 images (Details; generates 2,001 thumbnails) | 1.96 | 1.83 | 2.5 → 2.3 | 1.1× |
| switch to Thumbnails (2,000 images, warm cache) | 0.04 | 0.03 | 0.25 | = |
| scroll 200 (Thumbnails) | 0.29 | 0.28 | 0.46 | = |

Where the time goes (profiles `prof-*-<scenario>.txt`):

* **Open 50,000 / switch to Compact (85–95% of the CPU)**: `Fm::FolderModel::onThumbnailLoaded` → **`findItemByFileInfo`**, a **linear search in `QList<FolderModelItem>`** for every thumbnail/icon that arrives (`.deps/src/libfm-qt/src/foldermodel.cpp:483`, called at `:667`) = **O(n²)**: 65% of the CPU in Release, 86% in Debug. The fixture has 10,000 empty `.png/.jpg/.pdf` that generate a "thumbnail" (failure) through `Qt::BlockingQueuedConnection` (the pool thread **blocks** until the GUI processes each one). In Debug the non-inlined std::shared_ptr/QList make this 4× worse.
* **Details: scrolling, sorting, mode switching (30–50% of the CPU)**: `ExplorerContentStyle::sizeFromContents` (`explorercontent.cpp:573`, **called by `QCommonStyle`/`QTreeView::sizeHintForRow` for every row** because the view does not use `uniformRowHeights`; the result is always `kRowHeight`) + `ExplorerFolderProxy::data`, `explorerDateText/ShortDateTime` (formats the date on every `data()`), `ProxyFolderModel::lessThan` (QCollator per comparison) and `TabPage::applyFilter` (re-runs the filter, `proxyModel_->updateFilters()`, on every scroll/sort).
* **Ctrl+A**: 49% in `Fm::FolderView::selectedRows` (recounted for the status bar).
* **Resizing**: 15% `ExplorerWindowShapeController::rebuildShadow` (rebuilds the shadow on every resize), 9% `ThemedSvgEngine::actualSize`, 6% `NavDelegate::paint`.
* **Thumbnails (2,000 PNG)**: 31% `ThumbnailJob::generateThumbnail`, 14% `loadForFile`, **14% `Fm::Folder::~Folder`** (destruction of the previous folder on the GUI), 6% reading; in the flow's `strace`: **38,990 `openat`, 19,361 stat, 2,003 `mkdir`, 2,004 `statfs`, 2,001 openings of `gvfs-metadata/root`** — 20 `openat` per image (each PNG opened 2×, `QDir().mkpath(thumbnailDir)` per file in `thumbnailjob.cpp:130`, `statfs`+gvfs metadata per file).

## 5. Size, linking and Release (`tools/perf/size_report.sh`, `size-report.txt`)

| item | Debug (installed) | Release (`-O2 -DNDEBUG`, gc-sections, as-needed) |
|---|---|---|
| `explorerqt` | 63,141,264 B | **6,102,072 B** |
| `.text` | 4.49 MB | 2.61 MB |
| `.rodata` (includes Qt resources) | 1.92 MB | 1.77 MB |
| `.eh_frame` | 1.08 MB | 0.25 MB |
| `.debug_*` | **49.5 MB** (info 37.0; str 7.1; line 3.5; …) | 0 |
| `.symtab` | 51,075 symbols | 9,311 |
| libfm-qt6.so.17 | 38,858,688 B (Debug `-g`, no `-O`) | 2,479,256 B |
| NEEDED / `ldd -u` (unused direct dependencies) | 16 / **0** | 16 / 0 |
| RUNPATH | absolute path of the sysroot (dev artifact) | same |
| mapped libraries (`ldd`) | 63 files, 93.4 MB (Qt, glib, X, ICU…) | same |

**Current** flags of the installed one (`DW_AT_producer`): `GNU C++20 13.3.0 -mtune=generic -march=x86-64 -g -std=c++20 -fno-exceptions -fvisibility=hidden -fvisibility-inlines-hidden -fPIC -fasynchronous-unwind-tables -fstack-protector-strong -fstack-clash-protection -fcf-protection` — **without any `-O`** (`CMAKE_BUILD_TYPE=Debug`, `CMAKE_CXX_FLAGS` empty). `-fno-exceptions` and `-fvisibility=hidden` already come from the project.

Note: the installed Debug comes from the **install recipe** (`configure-install-w16.sh`, `-DCMAKE_BUILD_TYPE=Debug`); `scripts/build.sh` uses `RelWithDebInfo` by default (accepts only Debug|RelWithDebInfo) and passes the type on to the libfm overlay — the `Release` build measured here is equivalent in speed to `RelWithDebInfo` (`-O2 -g -DNDEBUG`), which **was not measured** (larger ELF because of `-g`).

Embedded resources (sources `qrc_*.cpp` of the Release build; C array ≈ 4× the payload): `redrawn_icons` 5.25 MB of C (≈1.3 MB: 1.6 MB of SVG in `icons/clean`, only consulted in the Windows theme), `fluent_icons` 2.0 MB of C (≈0.5 MB), `selawik_fonts` 0.64 MB (152 KB), `explorer_icons` 0.12 MB. The resources are not read from disk (they stay in the mapped `.rodata` and are only paged in when used). **Catalogs**: 128 `.qm` installed (56 `pcmanfm-qt_*`, 45 `libfm-qt_*`, 27 `qtbase_*`) = 8.5 MB on disk; **only the active language's is loaded at runtime (3 files)**.

### 5.1 GUI tests in Release (`tools/perf/ctest-subset.sh build-release …`)

28 distinct tests, in two rounds: **28/28 passed** (`explorer-ui, explorer-content, explorer-hover, explorer-large-icons, explorer-view-persist, explorer-theme-pref, nav-ui, explorer-chrome, explorer-addressbar, explorer-w24int, explorer-folder-options, explorer-ctxmenu, bars-fluent-dpr1, statusinfo-dpr1, explorer-navmenu, explorer-computer, explorer-home, icon-sizing, windows-theme, explorer-properties, i18n-catalogues, fileprompts-dpr-1, delpaths-dpr-1, rename-dpr-1, attrjob, w17int, startup-block, w19int`). No failure due to an `assert` that exists only in Debug (`NDEBUG` did not remove any check the tests depend on). The only "Subprocess killed" of the 1st round (`explorer-folder-options`, 7.5 s) was **me killing ctest** while cleaning up processes; re-run, it passed in 3.0 s. The tests in Release ran 2–5× faster than in Debug (e.g. `explorer-hover` 95 s).

**Failures/timeouts observed in the ASan test build** (neither Release nor load): see `findings.md` — `explorer-w24int` and almost all GUI tests abort under ASan because of a **real stack-buffer-overflow** in `MainWindow::updateViewMenuForCurrentPage` (`mainwindow.cpp:1882`); `explorer-folder-options` exceeded 45 s under ASan due to slowness (ASan ~5–10×) and because the test leaked on exit. Detail in the debugging section.

## 6. CPU at idle and wake-ups (`tools/perf/idle.py`, 45 s per phase; `idle-*.csv`, `idletrace-*.json`)

| phase | CPU % (Debug / Rel.) | wake-ups/s (Debug / Rel.) | notes |
|---|---|---|---|
| focused window, idle | 0.033 / 0.033 | **5.6 / 5.6** | only the main thread wakes; `poll(…, 199 ms)` 40× in 10 s, 0.2 s interval in 48 of 57 wake-ups |
| address bar being edited (blinking cursor) | 0.13 / 0.13 | 10.2 / 10.3 | +5/s from the text cursor (`QXcbEventQueue` 2/s) |
| minimized | 0.033 / 0.000 | **5.0** / 5.0 | **keeps waking 5×/s with the window invisible** |
| on another workspace | 0.033 / 0.033 | **5.0** / 5.0 | same |
| 8 tabs, idle | 0.033 / 0.067 | 5.0 / 5.0 | does not scale with the number of tabs |

* **The cause of the 5 wake-ups/s** is a periodic **200 ms** `QTimer` **per view**: `View::` (the routine that wires the content theme, `view.cpp:129-135`) (`timer->setInterval(200)` → `updateEmptyLabel()`, which only decides whether to show "Esta pasta está vazia" (This folder is empty)). It never stops (not even with the window hidden). The rest of the timers in the code are *single-shot*/debounce and stay stopped at idle: `ExplorerFreeSpace::periodic_` 15 s (only while active), `ExplorerGioHomeSource::watchdog` 8 s (single-shot, only during loading), `saveTimer_` 1 s single-shot, `lateTabsTimer_` 300 ms (only with late tabs), `ExplorerHomeStore` 1.5 s single-shot.
* Zero `timerfd_settime` calls at idle, **0.0–0.07 D-Bus messages/s** (only `NameAcquired/NameLost` at the start), **no periodic query**.
* Live threads: **13–14** at startup (`explorerqt`, `QXcbEventQueue`, `gmain`, `gdbus`, `QDBusConnection`, `pool-spawner`, `pool`, 7× `Thread (pooled)`); 6–7 after idling (the pool gives back). Fds: 31 (7 files, 8 sockets, 13 eventfd, **2 inotify**, 1 epoll). **Inotify watches: 4 in total** (2 fds), they do not grow with tabs (8 tabs = 4) → folder monitoring is cheap.
* 5.6 wake-ups/s ≈ 0.03% of CPU: irrelevant for a desktop's battery, but it is the only consumption at idle and goes away by replacing the timer with signals (`rowsInserted/Removed`, `folder->loaded`).

## 7. Cold I/O paths on the GUI thread (`tools/perf/iotrace.py`, `strace -f -T`, `iotrace-{installed,relfull}.json`)

Per flow (Debug | Full Release): time until idle, CPU, total `execve`/`connect`/`openat`/`stat` and syscalls ≥ 5 ms **on the GUI thread**.

| flow | idle after (s) | CPU (s) | openat | stat | slow syscalls on the GUI (Debug) |
|---|---|---|---|---|---|
| context menu on a file | 0.24 \| 0.20 | 0.05 \| 0.03 | 42 \| 43 | 83 \| 90 | 1 `write` 7 ms |
| **Properties of a folder with 50,000 entries** (Alt+Enter) | 2.28 \| 1.45 | 0.67 \| 0.49 | 59 \| 59 | **48,449** \| 48,394 | none (the sum runs outside the GUI; ok, w12 M8) |
| This PC (`computer:///`) | 0.21 \| 0.21 | 0.17 \| 0.13 | 17 \| 6 | 140 \| 130 | 2 × `fdatasync` 14+6 ms |
| Trash (`trash:///`) | 0.21 \| 0.04 | 0.02 \| 0.02 | 0 \| 5 | 4 \| 25 | — |
| Network (`network:///`) | 0.21 \| 0.21 | 0.12 \| 0.12 | 10 \| 5 | 150 \| 115 | — |
| mixed folder (Details, 45 items) | 0.03 \| 0.04 | 0.03 \| 0.01 | 5 \| 5 | 25 \| 42 | 2 × `fdatasync` 34+13 ms (Debug), 1 × 10 ms (Release) |
| folder of 2,000 images | 7.0 \| 6.1 | 4.24 \| 3.64 | **39,758** \| 39,731 | **20,076** \| 20,043 | 1 × `fdatasync` 12 ms |
| Home (`home:///`) | 0.21 \| 0.20 | 0.05 \| 0.05 | 14 \| 14 | 61 \| 57 | — |

* No `execve` nor `connect` per file/folder in the common flows (the 2 `connect` of Properties are the bus/gvfs); no read/network ≥ 5 ms on the GUI. MIME types come from GIO's local cache (`mime.cache`), with no external process.
* **The only real synchronous pause of the GUI**: **`fdatasync` of 6–34 ms when saving `home.conf`/`settings.conf`** (`ExplorerHomeStore::flush`, `explorerhomestore.cpp:93-135`, QSettings + lock file; `Settings::save`, `settings.cpp:732`), triggered by opening This PC/Home/a mixed folder; 13 calls = 163 ms in a session. On an HDD it would be much more.
* Folder of 2,000 images: 20 `openat` + 10 `stat` per image (each PNG opened 2×; `mkdir` of the thumbnail directory 2,003×, `statfs` 2,004×, `gvfs-metadata/root` opened 2,001×) — see §4 and proposal B3.
* `QFileInfo` on the GUI: the Properties of a large folder do not block (0 slow syscalls); the rest of the flows use libfm's `FileInfo` (no extra `stat` on the GUI besides those listed).

## 8. Limitations / gaps of this baseline

* No `perf` (paranoid=4): profiles by `SIGPROF` sampling (resolution ~1–2.5 ms, no kernel); functions inlined in Release show up under the nearest exported symbol.
* Fixture of 50,000 entries with **empty** files (20% fake `.png/.jpg` and 10% fake `.pdf`/`.doc`): the 4× gain of Release and the O(n²) of thumbnails occur here because every file "has a thumbnail" to try; in a real folder of 50,000 `.txt` the `onThumbnailLoaded` path is barely used. The cost of Details (`sizeFromContents`, filter, `data()`) is independent of that.
* **User profile**: only measured in the Windows theme, warm (the real profile has `IconTheme=windows`); cold with a real profile and "hung gvfsd-trash" were **not** measured (the `startup-block` test covers the behavior and passes in Release).
* 30 min of idle: only 10 min measured (the app was terminated by a SIGTERM of unknown origin between 10 and 15 min; see `findings.md`).
* Wall clock on a shared machine: the startup p90 is noisy (outliers of 1–3 s with load > 12).

## 8. After w28 (`phase8/w28-perf`) — same `tools/perf` scripts, same machine

**How it was measured.** "Before" = the installed app (`phase8/int 599cb8a6`, Debug, sha256 `446eda7d…`, libfm overlay 0001..0005, `937343cf…`). "After" = the Debug build of this tree (`.state/build-fluent`) with the local overlay rebuilt with patch `0006` (`libfm-qt6.so.17.0.0` `cf42ce06…`). Each binary ran the chain `startup.py` (5 repetitions, median), `workload.py`, `mem.py`, `idle.py` and `iotrace.py` in a private Xephyr/dbus.

**Load caveat (important).** The "before" ran with **load average 12–16** and the "after" with **load ≈ 5** (other agents on the machine). The CPU consumed (`cpu_s`) is less sensitive than wall-clock time, but **part of the difference in startup and in short scenarios comes from the load**; the order-of-magnitude gains (open 50,000, Compact, scroll, sort) are too large for that. In w26 the same "open 50,000" scenario gave 40.1 s in Debug (lower load); in the "before" of this round it gave 73.7 s (higher load). Both numbers appear below. The workload was run **once** per binary (not 5×); only B1's Release had 5 repetitions.

| metric (Debug) | before (installed) | after (w28) | items |
|---|---|---|---|
| Fluent startup, warm, `t_map` / `t_list` / CPU (median of 5) | 0.344 / 0.385 s / 0.30 s (load 15.8) | 0.184 / 0.223 s / 0.18 s (load 5.1) | A5, A6, B5 (+ load) |
| Windows theme startup, warm, `t_list` / CPU | 0.420 s / 0.28 s | 0.218 s / 0.17 s | B5, A6 (+ load) |
| Open folder of 50,000 (CPU) | **73.7 s** (w26: 40.1 s) | **1.87 s** | B1 (+ A4) |
| Switch to Compact (CPU) | 56.9 s (w26: 34.2 s) | 1.53 s | B1 |
| Switch to Details (CPU) | 12.9 s | 6.33 s | A4 |
| Scroll 200 clicks, Details (CPU) | 4.54 s | 0.79 s | A4 |
| Scroll 200 clicks, Icons (CPU) | 1.56 s | 0.15 s | load / B1 |
| Sort 50,000: name / size / type / date (CPU) | 4.1 / 3.8 / 4.8 / 4.2 s | 0.49 / 0.31 / 0.82 / 0.38 s | A4, A5 |
| Select all (CPU) | 0.30 s | 0.19 s | — |
| Resize ×20 (CPU) | 0.68 s | 0.41 s | A6 |
| Open 2,000 images, Details (CPU) | 3.27 s | 0.48 s | A4 (see note) |
| `iotrace`: open 2,000 images | 38,988 `open`, 4.07 s of CPU | 4,084 `open`, 0.39 s | A4 (see note) |
| `iotrace`: slow `fdatasync` on the GUI thread (This PC, Network) | 16 ms + 10 ms in each | **none** | B6 |
| RSS just opened | 70.2 MB | 71.2 MB | = |
| RSS with 50,000 entries | 286.6 MB | 285.9 MB | = |
| RSS after leaving the large folder and closing the tabs | 279 MB (82 MB only after a manual `malloc_trim`) | **86 MB** (with no intervention) | A2 |
| Idle wake-ups: focused / minimized / other workspace | 5.4 / 5.0 / 5.0 per s | **0.5 / 0.2 / 0.1 per s** | A3 |
| Wake-ups with the address bar being edited (blinking cursor) | 10.2 /s | 6.0 /s | A3 |
| Threads at idle | 6 | 7 (B6's writer thread) | B6 |

**Notes.**
* **A4 and thumbnails**: with uniform row heights the `QTreeView` does not ask for the size of **all** rows and therefore does not request thumbnails of all 2,000 images when opening in Details (2,001 files in the thumbnail cache before, 19 after). They are generated when the Thumbnails view shows/scrolls them (`scroll-200-thumbs`: 0.00 → 0.36 s of CPU). The visible result is the same; the unnecessary background work is gone.
* **B1 in Release (Release libfm with patch 0006)**: opening 50,000 gave, in 5 repetitions, CPU 1.47 / 1.56 / 1.58 / 1.64 / 1.64 s (median **1.58 s**); Compact 1.27 s; Details 5.04 s; sort by name 0.31 s. w26 measured 9.6 s in the full Release **without** the patch. **B1's gain in Release was NOT isolated**: the old Release binary does not run against the new overlay (the `FolderModel` layout changed) and a Release without the patch was not rebuilt; the 9.6 s → 1.58 s comparison mixes B1, A4 and the load of the time.
* **PSS** of the app just opened (38 → 57 MB) is not comparable: the installed one shares pages with other instances open on the machine.
* Switching to Details in a folder of 50,000 stays at ~5–6 s: it is the cost of building the 50,000 rows (B4, deferred).
* Raw data: `.state/p8/w28-perf/` (not versioned).
