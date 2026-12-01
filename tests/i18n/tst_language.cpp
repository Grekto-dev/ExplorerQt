// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 29: the interface language. English is the default (new profile, migrated profile without the key, even on a pt_BR desktop); the choice comes
// from [UI] Language of settings.conf or from EXPLORERQT_LANG (wins), "system" follows LANG; a language without catalogue falls to English; the
// combo of Preferences lists the installed catalogues by native name; right-to-left languages mirror the layout. Each scenario runs Application::init()
// for real in a child process (relocated prefix: bin/ + share/explorerqt/translations, like `cmake --install`) with a private HOME.
#include <QAction>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QGroupBox>
#include <QLabel>
#include <QListWidget>
#include <QStackedWidget>
#include <QAbstractItemView>
#include <QCollator>
#include <QLibraryInfo>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTranslator>
#include <QtTest>

#include <libfm-qt6/core/folderconfig.h>

#include "application.h"
#include "explorerlanguage.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"

namespace {
const char* kLangs[] = {"en", "en_GB", "pt_BR", "pt", "de", "ja", "ar", "he", "es", "fr", "arn", "kab", "lg"};

QString appQm() { return QStringLiteral(APP_QM_DIR); }
QString libfmQm() { return QStringLiteral(LIBFM_QM_DIR); }

QString T(const char* ctx, const char* src) { return QCoreApplication::translate(ctx, src); }
QString plain(QString s) { return s.remove(QLatin1Char('&')); }
QString oneLine(QString s) { return s.replace(QLatin1Char('\n'), QStringLiteral("\\n")); }   // the probe prints one line per value

struct NewString { const char* key; const char* english; const char* portuguese; };
// w31 FD-6b: fifteen of the 46 sentences of the polkit install/remove part of the portal page (button, tool tips, the two confirmation boxes, states, the %1 one)
// and the two "&Tipo:" labels (Save: with a comment; Open: without). The probe prints each one through translate(context, Portuguese source, comment).
struct PageString { const char* key; const char* ctx; const char* comment; const char* english; const char* portuguese; };
QList<PageString> pageStrings() {
    return {
        {"portal.install", "PCManFM::ExplorerPortalPage", nullptr, "Install system files",
         "Instalar arquivos do sistema"},
        {"portal.removetip", "PCManFM::ExplorerPortalPage", nullptr, "Asks for the administrator password in the system window and deletes the two ExplorerQt system files",
         "Pede a senha de administrador na janela do sistema e apaga os dois arquivos do sistema do ExplorerQt"},
        {"portal.cancelreq", "PCManFM::ExplorerPortalPage", nullptr, "Cancel the request",
         "Cancelar o pedido"},
        {"portal.nopkexec", "PCManFM::ExplorerPortalPage", nullptr, "This computer doesn't have pkexec (polkit), so ExplorerQt can't open the password window.",
         "Este computador não tem o pkexec (polkit), então o ExplorerQt não consegue abrir a janela de senha."},
        {"portal.confirminstall", "PCManFM::ExplorerPortalPage", nullptr, "ExplorerQt will ask for the administrator password in the system window and write these two files to /usr/share. They are plain text files and don't turn anything on by themselves. To use the ExplorerQt dialog in other apps, you still need to click Turn on. The password window will show the command /usr/bin/sh with the text \"# ExplorerQt: instalar arquivos do portal\" (that line is always in Portuguese). The system shows the command, but it doesn't prove who asked for it: enter the password only after you have clicked Install here, in ExplorerQt.",
         "O ExplorerQt vai pedir a senha de administrador na janela do sistema e gravar estes dois arquivos em /usr/share. São arquivos de texto inertes: não ligam nada sozinhos. Para usar o diálogo do ExplorerQt nos outros aplicativos você ainda precisa clicar em Ativar. A janela de senha vai mostrar o comando /usr/bin/sh com o texto \"# ExplorerQt: instalar arquivos do portal\". O sistema mostra o comando, mas não prova quem o pediu: digite a senha só depois de clicar em Instalar aqui, no ExplorerQt."},
        {"portal.confirmremove", "PCManFM::ExplorerPortalPage", nullptr, "ExplorerQt will ask for the administrator password in the system window and delete the ExplorerQt system files in /usr/share. The password window will show the command /usr/bin/sh with the text \"# ExplorerQt: remover arquivos do portal\" (that line is always in Portuguese). The system shows the command, but it doesn't prove who asked for it: enter the password only after you have clicked Remove here, in ExplorerQt. The option itself (your portals.conf) doesn't change.",
         "O ExplorerQt vai pedir a senha de administrador na janela do sistema e apagar os arquivos do sistema do ExplorerQt que estão em /usr/share. A janela de senha vai mostrar o comando /usr/bin/sh com o texto \"# ExplorerQt: remover arquivos do portal\". O sistema mostra o comando, mas não prova quem o pediu: digite a senha só depois de clicar em Remover aqui, no ExplorerQt. A opção em si (portals.conf do usuário) não muda."},
        {"portal.disablefirst", "PCManFM::ExplorerPortalPage", nullptr, "Turn off first",
         "Desativar primeiro"},
        {"portal.done", "PCManFM::ExplorerPortalPage", nullptr, "Done: the system files were installed. Nothing was turned on: to use the ExplorerQt dialog in other apps, click Turn on.",
         "Concluído: os arquivos do sistema foram instalados. Nada foi ligado: para usar o diálogo do ExplorerQt nos outros aplicativos, clique em Ativar."},
        {"portal.failedcode", "PCManFM::ExplorerPortalPage", nullptr, "Failed (code %1). The status above shows what exists now.",
         "Falhou (código %1). O estado acima mostra o que existe agora."},
        {"portal.noagent", "PCManFM::ExplorerPortalPage", nullptr, "Failed: the system didn't open the password window (there's no polkit authentication agent in the session, or it didn't respond). Nothing was changed. Use the command below in a terminal.",
         "Falhou: o sistema não abriu a janela de senha (não há agente de autenticação do polkit na sessão, ou ele não respondeu). Nada foi alterado. Use o comando abaixo no terminal."},
        {"portal.installedtext", "PCManFM::ExplorerPortalPage", nullptr, "The ExplorerQt system files are installed. If you no longer want to use the option, you can remove them: ExplorerQt asks for the password in the system window. If the option is turned on, turn it off first, or other apps will be left without a file dialog.",
         "Os arquivos do sistema do ExplorerQt estão instalados. Se você não for mais usar a opção, pode removê-los: o ExplorerQt pede a senha na janela do sistema. Com a opção ativada, desative-a antes, senão os outros aplicativos ficam sem diálogo de arquivos."},
        {"portal.canceled", "PCManFM::ExplorerPortalPage", nullptr, "Canceled: nothing was changed.",
         "Cancelado: nada foi alterado."},
        {"portal.running", "PCManFM::ExplorerPortalPage", nullptr, "Installing the system files... enter the password in the system window.",
         "Instalando os arquivos do sistema... digite a senha na janela do sistema."},
        {"portal.removed", "PCManFM::ExplorerPortalPage", nullptr, "Done: the system files were removed.",
         "Concluído: os arquivos do sistema foram removidos."},
        {"portal.sourcepath", "PCManFM::ExplorerPortalPage", nullptr, "The installation files weren't found next to this program (a development build?). The .deb package already installs these files; for a copy without them, use scripts/portal-system-files.sh from the source code (install --prefix <installation folder>).",
         "Não encontrei os arquivos de instalação ao lado deste programa (build de desenvolvimento?). O pacote .deb já instala esses arquivos; numa cópia sem eles, use scripts/portal-system-files.sh do código-fonte (install --prefix <pasta de instalação>)."},
        {"fd.savetype", "ExplorerFileDialog", "Save dialog: the list of file types (Windows pt-BR says Tipo:, English says Save as type:)", "Save as &type:", "&Tipo:"},
        {"fd.opentype", "ExplorerFileDialog", nullptr, "Files of &type:", "&Tipo:"},
    };
}
QList<NewString> newStrings() {
    QList<NewString> all = {{"fd.saveas", "Save As", "Salvar como"}, {"fd.name", "File &name:", "&Nome:"}, {"fd.confirm", "Confirm Save As", "Confirmar Salvar como"},
            {"fd.exists", "%1 already exists.\nDo you want to replace it?", "%1 já existe.\nDeseja substituí-lo?"},
            {"fd.notfound", "File not found.\nCheck the file name and try again.", "Arquivo não encontrado.\nVerifique o nome do arquivo e tente novamente."},
            {"portal.title", "Use this dialog in other apps", "Usar este diálogo em outros aplicativos"}, {"portal.enable", "Turn on", "Ativar"},
            {"prefs.other", "Other apps", "Outros aplicativos"}, {"cli.already", "It was already enabled.", "Já estava ativado."}};
    for(const PageString& s : pageStrings()) all.append({s.key, s.english, s.portuguese});
    return all;
}
// The catalogue of `lang` without the contexts/messages of this wave (what it was before the translators delivered them), as a .qm in `share`.
bool installWithoutTheNewStrings(const QString& lang, const QString& share) {
    QFile in(QStringLiteral(TS_DIR) + QStringLiteral("/pcmanfm-qt_") + lang + QStringLiteral(".ts"));
    if(!in.open(QIODevice::ReadOnly)) return false;
    QString ts = QString::fromUtf8(in.readAll());
    ts.remove(QRegularExpression(QStringLiteral("<context>\\s*<name>(?:ExplorerFileDialog|PCManFM::ExplorerPortalPage|ExplorerPortalOptIn)</name>.*?</context>\\s*"),
                                 QRegularExpression::DotMatchesEverythingOption));
    ts.remove(QRegularExpression(QStringLiteral("<message>\\s*<source>Outros aplicativos</source>.*?</message>\\s*"), QRegularExpression::DotMatchesEverythingOption));
    QTemporaryDir tmp;
    if(!tmp.isValid()) return false;
    const QString tsPath = tmp.filePath(QStringLiteral("x.ts"));
    QFile out(tsPath);
    if(!out.open(QIODevice::WriteOnly)) return false;
    out.write(ts.toUtf8());
    out.close();
    QProcess p;
    p.start(QStringLiteral(LRELEASE_EXE), {tsPath, QStringLiteral("-qm"), share + QStringLiteral("/pcmanfm-qt_") + lang + QStringLiteral(".qm")});
    return p.waitForFinished(60000) && p.exitCode() == 0 && !ts.contains(QStringLiteral("<name>ExplorerFileDialog</name>"));
}
}  // namespace

