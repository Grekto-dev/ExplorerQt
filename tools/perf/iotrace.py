#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measurement (7): cold I/O paths on the GUI thread. The app runs under `strace -f -tt -T`; a scripted session drives common flows (context menu, Properties of a
file and of a 50 000-entry folder, 'Este Computador', Lixeira, Rede, mime icons in a folder of mixed types) and the report lists, per flow, the time to idle
(frame stable + CPU idle) and every syscall of the GUI thread (tid == pid) that took >= 5 ms, plus execve/connect counts.

  iotrace.py [--bin installed|relfull]
Outputs .state/p8/w26-perf/iotrace-<bin>.{json,strace}
"""
import sys, os, re, time, argparse, json, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pflib import *


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--bin', default='installed'); ap.add_argument('--slow-ms', type=float, default=5.0)
    a = ap.parse_args(); make_fixtures(); OUT.mkdir(parents=True, exist_ok=True)
    log = OUT / f'iotrace-{a.bin}.strace'; flows = []
    with Session('io') as s:
        s.launch(FX, a.bin, wrapper=['strace', '-f', '-tt', '-T', '-qq', '-s', '100', '-o', str(log), '-e', 'trace=%file,%network,%process,%desc,ioctl,poll,ppoll,futex,flock,fsync,fdatasync'])
        pid = s.wait_pid(10)
        for _ in range(150):
            top, w = s.find_app_window()
            if top: break
            time.sleep(0.1)
        s.cur_pid = pid; settle(s, w, 2.0, 60); s.wmove(500, 300)

        def flow(name, fn, quiet=1.0, limit=60):
            t_wall = time.strftime('%H:%M:%S'); c0 = cpu_seconds(pid); n0 = log.stat().st_size; t0 = time.monotonic()
            fn(); dt, n, to = settle(s, w, quiet, limit)
            flows.append({'flow': name, 'idle_after_s': round(dt, 2), 'cpu_s': round(cpu_seconds(pid) - c0, 2), 'timed_out': to, 'strace_from': n0, 'strace_to': None, 'wall_start': t_wall})
            time.sleep(0.3); flows[-1]['strace_to'] = log.stat().st_size
            print(flows[-1], flush=True)
        flow('right-click file (context menu)', lambda: s.wclick(400, 203, 3))
        flow('close menu', lambda: s.key('Escape'), 0.5)
        flow('Properties (Alt+Enter) of a 50 000-entry folder', lambda: (s.wclick(400, 203), s.key('Return', ('Alt_L',))), 2.0, 90)
        flow('close properties', lambda: s.key('Escape'), 0.5)
        flow('open Este Computador (computer:///)', lambda: goto(s, 'computer:///'))
        flow('open Lixeira (trash:///)', lambda: goto(s, 'trash:///'))
        flow('open Rede (network:///)', lambda: goto(s, 'network:///'), 1.0, 60)
        flow('open small (mixed mime types, details)', lambda: goto(s, FX / 'small'))
        flow('open img2000 (details; icons by type)', lambda: goto(s, FX / 'img2000'), 1.0, 90)
        flow('open Início (home:///)', lambda: s.key('Home', ('Alt_L',)))
        s.kill_app()
    # parse
    slow = collections.defaultdict(lambda: collections.Counter()); cnt = collections.defaultdict(lambda: collections.Counter()); mainslow = collections.defaultdict(list)
    raw = open(log, 'rb').read()
    for f in flows:
        chunk = raw[f['strace_from']:f['strace_to']].decode(errors='replace')
        ex = 0; conn = 0; opens = 0; stats = 0; main_ms = 0.0; slowops = []
        for l in chunk.splitlines():
            m = re.match(r'(\d+)\s+\d\d:\d\d:\d\d\.\d+\s+(\w+)\((.*?)\)\s+=\s+(\S+).*<([\d.]+)>$', l)
            if not m: continue
            tid, call, args, ret, dur = m.groups(); dur = float(dur) * 1000
            if call == 'execve': ex += 1
            elif call == 'connect': conn += 1
            elif call == 'openat': opens += 1
            elif call in ('newfstatat', 'statx', 'stat', 'lstat', 'access', 'readlink'): stats += 1
            if int(tid) == pid and dur >= a.slow_ms and call not in ('poll', 'ppoll', 'futex', 'epoll_wait', 'epoll_pwait', 'wait4', 'waitid'):
                slowops.append((round(dur, 1), call, args[:90])); main_ms += dur
        f.update(execve=ex, connect=conn, openat=opens, stat_family=stats, gui_thread_slow_syscalls=len(slowops), gui_thread_slow_ms=round(main_ms, 1), slowest=sorted(slowops, reverse=True)[:6])
        del f['strace_from'], f['strace_to']
    json.dump(flows, open(OUT / f'iotrace-{a.bin}.json', 'w'), indent=1)
    for f in flows: print(f['flow'], '| idle', f['idle_after_s'], 's cpu', f['cpu_s'], '| exec', f['execve'], 'conn', f['connect'], 'open', f['openat'], 'stat', f['stat_family'], '| GUI-thread slow syscalls', f['gui_thread_slow_syscalls'], f['gui_thread_slow_ms'], 'ms', f['slowest'][:2])


if __name__ == '__main__':
    main()
