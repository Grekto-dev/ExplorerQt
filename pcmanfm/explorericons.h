// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef EXPLORERICONS_H
#define EXPLORERICONS_H
#include <QIcon>
#include <QImage>
#include <QString>
namespace PCManFM {
// Two icon themes, chosen at run time (Appearance/IconTheme; docs/fidelity/icon-themes.md):
//  * Fluent (default): Fluent UI System Icons (MIT, see icons/fluent/NOTICE), recoloured per scheme by scripts/build_fluent_theme.py and
//    compiled into the binary (`fluent_icons` resource).
//  * Windows: three layers per role: (1) the project's own redrawn art (icons/clean, `redrawn_icons` resource, always compiled in; it only
//    answers while this theme is in use), (2) the icon the USER downloaded after the disclaimer (WindowsIcons::, explorerwindowsicons.h; not
//    part of this program), for a role the project has not drawn, (3) Fluent, only for a role that has neither. "Prefer downloaded icons"
//    (Appearance/PreferDownloadedIcons, off by default) puts (2) before (1).
// One role is the redrawn art in both themes: `terminal` (docs/fidelity/terminal-icon.md); Fluent has no glyph for it.
// EXPLORER_ICON_SET=fluent|windows (environment, wins over the setting: tests, captures). `windows` only takes effect when a verified
// cache is loaded; the variable can never start a download.
class ExplorerIcons final {
public:
    // Stable semantic IDs (icons/fluent/mapping.json: usage names plus freedesktop aliases).
    static QString resourcePath(const QString& name);            // light-scheme Fluent SVG, empty if unknown
    static QString resourcePath(const QString& name, bool dark);
    // Same, for a device-pixel size: with the Windows theme, a redrawn name that has a hand-hinted variant for exactly that size (<name>@16.svg)
    // returns its file, otherwise the scalable art. 0 = scalable.
    static QString resourcePath(const QString& name, bool dark, int pixelSize);
    // The project's own redrawn SVG of a role in the resource tree (icons/clean), for the scheme asked, whatever the icon theme: the app's own painters
    // that must draw exactly that art in Fluent too (the "Opções" gear, supplied by the project owner) render this file. Empty when the role has none.
    static QString redrawnArtPath(const QString& name, bool dark);
    // The Recycle Bin in the state asked for: layer 1 recyclebinempty/recyclebinfull.ico, layer 2 our recycle-bin-empty/-full SVGs, Fluent the
    // outline (empty) / filled (full) Delete glyph (the vendored set has no fuller bin: docs/fidelity/trash-live.md).
    static QIcon trashIcon(bool full) { return icon(full ? QStringLiteral("recycle-bin-full") : QStringLiteral("recycle-bin-empty")); }
    static QIcon icon(const QString& name);                      // follows the effective colour scheme and the icon theme; null if unknown
    // Embeds/initialises the resource, makes the generated theme (win11-fluent / win11-fluent-dark; with the Windows theme win11-redrawn[-dark],
    // which inherits win11-windows and Fluent, or win11-windows first when downloaded icons are preferred) the icon theme for this process only (no configuration is written). Cheap to call again after a colour-scheme change.
    static void installTheme();
    // Windows theme: windowsSetPreferred() is the Settings value; windowsSetActive() = preferred (or EXPLORER_ICON_SET=windows) AND the verified
    // cache is loaded. The caller must run installTheme() afterwards (icons from ExplorerIcons::icon() re-resolve by themselves).
    static bool windowsSetActive();
    static void setWindowsSetPreferred(bool windows);
    static bool windowsSetPreferred();
    // "Prefer downloaded icons": the downloaded .ico before the project's own drawing. The caller must run installTheme() afterwards.
    static void setDownloadedIconsPreferred(bool preferred);
    static bool downloadedIconsPreferred();
    // The redrawn layer of the Windows theme: true only while the Windows theme is in use AND the project's own redrawn art (icons/clean, compiled in)
    // has this name in both schemes. The seam of the controls that keep a legacy painter: they decide again at every paint (so a live
    // Fluent <-> Windows switch is followed). Fluent mode: false, except for `terminal`, the one role both themes share.
    static bool hasRedrawnArt(const QString& name);
    // True when the active Windows theme has an icon for this role/alias (and the app would draw it instead of the Fluent one).
    static bool hasWindowsArt(const QString& name);
    static QString iconSetName();   // "windows" or "fluent": the theme in effect
    static QString themeName(bool dark);   // the QIcon theme name installTheme() sets
    // Dark-scheme fallback for single-colour artwork: the Fluent ink (#212121) and other dark neutrals become
    // the dark ink, dark accents are lightened. Alpha is preserved.
    static QImage recolorForDark(const QImage& source);
};
}
#endif
