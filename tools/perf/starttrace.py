#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measurement (1b/7): what the app touches while it starts. strace -f -tt (openat, execve, connect, statx counts) + LD_DEBUG=statistics + .qm loaded.

  starttrace.py [--bin installed] [--icons fluent|windows] [--profile clean|user] [--folder small] [--seconds 6]

Writes .state/p8/w26-perf/starttrace-<bin>-<icons>-<lang>.{strace,ldstat,json}; prints the summary (files by category, failed opens, execs, connects,
libraries loaded, which .qm catalogues were opened, repeated opens of the same path).
"""
import sys, os, re, json, time, argparse, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pflib import *

CATS = [('qm', r'\.qm$'), ('so', r'\.so(\.|$)'), ('icon-svg', r'\.svg[z]?$'), ('icon-ico', r'\.ico$'), ('png/jpg', r'\.(png|jpe?g|xpm)$'), ('mime/xdg', r'/mime/|mimeinfo|mime\.cache|globs|magic|\.desktop$|mimeapps|icon-theme.cache|index\.theme'),
        ('settings/conf', r'\.(conf|ini|json)$'), ('fonts', r'fontconfig|\.ttf$|\.otf$|\.pfb|\.pcf'), ('locale', r'locale|gconv|\.mo$'), ('proc/sys', r'^/(proc|sys)/')]


def cat(p):
    for n, rx in CATS:
        if re.search(rx, p): return n
    return 'other'


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--bin', default='installed'); ap.add_argument('--icons', default='fluent'); ap.add_argument('--profile', default='clean')
    ap.add_argument('--folder', default='small'); ap.add_argument('--seconds', type=float, default=6); ap.add_argument('--lang', default='pt')
    a = ap.parse_args(); make_fixtures(); OUT.mkdir(parents=True, exist_ok=True)
    tag = f'{a.bin}-{a.icons}-{a.lang}'
    with Session('trace', profile=a.profile, icons=a.icons, lang=a.lang) as s:
        slog = OUT / f'starttrace-{tag}.strace'
        s.launch(FX / a.folder, a.bin, wrapper=['strace', '-f', '-tt', '-qq', '-s', '120', '-e', 'trace=openat,execve,connect,statx,newfstatat,access,readlink,socket', '-o', str(slog)],
                 extra_env={'LD_DEBUG': 'statistics', 'LD_DEBUG_OUTPUT': str(OUT / f'starttrace-{tag}.ldstat')})
        time.sleep(a.seconds)
        s.kill_app()
    lines = slog.read_text(errors='replace').splitlines()
    opens = collections.Counter(); fails = collections.Counter(); bycat = collections.Counter(); failcat = collections.Counter(); execs = []; conns = []; first_ts = last_ts = None
    sc = collections.Counter(); qms = set(); sos = []
    for l in lines:
        m = re.match(r'(\d+)\s+(\d\d):(\d\d):(\d\d\.\d+)\s+(\w+)\((.*)', l)
        if not m: continue
        pid, h, mi, sec, call, rest = m.groups(); ts = int(h) * 3600 + int(mi) * 60 + float(sec)
        first_ts = first_ts or ts; last_ts = ts; sc[call] += 1
        if call == 'openat':
            pm = re.search(r'"([^"]*)"', rest)
            if not pm: continue
            p = pm.group(1); opens[p] += 1; c = cat(p); bycat[c] += 1
            if 'ENOENT' in rest: fails[p] += 1; failcat[c] += 1
            elif p.endswith('.qm'): qms.add(os.path.basename(p))
            if re.search(r'\.so[.\d]*$', p) and 'ENOENT' not in rest: sos.append(p)
        elif call == 'execve':
            pm = re.search(r'"([^"]*)"', rest)
            if pm and 'ENOENT' not in rest: execs.append(pm.group(1))
        elif call == 'connect':
            pm = re.search(r'sun_path="?@?([^"}]*)', rest)
            if 'AF_UNIX' in rest or 'AF_INET' in rest: conns.append((pm.group(1) if pm else rest[:80], 'ENOENT' not in rest and 'ECONNREFUSED' not in rest))
    rep = {'tag': tag, 'strace_lines': len(lines), 'wall_s': (last_ts - first_ts) if first_ts else 0, 'syscall_counts': dict(sc), 'open_by_category': dict(bycat), 'failed_open_by_category': dict(failcat),
           'distinct_files_opened': len(opens), 'failed_opens_total': sum(fails.values()), 'qm_opened': sorted(qms), 'n_so_loaded': len(set(sos)), 'execs': execs,
           'connects': collections.Counter(c[0] for c in conns).most_common(20), 'top_repeated_opens': [(p, n) for p, n in opens.most_common(15) if n > 2],
           'top_failed_opens': fails.most_common(15)}
    txt = ''
    for f in OUT.glob(f'starttrace-{tag}.ldstat*'): txt += f.read_text(errors='replace')
    rep['ld_statistics'] = re.findall(r'(total startup time in dynamic loader: .*|time spent on relocation processing: .*|number of relocations: \d+|number of relocations from cache: \d+|number of relative relocations: \d+)', txt)[:8]
    json.dump(rep, open(OUT / f'starttrace-{tag}.json', 'w'), indent=1)
    print(json.dumps(rep, indent=1)[:7000])


if __name__ == '__main__':
    main()
