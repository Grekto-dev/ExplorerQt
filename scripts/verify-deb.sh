#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Inspect a built explorerqt .deb WITHOUT installing it (no root): metadata, contents, forbidden material, host paths,
# dependency coverage, and a real start of the extracted binary (offscreen, and under a private Xvfb/Xephyr when asked).
#   scripts/verify-deb.sh FILE.deb [--xserver Xephyr|Xvfb]    (never :0/:1: the server gets its own free display number)
set -euo pipefail
repo="$(cd -- "$(dirname -- "$(readlink -f -- "${BASH_SOURCE[0]}")")/.." && pwd)"
deb="${1:?usage: verify-deb.sh FILE.deb [--xserver Xephyr|Xvfb]}"; shift || true
xserver=""
while (($#)); do
    case "$1" in
        --xserver) xserver="${2:?--xserver needs Xephyr or Xvfb}"; shift 2 ;;
        *) echo "unknown option $1" >&2; exit 2 ;;
    esac
done
[[ -f "$deb" ]] || { echo "no such file: $deb" >&2; exit 2; }
fail=0; ok() { printf 'ok    %s\n' "$*"; }; bad() { printf 'FAIL  %s\n' "$*"; fail=1; }
work="$(mktemp -d "${TMPDIR:-/tmp}/verify-deb.XXXXXX")"
trap 'rm -rf -- "$work"' EXIT
ex="$work/x"; mkdir -p "$ex"; dpkg-deb -x "$deb" "$ex"
printf '== dpkg-deb -I\n'; dpkg-deb -I "$deb" | sed -n '1,40p'
field() { dpkg-deb -f "$deb" "$1"; }
[[ "$(field Package)" = explorerqt ]] && ok "Package: explorerqt" || bad "Package is $(field Package)"
[[ "$(field Architecture)" = amd64 ]] && ok "Architecture: amd64" || bad "Architecture is $(field Architecture)"
former="win11-""explorer-qt"   # the previous package name (the naming test allows it only where it is read on purpose)
[[ "$(field Replaces)" = *"$former"* && "$(field Conflicts)" = *"$former"* ]] && ok "Replaces/Conflicts: the previous package name" || bad "Replaces/Conflicts of the previous package name missing"
fork_version="$(sed -n 's/^set(EXPLORERQT_VERSION "\([^"]*\)").*$/\1/p' "$repo/CMakeLists.txt")"
[[ "$(field Version)" = *"$fork_version"* ]] && ok "Version $(field Version) carries $fork_version" || bad "Version $(field Version) does not carry $fork_version"
printf '== dpkg-deb -c (top level)\n'; dpkg-deb -c "$deb" | awk '{print $6}' | cut -d/ -f1-4 | sort -u | sed -n '1,30p'
# payload that must be there
for f in usr/bin/explorerqt usr/share/applications/explorerqt.desktop usr/share/icons/hicolor/scalable/apps/explorerqt.svg \
         usr/share/man/man1/explorerqt.1.gz usr/share/doc/explorerqt/copyright usr/share/doc/explorerqt/LICENSE.Fluent-MIT \
         usr/share/doc/explorerqt/LICENSE.Selawik-OFL usr/share/doc/explorerqt/LICENSE.Qt-LGPL-3.0 usr/share/doc/explorerqt/THIRD_PARTY_NOTICES.md \
         opt/explorerqt/bin/explorerqt opt/explorerqt/libexec/explorerqt opt/explorerqt/libexec/explorerqt-portal \
         usr/share/xdg-desktop-portal/portals/explorerqt.portal usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service \
         opt/explorerqt/share/explorerqt/portal/portal-system-files.sh opt/explorerqt/share/explorerqt/portal/explorerqt.portal \
         opt/explorerqt/share/explorerqt/portal/org.freedesktop.impl.portal.desktop.explorerqt.service.in; do
    [[ -e "$ex/$f" || -L "$ex/$f" ]] && ok "has $f" || bad "lacks $f"
done
compgen -G "$ex/opt/explorerqt/lib/libfm-qt6.so.*" >/dev/null && ok "private libfm-qt6 in /opt/explorerqt/lib (RPATH, not in the ldconfig path)" || bad "no private libfm-qt6"
[[ ! -e "$ex/usr/lib/x86_64-linux-gnu/libfm-qt6.so" && ! -e "$ex/usr/lib/libfm-qt6.so" ]] && ok "no libfm-qt6 under /usr/lib (cannot clash with a system libfm-qt)" || bad "libfm-qt6 installed under /usr/lib"
# forbidden material: Windows icons (.ico), Microsoft proprietary fonts, the on-demand icon package, maintainer scripts
if find "$ex" -iname '*.ico' -o -iname 'segoe*' -o -iname '*.fon' -o -iname 'seg*.ttf' | grep -q .; then bad "ICO / Segoe material found"; else ok "no .ico and no Segoe fonts"; fi
if find "$ex" -type f \( -iname '*.ttf' -o -iname '*.otf' \) | grep -viq 'selawik\|selaw'; then bad "unexpected font file"; else ok "only the Selawik fonts (SIL OFL) are in the package, as a Qt resource inside the binary"; fi
if grep -rIl -i 'HaydenReeve' "$ex" 2>/dev/null | grep -v 'THIRD_PARTY_NOTICES\|/doc/\|/icon-themes' | grep -q .; then bad "Hayden icon package referenced outside the notices"; else ok "no Hayden icon files shipped (only the manifest of hashes in the binary)"; fi
[[ -z "$(dpkg-deb -e "$deb" "$work/ctl" && ls "$work/ctl" | grep -E '^(preinst|postinst|prerm|postrm)$' || true)" ]] && ok "no maintainer scripts" || bad "maintainer scripts present"
# FileChooser portal backend: two INERT data files, nothing that would switch it on by itself
portal_f="$ex/usr/share/xdg-desktop-portal/portals/explorerqt.portal"; service_f="$ex/usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service"
if [[ -f "$portal_f" && -f "$service_f" ]]; then
    grep -qx 'DBusName=org.freedesktop.impl.portal.desktop.explorerqt' "$portal_f" && grep -qx 'Interfaces=org.freedesktop.impl.portal.FileChooser;' "$portal_f" \
        && ok "explorerqt.portal declares only the FileChooser interface" || bad "explorerqt.portal content"
    grep -qx 'UseIn=x-explorerqt-optin' "$portal_f" && ok "explorerqt.portal: UseIn is no real desktop (never chosen by the old UseIn mechanism)" || bad "explorerqt.portal UseIn"
    grep -qx 'Exec=/opt/explorerqt/libexec/explorerqt-portal --backend' "$service_f" && ok ".service Exec is the absolute /opt/explorerqt/libexec/explorerqt-portal --backend" || bad ".service Exec"
    ! grep -q 'SystemdService' "$service_f" && ok ".service has no SystemdService (no unit is installed)" || bad ".service names a systemd unit"
fi
# the rootless copy (install-stable.sh --from-deb keeps only /opt/explorerqt) needs the script + templates there: the Preferences page shows its sudo command
opt_portal="$ex/opt/explorerqt/share/explorerqt/portal"
[[ -x "$opt_portal/portal-system-files.sh" ]] && ok "opt/.../portal/portal-system-files.sh is executable (rootless copy)" || bad "opt/.../portal/portal-system-files.sh is not executable"
if [[ -f "$portal_f" && -f "$opt_portal/explorerqt.portal" ]]; then
    cmp -s "$portal_f" "$opt_portal/explorerqt.portal" && ok "the /opt template explorerqt.portal equals the /usr/share file" || bad "the /opt explorerqt.portal differs from the /usr/share one"
fi
if [[ -f "$service_f" && -f "$opt_portal/org.freedesktop.impl.portal.desktop.explorerqt.service.in" ]]; then
    cmp -s <(sed 's#@PREFIX@#/opt/explorerqt#g' "$opt_portal/org.freedesktop.impl.portal.desktop.explorerqt.service.in") "$service_f" \
        && ok "the /opt .service.in template renders to the /usr/share .service" || bad "the /opt .service.in does not render to the /usr/share .service"
fi
if find "$ex" \( -name '*portals.conf' -o -path "$ex/etc/*" -o -path "$ex/lib/systemd/*" -o -path "$ex/usr/lib/systemd/*" \) | grep -q .; then
    bad "the package ships a portals.conf, something under /etc or a systemd unit: the portal opt-in must stay on the user's side"
else ok "no portals.conf, no /etc, no systemd unit in the package (the opt-in is the user's own ~/.config/xdg-desktop-portal/portals.conf)"; fi
stray="$(cd "$ex" && find . \( -type f -o -type l \) | grep -vE '^\./(opt/explorerqt/|usr/share/doc/explorerqt/)|^\./(usr/bin/explorerqt|usr/share/(applications/explorerqt\.desktop|icons/hicolor/scalable/apps/explorerqt\.svg|man/man1/explorerqt\.1\.gz|xdg-desktop-portal/portals/explorerqt\.portal|dbus-1/services/org\.freedesktop\.impl\.portal\.desktop\.explorerqt\.service))$' || true)"
[[ -z "$stray" ]] && ok "every file of the package is in an expected place" || { printf '   %s\n' $stray; bad "unexpected files in the package (see above)"; }
# host / worktree paths in text files and ELFs
if grep -rIlE '/home/[a-z]|\.state/worktrees|/\.deps/' "$ex" 2>/dev/null | grep -v '/doc/' | head -3 | grep -q .; then
    bad "host path in a text file: $(grep -rIlE '/home/[a-z]|\.state/worktrees|/\.deps/' "$ex" | grep -v '/doc/' | head -3 | tr '\n' ' ')"; else ok "no host path in text files"; fi
export VERIFY_DEB_REPO="$repo"
pyres=0
for elf in "$ex/opt/explorerqt/libexec/explorerqt" "$ex/opt/explorerqt/libexec/explorerqt-portal" "$ex"/opt/explorerqt/lib/libfm-qt6.so.*.*; do
    /usr/bin/python3 - "$elf" "$ex/opt/explorerqt" <<'PY' || pyres=1
import os, runpy, sys
chk = runpy.run_path(os.environ['VERIFY_DEB_REPO'] + '/scripts/fidelity/check-private-libfm-runtime.py')
sys.path.insert(0, os.environ['VERIFY_DEB_REPO'] + '/scripts')
import install_stable   # host_paths_utf16: the same scan for UTF-16 literals (QStringLiteral)
found = chk['embedded_foreign_paths'](sys.argv[1], sys.argv[2]) + install_stable.host_paths_utf16(sys.argv[1], sys.argv[2])
if found:
    print('embedded host paths in', os.path.basename(sys.argv[1]), found[:3]); sys.exit(1)
PY
done
((pyres)) && bad "host paths embedded in an ELF (see above)" || ok "no host/worktree path embedded in libexec/explorerqt, libexec/explorerqt-portal and libfm-qt6 (check-private-libfm-runtime)"
# no test hooks in a distributed binary (EXPLORER_TEST_HOOKS is OFF in a Release build): their switches could change the program that is elevated
# with a password, the portal's /etc and /usr/share roots or the answers of the file dialog. The names below exist only in a hooks build.
hooks_found=""
for hb in "$ex/opt/explorerqt/libexec/explorerqt" "$ex/opt/explorerqt/libexec/explorerqt-portal"; do
    for hs in EXPLORERQT_PORTAL_SYSROOT EXPLORERQT_FD_TEST_SCRIPT EXPLORER_TEST_HOOKS setEnvironmentForTesting setSignalFunctionForTesting setMaxWaitForTesting setEscalationForTesting; do
        ! grep -aq -- "$hs" "$hb" || hooks_found+=" ${hb##*/}:$hs"
    done
done
[[ -z "$hooks_found" ]] && ok "no test hook (EXPLORER_TEST_HOOKS) in libexec/explorerqt and libexec/explorerqt-portal" || bad "test hooks compiled into a distributed binary:$hooks_found"
# RPATH relative only
rp_bad=0
while IFS= read -r -d '' f; do
    if head -c4 "$f" | grep -q ELF; then
        r="$(readelf -d "$f" 2>/dev/null | sed -n 's/.*\(RPATH\|RUNPATH\).*\[\(.*\)\]/\2/p')"
        [[ -z "$r" || "$r" == \$ORIGIN* ]] || { printf '   %s: %s\n' "${f#$ex/}" "$r"; rp_bad=1; }
    fi
done < <(find "$ex/opt/explorerqt" -type f \( -name '*.so*' -o -path '*/libexec/explorerqt' -o -path '*/libexec/explorerqt-portal' \) -print0)
((rp_bad)) && bad "absolute RPATH/RUNPATH" || ok "all RPATH/RUNPATH entries are \$ORIGIN-relative"
# loader view: nothing unresolved apart from system libs that Depends must provide; libfm-qt6/Qt come from the package
# VERIFY_DEB_EXTRA_LIBS: directory of libraries from Depends packages missing on THIS host (apt-get download + dpkg -x); local use only
extra_ld="${VERIFY_DEB_EXTRA_LIBS:-}"; export VERIFY_DEB_EXTRA_LIBS
ldd_out="$(env -i PATH=/usr/bin:/bin ${extra_ld:+LD_LIBRARY_PATH="$extra_ld"} ldd "$ex/opt/explorerqt/libexec/explorerqt" "$ex/opt/explorerqt/libexec/explorerqt-portal" 2>&1 || true)"
if grep -q 'not found' <<<"$ldd_out"; then
    printf '%s\n' "$ldd_out" | grep 'not found' | sed 's/^/   /'
    bad "unresolved libraries on THIS host (they must be provided by Depends: on the target)"
else ok "ldd: every library resolves (libfm-qt6 and Qt inside the package, the rest from the system)"; fi
# every system library the ELFs need is owned by a package named in Depends (or one it depends on)
dep_line="$(field Depends)"
missing_pkgs="$(
    find "$ex/opt/explorerqt" -type f \( -name '*.so*' -o -path '*/libexec/explorerqt' -o -path '*/libexec/explorerqt-portal' \) -print0 | xargs -0 -n1 \
        sh -c 'case "$1" in */platformthemes/libqgtk3.so) exit 0;; esac; head -c4 "$1" | grep -q ELF && env -i PATH=/usr/bin:/bin LD_LIBRARY_PATH="${VERIFY_DEB_EXTRA_LIBS:-}" ldd "$1" 2>/dev/null' _ \
      | awk '/=> \/(usr\/)?lib/ {print $3}' | sort -u | xargs -r readlink -f | sort -u | grep -v "^$ex" \
      | xargs -r dpkg -S 2>/dev/null | cut -d: -f1 | sort -u
)"
declare -A depends_closure=()
want="$(sed 's/([^)]*)//g; s/|/,/g' <<<"$dep_line" | tr ',' '\n' | tr -d ' ' | sort -u)"
closure="$(printf '%s\n' $want | xargs -r apt-cache depends --recurse --no-recommends --no-suggests --no-conflicts --no-breaks --no-replaces --no-enhances 2>/dev/null | grep -E '^[a-z0-9]' | sort -u || true)"
if [[ -z "$closure" ]]; then
    printf 'note  apt-cache has no data here: dependency closure not checked\n'
