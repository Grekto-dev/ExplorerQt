#!/usr/bin/python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
"""FAKE backend of org.freedesktop.impl.portal.FileChooser (SPIKE w31, no UI).

Usage (always in a PRIVATE D-Bus session, see run-spike.sh):
  fake_filechooser_backend.py --log L.jsonl --mode-file M [--uri file:///x.txt]
                              [--name org.freedesktop.impl.portal.desktop.explorerqt]

The behaviour is read from the --mode-file file ON EVERY call (changes without a restart):
  ok            -> response 0, uris=[--uri]
  cancel        -> response 1, empty results
  other         -> response 2 ("other" error) 
  hang          -> never answers (the call stays pending)
  slow:N        -> answers ok after N seconds
  dbuserror     -> returns a D-Bus error (org.freedesktop.DBus.Error.Failed)
  crash         -> exits with os._exit(3) when the call arrives
  delegate:NAME -> forwards the call to backend NAME (e.g. org.freedesktop.impl.portal.desktop.gtk)
                   and returns its answer; if NAME fails/does not exist -> cancel (safe failure mode)
Logs every call as JSON lines: method, handle, app_id, parent_window, title, options.
"""
import argparse, json, os, sys, time
import gi
gi.require_version("Gio", "2.0")
from gi.repository import Gio, GLib

IFACE = "org.freedesktop.impl.portal.FileChooser"
XML = """
<node>
  <interface name='org.freedesktop.impl.portal.FileChooser'>
    <method name='OpenFile'>
      <arg type='o' name='handle' direction='in'/><arg type='s' name='app_id' direction='in'/>
      <arg type='s' name='parent_window' direction='in'/><arg type='s' name='title' direction='in'/>
      <arg type='a{sv}' name='options' direction='in'/>
      <arg type='u' name='response' direction='out'/><arg type='a{sv}' name='results' direction='out'/>
    </method>
    <method name='SaveFile'>
      <arg type='o' name='handle' direction='in'/><arg type='s' name='app_id' direction='in'/>
      <arg type='s' name='parent_window' direction='in'/><arg type='s' name='title' direction='in'/>
      <arg type='a{sv}' name='options' direction='in'/>
      <arg type='u' name='response' direction='out'/><arg type='a{sv}' name='results' direction='out'/>
    </method>
    <method name='SaveFiles'>
      <arg type='o' name='handle' direction='in'/><arg type='s' name='app_id' direction='in'/>
      <arg type='s' name='parent_window' direction='in'/><arg type='s' name='title' direction='in'/>
      <arg type='a{sv}' name='options' direction='in'/>
      <arg type='u' name='response' direction='out'/><arg type='a{sv}' name='results' direction='out'/>
    </method>
    <property name='version' type='u' access='read'/>
  </interface>
</node>"""
REQ_XML = """
<node><interface name='org.freedesktop.impl.portal.Request'>
  <method name='Close'/></interface></node>"""


def jsonable(v):
    if isinstance(v, (bytes, bytearray)):
        return {"bytes": bytes(v).decode("utf-8", "backslashreplace")}
    if isinstance(v, dict):
        return {k: jsonable(x) for k, x in v.items()}
    if isinstance(v, (list, tuple)):
        return [jsonable(x) for x in v]
    return v


