// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef EXPLORERCLEANICON_H
#define EXPLORERCLEANICON_H
// Internal to the dialogs/context-menu surfaces (WS3: explorerfolderoptions, explorerproperties, explorercontextmenu, view).
// One rule for "this surface may draw the clean artwork": the Windows icon theme is in use AND the redrawn layer has this name
// AND the engine really produced an icon for it (light and dark file present). Anything else returns a null icon and the caller
// keeps what it drew before (Fluent/theme icon or its own painter).
#include "explorericons.h"
#include <QCheckBox>
#include <QIcon>
#include <QString>
#include <functional>

namespace PCManFM {
namespace ExplorerCleanIcon {

// Resolver behind cleanArt(); ExplorerIcons::icon by default. Tests replace it to prove the fallback when the engine yields a null icon.
inline std::function<QIcon(const QString&)>& resolver() {
    static std::function<QIcon(const QString&)> r = [](const QString& name) { return ExplorerIcons::icon(name); };
    return r;
}

inline QIcon cleanArt(const QString& name) {
    if(!ExplorerIcons::hasRedrawnArt(name)) return {};
    const QIcon icon = resolver()(name);
    return icon.isNull() ? QIcon() : icon;
}

// D5 `checkbox-unchecked` / `checkbox-checked` (13x13, colour, same art in both schemes). PartiallyChecked and disabled boxes have no
// captured art: null icon, the caller's own painter draws them.
inline QIcon checkboxArt(const QCheckBox* box) {
    if(!box->isEnabled() || box->checkState() == Qt::PartiallyChecked) return {};
    return cleanArt(box->isChecked() ? QStringLiteral("checkbox-checked") : QStringLiteral("checkbox-unchecked"));
}

}   // namespace ExplorerCleanIcon
}   // namespace PCManFM
#endif
