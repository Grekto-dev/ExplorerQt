#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
# portal-optin.sh — PROTOTYPE (spike w31) of the opt-in installer of ExplorerQt's FileChooser portal backend.
# Only writes under $XDG_DATA_HOME / $XDG_CONFIG_HOME (never /usr, never root). Does not touch systemd unless
# PORTAL_OPTIN_SYSTEMCTL=1. Use it in a private environment to test (see session.sh).
#
#   portal-optin.sh status
#   portal-optin.sh install  --exec "/path/explorerqt --portal-backend"       # turn on
#   portal-optin.sh refresh                                                   # regenerate the .portal folder (idempotent)
#   portal-optin.sh off | on        # switch without deleting files (FileChooser goes back to the system default)
#   portal-optin.sh uninstall       # remove exactly the files that were created
set -eu
DATA=${XDG_DATA_HOME:-$HOME/.local/share}; CONF=${XDG_CONFIG_HOME:-$HOME/.config}
NAME=org.freedesktop.impl.portal.desktop.explorerqt
DIR=$DATA/explorerqt/portal                                   # becomes XDG_DESKTOP_PORTAL_DIR of xdg-desktop-portal
DROPIN=$CONF/systemd/user/xdg-desktop-portal.service.d/explorerqt.conf
SVC=$DATA/dbus-1/services/$NAME.service
STATE=$DATA/explorerqt/portal-state                           # "on" | "off" + Exec= line
SYS=/usr/share/xdg-desktop-portal
self=$(readlink -f "$0")

restart_portal() {   # restart of the USER's service (no root); only if the caller asks
  if [ "${PORTAL_OPTIN_SYSTEMCTL:-0}" = 1 ]; then
    systemctl --user daemon-reload; systemctl --user restart xdg-desktop-portal
  else echo "(não reiniciei o portal: rode  systemctl --user daemon-reload && systemctl --user restart xdg-desktop-portal)"; fi
}

refresh() {          # (re)generates the folder: symlinks of the system .portal files + our .portal + portals.conf
  [ -f "$STATE" ] || { echo "não instalado"; return 1; }
  mkdir -p "$DIR"; find "$DIR" -maxdepth 1 -type l -delete
  for f in "$SYS"/portals/*.portal; do [ -e "$f" ] && ln -s "$f" "$DIR/$(basename "$f")"; done
  printf '[portal]\nDBusName=%s\nInterfaces=org.freedesktop.impl.portal.FileChooser;\nUseIn=none-explorerqt\n' "$NAME" > "$DIR/explorerqt.portal"
  # config = copy of the system one for the current desktop + (if on) the FileChooser line. REPLACES, does not merge.
  d=$(printf '%s' "${XDG_CURRENT_DESKTOP:-}" | cut -d: -f1 | tr 'A-Z' 'a-z'); src=$SYS/$d-portals.conf; [ -f "$src" ] || src=$SYS/portals.conf
  { if [ -f "$src" ]; then grep -v '^org.freedesktop.impl.portal.FileChooser=' "$src"; else echo "[preferred]"; echo "default=*"; fi
    if grep -q '^on' "$STATE"; then
      # explorerqt first; the 2nd item is NOT used at runtime by the portal (only 1 backend per interface), but documents the default
      echo "org.freedesktop.impl.portal.FileChooser=explorerqt;gtk;"
    fi; } > "$DIR/portals.conf"
}

case ${1:-status} in
  install)
    shift; exec_line=; while [ $# -gt 0 ]; do case $1 in --exec) exec_line=$2; shift 2;; *) echo "arg? $1"; exit 2;; esac; done
    [ -n "$exec_line" ] || { echo "falta --exec"; exit 2; }
    mkdir -p "$DATA/explorerqt" "$(dirname "$DROPIN")" "$(dirname "$SVC")"
    printf 'on\nExec=%s\n' "$exec_line" > "$STATE"
    printf '[D-BUS Service]\nName=%s\nExec=%s\n' "$NAME" "$exec_line" > "$SVC"
    # ExecStartPre with '-': if ExplorerQt gets uninstalled, the portal still starts (failure ignored)
    printf '[Service]\nEnvironment=XDG_DESKTOP_PORTAL_DIR=%s\nExecStartPre=-%s refresh\n' "$DIR" "$self" > "$DROPIN"
    refresh; echo "instalado:"; "$0" status; restart_portal;;
  refresh) refresh;;
  off) sed -i '1s/.*/off/' "$STATE"; refresh; echo off; restart_portal;;
  on)  sed -i '1s/.*/on/'  "$STATE"; refresh; echo on;  restart_portal;;
  uninstall)
    rm -f "$SVC" "$DROPIN" "$STATE"; rm -rf "$DIR"
    for d in "$(dirname "$DROPIN")" "$CONF/systemd/user" "$CONF/systemd" "$DATA/explorerqt" "$(dirname "$SVC")"; do rmdir "$d" 2>/dev/null || true; done
    echo "removido"; restart_portal;;
  status)
    for f in "$SVC" "$DROPIN" "$STATE" "$DIR/portals.conf" "$DIR/explorerqt.portal"; do [ -e "$f" ] && echo "[x] $f" || echo "[ ] $f"; done
    [ -f "$STATE" ] && head -1 "$STATE" | sed 's/^/estado: /'
    [ -f "$DIR/portals.conf" ] && grep FileChooser "$DIR/portals.conf" || true;;
  *) sed -n 2,12p "$0"; exit 2;;
esac
