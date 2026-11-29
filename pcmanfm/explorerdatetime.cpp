// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerdatetime.h"

#include <QElapsedTimer>
#include <QHash>
#include <QRegularExpression>
#include <QTimeZone>
#include <cstdlib>

namespace PCManFM {

QLocale explorerAppLocale() {
    const QLocale sys;   // the application default locale (the system one unless the app or a test changed it)
    return sys.language() == QLocale::C ? QLocale(QLocale::Portuguese, QLocale::Brazil) : sys;
}

namespace {
// w28 (A5): a Details list asks for the date text of the same few thousand files again on every scroll / sort / paint (QLocale::toString +
// QRegularExpression per call: 5-14 % of the CPU of those operations). The text of an INSTANT never changes while the language/region and
// the time zone stay the same, so explorerDateText(secs) remembers it. Invalidation: the locale in use is compared on every call (a different
// one empties the cache), the TZ variable too (a different value empties it), and the system zone id is re-read at most once a second
// (a `timedatectl set-timezone` of the running session is seen within a second). Bounded: emptied when it passes kMaxEntries.
constexpr int kMaxEntries = 8192;
struct DateTextCache {
    QLocale locale;
    QByteArray tz;
    QByteArray zoneId;
    QElapsedTimer zoneChecked;
    QHash<qint64, QString> texts;
    qint64 hits = 0, misses = 0;
};
DateTextCache& cache() { static thread_local DateTextCache c; return c; }
}  // namespace

int explorerDateCacheEntriesForTests() { return int(cache().texts.size()); }
qint64 explorerDateCacheHitsForTests() { return cache().hits; }
qint64 explorerDateCacheMissesForTests() { return cache().misses; }
void explorerDateCacheClearForTests() { DateTextCache& c = cache(); c.texts.clear(); c.hits = c.misses = 0; c.zoneChecked.invalidate(); }

QString explorerDateTextCached(qint64 secs) {
    DateTextCache& c = cache();
    const QLocale locale = explorerAppLocale();
    bool stale = c.locale != locale;
    if(stale) c.locale = locale;
    const char* tzEnv = getenv("TZ");
    if(c.tz != (tzEnv ? tzEnv : "")) { c.tz = tzEnv ? tzEnv : ""; stale = true; }
    if(!c.zoneChecked.isValid() || c.zoneChecked.hasExpired(1000)) {
        c.zoneChecked.start();
        const QByteArray id = QTimeZone::systemTimeZoneId();
        if(id != c.zoneId) { c.zoneId = id; stale = true; }
    }
    if(stale) c.texts.clear();
    const auto it = c.texts.constFind(secs);
    if(it != c.texts.constEnd()) { ++c.hits; return *it; }
    ++c.misses;
    if(c.texts.size() >= kMaxEntries) c.texts.clear();
    const QString text = explorerShortDateTime(QDateTime::fromSecsSinceEpoch(secs), locale);
    c.texts.insert(secs, text);
    return text;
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
