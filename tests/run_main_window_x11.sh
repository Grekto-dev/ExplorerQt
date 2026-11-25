#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Optional X11 verification of the MAIN window's rounded corners (tests/main_window_x11.py --verify) on a PRIVATE nested X server.
# usage: run_main_window_x11.sh <binary> <none|compositor> <out-dir>
#   none        Xephyr + metacity --no-composite  -> opaque window shaped by a mask, no _GTK_FRAME_EXTENTS
#   compositor  Xephyr (+COMPOSITE, glamor) + muffin -> ARGB window with a shadow margin published in _GTK_FRAME_EXTENTS
# Server and window-manager handling is the Properties harness (run_props_window_x11.sh): never touches :0/:1, kills only its own pids.
# MAIN_WINDOW_SCALE=1.5 runs the application with QT_SCALE_FACTOR=1.5; MAIN_WINDOW_ARGS=--dark asks for the dark scheme (gtk3 platform theme).
here=$(cd "$(dirname "$0")" && pwd)
export X11_PROBE="$here/main_window_x11.py"
export X11_PROBE_ARGS="--scale ${MAIN_WINDOW_SCALE:-1} ${MAIN_WINDOW_ARGS:-}"
exec "$here/run_props_window_x11.sh" "$@"
