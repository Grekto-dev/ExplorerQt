// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef EXPLORERICONS_H
#define EXPLORERICONS_H
#include <QIcon>
#include <QImage>
#include <QString>
namespace PCManFM {
// Icons are the Fluent UI System Icons (MIT, see icons/fluent/NOTICE) recoloured per scheme by
// scripts/build_fluent_theme.py and embedded in the `fluent_icons` Qt resource.
// Built with -DEXPLORER_ICON_THEME=clean (EXPLORER_ICON_THEME_CLEAN, off by default) the hand-drawn clean-room theme
// win11-clean[-dark] (icons/clean, `clean_icons` resource) is used first: redrawn names resolve to it, every other name
// falls back to Fluent automatically. With the default (fluent) nothing changes.
class ExplorerIcons final {
public:
    // Stable semantic IDs (icons/fluent/mapping.json: usage names plus freedesktop aliases).
    static QString resourcePath(const QString& name);            // light-scheme SVG, empty if unknown
    static QString resourcePath(const QString& name, bool dark);
    static QIcon icon(const QString& name);                      // follows the effective colour scheme; null if unknown
    // Embeds/initialises the resource, makes the generated theme (win11-fluent / win11-fluent-dark) the icon
    // theme AND fallback for this process only (no configuration is written). Cheap to call again after a
    // colour-scheme change.
    static void installTheme();
    static QString themeName(bool dark);
    // Dark-scheme fallback for single-colour artwork: the Fluent ink (#212121) and other dark neutrals become
    // the dark ink, dark accents are lightened. Alpha is preserved.
    static QImage recolorForDark(const QImage& source);
};
}
#endif
