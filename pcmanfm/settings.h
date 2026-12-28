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


#ifndef PCMANFM_SETTINGS_H
#define PCMANFM_SETTINGS_H

#include <QByteArray>
#include "explorerscrollchoice.h"
#include "explorertheme.h"
#include <QMap>
#include <QObject>
#include <QString>
#include <QVariant>
#include <functional>
#include <memory>
#include <libfm-qt6/folderview.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/sidepane.h>
#include <libfm-qt6/core/thumbnailjob.h>
#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/legacy/fm-config.h>

class QSettings;

namespace PCManFM {

enum OpenDirTargetType {
    OpenInCurrentTab,
    OpenInNewTab,
    OpenInNewWindow,
    OpenInLastActiveWindow
};

class FolderSettings {
public:
    FolderSettings():
        isCustomized_(false),
        // NOTE: The default values of the following variables should be
        // the same as those of their corresponding variables in Settings:
        sortOrder_(Qt::AscendingOrder),
        sortColumn_(Fm::FolderModel::ColumnFileName),
        viewMode_(Fm::FolderView::IconMode),
        showHidden_(false),
        sortFolderFirst_(true),
        sortHiddenLast_(false),
        sortCaseSensitive_(true),
        recursive_(false) {
    }

    bool isCustomized() const {
        return isCustomized_;
    }

    void setCustomized(bool value) {
        isCustomized_ = value;
    }

    Qt::SortOrder sortOrder() const {
        return sortOrder_;
    }

    void setSortOrder(Qt::SortOrder value) {
        sortOrder_ = value;
    }

    Fm::FolderModel::ColumnId sortColumn() const {
        return sortColumn_;
    }

    void setSortColumn(Fm::FolderModel::ColumnId value) {
        sortColumn_ = value;
    }

    Fm::FolderView::ViewMode viewMode() const {
        return viewMode_;
    }

    void setViewMode(Fm::FolderView::ViewMode value) {
        viewMode_ = value;
    }

    bool sortFolderFirst() const {
        return sortFolderFirst_;
    }

    void setSortFolderFirst(bool value) {
        sortFolderFirst_ = value;
    }

    bool sortHiddenLast() const {
        return sortHiddenLast_;
    }

    void setSortHiddenLast(bool value) {
        sortHiddenLast_ = value;
    }

    bool showHidden() const {
        return showHidden_;
    }

    void setShowHidden(bool value) {
        showHidden_ = value;
    }

    bool sortCaseSensitive() const {
        return sortCaseSensitive_;
    }

    void setSortCaseSensitive(bool value) {
        sortCaseSensitive_ = value;
    }

    bool recursive() const {
        return recursive_;
    }

    void setRecursive(bool value) {
        recursive_ = value;
    }

    Fm::FilePath inheritedPath() const {
        return inheritedPath_;
    }

    void seInheritedPath(const Fm::FilePath& path) {
        inheritedPath_ = std::move(path);
    }


private:
    bool isCustomized_;
    Qt::SortOrder sortOrder_;
    Fm::FolderModel::ColumnId sortColumn_;
    Fm::FolderView::ViewMode viewMode_;
    bool showHidden_;
    bool sortFolderFirst_;
    bool sortHiddenLast_;
    bool sortCaseSensitive_;
    bool recursive_;
    Fm::FilePath inheritedPath_;
    // columns?
};


class Settings : public QObject {
    Q_OBJECT
public:
    enum IconType {
        Small,
        Big,
        Thumbnail
    };

    Settings();
    virtual ~Settings();

    bool load(QString profile = QStringLiteral("default"));
    bool save(QString profile = QString());
    // Preferences > "Reset everything…" (explorerresetdefaults.h): writes settings.conf with the values of a new profile, all but the keys that
    // staysOnReset(), and takes them into use. The values come from a Settings built and loaded for it, so a key added later goes back without being
    // named anywhere. False, with the file and this object as they were, when it cannot be written. `foldersForgotten` is told to the other processes.
    bool resetToDefaults(bool foldersForgotten);
    // "Group/Key" is something the application remembers (or the language), not an option: a reset leaves it alone.
    static bool staysOnReset(const QString& key);
#ifdef EXPLORER_TEST_HOOKS
    QStringList keysForTests();   // every key a save looks at, also the ones the file has only while they are not the factory value
#endif
    // Another process of the profile reset it since this one read the file: takes the file into use (true).
    bool adoptReset(bool* foldersForgotten);

    bool saveDeferred();   // w28 B6: like save() for the running app, but the file write happens on the settings writer thread (see explorerasyncsave.h)

    static QString xdgUserConfigDir();
    static const QList<int> & iconSizes(IconType type);
    static int wallpaperModeFromString(const QString str);