class Backend:
    def __init__(self, a):
        self.a = a
        self.conn = None
        self.pending = {}

    def log(self, **kw):
        kw["t"] = round(time.time(), 3)
        kw["pid"] = os.getpid()
        with open(self.a.log, "a") as f:
            f.write(json.dumps(jsonable(kw), ensure_ascii=False) + "\n")

    def mode(self):
        try:
            return open(self.a.mode_file).read().strip() or "ok"
        except OSError:
            return "ok"

    # --- Request.Close
    def on_req_call(self, conn, sender, path, iface, method, params, inv):
        self.log(ev="Request.Close", handle=path)
        ent = self.pending.pop(path, None)
        inv.return_value(None)
        if ent:
            ent["unreg"]()

    def on_call(self, conn, sender, path, iface, method, params, inv):
        handle, app_id, parent, title, opts = params.unpack()
        self.log(ev="call", method=method, handle=handle, app_id=app_id,
                 parent_window=parent, title=title, options=opts, sender=sender)
        mode = self.mode()
        self.log(ev="mode", mode=mode, handle=handle)
        rid = conn.register_object(handle, Gio.DBusNodeInfo.new_for_xml(REQ_XML).interfaces[0],
                                   self.on_req_call, None, None)
        self.pending[handle] = {"unreg": lambda: conn.unregister_object(rid)}

        t_call = time.time()

        def done(resp, results):
            # Qt 6.8 (xdgdesktopportal) subscribes to the Response signal AFTER it receives the handle: an instant answer
            # loses the race and the app hangs. That is why answers only go out after --min-reply-ms since the call.
            wait = self.a.min_reply_ms / 1000.0 - (time.time() - t_call)
            if wait > 0:
                GLib.timeout_add(int(wait * 1000) + 1, lambda: (done(resp, results), False)[1])
                return False
            if handle in self.pending:
                self.pending.pop(handle)
                try:
                    conn.unregister_object(rid)
                except Exception:
                    pass
            self.log(ev="reply", handle=handle, response=resp, uris=results.get("uris"))
            vr = {k: GLib.Variant("as", v) if k == "uris" else v for k, v in results.items()}
            inv.return_value(GLib.Variant("(ua{sv})", (resp, vr)))
            return False

        if mode == "crash":
            self.log(ev="crash", handle=handle)
            os._exit(3)
        elif mode == "hang":
            return
        elif mode == "cancel":
            done(1, {})
        elif mode == "other":
            done(2, {})
        elif mode == "dbuserror":
            self.pending.pop(handle, None)
            conn.unregister_object(rid)
            inv.return_dbus_error("org.freedesktop.DBus.Error.Failed", "fake backend failure")
        elif mode.startswith("slow:"):
            GLib.timeout_add(int(float(mode[5:]) * 1000), lambda: done(0, {"uris": [self.a.uri]}))
        elif mode.startswith("delegate:"):
            target = mode[9:]
            def cb(src, res):
                try:
                    r = src.call_finish(res)
                    resp, results = r.unpack()
                    done(resp, {"uris": results["uris"]} if "uris" in results else {})
                except Exception as e:
                    self.log(ev="delegate-failed", target=target, error=str(e))
                    done(1, {})  # modo de falha seguro: cancelar
            self.conn.call(target, "/org/freedesktop/portal/desktop", IFACE, method, params,
                           GLib.VariantType("(ua{sv})"), Gio.DBusCallFlags.NONE, -1, None, cb)
        else:
            uri = self.a.uri
            if opts.get("directory"):          # folder mode: returns the folder of --uri
                uri = uri.rsplit("/", 1)[0]
            done(0, {"uris": [uri]})

    def on_prop(self, conn, sender, path, iface, name):
        return GLib.Variant("u", self.a.version) if name == "version" else None

    def on_bus(self, conn, name):
        self.conn = conn
        info = Gio.DBusNodeInfo.new_for_xml(XML)
        conn.register_object("/org/freedesktop/portal/desktop", info.interfaces[0],
                             self.on_call, self.on_prop, None)
        self.log(ev="registered", name=name)

    def run(self):
        loop = GLib.MainLoop()
        Gio.bus_own_name(Gio.BusType.SESSION, self.a.name, Gio.BusNameOwnerFlags.NONE,
                         self.on_bus, None, lambda c, n: (self.log(ev="name-lost"), loop.quit()))
        if self.a.idle_exit:
            GLib.timeout_add_seconds(self.a.idle_exit, lambda: (self.log(ev="idle-exit"), loop.quit()))
        loop.run()


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("--name", default="org.freedesktop.impl.portal.desktop.explorerqt")
    p.add_argument("--log", required=True)
    p.add_argument("--mode-file", required=True)
    p.add_argument("--uri", default="file:///tmp/x.txt")
    p.add_argument("--version", type=int, default=1)
    p.add_argument("--idle-exit", type=int, default=0)
    p.add_argument("--min-reply-ms", type=int, default=0, help="latência mínima da resposta (corrida do Qt)")
    Backend(p.parse_args()).run()
