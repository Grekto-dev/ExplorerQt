#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Builds the `.deps/` SDK layout that scripts/build.sh, build-libfm-overlay.sh and portable_prefix.py expect, on a clean
# Ubuntu 24.04 (the GitHub runner) provisioned ONLY with apt packages (see .github/workflows/build-deb.yml):
#   .deps/Qt/6.8.3/gcc_64   official Qt 6.8.3 binaries (aqtinstall 3.3.0, hash-pinned requirements; Ubuntu 24.04 has Qt 6.4,
#                           the project needs >= 6.6, so the package bundles Qt: docs/PACKAGING.md)
#   .deps/src/{libfm-qt,lxqt-build-tools,lxqt-menu-data}   exact upstream commits (verified after the fetch)
#   .deps/prefix            lxqt-build-tools + lxqt-menu-data installed here
#   .deps/sysroot           symlinks to the host /usr (the development files come from apt, not from extracted .debs)
#   .deps/env.sh            the environment scripts/build.sh sources (plain cmake/ninja from PATH)
# Idempotent: every step is skipped when its result is already there (the workflow caches .deps/Qt and .deps/downloads).
set -euo pipefail
repo="$(cd -- "$(dirname -- "$(readlink -f -- "${BASH_SOURCE[0]}")")/../.." && pwd)"
deps="$repo/.deps"
QT_VERSION=6.8.3
QT_ARCH=linux_gcc_64
# Archives of the Qt SDK that the build and the package use (qtbase: Core/Gui/Widgets/DBus/Network + private headers;
# qtsvg; qttools: lrelease/lupdate = Qt6LinguistTools; qttranslations: qtbase_*.qm; icu: libicu*.so.73 that the Qt binaries need).
QT_ARCHIVES=(qtbase qtsvg qttools qttranslations icu)
LXQT_BUILD_TOOLS_REV=0f56cd400d2afcb6f16d4ca88538ed716439c2c2   # tag 2.4.0
LXQT_MENU_DATA_REV=5045c6baa73036d794cd750e8b64a33f4ddf6293     # tag 2.4.0
LIBFM_QT_REV=4294f29ed314388f1f6d051ae0128320354e417a           # tag 2.4.0 (scripts/fidelity/build-libfm-overlay.sh pins the same)
jobs="${EXPLORERQT_JOBS:-$(nproc)}"
log() { printf '== setup-deps: %s\n' "$*"; }

command -v cmake >/dev/null && command -v ninja >/dev/null && command -v git >/dev/null || {
    echo "cmake, ninja and git are required (apt: cmake ninja-build git)" >&2; exit 1; }
mkdir -p "$deps/src" "$deps/downloads" "$deps/prefix"

# 1) Qt -------------------------------------------------------------------------------------------------------------
qt_root="$deps/Qt/$QT_VERSION/gcc_64"
if [[ ! -x "$qt_root/bin/lrelease" || ! -f "$qt_root/lib/libQt6Svg.so" || ! -f "$qt_root/lib/libicudata.so.73" ]]; then
    log "installing Qt $QT_VERSION with aqtinstall"
    venv="$deps/downloads/aqt-venv"
    [[ -x "$venv/bin/aqt" ]] || {
        python3 -m venv "$venv"
        "$venv/bin/pip" install --quiet --require-hashes --no-deps -r "$repo/scripts/ci/requirements-aqt.txt"; }
    ok=0
    for attempt in 1 2 3; do   # download.qt.io is the one external service with real hiccups: retry
        if "$venv/bin/aqt" install-qt linux desktop "$QT_VERSION" "$QT_ARCH" --outputdir "$deps/Qt" \
               --archives "${QT_ARCHIVES[@]}"; then ok=1; break; fi
        log "aqt attempt $attempt failed"; sleep $((attempt * 20))
    done
    ((ok)) || { echo "aqtinstall failed 3 times" >&2; exit 1; }
fi
[[ -f "$qt_root/lib/cmake/Qt6Widgets/Qt6WidgetsConfig.cmake" ]] || { echo "Qt SDK incomplete: $qt_root" >&2; exit 1; }

