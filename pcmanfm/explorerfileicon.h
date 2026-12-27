// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The icon of a file or folder as libfm names it (a GIcon with freedesktop names), made through ExplorerIcons so that it comes from the same
// three layers and the same frame normaliser (explorericonframe.h) as every other icon of the app. libfm's own QIcon looked the names up in
// the generated freedesktop theme, which bypassed that seam: the file list, the details pane, the property sheet and the prompts drew the
// raw pictures, each layer with its own margins.
#include <QIcon>
#include <QString>
#include <memory>

namespace Fm { class IconInfo; }

namespace PCManFM {
namespace ExplorerFileIcon {
// The first name of the icon that the icon set knows, as an ExplorerIcons icon (it follows the scheme and the theme at every paint). When
// no name is known, or the icon is not a themed one (a file icon of its own: AppImage, a thumbnail), libfm's QIcon unchanged.
QIcon fromInfo(const std::shared_ptr<const Fm::IconInfo>& info);
// The same picture for a place that has only the MIME type (Home, the rename boxes): the names libfm gives a file of that type, in its order.
QIcon fromContentType(const QString& mime);
}
}
