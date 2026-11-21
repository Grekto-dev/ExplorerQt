// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef EXPLORERICONS_H
#define EXPLORERICONS_H
#include <QIcon>
#include <QImage>
#include <QString>
namespace PCManFM {
// Icons are the Fluent UI System Icons (MIT, see icons/fluent/NOTICE) recoloured per scheme by
// scripts/build_fluent_theme.py and embedded in the `fluent_icons` Qt resource.
class ExplorerIcons final {
public:
    // Stable semantic IDs (icons/fluent/mapping.json: usage names plus freedesktop aliases).
    static QString resourcePath(const QString& name);            // light-scheme SVG, empty if unknown
    static QString resourcePath(const QString& name, bool dark);
    static QIcon icon(const QString& name);                      // follows the effective colour scheme; null if unknown
    // Installs the in-process Qt theme and Fluent fallback. A valid personal Folder11 pack may override
    // allowlisted folder roles only. Reports activation in the application's grektoFolder11PersonalActive
    // property. No configuration is written; subsequent calls only switch the colour scheme.
    static void installTheme();
    static QString themeName(bool dark);
    // Dark-scheme fallback for single-colour artwork: the Fluent ink (#212121) and other dark neutrals become
    // the dark ink, dark accents are lightened. Alpha is preserved.
    static QImage recolorForDark(const QImage& source);
};
}
#endif
