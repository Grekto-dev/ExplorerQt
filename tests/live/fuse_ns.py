#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Inside `unshare -Urm`: mounts a tiny read-only FUSE file system on <mnt> that SHOWS the folder <src> (a remote server's view: changes made
to <src> directly never raise an inotify event on <mnt>), serves it from a thread of this process and runs the rest of the command line in the
same mount namespace. Usage: fuse_ns.py <mnt> <src> <command...>. Only what a folder listing needs: INIT, LOOKUP, GETATTR, OPENDIR, READDIR,
RELEASEDIR, STATFS, ACCESS, FORGET. No file contents (OPEN answers ENOSYS)."""
import ctypes, errno, os, stat, struct, subprocess, sys, threading

mnt, src, cmd = sys.argv[1], sys.argv[2], sys.argv[3:]
os.makedirs(mnt, exist_ok=True)
fd = os.open('/dev/fuse', os.O_RDWR)
libc = ctypes.CDLL(None, use_errno=True)
opts = ('fd=%d,rootmode=40000,user_id=%d,group_id=%d' % (fd, os.getuid(), os.getgid())).encode()
if libc.mount(b'livefuse', mnt.encode(), b'fuse.livefuse', 6, opts) != 0:   # MS_NOSUID|MS_NODEV
    sys.exit('mount failed: errno %d' % ctypes.get_errno())

LOOKUP, FORGET, GETATTR, OPEN, STATFS, INIT, OPENDIR, READDIR, RELEASEDIR, ACCESS, INTERRUPT, DESTROY, BATCH_FORGET = 1, 2, 3, 14, 17, 26, 27, 28, 29, 34, 36, 38, 42
nodes = {1: ''}      # nodeid -> path relative to src
ids = {'': 1}


def node_for(rel):
    if rel not in ids:
        ids[rel] = len(ids) + 2
        nodes[ids[rel]] = rel
    return ids[rel]


def attr(rel):
    st = os.lstat(os.path.join(src, rel))
    return struct.pack('<QQQQQQLLLLLLLLLL', st.st_ino, st.st_size, st.st_blocks, int(st.st_atime), int(st.st_mtime), int(st.st_ctime),
                       st.st_atime_ns % 10**9, st.st_mtime_ns % 10**9, st.st_ctime_ns % 10**9, st.st_mode, st.st_nlink, st.st_uid, st.st_gid,
                       st.st_rdev, 4096, 0)


def serve():
    while True:
        try:
            buf = os.read(fd, 1 << 20)
        except OSError as e:
            if e.errno in (errno.ENODEV, errno.EBADF): return
            if e.errno in (errno.EINTR, errno.EAGAIN): continue
            raise
        length, op, unique, nodeid, uid, gid, pid, _ = struct.unpack_from('<LLQQLLLL', buf, 0)
        body = buf[40:length]
        err, out = 0, b''
        try:
            if op in (FORGET, BATCH_FORGET, INTERRUPT): continue
            if op == INIT:
                out = struct.pack('<LLLLHHLLHHLLLLLLLL', 7, 31, 1 << 17, 0, 12, 9, 1 << 17, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)[:64]
            elif op == LOOKUP:
                name = body.split(b'\0')[0].decode('utf-8', 'surrogateescape')
                rel = os.path.join(nodes[nodeid], name)
                a = attr(rel)
                out = struct.pack('<QQQQLL', node_for(rel), 0, 0, 0, 0, 0) + a
            elif op == GETATTR:
                out = struct.pack('<QLL', 0, 0, 0) + attr(nodes[nodeid])
            elif op == OPENDIR:
                out = struct.pack('<QLL', 0, 0, 0)
            elif op == READDIR:
                fh, off, size = struct.unpack_from('<QQL', body, 0)
                names = ['.', '..'] + sorted(os.listdir(os.path.join(src, nodes[nodeid])))
                chunk = b''
                for i, n in enumerate(names):
                    if i < off: continue
                    raw = n.encode('utf-8', 'surrogateescape')
                    mode = os.lstat(os.path.join(src, nodes[nodeid], n)).st_mode
                    ent = struct.pack('<QQLL', 1000 + i, i + 1, len(raw), (mode >> 12) & 15) + raw
                    ent += b'\0' * (-len(ent) % 8)
                    if len(chunk) + len(ent) > size: break
                    chunk += ent
                out = chunk
            elif op == STATFS:
                out = struct.pack('<QQQQQLLLL6L', 1000, 500, 500, 100, 50, 4096, 255, 4096, 0, 0, 0, 0, 0, 0, 0)
            elif op in (RELEASEDIR, ACCESS):
                out = b''
            elif op == DESTROY:
                out = b''
            else:
                err = -errno.ENOSYS
        except FileNotFoundError:
            err = -errno.ENOENT
        except Exception:
            err = -errno.EIO
        os.write(fd, struct.pack('<LlQ', 16 + len(out), err, unique) + (out if not err else b''))
        if op == DESTROY: return


threading.Thread(target=serve, daemon=True).start()
print('livefuse mounted on', mnt, 'serving', src, flush=True)
sys.exit(subprocess.call(cmd))