class LanguageTest : public QObject {
    Q_OBJECT
    QTemporaryDir prefix_;
    QString exe_;
    QString exeOverride_;   // the second prefix of aLanguageThatLacksTheNewDialogStringsShowsEnglish (catalogues without them)
    QTemporaryDir strippedPrefix_;

    struct Run { QStringList lines; QString err; int code; };
    QString lineValue(const Run& r, const QString& key) const {
        for(const QString& l : r.lines) if(l.startsWith(key + QLatin1Char('='))) return l.mid(key.size() + 1);
        return QStringLiteral("<missing %1>").arg(key);
    }
    // home: private HOME; settingsKey: the [UI] Language of the profile "langtest" ("" = no file / no key); env: EXPLORERQT_LANG ("" = unset)
    Run run(const QString& mode, const QString& lcAll, const QString& settingsKey, const QString& env, bool settingsFile = true, const QStringList& extra = {}) {
        QTemporaryDir home;
        if(!home.isValid()) return {{}, QStringLiteral("no home"), -1};
        const QString dir = home.filePath(QStringLiteral(".config/explorerqt/langtest"));
        if(settingsFile) {
            QDir().mkpath(dir);
            QFile f(dir + QStringLiteral("/settings.conf"));
            if(!f.open(QIODevice::WriteOnly)) return {{}, QStringLiteral("no settings"), -1};
            QTextStream(&f) << "[Appearance]\nTheme=dark\n[Behavior]\nNewTabOpensHome=true\n" << (settingsKey.isEmpty() ? QString() : QStringLiteral("[UI]\nLanguage=%1\n").arg(settingsKey));
        }
        QProcess child;
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        for(const char* k : {"EXPLORERQT_LANG", "LANG", "LC_ALL", "LC_MESSAGES", "LANGUAGE"}) e.remove(QString::fromLatin1(k));
        e.insert(QStringLiteral("HOME"), home.path());
        e.insert(QStringLiteral("XDG_CONFIG_HOME"), home.filePath(QStringLiteral(".config")));
        e.insert(QStringLiteral("XDG_DATA_HOME"), home.filePath(QStringLiteral(".local/share")));
        e.insert(QStringLiteral("XDG_CACHE_HOME"), home.filePath(QStringLiteral(".cache")));
        e.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
        if(!lcAll.isEmpty()) { e.insert(QStringLiteral("LC_ALL"), lcAll); e.insert(QStringLiteral("LANGUAGE"), lcAll.section(QLatin1Char('.'), 0, 0)); }
        if(!env.isEmpty()) e.insert(QStringLiteral("EXPLORERQT_LANG"), env);
        child.setProcessEnvironment(e);
        child.start(exeOverride_.isEmpty() ? exe_ : exeOverride_, QStringList{mode, QStringLiteral("--profile"), QStringLiteral("langtest")} + extra);
        if(!child.waitForFinished(90000)) { child.kill(); return {{}, QStringLiteral("timeout"), -1}; }
        Run r;
        r.code = child.exitCode();
        r.lines = QString::fromUtf8(child.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        r.err = QString::fromUtf8(child.readAllStandardError());
        // keep what the child wrote for the checks that read the settings after it
        const QString conf = dir + QStringLiteral("/settings.conf");
        if(QFile::exists(conf)) { QSettings s(conf, QSettings::IniFormat); r.lines << QStringLiteral("file.language=") + s.value(QStringLiteral("UI/Language")).toString(); }
        return r;
    }
    QString shown(const Run& r) const { return r.lines.join(QStringLiteral("\n")) + QStringLiteral("\n") + r.err; }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(prefix_.isValid());
        const QString share = prefix_.filePath(QStringLiteral("share/explorerqt/translations"));
        QVERIFY(QDir().mkpath(share));
        QVERIFY(QDir().mkpath(prefix_.filePath(QStringLiteral("bin"))));
        const QString qtDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
        for(const char* lang : kLangs) {
            const QString l = QString::fromLatin1(lang);
            for(const QString& qm : QStringList{appQm() + QStringLiteral("/pcmanfm-qt_") + l + QStringLiteral(".qm"), libfmQm() + QStringLiteral("/libfm-qt_") + l + QStringLiteral(".qm"),
                                                qtDir + QStringLiteral("/qtbase_") + l + QStringLiteral(".qm")})
                if(QFileInfo::exists(qm)) QVERIFY(QFile::copy(qm, share + QLatin1Char('/') + QFileInfo(qm).fileName()));
        }
        exe_ = prefix_.filePath(QStringLiteral("bin/tst_language"));
        QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), exe_));
        QFile::setPermissions(exe_, QFile::permissions(QCoreApplication::applicationFilePath()));
        for(const char* lang : {"de", "ja", "ar", "pt_BR", "he"})
            QVERIFY2(QFileInfo::exists(share + QStringLiteral("/pcmanfm-qt_") + QString::fromLatin1(lang) + QStringLiteral(".qm")), lang);
    }

    // ---- the default is English --------------------------------------------------------------------------------------------------------------------
    void newProfileOpensInEnglishOnAPtBrDesktop() {
        const Run r = run(QStringLiteral("--lang-probe"), QStringLiteral("pt_BR.UTF-8"), QString(), QString(), /*settingsFile*/ false);
        QCOMPARE(r.code, 0);
        QCOMPARE(lineValue(r, QStringLiteral("choice")), QStringLiteral("en"));
        QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), QStringLiteral("Ascending"));    // a menu of the main window, English
        QCOMPARE(lineValue(r, QStringLiteral("app.show")), QStringLiteral("Show"));
        QCOMPARE(lineValue(r, QStringLiteral("libfm.open")), QStringLiteral("Open"));            // libfm-qt had loaded pt_BR for the desktop: dropped
        QCOMPARE(lineValue(r, QStringLiteral("qt.cancel")), QStringLiteral("Cancel"));
        QCOMPARE(lineValue(r, QStringLiteral("dir")), QStringLiteral("ltr"));
    }
    void migratedProfileWithoutTheKeyOpensInEnglish() {
        // an old settings.conf (theme, behaviour...) with no [UI] section, on pt_BR and on de
        for(const char* lc : {"pt_BR.UTF-8", "de_DE.UTF-8"}) {
            const Run r = run(QStringLiteral("--lang-probe"), QString::fromLatin1(lc), QString(), QString(), /*settingsFile*/ true);
            QCOMPARE(r.code, 0);
            QCOMPARE(lineValue(r, QStringLiteral("choice")), QStringLiteral("en"));
            QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), QStringLiteral("Ascending"));
        }
    }

    // ---- the choice picks the catalogue: by the file and by the environment (which wins) ---------------------------------------------------------------
    void settingChoosesTheCatalogue_data() {
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("ascending");
        QTest::addColumn<QString>("libfmOpen");
        QTest::addColumn<QString>("qtCancel");
        QTest::newRow("de") << "de" << "Aufsteigend" << "Öffnen" << "Abbrechen";
        QTest::newRow("pt_BR") << "pt_BR" << "Crescente" << "Abrir" << "Cancelar";
        QTest::newRow("ja") << "ja" << "" << "開く" << "キャンセル";
        QTest::newRow("ar") << "ar" << "" << "افتح" << "ألغِ";
        QTest::newRow("en") << "en" << "Ascending" << "Open" << "Cancel";
    }
    void settingChoosesTheCatalogue() {
        QFETCH(QString, code); QFETCH(QString, ascending); QFETCH(QString, libfmOpen); QFETCH(QString, qtCancel);
        const Run r = run(QStringLiteral("--lang-probe"), QStringLiteral("en_US.UTF-8"), code, QString());   // the desktop says English; the file says <code>
        QCOMPARE(r.code, 0);
        QCOMPARE(lineValue(r, QStringLiteral("choice")), code);
        QCOMPARE(lineValue(r, QStringLiteral("qt.cancel")), qtCancel);
        QCOMPARE(lineValue(r, QStringLiteral("libfm.open")), libfmOpen);
        if(!ascending.isEmpty()) QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), ascending);
    }
    void environmentChoosesTheCatalogueAndWinsOverTheFile_data() { settingChoosesTheCatalogue_data(); }
    void environmentChoosesTheCatalogueAndWinsOverTheFile() {
        QFETCH(QString, code); QFETCH(QString, ascending); QFETCH(QString, libfmOpen); QFETCH(QString, qtCancel);
        const QString other = code == QLatin1String("en") ? QStringLiteral("de") : QStringLiteral("en");
        const Run r = run(QStringLiteral("--lang-probe"), QStringLiteral("pt_BR.UTF-8"), other, code);   // file: another language; env: <code>
        QCOMPARE(r.code, 0);
        QCOMPARE(lineValue(r, QStringLiteral("choice")), code);
        QCOMPARE(lineValue(r, QStringLiteral("qt.cancel")), qtCancel);
        QCOMPARE(lineValue(r, QStringLiteral("libfm.open")), libfmOpen);
        if(!ascending.isEmpty()) QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), ascending);
    }
    void systemFollowsTheDesktop() {
        Run r = run(QStringLiteral("--lang-probe"), QStringLiteral("de_DE.UTF-8"), QStringLiteral("system"), QString());
        QCOMPARE(lineValue(r, QStringLiteral("choice")), QStringLiteral("system"));
        QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), QStringLiteral("Aufsteigend"));
        QCOMPARE(lineValue(r, QStringLiteral("qt.cancel")), QStringLiteral("Abbrechen"));
        r = run(QStringLiteral("--lang-probe"), QStringLiteral("pt_BR.UTF-8"), QStringLiteral("system"), QString());
        QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), QStringLiteral("Crescente"));
        r = run(QStringLiteral("--lang-probe"), QStringLiteral("de_DE.UTF-8"), QString(), QStringLiteral("system"));    // by the environment
        QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), QStringLiteral("Aufsteigend"));
        r = run(QStringLiteral("--lang-probe"), QStringLiteral("C"), QStringLiteral("system"), QString());               // no language at all: the source (Portuguese)
        QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), QStringLiteral("Crescente"));
    }
    void aSavedLanguageWithoutACatalogueFallsToEnglish() {
        // "zz" is saved but there is no pcmanfm-qt_zz.qm; the desktop is German: the app must show English, not a half-German mix
        Run r = run(QStringLiteral("--lang-probe"), QStringLiteral("de_DE.UTF-8"), QStringLiteral("zz"), QString());
        QCOMPARE(r.code, 0);
        QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), QStringLiteral("Ascending"));
        QCOMPARE(lineValue(r, QStringLiteral("libfm.open")), QStringLiteral("Open"));
        QCOMPARE(lineValue(r, QStringLiteral("qt.cancel")), QStringLiteral("Cancel"));
        r = run(QStringLiteral("--lang-probe"), QStringLiteral("pt_BR.UTF-8"), QString(), QStringLiteral("zz"));
        QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), QStringLiteral("Ascending"));
    }
    void aLanguageNobodyTranslatedShowsEnglish() {
        // arn: its catalogue holds no translation (docs/i18n-translations.md: none). Saved or in the environment, the app shows English, the safety net.
        for(int viaEnv = 0; viaEnv < 2; ++viaEnv) {
            const Run r = run(QStringLiteral("--lang-probe"), QStringLiteral("pt_BR.UTF-8"), viaEnv ? QString() : QStringLiteral("arn"), viaEnv ? QStringLiteral("arn") : QString());
            QCOMPARE(r.code, 0);
            QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), QStringLiteral("Ascending"));
            QCOMPARE(lineValue(r, QStringLiteral("about.original")), QStringLiteral("Original project"));
        }
    }
    void aPartialLanguageFallsBackToEnglishForWhatItLacks() {
        // lg (Luganda): 34% translated. A string it does not have shows English, one it has shows Luganda; the two differ from Portuguese either way.
        const Run r = run(QStringLiteral("--lang-probe"), QStringLiteral("pt_BR.UTF-8"), QString(), QStringLiteral("lg"));
        QCOMPARE(r.code, 0);
        QCOMPARE(lineValue(r, QStringLiteral("about.original")), QStringLiteral("Original project"));   // long/credits text: kept in English by the translator
        QVERIFY2(lineValue(r, QStringLiteral("app.ascending")) != QStringLiteral("Crescente"), qPrintable(shown(r)));
    }
    // ---- w31 FD-6: the strings of the Open/Save dialog and of the portal page ------------------------------------------------------------------------------
    // Their source is Portuguese, like the rest of the app. A language that has not translated them (the batch of the other 50 languages comes later)
    // must show the ENGLISH of the catalogue installed under it, never the Portuguese source; one that has translated them shows its own text.
    void aLanguageThatLacksTheNewDialogStringsShowsEnglish() {
        QVERIFY(strippedPrefix_.isValid());
        const QString share = strippedPrefix_.filePath(QStringLiteral("share/explorerqt/translations"));
        QVERIFY(QDir().mkpath(share));
        QVERIFY(QDir().mkpath(strippedPrefix_.filePath(QStringLiteral("bin"))));
        for(const QFileInfo& f : QDir(prefix_.filePath(QStringLiteral("share/explorerqt/translations"))).entryInfoList(QDir::Files))
            QVERIFY(QFile::copy(f.absoluteFilePath(), share + QLatin1Char('/') + f.fileName()));
        const QString exe = strippedPrefix_.filePath(QStringLiteral("bin/tst_language"));
        QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), exe));
        QFile::setPermissions(exe, QFile::permissions(QCoreApplication::applicationFilePath()));
        for(const char* lang : {"de", "ja", "ar"}) QVERIFY2(installWithoutTheNewStrings(QString::fromLatin1(lang), share), lang);
        exeOverride_ = exe;
        for(const char* lang : {"de", "ja", "ar"}) {
            const Run r = run(QStringLiteral("--lang-probe"), QStringLiteral("pt_BR.UTF-8"), QString(), QString::fromLatin1(lang));   // a pt_BR desktop: Portuguese must not leak in
            QVERIFY2(r.code == 0, qPrintable(shown(r)));
            QCOMPARE(lineValue(r, QStringLiteral("choice")), QString::fromLatin1(lang));
            QVERIFY2(lineValue(r, QStringLiteral("app.ascending")) != QStringLiteral("Crescente"), lang);   // the language itself is installed...
            for(const NewString& s : newStrings())
                QCOMPARE(lineValue(r, QString::fromLatin1(s.key)), oneLine(QString::fromUtf8(s.english)));        // ...and what it lacks answers in English
        }
        exeOverride_.clear();
    }
    void theRealCatalogueNeverShowsThePortugueseOfTheNewStrings() {
        // with whatever the shipped catalogue holds (nothing yet, or the translators' text later): not Portuguese, and not an empty string
        for(const char* lang : {"de", "ja", "ar", "he", "es", "fr", "arn", "kab", "lg", "en", "en_GB"}) {
            const Run r = run(QStringLiteral("--lang-probe"), QStringLiteral("pt_BR.UTF-8"), QString(), QString::fromLatin1(lang));
            QVERIFY2(r.code == 0, qPrintable(shown(r)));
            for(const NewString& s : newStrings()) {
                const QString v = lineValue(r, QString::fromLatin1(s.key));
                QVERIFY2(!v.isEmpty() && v != oneLine(QString::fromUtf8(s.portuguese)) && !v.startsWith(QLatin1String("<missing")), qPrintable(QStringLiteral("%1 %2 = %3").arg(QString::fromLatin1(lang), QString::fromLatin1(s.key), v)));
            }
        }
        const Run en = run(QStringLiteral("--lang-probe"), QStringLiteral("pt_BR.UTF-8"), QString(), QStringLiteral("en"));   // English is the catalogue itself
        for(const NewString& s : newStrings()) QCOMPARE(lineValue(en, QString::fromLatin1(s.key)), oneLine(QString::fromUtf8(s.english)));
        const Run pt = run(QStringLiteral("--lang-probe"), QStringLiteral("pt_BR.UTF-8"), QString(), QStringLiteral("pt_BR"));   // pt_BR: the source itself
        for(const NewString& s : newStrings()) QCOMPARE(lineValue(pt, QString::fromLatin1(s.key)), oneLine(QString::fromUtf8(s.portuguese)));
    }
    void spellingsOfTheCodeAreAccepted() {
        for(const char* spelling : {"de_DE.UTF-8", "DE", "de-DE"}) {
            const Run r = run(QStringLiteral("--lang-probe"), QString(), QString(), QString::fromLatin1(spelling));
            QCOMPARE(lineValue(r, QStringLiteral("app.ascending")), QStringLiteral("Aufsteigend"));
        }
    }

    // ---- right-to-left -----------------------------------------------------------------------------------------------------------------------------------
    void rtlLanguagesMirrorTheLayout_data() {
        QTest::addColumn<QString>("code");
        QTest::addColumn<QString>("dir");
        QTest::newRow("ar") << "ar" << "rtl";
        QTest::newRow("he") << "he" << "rtl";
        QTest::newRow("en") << "en" << "ltr";
        QTest::newRow("de") << "de" << "ltr";
        QTest::newRow("ja") << "ja" << "ltr";
    }
    void rtlLanguagesMirrorTheLayout() {
        QFETCH(QString, code); QFETCH(QString, dir);
        const QString captures = qEnvironmentVariable("EXPLORERQT_TEST_CAPTURES");
        const Run r = run(QStringLiteral("--lang-probe"), QStringLiteral("en_US.UTF-8"), QString(), code, true, captures.isEmpty() ? QStringList() : QStringList{QStringLiteral("--capture"), captures + QStringLiteral("/lang-") + code + QStringLiteral(".png")});
        QVERIFY2(r.code == 0, qPrintable(shown(r)));
        QCOMPARE(lineValue(r, QStringLiteral("dir")), dir);
        const bool rtl = dir == QLatin1String("rtl");
        // the navigation pane is on the starting edge: left in LTR, right in RTL; the address bar keeps filling the toolbar inside the window
        QCOMPARE(lineValue(r, QStringLiteral("nav.onRight")), rtl ? QStringLiteral("1") : QStringLiteral("0"));
        QCOMPARE(lineValue(r, QStringLiteral("address.inside")), QStringLiteral("1"));
        QVERIFY2(lineValue(r, QStringLiteral("address.width")).toInt() > 200, qPrintable(shown(r)));
        QVERIFY2(lineValue(r, QStringLiteral("content.width")).toInt() > 300, qPrintable(shown(r)));
    }

    // ---- Preferences: the combo and the key ---------------------------------------------------------------------------------------------------------------
    void theComboListsExactlyTheInstalledLanguages() {
        const Run r = run(QStringLiteral("--prefs-probe"), QStringLiteral("pt_BR.UTF-8"), QString(), QString());
        QVERIFY2(r.code == 0, qPrintable(shown(r)));
        QStringList got;
        for(const QString& l : r.lines) if(l.startsWith(QLatin1String("item="))) got << l.mid(5);
        QVERIFY2(got.size() >= 11, qPrintable(shown(r)));
        QCOMPARE(got.at(0), QStringLiteral("en|English"));                                      // English first (and the default)
        QCOMPARE(got.at(1), QStringLiteral("system|Follow system"));   // the app is in English (no key): the entry is in the language in use, not bilingual
        // what is installed in the prefix + English, no more, no less
        QStringList want;
        const QString share = prefix_.filePath(QStringLiteral("share/explorerqt/translations"));
        for(const QString& f : QDir(share).entryList({QStringLiteral("pcmanfm-qt_*.qm")})) {
            QTranslator t;
            if(t.load(share + QLatin1Char('/') + f) && !t.isEmpty()) want << f.mid(11, f.size() - 14);   // an empty catalogue is no language
        }
        QVERIFY(QFileInfo::exists(share + QStringLiteral("/pcmanfm-qt_arn.qm")));   // installed, but nobody translated it
        QVERIFY2(!got.filter(QStringLiteral("arn|")).size(), "arn (a copy of English) must not be offered");
        if(!want.contains(QStringLiteral("en"))) want << QStringLiteral("en");
        QStringList codes;
        for(const QString& g : got.mid(1)) codes << g.section(QLatin1Char('|'), 0, 0);
        codes.removeAll(QStringLiteral("system"));
        codes.prepend(QStringLiteral("en"));
        std::sort(codes.begin(), codes.end()); std::sort(want.begin(), want.end());
        QCOMPARE(codes, want);
        // native names
        QVERIFY2(got.contains(QStringLiteral("de|Deutsch")), qPrintable(got.join(QLatin1Char('\n'))));
        QVERIFY(got.contains(QStringLiteral("ja|日本語")));
        QVERIFY(got.contains(QStringLiteral("pt_BR|Português (Brasil)")));
        QVERIFY(got.contains(QStringLiteral("ar|العربية")));
        QVERIFY(got.contains(QStringLiteral("en_GB|English (United Kingdom)")));
        // sorted by native name after the two fixed entries
        QStringList names;
        for(const QString& g : got.mid(2)) names << g.section(QLatin1Char('|'), 1);
        QCollator collator{QLocale(QStringLiteral("en"))};
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        QStringList sorted = names;
        std::sort(sorted.begin(), sorted.end(), [&](const QString& a, const QString& b) { return collator.compare(a, b) < 0; });
        QCOMPARE(names, sorted);
        QCOMPARE(lineValue(r, QStringLiteral("current")), QStringLiteral("en"));                // no key: English is selected
        QCOMPARE(lineValue(r, QStringLiteral("restart.visible")), QStringLiteral("0"));
        QCOMPARE(lineValue(r, QStringLiteral("ai.notice")), QStringLiteral("absent"));            // the translation-by-AI notice is gone from the page
    }
    // The page is in the language IN USE (tr()), not bilingual: its entry in the list, the group title, the label and "follow the system" are
    // "Language / Language: / Follow system" in English and "Idioma / Idioma: / Seguir o sistema" in Portuguese; the language NAMES stay in their own
    // language (that is what keeps the page findable by someone who landed in a language they cannot read).
    void thePageIsInTheLanguageInUseAndNotBilingual_data() {
        QTest::addColumn<QString>("key");
        QTest::addColumn<QString>("item");
        QTest::addColumn<QString>("label");
        QTest::addColumn<QString>("system");
        QTest::newRow("en") << "en" << "Language" << "Language:" << "Follow system";
        QTest::newRow("pt_BR") << "pt_BR" << "Idioma" << "Idioma:" << "Seguir o sistema";
    }
    void thePageIsInTheLanguageInUseAndNotBilingual() {
        QFETCH(QString, key); QFETCH(QString, item); QFETCH(QString, label); QFETCH(QString, system);
        const Run r = run(QStringLiteral("--prefs-probe"), QStringLiteral("de_DE.UTF-8"), key, QString());   // the desktop says German; the file says <key>
        QVERIFY2(r.code == 0, qPrintable(shown(r)));
        QCOMPARE(lineValue(r, QStringLiteral("page.item")), item);
        QCOMPARE(lineValue(r, QStringLiteral("group.title")), item);
        QCOMPARE(lineValue(r, QStringLiteral("label.text")), label);
        QVERIFY2(shown(r).contains(QStringLiteral("item=system|") + system + QLatin1Char('\n')), qPrintable(shown(r)));
        QVERIFY2(!shown(r).contains(QStringLiteral(" / Language")) && !shown(r).contains(QStringLiteral("Idioma / ")), qPrintable(shown(r)));
        QVERIFY2(shown(r).contains(QStringLiteral("item=de|Deutsch\n")) && shown(r).contains(QStringLiteral("item=ja|日本語\n")), qPrintable(shown(r)));   // endonyms
        QCOMPARE(lineValue(r, QStringLiteral("ai.notice")), QStringLiteral("absent"));
    }
    void noLanguageShowsTheBilingualPageNames() {
        for(const char* key : {"de", "ja", "ar"}) {   // a language that has no catalogue entry for the new words yet falls back to English: still never bilingual
            const Run r = run(QStringLiteral("--prefs-probe"), QStringLiteral("en_US.UTF-8"), QString::fromLatin1(key), QString());
            QVERIFY2(r.code == 0, qPrintable(shown(r)));
            for(const char* k : {"page.item", "group.title", "label.text"}) QVERIFY2(!lineValue(r, QString::fromLatin1(k)).contains(QStringLiteral("Idioma / Language")), key);
            QCOMPARE(lineValue(r, QStringLiteral("ai.notice")), QStringLiteral("absent"));
        }
    }
    // Nothing of the interface says "these translations were made by an AI": not in the sources, not in any catalogue (the public documents are another matter).
    void theAiNoticeIsGoneFromTheSourcesAndTheCatalogues() {
        const QDir pcmanfm(QStringLiteral(TS_DIR "/.."));
        QStringList bad;
        for(const QString& f : pcmanfm.entryList({QStringLiteral("*.cpp"), QStringLiteral("*.h"), QStringLiteral("*.ui"), QStringLiteral("*.ts"), QStringLiteral("*.qrc")}, QDir::Files)) {
            QFile file(pcmanfm.filePath(f));
            if(!file.open(QIODevice::ReadOnly)) continue;
            const QString text = QString::fromUtf8(file.readAll());
            for(const QString& needle : {QStringLiteral("generated by an AI model"), QStringLiteral("reviewed by native speakers"), QStringLiteral("languageAiNotice")})
                if(text.contains(needle)) bad << f + QStringLiteral(": ") + needle;
        }
        const QDir ts(QStringLiteral(TS_DIR));
        for(const QString& f : ts.entryList({QStringLiteral("*.ts")}, QDir::Files)) {
            QFile file(ts.filePath(f));
            if(!file.open(QIODevice::ReadOnly)) continue;
            const QString text = QString::fromUtf8(file.readAll());
            if(text.contains(QStringLiteral("generated by an AI model")) || text.contains(QStringLiteral("native speakers"))) bad << f;
        }
        QVERIFY2(bad.isEmpty(), qPrintable(bad.join(QLatin1Char('\n'))));
    }
    void changingTheComboWritesTheKeyAndOffersTheRestart() {
        Run r = run(QStringLiteral("--prefs-probe"), QStringLiteral("pt_BR.UTF-8"), QString(), QString(), true, {QStringLiteral("--pick"), QStringLiteral("de")});
        QVERIFY2(r.code == 0, qPrintable(shown(r)));
        QCOMPARE(lineValue(r, QStringLiteral("file.language")), QStringLiteral("de"));          // persisted at once
        QCOMPARE(lineValue(r, QStringLiteral("restart.visible")), QStringLiteral("1"));          // "A mudança vale na próxima abertura" + "Reiniciar agora"
        r = run(QStringLiteral("--prefs-probe"), QStringLiteral("pt_BR.UTF-8"), QStringLiteral("de"), QString(), true, {QStringLiteral("--pick"), QStringLiteral("system")});
        QCOMPARE(lineValue(r, QStringLiteral("file.language")), QStringLiteral("system"));
        r = run(QStringLiteral("--prefs-probe"), QStringLiteral("pt_BR.UTF-8"), QStringLiteral("de"), QString(), true, {QStringLiteral("--pick"), QStringLiteral("de")});
        QCOMPARE(lineValue(r, QStringLiteral("restart.visible")), QStringLiteral("0"));         // already the language in use
        QCOMPARE(lineValue(r, QStringLiteral("current")), QStringLiteral("de"));
    }

    // ---- the restart reopens the same tabs ----------------------------------------------------------------------------------------------------------------
    void restartKeepsTheTabs() {
        const Run r = run(QStringLiteral("--restart-probe"), QStringLiteral("en_US.UTF-8"), QString(), QString());
        QVERIFY2(r.code == 0, qPrintable(shown(r)));
        QCOMPARE(lineValue(r, QStringLiteral("tabs")), QStringLiteral("2"));
        QCOMPARE(lineValue(r, QStringLiteral("roundtrip")), QStringLiteral("ok"));
        QCOMPARE(lineValue(r, QStringLiteral("again")), QStringLiteral("empty"));               // the file is consumed once
        QCOMPARE(lineValue(r, QStringLiteral("args.default")), QStringLiteral(""));
        QCOMPARE(lineValue(r, QStringLiteral("args.profile")), QStringLiteral("--profile work"));
    }

    // ---- pure functions ---------------------------------------------------------------------------------------------------------------------------------
    void normalizeAcceptsEveryWayToWriteACode() {
        using namespace PCManFM::ExplorerLanguage;
        QCOMPARE(normalize(QStringLiteral(" PT-br.UTF-8 ")), QStringLiteral("pt_BR"));
        QCOMPARE(normalize(QStringLiteral("SYSTEM")), QStringLiteral("system"));
        QCOMPARE(normalize(QStringLiteral("zh_cn")), QStringLiteral("zh_CN"));
        QCOMPARE(normalize(QStringLiteral("")), QString());
        QCOMPARE(effective(QString()), QStringLiteral("en"));
        QCOMPARE(effective(QStringLiteral("ja")), QStringLiteral("ja"));
        QCOMPARE(profileFromArguments({QStringLiteral("x"), QStringLiteral("-p"), QStringLiteral("a")}), QStringLiteral("a"));
        QCOMPARE(profileFromArguments({QStringLiteral("x"), QStringLiteral("--profile=b")}), QStringLiteral("b"));
        QCOMPARE(profileFromArguments({QStringLiteral("x")}), QStringLiteral("default"));
        QVERIFY(isRightToLeft(QStringLiteral("ar")) && isRightToLeft(QStringLiteral("he_IL")) && isRightToLeft(QStringLiteral("ug")));
        QVERIFY(!isRightToLeft(QStringLiteral("de")) && !isRightToLeft(QStringLiteral("C")));
    }
    // The build makes one .qm per .ts (56 languages: English, English UK, Portuguese x2 and the 52 others). Each one must load, carry ITS language and a
    // native name, and (a "full" language of docs/i18n-translations.md) translate a known message of the app; the one nobody translated (arn) is empty.
    void everyCatalogueOfTheBuildLoadsAndHasAName() {
        QDir dir(appQm());
        const QStringList files = dir.entryList({QStringLiteral("pcmanfm-qt_*.qm")}, QDir::Files);
        QCOMPARE(files.size(), 56);
        QMap<QString, QString> kind;   // code -> full|partial|none, from the generated table
        QFile doc(QStringLiteral(DOC_PATH));
        QVERIFY(doc.open(QIODevice::ReadOnly));
        for(const QString& line : QString::fromUtf8(doc.readAll()).split(QLatin1Char('\n'))) {
            const QStringList cells = line.split(QLatin1Char('|'));
            if(line.startsWith(QLatin1String("| ")) && cells.size() > 4) kind.insert(cells.at(1).trimmed(), cells.at(3).trimmed());
        }
        QStringList summary;
        int loaded = 0, empty = 0;
        for(const QString& f : files) {
            const QString code = f.mid(11, f.size() - 14);
            QTranslator t;
            QVERIFY2(t.load(dir.filePath(f)), qPrintable(f));
            if(t.isEmpty()) {
                QVERIFY2(code == QLatin1String("arn"), qPrintable(f + QStringLiteral(" is empty")));
                QVERIFY(kind.value(code).startsWith(QLatin1String("none")));
                ++empty;
                continue;
            }
            ++loaded;
            QCOMPARE(t.language(), code);                                                   // it is the catalogue of that language
            const QString name = PCManFM::ExplorerLanguage::nativeName(code);
            QVERIFY2(!name.isEmpty() && name != code, qPrintable(code + QStringLiteral(" has no native name: ") + name));
            const QString version = t.translate("ExplorerAboutDialog", "Versão");
            if(kind.value(code) == QLatin1String("full")) {
                QVERIFY2(!version.isEmpty(), qPrintable(code + QStringLiteral(": 'Versão' is not translated")));
                if(!code.startsWith(QLatin1String("pt"))) QVERIFY2(version != QStringLiteral("Versão"), qPrintable(code + QStringLiteral(" still shows the Portuguese source")));
            }
            summary << code + QLatin1Char('=') + (version.isEmpty() ? QStringLiteral("-") : version);
        }
        QCOMPARE(loaded, 55);
        QCOMPARE(empty, 1);
        qInfo().noquote() << "catalogues:" << files.size() << "loaded:" << loaded << "empty:" << empty << "\n" << summary.join(QStringLiteral("  "));
        // the codes the Preferences combo would offer from this directory are exactly the non-empty ones
        QCOMPARE(PCManFM::ExplorerLanguage::installedCodes({appQm()}).size(), loaded);
    }

};

