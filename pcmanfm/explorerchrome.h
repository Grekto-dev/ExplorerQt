// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QString>

namespace PCManFM {
// Chrome stylesheet (tab strip, address row, command bar, menus, tooltips) for the given/current colour scheme.
QString explorerStyleSheet(bool dark);
QString explorerStyleSheet();
// Registers the embedded Selawik fonts (SIL OFL 1.1, fonts/selawik) and makes "Selawik" 9 pt (12 px at 96 dpi),
// with Noto Sans as fallback for other scripts, the application font. Idempotent. Returns true when Selawik loaded.
bool explorerInstallFonts();
}