    static QString profileDir(QString profile, bool useFallback = false);   // static: the CLI reads the language of a profile without a Settings object

    // setter/getter functions
    QString profileName() const {
        return profileName_;
    }

    // Whether the VFS has trash:///. It is NOT known when the Settings are built: asking gvfsd-trash is an IPC call that never returns when
    // the daemon is stuck on a dead network mount, and doing it here (the constructor runs before the first window) kept the application
    // from ever opening a window. The value starts as "yes" -- the safe guess: the Recycle Bin path of the app asks GIO `access::can-trash` of
    // every item with a time budget before libfm is called, so a wrong "yes" only costs the "delete permanently?" question that already
    // exists, while a wrong "no" would silently turn every Delete into a permanent deletion -- and startTrashProbe() corrects it from a
    // worker thread: supportTrashChanged() is emitted if the answer differs, and nothing is changed when there is no answer in time.
    bool supportTrash() const {
        return supportTrash_;
    }

    // true once the VFS answered yes or no (false: not asked yet, or the answer did not come in time -- the provisional value stands)
    bool supportTrashResolved() const {
        return trashResolved_;
    }

    // Starts the asynchronous probe (idempotent; the GUI thread only keeps a 1.5 s timer and a queued call).
    void startTrashProbe();

    enum class TrashAnswer { No, Yes, Unknown };
    struct TrashProbeState;          // (opaque: shared with the worker thread)
    using TrashProbe = std::function<TrashAnswer(GCancellable*)>;
    // Test seams. The probe runs on a worker thread (empty: the real GIO query of trash:///); the budget is how long the GUI side waits
    // before it cancels the query and keeps the provisional value (<= 0: 1500 ms).
    static void setTrashProbeForTesting(TrashProbe probe);
    static void setTrashProbeBudgetMsForTesting(int ms);

Q_SIGNALS:
    void supportTrashChanged(bool supported);

public:

    QString fallbackIconThemeName() const {
        return fallbackIconThemeName_;
    }

    bool useFallbackIconTheme() const {
        return useFallbackIconTheme_;
    }

    bool singleWindowMode() const {
        return singleWindowMode_;
    }

    void setSingleWindowMode(bool singleWindowMode) {
        singleWindowMode_ = singleWindowMode;
    }

    OpenDirTargetType bookmarkOpenMethod() {
        return bookmarkOpenMethod_;
    }

    void setBookmarkOpenMethod(OpenDirTargetType bookmarkOpenMethod) {
        bookmarkOpenMethod_ = bookmarkOpenMethod;
    }

    QString suCommand() const {
        return suCommand_;
    }

    void setSuCommand(QString suCommand) {
        suCommand_ = suCommand;
    }

    QString terminal() {
        return terminal_;
    }
    void setTerminal(QString terminalCommand);

    QString archiver() const {
        return archiver_;
    }

    void setArchiver(QString archiver) {
        archiver_ = archiver;
        Fm::Archiver::setDefaultArchiverByName(archiver_.toLocal8Bit().constData());
    }

    bool mountOnStartup() const {
        return mountOnStartup_;
    }

    void setMountOnStartup(bool mountOnStartup) {
        mountOnStartup_ = mountOnStartup;
    }

    bool mountRemovable() {
        return mountRemovable_;
    }

    void setMountRemovable(bool mountRemovable) {
        mountRemovable_ = mountRemovable;
    }

    bool autoRun() const {
        return autoRun_;
    }

    void setAutoRun(bool autoRun) {
        autoRun_ = autoRun;
    }

    bool closeOnUnmount() const {
        return closeOnUnmount_;
    }

    void setCloseOnUnmount(bool value) {
        closeOnUnmount_ = value;
    }

    bool alwaysShowTabs() const {
        return alwaysShowTabs_;
    }

    void setAlwaysShowTabs(bool alwaysShowTabs) {
        alwaysShowTabs_ = alwaysShowTabs;
    }

    bool showTabClose() const {
        return showTabClose_;
    }

    void setShowTabClose(bool showTabClose) {
        showTabClose_ = showTabClose;
    }

    bool switchToNewTab() const {
        return switchToNewTab_;
    }

    void setSwitchToNewTab(bool showTabClose) {
        switchToNewTab_ = showTabClose;
    }

    bool reopenLastTabs() const {
        return reopenLastTabs_;
    }

    void setReopenLastTabs(bool reopenLastTabs) {
        reopenLastTabs_ = reopenLastTabs;
    }

    int splitViewTabsNum() const {
        return splitViewTabsNum_;
    }

    void setSplitViewTabsNum(int n) {
        splitViewTabsNum_ = n;
    }

