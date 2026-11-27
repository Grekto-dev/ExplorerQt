// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The glyph at the left of the breadcrumb: the first crumb (the root of the path) carries the coloured `computer` icon of the active icon
// theme (Fluent, or the user's downloaded Windows theme). The old hand-drawn monochrome silhouettes were removed with the redrawn theme.
#pragma once
#include <libfm-qt6/core/filepath.h>

class QToolButton;

namespace PCManFM {
namespace ExplorerAddressIcon {

// Makes `segment` (the first crumb of the PathBar showing `current`) carry the root icon. Idempotent; native roots keep the icon-only form
// (property explorerComputer), other roots keep their text beside the glyph.
void apply(QToolButton* segment, const Fm::FilePath& current);

}  // namespace ExplorerAddressIcon
}  // namespace PCManFM
