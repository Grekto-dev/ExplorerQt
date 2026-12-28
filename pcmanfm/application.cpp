/*

    Copyright (C) 2013  Hong Jen Yee (PCMan) <pcman.tw@gmail.com>

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with this program; if not, write to the Free Software Foundation, Inc.,
    51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/


#include "explorera11yguard.h"
#include "explorerpopupmotion.h"
#include "explorerpopupwindow.h"
#include "application.h"
#include "explorerdragrelease.h"
#include "explorerbounded.h"
#include "explorerlibraries.h"
#include "explorerappicon.h"
#include "explorerlanguage.h"
#include "explorerterminal.h"
#include "mainwindow.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDir>
#include <QFileInfo>
#include <QVector>
#include <QLocale>
#include <QTemporaryFile>
#include <QProcess>
#include <QLibraryInfo>
#include <QFile>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QCommandLineParser>
#include <QSocketNotifier>
#include <QScreen>
#include <QWindow>
#include <QFileSystemWatcher>
#include <QRegularExpression>
#include <cstdlib>

#include <algorithm>

#include <gio/gio.h>
#include <sys/socket.h>


#include <libfm-qt6/filepropsdialog.h>
#include <libfm-qt6/filesearchdialog.h>
#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/core/fileinfojob.h>

#include "applicationadaptor.h"

#include "preferencesdialog.h"
#include <QDialogButtonBox>

#include "launcher.h"
#include "startupguard.h"
#include "explorerbreadcrumb.h"
#include "explorerdialogskin.h"
#include "explorerfdcore.h"
#include "explorerfiledialog.h"
#include "explorerlegacymigration.h"
#include "explorermessagebox.h"
#include "explorertransient.h"
#include "explorericons.h"
#include "explorerappicons.h"
#include "explorericontheme.h"
#include "explorerwindowsicons.h"
#include "explorerproperties.h"
#include <QStyleHints>
#include <QGuiApplication>
#include "xdgdir.h"
#include "explorermemtrim.h"
#include "explorerasyncsave.h"
#include "explorerdefaultfm.h"
#include "explorerfilemanager1.h"
#include "connectserverdialog.h"

#include <X11/Xlib.h>


int qInitResources_explorer_icons();
int qInitResources_fluent_icons();

namespace PCManFM {

static const char* serviceName = "org.grekto.ExplorerQt";
static const char* ifaceName = "org.grekto.ExplorerQt.Application";

#ifdef KeyPress
#undef KeyPress   // X11's macro of the same name (pulled in by a Qt header) would swallow QEvent::KeyPress
#endif
namespace {
// Debug 6 (QA2 V4): Windows draws the access-key underline of a menu item only once the keyboard drives the menu. The menus of the app (all of
// them, not only the "classic" context menus, which have their own MnemonicStyle) hide it until a key is pressed in the popup; the property is
// dropped again when the popup closes. The mnemonics themselves always work.
class MenuMnemonicFilter final : public QObject {
public:
    explicit MenuMnemonicFilter(QObject* parent) : QObject(parent) {}
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        const QEvent::Type type = event->type();
        if(type != QEvent::KeyPress && type != QEvent::Hide) return false;
        auto* menu = qobject_cast<QMenu*>(watched);
        if(!menu) return false;
        const bool show = type == QEvent::KeyPress;
        if(menu->property("explorerShowMnemonics").toBool() != show) {
            menu->setProperty("explorerShowMnemonics", show);
            if(show) menu->update();
        }
        return false;
    }
};
}   // namespace

void ProxyStyle::polish(QWidget* widget) {
    QProxyStyle::polish(widget);
    // QToolTip's label (QTipLabel, private) is polished once when Qt creates it: the cheapest place to find it without a global filter.
    if(widget && widget->windowType() == Qt::ToolTip && widget->inherits("QTipLabel")) ExplorerPopupMotion::attach(widget, ExplorerPopupMotion::Kind::ToolTip);
}

int ProxyStyle::styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget, QStyleHintReturn* returnData) const {
    // w28 (UBSan F4): the style is also used under a plain QApplication (tests): qApp is not always an Application
    Application* app = qobject_cast<Application*>(qApp);
    if(hint == QStyle::SH_UnderlineShortcut && qobject_cast<const QMenu*>(widget) && !widget->property("explorerShowMnemonics").toBool()) {
        return 0;   // see MenuMnemonicFilter
    }
    if(hint == QStyle::SH_ItemView_ActivateItemOnSingleClick) {
        if (app && app->settings().singleClick()) {
            return true;
        }
        // follow the style
        return QCommonStyle::styleHint(hint,option,widget,returnData);
    }
    if(hint == QStyle::SH_Menu_SubMenuPopupDelay) {
        return ExplorerAnimationPolicy::kSubmenuDelayMs;   // MenuShowDelay of the reference VM (400 ms)
    }
    if(hint == QStyle::SH_ToolTip_WakeUpDelay) {
        return ExplorerTransient::kTipWakeUpDelayMs; // M-F/2-tooltips: tips appear after ~0.8-1.05 s (was 0.5 s, partB)
    }
    if(hint == QStyle::SH_DialogButtonBox_ButtonsHaveIcons) {
        // Windows' dialog buttons (OK, Cancel, Apply, Close...) are text only. A GNOME / Cinnamon platform theme says "yes" and Qt then
        // dresses every QDialogButtonBox button with the theme's dialog-ok / dialog-cancel / dialog-apply glyphs.
        return 0;
    }
    if(hint == QStyle::SH_DialogButtonLayout) {
        // Windows' order (OK, Cancel, Apply) in every QDialogButtonBox: a GTK3 / GNOME platform theme asks for the reverse one
        // (Apply, Cancel, OK) and, with the theme's dark variant, Qt swaps it per theme. The app's layout is explicit (w19).
        return QDialogButtonBox::WinLayout;
    }
    return QProxyStyle::styleHint(hint, option, widget, returnData);
}

Application::Application(int& argc, char** argv):
    QApplication(argc, argv),
    libFm_(),
    settings_(),
    profileName_(QStringLiteral("default")),
    daemonMode_(false),
    enableDesktopManager_(false),
    desktopWindows_(),
    preferencesDialog_(),
    editBookmarksialog_(),
    userDirsWatcher_(nullptr),
    lxqtRunning_(false),
    openingLastTabs_(false) {

    argc_ = argc;
    argv_ = argv;

    setApplicationVersion(QStringLiteral(EXPLORERQT_VERSION));
    setDesktopFileName(QStringLiteral("explorerqt"));
    setApplicationName(QStringLiteral("explorerqt"));
    setApplicationDisplayName(QStringLiteral("ExplorerQt"));
    // No organisation folder: AppConfig/AppData/Cache locations are ~/.config/explorerqt, ~/.local/share/explorerqt, ~/.cache/explorerqt.
    setOrganizationName(QString());
    setOrganizationDomain(QStringLiteral("grekto.dev"));
    // Before anything reads a setting: copy (never move) the folders of the former name on the first run, see explorerlegacymigration.h.
    ExplorerLegacyMigration::logReport(ExplorerLegacyMigration::migrate(ExplorerLegacyMigration::currentRoots()));
    setWindowIcon(ExplorerAppIcon::icon());   // the app's own icon, compiled in (same file as the installed one)

    explorerInstallAccessibilityGuard(this);   // first: a screen reader must not crash the program, see explorera11yguard.h
    Launcher::installAppChooserGuard(this); // D-02: Properties -> Open with -> Customize
    // Every QMessageBox of the app (ours, libfm's, Qt's static helpers) is shown with the Windows 11 frame and content; opt-in switch:
    // ExplorerMessageBoxFilter::kEnabledByDefault / setEnabled() / EXPLORER_MSGBOX_SKIN=0|1.
    ExplorerMessageBoxFilter::install(this);
    installEventFilter(new MenuMnemonicFilter(this));   // V4: access-key underlines of menus only after a key press
    ExplorerDnd::installReleaseGuard(this);   // a release right after entering another program still drops (explorerdragrelease.h)
    ExplorerTransient::install(this);   // L7: libfm's drop menu, tooltips of the command bar, suggestion popup of the address bar
    ExplorerDialogSkin::install(this);   // generic QDialogs (About, Preferences, Open/Save, colour, font ...): same frame + controls; EXPLORER_DIALOG_SKIN=0 off
    ExplorerPopupWindow::install();   // menus, submenus and tool tips are whole on a second monitor too, from their first frame
    ExplorerMessageBoxFilter::setYesNoEscapeIsNo(true);   // existing Yes / No questions (libfm's delete / trash prompts too): Esc = No, never a destructive answer
    underWayland_ = QGuiApplication::platformName() == QStringLiteral("wayland");

    // QDBusConnection::sessionBus().registerObject("/org/pcmanfm/Application", this);
    QDBusConnection dbus = QDBusConnection::sessionBus();
    if(!dbus.isConnected()) {
        // D-06: without a session bus there is no single-instance service. Do not pretend
        // to be a second instance (that exited silently with rc=0); run standalone.
        qWarning().noquote() << QStringLiteral("explorerqt: session D-Bus unavailable (%1); running without single-instance support")
                                .arg(dbus.lastError().message());
        isPrimaryInstance = true;
        setStyle(new ProxyStyle());
        connect(this, &Application::aboutToQuit, this, &Application::onAboutToQuit);
        installSigtermHandler();
    }
    else if(dbus.registerService(QLatin1String(serviceName))) {
        // we successfully registered the service
        isPrimaryInstance = true;
        setStyle(new ProxyStyle());
        //desktop()->installEventFilter(this);

        new ApplicationAdaptor(this);
        dbus.registerObject(QStringLiteral("/Application"), this);
        // FileManager1 service object: created here, its name is asked for in exec() and only while ExplorerQt is the default for folders
        fileManager1_ = new ExplorerFileManager1({
            [this](const QStringList& uris) { ShowItems(uris, QString()); },
            [this](const QStringList& uris) { ShowFolders(uris, QString()); },
            [this](const QStringList& uris) { ShowItemProperties(uris, QString()); }}, this);

        connect(this, &Application::aboutToQuit, this, &Application::onAboutToQuit);
        // aboutToQuit() is not signalled on SIGTERM, install signal handler
        installSigtermHandler();

        // Check if LXQt Session is running. LXQt has it's own Desktop Folder
        // editor. We just hide our editor when LXQt is running.
        QDBusInterface* lxqtSessionIface = new QDBusInterface(
            QStringLiteral("org.lxqt.session"),
            QStringLiteral("/LXQtSession"));
        if(lxqtSessionIface) {
            if(lxqtSessionIface->isValid()) {
                lxqtRunning_ = true;
                userDesktopFolder_ = XdgDir::readDesktopDir();
                initWatch();
            }
            delete lxqtSessionIface;
            lxqtSessionIface = nullptr;
        }



    }
    else {
        // an service of the same name is already registered.
        // we're not the first instance
        isPrimaryInstance = false;
    }

    if(isPrimaryInstance) {
        // trash:/// support is asked of the VFS on a worker thread (a stuck gvfsd-trash must not keep the first window from opening: the
        // value is "yes" until the answer arrives, docs/fidelity/startup-blocking.md); when it differs the open windows follow.
        connect(&settings_, &Settings::supportTrashChanged, this, [this](bool supported) {
            const QWidgetList windows = topLevelWidgets();
            for(QWidget* window : windows) {
                if(!window->inherits("PCManFM::MainWindow")) {
                    continue;
                }
                if(QAction* trash = window->findChild<QAction*>(QStringLiteral("actionTrash"))) {
                    trash->setVisible(supported);
                }
                static_cast<MainWindow*>(window)->updateFromSettings(settings_);   // Delete = "Mover para a Lixeira" / "Excluir"
            }
        });
        settings_.startTrashProbe();
    }
}

Application::~Application() {
    //desktop()->removeEventFilter(this);

    // if(enableDesktopManager_)
    //   removeNativeEventFilter(this);
}

void Application::initWatch() {
    QFile file_(QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/user-dirs.dirs"));
    if(! file_.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qDebug() << Q_FUNC_INFO << "Could not read: " << userDirsFile_;
        userDirsFile_ = QString();
    }
    else {
        userDirsFile_ = file_.fileName();
    }

    userDirsWatcher_ = new QFileSystemWatcher(this);
    userDirsWatcher_->addPath(userDirsFile_);
    connect(userDirsWatcher_, &QFileSystemWatcher::fileChanged, this, &Application::onUserDirsChanged);
}

bool Application::parseCommandLineArgs() {
    bool keepRunning = false;
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();

    QCommandLineOption profileOption(QStringList() << QStringLiteral("p") << QStringLiteral("profile"), tr("Name of configuration profile"), tr("PROFILE"));
    parser.addOption(profileOption);

    QCommandLineOption daemonOption(QStringList() << QStringLiteral("d") << QStringLiteral("daemon-mode"), tr("Run ExplorerQt as a daemon"));
    parser.addOption(daemonOption);

    QCommandLineOption quitOption(QStringList() << QStringLiteral("q") << QStringLiteral("quit"), tr("Quit ExplorerQt"));
    parser.addOption(quitOption);

    QCommandLineOption desktopOption(QStringLiteral("desktop"), tr("Launch desktop manager"));
    parser.addOption(desktopOption);

    QCommandLineOption desktopOffOption(QStringLiteral("desktop-off"), tr("Turn off desktop manager if it's running"));
    parser.addOption(desktopOffOption);

    QCommandLineOption desktopPrefOption(QStringLiteral("desktop-pref"), tr("Open desktop preference dialog on the page with the specified name") + QStringLiteral("\n") + tr("NAME") + QStringLiteral("=(general|bg|slide|advanced)"), tr("NAME"));
    parser.addOption(desktopPrefOption);

    QCommandLineOption newWindowOption(QStringList() << QStringLiteral("n") << QStringLiteral("new-window"), tr("Open new window"));
    parser.addOption(newWindowOption);

    QCommandLineOption findFilesOption(QStringList() << QStringLiteral("f") << QStringLiteral("find-files"), tr("Open Find Files utility"));
    parser.addOption(findFilesOption);

    QCommandLineOption setWallpaperOption(QStringList() << QStringLiteral("w") << QStringLiteral("set-wallpaper"), tr("Set desktop wallpaper from image FILE"), tr("FILE"));
    parser.addOption(setWallpaperOption);

    QCommandLineOption wallpaperModeOption(QStringLiteral("wallpaper-mode"), tr("Set mode of desktop wallpaper. MODE=(%1)").arg(QStringLiteral("color|stretch|fit|center|tile|zoom")), tr("MODE"));
    parser.addOption(wallpaperModeOption);

    QCommandLineOption showPrefOption(QStringLiteral("show-pref"), tr("Open Preferences dialog on the page with the specified name") + QStringLiteral("\n") + tr("NAME") + QStringLiteral("=(behavior|display|ui|thumbnail|volume|advanced)"), tr("NAME"));
    parser.addOption(showPrefOption);

    parser.addPositionalArgument(QStringLiteral("files"), tr("Files or directories to open"), tr("[FILE1, FILE2,...]"));

    parser.process(arguments());

    const QStringList unsupportedOptions = {
        QStringLiteral("desktop"), QStringLiteral("desktop-off"),
        QStringLiteral("desktop-pref"), QStringLiteral("set-wallpaper"),
        QStringLiteral("wallpaper-mode"), QStringLiteral("daemon-mode")
    };
    for(const QString& option : unsupportedOptions) {
        if(parser.isSet(option)) {
            qCritical().noquote() << QStringLiteral("Unsupported option in ExplorerQt: --") + option;
            std::exit(EXIT_FAILURE);
        }
    }

    if(isPrimaryInstance) {
        qDebug("isPrimaryInstance");

        if(parser.isSet(daemonOption)) {
            daemonMode_ = true;
        }
        if(parser.isSet(profileOption)) {
            profileName_ = parser.value(profileOption);
        }
        static const QRegularExpression safeProfile(QStringLiteral("^[A-Za-z0-9_-]+$"));
        if(!safeProfile.match(profileName_).hasMatch()) {
            qCritical() << "Invalid profile name";
            std::exit(EXIT_FAILURE);
        }

        // load app config
        settings_.load(profileName_);
        // the file dialogs of this process (ExplorerFileDialog) read the "show thumbnails" option of the live settings, once per dialog
        ExplorerFd::setThumbnailsProvider([this] { return settings_.showThumbnails(); });

        // init per-folder config
        QString perFolderConfigFile = settings_.profileDir(profileName_) + QStringLiteral("/dir-settings.conf");
        Fm::FolderConfig::init(perFolderConfigFile.toLocal8Bit().constData());


        // The bundled Fluent theme (installed by init()) stays the icon theme: the FallbackIconThemeName preference
        // (default: the legacy "explorerqt") must not replace it, or views/places would lose the Fluent glyphs.
        applyIconThemeAtStartup();
        ExplorerTheme::apply(settings_.themePreference());   // before any window: [Appearance] Theme

        // desktop icon management
        if(parser.isSet(desktopOption)) {
            desktopManager(true);
            keepRunning = true;
        }
        else if(parser.isSet(desktopOffOption)) {
            desktopManager(false);
        }

        if(parser.isSet(desktopPrefOption)) { // desktop preference dialog
            desktopPrefrences(parser.value(desktopPrefOption));
            keepRunning = true;
        }
        else if(parser.isSet(findFilesOption)) { // file searching utility
            findFiles(parser.positionalArguments());
            keepRunning = true;
        }
        else if(parser.isSet(showPrefOption)) { // preferences dialog
            preferences(parser.value(showPrefOption));
            keepRunning = true;
        }
        else if(parser.isSet(setWallpaperOption) || parser.isSet(wallpaperModeOption)) { // set wall paper
            setWallpaper(parser.value(setWallpaperOption), parser.value(wallpaperModeOption));
        }
        else {
            if(!parser.isSet(desktopOption) && !parser.isSet(desktopOffOption)) {
                bool reopenLastTabs = false;
                QStringList paths = parser.positionalArguments();
                if(paths.isEmpty()) {
                    // if no path is specified and we're using daemon mode,
                    // don't open current working directory
                    if(!daemonMode_) {
                        reopenLastTabs = true; // open last tab paths only if no path is specified
                        paths.push_back(QDir::currentPath());
                    }
                }
                if(!paths.isEmpty()) {
                    launchFiles(QDir::currentPath(), paths, parser.isSet(newWindowOption), reopenLastTabs);
                }
                keepRunning = true;
            }
        }
    }
    else {
        QDBusConnection dbus = QDBusConnection::sessionBus();
        QDBusInterface iface(QLatin1String(serviceName), QStringLiteral("/Application"), QLatin1String(ifaceName), dbus, this);
        iface.setTimeout(5000); // never hang the shell for the 25 s D-Bus default
        auto checkReply = [this](const QDBusMessage& reply) {
            if(reply.type() == QDBusMessage::ErrorMessage) {
                qCritical().noquote() << QStringLiteral("explorerqt: request to the running instance failed: %1").arg(reply.errorMessage());
                exitCode_ = EXIT_FAILURE;
            }
        };
        if(parser.isSet(quitOption)) {
            iface.call(QStringLiteral("quit")); // the reply may never arrive: the instance exits
            return false;
        }

        if(parser.isSet(desktopOption)) {
            iface.call(QStringLiteral("desktopManager"), true);
        }
        else if(parser.isSet(desktopOffOption)) {
            iface.call(QStringLiteral("desktopManager"), false);
        }

        if(parser.isSet(desktopPrefOption)) { // desktop preference dialog
            iface.call(QStringLiteral("desktopPrefrences"), parser.value(desktopPrefOption));
        }
        else if(parser.isSet(findFilesOption)) { // file searching utility
            bool menuRefused = false;
            const QStringList searchRoots = filterFindFilesPaths(parser.positionalArguments(), &menuRefused);
            if(menuRefused) {
                qCritical().noquote() << QStringLiteral("explorerqt: cannot search 'menu:' locations: the Applications view is not available "
                                                        "(the libmenu-cache helper \"menu-cached\" was not found)");
                exitCode_ = EXIT_FAILURE;
            }
            if(!menuRefused || !searchRoots.isEmpty()) {
                checkReply(iface.call(QStringLiteral("findFiles"), searchRoots));
            }
        }
        else if(parser.isSet(showPrefOption)) { // preferences dialog
            checkReply(iface.call(QStringLiteral("preferences"), parser.value(showPrefOption)));
        }
        else if(parser.isSet(setWallpaperOption) || parser.isSet(wallpaperModeOption)) { // set wall paper
            iface.call(QStringLiteral("setWallpaper"), parser.value(setWallpaperOption), parser.value(wallpaperModeOption));
        }
        else {
            if(!parser.isSet(desktopOption) && !parser.isSet(desktopOffOption)) {
                bool reopenLastTabs = false;
                QStringList paths = parser.positionalArguments();
                if(paths.isEmpty()) {
                    reopenLastTabs = true; // open last tab paths only if no path is specified
                    paths.push_back(QDir::currentPath());
                }
                else {
                    // D-04/D-05: expand "~" here and reject missing local paths in the caller,
                    // with a message on stderr and rc!=0, instead of a modal in the server.
                    bool anyMissing = false;
                    paths = validateCliPaths(paths, QDir::currentPath(), &anyMissing);
                    if(anyMissing) {
                        exitCode_ = EXIT_FAILURE;
                    }
                }
                if(!paths.isEmpty()) {
                    checkReply(iface.call(QStringLiteral("launchFiles"), QDir::currentPath(), paths, parser.isSet(newWindowOption), reopenLastTabs));
                }
            }
        }
    }
    return keepRunning;
}

void Application::init() {
    ExplorerMemTrim::installIdleHook();   // w28 (A2): the heap is trimmed once, shortly after the application stops being the active one
    ::qInitResources_explorer_icons();
    ::qInitResources_fluent_icons();
    // Fluent UI System Icons (MIT) as theme and fallback, set before any view exists and only for this process
    // (nothing is written to the user's Qt/Linux icon configuration).
    ExplorerAppIcons::rememberSystemTheme(QIcon::themeName());   // the desktop's own theme, before ours replaces it: the icons of other programs come from it
    ExplorerIcons::installTheme();
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this, [] { ExplorerIcons::installTheme(); });

    // Interface language (docs/fidelity/i18n-l7.md): EXPLORERQT_LANG, else [UI] Language of the profile, else English. init() runs before the profile's
    // settings are loaded (the profile comes from the command line), so the key is read from the file here.
    const QString profile = ExplorerLanguage::profileFromArguments(arguments());
    languageChoice_ = ExplorerLanguage::effective(ExplorerLanguage::readFromFile(settings_.profileDir(profile, true) + QStringLiteral("/settings.conf")));
    installLanguage(languageChoice_);
}

void Application::installLanguage(const QString& choice) {
    const QString appDir = QCoreApplication::applicationDirPath();
    QString locale = ExplorerLanguage::localeName(choice);
    // w39: only the catalogues named for the language in use are opened (installedCodes() opened all ~56 on every start); "system" asks for none.
    if(choice != ExplorerLanguage::systemCode()) {
        const QStringList dirs = translationDirs(appDir);
        if(!ExplorerLanguage::hasCatalogue(dirs, locale) && !ExplorerLanguage::hasCatalogue(dirs, locale.section(QLatin1Char('_'), 0, 0))) {
            locale = ExplorerLanguage::englishCode();   // a language that was saved but has no catalogue (any more): English, never a half-translated mix
        }
    }
    if(choice != ExplorerLanguage::systemCode()) {
        QLocale::setDefault(QLocale(locale));   // dates, numbers and sorting follow the chosen language, not the desktop's
    }
    ExplorerLanguage::applyMessagesLocale(choice, locale);   // GIO / libc messages: the app's language, not the desktop's (English by default)
    // Layout direction coherent with the language (Arabic, Hebrew, Uyghur: right to left), set explicitly so no catalogue flips it later.
    QGuiApplication::setLayoutDirection(ExplorerLanguage::isRightToLeft(locale) ? Qt::RightToLeft : Qt::LeftToRight);

    // install the translations built-into Qt itself: the strings of the standard buttons ("Yes", "Cancel"), the file dialog... are in
    // qtbase_<locale>.qm. Loaded by name (not through the qt_<locale>.qm meta catalogue) so that the copy CMake installs next to the
    // app's own catalogues is enough in a relocated prefix, whose qt.conf has no translations/.
    if(loadCatalogue(qtTranslator, QStringLiteral("qtbase"), locale, qtTranslationDirs(appDir))) {
        installTranslator(&qtTranslator);
    }

    // install libfm-qt translator (its own data directory first; our install's directories when that one is missing)
    // libfm-qt loaded the catalogue of the DESKTOP language when it started: forget it when another one was chosen.
    if(choice != ExplorerLanguage::systemCode()) {
        (void)libFm_.translator()->load(QStringLiteral("/nonexistent/libfm-qt-none"));   // a failed load() empties the translator
    }
    ensureLibfmCatalogue(*libFm_.translator(), locale, translationDirs(appDir));
    installTranslator(libFm_.translator());

    // Safety net (owner's decision, docs/fidelity/i18n-l6.md): the ~650 strings the app writes in Portuguese in its source have no entry in the
    // upstream catalogues (de, fr, es...), and a locale without any catalogue of the app would show them in Portuguese in the middle of a foreign
    // window. Every locale that is neither Portuguese, English nor C/POSIX gets the English catalogue as the base, installed BEFORE its own: the
    // locale's translations win where they exist, English fills the rest. C/POSIX (no language: scripts, tests) and pt* keep the source language.
    if(!usesSourceLanguageOrEnglish(locale) && loadCatalogue(fallbackTranslator, QStringLiteral("pcmanfm-qt"), QStringLiteral("en"), translationDirs(appDir))) {
        installTranslator(&fallbackTranslator);
    }

    // install our own translations, last: it wins over libfm-qt's (see the "Output" override below)
    if(loadCatalogue(translator, QStringLiteral("pcmanfm-qt"), locale, translationDirs(appDir))) {
        installTranslator(&translator);
    }
}

// pt* is the source language of the app's own strings, en* has its own catalogue, C/POSIX means "no language chosen".
bool Application::usesSourceLanguageOrEnglish(const QString& locale) {
    return locale == QLatin1String("C") || locale == QLatin1String("POSIX") || locale.startsWith(QLatin1String("pt"))
           || locale.startsWith(QLatin1String("en"));
}

// Directories searched for translations: relocatable ones first, the build-time prefix last.
QStringList Application::translationDirs(const QString& appDir) {
    return {
        QDir::cleanPath(appDir + QStringLiteral("/../share/explorerqt/translations")),
        QDir::cleanPath(appDir + QStringLiteral("/../share/pcmanfm-qt/translations")),
        QStringLiteral(PCMANFM_DATA_DIR) + QStringLiteral("/translations")};
}

bool Application::loadCatalogue(QTranslator& translator, const QString& base, const QString& locale, const QStringList& dirs) {
    const QString file = base + QLatin1Char('_') + locale;
    for(const QString& dir : dirs) {
        if(translator.load(file, dir)) {
            return true;
        }
    }
    return false;
}

QStringList Application::qtTranslationDirs(const QString& appDir) {
    return QStringList{QLibraryInfo::path(QLibraryInfo::TranslationsPath)} + translationDirs(appDir);
}

// Sources for the "Output" override in pcmanfm-qt_pt_BR.ts / pcmanfm-qt_pt.ts (lupdate reads these): libfm-qt's own pt and pt_BR
// catalogues translate the title of the box that shows the output of a custom action as "Destino" (destination). Our translator is
// installed after libfm-qt's, so an entry with libfm-qt's context wins; the libfm-qt catalogue itself is not ours to change.
[[maybe_unused]] static const char* const kLibfmQtOverrides[] = {
    QT_TRANSLATE_NOOP("Fm::FileMenu", "Output"),
    QT_TRANSLATE_NOOP("Fm::FolderMenu", "Output")};

bool Application::ensureLibfmCatalogue(QTranslator& libfmTranslator, const QString& locale, const QStringList& dirs) {
    if(!libfmTranslator.isEmpty()) {
        return true;
    }
    return loadCatalogue(libfmTranslator, QStringLiteral("libfm-qt"), locale, dirs);
}

int Application::exec() {

    if(!parseCommandLineArgs()) {
        return exitCode_;
    }

    if(daemonMode_) { // keep running even when there is no window opened.
        setQuitOnLastWindowClosed(false);
    }

    if(fileManager1_) {   // "Show in folder" of other programs (docs/fidelity/show-items.md): looked up off the GUI thread
        fileManager1_->claimWhenDefaultAsync(QDBusConnection::sessionBus(), ExplorerDefaultFm::Environment::fromEnvironment().appId);
    }

    return QCoreApplication::exec();
}


void Application::onUserDirsChanged() {
    // Desktop-folder watching is intentionally unsupported in this browser.
}

void Application::onAboutToQuit() {
    qDebug("aboutToQuit");
    if(fileManager1_) {   // the name goes back to the program that had it before (when it allowed the replacement and still runs)
        fileManager1_->waitForLookup();
        fileManager1_->release();
    }

    ExplorerAsyncSave::waitIdle();   // w28 (B6): a deferred write of the debounce is on disk before the final (synchronous) one
    settings_.save();
    ExplorerAsyncSave::shutdown();
    if(restartRequested_) {
        restartRequested_ = false;
        // Settings are on disk. Release the single-instance name so the new process becomes the primary one, then start it.
        QDBusConnection::sessionBus().unregisterService(QLatin1String(serviceName));
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        if(!restartTabsFile_.isEmpty()) {
            env.insert(QStringLiteral("EXPLORERQT_RESTORE_TABS"), restartTabsFile_);
        }
        QProcess child;
        child.setProgram(QCoreApplication::applicationFilePath());
        child.setArguments(restartArguments(profileName_));
        child.setProcessEnvironment(env);
        child.startDetached();
    }
}

#ifdef EXPLORER_TEST_HOOKS
static std::function<void()>& restartHook() {
    static std::function<void()> hook;
    return hook;
}
void Application::setRestartHookForTesting(std::function<void()> hook) {
    restartHook() = std::move(hook);
}
#endif

void Application::restartForLanguage() {
#ifdef EXPLORER_TEST_HOOKS
    if(restartHook()) {
        restartHook()();
        return;
    }
#endif
    if(restartRequested_) {
        return;
    }
    QStringList tabs;
    const QWidgetList windows = topLevelWidgets();
    for(QWidget* window : windows) {
        if(auto* mainWindow = qobject_cast<MainWindow*>(window)) {
            if(mainWindow->isVisible()) {
                tabs += mainWindow->tabPaths();
            }
        }
    }
    restartTabsFile_ = tabs.isEmpty() ? QString() : writeRestartTabs(tabs);
    restartRequested_ = true;
    quit();
}

static const char* const kRestartEnv = "EXPLORERQT_RESTORE_TABS";

QString Application::writeRestartTabs(const QStringList& paths) {
    QTemporaryFile file(QDir::tempPath() + QStringLiteral("/explorerqt-restart-XXXXXX.txt"));
    file.setAutoRemove(false);
    if(!file.open()) {
        return QString();
    }
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    file.write(paths.join(QLatin1Char('\n')).toUtf8());
    file.close();
    return file.fileName();
}

QStringList Application::takeRestartTabs() {
    const QString path = qEnvironmentVariable(kRestartEnv);
    qunsetenv(kRestartEnv);   // once: a later launch (a second window) must not reopen them again, and children do not inherit it
    if(path.isEmpty() || !QFileInfo(path).fileName().startsWith(QLatin1String("explorerqt-restart-"))) {
        return QStringList();
    }
    QFile file(path);
    QStringList paths;
    if(file.open(QIODevice::ReadOnly)) {
        paths = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        file.close();
    }
    QFile::remove(path);
    return paths;
}

QStringList Application::restartArguments(const QString& profile) {
    QStringList args;
    if(!profile.isEmpty() && profile != QLatin1String("default")) {
        args << QStringLiteral("--profile") << profile;
    }
    return args;
}

// D-11: settings were only written in aboutToQuit, so a crash lost window size/tabs.
void Application::scheduleSettingsSave() {
    if(!isPrimaryInstance) {
        return;
    }
    if(!saveTimer_) {
        saveTimer_ = new QTimer(this);
        saveTimer_->setSingleShot(true);
        connect(saveTimer_, &QTimer::timeout, this, &Application::saveSettingsNow);
    }
    saveTimer_->start(1000);
}

void Application::saveSettingsNow() {
    settings_.saveDeferred();   // w28 (B6): no fdatasync wait on the GUI thread (flushed at quit, see onAboutToQuit)
}

void Application::cleanPerFolderConfig() {
    // first save the perfolder config cache to have the list of all custom folders
    Fm::FolderConfig::saveCache();
    // then remove non-existent native folders from the list of custom folders
    QByteArray perFolderConfig = (settings_.profileDir(profileName_) + QStringLiteral("/dir-settings.conf"))
                                 .toLocal8Bit();
    GKeyFile* kf = g_key_file_new();
    if(g_key_file_load_from_file(kf, perFolderConfig.constData(), G_KEY_FILE_NONE, nullptr)) {
        bool removed(false);
        gchar **groups = g_key_file_get_groups(kf, nullptr);
        for(int i = 0; groups[i] != nullptr; i++) {
            const gchar *g = groups[i];
            // A folder on a network / user-space mount (or while the mount table is unknown) is not "nonexistent": it may just be away, and
            // asking would park the GUI thread on a dead mount (docs/fidelity/startup-blocking.md): its settings are kept.
            if(Fm::FilePath::fromPathStr(g).isNative() && CrumbIO::mountTableParseCount() > 0 && !CrumbIO::isRemoteMountCached(QByteArray(g))
               && !ExplorerLibraries::isChosenFolder(QString::fromUtf8(g)) && !QDir(QString::fromUtf8(g)).exists()) {
                g_key_file_remove_group(kf, g, nullptr);
                removed = true;
            }
        }
        g_strfreev(groups);
        if(removed) {
            g_key_file_save_to_file(kf, perFolderConfig.constData(), nullptr);
        }
    }
    g_key_file_free(kf);
}

/*bool Application::eventFilter(QObject* watched, QEvent* event) {
    if(watched == desktop()) {
        if(event->type() == QEvent::StyleChange ||
                event->type() == QEvent::ThemeChange) {
            setStyle(new ProxyStyle());
        }
    }
    return QObject::eventFilter(watched, event);
}*/

