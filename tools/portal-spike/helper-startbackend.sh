#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
# usage: startbackend.sh [MODE]  -> starts the private fake backend (log in $S/log/backend.jsonl)
T=/home/pedro/win11-explorer-qt/.state/worktrees/p8-w31-fd/tools/portal-spike
. $T/session.sh env "$S"
echo "${1:-ok}" > $S/log/mode
setsid $T/fake_filechooser_backend.py --log $S/log/backend.jsonl --mode-file $S/log/mode \
  --uri file:///tmp/portal-spike/x.txt >>$S/log/backend.out 2>&1 &
echo $! > $S/log/backend.pid
sleep 1
echo "backend pid $(cat $S/log/backend.pid)"
