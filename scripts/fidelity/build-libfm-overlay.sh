#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd -P)"
cd "$ROOT"
source "$ROOT/.deps/env.sh"
SDK_SOURCE="$ROOT/.deps/src/libfm-qt"
OVERLAY_SOURCE="$ROOT/.state/overlay-source/libfm-qt"
BUILD_DIR="$ROOT/.state/libfm-overlay-build"
PREFIX="${LIBFMQT_OVERLAY_PREFIX:-$ROOT/.state/libfm-overlay-prefix}"
TEST_BUILD="$ROOT/.state/transfer-overlay-build"
# Validate ALL mutation targets before mkdir/rm/archive extraction.
# Never canonicalize away evidence of symlinks.
/usr/bin/python3 "$ROOT/scripts/fidelity/overlay-preflight.py" "$ROOT" "$SDK_SOURCE" \
    "$OVERLAY_SOURCE" "$BUILD_DIR" "$PREFIX" "$TEST_BUILD"
EXPECTED_REV="4294f29ed314388f1f6d051ae0128320354e417a"

if [[ ! -d "$SDK_SOURCE/.git" ]]; then
    echo "Missing local libfm-qt source checkout: $SDK_SOURCE" >&2
    exit 2
fi
actual_rev="$(git -C "$SDK_SOURCE" rev-parse HEAD)"
if [[ "$actual_rev" != "$EXPECTED_REV" ]]; then
    echo "Expected libfm-qt $EXPECTED_REV, got $actual_rev" >&2
    exit 2
fi

check_hash() {
    local path="$1" expected="$2" actual
    actual="$(git -C "$SDK_SOURCE" show "$EXPECTED_REV:src/$path" | sha256sum | cut -d' ' -f1)"
    if [[ "$actual" != "$expected" ]]; then
        echo "Unexpected upstream source hash for $path: $actual" >&2
        exit 2
    fi
}
check_hash fileoperation.h a90f13cc3e31d76ae173dc4b1af1897eb899c30c172a6d54576768787919e10f
check_hash fileoperation.cpp aa4b6559c24c6307acf7a0720d63c639b842e8011b5107470733f11a3dd463f4
check_hash fileoperationdialog.h 034b2de12c103c2d40ae7f3389655f9a4ef952059f431d70fbf4289beea33050
check_hash core/job.h 6e60550d8cf3770484702b17c76a01b87b862a18ba9b03e461d8419b115d3c1e
check_hash core/job.cpp e4783407320e82211b420118664e4df8bf76cbc016944df5176ac4616f6ae877
check_hash core/filetransferjob.h 600ab7c6eb2fd5cb3e42fb92f46d37875b650f1f14848b90db4ebc23e0a9bda1
check_hash core/filetransferjob.cpp 49992c168502c59958a961432de5ee1fd5b126b6d0a566dc9a9793e820b1edaa
check_hash utilities.cpp acea3dcdbcc6170d4af1647ff00bde37eb69818a7c1be23b716ff50ac2ac2531
check_hash core/untrashjob.cpp 57aae0bd1d79955e08703ef2c15dbb7c4515dd99a7b48cd9af684c42433ee08f
check_hash placesmodel.h 13b15cae27e411e2955f44749cb00f64054e4dc4cdc1609473abcdbdc325d9e3
check_hash placesmodel.cpp 2c1b8ee62a75aab8453a3284ec8ac5b54d52cb90cd75359164aba342ff91f0bb
check_hash libfmqtglobals.h 4997bfe58f1ffcccdeae40ad3c96481c4ccf97a7dfd0835e9f1c30186fad9424
check_hash core/terminal.cpp da601e59469176578f9385e8ae5d4d4edbca2aca1ba045b5b67f691876137fc7
check_hash core/archiver.cpp 709c40dd6cf13478c770442960b2c6224ed01bc59eadaf3dc488e1da4b0129a8
check_hash libfmqt.cpp 14d67a8370cae51bcac32cbe458451e8c3252293caeb7eb876a4192f8035bded
check_hash CMakeLists.txt 41d445b8294423cdfa54ea41ff6fe2953130720fe1b87a2db4f203e54f1ded54
check_hash foldermodel.h 0b01584cca6c7f1122686e8a6310d8358dc51ab7b9058f758dd77c1463e534f6
check_hash foldermodel.cpp 561ae4dba62b09271f14e017e582b40449810ae876762ff7e2598f6c35cbdcf5
check_hash core/folder.h 2150bf36510de4fc43ff5315ada701201c8ff21874931c58a67c7fe809581e06
check_hash core/folder.cpp 271b55799b99cc5f0ae97e425f3578a2caba0d267370d271af1e2fa77ceda370
check_hash core/fileinfojob.cpp 0128f22ebed485871f59970b6f2601b8188cb619e084981fad22ca973ce0ba76
check_hash core/thumbnailjob.h 2cfe12100481c5b2061104ec81c059d058e95ff088a0ac72414ea25b3d267f63
check_hash core/thumbnailjob.cpp 920e4a786f3550605efc7bd08d271f8d0a3fb5ad54e3185e35a07455602b0635
license_hash="$(git -C "$SDK_SOURCE" show "$EXPECTED_REV:LICENSE" | sha256sum | cut -d' ' -f1)"
if [[ "$license_hash" != "b3aa400aca6d2ba1f0bd03bd98d03d1fe7489a3bbb26969d72016360af8a5c9d" ]]; then
    echo "Unexpected upstream license text hash: $license_hash" >&2
    exit 2
