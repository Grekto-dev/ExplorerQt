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

QString count(std::uint64_t n);
QString itemsSpeedLabel(double itemsPerSecond) {
    const std::uint64_t n = itemsPerSecond > 0 ? static_cast<std::uint64_t>(std::min(itemsPerSecond, 1.0e15)) : 0;
    return QStringLiteral("Velocidade: %1 %2/s").arg(count(n), n == 1 ? QStringLiteral("item") : QStringLiteral("itens"));
}

QString count(std::uint64_t n) {
    QString digits = QString::number(n);
    for(int i = digits.size() - 3; i > 0; i -= 3) digits.insert(i, QLatin1Char('.'));
    return digits;
}

QString items(std::uint64_t n) { return n == 1 ? QStringLiteral("1 item") : QStringLiteral("%1 itens").arg(count(n)); }

QString remaining(unsigned int secondsIn) {
    // Windows 11 "Cerca de ..." (observed on the VM, docs/fidelity/transfer-dialog.md section 2): the estimate is shown on a coarse grid
    // that gets coarser as it grows: 5 s steps up to 30 s, then 45 and "60 segundos" (never "1 minuto"), 15 s steps up to 3 min
    // ("1 minuto e 15 segundos", "2 minutos", "2 minutos e 45 segundos"), 30 s steps beyond ("3 minutos e 30 segundos",
    // "6 minutos e 30 segundos"), whole minutes ("14 minutos", "30 minutos") and, from an hour, hours and 5-minute steps
    // ("2 horas e 25 minutos"). Rounded up here (never promises less than the engine's estimate). NOT MEASURED: where exactly the
    // 30 s step turns into whole minutes (10 min here) and the hour wording of 1 h / exact hours.
    if(secondsIn == 0) return QString();
    const std::uint64_t seconds = secondsIn;   // 64-bit arithmetic: the rounding below must not wrap near 2^32
    const auto plural = [](std::uint64_t v, const char* one, const char* many) {
        return QStringLiteral("%1 %2").arg(v).arg(QString::fromLatin1(v == 1 ? one : many));
    };
    const auto ceilTo = [](std::uint64_t v, std::uint64_t step) { return (v + step - 1) / step * step; };
    std::uint64_t s = seconds;
    if(s <= 30) return plural(std::max<std::uint64_t>(5, ceilTo(s, 5)), "segundo", "segundos");
    if(s <= 60) return plural(ceilTo(s, 15), "segundo", "segundos");
    if(s <= 180) s = ceilTo(s, 15);
    else if(s <= 600) s = ceilTo(s, 30);
    else if(s < 3600) {
        const std::uint64_t minutes = (s + 59) / 60;
        if(minutes < 60) return plural(minutes, "minuto", "minutos");
        s = 3600;
    } else s = ceilTo(s, 300);
    if(s >= 3600) {
        const std::uint64_t hours = s / 3600, minutes = s % 3600 / 60;
        if(minutes == 0) return plural(hours, "hora", "horas");
        return QStringLiteral("%1 e %2").arg(plural(hours, "hora", "horas"), plural(minutes, "minuto", "minutos"));
    }
    const std::uint64_t minutes = s / 60, rest = s % 60;
    if(rest == 0) return plural(minutes, "minuto", "minutos");
    return QStringLiteral("%1 e %2").arg(plural(minutes, "minuto", "minutos"), plural(rest, "segundo", "segundos"));
}

QString remainingLine(unsigned int seconds) {
    if(seconds == 0) return QStringLiteral("Tempo restante: Calculando…");
    return QStringLiteral("Tempo restante: Cerca de %1").arg(remaining(seconds));
}

}  // namespace ExplorerTransferFormat
