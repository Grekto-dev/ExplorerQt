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


#ifndef PCMANFM_APPLICATION_H
#define PCMANFM_APPLICATION_H

#include <QApplication>
#include "settings.h"
#include <libfm-qt6/libfmqt.h>
#include <libfm-qt6/editbookmarksdialog.h>
#include <QVector>
#include <QPointer>
#include <vector>
#include "startupguard.h"
#include <QProxyStyle>
#include <QTimer>
#include <QTranslator>
#include <functional>
#include <gio/gio.h>

#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/fileinfo.h>

class QScreen;
class QMessageBox;
class QWidget;

class QFileSystemWatcher;

namespace PCManFM {

class ExplorerFileManager1;


class MainWindow;
class DesktopWindow;
class PreferencesDialog;
class DesktopPreferencesDialog;

class ProxyStyle: public QProxyStyle {
    Q_OBJECT
public:
    ProxyStyle() : QProxyStyle() {}
    explicit ProxyStyle(QStyle* base) : QProxyStyle(base) {}   // tests: a base style that asks for button icons
    virtual ~ProxyStyle() {}
    virtual int styleHint(StyleHint hint, const QStyleOption* option = nullptr, const QWidget* widget = nullptr, QStyleHintReturn* returnData = nullptr) const;
    using QProxyStyle::polish;
    void polish(QWidget* widget) override;   // Qt's tool tip label joins the popup fades (explorerpopupmotion.h)
};

class Application : public QApplication {
    Q_OBJECT
    Q_PROPERTY(bool desktopManagerEnabled READ desktopManagerEnabled)

public:
    Application(int& argc, char** argv);
    virtual ~Application();

    void init();
    // The language in effect since start-up: "en", "system" or a catalogue code (EXPLORERQT_LANG, else [UI] Language, else "en").
    QString languageChoice() const {
        return languageChoice_;
    }
    int exec();

    Settings& settings() {
        return settings_;
    }

    Fm::LibFmQt& libFm() {
        return libFm_;
    }

    bool openingLastTabs() const {
      return openingLastTabs_;
    }

    bool underWayland() const {
      return underWayland_;
    }

    // w20 (T1): saved tabs whose folder did not answer a stat() in the start-up budget. They are opened as soon as the answer comes and, until
    // then, written back to the saved session when the last window closes (never dropped silently).
    QStringList pendingTabPaths() const;

    // Applies a language chosen in Preferences: the catalogues are looked up at start-up (docs/fidelity/i18n-l7.md), so the app starts again.
    // The tabs of every window are written to a private file named by EXPLORERQT_RESTORE_TABS, the settings are saved, and the new process is
    // started from aboutToQuit (after the D-Bus name is released); doLaunchFiles() of the new process opens those tabs.
    void restartForLanguage();
#ifdef EXPLORER_TEST_HOOKS
    // Tests only (EXPLORER_TEST_HOOKS builds, never in a distributed one): `hook` is called INSTEAD of restarting (nothing is written, nothing quits, the
    // test process is never restarted); an empty function goes back to the real restart. And the language the session counts as "in use".
    static void setRestartHookForTesting(std::function<void()> hook);
    void setLanguageChoiceForTesting(const QString& choice) { languageChoice_ = choice; }
#endif
    // The restart file protocol, public for the tests: write the tabs, get the program arguments / environment of the new process, read them back.
    static QString writeRestartTabs(const QStringList& paths);              // -> file path ("" on failure)
    static QStringList takeRestartTabs();                                    // reads and removes the file named by the environment variable
    static QStringList restartArguments(const QString& profile);

    // public interface exported via dbus. It only queues the work: the D-Bus caller must
    // never wait for a nested event loop (error dialogs, FileInfoJob) of this instance.
    void launchFiles(const QString& cwd, const QStringList& paths, bool inNewWindow, bool reopenLastTabs);

