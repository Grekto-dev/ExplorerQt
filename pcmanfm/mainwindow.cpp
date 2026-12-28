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

#include "explorerfileicon.h"
#include "mainwindow.h"
#include "explorerlibraries.h"
#include "explorerquickaccess.h"
#include "explorerbounded.h"
#include "explorercomputerpage.h"
#include <QFile>
#include "explorerundo.h"
#include "explorermenudot.h"
#include "explorerlivewatch.h"
#include "explorerbreadcrumb.h"
#include "explorerdetailspane.h"
#include "explorerfreespace.h"
#include <cmath>
#include <QSignalBlocker>

#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QAction>
#include <QActionGroup>
#include <QWidgetAction>
#include <QVBoxLayout>
#include <QMessageBox>
#include <QSplitter>
#include <QToolButton>
#include <QShortcut>
#include <QKeySequence>
#include <QSettings>
#include <QMimeData>
#include <QStandardPaths>
#include <QClipboard>
#include <QDebug>
#include <QTreeView>
#include "explorerstyle_nav.h"
#include "explorerfolderviews.h"
#include <QHeaderView>

#include "tabpage.h"
#include "launcher.h"
#include "explorerchrome.h"
#include "exploreraddressicon.h"
#include "explorerproperties.h"
#include "exploreranimation.h"
#include "explorercontent.h"
#include "explorericons.h"
#include "explorertokens.h"
#include "explorertransient.h"
#include "explorerwindowshape.h"
#include "explorerfileprompts.h"
#include "explorercommandbarmodel.h"
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/bookmarkaction.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/utilities.h>
#include <libfm-qt6/filepropsdialog.h>
#include <libfm-qt6/pathedit.h>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/mountoperation.h>
#include "exploreraboutdialog.h"
#include <QTextEdit>
#include "ui_shortcuts.h"
#include "application.h"
#include "bulkrename.h"
#include "explorerrenameprompts.h"

using namespace Fm;

namespace PCManFM {

ViewFrame::ViewFrame(QWidget* parent):
    QFrame(parent),
    topBar_(nullptr) {
    QVBoxLayout* vBox = new QVBoxLayout;
    vBox->setContentsMargins(0, 0, 0, 0);

    tabBar_ = new TabBar;
    tabBar_->setFocusPolicy(Qt::NoFocus);
    stackedWidget_ = new QStackedWidget;
    vBox->addWidget(tabBar_);
    vBox->addWidget(stackedWidget_, 1);
    setLayout(vBox);

    // tabbed browsing interface
    tabBar_->setDocumentMode(true);
    tabBar_->setExpanding(false);
    tabBar_->setMovable(true); // reorder the tabs by dragging
    // switch to the tab under the cursor during dnd.
    tabBar_->setChangeCurrentOnDrag(true);
    tabBar_->setAcceptDrops(true);
    tabBar_->setContextMenuPolicy(Qt::CustomContextMenu);
}

void ViewFrame::createTopBar(bool usePathButtons) {
    if(QVBoxLayout* vBox = qobject_cast<QVBoxLayout*>(layout())) {
        if(usePathButtons) {
            if (qobject_cast<Fm::PathEdit*>(topBar_)) {
                delete topBar_;
                topBar_ = nullptr;
            }
            if(topBar_ == nullptr) {
                topBar_ = new Fm::PathBar();
                vBox->insertWidget(0, topBar_);
            }
        }
        else {
            if(qobject_cast<Fm::PathBar*>(topBar_)) {
                delete topBar_;
                topBar_ = nullptr;
            }
            if(topBar_ == nullptr) {
                topBar_ = new Fm::PathEdit();
                vBox->insertWidget(0, topBar_);
            }
        }
    }
}

void ViewFrame::removeTopBar() {
    if(topBar_ != nullptr) {
        if(QVBoxLayout* vBox = qobject_cast<QVBoxLayout*>(layout())) {
            vBox->removeWidget(topBar_);
            delete topBar_;
            topBar_ = nullptr;
        }
    }
}

//======================================================================

// static
QPointer<MainWindow> MainWindow::lastActive_;

// Tools > Open in Terminal shows the same drawing as the context menus, not the system theme's (which stays while an icon theme has none).
static void useOwnTerminalIcon(QAction* action) {
    const QIcon own = ExplorerIcons::icon(QStringLiteral("terminal"));
    if(!own.isNull()) action->setIcon(own);
}

MainWindow::MainWindow(Fm::FilePath path):
    QMainWindow(),
    pathEntry_(nullptr),
    pathBar_(nullptr),
    bookmarks_{Fm::Bookmarks::globalInstance()},
    fileLauncher_(this),
    rightClickIndex_(-1),
    updatingViewMenu_(false),
    menuSpacer_(nullptr),
    activeViewFrame_(nullptr),
    splitTabsNum_(-1) {

    Settings& settings = static_cast<Application*>(qApp)->settings();
    setAttribute(Qt::WA_DeleteOnClose);
    // setup user interface
    ui.setupUi(this);

    // add a warning label to the root instance
    if(geteuid() == 0) {
        QLabel *warningLabel = new QLabel(tr("Root Instance"));
        warningLabel->setAlignment(Qt::AlignCenter);
        warningLabel->setTextInteractionFlags(Qt::NoTextInteraction);
        warningLabel->setStyleSheet(QLatin1String("QLabel {background-color: #7d0000; color: white; font-weight:bold; border-radius: 3px; margin: 2px; padding: 5px;}"));
        ui.verticalLayout->addWidget(warningLabel);
        ui.verticalLayout->setStretch(0, 1);
    }

    splitView_ = false; // The Explorer interface has a single content pane.
    settings.setSplitView(false);
    ui.actionSplitView->setVisible(false);
    ui.actionSplitView->setEnabled(false);

    // hide menu items that are not usable
    //if(!uriExists("computer:///"))
    //  ui.actionComputer->setVisible(false);
    if(!settings.supportTrash()) {
        ui.actionTrash->setVisible(false);
    }

    // add a context menu for showing browse history to back and forward buttons
    QToolButton* forwardButton = static_cast<QToolButton*>(ui.toolBar->widgetForAction(ui.actionGoForward));
    forwardButton->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(forwardButton, &QToolButton::customContextMenuRequested, this, &MainWindow::onBackForwardContextMenu);
    QToolButton* backButton = static_cast<QToolButton*>(ui.toolBar->widgetForAction(ui.actionGoBack));
    backButton->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(backButton, &QToolButton::customContextMenuRequested, this, &MainWindow::onBackForwardContextMenu);

    connect(ui.actionCloseRight, &QAction::triggered, this, &MainWindow::closeRightTabs);
    connect(ui.actionCloseLeft, &QAction::triggered, this, &MainWindow::closeLeftTabs);
    connect(ui.actionCloseOther, &QAction::triggered, this, &MainWindow::closeOtherTabs);

    ui.actionFilter->setChecked(settings.showFilter());
    ui.actionShowThumbnails->setChecked(settings.showThumbnails());

    // menu
    ui.actionDelete->setText(settings.useTrash() ? tr("&Move to Trash") : tr("&Delete"));
    ui.actionDelete->setIcon(settings.useTrash() ? QIcon::fromTheme(QStringLiteral("user-trash")) : QIcon::fromTheme(QStringLiteral("edit-delete")));
    ui.actionNetwork->setIcon(QIcon::fromTheme(QStringLiteral("network"), QIcon::fromTheme(QStringLiteral("folder-network"))));
    ui.actionApplications->setIcon(QIcon::fromTheme(QStringLiteral("system-software-install"),
        QIcon::fromTheme(QStringLiteral("applications-accessories"))));
    useOwnTerminalIcon(ui.actionOpenTerminal);

    // side pane
    ui.sidePane->setVisible(settings.isSidePaneVisible());
    ui.actionSidePane->setChecked(settings.isSidePaneVisible());
    ui.sidePane->setIconSize(QSize(settings.sidePaneIconSize(), settings.sidePaneIconSize()));
    ui.sidePane->setMode(settings.sidePaneMode());
    {
        QSet<QString> hiddenPlaces = settings.getHiddenPlaces();
        if(!Launcher::appChooserAvailable()) {
            // menu://applications/ needs menu-cached (it would abort without it): hide the entry
            // (only in this window, the saved list is left alone) and disable Go > Applications.
            ui.actionApplications->setEnabled(false);
            ui.actionApplications->setToolTip(tr("Unavailable: the libmenu-cache helper \"menu-cached\" was not found"));
            hiddenPlaces << QString::fromUtf8(Fm::FilePath::fromUri("menu:///applications/").toString().get())
                         << QString::fromUtf8(Fm::FilePath::fromUri("menu://applications/").toString().get());
        }
        ui.sidePane->restoreHiddenPlaces(hiddenPlaces);
    }
    // D-02: the tree's context menu is a Fm::FileMenu too; its "Other Applications" must be guarded
    connect(ui.sidePane, &Fm::SidePane::prepareFileMenu, this, [this](Fm::FileMenu* menu) {
        Launcher::guardFileMenu(menu, this);
        explorerInterceptProperties(menu, this);
    });
    connect(ui.sidePane, &Fm::SidePane::chdirRequested, this, &MainWindow::onSidePaneChdirRequested);
    connect(ui.sidePane, &Fm::SidePane::openFolderInNewWindowRequested, this, &MainWindow::onSidePaneOpenFolderInNewWindowRequested);
    connect(ui.sidePane, &Fm::SidePane::openFolderInNewTabRequested, this, &MainWindow::onSidePaneOpenFolderInNewTabRequested);
    connect(ui.sidePane, &Fm::SidePane::openFolderInTerminalRequested, this, &MainWindow::onSidePaneOpenFolderInTerminalRequested);
    connect(ui.sidePane, &Fm::SidePane::createNewFolderRequested, this, &MainWindow::onSidePaneCreateNewFolderRequested);
    connect(ui.sidePane, &Fm::SidePane::modeChanged, this, &MainWindow::onSidePaneModeChanged);
    connect(ui.sidePane, &Fm::SidePane::hiddenPlaceSet, this, &MainWindow::onSettingHiddenPlace);

    // detect change of splitter position
    connect(ui.splitter, &QSplitter::splitterMoved, this, &MainWindow::onSplitterMoved);

    // add filesystem info to status bar
    // (free space is no longer a bar item: StatusBar::setFsInfo() keeps it as the item-count tooltip)
    // The buttons are pressed in Details and at exactly the size of "Large icons" (Windows; the wheel has sizes in between), and lead there
    statusDetails_ = new QAction(this);
    statusLarge_ = new QAction(this);
    statusDetails_->setCheckable(true);
    statusLarge_->setCheckable(true);
    connect(statusDetails_, &QAction::triggered, this, [this] { ui.actionDetailedList->trigger(); updateViewMenuForCurrentPage(); });
    connect(statusLarge_, &QAction::triggered, this, [this] { explorerApplyViewMode(currentPage(), "l"); updateViewMenuForCurrentPage(); });
    ui.statusbar->setModeActions(statusDetails_, statusLarge_);
    freeSpace_ = new ExplorerFreeSpace(this);   // answers on a worker thread; only the centred text option uses it
    connect(freeSpace_, &ExplorerFreeSpace::changed, this, [this](const ExplorerFreeSpace::Info& info) {
        ui.statusbar->setFreeSpace(info.valid ? qint64(info.freeBytes) : -1);
    });
    ui.statusbar->setCenteredInfo(settings.centeredStatusInfo());
    syncFreeSpaceActivity();
    liveWatch_ = new ExplorerLiveWatch(this);
    syncLiveWatchActivity();

    // setup the splitter
    ui.splitter->setStretchFactor(1, 1); // only the right pane can be stretched
    QList<int> sizes;
    sizes.append(settings.splitterPos());
    sizes.append(300);
    ui.splitter->setSizes(sizes);

    // load bookmark menu
    connect(bookmarks_.get(), &Fm::Bookmarks::changed, this, &MainWindow::onBookmarksChanged);
    loadBookmarksMenu();

    // use generic icons for view actions only if theme icons don't exist
    ui.actionIconView->setIcon(QIcon::fromTheme(QLatin1String("view-list-icons"), style()->standardIcon(QStyle::SP_FileDialogContentsView)));
    ui.actionThumbnailView->setIcon(QIcon::fromTheme(QLatin1String("view-preview"), style()->standardIcon(QStyle::SP_FileDialogInfoView)));
    ui.actionCompactView->setIcon(QIcon::fromTheme(QLatin1String("view-list-text"), style()->standardIcon(QStyle::SP_FileDialogListView)));
    ui.actionDetailedList->setIcon(QIcon::fromTheme(QLatin1String("view-list-details"), style()->standardIcon(QStyle::SP_FileDialogDetailedView)));

    // Fix the menu groups which is not done by Qt designer
    // To my surprise, this was supported in Qt designer 3 :-(
    QActionGroup* group = new QActionGroup(ui.menu_View);
    group->setExclusive(true);
    group->addAction(ui.actionIconView);
    group->addAction(ui.actionCompactView);
    group->addAction(ui.actionThumbnailView);
    group->addAction(ui.actionDetailedList);
    // These window shortcuts keep the original libfm mode and configured size;
    // the six measured menu rows must not take over their key sequences.
    addActions(group->actions());
    addAction(ui.actionShowHidden);

    group = new QActionGroup(ui.menuSorting);
    group->setExclusive(true);
    group->addAction(ui.actionByFileName);
    group->addAction(ui.actionByMTime);
    group->addAction(ui.actionByCrTime);
    group->addAction(ui.actionByDTime);
    group->addAction(ui.actionByFileSize);
    group->addAction(ui.actionByFileType);
    group->addAction(ui.actionByOwner);
    group->addAction(ui.actionByGroup);
    const auto markWithDot = [](QAction* a) {
        a->setIcon(explorerMenuDotIcon());
        a->setProperty("explorerMenuMark", true);   // an option MARK drawn through the icon slot, not a command icon (the icon-position tests skip it)
    };
    // w45: the checked column and the checked direction are marked with the Windows dot (a QSS menu draws a checkable action's icon where the check
    // mark would be; this icon paints only in its On state). The three non-exclusive rows below keep their check marks.
    for(QAction* a : group->actions()) markWithDot(a);

    group = new QActionGroup(ui.menuSorting);
    group->setExclusive(true);
    group->addAction(ui.actionAscending);
    group->addAction(ui.actionDescending);
    for(QAction* a : group->actions()) markWithDot(a);

    group = new QActionGroup(ui.menuPathBarStyle);
    group->setExclusive(true);
    group->addAction(ui.actionLocationBar);
    group->addAction(ui.actionPathButtons);

    // Add menubar actions to the main window this is necessary so that actions
    // shortcuts are still working when the menubar is hidden.
    addActions(ui.menubar->actions());

    // Show or hide the menu bar
    QMenu* menu = new QMenu(ui.toolBar);
    menu->addMenu(ui.menu_File);
    menu->addMenu(ui.menu_Edit);
    menu->addMenu(ui.menu_View);
    menu->addMenu(ui.menu_Go);
    menu->addMenu(ui.menu_Bookmarks);
    menu->addMenu(ui.menu_Tool);
    menu->addMenu(ui.menu_Help);
    ui.actionMenu->setMenu(menu);
    if(ui.actionMenu->icon().isNull()) {
        ui.actionMenu->setIcon(QIcon::fromTheme(QStringLiteral("applications-system")));
    }
    QToolButton* menuBtn = static_cast<QToolButton*>(ui.toolBar->widgetForAction(ui.actionMenu));
    menuBtn->setPopupMode(QToolButton::InstantPopup);

    menuSep_ = ui.toolBar->insertSeparator(ui.actionMenu);
    menuSep_->setVisible(!settings.showMenuBar() && !splitView_);
    ui.actionMenu->setVisible(!settings.showMenuBar());
    ui.menubar->setVisible(settings.showMenuBar());
    ui.actionMenu_bar->setChecked(settings.showMenuBar());
    connect(ui.actionMenu_bar, &QAction::triggered, this, &MainWindow::toggleMenuBar);

    // recent files
    int recentNumber = settings.getRecentFilesNumber();
    if(recentNumber == 0) {
        ui.menuRecentFiles->setEnabled(false);
    }
    else {
        QAction* recentAction = nullptr;
        for(int i = 0; i < recentNumber; ++i) {
            recentAction = new QAction(this);
            recentAction->setVisible(false);
            connect(recentAction, &QAction::triggered, this, &MainWindow::lanunchRecentFile);
            ui.menuRecentFiles->addAction(recentAction);
        }
        ui.menuRecentFiles->addSeparator();
        ui.menuRecentFiles->addAction(ui.actionClearRecent);
    }
    connect(ui.menuRecentFiles, &QMenu::aboutToShow, this, &MainWindow::updateRecenMenu);
    connect(ui.actionClearRecent, &QAction::triggered, this, &MainWindow::clearRecentMenu);

    // create shortcuts
    QShortcut* shortcut;
    shortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(shortcut, &QShortcut::activated, [this] {
        if(currentPage()) {
            currentPage()->clearFilter();
            currentPage()->setSearchText(QString());   // also ends (cancels) a recursive search
            currentPage()->setFilterStr(QString());
            currentPage()->applyFilter();
            updateExplorerSearch();
            currentPage()->folderView()->childView()->setFocus();
        }
    });

    shortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Escape), this);
    connect(shortcut, &QShortcut::activated, [this] {
        if(ui.sidePane->isVisible() && ui.sidePane->view()) {
            if(QTreeView* nav = explorerNavTree(ui.sidePane)) nav->setFocus();   // the visible tree (the libfm view is its hidden engine)
            else ui.sidePane->view()->setFocus();
        }
    });

    shortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_L), this);
    connect(shortcut, &QShortcut::activated, this, &MainWindow::focusPathEntry);

    shortcut = new QShortcut(Qt::ALT | Qt::Key_D, this);
    connect(shortcut, &QShortcut::activated, this, &MainWindow::focusPathEntry);

    shortcut = new QShortcut(Qt::CTRL | Qt::Key_Tab, this);
    connect(shortcut, &QShortcut::activated, this, &MainWindow::onShortcutNextTab);

    shortcut = new QShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab, this);
    connect(shortcut, &QShortcut::activated, this, &MainWindow::onShortcutPrevTab);

    // Add Ctrl+PgUp and Ctrl+PgDown as well, because they are common in Firefox
    // , Opera, Google Chromium/Google Chrome and most other tab-using
    // applications.
    shortcut = new QShortcut(Qt::CTRL | Qt::Key_PageDown, this);
    connect(shortcut, &QShortcut::activated, this, &MainWindow::onShortcutNextTab);

    shortcut = new QShortcut(Qt::CTRL | Qt::Key_PageUp, this);
    connect(shortcut, &QShortcut::activated, this, &MainWindow::onShortcutPrevTab);

    int i;
    for(i = 0; i < 10; ++i) {
        shortcut = new QShortcut(QKeySequence(Qt::ALT | (Qt::Key_0 + i)), this);
        connect(shortcut, &QShortcut::activated, this, &MainWindow::onShortcutJumpToTab);

        shortcut = new QShortcut(QKeySequence(Qt::CTRL | (Qt::Key_0 + i)), this);
        connect(shortcut, &QShortcut::activated, this, &MainWindow::onShortcutJumpToTab);
    }

    // Shift+Del must honour the same enabled state as the Delete action (deletable selection).
    shortcut = new QShortcut(QKeySequence(Qt::SHIFT | Qt::Key_Delete), this);
    connect(shortcut, &QShortcut::activated, this, [this] {
        if(ui.actionDelete->isEnabled()) {
            on_actionDelete_triggered();
        }
    });

    shortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T), this);
    connect(shortcut, &QShortcut::activated, this, &MainWindow::reopenClosedTab);

    // in addition to F3, for convenience
    shortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_F), this);
    connect(shortcut, &QShortcut::activated, ui.actionFindFiles, &QAction::trigger);

    // in addition to Alt+Return, for convenience
    shortcut = new QShortcut(Qt::ALT | Qt::Key_Enter, this);
    connect(shortcut, &QShortcut::activated, this, &MainWindow::on_actionFileProperties_triggered);

    addViewFrame(path);
    if(splitView_) {
        // put the menu button on the right (there's no path bar/entry on the toolbar)
        QWidget* w = new QWidget(this);
        w->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        menuSpacer_ = ui.toolBar->insertWidget(ui.actionMenu, w);

        ui.actionSplitView->setChecked(true);
        addViewFrame(path);
        qApp->removeEventFilter(this); // precaution
        qApp->installEventFilter(this);
    }
    else {
        ui.actionSplitView->setChecked(false);
        setAcceptDrops(true); // we want tab dnd in the simple mode
    }
    setupExplorerChrome();
    // Libraries changed in Preferences: the tabs of every window follow (names and pictures)
    connect(ExplorerLibraries::instance(), &ExplorerLibraries::changed, this, [this] {
        for(int i = 0; i < ui.viewSplitter->count(); ++i) {
            auto* frame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i));
            for(int tab = 0; frame && tab < frame->getStackedWidget()->count(); ++tab) {
                auto* page = static_cast<TabPage*>(frame->getStackedWidget()->widget(tab));
                page->refreshTitle();
                setTabIcon(page);
            }
        }
        syncLibraryNames();
    });
    ExplorerUndo::installShortcuts(this, [this] { TabPage* p = currentPage(); return p ? p->path() : Fm::FilePath(); });   // Ctrl+Z / Ctrl+Y
    setupNavPanePersistence();
    setupExplorerViewMenu();
    createPathBar(settings.pathBarButtons());
    syncLibraryNames();

    if(settings.pathBarButtons()) {
        ui.actionPathButtons->setChecked(true);
    }
    else {
        ui.actionLocationBar->setChecked(true);
    }

    // size from settings
    resize(ExplorerWindowShapeController::outerSize(this, QSize(settings.windowWidth(), settings.windowHeight())));   // the setting is the VISIBLE size
    if(settings.rememberWindowSize() && settings.windowMaximized()) {
        setWindowState(windowState() | Qt::WindowMaximized);
     }

    if(QApplication::layoutDirection() == Qt::RightToLeft) {
        setRTLIcons(true);
    }

    if(static_cast<Application*>(qApp)->underWayland()) {
        ui.actionOpenAsRoot->setEnabled(false);
    }
}

