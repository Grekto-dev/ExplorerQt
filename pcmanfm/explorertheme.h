// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// [Appearance] Theme = system | light | dark (Preferências > Exibição > Tema). "system" (the default) leaves Qt in charge, so the application keeps
// following the desktop's light/dark setting in real time, exactly as before this preference existed. "light" / "dark" pin the application to that
// scheme: QStyleHints::setColorScheme (platform level, where the platform theme implements it) plus the application palette of the dialog skin,
// which every window decides light/dark from (ExplorerAnimation::darkMode / ExplorerDialogTheme::paletteIsDark) and repaints on
// ApplicationPaletteChange. Applying is live: no window is recreated.
#ifndef EXPLORERTHEME_H
#define EXPLORERTHEME_H

#include <QString>
#include <QStringList>

namespace PCManFM {

enum class ThemePreference { System, Light, Dark };

namespace ExplorerTheme {
ThemePreference fromString(const QString& value);   // anything unknown = System
QString toString(ThemePreference pref);              // "system" | "light" | "dark"
void apply(ThemePreference pref);                    // GUI thread; idempotent
// The saved [Appearance] Theme of the default profile / of the `-p|--profile NAME` in `arguments` (argv, argv[0] first; only what comes before
// --file-dialog), for `explorerqt --file-dialog`, which runs for other applications without loading the profile: READ ONLY (no Settings object, nothing
// created; a missing or non-regular settings.conf = System, an unsafe profile name = the default profile, as in the app).
ThemePreference savedForDialog(const QStringList& arguments);
}   // namespace ExplorerTheme

}   // namespace PCManFM

#endif
