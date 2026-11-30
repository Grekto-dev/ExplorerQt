#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
repo="$(cd -- "$(dirname -- "$(readlink -f -- "${BASH_SOURCE[0]}")")/.." && pwd)"
build_type="RelWithDebInfo"
if (($#)) && [[ "$1" != --* ]]; then
    build_type="$1"
    shift
fi
usage="Usage: $0 [Debug|RelWithDebInfo|Release] [--overlay-prefix PATH] [--build-dir PATH] [--install-dir PATH] [--no-heavy-tests] [--targets LIST] [--reuse-overlay]   (Release: no heavy test, no test hooks)"
case "$build_type" in
    Debug|RelWithDebInfo|Release) ;;
    *) printf '%s\n' "$usage" >&2; exit 2 ;;
esac
# Release = "-O2 -DNDEBUG" and nothing else (no -g; the packaging step strips what is left). docs/PACKAGING.md.
# EXPLORERQT_JOBS (default 2) sets the compile parallelism of the overlay and of the app.
jobs="${EXPLORERQT_JOBS:-2}"
reuse_overlay=0
targets=""   # --targets "explorerqt tst_x ...": build only these (the quick CI); default = everything
# A Release build is a distributable build: no test hooks (the Windows-icon download hook is never shipped) and no 2 GiB
# transfer test (the overlay script runs it at its end); the other CTest entries are built and run normally.
heavy_tests=ON; test_hooks=ON
[[ "$build_type" = Release ]] && { heavy_tests=OFF; test_hooks=OFF; }
overlay_prefix="$repo/.state/libfm-overlay-prefix"
build_dir="$repo/.state/build"
install_dir="$repo/.state/install"
while (($#)); do
    case "$1" in
        --overlay-prefix)
            (($# >= 2)) || { printf '%s requires a path\n' "$1" >&2; exit 2; }
            requested_prefix="$2"
            [[ "$requested_prefix" = /* ]] || requested_prefix="$repo/$requested_prefix"
            overlay_prefix="$requested_prefix"
            shift 2 ;;
        --build-dir|--install-dir)
            (($# >= 2)) || { printf '%s requires a path\n' "$1" >&2; exit 2; }
            requested_dir="$2"
            [[ "$requested_dir" = /* ]] || requested_dir="$repo/$requested_dir"
            case "$1" in --build-dir) build_dir="$requested_dir" ;; *) install_dir="$requested_dir" ;; esac
            shift 2 ;;
        --no-heavy-tests) heavy_tests=OFF; shift ;;
        --reuse-overlay) reuse_overlay=1; shift ;;
        --targets) (($# >= 2)) || { printf '%s requires a list\n' "$1" >&2; exit 2; }; targets="$2"; shift 2 ;;
        *) printf 'Unknown option: %s\n%s\n' "$1" "$usage" >&2; exit 2 ;;
    esac
done
case "$overlay_prefix" in
    "$repo"/.state/*) ;;
    *) printf 'Overlay prefix must stay inside this worktree .state/; refusing to touch shared/system prefixes: %s\n' "$overlay_prefix" >&2; exit 2 ;;
esac
if [[ -f "$repo/.deps/env.sh" ]]; then
    # shellcheck disable=SC1091
    source "$repo/.deps/env.sh"
fi
cmake_cmd="$(command -v cmake || true)"
if [[ -z "$cmake_cmd" ]]; then
    printf 'CMake not found. Install CMake and the Qt/libfm-qt SDK; see docs/BUILDING.md.\n' >&2
    exit 1
fi
if ! command -v ninja >/dev/null 2>&1 && [[ -z "${NINJA_BIN:-}" ]]; then
    printf 'Ninja not found. Install Ninja; see docs/BUILDING.md.\n' >&2
    exit 1
fi
if [[ ! -f "$repo/CMakeLists.txt" ]]; then
    printf 'Project CMakeLists.txt is missing.\n' >&2
    exit 1
fi
python="/usr/bin/python3"
if ! "$python" -c 'import PIL, Xlib' >/dev/null 2>&1; then
    printf 'CTest suite needs a Python interpreter with Pillow and python-xlib; /usr/bin/python3 is missing one. Install those dependencies or set a checked interpreter in CMake configuration.\n' >&2
    exit 1
fi
# Validate app mutation paths too, before rebuilding the dependency.
"$python" "$repo/scripts/fidelity/overlay-preflight.py" "$repo" "$repo/.deps/src/libfm-qt" \
    "$build_dir" "$install_dir" "$overlay_prefix"
export LIBFMQT_OVERLAY_PREFIX="$overlay_prefix"
export LIBFMQT_OVERLAY_BUILD_TYPE="$build_type"
export EXPLORERQT_JOBS="$jobs"
[[ "$heavy_tests" = OFF ]] && export LIBFMQT_OVERLAY_SKIP_TESTS=1
if ((reuse_overlay)) && compgen -G "$overlay_prefix/lib/libfm-qt6.so.*.*" >/dev/null \
        && [[ -f "$overlay_prefix/include/libfm-qt6/core/filetransferjob.h" ]]; then
    printf 'Reusing the private libfm-qt overlay already built in %s (--reuse-overlay)\n' "$overlay_prefix"
else
    "$repo/scripts/fidelity/build-libfm-overlay.sh"
fi
overlay_source="$overlay_prefix/include/libfm-qt6"
if [[ ! -f "$overlay_source/core/filetransferjob.h" || ! -f "$overlay_prefix/include/libfm-qt6/fm-qt6_export.h" ]]; then
    printf 'Private libfm-qt overlay is incomplete; refusing ABI-mismatched application build.\n' >&2
    exit 1
fi
mkdir -p -- "$build_dir" "$install_dir"
# CMAKE_INSTALL_PREFIX is compiled into the binary (PCMANFM_DATA_DIR, the last-resort data path). A Release is meant to leave the
# build machine, so it is configured for the prefix the .deb installs to and merely STAGED into $install_dir (cmake --install
# --prefix): no worktree / runner path is embedded. Debug/RelWithDebInfo keep the install dir as the prefix (run.sh relies on it).
configure_prefix="$install_dir"
[[ "$build_type" = Release ]] && configure_prefix=/opt/explorerqt
if ! "$cmake_cmd" -S "$repo" -B "$build_dir" -DCMAKE_BUILD_TYPE="$build_type" \
    -DCMAKE_INSTALL_PREFIX="$configure_prefix" -DCMAKE_INSTALL_RPATH_USE_LINK_PATH=ON \
    -DCMAKE_PREFIX_PATH="$overlay_prefix;${SDK_PREFIX:-};${QT_ROOT:-}" \
    -DCMAKE_MODULE_PATH="${SDK_PREFIX:-}/share/cmake/lxqt2-build-tools/find-modules" \
    -DXKB_INCLUDE_DIR="${SYSROOT:-$repo/.deps/sysroot}/usr/include" \
    -DXKB_LIBRARY="${SYSROOT:-$repo/.deps/sysroot}/usr/lib/x86_64-linux-gnu/libxkbcommon.so" \
    -DLIBFMQT_OVERLAY_PREFIX="$overlay_prefix" -DLIBFMQT_SOURCE_DIR="$overlay_source" \
    -DLIBFMQT_INCLUDE_DIR="$overlay_prefix/include/libfm-qt6" \
    -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG" -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" \
    -DEXPLORER_TEST_HOOKS="$test_hooks" -DENABLE_HEAVY_TRANSFER_TESTS="$heavy_tests" -DPython3_EXECUTABLE="$python"; then
    printf 'CMake configuration failed. Verify the private overlay and Qt/libfm-qt SDK; see docs/BUILDING.md.\n' >&2
    exit 1
fi
# shellcheck disable=SC2086
if ! "$cmake_cmd" --build "$build_dir" --parallel "$jobs" ${targets:+--target $targets}; then
    printf 'Build failed; see docs/BUILDING.md for SDK requirements.\n' >&2
    exit 1
fi
"$cmake_cmd" --install "$build_dir" --prefix "$install_dir"
printf 'Built (%s) and installed only to %s (libfm-qt overlay: %s)\n' "$build_type" "$install_dir" "$overlay_prefix"