static int probe(PCManFM::Application& app, const QStringList& args) {
    QTextStream out(stdout);
    out.setEncoding(QStringConverter::Utf8);
    const auto line = [&](const char* key, const QString& value) { out << key << '=' << value << '\n'; };
    const auto arg = [&](const QString& name) { const int i = args.indexOf(name); return i >= 0 && i + 1 < args.size() ? args.at(i + 1) : QString(); };
    const QString profile = QStringLiteral("langtest");
    app.settings().load(profile);
    const QByteArray folderConfig = (QDir::homePath() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    line("choice", app.languageChoice());
    line("dir", app.layoutDirection() == Qt::RightToLeft ? QStringLiteral("rtl") : QStringLiteral("ltr"));
    if(args.contains(QStringLiteral("--lang-probe"))) {
        line("libfm.open", T("Fm::FileMenu", "Open"));
        line("qt.cancel", T("QPlatformTheme", "Cancel"));
        line("app.show", T("MainWindow", "Mostrar"));
        line("about.original", T("ExplorerAboutDialog", "Projeto original"));
        // w31 FD-6: the Open/Save dialog, the portal page and the command line sentences (Portuguese sources; a language that lacks them shows English)
        line("fd.saveas", T("ExplorerFileDialog", "Salvar como"));
        line("fd.name", T("ExplorerFileDialog", "&Nome:"));
        line("fd.confirm", T("ExplorerFileDialog", "Confirmar Salvar como"));
        line("fd.exists", oneLine(T("ExplorerFileDialog", "%1 já existe.\nDeseja substituí-lo?")));
        line("fd.notfound", oneLine(T("ExplorerFileDialog", "Arquivo não encontrado.\nVerifique o nome do arquivo e tente novamente.")));
        line("portal.title", T("PCManFM::ExplorerPortalPage", "Usar este diálogo em outros aplicativos"));
        line("portal.enable", T("PCManFM::ExplorerPortalPage", "Ativar"));
        line("prefs.other", T("PCManFM::PreferencesDialog", "Outros aplicativos"));
        line("cli.already", T("ExplorerPortalOptIn", "Já estava ativado."));
        for(const PageString& s : pageStrings()) line(s.key, oneLine(QCoreApplication::translate(s.ctx, s.portuguese, s.comment)));
        QTemporaryDir folder;
        for(const char* name : {"Alpha", "Beta"}) QDir().mkpath(folder.filePath(QString::fromLatin1(name)));
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(folder.path().toUtf8().constData()));
        line("app.ascending", plain(window.findChild<QAction*>(QStringLiteral("actionAscending"))->text()));
        window.resize(1100, 700);
        window.show();
        QTest::qWait(600);
        auto* tree = window.findChild<QWidget*>(QStringLiteral("explorerNavTree"));
        auto* address = window.findChild<QWidget*>(QStringLiteral("explorerAddress"));
        const QRect win = window.rect();
        if(tree) {
            const QPoint c = tree->mapTo(&window, tree->rect().center());
            line("nav.onRight", c.x() > win.width() / 2 ? QStringLiteral("1") : QStringLiteral("0"));
        }
        if(address) {
            const QRect a(address->mapTo(&window, QPoint(0, 0)), address->size());
            line("address.inside", win.contains(a) ? QStringLiteral("1") : QStringLiteral("0"));
            line("address.width", QString::number(a.width()));
        }
        // the largest widget that is neither the tree nor the address bar: the file list
        int content = 0;
        for(auto* w : window.findChildren<QWidget*>()) {
            if(w->isVisible() && w->metaObject()->inherits(&QAbstractItemView::staticMetaObject) && w != tree) content = qMax(content, w->width());
        }
        line("content.width", QString::number(content));
        const QString capture = arg(QStringLiteral("--capture"));
        if(!capture.isEmpty()) window.grab().save(capture);
        out.flush();
        return 0;
    }
    if(args.contains(QStringLiteral("--prefs-probe"))) {
        auto* dialog = new PCManFM::PreferencesDialog(QStringLiteral("language"));
        dialog->show();
        auto* combo = dialog->findChild<QComboBox*>(QStringLiteral("languageMode"));
        if(!combo) { line("error", QStringLiteral("no languageMode combo")); out.flush(); return 3; }
        for(int i = 0; i < combo->count(); ++i) line("item", combo->itemData(i).toString() + QLatin1Char('|') + combo->itemText(i));
        line("current", combo->currentData().toString());
        {
            auto* page = dialog->findChild<QWidget*>(QStringLiteral("languagePage"));
            auto* list = dialog->findChild<QListWidget*>();
            auto* stack = dialog->findChild<QStackedWidget*>();
            const int row = page && stack ? stack->indexOf(page) : -1;
            line("page.item", list && row >= 0 && row < list->count() ? list->item(row)->text() : QStringLiteral("<none>"));
            auto* group = page ? page->findChild<QGroupBox*>() : nullptr;
            line("group.title", group ? group->title() : QStringLiteral("<none>"));
            QString label = QStringLiteral("<none>");
            if(page) for(auto* l : page->findChildren<QLabel*>()) if(l->buddy() == combo) label = l->text();
            line("label.text", label);
            line("ai.notice", dialog->findChild<QLabel*>(QStringLiteral("languageAiNotice")) ? QStringLiteral("present") : QStringLiteral("absent"));
        }
        const QString pick = arg(QStringLiteral("--pick"));
        if(!pick.isEmpty()) {
            const int i = combo->findData(pick);
            if(i < 0) { line("error", QStringLiteral("no item ") + pick); out.flush(); return 3; }
            combo->setCurrentIndex(i);
            QMetaObject::invokeMethod(combo, "activated", Q_ARG(int, i));
        }
        line("restart.visible", dialog->findChild<QWidget*>(QStringLiteral("languageRestart"))->isVisible() ? QStringLiteral("1") : QStringLiteral("0"));
        out.flush();
        return 0;
    }
    if(args.contains(QStringLiteral("--restart-probe"))) {
        QTemporaryDir folder;
        QDir().mkpath(folder.filePath(QStringLiteral("a")));
        QDir().mkpath(folder.filePath(QStringLiteral("b")));
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(folder.filePath(QStringLiteral("a")).toUtf8().constData()));
        window.addTab(Fm::FilePath::fromLocalPath(folder.filePath(QStringLiteral("b")).toUtf8().constData()));
        window.show();
        QTest::qWait(300);
        const QStringList tabs = window.tabPaths();
        line("tabs", QString::number(tabs.size()));
        const QString file = PCManFM::Application::writeRestartTabs(tabs);
        qputenv("EXPLORERQT_RESTORE_TABS", file.toUtf8());
        const QStringList back = PCManFM::Application::takeRestartTabs();
        line("roundtrip", back == tabs && tabs.size() == 2 && tabs.at(0).endsWith(QLatin1String("/a")) && tabs.at(1).endsWith(QLatin1String("/b")) && !QFile::exists(file) ? QStringLiteral("ok") : QStringLiteral("bad: ") + back.join(QLatin1Char(',')));
        line("again", PCManFM::Application::takeRestartTabs().isEmpty() ? QStringLiteral("empty") : QStringLiteral("again"));
        line("args.default", PCManFM::Application::restartArguments(QStringLiteral("default")).join(QLatin1Char(' ')));
        line("args.profile", PCManFM::Application::restartArguments(QStringLiteral("work")).join(QLatin1Char(' ')));
        out.flush();
        return 0;
    }
    return 2;
}

int main(int argc, char** argv) {
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    bool isProbe = false;   // a child of the tests below: its HOME, XDG_* and profile come from the parent
    for(int i = 1; i < argc; ++i) {
        const QByteArray a(argv[i]);
        isProbe = isProbe || a == "--lang-probe" || a == "--prefs-probe" || a == "--restart-probe";
    }
    if(!isProbe) {
        for(const char* key : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME"}) {
            const QString dir = isolated.filePath(QString::fromLatin1(key));
            if(!QDir().mkpath(dir)) return 2;
            qputenv(key, dir.toUtf8());
        }
    }
    PCManFM::Application app(argc, argv);
    app.init();
    const QStringList args = app.arguments();
    for(const char* mode : {"--lang-probe", "--prefs-probe", "--restart-probe"}) {
        if(args.contains(QString::fromLatin1(mode))) return probe(app, args);
    }
    LanguageTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_language.moc"
