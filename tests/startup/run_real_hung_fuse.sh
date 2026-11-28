#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# run_real_hung_fuse.sh <tst_startupblock> <python3>: the startup test against a REAL stuck gvfsd-trash, without root or the simulation.
# A user+mount namespace (unshare -Urm) gets a FUSE mount whose server never answers; the session bus (and with it gvfsd-trash, which scans the
# mounts) is started INSIDE it, so `gio info trash:///` hangs exactly as with a dead CIFS share. Skips (77) where that is not possible.
set -u
test_bin=$1; py=$2
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
[[ -c /dev/fuse ]] && unshare -Urm true 2>/dev/null || { echo "no user namespace / /dev/fuse: skipped"; exit 77; }
root=$(mktemp -d "${TMPDIR:-/tmp}/w19t-fuse.XXXXXX") || exit 2
trap 'chmod -R u+rwX "$root" 2>/dev/null; rm -rf "$root"' EXIT
install -dm700 "$root"/{h,c,d,k,s,r,t,m}
inner='export HOME=$1/h XDG_CONFIG_HOME=$1/c XDG_DATA_HOME=$1/d XDG_CACHE_HOME=$1/k XDG_STATE_HOME=$1/s XDG_RUNTIME_DIR=$1/r TMPDIR=$1/t
unset DBUS_SESSION_BUS_ADDRESS DISPLAY; export STARTUP_BLOCK_REAL=1
exec dbus-run-session -- "$2"'
unshare -Urm "$py" "$here/hung_fuse_ns.py" "$root/m/dead" bash -c "$inner" inner "$root" "$test_bin"