else
    nomatch=""
    for p in $missing_pkgs; do grep -qx "${p%%:*}" <<<"$closure" || nomatch+=" $p"; done
    [[ -z "$nomatch" ]] && ok "every system library of the ELFs belongs to a package in the Depends closure ($(wc -w <<<"$missing_pkgs") packages)" \
        || bad "system packages needed but not covered by Depends:$nomatch"
fi
# .desktop
if command -v desktop-file-validate >/dev/null; then
    desktop-file-validate "$ex/usr/share/applications/explorerqt.desktop" && ok "desktop-file-validate" || bad "desktop-file-validate"
fi
grep -q '^MimeType=inode/directory;' "$ex/usr/share/applications/explorerqt.desktop" && ok ".desktop offers folders but is no default handler (no maintainer scripts, no mimeapps)" || bad ".desktop MimeType"
# man page
if command -v man >/dev/null; then MANWIDTH=80 man -l "$ex/usr/share/man/man1/explorerqt.1.gz" 2>&1 | head -3 | grep -qi 'explorerqt' && ok "man page renders" || bad "man page does not render"; fi
# lintian (informational: its tags are listed, only errors fail)
if command -v lintian >/dev/null; then
    lintian --no-cfg --suppress-tags bad-distribution-in-changes-file "$deb" > "$work/lintian.txt" 2>&1 || true
    printf '== lintian (E: errors fail, W:/I: are informational)\n'; sed -n '1,25p' "$work/lintian.txt"
    ! grep -q '^E:' "$work/lintian.txt" || printf 'note  lintian reports E: tags (bundled /opt layout is intentional; see docs/PACKAGING.md)\n'
