// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 8 / L6 (i18n): behavioural tests of the catalogues for pt_BR, en and de. Every tr() that L6 touched is asserted with its
// expected text in the three languages, through the real translators (the .qm files the build makes) and the real windows/boxes.
#include "application.h"
#include "launcher.h"
#include "mainwindow.h"
#include <QtTest>
#include <QAction>
#include <QDir>
#include <QFile>
#include <QLibraryInfo>
#include <QMessageBox>
#include <QProcess>
#include <QTextStream>
#include <QTemporaryDir>
#include <QTranslator>
#include <QXmlStreamReader>
#include <libfm-qt6/core/folderconfig.h>
#include <memory>

namespace {

QString appQm() { return QStringLiteral(APP_QM_DIR); }
QString libfmQm() { return QStringLiteral(LIBFM_QM_DIR); }

// A translator from <dir>/<base>_<locale>.qm that is removed again when the guard goes out of scope.
struct Installed {
    std::unique_ptr<QTranslator> t;
    explicit Installed(const QString& base, const QString& locale, const QString& dir) : t(new QTranslator) {
        if(t->load(base + QLatin1Char('_') + locale, dir)) QCoreApplication::installTranslator(t.get());
        else t.reset();
    }
    bool ok() const { return bool(t); }
    ~Installed() { if(t) QCoreApplication::removeTranslator(t.get()); }
};

QString T(const char* ctx, const char* src) { return QCoreApplication::translate(ctx, src); }  // not tr(): QObject::tr would shadow it

QString plain(QString s) { s.remove(QLatin1Char('&')); return s; }

QMessageBox* boxNamed(const QString& name) {
    for(QWidget* w : QApplication::topLevelWidgets())
        if(auto* b = qobject_cast<QMessageBox*>(w); b && b->objectName() == name) return b;
    return nullptr;
}

// The 20 sources wave 6 changed from English to Portuguese, with what the German catalogue (upstream, keyed on the old English text)
// said and must say again, plus the English the new en catalogue gives and the Portuguese the source itself is.
struct Rekeyed { const char* ctx; const char* source; const char* de; const char* en; };
const Rekeyed kRekeyed[] = {
    {"MainWindow", "&Itens ocultos", "&Versteckte Dateien anzeigen", "Hidden &items"},
    {"MainWindow", "&Crescente", "&Aufsteigend", "&Ascending"},
    {"MainWindow", "&Decrescente", "Absteigen&d", "&Descending"},
    {"MainWindow", "&Nome", "&Nach Dateiname", "&Name"},
    {"MainWindow", "Data de &modificação", "Nach &Änderungszeit", "Date &modified"},
    {"MainWindow", "Data de c&riação", "Nach E&rstellungszeit", "Date c&reated"},
    {"MainWindow", "Hora da e&xclusão", "&Nach Löschzeit", "Dele&tion time"},
    {"MainWindow", "&Tipo", "Nach Datei&typ", "T&ype"},
    {"MainWindow", "&Proprietário", "Nach &Besitzer", "&Owner"},
    {"MainWindow", "&Grupo", "Nach &Gruppe", "&Group"},
    {"MainWindow", "Pastas pr&imeiro", "&Ordner zuerst", "Folders &first"},
    {"MainWindow", "&Ocultos por último", "Versteckte Dateien zuletzt", "Hidden &last"},
    {"MainWindow", "Diferenciar mai&úsculas e minúsculas", "Groß- /Kleinschreibung bea&chten", "Case-&sensitive"},
    {"MainWindow", "Ta&manho", "Nach Datei&größe", "Si&ze"},
    {"MainWindow", "Abrir no &Terminal", "&Terminal öffnen", "Open in &Terminal"},
    {"MainWindow", "Mi&niaturas", "Vorschaubilder a&nzeigen", "Thumb&nails"},
    {"MainWindow", "Miniaturas", "Vorschaubilder anzeigen", "Thumbnails"},
    {"PCManFM::View", "Abrir em nova &guia", "Öffnen in neuem &Reiter", "Open in new &tab"},
    {"PCManFM::View", "Abrir em nova &janela", "In neuem &Fenster öffnen", "Open in new &window"},
    {"PCManFM::View", "Abrir no &Terminal", "Im Termina&l öffnen", "Open in &Terminal"},
};

struct Launcher7 { const char* source; const char* ptBr; };
const Launcher7 kLauncher[] = {
    {"No application associated", "Nenhum aplicativo associado"},
    {"No application is associated with this file type.", "Nenhum aplicativo está associado a este tipo de arquivo."},
    {"Use \"Open with\" to choose an application.", "Use “Abrir com” para escolher um aplicativo."},
    {"Application chooser unavailable", "Seletor de aplicativos indisponível"},
    {"The application chooser is not available in this environment (the libmenu-cache helper \"menu-cached\" was not found).",
     "O seletor de aplicativos não está disponível neste ambiente (o auxiliar “menu-cached” da libmenu-cache não foi encontrado)."},
    {"The Applications view is not available in this environment (the libmenu-cache helper \"menu-cached\" was not found).",
     "A exibição de Aplicativos não está disponível neste ambiente (o auxiliar “menu-cached” da libmenu-cache não foi encontrado)."},
    {"Choose an application", "Escolher um aplicativo"},
};

}  // namespace

