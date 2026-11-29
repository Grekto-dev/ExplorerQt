#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measurement (6): guided session of the ASan+UBSan(+LSan) build in a private Xephyr.

  asan_session.py [--bin asan] [--out .state/p8/w26-perf/asan-session]

Drives: open, navigate x10, back/up, every view mode, sort, Preferences (Ctrl+,), Opcoes de Pasta, Sobre (menu Ajuda), tabs (open 4 / close 4), select all,
Shift+Delete + cancel (on a sacrificial copy in the private HOME), a drag onto a folder, context menu, Properties, Este Computador / Lixeira / Rede / Inicio, quit.
Sanitizer reports go to <out>/san.<pid>, <out>/ubsan.<pid>, <out>/lsan.<pid>; screenshots of the dialogs to <out>/*.png (to prove each step ran).
"""
import sys, os, time, argparse, shutil
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pflib import *


def main():
    ap = argparse.ArgumentParser(); ap.add_argument('--bin', default='asan'); ap.add_argument('--out', default=str(OUT / 'asan-session'))
    a = ap.parse_args(); make_fixtures(); outd = Path(a.out); outd.mkdir(parents=True, exist_ok=True)
    san = {'ASAN_OPTIONS': f'detect_leaks=1:log_path={outd}/san:abort_on_error=0:fast_unwind_on_malloc=0:intercept_strchr=0:intercept_strndup=0:intercept_strlen=0:intercept_strstr=0',
           'UBSAN_OPTIONS': f'print_stacktrace=1:log_path={outd}/ubsan', 'LSAN_OPTIONS': f'log_path={outd}/lsan'}
    steps = []
    with Session('asan') as s:
        proj = s.root / 'h' / 'Projeto'; shutil.copytree(FX / 'small', proj)
        s.launch(proj, a.bin, extra_env=san)
        pid = s.wait_pid(30)
        for _ in range(300):
            top, w = s.find_app_window()
            if top: break
            time.sleep(0.1)
        if not top: print('NO WINDOW'); (outd / 'app.log').write_text(open(s.root / 'app.log', errors='replace').read()); return
        s.cur_pid = pid; settle(s, w, 2.0, 120); s.wmove(500, 300)
        import PIL.Image as I

        def shot(name):
            d = s.x(); g = d.screen().root.get_geometry()
            I.frombytes('RGB', (g.width, g.height), d.screen().root.get_image(0, 0, g.width, g.height, 2, 0xffffffff).data, 'raw', 'BGRX').save(outd / f'{name}.png')

        def step(name, fn, quiet=1.0, limit=120, snap=False):
            t0 = time.monotonic(); fn(); dt, n, to = settle(s, w, quiet, limit); steps.append((name, round(time.monotonic() - t0, 1), int(to)))
            if snap: shot(name.replace(' ', '_'))
            print(steps[-1], flush=True)
        step('navigate x10', lambda: [(goto(s, FX / 'nav50' / f'dir-{i:02d}'), time.sleep(0.3)) for i in range(10)])
        step('back x3 + up', lambda: [s.key('Left', ('Alt_L',)) or time.sleep(0.4) for _ in range(3)] + [s.key('Up', ('Alt_L',))])
        goto(s, proj); settle(s, w, 1.0, 60)
        for nm, k in (('icons', '1'), ('thumbs', '2'), ('compact', '3'), ('details', '4')):
            step(f'view {nm}', lambda k=k: s.key(k, ('Control_L', 'Shift_L')), snap=True)
        step('sort by type', lambda: s.wclick(650, 172))
        step('Preferences (Ctrl+,)', lambda: s.key('comma', ('Control_L',)), 2.0, snap=True); step('close Preferences (Alt+F4)', lambda: s.key('F4', ('Alt_L',)), 1.0)
        step('Opcoes de Pasta (menu ... > ultima entrada)', lambda: (s.wclick(1000, 400), time.sleep(0.4), s.wclick(657, 112), time.sleep(0.8), s.key('Up'), s.key('Return')), 2.0, snap=True); step('close Opcoes (Escape)', lambda: s.key('Escape'), 1.0)
        step('menu Ajuda > Sobre', lambda: (s.wclick(20, 24), time.sleep(0.6), s.key('h'), time.sleep(0.5), s.key('Return')), 2.0, snap=True)
        step('close Sobre (Escape)', lambda: s.key('Escape'), 1.0)
        step('tabs open x4', lambda: [s.key('t', ('Control_L',)) or time.sleep(0.5) for _ in range(4)], 1.5, snap=True)
        step('tabs close x4', lambda: [s.key('w', ('Control_L',)) or time.sleep(0.5) for _ in range(4)], 1.5)
        s.wclick(500, 300)
        step('select all', lambda: s.key('a', ('Control_L',)))
        step('Shift+Delete (confirm box)', lambda: s.key('Delete', ('Shift_L',)), 2.0, snap=True)
        step('cancel with Escape', lambda: s.key('Escape'), 1.0)
        step('cancel check: files still there', lambda: s.key('Escape'), 0.5)
        steps.append(('files left in sacrificial copy', len(list(proj.iterdir())), 0)); print(steps[-1])
        step('drag file onto folder Alfa', lambda: (s.wclick(260, 399), s.x().sync(), s.wmove(260, 399), time.sleep(0.2), _drag(s, (260, 399), (240, 203))), 1.5, snap=True)
        step('context menu', lambda: s.wclick(400, 260, 3), 1.5, snap=True); step('close ctx', lambda: s.key('Escape'), 0.5)
        step('Properties Alt+Enter', lambda: (s.wclick(400, 260), s.key('Return', ('Alt_L',))), 2.0, snap=True); step('close properties', lambda: s.key('Escape'), 1.0)
        step('Este Computador', lambda: goto(s, 'computer:///'), 2.0); step('Lixeira', lambda: goto(s, 'trash:///'), 2.0); step('Rede', lambda: goto(s, 'network:///'), 2.0, 60)
        step('Inicio', lambda: s.key('Home', ('Alt_L',)), 2.0)
        goto(s, FX / 'img2000'); step('img2000 thumbnails', lambda: s.key('2', ('Control_L', 'Shift_L')), 2.0, 240)
        step('quit (Alt+F4 on main window)', lambda: (s.wclick(500, 300), s.key('F4', ('Alt_L',))), 1.0, 30)
        for _ in range(100):
            if s.app.poll() is not None: break
            time.sleep(0.3)
        steps.append(('app exit code', s.app.poll() if s.app.poll() is not None else 'STILL RUNNING', 0)); print(steps[-1])
        if s.app.poll() is None: s.kill_app()
        time.sleep(3)
        (outd / 'app.log').write_text(open(s.root / 'app.log', errors='replace').read())
    import json; json.dump(steps, open(outd / 'steps.json', 'w'), indent=1)


def _drag(s, a, b):
    from Xlib import X
    from Xlib.ext import xtest
    d = s.x(); ox, oy = s.origin()
    s.move(ox + a[0], oy + a[1]); time.sleep(0.2)
    xtest.fake_input(d, X.ButtonPress, 1); d.sync()
    n = 12
    for i in range(1, n + 1):
        s.move(ox + a[0] + (b[0] - a[0]) * i // n, oy + a[1] + (b[1] - a[1]) * i // n); time.sleep(0.05)
    time.sleep(0.5)
    xtest.fake_input(d, X.ButtonRelease, 1); d.sync()


if __name__ == '__main__':
    main()
