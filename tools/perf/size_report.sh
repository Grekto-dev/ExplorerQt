#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# (5) size and linkage: Debug installed vs Release.   usage: size_report.sh > out.txt
WT="$(cd "$(dirname "$0")/../.." && pwd)"
P8=/home/pedro/win11-explorer-qt/.state/worktrees/p8-int/.state
cd "$WT"
export LD_LIBRARY_PATH="$(bash -c "source $WT/.deps/env.sh >/dev/null 2>&1; echo \$LD_LIBRARY_PATH")"
rep() { # label binary overlay-lib
  local l=$1 b=$2 ov=$3
  echo "=== $l: $b"
  ls -l --block-size=1 "$b" | awk '{print "file bytes:", $5}'
  size -A "$b" | awk '$1 ~ /^\.(text|rodata|data|data.rel.ro|bss|eh_frame|eh_frame_hdr|rela.dyn|dynstr|dynsym|symtab|strtab|debug_info|debug_str|debug_line|debug_abbrev|debug_aranges|debug_rnglists|gcc_except_table)$/ {printf "  %-18s %10d\n", $1, $2}'
  echo "  .debug_* total: $(size -A "$b" | awk '$1 ~ /^\.debug/ {s+=$2} END {print s+0}')"
  echo "  NEEDED: $(readelf -d "$b" | grep -c NEEDED)   RUNPATH/RPATH: $(readelf -d "$b" | grep -E 'RPATH|RUNPATH' | sed 's/.*\[//; s/\]//' | head -1)"
  echo "  symbols: dynsym $(nm -D --defined-only "$b" 2>/dev/null | wc -l)   .symtab $(nm "$b" 2>/dev/null | wc -l)   (stripped if 0)"
  echo "  producer: $(readelf --debug-dump=info "$b" 2>/dev/null | grep -m1 DW_AT_producer | sed 's/.*: //' | cut -c1-230)"
  local lf=$ov/lib/libfm-qt6.so.17.0.0
  echo "  libfm-qt6.so: $(stat -c %s "$lf") bytes; producer: $(readelf --debug-dump=info "$lf" 2>/dev/null | grep -m1 DW_AT_producer | sed 's/.*: //' | cut -c1-200)"
}
rep "Debug (installed, phase8/int 33cee270)" $P8/install/bin/win11-explorer-qt $WT/.state/libfm-overlay-prefix
[ -x .state/install-release/bin/win11-explorer-qt ] && rep "Release app (-O2 -DNDEBUG, gc-sections, as-needed)" .state/install-release/bin/win11-explorer-qt $WT/.state/libfm-overlay-release
echo "=== shared libraries mapped by the app (ldd): $(ldd $P8/install/bin/win11-explorer-qt | awk '/=>/{print $3}' | wc -l) files, $(ldd $P8/install/bin/win11-explorer-qt | awk '/=>/{print $3}' | xargs -r stat -L -c %s | awk '{s+=$1} END {printf "%.1f MB", s/1e6}')"
echo "   unused direct dependencies (ldd -u): $(ldd -u $P8/install/bin/win11-explorer-qt | grep -vc 'Unused direct')"
echo "=== resources embedded (rcc sources of the Release build, uncompressed-C-array size ~ 4x payload)"
find .state/build-release/pcmanfm/.qt/rcc -name 'qrc_*.cpp' -printf '  %s %f\n' 2>/dev/null | sort -nr
echo "=== installed data"
du -sk $P8/install/share/win11-explorer-qt/translations | awk '{print "  translations dir KB:", $1}'
echo "  .qm files: $(ls $P8/install/share/win11-explorer-qt/translations/*.qm | wc -l) (pcmanfm-qt_*: $(ls $P8/install/share/win11-explorer-qt/translations/pcmanfm-qt_*.qm | wc -l), libfm-qt_*: $(ls $P8/install/share/win11-explorer-qt/translations/libfm-qt_*.qm | wc -l), qtbase_*: $(ls $P8/install/share/win11-explorer-qt/translations/qtbase_*.qm 2>/dev/null | wc -l))"
