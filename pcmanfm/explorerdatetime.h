// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// One short "date and time" format for every list, tooltip, prompt and dialog of the app: the one of the language the app
// runs in (what Windows shows in its Details columns), never a fixed Portuguese one.
#ifndef PCMANFM_EXPLORERDATETIME_H
#define PCMANFM_EXPLORERDATETIME_H

#include <QDateTime>
#include <QLocale>
#include <QByteArray>
#include <QString>

namespace PCManFM {

// The locale the app's texts are in: the application default locale; C/POSIX (no language chosen) is the source language, pt-BR.
QLocale explorerAppLocale();

// Windows short date + short time of the locale: pt-BR "26/11/2026 19:45", en-US "11/26/2026 7:45 PM", en-GB "26/11/2026 19:45".
// Other languages use their own short date (four-digit year) and short time, with a plain space instead of CLDR's U+202F.
QString explorerShortDateTime(const QDateTime& when, const QLocale& locale);
inline QString explorerShortDateTime(const QDateTime& when) { return explorerShortDateTime(when, explorerAppLocale()); }

// The id of the system time zone, always equal to QTimeZone::systemTimeZoneId() (Qt's own reader: $TZ, the /etc/localtime link into zoneinfo, /etc/TZ,
// /etc/timezone) but WITHOUT building Qt's zone database (a walk over /usr/share/zoneinfo, ~540 syscalls, 4 ms of start-up) when one of those names the
// zone; when none does it asks QTimeZone, as before. Reads the files every time (a readlink): a zone changed under the running app is seen at once.
QByteArray explorerSystemTimeZoneId();
// The same reading against another directory instead of /etc (tests); empty when none of its files names a zone. $TZ is honoured as in the real one.
QByteArray explorerSystemTimeZoneIdFrom(const QString& etcDir);
#ifdef EXPLORER_TEST_HOOKS
qint64 explorerQtZoneBackendCallsForTests();   // how many times explorerSystemTimeZoneId() had to ask QTimeZone (the zoneinfo walk)
#endif

// The text of explorerShortDateTime(QDateTime::fromSecsSinceEpoch(secs)) in the app's locale, remembered per instant (see explorerdatetime.cpp; w28 A5).
QString explorerDateTextCached(qint64 secsSinceEpoch);
// Cache seams of explorerDateTextCached.
int explorerDateCacheEntriesForTests();
qint64 explorerDateCacheHitsForTests();
qint64 explorerDateCacheMissesForTests();
void explorerDateCacheClearForTests();

}  // namespace PCManFM

#endif
