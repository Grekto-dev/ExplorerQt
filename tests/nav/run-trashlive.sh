#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Runs tst_trashlive inside a private HOME/XDG tree that exists BEFORE the private D-Bus session starts: gvfsd-trash (activated by that bus)
# inherits the temporary XDG_DATA_HOME, so `trash:///` is the test's own bin and never the user's. The test refuses to run otherwise.
set -euo pipefail
tst="${1:?usage: run-trashlive.sh <tst_trashlive> [args]}"
shift
home="$(mktemp -d "${TMPDIR:-/tmp}/trashlive-home-XXXXXX")"
case "$home" in */trashlive-home-??????) ;; *) echo "unexpected temp home: $home" >&2; exit 2 ;; esac
child=""
kill_group() { [ -n "$child" ] && kill -TERM -- "-$child" 2>/dev/null || true; sleep 0.3; [ -n "$child" ] && kill -KILL -- "-$child" 2>/dev/null || true; }
cleanup() {
    trap '' INT TERM HUP
    kill_group
    for m in "$home/run/gvfs"; do
        if mountpoint -q "$m" 2>/dev/null; then fusermount3 -uz "$m" 2>/dev/null || fusermount -uz "$m" 2>/dev/null || true; fi
    done
    rm -rf --one-file-system -- "$home" || true
}
trap cleanup EXIT
trap 'exit 143' TERM
trap 'exit 130' INT
mkdir -p "$home/data" "$home/config" "$home/cache" "$home/state" "$home/run"
chmod 700 "$home/run"
inherited_bus="${DBUS_SESSION_BUS_ADDRESS:-}"
# gvfsd-trash also lists the Recycle Bin of every volume ($topdir/.Trash-$uid and .Trash), so the private bin is not private yet: where an
# unprivileged mount namespace is allowed, those folders are covered by empty ones for this session only (still the same user inside).
hide=()
if unshare --user --mount --map-root-user true 2>/dev/null; then
    hide=(unshare --user --mount --map-root-user bash -c '
        while IFS= read -r m; do
            printf -v m "%b" "$m"
            for d in "${m%/}/.Trash-$1" "${m%/}/.Trash"; do [ ! -d "$d" ] || mount -t tmpfs -o mode=700 tmpfs "$d" 2>/dev/null || true; done
        done < <(findmnt -rno TARGET)
        exec unshare --user --map-user="$1" --map-group="$2" "${@:3}"' hide "$(id -u)" "$(id -g)")
fi
env -u DBUS_SESSION_BUS_ADDRESS -u LANGUAGE \
    TRASHLIVE_INHERITED_BUS="$inherited_bus" TRASHLIVE_HOME="$home" \
    HOME="$home" XDG_DATA_HOME="$home/data" XDG_CONFIG_HOME="$home/config" \
    XDG_CACHE_HOME="$home/cache" XDG_STATE_HOME="$home/state" XDG_RUNTIME_DIR="$home/run" \
    QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}" GVFS_DISABLE_FUSE=1 \
    setsid ${hide[@]+"${hide[@]}"} dbus-run-session -- "$tst" "$@" &
child=$!
rc=0
wait "$child" || rc=$?
exit "$rc"