MainWindow::~MainWindow() {
    // The global Bookmarks outlives every window and ~QWidget deletes the menus before ~QObject cuts the connections:
    // a change emitted in between would run onBookmarksChanged on freed ui pointers.
    if(bookmarks_) {
        disconnect(bookmarks_.get(), nullptr, this, nullptr);
    }
    // The breadcrumb's address editor (Fm::PathEdit) reacts to losing focus by editing the
    // PathBar's layout; if that happens while this window is being torn down it crashes
    // (SIGSEGV in PathEdit::focusOutEvent -> PathBar::closeEditor). Close the editors and drop
    // the focus while every widget is still alive.
    const auto bars = findChildren<Fm::PathBar*>();
    for(Fm::PathBar* bar : bars) {
        QMetaObject::invokeMethod(bar, "closeEditor", Qt::DirectConnection);
    }
    if(QWidget* focused = focusWidget()) {
        focused->clearFocus();
    }
}

// Activate a view frame appropriately and give a special style to the inactive one(s).
// NOTE: This function is called only with the split mode.
static bool sNavWidthPersistence = true;   // Wave 26 test hook (MainWindow::setNavWidthPersistenceEnabled)

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if(event->type() == QEvent::MouseButtonRelease && navWidthSave_ && navWidthSave_->isActive() && watched == ui.splitter->handle(1)) {
        navWidthSave_->stop();
        if(sNavWidthPersistence) static_cast<Application*>(qApp)->settings().save();
    }
    // C04: the breadcrumb bar creates a PathEdit child while editing and resolves its text
    // itself (without expanding "~"); expand it right before Return is processed.
    if(watched == pathBar_ && pathBar_ && event->type() == QEvent::ChildAdded) {
        // the child is not a PathEdit yet while still being constructed: look it up later
        QTimer::singleShot(0, this, [this] {
            if(pathBar_) {
                const auto edits = pathBar_->findChildren<Fm::PathEdit*>();
                for(Fm::PathEdit* edit : edits) {
                    edit->installEventFilter(this);
                }
            }
        });
    }
    else if(event->type() == QEvent::KeyPress) {
        if(auto* edit = qobject_cast<Fm::PathEdit*>(watched)) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            if(edit != pathEntry_ && (key == Qt::Key_Return || key == Qt::Key_Enter)) {
                const QString expanded = Application::normalizeTypedPath(edit->text());
                if(expanded.isEmpty()) {
                    edit->clear(); // blank input: consume it instead of navigating to "<cwd>/   "
                    return true;
                }
                if(expanded != edit->text()) {
                    edit->setText(expanded);
                }
            }
        }
    }
    if(qobject_cast<QWidget*>(watched)) {
        if(event->type() == QEvent::FocusIn
           // the event has happened inside the splitter
           && ui.viewSplitter->isAncestorOf(qobject_cast<QWidget*>(watched))) {
            for(int i = 0; i < ui.viewSplitter->count(); ++i) {
                if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i))) {
                    if(viewFrame->isAncestorOf(qobject_cast<QWidget*>(watched))) {
                        // a widget inside this view frame has gained focus; ensure the view is active
                        if(activeViewFrame_ != viewFrame) {
                            activeViewFrame_ = viewFrame;
                            updateUIForCurrentPage(false); // WARNING: never set focus here!
                        }
                        if(viewFrame->palette().color(QPalette::Base)
                           != qApp->palette().color(QPalette::Base)) {
                            viewFrame->setPalette(qApp->palette()); // restore the main palette
                        }
                    }
                    else if (viewFrame->palette().color(QPalette::Base)
                             == qApp->palette().color(QPalette::Base)) {
                        // Change the text and base palettes of an inactive view frame a little.
                        // NOTE: Style-sheets aren't used because they can interfere with QStyle.
                        QPalette palette = viewFrame->palette();

                        // There are various ways of getting a distinct color near the base color
                        // but this one gives the best results with almost all palettes:
                        QColor txtCol = palette.color(QPalette::Text);
                        QColor baseCol = palette.color(QPalette::Base);
                        baseCol.setRgbF(0.9 * baseCol.redF()   + 0.1 * txtCol.redF(),
                                        0.9 * baseCol.greenF() + 0.1 * txtCol.greenF(),
                                        0.9 * baseCol.blueF()  + 0.1 * txtCol.blueF(),
                                        baseCol.alphaF());
                        palette.setColor(QPalette::Base, baseCol);

                        // view text
                        txtCol.setAlphaF(txtCol.alphaF() * 0.7);
                        palette.setColor(QPalette::Text, txtCol);

                        // window text (used in tabs)
                        txtCol = palette.color(QPalette::WindowText);
                        txtCol.setAlphaF(txtCol.alphaF() * 0.7);
                        palette.setColor(QPalette::WindowText, txtCol);

                        // button text (the disabled text color isn't changed because it may be
                        // used by some styles for drawing disabled path-bar arrow)
                        txtCol = palette.color(QPalette::ButtonText);
                        txtCol.setAlphaF(txtCol.alphaF() * 0.7);
                        palette.setColor(QPalette::Active, QPalette::ButtonText, txtCol);
                        palette.setColor(QPalette::Inactive, QPalette::ButtonText, txtCol);

                        viewFrame->setPalette(palette);
                    }
                }
            }
        }
        // Use the Tab key for switching between view frames
        else if (event->type() == QEvent::KeyPress) {
            if(QKeyEvent *ke = static_cast<QKeyEvent*>(event)) {
                if(ke->key() == Qt::Key_Tab && ke->modifiers() == Qt::NoModifier) {
                    if(!qobject_cast<QTextEdit*>(watched) // not during inline renaming
                       && ui.viewSplitter->isAncestorOf(qobject_cast<QWidget*>(watched))) {
                        // wrap the focus
                        for(int i = 0; i < ui.viewSplitter->count(); ++i) {
                            if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i))) {
                                if(activeViewFrame_ == viewFrame) {
                                    int n = i < ui.viewSplitter->count() - 1 ? i + 1 : 0;
                                    activeViewFrame_ = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(n));
                                    updateUIForCurrentPage(); // focuses the view and calls this function again
                                    return true;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::addViewFrame(const Fm::FilePath& path) {
    ui.actionGo->setVisible(false);
    Application* app = static_cast<Application*>(qApp);
    Settings& settings = app->settings();
    ViewFrame* viewFrame = new ViewFrame();
    viewFrame->getTabBar()->setDetachable(!splitView_); // no tab DND with the split view
    viewFrame->getTabBar()->setTabsClosable(settings.showTabClose());
    viewFrame->getTabBar()->setAutoHide(!settings.alwaysShowTabs());
    ui.viewSplitter->addWidget(viewFrame); // the splitter takes ownership of viewFrame
    if(ui.viewSplitter->count() == 1) {
        activeViewFrame_ = viewFrame;
    }
    else { // give equal widths to all view frames
        QTimer::singleShot(0, this, [this] {
            QList<int> sizes;
            for(int i = 0; i < ui.viewSplitter->count(); ++i) {
                sizes << ui.viewSplitter->width() / ui.viewSplitter->count();
            }
            ui.viewSplitter->setSizes(sizes);
        });
    }

    connect(viewFrame->getTabBar(), &QTabBar::currentChanged, this, &MainWindow::onTabBarCurrentChanged);
    connect(viewFrame->getTabBar(), &QTabBar::tabCloseRequested, this, &MainWindow::onTabBarCloseRequested);
    connect(viewFrame->getTabBar(), &QTabBar::tabMoved, this, &MainWindow::onTabBarTabMoved);
    connect(viewFrame->getTabBar(), &QTabBar::tabBarClicked, this, &MainWindow::onTabBarClicked);
    connect(viewFrame->getTabBar(), &QTabBar::customContextMenuRequested, this, &MainWindow::tabContextMenu);
    connect(viewFrame->getTabBar(), &QTabBar::tabBarDoubleClicked, this, [this](int index) {
        if(index == -1) {
            on_actionNewTab_triggered();
        }
    });
    connect(viewFrame->getStackedWidget(), &QStackedWidget::widgetRemoved, this, &MainWindow::onStackedWidgetWidgetRemoved);
    // the tab will be detached only after the DND is finished
    connect(viewFrame->getTabBar(), &TabBar::tabDetached, this, &MainWindow::detachTab, Qt::QueuedConnection);

    if(path) {
        addTab(path, viewFrame);
    }
}

void MainWindow::on_actionSplitView_triggered(bool checked) {
    if(splitView_ == checked) {
        return;
    }
    Application* app = static_cast<Application*>(qApp);
    Settings& settings = app->settings();
    splitView_ = checked;
    settings.setSplitView(splitView_);
    if(splitView_) { // split the view
        // remove the path bar/entry from the toolbar
        ui.actionGo->setVisible(false);
        menuSep_->setVisible(false);
        if(pathBar_ != nullptr) {
            delete pathBar_;
            pathBar_ = nullptr;
        }
        else if(pathEntry_ != nullptr) {
            delete pathEntry_;
            pathEntry_ = nullptr;
        }

        // add a spacer before the menu action if not existing
        if(menuSpacer_ == nullptr) {
            QWidget* w = new QWidget(this);
            w->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
            menuSpacer_ = ui.toolBar->insertWidget(ui.actionMenu, w);
        }
        menuSpacer_->setVisible(true);

        // disable tab DND
        activeViewFrame_->getTabBar()->setDetachable(false);
        setAcceptDrops(false);

        // add the current path to a new view frame
        Fm::FilePath path;
        TabPage* page = currentPage();
        if(page) {
            path = page->path();
        }
        addViewFrame(path);
        qApp->removeEventFilter(this); // precaution
        qApp->installEventFilter(this);
        createPathBar(settings.pathBarButtons());

        // reset the focus for the inactive view frame(s) to be styled by MainWindow::eventFilter()
        if(page) {
            page->folderView()->childView()->clearFocus();
            page->folderView()->childView()->setFocus();
        }
    }
    else { // remove splitting
        menuSep_->setVisible(!settings.showMenuBar());
        qApp->removeEventFilter(this);
        for(int i = 0; i < ui.viewSplitter->count(); ++i) {
            if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i))) {
                if(viewFrame != activeViewFrame_) {
                    viewFrame->deleteLater(); // this may be called by onStackedWidgetWidgetRemoved()
                }
            }
        }

        // enable tab DND
        activeViewFrame_->getTabBar()->setDetachable(true);
        setAcceptDrops(true);

        activeViewFrame_->removeTopBar();
        if(menuSpacer_ != nullptr) {
            menuSpacer_->setVisible(false);
        }
        createPathBar(settings.pathBarButtons());
    }
}

