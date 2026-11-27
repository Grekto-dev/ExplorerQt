#!/usr/bin/python3
"""The framed dialogs of batch L8 as windows of a real X11 session, on a PRIVATE nested X server (never :0/:1).

Runs tests/dialogs/dialogs_probe.cpp (an owner window and one dialog exec()'d over it) under the shared harness of tests/run_props_window_x11.sh
(X11_PROBE): the dialog is a window of its own, a Qt::Dialog transient for the owner, NOT decorated by the window manager, 32-bit visual and
_GTK_FRAME_EXTENTS under a compositor (--expect compositor) or an opaque 24-bit one without (--expect none); the framed (titled) dialog is dragged by
its strip and closes by Esc / the X / Alt+F4; the chooser (no strip) closes by Esc, is dragged from its body and dismisses itself when another window
takes the focus. With --verify the facts are asserted. Screenshots go to --out.

SPDX-License-Identifier: GPL-2.0-or-later
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image
from Xlib import X, XK, display
from Xlib.ext import xtest


def guard_display(target):
    number = target.split('.')[0].lstrip(':')
    if not number.isdigit() or target.split('.')[0] in (':0', ':1'):
        sys.exit('refusing display %r' % target)
    out = subprocess.run(['ss', '-xlp'], capture_output=True, text=True).stdout
    for pid in set(re.findall(r'X%s\b.*?pid=(\d+)' % number, out)):
        cmd = Path('/proc/%s/cmdline' % pid).read_bytes().replace(b'\0', b' ').decode()
        if 'Xephyr' in cmd and (':%s' % number) in cmd:
            return pid
    sys.exit('display %s is not owned by a Xephyr started for this test' % target)


def xprop(win_id, *names):
    return subprocess.run(['xprop', '-id', hex(win_id)] + list(names), capture_output=True, text=True).stdout.strip()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--binary', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--label', default='run')
    ap.add_argument('--verify', action='store_true')
    ap.add_argument('--expect', choices=('compositor', 'none', 'any'), default='any')
    args, _ = ap.parse_known_args()
    target = os.environ.get('DISPLAY', '')
    guard_display(target)
    args.out.mkdir(parents=True, exist_ok=True)
    conn = display.Display(target)
    scr = conn.screen()
    facts, failures = {}, []
    margin = 24 if args.expect == 'compositor' else 0

    def check(cond, what):
        facts[what] = bool(cond)
        if not cond:
            failures.append(what)

    def key(name, pause=.4):
        code = conn.keysym_to_keycode(XK.string_to_keysym(name))
        xtest.fake_input(conn, X.KeyPress, code); xtest.fake_input(conn, X.KeyRelease, code); conn.sync(); time.sleep(pause)

    def mouse(x, y, pause=.1):
        xtest.fake_input(conn, X.MotionNotify, x=x, y=y); conn.sync(); time.sleep(pause)

    def click(x, y):
        mouse(x, y); xtest.fake_input(conn, X.ButtonPress, 1); xtest.fake_input(conn, X.ButtonRelease, 1); conn.sync(); time.sleep(.4)

    def shot(name):
        img = scr.root.get_image(0, 0, scr.width_in_pixels, scr.height_in_pixels, X.ZPixmap, 0xffffffff)
        im = Image.frombytes('RGB', (scr.width_in_pixels, scr.height_in_pixels), img.data, 'raw', 'BGRX')
        im.save(args.out / (name + '.png'))
        return im

    def windows():
        out = []
        def walk(w):
            for c in w.query_tree().children:
                try:
                    name = c.get_wm_name()
                    if name:
                        out.append((c, name))
                except Exception:
                    pass
                walk(c)
        walk(scr.root)
        return out

    def find(title, seconds=12):
        end = time.time() + seconds
        while time.time() < end:
            for w, n in windows():
                if n == title:
                    g = w.get_geometry()
                    if g.width > 20:
                        return w
            time.sleep(.2)
        return None

    def run(kind, *extra):
        env = dict(os.environ, NO_AT_BRIDGE='1', QT_QPA_PLATFORM='xcb', EXPLORER_ICON_SET='fluent')
        env.pop('WAYLAND_DISPLAY', None)
        return subprocess.Popen([str(args.binary), '--kind=' + kind] + list(extra), stdout=subprocess.PIPE, text=True, env=env)

    def result(p, seconds=6):
        try:
            out, _ = p.communicate(timeout=seconds)
        except subprocess.TimeoutExpired:
            p.kill(); return None
        m = re.search(r'RESULT (-?\d+)', out or '')
        return int(m.group(1)) if m else None

    def origin(win):
        a = win.translate_coords(scr.root, 0, 0)
        return -a.x, -a.y

    def window_facts(win, tag):
        props = xprop(win.id, '_NET_WM_WINDOW_TYPE', 'WM_TRANSIENT_FOR', '_GTK_FRAME_EXTENTS', '_NET_FRAME_EXTENTS')
        facts[tag + ' xprop'] = props
        depth = win.get_geometry().depth
        check('WM_TRANSIENT_FOR(WINDOW)' in props and 'window id' in props.split('WM_TRANSIENT_FOR')[1], tag + ': transient for the owner window')
        ext = xprop(win.id, '_NET_FRAME_EXTENTS')
        check('= 0, 0, 0, 0' in ext or 'not found' in ext or 'no such atom' in ext, tag + ': no window-manager frame around it (%s)' % ext)
        if args.expect == 'compositor':
            check(depth == 32, tag + ': translucent: 32-bit visual under a compositor')
            check('_GTK_FRAME_EXTENTS(CARDINAL) = 24, 24, 24, 24' in props, tag + ': the 24 px shadow margin is published')
        elif args.expect == 'none':
            check(depth == 24, tag + ': opaque 24-bit visual without a compositor')

    def drag(sx, sy):
        mouse(sx, sy); xtest.fake_input(conn, X.ButtonPress, 1); conn.sync(); time.sleep(.2)
        for i in range(1, 9):
            mouse(sx + i * 12, sy + i * 8, .05)
        xtest.fake_input(conn, X.ButtonRelease, 1); conn.sync(); time.sleep(.5)

    # ---------------- the framed (titled) dialog: "Permissões para teste.zzz" ----------------
    title = 'Permissões para teste.zzz'
    p = run('framed'); w = find(title)
    check(w is not None, 'framed: the dialog is a window of its own')
    if w is None:
        p.kill()
    else:
        window_facts(w, 'framed')
        time.sleep(.6)
        x0, y0 = origin(w)
        im = shot('framed')
        px = im.getpixel((x0 + margin + 200, y0 + margin + 8))
        check(abs(px[0] - 243) < 14 and abs(px[1] - 243) < 14, 'framed: the 30 px strip is the app-drawn title bar colour (%r)' % (px,))
        drag(x0 + margin + 120, y0 + margin + 12)
        nx, ny = origin(w)
        check(abs(nx - x0) >= 40, 'framed: dragging the title strip moves the dialog (dx=%d)' % (nx - x0))
        shot('framed-moved')
        key('Escape'); r = result(p)
        check(r == 0, 'framed: Esc closes it rejected, got %r' % (r,))
    p = run('framed'); w = find(title)
    if w is not None:
        time.sleep(.5); x0, y0 = origin(w); g = w.get_geometry()
        click(x0 + g.width - margin - 16, y0 + margin + 15)
        r = result(p)
        check(r == 0, 'framed: a click on the X closes it rejected, got %r' % (r,))
    else:
        p.kill(); check(False, 'framed: second dialog did not appear')
    p = run('framed'); w = find(title)
    if w is not None:
        time.sleep(.5)
        altc = conn.keysym_to_keycode(XK.string_to_keysym('Alt_L'))
        xtest.fake_input(conn, X.KeyPress, altc); conn.sync(); key('F4', .2); xtest.fake_input(conn, X.KeyRelease, altc); conn.sync(); time.sleep(.6)
        r = result(p)
        check(r == 0, 'framed: Alt+F4 (the close request) closes it rejected, got %r' % (r,))
    else:
        p.kill(); check(False, 'framed: third dialog did not appear')

    # ---------------- the chooser (no strip) ----------------
    ctitle = 'Selecione um aplicativo para abrir este .zzz arquivo'
    for dark in (False, True):
        extra = ['--dark'] if dark else []
        tag = 'chooser-' + ('dark' if dark else 'light')
        p = run('chooser', *extra); w = find(ctitle)
        check(w is not None, tag + ': the chooser is a window of its own')
        if w is None:
            p.kill(); continue
        window_facts(w, tag)
        time.sleep(.8)
        x0, y0 = origin(w)
        g = w.get_geometry()
        shot(tag)
        im = Image.open(args.out / (tag + '.png')).convert('RGB')
        im.crop((x0, y0, x0 + g.width, y0 + g.height)).save(args.out / (tag + '-crop.png'))
        check(g.width - 2 * margin == 448, tag + ': visible width 448 (measured), got %d' % (g.width - 2 * margin))
        drag(x0 + margin + 300, y0 + margin + 40)   # on the heading: a body that is not a control
        nx, ny = origin(w)
        check(abs(nx - x0) >= 40, tag + ': dragging the body moves the chooser (dx=%d)' % (nx - x0))
        key('Escape'); r = result(p)
        check(r == 0, tag + ': Esc closes it without choosing, got %r' % (r,))
    # losing the focus: a click on ANOTHER application's window dismisses it (Windows: any background operation does). The owner cannot be used:
    # the chooser is modal and Qt does not hand the focus to a window it blocks.
    other = run('other'); ow = find('Outro')
    check(ow is not None, 'chooser: the second application window appeared')
    p = run('chooser'); w = find(ctitle)
    if w is not None and ow is not None:
        time.sleep(.8)
        ox, oy = origin(ow)
        click(ox + 100, oy + 100)
        time.sleep(.5)
        r = result(p, 3)
        facts['chooser focus-loss result'] = r
        check(r == 0, 'chooser: it closes itself when it loses the focus, got %r' % (r,))
        if r is None:
            p.kill()
    else:
        p.kill(); check(False, 'chooser: focus-loss run did not appear')
    other.kill()
    facts['failures'] = failures
    (args.out / ('facts-%s.json' % args.label)).write_text(json.dumps(facts, indent=1, default=str))
    print(json.dumps(facts, indent=1, default=str))
    sys.exit(1 if (args.verify and failures) else 0)


if __name__ == '__main__':
    main()
