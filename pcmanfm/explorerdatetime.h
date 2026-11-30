// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// One short "date and time" format for every list, tooltip, prompt and dialog of the app: the one of the language the app
// runs in (what Windows shows in its Details columns), never a fixed Portuguese one.
#ifndef PCMANFM_EXPLORERDATETIME_H
#define PCMANFM_EXPLORERDATETIME_H

#include <QDateTime>
#include <QLocale>
#include <QString>

namespace PCManFM {

// The locale the app's texts are in: the application default locale; C/POSIX (no language chosen) is the source language, pt-BR.
QLocale explorerAppLocale();

// Windows short date + short time of the locale: pt-BR "26/11/2026 19:45", en-US "11/26/2026 7:45 PM", en-GB "26/11/2026 19:45".
// Other languages use their own short date (four-digit year) and short time, with a plain space instead of CLDR's U+202F.
QString explorerShortDateTime(const QDateTime& when, const QLocale& locale);
inline QString explorerShortDateTime(const QDateTime& when) { return explorerShortDateTime(when, explorerAppLocale()); }

// The text of explorerShortDateTime(QDateTime::fromSecsSinceEpoch(secs)) in the app's locale, remembered per instant (see explorerdatetime.cpp; w28 A5).
QString explorerDateTextCached(qint64 secsSinceEpoch);
// Cache seams of explorerDateTextCached.
int explorerDateCacheEntriesForTests();
qint64 explorerDateCacheHitsForTests();
qint64 explorerDateCacheMissesForTests();
void explorerDateCacheClearForTests();

}  // namespace PCManFM

#endif