class I18nTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    // (a) the launcher messages: context "PCManFM::Launcher", translated in pt_BR, English (source) elsewhere.
    void launcherMessagesAreTranslatedInPtBr() {
        Installed pt(QStringLiteral("pcmanfm-qt"), QStringLiteral("pt_BR"), appQm());
        QVERIFY(pt.ok());
        for(const auto& m : kLauncher) QCOMPARE(T("PCManFM::Launcher", m.source), QString::fromUtf8(m.ptBr));
        PCManFM::Launcher::showNoAppMessage(nullptr);
        auto* box = boxNamed(QStringLiteral("explorerNoAppMessage"));
        QVERIFY(box);
        QCOMPARE(box->windowTitle(), QStringLiteral("Nenhum aplicativo associado"));
        QCOMPARE(box->text(), QStringLiteral("Nenhum aplicativo está associado a este tipo de arquivo."));
        QCOMPARE(box->informativeText(), QStringLiteral("Use “Abrir com” para escolher um aplicativo."));
        delete box;
        PCManFM::Launcher::showChooserUnavailableMessage(nullptr, QString());
        box = boxNamed(QStringLiteral("explorerChooserUnavailableMessage"));
        QVERIFY(box);
        QCOMPARE(box->windowTitle(), QStringLiteral("Seletor de aplicativos indisponível"));
        QVERIFY2(box->text().startsWith(QStringLiteral("O seletor de aplicativos não está disponível")), qPrintable(box->text()));
        delete box;
        PCManFM::Launcher::showMenuUnavailableMessage(nullptr);
        box = boxNamed(QStringLiteral("explorerChooserUnavailableMessage"));
        QVERIFY(box);
        QVERIFY2(box->text().startsWith(QStringLiteral("A exibição de Aplicativos não está disponível")), qPrintable(box->text()));
        delete box;
    }
    void launcherMessagesStayEnglishInEnAndDe() {
        for(const char* loc : {"en", "de"}) {
            Installed t(QStringLiteral("pcmanfm-qt"), QString::fromLatin1(loc), appQm());
            QVERIFY(t.ok());
            for(const auto& m : kLauncher) QCOMPARE(T("PCManFM::Launcher", m.source), QString::fromUtf8(m.source));
            PCManFM::Launcher::showNoAppMessage(nullptr);
            auto* box = boxNamed(QStringLiteral("explorerNoAppMessage"));
            QVERIFY(box);
            QCOMPARE(box->windowTitle(), QStringLiteral("No application associated"));
            delete box;
        }
    }

    // (b) 'Output': libfm-qt's own pt/pt_BR catalogues say "Destino"; the app overrides it with "Saída".
    void outputTitleIsSaidaInPortugueseAndNotDestino() {
        for(const char* loc : {"pt_BR", "pt"}) {
            const QString l = QString::fromLatin1(loc);
            Installed fm(QStringLiteral("libfm-qt"), l, libfmQm());
            QVERIFY2(fm.ok(), qPrintable(libfmQm()));
            // the defect, in libfm-qt's catalogue (not ours to change): both message boxes say "Destino"
            QCOMPARE(T("Fm::FileMenu", "Output"), QStringLiteral("Destino"));
            QCOMPARE(T("Fm::FolderMenu", "Output"), QStringLiteral("Destino"));
            Installed app(QStringLiteral("pcmanfm-qt"), l, appQm());  // installed after libfm's, like Application::init()
            QVERIFY(app.ok());
            QCOMPARE(T("Fm::FileMenu", "Output"), QStringLiteral("Saída"));
            QCOMPARE(T("Fm::FolderMenu", "Output"), QStringLiteral("Saída"));
            if(l == QLatin1String("pt_BR")) QCOMPARE(T("Fm::FileMenu", "Open"), QStringLiteral("Abrir"));  // the rest of libfm-qt's catalogue stays
        }
        // other languages keep libfm-qt's wording (de: Ausgabe)
        Installed fm(QStringLiteral("libfm-qt"), QStringLiteral("de"), libfmQm());
        Installed app(QStringLiteral("pcmanfm-qt"), QStringLiteral("de"), appQm());
        QVERIFY(fm.ok() && app.ok());
        QCOMPARE(T("Fm::FileMenu", "Output"), QStringLiteral("Ausgabe"));
    }

    // (d) libfm-qt's catalogue is found where the install puts it, even when libfm-qt itself found nothing.
    void libfmCatalogueIsFoundInTheInstalledShare() {
        QTemporaryDir prefix; QVERIFY(prefix.isValid());
        const QString share = prefix.filePath(QStringLiteral("share/win11-explorer-qt/translations"));
        QVERIFY(QDir().mkpath(share));
        QVERIFY(QDir().mkpath(prefix.filePath(QStringLiteral("bin"))));
        QVERIFY(QFile::copy(libfmQm() + QStringLiteral("/libfm-qt_pt_BR.qm"), share + QStringLiteral("/libfm-qt_pt_BR.qm")));

        QTranslator libfm;  // what libfm-qt leaves behind in a relocated install: it looked in its absolute build path and found nothing
        QVERIFY(libfm.isEmpty());
        QCoreApplication::installTranslator(&libfm);
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&libfm); });
        // RED (before the fix): the context menu of libfm-qt stays in English although the locale is pt_BR
        QCOMPARE(T("Fm::FolderMenu", "Show Hidden"), QStringLiteral("Show Hidden"));
        QCOMPARE(T("Fm::FileMenu", "Open"), QStringLiteral("Open"));
        // GREEN: the app loads the catalogue from <bin>/../share/win11-explorer-qt/translations
        const QStringList dirs = PCManFM::Application::translationDirs(prefix.filePath(QStringLiteral("bin")));
        QVERIFY(PCManFM::Application::ensureLibfmCatalogue(libfm, QStringLiteral("pt_BR"), dirs));
        QCOMPARE(T("Fm::FolderMenu", "Show Hidden"), QStringLiteral("Mostrar Ocultos"));
        QCOMPARE(T("Fm::FileMenu", "Open"), QStringLiteral("Abrir"));
        QCOMPARE(T("Fm::FileMenu", "Open With..."), QStringLiteral("Abrir com..."));
        QCOMPARE(T("Fm::FileMenu", "Create &New"), QStringLiteral("Criar &Novo(a)"));
        QCOMPARE(T("Fm::FolderMenu", "Sorting"), QStringLiteral("Classificação"));
        QCOMPARE(T("Fm::FolderMenu", "Folder Pr&operties"), QStringLiteral("Pr&opriedades da Pasta"));
        QCOMPARE(T("Fm::FolderMenu", "Select &All"), QStringLiteral("Selecionar &Tudo"));
        QCOMPARE(T("Fm::FileMenu", "Compress"), QStringLiteral("Comprimir"));
        QCOMPARE(T("Fm::FileMenu", "Properties"), QStringLiteral("Propriedades"));
        // a translator libfm-qt did fill is left alone
        QVERIFY(PCManFM::Application::ensureLibfmCatalogue(libfm, QStringLiteral("de"), dirs));
        QCOMPARE(T("Fm::FileMenu", "Open"), QStringLiteral("Abrir"));
        // no catalogue for the locale: nothing is claimed
        QTranslator none;
        QVERIFY(!PCManFM::Application::ensureLibfmCatalogue(none, QStringLiteral("xx_YY"), dirs));
    }
    // ... and the same for Qt's own strings (standard buttons, file dialog): qtbase_<locale>.qm, from Qt's TranslationsPath or, in a
    // relocated prefix whose qt.conf has no translations/, from the install's own directory.
    void qtBaseCatalogueGivesTheStandardButtons() {
        const QString qtDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
        QCOMPARE(T("QPlatformTheme", "Cancel"), QStringLiteral("Cancel"));
        QTranslator base;
        QVERIFY(PCManFM::Application::loadCatalogue(base, QStringLiteral("qtbase"), QStringLiteral("pt_BR"),
                                                    PCManFM::Application::qtTranslationDirs(QCoreApplication::applicationDirPath())));
        QCoreApplication::installTranslator(&base);
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&base); });
        QCOMPARE(T("QPlatformTheme", "Cancel"), QStringLiteral("Cancelar"));
        QCOMPARE(T("QPlatformTheme", "&Yes"), QStringLiteral("&Sim"));
        QCOMPARE(T("QPlatformTheme", "&No"), QStringLiteral("&Não"));
        // and from the install's own directory when Qt's TranslationsPath is empty (the portable prefix)
        QTemporaryDir prefix; QVERIFY(prefix.isValid());
        const QString share = prefix.filePath(QStringLiteral("share/win11-explorer-qt/translations"));
        QVERIFY(QDir().mkpath(share));
        QVERIFY(QFile::copy(qtDir + QStringLiteral("/qtbase_de.qm"), share + QStringLiteral("/qtbase_de.qm")));
        QTranslator de;
        QVERIFY(PCManFM::Application::loadCatalogue(de, QStringLiteral("qtbase"), QStringLiteral("de"),
                                                    PCManFM::Application::translationDirs(prefix.filePath(QStringLiteral("bin")))));
        QVERIFY(!de.isEmpty());
    }

    // (c) the 20 strings wave 6 wrote in Portuguese: Portuguese in pt_BR (the source), English in en and en_GB, German again in de.
    void rewrittenSourcesAreEnglishInEn() {
        for(const char* loc : {"en", "en_GB"}) {
            Installed t(QStringLiteral("pcmanfm-qt"), QString::fromLatin1(loc), appQm());
            QVERIFY2(t.ok(), loc);
            for(const auto& r : kRekeyed) QCOMPARE(T(r.ctx, r.source), QString::fromUtf8(r.en));
        }
    }
    void rewrittenSourcesAreGermanAgainInDe() {
        Installed t(QStringLiteral("pcmanfm-qt"), QStringLiteral("de"), appQm());
        QVERIFY(t.ok());
        for(const auto& r : kRekeyed) QCOMPARE(T(r.ctx, r.source), QString::fromUtf8(r.de));
    }
    void rewrittenSourcesAreThePortugueseInPtBr() {
        Installed t(QStringLiteral("pcmanfm-qt"), QStringLiteral("pt_BR"), appQm());
        QVERIFY(t.ok());
        for(const auto& r : kRekeyed) QCOMPARE(T(r.ctx, r.source), QString::fromUtf8(r.source));
    }
    // The real window, not only the catalogue: Classificar/Mostrar of main-win.ui in each language.
    void mainWindowMenusFollowTheLocale() {
        struct Row { const char* action; const char* pt; const char* en; const char* de; };
        const Row rows[] = {
            {"actionAscending", "Crescente", "Ascending", "Aufsteigend"},
            {"actionDescending", "Decrescente", "Descending", "Absteigend"},
            {"actionByFileName", "Nome", "Name", "Nach Dateiname"},
            {"actionByMTime", "Data de modificação", "Date modified", "Nach Änderungszeit"},
            {"actionShowHidden", "Itens ocultos", "Hidden items", "Versteckte Dateien anzeigen"},
            {"actionShowThumbnails", "Miniaturas", "Thumbnails", "Vorschaubilder anzeigen"},
            {"actionFolderFirst", "Pastas primeiro", "Folders first", "Ordner zuerst"},
        };
        const struct { const char* locale; int col; } langs[] = {{"pt_BR", 0}, {"en", 1}, {"de", 2}};
        for(const auto& lang : langs) {
            Installed t(QStringLiteral("pcmanfm-qt"), QString::fromLatin1(lang.locale), appQm());
            QVERIFY(t.ok());
            QTemporaryDir folder; QVERIFY(folder.isValid());
            PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(folder.path().toUtf8().constData()));
            for(const auto& r : rows) {
                auto* a = window.findChild<QAction*>(QString::fromLatin1(r.action));
                QVERIFY2(a, r.action);
                const char* want = lang.col == 0 ? r.pt : lang.col == 1 ? r.en : r.de;
                QCOMPARE(plain(a->text()), QString::fromUtf8(want));
            }
        }
    }

    // (d) the real Application::init() in a relocated prefix (bin/ + share/win11-explorer-qt/translations, as `cmake --install` lays it
    // out), run as a child process with the locale of each language: what the user sees, from libfm-qt's context menu to Qt's buttons.
    void realInitShowsEachLanguageEverywhere() {
        QTemporaryDir prefix; QVERIFY(prefix.isValid());
        const QString share = prefix.filePath(QStringLiteral("share/win11-explorer-qt/translations"));
        QVERIFY(QDir().mkpath(share));
        QVERIFY(QDir().mkpath(prefix.filePath(QStringLiteral("bin"))));
        const QString qtDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
        for(const char* lang : {"pt_BR", "en", "de"}) {
            const QString l = QString::fromLatin1(lang);
            for(const QString& qm : QStringList{appQm() + QStringLiteral("/pcmanfm-qt_") + l + QStringLiteral(".qm"),
                                                libfmQm() + QStringLiteral("/libfm-qt_") + l + QStringLiteral(".qm"),
                                                qtDir + QStringLiteral("/qtbase_") + l + QStringLiteral(".qm")})
                if(QFileInfo::exists(qm)) QVERIFY(QFile::copy(qm, share + QLatin1Char('/') + QFileInfo(qm).fileName()));
        }
        const QString exe = prefix.filePath(QStringLiteral("bin/tst_i18n"));
        QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), exe));
        QFile::setPermissions(exe, QFile::permissions(QCoreApplication::applicationFilePath()));

        struct Expect { const char* locale; std::vector<const char*> lines; };
        const Expect expect[] = {
            {"pt_BR.UTF-8", {"libfm.open=Abrir", "libfm.openwith=Abrir com...", "libfm.createnew=Criar &Novo(a)", "libfm.selectall=Selecionar &Tudo",
                              "libfm.sorting=Classificação", "libfm.showhidden=Mostrar Ocultos", "libfm.folderprops=Pr&opriedades da Pasta",
                              "libfm.compress=Comprimir", "libfm.properties=Propriedades", "libfm.output=Saída", "qt.cancel=Cancelar", "qt.yes=&Sim",
                              "app.ascending=Crescente", "app.sortbyname=Nome", "app.noapp=Nenhum aplicativo associado"}},
            {"en_US.UTF-8", {"libfm.open=Open", "libfm.showhidden=Show Hidden", "libfm.output=Output", "qt.cancel=Cancel", "qt.yes=&Yes",
                             "app.ascending=Ascending", "app.sortbyname=Name", "app.noapp=No application associated"}},
            {"de_DE.UTF-8", {"libfm.open=Öffnen", "libfm.showhidden=Versteckte anzeigen", "libfm.output=Ausgabe", "qt.cancel=Abbrechen", "qt.yes=&Ja",
                             "app.ascending=Aufsteigend", "app.sortbyname=Nach Dateiname", "app.noapp=No application associated"}},
        };
        for(const auto& e : expect) {
            QProcess child;
            QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
            env.insert(QStringLiteral("LC_ALL"), QString::fromLatin1(e.locale));
            env.insert(QStringLiteral("LANGUAGE"), QString::fromLatin1(e.locale).section(QLatin1Char('.'), 0, 0));  // glibc/Qt give LANGUAGE precedence
            env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            child.setProcessEnvironment(env);
            child.start(exe, {QStringLiteral("--i18n-probe")});
            QVERIFY2(child.waitForFinished(60000), qPrintable(QString::fromLatin1(e.locale)));
            const QString out = QString::fromUtf8(child.readAllStandardOutput());
            QVERIFY2(child.exitCode() == 0, qPrintable(out + QString::fromUtf8(child.readAllStandardError())));
            const QStringList got = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            for(const char* raw : e.lines) {
                const QString line = QString::fromUtf8(raw);
                QVERIFY2(got.contains(line), qPrintable(QString::fromLatin1(e.locale) + QStringLiteral(": missing ") + line + QStringLiteral(" in\n") + out));
            }
        }
    }

    // The en catalogue leaves no Portuguese source untranslated (accented letters or Portuguese function words in an unfinished message).
    void enCatalogueCoversEveryPortugueseSource() {
        for(const char* name : {"pcmanfm-qt_en.ts", "pcmanfm-qt_en_GB.ts"}) {
            QFile f(QDir(QStringLiteral(TS_DIR)).filePath(QString::fromLatin1(name)));
            QVERIFY2(f.open(QIODevice::ReadOnly), name);
            QXmlStreamReader xml(&f);
            const QRegularExpression pt(QStringLiteral("[áàâãéêíóôõúç]|\\b(não|você|para|uma|arquivo|pasta|menu de|esta|este)\\b"),
                                        QRegularExpression::CaseInsensitiveOption);
            QString ctx, src; bool unfinished = false; QStringList bad; int finished = 0;
            while(!xml.atEnd()) {
                xml.readNext();
                if(!xml.isStartElement()) continue;
                if(xml.name() == QLatin1String("name")) ctx = xml.readElementText();
                else if(xml.name() == QLatin1String("source")) src = xml.readElementText();
                else if(xml.name() == QLatin1String("translation")) {
                    const auto type = xml.attributes().value(QStringLiteral("type"));
                    unfinished = type == QLatin1String("unfinished");
                    const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements);
                    if(!unfinished && !text.isEmpty()) ++finished;
                    if((unfinished || text.isEmpty()) && type != QLatin1String("vanished") && type != QLatin1String("obsolete") && pt.match(src).hasMatch())
                        bad << ctx + QStringLiteral(": ") + src.left(60);
                }
            }
            QVERIFY2(!xml.hasError(), qPrintable(QString::fromLatin1(name) + QStringLiteral(": ") + xml.errorString() + QStringLiteral(" line %1").arg(xml.lineNumber())));
            QVERIFY2(bad.isEmpty(), qPrintable(QString::fromLatin1(name) + QStringLiteral(": ") + QString::number(bad.size()) + QStringLiteral(" untranslated, e.g. ") + bad.mid(0, 5).join(QStringLiteral(" | "))));
            QVERIFY2(finished > 600, name);
        }
    }
};