    QStringList tabPaths() const {
        return tabPaths_;
    }

    void setTabPaths(const QStringList& tabPaths) {
        tabPaths_ = tabPaths;
    }

    bool rememberWindowSize() const {
        return rememberWindowSize_;
    }

    void setRememberWindowSize(bool rememberWindowSize) {
        rememberWindowSize_ = rememberWindowSize;
    }

    int windowWidth() const {
        if(rememberWindowSize_) {
            return lastWindowWidth_;
        }
        else {
            return fixedWindowWidth_;
        }
    }

    int windowHeight() const {
        if(rememberWindowSize_) {
            return lastWindowHeight_;
        }
        else {
            return fixedWindowHeight_;
        }
    }

    bool windowMaximized() const {
        if(rememberWindowSize_) {
            return lastWindowMaximized_;
        }
        else {
            return false;
        }
    }

    int fixedWindowWidth() const {
        return fixedWindowWidth_;
    }

    void setFixedWindowWidth(int fixedWindowWidth) {
        fixedWindowWidth_ = fixedWindowWidth;
    }

    int fixedWindowHeight() const {
        return fixedWindowHeight_;
    }

    void setFixedWindowHeight(int fixedWindowHeight) {
        fixedWindowHeight_ = fixedWindowHeight;
    }

    void setLastWindowWidth(int lastWindowWidth) {
        lastWindowWidth_ = lastWindowWidth;
    }

    void setLastWindowHeight(int lastWindowHeight) {
        lastWindowHeight_ = lastWindowHeight;
    }

    void setLastWindowMaximized(bool lastWindowMaximized) {
        lastWindowMaximized_ = lastWindowMaximized;
    }

    // Explorer details pane (Alt+Shift+P): shown or not, and its width in logical px (kept across sessions).
    bool detailsPaneVisible() const { return detailsPaneVisible_; }
    void setDetailsPaneVisible(bool visible) { detailsPaneVisible_ = visible; }
    int detailsPaneWidth() const { return detailsPaneWidth_; }
    void setDetailsPaneWidth(int width) { detailsPaneWidth_ = width; }

    // Rounded corners of the main window ([Window] RoundedWindowCorners, read when a window opens; false = square corners).
    bool roundedWindowCorners() const { return roundedWindowCorners_; }
    void setRoundedWindowCorners(bool rounded) { roundedWindowCorners_ = rounded; }

    int splitterPos() const {
        return splitterPos_;
    }

    void setSplitterPos(int splitterPos) {
        splitterPos_ = splitterPos;
    }

    // Wave 26: width of the navigation pane in LOGICAL px (one width for every window, like the Windows pane); 0 = never dragged
    int navPaneWidth() const {
        return navPaneWidth_;
    }

    void setNavPaneWidth(int width) {
        navPaneWidth_ = width;
    }

    bool isSidePaneVisible() const {
        return sidePaneVisible_;
    }

    void showSidePane(bool show) {
        sidePaneVisible_ = show;
    }

    Fm::SidePane::Mode sidePaneMode() const {
        return sidePaneMode_;
    }

    void setSidePaneMode(Fm::SidePane::Mode sidePaneMode) {
        sidePaneMode_ = sidePaneMode;
    }

    bool showMenuBar() const {
        return showMenuBar_;
    }

    void setShowMenuBar(bool showMenuBar) {
        showMenuBar_ = showMenuBar;
    }

    bool splitView() const {
        return splitView_;
    }

    void setSplitView(bool split) {
        splitView_ = split;
    }

    // The view and the sort of the folders the user did not adjust: [FolderView] DefaultView / DefaultSortColumn / DefaultSortOrder. Chosen in
    // Preferences > Folders or with "Apply to Folders", never by changing the view inside a folder (docs/fidelity/folder-view-default.md).
    // The older keys Mode / ExplorerMode / SortColumn / SortOrder held the LAST view and sort used: they are not read nor written any more.
    struct FolderViewDefault {
        QByteArray mode;   // explorerViewModeSpec id of a mode folders have: xl, l, m, s, list, details
        Fm::FolderModel::ColumnId sortColumn;
        Qt::SortOrder sortOrder;
        int iconPx = 0;    // p20: [FolderView] DefaultIconSize: "Apply to Folders" in a folder whose icons have a size between two modes; 0 = the size of the mode
        bool operator==(const FolderViewDefault& other) const = default;
    };
    // What a new profile starts with and "Restore Defaults" goes back to: the ONE place that says it (settings.cpp).
    static const FolderViewDefault& factoryFolderViewDefault();
    const FolderViewDefault& folderViewDefault() const {
        return folderViewDefault_;
    }
    // An unknown mode or one that folders do not have becomes the factory one.
    void setFolderViewDefault(const FolderViewDefault& value);
    // folderViewDefault(), after taking what another process of the same profile saved since this one read the file (one stat(); no unsaved choice
    // of this process is lost). Called when a folder is opened and when Preferences shows the page.
    const FolderViewDefault& refreshFolderViewDefault();

