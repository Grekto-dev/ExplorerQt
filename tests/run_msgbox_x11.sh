#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Optional X11 verification of a dressed QMessageBox (tests/msgbox/msgbox_x11.py --verify) on a PRIVATE nested X server.
# usage: run_msgbox_x11.sh <probe binary> <none|compositor> <out-dir>   (server + window-manager handling: run_props_window_x11.sh)
[[ -n ${DISPLAY:-} ]] || { echo "SKIP: no host display for the nested X server"; exit 77; }
here=$(cd "$(dirname "$0")" && pwd)
export X11_PROBE="$here/msgbox/msgbox_x11.py"
export X11_PROBE_ARGS="--scale ${MSGBOX_SCALE:-1} ${MSGBOX_MATRIX:+--matrix}"   # MSGBOX_MATRIX=1: capture the 4 x 4 matrix, no checks
exec "$here/run_props_window_x11.sh" "$@"