ViewFrame* MainWindow::viewFrameForTabPage(TabPage* page) {
    if(page) {
        if(QStackedWidget* sw = qobject_cast<QStackedWidget*>(page->parentWidget())) {
            if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(sw->parentWidget())) {
                return viewFrame;
            }
        }
    }
    return nullptr;
}

void MainWindow::chdir(Fm::FilePath path, ViewFrame* viewFrame) {
    // wait until queued events are processed
    QTimer::singleShot(0, viewFrame, [this, path, viewFrame] {
        if(TabPage* page = currentPage(viewFrame)) {
            page->chdir(path, true);
            setTabIcon(page);
            if(viewFrame == activeViewFrame_) {
                updateUIForCurrentPage();
            }
            else {
                if(Fm::PathBar* pathBar = qobject_cast<Fm::PathBar*>(viewFrame->getTopBar())) {
                    pathBar->setPath(page->path());
                }
                else if(Fm::PathEdit* pathEntry = qobject_cast<Fm::PathEdit*>(viewFrame->getTopBar())) {
                    pathEntry->setText(page->pathName());
                }
            }
        }
    });
}

void MainWindow::createPathBar(bool usePathButtons) {
    // NOTE: Path bars/entries may be created after tab pages; so, their paths/texts should be set.
    if(splitView_) {
        for(int i = 0; i < ui.viewSplitter->count(); ++i) {
            if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i))) {
                viewFrame->createTopBar(usePathButtons);
                TabPage* curPage = currentPage(viewFrame);
                if(Fm::PathBar* pathBar = qobject_cast<Fm::PathBar*>(viewFrame->getTopBar())) {
                    connect(pathBar, &Fm::PathBar::chdir, this, &MainWindow::onPathBarChdir);
                    connect(pathBar, &Fm::PathBar::middleClickChdir, this, &MainWindow::onPathBarMiddleClickChdir);
                    connect(pathBar, &Fm::PathBar::editingFinished, this, &MainWindow::onResetFocus);
                    if(curPage) {
                        pathBar->setPath(curPage->path());
                    }
                }
                else if(Fm::PathEdit* pathEntry = qobject_cast<Fm::PathEdit*>(viewFrame->getTopBar())) {
                    connect(pathEntry, &Fm::PathEdit::returnPressed, this, &MainWindow::onPathEntryReturnPressed);
                    if(curPage) {
                        pathEntry->setText(curPage->pathName());
                    }
                }
            }
        }
    }
    else {
        QWidget* bar = nullptr;
        TabPage* curPage = currentPage();
        if(usePathButtons) {
            if(pathEntry_ != nullptr) {
                delete pathEntry_;
                pathEntry_ = nullptr;
            }
            if(pathBar_ == nullptr) {
                bar = pathBar_ = new Fm::PathBar(this);
                pathBar_->installEventFilter(this);
                connect(pathBar_, &Fm::PathBar::chdir, this, &MainWindow::onPathBarChdir);
                connect(pathBar_, &Fm::PathBar::middleClickChdir, this, &MainWindow::onPathBarMiddleClickChdir);
                connect(pathBar_, &Fm::PathBar::editingFinished, this, &MainWindow::onResetFocus);
                if(curPage) {
                    pathBar_->setPath(currentPage()->path());
                }
            }
        }
        else {
            if(pathBar_ != nullptr) {
                delete pathBar_;
                pathBar_ = nullptr;
            }
            if(pathEntry_ == nullptr) {
                bar = pathEntry_ = new Fm::PathEdit(this);
                connect(pathEntry_, &Fm::PathEdit::returnPressed, this, &MainWindow::onPathEntryReturnPressed);
                if(curPage) {
                    pathEntry_->setText(curPage->pathName());
                }
            }
        }
        if(bar != nullptr) {
            bar->setObjectName(QStringLiteral("explorerAddress"));
            bar->setAttribute(Qt::WA_StyledBackground);
            bar->setAccessibleName(tr("Barra de endereços"));
            explorerPolishAddress(bar);   // top front: computer glyph as first segment
            bar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
            bar->setMinimumWidth(160);
            bar->setFixedHeight(32);
            ui.toolBar->insertWidget(ui.actionGo, bar);
            ui.actionGo->setVisible(!usePathButtons);
        }
    }
}

int MainWindow::addTabWithPage(TabPage* page, ViewFrame* viewFrame, Fm::FilePath path) {
    if(page == nullptr || viewFrame == nullptr) {
        return -1;
    }
    page->setFileLauncher(&fileLauncher_);
    int index = viewFrame->getStackedWidget()->addWidget(page);
    connect(page, &TabPage::titleChanged, this, &MainWindow::onTabPageTitleChanged);
    connect(page, &TabPage::statusChanged, this, &MainWindow::onTabPageStatusChanged);
    connect(page, &TabPage::sortFilterChanged, this, &MainWindow::onTabPageSortFilterChanged);
    connect(page, &TabPage::backwardRequested, this, &MainWindow::on_actionGoBack_triggered);
    connect(page, &TabPage::forwardRequested, this, &MainWindow::on_actionGoForward_triggered);
    connect(page, &TabPage::backspacePressed, this, &MainWindow::on_actionGoUp_triggered);
    connect(page, &TabPage::folderUnmounted, this, &MainWindow::onFolderUnmounted);
    connect(page, &TabPage::folderRemovalFallbackFinished, this, [this, page] {
        viewModeChanged(page); // Only the active page updates the shared view actions.
        // The tab moved to an ancestor by itself (the folder it showed was removed): the address bar, the title and the icon follow it.
        if(page == currentPage()) {
            updateUIForCurrentPage(false);
        }
        setTabIcon(page);
    });
    // This PC (explorercomputerpage.*): the page asks the window to navigate / refreshes the shared view menu
    connect(page, &TabPage::computerOpenRequested, this, [this, page](const Fm::FilePath& target, int how) {
        if(how == 1) {
            addTab(target);
        }
        else if(how == 2) {
            (new MainWindow(target))->show();
        }
        else if(page == currentPage()) {
            chdir(target);
        }
    });
    connect(page, &TabPage::titleChanged, this, &MainWindow::syncExplorerFilter);   // Home <-> a folder: the Filter button comes and goes
    connect(page, &TabPage::computerViewChanged, this, [this, page] { viewModeChanged(page); });
    connect(page, &TabPage::computerViewMenuRequested, this, [this](QMenu* menu) { fillContextViewMenu(menu); });
    connect(page, &TabPage::computerAddNetworkRequested, this, [this] { on_actionConnectToServer_triggered(); });
    connect(page, &TabPage::previousFolderRestored, this, [this, page] {
        // C05: a failed navigation was rolled back; resync the address bar and icon
        if(page == currentPage()) {
            updateUIForCurrentPage(false);
        }
        setTabIcon(page);
    });

    if(path) {
        page->chdir(path, true);
    }

    QString tabText = page->title();
    // remove newline (not all styles can handle it) and distinguish ampersand from mnemonic
    tabText.replace(QLatin1Char('\n'), QLatin1Char(' '))
           .replace(QLatin1Char('&'), QLatin1String("&&"));
    viewFrame->getTabBar()->insertTab(index, tabText);

    Settings& settings = static_cast<Application*>(qApp)->settings();
    if(settings.switchToNewTab()) {
        viewFrame->getTabBar()->setCurrentIndex(index); // also focuses the view
        if (isMinimized()) {
            setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
            show();
        }
    }
    else if(TabPage* tabPage = currentPage()) {
        tabPage->folderView()->childView()->setFocus();
    }

    // also set tab icon (if the folder is customized)
    setTabIcon(page);

    return index;
}

// add a new tab
void MainWindow::addTab(Fm::FilePath path, ViewFrame* viewFrame) {
    TabPage* newPage = new TabPage(this);
    addTabWithPage(newPage, viewFrame, path);
}

void MainWindow::addTab(Fm::FilePath path) {
    if(splitView_ && static_cast<Application*>(qApp)->openingLastTabs()) {
        int N = static_cast<Application*>(qApp)->settings().splitViewTabsNum();
        if(N > 0) {
            // Divide tabs between the first and second view frames appropriately.
            // NOTE: It is assumed that reoprning of last tabs is started when the split view has
            // two frames, each with a single tab created in the c-tor -- as is the case with our
            // calling codes -- otherwise, the splitting index might not be respected.
            if(splitTabsNum_ == -1) {
                splitTabsNum_ = N - 1;
            }
            ViewFrame* firstFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(0));
            ViewFrame* secondFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(1));
            if(!firstFrame || !secondFrame) { // unlikely but logical
                static_cast<Application*>(qApp)->settings().setSplitViewTabsNum(0);
                splitTabsNum_ = -1;
                addTab(path, activeViewFrame_);
            }
            else if(splitTabsNum_ > 0) {
                --splitTabsNum_;
                addTab(path, firstFrame);
            }
            else {
                addTab(path, secondFrame);
                // On reaching the single tab of the second frame, remove it after adding a tab.
                if(splitTabsNum_ == 0 && secondFrame->getStackedWidget()->count() == 2) {
                    closeTab(0, secondFrame, false); // discarding the placeholder is not a user close
                }
                splitTabsNum_ = -2; // will not change again for the current window
            }
            return;
        }
    }
    // add the tab to the active view frame
    addTab(path, activeViewFrame_);
}

void MainWindow::toggleMenuBar(bool /*checked*/) {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    bool showMenuBar = !settings.showMenuBar();

    if(!showMenuBar) {
        if(QMessageBox::Cancel == QMessageBox::warning(this,
                tr("Hide menu bar"),
                tr("This will hide the menu bar completely, use Ctrl+M to show it again."),
                QMessageBox::Ok | QMessageBox::Cancel)) {
            ui.actionMenu_bar->setChecked(true);
            return;
        }
    }

    ui.menubar->setVisible(showMenuBar);
    ui.actionMenu_bar->setChecked(showMenuBar);
    menuSep_->setVisible(!showMenuBar);
    ui.actionMenu->setVisible(!showMenuBar);
    settings.setShowMenuBar(showMenuBar);
}

void MainWindow::updateRecenMenu() {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    int recentNumber = settings.getRecentFilesNumber();
    auto actions = ui.menuRecentFiles->actions();
    if(actions.size() < recentNumber + 2) { // there is a separator and a clear action
        return; // not really needed because we guarantee that it doesn't happen
    }
    auto recentFiles = settings.getRecentFiles();
    int recentSize = recentFiles.size();
    QFontMetrics metrics(ui.menuRecentFiles->font());
    int w = 150 * metrics.horizontalAdvance(QLatin1Char(' ')); // for eliding long texts
    for(int i = 0; i < recentNumber; ++i) {
        if(i < recentSize) {
            actions.at(i)->setText(metrics.elidedText(recentFiles.value(i).replace(QLatin1Char('&'), QLatin1String("&&")).replace(QLatin1Char('\t'), QLatin1Char(' ')), Qt::ElideMiddle, w));
            QIcon icon;
            auto mimeType = Fm::MimeType::guessFromFileName(recentFiles.at(i).toLocal8Bit().constData());
            if(!mimeType->isUnknownType()) {
                if(auto icn = mimeType->icon()) {
                    icon = ExplorerFileIcon::fromInfo(icn);
                }
            }
            actions.at(i)->setIcon(icon);
            actions.at(i)->setData(recentFiles.at(i));
            actions.at(i)->setVisible(true);
        }
        else {
            actions.at(i)->setText(QString());
            actions.at(i)->setIcon(QIcon());
            actions.at(i)->setData(QVariant());
            actions.at(i)->setVisible(false);
        }
    }
    ui.actionClearRecent->setEnabled(recentSize != 0);
}

void MainWindow::clearRecentMenu() {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    settings.clearRecentFiles();
    updateRecenMenu();
}

void MainWindow::lanunchRecentFile() {
    if(QAction *action = qobject_cast<QAction*>(QObject::sender())) {
        Settings& settings = static_cast<Application*>(qApp)->settings();
        auto pathStr = action->data().toString();
        settings.addRecentFile(pathStr);
        auto pathArray = pathStr.toLocal8Bit();
        auto path = Fm::FilePath::fromLocalPath(pathArray.constData());
        Fm::FilePathList pathList;
        pathList.push_back(std::move(path));
        fileLauncher_.launchPaths(nullptr, pathList);
    }
}

void MainWindow::onPathEntryReturnPressed() {
    Fm::PathEdit* pathEntry = pathEntry_;
    if(pathEntry == nullptr) {
        pathEntry = static_cast<Fm::PathEdit*>(sender());
    }
    if(pathEntry != nullptr) {
        // C04: expand "~"/"$VAR"; C05 (minor): whitespace-only input is not a path
        const QString text = Application::normalizeTypedPath(pathEntry->text());
        if(text.isEmpty()) {
            return;
        }
        QByteArray utext = text.toLocal8Bit();
        const Fm::FilePath typed = Fm::FilePath::fromPathStr(utext.constData());
        if(TabPage* page = currentPage()) {
            page->noteTypedPath(pathEntry->text(), typed); // L4: the error box echoes what was typed, like Windows
        }
        chdir(typed);
    }
}

void MainWindow::onPathBarChdir(const Fm::FilePath& dirPath) {
    TabPage* page = nullptr;
    ViewFrame* viewFrame = nullptr;
    if(pathBar_ != nullptr) {
        page = currentPage();
        viewFrame = activeViewFrame_;
    }
    else {
        Fm::PathBar* pathBar = static_cast<Fm::PathBar*>(sender());
        viewFrame = qobject_cast<ViewFrame*>(pathBar->parentWidget());
        if(viewFrame != nullptr) {
            page = currentPage(viewFrame);
        }
    }
    if(page && dirPath != page->path()) {
        // L4: a path typed in the breadcrumb's inline editor: the error box echoes the typed text, like Windows
        Fm::PathBar* bar = pathBar_ != nullptr ? pathBar_ : static_cast<Fm::PathBar*>(sender());
        if(Fm::PathEdit* edit = bar != nullptr ? bar->findChild<Fm::PathEdit*>() : nullptr; edit != nullptr && edit->isVisible()) {
            const QByteArray typed = edit->text().toLocal8Bit();
            if(Fm::FilePath::fromPathStr(typed.constData()) == dirPath) {
                page->noteTypedPath(edit->text(), dirPath);
            }
        }
        chdir(dirPath, viewFrame);
    }
}

void MainWindow::onPathBarMiddleClickChdir(const Fm::FilePath& dirPath) {
    ViewFrame* viewFrame = nullptr;
    if(pathBar_ != nullptr) {
        viewFrame = activeViewFrame_;
    }
    else {
        Fm::PathBar* pathBar = static_cast<Fm::PathBar*>(sender());
        viewFrame = qobject_cast<ViewFrame*>(pathBar->parentWidget());
    }
    if(viewFrame) {
        addTab(dirPath, viewFrame);
    }
}

void MainWindow::on_actionGoUp_triggered() {
    QTimer::singleShot(0, this, [this] {
        if(TabPage* page = currentPage()) {
            page->up();
            setTabIcon(page);
            updateUIForCurrentPage();
        }
    });
}

void MainWindow::on_actionGoBack_triggered() {
    QTimer::singleShot(0, this, [this] {
        if(TabPage* page = currentPage()) {
            page->backward();
            setTabIcon(page);
            updateUIForCurrentPage();
        }
    });
}

void MainWindow::on_actionGoForward_triggered() {
    QTimer::singleShot(0, this, [this] {
        if(TabPage* page = currentPage()) {
            page->forward();
            setTabIcon(page);
            updateUIForCurrentPage();
        }
    });

}

void MainWindow::on_actionHome_triggered() {
    chdir(Fm::FilePath::fromUri("home:///"));   // Alt+Home: the Home page (the personal folder is under This PC)
}

void MainWindow::on_actionReload_triggered() {
    currentPage()->reload();
    if(pathEntry_ != nullptr) {
        pathEntry_->setText(currentPage()->pathName());
    }
}

void MainWindow::on_actionConnectToServer_triggered() {
    Application* app = static_cast<Application*>(qApp);
    app->connectToServer();
}

void MainWindow::on_actionGo_triggered() {
    onPathEntryReturnPressed();
}

