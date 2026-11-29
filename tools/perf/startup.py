#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measurement (1): start-up time of the real app in a private Xephyr.

  startup.py [--bin installed|release|relapp] [--profile clean|user] [--icons fluent|windows] [--mode cold|warm] [--folder small|big50k|img2000]
             [--reps 5] [--lang pt|en] [--tag x]

cold = a NEW private session (new D-Bus, no gvfs daemon running, empty XDG_CACHE_HOME) and the page cache of the binary + every .so
       it maps evicted with posix_fadvise(DONTNEED) (no root needed);  warm = the 2nd.. launches in the SAME session (daemons alive, page cache hot).
Per repetition (CSV .state/p8/w26-perf/startup.csv): t_map (exec -> first viewable top-level of the app), t_first (first frame whose content region differs
from the blank one), t_list (first frame equal to the final, stable one = 'file list populated and icons painted'), t_stable (last change),
CPU seconds (utime+stime) until stable, RSS at stable, load average before/after.
"""
import sys, time, argparse, zlib, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pflib import *


def one(s, folder, binkey, cold, wrapper=(), extra_env=None, settle=1.2, limit=10.0):
    if cold: drop_file_cache(app_cold_files(BINS.get(binkey, binkey)))
    load0 = loadavg()
    s.launch(folder, binkey, wrapper=wrapper, extra_env=extra_env)
    t0 = s.t_exec
    t_map = None; top = None; w = None
    while time.monotonic() - t0 < limit:
        top, w = s.find_app_window()
        if top: t_map = time.monotonic() - t0; break
        time.sleep(0.003)
    if not top: return None
    pid = s.wait_pid(2)
    frames = []; last = None; last_change = None
    first_crc = None; c0 = cpu_seconds(pid) if pid else 0; tc = time.monotonic(); t_idle = 0.0
    while time.monotonic() - t0 < limit:
        try:
            g = w.get_geometry()
            if g.width < 300 or g.height < 300: time.sleep(0.01); continue
            x0, y0 = min(190, g.width // 4), min(170, g.height // 4)
            data = s.grab(w, x0, y0, g.width - x0 - 10, g.height - y0 - 45)
        except Exception:
            time.sleep(0.01); continue
        c = zlib.crc32(data); now = time.monotonic() - t0
        if first_crc is None: first_crc = c
        if c != last: frames.append((now, c)); last = c; last_change = now
        if pid and time.monotonic() - tc >= 0.2:
            c1 = cpu_seconds(pid)
            if c1 - c0 >= 0.02: t_idle = now
            c0 = c1; tc = time.monotonic()
        if now - max(last_change, t_idle) > settle: break
        time.sleep(0.012)
    final = frames[-1][1]
    t_first = next((t for t, c in frames if c != first_crc), None)
    t_list = next((t for t, c in frames if c == final), None)
    r = dict(t_map=t_map, t_first=t_first, t_list=t_list, t_stable=last_change, t_idle=t_idle, cpu=cpu_seconds(pid) if pid else float('nan'),
             rss_kb=smaps_rollup(pid).get('Rss', 0) if pid else 0, nframes=len(frames), load0=load0, load1=loadavg(), pid=pid)
    return r


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--bin', default='installed'); ap.add_argument('--profile', default='clean'); ap.add_argument('--icons', default='fluent')
    ap.add_argument('--mode', default='warm'); ap.add_argument('--folder', default='small'); ap.add_argument('--reps', type=int, default=5)
    ap.add_argument('--lang', default='pt'); ap.add_argument('--tag', default='')
    a = ap.parse_args()
    make_fixtures(); OUT.mkdir(parents=True, exist_ok=True)
    folder = FX / a.folder
    hdr = ['bin', 'profile', 'icons', 'mode', 'folder', 'lang', 'tag', 'rep', 't_map', 't_first', 't_list', 't_stable', 't_cpuidle', 'cpu_s', 'rss_kb', 'load_before', 'load_after']
    rows = []
    if a.mode == 'cold':
        for i in range(a.reps):
            with Session('st', profile=a.profile, icons=a.icons, lang=a.lang) as s:
                r = one(s, folder, a.bin, True)
                if r: rows.append((i, r))
    else:
        with Session('st', profile=a.profile, icons=a.icons, lang=a.lang) as s:
            for i in range(a.reps + 1):                        # launch 0 = priming (daemons/caches), discarded
                r = one(s, folder, a.bin, False)
                s.kill_app(); time.sleep(0.7)
                if r and i > 0: rows.append((i, r))
    for i, r in rows:
        csv_append(OUT / 'startup.csv', hdr, [a.bin, a.profile, a.icons, a.mode, a.folder, a.lang, a.tag, i, *(f'{r[k]:.3f}' if r[k] is not None else '' for k in ('t_map', 't_first', 't_list', 't_stable', 't_idle', 'cpu')), r['rss_kb'], r['load0'], r['load1']])
    for k in ('t_map', 't_first', 't_list', 't_stable', 't_idle', 'cpu'):
        v = [r[k] for _, r in rows if r[k] is not None]
        sm = summarize(v)
        print(f'{a.bin:9s} {a.profile:5s} {a.icons:7s} {a.mode:4s} {a.folder:7s} {k:9s} n={sm["n"]} median={sm["median"]:.3f} p90={sm["p90"]:.3f} min={sm["min"]:.3f} max={sm["max"]:.3f}')
    print('rss median kB', median([r['rss_kb'] for _, r in rows]), 'load', rows[0][1]['load0'] if rows else '-', '->', rows[-1][1]['load1'] if rows else '-')


if __name__ == '__main__':
    main()
