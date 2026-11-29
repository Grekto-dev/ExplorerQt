#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measurement (3): CPU at rest and wake-ups of the real app in a private Xephyr.

  idle.py [--bin installed|release] [--dur 60] [--strace]

Phases (each `--dur` s, the app untouched): focused-idle, address-bar-editing (text caret blinks), minimized (WM_CHANGE_STATE iconic), other-desktop
(_NET_CURRENT_DESKTOP=1), 8-tabs-idle.  Per phase: CPU seconds delta (utime+stime, from /proc/PID/stat), voluntary+involuntary context switches delta
(= wake-ups) per thread (/proc/PID/task/*/status), D-Bus messages seen on the private bus (dbus-monitor), plus the inotify watch count (fdinfo) and thread
names.  --strace: the app runs under `strace -f -c` for one idle phase (syscall counts: poll/futex/read/recvmsg...).
CSV: .state/p8/w26-perf/idle-<bin>.csv ; json details: idle-<bin>.json
"""
import sys, os, time, argparse, json, re, subprocess, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pflib import *


def inotify_watches(pid):
    n = 0; fds = 0
    for fd in Path(f'/proc/{pid}/fd').iterdir():
        try:
            if os.readlink(fd) == 'anon_inode:inotify':
                fds += 1; n += sum(1 for l in open(f'/proc/{pid}/fdinfo/{fd.name}') if l.startswith('inotify wd:'))
        except OSError: pass
    return fds, n


def netwm(s, msg, data):
    from Xlib import X, display, protocol
    d = s.x(); root = d.screen().root
    ev = protocol.event.ClientMessage(window=data[0], client_type=d.intern_atom(msg), data=(32, data[1]))
    root.send_event(ev, event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask); d.sync()


def phase(s, pid, name, dur, rows, detail, bus_log=None):
    c0 = cpu_seconds(pid); v0, nv0, per0 = ctxt(pid); t0 = time.monotonic()
    if bus_log: bus_log.truncate(0); bus_log.seek(0)
    time.sleep(dur)
    c1 = cpu_seconds(pid); v1, nv1, per1 = ctxt(pid); el = time.monotonic() - t0
    dper = {k: per1.get(k, 0) - per0.get(k, 0) for k in per1}
    top = sorted(dper.items(), key=lambda kv: -kv[1])[:6]
    wake = sum(v for v in dper.values() if v > 0)      # per-thread deltas: a total over all threads can shrink when pooled threads exit
    nmsg = 0
    if bus_log:
        bus_log.flush(); txt = open(bus_log.name).read(); nmsg = len(re.findall(r'^(method call|signal|method return|error)', txt, re.M))
        detail[name + '_bus'] = collections.Counter(re.findall(r'member=(\w+)', txt)).most_common(8)
    fi, wd = inotify_watches(pid)
    rows.append([name, f'{(c1 - c0) / el * 100:.3f}', f'{wake / el:.1f}', f'{max(0, v1 - v0) / el:.1f}', f'{nmsg / el:.2f}', fi, wd, sum(threads(pid).values()), loadavg()])
    detail[name + '_threads_top'] = top
    print(rows[-1], top[:3], flush=True)


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--bin', default='installed'); ap.add_argument('--dur', type=float, default=60); ap.add_argument('--strace', action='store_true')
    a = ap.parse_args(); make_fixtures(); OUT.mkdir(parents=True, exist_ok=True)
    rows = []; detail = {}
    with Session('idle') as s:
        wrap = []
        if a.strace: wrap = ['strace', '-f', '-c', '-o', str(OUT / f'idle-{a.bin}.strace-c')]
        s.launch(FX / 'small', a.bin, wrapper=wrap, extra_env={'LD_PRELOAD': str(SHIM), 'W26_TIMERFD': str(s.root / 'timerfd.log')})
        pid = s.wait_pid(10)
        for _ in range(100):
            top, w = s.find_app_window()
            if top: break
            time.sleep(0.1)
        s.cur_pid = pid; settle(s, w, 1.5, 30); s.move(600, 400); time.sleep(2)
        detail['threads'] = threads(pid); detail['fds'] = fdcount(pid)
        busp = subprocess.Popen(['dbus-monitor', '--address', s.bus], stdout=open(s.root / 'bus.log', 'w'), stderr=subprocess.DEVNULL, start_new_session=True); s.pids.append(busp.pid)
        bl = open(s.root / 'bus.log', 'r+')
        if a.strace:
            phase(s, pid, 'focused-idle', a.dur, rows, detail, bl)
        else:
            phase(s, pid, 'focused-idle', a.dur, rows, detail, bl)
            s.key('l', ('Control_L',)); time.sleep(0.5)
            phase(s, pid, 'address-bar-editing(caret)', a.dur, rows, detail, bl)
            s.key('Escape'); time.sleep(0.3)
            from Xlib import X
            d = s.x(); atom = 'WM_CHANGE_STATE'
            netwm(s, atom, (top, [3, 0, 0, 0, 0]))
            time.sleep(1.5); detail['minimized_window_viewable'] = [(nm, g.width) for _, nm, g in s.toplevels() if nm == 'small'] ; phase(s, pid, 'minimized', a.dur, rows, detail, bl)
            from Xlib import X
            netwm(s, '_NET_ACTIVE_WINDOW', (top, [1, 0, 0, 0, 0])); time.sleep(1)
            netwm(s, '_NET_CURRENT_DESKTOP', (d.screen().root, [1, 0, 0, 0, 0])); time.sleep(1.5)
            phase(s, pid, 'other-desktop', a.dur, rows, detail, bl)
            netwm(s, '_NET_CURRENT_DESKTOP', (d.screen().root, [0, 0, 0, 0, 0])); time.sleep(1)
            s.move(600, 400); s.click(600, 400)
            for i in range(7): s.key('t', ('Control_L',)); time.sleep(0.4)
            time.sleep(2); phase(s, pid, '8-tabs-idle', a.dur, rows, detail, bl)
        tfl = s.root / 'timerfd.log'
        detail['timerfd_settime_calls'] = len(tfl.read_text().splitlines()) if tfl.exists() else 0
        detail['timerfd_sample'] = tfl.read_text().splitlines()[:5] if tfl.exists() else []
        if a.strace:
            s.kill_app(); time.sleep(1)
    hdr = ['phase', 'cpu_pct', 'wakeups_per_s', 'voluntary_per_s', 'dbus_msgs_per_s', 'inotify_fds', 'inotify_watches', 'threads', 'load']
    if not a.strace:
        for r in rows: csv_append(OUT / f'idle-{a.bin}.csv', hdr, r)
        json.dump(detail, open(OUT / f'idle-{a.bin}.json', 'w'), indent=1, default=str)


if __name__ == '__main__':
    main()
