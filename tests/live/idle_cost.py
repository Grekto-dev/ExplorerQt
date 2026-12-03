#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Idle cost of the real app (offscreen, private HOME/XDG/D-Bus, pinned to ONE core) with N folders/tabs open.

  idle_cost.py <explorerqt binary> <overlay lib dir> [--tabs 1,10,50] [--files 50000] [--secs 10] [--cpu N]

For each N it starts the app with N folder arguments (one tab each), waits for the CPU to go quiet, then measures over <secs>:
CPU ms/s (utime+stime of the process, /proc/PID/stat: load independent), context switches/s of all threads (the wake-ups of the process),
RSS, threads, open fds, inotify watches (lines `inotify wd:` of /proc/PID/fdinfo). One folder holds <files> empty files (in /dev/shm, removed at the end).
Prints one JSON line per N. Never touches the real HOME.
"""
import argparse, json, os, shutil, subprocess, sys, tempfile, time

ap = argparse.ArgumentParser()
ap.add_argument('binary'); ap.add_argument('libdir')
ap.add_argument('--tabs', default='1,10,50'); ap.add_argument('--files', type=int, default=50000)
ap.add_argument('--secs', type=float, default=10.0); ap.add_argument('--cpu', default='')
ap.add_argument('--burst', type=int, default=0, help='also create this many files in the big folder while idle-measuring (cost of a burst)')
args = ap.parse_args()
HZ = os.sysconf('SC_CLK_TCK')


def cpu_ticks(pid):
    f = open('/proc/%d/stat' % pid).read().rsplit(')', 1)[1].split()
    return int(f[11]) + int(f[12])


def ctxt(pid):
    """context switches per thread id (a thread that ends between two readings is left out of the difference, never subtracted)"""
    out = {}
    for t in os.listdir('/proc/%d/task' % pid):
        try:
            n = 0
            for l in open('/proc/%d/task/%s/status' % (pid, t)):
                if l.startswith(('voluntary_ctxt_switches', 'nonvoluntary_ctxt_switches')): n += int(l.split()[1])
            out[t] = n
        except OSError: pass
    return out


def ctxt_delta(a, b):
    return sum(b[t] - a[t] for t in b if t in a)


def facts(pid):
    rss = int([l for l in open('/proc/%d/status' % pid) if l.startswith('VmRSS')][0].split()[1])
    fds = os.listdir('/proc/%d/fd' % pid)
    watches = 0
    for fd in fds:
        try:
            if 'inotify' in os.readlink('/proc/%d/fd/%s' % (pid, fd)):
                watches += sum(1 for l in open('/proc/%d/fdinfo/%s' % (pid, fd)) if l.startswith('inotify wd:'))
        except OSError: pass
    return dict(rss_mb=round(rss / 1024, 1), threads=len(os.listdir('/proc/%d/task' % pid)), fds=len(fds), inotify_watches=watches)


def settle(pid, quiet=1.0, limit=120):
    t0 = time.time(); last = cpu_ticks(pid); calm = 0
    while time.time() - t0 < limit:
        time.sleep(0.25)
        now = cpu_ticks(pid)
        calm = calm + 0.25 if now - last <= 0 else 0
        last = now
        if calm >= quiet: return True
    return False


root = tempfile.mkdtemp(prefix='w43idle-', dir='/dev/shm')
try:
    big = os.path.join(root, 'big'); os.makedirs(big)
    subprocess.check_call('seq -f "f%%06g.txt" 1 %d | (cd %s && xargs touch)' % (args.files, big), shell=True)
    small = []
    for i in range(60):
        d = os.path.join(root, 's%02d' % i); os.makedirs(d)
        for j in range(5): open(os.path.join(d, 'f%d.txt' % j), 'w').close()
        small.append(d)
    out = []
    for n in [int(x) for x in args.tabs.split(',')]:
        home = tempfile.mkdtemp(prefix='w43h-', dir=os.environ.get('TMPDIR', '/tmp'))
        for sub in ('data', 'config', 'cache', 'state', 'run', 'h'): os.makedirs(os.path.join(home, sub), mode=0o700)
        env = {k: v for k, v in os.environ.items() if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'DBUS_SESSION_BUS_ADDRESS', 'LANGUAGE', 'LD_PRELOAD')}
        env.update(HOME=home + '/h', XDG_DATA_HOME=home + '/data', XDG_CONFIG_HOME=home + '/config', XDG_CACHE_HOME=home + '/cache',
                   XDG_STATE_HOME=home + '/state', XDG_RUNTIME_DIR=home + '/run', QT_QPA_PLATFORM='offscreen', QT_QPA_PLATFORMTHEME='',
                   LD_LIBRARY_PATH=args.libdir + ':' + env.get('LD_LIBRARY_PATH', ''), LC_ALL='C.UTF-8', GVFS_DISABLE_FUSE='1', EXPLORER_ICON_SET='fluent')
        folders = [big] + small[:n - 1] if n > 1 else [big]
        cmd = ['dbus-run-session', '--'] + (['taskset', '-c', args.cpu] if args.cpu else []) + [args.binary, '--profile', 'w43idle'] + folders
        p = subprocess.Popen(cmd, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
        try:
            time.sleep(2)
            pid = None
            for _ in range(200):
                time.sleep(0.5)
                for q in os.listdir('/proc'):
                    if q.isdigit():
                        try:
                            if os.readlink('/proc/%s/exe' % q).endswith(os.path.basename(args.binary)) and open('/proc/%s/environ' % q, 'rb').read().find(home.encode()) >= 0: pid = int(q)
                        except OSError: pass
                if pid: break
            if not pid: out.append(dict(tabs=n, error='app did not start')); continue
            settle(pid)
            time.sleep(1)
            c0, w0, t0 = cpu_ticks(pid), ctxt(pid), time.time()
            if args.burst and n == 1:
                subprocess.Popen('seq -f "g%%06g.txt" 1 %d | (cd %s && xargs touch)' % (args.burst, big), shell=True)
            if args.burst and n == 1:   # until the folder has shown everything and the process is quiet again (3 s without CPU)
                time.sleep(2); last = cpu_ticks(pid); calm = 0
                while calm < 3 and time.time() - t0 < 300:
                    time.sleep(0.5); t = cpu_ticks(pid); calm = calm + 0.5 if t == last else 0; last = t
            else:
                time.sleep(args.secs)
            c1, w1, t1 = cpu_ticks(pid), ctxt(pid), time.time()
            r = dict(tabs=n, files_in_big=args.files, cpu_ms_per_s=round((c1 - c0) * 1000.0 / HZ / (t1 - t0), 2), wakeups_per_s=round(ctxt_delta(w0, w1) / (t1 - t0), 2),
                     burst=args.burst if n == 1 else 0)
            if args.burst and n == 1: r.update(cpu_total_s=round((c1 - c0) / HZ, 2), window_s=round(t1 - t0, 1))
            r.update(facts(pid))
            out.append(r)
        finally:
            try: os.killpg(p.pid, 15)
            except OSError: pass
            time.sleep(1)
            try: os.killpg(p.pid, 9)
            except OSError: pass
            shutil.rmtree(home, ignore_errors=True)
            if args.burst:
                subprocess.call('rm -f %s/g*.txt' % big, shell=True)
    for r in out: print(json.dumps(r, ensure_ascii=False))
finally:
    shutil.rmtree(root, ignore_errors=True)
