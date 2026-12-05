# tools/perf — measurement harness (w26, "only measure and propose")

Everything here runs the REAL app in a **private** desktop: a nested Xephyr on `:171..:188` (never `:0`/`:1`; the host `DISPLAY` is given to Xephyr only,
to open its window), metacity, a private `dbus-daemon`, private `HOME`/`XDG_*`/`TMPDIR`/trash (one scratch root `…/scratch/w26p-sess-<tag>-*` per
session, removed on exit) and fixtures under `/dev/shm/w26p-fx` (small, big50k = 50 000 entries, img2000 = 2 000 small PNGs, nav50 = 50 folders).
Nothing touches `~/.local`, the SDK, other worktrees or the user's real profile (the user profile is *copied* when `--profile user`).

`perf record`/`perf stat` are **unusable** on this machine (`perf_event_paranoid=4`), so CPU profiles come from `w26shim.so` (SIGPROF sampler,
`LD_PRELOAD`) + `symprof.py`; valgrind/heaptrack are not installed, so memory comes from `/proc/PID/smaps_rollup` + glibc `malloc_info` (shim, SIGUSR2).

| script | measurement | how to run (5 repetitions, median/p90 are computed by the script or from the CSV) |
|---|---|---|
| `pflib.py` | library: session start/stop, X11 input (XTEST), `/proc` samplers, `settle()` (frame stable **and** CPU idle) | imported by the others |
| `w26shim.c` | `LD_PRELOAD` shim: SIGPROF sampler (`W26_PROF=file`), `malloc_trim`+`malloc_info` on SIGUSR2 (`W26_MALLOC`), `timerfd_settime` log (`W26_TIMERFD`), `QWidget::setStyleSheet` log (`W26_QSS`) | `gcc -O1 -g -fPIC -shared -o .state/w26p-shim.so tools/perf/w26shim.c -ldl -lpthread` (pflib expects it there) |
| `startup.py` | (1) exec → window mapped / first content / list painted / CPU idle, cold (new bus, page cache of the binary + every `.so` evicted with `posix_fadvise(DONTNEED)`) and warm (daemons alive), clean and user profile, Fluent and Windows theme | `python3 tools/perf/startup.py --bin installed\|relapp\|relfull --profile clean\|user --icons fluent\|windows --mode cold\|warm --reps 5` → `.state/p8/w26-perf/startup.csv` |
| `starttrace.py` | (1b) strace -f of the start: files by category, failed opens, execs, connects, `.qm` opened, `LD_DEBUG=statistics` | `python3 tools/perf/starttrace.py --bin installed` |
| `mem.py` | (2) RSS/PSS/anon after: fresh, 50 navigations, 8 tabs, "Início" (Home), 50 000 files, select all, 4 view modes, sort, 2 000 images, tabs closed, `malloc_trim` (+ optional idle minutes) | `python3 tools/perf/mem.py --bin installed [--idle-min 30]` → `mem-<bin>.csv`, `mem-<bin>-malloc.txt` |
| `idle.py` | (3) CPU % and wake-ups/s (per-thread context-switch deltas), D-Bus messages/s, inotify watches, thread names: focused, caret blinking, minimized, other desktop, 8 tabs | `python3 tools/perf/idle.py --bin installed --dur 45` → `idle-<bin>.csv/.json` |
| `idle_trace.py` | (3b) who wakes the idle app: strace of poll/futex family, histogram of the wake-up period and of the `poll` timeouts | `python3 tools/perf/idle_trace.py --seconds 10 [--phase caret]` |
| `workload.py` | (4) open 50 000 entries, select all, every view mode, sort by 4 columns, wheel-scroll burst (200 clicks, Details/Icons/Thumbnails), 20 window resizes, 2 000 thumbnails — wall time to idle, CPU seconds, frame changes, thumbnails written; `--profile` adds a SIGPROF profile per scenario (`prof-<bin>-<scenario>.txt/json`) | `python3 tools/perf/workload.py --bin installed --profile` |
| `symprof.py` | symbolises the raw samples (nm of the app / libfm / Qt) and prints self / inclusive / "charged to first app function" tables | `python3 tools/perf/symprof.py prof.0 --top 30` |
| `iotrace.py` | (7) common flows (context menu, Properties of a 50 000-entry folder, "Este Computador" (This PC), "Lixeira" (Recycle Bin), "Rede" (Network), mixed mime folder, 2 000 images, "Início" (Home)) under `strace -f -T`: execs, connects, opens, stats, and GUI-thread syscalls ≥ 5 ms per flow | `python3 tools/perf/iotrace.py --bin installed` |
| `ctest-subset.sh` | (5/6) a subset of CTest entries in ONE isolated session (offscreen, private dbus); for `build-asan` sets ASan/LSan/UBSan `log_path` | `tools/perf/ctest-subset.sh build-release '^(explorer-ui\|nav-ui)$' out-dir [timeout]` |
| `asan_session.py` | (6) guided session of the ASan+UBSan build (open, navigate, modes, Preferences, "Opções de Pasta" (Folder Options), "Sobre" (About), tabs, Shift+Delete + cancel, drag, Properties, special pages, quit) collecting ASan/UBSan/LSan reports | `python3 tools/perf/asan_session.py --bin asan` |

Binaries (`pflib.BINS`): `installed` = the Debug app installed from `phase8/int` (read only, p8-int/.state/install), `relapp` = Release app built from this
tree with the **Debug** libfm-qt overlay the installed app uses, `relfull` = the same Release app run against a **Release** libfm-qt overlay
(`.state/libfm-overlay-release`, what `scripts/build.sh` yields for a Release build), `asan` = Debug + ASan/UBSan.

Build recipes used (see `docs/perf/baseline.md` for the numbers): `.state/w26p-cfg.sh release|relapp|asan` (flags: Release `-O2 -DNDEBUG -ffunction-sections
-fdata-sections -Wl,--gc-sections -Wl,--as-needed`; asan `-fsanitize=address,undefined -fno-omit-frame-pointer`), `LIBFMQT_OVERLAY_BUILD_TYPE=Release
LIBFMQT_OVERLAY_PREFIX=<worktree>/.state/libfm-overlay-release scripts/fidelity/build-libfm-overlay.sh` (kill it after the install: the last stage is the heavy transfer test).

Load: every CSV row records the system load average before/after (`load_before`/`load_after`); the machine is shared with other builds, so prefer the
`cpu_s` / `cpu_pct` / wake-up columns (insensitive to load) over wall-clock columns, and compare Debug vs Release rows measured in the same chain.

## State at the end of phase w26
`.state/build-release`, `.state/build-asan`, `.state/install-release`, `/dev/shm/w26p-fx` and the `w26p-*` scratch were **deleted** (rebuild them with `.state/w26p-cfg.sh`/`w26p-build.sh`, not versioned; flags under "Build recipes used" above). **Kept**: `.state/libfm-overlay-release` (Release libfm-qt6, 4.3 MB, ready for `LD_LIBRARY_PATH`/`pflib.BINS['relfull']`), `.state/w26p-shim.so` and the data in `.state/p8/w26-perf/`. Fixtures are recreated by `pflib.make_fixtures()`.
When running `ctest-subset.sh` with `build-asan`, the ASan/LSan/UBSan reports all land in `<out>/ubsan.<pid>` (shared runtime), not in `ctest.log`; `ASAN_LEAKS=0` turns LSan off.
