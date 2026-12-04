// SPDX-License-Identifier: GPL-2.0-or-later
// Interface language: the choice (Preferences > Idioma, [UI] Language=en|system|<code>, EXPLORERQT_LANG), the catalogues
// installed and the names shown in the combo. docs/fidelity/i18n-l7.md has the decisions.
#ifndef PCMANFM_EXPLORERLANGUAGE_H
#define PCMANFM_EXPLORERLANGUAGE_H

#include <QList>
#include <QString>
#include <QStringList>

typedef struct _GAppInfo GAppInfo;

namespace PCManFM {
namespace ExplorerLanguage {

// The three kinds of value of [UI] Language: "en" (the default), "system" (follow LANG / LC_*) and a catalogue code ("de", "pt_BR", "zh_CN").
QString englishCode();
QString systemCode();

// "  PT-br.UTF-8 " -> "pt_BR"; "SYSTEM" -> "system"; empty -> "" (the caller decides the default).
QString normalize(const QString& value);
// EXPLORERQT_LANG, normalized; empty when unset. It wins over the file (tests, support).
QString fromEnvironment();
// [UI] Language of a settings.conf; empty when the file or the key is missing.
QString readFromFile(const QString& settingsFile);
// What the app uses: the environment, else the file's value, else English (the owner's decision, also for a profile that has no key).
QString effective(const QString& fileValue);
// What `explorerqt --file-dialog` uses (FD-10; the portal backend runs it, so the user must see the language of the app): the environment, else the
// [UI] Language saved in the settings.conf of the default profile or of the "-p/--profile NAME" in `arguments` (argv, argv[0] first, only what comes
// BEFORE --file-dialog), else "system" (the desktop locale; the caller falls back to English for C/POSIX or a locale without a catalogue).
// READ ONLY: no Settings object, no profile directory, no file is created or written (a missing file is just "nothing saved").
QString effectiveForDialog(const QStringList& arguments);
// Points this process's gettext (GIO's own messages, strerror) at the language the app uses: C for English or a language without a locale on this machine,
// the language's locale otherwise; "system" leaves the desktop's. Only the process, never the environment (the programs it starts keep the desktop's).
void applyMessagesLocale(const QString& choice, const QString& locale);
QString messagesLocale();   // setlocale(LC_MESSAGES, NULL)
// GLib picks the language of the names it hands out (a program's Name[pt_BR], a type's "Documento de texto") from the ENVIRONMENT (LANGUAGE, LC_*, LANG),
// which the app must not rewrite for the programs it starts. While the app speaks English these two give the English text instead: the .desktop's
// unlocalised Name, and Qt's own English comment of the MIME type. Any other language keeps what GLib says.
QString appName(GAppInfo* app);
QString mimeDescription(const QString& mimeName, const QString& glibDescription);
// The locale name the catalogues are looked up with: QLocale::system().name() for "system", the code itself otherwise.
QString localeName(const QString& choice);
// The "-p NAME" / "--profile NAME" / "--profile=NAME" of the command line, "default" when there is none.
QString profileFromArguments(const QStringList& arguments);

bool isRightToLeft(const QString& locale);

// Directories searched for catalogues (Application::translationDirs() unless a test replaced them).
QStringList catalogueDirs();
void setCatalogueDirsForTesting(const QStringList& dirs);   // empty list: back to the real ones

struct Choice {
    QString code;   // "en", "de", "pt_BR"...
    QString name;   // native name, "Deutsch", "Português (Brasil)", "日本語"
};
// The codes that have a pcmanfm-qt_<code>.qm WITH translations in dirs (an empty catalogue is skipped), plus "en", sorted by code.
QStringList installedCodes(const QStringList& dirs);
// installedCodes(dirs).contains(code) without opening every catalogue: lists the file NAMES of dirs and opens only the ones named for `code` (w39: the
// start-up and `--file-dialog` only need to know whether the language in use is installed, and "en" needs no file at all).
bool hasCatalogue(const QStringList& dirs, const QString& code);
#ifdef EXPLORER_TEST_HOOKS
int catalogueProbesForTests();   // catalogue files opened by installedCodes()/hasCatalogue() since the process began
#endif
// Native name of a code (QLocale, with the territory in parentheses for codes that have one; a table for those Qt lacks).
QString nativeName(const QString& code);
// English first, then the others by native name (collated); "system" is not in this list.
QList<Choice> installedChoices(const QStringList& dirs);

}  // namespace ExplorerLanguage
}  // namespace PCManFM

#endif