# 2) upstream sources at exact commits ----------------------------------------------------------------------------------
fetch_rev() {   # name url rev
    local dir="$deps/src/$1"
    if [[ -d "$dir/.git" && "$(git -C "$dir" rev-parse HEAD 2>/dev/null)" == "$3" ]]; then return 0; fi
    log "fetching $1 @ ${3:0:7}"
    rm -rf -- "$dir"; mkdir -p "$dir"
    git -C "$dir" init -q
    git -C "$dir" remote add origin "$2"
    git -C "$dir" fetch -q --depth 1 origin "$3"
    git -C "$dir" -c advice.detachedHead=false checkout -q --detach FETCH_HEAD
    [[ "$(git -C "$dir" rev-parse HEAD)" == "$3" ]] || { echo "$1: fetched commit is not $3" >&2; exit 1; }
}
fetch_rev lxqt-build-tools https://github.com/lxqt/lxqt-build-tools.git "$LXQT_BUILD_TOOLS_REV"
fetch_rev lxqt-menu-data https://github.com/lxqt/lxqt-menu-data.git "$LXQT_MENU_DATA_REV"
fetch_rev libfm-qt https://github.com/lxqt/libfm-qt.git "$LIBFM_QT_REV"

# 3) lxqt-build-tools and lxqt-menu-data into .deps/prefix (libfm-qt itself is built later, patched, by build-libfm-overlay.sh)
build_tool() {   # name extra-cmake-args...
    local name="$1"; shift
    log "building $name"
    rm -rf -- "$deps/build/$name"
    cmake -S "$deps/src/$name" -B "$deps/build/$name" -GNinja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$deps/prefix" -DCMAKE_PREFIX_PATH="$deps/prefix;$qt_root" "$@"
    cmake --build "$deps/build/$name" --parallel "$jobs"
    cmake --install "$deps/build/$name"
}
if [[ ! -d "$deps/prefix/share/cmake/lxqt2-build-tools" ]]; then
    build_tool lxqt-build-tools -DLXQT_ETC_XDG_DIR="$deps/prefix/etc/xdg"   # else its module sends menu-data to /etc/xdg (needs root)
fi
if [[ ! -d "$deps/prefix/share/desktop-directories" && ! -d "$deps/prefix/etc/xdg/menus" ]]; then
    build_tool lxqt-menu-data
fi

# 4) "sysroot": the development files are the host's (apt: libglib2.0-dev libexif-dev libmenu-cache-dev libxkbcommon-dev ...)
mkdir -p "$deps/sysroot/usr/lib"
ln -sfn /usr/include "$deps/sysroot/usr/include"
ln -sfn /usr/share "$deps/sysroot/usr/share"
ln -sfn /usr/lib/x86_64-linux-gnu "$deps/sysroot/usr/lib/x86_64-linux-gnu"

# 5) env.sh (same variables as the developer's, but plain cmake/ninja from PATH instead of uv wrappers)
cat > "$deps/env.sh" <<'ENV'
# Generated by scripts/ci/setup-deps.sh (CI flavour of .deps/env.sh)
_DEPS_ROOT="$(CDPATH= cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
export SDK_ROOT="$(dirname "$_DEPS_ROOT")"
export DEPS_ROOT="$_DEPS_ROOT"
export SDK_PREFIX="$_DEPS_ROOT/prefix"
export QT_ROOT="$_DEPS_ROOT/Qt/6.8.3/gcc_64"
export SYSROOT="$_DEPS_ROOT/sysroot"
export PATH="$SDK_PREFIX/bin:$QT_ROOT/bin:$PATH"
export CMAKE_PREFIX_PATH="$SDK_PREFIX;$QT_ROOT"
export PKG_CONFIG_PATH="$SDK_PREFIX/lib/x86_64-linux-gnu/pkgconfig:$SDK_PREFIX/lib/pkgconfig:/usr/lib/x86_64-linux-gnu/pkgconfig:/usr/share/pkgconfig"
export LD_LIBRARY_PATH="$SDK_PREFIX/lib/x86_64-linux-gnu:$SDK_PREFIX/lib:$QT_ROOT/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export NINJA_BIN="$(command -v ninja)"
export QT_PLUGIN_PATH="$QT_ROOT/plugins"
export QT_QPA_PLATFORM_PLUGIN_PATH="$QT_ROOT/plugins/platforms"
ENV
log "done: $deps"
