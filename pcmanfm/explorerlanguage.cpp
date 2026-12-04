// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorerlanguage.h"

#include <QCollator>
#include <QDir>
#include <QFileInfo>
#include <QLocale>
#include <QMimeDatabase>
#include <QMimeType>
#include <QSettings>
#include <QTranslator>
#include <QtGlobal>
#include <algorithm>
#include <atomic>
#include <clocale>

#include <gio/gdesktopappinfo.h>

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

#ifdef EXPLORER_TEST_HOOKS
std::atomic<int> g_catalogueProbes{0};
#endif

// A catalogue without a single translation (a language nobody translated: lrelease writes an empty .qm) is not a language to offer: the app would show
// English under its name. Loading is a cheap mmap, but it is one open + mmap + parse of the header per file.
bool catalogueHasTranslations(const QString& path) {
#ifdef EXPLORER_TEST_HOOKS
    ++g_catalogueProbes;
#endif
    QTranslator probe;
    return probe.load(path) && !probe.isEmpty();
}

// The files of one directory that look like a catalogue of the app, as (code, path), in the order installedCodes() has always met them. Names only:
// nothing is opened here.
struct Candidate { QString code; QString path; };
QList<Candidate> candidatesIn(const QString& dir) {
    QList<Candidate> list;
    const QStringList files = QDir(dir).entryList(QStringList{QStringLiteral("pcmanfm-qt_*.qm")}, QDir::Files);
    for(const QString& f : files) {
        const QString code = f.mid(11, f.size() - 11 - 3);   // pcmanfm-qt_<code>.qm
        if(!code.isEmpty()) list.push_back({code, QDir(dir).filePath(f)});
    }
    return list;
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
    // English until the user chooses another language (also here: the dialog the portal opens must not follow LANG on its own); "system" is a choice.
    return saved.isEmpty() ? englishCode() : saved;
}

void applyMessagesLocale(const QString& choice, const QString& locale) {
    if(choice == systemCode()) return;   // the user asked for the desktop's language: gettext keeps following it
    // GIO error texts (g_dgettext "glib20"), strerror() and friends are translated by the LC_MESSAGES of THIS process. Qt calls setlocale(LC_ALL, "") at
    // start, so without this a desktop in pt_BR gets Portuguese GIO messages inside an English window. Only this process changes (setlocale, not the
    // environment): the programs it starts keep the desktop's language.
    const bool english = locale.isEmpty() || locale == QLatin1String("C") || locale == QLatin1String("POSIX") || locale.startsWith(QLatin1String("en"));
    if(!english) {
        for(const QString& name : QStringList{locale + QStringLiteral(".UTF-8"), locale + QStringLiteral(".utf8"), locale}) {
            if(std::setlocale(LC_MESSAGES, name.toLocal8Bit().constData())) return;
        }
    }
    std::setlocale(LC_MESSAGES, "C");   // English, or a language this machine has no locale for: never a mix with the desktop's
}

QString appName(GAppInfo* app) {
    if(!app) return QString();
    if(QLocale().language() == QLocale::English && G_IS_DESKTOP_APP_INFO(app)) {
        // g_desktop_app_info_get_string() reads the key as written (no Name[xx] lookup)
        if(char* plain = g_desktop_app_info_get_string(G_DESKTOP_APP_INFO(app), "Name")) {
            const QString name = QString::fromUtf8(plain).trimmed();
            g_free(plain);
            if(!name.isEmpty()) return name;
        }
    }
    const char* name = g_app_info_get_display_name(app);
    return name ? QString::fromUtf8(name).trimmed() : QString();
}

QString mimeDescription(const QString& mimeName, const QString& glibDescription) {
    if(QLocale().language() != QLocale::English || mimeName.isEmpty()) return glibDescription;
    const QString english = QMimeDatabase().mimeTypeForName(mimeName).comment().trimmed();   // QLocale() is English: Qt's own comment, not the desktop's
    return english.isEmpty() ? glibDescription : english;
}

QString messagesLocale() {
    const char* name = std::setlocale(LC_MESSAGES, nullptr);
    return name ? QString::fromLocal8Bit(name) : QString();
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
        for(const Candidate& c : candidatesIn(dir)) {
            if(codes.contains(c.code)) continue;
            if(!catalogueHasTranslations(c.path)) continue;
            codes << c.code;
        }
    }
    std::sort(codes.begin(), codes.end());
    return codes;
}

bool hasCatalogue(const QStringList& dirs, const QString& code) {
    // Exactly installedCodes(dirs).contains(code), but only the files NAMED for `code` are opened (start-up asks about two codes, not all 56).
    if(code == englishCode()) return true;
    if(code.isEmpty()) return false;
    for(const QString& dir : dirs) {
        for(const Candidate& c : candidatesIn(dir)) {
            if(c.code == code && catalogueHasTranslations(c.path)) return true;
        }
    }
    return false;
}

#ifdef EXPLORER_TEST_HOOKS
int catalogueProbesForTests() { return g_catalogueProbes.load(); }
#endif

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
