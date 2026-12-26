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


#ifndef FM_TABPAGE_H
#define FM_TABPAGE_H

#include <functional>
#include <QWidget>
#include <QVBoxLayout>
#include <QLineEdit>
class QMenu;
#include <optional>
#include <QElapsedTimer>
#include "explorertypeahead.h"
#include <libfm-qt6/browsehistory.h>
#include "view.h"
#include "settings.h"
#include "explorerneterrors.h"
#include "explorerfolderviews.h"

#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/folder.h>

namespace Fm {
class FileLauncher;
class FolderModel;
class ProxyFolderModel;
class CachedFolderModel;
}

namespace PCManFM {

class Launcher;
class ExplorerComputerPage;
class ExplorerHomePage;
struct ExplorerViewModeSpec;

class ProxyFilter : public Fm::ProxyFolderModelFilter {
public:
    ProxyFilter() : fullName_{true} {}
    bool filterAcceptsRow(const Fm::ProxyFolderModel* model, const std::shared_ptr<const Fm::FileInfo>& info) const;
    virtual ~ProxyFilter() {}
    QString getFilterStr() {
        return filterStr_;
    }
    void setFilterStr(QString str) {
        filterStr_ = str;
    }
    void filterFullName(bool fullName) {
        fullName_ = fullName;
    }

private:
    bool fullName_;
    QString filterStr_;
};

//==================================================

class FilterEdit : public QLineEdit {
    Q_OBJECT
public:
    FilterEdit(QWidget *parent = nullptr);
    ~FilterEdit() {};

protected:
    virtual void focusOutEvent(QFocusEvent* event) override {
        Q_EMIT lostFocus();
        QLineEdit::focusOutEvent(event);
    }
    virtual void keyPressEvent(QKeyEvent* event) override;

Q_SIGNALS:
    void lostFocus();
};

class FilterBar : public QWidget {
    Q_OBJECT
public:
    FilterBar(QWidget *parent = nullptr);
    ~FilterBar() {};

    void focusBar() {
        filterEdit_->setFocus();
    }
    void clear() {
        filterEdit_->clear();
    }

Q_SIGNALS:
    void textChanged(const QString &text);
    void lostFocus();

private:
    FilterEdit* filterEdit_;
};

//==================================================

class TabPage : public QWidget {
    Q_OBJECT

public:
    void resetDetailsColumns();                // Redefinir Pastas: back to the factory columns
    enum StatusTextType {
        StatusTextNormal,
        StatusTextSelectedFiles,
        StatusTextFSInfo,
        StatusTextNum
    };

public:
    explicit TabPage(QWidget* parent = nullptr);
    virtual ~TabPage();

    void chdir(Fm::FilePath newPath, bool addHistory = true);

    // L4 (explorerneterrors.h): what the user typed in the address bar for the navigation to `path` (Windows echoes it in "O Windows não
    // pode localizar '...'"), and the tab's one non-modal error box.
    void noteTypedPath(const QString& text, const Fm::FilePath& path);
    ExplorerNetErrors::Presenter* errorPresenter();

    // Navigation generation: bumped by every real chdir() and when the current folder is
    // unmounted; deferred work (C05 restore, B1b mount wait) compares it to detect staleness.
    quint64 navGeneration() const {
        return navGeneration_;
    }

    Fm::FolderView::ViewMode viewMode() {
        return folderSettings_.viewMode();
    }

    void setViewMode(Fm::FolderView::ViewMode mode);
    // remember=false: a default applied to many tabs (Folder Options > Apply to Folders), not the user's choice in this folder
    void setLegacyViewMode(Fm::FolderView::ViewMode mode, bool remember = true);
    static void forgetSessionStateForTesting();   // tests: what a restart forgets (the session-wide This PC mode)
    bool setExplorerViewMode(const char* id);
    const char* explorerViewModeId() const;
    // p20 (Ctrl + wheel over the items): `steps` stops of ExplorerZoom::stops() away from the view of now, > 0 = bigger. Remembered for the
    // folder like a choice of the View menu, written when the wheel rests. False at the end of the sequence.
    bool zoomBy(int steps);
    // the edge of the icons when it is not the one of explorerViewModeId() (between two rows of the View menu), else 0
    int explorerViewIconPx() const;
    // explorerViewModeId(), or the nearest id when the view was set by a plain libfm mode (a folder with settings of its own)
    const char* nearestExplorerViewModeId() const;
    // The default view / sort of folders changed (Preferences, "Apply to Folders"): shows it here unless this folder has a choice of its own, part by
    // part: a folder that remembers only a mode takes the new sort. Nothing is remembered. A running search is left alone until it ends.
    void applyFolderViewDefault();