void Application::onLastWindowClosed() {

}

void Application::onSaveStateRequest(QSessionManager& /*manager*/) {

}

void Application::desktopManager(bool enabled) {
    Q_UNUSED(enabled);
    enableDesktopManager_ = false;
}

void Application::desktopPrefrences(const QString& page) {
    Q_UNUSED(page);
}

void Application::onFindFileAccepted() {
    Fm::FileSearchDialog* dlg = static_cast<Fm::FileSearchDialog*>(sender());
    // get search settings
    settings_.setSearchNameCaseInsensitive(dlg->nameCaseInsensitive());
    settings_.setsearchContentCaseInsensitive(dlg->contentCaseInsensitive());
    settings_.setSearchNameRegexp(dlg->nameRegexp());
    settings_.setSearchContentRegexp(dlg->contentRegexp());
    settings_.setSearchRecursive(dlg->recursive());
    settings_.setSearchhHidden(dlg->searchhHidden());
    settings_.addNamePattern(dlg->namePattern());
    settings_.addContentPattern(dlg->contentPattern());

    Fm::FilePathList paths;
    paths.emplace_back(dlg->searchUri());
    MainWindow* window = MainWindow::lastActive();
    Launcher(window).launchPaths(nullptr, paths);
}

void Application::onConnectToServerAccepted() {
    ConnectServerDialog* dlg = static_cast<ConnectServerDialog*>(sender());
    QString uri = dlg->uriText();
    Fm::FilePathList paths;
    paths.push_back(Fm::FilePath::fromUri(uri.toUtf8().constData()));
    MainWindow* window = MainWindow::lastActive();
    Launcher(window).launchPaths(nullptr, paths);
}