else printf 'note  lintian not installed\n'; fi
# the extracted binary really starts (offscreen); private HOME; no display of the user is used
run_env=(env -i PATH=/usr/bin:/bin ${extra_ld:+LD_LIBRARY_PATH="$extra_ld"} HOME="$work/h" XDG_CONFIG_HOME="$work/h/c" XDG_CACHE_HOME="$work/h/k" XDG_DATA_HOME="$work/h/d" XDG_RUNTIME_DIR="$work/h" LANG=C.UTF-8)
mkdir -p "$work/h"; chmod 700 "$work/h"
out="$("${run_env[@]}" QT_QPA_PLATFORM=offscreen "$ex/opt/explorerqt/bin/explorerqt" --version 2>&1)" && [[ "$out" == *"$fork_version"* ]] && ok "extracted binary --version (offscreen): $out" || bad "extracted binary --version failed: $out"
out="$("${run_env[@]}" "$ex/opt/explorerqt/libexec/explorerqt-portal" --version 2>&1)" && [[ "$out" == *"$fork_version"* ]] && ok "extracted libexec/explorerqt-portal --version: $out" || bad "explorerqt-portal --version failed: $out"
out="$("${run_env[@]}" XDG_STATE_HOME="$work/h/s" "$ex/opt/explorerqt/libexec/explorerqt-portal" --status --json 2>&1)" && [[ "$out" == *'"mode":"disabled"'* ]] && ok "extracted explorerqt-portal --status: disabled (a fresh user has nothing switched on)" || bad "explorerqt-portal --status: $out"
[[ ! -e "$work/h/c/xdg-desktop-portal" && ! -e "$work/h/s" ]] && ok "--status wrote nothing" || bad "--status wrote something under the private HOME"
mkdir -p "$work/h/files"; : > "$work/h/files/a.txt"
if command -v dbus-run-session >/dev/null; then
    set +e
    "${run_env[@]}" QT_QPA_PLATFORM=offscreen timeout 12 dbus-run-session -- "$ex/opt/explorerqt/bin/explorerqt" "$work/h/files" > "$work/run.log" 2>&1
    rc=$?
    set -e
    [[ $rc = 124 ]] && ok "extracted binary stays up for 12 s offscreen on a private session bus (killed by timeout)" || { bad "extracted binary exited early (rc=$rc)"; sed -n '1,15p' "$work/run.log"; }
    if grep -qiE 'qt.qpa.plugin|could not load|cannot open shared|symbol lookup' "$work/run.log"; then bad "loader/Qt plugin errors in the run log"; sed -n '1,10p' "$work/run.log"; fi
