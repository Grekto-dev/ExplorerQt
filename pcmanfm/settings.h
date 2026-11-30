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
#include "explorertheme.h"
#include <QObject>
#include <functional>
#include <memory>
#include <libfm-qt6/folderview.h>
#include <libfm-qt6/foldermodel.h>
#include "desktopwindow.h"
#include <libfm-qt6/sidepane.h>
#include <libfm-qt6/core/thumbnailjob.h>
#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/legacy/fm-config.h>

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
    // from ever opening a window. The value starts as "yes" -- the safe guess: the Lixeira path of the app asks GIO `access::can-trash` of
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

    void setFallbackIconThemeName(QString iconThemeName) {
        fallbackIconThemeName_ = iconThemeName;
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

    DesktopWindow::WallpaperMode wallpaperMode() const {
        return DesktopWindow::WallpaperMode(wallpaperMode_);
    }

    void setWallpaperMode(int wallpaperMode) {
        wallpaperMode_ = wallpaperMode;
    }

    QString wallpaper() const {
        return wallpaper_;
    }

    void setWallpaper(const QString& wallpaper) {
        wallpaper_ = wallpaper;
    }

    QSize wallpaperDialogSize() const {
        return wallpaperDialogSize_;
    }

    void setWallpaperDialogSize(const QSize& size) {
        wallpaperDialogSize_ = size;
    }

    int wallpaperDialogSplitterPos() const {
        return wallpaperDialogSplitterPos_;
    }

    void setWallpaperDialogSplitterPos(int pos) {
        wallpaperDialogSplitterPos_ = pos;
    }

    QString wallpaperDir() const {
        return wallpaperDir_;
    }

    void setLastSlide(QString wallpaper) {
        lastSlide_ = wallpaper;
    }

    QString lastSlide() const {
        return lastSlide_;
    }

    void setWallpaperDir(QString dir) {
        wallpaperDir_ = dir;
    }

    int slideShowInterval() const {
        return slideShowInterval_;
    }

    void setSlideShowInterval(int interval) {
        slideShowInterval_ = interval;
    }

    bool wallpaperRandomize() const {
       return wallpaperRandomize_;
    }

    void setWallpaperRandomize(bool randomize) {
        wallpaperRandomize_ = randomize;
    }

    bool transformWallpaper() const {
       return transformWallpaper_;
    }

    void setTransformWallpaper(bool tr) {
        transformWallpaper_ = tr;
    }

    bool perScreenWallpaper() const {
       return perScreenWallpaper_;
    }

    void setPerScreenWallpaper(bool tr) {
        perScreenWallpaper_ = tr;
    }

    const QColor& desktopBgColor() const {
        return desktopBgColor_;
    }

    void setDesktopBgColor(QColor desktopBgColor) {
        desktopBgColor_ = desktopBgColor;
    }

    const QColor& desktopFgColor() const {
        return desktopFgColor_;
    }

    void setDesktopFgColor(QColor desktopFgColor) {
        desktopFgColor_ = desktopFgColor;
    }

    const QColor& desktopShadowColor() const {
        return desktopShadowColor_;
    }

    void setDesktopShadowColor(QColor desktopShadowColor) {
        desktopShadowColor_ = desktopShadowColor;
    }

    QFont desktopFont() const {
        return desktopFont_;
    }

    void setDesktopFont(QFont font) {
        desktopFont_ = font;
    }

    int desktopIconSize() const {
        return desktopIconSize_;
    }

    void setDesktopIconSize(int desktopIconSize) {
        desktopIconSize_ = desktopIconSize;
    }

    QStringList desktopShortcuts() const {
        return desktopShortcuts_;
    }

    void setDesktopShortcuts(const QStringList& list) {
        desktopShortcuts_ = list;
    }

    bool desktopShowHidden() const {
        return desktopShowHidden_;
    }

    void setDesktopShowHidden(bool desktopShowHidden) {
        desktopShowHidden_ = desktopShowHidden;
    }

    bool desktopHideItems(const QString& screenName = QString()) const {
        if(screenName.isEmpty()) { // X11
            return desktopHideItems_;
        }
        return desktopHideItemsOnScreens_.value(screenName, false); // Wayland
    }

    void setDesktopHideItems(bool hide, const QString& screenName = QString()) {
        if(screenName.isEmpty()) { // X11
            desktopHideItems_ = hide;
        }
        else { // Wayland
            if(!screenNames_.contains(screenName)) {
                screenNames_ << screenName;
            }
            desktopHideItemsOnScreens_.insert(screenName, hide);
        }
    }

    Qt::SortOrder desktopSortOrder() const {
        return desktopSortOrder_;
    }

    void setDesktopSortOrder(Qt::SortOrder desktopSortOrder) {
        desktopSortOrder_ = desktopSortOrder;
    }

    Fm::FolderModel::ColumnId desktopSortColumn() const {
        return desktopSortColumn_;
    }

    void setDesktopSortColumn(Fm::FolderModel::ColumnId desktopSortColumn) {
        desktopSortColumn_ = desktopSortColumn;
    }

    bool desktopSortFolderFirst() const {
        return desktopSortFolderFirst_;
    }

    void setDesktopSortFolderFirst(bool desktopFolderFirst) {
        desktopSortFolderFirst_ = desktopFolderFirst;
    }

    bool desktopSortHiddenLast() const {
        return desktopSortHiddenLast_;
    }

    void setDesktopSortHiddenLast(bool desktopHiddenLast) {
        desktopSortHiddenLast_ = desktopHiddenLast;
    }

    bool desktopNoTooltip() const {
        return desktopNoTooltip_;
    }

    void setDesktopNoTooltip(bool noTooltip) {
        desktopNoTooltip_ = noTooltip;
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

    Fm::FolderView::ViewMode viewMode() const {
        return viewMode_;
    }

    void setViewMode(Fm::FolderView::ViewMode viewMode) {
        viewMode_ = viewMode;
    }

    // Wave 22: [FolderView] RememberViews (default true) = "Lembrar as configurações de exibição de cada pasta"; ExplorerMode = the Explorer
    // mode id (xl, l, m, s, list, details) of the last choice, the default of folders that have none of their own.
    bool rememberFolderViews() const {
        return rememberFolderViews_;
    }

    void setRememberFolderViews(bool value) {
        rememberFolderViews_ = value;
    }

    const QByteArray& explorerViewModeDefault() const {
        return explorerViewModeDefault_;
    }

    void setExplorerViewModeDefault(const QByteArray& id) {
        explorerViewModeDefault_ = id;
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

    Qt::SortOrder sortOrder() const {
        return sortOrder_;
    }

    void setSortOrder(Qt::SortOrder sortOrder) {
        sortOrder_ = sortOrder;
    }

    Fm::FolderModel::ColumnId sortColumn() const {
        return sortColumn_;
    }

    void setSortColumn(Fm::FolderModel::ColumnId sortColumn) {
        sortColumn_ = sortColumn;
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

    QSize desktopCellMargins() const {
        return desktopCellMargins_;
    }

    void setDesktopCellMargins(QSize size) {
        desktopCellMargins_ = size;
    }

    QMargins workAreaMargins() const {
        return workAreaMargins_;
    }

    void setWorkAreaMargins(QMargins margins) {
        workAreaMargins_ = margins;
    }

    bool openWithDefaultFileManager() const {
        return openWithDefaultFileManager_;
    }

    void setOpenWithDefaultFileManager(bool open) {
        openWithDefaultFileManager_ = open;
    }

    bool allSticky() const {
        return allSticky_;
    }

    void setAllSticky(bool sticky) {
        allSticky_ = sticky;
    }

    bool showThumbnails() const {
        return showThumbnails_;
    }

    void setShowThumbnails(bool show) {
        showThumbnails_ = show;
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

    // Appearance/Theme: system (default; follows the desktop live), light or dark (Preferências > Exibição > Tema).
    ThemePreference themePreference() const {
        return themePreference_;
    }

    void setThemePreference(ThemePreference pref) {
        themePreference_ = pref;
    }

    // [UI] Language: "en" (default, also for a profile without the key), "system" or a catalogue code (Preferências > Idioma / Language).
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

    // Opções de Pasta > Geral: centred status-bar text with the item count and the free space of the folder's drive (off by default).
    // w20 (H6): what "+", Ctrl+T and the tab strip's double click open: the Início page (default, as measured on Windows 11) or the current folder.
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

    static QList<int> defaultColumnWidths() {   // Nome, Data, Tipo, Tamanho, ... by visual position (the factory list of "CustomColumnWidths")
        return QList<int>{258, 144, 120, 80, 180, 180, 100, 100};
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

    Fm::FolderView::ViewMode viewMode_;
    bool rememberFolderViews_ = true;
    QByteArray explorerViewModeDefault_;
    bool showHidden_;
    Qt::SortOrder sortOrder_;
    Fm::FolderModel::ColumnId sortColumn_;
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
    bool searchhHidden_;
    bool classicContextMenu_ = false;
    bool centeredStatusInfo_ = false;
    bool newTabOpensHome_ = true;
    bool windowsIconTheme_ = false;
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
