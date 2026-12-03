#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# tools/asan/build.sh [ninja targets...] : configure (if needed) and build the ASan+UBSan flavour (nice, -j3)
WT=${WT:-$(cd "$(dirname "$0")/../.." && pwd)}
source $WT/.state/w5a-env.sh >/dev/null 2>&1; cd $WT
[ -f .state/build-asan/build.ninja ] || tools/asan/configure.sh > .state/asan-cfg.log 2>&1 || { echo CFG FAIL; tail -20 .state/asan-cfg.log; exit 1; }
exec nice -n 10 $NJ -C .state/build-asan -j3 "$@"
