#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""Cliente de teste do FileChooser do portal (frontend org.freedesktop.portal.FileChooser).
Uso: portal_client.py [--method OpenFile|SaveFile|SaveFiles] [--parent ""] [--title T]
                      [--options 'GVARIANT-TEXT a{sv}'] [--timeout S]
Imprime uma linha 'RESULT response=N results=... elapsed=S' ou 'TIMEOUT elapsed=S' ou 'DBUSERR ...'.
O sinal Response chega em /org/freedesktop/portal/desktop/request/SENDER/TOKEN.
"""
import argparse, sys, time
import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib

p = argparse.ArgumentParser()
p.add_argument("--method", default="OpenFile")
p.add_argument("--parent", default="")
p.add_argument("--title", default="Abrir (spike)")
p.add_argument("--options", default="{}")
p.add_argument("--timeout", type=float, default=15)
p.add_argument("--close-on-timeout", action="store_true", help="chama Request.Close no timeout")
a = p.parse_args()

conn = Gio.bus_get_sync(Gio.BusType.SESSION, None)
token = "spike%d" % int(time.time() * 1000)
sender = conn.get_unique_name()[1:].replace(".", "_")
req_path = "/org/freedesktop/portal/desktop/request/%s/%s" % (sender, token)
loop = GLib.MainLoop()
out = {}
t0 = time.time()


def on_resp(c, s, path, iface, sig, params):
    resp, results = params.unpack()
    out["r"] = (resp, results)
    print("RESULT response=%d results=%r elapsed=%.2f" % (resp, results, time.time() - t0), flush=True)
    loop.quit()


conn.signal_subscribe("org.freedesktop.portal.Desktop", "org.freedesktop.portal.Request", "Response",
                      req_path, None, Gio.DBusSignalFlags.NONE, on_resp)
opts = GLib.Variant.parse(GLib.VariantType("a{sv}"), a.options)
# acrescenta handle_token
vd = {opts.get_child_value(i).get_child_value(0).get_string():
      opts.get_child_value(i).get_child_value(1).get_variant() for i in range(opts.n_children())}
vd["handle_token"] = GLib.Variant("s", token)
opts = GLib.Variant("a{sv}", vd)
try:
    r = conn.call_sync("org.freedesktop.portal.Desktop", "/org/freedesktop/portal/desktop",
                       "org.freedesktop.portal.FileChooser", a.method,
                       GLib.Variant.new_tuple(GLib.Variant("s", a.parent), GLib.Variant("s", a.title), opts), GLib.VariantType("(o)"),
                       Gio.DBusCallFlags.NONE, 10000, None)
    print("CALLED handle=%s expected=%s" % (r.unpack()[0], req_path), flush=True)
except GLib.Error as e:
    print("DBUSERR %s elapsed=%.2f" % (e.message, time.time() - t0), flush=True)
    sys.exit(3)


def to():
    print("TIMEOUT elapsed=%.2f" % (time.time() - t0), flush=True)
    if a.close_on_timeout:
        try:
            conn.call_sync("org.freedesktop.portal.Desktop", req_path, "org.freedesktop.portal.Request", "Close",
                           None, None, Gio.DBusCallFlags.NONE, 5000, None)
            print("Request.Close enviado", flush=True)
        except GLib.Error as e:
            print("Close erro: %s" % e.message, flush=True)
    loop.quit()
    return False


GLib.timeout_add(int(a.timeout * 1000), to)
loop.run()
sys.exit(0 if "r" in out else 4)