void MainWindow::on_actionNewTab_triggered() {
    // the "+" button and Ctrl+T open Home (measured on Windows 11: RESUMO §0 / frame 50) unless the user chose "Esta pasta" (Settings::newTabOpensHome)
    TabPage* page = currentPage();
    if(!static_cast<Application*>(qApp)->settings().newTabOpensHome() && page && page->path()) {
        addTab(page->path());
        return;
    }
    addTab(Fm::FilePath::fromUri("home:///"));
}

void MainWindow::on_actionNewWin_triggered() {
    auto path = currentPage()->path();
    (new MainWindow(path))->show();
}

void MainWindow::on_actionNewFolder_triggered() {
    if(TabPage* tabPage = currentPage()) {
        auto dirPath = tabPage->folderView()->path();
        if(dirPath) {
            ExplorerRename::createAndEdit(tabPage->folderView(), ExplorerRename::CreateKind::Folder, dirPath);   // L3: at once + inline name
        }
    }
}

void MainWindow::on_actionNewBlankFile_triggered() {
    if(TabPage* tabPage = currentPage()) {
        auto dirPath = tabPage->folderView()->path();
        if(dirPath) {
            ExplorerRename::createAndEdit(tabPage->folderView(), ExplorerRename::CreateKind::TextFile, dirPath);
        }
    }
}

void MainWindow::on_actionCloseTab_triggered() {
    closeTab(activeViewFrame_->getTabBar()->currentIndex());
}

void MainWindow::on_actionCloseWindow_triggered() {
    // FIXME: should we save state here?
    close();
    // the window will be deleted automatically on close
}

void MainWindow::on_actionFileProperties_triggered() {
    TabPage* page = currentPage();
    if(page) {
        auto files = page->selectedFiles();
        if(!files.empty()) {
            showExplorerProperties(files, this);
        }
        else {
            on_actionFolderProperties_triggered();   // nothing selected: the folder's own properties (the key the background menu shows)
        }
    }
}

void MainWindow::on_actionFolderProperties_triggered() {
    TabPage* page = currentPage();
    if(page) {
        auto folder = page->folder();
        if(folder) {
            auto info = folder->info();
            if(info) {
                showExplorerProperties(info, this);
            }
        }
    }
}

void MainWindow::on_actionShowHidden_triggered(bool checked) {
    currentPage()->setShowHidden(checked);
    // visibility of hidden folders in directory tree is toggled by onTabPageSortFilterChanged()
}

void MainWindow::on_actionShowThumbnails_triggered(bool checked) {
    QWidgetList windows = qApp->topLevelWidgets();
    QWidgetList::iterator it;
    for(it = windows.begin(); it != windows.end(); ++it) {
        QWidget* window = *it;
        if(window->inherits("PCManFM::MainWindow")) {
            MainWindow* mainWindow = static_cast<MainWindow*>(window);
            mainWindow->ui.actionShowThumbnails->setChecked(checked); // doesn't call this function
            for(int i = 0; i < mainWindow->ui.viewSplitter->count(); ++i) {
                if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(mainWindow->ui.viewSplitter->widget(i))) {
                    int n = viewFrame->getStackedWidget()->count();
                    for(int j = 0; j < n; ++j) {
                        if(TabPage* page = static_cast<TabPage*>(viewFrame->getStackedWidget()->widget(j))) {
                            page->setShowThumbnails(checked);
                        }
                    }
                }
            }
        }
    }
    // this setting is shared by Desktop too
    static_cast<Application*>(qApp)->updateDesktopsFromSettings(false);
}

void MainWindow::on_actionByFileName_triggered(bool /*checked*/) {
    currentPage()->sort(Fm::FolderModel::ColumnFileName, currentPage()->sortOrder());
}

void MainWindow::on_actionByMTime_triggered(bool /*checked*/) {
    currentPage()->sort(Fm::FolderModel::ColumnFileMTime, currentPage()->sortOrder());
}

void MainWindow::on_actionByCrTime_triggered(bool /*checked*/) {
    currentPage()->sort(Fm::FolderModel::ColumnFileCrTime, currentPage()->sortOrder());
}

void MainWindow::on_actionByDTime_triggered(bool /*checked*/) {
    currentPage()->sort(Fm::FolderModel::ColumnFileDTime, currentPage()->sortOrder());
}

void MainWindow::on_actionByOwner_triggered(bool /*checked*/) {
    currentPage()->sort(Fm::FolderModel::ColumnFileOwner, currentPage()->sortOrder());
}

void MainWindow::on_actionByGroup_triggered(bool /*checked*/) {
    currentPage()->sort(Fm::FolderModel::ColumnFileGroup, currentPage()->sortOrder());
}

void MainWindow::on_actionByFileSize_triggered(bool /*checked*/) {
    currentPage()->sort(Fm::FolderModel::ColumnFileSize, currentPage()->sortOrder());
}

void MainWindow::on_actionByFileType_triggered(bool /*checked*/) {
    currentPage()->sort(Fm::FolderModel::ColumnFileType, currentPage()->sortOrder());
}

void MainWindow::on_actionAscending_triggered(bool /*checked*/) {
    currentPage()->sort(currentPage()->sortColumn(), Qt::AscendingOrder);
}

void MainWindow::on_actionDescending_triggered(bool /*checked*/) {
    currentPage()->sort(currentPage()->sortColumn(), Qt::DescendingOrder);
}

void MainWindow::on_actionCaseSensitive_triggered(bool checked) {
    currentPage()->setSortCaseSensitive(checked);
}

void MainWindow::on_actionFolderFirst_triggered(bool checked) {
    currentPage()->setSortFolderFirst(checked);
}

void MainWindow::on_actionHiddenLast_triggered(bool checked) {
    currentPage()->setSortHiddenLast(checked);
}

void MainWindow::on_actionPreserveView_triggered(bool checked) {
    TabPage* page = currentPage();
    page->setCustomizedView(checked);
    if(checked) {
        ui.actionPreserveViewRecursive->setChecked(false);
    }
    ui.actionGoToCustomizedViewSource->setVisible(page->hasInheritedCustomizedView());
    setTabIcon(page);
}

void MainWindow::on_actionPreserveViewRecursive_triggered(bool checked) {
    TabPage* page = currentPage();
    page->setCustomizedView(checked, true);
    if(checked) {
        ui.actionPreserveView->setChecked(false);
    }
    ui.actionGoToCustomizedViewSource->setVisible(page->hasInheritedCustomizedView());
    setTabIcon(page);
}

void MainWindow::on_actionGoToCustomizedViewSource_triggered() {
    currentPage()->goToCustomizedViewSource();
    updateUIForCurrentPage();
}

void MainWindow::on_actionFilter_triggered(bool checked) {
    static_cast<Application*>(qApp)->settings().setShowFilter(checked);
    // show/hide filter-bars and disable/enable their transience for all tabs
    // (of all view frames) in all windows because this is a global setting
    QWidgetList windows = qApp->topLevelWidgets();
    QWidgetList::iterator it;
    for(it = windows.begin(); it != windows.end(); ++it) {
        QWidget* window = *it;
        if(window->inherits("PCManFM::MainWindow")) {
            MainWindow* mainWindow = static_cast<MainWindow*>(window);
            mainWindow->ui.actionFilter->setChecked(checked); // doesn't call this function
            for(int i = 0; i < mainWindow->ui.viewSplitter->count(); ++i) {
                if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(mainWindow->ui.viewSplitter->widget(i))) {
                    int n = viewFrame->getStackedWidget()->count();
                    for(int j = 0; j < n; ++j) {
                        if(TabPage* page = static_cast<TabPage*>(viewFrame->getStackedWidget()->widget(j))) {
                            page->transientFilterBar(!checked);
                        }
                    }
                }
            }
        }
    }
}

void MainWindow::on_actionUnfilter_triggered() {
    // clear filters for all tabs (of all view frames)
    for(int i = 0; i < ui.viewSplitter->count(); ++i) {
        if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i))) {
            int n = viewFrame->getStackedWidget()->count();
            for(int j = 0; j < n; ++j) {
                if(TabPage* page = static_cast<TabPage*>(viewFrame->getStackedWidget()->widget(j))) {
                    page->clearFilter();
                }
            }
        }
    }
}

void MainWindow::on_actionShowFilter_triggered() {
    if(TabPage* page = currentPage()) {
        page->showFilterBar();
    }
}

void MainWindow::on_actionLocationBar_triggered(bool checked) {
    if(checked) {
        // show current path in a location bar entry
        createPathBar(false);
        static_cast<Application*>(qApp)->settings().setPathBarButtons(false);
    }
}

void MainWindow::on_actionPathButtons_triggered(bool checked) {
    if(checked) {
        // show current path as buttons
        createPathBar(true);
        static_cast<Application*>(qApp)->settings().setPathBarButtons(true);
    }
}

void MainWindow::on_actionComputer_triggered() {
    chdir(Fm::FilePath::fromUri("computer:///"));
}

void MainWindow::on_actionApplications_triggered() {
    chdir(Fm::FilePath::fromUri("menu://applications/"));
}

void MainWindow::on_actionTrash_triggered() {
    chdir(Fm::FilePath::fromUri("trash:///"));
}

void MainWindow::on_actionNetwork_triggered() {
    chdir(Fm::FilePath::fromUri("network:///"));
}

void MainWindow::on_actionDesktop_triggered() {
    const QByteArray desktop = QFile::encodeName(ExplorerLibraries::path(ExplorerLibraries::Desktop));
    chdir(Fm::FilePath::fromLocalPath(desktop.constData()));
}

void MainWindow::on_actionAddToBookmarks_triggered() {
    TabPage* page = currentPage();
    if(page) {
        auto cwd = page->path();
        // the folder of a moved library is in Quick access already (its row)
        if(cwd && cwd.isNative() && ExplorerLibraries::isMovedHere(QString::fromUtf8(cwd.localPath().get()))) return;
        if(cwd) {
            QString bookmarkName;
            auto parent = cwd.parent();
            if(!parent.isValid() || parent == cwd) { // a root path
                bookmarkName = QString::fromUtf8(cwd.displayName().get());
                auto parts = bookmarkName.split(QLatin1Char('/'), Qt::SkipEmptyParts);
                if(!parts.isEmpty()) {
                    bookmarkName = parts.last();
                }
            }
            else {
                bookmarkName = QString::fromUtf8(cwd.baseName().get());
            }
            ExplorerQuickAccess::pin(cwd, bookmarkName);
        }
    }
}

void MainWindow::on_actionEditBookmarks_triggered() {
    Application* app = static_cast<Application*>(qApp);
    app->editBookmarks();
}

void MainWindow::on_actionAbout_triggered() {
    ExplorerAboutDialog dialog(this);
    dialog.exec();
}

void MainWindow::on_actionHiddenShortcuts_triggered() {
    class HiddenShortcutsDialog : public QDialog {
    public:
        explicit HiddenShortcutsDialog(QWidget* parent = nullptr, Qt::WindowFlags f = Qt::WindowFlags()) : QDialog(parent, f) {
            ui.setupUi(this);
            ui.treeWidget->setRootIsDecorated(false);
            // the keys take what they need (a fixed width)...
            ui.treeWidget->header()->setSectionResizeMode(0, QHeaderView::Interactive);
            ui.treeWidget->resizeColumnToContents(0);
            ui.treeWidget->setColumnWidth(0, ui.treeWidget->columnWidth(0) + 8);
            ui.treeWidget->header()->setSectionResizeMode(1, QHeaderView::Stretch);   // ...the description gets the rest
            ui.treeWidget->header()->setSectionsClickable(true);
            ui.treeWidget->sortByColumn(0, Qt::AscendingOrder);
            ui.treeWidget->setSortingEnabled(true);
            // The descriptions are translated and can be long (Russian, German): make the window wide enough for the longest one
            // (bounded by the screen; a tree cannot wrap rows) instead of cutting it with an ellipsis.
            const QFontMetricsF fm(ui.treeWidget->font(), ui.treeWidget);   // measured on the device it is painted on (DPR)
            int longest = 0;
            for(int i = 0; i < ui.treeWidget->topLevelItemCount(); ++i) {
                longest = qMax(longest, int(std::ceil(fm.horizontalAdvance(ui.treeWidget->topLevelItem(i)->text(1)))));
            }
            const int margins = 2 * (ui.treeWidget->style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, ui.treeWidget) + 1);
            const int chrome = width() - ui.treeWidget->width() + 2 * ui.treeWidget->frameWidth() + ui.treeWidget->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, ui.treeWidget);
            int wanted = ui.treeWidget->columnWidth(0) + longest + margins + chrome + 4;
            if(const QScreen* screen = parent ? parent->screen() : QGuiApplication::primaryScreen()) wanted = qMin(wanted, screen->availableGeometry().width());
            resize(qMax(width(), wanted), height());
        }
    private:
        Ui::HiddenShortcutsDialog ui;
    };
    HiddenShortcutsDialog dialog(this);
    dialog.exec();
}

void MainWindow::setupExplorerViewMenu() {
    auto* menu = ui.menu_View_2;
    // Chrome attaches the legacy actions here; keep them only in Mostrar.
    menu->removeAction(ui.actionShowHidden);
    menu->removeAction(ui.actionShowThumbnails);
    explorerViewModes_ = new QActionGroup(menu);
    explorerViewModes_->setExclusive(true);

    // Each row keeps its legacy icon (Fluent set, or no clean art) and, when the clean set is in effect and draws it, the art of its mode.
    // The window frame (`maximize`) used to stand in for xl/l/m; tiles/content have no Fluent icon and stay disabled either way.
    const auto frame = ExplorerIcons::icon(QStringLiteral("maximize"));
    const auto list = ExplorerIcons::icon(QStringLiteral("view"));
    const struct {
        const char* id;
        QString label;
        QIcon icon;
        const char* cleanName;
    } rows[] = {
        {"xl", tr("Ícones extra grandes"), frame, "view-extra-large-icons"},
        {"l", tr("Ícones grandes"), frame, "menu-view-large-icons"},
        {"m", tr("Ícones médios"), frame, "view-medium-icons"},
        {"s", tr("Ícones pequenos"), ui.actionIconView->icon(), "view-small-icons"},
        {"list", tr("Lista"), list, "view-list"},
        {"details", tr("Detalhes"), list, "menu-view-details"},
        {"tiles", tr("Blocos"), {}, "view-tiles"},
        {"content", tr("Conteúdo"), {}, "view-content"},
    };
    auto* show = ui.menuViewShow->menuAction();
    QList<QPair<QAction*, QPair<QIcon, QString>>> iconRows;   // action, legacy icon, clean name
    for(const auto& row : rows) {
        const auto* spec = explorerViewModeSpec(row.id);
        auto* action = new QAction(row.icon, row.label, menu);
        menu->insertAction(show, action);
        iconRows.append({action, {row.icon, QString::fromLatin1(row.cleanName)}});
        if(spec && spec->available) {
            action->setCheckable(true);
            action->setData(QByteArray(spec->id));
            explorerViewModes_->addAction(action);
            connect(action, &QAction::triggered, this, [this, spec] {
                explorerApplyViewMode(currentPage(), spec->id);
            });
        }
        else {
            action->setEnabled(false);
            if(spec) {
                // Blocos / Content exist only on the This PC page (explorercomputerpage.*): enabled by updateViewMenuForCurrentPage
                // there; no libfm layout on folders. Not part of explorerViewModes_ (the folder menus keep their six rows).
                action->setData(QByteArray(spec->id));
                connect(action, &QAction::triggered, this, [this, spec] { explorerApplyViewMode(currentPage(), spec->id); });
            }
        }
    }
    // The icons follow the set that is in effect NOW: applied here and every time the menu opens, because a live Clean <-> Fluent
    // switch does not rebuild QActions. Show hidden (the real Ctrl+H action of "Mostrar") gets its clean icon the same way; nothing
    // without an operation in the app (checkboxes, extensions, compact view, panes) is wired. The classic context menu's own
    // "Visualizar" entries (fillContextViewMenu) stay icon-free, like the reference.
    QAction* hiddenAction = ui.actionShowHidden;
    const auto applyIcons = [iconRows, hiddenAction] {
        const auto clean = [](const QString& name) {
            return ExplorerIcons::hasRedrawnArt(name);
        };
        for(const auto& row : iconRows) {
            const QIcon art = clean(row.second.second) ? ExplorerIcons::icon(row.second.second) : QIcon();
            row.first->setIcon(art.isNull() ? row.second.first : art);
        }
        const QString hidden = QStringLiteral("show-hidden-items");
        hiddenAction->setIcon(clean(hidden) ? ExplorerIcons::icon(hidden) : QIcon());
    };
    applyIcons();
    menu->insertSeparator(show);
    connect(menu, &QMenu::aboutToShow, this, [this, menu, applyIcons] {
        // Add a visible current-row cue even when Qt uses the indicator
        // column for the action icon. The ordinary hover keeps priority. "Mostrar" (menuViewShow) is a submenu with its own
        // checkable rows (Itens ocultos carries an icon in the clean set, which replaces Qt's check mark under QSS): same cue.
        const auto& colors = ExplorerTokens::chrome(ExplorerAnimation::darkMode());
        const QString css = ExplorerAnimation::commandMenuStyleSheet() + QStringLiteral(
            "QMenu#menu_View_2::item:checked:!selected, QMenu#menuViewShow::item:checked:!selected { background-color: %1; }")
            .arg(QLatin1String(colors.menuBorder));
        if(menu->styleSheet() != css) menu->setStyleSheet(css);
        applyIcons();
        updateViewMenuForCurrentPage();
    });
    updateViewMenuForCurrentPage();
}

