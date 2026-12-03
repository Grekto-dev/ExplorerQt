// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerdatetime.h"

#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QTimeZone>
#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <sys/param.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace PCManFM {

QLocale explorerAppLocale() {
    const QLocale sys;   // the application default locale (the system one unless the app or a test changed it)
    return sys.language() == QLocale::C ? QLocale(QLocale::Portuguese, QLocale::Brazil) : sys;
}

// ---- the system zone id, read like Qt reads it -----------------------------------------------------------------------------------------------
// w39 (B, finding #4): QTimeZone::systemTimeZoneId() builds Qt's global zone backend on its FIRST call, and that walks /usr/share/zoneinfo (about
// 540 syscalls, 4 ms of the start-up of a single core) only to answer a question that /etc/localtime, $TZ or /etc/timezone answer with one readlink.
// explorerSystemTimeZoneId() does what Qt's own reader does (QTzTimeZonePrivate::staticSystemTimeZoneId, Qt 6.8: $TZ, then the /etc/localtime link
// chain up to the first path under /zoneinfo/, then /etc/TZ, then /etc/timezone) with the same Qt calls, so the id is the same one; only when none
// of them names a zone (a copied /etc/localtime without /etc/timezone, no file at all) it asks QTimeZone itself, as before. Nothing is cached on
// disk: the readlink is repeated every time the caller revalidates (once a second at most), so a zone changed while the app runs (timedatectl, a
// trip) is seen at once, and the id is never older than the file system.
namespace {
#ifdef EXPLORER_TEST_HOOKS
std::atomic<qint64> g_qtZoneCalls{0};
#endif

QByteArray etcContent(const QString& path) {
    QFile zone(path);
    if(zone.open(QIODevice::ReadOnly)) return zone.readAll().trimmed();
    return QByteArray();
}

// Any chain of links longer than this is a loop (the same limit Qt uses: SYMLOOP_MAX, else sysconf, else MAXSYMLINKS, else 8).
long symlinkLoopMax() {
#ifdef SYMLOOP_MAX
    return SYMLOOP_MAX;
#else
    errno = 0;
    const long result = sysconf(_SC_SYMLOOP_MAX);
    if(result >= 0) return result;
#  ifdef MAXSYMLINKS
    return MAXSYMLINKS;
#  else
    return 8;
#  endif
#endif
}

// /etc/localtime is usually a link into zoneinfo: the zone name is the tail of the link target (QTzTimeZonePrivate's etcLocalTime()).
QByteArray etcLocalTime(const QString& etcDir) {
    const QString tzdir = qEnvironmentVariable("TZDIR");
    constexpr auto zoneinfo = "/zoneinfo/"_L1;
    QString path = etcDir + QStringLiteral("/localtime");
    long iteration = symlinkLoopMax();
    do {
        path = QFile::symLinkTarget(path);
        int index = tzdir.isEmpty() ? -1 : path.indexOf(tzdir);
        if(index >= 0) {
            const QByteArray tail = QStringView{path}.sliced(index + tzdir.size()).toUtf8();
            return tail.startsWith('/') ? tail.sliced(1) : tail;
        }
        index = path.indexOf(zoneinfo);
        if(index >= 0) return QStringView{path}.sliced(index + zoneinfo.size()).toUtf8();
    } while(!path.isEmpty() && --iteration > 0);
    return QByteArray();
}
}  // namespace

QByteArray explorerSystemTimeZoneIdFrom(const QString& etcDir) {
    QByteArray id = qgetenv("TZ");
    if(id == ":/etc/localtime") id.clear();   // libc's "the default zone": read below
    else if(id.startsWith(':')) id = id.sliced(1);
    if(!id.isEmpty()) return id;
    id = etcLocalTime(etcDir);
    if(!id.isEmpty()) return id;
    id = etcContent(etcDir + QStringLiteral("/TZ"));   // uClibc keeps its default $TZ here
    if(!id.isEmpty()) return id;
    return etcContent(etcDir + QStringLiteral("/timezone"));   // Debian/Gentoo
}

QByteArray explorerSystemTimeZoneId() {
    const QByteArray id = explorerSystemTimeZoneIdFrom(QStringLiteral("/etc"));
    if(!id.isEmpty()) return id;
    // Not readable the cheap way (a copied /etc/localtime, no /etc/timezone): Qt compares the file with the zoneinfo files. Same answer as before.
#ifdef EXPLORER_TEST_HOOKS
    ++g_qtZoneCalls;
#endif
    return QTimeZone::systemTimeZoneId();
}

#ifdef EXPLORER_TEST_HOOKS
qint64 explorerQtZoneBackendCallsForTests() { return g_qtZoneCalls.load(); }
#endif

namespace {
// w28 (A5): a Details list asks for the date text of the same few thousand files again on every scroll / sort / paint (QLocale::toString +
// QRegularExpression per call: 5-14 % of the CPU of those operations). The text of an INSTANT never changes while the language/region and
// the time zone stay the same, so explorerDateText(secs) remembers it. Invalidation: the locale in use is compared on every call (a different
// one empties the cache), the TZ variable too (a different value empties it), and the system zone id is re-read at most once a second
// (a `timedatectl set-timezone` of the running session is seen within a second; w39: by explorerSystemTimeZoneId(), one readlink, no zoneinfo walk). Bounded: emptied when it passes kMaxEntries.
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
        const QByteArray id = explorerSystemTimeZoneId();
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