void Application::findFiles(QStringList paths) {
    // Review 4: the search job enumerates every root; a menu: root aborts without menu-cached.
    bool menuRefused = false;
    paths = filterFindFilesPaths(paths, &menuRefused);
    if(menuRefused) {
        Launcher::showMenuUnavailableMessage(MainWindow::lastActive());
    }
    // launch file searching utility.
    Fm::FileSearchDialog* dlg = new Fm::FileSearchDialog(paths);
    connect(dlg, &QDialog::accepted, this, &Application::onFindFileAccepted);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    // set search settings
    dlg->setNameCaseInsensitive(settings_.searchNameCaseInsensitive());
    dlg->setContentCaseInsensitive(settings_.searchContentCaseInsensitive());
    dlg->setNameRegexp(settings_.searchNameRegexp());
    dlg->setContentRegexp(settings_.searchContentRegexp());
    dlg->setRecursive(settings_.searchRecursive());
    dlg->setSearchhHidden(settings_.searchhHidden());
    dlg->addNamePatterns(settings_.namePatterns());
    dlg->addContentPatterns(settings_.contentPatterns());

    dlg->show();
}

void Application::connectToServer() {
    ConnectServerDialog* dlg = new ConnectServerDialog();
    connect(dlg, &QDialog::accepted, this, &Application::onConnectToServerAccepted);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
}

