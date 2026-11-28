// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerdatetime.h"

#include <QRegularExpression>

namespace PCManFM {

QLocale explorerAppLocale() {
    const QLocale sys;   // the application default locale (the system one unless the app or a test changed it)
    return sys.language() == QLocale::C ? QLocale(QLocale::Portuguese, QLocale::Brazil) : sys;
}

QString explorerShortDateTime(const QDateTime& when, const QLocale& locale) {
    if(!when.isValid()) return {};
    if(locale.language() == QLocale::Portuguese) return locale.toString(when, QStringLiteral("dd/MM/yyyy HH:mm"));
    if(locale.language() == QLocale::English) {
        // Windows en-US: M/d/yyyy h:mm AM; the other English regions keep day-first dd/MM/yyyy and the 24 h clock (en-GB, en-AU as set up by Windows).
        const bool american = locale.territory() == QLocale::UnitedStates || locale.territory() == QLocale::AnyTerritory;
        return locale.toString(when, american ? QStringLiteral("M/d/yyyy h:mm AP") : QStringLiteral("dd/MM/yyyy HH:mm"));
    }
    // every other language: its own short date with a four-digit year, and its short time
    QString dateFormat = locale.dateFormat(QLocale::ShortFormat);
    dateFormat.replace(QRegularExpression(QStringLiteral("(?<!y)yy(?!y)")), QStringLiteral("yyyy"));
    QString text = locale.toString(when.date(), dateFormat) + QLatin1Char(' ') + locale.toString(when.time(), locale.timeFormat(QLocale::ShortFormat));
    return text.replace(QChar(0x202F), QLatin1Char(' '));
}

}  // namespace PCManFM
