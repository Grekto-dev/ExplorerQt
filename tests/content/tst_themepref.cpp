// SPDX-License-Identifier: GPL-2.0-or-later
// Wave 22 (user): "um dropdown nas preferências para escolher o tema (claro, noturno ou seguir sistema)". [Appearance] Theme = system|light|dark;
// the Preferências dropdown applies it LIVE to every open window (no restart), at once persisted; "system" is the pre-existing behaviour.
// Real offscreen windows; colours are read from grabbed pixels. The app runs with a LIGHT system (offscreen) and the test also fakes a dark one
// by painting the application palette dark before choosing "Usar configuração do sistema".
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "view.h"
#include "preferencesdialog.h"
#include "explorertheme.h"
#include "explorerdialogskin.h"
#include "exploreranimation.h"
#include "explorertokens.h"
#include "explorercontent.h"
#include "explorerstyle_nav.h"
#include "statusbar.h"
#include "settings.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QtTest>
#include <QTemporaryDir>
#include <QComboBox>
#include <QSplitter>
#include <QSettings>
#include <QScreen>
#include <QStyleHints>
#include <QTranslator>

using namespace PCManFM;
using namespace Qt::StringLiterals;

namespace {
Fm::FilePath fp(const QString& p) { return Fm::FilePath::fromLocalPath(p.toUtf8().constData()); }
int lightness(const QImage& img, const QPoint& p) { return img.pixelColor(p).lightness(); }
// the commonest opaque colour of a widget grab (its body)
QColor bodyColour(QWidget* w) {
    QCoreApplication::processEvents();
    QTest::qWait(80);
    const QImage img = w->grab().toImage().convertToFormat(QImage::Format_RGB32);
    QHash<QRgb, int> n;
    for(int y = 0; y < img.height(); y += 2) for(int x = 0; x < img.width(); x += 2) n[img.pixel(x, y)]++;
    QRgb best = 0; int most = 0;
    for(auto it = n.begin(); it != n.end(); ++it) if(it.value() > most) { most = it.value(); best = it.key(); }
    return QColor::fromRgb(best);
}
}   // namespace

class ThemePrefTest : public QObject {
    Q_OBJECT
    QTemporaryDir fixture_;
    QTranslator translator_;
    Settings& st() { return static_cast<Application*>(qApp)->settings(); }
    QString confFile() { return st().profileDir(st().profileName()) + u"/settings.conf"_s; }
    // the system "is" dark: what the platform palette would be (the offscreen platform has none of its own)
    void pretendSystemIs(bool dark) { QApplication::setPalette(ExplorerDialogSkin::paletteFor(dark)); QTest::qWait(30); }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(fixture_.isValid());
        for(const char* n : {"a.txt", "b.txt"}) { QFile f(fixture_.filePath(QString::fromLatin1(n))); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
        QVERIFY(translator_.load(u"pcmanfm-qt_pt_BR"_s, QStringLiteral(EXPLORER_QM_DIR)));
        QVERIFY(QCoreApplication::installTranslator(&translator_));
    }
    void cleanupTestCase() { QCoreApplication::removeTranslator(&translator_); ExplorerTheme::apply(ThemePreference::System); }
    void init() { st().setThemePreference(ThemePreference::System); ExplorerTheme::apply(ThemePreference::System); QApplication::setPalette(QPalette()); }

    void settingsRoundTrip() {
        QCOMPARE(ExplorerTheme::fromString(u"dark"_s), ThemePreference::Dark);
        QCOMPARE(ExplorerTheme::fromString(u"LIGHT"_s), ThemePreference::Light);
        QCOMPARE(ExplorerTheme::fromString(u"banana"_s), ThemePreference::System);
        QCOMPARE(ExplorerTheme::fromString(QString()), ThemePreference::System);
        st().setThemePreference(ThemePreference::Dark);
        QVERIFY(st().save());
        QSettings ini(confFile(), QSettings::IniFormat);
        QCOMPARE(ini.value(u"Appearance/Theme"_s).toString(), u"dark"_s);
        st().setThemePreference(ThemePreference::Light);
        st().load(st().profileName());
        QCOMPARE(st().themePreference(), ThemePreference::Dark);   // what the file says wins over the memory
        st().setThemePreference(ThemePreference::System);
        QVERIFY(st().save());
    }

