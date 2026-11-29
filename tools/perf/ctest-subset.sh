#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# ctest-subset.sh <build-dir-name: build-release|build-asan> <ctest -R regex> <out-dir> [timeout-s]
# Runs a subset of the CTest entries in ONE isolated session (private HOME/XDG/TMPDIR + dbus-run-session, offscreen), the same env as the gate shards.
# For build-asan: ASan+LSan+UBSan reports go to <out-dir>/san.<pid> (log_path) and ctest's own log to <out-dir>/ctest.log.
set -u
WT="$(cd "$(dirname "$0")/../.." && pwd)"
B=$1; RX=$2; OUTD=$3; TO=${4:-600}
cd "$WT"; source .state/w5a-env.sh >/dev/null 2>&1; cd "$WT"
mkdir -p "$OUTD"; OUTD=$(cd "$OUTD" && pwd)
s=$(mktemp -d /home/pedro/.hermes/cache/scratch/w26p-ct.XXXXXX); install -dm700 "$s"/{h,c,d,k,s,r,t}
SAN=()
if [[ $B == *asan* ]]; then
  SAN=(ASAN_OPTIONS="detect_leaks=1:abort_on_error=0:detect_stack_use_after_return=0:strict_string_checks=1:fast_unwind_on_malloc=0" UBSAN_OPTIONS="print_stacktrace=1:log_path=$OUTD/ubsan" LSAN_OPTIONS="report_objects=0")
fi
env -u DISPLAY -u WAYLAND_DISPLAY -u DBUS_SESSION_BUS_ADDRESS -u LIBFMQT_OVERLAY_PREFIX -u LANGUAGE -u GTK_THEME -u QT_STYLE_OVERRIDE -u EXPLORER_ICON_SET \
 HOME="$s/h" XDG_CONFIG_HOME="$s/c" XDG_DATA_HOME="$s/d" XDG_CACHE_HOME="$s/k" XDG_STATE_HOME="$s/s" XDG_RUNTIME_DIR="$s/r" TMPDIR="$s/t" \
 QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= LC_ALL=C.UTF-8 LANG=C.UTF-8 UV_CACHE_DIR=/home/pedro/.cache/uv UV_OFFLINE=1 "${SAN[@]}" \
 dbus-run-session -- bash -c "source .deps/env.sh; export LD_LIBRARY_PATH=$OV/lib:\${LD_LIBRARY_PATH:-}; exec nice -n 10 $CT --test-dir .state/$B --parallel 1 --timeout $TO --output-on-failure -R '$RX'" > "$OUTD/ctest.log" 2>&1
rc=$?
rm -rf "$s" 2>/dev/null; echo "rc=$rc" >> "$OUTD/ctest.log"; exit $rc
