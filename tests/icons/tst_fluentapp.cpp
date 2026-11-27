// SPDX-License-Identifier: GPL-2.0-or-later
// The real Application::init() + MainWindow must list a folder with the Fluent theme (offscreen only).
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "preferencesdialog.h"
#include "bulkrename.h"
#include "connectserverdialog.h"
#include "desktopentrydialog.h"
#include <QDialogButtonBox>
#include <QPushButton>
#include <QCommonStyle>
#include <QStyle>
#include "settings.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPalette>
#include <QPointer>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QAbstractItemView>
#include <QComboBox>
#include <QDir>
#include <QSettings>

// Application::parseCommandLineArgs() is protected: the test drives the real one (what exec() runs after init()).
class TestApplication : public PCManFM::Application {
public:
    using PCManFM::Application::Application;
    bool parseArgs() { return parseCommandLineArgs(); }
};
static TestApplication* g_app = nullptr;

class FluentAppTest : public QObject {
    Q_OBJECT
    static QColor paletteColour(const QString& key, bool dark) {
        QFile f(QStringLiteral(FLUENT_PALETTE_JSON));
        if(!f.open(QIODevice::ReadOnly)) return {};
        const QJsonObject cats = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("categories")).toObject();
        return QColor(cats.value(key).toObject().value(dark ? QStringLiteral("dark") : QStringLiteral("light")).toString());
    }
    static QColor paletteFillColour(const QString& key) {
        QFile f(QStringLiteral(FLUENT_PALETTE_JSON));
        if(!f.open(QIODevice::ReadOnly)) return {};
        const QJsonObject fills = QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("fills")).toObject();
        return QColor(fills.value(key).toObject().value(QStringLiteral("light")).toString());
    }
    static int countNear(const QImage& img, const QColor& c) {
        int n = 0;
        for(int y = 0; y < img.height(); ++y)
            for(int x = 0; x < img.width(); ++x) {
                const QColor p = img.pixelColor(x, y);
                if(qAbs(p.red() - c.red()) <= 3 && qAbs(p.green() - c.green()) <= 3 && qAbs(p.blue() - c.blue()) <= 3) ++n;
            }
        return n;
    }
    void listingShowsTheFluentFolder(bool dark) {
        const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
        QPalette p;
        p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
        p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
        p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
        p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
        QApplication::setPalette(p);
        PCManFM::ExplorerIcons::installTheme();      // what Application::init() does at start-up and on a scheme change
        QTemporaryDir root; QVERIFY(root.isValid());
        QVERIFY(QDir(root.path()).mkdir(QStringLiteral("mk-ref")));
        QDir sub(root.filePath(QStringLiteral("mk-ref")));
        QVERIFY(sub.mkdir(QStringLiteral("Documentos")));
        QVERIFY(sub.mkdir(QStringLiteral("Imagens")));
        PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(sub.path().toUtf8().constData()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto* view = window.currentPage()->folderView();
        QTRY_COMPARE(view->model()->rowCount(), 2);
        QTest::qWait(300);
        const QImage shot = view->childView()->viewport()->grab().toImage();
        // dark: the filled glyph in the folder colour; light: yellow fill (palette "fills") under the dark outline (category colour)
        const QColor outline = paletteColour(QStringLiteral("folder"), dark);
        const QColor folder = dark ? outline : paletteFillColour(QStringLiteral("folder"));
        QVERIFY(outline.isValid() && folder.isValid());
        const int hits = countNear(shot, folder);
        if(!dark) QVERIFY2(countNear(shot, outline) >= 10, qPrintable(QStringLiteral("folder outline %1 found in %2 px").arg(outline.name()).arg(countNear(shot, outline))));
        if(qEnvironmentVariableIsSet("FLUENT_APP_SHOT_DIR"))
            QVERIFY(window.grab().save(QStringLiteral("%1/mk-ref-%2.png").arg(qEnvironmentVariable("FLUENT_APP_SHOT_DIR"), dark ? QStringLiteral("dark") : QStringLiteral("light"))));
        QVERIFY2(hits >= 40, qPrintable(QStringLiteral("folder colour %1 found in %2 px (dark=%3)").arg(folder.name()).arg(hits).arg(dark)));
    }
private Q_SLOTS:
    // Hermeticity: every case starts from the same global state, whatever ran before it (or in which order),
    // and none depends on the desktop the test happens to run in.
    void init() {
        QApplication::setPalette(QPalette());
        QFile::remove(g_app->settings().profileDir(QStringLiteral("fluent-ui-test")) + QStringLiteral("/settings.conf"));
        g_app->settings().load(QStringLiteral("fluent-ui-test"));   // back to the defaults: no preference leaks between cases
    }
    void cleanup() {
        QApplication::setPalette(QPalette());
        QList<QPointer<PCManFM::PreferencesDialog>> dialogs;          // the --show-pref dialog parseArgs() leaves behind
        for(QWidget* w : QApplication::topLevelWidgets())
            if(auto* d = qobject_cast<PCManFM::PreferencesDialog*>(w)) dialogs << d;
        for(const auto& d : dialogs) delete d.data();
    }
    // Guards the isolation done in main(): a second instance (a running app / another test on the same session bus)
    // makes parseCommandLineArgs() forward over D-Bus and skip the profile/theme/dialog work these cases exercise.
    void theTestRunsAsTheOnlyInstanceWithAnEmptySystemIconTheme() {
        QVERIFY2(g_app->isPrimary(), "another instance owns the single-instance D-Bus name: the test must have a private/absent session bus");
        QVERIFY2(g_app->settings().useFallbackIconTheme(), qPrintable(QStringLiteral("a platform theme supplied the system icon theme %1").arg(QIcon::themeName())));
    }
    void applicationInitSelectsTheFluentTheme() {
        QCOMPARE(QIcon::themeName().startsWith(QStringLiteral("win11-fluent")), true);
        QCOMPARE(QIcon::fallbackThemeName().startsWith(QStringLiteral("win11-fluent")), true);
        QVERIFY(QIcon::hasThemeIcon(QStringLiteral("inode-directory")));
    }
    // Evidence only: FLUENT_APP_LIST_DIR=/tmp/mk-ref FLUENT_APP_SHOT_DIR=<dir> saves the real window listing that folder.
    void savesWindowScreenshotsOfTheRequestedFolder() {
        const QString dir = qEnvironmentVariable("FLUENT_APP_LIST_DIR"), out = qEnvironmentVariable("FLUENT_APP_SHOT_DIR");
        if(dir.isEmpty() || out.isEmpty()) QSKIP("evidence run only");
        for(bool dark : {false, true}) {
            const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
            QPalette p;
            p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
            p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
            p.setColor(QPalette::Base, dark ? QColor(0x2b, 0x2b, 0x2b) : Qt::white);
            p.setColor(QPalette::Text, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
            QApplication::setPalette(p);
            PCManFM::ExplorerIcons::installTheme();
            PCManFM::MainWindow window(Fm::FilePath::fromLocalPath(dir.toUtf8().constData()));
            window.resize(1104, 642);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            QTRY_VERIFY(window.currentPage()->folderView()->model()->rowCount() > 0);
            QTest::qWait(500);
            QVERIFY(window.grab().save(QStringLiteral("%1/window-%2-%3.png").arg(out, QFileInfo(dir).fileName(), dark ? QStringLiteral("dark") : QStringLiteral("light"))));
        }
    }
    void listingMkRefShowsTheFolderColourLight() { listingShowsTheFluentFolder(false); }
    void listingMkRefShowsTheFolderColourDark() { listingShowsTheFluentFolder(true); }

    // Review finding: with an empty/hicolor system theme Settings::useFallbackIconTheme() is true and
    // parseCommandLineArgs() (run by exec() AFTER init()) replaced the Fluent theme with FallbackIconThemeName.
    void realStartupPathKeepsTheFluentThemeWhenTheSystemThemeIsEmpty() {
        const auto restore = qScopeGuard([] { QApplication::setPalette(QPalette()); });
        QPalette p;
        p.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0));
        p.setColor(QPalette::WindowText, Qt::black);
        p.setColor(QPalette::Base, Qt::white);
        p.setColor(QPalette::Text, Qt::black);
        QApplication::setPalette(p);
        QVERIFY2(g_app->settings().useFallbackIconTheme(), "the system theme must have been empty/hicolor for this test to mean anything");
        g_app->parseArgs();                                         // as exec(), with the legacy default FallbackIconThemeName
        QCOMPARE(g_app->settings().fallbackIconThemeName(), QStringLiteral("win11-explorer-qt"));
        QCOMPARE(QIcon::themeName(), QStringLiteral("win11-fluent"));
        QCOMPARE(QIcon::fallbackThemeName(), QStringLiteral("win11-fluent"));
        // views and places resolve names through that theme: the sidebar "home" glyph is the Fluent one
        const QImage home = QIcon::fromTheme(QStringLiteral("user-home")).pixmap(24, 24).toImage();
        const QImage fluentHome = PCManFM::ExplorerIcons::icon(QStringLiteral("home")).pixmap(24, 24).toImage();
        QVERIFY(!home.isNull());
        QVERIFY(home == fluentHome);
    }
    void aSavedFallbackThemePreferenceDoesNotReplaceFluent() {
        const QString dir = g_app->settings().profileDir(QStringLiteral("fluent-ui-test"));
        QVERIFY(QDir().mkpath(dir));
        {
            QSettings conf(dir + QStringLiteral("/settings.conf"), QSettings::IniFormat);
            conf.setValue(QStringLiteral("System/FallbackIconThemeName"), QStringLiteral("oxygen"));
        }
        g_app->parseArgs();
        QCOMPARE(g_app->settings().fallbackIconThemeName(), QStringLiteral("oxygen"));   // loaded from the file ...
        QCOMPARE(QIcon::themeName(), QStringLiteral("win11-fluent"));                     // ... but never applied
        QCOMPARE(QIcon::fallbackThemeName(), QStringLiteral("win11-fluent"));
    }
    // Windows' dialog buttons (OK, Cancelar, Aplicar, Fechar, Ajuda...) carry no icon: a QDialogButtonBox of the app must not dress its
    // buttons with the theme's "dialog-ok" / "dialog-cancel" / "dialog-apply" glyphs, in either scheme (docs/fidelity/icon-themes.md).
    void theAppStyleRefusesButtonIconsWhateverThePlatformThemeSays() {
        struct Asking : QCommonStyle {   // what a GNOME / Cinnamon platform theme answers
            int styleHint(StyleHint hint, const QStyleOption* o, const QWidget* w, QStyleHintReturn* r) const override {
                return hint == SH_DialogButtonBox_ButtonsHaveIcons ? 1 : QCommonStyle::styleHint(hint, o, w, r);
            }
        };
        Asking asking;
        QCOMPARE(asking.styleHint(QStyle::SH_DialogButtonBox_ButtonsHaveIcons, nullptr, nullptr, nullptr), 1);
        PCManFM::ProxyStyle proxy(new Asking);
        QCOMPARE(proxy.styleHint(QStyle::SH_DialogButtonBox_ButtonsHaveIcons), 0);
        QCOMPARE(proxy.styleHint(QStyle::SH_DialogButtonBox_ButtonsHaveIcons), 0);
    }
    void dialogButtonBoxesOfTheAppHaveNoIcons_data() { QTest::addColumn<bool>("dark"); QTest::newRow("light") << false; QTest::newRow("dark") << true; }
    void dialogButtonBoxesOfTheAppHaveNoIcons() {
        QFETCH(bool, dark);
        QPalette p = QApplication::palette();
        p.setColor(QPalette::Window, dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
        p.setColor(QPalette::WindowText, dark ? QColor(0xf0, 0xf0, 0xf0) : Qt::black);
        QApplication::setPalette(p);
        QCOMPARE(QApplication::style()->styleHint(QStyle::SH_DialogButtonBox_ButtonsHaveIcons), 0);
        QStringList offenders;
        const auto bare = [&](QWidget* w, const char* what) {
            int boxes = 0;
            for(auto* box : w->findChildren<QDialogButtonBox*>()) {
                ++boxes;
                for(QAbstractButton* b : box->buttons()) if(!b->icon().isNull()) offenders << QStringLiteral("%1: button \"%2\" has an icon").arg(QLatin1String(what), b->text());
            }
            for(auto* b : w->findChildren<QPushButton*>()) if(!b->icon().isNull()) offenders << QStringLiteral("%1: push button \"%2\" has an icon").arg(QLatin1String(what), b->text());
            return boxes;
        };
        {
            QDialog plain;
            auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply | QDialogButtonBox::Close | QDialogButtonBox::Help
                                             | QDialogButtonBox::Yes | QDialogButtonBox::No | QDialogButtonBox::Save | QDialogButtonBox::Discard | QDialogButtonBox::Reset
                                             | QDialogButtonBox::RestoreDefaults | QDialogButtonBox::Open, &plain);
            QCOMPARE(bare(&plain, "QDialogButtonBox"), 1);
            QCOMPARE(box->buttons().size(), 12);   // all twelve exist; their icons are judged with the others below
        }
        { PCManFM::PreferencesDialog d(QStringLiteral("display")); QVERIFY(bare(&d, "Preferências") >= 1); }
        { PCManFM::BulkRenameDialog d; QVERIFY(bare(&d, "Renomear em lote") >= 1); }
        { PCManFM::ConnectServerDialog d; QVERIFY(bare(&d, "Conectar") >= 1); }
        { PCManFM::DesktopEntryDialog d; QVERIFY(bare(&d, "Entrada do desktop") >= 1); }
        QVERIFY2(offenders.isEmpty(), qPrintable(offenders.join(QLatin1Char('\n'))));
    }
    void preferencesDialogNeitherSwapsNorSavesAnIconTheme() {
        g_app->parseArgs();
        const QString before = g_app->settings().fallbackIconThemeName();
        PCManFM::PreferencesDialog* dialogPtr = nullptr;      // created by the real parseCommandLineArgs() (--show-pref display)
        for(QWidget* w : QApplication::topLevelWidgets())
            if((dialogPtr = qobject_cast<PCManFM::PreferencesDialog*>(w))) break;
        QVERIFY(dialogPtr);
        PCManFM::PreferencesDialog& dialog = *dialogPtr;
        auto* combo = dialog.findChild<QComboBox*>(QStringLiteral("iconTheme"));
        QVERIFY(combo);
        // The combo is the app's own choice, Fluent (default) | Windows: it never lists an installed system theme.
        QVERIFY(combo->isEnabled());
        QCOMPARE(combo->count(), 2);
        QCOMPARE(combo->itemData(0).toString(), QStringLiteral("fluent"));
        QCOMPARE(combo->itemData(1).toString(), QStringLiteral("windows"));
        QCOMPARE(combo->currentIndex(), 0);       // Fluent by default
        QVERIFY(!combo->toolTip().isEmpty());
        dialog.accept();                                            // OK with the page untouched
        QCOMPARE(QIcon::themeName(), QStringLiteral("win11-fluent"));
        QCOMPARE(g_app->settings().fallbackIconThemeName(), before);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    // A stray per-user directory with synthetic SVGs must not influence the app (the app has no per-user icon pack):
    // every case below, and the real Application::init(), run with it present. The name is built at run time.
    {
        const QString stray = config.filePath(QStringLiteral("win11-explorer-qt/") + QStringLiteral("folder") + QStringLiteral("11-personal"));
        if(!QDir().mkpath(stray)) return 2;
        const QByteArray svg = QByteArrayLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"32\" height=\"32\" viewBox=\"0 0 32 32\">"
                                                 "<rect x=\"2\" y=\"6\" width=\"28\" height=\"20\" fill=\"#01fe02\"/></svg>");
        QFile file(stray + QStringLiteral("/folder.svg"));
        if(!file.open(QIODevice::WriteOnly) || file.write(svg) != svg.size()) return 2;
    }
    // Own the process environment: no desktop platform theme (it would supply a system icon theme / colour scheme),
    // no GTK/style overrides, and NO session bus. With a bus, Application is only the primary instance if nobody else
    // (the installed app, another test, a second copy of this one) holds org.grekto.Win11ExplorerQt; otherwise
    // parseCommandLineArgs() forwards over D-Bus and nothing below is exercised. An unreachable address makes the
    // Application run standalone as primary (its documented no-bus path).
    // FLUENT_APP_PLATFORMTHEME=gnome reproduces a desktop whose platform theme turns the dialog-button icons on (Cinnamon / GNOME)
    qputenv("QT_QPA_PLATFORMTHEME", qEnvironmentVariableIsSet("FLUENT_APP_PLATFORMTHEME") ? qgetenv("FLUENT_APP_PLATFORMTHEME") : QByteArray());
    qputenv("EXPLORER_ICON_SET", "fluent");   // this test is about the Fluent set (the environment wins over the setting)
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    const QByteArray noBus = QByteArray("unix:path=") + QByteArray((config.path() + QStringLiteral("/no-session-bus")).toUtf8());
    qputenv("DBUS_SESSION_BUS_ADDRESS", noBus);
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + QStringLiteral("/data")).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + QStringLiteral("/cache")).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + QStringLiteral("/state")).toUtf8());
    // Own argv: --show-pref opens the real Preferences dialog instead of a file window.
    QByteArray a0 = argv[0], a1 = "-p", a2 = "fluent-ui-test", a3 = "--show-pref", a4 = "display";
    char* appArgv[] = {a0.data(), a1.data(), a2.data(), a3.data(), a4.data(), nullptr};
    int appArgc = 5;
    TestApplication app(appArgc, appArgv);
    g_app = &app;
    app.init();
    app.settings().load(QStringLiteral("fluent-ui-test"));
    const auto folderConfig = (config.path() + QStringLiteral("/folders.conf")).toUtf8();
    Fm::FolderConfig::init(folderConfig.constData());
    app.setQuitOnLastWindowClosed(false);
    FluentAppTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_fluentapp.moc"