    // Expands a leading "~", "~/..." or "$VAR"/"${VAR}" (variable must be set) in a path
    // typed by the user or given on the command line. Anything else is returned unchanged.
    // (an unset or empty variable is left untouched).
    static QString expandUserPath(const QString& path);
    // True for a local path argument; false for a URI ("sftp://...", "trash:///"). A path
    // starting with '/' is always local, even if it contains ":/".
    static bool isLocalPathArgument(const QString& path);
    // Command-line validation (first or second instance): returns the arguments that may be
    // forwarded (still UNEXPANDED, the launcher expands them exactly once). Missing local
    // paths are reported on stderr and flagged through anyMissing.
    // Review 4: --find-files / D-Bus findFiles search roots; drops 'menu:' ones (any depth) when the
    // Applications view is unusable and reports it through *refused.
    static QStringList filterFindFilesPaths(const QStringList& raw, bool* refused = nullptr);
    static QStringList validateCliPaths(const QStringList& raw, const QString& cwd, bool* anyMissing = nullptr);
    // One classification for CLI validation and launching: '/' leading = local absolute;
    // "scheme:/..." = URI; anything else is relative to cwd (so "foo:bar", "dir/a:/b" are local).
    static Fm::FilePath filePathFromArgument(const QString& expanded, const QString& cwd);
    // Error box that never interprets the (untrusted) text as rich text. Caller exec()s/shows it.
    static QMessageBox* makeErrorBox(QWidget* parent, const QString& title, const QString& text);
    // Address-bar text -> path: expansion + blank input rejected (empty result); surrounding
    // whitespace is kept when the path as typed exists.
    static QString normalizeTypedPath(const QString& typed);
    // Translation directories, relocatable ones (<bin>/../share/...) before PCMANFM_DATA_DIR.
    static QStringList translationDirs();
    // The same list for an explicit binary directory (translationDirs() uses the running one).
    static QStringList translationDirs(const QString& appDir);
    // Loads "<base>_<locale>.qm" (a locale like pt_BR falls back to pt) from the first directory that has it.
    static bool loadCatalogue(QTranslator& translator, const QString& base, const QString& locale, const QStringList& dirs);
    // True for the locales that need no English base catalogue: pt* (the source language), en* (own catalogue), C/POSIX.
    static bool usesSourceLanguageOrEnglish(const QString& locale);
    // Catalogue directories for Qt's own strings (standard buttons, file dialog...): Qt's TranslationsPath first (empty in a relocated
    // prefix), then the install's own translation directories, where CMake installs the qtbase catalogues.
    static QStringList qtTranslationDirs(const QString& appDir);
    // libfm-qt (context menu: Open, Create New, Sorting...) loads libfm-qt_<locale>.qm only from the absolute data directory it was
    // built with, which does not exist in a relocated install, and then keeps an empty translator. When the translator is empty, load the
    // catalogue from the install's own directories (where CMake installs the libfm-qt catalogues). True when it has translations.
    static bool ensureLibfmCatalogue(QTranslator& libfmTranslator, const QString& locale, const QStringList& dirs);

    // Persist the settings soon (debounced) so a crash does not lose the window state.
    void scheduleSettingsSave();
    void setWallpaper(const QString& path, const QString& modeString);
    // `owner`: the window the dialog is opened from. A dialog opened from a modal window (Folder Options) is parented to it and modal too, stacked above
    // it; without an owner it is the usual independent window.
    void preferences(const QString& page, QWidget* owner = nullptr);
    void desktopPrefrences(const QString& page);
    void editBookmarks();
    void desktopManager(bool enabled);
    void findFiles(QStringList paths = QStringList());
    void ShowFolders(const QStringList& uriList, const QString& startupId);
    void ShowItems(const QStringList& uriList, const QString& startupId);
    void ShowItemProperties(const QStringList& uriList, const QString& startupId);
    // "Show in folder": each item's parent folder in a tab, the item selected; nothing is opened or run (docs/fidelity/show-items.md).
    void showItemPaths(const Fm::FilePathList& items);
    // True for a local item that is not a folder (or a dangling link): an explicit argument of that kind is shown, not launched.
    static bool isItemToShow(const Fm::FilePath& path);
    // org.freedesktop.FileManager1 of the primary instance (null in a second instance or without a session bus).
    ExplorerFileManager1* fileManager1() const { return fileManager1_; }
    void connectToServer();