    void sort(int col, Qt::SortOrder order = Qt::AscendingOrder);

    int sortColumn() {
        return computerActive_ ? computerSortColumn() : folderSettings_.sortColumn();
    }

    Qt::SortOrder sortOrder() {
        return computerActive_ ? computerSortOrder() : folderSettings_.sortOrder();
    }

    bool sortFolderFirst() {
        return folderSettings_.sortFolderFirst();
    }
    void setSortFolderFirst(bool value);

    bool sortHiddenLast() {
        return folderSettings_.sortHiddenLast();
    }
    void setSortHiddenLast(bool value);

    bool sortCaseSensitive() {
        return folderSettings_.sortCaseSensitive();
    }

    void setSortCaseSensitive(bool value);

    bool showHidden() {
        return proxyModel_->showHidden();
    }

    void setShowHidden(bool showHidden);
    // Refreshes what sortFilterChanged would have (folder snapshot + status text) after a blocked setShowHidden().
    void syncShowHiddenState();

    void setShowThumbnails(bool showThumbnails);

    void saveFolderSorting();

    // computer:/// is not a Fm::Folder: the own ExplorerComputerPage replaces the folder view there (docs/fidelity/this-computer-page.md)
    Fm::FilePath path() const {
        return folder_ ? folder_->path() : (computerActive_ ? computerPath_ : (homeActive_ ? homePath_ : Fm::FilePath()));
    }

    // home:/// (Home) is not a Fm::Folder either: ExplorerHomePage (docs/fidelity/home-page.md)
    bool isHomePage() const {
        return homeActive_;
    }
    ExplorerHomePage* homePage() const {
        return homePage_;
    }

    bool isComputerPage() const {
        return computerActive_;
    }
    ExplorerComputerPage* computerPage() const {
        return computerPage_;
    }

    QString pathName();

    const std::shared_ptr<Fm::Folder>& folder() {
        return folder_;
    }

    Fm::FolderModel* folderModel() {
        return reinterpret_cast<Fm::FolderModel*>(folderModel_);
    }

    View* folderView() {
        return folderView_;
    }

    Fm::BrowseHistory& browseHistory() {
        return history_;
    }

    Fm::FileInfoList selectedFiles() {
        return folderView_->selectedFiles();
    }

    Fm::FilePathList selectedFilePaths() {
        return folderView_->selectedFilePaths();
    }

    void selectAll();

    void deselectAll();

    void invertSelection();

    void reload();
    // The window became the active one again: Home and This PC re-read what other programs changed meanwhile (no polling, no timer).
    void windowActivated();

    QString title() const {
        return title_;
    }

    QString statusText(StatusTextType type = StatusTextNormal) const {
        return statusText_[type];
    }

    bool canBackward() {
        return history_.canBackward();
    }

    void backward();

    bool canForward() {
        return history_.canForward();
    }

    void forward();

    void jumpToHistory(int index);

    bool canUp();

    void up();

    void updateFromSettings(Settings& settings);

    void setFileLauncher(Fm::FileLauncher* launcher) {
        folderView_->setFileLauncher(launcher);
    }

    Fm::FileLauncher* fileLauncher() {
        return folderView_->fileLauncher();
    }

    QString getFilterStr() {
        if(proxyFilter_) {
            return proxyFilter_->getFilterStr();
        }
        return QString();
    }

    void setFilterStr(QString str) {
        if(proxyFilter_) {
            proxyFilter_->setFilterStr(str);
        }
    }

    void applyFilter();

    // p12: the address-row box. In a local folder it searches the folder AND its sub-folders by name and content (ExplorerSearchSession, results
    // ranked by relevance replace the folder items while the text is not empty); elsewhere (This PC, Home, the Recycle Bin, network
    // locations) it stays the name filter of the shown items.
    void setSearchText(const QString& text);
    QString searchText();
    bool searchActive() const;
    class ExplorerSearchSession* searchSession() const { return search_; }