    // Wave 22: [FolderView] RememberViews (default true) = "Lembrar as configurações de exibição de cada pasta"
    bool rememberFolderViews() const {
        return rememberFolderViews_;
    }

    void setRememberFolderViews(bool value) {
        rememberFolderViews_ = value;
    }

    bool showHidden() const {
        return showHidden_;
    }

    void setShowHidden(bool showHidden) {
        showHidden_ = showHidden;
    }

    bool sortCaseSensitive() const {
        return sortCaseSensitive_;
    }

    void setSortCaseSensitive(bool value) {
        sortCaseSensitive_ = value;
    }

    QSet<QString> getHiddenPlaces() const {
        return hiddenPlaces_;
    }

    void setHiddenPlace(const QString& str, bool hide) {
        if(hide) {
            hiddenPlaces_ << str;
        }
        else {
            hiddenPlaces_.remove(str);
        }
    }

    bool sortFolderFirst() const {
        return sortFolderFirst_;
    }

    void setSortFolderFirst(bool folderFirst) {
        sortFolderFirst_ = folderFirst;
    }

    bool sortHiddenLast() const {
        return sortHiddenLast_;
    }

    void setSortHiddenLast(bool hiddenLast) {
        sortHiddenLast_ = hiddenLast;
    }

    bool showFilter() const {
        return showFilter_;
    }

    void setShowFilter(bool value) {
        showFilter_ = value;
    }

    bool pathBarButtons() const {
        return pathBarButtons_;
    }

    void setPathBarButtons(bool value) {
        pathBarButtons_ = value;
    }

    // settings for use with libfm
    bool openActivatedFoldersInNewWindow() const {
        return openActivatedFoldersInNewWindow_;
    }

    void setOpenActivatedFoldersInNewWindow(bool enabled) {
        openActivatedFoldersInNewWindow_ = enabled;
    }

    bool singleClick() const {
        return singleClick_;
    }

    void setSingleClick(bool singleClick) {
        singleClick_ = singleClick;
    }

    int autoSelectionDelay() const {
        return autoSelectionDelay_;
    }

    void setAutoSelectionDelay(int value) {
        autoSelectionDelay_ = value;
    }

    bool ctrlRightClick() const {
        return ctrlRightClick_;
    }

    void setCtrlRightClick(bool value) {
        ctrlRightClick_ = value;
    }

    bool useTrash() const {
        if(!supportTrash_) {
            return false;
        }
        return useTrash_;
    }

    void setUseTrash(bool useTrash) {
        useTrash_ = useTrash;
    }

    bool confirmDelete() const {
        return confirmDelete_;
    }

    void setConfirmDelete(bool confirmDelete) {
        confirmDelete_ = confirmDelete;
    }

    bool noUsbTrash() const {
        return noUsbTrash_;
    }

    void setNoUsbTrash(bool noUsbTrash) {
        noUsbTrash_ = noUsbTrash;
        fm_config->no_usb_trash = noUsbTrash_; // also set this to libfm since FmFileOpsJob reads this config value before trashing files.
    }

    bool confirmTrash() const {
        return confirmTrash_;
    }

    void setConfirmTrash(bool value) {
        confirmTrash_ = value;
    }

    // Which button the delete / Recycle Bin confirmations (ExplorerFilePrompts) focus and Enter presses. false (the default) = "Não",
    // the safe answer; true = "Sim", as Windows does.
    bool confirmDeleteYesDefault() const {
        return confirmDeleteYesDefault_;
    }

    void setConfirmDeleteYesDefault(bool value) {
        confirmDeleteYesDefault_ = value;
    }

    bool quickExec() const {
        return quickExec_;
    }

    void setQuickExec(bool value) {
        quickExec_ = value;
        fm_config->quick_exec = quickExec_;
    }

    bool selectNewFiles() const {
        return selectNewFiles_;
    }

    void setSelectNewFiles(bool value) {
        selectNewFiles_ = value;
    }

    int bigIconSize() const {
        return bigIconSize_;
    }

    void setBigIconSize(int bigIconSize) {
        bigIconSize_ = bigIconSize;
    }

    int smallIconSize() const {
        return smallIconSize_;
    }

    void setSmallIconSize(int smallIconSize) {
        smallIconSize_ = smallIconSize;
    }

    int sidePaneIconSize() const {
        return sidePaneIconSize_;
    }

