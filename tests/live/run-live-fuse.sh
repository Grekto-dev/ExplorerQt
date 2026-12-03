#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# run-live-fuse.sh <tst_liveupdates> [args]: the live-updates test inside `unshare -Urm` with tests/live/fuse_ns.py mounted on a private folder
# (a server's view of another folder: its changes never raise an inotify event on the mount). Exit 77 (skipped) where user namespaces or /dev/fuse
# are not available.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
tst="${1:?usage: run-live-fuse.sh <tst_liveupdates> [args]}"
shift
unshare -Urm true 2>/dev/null || { echo "no user namespaces here: skipped"; exit 77; }
[ -c /dev/fuse ] || { echo "no /dev/fuse: skipped"; exit 77; }
base="$(mktemp -d /dev/shm/livefuse-XXXXXX)"
trap 'rm -rf --one-file-system -- "$base"' EXIT
mkdir -p "$base/src" "$base/mnt"
export LIVE_FUSE_MNT="$base/mnt" LIVE_FUSE_SRC="$base/src"
rc=0
unshare -Urm /usr/bin/env python3 "$here/fuse_ns.py" "$base/mnt" "$base/src" bash "$here/run-live.sh" "$tst" "$@" || rc=$?
exit "$rc"
