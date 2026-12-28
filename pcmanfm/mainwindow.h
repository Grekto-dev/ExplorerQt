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

#ifndef FM_MAIN_WINDOW_H
#define FM_MAIN_WINDOW_H

#include "ui_main-win.h"
#include <QPointer>
#include <QHash>
#include <QList>
#include <QMainWindow>
#include <QListView>
#include <QSortFilterProxyModel>
#include <QLineEdit>
#include <QTabWidget>
#include <QMessageBox>
#include <QTabBar>
#include <QStackedWidget>
#include <QSplitter>
#include "launcher.h"
#include "tabbar.h"
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/bookmarks.h>

class QActionGroup;
class QToolButton;
class QAbstractButton;

namespace Fm {
class PathEdit;
class PathBar;
}

namespace PCManFM {

class ViewFrame : public QFrame {
    Q_OBJECT
public:
    ViewFrame(QWidget* parent = nullptr);
    ~ViewFrame() {};

    void createTopBar(bool usePathButtons);
    void removeTopBar();

    QWidget* getTopBar() const {
        return topBar_;
    }
    TabBar* getTabBar() const {
        return tabBar_;
    }
    QStackedWidget* getStackedWidget() const {
        return stackedWidget_;
    }

private:
    QWidget* topBar_;
    TabBar* tabBar_;
    QStackedWidget* stackedWidget_;
};

//======================================================================

class TabPage;
class Settings;
namespace ExplorerCommandBarModel { struct Context; struct Layout; }
class ExplorerComputerSource;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(Fm::FilePath path = Fm::FilePath());
    virtual ~MainWindow();

    void chdir(Fm::FilePath path, ViewFrame* viewFrame);
    void chdir(Fm::FilePath path) {
        chdir(path, activeViewFrame_);
    }

    void addTab(Fm::FilePath path, ViewFrame* viewFrame);
    void addTab(Fm::FilePath path);

    TabPage* currentPage(ViewFrame* viewFrame) {
        return reinterpret_cast<TabPage*>(viewFrame->getStackedWidget()->currentWidget());
    }
    TabPage* currentPage() {
        return currentPage(activeViewFrame_);
    }

    void updateFromSettings(Settings& settings);
    // Folder Options only: refresh the requested defaults, never saved folder overrides.
    void applyExplorerFolderDefaults(Settings& settings, bool hiddenChanged, bool applyViewMode);
    void applyFolderViewDefault();   // the open folders that were not adjusted show Settings::folderViewDefault()

    // Common tail for legacy actions and A09: restore the Details layout and sync the active tab's menu.
    void viewModeChanged(TabPage* page);
    // Classic context menu "Exibir": one exclusive entry per available View mode (same actions as the toolbar menu).
    void fillContextViewMenu(QMenu* menu);
    // Entries of the Windows 11 context-menu list that act on the current selection (the same code as the command bar / Ctrl+Shift+C).
    void compressSelectedToZip();          // "Compactar para > Arquivo ZIP"
    void rotateSelectedImagesFromMenu(bool left) { rotateSelectedImages(left); }
    void setSelectedImageAsBackgroundFromMenu() { setSelectedImageAsBackground(); }

    // The folder of every tab of this window (all view frames, in order): what a restart reopens (Application::restartForLanguage()).
    QStringList tabPaths() const;

    static MainWindow* lastActive() {
        return lastActive_;
    }

    void openFolderAndSelectFiles(const Fm::FilePathList& files, bool inNewTab = true);

protected Q_SLOTS:

    void onPathEntryReturnPressed();
    void onPathBarChdir(const Fm::FilePath& dirPath);
    void onPathBarMiddleClickChdir(const Fm::FilePath &dirPath);

    void on_actionNewTab_triggered();
    void on_actionNewWin_triggered();
    void on_actionNewFolder_triggered();
    void on_actionNewBlankFile_triggered();
    void on_actionCloseTab_triggered();
    void on_actionCloseWindow_triggered();
    void on_actionFileProperties_triggered();
    void on_actionFolderProperties_triggered();

