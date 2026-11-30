// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorertheme.h"
#include "explorerdialogskin.h"
#include "explorerlanguage.h"
#include "settings.h"

#include <QApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QPalette>
#include <QSettings>
#include <QStyleHints>

namespace PCManFM {
namespace ExplorerTheme {

ThemePreference fromString(const QString& value) {
    const QString v = value.trimmed().toLower();
    if(v == QLatin1String("light")) return ThemePreference::Light;
    if(v == QLatin1String("dark")) return ThemePreference::Dark;
    return ThemePreference::System;
}

QString toString(ThemePreference pref) {
    switch(pref) {
    case ThemePreference::Light: return QStringLiteral("light");
    case ThemePreference::Dark: return QStringLiteral("dark");
    case ThemePreference::System: break;
    }
    return QStringLiteral("system");
}

ThemePreference savedForDialog(const QStringList& arguments) {
    const QString file = Settings::profileDir(ExplorerLanguage::profileFromArguments(arguments), true) + QStringLiteral("/settings.conf");
    if(!QFileInfo(file).isFile()) return ThemePreference::System;   // a fifo must never be opened, a folder cannot be read
    QSettings settings(file, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("Appearance"));
    return fromString(settings.value(QStringLiteral("Theme")).toString());
}

static bool sForced = false;   // an explicit Light/Dark is in force: only then does System have anything to undo

void apply(ThemePreference pref) {
    if(!qApp) return;
    if(pref == ThemePreference::System && !sForced) return;   // never forced: Qt has been in charge all along
    sForced = pref != ThemePreference::System;
    auto* hints = QGuiApplication::styleHints();
    switch(pref) {
    case ThemePreference::Light:
    case ThemePreference::Dark: {
        const bool dark = pref == ThemePreference::Dark;
        // The platform request first (a platform theme that supports it flips its own widgets), then the palette that every window reads.
        hints->setColorScheme(dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
        QApplication::setPalette(ExplorerDialogSkin::paletteFor(dark));
        break;
    }
    case ThemePreference::System:
        // Qt's own rule again: a default-constructed palette removes the explicit one, the scheme override goes, and the platform's palette and
        // later changes of the desktop theme reach the windows as they always did.
        hints->setColorScheme(Qt::ColorScheme::Unknown);
        QApplication::setPalette(QPalette());
        break;
    }
}

}   // namespace ExplorerTheme
}   // namespace PCManFM
