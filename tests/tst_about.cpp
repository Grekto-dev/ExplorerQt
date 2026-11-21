// SPDX-License-Identifier: GPL-2.0-or-later
#include "application.h"
#include "explorericons.h"
#include "mainwindow.h"
#include "folder11_fixture.h"

#include <QAction>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QPlainTextEdit>
#include <QScopeGuard>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTextDocument>
#include <QTimer>
#include <QTranslator>
#include <QtTest>

namespace {
    QString renderedText(const QLabel& label);
    template<typename Check>
    void inspectAbout(Check check) {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(directory.path().toUtf8().constData()));
        auto* action = window.findChild<QAction*>(QStringLiteral("actionAbout"));
        QVERIFY(action);
        QVERIFY(action->isEnabled());
        bool inspected = false;
        QTimer::singleShot(0, &window, [&] {
            auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            const auto close = qScopeGuard([&] { dialog->reject(); });
            QCOMPARE(dialog->objectName(), QStringLiteral("AboutDialog"));
            inspected = true;
            check(dialog);
        });
        action->trigger();
        QVERIFY(inspected);
    }

    void checkFolder11(QDialog* dialog, bool loaded) {
        auto* tabs = dialog->findChild<QTabWidget*>();
        auto* notices = dialog->findChild<QWidget*>(QStringLiteral("thirdPartyTab"));
        QVERIFY(tabs);
        QVERIFY(notices);
        tabs->setCurrentWidget(notices);
        auto* credits = notices->findChild<QLabel*>(QStringLiteral("thirdPartyCredits"));
        QVERIFY(credits && credits->isVisible());
        const QString thirdParty = renderedText(*credits);
        QVERIFY(thirdParty.contains(QStringLiteral("libfm-qt (LXQt) — LGPL-2.1-or-later")));
        QVERIFY(thirdParty.contains(QStringLiteral("Fluent UI System Icons — MIT")));
        QVERIFY(thirdParty.contains(QStringLiteral("Selawik — SIL OFL 1.1")));
        auto* credit = dialog->findChild<QLabel*>(QStringLiteral("folder11Credit"));
        QVERIFY(credit);
        auto* status = dialog->findChild<QLabel*>(QStringLiteral("folder11Status"));
        QVERIFY(status && status->isVisible());
        // Nothing of Folder11 may be shown or claimed unless the provider really loaded it.
        QCOMPARE(credit->isVisible(), loaded);
        if(loaded) {
            QCOMPARE(renderedText(*credit), QStringLiteral("Folder11 — Icon11 Community (local theme, personal use only)"));
            QVERIFY(credit->openExternalLinks());
            QVERIFY(credit->text().contains(QStringLiteral("href=\"https://github.com/icon11-community/Folder11\"")));
            QCOMPARE(status->text(), QStringLiteral("Folder11 personal theme loaded."));
        } else {
            QCOMPARE(status->text(), QStringLiteral("Optional local theme, not included in the application."));
            QVERIFY(!thirdParty.contains(QStringLiteral("Folder11")));
        }
    }

    QString renderedText(const QLabel& label) {
        if(label.textFormat() != Qt::RichText) return label.text();
        QTextDocument document;
        document.setHtml(label.text());
        return document.toPlainText();
    }
} // namespace

