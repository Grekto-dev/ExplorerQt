#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measurement (2)+(4): memory after each step of a scripted session, plus the time each heavy step takes (until the view stops changing).

  mem.py [--bin installed|release] [--reps 1] [--idle-min 0] [--tag x] [--steps all]

Steps: fresh -> nav50 (50 folders by address bar) -> tabs8 -> home -> big50k (open 50 000 entries; time to stable; Ctrl+A) -> big50k views (icons/thumbs/compact/details; sort click)
       -> img2000 thumbnails (large icons mode) -> closetabs (back to 1 tab) -> malloc_trim (SIGUSR2 of the shim: arena before/after) -> [idle N min].
CSV: .state/p8/w26-perf/mem-<bin><tag>.csv  (step, rss, pss, anon, private_dirty, hwm, threads, fds, seconds, load). Needs the LD_PRELOAD shim (tools/perf/w26shim.c -> scratch/w26p-shim.so).
"""
import sys, os, time, argparse, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pflib import *


def snap(s, pid, step, secs=0.0, rows=None, log=None):
    sm = smaps_rollup(pid); st = status(pid)
    r = [step, sm.get('Rss', 0), sm.get('Pss', 0), sm.get('Anonymous', 0), sm.get('Private_Dirty', 0), int(st.get('VmHWM', '0 kB').split()[0]), int(st.get('Threads', 0)), sum(fdcount(pid).values()), f'{secs:.2f}', loadavg()]
    rows.append(r); print(' '.join(str(x) for x in r), flush=True)


def trim(s, pid, mlog):
    os.kill(pid, signal.SIGUSR2); time.sleep(0.6)


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--bin', default='installed'); ap.add_argument('--idle-min', type=float, default=0); ap.add_argument('--tag', default='')
    ap.add_argument('--icons', default='fluent'); ap.add_argument('--profile', default='clean')
    a = ap.parse_args(); make_fixtures(); OUT.mkdir(parents=True, exist_ok=True)
    rows = []
    with Session('mem', profile=a.profile, icons=a.icons) as s:
        mlog = s.root / 'malloc.txt'
        s.launch(FX / 'small', a.bin, extra_env={'LD_PRELOAD': str(SHIM), 'W26_MALLOC': str(mlog)})
        pid = s.wait_pid(10)
        for _ in range(100):
            top, w = s.find_app_window()
            if top: break
            time.sleep(0.1)
        s.move(600, 400)
        dt, n, to = settle(s, w); snap(s, pid, 'fresh', dt, rows)
        t0 = time.monotonic()
        for i in range(50):
            goto(s, FX / 'nav50' / f'dir-{i:02d}'); time.sleep(0.12)
        dt, n, to = settle(s, w, 0.6); snap(s, pid, 'nav50', time.monotonic() - t0, rows)
        t0 = time.monotonic()
        for i in range(7): s.key('t', ('Control_L',)); time.sleep(0.25)
        dt, n, to = settle(s, w, 0.8); snap(s, pid, 'tabs8', time.monotonic() - t0, rows)
        s.key('Home', ('Alt_L',)); dt, n, to = settle(s, w); snap(s, pid, 'home', dt, rows)
        t0 = time.monotonic(); goto(s, FX / 'big50k'); dt, n, to = settle(s, w, 1.5, 120); snap(s, pid, 'big50k-open', time.monotonic() - t0 - 1.5 if not to else 120, rows)
        t0 = time.monotonic(); s.click(600, 400); s.key('a', ('Control_L',)); dt, n, to = settle(s, w, 0.8, 120); snap(s, pid, 'big50k-selectall', dt, rows)
        for nm, k in (('icons', '1'), ('thumbs', '2'), ('compact', '3'), ('details', '4')):
            s.key(k, ('Control_L', 'Shift_L')); dt, n, to = settle(s, w, 1.0, 120); snap(s, pid, f'big50k-view-{nm}', dt, rows)
        s.click(330, 190); dt, n, to = settle(s, w, 1.0, 120); snap(s, pid, 'big50k-sort-click', dt, rows)
        goto(s, FX / 'img2000'); s.key('2', ('Control_L', 'Shift_L')); dt, n, to = settle(s, w, 2.0, 180); snap(s, pid, 'img2000-thumbs', dt, rows)
        for i in range(7): s.key('w', ('Control_L',)); time.sleep(0.3)
        dt, n, to = settle(s, w, 1.0); snap(s, pid, 'closetabs', dt, rows)
        goto(s, FX / 'small'); s.key('4', ('Control_L', 'Shift_L')); dt, n, to = settle(s, w, 1.0); snap(s, pid, 'back-small-details', dt, rows)
        trim(s, pid, mlog); snap(s, pid, 'after-malloc_trim', 0, rows)
        if a.idle_min:
            t0 = time.monotonic(); k = 0
            while time.monotonic() - t0 < a.idle_min * 60:
                time.sleep(min(300, a.idle_min * 60 - (time.monotonic() - t0) + 0.1)); k += 5; snap(s, pid, f'idle-{k}min', time.monotonic() - t0, rows)
        (OUT / f'mem-{a.bin}{a.tag}-malloc.txt').write_text(mlog.read_text() if mlog.exists() else '')
        top, w = s.find_app_window()
        if top:
            import PIL.Image as I; g = w.get_geometry(); I.frombytes('RGB', (g.width, g.height), s.grab(w), 'raw', 'BGRX').save(OUT / f'mem-{a.bin}{a.tag}-last.png')
    hdr = ['step', 'rss_kb', 'pss_kb', 'anon_kb', 'priv_dirty_kb', 'hwm_kb', 'threads', 'fds', 'seconds', 'load']
    for r in rows: csv_append(OUT / f'mem-{a.bin}{a.tag}.csv', hdr, r)


if __name__ == '__main__':
    main()