QString Application::expandUserPath(const QString& path) {
    if(path == QLatin1String("~") || path.startsWith(QLatin1String("~/"))) {
        return QDir::homePath() + path.mid(1);
    }
    if(path.startsWith(QLatin1Char('$'))) {
        static const QRegularExpression varRe(QStringLiteral("^\\$(?:\\{([A-Za-z_][A-Za-z0-9_]*)\\}|([A-Za-z_][A-Za-z0-9_]*))"));
        const auto m = varRe.match(path);
        if(m.hasMatch()) {
            const QString name = m.captured(1).isEmpty() ? m.captured(2) : m.captured(1);
            const QByteArray key = name.toLocal8Bit();
            // an unset OR empty variable is left alone (an empty one would turn "$X/a" into "/a")
            if(!qEnvironmentVariableIsEmpty(key.constData())) {
                return qEnvironmentVariable(key.constData()) + path.mid(m.capturedLength());
            }
        }
    }
    return path;
}

// A command-line/address-bar argument is a local path unless it is a URI ("scheme:..."). An
// absolute path (leading '/') is always local, even if it contains ":/" (e.g. /mnt/a:/b).
bool Application::isLocalPathArgument(const QString& path) {
    if(path.startsWith(QLatin1Char('/'))) {
        return true;
    }
    // a URI is "scheme:/..." (sftp://, trash:///, file:///); "foo:bar" and "dir/a:/b" are local names
    static const QRegularExpression schemeRe(QStringLiteral("^[A-Za-z][A-Za-z0-9+.-]*:/"));
    return !schemeRe.match(path).hasMatch();
}

