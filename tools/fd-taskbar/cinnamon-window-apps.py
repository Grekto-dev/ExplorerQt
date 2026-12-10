#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Read-only check, run by the USER in the running Cinnamon session: which app Cinnamon files every window under, and whether the window lists
show it. Used to confirm that the ExplorerQt Open/Save dialog another program asks for (portal FileChooser, `--file-dialog --parent-xid`) is
listed as its own window under the CALLER's button (docs/fidelity/file-dialog-taskbar.md).

  cinnamon-window-apps.py                 list the windows (Cinnamon's org.Cinnamon.Eval, read-only JavaScript)
  cinnamon-window-apps.py --watch         list again every 2 s until Ctrl+C (open/close a dialog meanwhile)
  cinnamon-window-apps.py --open-for-window
                                          click a window (xwininfo), then ask the desktop portal for an Open dialog with that window as the parent
                                          (`x11:<id>`, what Firefox sends), list the windows while it is open, print the portal's answer

Nothing is changed: the JavaScript only reads (global.display.list_windows, Cinnamon.WindowTracker.get_window_app, Main.isInteresting); the
portal call opens a dialog that you close yourself (Cancel is fine).
"""
import json
import subprocess
import sys
import time

from gi.repository import Gio, GLib

JS = r"""
(function () {
    const Cinnamon = imports.gi.Cinnamon, Meta = imports.gi.Meta, Main = imports.ui.main;
    const tracker = Cinnamon.WindowTracker.get_default();
    const typeName = t => Object.keys(Meta.WindowType).find(k => Meta.WindowType[k] === t) || String(t);
    return global.display.list_windows(0).map(w => {
        const app = tracker.get_window_app(w);
        const tf = w.get_transient_for();
        return {
            title: w.get_title(), wmClass: w.get_wm_class(), instance: w.get_wm_class_instance(), type: typeName(w.get_window_type()),
            skipTaskbar: w.is_skip_taskbar(), listed: Main.isInteresting(w), app: app ? app.get_id() : null,
            appWindowBacked: app ? app.is_window_backed() : null, transientFor: tf ? tf.get_title() : null, pid: w.get_pid(),
            gtkAppId: w.get_gtk_application_id ? w.get_gtk_application_id() : null
        };
    });
})()
"""


def cinnamon_windows():
    bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    ok, text = bus.call_sync('org.Cinnamon', '/org/Cinnamon', 'org.Cinnamon', 'Eval', GLib.Variant('(s)', (JS,)), GLib.VariantType('(bs)'),
                             Gio.DBusCallFlags.NONE, 5000, None).unpack()
    if not ok:
        raise SystemExit(f'org.Cinnamon.Eval failed: {text}')
    return json.loads(text)


def show(windows):
    print(f'{"listed":6} {"type":13} {"app (get_window_app)":34} {"WM_CLASS":26} {"pid":>7}  title  [transient for]')
    for w in windows:
        cls = f'{w["instance"]}/{w["wmClass"]}'
        app = (w['app'] or '-') + (' (window-backed)' if w['appWindowBacked'] else '')
        extra = f'  [over: {w["transientFor"]}]' if w['transientFor'] else ''
        print(f'{"yes" if w["listed"] else "no":6} {w["type"]:13} {app[:34]:34} {cls[:26]:26} {w["pid"]:>7}  {(w["title"] or "")[:50]}{extra}')
    print()


def open_for_window():
    print('Click the window that should own the dialog (e.g. a Firefox window)...')
    out = subprocess.run(['xwininfo'], capture_output=True, text=True).stdout
    xid = next((line.split()[3] for line in out.splitlines() if 'Window id:' in line), None)
    if not xid:
        raise SystemExit('no window picked')
    print(f'parent = x11:{xid}')
    bus = Gio.bus_get_sync(Gio.BusType.SESSION, None)
    loop = GLib.MainLoop()
    answer = {}
    token = f'taskbarcheck{int(time.time())}'
    sender = bus.get_unique_name()[1:].replace('.', '_')
    handle = f'/org/freedesktop/portal/desktop/request/{sender}/{token}'

    def on_response(_c, _s, _p, _i, _sig, params):
        answer['response'], answer['results'] = params.unpack()
        loop.quit()
    bus.signal_subscribe('org.freedesktop.portal.Desktop', 'org.freedesktop.portal.Request', 'Response', handle, None,
                         Gio.DBusSignalFlags.NO_MATCH_RULE, on_response)
    bus.call_sync('org.freedesktop.portal.Desktop', '/org/freedesktop/portal/desktop', 'org.freedesktop.portal.FileChooser', 'OpenFile',
                  GLib.Variant('(ssa{sv})', (f'x11:{xid[2:] if xid.startswith("0x") else xid}', 'Taskbar check',
                                             {'handle_token': GLib.Variant('s', token)})),
                  GLib.VariantType('(o)'), Gio.DBusCallFlags.NONE, 10000, None)

    def list_once():
        print('--- while the dialog is open:')
        show(cinnamon_windows())
        return False
    GLib.timeout_add(3000, list_once)
    GLib.timeout_add_seconds(300, loop.quit)
    loop.run()
    print('portal answer:', answer or 'none (timed out)')


if __name__ == '__main__':
    if '--open-for-window' in sys.argv:
        open_for_window()
    elif '--watch' in sys.argv:
        try:
            while True:
                show(cinnamon_windows())
                time.sleep(2)
        except KeyboardInterrupt:
            pass
    else:
        show(cinnamon_windows())
