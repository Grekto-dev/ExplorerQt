#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Inside `unshare -Urm`: mounts a FUSE file system whose server NEVER answers (not even FUSE_INIT) on <mnt>, then runs the rest of the
command line in the same mount namespace, holding /dev/fuse open until it exits. Any stat() on <mnt> blocks, as on a dead CIFS mount."""
import ctypes, os, subprocess, sys
mnt = sys.argv[1]
cmd = sys.argv[2:]
os.makedirs(mnt, exist_ok=True)
fd = os.open('/dev/fuse', os.O_RDWR)
libc = ctypes.CDLL(None, use_errno=True)
opts = ('fd=%d,rootmode=40000,user_id=%d,group_id=%d' % (fd, os.getuid(), os.getgid())).encode()
if libc.mount(b'w19dead', mnt.encode(), b'fuse', 6, opts) != 0:   # MS_NOSUID|MS_NODEV
    sys.exit('mount failed: errno %d' % ctypes.get_errno())
print('hung fuse mounted on', mnt, flush=True)
rc = subprocess.call(cmd)
sys.exit(rc)
