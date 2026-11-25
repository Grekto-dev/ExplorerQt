#!/usr/bin/python3
"""Properties as an independent top-level window, observed on a PRIVATE nested X server (never :0/:1).

Starts the real binary with a private HOME, selects one file, opens Propriedades with Alt+Enter and records what the
window manager sees: client-list membership, transient-for, window type, state, icon, frame extents, geometry vs the
main window, plus a screenshot and the results of: dragging by the app-drawn title bar outside the main window,
a second Properties window while the first is open (non-modal), focus return, Esc and Alt+F4.

With --verify (what the optional CTest entries use) the recorded facts are ASSERTED and the exit status says whether they hold:
no WM_TRANSIENT_FOR, _NET_WM_WINDOW_TYPE_NORMAL, no SKIP_TASKBAR, listed by the window manager on its own, the chrome matching the
display (--expect compositor: 32-bit visual + _GTK_FRAME_EXTENTS, --expect none: opaque 24-bit visual, no extents), dragged by its own
title bar out of the application window, non-modal (two at once), Esc / Alt+F4 close only the focused one, the application survives.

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
    """Refuse anything that is not a Xephyr we can see in the process table."""
    number = target.split('.')[0].lstrip(':')
    if not number.isdigit() or target.split('.')[0] in (':0', ':1'):
        sys.exit('refusing display %r' % target)
    out = subprocess.run(['ss', '-xlp'], capture_output=True, text=True).stdout
    owners = set(re.findall(r'X%s\b.*?pid=(\d+)' % number, out))
    for pid in owners:
        cmd = Path('/proc/%s/cmdline' % pid).read_bytes().replace(b'\0', b' ').decode()
        if 'Xephyr' in cmd and (':%s' % number) in cmd:
            return pid
    sys.exit('display %s is not owned by a Xephyr started for this test' % target)


def xprop(win_id, *names):
    out = subprocess.run(['xprop', '-id', hex(win_id)] + list(names), capture_output=True, text=True,
                         env=dict(os.environ)).stdout
    return out.strip()


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--binary', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--label', default='run')
    ap.add_argument('--no-input-phases', action='store_true', help='only open + describe + screenshot')
    ap.add_argument('--verify', action='store_true', help='assert the recorded facts; non-zero exit when one fails')
    ap.add_argument('--expect', choices=('compositor', 'none', 'any'), default='any',
                    help='what the display offers: with a compositor the window is ARGB with _GTK_FRAME_EXTENTS, without it opaque')
    args = ap.parse_args()
    target = os.environ.get('DISPLAY', '')
    guard_display(target)
    args.out.mkdir(parents=True, exist_ok=True)
    scratch = Path(os.environ.get('TMPDIR', '/tmp'))
    root = Path(tempfile.mkdtemp(prefix='propsx11-', dir=scratch))
    for n in ('source', 'config', 'data', 'cache', 'home'):
        (root / n).mkdir()
    (root / 'source' / 'relatorio-final.txt').write_text('conteudo\n' * 500)
    env = dict(os.environ, QT_QPA_PLATFORM='xcb', QT_QPA_PLATFORMTHEME='', HOME=str(root / 'home'),
               XDG_CONFIG_HOME=str(root / 'config'), XDG_CACHE_HOME=str(root / 'cache'), XDG_DATA_HOME=str(root / 'data'),
               NO_AT_BRIDGE='1')
    env.pop('LC_ALL', None)
    env.pop('QT_STYLE_OVERRIDE', None)
    log = (root / 'app.log').open('w')
    proc = subprocess.Popen(['dbus-run-session', '--', str(args.binary.resolve()), '--profile', 'p8', str(root / 'source')],
                            env=env, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
    conn = display.Display(target)
    scr = conn.screen()
    result = {'label': args.label, 'display': target, 'checks': {}}

    def wait(pred, what, seconds=12):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            v = pred()
            if v:
                return v
            time.sleep(.1)
        raise SystemExit('timeout: %s (artifacts %s)' % (what, root))

    def client_list():
        prop = scr.root.get_full_property(conn.intern_atom('_NET_CLIENT_LIST'), X.AnyPropertyType)
        wins = []
        for wid in (prop.value if prop else []):
            w = conn.create_resource_object('window', wid)
            try:
                name = w.get_full_property(conn.intern_atom('_NET_WM_NAME'), X.AnyPropertyType)
                wins.append((wid, name.value.decode() if name else (w.get_wm_name() or '')))
            except Exception:
                pass
        return wins

    def key(name, mods=(), pause=.3):
        codes = [conn.keysym_to_keycode(XK.string_to_keysym(m)) for m in mods]
        code = conn.keysym_to_keycode(XK.string_to_keysym(name))
        for m in codes: xtest.fake_input(conn, X.KeyPress, m)
        xtest.fake_input(conn, X.KeyPress, code); xtest.fake_input(conn, X.KeyRelease, code)
        for m in reversed(codes): xtest.fake_input(conn, X.KeyRelease, m)
        conn.sync(); time.sleep(pause)

    def mouse(x, y):
        xtest.fake_input(conn, X.MotionNotify, x=x, y=y); conn.sync(); time.sleep(.08)

    def click(x, y):
        mouse(x, y); xtest.fake_input(conn, X.ButtonPress, 1); xtest.fake_input(conn, X.ButtonRelease, 1); conn.sync(); time.sleep(.2)

    def drag(x, y, dx, dy):
        mouse(x, y); xtest.fake_input(conn, X.ButtonPress, 1); conn.sync(); time.sleep(.2)
        for i in range(1, 16):
            mouse(x + dx * i // 15, y + dy * i // 15); time.sleep(.03)
        xtest.fake_input(conn, X.ButtonRelease, 1); conn.sync(); time.sleep(.4)

    def shot(name):
        img = scr.root.get_image(0, 0, scr.width_in_pixels, scr.height_in_pixels, X.ZPixmap, 0xffffffff)
        im = Image.frombytes('RGB', (scr.width_in_pixels, scr.height_in_pixels), img.data, 'raw', 'BGRX')
        p = args.out / ('%s-%s.png' % (args.label, name)); im.save(p); return p

    def geometry(wid):
        w = conn.create_resource_object('window', wid)
        g = w.get_geometry()
        c = w.translate_coords(scr.root, 0, 0)   # client origin in root coordinates
        return {'x': -c.x, 'y': -c.y, 'w': g.width, 'h': g.height}

    def activate(wid):
        """What a task bar / Alt+Tab does: ask the WM (EWMH _NET_ACTIVE_WINDOW, source = pager) to focus the window."""
        from Xlib import protocol
        ev = protocol.event.ClientMessage(window=conn.create_resource_object('window', wid), client_type=conn.intern_atom('_NET_ACTIVE_WINDOW'),
                                          data=(32, [2, X.CurrentTime, 0, 0, 0]))
        scr.root.send_event(ev, event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
        conn.sync(); time.sleep(.5)

    def active_window():
        p = scr.root.get_full_property(conn.intern_atom('_NET_ACTIVE_WINDOW'), X.AnyPropertyType)
        return p.value[0] if p and len(p.value) else 0

    try:
        main_id = wait(lambda: next((w for w, n in client_list() if n.startswith('source')), None), 'main window')
        mg = geometry(main_id)
        result['main_geometry'] = mg
        click(mg['x'] + 400, mg['y'] + 450)   # empty area of the view: focus only
        time.sleep(.4)
        key('a', ('Control_L',), .6)           # one file: selects it
        key('Return', ('Alt_L',), 1.2)
        before = {w for w, _ in client_list()}
        prop_id = wait(lambda: next((w for w, n in client_list() if n.startswith('Propriedades de')), None), 'Propriedades window')
        time.sleep(.6)
        info = {'name': next(n for w, n in client_list() if w == prop_id)}
        for atom in ('WM_TRANSIENT_FOR', '_NET_WM_WINDOW_TYPE', '_NET_WM_STATE', 'WM_CLASS', '_MOTIF_WM_HINTS', '_GTK_FRAME_EXTENTS',
                     '_NET_FRAME_EXTENTS', 'WM_HINTS'):
            info[atom] = xprop(prop_id, atom).split('=', 1)[-1].strip() if '=' in xprop(prop_id, atom) else xprop(prop_id, atom)
        icon = xprop(prop_id, '_NET_WM_ICON')
        info['_NET_WM_ICON_present'] = '=' in icon and 'not found' not in icon
        wm = conn.create_resource_object('window', prop_id)
        vis = wm.get_attributes()
        info['depth'] = wm.get_geometry().depth
        info['visual_id'] = vis.visual
        info['geometry'] = geometry(prop_id)
        ext = xprop(prop_id, '_GTK_FRAME_EXTENTS')
        margin = int(ext.split('=')[1].split(',')[0]) if '=' in ext else 0   # shadow margin around the visible window
        info['frame_margin'] = margin
        result['properties_window'] = info
        result['wm_lists_separately'] = prop_id in before
        result['transient_for_main'] = 'window id' in info['WM_TRANSIENT_FOR'] and 'not found' not in info['WM_TRANSIENT_FOR']
        result['skip_taskbar'] = 'SKIP_TASKBAR' in info['_NET_WM_STATE']
        shot('open')
        # crop around the properties window for a close look
        g = info['geometry']
        full = Image.open(args.out / ('%s-open.png' % args.label))
        pad = 24
        full.crop((max(0, g['x'] - pad), max(0, g['y'] - pad), g['x'] + g['w'] + pad, g['y'] + g['h'] + pad)).save(args.out / ('%s-crop.png' % args.label))
        if not args.no_input_phases:
            # --- drag by the app-drawn title bar, far outside the main window area
            tx, ty = g['x'] + margin + 120, g['y'] + margin + 12
            drag(tx, ty, -(g['x'] + margin + 100) + 5, 10)   # toward the screen's left edge
            g2 = geometry(prop_id)
            result['moved_by_title_drag'] = (g2['x'], g2['y']) != (g['x'], g['y'])
            result['geometry_after_drag'] = g2
            outside = g2['x'] + g2['w'] <= mg['x'] or g2['x'] >= mg['x'] + mg['w'] or g2['y'] + g2['h'] <= mg['y']
            result['outside_main_after_drag'] = bool(outside or g2['x'] < mg['x'])
            shot('after-drag')
            # --- main window keeps working and focus is not stolen back: click main, properties must stay open
            click(mg['x'] + 700, mg['y'] + 500)
            time.sleep(.4)
            result['stays_open_when_main_focused'] = prop_id in {w for w, _ in client_list()}
            result['main_active_after_click'] = active_window() == main_id or active_window() != prop_id
            # --- second Properties window while the first one is open (non-modal, several windows)
            key('a', ('Control_L',), .6)
            key('Return', ('Alt_L',), 1.2)
            time.sleep(.6)
            props = [w for w, n in client_list() if n.startswith('Propriedades de')]
            result['windows_open_after_second_alt_enter'] = len(props)
            shot('two-windows')
            # --- Esc closes the focused (newest) Properties window
            key('Escape', (), 1.0)
            props_after_esc = [w for w, n in client_list() if n.startswith('Propriedades de')]
            result['windows_after_escape'] = len(props_after_esc)
            # --- Alt+F4 on the remaining one, goes through the window manager: focus it by clicking its title bar first
            if props_after_esc:
                gg = geometry(props_after_esc[0])
                click(gg['x'] + margin + 200, gg['y'] + margin + 12)
                time.sleep(.5)
                result['active_is_remaining_props_before_alt_f4'] = active_window() == props_after_esc[0]
                if not result['active_is_remaining_props_before_alt_f4']:
                    # Known test-bed quirk (docs/fidelity/properties-reference.md): metacity without a compositor does not hand focus over when
                    # the click is on the app-drawn title bar (it starts the move). A task bar would activate the window: do that, and record it.
                    activate(props_after_esc[0])
                    result['needed_ewmh_activation_for_alt_f4'] = True
                    result['active_after_ewmh_activation'] = active_window() == props_after_esc[0]
                key('F4', ('Alt_L',), 1.0)
            result['windows_after_alt_f4'] = len([w for w, n in client_list() if n.startswith('Propriedades de')])
            result['main_still_open'] = main_id in {w for w, _ in client_list()}
        result['ok'] = True
    except SystemExit as exc:
        result['ok'] = False
        result['error'] = str(exc)
    finally:
        (args.out / ('%s-result.json' % args.label)).write_text(json.dumps(result, indent=2, ensure_ascii=False))
        # the app runs under its own private D-Bus session: end the whole process group (bus daemon + the services it activated),
        # otherwise every run leaks a bus and its gvfs/goa daemons (each holds inotify instances; the per-user limit is 128)
        try:
            os.killpg(proc.pid, signal.SIGTERM)
            proc.wait(8)
        except (ProcessLookupError, subprocess.TimeoutExpired):
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        shutil.copy(root / 'app.log', args.out / ('%s-app.log' % args.label))
    print(json.dumps(result, indent=2, ensure_ascii=False))
    if args.verify:
        failures = verify(result, args)
        (args.out / ('%s-verdict.txt' % args.label)).write_text('\n'.join(failures) + ('\n' if failures else 'OK\n'))
        if failures:
            print('FAILED:\n  ' + '\n  '.join(failures), file=sys.stderr)
            sys.exit(1)
        print('verify: all window-manager facts hold (%s)' % args.label)


def verify(result, args):
    """The facts of docs/fidelity/properties-reference.md (\"Janela avulsa\"), as assertions."""
    bad = []

    def need(cond, what):
        if not cond:
            bad.append(what)

    need(result.get('ok'), 'the run did not complete: %s' % result.get('error'))
    info = result.get('properties_window')
    if not info:
        return bad
    need('not found' in info['WM_TRANSIENT_FOR'] or 'window id' not in info['WM_TRANSIENT_FOR'],
         'WM_TRANSIENT_FOR must be absent (it was %r)' % info['WM_TRANSIENT_FOR'])
    need(result.get('transient_for_main') is False, 'the window is transient for the application window')
    need('_NET_WM_WINDOW_TYPE_NORMAL' in info['_NET_WM_WINDOW_TYPE'] and 'DIALOG' not in info['_NET_WM_WINDOW_TYPE'],
         '_NET_WM_WINDOW_TYPE must be NORMAL (it was %r)' % info['_NET_WM_WINDOW_TYPE'])
    need(result.get('skip_taskbar') is False, '_NET_WM_STATE_SKIP_TASKBAR is set')
    need(result.get('wm_lists_separately') is True, 'the window manager does not list it on its own')
    need(info.get('_NET_WM_ICON_present') is True, 'no _NET_WM_ICON')
    need(info['name'].startswith('Propriedades de'), 'window title %r' % info['name'])
    ext = 'not found' not in info['_GTK_FRAME_EXTENTS'] and '=' in info['_GTK_FRAME_EXTENTS'] or info.get('frame_margin', 0) > 0
    if args.expect == 'compositor':
        need(info['depth'] == 32, 'with a compositor the window must have a 32-bit (ARGB) visual, depth %s' % info['depth'])
        need(ext and info['frame_margin'] > 0, 'with a compositor _GTK_FRAME_EXTENTS must carry the shadow margin')
    elif args.expect == 'none':
        need(info['depth'] == 24, 'without a compositor the window must be opaque (24-bit), depth %s: black corners otherwise' % info['depth'])
        need(not ext, '_GTK_FRAME_EXTENTS must be absent without a compositor')
    if not args.no_input_phases:
        need(result.get('moved_by_title_drag') is True, 'dragging by the app-drawn title bar did not move the window')
        need(result.get('outside_main_after_drag') is True, 'the window could not leave the application window area')
        need(result.get('stays_open_when_main_focused') is True, 'the window closed when the main window got focus')
        need(result.get('windows_open_after_second_alt_enter') == 2, 'not two Properties windows at once (non-modal): %r' % result.get('windows_open_after_second_alt_enter'))
        need(result.get('windows_after_escape') == 1, 'Esc must close exactly the focused window: %r' % result.get('windows_after_escape'))
        need(result.get('active_is_remaining_props_before_alt_f4') or result.get('active_after_ewmh_activation'), 'the remaining window could not be given focus even through EWMH activation')
        need(result.get('windows_after_alt_f4') == 0, 'Alt+F4 did not close the last window: %r' % result.get('windows_after_alt_f4'))
        need(result.get('main_still_open') is True, 'the application window vanished')
    return bad


if __name__ == '__main__':
    main()