    void setSidePaneIconSize(int sidePaneIconSize) {
        sidePaneIconSize_ = sidePaneIconSize;
    }

    int thumbnailIconSize() const {
        return thumbnailIconSize_;
    }

    QSize folderViewCellMargins() const {
        return folderViewCellMargins_;
    }

    void setFolderViewCellMargins(QSize size) {
        folderViewCellMargins_ = size;
    }

    bool openWithDefaultFileManager() const {
        return openWithDefaultFileManager_;
    }

    void setOpenWithDefaultFileManager(bool open) {
        openWithDefaultFileManager_ = open;
    }

    bool showThumbnails() const {
        return showThumbnails_;
    }

    void setShowThumbnails(bool show) {
        showThumbnails_ = show;
    }

    // [Thumbnail] CacheEnabled (default true): the freedesktop thumbnail cache on disk is read and written. False = thumbnails are
    // generated for the session only (patches/libfm-qt/0011); the process-wide switch lives in Fm::ThumbnailJob.
    bool thumbnailCacheEnabled() const {
        return Fm::ThumbnailJob::diskCacheEnabled();
    }

    void setThumbnailCacheEnabled(bool value) {
        Fm::ThumbnailJob::setDiskCacheEnabled(value);
    }

    void setThumbnailLocalFilesOnly(bool value) {
        Fm::ThumbnailJob::setLocalFilesOnly(value);
    }

    bool thumbnailLocalFilesOnly() const {
        return Fm::ThumbnailJob::localFilesOnly();
    }

    int maxThumbnailFileSize() const {
        return Fm::ThumbnailJob::maxThumbnailFileSize();
    }

    void setMaxThumbnailFileSize(int size) {
        Fm::ThumbnailJob::setMaxThumbnailFileSize(size);
    }

    int maxExternalThumbnailFileSize() const {
        return Fm::ThumbnailJob::maxExternalThumbnailFileSize();
    }

    void setMaxExternalThumbnailFileSize(int size) {
        Fm::ThumbnailJob::setMaxExternalThumbnailFileSize(size);
    }

    void setThumbnailIconSize(int thumbnailIconSize) {
        thumbnailIconSize_ = thumbnailIconSize;
    }

    bool siUnit() {
        return siUnit_;
    }

    void setSiUnit(bool siUnit) {
        siUnit_ = siUnit;
        // override libfm FmConfig settings. FIXME: should we do this?
        fm_config->si_unit = (gboolean)siUnit_;
    }

    bool backupAsHidden() const {
        return backupAsHidden_;
    }

    void setBackupAsHidden(bool value) {
        backupAsHidden_ = value;
        fm_config->backup_as_hidden = backupAsHidden_; // also set this to libfm since fm_file_info_is_hidden() reads this value internally.
    }

    bool showFullNames() const {
        return showFullNames_;
    }

    void setShowFullNames(bool value) {
        showFullNames_ = value;
    }

    bool shadowHidden() const {
        return shadowHidden_;
    }

    void setShadowHidden(bool value) {
        shadowHidden_ = value;
    }

    bool noItemTooltip() const {
        return noItemTooltip_;
    }

    void setNoItemTooltip(bool noTooltip) {
        noItemTooltip_ = noTooltip;
    }

    bool scrollPerPixel() const {
        return scrollPerPixel_;
    }

    void setScrollPerPixel(bool perPixel) {
        scrollPerPixel_ = perPixel;
    }

    // What a turn of the mouse wheel does: as on Windows, the user's own numbers, or as up to 0.6.0. [FolderView] WheelScroll / WheelLines /
    // WheelPage / WheelSmooth / WheelSpeed / SmoothScrolling, in the file only while they are not the factory ones. The option it replaces, ScrollPerPixel (0.6.0 and older), is still written, and a
    // profile where it was turned off by hand and that has none of the new keys keeps what it chose: its own numbers, 3 lines, not smooth.
    const ExplorerScroll::Choice& wheelScroll() const {
        return wheelScroll_;
    }
    void setWheelScroll(const ExplorerScroll::Choice& choice);
    const ExplorerScroll::Choice& refreshWheelScroll();   // what the file says now, also when another process saved it
    // the same for a process that only reads the file (Open / Save): `settings` is at the root of the file
    static ExplorerScroll::Choice readWheelScroll(const QSettings& settings);

    // The check mark on a filtered column title in the dark theme ([FolderView] DarkFilterMark, in the file only while on). Off as on Windows;
    // the light theme always has it (docs/fidelity/column-filter.md).
    bool darkFilterMark() const {
        return darkFilterMark_;
    }
    bool refreshDarkFilterMark();   // what the file says now, also when another process saved it
    void setDarkFilterMark(bool value) {
        darkFilterMark_ = value;
    }
    static bool readDarkFilterMark(const QSettings& settings);

