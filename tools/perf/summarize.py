#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""summarize.py startup|mem|idle|workload : median/p90 tables from .state/p8/w26-perf/*.csv (markdown)"""
import csv, sys, collections, statistics, glob, os
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../.state/p8/w26-perf')
def p90(v): s = sorted(v); return s[min(len(s) - 1, round(.9 * (len(s) - 1)))]
def startup():
    g = collections.OrderedDict()
    for r in csv.DictReader(open(f'{D}/startup.csv')): g.setdefault((r['profile'], r['icons'], r['mode'], r['bin']), []).append(r)
    print('| profile | icons | mode | bin | n | t_map med/p90 (s) | t_list med/p90 | t_cpuidle med/p90 | cpu_s med | rss MB | load |\n|---|---|---|---|---|---|---|---|---|---|---|')
    for (pr, ic, mo, b), l in sorted(g.items()):
        f = lambda k: [float(x[k]) for x in l if x[k]]
        print(f"| {pr} | {ic} | {mo} | {b} | {len(l)} | {statistics.median(f('t_map')):.2f} / {p90(f('t_map')):.2f} | {statistics.median(f('t_list')):.2f} / {p90(f('t_list')):.2f} | {statistics.median(f('t_cpuidle')):.2f} / {p90(f('t_cpuidle')):.2f} | {statistics.median(f('cpu_s')):.2f} | {statistics.median([int(x['rss_kb']) for x in l])/1024:.0f} | {l[0]['load_before']}-{l[-1]['load_after']} |")
def generic(prefix):
    for fn in sorted(glob.glob(f'{D}/{prefix}-*.csv')):
        print('\n###', os.path.basename(fn)); rows = list(csv.reader(open(fn)))
        print('| ' + ' | '.join(rows[0]) + ' |\n|' + '---|' * len(rows[0]))
        for r in rows[1:]: print('| ' + ' | '.join(r) + ' |')
if __name__ == '__main__':
    startup() if sys.argv[1] == 'startup' else generic(sys.argv[1])
