#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Optional X11 verification of the framed dialogs of batch L8 (tests/dialogs/dialogs_x11.py --verify) on a PRIVATE nested X server.
# usage: run_dialogs_x11.sh <dialogs_probe binary> <none|compositor> <out-dir>   (server + window-manager handling: run_props_window_x11.sh)
[[ -n ${DISPLAY:-} ]] || { echo "SKIP: no host display for the nested X server"; exit 77; }
here=$(cd "$(dirname "$0")" && pwd)
export X11_PROBE="$here/dialogs/dialogs_x11.py"
export X11_PROBE_ARGS=""
exec "$here/run_props_window_x11.sh" "$@"
