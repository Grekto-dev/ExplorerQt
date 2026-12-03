#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# tools/asan/run.sh <out-dir> <test> [<test> ...] : run each CTest entry of the ASan+UBSan build (.state/build-asan) one after
# the other inside ONE private session (private HOME/XDG/TMPDIR, own dbus, offscreen). One log per test in <out-dir>:
#   <test>.ctest.log (ctest -V output: test stdout/stderr, where GCC prints the UBSan reports: its log_path is ignored), <test>.san.<pid> (ASan/LSan/UBSan reports: the sanitizers share one log_path).
# Environment knobs: ASAN_TIMEOUT_FACTOR (multiplies every TIMEOUT property, default 4), ASAN_TIMEOUT (default for tests without one, 1500 s), ASAN_EXTRA (appended to ASAN_OPTIONS, e.g. fast_unwind_on_malloc=0), LSAN_SUPP (suppressions file, default tools/asan/lsan.supp).
# Prerequisite: .state/w5a-env.sh of the worktree (defines OV = libfm overlay prefix, CM/CT/NJ = cmake/ctest/ninja); build first with tools/asan/build.sh.
# A summary line per test ("name rc seconds asan-reports") goes to <out-dir>/summary.txt.
WT=${WT:-$(cd "$(dirname "$0")/../.." && pwd)}
[ -f "$WT/tools/asan/lsan.supp" ] || WT=$(cd "$(dirname "$0")/../.." && pwd)
out=$(realpath -m "$1"); shift
mkdir -p "$out"
cd "$WT"; source .state/w5a-env.sh >/dev/null 2>&1; cd "$WT"
SUPP=${LSAN_SUPP:-$WT/tools/asan/lsan.supp}
TMO=${ASAN_TIMEOUT:-1500}
/usr/bin/python3 "$WT/tools/asan/scale-ctest-timeouts.py" "$WT/.state/build-asan" "${ASAN_TIMEOUT_FACTOR:-4}"
s=$(mktemp -d "${ASAN_SCRATCH:-${TMPDIR:-/tmp}}/asan-run.XXXXXX"); install -dm700 "$s"/{h,c,d,k,s,r,t}
UVC=${UV_CACHE_DIR:-$HOME/.cache/uv}
export WT OV CT out SUPP TMO
env -u DISPLAY -u WAYLAND_DISPLAY -u DBUS_SESSION_BUS_ADDRESS -u LIBFMQT_OVERLAY_PREFIX -u LANGUAGE -u GTK_THEME -u QT_STYLE_OVERRIDE -u EXPLORER_ICON_SET \
 HOME="$s/h" XDG_CONFIG_HOME="$s/c" XDG_DATA_HOME="$s/d" XDG_CACHE_HOME="$s/k" XDG_STATE_HOME="$s/s" XDG_RUNTIME_DIR="$s/r" TMPDIR="$s/t" \
 QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= LC_ALL=C.UTF-8 LANG=C.UTF-8 UV_CACHE_DIR="$UVC" UV_OFFLINE=1 \
\
 dbus-run-session -- bash -c '
  source .deps/env.sh; export LD_LIBRARY_PATH=$OV/lib:${LD_LIBRARY_PATH:-}
  for t in "$@"; do
    t0=$(date +%s)
    UBSAN_OPTIONS="print_stacktrace=1:halt_on_error=0:log_path=$out/$t.san" \
    ASAN_OPTIONS="detect_leaks=1:abort_on_error=0:halt_on_error=0:detect_stack_use_after_return=1${ASAN_EXTRA:+:$ASAN_EXTRA}:log_path=$out/$t.san" \
    LSAN_OPTIONS="suppressions=$SUPP:print_suppressions=0" \
      $CT --test-dir .state/build-asan --parallel 1 -V --timeout $TMO -R "^$t\$" > "$out/$t.ctest.log" 2>&1
    rc=$?
    n=$(cat "$out"/$t.san.* 2>/dev/null | grep -c "^SUMMARY: \(Address\|Leak\)Sanitizer"); u=$(grep -c "runtime error:" "$out/$t.ctest.log")
    echo "$t rc=$rc secs=$(( $(date +%s)-t0 )) asan_reports=$n ubsan_errors=$u" | tee -a "$out/summary.txt"
  done' _ "$@"