    bool onlyUserTemplates() const {
        return onlyUserTemplates_;
    }

    void setOnlyUserTemplates(bool value) {
        onlyUserTemplates_ = value;
        fm_config->only_user_templates = onlyUserTemplates_;
    }

    bool templateTypeOnce() const {
        return templateTypeOnce_;
    }

    void setTemplateTypeOnce(bool value) {
        templateTypeOnce_ = value;
        fm_config->template_type_once = templateTypeOnce_;
    }

    bool templateRunApp() const {
        return templateRunApp_;
    }

    void setTemplateRunApp(bool value) {
        templateRunApp_ = value;
        fm_config->template_run_app = templateRunApp_;
    }

    // per-folder settings
    FolderSettings loadFolderSettings(const Fm::FilePath& path) const;

    void saveFolderSettings(const Fm::FilePath& path, const FolderSettings& settings);

    void clearFolderSettings(const Fm::FilePath& path) const;

    bool searchNameCaseInsensitive() const {
        return searchNameCaseInsensitive_;
    }

    void setSearchNameCaseInsensitive(bool caseInsensitive) {
        searchNameCaseInsensitive_ = caseInsensitive;
    }

    bool searchContentCaseInsensitive() const {
        return searchContentCaseInsensitive_;
    }

    void setsearchContentCaseInsensitive(bool caseInsensitive) {
        searchContentCaseInsensitive_ = caseInsensitive;
    }

    bool searchNameRegexp() const {
        return searchNameRegexp_;
    }

    void setSearchNameRegexp(bool reg) {
        searchNameRegexp_ = reg;
    }

    bool searchContentRegexp() const {
        return searchContentRegexp_;
    }

    void setSearchContentRegexp(bool reg) {
        searchContentRegexp_ = reg;
    }

    bool searchRecursive() const {
        return searchRecursive_;
    }

    // p12: the recursive search of the address-row box (explorersearch.*): keep the text of documents, its size limit, idle refresh
    bool searchTextCache() const { return searchTextCache_; }
    void setSearchTextCache(bool on) { searchTextCache_ = on; }
    int searchTextCacheMb() const { return searchTextCacheMb_; }
    void setSearchTextCacheMb(int mb) { searchTextCacheMb_ = mb; }
    bool searchIdleRefresh() const { return searchIdleRefresh_; }
    void setSearchIdleRefresh(bool on) { searchIdleRefresh_ = on; }

    void setSearchRecursive(bool rec) {
        searchRecursive_ = rec;
    }

    bool searchhHidden() const {
        return searchhHidden_;
    }

    void setSearchhHidden(bool hidden) {
        searchhHidden_ = hidden;
    }

    // Appearance/IconTheme: "fluent" (default; also any unknown value) or "windows" (icons downloaded after the user's confirmation).
    bool windowsIconTheme() const {
        return windowsIconTheme_;
    }

    void setWindowsIconTheme(bool windows) {
        windowsIconTheme_ = windows;
    }

    // Appearance/PreferDownloadedIcons (default off): in the Windows theme the downloaded icons go before the project's own drawings.
    bool preferDownloadedIcons() const {
        return preferDownloadedIcons_;
    }

    void setPreferDownloadedIcons(bool preferred) {
        preferDownloadedIcons_ = preferred;
    }

    // Appearance/Theme: system (default; follows the desktop live), light or dark (Preferences > View > Tema).
    ThemePreference themePreference() const {
        return themePreference_;
    }

    void setThemePreference(ThemePreference pref) {
        themePreference_ = pref;
    }

    // [UI] Language: "en" (default, also for a profile without the key), "system" or a catalogue code (Preferences > Idioma).
    // Read at start-up by Application::init(); the EXPLORERQT_LANG environment variable wins over it.
    QString language() const {
        return language_;
    }

    void setLanguage(const QString& language) {
        language_ = language;
    }

    // Windows 10 style (classic) context menus; the Windows 11 style stays the default.
    bool classicContextMenu() const {
        return classicContextMenu_;
    }

    void setClassicContextMenu(bool classic) {
        classicContextMenu_ = classic;
    }
    // Another running process of the same profile (another D-Bus session, a window kept from before) may have saved a different choice since this one
    // read the file; its menus would stay as they were until a restart. Adopts the file's value (one stat() while the file is the same; the key is
    // read again only when it was replaced) unless this process has an unsaved choice of its own, and returns the value now in force. No timer, no watcher.
    bool refreshClassicContextMenu();