// A command-line item that does not exist (any more) but whose folder does: the folder is shown without a selection, the way
// FileManager1.ShowItems treats a missing item, instead of an error. Which missing names count as a FILE: every file:// URI (programs
// pass items that way, e.g. the desktop process answering "Show in folder" for a download that was deleted since), and a plain path only
// when its last component has an extension ("setup.exe"), so a mistyped FOLDER ("~/Downlods") keeps its "no such file or directory".
static bool isMissingItemInExistingFolder(const QString& absoluteLocalPath, bool fromUri) {
    if(absoluteLocalPath.isEmpty() || !absoluteLocalPath.startsWith(QLatin1Char('/'))) {
        return false;
    }
    const QFileInfo info(absoluteLocalPath);
    if(info.exists() || info.isSymLink()) {
        return false;
    }
    const QString name = info.fileName();
    if(name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..")) {
        return false;
    }
    if(!fromUri && (info.suffix().isEmpty() || info.completeBaseName().isEmpty())) {
        return false;   // "Downlods", ".config": no extension, may well have been a folder
    }
    const QFileInfo parent(info.absolutePath());
    return parent.isDir();
}

static bool isMissingItemToShow(const Fm::FilePath& path, bool fromUri) {
    if(!path || !path.isNative()) {
        return false;
    }
    const auto local = path.localPath();
    return local && isMissingItemInExistingFolder(QString::fromUtf8(local.get()), fromUri);
}

// Environment rule (review 3): "~" and "$VAR" are expanded exactly once, by the process that
// received the argument from the user (the second instance, in the caller's environment), and the
// primary instance receives the final, ABSOLUTE local path (or URI). A forwarded local path never
// starts with '$' or '~', so the primary's own expansion in doLaunchFiles (kept for the first
// instance and for D-Bus callers such as ShowFolders) cannot expand it a second time with the
// server's environment.
QStringList Application::validateCliPaths(const QStringList& raw, const QString& cwd, bool* anyMissing) {
    QStringList valid;
    for(const QString& r : raw) {
        const QString expanded = expandUserPath(r);
        if(expanded.isEmpty()) {
            continue; // an empty argument is ignored (as doLaunchFiles always did)
        }
        if(Launcher::isMenuCacheText(expanded) && Launcher::menuCacheUnusable()) {
            // any depth: even a child is queried (FileInfoJob) by the launcher before any chdir
            qCritical().noquote() << QStringLiteral("explorerqt: cannot open '%1': the Applications view (menu:) is not available "
                                                    "(the libmenu-cache helper \"menu-cached\" was not found)").arg(expanded);
            if(anyMissing) {
                *anyMissing = true;
            }
            continue;
        }
        if(isLocalPathArgument(expanded)) {
            const QString absolute = QDir(cwd).absoluteFilePath(expanded);
            const QFileInfo info(absolute);
            if(!info.exists() && !info.isSymLink() && isMissingItemInExistingFolder(absolute, false)) {
                // a file that is gone (deleted download, moved program): its folder opens, nothing selected (as FileManager1.ShowItems does)
                qWarning().noquote() << QStringLiteral("explorerqt: '%1' does not exist; opening its folder").arg(expanded);
                valid.push_back(absolute);
                continue;
            }
            if(!info.exists() && !info.isSymLink()) {
                qCritical().noquote() << QStringLiteral("explorerqt: cannot open '%1': no such file or directory").arg(expanded);
                if(anyMissing) {
                    *anyMissing = true;
                }
                continue;
            }
            valid.push_back(absolute);
            continue;
        }
        valid.push_back(expanded);
    }
    return valid;
}

QStringList Application::filterFindFilesPaths(const QStringList& raw, bool* refused) {
    if(refused) {
        *refused = false;
    }
    QStringList kept;
    bool drop = false;
    for(const QString& r : raw) {
        // the text as typed and its "~"/"$VAR" expansion (a variable may expand to menu:)
        if((Launcher::isMenuCacheText(r) || Launcher::isMenuCacheText(expandUserPath(r))) && Launcher::menuCacheUnusable()) {
            drop = true;
            continue;
        }
        kept.push_back(r);
    }
    if(refused) {
        *refused = drop;
    }
    return kept;
}

Fm::FilePath Application::filePathFromArgument(const QString& expanded, const QString& cwd) {
    const QByteArray pathName = expanded.toLocal8Bit();
    if(pathName.startsWith('/')) {
        return Fm::FilePath::fromLocalPath(pathName.constData());
    }
    if(!isLocalPathArgument(expanded)) {
        return Fm::FilePath::fromUri(pathName.constData());
    }
    return Fm::FilePath::fromLocalPath(cwd.toLocal8Bit().constData()).relativePath(pathName.constData());
}

QMessageBox* Application::makeErrorBox(QWidget* parent, const QString& title, const QString& text) {
    auto* box = new QMessageBox(QMessageBox::Critical, title, text, QMessageBox::Ok, parent);
    box->setTextFormat(Qt::PlainText); // GIO messages carry file names / remote text
    return box;
}

