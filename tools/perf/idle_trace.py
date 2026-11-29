#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measurement (3b): WHO wakes the idle app. strace -f -tt of the poll/futex/read/write family for N idle seconds, then a histogram of
the wake-up period per thread and the poll timeouts (the timeout of the main thread's ppoll is the next QTimer deadline).

  idle_trace.py [--bin installed] [--seconds 10] [--phase focused|caret]
"""
import sys, os, re, time, argparse, collections, json
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pflib import *


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--bin', default='installed'); ap.add_argument('--seconds', type=float, default=10); ap.add_argument('--phase', default='focused')
    a = ap.parse_args(); make_fixtures(); OUT.mkdir(parents=True, exist_ok=True)
    with Session('itrace') as s:
        log = OUT / f'idletrace-{a.bin}-{a.phase}.strace'
        s.launch(FX / 'small', a.bin, wrapper=['strace', '-f', '-tt', '-qq', '-e', 'trace=ppoll,poll,epoll_wait,epoll_pwait,futex,read,write,recvmsg,sendmsg,timerfd_settime,clock_nanosleep,select,pselect6', '-o', str(log)])
        pid = s.wait_pid(10)
        for _ in range(100):
            top, w = s.find_app_window()
            if top: break
            time.sleep(0.1)
        s.cur_pid = pid; settle(s, w, 1.5, 30); s.move(600, 400); time.sleep(2)
        if a.phase == 'caret': s.key('l', ('Control_L',)); time.sleep(0.5)
        t0 = time.time(); mark = os.path.getsize(log)
        time.sleep(a.seconds)
        end = os.path.getsize(log)
        s.kill_app()
    data = open(log, errors='replace').read().encode()[mark:end].decode(errors='replace')
    byt = collections.defaultdict(list); polls = collections.Counter(); calls = collections.Counter()
    for l in data.splitlines():
        m = re.match(r'(\d+)\s+(\d\d):(\d\d):(\d\d\.\d+)\s+(\w+)\((.*)', l)
        if not m: continue
        tid, h, mi, sec, call, rest = m.groups(); ts = int(h) * 3600 + int(mi) * 60 + float(sec)
        calls[(tid, call)] += 1
        if call in ('ppoll', 'poll', 'epoll_wait', 'epoll_pwait', 'clock_nanosleep'):
            byt[tid].append(ts)
            tm = re.search(r'tv_sec=(\d+), tv_nsec=(\d+)', rest)
            if tm: polls[(tid, round(int(tm.group(1)) + int(tm.group(2)) / 1e9, 2))] += 1
            else:
                tm = re.search(r', (-?\d+)\)\s*=', rest); polls[(tid, tm.group(1) + ' ms' if tm else rest[-30:])] += 1
    res = {'seconds': a.seconds, 'calls_by_tid_call': {f'{k[0]}:{k[1]}': v for k, v in calls.most_common(25)}, 'poll_timeouts_top': [[f'{k[0]}', k[1], v] for k, v in polls.most_common(20)], 'wake_period_hist': {}}
    for tid, ts in byt.items():
        d = [round(b - a_, 2) for a_, b in zip(ts, ts[1:])]
        if d: res['wake_period_hist'][tid] = collections.Counter(d).most_common(8)
    json.dump(res, open(OUT / f'idletrace-{a.bin}-{a.phase}.json', 'w'), indent=1)
    print(json.dumps(res, indent=1)[:5000])


if __name__ == '__main__':
    main()
