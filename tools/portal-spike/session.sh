#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
# PRIVATE session for the portal spike. Nothing touches ~/.config, ~/.local, nor the real bus.
#   session.sh start [SCRATCH]   creates the scratch dir, a private Xephyr, a private dbus-daemon (.pid files in $S/log)
#   session.sh stop  [SCRATCH]   kills ONLY the PIDs recorded in $S/log/*.pid (by PID, never pkill)
#   . session.sh env SCRATCH     (via `source`) exports the private environment
set -u
cmd=${1:-}; S=${2:-${S:-}}
priv_env() {
  export S HOME=$S/home XDG_CONFIG_HOME=$S/cfg XDG_DATA_HOME=$S/data XDG_CACHE_HOME=$S/cache \
         XDG_RUNTIME_DIR=$S/rt TMPDIR=$S/tmp XDG_STATE_HOME=$S/state
  export XDG_DATA_DIRS=/usr/local/share:/usr/share XDG_CONFIG_DIRS=/etc/xdg
  export DBUS_SESSION_BUS_ADDRESS=unix:path=$S/rt/bus
  export DBUS_SYSTEM_BUS_ADDRESS=unix:path=$S/rt/nonexistent-system-bus   # never the real system bus
  export XDG_CURRENT_DESKTOP=${PORTAL_SPIKE_DESKTOP:-X-Cinnamon}
  unset XDG_SESSION_ID XDG_SESSION_DESKTOP XDG_SESSION_CLASS DBUS_STARTER_ADDRESS DBUS_STARTER_BUS_TYPE \
        XAUTHORITY WAYLAND_DISPLAY GTK_MODULES
  [ -f "$S/log/display" ] && export DISPLAY=$(cat "$S/log/display")
}
case $cmd in
  env) priv_env ;;
  start)
    mkdir -p "$S"/{home,cfg,data,cache,rt,tmp,state,log,bin}; chmod 700 "$S/rt"
    # nested Xephyr: DISPLAY=:0/XAUTHORITY only in the Xephyr's env; the clients use the new DISPLAY.
    rm -f "$S/log/display"
    DISPLAY=:0 XAUTHORITY=$HOME/.Xauthority setsid Xephyr "${PORTAL_SPIKE_DISPLAY:-:77}" -screen 640x480 -no-host-grab >"$S/log/xephyr.out" 2>&1 &
    echo $! > "$S/log/xephyr.pid"
    echo "${PORTAL_SPIKE_DISPLAY:-:77}" > "$S/log/display"
    sleep 1.5
    priv_env
    env -i PATH=/usr/bin:/bin HOME=$HOME XDG_CONFIG_HOME=$XDG_CONFIG_HOME XDG_DATA_HOME=$XDG_DATA_HOME \
        XDG_CACHE_HOME=$XDG_CACHE_HOME XDG_RUNTIME_DIR=$XDG_RUNTIME_DIR TMPDIR=$TMPDIR XDG_STATE_HOME=$XDG_STATE_HOME \
        XDG_DATA_DIRS=$XDG_DATA_DIRS XDG_CONFIG_DIRS=$XDG_CONFIG_DIRS XDG_CURRENT_DESKTOP=$XDG_CURRENT_DESKTOP \
        DISPLAY=$DISPLAY DBUS_SYSTEM_BUS_ADDRESS=$DBUS_SYSTEM_BUS_ADDRESS LANG=C.UTF-8 \
        ${PORTAL_SPIKE_EXTRA_ENV:-} \
        dbus-daemon --session --address=$DBUS_SESSION_BUS_ADDRESS --print-pid --fork > "$S/log/dbus.pid"
    echo "session: bus=$DBUS_SESSION_BUS_ADDRESS display=$DISPLAY dbus-pid=$(cat $S/log/dbus.pid) xephyr-pid=$(cat $S/log/xephyr.pid)"
    ;;
  stop)
    for f in "$S"/log/*.pid; do [ -f "$f" ] || continue; pid=$(cat "$f"); kill "$pid" 2>/dev/null && echo "kill $pid ($(basename $f))"; done
    ;;
esac