    // Preferences > User Interface: centred status-bar text with the item count and the free space of the folder's drive (off by default).
    // w20 (H6): what "+", Ctrl+T and the tab strip's double click open: the Home page (default, as measured on Windows 11) or the current folder.
    bool newTabOpensHome() const {
        return newTabOpensHome_;
    }
    void setNewTabOpensHome(bool home) {
        newTabOpensHome_ = home;
    }

    bool centeredStatusInfo() const {
        return centeredStatusInfo_;
    }

    void setCenteredStatusInfo(bool on) {
        centeredStatusInfo_ = on;
    }

    int maxSearchHistory() const {
        return maxSearchHistory_;
    }

    void setMaxSearchHistory(int max);

    void clearSearchHistory();

    QStringList namePatterns() const {
        return namePatterns_;
    }

    void addNamePattern(const QString& pattern);

    QStringList contentPatterns() const {
        return contentPatterns_;
    }

    void addContentPattern(const QString& pattern);

    static QList<int> defaultColumnWidths() {   // Name, Data, Type, Size, ... by visual position (the factory list of "CustomColumnWidths")
        return QList<int>{258, 144, 120, 80, 180, 180, 100, 100};
    }

    // The columns that are hidden from the start (the factory list of "HiddenColumns"): Date created, Date deleted, Owner, Group.
    static QList<int> defaultHiddenColumns() {
        return QList<int>{int(Fm::FolderModel::ColumnFileCrTime), int(Fm::FolderModel::ColumnFileDTime),
                          int(Fm::FolderModel::ColumnFileOwner), int(Fm::FolderModel::ColumnFileGroup)};
    }

    QList<int> getCustomColumnWidths() const {
        QList<int> l;
        for(auto width : std::as_const(customColumnWidths_)) {
            l << width.toInt();
        }
        return l;
    }

    void setCustomColumnWidths(const QList<int> &widths) {
        customColumnWidths_.clear();
        for(auto width : widths) {
            customColumnWidths_ << QVariant(width);
        }
    }

    QList<int> getHiddenColumns() const {
        QList<int> l;
        for(auto width : std::as_const(hiddenColumns_)) {
            l << width.toInt();
        }
        return l;
    }

    void setHiddenColumns(const QList<int> &columns) {
        hiddenColumns_.clear();
        for(auto column : columns) {
            hiddenColumns_ << QVariant(column);
        }
    }

    int getRecentFilesNumber() const {
        return recentFilesNumber_;
    }
    void setRecentFilesNumber(int n);

    QStringList getRecentFiles() const {
        return recentFiles_;
    }
    void clearRecentFiles();
    void addRecentFile(const QString& file);

    void loadRecentFiles();
    void saveRecentFiles(bool deferSync = false);

private:
    bool loadFile(QString filePath);
    bool saveFile(QString filePath, bool deferSync = false);
    // Every key this class persists, handed to `writer` (a ChangedKeysWriter, see settings.cpp). saveFile() runs it against the real file, loadFile() against
    // a recording writer to learn what the loaded state looks like.
    template<class Writer> void writeValues(Writer& writer);
    // What this process last read from / wrote to `persistedFile_`, "Group/key" -> value: a save writes only the keys that differ from it, so a process
    // that never touched a key cannot put its stale copy over what another process (a second instance) saved since.
    QMap<QString, QVariant> persisted_;
    QString persistedFile_;
    // Identity of `persistedFile_` (mtime, size, inode: a save replaces the file, so the inode changes) when this process last read it, or {} when
    // unknown (after a save of its own); refreshSharedChoices() reads its keys again only when the file on disk is another one.
    struct DiskStamp {
        qint64 mtimeNs = -1;
        qint64 size = -1;
        quint64 inode = 0;
        bool operator==(const DiskStamp& other) const = default;
    };
    DiskStamp diskStamp_;
    QString resetMark_;            // [Reset] Last of the file when it was read: which reset this process knows of
    bool recentFilesKnown_ = false;   // recentFiles_ is the list of the file (it is not read while the option is 0): only then may it be written
    static DiskStamp stampOf(const QString& path);   // {} when the file cannot be stat'ed
    void refreshSharedChoices();   // the choices a running process follows when another one saves them

    int toIconSize(int size, IconType type) const;

private:
    void onTrashProbeAnswer(TrashAnswer answer);

    QString profileName_;
    bool supportTrash_ = true;       // provisional until the probe answers (see supportTrash())
    bool trashResolved_ = false;
    bool trashProbeTimedOut_ = false;
    std::shared_ptr<TrashProbeState> trashProbe_;

    // PCManFM specific
    QString fallbackIconThemeName_;
    bool useFallbackIconTheme_;

