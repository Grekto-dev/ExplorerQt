#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
# usage: shot-during.sh PNG SECS -- cmd... : runs cmd in the background and takes a screenshot of the private Xephyr after 3 s
T=/home/pedro/win11-explorer-qt/.state/worktrees/p8-w31-fd/tools/portal-spike
. $T/session.sh env "$S"
png=$1; secs=$2; shift 3
timeout $secs "$@" >$S/log/wd.out 2>&1 &
P=$!
sleep 3
import -window root "$png"
wait $P
grep -E '^(RESULT|WATCHDOG)' $S/log/wd.out
