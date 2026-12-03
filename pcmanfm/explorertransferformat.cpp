// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorertransferformat.h"

#include <QCoreApplication>
#include <QLocale>
#include <QRegularExpression>
#include <glib.h>

#include <algorithm>
#include <cmath>

namespace ExplorerTransferFormat {

namespace {
// Pt-BR (the source language) and C (no language chosen) keep the Windows pt-BR separators, whatever the process locale says: decimal comma,
// thousands dot. Every other language (English included) uses its own, so "9,00 MB/s" becomes "9.00 MB/s" in en-US.
bool usesLocaleSeparators() {
    const QLocale::Language language = QLocale().language();
    return language != QLocale::Portuguese && language != QLocale::C;
}
QString decimalPoint() { return usesLocaleSeparators() ? QLocale().decimalPoint() : QStringLiteral(","); }
QString groupSeparator() { return usesLocaleSeparators() ? QLocale().groupSeparator() : QStringLiteral("."); }

// Value with two decimals as an integer ("hundredths") -> "1,93" / "11,4" / "117": three significant digits, truncated.
QString figure(unsigned __int128 hundredths) {
    const auto whole = static_cast<std::uint64_t>(hundredths / 100);
    const auto frac = static_cast<unsigned>(hundredths % 100);
    if(whole >= 100) return QString::number(whole);
    if(whole >= 10) return QStringLiteral("%1%2%3").arg(whole).arg(decimalPoint()).arg(frac / 10);
    return QStringLiteral("%1%2%3").arg(whole).arg(decimalPoint()).arg(frac, 2, 10, QLatin1Char('0'));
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

QString speedLabel(double bytesPerSecond) { return QCoreApplication::translate("ExplorerTransferFormat", "Velocidade: %1").arg(speed(bytesPerSecond)); }

QString count(std::uint64_t n);
QString itemsSpeedLabel(double itemsPerSecond) {
    const std::uint64_t n = itemsPerSecond > 0 ? static_cast<std::uint64_t>(std::min(itemsPerSecond, 1.0e15)) : 0;
    // two strings, not %n: the source is Portuguese, and its form with n = 1 would read "1 itens"
    return (n == 1 ? QCoreApplication::translate("ExplorerTransferFormat", "Velocidade: %1 item/s")
                   : QCoreApplication::translate("ExplorerTransferFormat", "Velocidade: %1 itens/s")).arg(count(n));
}

QString count(std::uint64_t n) {
    QString digits = QString::number(n);
    const QString group = groupSeparator();
    for(int i = digits.size() - 3; i > 0; i -= 3) digits.insert(i, group);
    return digits;
}

QString items(std::uint64_t n) {
    return (n == 1 ? QCoreApplication::translate("ExplorerTransferFormat", "%1 item") : QCoreApplication::translate("ExplorerTransferFormat", "%1 itens")).arg(count(n));
}

namespace {
// Matches `message` against a printf-style `format` whose only conversion is "%s" (GLib's messages); the texts of the %s come back in `args`.
bool matchGlibFormat(const QString& message, const QString& format, QStringList* args) {
    const QStringList pieces = format.split(QStringLiteral("%s"));
    if(pieces.size() < 2) return false;
    QString pattern = QStringLiteral("^");
    for(int i = 0; i < pieces.size(); ++i) {
        if(i > 0) pattern += QStringLiteral("(.*?)");
        pattern += QRegularExpression::escape(pieces.at(i));
    }
    pattern += QStringLiteral("$");
    const QRegularExpressionMatch m = QRegularExpression(pattern, QRegularExpression::DotMatchesEverythingOption).match(message);
    if(!m.hasMatch()) return false;
    args->clear();
    for(int i = 1; i <= m.lastCapturedIndex(); ++i) args->append(m.captured(i));
    return true;
}
// the English msgid and the text GLib's own catalogue gives for it in the language it runs in
QStringList glibForms(const char* msgid) {
    QStringList forms{QString::fromUtf8(msgid)};
    const QString local = QString::fromUtf8(g_dgettext("glib20", msgid));
    if(!forms.contains(local)) forms << local;
    return forms;
}
}   // namespace

QString glibError(const QString& message, const QString& fileName) {
    QStringList args;
    // g_dir_open(): straight quotes; GIO's enumerators: curly ones
    for(const char* msgid : {"Error opening directory '%s': %s", "Error opening directory \xe2\x80\x9c%s\xe2\x80\x9d: %s"}) {
        for(const QString& form : glibForms(msgid)) {
            if(!matchGlibFormat(message, form, &args) || args.size() != 2) continue;
            QString folder = args.at(0);
            while(folder.size() > 1 && folder.endsWith(QLatin1Char('/'))) folder.chop(1);
            const int slash = folder.lastIndexOf(QLatin1Char('/'));
            if(slash >= 0 && slash + 1 < folder.size()) folder = folder.mid(slash + 1);
            return QCoreApplication::translate("ExplorerTransferFormat", "Não foi possível abrir a pasta “%1”: %2").arg(folder, args.at(1));
        }
    }
    for(const QString& form : glibForms("Error splicing file: %s")) {
        if(!matchGlibFormat(message, form, &args) || args.size() != 1) continue;
        return fileName.isEmpty() ? QCoreApplication::translate("ExplorerTransferFormat", "Não foi possível copiar o arquivo: %1").arg(args.at(0))
                                  : QCoreApplication::translate("ExplorerTransferFormat", "Não foi possível copiar o arquivo “%1”: %2").arg(fileName, args.at(0));
    }
    return message;
}

QString remaining(unsigned int secondsIn) {
    // Windows 11 "Cerca de ..." (observed on the VM, docs/fidelity/transfer-dialog.md section 2): the estimate is shown on a coarse grid
    // that gets coarser as it grows: 5 s steps up to 30 s, then 45 and "60 segundos" (never "1 minuto"), 15 s steps up to 3 min
    // ("1 minuto e 15 segundos", "2 minutos", "2 minutos e 45 segundos"), 30 s steps beyond ("3 minutos e 30 segundos",
    // "6 minutos e 30 segundos"), whole minutes ("14 minutos", "30 minutos") and, from an hour, hours and 5-minute steps
    // ("2 horas e 25 minutos"). Rounded up here (never promises less than the engine's estimate). NOT MEASURED: where exactly the
    // 30 s step turns into whole minutes (10 min here) and the hour wording of 1 h / exact hours.
    if(secondsIn == 0) return QString();
    const std::uint64_t seconds = secondsIn;   // 64-bit arithmetic: the rounding below must not wrap near 2^32
    // singular and plural are separate strings (the source language is Portuguese: no %n)
    enum Unit { Second, Minute, Hour };
    const auto plural = [](std::uint64_t v, Unit unit) {
        const bool one = v == 1;
        switch(unit) {
        case Second: return (one ? QCoreApplication::translate("ExplorerTransferFormat", "%1 segundo") : QCoreApplication::translate("ExplorerTransferFormat", "%1 segundos")).arg(v);
        case Minute: return (one ? QCoreApplication::translate("ExplorerTransferFormat", "%1 minuto") : QCoreApplication::translate("ExplorerTransferFormat", "%1 minutos")).arg(v);
        case Hour: break;
        }
        return (one ? QCoreApplication::translate("ExplorerTransferFormat", "%1 hora") : QCoreApplication::translate("ExplorerTransferFormat", "%1 horas")).arg(v);
    };
    const auto joined = [](const QString& big, const QString& small) { return QCoreApplication::translate("ExplorerTransferFormat", "%1 e %2").arg(big, small); };
    const auto ceilTo = [](std::uint64_t v, std::uint64_t step) { return (v + step - 1) / step * step; };
    std::uint64_t s = seconds;
    if(s <= 30) return plural(std::max<std::uint64_t>(5, ceilTo(s, 5)), Second);
    if(s <= 60) return plural(ceilTo(s, 15), Second);
    if(s <= 180) s = ceilTo(s, 15);
    else if(s <= 600) s = ceilTo(s, 30);
    else if(s < 3600) {
        const std::uint64_t minutes = (s + 59) / 60;
        if(minutes < 60) return plural(minutes, Minute);
        s = 3600;
    } else s = ceilTo(s, 300);
    if(s >= 3600) {
        const std::uint64_t hours = s / 3600, minutes = s % 3600 / 60;
        if(minutes == 0) return plural(hours, Hour);
        return joined(plural(hours, Hour), plural(minutes, Minute));
    }
    const std::uint64_t minutes = s / 60, rest = s % 60;
    if(rest == 0) return plural(minutes, Minute);
    return joined(plural(minutes, Minute), plural(rest, Second));
}

QString remainingLine(unsigned int seconds) {
    if(seconds == 0) return QCoreApplication::translate("ExplorerTransferFormat", "Tempo restante: Calculando…");
    return QCoreApplication::translate("ExplorerTransferFormat", "Tempo restante: Cerca de %1").arg(remaining(seconds));
}

}  // namespace ExplorerTransferFormat
