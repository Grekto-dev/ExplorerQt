#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# tools/asan/configure.sh : configure an AddressSanitizer+UBSan Debug build in .state/build-asan
# (same setup as a fluent Debug build; sanitizer flags only on the command line, CMakeLists untouched).
# The libfm-qt overlay is NOT instrumented (it only needs the libasan runtime that the executables load first).
set -euo pipefail
WT=${WT:-$(cd "$(dirname "$0")/../.." && pwd)}
source "$WT/.state/w5a-env.sh"
sys=$PWD/.deps/sysroot
SAN="-fsanitize=address,undefined -fno-omit-frame-pointer"
$CM -S . -B .state/build-asan -G Ninja -DCMAKE_MAKE_PROGRAM=$NJ -DCMAKE_BUILD_TYPE=Debug \
 -DCMAKE_C_FLAGS="$SAN" -DCMAKE_CXX_FLAGS="$SAN" \
 -DCMAKE_EXE_LINKER_FLAGS="$SAN" -DCMAKE_SHARED_LINKER_FLAGS="$SAN" -DCMAKE_MODULE_LINKER_FLAGS="$SAN" \
 -DCMAKE_PREFIX_PATH="$OV;$PWD/.deps/prefix;$PWD/.deps/Qt/6.8.3/gcc_64" \
 -DLIBFMQT_OVERLAY_PREFIX=$OV -DLIBFMQT_SOURCE_DIR=$OV/include/libfm-qt6 -DLIBFMQT_INCLUDE_DIR=$OV/include/libfm-qt6 \
 -DXKB_INCLUDE_DIR=$sys/usr/include -DXKB_LIBRARY=$sys/usr/lib/x86_64-linux-gnu/libxkbcommon.so \
 -DPython3_EXECUTABLE=/usr/bin/python3 -DENABLE_HEAVY_TRANSFER_TESTS=OFF