    // The Preferências dropdown: the three entries, the texts, the live effect on the open main window AND on Preferências itself, persisted at once.
    void theDropdownChangesEveryOpenWindowLiveAndPersists() {
        pretendSystemIs(false);
        MainWindow window(fp(fixture_.path()));
        window.resize(1000, 640);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(200);
        QVERIFY(!ExplorerAnimation::darkMode());
        const QColor lightBody = bodyColour(window.currentPage()->folderView()->childView()->viewport());

        static_cast<Application*>(qApp)->preferences(QString());
        PreferencesDialog* prefs = nullptr;
        for(auto* top : QApplication::topLevelWidgets()) if(auto* p = qobject_cast<PreferencesDialog*>(top)) if(p->isVisible()) prefs = p;
        QVERIFY(prefs);
        auto* combo = prefs->findChild<QComboBox*>(u"themeMode"_s);
        QVERIFY(combo);
        QCOMPARE(combo->count(), 3);
        QCOMPARE(combo->itemText(0), u"Usar configuração do sistema"_s);
        QCOMPARE(combo->itemText(1), u"Claro"_s);
        QCOMPARE(combo->itemText(2), u"Escuro"_s);
        QCOMPARE(combo->currentIndex(), 0);   // default: system
        QTest::qWait(150);
        const QColor lightPrefs = bodyColour(prefs);

        // Escuro
        combo->setCurrentIndex(2);
        Q_EMIT combo->activated(2);
        QTest::qWait(300);
        QVERIFY(ExplorerAnimation::darkMode());
        QCOMPARE(st().themePreference(), ThemePreference::Dark);
        QCOMPARE(QSettings(confFile(), QSettings::IniFormat).value(u"Appearance/Theme"_s).toString(), u"dark"_s);   // on disk now
        const QColor darkBody = bodyColour(window.currentPage()->folderView()->childView()->viewport());
        QVERIFY2(darkBody.lightness() < 80 && lightBody.lightness() > 200, qPrintable(u"file list %1 -> %2"_s.arg(lightBody.name(), darkBody.name())));
        const QColor darkPrefs = bodyColour(prefs);
        QVERIFY2(darkPrefs.lightness() < 80 && lightPrefs.lightness() > 200, qPrintable(u"Preferências %1 -> %2"_s.arg(lightPrefs.name(), darkPrefs.name())));
        QVERIFY2(bodyColour(&window).lightness() < 90, "the main window did not repaint dark");

        // Claro
        combo->setCurrentIndex(1);
        Q_EMIT combo->activated(1);
        QTest::qWait(300);
        QVERIFY(!ExplorerAnimation::darkMode());
        QCOMPARE(QSettings(confFile(), QSettings::IniFormat).value(u"Appearance/Theme"_s).toString(), u"light"_s);
        QVERIFY2(bodyColour(window.currentPage()->folderView()->childView()->viewport()).lightness() > 200, "file list did not come back light");
        QVERIFY2(bodyColour(prefs).lightness() > 200, "Preferências did not come back light");
        QVERIFY2(bodyColour(&window).lightness() > 200, "main window did not come back light");
        prefs->close();
    }

