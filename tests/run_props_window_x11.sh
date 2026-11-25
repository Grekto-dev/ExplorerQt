#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Optional X11 verification of the Properties window (tests/props_window_x11.py --verify) on a PRIVATE nested X server.
# usage: run_props_window_x11.sh <binary> <none|compositor> <out-dir>
#   none        Xephyr + metacity --no-composite  -> the window must be opaque and shaped (no black corners)
#   compositor  Xephyr (+COMPOSITE, glamor) + muffin -> the window must be ARGB with _GTK_FRAME_EXTENTS
# Never touches :0/:1: it picks a free display number, owns the server and the WM it starts, and kills only those pids.
set -euo pipefail
[[ $# -eq 3 ]] || { echo "usage: $0 <binary> <none|compositor> <out-dir>" >&2; exit 2; }
bin=$1; mode=$2; out=$3
repo=$(cd "$(dirname "$0")/.." && pwd)
for tool in Xephyr xprop ss; do command -v "$tool" >/dev/null || { echo "SKIP: $tool missing"; exit 77; }; done
[[ $mode == compositor ]] && { command -v muffin >/dev/null || { echo "SKIP: muffin missing"; exit 77; }; } || { command -v metacity >/dev/null || { echo "SKIP: metacity missing"; exit 77; }; }
/usr/bin/python3 -c 'import Xlib, PIL' 2>/dev/null || { echo "SKIP: python3-xlib/PIL missing"; exit 77; }
scratch=$(mktemp -d "${TMPDIR:-/tmp}/propsx11-run.XXXXXX")
xpid=""; wpid=""
cleanup() {
    [[ -n $wpid ]] && kill "$wpid" 2>/dev/null || true
    [[ -n $xpid ]] && kill "$xpid" 2>/dev/null || true
    wait 2>/dev/null || true
}
trap cleanup EXIT
n=""
for cand in $(seq 71 99); do
    [[ -e /tmp/.X11-unix/X$cand || -e /tmp/.X$cand-lock ]] || { n=$cand; break; }
done
[[ -n $n ]] || { echo "no free display number" >&2; exit 2; }
xargs_=(-screen "${XEPHYR_SCREEN:-1280x800}" -ac -nolisten tcp)   # (a bigger screen for a scaled application)
[[ $mode == compositor ]] && xargs_+=(-glamor +extension COMPOSITE)
Xephyr ":$n" "${xargs_[@]}" >"$scratch/xephyr.log" 2>&1 &
xpid=$!
for _ in $(seq 50); do [[ -S /tmp/.X11-unix/X$n ]] && break; sleep .1; done
[[ -S /tmp/.X11-unix/X$n ]] || { echo "Xephyr :$n did not start" >&2; cat "$scratch/xephyr.log" >&2; exit 2; }
# the socket must belong to the Xephyr started here
owner=$(ss -xlp | grep -E "X$n\b" | grep -oE 'pid=[0-9]+' | head -1 | cut -d= -f2)
[[ $owner == "$xpid" ]] || { echo "display :$n is owned by pid $owner, not our Xephyr $xpid" >&2; exit 2; }
if [[ $mode == compositor ]]; then
    mkdir -p "$scratch/wmhome"
    DISPLAY=":$n" GSETTINGS_BACKEND=memory HOME="$scratch/wmhome" DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent muffin --display=":$n" --sm-disable >"$scratch/wm.log" 2>&1 &
    wpid=$!
    /usr/bin/python3 - "$n" <<'PY'
import sys, time
from Xlib import display
d = display.Display(':' + sys.argv[1]); a = d.intern_atom('_NET_WM_CM_S0')
for _ in range(200):
    if d.get_selection_owner(a) != 0:
        sys.exit(0)
    time.sleep(.1)
sys.exit('muffin never took _NET_WM_CM_S0')
PY
else
    DISPLAY=":$n" metacity --display=":$n" --sm-disable --no-composite >"$scratch/wm.log" 2>&1 &
    wpid=$!
    sleep 2
fi
set +e
# X11_PROBE / X11_PROBE_ARGS let another probe (tests/run_main_window_x11.sh) reuse this server + window-manager harness.
DISPLAY=":$n" NO_AT_BRIDGE=1 TMPDIR="$scratch" /usr/bin/python3 "${X11_PROBE:-$repo/tests/props_window_x11.py}" --binary "$bin" --out "$out" \
    --label "$mode" --verify --expect "$mode" ${X11_PROBE_ARGS:-}
rc=$?
set -e
exit $rc