class AboutTest : public QObject {
    Q_OBJECT

private Q_SLOTS:
    void dialogKeepsForkAndUpstreamCredits() {
        inspectAbout([](QDialog* dialog) {
            QStringList labels;
            QStringList links;
            for(auto* label : dialog->findChildren<QLabel*>()) {
                if(label->isVisible()) labels << renderedText(*label);
                if(label->openExternalLinks()) links << label->text();
            }
            const QString header = labels.join(QLatin1Char('\n'));
            const QString hyperlinks = links.join(QLatin1Char('\n'));
            QVERIFY(header.contains(QStringLiteral("Grekto Explorer")));
            QVERIFY(header.contains(QCoreApplication::applicationVersion()));
            // One authority: the CMake GREKTO_EXPLORER_VERSION (also --version, the man page and the .deb).
            QCOMPARE(QCoreApplication::applicationVersion(), QStringLiteral(EXPECTED_FORK_VERSION));
            QVERIFY(header.contains(QStringLiteral("Version: ") + QStringLiteral(EXPECTED_FORK_VERSION)));
            QVERIFY(header.contains(QStringLiteral("PCManFM-Qt 2.4.1")));
            QVERIFY(hyperlinks.contains(QStringLiteral("href=\"https://github.com/lxqt/pcmanfm-qt\"")));
            QVERIFY(hyperlinks.contains(QStringLiteral("href=\"https://github.com/lxqt/pcmanfm-qt/wiki\"")));

            QStringList texts;
            for(auto* credit : dialog->findChildren<QPlainTextEdit*>()) texts << credit->toPlainText();
            const QString upstream = texts.join(QLatin1Char('\n'));
            QVERIFY(header.contains(QStringLiteral("Grekto and contributors")));
            QVERIFY(upstream.contains(QStringLiteral("Hong Jen Yee (PCMan) <pcman.tw@gmail.com>")));
            QVERIFY2(upstream.contains(QStringLiteral("GNU General Public License")), qPrintable(upstream));
        });
    }

    void folder11CreditReflectsOnlyTheProviderBoolean_data() {
        QTest::addColumn<QVariant>("token");
        QTest::addColumn<bool>("loaded");
        QTest::newRow("ausente") << QVariant() << false;
        QTest::newRow("inativo") << QVariant(false) << false;
        QTest::newRow("string-nao-e-token") << QVariant(QStringLiteral("true")) << false;
        QTest::newRow("inteiro-nao-e-token") << QVariant(1) << false;
        QTest::newRow("carregado") << QVariant(true) << true;
    }

    void folder11CreditReflectsOnlyTheProviderBoolean() {
        QFETCH(QVariant, token);
        QFETCH(bool, loaded);
        constexpr auto name = "grektoFolder11PersonalActive";
        const auto old = qApp->property(name);
        const auto restore = qScopeGuard([&] { qApp->setProperty(name, old); });
        qApp->setProperty(name, token);
        inspectAbout([&](QDialog* dialog) {
            auto* tabs = dialog->findChild<QTabWidget*>();
            auto* notices = dialog->findChild<QWidget*>(QStringLiteral("thirdPartyTab"));
            QVERIFY(tabs);
            QVERIFY(notices);
            tabs->setCurrentWidget(notices);
            auto* credits = notices->findChild<QLabel*>(QStringLiteral("thirdPartyCredits"));
            QVERIFY(credits && credits->isVisible());
            const QString thirdParty = renderedText(*credits);
            QVERIFY(thirdParty.contains(QStringLiteral("libfm-qt (LXQt) — LGPL-2.1-or-later")));
            QVERIFY(thirdParty.contains(QStringLiteral("Fluent UI System Icons — MIT")));
            QVERIFY(thirdParty.contains(QStringLiteral("Selawik — SIL OFL 1.1")));
            checkFolder11(dialog, loaded);
        });
    }

    // Real provider (ExplorerIcons::installTheme + Folder11Personal) on a synthetic pack; the CTest entry
    // explorer-about-folder11 runs it with EXPLORER_TEST_FOLDER11=1, explorer-about with 0 (no pack).
    void realProviderDrivesTheCredit() {
        const bool packPresent = qEnvironmentVariableIntValue("EXPLORER_TEST_FOLDER11") == 1;
        constexpr auto name = "grektoFolder11PersonalActive";
        const auto old = qApp->property(name);
        const auto restore = qScopeGuard([&] { qApp->setProperty(name, old); });
        qApp->setProperty(name, QVariant());
        PCManFM::ExplorerIcons::installTheme();
        const QVariant token = qApp->property(name);
        QVERIFY(token.metaType() == QMetaType::fromType<bool>());
        QCOMPARE(token.toBool(), packPresent);
        inspectAbout([&](QDialog* dialog) { checkFolder11(dialog, packPresent); });
    }