// Text typed in an address bar: expand "~"/"$VAR", ignore blank input, and only strip the
// surrounding whitespace when the path as typed does not exist (a POSIX name may end in a space).
QString Application::normalizeTypedPath(const QString& typed) {
    const QString trimmed = typed.trimmed();
    if(trimmed.isEmpty()) {
        return QString();
    }
    if(trimmed != typed) {
        const QString literal = expandUserPath(typed);
        if(isLocalPathArgument(literal) && QFileInfo::exists(literal)) {
            return literal;
        }
    }
    return expandUserPath(trimmed);
}

QStringList Application::translationDirs() {
    return translationDirs(QCoreApplication::applicationDirPath());
}

void Application::launchFiles(const QString& cwd, const QStringList& paths, bool inNewWindow, bool reopenLastTabs) {
    // D-04: return to the (D-Bus) caller immediately; the work may run nested event loops
    // and modal dialogs, which used to hold the caller for the 25 s D-Bus timeout.
    QMetaObject::invokeMethod(this, [this, cwd, paths, inNewWindow, reopenLastTabs] {
        doLaunchFiles(cwd, paths, inNewWindow, reopenLastTabs);
    }, Qt::QueuedConnection);
}

void Application::doLaunchFiles(const QString& cwd, const QStringList& paths, bool inNewWindow, bool reopenLastTabs) {
    Fm::FilePathList pathList;
    Fm::FilePathList itemsToShow;   // files (not folders) named explicitly: shown selected in their folder
    auto _paths = paths;
    bool menuRefused = false;

    const QStringList restartTabs = reopenLastTabs ? takeRestartTabs() : QStringList();   // a restart for a new language: the tabs it left
    openingLastTabs_ = reopenLastTabs && (!restartTabs.isEmpty() || (settings_.reopenLastTabs() && !settings_.tabPaths().isEmpty()));
    if(openingLastTabs_ && !restartTabs.isEmpty()) {
        _paths = restartTabs;
        settings_.setSplitViewTabsNum(0);
    }
    else if(openingLastTabs_) {
        _paths = settings_.tabPaths();
        // forget tab paths with next windows until the last one is closed
        settings_.setTabPaths(QStringList());
    }

    // The tabs of the last session are not something the user just asked for: a path of them that sits on a network mount which does not
    // answer would keep the launcher (FileInfoJob + a nested loop) from ever showing a window, so those that do not answer a stat() within
    // the budget are left out (the window opens with the others, or on the current folder). Explicit arguments are the user's request: kept.
    QStringList silent;
    if(openingLastTabs_) {
        QStringList natives;
        for(const QString& it : std::as_const(_paths)) {
            if(it.startsWith(QLatin1Char('/'))) {
                natives.push_back(it);
            }
        }
        std::vector<StartupGuard::LateAnswer> late;
        silent = StartupGuard::unresponsiveNativePaths(natives, 1500, &late);
        for(const QString& it : std::as_const(silent)) {
            qWarning().noquote() << QStringLiteral("explorerqt: the saved tab '%1' did not answer in time; it is opened when it answers and kept in the saved session meanwhile").arg(it);
        }
        // w20 (T1): a slow but alive mount is not a lost tab: the still-running stat() is watched, the tab opens when it returns, and the path
        // stays in pendingTabPaths() (saved with the session when the last window closes) until then.
        if(!late.empty()) {
            watchLateTabs(std::move(late), cwd);
        }
    }

    for(const QString& it : std::as_const(_paths)) {
        // Expand exactly once: the CLI forwards raw arguments; the saved tab paths are already
        // final (a "$"/"~" in them is part of a real name).
        const QString arg = openingLastTabs_ ? it : expandUserPath(it);
        if(arg.isEmpty() || silent.contains(arg)) {
            continue;
        }
        if(Launcher::isMenuCacheText(arg) && Launcher::menuCacheUnusable()) {
            menuRefused = true; // FileInfoJob would query it (lookup_sync); the launcher must never see it
            continue;
        }
        Fm::FilePath path = filePathFromArgument(arg, cwd);
        if(!openingLastTabs_ && (isItemToShow(path) || isMissingItemToShow(path, !isLocalPathArgument(arg)))) {
            itemsToShow.push_back(std::move(path));
            continue;
        }
        pathList.push_back(std::move(path));
    }
    if(!itemsToShow.empty()) {
        showItemPaths(itemsToShow);
        if(pathList.empty() && !menuRefused) {
            return;   // only items were asked for: no folder window (and never the last session's tabs) on top of them
        }
    }
    if(menuRefused) {
        Launcher::showMenuUnavailableMessage(MainWindow::lastActive());
        // nothing else to open: the empty launch below is a no-op and the last-tabs fallback still runs
    }

    if(!inNewWindow && settings_.singleWindowMode()) {
        MainWindow* window = MainWindow::lastActive();
        // if there is no last active window, find the last created window
        if(window == nullptr) {
            QWidgetList windows = topLevelWidgets();
            for(int i = 0; i < windows.size(); ++i) {
                auto win = windows.at(windows.size() - 1 - i);
                if(win->inherits("PCManFM::MainWindow")) {
                    window = static_cast<MainWindow*>(win);
                    break;
                }
            }
        }
        if(window != nullptr && openingLastTabs_) {
            // other folders have been opened explicitly in this window;
            // restoring of tab split number does not make sense
            settings_.setSplitViewTabsNum(0);
        }
        auto launcher = Launcher(window);
        launcher.openInNewTab();
        launcher.launchPaths(nullptr, pathList);
    }
    else {
        Launcher(nullptr).launchPaths(nullptr, pathList);
    }

    if(openingLastTabs_) {
        openingLastTabs_ = false;

        // if none of the last tabs can be opened and there is no main window yet,
        // open the current directory
        bool hasWindow = false;
        const QWidgetList windows = topLevelWidgets();
        for(const auto& win : windows) {
            if(win->inherits("PCManFM::MainWindow")) {
                hasWindow = true;
                break;
            }
        }
        if(!hasWindow) {
            _paths.clear();
            _paths.push_back(QDir::currentPath());
            doLaunchFiles(QDir::currentPath(), _paths, inNewWindow, false);
        }
    }
}

QStringList Application::pendingTabPaths() const {
    QStringList paths;
    for(const auto& late : lateTabs_) {
        paths.push_back(late.path);
    }
    return paths;
}

void Application::watchLateTabs(std::vector<StartupGuard::LateAnswer> late, const QString& cwd) {
    for(auto& item : late) {
        lateTabs_.push_back(std::move(item));
    }
    lateTabsCwd_ = cwd;
    if(!lateTabsTimer_) {
        lateTabsTimer_ = new QTimer(this);
        lateTabsTimer_->setInterval(300);
        connect(lateTabsTimer_, &QTimer::timeout, this, &Application::openAnsweredLateTabs);
    }
    lateTabsTimer_->start();
}

void Application::openAnsweredLateTabs() {
    QStringList ready;
    for(auto it = lateTabs_.begin(); it != lateTabs_.end();) {
        if(it->answered()) {
            if(it->exists()) {
                ready.push_back(it->path);
            }
            else {   // the late answer is "no such folder": nothing to open (and no error box long after the start)
                qWarning().noquote() << QStringLiteral("explorerqt: the saved tab '%1' answered late and no longer exists").arg(it->path);
            }
            it = lateTabs_.erase(it);
        }
        else {
            ++it;
        }
    }
    if(lateTabs_.empty() && lateTabsTimer_) {
        lateTabsTimer_->stop();
    }
    if(ready.isEmpty()) {
        return;
    }
    MainWindow* window = MainWindow::lastActive();
    if(window && !window->isVisible()) {
        window = nullptr;   // a closed window is not somewhere to put a tab
    }
    if(!window) {   // (no window is "active" on some platforms/sessions): the newest visible one
        const QWidgetList tops = topLevelWidgets();
        for(int i = tops.size() - 1; i >= 0 && !window; --i) {
            if(tops.at(i)->isVisible() && tops.at(i)->inherits("PCManFM::MainWindow")) {
                window = static_cast<MainWindow*>(tops.at(i));
            }
        }
    }
    if(!window) {
        // no window left to put the tab in: the path goes back to the saved session, to be asked again next time
        QStringList saved = settings_.tabPaths();
        for(const QString& path : std::as_const(ready)) {
            if(!saved.contains(path)) {
                saved.push_back(path);
            }
        }
        settings_.setTabPaths(saved);
        return;
    }
    Fm::FilePathList paths;
    for(const QString& path : std::as_const(ready)) {
        paths.push_back(filePathFromArgument(path, lateTabsCwd_));
    }
    Launcher launcher(window);
    launcher.openInNewTab();
    launcher.launchPaths(nullptr, paths);
}

void Application::openFolders(Fm::FileInfoList files) {
    Launcher(nullptr).launchFiles(nullptr, std::move(files));
}