fi

rm -rf "$OVERLAY_SOURCE" "$BUILD_DIR" "$PREFIX" "$TEST_BUILD"
mkdir -p "$OVERLAY_SOURCE"
# Only committed files from the exact pin: no ignored/untracked/dirty checkout
# files, and the original LGPL LICENSE and AUTHORS remain in the archive.
git -C "$SDK_SOURCE" archive --format=tar "$EXPECTED_REV" | tar -xf - -C "$OVERLAY_SOURCE"
# EVERY patch of patches/libfm-qt/ is applied, in name order (0001-..., 0002-...): a new patch needs no edit here.
# The count is printed so a build log shows which set the library was made from.
shopt -s nullglob
PATCHES=("$ROOT"/patches/libfm-qt/[0-9][0-9][0-9][0-9]-*.patch)
shopt -u nullglob
((${#PATCHES[@]})) || { echo "No patches in $ROOT/patches/libfm-qt" >&2; exit 2; }
for patch_file in "${PATCHES[@]}"; do
    printf 'libfm-qt patch: %s\n' "${patch_file##*/}"
    patch --directory="$OVERLAY_SOURCE" -p1 --forward < "$patch_file"
done

# Self-contained binary: no absolute build path (source, build dir, prefix, SDK headers) may stay inside the .so
# (assert/__FILE__ strings, debug info). The data directory is resolved at run time (patch 0005), never from the
# build prefix. Later -ffile-prefix-map entries win, so the narrow ones come last.
PREFIX_MAP="-ffile-prefix-map=$ROOT=worktree -ffile-prefix-map=$(readlink -f "$ROOT/.deps")=deps -ffile-prefix-map=$OVERLAY_SOURCE=libfm-qt-src -ffile-prefix-map=$BUILD_DIR=libfm-qt-build -ffile-prefix-map=$PREFIX=overlay"
# Release = "-O2 -DNDEBUG" (explicit, so it does not depend on the CMake version's default of -O3).
cmake -S "$OVERLAY_SOURCE" -B "$BUILD_DIR" -GNinja \
    -DCMAKE_C_FLAGS="$PREFIX_MAP" -DCMAKE_CXX_FLAGS="$PREFIX_MAP" \
    -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" \
    -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
    -DCMAKE_BUILD_TYPE="${LIBFMQT_OVERLAY_BUILD_TYPE:-Debug}" \
    -DCMAKE_INSTALL_PREFIX="$PREFIX" \
    -DCMAKE_PREFIX_PATH="$PREFIX;$SDK_PREFIX;$QT_ROOT" \
    -DCMAKE_MODULE_PATH="$SDK_PREFIX/share/cmake/lxqt2-build-tools/find-modules" \
    -DXKB_INCLUDE_DIR="$SYSROOT/usr/include" \
    -DXKB_LIBRARY="$SYSROOT/usr/lib/x86_64-linux-gnu/libxkbcommon.so"
cmake --build "$BUILD_DIR" --parallel "${EXPLORERQT_JOBS:-2}"
cmake --install "$BUILD_DIR"

# The heavy transfer test below (2 GiB of files) is a development check, not part of a release build.
if [[ "${LIBFMQT_OVERLAY_SKIP_TESTS:-0}" = 1 ]]; then
    printf 'Private libfm-qt overlay installed in %s (tests skipped)\n' "$PREFIX"
    exit 0
fi

cmake -S "$ROOT/tests/transfer" -B "$TEST_BUILD" \
    -DCMAKE_PREFIX_PATH="$PREFIX;$SDK_PREFIX;$QT_ROOT" \
    -DLIBFMQT_OVERLAY_PREFIX="$PREFIX" \
    -DCMAKE_PROJECT_transfer-controller-tests_INCLUDE="$ROOT/cmake/PrivateLibfm.cmake" \
    -DLIBFMQT_SOURCE_DIR="$PREFIX/include/libfm-qt6" \
    -DLIBFMQT_INCLUDE_DIR="$PREFIX/include/libfm-qt6"
cmake --build "$TEST_BUILD" --parallel 2
LD_LIBRARY_PATH="$PREFIX/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
    QT_QPA_PLATFORM=offscreen "$TEST_BUILD/tst_explorertransfercontroller"