    bool desktopManagerEnabled() {
        return enableDesktopManager_;
    }

    void updateFromSettings();
    // Icon theme (Settings Appearance/IconTheme; EXPLORER_ICON_SET overrides it): true = the Windows icons the user downloaded (verified
    // cache, loaded here; if it cannot be loaded the theme stays Fluent), false = Fluent. Saves the setting, reinstalls the icon
    // theme, drops the libfm icon caches and sends QEvent::ThemeChange to every top-level window, so running windows redraw at once.
    void setWindowsIconTheme(bool windows);
    // "Prefer downloaded icons" (Appearance/PreferDownloadedIcons): saved and applied at once in every window.
    void setPreferDownloadedIcons(bool preferred);
    // Start-up: applies Appearance/IconTheme from the verified cache only (see the .cpp); init() runs it after the settings are loaded.
    void applyIconThemeAtStartup();
    // Set at startup when Windows was chosen but the cache did not verify (deleted, back to Fluent); shown once by a message box.
    QString takeIconThemeNotice() { const QString text = iconThemeNotice_; iconThemeNotice_.clear(); return text; }
    void updateDesktopsFromSettings(bool changeSlide = true, bool allowShortcutRemoval = false);

    void openFolderInTerminal(Fm::FilePath path);
    void openFolders(Fm::FileInfoList files);

    bool isPrimary() const {
        return isPrimaryInstance;
    }

    QString profileName() {
        return profileName_;
    }

    void cleanPerFolderConfig();

protected Q_SLOTS:
    void onAboutToQuit();
    void onSigtermNotified();
    void saveSettingsNow();

    void onLastWindowClosed();
    void onSaveStateRequest(QSessionManager& manager);

    void onVirtualGeometryChanged(const QRect& rect);
    void onAvailableGeometryChanged(const QRect& rect);
    void onScreenDestroyed(QObject* screenObj);
    void onScreenAdded(QScreen* newScreen);
    void onScreenRemoved(QScreen* oldScreen);
    void reloadDesktopsAsNeeded();

    void onFindFileAccepted();
    void onConnectToServerAccepted();

protected:
    //virtual bool eventFilter(QObject* watched, QEvent* event);
    bool parseCommandLineArgs();

private Q_SLOTS:
    void onUserDirsChanged();
    void onPropJobFinished();

private:
    void showIconTheme();
    void initWatch();
    void installSigtermHandler();
    void installLanguage(const QString& choice);
    void doLaunchFiles(const QString& cwd, const QStringList& paths, bool inNewWindow, bool reopenLastTabs);

    void watchLateTabs(std::vector<StartupGuard::LateAnswer> late, const QString& cwd);
    void openAnsweredLateTabs();

    QTimer* saveTimer_ = nullptr;
    std::vector<StartupGuard::LateAnswer> lateTabs_;
    QTimer* lateTabsTimer_ = nullptr;
    QString lateTabsCwd_;
    int exitCode_ = 0;

    bool isPrimaryInstance;
    ExplorerFileManager1* fileManager1_ = nullptr;
    Fm::LibFmQt libFm_;
    Settings settings_;
    QString profileName_;
    QString iconThemeNotice_;
    bool daemonMode_;
    bool enableDesktopManager_;
    QVector<DesktopWindow*> desktopWindows_;
    QPointer<PreferencesDialog> preferencesDialog_;
    QPointer<DesktopPreferencesDialog> desktopPreferencesDialog_;
    QPointer<Fm::EditBookmarksDialog> editBookmarksialog_;
    bool restartRequested_ = false;
    QString restartTabsFile_;
    QString languageChoice_ = QStringLiteral("en");   // the choice in effect since start-up
    QTranslator translator;
    QTranslator fallbackTranslator;   // pcmanfm-qt_en under the locale's own catalogue (see init())
    QTranslator qtTranslator;

    QFileSystemWatcher* userDirsWatcher_;
    QString userDirsFile_;
    QString userDesktopFolder_;
    bool lxqtRunning_;
    bool openingLastTabs_;

    bool underWayland_;

    int argc_;
    char** argv_;
};

}

#endif // PCMANFM_APPLICATION_H
