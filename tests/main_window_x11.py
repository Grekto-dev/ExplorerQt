#!/usr/bin/python3
"""The MAIN window's rounded corners, observed on a PRIVATE nested X server (never :0/:1) with a real window manager.

Starts the real binary with a private HOME and records what the window manager and the screen show: window type, transient-for,
visual depth, `_GTK_FRAME_EXTENTS`, geometry; then pixels of the four corners of the VISIBLE frame (a see-through corner must show the
desktop, never black / never the window), and drives the window with XTEST: drag by the app-drawn title strip, resize from the edge
and from the transparent shadow margin, a menu popup (its position relative to the visible frame), maximize by double click (square corners,
margin gone, frame extents 0) and restore (same visible size), minimize/restore, a second window (Ctrl+N).

With --verify (what the optional CTest entries use) the recorded facts are ASSERTED.
  --expect compositor : 32-bit visual, `_GTK_FRAME_EXTENTS` = shadow margin, shadow visible around the frame
  --expect none       : opaque 24-bit visual, no extents, the corners show the desktop colour exactly (mask), never black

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
from Xlib import X, XK, display, protocol
from Xlib.ext import xtest, shape

MARGIN_LOGICAL = 24   # ExplorerWindowShape::kShadowMargin
RADIUS_LOGICAL = 8    # ExplorerWindowShape::kRadius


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
    return subprocess.run(['xprop', '-id', hex(win_id)] + list(names), capture_output=True, text=True, env=dict(os.environ)).stdout.strip()


def prop_value(text):
    return text.split('=', 1)[-1].strip() if '=' in text else text


def lum(px):
    return 0.2126 * px[0] + 0.7152 * px[1] + 0.0722 * px[2]


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--binary', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--label', default='run')
    ap.add_argument('--scale', type=float, default=1.0, help='QT_SCALE_FACTOR for the application')
    ap.add_argument('--dark', action='store_true', help='dark colour scheme (QT_QPA_PLATFORMTHEME=gtk3 + GTK_THEME=Adwaita:dark)')
    ap.add_argument('--no-input-phases', action='store_true')
    ap.add_argument('--verify', action='store_true')
    ap.add_argument('--expect', choices=('compositor', 'none', 'any'), default='any')
    args = ap.parse_args()
    target = os.environ.get('DISPLAY', '')
    guard_display(target)
    args.out.mkdir(parents=True, exist_ok=True)
    scratch = Path(os.environ.get('TMPDIR', '/tmp'))
    root = Path(tempfile.mkdtemp(prefix='p8k-mainx11-', dir=scratch))
    S_ = args.scale
    for n in ('source', 'config', 'data', 'cache', 'home'):
        (root / n).mkdir()
    for name in ('Documentos', 'Imagens', 'Projetos'):
        (root / 'source' / name).mkdir()
    for name in ('Leia-me.txt', 'Notas.txt', 'relatorio-final.txt'):
        (root / 'source' / name).write_text('conteudo\n' * 50)
    if S_ != 1.0:   # a scaled window must fit the (small) test screen: ask for a smaller visible size in the profile
        prof = root / 'config' / 'win11-explorer-qt' / 'p8k'
        prof.mkdir(parents=True)
        (prof / 'settings.conf').write_text('[Window]\nLastWindowWidth=800\nLastWindowHeight=500\n')
    env = dict(os.environ, QT_QPA_PLATFORM='xcb', QT_QPA_PLATFORMTHEME='', HOME=str(root / 'home'), XDG_CONFIG_HOME=str(root / 'config'),
               XDG_CACHE_HOME=str(root / 'cache'), XDG_DATA_HOME=str(root / 'data'), NO_AT_BRIDGE='1', LC_ALL='C.UTF-8',
               QT_SCALE_FACTOR=str(args.scale), QT_SCREEN_SCALE_FACTORS='')
    env.pop('QT_STYLE_OVERRIDE', None)
    if args.dark:
        env.update(QT_QPA_PLATFORMTHEME='gtk3', GTK_THEME='Adwaita:dark')
    env.pop('EXPLORER_WINDOW_CHROME', None)
    env.pop('EXPLORER_WINDOW_SHADOW', None)
    log = (root / 'app.log').open('w')
    proc = subprocess.Popen(['dbus-run-session', '--', str(args.binary.resolve()), '--profile', 'p8k', str(root / 'source')],
                            env=env, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)
    conn = display.Display(target)
    scr = conn.screen()
    S = args.scale
    result = {'label': args.label, 'display': target, 'scale': S, 'checks': {}}

    def wait(pred, what, seconds=15):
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

    def mains():
        return [w for w, n in client_list() if n.startswith('source')]

    def key(name, mods=(), pause=.3):
        codes = [conn.keysym_to_keycode(XK.string_to_keysym(m)) for m in mods]
        code = conn.keysym_to_keycode(XK.string_to_keysym(name))
        for m in codes: xtest.fake_input(conn, X.KeyPress, m)
        xtest.fake_input(conn, X.KeyPress, code); xtest.fake_input(conn, X.KeyRelease, code)
        for m in reversed(codes): xtest.fake_input(conn, X.KeyRelease, m)
        conn.sync(); time.sleep(pause)

    def mouse(x, y, pause=.08):
        xtest.fake_input(conn, X.MotionNotify, x=int(x), y=int(y)); conn.sync(); time.sleep(pause)

    def click(x, y, n=1):
        mouse(x, y)
        for _ in range(n):
            xtest.fake_input(conn, X.ButtonPress, 1); xtest.fake_input(conn, X.ButtonRelease, 1); conn.sync(); time.sleep(.09)
        time.sleep(.3)

    def drag(x, y, dx, dy):
        mouse(x, y); xtest.fake_input(conn, X.ButtonPress, 1); conn.sync(); time.sleep(.25)
        for i in range(1, 16):
            mouse(x + dx * i / 15, y + dy * i / 15); time.sleep(.03)
        xtest.fake_input(conn, X.ButtonRelease, 1); conn.sync(); time.sleep(.6)

    def image():
        img = scr.root.get_image(0, 0, scr.width_in_pixels, scr.height_in_pixels, X.ZPixmap, 0xffffffff)
        return Image.frombytes('RGB', (scr.width_in_pixels, scr.height_in_pixels), img.data, 'raw', 'BGRX')

    def shot(name):
        im = image()
        p = args.out / ('%s-%s.png' % (args.label, name)); im.save(p); return im

    def geometry(wid):
        w = conn.create_resource_object('window', wid)
        g = w.get_geometry()
        c = w.translate_coords(scr.root, 0, 0)
        return {'x': -c.x, 'y': -c.y, 'w': g.width, 'h': g.height}

    def extents(wid):
        v = prop_value(xprop(wid, '_GTK_FRAME_EXTENTS'))
        return [int(t) for t in v.split(',')] if re.fullmatch(r'\s*\d+(,\s*\d+){3}\s*', v) else None

    def frame_of(wid):
        g = geometry(wid)
        e = extents(wid)
        m = e[0] if e else 0
        return {'x': g['x'] + m, 'y': g['y'] + m, 'w': g['w'] - 2 * m, 'h': g['h'] - 2 * m, 'margin': m, 'outer': g}

    def activate(wid):
        ev = protocol.event.ClientMessage(window=conn.create_resource_object('window', wid), client_type=conn.intern_atom('_NET_ACTIVE_WINDOW'),
                                          data=(32, [2, X.CurrentTime, 0, 0, 0]))
        scr.root.send_event(ev, event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
        conn.sync(); time.sleep(.6)

    def ewmh_state(wid, add, name):
        ev = protocol.event.ClientMessage(window=conn.create_resource_object('window', wid), client_type=conn.intern_atom('_NET_WM_STATE'),
                                          data=(32, [1 if add else 0, conn.intern_atom(name), 0, 1, 0]))
        scr.root.send_event(ev, event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
        conn.sync(); time.sleep(1.3)

    def wm_state(wid):
        return prop_value(xprop(wid, '_NET_WM_STATE'))

    def crop_corners(im, f, name):
        """The four corners of the visible frame, 12x, side by side (for the eye) + the raw numbers."""
        pad, size = 6, 30
        tiles = []
        for cx, cy in ((f['x'] - pad, f['y'] - pad), (f['x'] + f['w'] - size + pad, f['y'] - pad),
                       (f['x'] - pad, f['y'] + f['h'] - size + pad), (f['x'] + f['w'] - size + pad, f['y'] + f['h'] - size + pad)):
            cx = max(0, min(cx, im.width - size)); cy = max(0, min(cy, im.height - size))
            tiles.append(im.crop((cx, cy, cx + size, cy + size)).resize((size * 10, size * 10), Image.NEAREST))
        sheet = Image.new('RGB', (size * 20 + 10, size * 20 + 10), (255, 0, 255))
        for i, t in enumerate(tiles): sheet.paste(t, ((i % 2) * (size * 10 + 10), (i // 2) * (size * 10 + 10)))
        sheet.save(args.out / ('%s-%s.png' % (args.label, name)))

    def corner_facts(im, f):
        """Desktop reference next to the window + the pixel at each corner of the visible frame."""
        out = {}
        x0, y0, x1, y1 = f['x'], f['y'], f['x'] + f['w'] - 1, f['y'] + f['h'] - 1
        r = int(round(RADIUS_LOGICAL * S))
        ref = {'TL': (x0 - 2 * r, y0 - 2 * r), 'TR': (x1 + 2 * r, y0 - 2 * r), 'BL': (x0 - 2 * r, y1 + 2 * r), 'BR': (x1 + 2 * r, y1 + 2 * r)}
        corner = {'TL': (x0, y0), 'TR': (x1, y0), 'BL': (x0, y1), 'BR': (x1, y1)}
        for k in corner:
            rx, ry = ref[k]
            rx = max(0, min(rx, im.width - 1)); ry = max(0, min(ry, im.height - 1))
            out[k] = {'corner': im.getpixel(corner[k]), 'desktop': im.getpixel((rx, ry)), 'diag_in': im.getpixel((corner[k][0] + (r + 4) * (1 if k[1] == 'L' else -1), corner[k][1] + (r + 4) * (1 if k[0] == 'T' else -1)))}
        out['top_row'] = [im.getpixel((x0 + dx, y0)) for dx in (0, 1, 2, 5, r + 3, 100)]
        return out

    try:
        main_id = wait(lambda: next(iter(mains()), None), 'main window')
        time.sleep(2.0)
        info = {}
        for atom in ('WM_TRANSIENT_FOR', '_NET_WM_WINDOW_TYPE', '_NET_WM_STATE', '_MOTIF_WM_HINTS', '_GTK_FRAME_EXTENTS', '_NET_FRAME_EXTENTS', '_GTK_EDGE_CONSTRAINTS'):
            info[atom] = prop_value(xprop(main_id, atom))
        wmw = conn.create_resource_object('window', main_id)
        info['depth'] = wmw.get_geometry().depth
        info['geometry'] = geometry(main_id)
        info['frame'] = frame_of(main_id)
        info['extents'] = extents(main_id)
        result['main'] = info
        f0 = info['frame']
        im = shot('open')
        crop_corners(im, f0, 'corners-open')
        result['corners_open'] = corner_facts(im, f0)
        # a point on the desktop right of the window for the shadow profile (compositor): darkening 2 px / 10 px / 30 px outside the right edge
        mid = f0['y'] + f0['h'] // 2
        result['right_profile'] = [[d, im.getpixel((min(im.width - 1, f0['x'] + f0['w'] - 1 + d), mid))] for d in (1, 2, 4, 8, 16, 30)]
        result['desktop_far'] = im.getpixel((im.width - 4, 4))
        if not args.no_input_phases:
            # ---- drag by the app-drawn title strip (empty part, between the new-tab button and the caption buttons)
            # (towards the top-left of the screen, to leave room for the resize phases)
            tx, ty = f0['x'] + int(520 * S), f0['y'] + int(14 * S)
            want = (40 - f0['x'], 30 - f0['y'])
            drag(tx, ty, want[0], want[1])
            f1 = frame_of(main_id)
            result['drag'] = {'before': [f0['x'], f0['y']], 'after': [f1['x'], f1['y']], 'wanted': list(want), 'delta': [f1['x'] - f0['x'], f1['y'] - f0['y']], 'size_kept': (f1['w'], f1['h']) == (f0['w'], f0['h'])}
            # ---- a menu: "Classificar" in the command bar; its popup (override-redirect) is placed from the button's global position
            before = {c.id for c in scr.root.query_tree().children}
            click(f1['x'] + int(468 * S), f1['y'] + int(113 * S))
            time.sleep(.5)
            pops = []
            for c in scr.root.query_tree().children:
                if c.id in before or c.id == main_id: continue
                try:
                    at = c.get_attributes(); g = c.get_geometry()
                except Exception:
                    continue
                if at.map_state == X.IsViewable and at.override_redirect:
                    t = c.translate_coords(scr.root, 0, 0)
                    pops.append({'x': -t.x, 'y': -t.y, 'w': g.width, 'h': g.height})
            result['popup'] = {'frame': [f1['x'], f1['y']], 'windows': pops,
                               'relative_to_frame': [[p['x'] - f1['x'], p['y'] - f1['y']] for p in pops]}
            shot('popup')
            key('Escape', (), .5)
            # ---- resize from the right edge (inside the frame), then from the bottom-right corner, then from the margin (compositor)
            f2 = frame_of(main_id)
            drag(f2['x'] + f2['w'] - 3, f2['y'] + f2['h'] // 2, 80, 0)
            f3 = frame_of(main_id)
            # (4 logical px from the corner: inside the arc, so the click lands on our window and not on the desktop through the rounded corner)
            drag(f3['x'] + f3['w'] - int(4 * S), f3['y'] + f3['h'] - int(4 * S), 30, 20)
            f4 = frame_of(main_id)
            result['resize'] = {'start': [f2['w'], f2['h']], 'after_edge': [f3['w'], f3['h']], 'after_corner': [f4['w'], f4['h']]}
            if f4['margin']:
                # the transparent shadow margin: click-through but for a thin band (kResizeOutside = 8 logical px) outside the visible frame.
                # Read what the server delivers: the window's INPUT shape, and which window is under the pointer 20 px / 4 px right of the frame.
                midy = f4['y'] + f4['h'] // 2
                wobj = conn.create_resource_object('window', main_id)
                try:
                    rects = wobj.shape_get_rectangles(shape.SK.Input).rectangles
                    result['input_shape'] = [[r_.x, r_.y, r_.width, r_.height] for r_ in rects]
                    result['input_shape_frame'] = [f4['w'], f4['h']]
                except Exception as exc:   # (no SHAPE extension)
                    result['input_shape'] = 'unavailable: %r' % exc
                def under(dx):
                    mouse(f4['x'] + f4['w'] - 1 + dx, midy, .25)
                    child = scr.root.query_pointer().child
                    return child.id if child else 0
                result['pointer_under'] = {'main': main_id, 'inside_4': under(-4), 'out_4': under(int(4 * S)), 'out_7': under(int(7 * S)), 'out_20': under(int(20 * S))}
                f4b = frame_of(main_id)
                # 20 px out: the press goes to whatever is below (the desktop): nothing resizes
                drag(f4['x'] + f4['w'] + int(20 * S), midy, 20, 0)
                f5a = frame_of(main_id)
                result['resize']['after_far_margin_drag'] = [f5a['w'], f5a['h']]
                # 4 px out: inside the band, the window resizes as from its own edge
                drag(f5a['x'] + f5a['w'] + int(4 * S), f5a['y'] + f5a['h'] // 2, 20, 0)
                f5 = frame_of(main_id)
                result['resize']['after_margin_drag'] = [f5['w'], f5['h']]
            fN = frame_of(main_id)
            im = shot('normal-moved'); crop_corners(im, fN, 'corners-moved'); result['corners_moved'] = corner_facts(im, fN)
            # ---- maximize by double click on the title strip (some window managers swallow the first release of a title click: then the button)
            def maximize_toggle(f):
                click(f['x'] + int(520 * S), f['y'] + int(14 * S), n=2)
                time.sleep(1.2)
                return 'double_click'
            def maximized():
                return 'MAXIMIZED_HORZ' in wm_state(main_id)
            how = maximize_toggle(fN)
            via_double_click = maximized()
            if not via_double_click:
                click(fN['x'] + fN['w'] - int(69 * S), fN['y'] + int(15 * S)); time.sleep(1.2)
                how = 'caption button'
            st = wm_state(main_id)
            fm = frame_of(main_id)
            result['maximized'] = {'by': how, 'double_click_maximizes': via_double_click, 'state': st, 'frame': fm, 'extents': extents(main_id), 'edge_constraints': prop_value(xprop(main_id, '_GTK_EDGE_CONSTRAINTS'))}

            def input_rects(wid):
                try:
                    return [[r_.x, r_.y, r_.width, r_.height] for r_ in conn.create_resource_object('window', wid).shape_get_rectangles(shape.SK.Input).rectangles]
                except Exception as exc:
                    return 'unavailable: %r' % exc
            result['maximized']['input_shape'] = input_rects(main_id); result['maximized']['outer'] = frame_of(main_id)['outer']
            imm = shot('maximized')
            crop_corners(imm, fm, 'corners-maximized')
            result['maximized']['top_row'] = [imm.getpixel((dx, 0)) for dx in (0, 1, 2, 5, 12, 100)]
            result['maximized']['bottom_left'] = [imm.getpixel((0, imm.height - 1)), imm.getpixel((5, imm.height - 1)), imm.getpixel((100, imm.height - 1))]
            result['maximized']['screen'] = [scr.width_in_pixels, scr.height_in_pixels]
            # ---- restore (same gesture): same visible size as before, margin back
            if via_double_click:
                click(fm['x'] + int(520 * S), fm['y'] + int(14 * S), n=2)
            else:
                click(fm['x'] + fm['w'] - int(69 * S), fm['y'] + int(15 * S))
            time.sleep(1.5)
            fr = frame_of(main_id)
            result['restored'] = {'frame': fr, 'extents': extents(main_id), 'size_equals_before_maximize': abs(fr['w'] - fN['w']) <= 1 and abs(fr['h'] - fN['h']) <= 1, 'before': [fN['w'], fN['h']]}
            result['restored']['input_shape'] = input_rects(main_id)
            imr = shot('restored'); crop_corners(imr, fr, 'corners-restored'); result['corners_restored'] = corner_facts(imr, fr)
            # ---- minimize / restore
            click(fr['x'] + fr['w'] - int(115 * S), fr['y'] + int(15 * S))
            time.sleep(1.0)
            hidden = 'HIDDEN' in wm_state(main_id) or 'Iconic' in xprop(main_id, 'WM_STATE')
            activate(main_id)
            time.sleep(1.0)
            fx = frame_of(main_id)
            result['minimize'] = {'hidden_after_click': hidden, 'visible_after_activate': 'HIDDEN' not in wm_state(main_id), 'frame': fx}
            imx = shot('after-minimize'); result['corners_after_minimize'] = corner_facts(imx, fx)
            # ---- full screen (the EWMH request a "show full screen" gesture of the desktop sends): square, no margin; and back
            ewmh_state(main_id, True, '_NET_WM_STATE_FULLSCREEN')
            ff = frame_of(main_id)
            imf = shot('fullscreen')
            result['fullscreen'] = {'state': wm_state(main_id), 'extents': extents(main_id), 'frame': ff, 'screen': [scr.width_in_pixels, scr.height_in_pixels],
                                    'top_row': [imf.getpixel((dx, 0)) for dx in (0, 1, 2, 5, 12, 100)]}
            ewmh_state(main_id, False, '_NET_WM_STATE_FULLSCREEN')
            fb = frame_of(main_id)
            result['fullscreen']['back'] = {'frame': fb, 'extents': extents(main_id), 'same_visible_size': abs(fb['w'] - fx['w']) <= 1 and abs(fb['h'] - fx['h']) <= 1}
            # ---- second window
            before_windows = set(mains())
            key('n', ('Control_L',), 2.0)
            second = [w for w in mains() if w not in before_windows]
            result['second_window'] = {'opened': bool(second)}
            if second:
                s2 = second[0]
                result['second_window'].update({'extents': extents(s2), 'depth': conn.create_resource_object('window', s2).get_geometry().depth, 'frame': frame_of(s2),
                                                'type': prop_value(xprop(s2, '_NET_WM_WINDOW_TYPE'))})
                shot('two-windows')
                activate(s2)
                key('F4', ('Alt_L',), 1.5)
                result['second_window']['closed_with_alt_f4'] = s2 not in mains()
                result['second_window']['first_still_open'] = main_id in mains()
            # ---- tiling: whatever the window manager offers (recorded, not asserted)
            activate(main_id)
            key('Left', ('Super_L',), 1.5)
            result['tile_attempt'] = {'state': wm_state(main_id), 'edge_constraints': prop_value(xprop(main_id, '_GTK_EDGE_CONSTRAINTS')), 'extents': extents(main_id), 'frame': frame_of(main_id)}
            ti = shot('tile-attempt'); result['corners_tile_attempt'] = corner_facts(ti, frame_of(main_id))
        result['ok'] = True
    except SystemExit as exc:
        result['ok'] = False
        result['error'] = str(exc)
    finally:
        (args.out / ('%s-result.json' % args.label)).write_text(json.dumps(result, indent=2, ensure_ascii=False, default=str))
        try:
            os.killpg(proc.pid, signal.SIGTERM)
            proc.wait(8)
        except (ProcessLookupError, subprocess.TimeoutExpired):
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
        shutil.copy(root / 'app.log', args.out / ('%s-app.log' % args.label))
    print(json.dumps(result, indent=2, ensure_ascii=False, default=str))
    if args.verify:
        failures = verify(result, args)
        (args.out / ('%s-verdict.txt' % args.label)).write_text('\n'.join(failures) + ('\n' if failures else 'OK\n'))
        if failures:
            print('FAILED:\n  ' + '\n  '.join(failures), file=sys.stderr)
            sys.exit(1)
        print('verify: all window-manager facts hold (%s)' % args.label)


def verify(result, args):
    bad = []
    S = result['scale']

    def need(cond, what):
        if not cond:
            bad.append(what)

    need(result.get('ok'), 'the run did not complete: %s' % result.get('error'))
    m = result.get('main')
    if not m:
        return bad
    margin = int(round(MARGIN_LOGICAL * S))
    need('window id' not in m['WM_TRANSIENT_FOR'] or 'not found' in m['WM_TRANSIENT_FOR'], 'WM_TRANSIENT_FOR must be absent (%r)' % m['WM_TRANSIENT_FOR'])
    need('_NET_WM_WINDOW_TYPE_NORMAL' in m['_NET_WM_WINDOW_TYPE'] and 'DIALOG' not in m['_NET_WM_WINDOW_TYPE'], 'window type must be NORMAL (%r)' % m['_NET_WM_WINDOW_TYPE'])
    need('SKIP_TASKBAR' not in m['_NET_WM_STATE'], 'SKIP_TASKBAR is set')
    c = result['corners_open']
    if args.expect == 'compositor':
        need(m['depth'] == 32, 'with a compositor the window must be ARGB (depth %s)' % m['depth'])
        need(m['extents'] == [margin] * 4, '_GTK_FRAME_EXTENTS must be the shadow margin %s: %r' % (margin, m['extents']))
        for k in ('TL', 'TR', 'BL', 'BR'):
            corner, desk = c[k]['corner'], c[k]['desktop']
            need(lum(corner) > 0.25 * lum(desk) + 1, '%s corner is black/dark (%r) against the desktop %r: an ARGB corner without alpha?' % (k, corner, desk))
            need(corner != c[k]['diag_in'], '%s corner shows the window instead of the arc' % k)
        prof = result['right_profile']
        need(lum(prof[0][1]) < lum(prof[-1][1]) - 4 or lum(result['desktop_far']) < 40, 'no shadow right of the window: %r' % prof)
    elif args.expect == 'none':
        need(m['depth'] == 24, 'without a compositor the window must be opaque (depth %s)' % m['depth'])
        need(not m['extents'] or m['extents'] == [0] * 4, '_GTK_FRAME_EXTENTS must be absent/zero without a compositor: %r' % m['extents'])
        for k in ('TL', 'TR', 'BL', 'BR'):
            need(c[k]['corner'] == c[k]['desktop'], '%s corner is not the desktop colour (mask must show it through): %r vs %r' % (k, c[k]['corner'], c[k]['desktop']))
    if not args.no_input_phases:
        d = result['drag']
        need(abs(d['delta'][0] - d['wanted'][0]) <= 2 and abs(d['delta'][1] - d['wanted'][1]) <= 2, 'title drag moved the frame by %r, wanted %r' % (d['delta'], d['wanted']))
        need(d['size_kept'], 'title drag changed the size')
        pops = result['popup']['relative_to_frame']
        need(pops, 'the Classificar menu did not open')
        if pops:
            px, py = pops[0]
            # (397,131) at 100 %; the command bar's font metrics are not linear in the scale, so a scaled window gets a wider band
            need(int(380 * S) <= px <= int((440 if S == 1 else 500) * S) and int(120 * S) <= py <= int(150 * S), 'menu popup at %r relative to the visible frame, expected under the Classificar button (~397,131 x scale)' % [pops[0]])
        r = result['resize']
        need(r['after_edge'][0] >= r['start'][0] + 70, 'resize from the right edge: %r' % r)
        need(r['after_corner'][0] >= r['after_edge'][0] + 30 and r['after_corner'][1] >= r['start'][1] + 20, 'resize from the corner: %r' % r)
        if 'after_margin_drag' in r:
            need(r['after_far_margin_drag'] == r['after_corner'], 'a drag started 20 px outside the visible frame (transparent margin) must not resize: %r' % r)
            need(r['after_margin_drag'][0] >= r['after_far_margin_drag'][0] + 20, 'a drag started 4 px outside the visible frame (inside the resize band) must resize: %r' % r)
            pu = result['pointer_under']
            need(pu['inside_4'] == pu['main'] and pu['out_4'] == pu['main'] and pu['out_7'] == pu['main'], 'the window must be under the pointer inside the frame and in the 8 px band: %r' % pu)
            need(pu['out_20'] != pu['main'], 'the window must NOT be under the pointer 20 px outside the frame (the margin lets the pointer through): %r' % pu)
            isr = result.get('input_shape')
            b = int(round(8 * S)); m = margin
            if isinstance(isr, list) and len(isr) == 1:
                x_, y_, w_, h_ = isr[0]
                need(abs(x_ - (m - b)) <= 1 and abs(y_ - (m - b)) <= 1, 'input shape origin %r, expected the frame minus the 8 px band (%d,%d)' % (isr[0], m - b, m - b))
                fw, fh = result['input_shape_frame']
                need(abs((x_ + w_) - (m + fw + b)) <= 1 and abs((y_ + h_) - (m + fh + b)) <= 1, 'input shape %r: its far corner must be the frame plus the band (%d,%d)' % (isr[0], m + fw + b, m + fh + b))
            else:
                need(False, 'the window must publish one INPUT shape rectangle (frame + band): %r' % (isr,))
        mx = result['maximized']
        need('MAXIMIZED_HORZ' in mx['state'] and 'MAXIMIZED_VERT' in mx['state'], 'double click on the title did not maximize: %r' % mx['state'])
        need(not mx['extents'] or mx['extents'] == [0] * 4, 'maximized window must publish no shadow margin: %r' % mx['extents'])
        need(mx['frame']['w'] >= mx['screen'][0] - 2 and mx['frame']['h'] >= mx['screen'][1] - 2, 'maximized frame %r does not fill the screen %r' % (mx['frame'], mx['screen']))
        top = mx['top_row']
        need(len({tuple(p) for p in top}) == 1, 'maximized top row is not one straight colour (square corner expected): %r' % top)
        bl = mx['bottom_left']
        need(len({tuple(p) for p in bl}) == 1, 'maximized bottom edge is not straight at the corner: %r' % bl)
        isx = mx.get('input_shape')
        o = mx['outer']
        need(isinstance(isx, list) and (len(isx) == 0 or (len(isx) == 1 and isx[0][0] <= 0 and isx[0][1] <= 0 and isx[0][2] >= o['w'] and isx[0][3] >= o['h'])),
             'a maximized window takes the pointer over its whole area: input shape %r for %r' % (isx, o))
        rs = result['restored']
        need(rs['size_equals_before_maximize'], 'restoring gave another visible size: %r (before %r)' % (rs['frame'], rs['before']))
        if args.expect == 'compositor':
            need(rs['extents'] == [margin] * 4, 'restored window lost its shadow margin: %r' % rs['extents'])
            rsx = rs.get('input_shape')
            b8 = int(round(8 * S))
            need(isinstance(rsx, list) and len(rsx) == 1 and abs(rsx[0][0] - (margin - b8)) <= 1 and abs(rsx[0][1] - (margin - b8)) <= 1, 'the restored window must take the pointer only in the frame + band again: input shape %r' % (rsx,))
            for k in ('TL', 'TR', 'BL', 'BR'):
                cr = result['corners_restored'][k]
                need(lum(cr['corner']) > 0.25 * lum(cr['desktop']) + 1, 'restored %s corner is dark %r' % (k, cr['corner']))
        else:
            for k in ('TL', 'TR', 'BL', 'BR'):
                cr = result['corners_restored'][k]
                need(cr['corner'] == cr['desktop'], 'restored %s corner is not the desktop colour' % k)
        ta = result.get('tile_attempt', {})
        try:
            tiled = int(ta.get('edge_constraints', '0')) & 0x55 != 0 and 'MAXIMIZED_HORZ' not in ta.get('state', '')
        except ValueError:
            tiled = False
        if tiled:   # the window manager tiled it (Muffin publishes _GTK_EDGE_CONSTRAINTS): square, no margin, like maximized
            need(not ta['extents'] or ta['extents'] == [0] * 4, 'a tiled window must publish no shadow margin: %r' % ta['extents'])
            need(len({tuple(p) for p in result['corners_tile_attempt']['top_row'][:4]}) == 1, 'a tiled window has a rounded corner: %r' % result['corners_tile_attempt']['top_row'])
        mn = result['minimize']
        need(mn['hidden_after_click'], 'the minimize button did not minimize')
        need(mn['visible_after_activate'], 'the window did not come back')
        fs = result['fullscreen']
        need('FULLSCREEN' in fs['state'], 'the window did not go full screen: %r' % fs['state'])
        need(not fs['extents'] or fs['extents'] == [0] * 4, 'a full-screen window must publish no shadow margin: %r' % fs['extents'])
        need(fs['frame']['w'] >= fs['screen'][0] - 2 and fs['frame']['h'] >= fs['screen'][1] - 2, 'full-screen frame %r does not fill the screen %r' % (fs['frame'], fs['screen']))
        need(len({tuple(p) for p in fs['top_row']}) == 1, 'full-screen top row is not one straight colour (square corner expected): %r' % fs['top_row'])
        need(fs['back']['same_visible_size'], 'leaving full screen gave another visible size: %r' % fs['back'])
        if args.expect == 'compositor':
            need(fs['back']['extents'] == [margin] * 4, 'the margin did not come back after full screen: %r' % fs['back']['extents'])
        sw = result['second_window']
        need(sw['opened'], 'Ctrl+N did not open a second window')
        if sw['opened'] and args.expect == 'compositor':
            need(sw['extents'] == [margin] * 4 and sw['depth'] == 32, 'second window: extents %r depth %r' % (sw['extents'], sw['depth']))
        if sw['opened']:
            need(sw.get('closed_with_alt_f4') and sw.get('first_still_open'), 'closing the second window: %r' % sw)
    return bad


if __name__ == '__main__':
    main()
