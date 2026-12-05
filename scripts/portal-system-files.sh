#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Grekto
#
# Installs / removes / shows the two small INERT system files of the ExplorerQt FileChooser portal backend, for a copy of ExplorerQt that was
# NOT installed from the .deb (for example the rootless one in ~/.local/opt/explorerqt). The .deb installs the same two files by itself.
#
#   portal-system-files.sh install [--prefix P] [--destdir D] [--yes]
#   portal-system-files.sh remove  [--destdir D] [--yes]
#   portal-system-files.sh status  [--prefix P] [--destdir D]
#
#   /usr/share/xdg-desktop-portal/portals/explorerqt.portal
#   /usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service      (Exec=<prefix>/libexec/explorerqt-portal --backend)
#
# The files change NOTHING on their own: the portal only uses the backend after the USER opts in (`explorerqt-portal --enable`, which writes
# ~/.config/xdg-desktop-portal/portals.conf) and the portal is started again BY THE USER (log out and in, or `systemctl --user restart
# xdg-desktop-portal`): neither this script nor explorerqt-portal restarts it. The script prints what it is going to do, asks, and only then runs
# `sudo install` / `sudo rm` (with --destdir it writes into that directory as the current user and never calls sudo).
# The Preferences page ("Other apps") can do the same through polkit (pkexec, system password window) without this script; this script
# stays as the alternative for a terminal.
#
# --prefix  where ExplorerQt lives (default /opt/explorerqt). For the rootless copy use the STABLE path, e.g. ~/.local/opt/explorerqt/current:
#           the file keeps working after an update (the version directory behind `current` changes, the path does not). Only [A-Za-z0-9_./-],
#           no "..", no blanks (the bus splits Exec at blanks, there is no shell).
# --destdir stage directory (tests, packaging); nothing outside it is touched.
# --yes     do not ask.
# PORTAL_SYSTEM_FILES_SUDO  program used instead of `sudo` (tests use a stub that only records its arguments).
set -euo pipefail

here="$(cd -- "$(dirname -- "$(readlink -f -- "${BASH_SOURCE[0]}")")" && pwd)"
for cand in "$here" "$here/../packaging/portal"; do
    if [[ -f "$cand/explorerqt.portal" && -f "$cand/org.freedesktop.impl.portal.desktop.explorerqt.service.in" ]]; then src="$cand"; break; fi
done
: "${src:?cannot find explorerqt.portal and the .service.in next to this script (or in ../packaging/portal)}"

usage() { sed -n '4,27p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'; }
die() { printf 'portal-system-files: %s\n' "$*" >&2; exit 2; }

cmd="${1:-}"; shift || true
prefix=/opt/explorerqt destdir="" yes=0
while (($#)); do
    case "$1" in
        --prefix) (($# >= 2)) || die "--prefix needs a directory"; prefix="$2"; shift 2 ;;
        --destdir) (($# >= 2)) || die "--destdir needs a directory"; destdir="$2"; shift 2 ;;
        --yes|-y) yes=1; shift ;;
        -h|--help) usage; exit 0 ;;
        *) die "unknown option: $1" ;;
    esac
done
case "$cmd" in install|remove|status) ;; -h|--help|"") usage; [[ -n "$cmd" ]] || exit 2; exit 0 ;; *) die "unknown command: $cmd (install, remove, status)" ;; esac