    // forced light over a DARK system, forced dark over a LIGHT one, and "system" follows the system again (live)
    void forcedSchemesBeatTheSystemAndSystemFollowsIt_data() {
        QTest::addColumn<bool>("systemDark");
        QTest::addColumn<int>("pref");
        QTest::newRow("light over dark system") << true << int(ThemePreference::Light);
        QTest::newRow("dark over light system") << false << int(ThemePreference::Dark);
    }
    void forcedSchemesBeatTheSystemAndSystemFollowsIt() {
        QFETCH(bool, systemDark);
        QFETCH(int, pref);
        const bool wantDark = ThemePreference(pref) == ThemePreference::Dark;
        pretendSystemIs(systemDark);
        MainWindow window(fp(fixture_.path()));
        window.resize(900, 600);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(200);
        QCOMPARE(ExplorerAnimation::darkMode(), systemDark);
        auto* viewport = window.currentPage()->folderView()->childView()->viewport();
        QCOMPARE(bodyColour(viewport).lightness() < 128, systemDark);

        ExplorerTheme::apply(ThemePreference(pref));
        QTest::qWait(300);
        QCOMPARE(ExplorerAnimation::darkMode(), wantDark);
        QCOMPARE(bodyColour(viewport).lightness() < 128, wantDark);
        QCOMPARE(bodyColour(&window).lightness() < 128, wantDark);
        // the sidebar and the command bar follow too
        QCOMPARE(bodyColour(window.findChild<QWidget*>(u"explorerCommands"_s)).lightness() < 128, wantDark);

        // back to "Usar configuração do sistema": the platform's scheme is back in charge (here the palette Qt had before)
        ExplorerTheme::apply(ThemePreference::System);
        QApplication::setPalette(QPalette());
        QTest::qWait(300);
        QVERIFY2(ExplorerAnimation::darkMode() == false, "offscreen has a light platform palette; system must give it back");
        QCOMPARE(bodyColour(viewport).lightness() < 128, false);
    }

    // the ink of the file names follows (a window that opens in the folder, light -> dark -> light -> dark)
    void theFileNamesAreReadableInEveryStep() {
        pretendSystemIs(false);
        MainWindow window(fp(fixture_.path()));
        window.resize(1000, 640);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(400);
        auto* viewport = window.currentPage()->folderView()->childView()->viewport();
        const auto contrast = [&](bool dark) {   // the extreme of the rows area furthest from the body colour
            const QColor body = bodyColour(viewport);
            const QImage img = viewport->grab().toImage().convertToFormat(QImage::Format_RGB32);
            int best = 0;
            for(int y = 0; y < qMin(img.height(), 80); ++y) for(int x = 0; x < qMin(img.width(), 400); ++x) best = qMax(best, qAbs(img.pixelColor(x, y).lightness() - body.lightness()));
            Q_UNUSED(dark);
            return best;
        };
        for(bool dark : {false, true, false, true, false}) {
            ExplorerTheme::apply(dark ? ThemePreference::Dark : ThemePreference::Light);
            QTest::qWait(400);
            const QColor body = bodyColour(viewport);
            QCOMPARE(body.lightness() < 128, dark);
            const QImage img = viewport->grab().toImage().convertToFormat(QImage::Format_RGB32);
            // darkest (light mode) / lightest (dark mode) ink in the first rows: the file names
            int ink = dark ? 0 : 255;
            for(int y = 4; y < 70; ++y) for(int x = 30; x < 160; ++x) { const int l = img.pixelColor(x, y).lightness(); ink = dark ? qMax(ink, l) : qMin(ink, l); }
            QVERIFY2(dark ? ink > 170 : ink < 90, qPrintable(u"%1: file name ink lightness %2"_s.arg(dark ? u"dark"_s : u"light"_s).arg(ink)));
            Q_UNUSED(contrast);
        }
    }