static void applyLegacyViewMode(MainWindow* window, Fm::FolderView::ViewMode mode) {
    if(auto* page = window->currentPage()) {
        page->setLegacyViewMode(mode);
        window->viewModeChanged(page);
    }
}

void MainWindow::fillContextViewMenu(QMenu* menu) {
    if(!menu || !explorerViewModes_) return;
    updateViewMenuForCurrentPage();
    auto* group = new QActionGroup(menu);
    group->setExclusive(true);
    QList<QAction*> modes = explorerViewModes_->actions();
    for(QAction* action : ui.menu_View_2->actions()) {   // Blocos/Content only while their rows are enabled (This PC)
        if(!modes.contains(action) && !action->data().toByteArray().isEmpty() && action->isEnabled()) modes << action;
    }
    std::sort(modes.begin(), modes.end(), [this](QAction* a, QAction* b) {
        const auto acts = ui.menu_View_2->actions();
        return acts.indexOf(a) < acts.indexOf(b);
    });
    for(QAction* mode : modes) {
        auto* entry = new QAction(mode->text(), menu);
        entry->setCheckable(true);
        entry->setChecked(mode->isChecked());
        entry->setEnabled(mode->isEnabled());
        group->addAction(entry);
        connect(entry, &QAction::triggered, mode, [mode] { mode->trigger(); });
        menu->addAction(entry);
    }
}

void MainWindow::on_actionIconView_triggered() {
    applyLegacyViewMode(this, Fm::FolderView::IconMode);
}

void MainWindow::on_actionCompactView_triggered() {
    applyLegacyViewMode(this, Fm::FolderView::CompactMode);
}

void MainWindow::on_actionDetailedList_triggered() {
    applyLegacyViewMode(this, Fm::FolderView::DetailedListMode);
}

void MainWindow::on_actionThumbnailView_triggered() {
    applyLegacyViewMode(this, Fm::FolderView::ThumbnailMode);
}

void MainWindow::viewModeChanged(TabPage* page) {
    if(!page) {
        return;
    }
    setTabIcon(page);   // also does the Explorer details layout of a recreated tree (explorerLayout)
    if(page == currentPage()) {
        updateViewMenuForCurrentPage();   // check the action of the new mode (no triggered() is emitted by setChecked)
    }
}

void MainWindow::onTabBarCloseRequested(int index) {
    TabBar* tabBar = static_cast<TabBar*>(sender());
    if(ViewFrame* viewFrame = viewFrameForTabBar(tabBar)) {
        closeTab(index, viewFrame);
    }
}

void MainWindow::onResetFocus() {
    if(TabPage* page = currentPage()) {
        page->folderView()->childView()->setFocus();
    }
}

void MainWindow::onTabBarTabMoved(int from, int to) {
    TabBar* tabBar = static_cast<TabBar*>(sender());
    if(ViewFrame* viewFrame = viewFrameForTabBar(tabBar)) {
        // a tab in the tab bar is moved by the user, so we have to move the
        //  corredponding tab page in the stacked widget to the new position, too.
        QWidget* page = viewFrame->getStackedWidget()->widget(from);
        if(page) {
            // we're not going to delete the tab page, so here we block signals
            // to avoid calling the slot onStackedWidgetWidgetRemoved() before
            // removing the page. Otherwise the page widget will be destroyed.
            viewFrame->getStackedWidget()->blockSignals(true);
            viewFrame->getStackedWidget()->removeWidget(page);
            viewFrame->getStackedWidget()->insertWidget(to, page); // insert the page to the new position
            viewFrame->getStackedWidget()->blockSignals(false); // unblock signals
            viewFrame->getStackedWidget()->setCurrentWidget(page);
        }
    }
}

void MainWindow::onFolderUnmounted() {
    TabPage* tabPage = static_cast<TabPage*>(sender());
    if(ViewFrame* viewFrame = viewFrameForTabPage(tabPage)) {
        const QList<MountOperation*> ops = ui.sidePane->findChildren<MountOperation*>();
        if(ops.isEmpty()) { // unmounting is done somewhere else
            Settings& settings = static_cast<Application*>(qApp)->settings();
            if(settings.closeOnUnmount()) {
                viewFrame->getStackedWidget()->removeWidget(tabPage);
                // NOTE: Since Fm::Folder queues a folder reload after emitting the unmount signal,
                // pending events may be waiting to be delivered at this very moment. Therefore,
                // if the tab page is deleted immediately, a crash will be imminent for various reasons.
                tabPage->deleteLater();
            }
            else {
                tabPage->chdir(Fm::FilePath::homeDir(), true);
                setTabIcon(tabPage);
                updateUIForCurrentPage();
            }
        }
        else { // wait for all (un-)mount operations to be finished (otherwise, they might be cancelled)
            for(const MountOperation* op : ops) {
                connect(op, &QObject::destroyed, tabPage, [this, tabPage, viewFrame] {
                    if(ui.sidePane->findChildren<MountOperation*>().isEmpty()) {
                        Settings& settings = static_cast<Application*>(qApp)->settings();
                        if(settings.closeOnUnmount()) {
                            viewFrame->getStackedWidget()->removeWidget(tabPage);
                            tabPage->deleteLater();
                        }
                        else {
                            tabPage->chdir(Fm::FilePath::homeDir(), true);
                            setTabIcon(tabPage);
                            updateUIForCurrentPage();
                        }
                    }
                });
            }
        }
    }
}

void MainWindow::reopenClosedTab() {
    if(!closedTabs_.isEmpty()) {
        // Always bring the reopened tab to the front, whatever SwitchToNewTab says.
        auto* frame = activeViewFrame_;
        addTab(closedTabs_.takeLast(), frame);
        if(frame) {
            const int last = frame->getTabBar()->count() - 1;
            if(last >= 0 && frame->getTabBar()->currentIndex() != last) {
                frame->getTabBar()->setCurrentIndex(last);
            }
        }
    }
}

void MainWindow::closeTab(int index, ViewFrame* viewFrame, bool remember) {
    QWidget* page = viewFrame->getStackedWidget()->widget(index);
    if(page) {
        // remember the path (at most 10 entries) so Ctrl+Shift+T can reopen it
        const Fm::FilePath closedPath = static_cast<TabPage*>(page)->path();
        if(remember && closedPath) {
            closedTabs_.append(closedPath);
            while(closedTabs_.size() > 10) {
                closedTabs_.removeFirst();
            }
        }
        // a name being typed on This PC is confirmed, as when the tab is left for another one
        if(auto* computer = page->findChild<ExplorerComputerPage*>()) computer->commitRename();
        viewFrame->getStackedWidget()->removeWidget(page); // this does not delete the page widget
        delete page;
        // NOTE: we do not remove the tab here.
        // it'll be done in onStackedWidgetWidgetRemoved()
    }
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    ui.sidePane->setMaximumWidth(qMax(navPaneMinWidth(), navPaneMaxWidth(width())));   // at most half the window
    Settings& settings = static_cast<Application*>(qApp)->settings();
    if(settings.rememberWindowSize()) {
        settings.setLastWindowMaximized(isMaximized());

        if(!isMaximized()) {
            const QSize visible = ExplorerWindowShapeController::visibleSize(this);   // without the shadow margin
            settings.setLastWindowWidth(visible.width());
            settings.setLastWindowHeight(visible.height());
        }
    }
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if(lastActive_ == this) {
        lastActive_ = nullptr;
    }

    QWidget::closeEvent(event);
    Settings& settings = static_cast<Application*>(qApp)->settings();
    if(navWidthSave_ && navWidthSave_->isActive()) {   // a drag ended less than 300 ms ago
        navWidthSave_->stop();
        if(sNavWidthPersistence) settings.save();
    }
    ExplorerFolderViews::instance()->flush();   // a column drag ended less than 300 ms ago
    if(settings.rememberWindowSize()) {
        settings.setLastWindowMaximized(isMaximized());

        if(!isMaximized()) {
            const QSize visible = ExplorerWindowShapeController::visibleSize(this);   // without the shadow margin
            settings.setLastWindowWidth(visible.width());
            settings.setLastWindowHeight(visible.height());
        }
    }

    // remember last tab paths only if this is the last window
    // D-11 (review): when another window stays open, keep the tab list saved so far instead of
    // overwriting it with an empty one (a crash before the last window closes would lose it).
    bool otherWindowOpen = false;
    for(QWidget* w : QApplication::topLevelWidgets()) {
        if(w != this && qobject_cast<MainWindow*>(w) && w->isVisible()) {
            otherWindowOpen = true;
            break;
        }
    }
    QStringList tabPaths;
    int splitNum = 0;
    if(lastActive_ == nullptr && !otherWindowOpen && settings.reopenLastTabs()) {
        for(int i = 0; i < ui.viewSplitter->count(); ++i) {
            if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i))) {
                int n = viewFrame->getStackedWidget()->count();
                for(int j = 0; j < n; ++j) {
                    if(TabPage* page = static_cast<TabPage*>(viewFrame->getStackedWidget()->widget(j))) {
                        tabPaths.append(QString::fromUtf8(page->path().toString().get()));
                    }
                }
            }
            if(i == 0 && ui.viewSplitter->count() > 1) {
                splitNum = tabPaths.size();
            }
        }
    }
    if(!otherWindowOpen) {
        if(settings.reopenLastTabs()) {
            // w20 (T1): the saved tabs that were still waiting for their (slow) folder to answer are not lost with the session
            const QStringList pending = static_cast<Application*>(qApp)->pendingTabPaths();
            for(const QString& path : pending) {
                if(!tabPaths.contains(path)) {
                    tabPaths.append(path);
                }
            }
        }
        settings.setTabPaths(tabPaths);
        settings.setSplitViewTabsNum(splitNum);
    }
    // D-11: do not wait for aboutToQuit to persist (a crash would lose this)
    static_cast<Application*>(qApp)->scheduleSettingsSave();
}

QStringList MainWindow::tabPaths() const {
    QStringList paths;
    for(int i = 0; i < ui.viewSplitter->count(); ++i) {
        if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i))) {
            const int n = viewFrame->getStackedWidget()->count();
            for(int j = 0; j < n; ++j) {
                if(TabPage* page = static_cast<TabPage*>(viewFrame->getStackedWidget()->widget(j))) {
                    paths.append(QString::fromUtf8(page->path().toString().get()));
                }
            }
        }
    }
    return paths;
}

void MainWindow::onTabBarCurrentChanged(int index) {
    TabBar* tabBar = static_cast<TabBar*>(sender());
    if(ViewFrame* viewFrame = viewFrameForTabBar(tabBar)) {
        viewFrame->getStackedWidget()->setCurrentIndex(index);
        if(viewFrame == activeViewFrame_) {
            updateUIForCurrentPage();
        }
        else {
            if(TabPage* page = currentPage(viewFrame)) {
                if(Fm::PathBar* pathBar = qobject_cast<Fm::PathBar*>(viewFrame->getTopBar())) {
                    pathBar->setPath(page->path());
                }
                else if(Fm::PathEdit* pathEntry = qobject_cast<Fm::PathEdit*>(viewFrame->getTopBar())) {
                    pathEntry->setText(page->pathName());
                }
            }
        }
    }
}

void MainWindow::updateStatusBarForCurrentPage() {
    TabPage* tabPage = currentPage();
    ui.statusbar->setStatus(tabPage->statusText(TabPage::StatusTextNormal), tabPage->statusText(TabPage::StatusTextSelectedFiles));
    ui.statusbar->setFsInfo(tabPage->statusText(TabPage::StatusTextFSInfo));
    updateFreeSpaceLocation(tabPage);
    syncLiveWatch(tabPage);
}

// The drive whose free space the centred status text shows: the folder of the page; nothing for the virtual pages (This PC, search...).
// The free space is asked only while it is shown: option on AND the window visible and not minimised (a hidden window must not keep touching drives).
void MainWindow::syncFreeSpaceActivity() {
    if(!freeSpace_) return;
    const bool want = static_cast<Application*>(qApp)->settings().centeredStatusInfo() && isVisible() && !isMinimized();
    if(want == freeSpace_->active()) return;
    freeSpace_->setActive(want);
    if(want) updateFreeSpaceLocation(currentPage());
}

void MainWindow::syncLiveWatch(TabPage* tabPage) {
    if(liveWatch_ && tabPage == currentPage()) liveWatch_->setPage(tabPage);
}

void MainWindow::syncLiveWatchActivity() {
    if(liveWatch_) liveWatch_->setActive(isVisible() && !isMinimized() && isActiveWindow());
}

void MainWindow::updateFreeSpaceLocation(TabPage* tabPage) {
    if(!freeSpace_ || !tabPage) return;
    QString where;
    if(!tabPage->isComputerPage()) {
        const Fm::FilePath path = tabPage->path();
        if(path) where = path.isNative() ? QString::fromUtf8(path.localPath().get()) : QString::fromUtf8(path.uri().get());
    }
    freeSpace_->setLocation(where);
}

