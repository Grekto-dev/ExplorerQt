// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorertransferformat.h"

#include <algorithm>
#include <cmath>

namespace ExplorerTransferFormat {

namespace {
// Value with two decimals as an integer ("hundredths") -> "1,93" / "11,4" / "117": three significant digits, truncated.
QString figure(unsigned __int128 hundredths) {
    const auto whole = static_cast<std::uint64_t>(hundredths / 100);
    const auto frac = static_cast<unsigned>(hundredths % 100);
    if(whole >= 100) return QString::number(whole);
    if(whole >= 10) return QStringLiteral("%1,%2").arg(whole).arg(frac / 10);
    return QStringLiteral("%1,%2").arg(whole).arg(frac, 2, 10, QLatin1Char('0'));
}

QString withUnit(std::uint64_t bytes, bool perSecond) {
    const QString suffix = perSecond ? QStringLiteral("/s") : QString();
    if(bytes < 1024) {
        return bytes == 1 && !perSecond ? QStringLiteral("1 byte") : QStringLiteral("%1 bytes%2").arg(bytes).arg(suffix);
    }
    static const char* const units[] = {"KB", "MB", "GB", "TB", "PB", "EB"};
    unsigned __int128 unit = 1024;
    int index = 0;
    while(index < 5 && static_cast<unsigned __int128>(bytes) >= unit * 1024) { unit *= 1024; ++index; }
    const unsigned __int128 hundredths = static_cast<unsigned __int128>(bytes) * 100 / unit;
    return QStringLiteral("%1 %2%3").arg(figure(hundredths), QString::fromLatin1(units[index]), suffix);
}
}  // namespace

QString dataSize(std::uint64_t bytes) { return withUnit(bytes, false); }

QString speed(double bytesPerSecond) {
    if(!(bytesPerSecond > 0)) return withUnit(0, true);
    const double capped = std::min(bytesPerSecond, 1.0e18);
    return withUnit(static_cast<std::uint64_t>(capped), true);
}

QString speedLabel(double bytesPerSecond) { return QStringLiteral("Velocidade: %1").arg(speed(bytesPerSecond)); }

QString count(std::uint64_t n) {
    QString digits = QString::number(n);
    for(int i = digits.size() - 3; i > 0; i -= 3) digits.insert(i, QLatin1Char('.'));
    return digits;
}

QString items(std::uint64_t n) { return n == 1 ? QStringLiteral("1 item") : QStringLiteral("%1 itens").arg(count(n)); }

QString remaining(unsigned int secondsIn) {
    if(secondsIn == 0) return QString();
    const std::uint64_t seconds = secondsIn;   // 64-bit arithmetic: the rounding below must not wrap near 2^32
    const auto plural = [](std::uint64_t v, const char* one, const char* many) {
        return QStringLiteral("%1 %2").arg(v).arg(QString::fromLatin1(v == 1 ? one : many));
    };
    if(seconds < 60) {
        const std::uint64_t rounded = std::max<std::uint64_t>(5, (seconds + 4) / 5 * 5);
        return rounded >= 60 ? QStringLiteral("1 minuto") : plural(rounded, "segundo", "segundos");
    }
    if(seconds < 120) {
        const std::uint64_t rest = (seconds - 60 + 4) / 5 * 5;
        if(rest == 0) return QStringLiteral("1 minuto");
        if(rest >= 60) return QStringLiteral("2 minutos");
        return QStringLiteral("1 minuto e %1").arg(plural(rest, "segundo", "segundos"));
    }
    if(seconds < 3600) {
        const std::uint64_t minutes = (seconds + 59) / 60;
        return minutes >= 60 ? QStringLiteral("1 hora") : plural(minutes, "minuto", "minutos");
    }
    const std::uint64_t totalMinutes = (seconds + 59) / 60;
    const std::uint64_t hours = totalMinutes / 60, minutes = totalMinutes % 60;
    if(minutes == 0) return plural(hours, "hora", "horas");
    return QStringLiteral("%1 e %2").arg(plural(hours, "hora", "horas"), plural(minutes, "minuto", "minutos"));
}

QString remainingLine(unsigned int seconds) {
    if(seconds == 0) return QStringLiteral("Tempo restante: Calculando…");
    return QStringLiteral("Tempo restante: Cerca de %1").arg(remaining(seconds));
}

}  // namespace ExplorerTransferFormat
