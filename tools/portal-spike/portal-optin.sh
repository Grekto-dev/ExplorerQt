#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
# portal-optin.sh — PROTÓTIPO (spike w31) do instalador opt-in do backend de portal FileChooser do ExplorerQt.
# Só escreve sob $XDG_DATA_HOME / $XDG_CONFIG_HOME (nunca /usr, nunca root). Não toca no systemd a menos que
# PORTAL_OPTIN_SYSTEMCTL=1. Use num ambiente privado para testar (ver session.sh).
#
#   portal-optin.sh status
#   portal-optin.sh install  --exec "/caminho/explorerqt --portal-backend"   # liga
#   portal-optin.sh refresh                                                   # regenera a pasta de .portal (idempotente)
#   portal-optin.sh off | on        # interruptor sem apagar arquivos (FileChooser volta ao padrão do sistema)
#   portal-optin.sh uninstall       # remove exatamente os arquivos criados
set -eu
DATA=${XDG_DATA_HOME:-$HOME/.local/share}; CONF=${XDG_CONFIG_HOME:-$HOME/.config}
NAME=org.freedesktop.impl.portal.desktop.explorerqt
DIR=$DATA/explorerqt/portal                                   # vira XDG_DESKTOP_PORTAL_DIR do xdg-desktop-portal
DROPIN=$CONF/systemd/user/xdg-desktop-portal.service.d/explorerqt.conf
SVC=$DATA/dbus-1/services/$NAME.service
STATE=$DATA/explorerqt/portal-state                           # "on" | "off" + linha Exec=
SYS=/usr/share/xdg-desktop-portal
self=$(readlink -f "$0")

restart_portal() {   # reinício do serviço DO USUÁRIO (sem root); só se o chamador pedir
  if [ "${PORTAL_OPTIN_SYSTEMCTL:-0}" = 1 ]; then
    systemctl --user daemon-reload; systemctl --user restart xdg-desktop-portal
  else echo "(não reiniciei o portal: rode  systemctl --user daemon-reload && systemctl --user restart xdg-desktop-portal)"; fi
}

refresh() {          # (re)gera a pasta: symlinks dos .portal do sistema + nosso .portal + portals.conf
  [ -f "$STATE" ] || { echo "não instalado"; return 1; }
  mkdir -p "$DIR"; find "$DIR" -maxdepth 1 -type l -delete
  for f in "$SYS"/portals/*.portal; do [ -e "$f" ] && ln -s "$f" "$DIR/$(basename "$f")"; done
  printf '[portal]\nDBusName=%s\nInterfaces=org.freedesktop.impl.portal.FileChooser;\nUseIn=none-explorerqt\n' "$NAME" > "$DIR/explorerqt.portal"
  # config = cópia da do sistema para o desktop atual + (se ligado) a linha do FileChooser. SUBSTITUI, não mescla.
  d=$(printf '%s' "${XDG_CURRENT_DESKTOP:-}" | cut -d: -f1 | tr 'A-Z' 'a-z'); src=$SYS/$d-portals.conf; [ -f "$src" ] || src=$SYS/portals.conf
  { if [ -f "$src" ]; then grep -v '^org.freedesktop.impl.portal.FileChooser=' "$src"; else echo "[preferred]"; echo "default=*"; fi
    if grep -q '^on' "$STATE"; then
      # explorerqt primeiro; o 2º item NÃO é usado em runtime pelo portal (só 1 backend por interface), mas documenta o padrão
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
    # ExecStartPre com '-' : se o ExplorerQt for desinstalado, o portal ainda sobe (falha ignorada)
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
