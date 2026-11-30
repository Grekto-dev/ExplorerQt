#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Rootless, idempotent, worktree-independent install of the Release build (or of a .deb / a prefix):
#   ~/.local/opt/explorerqt/<version>-<sha>/ + current/previous links + launcher + ~/.local/share/applications/explorerqt.desktop
# Options: --from-deb FILE | --from-prefix DIR | (default: .state/install-release + .state/libfm-overlay-release of this checkout),
#          --profile NAME, --rollback, --dry-run, --keep N, --dest-root DIR, --applications-dir DIR.  docs/PACKAGING.md
set -euo pipefail
repo="$(cd -- "$(dirname -- "$(readlink -f -- "${BASH_SOURCE[0]}")")/.." && pwd)"
exec /usr/bin/python3 "$repo/scripts/install_stable.py" "$@"
