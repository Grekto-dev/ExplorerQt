#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measurement (4): heavy-folder workloads with the real app in a private Xephyr, with a CPU profile (SIGPROF shim) per scenario.

  workload.py [--bin installed|release] [--profile] [--reps 1]

Scenarios on /dev/shm/w28p-fx/big50k (50 000 entries) and img2000: open (time to stable), select all, each view mode, sort by column, wheel scroll burst
(200 clicks, Details and Icons), window resize x20, thumbnails of 2 000 images.  'wall' = from the input to the moment the frame stopped changing AND the app
was CPU-idle for 1 s (so a busy GUI thread is not mistaken for 'done'); 'cpu' = utime+stime used.  The profile of each scenario goes to
.state/p8/w26-perf/prof-<bin>-<scenario>.json (symprof.py).  CSV: workload-<bin>.csv
"""
import sys, os, time, argparse, json, subprocess
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pflib import *


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--bin', default='installed'); ap.add_argument('--profile', action='store_true'); ap.add_argument('--tag', default='')
    ap.add_argument('--only', default='', help='comma list of scenario names (default: all)')
    a = ap.parse_args(); only = set(x for x in a.only.split(',') if x); make_fixtures(); OUT.mkdir(parents=True, exist_ok=True)
    rows = []
    with Session('work') as s:
        env = {'LD_PRELOAD': str(SHIM)}
        if a.profile: env.update(W26_PROF=str(s.root / 'prof'), W26_HZ='400')
        s.launch(FX / 'small', a.bin, extra_env=env)
        pid = s.wait_pid(10); s.cur_pid = pid
        for _ in range(100):
            top, w = s.find_app_window()
            if top: break
            time.sleep(0.1)
        if not top:
            print('NO WINDOW; exit', s.app.poll(), open(s.root / 'app.log', errors='replace').read()[-1500:]); return
        settle(s, w, 1.5, 30); s.wmove(500, 300); s.wclick(500, 300)
        dumps = [0]

        def run(name, fn, quiet=1.0, limit=240):
            if only and name not in only: fn(); settle(s, w, 0.5, limit); return   # still performed (the next scenario depends on it), just not recorded
            if a.profile:
                os.kill(pid, signal.SIGUSR1); time.sleep(0.3); dumps[0] += 1
            c0 = cpu_seconds(pid); l0 = loadavg(); t0 = time.monotonic()
            fn()
            dt, n, to = settle(s, w, quiet, limit)
            c1 = cpu_seconds(pid)
            rows.append([name, f'{time.monotonic() - t0 - quiet:.2f}', f'{dt:.2f}', f'{c1 - c0:.2f}', n, int(to), l0, loadavg(), s.thumb_files()])
            print(rows[-1], flush=True)
            try:
                import PIL.Image as I
                g = w.get_geometry(); (OUT / f'workload-shots-{a.bin}{a.tag}').mkdir(exist_ok=True)
                I.frombytes('RGB', (g.width, g.height), s.grab(w), 'raw', 'BGRX').resize((g.width // 3, g.height // 3)).save(OUT / f'workload-shots-{a.bin}{a.tag}' / f'{len(rows):02d}-{name}.png')
            except Exception as e: print('shot failed', e)
            if a.profile:
                os.kill(pid, signal.SIGUSR1); time.sleep(0.5)
                f = s.root / f'prof.{dumps[0]}'
                if f.exists():
                    subprocess.run(['/usr/bin/python3', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'symprof.py'), str(f), '--json', str(OUT / f'prof-{a.bin}{a.tag}-{name}.json')], stdout=open(OUT / f'prof-{a.bin}{a.tag}-{name}.txt', 'w'))
                dumps[0] += 1
        run('open-big50k-details', lambda: goto(s, FX / 'big50k'), 1.5)
        run('select-all-50k', lambda: s.key('a', ('Control_L',)), 1.0)
        s.key('Escape'); s.wclick(500, 300)
        run('scroll-200-details', lambda: s.wheel(200), 1.0)
        for nm, k in (('icons', '1'), ('thumbs', '2'), ('compact', '3'), ('details', '4')):
            run(f'view-{nm}', lambda k=k: s.key(k, ('Control_L', 'Shift_L')), 1.0)
            if nm == 'icons': run('scroll-200-icons', lambda: s.wheel(200), 1.0)
        for col, x in (('size', 750), ('type', 650), ('date', 520), ('name', 300)):
            run(f'sort-{col}', lambda x=x: s.wclick(x, 172), 1.0)
        def resize():
            for i in range(20):
                w.configure(width=900 + (i % 2) * 300, height=600 + (i % 2) * 150); s.x().sync(); time.sleep(0.08)
        run('resize-x20', resize, 1.0)
        run('open-img2000-details', lambda: (goto(s, FX / 'img2000'), time.sleep(0.2), s.key('4', ('Control_L', 'Shift_L'))), 2.0)
        run('open-img2000-thumbs', lambda: s.key('2', ('Control_L', 'Shift_L')), 2.0)
        run('scroll-200-thumbs', lambda: s.wheel(200), 1.0)
        run('back-to-small', lambda: goto(s, FX / 'small'), 1.0)
    hdr = ['scenario', 'wall_s', 'last_activity_s', 'cpu_s', 'frame_changes', 'timed_out', 'load_before', 'load_after', 'thumbnail_files_in_cache']
    for r in rows: csv_append(OUT / f'workload-{a.bin}{a.tag}.csv', hdr, r)


if __name__ == '__main__':
    main()