    bool hasCustomizedView() const {
        return folderSettings_.isCustomized();
    }
    bool hasRecursiveCustomizedView() const {
        return folderSettings_.isCustomized() && folderSettings_.recursive();
    }
    bool hasInheritedCustomizedView() const {
        return !folderSettings_.isCustomized() && folderSettings_.inheritedPath().isValid();
    }

    void setCustomizedView(bool value, bool recursive = false);

    void goToCustomizedViewSource();

    void transientFilterBar(bool transient);

    void showFilterBar();
    bool isFilterBarVisible() const {
        return (filterBar_ && filterBar_->isVisible());
    }
    void clearFilter() {
        if(filterBar_) {
            filterBar_->clear();
        }
    }

    void createShortcut();

    void setFilesToSelect(const Fm::FilePathList& files) {
        filesToSelect_ = files;
    }

Q_SIGNALS:
    void statusChanged(int type, QString statusText);
    void titleChanged();
    void sortFilterChanged();
    void forwardRequested();
    void backwardRequested();
    void folderUnmounted();
    void folderRemovalFallbackFinished();
    void backspacePressed();
    // emitted after a failed navigation put the tab back on the previous folder
    void previousFolderRestored();
    // This PC (computer:///): the page asks the window to navigate (target: 0 here, 1 new tab, 2 new window)
    void computerOpenRequested(const Fm::FilePath& path, int target);
    void computerViewChanged();                       // mode/sort/group changed: refresh the shared view menu
    void computerViewMenuRequested(QMenu* menu);      // fill "Exibir" of the page's context menu
    void computerAddNetworkRequested();

protected:
    virtual bool eventFilter(QObject* watched, QEvent* event);
    bool typeAheadKey(QKeyEvent* ke);   // a typed character jumps to the item that starts with it (never opens the filter bar)

protected Q_SLOTS:
    void onSelChanged();
    void onUiUpdated();
    void onFileSizeChanged(const QModelIndex& index);
    void onFilesAdded(const Fm::FileInfoList files);
    void onFilterStringChanged(QString str);
    void onLosingFilterBarFocus();
    void onColumnFilterChanged();   // p21: the counts and the selection follow the filter of the column titles

private:
    void freeFolder();
    void clearExplorerViewMode();
    void chooseViewMode(const std::function<void()>& change);
    void rememberViewMode(const QString& key, const char* id);
    void onZoomWheel(int steps);
    static Settings::FolderViewDefault folderViewDefaultFor(const Fm::FilePath& p);
    bool defaultPending_ = false;              // applyFolderViewDefault() waits for the search to end
    static QString viewKey(const Fm::FilePath& p);
    // Wave 26: the columns of the details view (widths / order / hidden, by logical id) per folder, with the last choice as the default
    void applyDetailsColumns();                // folder entry > default set > what Settings holds; before the model reset and after a view switch
    void recordDetailsColumns();               // header state -> the store (its write is debounced)
    void bindDetailsHeader();                  // once per (re)created tree: user moves / hides
    QTreeView* detailsTree() const;
    void loadBaseColumns();
    void applyPageColumns(bool home);          // Home / This PC
    void recordPageColumns(bool home);
    bool applyingColumns_ = false;
    class ExplorerSearchSession* search_ = nullptr;
    int savedSortColumn_ = -1;
    Qt::SortOrder savedSortOrder_ = Qt::AscendingOrder;
    void onSearchActiveChanged(bool active);
    void updateSearchStatus();
    bool hiddenTouched_ = false;
    QList<int> hiddenLogical_;                 // columns hidden through the header menu (logical ids)
    ExplorerFolderViews::Columns baseColumns_; // Settings' widths/hidden as logical ids: the default of a first run
    bool baseAuto_ = false;                    // Settings holds "auto-resize columns"
    QString columnsKey() const;
private Q_SLOTS:
    void onDetailsColumnHidden(int visualIndex, bool hidden);
private:
    void applyViewIconSize(Fm::FolderView::ViewMode mode, const Settings& settings);
    const ExplorerViewModeSpec* explorerViewModeFor(Fm::FolderView::ViewMode mode) const;
    QString formatStatusText();
    void localizeTitle(const Fm::FilePath& path);
public:
    void refreshTitle();   // the name of a library folder changed with the libraries
private:

