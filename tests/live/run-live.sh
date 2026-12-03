#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Runs tst_liveupdates inside a private HOME/XDG tree that exists BEFORE the private D-Bus session starts (gvfsd-trash, activated by that bus,
# inherits the temporary XDG_DATA_HOME: `trash:///` is the test's own bin, never the user's). Extra arguments go to the test binary.
set -euo pipefail
tst="${1:?usage: run-live.sh <tst_liveupdates> [args]}"
shift
home="$(mktemp -d "${TMPDIR:-/tmp}/livehome-XXXXXX")"
case "$home" in */livehome-??????) ;; *) echo "unexpected temp home: $home" >&2; exit 2 ;; esac
child=""
cleanup() {
    trap '' INT TERM HUP
    [ -n "$child" ] && kill -TERM -- "-$child" 2>/dev/null || true
    sleep 0.3
    [ -n "$child" ] && kill -KILL -- "-$child" 2>/dev/null || true
    for m in "$home/run/gvfs"; do
        if mountpoint -q "$m" 2>/dev/null; then fusermount3 -uz "$m" 2>/dev/null || fusermount -uz "$m" 2>/dev/null || true; fi
    done
    rm -rf --one-file-system -- "$home" || true
}
trap cleanup EXIT
trap 'exit 143' TERM
trap 'exit 130' INT
mkdir -p "$home/data" "$home/config" "$home/cache" "$home/state" "$home/run" "$home/h"
chmod 700 "$home/run"
env -u DBUS_SESSION_BUS_ADDRESS -u LANGUAGE \
    LIVE_PRIVATE_SESSION=1 LIVE_HOME="$home" \
    HOME="$home/h" XDG_DATA_HOME="$home/data" XDG_CONFIG_HOME="$home/config" \
    XDG_CACHE_HOME="$home/cache" XDG_STATE_HOME="$home/state" XDG_RUNTIME_DIR="$home/run" \
    QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" GVFS_DISABLE_FUSE=1 \
    setsid dbus-run-session -- "$tst" "$@" &
child=$!
rc=0
wait "$child" || rc=$?
exit "$rc"