[[ "$prefix" == /* && "$prefix" =~ ^[A-Za-z0-9_./-]+$ && "$prefix" != *..* ]] \
    || die "invalid --prefix '$prefix' (absolute, only A-Z a-z 0-9 _ . / -, no '..', no blanks)"
prefix="${prefix%/}"
[[ -z "$destdir" || "$destdir" == /* ]] || die "--destdir must be absolute"
destdir="${destdir%/}"

portal_rel=usr/share/xdg-desktop-portal/portals/explorerqt.portal
service_rel=usr/share/dbus-1/services/org.freedesktop.impl.portal.desktop.explorerqt.service
portal_dst="$destdir/$portal_rel"; service_dst="$destdir/$service_rel"
[[ -n "$destdir" ]] && sudo_cmd=() || sudo_cmd=("${PORTAL_SYSTEM_FILES_SUDO:-sudo}")
marker="Installed by ExplorerQt"

owned_by_dpkg() {   # dpkg -S on the real path (not in a --destdir)
    [[ -z "$destdir" ]] && command -v dpkg >/dev/null && dpkg -S -- "$1" >/dev/null 2>&1
}
is_ours() { [[ -f "$1" ]] && grep -q "$marker" -- "$1"; }

work="$(mktemp -d "${TMPDIR:-/tmp}/portal-system-files.XXXXXX")"
trap 'rm -rf -- "$work"' EXIT
sed "s#@PREFIX@#$prefix#g" "$src/org.freedesktop.impl.portal.desktop.explorerqt.service.in" > "$work/service"
cp -- "$src/explorerqt.portal" "$work/portal"
! grep -q '@[A-Z_]*@' "$work/service" || die "unexpanded @VARIABLE@ in the .service template"

show_state() {   # file label
    local f="$1"
    if [[ ! -e "$f" ]]; then printf '  %-8s missing  %s\n' "$2" "$f"
    elif owned_by_dpkg "$f"; then printf '  %-8s present (installed by a .deb package)  %s\n' "$2" "$f"
    elif is_ours "$f"; then printf '  %-8s present (ours)  %s\n' "$2" "$f"
    else printf '  %-8s present, NOT ours  %s\n' "$2" "$f"; fi
}

if [[ "$cmd" == status ]]; then
    printf 'System files of the ExplorerQt portal backend%s:\n' "${destdir:+ (in $destdir)}"
    show_state "$portal_dst" ".portal"; show_state "$service_dst" ".service"
    if [[ -f "$service_dst" ]]; then
        exec_line="$(sed -n 's/^Exec=//p' "$service_dst" | head -1)"; bin="${exec_line%% *}"
        printf '  Exec=%s\n' "$exec_line"
        [[ -x "$destdir$bin" || -x "$bin" ]] && printf '  executable: ok\n' || printf '  executable: MISSING (with the option on, the file dialogs of apps going through the portal would fail: use "explorerqt-portal --disable" and "remove")\n'
        cmp -s "$work/service" "$service_dst" && printf '  .service identical to what "install --prefix %s" would write\n' "$prefix" || printf '  .service differs from what "install --prefix %s" would write\n' "$prefix"
    fi
    printf 'The option itself (on/off) is a separate matter: explorerqt-portal --status\n'
    exit 0
fi

plan=()
if [[ "$cmd" == install ]]; then
    if [[ -z "$destdir" && ! -x "$prefix/libexec/explorerqt-portal" ]]; then
        die "$prefix/libexec/explorerqt-portal does not exist or is not executable: the .service would point at nothing (every portal file dialog would fail once the option is on). Wrong --prefix?"
    fi
    for pair in "$work/portal|$portal_dst" "$work/service|$service_dst"; do
        from="${pair%%|*}" to="${pair#*|}"
        if [[ -e "$to" || -L "$to" ]]; then
            owned_by_dpkg "$to" && { printf 'Already installed by a .deb package (nothing to do): %s\n' "$to"; continue; }
            is_ours "$to" || die "$to exists and is not an ExplorerQt file: refusing to overwrite it"
            [[ ! -L "$to" ]] || die "$to is a symbolic link: refusing to replace it"
            cmp -s "$from" "$to" && { printf 'Already identical (nothing to do): %s\n' "$to"; continue; }
        fi
        plan+=("$from|$to")
    done
else
    for to in "$portal_dst" "$service_dst"; do
        [[ -e "$to" || -L "$to" ]] || { printf 'Does not exist (nothing to do): %s\n' "$to"; continue; }
        owned_by_dpkg "$to" && die "$to belongs to a .deb package: remove the package instead"
        is_ours "$to" || die "$to is not an ExplorerQt file: refusing to remove it"
        plan+=("|$to")
    done
fi
((${#plan[@]})) || { printf 'Nothing to do.\n'; exit 0; }

build_cmd() {   # from to -> global array c (the command line; never run through a shell)
    if [[ "$cmd" == install ]]; then
        c=("${sudo_cmd[@]}" install -D -m 0644); [[ -n "$destdir" ]] || c+=(-o root -g root); c+=(-- "$1" "$2")
    else
        c=("${sudo_cmd[@]}" rm -f -- "$2")
    fi
}
printf 'What will be done%s:\n' "${destdir:+ (in $destdir, without sudo)}"
for item in "${plan[@]}"; do
    build_cmd "${item%%|*}" "${item#*|}"
    printf '  %s\n' "$(printf '%q ' "${c[@]}")"
done
[[ "$cmd" == install ]] && printf 'Exec= of the .service: %s/libexec/explorerqt-portal --backend\n' "$prefix"
printf 'These files do NOT turn anything on: the portal only uses the backend after "explorerqt-portal --enable" and a restart of the portal.\n'
if ((!yes)); then
    read -r -p 'Continue? [y/N] ' ans || ans=""
    [[ "$ans" == [yY]* ]] || { printf 'Cancelled; nothing was changed.\n'; exit 1; }
fi
for item in "${plan[@]}"; do
    build_cmd "${item%%|*}" "${item#*|}"
    "${c[@]}"
done
printf 'Done.\n'