    void on_actionCut_triggered();
    void on_actionCopy_triggered();
    void on_actionPaste_triggered();
    void on_actionDelete_triggered();
    void on_actionRename_triggered();
    void on_actionBulkRename_triggered();
    void on_actionSelectAll_triggered();
    void on_actionDeselectAll_triggered();
    void on_actionInvertSelection_triggered();
    void on_actionPreferences_triggered();

    void on_actionGoBack_triggered();
    void on_actionGoForward_triggered();
    void on_actionGoUp_triggered();
    void on_actionHome_triggered();
    void on_actionReload_triggered();
    void on_actionConnectToServer_triggered();

    void on_actionIconView_triggered();
    void on_actionCompactView_triggered();
    void on_actionDetailedList_triggered();
    void on_actionThumbnailView_triggered();

    void on_actionGo_triggered();
    void on_actionShowHidden_triggered(bool check);
    void on_actionShowThumbnails_triggered(bool check);
    void on_actionSplitView_triggered(bool check);
    void on_actionPreserveView_triggered(bool checked);
    void on_actionPreserveViewRecursive_triggered(bool checked);
    void on_actionGoToCustomizedViewSource_triggered();

    void on_actionByFileName_triggered(bool checked);
    void on_actionByMTime_triggered(bool checked);
    void on_actionByCrTime_triggered(bool checked);
    void on_actionByDTime_triggered(bool checked);
    void on_actionByOwner_triggered(bool checked);
    void on_actionByGroup_triggered(bool checked);
    void on_actionByFileType_triggered(bool checked);
    void on_actionByFileSize_triggered(bool checked);
    void on_actionAscending_triggered(bool checked);
    void on_actionDescending_triggered(bool checked);
    void on_actionFolderFirst_triggered(bool checked);
    void on_actionHiddenLast_triggered(bool checked);
    void on_actionCaseSensitive_triggered(bool checked);
    void on_actionFilter_triggered(bool checked);
    void on_actionUnfilter_triggered();
    void on_actionShowFilter_triggered();

    void on_actionLocationBar_triggered(bool checked);
    void on_actionPathButtons_triggered(bool checked);

    void on_actionApplications_triggered();
    void on_actionComputer_triggered();
    void on_actionTrash_triggered();
    void on_actionNetwork_triggered();
    void on_actionDesktop_triggered();
    void on_actionAddToBookmarks_triggered();
    void on_actionEditBookmarks_triggered();

    void on_actionOpenTerminal_triggered();
    void on_actionCreateLauncher_triggered();
    void on_actionOpenAsAdmin_triggered();
    void on_actionOpenAsRoot_triggered();
    void on_actionCopyFullPath_triggered();
    void on_actionFindFiles_triggered();

    void on_actionAbout_triggered();
    void on_actionHiddenShortcuts_triggered();

    void onBookmarkActionTriggered();

    void onTabBarCloseRequested(int index);
    void onTabBarCurrentChanged(int index);
    void onTabBarTabMoved(int from, int to);

    void onShortcutPrevTab();
    void onShortcutNextTab();
    void onShortcutJumpToTab();

    void onStackedWidgetWidgetRemoved(int index);

    void onTabPageTitleChanged();
    void onTabPageStatusChanged(int type, QString statusText);
    void onTabPageSortFilterChanged();

    void onSidePaneChdirRequested(int type, const Fm::FilePath &path);
    void onSidePaneOpenFolderInNewWindowRequested(const Fm::FilePath &path);
    void onSidePaneOpenFolderInNewTabRequested(const Fm::FilePath &path);
    void onSidePaneOpenFolderInTerminalRequested(const Fm::FilePath &path);
    void onSidePaneCreateNewFolderRequested(const Fm::FilePath &path);
    void onSidePaneModeChanged(Fm::SidePane::Mode mode);
    void on_actionSidePane_triggered(bool check);
    void onSplitterMoved(int pos, int index);
    void onResetFocus();

    void onBackForwardContextMenu(QPoint pos);

    void onFolderUnmounted();

