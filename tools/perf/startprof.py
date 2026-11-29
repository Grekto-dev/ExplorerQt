#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measurement (1c): where the start-up CPU goes (SIGPROF profile of exec -> idle) + how many times / how big the style sheets are applied.

  startprof.py [--bin installed|relfull] [--profile clean|user] [--icons fluent|windows]
Outputs .state/p8/w26-perf/startprof-<bin>-<profile>-<icons>.txt (symprof tables) and .qss.txt (setStyleSheet log: calls, total UTF-16 units, repeated identical applications).
"""
import sys, os, time, argparse, subprocess, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pflib import *


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--bin', default='installed'); ap.add_argument('--profile', default='clean'); ap.add_argument('--icons', default='fluent')
    a = ap.parse_args(); make_fixtures(); OUT.mkdir(parents=True, exist_ok=True)
    tag = f'{a.bin}-{a.profile}-{a.icons}'
    with Session('sprof', profile=a.profile, icons=a.icons) as s:
        qss = s.root / 'qss.log'
        s.launch(FX / 'small', a.bin, extra_env={'LD_PRELOAD': str(SHIM), 'W26_PROF': str(s.root / 'prof'), 'W26_HZ': '1000', 'W26_QSS': str(qss)})
        pid = s.wait_pid(10)
        for _ in range(200):
            top, w = s.find_app_window()
            if top: break
            time.sleep(0.05)
        s.cur_pid = pid; dt, n, to = settle(s, w, 1.5, 60)
        cpu = cpu_seconds(pid)
        os.kill(pid, signal.SIGUSR1); time.sleep(1.0)
        f = s.root / 'prof.0'
        subprocess.run(['/usr/bin/python3', os.path.join(os.path.dirname(os.path.abspath(__file__)), 'symprof.py'), str(f), '--top', '30', '--json', str(OUT / f'startprof-{tag}.json')], stdout=open(OUT / f'startprof-{tag}.txt', 'w'))
        lines = qss.read_text().splitlines() if qss.exists() else []
        per = collections.Counter(); sizes = {}; tot = 0
        for l in lines:
            t, wid, size, h = l.split(); per[(wid, h)] += 1; sizes[h] = int(size); tot += int(size)
        rep = [f'cpu_s until idle: {cpu:.2f}', f'setStyleSheet calls: {len(lines)}  distinct (widget,sheet) pairs: {len(per)}  identical re-applications: {sum(v - 1 for v in per.values())}',
               f'total UTF-16 units passed: {tot}  distinct sheets: {len(sizes)}  largest sheets: {sorted(sizes.values(), reverse=True)[:6]}',
               f'calls by sheet size (top): {collections.Counter(int(l.split()[2]) for l in lines).most_common(8)}']
        (OUT / f'startprof-{tag}.qss.txt').write_text('\n'.join(rep) + '\n'); print('\n'.join(rep))


if __name__ == '__main__':
    main()