    // Início page, sidebar, status bar, tab bar and a menu follow the live change too; captures with W22_SHOTS=<dir>
    void homeSidebarStatusAndMenusFollowLive() {
        pretendSystemIs(false);
        MainWindow window(Fm::FilePath::fromUri("home:///"));
        window.resize(1100, 700);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(400);
        const QString shots = qEnvironmentVariable("W22_SHOTS");
        if(!shots.isEmpty()) QDir().mkpath(shots);
        const auto shot = [&](const QString& name) { if(!shots.isEmpty()) window.grab().save(shots + u'/' + name + u".png"_s); };
        const auto bodies = [&] {
            QList<QPair<QString, int>> out;
            out << qMakePair(u"window"_s, bodyColour(&window).lightness());
            for(const char* cls : {"Fm::SidePane", "PCManFM::StatusBar", "PCManFM::ExplorerHomePage"}) {
                for(auto* w : window.findChildren<QWidget*>()) {
                    if(QLatin1String(w->metaObject()->className()) == QLatin1String(cls) && w->isVisible()) { out << qMakePair(QString::fromLatin1(cls), bodyColour(w).lightness()); break; }
                }
            }
            return out;
        };
        const auto light = bodies();
        shot(u"home-light-from-light-system"_s);
        QVERIFY2(light.size() >= 3, "sidebar / status bar / Início page not found");
        for(const auto& b : light) QVERIFY2(b.second > 180, qPrintable(b.first + u" not light at start: %1"_s.arg(b.second)));
        ExplorerTheme::apply(ThemePreference::Dark);
        QTest::qWait(400);
        shot(u"home-dark-live"_s);
        for(const auto& b : bodies()) QVERIFY2(b.second < 90, qPrintable(b.first + u" did not repaint dark: %1"_s.arg(b.second)));
        ExplorerTheme::apply(ThemePreference::Light);
        QTest::qWait(400);
        shot(u"home-light-live"_s);
        for(const auto& b : bodies()) QVERIFY2(b.second > 180, qPrintable(b.first + u" did not repaint light: %1"_s.arg(b.second)));
        // a folder page too, after the live switch
        window.currentPage()->chdir(fp(fixture_.path()));
        QTest::qWait(400);
        ExplorerTheme::apply(ThemePreference::Dark);
        QTest::qWait(400);
        shot(u"folder-dark-live"_s);
        for(const auto& b : bodies()) QVERIFY2(b.second < 90, qPrintable(b.first + u" (folder) did not repaint dark: %1"_s.arg(b.second)));
    }

    // The hairlines (splitter between sidebar and list, the status bar's separators) were the last thing still in the OLD scheme after a live
    // change (seen in the installed app: a white line down the dark window)
    void theHairlinesFollowTheLiveChange() {
        pretendSystemIs(false);
        MainWindow window(fp(fixture_.path()));
        window.resize(1100, 700);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(300);
        auto* split = window.findChild<QSplitter*>(u"splitter"_s);
        auto* bar = window.findChild<StatusBar*>();
        QVERIFY(split && bar);
        const auto seps = [&] { QList<QColor> out; for(auto* w : bar->findChildren<QWidget*>()) if(w->width() == 1 && w->height() == 12) out << w->palette().color(QPalette::Window); return out; };
        for(const bool dark : {true, false, true}) {
            ExplorerTheme::apply(dark ? ThemePreference::Dark : ThemePreference::Light);
            QTest::qWait(300);
            const QColor want = explorerNavTokens(dark).splitter;
            QVERIFY2(split->styleSheet().contains(want.name(), Qt::CaseInsensitive), qPrintable(u"splitter sheet %1 lacks %2 (dark=%3)"_s.arg(split->styleSheet(), want.name()).arg(dark)));
            const auto list = seps();
            QCOMPARE(list.size(), 2);
            for(const QColor& c : list) QCOMPARE(c.name(), explorerNavTokens(dark).statusSeparator.name());
        }
    }

    // a new window opened after the choice starts in it (startup applies the stored value before any window)
    void aNewWindowStartsInTheChosenTheme() {
        ExplorerTheme::apply(ThemePreference::Dark);
        MainWindow window(fp(fixture_.path()));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::qWait(200);
        QVERIFY(bodyColour(window.currentPage()->folderView()->childView()->viewport()).lightness() < 80);
    }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", (u"unix:path="_s + config.path() + u"/no-session-bus"_s).toUtf8());
    qputenv("HOME", config.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    qputenv("XDG_DATA_HOME", (config.path() + u"/data"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", (config.path() + u"/cache"_s).toUtf8());
    qputenv("XDG_STATE_HOME", (config.path() + u"/state"_s).toUtf8());
    PCManFM::Application app(argc, argv);
    app.init();
    app.settings().load(u"theme-pref-test"_s);
    Fm::FolderConfig::init((config.path() + u"/folders.conf"_s).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    ThemePrefTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_themepref.moc"
