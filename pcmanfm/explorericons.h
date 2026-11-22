// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef EXPLORERICONS_H
#define EXPLORERICONS_H
#include <QIcon>
#include <QImage>
#include <QString>
namespace PCManFM {
// Two icon sets live in the binary: Fluent UI System Icons (MIT, see icons/fluent/NOTICE, recoloured per scheme by
// scripts/build_fluent_theme.py, `fluent_icons` resource) and the hand-drawn clean-room set win11-clean[-dark]
// (icons/clean, `clean_icons` resource, compiled in when EXPLORER_ICON_THEME_CLEAN is defined = CMake EXPLORER_ICON_THEME=clean).
// The set is chosen at run time: EXPLORER_ICON_SET=clean|fluent (environment, wins) > Appearance/IconSet (Settings,
// applied through setCleanSetPreferred()) > clean. Redrawn names resolve to the clean set, every other name falls back to Fluent.
// Without EXPLORER_ICON_THEME_CLEAN the clean set does not exist and everything is Fluent.
class ExplorerIcons final {
public:
    // Stable semantic IDs (icons/fluent/mapping.json: usage names plus freedesktop aliases).
    static QString resourcePath(const QString& name);            // light-scheme SVG, empty if unknown
    static QString resourcePath(const QString& name, bool dark);
    // Same, for a device-pixel size: when the active (clean) set has a hand-hinted variant for exactly that size
    // (<name>@16.svg -> 16x16/...) its file is returned, otherwise the scalable artwork. 0 = scalable.
    static QString resourcePath(const QString& name, bool dark, int pixelSize);
    static QIcon icon(const QString& name);                      // follows the effective colour scheme; null if unknown
    // Embeds/initialises the resource, makes the generated theme (win11-fluent / win11-fluent-dark) the icon
    // theme AND fallback for this process only (no configuration is written). Cheap to call again after a
    // colour-scheme change.
    static void installTheme();
    // Icon set selection. cleanSetAvailable(): the clean resource is part of this binary. cleanSetActive(): the clean set is
    // the one in use (available AND requested). setCleanSetPreferred() is the Settings value; EXPLORER_ICON_SET overrides it.
    // The caller must run installTheme() afterwards (icons from ExplorerIcons::icon() re-resolve by themselves).
    static bool cleanSetAvailable();
    static bool cleanSetActive();
    static void setCleanSetPreferred(bool clean);
    static QString iconSetName();   // "clean" or "fluent": the set in effect
    // Seam of the controls that keep a legacy painter: true only while the clean set is active AND `name` has clean artwork
    // (a mapping entry with a file, in the light and the dark scheme). Names Fluent knows but the clean set did not redraw, ids
    // that exist in no mapping and the empty name are false. The caller decides again at every paint, so a live switch is followed.
    static bool hasCleanArt(const QString& name);
    static QString themeName(bool dark);
    // Dark-scheme fallback for single-colour artwork: the Fluent ink (#212121) and other dark neutrals become
    // the dark ink, dark accents are lightened. Alpha is preserved.
    static QImage recolorForDark(const QImage& source);
};
}
#endif