    void onFolderStartLoading();
    void onFolderFinishLoading();

    // FIXME: this API design is bad and might be removed later
    void onFolderError(const Fm::GErrorPtr& err, Fm::Job::ErrorSeverity severity, Fm::Job::ErrorAction& response);

    void onFolderFsInfo();
    void onFolderRemoved();
    void onFolderUnmount();
    void onFolderContentChanged();

    bool canOpenAdmin();

    // A library the user chose that does not answer: the tab is not sent there now (see chdir()). True = go on.
    bool libraryAnswers(const Fm::FilePath& path);
    void enterComputer(const Fm::FilePath& path);
    void leaveComputer();
    void updateComputerStatus();
    void enterHome();
    void leaveHome();
    void updateHomeStatus();
    int computerSortColumn() const;
    Qt::SortOrder computerSortOrder() const;
    int scrollValue() const;

private:
    View* folderView_;
    Fm::CachedFolderModel* folderModel_;
    Fm::ProxyFolderModel* proxyModel_;
    ProxyFilter* proxyFilter_;
    QVBoxLayout* verticalLayout;
    std::shared_ptr<Fm::Folder> folder_;
    QString title_;
    QString statusText_[StatusTextNum];
    Fm::BrowseHistory history_; // browsing history
    // p21: the column filter of an entry of the history: Back and Forward bring it back, a new navigation to the same folder does not (measured)
    void addToHistory(const Fm::FilePath& path);
    QHash<int, QPair<Fm::FilePath, QHash<int, QSet<QString>>>> historyFilters_;
    int shownEntry_ = -1;   // the history entry whose folder is shown
    Fm::FilePath lastFolderPath_; // last browsed folder
    // C05: state before a history-adding chdir, to undo it if the new folder cannot be loaded
    Fm::BrowseHistory restoreHistory_;
    Fm::FilePath restorePath_;
    bool restorePending_ = false;
    bool loadFailed_ = false;   // L4: the folder reported an error that means it cannot be shown (denied, not found, network ...): go back like C05
    QString typedText_;         // L4: noteTypedPath()
    Fm::FilePath typedPath_;
    ExplorerNetErrors::Presenter* errors_ = nullptr;
    quint64 navGeneration_ = 0; // bumped by every chdir(); stale deferred restores are dropped
    Fm::FilePath answeredLibrary_;   // a slow library folder that just answered: libraryAnswers() does not ask again
    bool overrideCursor_;
    FolderSettings folderSettings_;
    // Transient presentation only. FolderSettings still owns the legacy mode.
    struct ExplorerViewChoice {
        Fm::FilePath path;
        const ExplorerViewModeSpec* spec;
        bool fromDefault = false;   // the default of folders, not a choice made here: the icon sizes of Preferences apply to it
        int iconPx = 0;             // p20: a size between the named modes; 0 = the size of `spec`
        Fm::FolderView::ViewMode libfmMode() const;
    };
    std::optional<ExplorerViewChoice> explorerViewChoice_;
    struct ViewBeforeSearch { std::optional<ExplorerViewChoice> choice; Fm::FolderView::ViewMode mode; };
    std::optional<ViewBeforeSearch> viewBeforeSearch_;   // p20: the wheel changed the results: the folder gets its own view back when the search ends
    std::optional<int> zoomSteps_;   // turns of the wheel waiting for the event loop
    int lastSortColumn_ = -1;   // sort of the folder as loaded / last remembered (Wave 22)
    int lastSortOrder_ = 0;
    QTimer* selectionTimer_;
    FilterBar* filterBar_;
    ExplorerTypeAhead::Search typeAhead_;
    QElapsedTimer typeAheadClock_;
    QStringList filesToTrust_;
    Fm::FilePathList filesToSelect_; // files to select
    bool changingDir_; // chdir is in progress
    ExplorerComputerPage* computerPage_ = nullptr;
    Fm::FolderModel* emptyModel_ = nullptr; // source of the proxy while This PC is shown (View::folder() dereferences it)
    bool computerActive_ = false;
    Fm::FilePath computerPath_;
    ExplorerHomePage* homePage_ = nullptr;
    bool homeActive_ = false;
    Fm::FilePath homePath_;
};

}

#endif // FM_TABPAGE_H