void Application::openFolderInTerminal(Fm::FilePath path) {
    // Debug 6 (QA2 F2): the configured terminal is used when it exists; "xterm", the default of a new profile, is missing on most desktops, so
    // another installed emulator is started instead (the setting itself is never rewritten). Nothing installed: say so.
    // p13: the terminal starts IN the folder: working directory + PWD, and for a known emulator its own option (win11terminal behind
    // x-terminal-emulator ignores the directory it inherits); no shell (docs/fidelity/open-in-terminal.md).
    const Fm::CStrPtr local = path ? path.localPath() : Fm::CStrPtr();
    if(!local) {
        // trash:///, computer:///, network:///, search://: no folder of this computer to start in (it used to start in the app's own directory)
        QApplication::beep();
        return;
    }
    // the terminal is started in the folder: entering one that does not answer (a library on a dead mount) would hang this program
    if(!explorerAnswers(QFile::decodeName(local.get()), QApplication::activeWindow())) return;
    const QString chosen = explorerChooseTerminal(settings_.terminal());
    if(!chosen.isEmpty()) {
        QString error;
        if(!explorerStartTerminal(chosen, QFile::decodeName(local.get()), &error)) {
            QScopedPointer<QMessageBox> box(makeErrorBox(nullptr, tr("Error"), error));
            box->exec();
        }
    }
    else if(!settings_.terminal().isEmpty()) {
        QScopedPointer<QMessageBox> box(makeErrorBox(nullptr, tr("Error"),
            tr("No terminal emulator was found on this computer. Install one, or set the terminal command in Preferences (Advanced).")));
        box->exec();
    }
    else {
        // show an error message and ask the user to set the command
        QScopedPointer<QMessageBox> box(makeErrorBox(nullptr, tr("Error"), tr("Terminal emulator is not set.")));
        box->exec();
        preferences(QStringLiteral("advanced"));
    }
}

void Application::preferences(const QString& page, QWidget* owner) {
    // open preference dialog
    if(!preferencesDialog_) {
        preferencesDialog_ = new PreferencesDialog(page, owner);
        if(owner) preferencesDialog_.data()->setWindowModality(Qt::ApplicationModal);   // stacked over the modal window it was opened from
    }
    else {
        preferencesDialog_.data()->selectPage(page);
        // w20 (D1): already open WITHOUT an owner (from the menu) and now asked for by a modal window (Folder Options): left as it was it would
        // stay visible but blocked by that application-modal window. It becomes that window's modal child instead, as if it had been created from it.
        if(owner && preferencesDialog_.data()->parentWidget() != owner) {
            PreferencesDialog* dialog = preferencesDialog_.data();
            dialog->hide();
            dialog->setParent(owner, dialog->windowFlags());
            dialog->setWindowModality(Qt::ApplicationModal);
        }
    }
    preferencesDialog_.data()->show();
    preferencesDialog_.data()->raise();
    preferencesDialog_.data()->activateWindow();
}

void Application::setWallpaper(const QString& path, const QString& modeString) {
    Q_UNUSED(path);
    Q_UNUSED(modeString);
}

/* This method receives a list of file:// URIs from DBus and for each URI opens
 * a tab showing its content.
 */
void Application::ShowFolders(const QStringList& uriList, const QString& startupId __attribute__((unused))) {
    if(!uriList.isEmpty()) {
        launchFiles(QDir::currentPath(), uriList, false, false);
    }
}

/* This method receives a list of file:// URIs from DBus and opens windows
 * or tabs for each folder, highlighting all listed items within each.
 */
void Application::ShowItems(const QStringList& uriList, const QString& startupId __attribute__((unused))) {
    Fm::FilePathList items;
    for(const auto& u : uriList) {
        // file:///a%20b, file:///Relat%C3%B3rio and plain absolute paths: g_file_parse_name() decodes the URI form
        if(auto path = Fm::FilePath::fromPathStr(u.toStdString().c_str())) {
            items.push_back(std::move(path));
        }
    }
    showItemPaths(items);
}

// "Show in folder" (docs/fidelity/show-items.md): each item's parent folder opens in a tab with the item selected and scrolled into view.
// Nothing is ever opened or run; an item that does not exist (any more) just leaves its folder open without a selection.
void Application::showItemPaths(const Fm::FilePathList& items) {
    std::unordered_map<Fm::FilePath, Fm::FilePathList, Fm::FilePathHash> groups;
    Fm::FilePathList folders; // used only for keeping the original order
    for(const auto& path : items) {
        if(auto parent = path.parent()) {
            auto& paths = groups[parent];
            if(std::find(paths.cbegin(), paths.cend(), path) == paths.cend()) {
                paths.push_back(path);
            }
            // also remember the order of parent folders
            if(std::find(folders.cbegin(), folders.cend(), parent) == folders.cend()) {
                folders.push_back(std::move(parent));
            }
        }
    }

    if(groups.empty()) {
        return;
    }

    PCManFM::MainWindow* window = nullptr;
    if(settings_.singleWindowMode()) {
        window = MainWindow::lastActive();
        if(window == nullptr) {
            QWidgetList windows = topLevelWidgets();
            for(int i = 0; i < windows.size(); ++i) {
                auto win = windows.at(windows.size() - 1 - i);
                if(win->inherits("PCManFM::MainWindow")) {
                    window = static_cast<MainWindow*>(win);
                    break;
                }
            }
        }
    }
    if(window == nullptr) {
        window = new MainWindow();
    }

    for(const auto& folder : folders) {
        window->openFolderAndSelectFiles(groups[folder]);
    }

    window->show();
    window->raise();
    window->activateWindow();
}

// An explicit argument that names a local item which is not a folder (a downloaded file, a program, a dangling link): shown in its
// folder, never run. The Cinnamon desktop process answers FileManager1.ShowItems by starting the default application
// for folders with the FILE as its argument (docs/fidelity/show-items.md), so this is what "Show in folder" of a browser reaches.
bool Application::isItemToShow(const Fm::FilePath& path) {
    if(!path || !path.isNative()) {
        return false;
    }
    const QString local = QString::fromUtf8(path.localPath().get());
    if(local.isEmpty()) {
        return false;
    }
    const QFileInfo info(local);   // follows links: a link to a folder is opened as that folder
    return info.exists() ? !info.isDir() : info.isSymLink();
}


/* This method receives a list of file:// URIs from DBus and
 * for each valid URI opens a property dialog showing its information
 */
void Application::ShowItemProperties(const QStringList& uriList, const QString& startupId __attribute__((unused))) {
    // FIXME: Should we add "Fm::FilePropsDialog::showForPath()" to libfm-qt, instead of doing this?
    Fm::FilePathList paths;
    bool menuRefused = false;
    for(const auto& u : uriList) {
        // Review 4: FileInfoJob would query_info a menu:// item (menu_cache_lookup_sync aborts
        // without menu-cached); any session-bus client can call this method.
        if(Launcher::isMenuCacheText(u) && Launcher::menuCacheUnusable()) {
            menuRefused = true;
            continue;
        }
        Fm::FilePath path = Fm::FilePath::fromPathStr(u.toStdString().c_str());
        if(path) {
            if(Launcher::isMenuCachePath(path) && Launcher::menuCacheUnusable()) {
                menuRefused = true;
                continue;
            }
            paths.push_back(std::move(path));
        }
    }
    if(menuRefused) {
        Launcher::showMenuUnavailableMessage(MainWindow::lastActive()); // non-blocking, PlainText
    }
    if(paths.empty()) {
        return;
    }
    auto job = new Fm::FileInfoJob{std::move(paths)};
    job->setAutoDelete(true);
    connect(job, &Fm::FileInfoJob::finished, this, &Application::onPropJobFinished, Qt::BlockingQueuedConnection);
    job->runAsync();
}

void Application::onPropJobFinished() {
    auto job = static_cast<Fm::FileInfoJob*>(sender());
    for(auto file: job->files()) {
        showExplorerProperties(file, nullptr);
    }
}