void MainWindow::updateViewMenuForCurrentPage() {
    if(updatingViewMenu_) { // prevent recursive calls
        return;
    }
    updatingViewMenu_ = true;
    TabPage* tabPage = currentPage();
    if(tabPage) {
        // update menus. FIXME: should we move this to another method?
        ui.actionShowHidden->setChecked(tabPage->showHidden());
        ui.actionPreserveView->setChecked(tabPage->hasCustomizedView() && !tabPage->hasRecursiveCustomizedView());
        ui.actionPreserveViewRecursive->setChecked(tabPage->hasRecursiveCustomizedView());
        ui.actionGoToCustomizedViewSource->setVisible(tabPage->hasInheritedCustomizedView());

        // view mode
        QAction* modeAction = nullptr;
        QByteArray explorerMode;

        switch(tabPage->viewMode()) {
        case Fm::FolderView::IconMode:
            modeAction = ui.actionIconView;
            explorerMode = "m";
            break;

        case Fm::FolderView::CompactMode:
            modeAction = ui.actionCompactView;
            explorerMode = "list";
            break;

        case Fm::FolderView::DetailedListMode:
            modeAction = ui.actionDetailedList;
            explorerMode = "details";
            break;

        case Fm::FolderView::ThumbnailMode: {
            modeAction = ui.actionThumbnailView;
            const int xl = explorerViewModeSpec("xl")->libfmIconPx;
            explorerMode = tabPage->folderView()->iconSize(Fm::FolderView::ThumbnailMode) == QSize(xl, xl) ? "xl" : "l";
            break;
        }
        }

        Q_ASSERT(modeAction != nullptr);
        modeAction->setChecked(true);
        if(const char* selected = tabPage->explorerViewModeId()) {
            explorerMode = selected;
        }
        const int largePx = explorerViewModeSpec("l")->libfmIconPx;
        statusDetails_->setChecked(explorerMode == "details");
        statusLarge_->setChecked(explorerMode == "l" && (tabPage->isComputerPage() || tabPage->folderView()->nominalIconSize(tabPage->viewMode()).width() == largePx));
        if(explorerViewModes_) {
            // (Tiles and Content of This PC are not of the group: with one of them shown no row of the group stays marked)
            const bool inGroup = !tabPage->isComputerPage() || explorerViewModeSpec(explorerMode.constData())->available;
            for(auto* action : explorerViewModes_->actions()) {
                if(action->data().toByteArray() == explorerMode) {
                    action->setChecked(true);
                    break;
                }
            }
            if(QAction* marked = explorerViewModes_->checkedAction(); marked && !inGroup) {
                explorerViewModes_->setExclusive(false);
                marked->setChecked(false);
                explorerViewModes_->setExclusive(true);
            }
        }
        // This PC: every mode is a real layout of its own page; Blocos/Content (no libfm layout) are only enabled there
        for(QAction* action : ui.menu_View_2->actions()) {
            const QByteArray id = action->data().toByteArray();
            const auto* spec = id.isEmpty() ? nullptr : explorerViewModeSpec(id.constData());
            if(!spec) continue;
            const bool ownRow = explorerViewModes_ && explorerViewModes_->actions().contains(action);
            if(tabPage->isComputerPage()) {
                action->setEnabled(true);
                if(!ownRow) {
                    action->setCheckable(true);
                    action->setChecked(id == explorerMode);
                }
            }
            else if(!spec->available) {
                action->setChecked(false);
                action->setEnabled(false);
                action->setCheckable(false);
            }
        }

        // sort menu
        // WARNING: Since libfm-qt may have a column that is not handled here,
        // we should prevent a crash by setting all actions to null first and
        // check their action group later.
        QAction* sortActions[Fm::FolderModel::NumOfColumns];
        for(int i = 0; i < Fm::FolderModel::NumOfColumns; ++i) {
            sortActions[i] = nullptr;
        }
        sortActions[Fm::FolderModel::ColumnFileName] = ui.actionByFileName;
        sortActions[Fm::FolderModel::ColumnFileMTime] = ui.actionByMTime;
        sortActions[Fm::FolderModel::ColumnFileCrTime] = ui.actionByCrTime;
        sortActions[Fm::FolderModel::ColumnFileDTime] = ui.actionByDTime;
        sortActions[Fm::FolderModel::ColumnFileSize] = ui.actionByFileSize;
        sortActions[Fm::FolderModel::ColumnFileType] = ui.actionByFileType;
        sortActions[Fm::FolderModel::ColumnFileOwner] = ui.actionByOwner;
        sortActions[Fm::FolderModel::ColumnFileGroup] = ui.actionByGroup;
        if (auto group = ui.actionByFileName->actionGroup()) {
            const auto actions = group->actions();
            // w28 (ASan F1): the column is -1 while a tab is being created (no sort yet) and a virtual page may hold any id: an index outside
            // the table is "no sort action" (nullptr), never a read before/after the array.
            const int column = tabPage->sortColumn();
            auto action = (column >= 0 && column < Fm::FolderModel::NumOfColumns) ? sortActions[column] : nullptr;
            if(action && actions.contains(action)) {
                action->setChecked(true);
            }
            else {
                for(auto a : actions) {
                    a->setChecked(false);
                }
            }
        }

        if(auto path = tabPage->path()) {
            const bool trash = strcmp(path.toString().get(), "trash:///") == 0;
            ui.actionByDTime->setVisible(trash);
            // Wave 45: the Recycle Bin's Sort menu names the columns it shows there (Local Original = libfm's owner column)
            ui.actionByDTime->setText(trash ? QCoreApplication::translate("ExplorerContent", "Data de Exclusão") : QCoreApplication::translate("MainWindow", "Hora da e&xclusão"));
            ui.actionByOwner->setText(trash ? QCoreApplication::translate("ExplorerContent", "Local Original") : QCoreApplication::translate("MainWindow", "&Proprietário"));
        }
        updateExplorerDeleteLabel(); // "Excluir" inside trash:///, where deleting is permanent

        if(tabPage->sortOrder() == Qt::AscendingOrder) {
            ui.actionAscending->setChecked(true);
        }
        else {
            ui.actionDescending->setChecked(true);
        }
        ui.actionCaseSensitive->setChecked(tabPage->sortCaseSensitive());
        ui.actionFolderFirst->setChecked(tabPage->sortFolderFirst());
        ui.actionHiddenLast->setChecked(tabPage->sortHiddenLast());
    }
    updatingViewMenu_ = false;
}

// Update the enabled state of File and Edit actions for selected files
void MainWindow::updateSelectedActions() {
    syncExplorerCommandBar();   // wave 34: the model of the bar first (what is shown, what each generic button may be)
    bool hasAccessible = false;
    bool hasDeletable = false;
    int renamable = 0;
    if(TabPage* page = currentPage()) {
        auto files = page->selectedFiles();
        for(auto& file: files) {
            if(file->isAccessible()) {
                hasAccessible = true;
            }
            if(file->isDeletable()) {
                hasDeletable = true;
            }
            if(file->canSetName()) {
                ++renamable;
            }
            if (hasAccessible && hasDeletable && renamable > 1) {
                break;
            }
        }
        ui.actionFileProperties->setEnabled(true);   // Alt+Enter: the selection's properties, or the folder's when nothing is selected
        ui.actionCopyFullPath->setEnabled(files.size() == 1);
    }
    namespace CB = ExplorerCommandBarModel;
    ui.actionCopy->setEnabled(hasAccessible && explorerCommandAllows(int(CB::Id::Copy)));
    ui.actionCut->setEnabled(hasDeletable && explorerCommandAllows(int(CB::Id::Cut)));
    ui.actionDelete->setEnabled(hasDeletable && explorerCommandAllows(int(CB::Id::Delete)));
    ui.actionRename->setEnabled(renamable > 0 && explorerCommandAllows(int(CB::Id::Rename)));
    ui.actionBulkRename->setEnabled(renamable > 1);
}

void MainWindow::updateUIForCurrentPage(bool setFocus) {
    TabPage* tabPage = currentPage();
    updateExplorerSearch();
    syncExplorerFilter();
    if(detailsPane_) detailsPane_->setPage(tabPage);

    if(tabPage) {
        setWindowTitle(tabPage->title());
        if(splitView_) {
            if(Fm::PathBar* pathBar = qobject_cast<Fm::PathBar*>(activeViewFrame_->getTopBar())) {
                pathBar->setPath(tabPage->path());
            }
            else if(Fm::PathEdit* pathEntry = qobject_cast<Fm::PathEdit*>(activeViewFrame_->getTopBar())) {
                pathEntry->setText(tabPage->pathName());
            }
        }
        else {
            if(pathEntry_ != nullptr) {
                pathEntry_->setText(tabPage->pathName());
            }
            else if(pathBar_ != nullptr) {
                pathBar_->setPath(tabPage->path());
            }
        }
        ui.statusbar->setStatus(tabPage->statusText(), tabPage->statusText(TabPage::StatusTextSelectedFiles));
        ui.statusbar->setFsInfo(tabPage->statusText(TabPage::StatusTextFSInfo));
        if(setFocus) {
            tabPage->folderView()->childView()->setFocus();
        }

        // update side pane
        ui.sidePane->setCurrentPath(tabPage->path());
        ui.sidePane->setShowHidden(tabPage->showHidden());

        // update back/forward/up toolbar buttons
        ui.actionGoUp->setEnabled(tabPage->canUp());
        syncLibraryNames();
        ui.actionGoBack->setEnabled(tabPage->canBackward());
        ui.actionGoForward->setEnabled(tabPage->canForward());

        ui.actionOpenAsAdmin->setEnabled(tabPage->path() && tabPage->path().isNative());
        ui.actionOpenTerminal->setEnabled(tabPage->path() && tabPage->path().isNative());   // p13: no local folder (Recycle Bin, This PC...): off

        updateViewMenuForCurrentPage();
        updateStatusBarForCurrentPage();
    }

    // also update the enabled state of File and Edit actions
    updateSelectedActions();
    bool isWritable(false);
    bool isNative(false);
    if(tabPage && tabPage->folder()) {
        if(auto info = tabPage->folder()->info()) {
            isWritable = info->isWritable();
            isNative = info->isNative();
        }
    }
    ui.actionPaste->setEnabled(isWritable && explorerCommandAllows(int(ExplorerCommandBarModel::Id::Paste)));
    ui.menuCreateNew->setEnabled(isWritable && explorerCommandAllows(int(ExplorerCommandBarModel::Id::New)));
    // disable creation shortcuts too
    ui.actionNewFolder->setEnabled(isWritable);
    ui.actionNewBlankFile->setEnabled(isWritable);
    ui.actionCreateLauncher->setEnabled(isWritable && isNative);
    syncExplorerCommandBar();   // New follows the menu's enabled state set just above
}

// The texts of the window itself that name a library: the "Up" button (it goes to the Desktop) and Go > Desktop.
void MainWindow::syncLibraryNames() {
    // Home / This PC / Recycle Bin / Network: Up goes to the Desktop and says so (Windows: `Até "Área de Trabalho" (Alt + Seta para Cima)`)
    if(TabPage* page = currentPage()) {
        const QString tip = ExplorerAddressIcon::upToolTip(page->path());
        if(ui.actionGoUp->toolTip() != tip) ui.actionGoUp->setToolTip(tip);
        if(auto* upButton = findChild<QToolButton*>(QStringLiteral("explorerUp")); upButton && upButton->accessibleName() != tip) upButton->setAccessibleName(tip);
    }
    const QString own = ExplorerLibraries::customName(ExplorerLibraries::Desktop);
    const char* const stored = "explorerUsualText";
    if(!own.isEmpty()) {
        if(!ui.actionDesktop->property(stored).isValid()) ui.actionDesktop->setProperty(stored, ui.actionDesktop->text());
        ui.actionDesktop->setText(QString(own).replace(QLatin1Char('&'), QStringLiteral("&&")));
    }
    else if(const QVariant usual = ui.actionDesktop->property(stored); usual.isValid()) {
        ui.actionDesktop->setText(usual.toString());
        ui.actionDesktop->setProperty(stored, QVariant());
    }
}

void MainWindow::onStackedWidgetWidgetRemoved(int index) {
    QStackedWidget* sw = static_cast<QStackedWidget*>(sender());
    if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(sw->parentWidget())) {
        // qDebug("onStackedWidgetWidgetRemoved: %d", index);
        // need to remove associated tab from tabBar
        viewFrame->getTabBar()->removeTab(index);
        if(viewFrame->getTabBar()->count() == 0) { // this is the last one
            if(!splitView_) {
                deleteLater(); // destroy the whole window
                // qDebug("delete window");
            }
            else {
                // if we are in the split mode and the last tab of a view frame is closed,
                // remove that view frame and go to the simple mode
                for(int i = 0; i < ui.viewSplitter->count(); ++i) {
                    // first find and activate the next view frame
                    if(ViewFrame* thisViewFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i))) {
                        if(thisViewFrame == viewFrame) {
                            int n = i < ui.viewSplitter->count() - 1 ? i + 1 : 0;
                            if(ViewFrame* nextViewFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(n))) {
                                if(activeViewFrame_ != nextViewFrame) {
                                    activeViewFrame_ = nextViewFrame;
                                    updateUIForCurrentPage();
                                    // if the window isn't active, eventFilter() won't be called,
                                    // so we should revert to the main palette here
                                    if(activeViewFrame_->palette().color(QPalette::Base)
                                       != qApp->palette().color(QPalette::Base)) {
                                        activeViewFrame_->setPalette(qApp->palette());
                                    }
                                }
                                break;
                            }
                        }
                    }
                }
                ui.actionSplitView->setChecked(false);
                on_actionSplitView_triggered(false);
            }
        }
    }
}

void MainWindow::onTabPageTitleChanged() {
    TabPage* tabPage = static_cast<TabPage*>(sender());
    if(ViewFrame* viewFrame = viewFrameForTabPage(tabPage)) {
        int index = viewFrame->getStackedWidget()->indexOf(tabPage);
        if(index >= 0) {
            QString tabText = tabPage->title();
            // remove newline and distinguish ampersand from mnemonic
            tabText.replace(QLatin1Char('\n'), QLatin1Char(' '))
                   .replace(QLatin1Char('&'), QLatin1String("&&"));
            viewFrame->getTabBar()->setTabText(index, tabText);
        }

        if(ExplorerLibraries::hasCustomIcons()) setTabIcon(tabPage);   // the picture follows the folder
        if(viewFrame == activeViewFrame_) {
            updateExplorerSearch();   // "Pesquisar em <pasta>" follows the folder name
            if(tabPage == currentPage()) {
                setWindowTitle(tabPage->title());

                // Since TabPage::titleChanged is emitted on changing directory,
                // the enabled state of some actions should be updated here
                bool isNative(tabPage->path() && tabPage->path().isNative());
                ui.actionOpenAsAdmin->setEnabled(isNative);
                ui.actionOpenTerminal->setEnabled(isNative);
                bool isWritable(false);
                if(tabPage && tabPage->folder()) {
                    if(auto info = tabPage->folder()->info()) {
                        isWritable = info->isWritable();
                    }
                }
                syncExplorerCommandBar();   // the nature of the folder may have changed with this chdir
                ui.actionPaste->setEnabled(isWritable && explorerCommandAllows(int(ExplorerCommandBarModel::Id::Paste)));
                ui.menuCreateNew->setEnabled(isWritable && explorerCommandAllows(int(ExplorerCommandBarModel::Id::New)));
                ui.actionNewFolder->setEnabled(isWritable);
                syncExplorerCommandBar();
                ui.actionNewBlankFile->setEnabled(isWritable);
                ui.actionCreateLauncher->setEnabled(isWritable && isNative);
            }
        }
    }
}

void MainWindow::onTabPageStatusChanged(int type, QString statusText) {
    TabPage* tabPage = static_cast<TabPage*>(sender());
    if(tabPage == currentPage()) {
        if(detailsPane_) detailsPane_->setPage(tabPage);   // new folder/selection: the details pane follows
        switch(type) {
        case TabPage::StatusTextNormal:
        case TabPage::StatusTextSelectedFiles: {
            // although the status text may change very frequently,
            // the text of PCManFM::StatusBar is updated with a delay
            ui.statusbar->setStatus(tabPage->statusText(TabPage::StatusTextNormal), tabPage->statusText(TabPage::StatusTextSelectedFiles));
            if(type == TabPage::StatusTextNormal) {   // a folder (re)loaded or its content changed: the free space may have changed too
                updateFreeSpaceLocation(tabPage);
                if(freeSpace_) freeSpace_->refresh();
                syncLiveWatch(tabPage);
                for(Fm::PathBar* bar : findChildren<Fm::PathBar*>()) BreadcrumbBehavior::contentChanged(bar);   // the last crumb's chevron follows the sub-folders that appear / go (no polling: libfm told us)
            }
            break;
        }
        case TabPage::StatusTextFSInfo:
            ui.statusbar->setFsInfo(statusText);
            break;
        }
    }

    // Since TabPage::statusChanged is always emitted after View::selChanged,
    // there is no need to connect a separate slot to the latter signal
    updateSelectedActions();
}

void MainWindow::onTabPageSortFilterChanged() { // NOTE: This may be called from context menu too.
    TabPage* tabPage = static_cast<TabPage*>(sender());
    if(tabPage == currentPage()) {
        updateExplorerSearch();
        updateViewMenuForCurrentPage();
        ui.sidePane->setShowHidden(tabPage->showHidden());
        // The column and the order are the folder's own (TabPage::saveFolderSorting); the switches below have no per-folder store and stay global.
        if(!tabPage->hasCustomizedView() && !tabPage->hasInheritedCustomizedView()) {
            Settings& settings = static_cast<Application*>(qApp)->settings();
            settings.setSortFolderFirst(tabPage->sortFolderFirst());
            settings.setSortHiddenLast(tabPage->sortHiddenLast());
            settings.setSortCaseSensitive(tabPage->sortCaseSensitive());
            settings.setShowHidden(tabPage->showHidden());
        }
    }
}


void MainWindow::onSidePaneChdirRequested(int type, const Fm::FilePath &path) {
    // FIXME: use enum for type value or change it to button.
    if(type == 0) { // left button (default)
        chdir(path);
    }
    else if(type == 1) { // middle button
        addTab(path);
    }
    else if(type == 2) { // new window
        (new MainWindow(path))->show();
    }
}

void MainWindow::onSidePaneOpenFolderInNewWindowRequested(const Fm::FilePath &path) {
    (new MainWindow(path))->show();
}

void MainWindow::onSidePaneOpenFolderInNewTabRequested(const Fm::FilePath &path) {
    addTab(path);
}

void MainWindow::onSidePaneOpenFolderInTerminalRequested(const Fm::FilePath &path) {
    Application* app = static_cast<Application*>(qApp);
    app->openFolderInTerminal(path);
}