    void portugueseComesFromTheTranslationFile() {
        QTranslator translator;
        QVERIFY2(translator.load(QStringLiteral("pcmanfm-qt_pt_BR"), QStringLiteral(EXPLORER_QM_DIR)),
                 "pcmanfm-qt_pt_BR.qm is missing from the build tree");
        QVERIFY(QCoreApplication::installTranslator(&translator));
        const auto remove = qScopeGuard([&] { QCoreApplication::removeTranslator(&translator); });
        constexpr auto name = "grektoFolder11PersonalActive";
        const auto old = qApp->property(name);
        const auto restore = qScopeGuard([&] { qApp->setProperty(name, old); });
        for(const bool loaded : {false, true}) {
            qApp->setProperty(name, loaded);
            inspectAbout([&](QDialog* dialog) {
                auto* tabs = dialog->findChild<QTabWidget*>();
                tabs->setCurrentWidget(dialog->findChild<QWidget*>(QStringLiteral("thirdPartyTab")));
                const auto status = dialog->findChild<QLabel*>(QStringLiteral("folder11Status"))->text();
                QCOMPARE(status, loaded ? QStringLiteral("Tema pessoal Folder11 carregado.")
                                        : QStringLiteral("Tema local opcional, não incluído no aplicativo."));
                auto* credit = dialog->findChild<QLabel*>(QStringLiteral("folder11Credit"));
                QCOMPARE(credit->isVisible(), loaded);
                QVERIFY(renderedText(*credit).contains(QStringLiteral("tema local, somente uso pessoal")));
                QCOMPARE(dialog->findChild<QLabel*>(QStringLiteral("forkAuthors"))->text(), QStringLiteral("Grekto e contribuidores"));
            });
        }
    }

    void runtimeIdentitiesDoNotFollowTheAboutBrand() {
        QCOMPARE(QCoreApplication::applicationName(), QStringLiteral("win11-explorer-qt"));
        QCOMPARE(QGuiApplication::desktopFileName(), QStringLiteral("win11-explorer-qt"));
        QCOMPARE(QGuiApplication::applicationDisplayName(), QStringLiteral("Win11 Explorer Qt"));
        const auto& bus = QDBusConnection::sessionBus();
        QVERIFY(bus.isConnected());
        const auto owner = bus.interface()->serviceOwner(QStringLiteral("org.grekto.Win11ExplorerQt"));
        QVERIFY(owner.isValid());
        QCOMPARE(owner.value(), bus.baseService());
        auto* app = static_cast<PCManFM::Application*>(qApp);
        QCOMPARE(app->settings().profileDir(QStringLiteral("default")),
                 qEnvironmentVariable("XDG_CONFIG_HOME") + QStringLiteral("/win11-explorer-qt/default"));
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    for(const char* name : {"cfg", "cache", "data", "runtime"}) {
        if(!QDir(home.path()).mkdir(QString::fromLatin1(name))) return 2;
    }
    const QString runtime = home.filePath(QStringLiteral("runtime"));
    if(!QFile::setPermissions(runtime, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner)) return 2;
    if(qEnvironmentVariableIntValue("EXPLORER_TEST_FOLDER11") == 1) {
        const QString pack = home.filePath(QStringLiteral("cfg/win11-explorer-qt/folder11-personal"));
        QFile svg(pack + QStringLiteral("/folder.svg"));
        const QByteArray bytes(kSyntheticFolder);
        if(!QDir().mkpath(pack) || !svg.open(QIODevice::WriteOnly) || svg.write(bytes) != bytes.size() || !svg.flush()) return 2;
    }
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", home.filePath(QStringLiteral("cfg")).toUtf8());
    qputenv("XDG_CACHE_HOME", home.filePath(QStringLiteral("cache")).toUtf8());
    qputenv("XDG_DATA_HOME", home.filePath(QStringLiteral("data")).toUtf8());
    qputenv("XDG_RUNTIME_DIR", runtime.toUtf8());
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("LANG", "C.UTF-8");
    qunsetenv("LANGUAGE"); // Qt message locale can otherwise come from the host's LANGUAGE.
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    PCManFM::Application app(argc, argv);
    app.setQuitOnLastWindowClosed(false);
    app.init();
    app.settings().load(QStringLiteral("about-test"));
    AboutTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_about.moc"