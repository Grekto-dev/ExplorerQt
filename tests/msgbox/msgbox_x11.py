#!/usr/bin/python3
"""A dressed QMessageBox as a window of a real X11 session, on a PRIVATE nested X server (never :0/:1).

Runs the probe (tests/msgbox/msgbox_probe.cpp: an owner window and a QMessageBox exec()'d over it) and records what the window manager
sees and what the user sees: the box is its own window, a dialog transient for the owner, NOT decorated by the window manager (no frame
extents added by it, the app draws the frame), the chrome matching the display (--expect compositor: 32-bit visual + _GTK_FRAME_EXTENTS,
--expect none: opaque 24-bit visual), draggable by its own title strip, Enter fires the default button, Esc the Cancel button, a click
on the app-drawn X the Cancel button; it also saves a screenshot. With --verify the facts are asserted (non-zero exit when one fails).
Arguments are those of tests/props_window_x11.py (the shared server + window-manager harness runs this file through X11_PROBE).

SPDX-License-Identifier: GPL-2.0-or-later
"""
import argparse
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import tempfile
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
    ap.add_argument('--no-input-phases', action='store_true')
    ap.add_argument('--scale', default='1')
    ap.add_argument('--matrix', action='store_true', help='capture the 4 icons x 4 button sets (light and dark app) instead of the behaviour checks')
    args, _ = ap.parse_known_args()
    target = os.environ.get('DISPLAY', '')
    guard_display(target)
    args.out.mkdir(parents=True, exist_ok=True)
    conn = display.Display(target)
    scr = conn.screen()
    facts, failures = {}, []

    def check(cond, what):
        facts[what] = bool(cond)
        if not cond:
            failures.append(what)

    def key(name, pause=.4):
        code = conn.keysym_to_keycode(XK.string_to_keysym(name))
        xtest.fake_input(conn, X.KeyPress, code); xtest.fake_input(conn, X.KeyRelease, code); conn.sync(); time.sleep(pause)

    def mouse(x, y, pause=.1):
        xtest.fake_input(conn, X.MotionNotify, x=x, y=y); conn.sync(); time.sleep(pause)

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

    def run_box(kind, *extra):
        env = dict(os.environ, NO_AT_BRIDGE='1', QT_QPA_PLATFORM='xcb', QT_SCALE_FACTOR=args.scale, EXPLORER_ICON_SET='fluent')
        env.pop('WAYLAND_DISPLAY', None)
        return subprocess.Popen([str(args.binary), '--kind=' + kind] + list(extra), stdout=subprocess.PIPE, text=True, env=env)

    def result(p, seconds=6):
        try:
            out, _ = p.communicate(timeout=seconds)
        except subprocess.TimeoutExpired:
            p.kill(); return None
        m = re.search(r'RESULT (-?\d+)', out or '')
        facts['probe-output'] = (out or '').strip()
        return int(m.group(1)) if m else None

    if args.matrix:
        margin = 24 if args.expect == 'compositor' else 0
        for dark in (False, True):
            for icon in ('info', 'warning', 'error', 'question'):
                for buttons in ('ok', 'okcancel', 'yesno', 'yesnocancel'):
                    p = run_box('question', '--icon=' + icon, '--buttons=' + buttons, *(['--dark'] if dark else []))
                    box = find('Título')
                    name = '%s-%s-%s' % ('dark' if dark else 'light', icon, buttons)
                    check(box is not None, 'matrix box %s appeared' % name)
                    if box is None:
                        p.kill(); continue
                    time.sleep(.7)
                    im = shot('matrix-' + name)
                    abs_ = box.translate_coords(scr.root, 0, 0); g = box.get_geometry()
                    x0, y0 = -abs_.x, -abs_.y
                    im.crop((x0 + margin, y0 + margin, x0 + g.width - margin, y0 + g.height - margin)).save(args.out / ('cell-' + name + '.png'))
                    p.kill()
                    out = (p.communicate()[0] or '').strip()
                    facts['probe-' + name] = out.replace('\n', ' | ')
                    # the first button (OK / Sim) is the default of every combination, every time (the focus used to land on another button now
                    # and then: QMessageBox::defaultButton() is not a declaration)
                    want = 'explorerMsgButton_1024' if buttons.startswith('ok') else 'explorerMsgButton_16384'
                    check(('FOCUS ' + want) in out, 'matrix %s: initial focus on the first button (%s)' % (name, out.split('FOCUS')[-1].strip()))
                    time.sleep(.2)
        facts['failures'] = failures
        (args.out / ('facts-%s.json' % args.label)).write_text(json.dumps(facts, indent=1, default=str))
        sys.exit(1 if (args.verify and failures) else 0)
    # ---- the window as the WM sees it ----
    p = run_box('question')
    box = find('Título')
    check(box is not None, 'the message box is a window of its own')
    if box is None:
        p.kill()
    else:
        wid = box.id
        props = xprop(wid, '_NET_WM_WINDOW_TYPE', 'WM_TRANSIENT_FOR', '_NET_WM_STATE', '_GTK_FRAME_EXTENTS', '_NET_FRAME_EXTENTS', '_MOTIF_WM_HINTS')
        facts['xprop'] = props
        check('_NET_WM_WINDOW_TYPE_DIALOG' in props or 'window id' in props, 'a dialog window (transient for the owner)')
        check('WM_TRANSIENT_FOR(WINDOW)' in props and 'window id' in props.split('WM_TRANSIENT_FOR')[1], 'transient for the owner window')
        visual = scr.root.get_geometry()  # noqa: F841
        depth = box.get_geometry().depth
        facts['xwininfo'] = subprocess.run(['xwininfo', '-id', hex(wid)], capture_output=True, text=True).stdout.strip()
        if args.expect == 'compositor':
            check(depth == 32, 'translucent: 32-bit visual under a compositor')
            check('_GTK_FRAME_EXTENTS(CARDINAL) = 24, 24, 24, 24' in props, 'the shadow margin is published (24 px)')
        elif args.expect == 'none':
            check(depth == 24, 'opaque 24-bit visual without a compositor')
            check('_GTK_FRAME_EXTENTS' not in props.replace('not found', '') or '= ' not in props.split('_GTK_FRAME_EXTENTS')[1].split('\n')[0], 'no shadow margin without a compositor')
        time.sleep(.6)
        im = shot('question')
        g = box.get_geometry()
        abs_ = box.translate_coords(scr.root, 0, 0)
        x0, y0 = -abs_.x, -abs_.y
        margin = 24 if args.expect == 'compositor' else 0
        # the strip is app drawn: its first pixel row inside the border is the title bar colour, not a WM title bar
        px = im.getpixel((x0 + margin + 80, y0 + margin + 8))
        check(abs(px[0] - 243) < 14 and abs(px[1] - 243) < 14, 'the 30 px strip under the border is the app-drawn title bar colour (%r)' % (px,))
        facts['geometry'] = [x0, y0, g.width, g.height]
        # the window manager adds no frame of its own: the client's top-left is where its frame starts
        ext = xprop(wid, '_NET_FRAME_EXTENTS')
        check('= 0, 0, 0, 0' in ext or 'not found' in ext or 'no such atom' in ext, 'no window-manager frame around it (%s)' % ext)
        if not args.no_input_phases:
            # drag by the strip
            sx, sy = x0 + margin + 80, y0 + margin + 12
            mouse(sx, sy); xtest.fake_input(conn, X.ButtonPress, 1); conn.sync(); time.sleep(.2)
            for i in range(1, 9):
                mouse(sx + i * 12, sy + i * 8, .05)
            xtest.fake_input(conn, X.ButtonRelease, 1); conn.sync(); time.sleep(.5)
            moved = box.translate_coords(scr.root, 0, 0)
            check(abs((-moved.x) - x0) >= 40, 'dragging the title strip moves the box (dx=%d)' % ((-moved.x) - x0))
            shot('question-moved')
            key('Return')
            r = result(p)
            check(r == 16384, 'Enter fires the declared default (Sim = 16384), got %r' % (r,))
    # ---- Esc / X ----
    if not args.no_input_phases:
        p = run_box('question'); box = find('Título')
        if box is not None:
            time.sleep(.5); key('Escape'); r = result(p)
            check(r == 4194304, 'Esc closes as Cancel (4194304), got %r' % (r,))
        else:
            p.kill(); check(False, 'second box did not appear')
        p = run_box('error'); box = find('Título')
        if box is not None:
            time.sleep(.5)
            abs_ = box.translate_coords(scr.root, 0, 0); g = box.get_geometry()
            margin = 24 if args.expect == 'compositor' else 0
            vis_right = -abs_.x + g.width - margin
            mouse(vis_right - 14, -abs_.y + margin + 15); xtest.fake_input(conn, X.ButtonPress, 1); xtest.fake_input(conn, X.ButtonRelease, 1); conn.sync()
            r = result(p)
            check(r == 1024, 'a click on the X closes the lone OK box as OK (1024), got %r' % (r,))
        else:
            p.kill(); check(False, 'error box did not appear')
        p = run_box('warning'); box = find('Título')
        if box is not None:
            time.sleep(.5); key('Escape'); time.sleep(.5)
            still = find('Título', 1.5) is not None
            check(still, 'Sim/Não without Cancelar: Esc does nothing (the box stays open)')
            # Alt+F4: the window manager's close request (a spontaneous QCloseEvent) is ignored as well (M-A: b-YesNo-AltF4)
            altc = conn.keysym_to_keycode(XK.string_to_keysym('Alt_L'))
            xtest.fake_input(conn, X.KeyPress, altc); conn.sync()
            key('F4', .2)
            xtest.fake_input(conn, X.KeyRelease, altc); conn.sync(); time.sleep(.8)
            check(find('Título', 1.5) is not None, 'Sim/Não without Cancelar: Alt+F4 does nothing either')
            key('Return'); r = result(p)
            check(r == 16384, 'Sim/Não: Enter fires Sim (16384, the first button, as the measured Windows box), got %r' % (r,))
        else:
            p.kill(); check(False, 'warning box did not appear')
    facts['failures'] = failures
    (args.out / ('facts-%s.json' % args.label)).write_text(json.dumps(facts, indent=1, default=str))
    print(json.dumps(facts, indent=1, default=str))
    sys.exit(1 if (args.verify and failures) else 0)


if __name__ == '__main__':
    main()
