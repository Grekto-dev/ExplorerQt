#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
# uso: mon.sh SEGUNDOS ARQUIVO -- comando...   : roda o comando com `dbus-monitor` do barramento PRIVADO em paralelo
T=/home/pedro/win11-explorer-qt/.state/worktrees/p8-w31-fd/tools/portal-spike
. $T/session.sh env "$S"
secs=$1; out=$2; shift 3
timeout $secs dbus-monitor --session >"$out" 2>&1 &
MP=$!
sleep 0.7
"$@"
echo "cmd exit=$?"
sleep 0.5
kill $MP 2>/dev/null