    bool singleWindowMode_;
    OpenDirTargetType bookmarkOpenMethod_;
    QString suCommand_;
    QString terminal_;
    bool mountOnStartup_;
    bool mountRemovable_;
    bool autoRun_;
    bool closeOnUnmount_;

    int wallpaperMode_;
    QString wallpaper_;
    QSize wallpaperDialogSize_;
    int wallpaperDialogSplitterPos_;
    QString lastSlide_;
    QString wallpaperDir_;
    int slideShowInterval_;
    bool wallpaperRandomize_;
    bool transformWallpaper_;
    bool perScreenWallpaper_;
    QColor desktopBgColor_;
    QColor desktopFgColor_;
    QColor desktopShadowColor_;
    QFont desktopFont_;
    int desktopIconSize_;
    QStringList desktopShortcuts_;

    bool desktopShowHidden_;
    bool desktopHideItems_;
    QHash<QString, bool> desktopHideItemsOnScreens_; // on Wayland
    Qt::SortOrder desktopSortOrder_;
    Fm::FolderModel::ColumnId desktopSortColumn_;
    bool desktopSortFolderFirst_;
    bool desktopSortHiddenLast_;
    bool desktopNoTooltip_;

    bool alwaysShowTabs_;
    bool showTabClose_;
    bool switchToNewTab_;
    bool reopenLastTabs_;
    int splitViewTabsNum_; // number of tabs in the first view frame when reopening last tabs
    QStringList tabPaths_;
    bool rememberWindowSize_;
    int fixedWindowWidth_;
    int fixedWindowHeight_;
    int lastWindowWidth_;
    int lastWindowHeight_;
    bool lastWindowMaximized_;
    int splitterPos_;
    int navPaneWidth_ = 0;
    bool detailsPaneVisible_ = false;
    int detailsPaneWidth_ = 302;
    bool roundedWindowCorners_ = true;   // ExplorerWindowShape::kRoundedByDefault
    bool sidePaneVisible_;
    Fm::SidePane::Mode sidePaneMode_;
    bool showMenuBar_;
    bool splitView_;

    FolderViewDefault folderViewDefault_;
    bool rememberFolderViews_ = true;
    bool showHidden_;
    bool sortFolderFirst_;
    bool sortHiddenLast_;
    bool sortCaseSensitive_;
    bool showFilter_;
    bool pathBarButtons_;

    // settings for use with libfm
    bool openActivatedFoldersInNewWindow_ = false;
    bool singleClick_;
    int autoSelectionDelay_;
    bool ctrlRightClick_;
    bool useTrash_;
    bool confirmDelete_;
    bool noUsbTrash_; // do not trash files on usb removable devices
    bool confirmTrash_; // Confirm before moving files into "trash can"
    bool confirmDeleteYesDefault_; // the delete / trash confirmations default to "Sim" instead of "Não"
    bool quickExec_; // Don't ask options on launch executable file
    bool selectNewFiles_;

    bool showThumbnails_;

    QString archiver_;
    bool siUnit_;
    bool backupAsHidden_;
    bool showFullNames_;
    bool shadowHidden_;
    bool noItemTooltip_;
    bool scrollPerPixel_;
    ExplorerScroll::Choice wheelScroll_;
    bool darkFilterMark_ = false;

    QSet<QString> hiddenPlaces_;

    int bigIconSize_;
    int smallIconSize_;
    int sidePaneIconSize_;
    int thumbnailIconSize_;

    bool onlyUserTemplates_;
    bool templateTypeOnce_;
    bool templateRunApp_;

    QSize folderViewCellMargins_;
    QSize desktopCellMargins_;
    QMargins workAreaMargins_;

    bool openWithDefaultFileManager_;

    bool allSticky_;

    // search settings
    bool searchNameCaseInsensitive_;
    bool searchContentCaseInsensitive_;
    bool searchNameRegexp_;
    bool searchContentRegexp_;
    bool searchRecursive_;
    bool searchTextCache_;
    int searchTextCacheMb_;
    bool searchIdleRefresh_;
    bool searchhHidden_;
    bool classicContextMenu_ = false;
    bool centeredStatusInfo_ = false;
    bool newTabOpensHome_ = true;
    bool windowsIconTheme_ = false;
    bool preferDownloadedIcons_ = false;
    ThemePreference themePreference_ = ThemePreference::System;
    QString language_ = QStringLiteral("en");
    int maxSearchHistory_;
    QStringList namePatterns_;
    QStringList contentPatterns_;

    // detailed list columns
    QList<QVariant> customColumnWidths_;
    QList<QVariant> hiddenColumns_;

    // recent files
    int recentFilesNumber_;
    QStringList recentFiles_;

    QStringList screenNames_; // on Wayland
};

}

#endif // PCMANFM_SETTINGS_H
