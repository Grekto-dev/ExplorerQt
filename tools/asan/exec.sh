#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# tools/asan/exec.sh <command...> : run ONE command (e.g. a QtTest binary and slot) of the ASan+UBSan build in a private session
# (private HOME/XDG/TMPDIR, own dbus, offscreen) with the sanitizer options of tools/asan/run.sh; reports go to stderr.
WT=${WT:-$(cd "$(dirname "$0")/../.." && pwd)}
cd "$WT"; source .state/w5a-env.sh >/dev/null 2>&1; cd "$WT"
s=$(mktemp -d "${ASAN_SCRATCH:-${TMPDIR:-/tmp}}/asan-exec.XXXXXX"); install -dm700 "$s"/{h,c,d,k,s,r,t}
export OV WT SUPP=${LSAN_SUPP:-$WT/tools/asan/lsan.supp}
env -u DISPLAY -u WAYLAND_DISPLAY -u DBUS_SESSION_BUS_ADDRESS -u LIBFMQT_OVERLAY_PREFIX -u LANGUAGE -u GTK_THEME -u QT_STYLE_OVERRIDE -u EXPLORER_ICON_SET \
 HOME="$s/h" XDG_CONFIG_HOME="$s/c" XDG_DATA_HOME="$s/d" XDG_CACHE_HOME="$s/k" XDG_STATE_HOME="$s/s" XDG_RUNTIME_DIR="$s/r" TMPDIR="$s/t" \
 QT_QPA_PLATFORM=offscreen QT_QPA_PLATFORMTHEME= LC_ALL=C.UTF-8 LANG=C.UTF-8 EXPLORER_ICON_SET=fluent QT_SCALE_FACTOR=${QT_SCALE_FACTOR:-1} \
 UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=0 ASAN_OPTIONS="detect_leaks=${DETECT_LEAKS:-0}:abort_on_error=0:detect_stack_use_after_return=1${ASAN_EXTRA:+:$ASAN_EXTRA}" \
 LSAN_OPTIONS="suppressions=$SUPP" \
 dbus-run-session -- bash -c 'source .deps/env.sh; export LD_LIBRARY_PATH=$OV/lib:${LD_LIBRARY_PATH:-}; exec "$@"' _ "$@"