int main(int argc, char** argv) {
    QTemporaryDir isolated;
    if(!isolated.isValid()) return 2;
    for(const char* key : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_CACHE_HOME", "XDG_STATE_HOME"}) {
        const QString dir = isolated.filePath(QString::fromLatin1(key));
        if(!QDir().mkpath(dir)) return 2;
        qputenv(key, dir.toUtf8());
    }
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(QStringLiteral("i18n-test"));
    const auto folderConfig = (isolated.filePath(QStringLiteral("folders.conf"))).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    if(app.arguments().contains(QStringLiteral("--i18n-probe"))) {  // child of realInitShowsEachLanguageEverywhere
        QTextStream out(stdout);
        out.setEncoding(QStringConverter::Utf8);
        const auto line = [&](const char* key, const QString& value) { out << key << '=' << value << '\n'; };
        line("libfm.open", T("Fm::FileMenu", "Open"));
        line("libfm.openwith", T("Fm::FileMenu", "Open With..."));
        line("libfm.createnew", T("Fm::FileMenu", "Create &New"));
        line("libfm.selectall", T("Fm::FolderMenu", "Select &All"));
        line("libfm.sorting", T("Fm::FolderMenu", "Sorting"));
        line("libfm.showhidden", T("Fm::FolderMenu", "Show Hidden"));
        line("libfm.folderprops", T("Fm::FolderMenu", "Folder Pr&operties"));
        line("libfm.compress", T("Fm::FileMenu", "Compress"));
        line("libfm.properties", T("Fm::FileMenu", "Properties"));
        line("libfm.output", T("Fm::FileMenu", "Output"));
        line("qt.cancel", T("QPlatformTheme", "Cancel"));
        line("qt.yes", T("QPlatformTheme", "&Yes"));
        QTemporaryDir folder;
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(folder.path().toUtf8().constData()));
        line("app.ascending", plain(window.findChild<QAction*>(QStringLiteral("actionAscending"))->text()));
        line("app.sortbyname", plain(window.findChild<QAction*>(QStringLiteral("actionByFileName"))->text()));
        PCManFM::Launcher::showNoAppMessage(nullptr);
        line("app.noapp", boxNamed(QStringLiteral("explorerNoAppMessage"))->windowTitle());
        out.flush();
        return 0;
    }
    I18nTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_i18n.moc"
