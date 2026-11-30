// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorerlanguage.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QSettings>
#include <QTranslator>
#include <QtGlobal>
#include <algorithm>

#include "application.h"
#include "settings.h"

namespace PCManFM {
namespace ExplorerLanguage {

namespace {
QStringList& testDirs() {
    static QStringList dirs;
    return dirs;
}

// Names Qt's QLocale has no data for (or gives the wrong one): code -> native name.
const char* fallbackName(const QString& code) {
    static const struct { const char* code; const char* name; } table[] = {
        {"arn", "Mapudungun"}, {"ie", "Interlingue"}, {"lg", "Luganda"}, {"kab", "Taqbaylit"}, {"oc", "Occitan"}, {"ast", "Asturianu"},
        {"fil", "Filipino"}, {"ug", "ئۇيغۇرچە"}, {"eo", "Esperanto"}};
    for(const auto& row : table) {
        if(code == QLatin1String(row.code)) return row.name;
    }
    return nullptr;
}

QString upperFirst(QString s) {
    if(!s.isEmpty()) s[0] = s.at(0).toUpper();
    return s;
}
}  // namespace

QString englishCode() { return QStringLiteral("en"); }
QString systemCode() { return QStringLiteral("system"); }

QString normalize(const QString& value) {
    QString v = value.trimmed();
    const int dot = v.indexOf(QLatin1Char('.'));
    if(dot > 0) v.truncate(dot);          // "de_DE.UTF-8"
    const int at = v.indexOf(QLatin1Char('@'));
    if(at > 0) v.truncate(at);
    v.replace(QLatin1Char('-'), QLatin1Char('_'));
    if(v.compare(QLatin1String("system"), Qt::CaseInsensitive) == 0) return systemCode();
    const int us = v.indexOf(QLatin1Char('_'));
    if(us > 0) v = v.left(us).toLower() + QLatin1Char('_') + v.mid(us + 1).toUpper();
    else v = v.toLower();
    return v;
}

QString fromEnvironment() {
    return normalize(qEnvironmentVariable("EXPLORERQT_LANG"));
}

QString readFromFile(const QString& settingsFile) {
    if(!QFileInfo(settingsFile).isFile()) return QString();   // nothing saved (QSettings would not create it, but a fifo / dir must never be opened either)
    QSettings settings(settingsFile, QSettings::IniFormat);
    settings.beginGroup(QStringLiteral("UI"));
    return normalize(settings.value(QStringLiteral("Language")).toString());
}

QString effective(const QString& fileValue) {
    const QString env = fromEnvironment();
    if(!env.isEmpty()) return env;
    const QString v = normalize(fileValue);
    return v.isEmpty() ? englishCode() : v;
}

QString effectiveForDialog(const QStringList& arguments) {
    const QString env = fromEnvironment();
    if(!env.isEmpty()) return env;
    const QString saved = readFromFile(Settings::profileDir(profileFromArguments(arguments), true) + QStringLiteral("/settings.conf"));
    return saved.isEmpty() ? systemCode() : saved;
}

QString localeName(const QString& choice) {
    return choice == systemCode() ? QLocale::system().name() : choice;
}

QString profileFromArguments(const QStringList& arguments) {
    for(int i = 1; i < arguments.size(); ++i) {
        const QString& a = arguments.at(i);
        if((a == QLatin1String("-p") || a == QLatin1String("--profile")) && i + 1 < arguments.size()) return arguments.at(i + 1);
        if(a.startsWith(QLatin1String("--profile="))) return a.mid(10);
    }
    return QStringLiteral("default");
}

bool isRightToLeft(const QString& locale) {
    if(locale.isEmpty() || locale == QLatin1String("C") || locale == QLatin1String("POSIX")) return false;
    return QLocale(locale).textDirection() == Qt::RightToLeft;
}

QStringList catalogueDirs() {
    return testDirs().isEmpty() ? Application::translationDirs() : testDirs();
}

void setCatalogueDirsForTesting(const QStringList& dirs) {
    testDirs() = dirs;
}

QStringList installedCodes(const QStringList& dirs) {
    QStringList codes;
    codes << englishCode();   // always offered: it is also what the app falls back to
    for(const QString& dir : dirs) {
        const QStringList files = QDir(dir).entryList(QStringList{QStringLiteral("pcmanfm-qt_*.qm")}, QDir::Files);
        for(const QString& f : files) {
            const QString code = f.mid(11, f.size() - 11 - 3);   // pcmanfm-qt_<code>.qm
            if(code.isEmpty() || codes.contains(code)) continue;
            // A catalogue without a single translation (a language nobody translated: lrelease writes an empty .qm) is not a language to offer: the
            // app would show English under its name. Loading is a cheap mmap.
            QTranslator probe;
            if(!probe.load(QDir(dir).filePath(f)) || probe.isEmpty()) continue;
            codes << code;
        }
    }
    std::sort(codes.begin(), codes.end());
    return codes;
}

QString nativeName(const QString& code) {
    if(code == QLatin1String("pt")) return QStringLiteral("Portugu\u00eas (Portugal)");   // QLocale("pt") is Brazil's
    const QLocale loc(code);
    QString lang = loc.language() == QLocale::C ? QString() : loc.nativeLanguageName();
    if(code.section(QLatin1Char('_'), 0, 0) == QLatin1String("en")) lang = QStringLiteral("English");   // Qt says "American English" / "British English"
    if(lang.isEmpty()) {
        if(const char* f = fallbackName(code.section(QLatin1Char('_'), 0, 0))) lang = QString::fromUtf8(f);
    }
    if(lang.isEmpty()) lang = code;
    lang = upperFirst(lang);
    if(code.contains(QLatin1Char('_')) && loc.language() != QLocale::C) {
        const QString territory = loc.nativeTerritoryName();
        if(!territory.isEmpty()) lang += QStringLiteral(" (") + territory + QLatin1Char(')');
    }
    return lang;
}

QList<Choice> installedChoices(const QStringList& dirs) {
    QList<Choice> others;
    for(const QString& code : installedCodes(dirs)) {
        if(code != englishCode()) others.push_back({code, nativeName(code)});
    }
    QCollator collator{QLocale(QStringLiteral("en"))};
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(others.begin(), others.end(), [&](const Choice& a, const Choice& b) {
        const int c = collator.compare(a.name, b.name);
        return c != 0 ? c < 0 : a.code < b.code;
    });
    QList<Choice> all;
    all.push_back({englishCode(), nativeName(englishCode())});
    all += others;
    return all;
}

}  // namespace ExplorerLanguage
}  // namespace PCManFM