void Application::applyIconThemeAtStartup() {
    // Appearance/IconTheme (EXPLORER_ICON_SET still wins). Windows is applied only from a cache that verifies (every file against its pinned
    // sha256); anything else deletes the cache, goes back to Fluent and says so. Nothing is ever downloaded here.
    const bool envWindows = qEnvironmentVariable("EXPLORER_ICON_SET").trimmed().compare(QLatin1String("windows"), Qt::CaseInsensitive) == 0;
    if(settings_.windowsIconTheme() || envWindows) {
        QString why;
        if(!WindowsIcons::load(&why) && settings_.windowsIconTheme()) {
            settings_.setWindowsIconTheme(false);
            iconThemeNotice_ = tr("Os ícones do Windows baixados não passaram na verificação e foram apagados. O tema Fluent está em uso.");
            qWarning("windows icons: %s", qPrintable(why));
            settings_.save();
        }
    }
    ExplorerIcons::setWindowsSetPreferred(settings_.windowsIconTheme());
    ExplorerIcons::setDownloadedIconsPreferred(settings_.preferDownloadedIcons());
    ExplorerIcons::installTheme();
#ifdef EXPLORER_TEST_HOOKS
    // Test builds only: EXPLORERQT_TEST_OPEN_FILE_DIALOG=open|save|folder opens the app's own file dialog (the one "Abrir com", the menu editor and the
    // desktop entry dialog use) over the first window once it is up, so a capture can show it with the theme the profile chose.
    if(const QByteArray mode = qgetenv("EXPLORERQT_TEST_OPEN_FILE_DIALOG"); !mode.isEmpty()) {
        QTimer::singleShot(2500, this, [this, mode] {
            ExplorerFileDialog dlg(activeWindow());
            dlg.setAcceptMode(mode == "save" ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
            dlg.setFileMode(mode == "folder" ? QFileDialog::Directory : (mode == "save" ? QFileDialog::AnyFile : QFileDialog::ExistingFile));
            if(mode == "open") dlg.setNameFilter(QStringLiteral("Texto (*.txt *.md);;Todos os arquivos (*)"));
            if(mode == "save") dlg.selectFile(QStringLiteral("Documento.txt"));
            if(mode == "folder") dlg.setOption(QFileDialog::ShowDirsOnly, true);
            dlg.setDirectory(QDir::homePath() + QStringLiteral("/Documents"));
            dlg.exec();
        });
    }
#endif
    if(!iconThemeNotice_.isEmpty()) {
        QTimer::singleShot(1200, this, [this] {
            const QString text = takeIconThemeNotice();
            if(!text.isEmpty()) ExplorerMessageBox::warning(activeWindow(), tr("Usar ícones do Windows"), text);
        });
    }
}

void Application::setWindowsIconTheme(bool windows) {
    if(windows && !WindowsIcons::loaded()) {
        QString why;
        if(!WindowsIcons::load(&why)) windows = false;   // never "half": no verified cache, no Windows theme
    }
    settings_.setWindowsIconTheme(windows);
    ExplorerIcons::setWindowsSetPreferred(windows);
    if(!windows) WindowsIcons::unload();
    showIconTheme();
}

void Application::setPreferDownloadedIcons(bool preferred) {
    settings_.setPreferDownloadedIcons(preferred);
    ExplorerIcons::setDownloadedIconsPreferred(preferred);
    showIconTheme();
}

// The icon theme or the order of its layers changed: every open window follows, and the choice is saved.
void Application::showIconTheme() {
    ExplorerIcons::installTheme();
    settings_.save();
    Fm::IconInfo::updateQIcons();   // libfm keeps QIcons made from theme names: forget them so they resolve through the new theme
    // Notify after switching the theme and dropping the libfm cache, so open dialogs can
    // resolve their label pixmaps again. Theme and window-icon notifications are synchronous.
    QList<QPointer<QWidget>> tops;
    for(auto* widget : topLevelWidgets()) tops.append(widget);
    for(const auto& widget : tops) {
        if(!widget) continue;
        QEvent event(QEvent::ThemeChange);
        QCoreApplication::sendEvent(widget, &event);
        if(!widget) continue;
        for(QWidget* child : widget->findChildren<QWidget*>()) child->update();
        widget->update();
    }
    Q_EMIT ExplorerIconTheme::instance()->changed();
}

// called when Settings is changed to update UI
void Application::updateFromSettings() {
    // if(iconTheme.isEmpty())
    //  Fm::IconTheme::setThemeName(settings_.fallbackIconThemeName());

    // update main windows and desktop windows
    QWidgetList windows = this->topLevelWidgets();
    QWidgetList::iterator it;
    for(it = windows.begin(); it != windows.end(); ++it) {
        QWidget* window = *it;
        if(window->inherits("PCManFM::MainWindow")) {
            MainWindow* mainWindow = static_cast<MainWindow*>(window);
            mainWindow->updateFromSettings(settings_);
        }
    }
    if(desktopManagerEnabled()) {
        updateDesktopsFromSettings();
    }
}

void Application::updateDesktopsFromSettings(bool changeSlide, bool allowShortcutRemoval) {
    Q_UNUSED(changeSlide);
    Q_UNUSED(allowShortcutRemoval);
}

void Application::editBookmarks() {
    if(!editBookmarksialog_) {
        editBookmarksialog_ = new Fm::EditBookmarksDialog(Fm::Bookmarks::globalInstance());
    }
    editBookmarksialog_.data()->show();
}

#if 0
bool Application::nativeEventFilter(const QByteArray& eventType, void* message, long* result) {
    if(eventType == "xcb_generic_event_t") { // XCB event
        // filter all native X11 events (xcb)
        xcb_generic_event_t* generic_event = reinterpret_cast<xcb_generic_event_t*>(message);
        // qDebug("XCB event: %d", generic_event->response_type & ~0x80);
        Q_FOREACH(DesktopWindow* window, desktopWindows_) {
        }
    }
    return false;
}
#endif

void Application::onScreenAdded(QScreen* newScreen) {
    Q_UNUSED(newScreen);
}

void Application::onScreenRemoved(QScreen* oldScreen) {
    Q_UNUSED(oldScreen);
}

void Application::onScreenDestroyed(QObject* screenObj) {
    // NOTE by PCMan: This is a workaround for Qt 5 bug #40681.
    // With this very dirty workaround, we can fix lxqt/lxqt bug #204, #205, and #206.
    // Qt 5 has two new regression bugs which breaks lxqt-panel in a multihead environment.
    // #40681: Regression bug: QWidget::winId() returns old value and QEvent::WinIdChange event is not emitted sometimes. (multihead setup)
    // #40791: Regression: QPlatformWindow, QWindow, and QWidget::winId() are out of sync.
    // Explanations for the workaround:
    // Internally, Qt maintains a list of QScreens and update it when XRandR configuration changes.
    // When the user turn off an monitor with xrandr --output <xxx> --off, this will destroy the QScreen
    // object which represent the output. If the QScreen being destroyed contains our panel widget,
    // Qt will call QWindow::setScreen(0) on the internal windowHandle() of our panel widget to move it
    // to the primary screen. However, moving a window to a different screen is more than just changing
    // its position. With XRandR, all screens are actually part of the same virtual desktop. However,
    // this is not the case in other setups, such as Xinerama and moving a window to another screen is
    // not possible unless you destroy the widget and create it again for a new screen.
    // Therefore, Qt destroy the widget and re-create it when moving our panel to a new screen.
    // Unfortunately, destroying the window also destroy the child windows embedded into it,
    // using XEMBED such as the tray icons. (#206)
    // Second, when the window is re-created, the winId of the QWidget is changed, but Qt failed to
    // generate QEvent::WinIdChange event so we have no way to know that. We have to set
    // some X11 window properties using the native winId() to make it a dock, but this stop working
    // because we cannot get the correct winId(), so this causes #204 and #205.
    //
    // The workaround is very simple. Just completely destroy the window before Qt has a chance to do
    // QWindow::setScreen() for it. Later, we recreate the window ourselves. So this can bypassing the Qt bugs.
    Q_UNUSED(screenObj);
}

void Application::reloadDesktopsAsNeeded() {
}

void Application::onVirtualGeometryChanged(const QRect& /*rect*/) {
}

void Application::onAvailableGeometryChanged(const QRect& /*rect*/) {
}


static int sigterm_fd[2];

static void sigtermHandler(int) {
    char c = 1;
    auto w = ::write(sigterm_fd[0], &c, sizeof(c));
    Q_UNUSED(w);
}

void Application::installSigtermHandler() {
    if(::socketpair(AF_UNIX, SOCK_STREAM, 0, sigterm_fd) == 0) {
        QSocketNotifier* notifier = new QSocketNotifier(sigterm_fd[1], QSocketNotifier::Read, this);
        connect(notifier, &QSocketNotifier::activated, this, &Application::onSigtermNotified);

        struct sigaction action;
        action.sa_handler = sigtermHandler;
        ::sigemptyset(&action.sa_mask);
        action.sa_flags = SA_RESTART;
        if(::sigaction(SIGTERM, &action, nullptr) != 0) {
            qWarning("Couldn't install SIGTERM handler");
        }
    }
    else {
        qWarning("Couldn't create SIGTERM socketpair");
    }
}

void Application::onSigtermNotified() {
    if(QSocketNotifier* notifier = qobject_cast<QSocketNotifier*>(sender())) {
        notifier->setEnabled(false);
        char c;
        auto r = ::read(sigterm_fd[1], &c, sizeof(c));
        Q_UNUSED(r);
        // close all windows cleanly; otherwise, we might get this warning:
        // "QBasicTimer::start: QBasicTimer can only be used with threads started with QThread"
        const auto windows = topLevelWidgets();
        for(const auto& win : windows) {
            if(win->inherits("PCManFM::MainWindow")) {
                MainWindow* mainWindow = static_cast<MainWindow*>(win);
                mainWindow->close();
            }
        }
        quit();
        notifier->setEnabled(true);
    }
}

} // namespace PCManFM
