#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""A stand-in for another program that takes XDND drops (python-Xlib), slow on purpose, like a web browser.

One top-level window with XdndAware 5. Every XdndPosition is answered with an XdndStatus, at a time and with a verdict that the options choose:
  --delay MS         the answer to a position leaves MS milliseconds after it arrived
  --accept-after MS  positions that arrive less than MS after the XdndEnter are refused (the data is not ready yet); later ones are accepted
  --mode MODE        accept | refuse (always refuses) | mute (never answers)
  --zero-target      XdndStatus names no window (data32[0] = 0), as some programs do
  --same-answer      XdndStatus carries the whole window as the "do not ask again while in here" rectangle
  --zone X Y W H     only positions inside this rectangle (window coordinates) are accepted
  --overlay          an invisible window that takes no drops lies on top (a notification, the desktop's own stage): the source looks beneath
On XdndDrop it asks for text/uri-list with the drop's timestamp (the data must still be there), then sends XdndFinished.
Everything is written to --log as one JSON object per line. The first line is {"ev": "ready", "window": id}.
"""
import argparse
import json
import select
import signal
import sys
import time

from Xlib import X, Xatom, display
from Xlib.protocol import event


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--geometry', nargs=4, type=int, default=(800, 100, 400, 400))
    p.add_argument('--title', default='xdnd-target')
    p.add_argument('--delay', type=float, default=0)
    p.add_argument('--accept-after', type=float, default=0)
    p.add_argument('--mode', choices=('accept', 'refuse', 'mute'), default='accept')
    p.add_argument('--zone', nargs=4, type=int)
    p.add_argument('--zero-target', action='store_true')
    p.add_argument('--same-answer', action='store_true')
    p.add_argument('--overlay', action='store_true')   # a window that takes no drops lies over this one (a notification, a desktop's stage)
    p.add_argument('--log', required=True)
    a = p.parse_args()

    d = display.Display()
    atom = d.intern_atom
    screen = d.screen()
    x, y, w, h = a.geometry
    win = screen.root.create_window(x, y, w, h, 0, X.CopyFromParent, X.InputOutput, X.CopyFromParent,
                                    background_pixel=screen.white_pixel, event_mask=X.StructureNotifyMask | X.PropertyChangeMask)
    win.set_wm_name(a.title)
    win.set_wm_normal_hints(flags=(1 << 0) | (1 << 1) | (1 << 2) | (1 << 3), x=x, y=y, width=w, height=h)   # USPosition: stay where asked
    win.change_property(atom('XdndAware'), Xatom.ATOM, 32, [5])
    win.map()
    d.sync()
    if a.overlay:
        time.sleep(0.6)   # after the window manager has placed the windows
        over = screen.root.create_window(x, 0, w, screen.height_in_pixels, 0, 0, X.InputOnly, X.CopyFromParent, override_redirect=True)
        over.map()
        d.sync()

    log = open(a.log, 'w')

    def note(ev, **kw):
        log.write(json.dumps(dict(ev=ev, t=time.monotonic(), **kw)) + '\n')
        log.flush()

    note('ready', window=win.id)
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))

    def send(source, name, data):
        dest = d.create_resource_object('window', source)
        msg = event.ClientMessage(window=dest, client_type=atom(name), data=(32, data))
        dest.send_event(msg, event_mask=0, propagate=False)
        d.flush()

    due = []          # (when, source, accept)
    entered = None    # monotonic time of the XdndEnter
    last_accept = False
    source = None
    action = atom('XdndActionCopy')

    while True:
        now = time.monotonic()
        while due and due[0][0] <= now:
            _, src, accept = due.pop(0)
            last_accept = accept
            flags, rect = (3 if accept else 0), (0, 0)
            if a.same_answer:
                at = screen.root.translate_coords(win, 0, 0)
                flags, rect = (1 if accept else 0), ((at.x << 16) | at.y, (w << 16) | h)
            send(src, 'XdndStatus', [0 if a.zero_target else win.id, flags, *rect, action if accept else 0])
            note('status', accept=accept)
        if not d.pending_events():
            select.select([d.fileno()], [], [], max(0.0, due[0][0] - now) if due else 1.0)
        for _ in range(d.pending_events()):
            e = d.next_event()
            if e.type == X.SelectionNotify:
                data = b''
                if e.property != X.NONE:
                    prop = win.get_full_property(e.property, X.AnyPropertyType)
                    data = bytes(prop.value) if prop else b''
                note('data', uris=data.decode('utf-8', 'replace').split())
                send(source, 'XdndFinished', [win.id, 1, action, 0, 0])
                note('finished')
                continue
            if e.type != X.ClientMessage:
                continue
            kind = d.get_atom_name(e.client_type)
            v = e.data[1]
            if kind == 'XdndEnter':
                entered = time.monotonic()
                due.clear()
                last_accept = False
                note('enter')
            elif kind == 'XdndPosition':
                source = v[0]
                root_x, root_y = v[2] >> 16, v[2] & 0xffff
                rel = screen.root.translate_coords(win, 0, 0)   # the window's origin in root coordinates
                wx, wy = root_x - rel.x, root_y - rel.y
                since = (time.monotonic() - (entered or time.monotonic())) * 1000
                accept = a.mode == 'accept' and since >= a.accept_after
                if a.zone:
                    zx, zy, zw, zh = a.zone
                    accept = accept and zx <= wx < zx + zw and zy <= wy < zy + zh
                note('position', x=wx, y=wy, will_accept=accept, action=d.get_atom_name(v[4]) if v[4] else '')
                if a.mode != 'mute':
                    due.append((time.monotonic() + a.delay / 1000.0, source, accept))
            elif kind == 'XdndLeave':
                due.clear()
                note('leave')
            elif kind == 'XdndDrop':
                source = v[0]
                note('drop', accepted=last_accept)
                if last_accept:
                    win.convert_selection(atom('XdndSelection'), atom('text/uri-list'), atom('XDND_TEST_DATA'), v[2])
                    d.flush()
                else:
                    send(source, 'XdndFinished', [win.id, 0, 0, 0, 0])


if __name__ == '__main__':
    main()