    void tabContextMenu(const QPoint& pos);
    void onTabBarClicked(int index);
    void closeLeftTabs();
    void closeRightTabs();
    void closeOtherTabs() {
        closeLeftTabs();
        closeRightTabs();
    }
    // The frame whose tab was clicked (split view: not always the active one) and the index of that tab.
    void closeTabsLeftOf(ViewFrame* viewFrame, int index);
    void closeTabsRightOf(ViewFrame* viewFrame, int index);
    void focusPathEntry();
    void toggleMenuBar(bool checked);
    void updateRecenMenu();
    void clearRecentMenu();
    void lanunchRecentFile();
    void detachTab();

    void onBookmarksChanged();

    void onSettingHiddenPlace(const QString& str, bool hide);

    void on_actionCleanPerFolderConfig_triggered();

protected:
    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void closeTab(int index, ViewFrame* viewFrame, bool remember = true);
    void closeTab(int index) {
        closeTab(index, activeViewFrame_);
    }
    virtual void resizeEvent(QResizeEvent* event) override;
    virtual void closeEvent(QCloseEvent* event) override;
    virtual void dragEnterEvent(QDragEnterEvent* event) override;
    virtual void dropEvent(QDropEvent* event) override;
    virtual bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void setupExplorerChrome();
    void setupExplorerViewMenu();
    void updateExplorerSearch();
    void updateExplorerDeleteLabel();
    void applyExplorerTheme(); // re-style chrome/menus/buttons when the effective palette flips light<->dark
    void reopenClosedTab();
    ViewFrame* viewFrameForTabBar(TabBar* tabBar);
    void loadBookmarksMenu();
    void updateUIForCurrentPage(bool setFocus = true);
    void updateViewMenuForCurrentPage();
    void updateSelectedActions();
    void updateStatusBarForCurrentPage();
    void setRTLIcons(bool isRTL);
    void createPathBar(bool usePathButtons);
    void addViewFrame(const Fm::FilePath& path);
    ViewFrame* viewFrameForTabPage(TabPage* page);
    int addTabWithPage(TabPage* page, ViewFrame* viewFrame, Fm::FilePath path = Fm::FilePath());
    void dropTab(QObject* source);
    void setTabIcon(TabPage* tabPage);
    void syncLibraryNames();   // "Up" and Go > Desktop follow the Desktop library's name

private:
    QToolBar* explorerCommands_ = nullptr;
    QLineEdit* explorerSearch_ = nullptr;
    QAction* explorerShare_ = nullptr;
    class ExplorerHomeFilterButton* explorerFilter_ = nullptr;   // "Filtro" of Home (explorerhomefilter.cpp); its action is visible only on that page
    QAction* explorerFilterAction_ = nullptr;
    QPointer<class ExplorerHomeFilterPopup> explorerFilterPopup_;
    void syncExplorerFilter();
    void openExplorerFilterMenu();
    // Wave 34: the command bar follows the nature of the folder and the selection (explorercommandbarmodel.*, docs/fidelity/commandbar-by-folder.md).
    void syncExplorerCommandBar();                                  // show/hide/enable the buttons; never rebuilds them
    bool explorerCommandAllows(int id) const { return explorerCommandEnabled_.value(id, true); }   // the model's "enabled" for a generic button (ExplorerCommandBarModel::Id)
    ExplorerCommandBarModel::Context explorerCommandContext();
    void fillExplorerMoreLead(QMenu* menu);                         // the entries a narrow window / the Recycle Bin put at the top of "···"
    void restoreFromTrash(bool all);
    // Wave 35: "Ejetar" of the bar. The drive(s) come from the computer source of the page (This PC) or from a window-level source (a folder on a
    // removable drive); the action is source->eject(id), the same call the context menu of This PC makes (asynchronous, errors reported by the tab).
    void ejectFromCommandBar();
    class ExplorerComputerSource* explorerEjectSource();
    QPointer<class ExplorerComputerSource> explorerEjectSource_;
    QList<QString> explorerEjectIds_;                               // the drives the bar's "Ejetar" would take now (set by explorerCommandContext)
    QPointer<class ExplorerComputerSource> explorerEjectSourceOfIds_;
    void extractSelectedArchive();
    void mountSelectedImage();
    void setExplorerCommandCan(int id, bool can);                   // a contextual command (ExplorerCommandBarModel::Id) can be carried out now, on the bar or in "···"
    // Wave 37: Set as desktop background / Rotate (explorerimageactions.cpp).
    void syncExplorerImageActions(const ExplorerCommandBarModel::Layout& layout, const ExplorerCommandBarModel::Context& context);
    void rotateSelectedImages(bool left);
    void setSelectedImageAsBackground();
    int explorerRotateRunning_ = 0;                                 // runs in flight (a second one on the same files waits)
    QPointer<QObject> explorerWallpaperJob_;
    QHash<int, QAbstractButton*> explorerCommandButtons_;               // ExplorerCommandBarModel::Id -> its button
    QHash<int, QAction*> explorerCommandActions_;                   // ... -> the action that shows/hides it in the bar
    QHash<int, bool> explorerCommandEnabled_;                       // ... -> what the model allows now
    QList<QAction*> explorerCommandDividers_;                       // after New, after Delete, before the selection group
    QList<int> explorerOverflowIds_;                                // what the width moved into "···"
    bool explorerSortInMore_ = false, explorerViewInMore_ = false;
    bool explorerOptimizeFormat_ = false;                           // "···" lists Otimizar / Formatar (dimmed) for a removable disk
    QList<QAction*> explorerMoreLead_;
    QString explorerCommandSignature_;
    int explorerTrashFull_ = -1;                                    // -1 unknown; set by the navigation pane (it owns the monitor of trash:///)
    bool explorerCommandSyncing_ = false;
    QAction* explorerDetails_ = nullptr;
    class ExplorerDetailsPane* detailsPane_ = nullptr;   // Alt+Shift+P pane (explorerdetailspane.cpp)
    // Wave 26: the width of the navigation pane persists (settings "NavPaneWidth", logical px; written 300 ms after the last drag step)
    QTimer* navWidthSave_ = nullptr;
    void setupNavPanePersistence();
    void applyNavPaneWidth();
public:
    static void setNavWidthPersistenceEnabled(bool on);   // test hook: the RED mutation of the persistence test
    static int navPaneMinWidth();
    static int navPaneMaxWidth(int windowWidth);   // half of the window
    static constexpr int kNavPaneSaveDelayMs = 300;
private:
    class ExplorerFreeSpace* freeSpace_ = nullptr;       // free space of the current folder's drive (centred status text; explorerfreespace.cpp)
    void updateFreeSpaceLocation(TabPage* page);
    class ExplorerLiveWatch* liveWatch_ = nullptr;        // folders whose monitor is blind (inotify refused, FUSE/NFS/SMB): a slow look at the directory (explorerlivewatch.cpp)
    void syncLiveWatch(TabPage* page);
    void syncLiveWatchActivity();                         // watched only while the window is shown, not minimised and the active one
    void syncFreeSpaceActivity();                         // active only while the option is on and the window is shown
    void setupExplorerDetails();
    QActionGroup* explorerViewModes_ = nullptr;
    QAction *statusDetails_ = nullptr, *statusLarge_ = nullptr;   // the two buttons of the status bar
    bool explorerDark_ = false; // scheme the chrome stylesheet was last generated for
    QString explorerIconSet_;   // icon set (ExplorerIcons::iconSetName()) it was last generated for
    QWidget* explorerTitle_ = nullptr;
    Ui::MainWindow ui;
    Fm::PathEdit* pathEntry_;
    Fm::PathBar* pathBar_;
    std::shared_ptr<Fm::Bookmarks> bookmarks_;
    Launcher fileLauncher_;
    int rightClickIndex_;
    bool updatingViewMenu_;
    QAction* menuSep_;
    QAction* menuSpacer_;

    ViewFrame* activeViewFrame_;
    // The split mode of this window is changed only from its settings,
    // not from another window. So, we get the mode at the start and keep it.
    bool splitView_;

    QList<Fm::FilePath> closedTabs_; // most recently closed tabs (newest last), for Ctrl+Shift+T
    int splitTabsNum_; // number of tabs to be restored from the first view frame of the last window

    static QPointer<MainWindow> lastActive_;
};

}

#endif // FM_MAIN_WINDOW_H
