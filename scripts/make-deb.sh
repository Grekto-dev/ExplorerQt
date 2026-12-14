#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build a .deb from a prefix made by make-portable-prefix.sh. Nothing is installed;
# the package carries /opt/explorerqt, a /usr/bin link, desktop entry, icon, the
# license documents and a Debian copyright file. Target: Ubuntu 24.04 / Linux Mint 22.
set -euo pipefail
repo="$(cd -- "$(dirname -- "$(readlink -f -- "${BASH_SOURCE[0]}")")/.." && pwd)"
# Single version authority: EXPLORERQT_VERSION in CMakeLists.txt (what About and --version show, e.g. 0.2.0-preview.1).
# Debian spells a pre-release with a tilde (0.2.0~preview.1 sorts BEFORE 0.2.0; "-" would start the Debian revision).
# DEB_EPOCH keeps the fork's package above the 2.4.1-based packages that earlier revisions of this script produced (see docs/INSTALL.md).
DEB_EPOCH=1
fork_version="$(sed -n 's/^set(EXPLORERQT_VERSION "\([^"]*\)").*$/\1/p' "$repo/CMakeLists.txt")"
[[ "$fork_version" =~ ^[0-9]+(\.[0-9]+)*(-[A-Za-z0-9.]+)?$ ]] || { printf 'Cannot derive the fork version from %s/CMakeLists.txt: %q\n' "$repo" "$fork_version" >&2; exit 1; }
tilde="~"  # a literal ~ inside ${//} would be tilde-expanded to $HOME
version="$DEB_EPOCH:${fork_version/-/$tilde}"
prefix="" out="$repo/.state/deb" strip_debug=0
while (($#)); do
    case "$1" in
        --prefix) (($# >= 2)) || { echo "--prefix needs a directory" >&2; exit 2; }; prefix="$2"; shift 2 ;;
        --out) (($# >= 2)) || { echo "--out needs a directory" >&2; exit 2; }; out="$2"; shift 2 ;;
        --version) (($# >= 2)) || { echo "--version needs a value" >&2; exit 2; }; version="$2"; shift 2 ;;
        --without-debug) strip_debug=1; shift ;;
        -h|--help) printf 'Usage: %s --prefix PREFIX [--out DIR] [--version V] [--without-debug]\n' "$0"; exit 0 ;;
        *) printf 'Unknown option: %s\n' "$1" >&2; exit 2 ;;
    esac
done
[[ "$version" =~ ^([0-9]+:)?[0-9][A-Za-z0-9.+~-]*$ ]] || { printf 'Invalid Debian version: %q\n' "$version" >&2; exit 2; }
[[ -x "$prefix/bin/explorerqt" && -f "$prefix/share/explorerqt/explorerqt.desktop.in" ]] || {
    printf 'Not a prefix from make-portable-prefix.sh: %s\n' "$prefix" >&2; exit 1; }
docs="$prefix/share/doc/explorerqt"
# the FileChooser portal backend (opt-in by the user; the package only carries it, two inert data files and the rootless script)
[[ -x "$prefix/libexec/explorerqt-portal" ]] || { printf 'The prefix lacks libexec/explorerqt-portal (the portal backend): rebuild the prefix with make-portable-prefix.sh\n' >&2; exit 1; }
portal_src="$prefix/share/explorerqt/portal"
for f in explorerqt.portal org.freedesktop.impl.portal.desktop.explorerqt.service.in portal-system-files.sh; do
    [[ -s "$portal_src/$f" ]] || { printf 'The prefix lacks share/explorerqt/portal/%s: rebuild the prefix with make-portable-prefix.sh\n' "$f" >&2; exit 1; }
done
[[ -x "$portal_src/portal-system-files.sh" ]] || { printf 'share/explorerqt/portal/portal-system-files.sh of the prefix is not executable: rebuild the prefix with make-portable-prefix.sh\n' >&2; exit 1; }
for d in LICENSE LICENSE.libfm-qt.LGPL-2.1 LICENSE.Qt-LGPL-3.0 LICENSE.Qt-GPL-3.0 LICENSE.ICU LICENSE.Fluent-MIT LICENSE.Selawik-OFL LICENSE.Qt-translations-BSD-3-Clause THIRD_PARTY_NOTICES.md; do
    [[ -s "$docs/$d" ]] || { printf 'The prefix lacks the license document %s (redistributing Qt/ICU without it is not allowed); rebuild the prefix\n' "$d" >&2; exit 1; }
done
# The prefix may be old or hand-edited: re-impose the pinned ICU text (same constant the assembler checks).
icu_sha="$(/usr/bin/python3 -c 'import sys; sys.path.insert(0, sys.argv[1]); import pkg_licenses; print(pkg_licenses.ICU_LICENSE_SHA256)' "$repo/scripts")" \
    || { echo "cannot read pkg_licenses.ICU_LICENSE_SHA256" >&2; exit 1; }
[[ "$(sha256sum -- "$docs/LICENSE.ICU" | cut -d' ' -f1)" == "$icu_sha" ]] || {
    printf 'LICENSE.ICU in the prefix is not the pinned ICU 73.2 text (sha256 %s); rebuild the prefix with make-portable-prefix.sh\n' "$icu_sha" >&2; exit 1; }
fluent_sha="$(/usr/bin/python3 -c 'import sys; sys.path.insert(0, sys.argv[1]); import pkg_licenses; print(pkg_licenses.FLUENT_LICENSE_SHA256)' "$repo/scripts")" \
    || { echo "cannot read pkg_licenses.FLUENT_LICENSE_SHA256" >&2; exit 1; }
[[ "$(sha256sum -- "$docs/LICENSE.Fluent-MIT" | cut -d' ' -f1)" == "$fluent_sha" ]] || {
    printf 'LICENSE.Fluent-MIT in the prefix is not the pinned Fluent UI System Icons MIT text (sha256 %s); rebuild the prefix with make-portable-prefix.sh\n' "$fluent_sha" >&2; exit 1; }
selawik_sha="$(/usr/bin/python3 -c 'import sys; sys.path.insert(0, sys.argv[1]); import pkg_licenses; print(pkg_licenses.SELAWIK_LICENSE_SHA256)' "$repo/scripts")" \
    || { echo "cannot read pkg_licenses.SELAWIK_LICENSE_SHA256" >&2; exit 1; }
[[ "$(sha256sum -- "$docs/LICENSE.Selawik-OFL" | cut -d' ' -f1)" == "$selawik_sha" ]] || {
    printf 'LICENSE.Selawik-OFL in the prefix is not the pinned Selawik OFL 1.1 text (sha256 %s); rebuild the prefix with make-portable-prefix.sh\n' "$selawik_sha" >&2; exit 1; }
reqs="$(/usr/bin/python3 "$repo/scripts/elf_requirements.py" "$prefix")" || { echo "cannot derive minimum glibc/libstdc++ from the ELF files" >&2; exit 1; }
glibc_min="$(sed -n 's/.*glibc=\([0-9.]*\).*/\1/p' <<<"$reqs")"
gcc_min="$(sed -n 's/.*libstdcxx_pkg=\([0-9.]*\)$/\1/p' <<<"$reqs")"
libc_dep="libc6${glibc_min:+ (>= $glibc_min)}"
cxx_dep="libstdc++6${gcc_min:+ (>= $gcc_min)}"
command -v dpkg-deb >/dev/null || { echo "dpkg-deb not found" >&2; exit 1; }
stage="$(mktemp -d)"
trap 'rm -rf -- "$stage"' EXIT
dest=/opt/explorerqt
mkdir -p "$stage/DEBIAN" "$stage/opt" "$stage/usr/bin" "$stage/usr/share/applications" \
    "$stage/usr/share/icons/hicolor/scalable/apps" "$stage/usr/share/man/man1" \
    "$stage/usr/share/xdg-desktop-portal/portals" "$stage/usr/share/dbus-1/services" "$out"
cp -a -- "$prefix" "$stage/opt/explorerqt"
rm -f -- "$stage/opt/explorerqt/.explorerqt-prefix"
((strip_debug)) && rm -rf -- "$stage/opt/explorerqt/lib/debug"
# libmenu-cache3 (Depends) provides the library and a matching menu-cached path; the bundled copy hardcodes /usr/lib/menu-cache.
rm -f -- "$stage/opt/explorerqt/lib/libmenu-cache.so.3"
ln -s "$dest/bin/explorerqt" "$stage/usr/bin/explorerqt"
/usr/bin/python3 "$repo/scripts/render_desktop.py" "$prefix/share/explorerqt/explorerqt.desktop.in" "$dest/bin" \
    > "$stage/usr/share/applications/explorerqt.desktop"
mkdir -p "$stage/usr/share/doc/explorerqt"
cp -- "$docs"/* "$stage/usr/share/doc/explorerqt/"
rm -f -- "$stage/usr/share/doc/explorerqt/copyright.libmenu-cache3"  # that library is not shipped in the .deb
rm -rf -- "$stage/opt/explorerqt/share/doc"
# Portal backend data: INERT. xdg-desktop-portal only picks a backend named in a portals.conf, and no portals.conf is shipped: the user's
# opt-in (`explorerqt-portal --enable`) writes ~/.config/xdg-desktop-portal/portals.conf. No maintainer script, nothing in /etc.
cp -- "$portal_src/explorerqt.portal" "$stage/usr/share/xdg-desktop-portal/portals/explorerqt.portal"
sed "s#@PREFIX@#$dest#g" "$portal_src/org.freedesktop.impl.portal.desktop.explorerqt.service.in" \
    > "$stage/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"
! grep -q '@[A-Z_]*@' "$stage/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service" || { echo "unexpanded @VARIABLE@ in the portal .service" >&2; exit 1; }
# share/explorerqt/portal STAYS under /opt/explorerqt (script + the two templates): `install-stable.sh --from-deb` unpacks only /opt/explorerqt, and the
# Preferences page ("other applications") looks for <prefix>/share/explorerqt/portal/portal-system-files.sh to show the sudo command of the rootless copy.
ln -s /usr/share/doc/explorerqt "$stage/opt/explorerqt/share/doc"
cp -- "$repo/packaging/debian-copyright" "$stage/usr/share/doc/explorerqt/copyright"
cp -- "$prefix/share/icons/hicolor/scalable/apps/explorerqt.svg" "$stage/usr/share/icons/hicolor/scalable/apps/"
# Man page: the same template CMake renders into the build tree (@VAR@ substitution), gzip -9n (reproducible).
sed -e 's/@CMAKE_PROJECT_NAME@/explorerqt/g' -e "s/@EXPLORERQT_VERSION@/$fork_version/g" "$repo/explorerqt.1.in" \
    | gzip -9n > "$stage/usr/share/man/man1/explorerqt.1.gz"
! grep -q '@[A-Z_]*@' < <(gzip -dc "$stage/usr/share/man/man1/explorerqt.1.gz") || { echo "explorerqt.1.in has an unexpanded @VARIABLE@" >&2; exit 1; }
size_kb="$(du -sk "$stage/opt" | cut -f1)"
# Explicit Depends: the private libs are not known to dpkg, so SHLIBDEPS cannot be used.
# tests/test_user_packaging.py (test_depends_cover_every_system_library...) derives the required set from the
# shipped ELFs (NEEDED -> ldconfig -> dpkg -S -> apt-cache depends --recurse); libOpenGL.so.0 (libfm-qt6) and
# libgssapi_krb5.so.2 (Qt6Network) are NOT pulled in by libgl1/libegl1 etc., hence libopengl0 and libgssapi-krb5-2.
cat > "$stage/DEBIAN/control" <<CONTROL
Package: explorerqt
Version: $version
Architecture: amd64
Maintainer: Grekto-dev <noreply@invalid>
Homepage: https://github.com/Grekto-dev/ExplorerQt
Section: utils
Priority: optional
Installed-Size: $size_kb
Depends: $libc_dep, $cxx_dep, libglib2.0-0t64 (>= 2.80), libmenu-cache3, libexif12, libxcb-cursor0, libxkbcommon-x11-0, libxkbcommon0, libx11-xcb1, libxcb-icccm4, libxcb-image0, libxcb-keysyms1, libxcb-render-util0, libxcb-shape0, libxcb-sync1, libxcb-xfixes0, libxcb-xinerama0, libxcb-randr0, libxcb-xkb1, libgl1, libegl1, libopengl0, libgssapi-krb5-2, libfontconfig1, libfreetype6, libharfbuzz0b, libpng16-16t64, zlib1g, libdbus-1-3
Recommends: libgtk-3-0t64, libjpeg-turbo8, gvfs, zip, poppler-utils
Suggests: ffmpeg
Replaces: win11-explorer-qt
Conflicts: win11-explorer-qt
Description: Native file manager with the Windows 11 Explorer interface (derived from PCManFM-Qt)
 ExplorerQt is an independent project, not affiliated with Microsoft.
 Bundles Qt 6.8 and a patched libfm-qt under /opt/explorerqt.
 Does not register itself as default file manager, MIME handler or autostart.
 Ships an optional, inactive backend for the desktop file-chooser portal; it is used only after the user turns it on.
CONTROL
(cd "$stage" && find opt usr -type f -print0 | sort -z | xargs -0 md5sum > DEBIAN/md5sums)
chmod -R u+rwX,go+rX,go-w,a-s,-t "$stage"
find "$stage" -type d -exec chmod 755 {} +
chmod 755 "$stage/DEBIAN"
dpkg-deb --root-owner-group -Zgzip -z6 --build "$stage" "$out/explorerqt_${version#*:}_amd64.deb" >/dev/null
printf 'built %s\n' "$out/explorerqt_${version#*:}_amd64.deb"
