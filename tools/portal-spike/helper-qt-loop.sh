#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
# usage: qt-loop.sh MODE N  : runs the Qt client N times (6 s timeout each) and counts answered vs hung
T=/home/pedro/win11-explorer-qt/.state/worktrees/p8-w31-fd/tools/portal-spike
. $T/session.sh env "$S"
ok=0; hang=0
for i in $(seq $2); do
  if timeout 6 $S/bin/qt_open_test_sdk $1 2>/dev/null | grep -q '^RESULT'; then ok=$((ok+1)); else hang=$((hang+1)); fi
done
echo "modo=$1 N=$2 respondeu=$ok travou(>6s)=$hang"