void MainWindow::onSidePaneCreateNewFolderRequested(const Fm::FilePath &path) {
    if(path.isNative() && !explorerAnswers(QString::fromUtf8(path.localPath().get()), this)) return;   // a library on a dead mount
    TabPage* page = currentPage();   // L3: no name dialog; the editor opens when the folder is the one shown
    ExplorerRename::createAndEdit(page ? page->folderView() : nullptr, ExplorerRename::CreateKind::Folder, path);
}

void MainWindow::onSidePaneModeChanged(Fm::SidePane::Mode mode) {
    static_cast<Application*>(qApp)->settings().setSidePaneMode(mode);
}

void MainWindow::onSettingHiddenPlace(const QString& str, bool hide) {
    if(auto* access = ExplorerQuickAccess::instance(); access->isHidden(str) != hide) access->setHidden(str, hide);   // (the pane itself goes through it)
}

void MainWindow::on_actionSidePane_triggered(bool checked) {
    Application* app = static_cast<Application*>(qApp);
    app->settings().showSidePane(checked);
    ui.sidePane->setVisible(checked);
    if(checked) applyNavPaneWidth();   // a pane shown again comes back at the width the user chose
}

void MainWindow::onSplitterMoved(int pos, int /*index*/) {
    Application* app = static_cast<Application*>(qApp);
    app->settings().setSplitterPos(pos);
    // Wave 26: only the user's drag reaches here (a window resize does not emit splitterMoved), so this is the width the user chose
    const int width = qBound(navPaneMinWidth(), pos, qMax(navPaneMinWidth(), navPaneMaxWidth(this->width())));
    if(app->settings().navPaneWidth() != width) {
        app->settings().setNavPaneWidth(width);
    }
    if(navWidthSave_) navWidthSave_->start();   // debounced: written 300 ms after the last step (and at once when the mouse is released)
}

// ---- Wave 26: the navigation pane keeps the width the user dragged it to -------------------------------------------------------------------
// One width for the whole app (like the Windows pane), in LOGICAL px (a DPR change keeps the same look), minimum 100 px (icon + a few letters;
// the Windows minimum was not measured), maximum half the window. A window resize keeps the pane's width (the splitter stretches only the
// file area). Written to settings.conf 300 ms after the last step of a drag and when the mouse is released: the app may be killed at any time.
void MainWindow::setNavWidthPersistenceEnabled(bool on) { sNavWidthPersistence = on; }
int MainWindow::navPaneMinWidth() { return 100; }
int MainWindow::navPaneMaxWidth(int windowWidth) { return windowWidth / 2; }

void MainWindow::applyNavPaneWidth() {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    ui.sidePane->setMinimumWidth(navPaneMinWidth());
    ui.sidePane->setMaximumWidth(qMax(navPaneMinWidth(), navPaneMaxWidth(width())));
    const int total = ui.splitter->width() - ui.splitter->handleWidth();
    if(total <= 0 || !ui.sidePane->isVisibleTo(this)) return;
    const int want = qBound(navPaneMinWidth(), settings.navPaneWidth() > 0 ? settings.navPaneWidth() : kExplorerNavPaneWidth,
                            qMax(navPaneMinWidth(), navPaneMaxWidth(width())));
    if(total > want) ui.splitter->setSizes({want, total - want});
}

void MainWindow::setupNavPanePersistence() {
    navWidthSave_ = new QTimer(this);
    navWidthSave_->setSingleShot(true);
    navWidthSave_->setInterval(kNavPaneSaveDelayMs);
    connect(navWidthSave_, &QTimer::timeout, this, [] {
        if(sNavWidthPersistence) static_cast<Application*>(qApp)->settings().save();
    });
    // the end of a drag: write at once instead of waiting for the debounce
    if(QWidget* handle = ui.splitter->handle(1)) handle->installEventFilter(this);
    // after setupExplorerNav() placed its default width (its zero timer was queued first)
    QTimer::singleShot(0, this, [this] { applyNavPaneWidth(); });
}

void MainWindow::loadBookmarksMenu() {
    QAction* before = ui.actionAddToBookmarks;
    for(auto& item: bookmarks_->items()) {
        BookmarkAction* action = new BookmarkAction(item, ui.menu_Bookmarks);
        connect(action, &QAction::triggered, this, &MainWindow::onBookmarkActionTriggered);
        ui.menu_Bookmarks->insertAction(before, action);
    }

    // the separator only makes sense when there is at least one bookmark above it
    QAction* separator = ui.menu_Bookmarks->insertSeparator(before);
    separator->setVisible(!bookmarks_->items().empty());
}

void MainWindow::onBookmarksChanged() {
    // delete existing items
    QList<QAction*> actions = ui.menu_Bookmarks->actions();
    QList<QAction*>::const_iterator it = actions.constBegin();
    QList<QAction*>::const_iterator last_it = actions.constEnd() - 2;

    while(it != last_it) {
        QAction* action = *it;
        ++it;
        ui.menu_Bookmarks->removeAction(action);
        action->deleteLater();      // bookmark actions and the old separator are owned by the menu: do not leak them
    }

    loadBookmarksMenu();
}

void MainWindow::onBookmarkActionTriggered() {
    BookmarkAction* action = static_cast<BookmarkAction*>(sender());
    auto path = action->path();
    if(path) {
        Application* app = static_cast<Application*>(qApp);
        Settings& settings = app->settings();
        switch(settings.bookmarkOpenMethod()) {
        case OpenInCurrentTab: /* current tab */
        default:
            chdir(path);
            break;
        case OpenInNewTab: /* new tab */
            addTab(path);
            break;
        case OpenInNewWindow: /* new window */
            (new MainWindow(path))->show();
            break;
        }
    }
}

void MainWindow::on_actionCopy_triggered() {
    TabPage* page = currentPage();
    auto paths = page->selectedFilePaths();
    copyFilesToClipboard(paths);
}

void MainWindow::on_actionCut_triggered() {
    TabPage* page = currentPage();
    auto paths = page->selectedFilePaths();
    cutFilesToClipboard(paths);
}

void MainWindow::on_actionPaste_triggered() {
    ExplorerUndo::paste(currentPage()->path(), this);   // libfm paste + Ctrl+Z history
}

void MainWindow::on_actionDelete_triggered() {
    Application* app = static_cast<Application*>(qApp);
    Settings& settings = app->settings();
    TabPage* page = currentPage();
    auto paths = page->selectedFilePaths();
    auto path_it = paths.cbegin();
    bool trashed(path_it != paths.cend() && (*path_it).hasUriScheme("trash"));

    bool shiftPressed = (qApp->keyboardModifiers() & Qt::ShiftModifier ? true : false);
    if(settings.useTrash() && !shiftPressed
       // trashed files should be deleted
       && !trashed) {
        ExplorerFilePrompts::trashFiles(paths, settings.confirmTrash(), this);   // the question is ours (L2), libfm gets prompt=false
    }
    else {
        ExplorerFilePrompts::deleteFiles(paths, settings.confirmDelete(), this);
    }
}

void MainWindow::on_actionRename_triggered() {
    // do inline renaming if only one item is selected,
    // otherwise use the renaming dialog
    TabPage* page = currentPage();
    auto files = page->selectedFiles();
    if(files.size() == 1) {
        QAbstractItemView* view = page->folderView()->childView();
        QModelIndexList selIndexes = view->selectionModel()->selectedIndexes();
        if(selIndexes.size() > 1) { // in the detailed list mode, only the first index is editable
            view->setCurrentIndex(selIndexes.at(0));
        }
        QModelIndex cur = view->currentIndex();
        if (cur.isValid()) {
            view->scrollTo(cur);
            view->edit(cur);
            return;
        }
    }
    // w17: several items selected: the editor opens on the one with the focus and Enter renames them all (Windows' F2; explorerrenameprompts.*)
    if(files.size() > 1 && ExplorerRename::editFocusedOfSelection(page->folderView())) return;
    if(!files.empty()) {
        for(auto& file: files) {
            if(!Fm::renameFile(file, this)) {
                break;
            }
        }
    }
}

void MainWindow::on_actionBulkRename_triggered() {
    BulkRenamer(currentPage()->selectedFiles(), this);
}

void MainWindow::on_actionSelectAll_triggered() {
    currentPage()->selectAll();
}

void MainWindow::on_actionDeselectAll_triggered() {
    currentPage()->deselectAll();
}

void MainWindow::on_actionInvertSelection_triggered() {
    currentPage()->invertSelection();
}

void MainWindow::on_actionPreferences_triggered() {
    Application* app = reinterpret_cast<Application*>(qApp);
    app->preferences(QString());
}

// change some icons according to layout direction
// Right-to-left (ar, he, ug): the arrows must point the other way. The theme names the upstream code swapped in ("go-next" for Back) have no glyph in the
// bundled Fluent theme, so the buttons showed text; mirror the icon each action already has instead (kept in a property, so switching back restores it).
void MainWindow::setRTLIcons(bool isRTL) {
    const auto mirrored = [](const QIcon& icon) {
        QIcon out;
        const qreal dpr = qApp->devicePixelRatio();
        for(const int size : {16, 20, 24, 32, 48}) {
            for(const QIcon::Mode mode : {QIcon::Normal, QIcon::Disabled, QIcon::Active}) {
                const QPixmap pixmap = icon.pixmap(QSize(size, size), dpr, mode);
                if(pixmap.isNull()) continue;
                QPixmap flipped = QPixmap::fromImage(pixmap.toImage().mirrored(true, false));
                flipped.setDevicePixelRatio(pixmap.devicePixelRatio());
                out.addPixmap(flipped, mode);
            }
        }
        return out;
    };
    for(QAction* action : {ui.actionGoBack, ui.actionCloseLeft, ui.actionGoForward, ui.actionCloseRight}) {
        QVariant original = action->property("explorerLtrIcon");
        if(!original.isValid()) {
            original = action->icon();
            action->setProperty("explorerLtrIcon", original);
        }
        const QIcon ltr = qvariant_cast<QIcon>(original);
        action->setIcon(isRTL && !ltr.isNull() ? mirrored(ltr) : ltr);
    }
}

bool MainWindow::event(QEvent* event) {
    switch(event->type()) {
    case QEvent::ApplicationPaletteChange:
    case QEvent::ThemeChange:
        applyExplorerTheme();
        useOwnTerminalIcon(ui.actionOpenTerminal);
        break;
    case QEvent::WindowActivate:
        lastActive_ = this;
        syncLiveWatchActivity();
        if(liveWatch_) liveWatch_->kick();
        if(TabPage* page = currentPage()) page->windowActivated();   // Home / This PC show what other programs did meanwhile
        break;
    case QEvent::WindowDeactivate:
        syncLiveWatchActivity();
        break;
    case QEvent::DynamicPropertyChange:   // the navigation pane tells whether the Recycle Bin holds something (it owns the monitor): the bar follows
        if(static_cast<QDynamicPropertyChangeEvent*>(event)->propertyName() == "explorerTrashFull") {
            explorerTrashFull_ = property("explorerTrashFull").toBool() ? 1 : 0;
            QTimer::singleShot(0, this, [this] { updateSelectedActions(); });
        }
        break;
    case QEvent::Show:
    case QEvent::Hide:
    case QEvent::WindowStateChange:
        QTimer::singleShot(0, this, [this] { syncFreeSpaceActivity(); syncLiveWatchActivity(); });   // after the new visibility/state is in force
        break;
    default:
        break;
    }
    return QMainWindow::event(event);
}

void MainWindow::changeEvent(QEvent* event) {
    switch(event->type()) {
    case QEvent::LayoutDirectionChange:
        setRTLIcons(QApplication::layoutDirection() == Qt::RightToLeft);
        break;
    default:
        break;
    }
    QWidget::changeEvent(event);
}

void MainWindow::onBackForwardContextMenu(QPoint pos) {
    // show a popup menu for browsing history here.
    QToolButton* btn = static_cast<QToolButton*>(sender());
    TabPage* page = currentPage();
    Fm::BrowseHistory& history = page->browseHistory();
    int current = history.currentIndex();
    QMenu menu(this);
    for(size_t i = 0; i < history.size(); ++i) {
        const BrowseHistoryItem& item = history.at(i);
        auto path = item.path();
        auto name = path.displayName();
        QAction* action = menu.addAction(QString::fromUtf8(name.get()));
        if(i == static_cast<size_t>(current)) {
            // make the current path bold and checked
            action->setCheckable(true);
            action->setChecked(true);
            QFont font = menu.font();
            font.setBold(true);
            action->setFont(font);
        }
    }
    QAction* selectedAction = menu.exec(btn->mapToGlobal(pos));
    if(selectedAction) {
        int index = menu.actions().indexOf(selectedAction);
        page->jumpToHistory(index);
        setTabIcon(page);
        updateUIForCurrentPage();
    }
}

void MainWindow::onTabBarClicked(int /*index*/) {
    TabBar* tabBar = static_cast<TabBar*>(sender());
    if(ViewFrame* viewFrame = viewFrameForTabBar(tabBar)) {
        // focus the view on clicking the tab bar
        if(TabPage* page = currentPage(viewFrame)) {
            page->folderView()->childView()->setFocus();
        }
    }
}

void MainWindow::tabContextMenu(const QPoint& pos) {
    TabBar* tabBar = static_cast<TabBar*>(sender());
    if(ViewFrame* viewFrame = viewFrameForTabBar(tabBar)) {
        int tabNum = viewFrame->getTabBar()->count();
        if(tabNum < 1) {
            return;
        }

        rightClickIndex_ = viewFrame->getTabBar()->tabAt(pos);
        if(rightClickIndex_ < 0) {
            return;
        }

        // L7: the Windows 11 tab menu (Close tab / Close other tabs / Close tabs to the right / Duplicate tab), see ExplorerTransient.
        const int clickedIndex = rightClickIndex_;
        const auto tabMenu = ExplorerTransient::buildTabMenu(this, tabNum, clickedIndex);
        // the frame of the click, not activeViewFrame_ (a tab of the inactive frame of a split view must not close the other frame's tabs); every row holds
        // it behind a QPointer: the frame may be gone when the row is chosen (split view switched off while the menu is open)
        QPointer<ViewFrame> frame(viewFrame);
        connect(tabMenu.close, &QAction::triggered, this, [this, frame, clickedIndex] { if(frame) closeTab(clickedIndex, frame.data()); });
        connect(tabMenu.closeOthers, &QAction::triggered, this, [this, frame, clickedIndex] {
            closeTabsLeftOf(frame, clickedIndex);
            closeTabsRightOf(frame, 0);   // the clicked tab is the first one left
        });
        connect(tabMenu.closeRight, &QAction::triggered, this, [this, frame, clickedIndex] { closeTabsRightOf(frame, clickedIndex); });
        connect(tabMenu.duplicate, &QAction::triggered, this, [this, frame, clickedIndex] {
            if(!frame) return;
            if(auto* page = qobject_cast<TabPage*>(frame->getStackedWidget()->widget(clickedIndex))) addTab(page->path(), frame.data());
        });
        tabMenu.menu->exec(viewFrame->getTabBar()->mapToGlobal(pos));
        tabMenu.menu->deleteLater();
    }
}

void MainWindow::closeTabsLeftOf(ViewFrame* viewFrame, int index) {
    if(!viewFrame) {
        return;
    }
    while(index > 0) {
        closeTab(index - 1, viewFrame);
        --index;
    }
}

void MainWindow::closeTabsRightOf(ViewFrame* viewFrame, int index) {
    if(!viewFrame || index < 0) {
        return;
    }
    while(index < viewFrame->getTabBar()->count() - 1) {
        closeTab(index + 1, viewFrame);
    }
}

void MainWindow::closeLeftTabs() {
    closeTabsLeftOf(activeViewFrame_, rightClickIndex_);
    if(rightClickIndex_ > 0) {
        rightClickIndex_ = 0;   // as the loop always did: the clicked tab ends up first
    }
}

void MainWindow::closeRightTabs() {
    closeTabsRightOf(activeViewFrame_, rightClickIndex_);
}