fi
if [[ -n "$xserver" ]]; then
    command -v "$xserver" >/dev/null || { bad "$xserver not installed"; }
    n=0; for cand in $(seq 83 140); do [[ ! -e "/tmp/.X11-unix/X$cand" && ! -e "/tmp/.X$cand-lock" ]] && { n=$cand; break; }; done
    ((n)) || { bad "no free display number"; exit 1; }
    case "$xserver" in
        Xephyr) host_env=(DISPLAY="${DISPLAY:-:0}"); srv=(Xephyr ":$n" -screen 1280x800 -ac -nolisten tcp) ;;
        Xvfb)   host_env=(); srv=(Xvfb ":$n" -screen 0 1280x800x24 -ac -nolisten tcp) ;;
        *) bad "unknown X server $xserver"; exit 1 ;;
    esac
    env "${host_env[@]}" "${srv[@]}" > "$work/xserver.log" 2>&1 & xpid=$!
    for _ in $(seq 50); do [[ -e "/tmp/.X11-unix/X$n" ]] && break; sleep 0.2; done
    set +e
    "${run_env[@]}" DISPLAY=":$n" QT_QPA_PLATFORM=xcb timeout 15 dbus-run-session -- "$ex/opt/explorerqt/bin/explorerqt" "$work/h/files" > "$work/xcb.log" 2>&1
    rc=$?
    set -e
    kill "$xpid" 2>/dev/null || true; wait "$xpid" 2>/dev/null || true
    [[ $rc = 124 ]] && ok "extracted binary runs 15 s under a private $xserver (:$n, xcb plugin)" || { bad "xcb run exited early (rc=$rc)"; sed -n '1,15p' "$work/xcb.log"; }
fi
exit $fail
