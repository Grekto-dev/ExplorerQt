#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
# usage: [VAR=..] startportal.sh NAME -> (re)starts a private xdg-desktop-portal -v; log in $S/log/portal-NAME.log
. /home/pedro/win11-explorer-qt/.state/worktrees/p8-w31-fd/tools/portal-spike/session.sh env "$S"
[ -f "$S/log/portal.pid" ] && kill "$(cat $S/log/portal.pid)" 2>/dev/null; sleep 0.7
G_MESSAGES_DEBUG=all setsid /usr/libexec/xdg-desktop-portal -v -r >"$S/log/portal-$1.log" 2>&1 &
echo $! > "$S/log/portal.pid"
sleep ${WAIT:-2}; echo "portal pid $(cat "$S/log/portal.pid") log portal-$1.log"