void MainWindow::focusPathEntry() {
    // use text entry for the path bar
    if(splitView_) {
        if(Fm::PathBar* pathBar = qobject_cast<Fm::PathBar*>(activeViewFrame_->getTopBar())) {
            pathBar->openEditor();
        }
        else if(Fm::PathEdit* pathEntry = qobject_cast<Fm::PathEdit*>(activeViewFrame_->getTopBar())) {
            pathEntry->setFocus();
            pathEntry->selectAll();
        }
    }
    else{
        if(pathEntry_ != nullptr) {
            pathEntry_->setFocus();
            pathEntry_->selectAll();
        }
        else if(pathBar_ != nullptr) {  // use button-style path bar
            pathBar_->openEditor();
        }
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if(event->mimeData()->hasFormat(QStringLiteral("application/pcmanfm-qt-tab"))
       // ensure that the tab drag source is ours (and not a root window, for example)
       && event->source() != nullptr) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    if(event->mimeData()->hasFormat(QStringLiteral("application/pcmanfm-qt-tab"))) {
        if(QObject *sourseObject = event->source()) {
            // announce that the tab drop is accepted by us (see TabBar::mouseMoveEvent)
            sourseObject->setProperty(TabBar::tabDropped, true);
            // the tab will be dropped (moved) after the DND is finished
            QTimer::singleShot(0, sourseObject, [this, sourseObject]() {
                dropTab(sourseObject);
            });
        }
    }
    event->acceptProposedAction();
}

void MainWindow::dropTab(QObject* source) {
    QWidget* w = qobject_cast<QWidget*>(source);
    MainWindow* dragSource = (w == nullptr ? nullptr : qobject_cast<MainWindow*>(w->window()));
    if (dragSource == this // drop on itself
        || dragSource == nullptr) {
        activeViewFrame_->getTabBar()->finishMouseMoveEvent();
        return;
    }

    // first close the tab in the drag window;
    // then add its page to a new tab in the drop window
    TabPage* dropPage = dragSource->currentPage();
    if(dropPage) {
        disconnect(dropPage, nullptr, dragSource, nullptr);

        // release mouse before tab removal because otherwise, the source tabbar
        // might not be updated properly with tab reordering during a fast drag-and-drop
        dragSource->activeViewFrame_->getTabBar()->releaseMouse();

        dragSource->activeViewFrame_->getStackedWidget()->removeWidget(dropPage);
        int index = addTabWithPage(dropPage, activeViewFrame_);
        activeViewFrame_->getTabBar()->setCurrentIndex(index);
    }
    else {
        activeViewFrame_->getTabBar()->finishMouseMoveEvent(); // impossible
    }
}

void MainWindow::detachTab() {
    if (activeViewFrame_->getStackedWidget()->count() == 1 // don't detach a single tab
        || static_cast<Application*>(qApp)->settings().splitView()) { // may have changed elsewhere
        activeViewFrame_->getTabBar()->finishMouseMoveEvent();
        return;
    }

    // close the tab and move its page to a new window
    TabPage* dropPage = currentPage();
    if(dropPage) {
        disconnect(dropPage, nullptr, this, nullptr);

        activeViewFrame_->getTabBar()->releaseMouse(); // as in dropTab()
        activeViewFrame_->getStackedWidget()->removeWidget(dropPage);
        MainWindow* newWin = new MainWindow();
        newWin->addTabWithPage(dropPage, newWin->activeViewFrame_);
        newWin->show();
    }
    else {
        activeViewFrame_->getTabBar()->finishMouseMoveEvent(); // impossible
    }
}

void MainWindow::setTabIcon(TabPage* tabPage) {
    ViewFrame* viewFrame = viewFrameForTabPage(tabPage);
    if(viewFrame == nullptr) {
        return;
    }
    if(auto* tree = qobject_cast<QTreeView*>(tabPage->folderView()->childView())) {
        if(!tree->property("explorerLayout").toBool()) {
            tree->setAlternatingRowColors(false);
            explorerKeepDetailsOrder(tree);   // Name, Date modified, Type, Size; re-applied after every model reset (wave 6)
            tree->setProperty("explorerLayout",true);
        }
    }
    bool isCustomized = tabPage->hasCustomizedView() || tabPage->hasInheritedCustomizedView();
    int index = viewFrame->getStackedWidget()->indexOf(tabPage);
    auto tabBar = viewFrame->getTabBar();

    if(tabPage->isHomePage()) {   // Home: the house of the tab (docs/fidelity/home-page.md; the "home" role of tools/icons/role_sources.py)
        const QIcon home = ExplorerIcons::icon(QStringLiteral("home"));
        tabBar->setTabIcon(index, home.isNull() ? QIcon::fromTheme(QStringLiteral("user-home")) : home);
        return;
    }
    if(tabPage->isComputerPage()) {   // This PC: the computer glyph of the tab (the Windows tab shows the monitor)
        const QIcon computer = ExplorerIcons::icon(QStringLiteral("computer"));
        tabBar->setTabIcon(index, computer.isNull() ? QIcon::fromTheme(QStringLiteral("computer")) : computer);
        return;
    }

    // a library with a picture of its own shows it on the tab of its folder
    if(ExplorerLibraries::hasCustomIcons()) {
        if(const auto path = tabPage->path(); path && path.isNative()) {
            if(const QIcon own = ExplorerLibraries::iconForPath(QString::fromUtf8(path.localPath().get())); !own.isNull()) {
                tabBar->setTabIcon(index, own);
                return;
            }
        }
    }

    if(!isCustomized) {
        tabBar->setTabIcon(index, QIcon::fromTheme(QStringLiteral("folder")));
        return;
    }

    // set the tab icon of a customized folder to its view mode
    switch(tabPage->viewMode()) {
    case Fm::FolderView::IconMode:
        tabBar->setTabIcon(index, QIcon::fromTheme(QLatin1String("view-list-icons"), style()->standardIcon(QStyle::SP_FileDialogContentsView)));
        break;
    case Fm::FolderView::CompactMode:
        tabBar->setTabIcon(index, QIcon::fromTheme(QLatin1String("view-list-text"), style()->standardIcon(QStyle::SP_FileDialogListView)));
        break;
    case Fm::FolderView::DetailedListMode:
        tabBar->setTabIcon(index, QIcon::fromTheme(QLatin1String("view-list-details"), style()->standardIcon(QStyle::SP_FileDialogDetailedView)));
        break;
    case Fm::FolderView::ThumbnailMode:
        tabBar->setTabIcon(index, QIcon::fromTheme(QLatin1String("view-preview"), style()->standardIcon(QStyle::SP_FileDialogInfoView)));
        break;
    }
}

// Folder Options integration; the About and More routes remain independent.
void MainWindow::applyExplorerFolderDefaults(Settings& settings, bool hiddenChanged, bool applyViewMode) {
    // setShowHidden emits sortFilterChanged, which otherwise writes the active tab's
    // unrelated sort fields to Settings. Refresh the affected chrome explicitly instead.
    for(auto* page : findChildren<TabPage*>()) {
        if(applyViewMode) page->resetDetailsColumns();   // wave 26: "Redefinir Pastas" also forgets the widths / order / hidden columns
        if(page->hasCustomizedView() || page->hasInheritedCustomizedView()) {
            continue;
        }
        if(hiddenChanged) {
            {
                const QSignalBlocker block(page);
                page->setShowHidden(settings.showHidden());
            }
            page->syncShowHiddenState(); // background tabs too: snapshot + status text
        }
        if(applyViewMode) page->applyFolderViewDefault();   // the folders were just forgotten: every one follows the default
    }
    if(auto* page = currentPage()) {
        if(hiddenChanged) {
            ui.sidePane->setShowHidden(page->showHidden());
            updateStatusBarForCurrentPage();
        }
        updateViewMenuForCurrentPage();
    }
}

// Preferences > Folders chose another default view: the folders that were adjusted keep theirs, and nobody loses the columns.
void MainWindow::applyFolderViewDefault() {
    for(auto* page : findChildren<TabPage*>()) page->applyFolderViewDefault();
    updateViewMenuForCurrentPage();
}

void MainWindow::updateFromSettings(Settings& settings) {
    ui.actionShowThumbnails->setChecked(settings.showThumbnails());
    ui.statusbar->setCenteredInfo(settings.centeredStatusInfo());
    syncFreeSpaceActivity();
    // apply settings

    // menu
    ui.actionDelete->setText(settings.useTrash() ? tr("&Move to Trash") : tr("&Delete"));
    // No setIcon here: the glyph of Delete belongs to the command bar (setupExplorerChrome, the active icon set, light/dark through the
    // icon engine). Rebuilding it from the system theme on every OK / Apply swapped it for the theme's blue bin.
    updateExplorerDeleteLabel();

    // side pane
    ui.sidePane->setIconSize(QSize(settings.sidePaneIconSize(), settings.sidePaneIconSize()));

    // recent files
    int recentNumber = settings.getRecentFilesNumber();
    auto actions = ui.menuRecentFiles->actions();
    int N = actions.isEmpty() ? 0 : actions.size() - 2; // there is a separator and a clear action
    if(recentNumber > N) {
        ui.menuRecentFiles->setEnabled(true);
        QAction* sep = nullptr;
        if(actions.size() >= 2) {
            ui.menuRecentFiles->removeAction(ui.actionClearRecent);
            sep = ui.menuRecentFiles->actions().last();
            ui.menuRecentFiles->removeAction(sep);
        }
        QAction* recentAction = nullptr;
        for(int i = N; i < recentNumber; ++i) {
            recentAction = new QAction(this);
            recentAction->setVisible(false);
            connect(recentAction, &QAction::triggered, this, &MainWindow::lanunchRecentFile);
            ui.menuRecentFiles->addAction(recentAction);
        }
        if(sep) {
            ui.menuRecentFiles->addAction(sep);
        }
        else {
            ui.menuRecentFiles->addSeparator();
        }
        ui.menuRecentFiles->addAction(ui.actionClearRecent);
    }
    else if(recentNumber < N) {
        for(int i = 0; i < N - recentNumber; ++i) {
            auto lastAction = ui.menuRecentFiles->actions().at(ui.menuRecentFiles->actions().size() - 3);
            ui.menuRecentFiles->removeAction(lastAction);
            delete lastAction;
        }
        if(recentNumber == 0) {
            ui.menuRecentFiles->clear(); // also deletes the separator
            ui.menuRecentFiles->setEnabled(false);
        }
    }

    // tabs
    for(int i = 0; i < ui.viewSplitter->count(); ++i) {
        if(ViewFrame* viewFrame = qobject_cast<ViewFrame*>(ui.viewSplitter->widget(i))) {
            viewFrame->getTabBar()->setTabsClosable(settings.showTabClose());
            viewFrame->getTabBar()->setAutoHide(!settings.alwaysShowTabs());

            // all tab pages
            int n = viewFrame->getStackedWidget()->count();

            for(int j = 0; j < n; ++j) {
                TabPage* page = static_cast<TabPage*>(viewFrame->getStackedWidget()->widget(j));
                page->updateFromSettings(settings);
            }
        }
    }
    updateViewMenuForCurrentPage();
}

void MainWindow::on_actionOpenAsAdmin_triggered() {
    if(TabPage* page = currentPage()) {
        if(auto path = page->path()) {
            if(path.isNative()) {
                CStrPtr admin{g_strconcat("admin://", path.localPath().get(), nullptr)};
                chdir(Fm::FilePath::fromPathStr(admin.get()));
            }
        }
    }
}

void MainWindow::on_actionOpenAsRoot_triggered() {
    TabPage* page = currentPage();

    if(page) {
        Application* app = static_cast<Application*>(qApp);
        Settings& settings = app->settings();

        if(!settings.suCommand().isEmpty()) {
            // run the su command
            // FIXME: it's better to get the filename of the current process rather than hard-code a name here.
            QByteArray suCommand = settings.suCommand().toLocal8Bit();
            QByteArray programCommand = app->applicationFilePath().toLocal8Bit();
            programCommand += " %U";

            // if %s exists in the su command, substitute it with the program
            int substPos = suCommand.indexOf("%s");
            if(substPos != -1) {
                // replace %s with program
                suCommand.replace(substPos, 2, programCommand);
            }
            else {
                /* no %s found so just append to it */
                suCommand += programCommand;
            }

            Fm::GAppInfoPtr appInfo{g_app_info_create_from_commandline(suCommand.constData(), nullptr, GAppInfoCreateFlags(0), nullptr), false};

            if(appInfo) {
                auto cwd = page->path();
                Fm::GErrorPtr err;
                auto uri = cwd.uri();
                GList* uris = g_list_prepend(nullptr, uri.get());

                if(!g_app_info_launch_uris(appInfo.get(), uris, nullptr, &err)) {
                    QScopedPointer<QMessageBox> box(Application::makeErrorBox(this, tr("Error"), err.message()));
                    box->exec();
                }

                g_list_free(uris);
            }
        }
        else {
            // show an error message and ask the user to set the command
            QMessageBox::critical(this, tr("Error"), tr("Switch user command is not set."));
            app->preferences(QStringLiteral("advanced"));
        }
    }
}

void MainWindow::on_actionFindFiles_triggered() {
    Application* app = static_cast<Application*>(qApp);
    const auto files = currentPage()->selectedFiles();
    QStringList paths;
    if(!files.empty()) {
        for(const auto& file: files) {
            // FIXME: is it ok to use display name here?
            // This might be broken on filesystems with non-UTF-8 filenames.
            if(file->isDir()) {
                paths.append(QString::fromUtf8(file->path().displayName().get()));
            }
        }
    }
    if(paths.isEmpty()) {
        paths.append(currentPage()->pathName());
    }
    app->findFiles(paths);
}

void MainWindow::on_actionOpenTerminal_triggered() {
    TabPage* page = currentPage();
    if(page) {
        Application* app = static_cast<Application*>(qApp);
        app->openFolderInTerminal(page->path());
    }
}

void MainWindow::on_actionCreateLauncher_triggered() {
    TabPage* page = currentPage();
    if(page) {
        page->createShortcut();
    }
}

void MainWindow::on_actionCopyFullPath_triggered() {
    TabPage* page = currentPage();
    if(page) {
        auto paths = page->selectedFilePaths();
        if(paths.size() == 1) {
            QApplication::clipboard()->setText(QString::fromUtf8(paths.front().toString().get()), QClipboard::Clipboard);
        }
    }
}

void MainWindow::onShortcutNextTab() {
    int current = activeViewFrame_->getTabBar()->currentIndex();
    if(current < activeViewFrame_->getTabBar()->count() - 1) {
        activeViewFrame_->getTabBar()->setCurrentIndex(current + 1);
    }
    else {
        activeViewFrame_->getTabBar()->setCurrentIndex(0);
    }
}

void MainWindow::onShortcutPrevTab() {
    int current = activeViewFrame_->getTabBar()->currentIndex();
    if(current > 0) {
        activeViewFrame_->getTabBar()->setCurrentIndex(current - 1);
    }
    else {
        activeViewFrame_->getTabBar()->setCurrentIndex(activeViewFrame_->getTabBar()->count() - 1);
    }
}

// Switch to nth tab when Alt+n or Ctrl+n is pressed
void MainWindow::onShortcutJumpToTab() {
    QShortcut* shortcut = reinterpret_cast<QShortcut*>(sender());
    QKeySequence seq = shortcut->key();
    QKeyCombination keyComb = seq[0];
    Qt::Key keyValue = keyComb.key();

    int index;
    if(keyValue == '0') {
        index = 9;
    }
    else {
        index = keyValue - '1';
    }
    if(index < activeViewFrame_->getTabBar()->count()) {
        activeViewFrame_->getTabBar()->setCurrentIndex(index);
    }
}

void MainWindow::on_actionCleanPerFolderConfig_triggered() {
    QMessageBox::StandardButton r = QMessageBox::question(this,
                                    tr("Cleaning Folder Settings"),
                                    tr("Do you want to remove settings of nonexistent folders?\nThey might be useful if those folders are created again."),
                                    QMessageBox::Yes | QMessageBox::No,
                                    QMessageBox::No);
    if(r == QMessageBox::Yes) {
        Application* app = static_cast<Application*>(qApp);
        app->cleanPerFolderConfig();
    }
}

void MainWindow::openFolderAndSelectFiles(const Fm::FilePathList& files, bool inNewTab) {
    if(!files.empty()) {
        if(auto path = files.front().parent()) {
            if(!inNewTab) {
                auto win = new MainWindow(path);
                win->show();
                if(auto page = win->currentPage()) {
                    page->setFilesToSelect(files);
                }
            }
            else {
                TabPage* newPage = new TabPage(this);
                addTabWithPage(newPage, activeViewFrame_, std::move(path));
                newPage->setFilesToSelect(files);
            }
        }
    }
}
}
