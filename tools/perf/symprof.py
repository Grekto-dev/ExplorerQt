#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Symbolise + aggregate the raw SIGPROF samples written by w26shim.so (perf_event_open is unavailable: perf_event_paranoid=4).

  symprof.py <prof.txt> [--top 25] [--skip N] [--json out.json]

Samples are CPU-time samples (ITIMER_PROF, W26_HZ per second) of every thread.  Output: self (leaf) and inclusive (any frame) percentages by function,
by module, and by 'first app/libfm frame' (which of OUR functions the time is charged to).
"""
import sys, subprocess, bisect, re, json, argparse, collections, os, functools

APP_MODS = ('win11-explorer-qt', 'libfm-qt6')


@functools.lru_cache(maxsize=None)
def load_syms(path):
    syms = []
    for flags in (['-D'], []):
        try:
            out = subprocess.run(['nm', '-C', '--defined-only', '-n'] + flags + [path], capture_output=True, text=True, timeout=120).stdout
        except Exception: continue
        for l in out.splitlines():
            p = l.split(' ', 2)
            if len(p) == 3 and p[1] in 'tTwWiI':
                try: syms.append((int(p[0], 16), p[2]))
                except ValueError: pass
    syms.sort()
    return [a for a, _ in syms], [n for _, n in syms]


def parse(path):
    maps = []; samples = []
    for l in open(path):
        if l.startswith('M '):
            m = re.match(r'M ([0-9a-f]+)-([0-9a-f]+) (\S+) ([0-9a-f]+) \S+ \d+\s*(.*)', l)
            if m: maps.append((int(m.group(1), 16), int(m.group(2), 16), int(m.group(4), 16), m.group(5).strip()))
        elif l.startswith('S '):
            p = l.split(); samples.append((p[1], [int(x, 16) for x in p[2:]]))
    base = {}
    for s, e, off, f in maps:
        if f and f.startswith('/') and (f not in base or s < base[f]): base[f] = s
    return maps, samples, base


def resolver(maps, base):
    starts = sorted(maps)
    keys = [m[0] for m in starts]
    cache = {}
    def res(a):
        if a in cache: return cache[a]
        i = bisect.bisect_right(keys, a) - 1
        r = ('?', hex(a))
        if i >= 0 and a < starts[i][1] and starts[i][3].startswith('/'):
            f = starts[i][3]; addr, names = load_syms(f)
            v = a - base[f]
            j = bisect.bisect_right(addr, v) - 1
            r = (os.path.basename(f), names[j] if j >= 0 else hex(v))
        cache[a] = r
        return r
    return res


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('prof'); ap.add_argument('--top', type=int, default=25); ap.add_argument('--skip', type=int, default=2); ap.add_argument('--json')
    a = ap.parse_args()
    maps, samples, base = parse(a.prof)
    res = resolver(maps, base)
    selfc = collections.Counter(); incl = collections.Counter(); mods = collections.Counter(); owner = collections.Counter(); ownerincl = collections.Counter()
    n = 0
    for tid, fr in samples:
        fr = fr[a.skip:]
        if not fr: continue
        n += 1
        rs = [res(fr[0])] + [res(x - 1) for x in fr[1:]]
        selfc[rs[0]] += 1; mods[rs[0][0]] += 1
        for r in set(rs): incl[r] += 1
        for r in rs:
            if r[0].startswith(APP_MODS):
                owner[r] += 1; break
        for r in set(x for x in rs if x[0].startswith(APP_MODS)): ownerincl[r] += 1
    out = {'samples': n}
    def show(title, c, k=a.top):
        print(f'== {title} (samples={n})')
        for r, v in c.most_common(k):
            nm = r if isinstance(r, str) else f'{r[0]}: {r[1][:110]}'
            print(f'  {100 * v / n:5.1f}%  {nm}')
    show('self by module', mods, 12); show('self by function', selfc); show('inclusive by function (any frame)', incl); show('charged to first app/libfm frame (self+callees below it)', owner)
    show('inclusive app/libfm function', ownerincl)
    if a.json:
        json.dump({'samples': n, 'self': [[r[0], r[1], v] for r, v in selfc.most_common(60)], 'incl': [[r[0], r[1], v] for r, v in incl.most_common(60)],
                   'owner': [[r[0], r[1], v] for r, v in owner.most_common(60)], 'modules': mods.most_common(20)}, open(a.json, 'w'), indent=1)


if __name__ == '__main__':
    main()
