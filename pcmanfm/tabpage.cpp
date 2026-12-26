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


#include "tabpage.h"
#include "explorerlibraries.h"
#include "explorerquickaccess.h"
#include "explorerbounded.h"
#include <sys/stat.h>
#include <unistd.h>
#include <atomic>
#include "startupguard.h"
#include "explorercontent.h"
#include <QHeaderView>
#include <QTreeView>
#include "launcher.h"
#include "mainwindow.h"
#include "explorercomputerpage.h"
#include "explorertypeahead.h"
#include "explorerhomepage.h"
#include "explorerhomestore.h"
#include "explorerfolderviews.h"
#include "explorerproperties.h"
#include "explorerneterrors.h"
#include "exploreraddressicon.h"
#include <libfm-qt6/core/bookmarks.h>
#include "explorerstyle_nav.h"
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/mountoperation.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <libfm-qt6/cachedfoldermodel.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/utilities.h>
#include <QApplication>
#include <QCursor>
#include <QMessageBox>
#include <QPointer>
#include <QScrollBar>
#include <QToolButton>
#include <QLabel>
#include <QToolTip>
#include <QDir>
#include "settings.h"
#include "application.h"
#include "desktopentrydialog.h"
#include <QTimer>
#include "explorermemtrim.h"
#include "explorersearchmodel.h"
#include <QDebug>
#include <memory>
#include <utility>

using namespace Fm;

namespace PCManFM {

bool ProxyFilter::filterAcceptsRow(const Fm::ProxyFolderModel* model, const std::shared_ptr<const Fm::FileInfo>& info) const {
    if(!model || !info) {
        return true;
    }
    QString baseName = fullName_ && !info->name().empty() ? QString::fromStdString(info->name())
                                                          : info->displayName();
    if(!filterStr_.isEmpty() && !baseName.contains(filterStr_, Qt::CaseInsensitive)) {
        return false;
    }
    return true;
}

//==================================================

FilterEdit::FilterEdit(QWidget* parent) : QLineEdit(parent) {
    setClearButtonEnabled(true);
    if(QToolButton *clearButton = findChild<QToolButton*>()) {
        clearButton->setToolTip(tr("Clear text (Ctrl+K or Esc)"));
    }
}

void FilterEdit::keyPressEvent(QKeyEvent* event) {
    // since two views can be shown in the split mode, Ctrl+K can't be
    // used as a QShortcut but can come here for clearing the text
    if(event->modifiers() == Qt::ControlModifier && event->key() == Qt::Key_K) {
        clear();
    }
    QLineEdit::keyPressEvent(event);
}

FilterBar::FilterBar(QWidget* parent) : QWidget(parent) {
    QHBoxLayout* HLayout = new QHBoxLayout(this);
    HLayout->setSpacing(5);
    filterEdit_ = new FilterEdit();
    QLabel *label = new QLabel(tr("Filter:"));
    HLayout->addWidget(label);
    HLayout->addWidget(filterEdit_);
    connect(filterEdit_, &QLineEdit::textChanged, this, &FilterBar::textChanged);
    connect(filterEdit_, &FilterEdit::lostFocus, this, &FilterBar::lostFocus);
}

//==================================================

TabPage::TabPage(QWidget* parent):
    QWidget(parent),
    folderView_{nullptr},
    folderModel_{nullptr},
    proxyModel_{nullptr},
    proxyFilter_{nullptr},
    verticalLayout{nullptr},
    overrideCursor_(false),
    selectionTimer_(nullptr),
    filterBar_(nullptr),
    changingDir_(false) {

    Settings& settings = static_cast<Application*>(qApp)->settings();

    // create proxy folder model to do item filtering
    proxyModel_ = new ExplorerFolderProxy();
    proxyModel_->setShowHidden(settings.showHidden());
    proxyModel_->setBackupAsHidden(settings.backupAsHidden());
    proxyModel_->setShowThumbnails(settings.showThumbnails());
    connect(proxyModel_, &ProxyFolderModel::sortFilterChanged, this, [this] {
        QToolTip::showText(QPoint(), QString()); // remove the tooltip, if any
        if(!changingDir_ && !searchActive()) {   // a column clicked in the search results is not this folder's sort
            saveFolderSorting();
            Q_EMIT sortFilterChanged();
        }
    });

    // p21: a column filter changes what is shown, not the folder's sort: only the counts follow (the selection is kept by the header's arrows)
    connect(static_cast<ExplorerFolderProxy*>(proxyModel_), &ExplorerFolderProxy::columnFilterChanged, this, &TabPage::onColumnFilterChanged);

    verticalLayout = new QVBoxLayout(this);
    verticalLayout->setContentsMargins(0, 0, 0, 0);
    verticalLayout->setSpacing(0);

    folderView_ = new View(explorerViewModeSpec(settings.folderViewDefault().mode.constData())->libfmMode, this);
    connect(folderView_, &View::zoomWheel, this, &TabPage::onZoomWheel);
    folderView_->setMargins(settings.folderViewCellMargins());
    folderView_->setShadowHidden(settings.shadowHidden());
    // newView->setColumnWidth(Fm::FolderModel::ColumnName, 200);
    connect(folderView_, &View::selChanged, this, &TabPage::onSelChanged);
    connect(folderView_, &View::clickedBack, this, &TabPage::backwardRequested);
    connect(folderView_, &View::clickedForward, this, &TabPage::forwardRequested);

    // customization of columns of detailed list view
    folderView_->setCustomColumnWidths(settings.getCustomColumnWidths());
    folderView_->setHiddenColumns(settings.getHiddenColumns());
    connect(folderView_, &View::columnResizedByUser, this, [this, &settings]() {
        settings.setCustomColumnWidths(folderView_->getCustomColumnWidths());
    });
    connect(folderView_, &View::columnHiddenByUser, this, [this, &settings]() {
        settings.setHiddenColumns(folderView_->getHiddenColumns());
    });
    // Wave 26: remember what the user did to the columns (per folder + default); the hide toggle is fixed up by bindDetailsHeader()
    connect(folderView_, &View::columnResizedByUser, this, [this] { recordDetailsColumns(); });
    loadBaseColumns();

    proxyFilter_ = new ProxyFilter();
    proxyModel_->addFilter(proxyFilter_);

    // FIXME: this is very dirty
    folderView_->setModel(proxyModel_);
    verticalLayout->addWidget(folderView_);

    folderView_->childView()->installEventFilter(this);
    if(settings.noItemTooltip()) {
        folderView_->childView()->viewport()->installEventFilter(this);
    }

    // filter-bar and its settings
    filterBar_ = new FilterBar();
    verticalLayout->addWidget(filterBar_);
    if(!settings.showFilter()){
        transientFilterBar(true);
    }
    connect(filterBar_, &FilterBar::textChanged, this, &TabPage::onFilterStringChanged);
}

TabPage::~TabPage() {
    if(search_) {   // p12: the session (a child, destroyed after this body) cancels its search without calling back into this page
        search_->disconnect(this);
        search_->stop();
    }
    freeFolder();
    ExplorerMemTrim::noteTabClosed();   // w28 (A2): one coalesced malloc_trim after the tab's memory is released
    if(proxyFilter_) {
        delete proxyFilter_;
    }
    if(proxyModel_) {
        delete proxyModel_;
    }
    delete emptyModel_;
    if(folderModel_) {
        disconnect(folderModel_, &Fm::FolderModel::fileSizeChanged, this, &TabPage::onFileSizeChanged);
        disconnect(folderModel_, &Fm::FolderModel::filesAdded, this, &TabPage::onFilesAdded);
        folderModel_->unref();
    }

    if(overrideCursor_) {
        QApplication::restoreOverrideCursor(); // remove busy cursor
    }
}

void TabPage::transientFilterBar(bool transient) {
    if(filterBar_) {
        filterBar_->clear();
        if(transient) {
            filterBar_->hide();
            connect(filterBar_, &FilterBar::lostFocus, this, &TabPage::onLosingFilterBarFocus);
        }
        else {
            filterBar_->show();
            disconnect(filterBar_, &FilterBar::lostFocus, this, &TabPage::onLosingFilterBarFocus);
        }
    }
}

void TabPage::onLosingFilterBarFocus() {
    // hide the empty transient filter-bar when it loses focus
    if(getFilterStr().isEmpty()) {
        filterBar_->hide();
    }
}

void TabPage::showFilterBar() {
    if(filterBar_) {
        filterBar_->show();
        if(isVisibleTo(this)) { // the page itself may be in an inactive tab
            filterBar_->focusBar();
        }
    }
}

bool TabPage::eventFilter(QObject* watched, QEvent* event) {
    if(watched == folderView_->childView() && event->type() == QEvent::KeyPress) {
        QToolTip::showText(QPoint(), QString()); // remove the tooltip, if any
        if(QKeyEvent* ke = static_cast<QKeyEvent*>(event)) {
            // Backspace goes up one folder (the signal is used in MainWindow); non-autorepeated only
            if(ke->key() == Qt::Key_Backspace && ke->modifiers() == Qt::NoModifier) {
                if(!ke->isAutoRepeat() || static_cast<Application*>(qApp)->settings().showFilter()) {
                    Q_EMIT backspacePressed();
                }
            }
            else if(typeAheadKey(ke)) {
                return true;   // Qt's own keyboardSearch must not run as well
            }
        }
    }
    else if (watched == folderView_->childView()->viewport() && event->type() == QEvent::ToolTip) {
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

// Typing a character in the file list moves to the item whose name starts with it (explorertypeahead.h); it no longer opens the filter bar,
// which the "Show/Focus Filter Bar" menu item and the permanent filter bar still provide. Returns true when the key was taken.
bool TabPage::typeAheadKey(QKeyEvent* ke) {
    QAbstractItemView* view = folderView_->childView();
    if(!view || !view->model()) {
        return false;
    }
    if(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) {
        return false;   // shortcuts
    }
    const QString text = ke->text();
    if(text.isEmpty() || !text.at(0).isPrint()) {
        return false;   // arrows, Enter, Delete, F-keys...
    }
    // an open inline rename editor (a child of the viewport) keeps its keys: nothing is searched, and Qt's own keyboardSearch must not run either
    if(view->viewport()->findChild<QLineEdit*>() || view->viewport()->findChild<QAbstractScrollArea*>()) {
        return true;
    }
    if(!typeAheadClock_.isValid()) {
        typeAheadClock_.start();
    }
    const qint64 now = typeAheadClock_.elapsed();
    if(text == QLatin1String(" ") && !typeAhead_.active(now)) {
        return false;   // Space alone keeps its job in the view (select the current item); inside a search it is a character of the prefix
    }
    QAbstractItemModel* model = view->model();
    const QModelIndex current = view->currentIndex();
    const int row = typeAhead_.type(text, now, model->rowCount(), [model](int r) {
        return model->index(r, 0).data(Qt::DisplayRole).toString();
    }, current.isValid() ? current.row() : -1);
    if(row >= 0) {
        const QModelIndex idx = model->index(row, 0);
        view->setCurrentIndex(idx);   // clears the old selection and selects the item
        view->scrollTo(idx, QAbstractItemView::EnsureVisible);
    }
    return true;
}

void TabPage::onFilterStringChanged(QString str) {
    if(filterBar_ && str != getFilterStr()) {
        QToolTip::showText(QPoint(), QString()); // remove the tooltip, if any

        bool transientFilterBar = !static_cast<Application*>(qApp)->settings().showFilter();

        setFilterStr(str);

        // Because the filter string may be typed inside the view, we should wait for Qt
        // to select an item before deciding about the selection in applyFilter().
        // Therefore, we use a single-shot timer to apply the filter.
        QTimer::singleShot(0, folderView_, [this] {
            applyFilter();
        });

        // show/hide the transient filter-bar appropriately
        if(transientFilterBar) {
            if(filterBar_->isVisibleTo(this)) { // the page itself may be in an inactive tab
                if(str.isEmpty()) {
                    // focus the view BEFORE hiding the filter-bar to avoid redundant "FocusIn" events;
                    // otherwise, another widget inside the main window might gain focus immediately
                    // after the filter-bar is hidden and only after that, the view will be focused.
                    folderView()->childView()->setFocus();
                    filterBar_->hide();
                }
            }
            else if(!str.isEmpty()) {
                filterBar_->show();
            }
        }
    }
}

void TabPage::freeFolder() {
    if(folder_) {
        if(folderModel_) ExplorerMemTrim::noteFolderLeft(folderModel_->rowCount());   // w28 (A2): the big folder's memory goes back to the system once it is freed
        if(folderSettings_.isCustomized()) {
            // save custom view settings for this folder
            static_cast<Application*>(qApp)->settings().saveFolderSettings(folder_->path(), folderSettings_);
        }
        disconnect(folder_.get(), nullptr, this, nullptr); // disconnect from all signals
        folder_ = nullptr;
        filesToTrust_.clear();
    }
}

void TabPage::onFolderStartLoading() {
    if(folderModel_){
        disconnect(folderModel_, &Fm::FolderModel::filesAdded, this, &TabPage::onFilesAdded);
    }
    if(!overrideCursor_) {
        // FIXME: sometimes FmFolder of libfm generates unpaired "start-loading" and
        // "finish-loading" signals of uncertain reasons. This should be a bug in libfm.
        // Until it's fixed in libfm, we need to workaround the problem here, not to
        // override the cursor twice.
        QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));
        overrideCursor_ = true;
    }
#if 0
#if FM_CHECK_VERSION(1, 0, 2) && 0 // disabled
    if(fm_folder_is_incremental(_folder)) {
        /* create a model for the folder and set it to the view
           it is delayed for non-incremental folders since adding rows into
           model is much faster without handlers connected to its signals */
        FmFolderModel* model = fm_folder_model_new(folder, FALSE);
        fm_folder_view_set_model(fv, model);
        fm_folder_model_set_sort(model, app_config->sort_by,
                                 (app_config->sort_type == GTK_SORT_ASCENDING) ?
                                 FM_SORT_ASCENDING : FM_SORT_DESCENDING);
        g_object_unref(model);
    }
    else
#endif
        fm_folder_view_set_model(fv, nullptr);
#endif
}

void TabPage::onUiUpdated() {
    bool scrolled = false;
    // if there are files to select, select them
    if(!filesToSelect_.empty()) {
        Fm::FileInfoList infos;
        for(const auto& file : filesToSelect_) {
            if(auto info = proxyModel_->fileInfoFromPath(file)) {
                infos.push_back(info);
            }
        }
        filesToSelect_.clear();
        if(folderView_->selectFiles(infos)) {
            scrolled = true; // scrolling is done by FolderView::selectFiles()
            QModelIndexList indexes = folderView_->selectionModel()->selectedIndexes();
            if(!indexes.isEmpty()) {
                folderView_->selectionModel()->setCurrentIndex(indexes.first(), QItemSelectionModel::NoUpdate);
            }
        }
    }
    // if the current folder is the parent folder of the last browsed folder,
    // select the folder item in current view.
    if(!scrolled && lastFolderPath_ && lastFolderPath_.parent() == path()) {
        QModelIndex index = folderView_->indexFromFolderPath(lastFolderPath_);
        if(index.isValid()) {
            folderView_->childView()->scrollTo(index, QAbstractItemView::EnsureVisible);
            folderView_->childView()->setCurrentIndex(index);
            scrolled = true;
        }
    }
    if(!scrolled) {
        // set the first item as current
        QModelIndex firstIndx = proxyModel_->index(0, 0);
        if (firstIndx.isValid()) {
            folderView_->selectionModel()->setCurrentIndex(firstIndx, QItemSelectionModel::NoUpdate);
        }
        // scroll to recorded position
        folderView_->childView()->verticalScrollBar()->setValue(browseHistory().currentScrollPos());
    }

    if(folderModel_) {
        // update selection statusbar info when needed
        connect(folderModel_, &Fm::FolderModel::fileSizeChanged, this, &TabPage::onFileSizeChanged);
        // get ready to select files that may be added later
        connect(folderModel_, &Fm::FolderModel::filesAdded, this, &TabPage::onFilesAdded);
    }

    // in the single-click mode, set the cursor shape of the view to a pointing hand
    // only if there is an item under it
    if(folderView_->style()->styleHint(QStyle::SH_ItemView_ActivateItemOnSingleClick)) {
        QTimer::singleShot(0, folderView_, [this] {
            QPoint pos = folderView_->childView()->mapFromGlobal(QCursor::pos());
            QModelIndex index = folderView_->childView()->indexAt(pos);
            if(index.isValid()) {
                folderView_->setCursor(Qt::PointingHandCursor);
            }
            else {
                folderView_->setCursor(Qt::ArrowCursor);
            }
        });
    }
}

void TabPage::onFileSizeChanged(const QModelIndex& index) {
    if(folderView_->hasSelection()) {
        QModelIndexList indexes = folderView_->selectionModel()->selectedIndexes();
        if(indexes.contains(proxyModel_->mapFromSource(index))) {
            onSelChanged();
        }
    }
}

// slot
void TabPage::onFilesAdded(Fm::FileInfoList files) {
    if(static_cast<Application*>(qApp)->settings().selectNewFiles()) {
        if(!selectionTimer_) {
            selectionTimer_ = new QTimer (this);
            selectionTimer_->setSingleShot(true);
            if(folderView_->selectFiles(files, false)) {
                selectionTimer_->start(200);
            }
        }
        else if(folderView_->selectFiles(files, selectionTimer_->isActive())) {
            selectionTimer_->start(200);
        }
    }
    else if (!folderView_->selectionModel()->currentIndex().isValid()) {
        // set the first item as current if there is no current item
        QModelIndex firstIndx = proxyModel_->index(0, 0);
        if (firstIndx.isValid()) {
            folderView_->selectionModel()->setCurrentIndex(firstIndx, QItemSelectionModel::NoUpdate);
        }
    }

    // trust the files that are added by createShortcut()
    if(!filesToTrust_.isEmpty()) {
        for(const auto& file : files) {
            const QString fileName = QString::fromStdString(file->name());
            if(filesToTrust_.contains(fileName)) {
                file->setTrustable(true);
                filesToTrust_.removeAll(fileName);
                if(filesToTrust_.isEmpty()) {
                    break;
                }
            }
        }
    }
}

void TabPage::localizeTitle(const Fm::FilePath& path) {
    // force localization on some locations (FIXME: localize them in libfm-qt?)
    if(!path.isNative()) {
        if(path.hasUriScheme("search")) {
            title_ = tr("Search Results");
        }
        else if(strcmp(path.toString().get(), "menu://applications/") == 0) {
            title_ = tr("Applications");
        }
        else if(!path.hasParent()) {
            if(path.hasUriScheme("computer")) {
                title_ = tr("Computer");
            }
            else if(path.hasUriScheme("network")) {
                title_ = tr("Network");
            }
            else if(path.hasUriScheme("trash")) {
                title_ = tr("Trash");
            }
        }
    }
    else if(QString::fromUtf8(path.toString().get()) == ExplorerLibraries::path(ExplorerLibraries::Desktop)) {
        title_ = tr("Desktop");
    }
    else {
        // a library moved to a folder of another name keeps its own name
        const QString local = QString::fromUtf8(path.toString().get());
        for(const ExplorerLibraries::Id id : ExplorerLibraries::instance()->state().order) {
            if(ExplorerLibraries::isCustomPath(id) && local == ExplorerLibraries::path(id)) {
                title_ = ExplorerLibraries::name(id);
                break;
            }
        }
    }
}

void TabPage::refreshTitle() {
    if(!folder_) return;   // the virtual pages (This PC, Home) are no library
    if(const auto fi = folder_->info()) {
        title_ = fi->displayName();
        localizeTitle(folder_->path());
        Q_EMIT titleChanged();
    }
}

void TabPage::onFolderFinishLoading() {
    if(restorePending_) {
        restorePending_ = false;
        if(folder_ && (!folder_->isValid() || loadFailed_) && restorePath_) {
            // C05: the folder could not be loaded at all; go back to where we were
            loadFailed_ = true;
            const quint64 generation = navGeneration_;
            QTimer::singleShot(0, this, [this, generation] {
                if(generation != navGeneration_) {
                    return; // the user/app already navigated elsewhere: do not override it
                }
                const Fm::FilePath previous = restorePath_;
                const Fm::BrowseHistory history = restoreHistory_;
                chdir(previous, false);
                history_ = history;
                Q_EMIT previousFolderRestored();
            });
        }
    }
    auto fi = folder_->info();
    if(fi) { // if loading of the folder fails, it's possible that we don't have FmFileInfo.
        title_ = fi->displayName();
        localizeTitle(folder_->path());
        Q_EMIT titleChanged();
    }

    folder_->queryFilesystemInfo(); // FIXME: is this needed?
#if 0
    FmFolderView* fv = folder_view;
    const FmNavHistoryItem* item;
    GtkScrolledWindow* scroll = GTK_SCROLLED_WINDOW(fv);

    /* Note: most of the time, we delay the creation of the
     * folder model and do it after the whole folder is loaded.
     * That is because adding rows into model is much faster when no handlers
     * are connected to its signals. So we detach the model from folder view
     * and create the model again when it's fully loaded.
     * This optimization, however, is not used for FmFolder objects
     * with incremental loading (search://) */
    if(fm_folder_view_get_model(fv) == nullptr) {
        /* create a model for the folder and set it to the view */
        FmFolderModel* model = fm_folder_model_new(folder, app_config->show_hidden);
        fm_folder_view_set_model(fv, model);
#if FM_CHECK_VERSION(1, 0, 2)
        /* since 1.0.2 sorting should be applied on model instead of view */
        fm_folder_model_set_sort(model, app_config->sort_by,
                                 (app_config->sort_type == GTK_SORT_ASCENDING) ?
                                 FM_SORT_ASCENDING : FM_SORT_DESCENDING);
#endif
        g_object_unref(model);
    }

#endif

    // update status text
    QString& text = statusText_[StatusTextNormal];
    text = formatStatusText();
    Q_EMIT statusChanged(StatusTextNormal, text);

    if(overrideCursor_) {
        QApplication::restoreOverrideCursor(); // remove busy cursor
        overrideCursor_ = false;
    }

    // After finishing loading the folder, the model is updated, but Qt delays the UI update
    // for performance reasons. Therefore at this point the UI is not up to date.
    // For example, the scrollbar ranges are not updated yet. We solve this by installing an Qt timeout handler.
    QTimer::singleShot(10, this, &TabPage::onUiUpdated);
}

ExplorerNetErrors::Presenter* TabPage::errorPresenter() {
    if(!errors_) {
        errors_ = new ExplorerNetErrors::Presenter(this);
    }
    return errors_;
}

void TabPage::noteTypedPath(const QString& text, const Fm::FilePath& path) {
    typedText_ = text;
    typedPath_ = path;
}

void TabPage::onFolderError(const Fm::GErrorPtr& err, Fm::Job::ErrorSeverity severity, Fm::Job::ErrorAction& response) {
    // L4: the GIO error is translated to the Windows boxes measured in the VM (explorerneterrors.h). `in` describes it; a failed mount below
    // replaces its domain / code with the mount's own (the real reason: host not found, refused, cancelled ...).
    ExplorerNetErrors::Input in;
    if(folder_) {
        auto& fpath = folder_->path();
        const auto scheme = fpath.uriScheme();
        in.scheme = scheme.get() ? QString::fromUtf8(scheme.get()).toLower() : QString();
        in.location = QString::fromUtf8(fpath.displayName().get());
        in.name = QString::fromUtf8(fpath.baseName().get());
        if(in.name.isEmpty()) {
            in.name = in.location;
        }
        if(typedPath_ && typedPath_ == fpath) {
            in.typedText = typedText_;
        }
    }
    in.domain = ExplorerNetErrors::domainOf(err.domain());
    in.code = err.code();
    in.message = err.message();
    if(err.domain() == G_IO_ERROR) {
        if(err.code() == G_IO_ERROR_NOT_MOUNTED && severity < Fm::Job::ErrorSeverity::CRITICAL) {
            auto& path = folder_->path();
            // WARNING: GVFS admin backend has a bug that tries to mount an admin path with
            // a double slash, like "admin://X", even when Admin is already mounted. The mount
            // is always completed successfully, so that it can cause an infinite loop here.
            // Since "admin" is already handled by canOpenAdmin(), it can be safely excluded
            // here, as a workaround.
            if(!path.hasUriScheme("admin")) {
                // L4: not interactive, so libfm does not open its own English "Error" box: the failure is reported below, in the Windows
                // wording. (The password / question dialogs are signals of the GIO operation and still work.)
                MountOperation* op = new MountOperation(false, this);
                struct Failure { bool set = false; quint32 domain = 0; int code = 0; QString message; };
                auto failure = std::make_shared<Failure>();
                connect(op, &MountOperation::finished, this, [failure](GError* e) {
                    if(e) {
                        failure->set = true;
                        failure->domain = e->domain;
                        failure->code = e->code;
                        failure->message = QString::fromUtf8(e->message);
                    }
                });
                op->mountEnclosingVolume(path);
                // B1b (documented limit): the mount may need user interaction (password
                // dialogs) while this slot runs inside the Folder's BlockingQueued error signal,
                // so the answer must be known on return and an event loop is still nested here.
                // Make it safe: never touch a destroyed tab or a folder that changed meanwhile.
                QPointer<TabPage> self(this);
                const quint64 generationBefore = navGeneration_;
                const bool mounted = op->wait();
                // compare the navigation generation, not a raw Folder pointer (reusable address)
                if(!self || self->navGeneration_ != generationBefore) {
                    response = Fm::Job::ErrorAction::CONTINUE;
                    return;
                }
                if(mounted) { // blocking event loop, wait for mount operation to finish.
                    // This will reload the folder, which generates a new "start-loading"
                    // signal, so we get more "start-loading" signals than "finish-loading"
                    // signals. FIXME: This is a bug of libfm.
                    // Because the two signals are not correctly paired, we need to
                    // remove busy cursor here since "finish-loading" is not emitted.
                    QApplication::restoreOverrideCursor(); // remove busy cursor
                    overrideCursor_ = false;
                    response = Fm::Job::ErrorAction::RETRY;
                    return;
                }
                if(failure->set) {
                    in.domain = ExplorerNetErrors::domainOf(failure->domain);
                    in.code = failure->code;
                    in.message = failure->message;
                }
                else {
                    // no error: the user cancelled the password / question dialog; that is an answer, not a failure to report
                    in.domain = ExplorerNetErrors::Domain::Gio;
                    in.code = G_IO_ERROR_CANCELLED;
                }
            }
        }
    }
    if(folder_ // the tab may have been closed when waiting for the mount operation above
       && severity >= Fm::Job::ErrorSeverity::MODERATE) {
        /* Only show more severe errors to the users and
         * ignore milder errors. Otherwise too many error
         * message boxes can be annoying.
         * This fixes bug #3411298- Show "Permission denied" when switching to super user mode.
         * https://sourceforge.net/tracker/?func=detail&aid=3411298&group_id=156956&atid=801864
         * */

        // D-04: never nest an event loop here (this runs inside job/D-Bus driven code): the box is non-modal, ONE per tab (a newer error
        // replaces the open one, the same error is not shown twice), and its wording is the session language's: GIO's own message ("Error
        // opening directory '...': ...") is English even in a pt-BR session and stays only as the detail of a box without a Windows equivalent.
        const Fm::FilePath failing = folder_->path();
        QPointer<TabPage> self(this);
        const ExplorerNetErrors::BoxSpec spec = errorPresenter()->report(in, [self, failing] {
            // "Tentar novamente": open the same folder again (the tab is back on the previous one after the failure)
            if(self && (!self->folder_ || self->folder_->path() != failing)) {
                self->chdir(failing, true);
            }
        });
        qDebug() << "folder error" << ExplorerNetErrors::kindName(spec.kind) << in.code << in.message;
        typedText_.clear();
        typedPath_ = Fm::FilePath();
        if(spec.failsNavigation || spec.kind == ExplorerNetErrors::Kind::None) {
            loadFailed_ = true; // finish-loading follows: the C05 restore puts the tab back where it came from
        }
    }
    response = Fm::Job::ErrorAction::CONTINUE;
}

void TabPage::onFolderFsInfo() {
    guint64 free, total;
    QString& msg = statusText_[StatusTextFSInfo];
    if(folder_->getFilesystemInfo(&total, &free)) {
        msg = tr("Free space: %1 (Total: %2)")
              .arg(formatFileSize(free, fm_config->si_unit),
                   formatFileSize(total, fm_config->si_unit));
    }
    else {
        msg.clear();
    }
    Q_EMIT statusChanged(StatusTextFSInfo, msg);
}

QString TabPage::formatStatusText() {
    if(proxyModel_ && folder_) {
        // FIXME: this is very inefficient
        auto files = folder_->files();
        int total_files = files.size();
        int shown_files = proxyModel_->rowCount();
        int hidden_files = total_files - shown_files;
        Q_UNUSED(hidden_files); // Windows shows only the visible item count
        QString text = explorerStatusTotalText(shown_files);
        return text;
    }
    return QString();
}

namespace {
// Debugging 4: where a tab goes when the folder it shows is gone: the nearest ancestor that still exists (the parent, else the one above it, up to the
// root), like the Windows 11 Explorer, never "close the tab". A NATIVE ancestor is checked with a stat() off the GUI thread and bounded (a dead network
// mount above the folder must not freeze the window: a silent ancestor counts as missing); other schemes cannot be probed cheaply, the parent is used as is.
// Nothing at all (no native ancestor answered): the home folder.
Fm::FilePath nearestExistingAncestor(const Fm::FilePath& gone) {
    Fm::FilePath candidate = gone ? gone.parent() : Fm::FilePath();
    if(!gone || !gone.isNative()) {
        return candidate ? candidate : Fm::FilePath::homeDir();
    }
    constexpr int kChunk = 8;          // ancestors asked at once: the nearest one almost always answers, a deep tree needs a few rounds
    constexpr int kBudgetMs = 400;
    while(candidate) {
        std::vector<Fm::FilePath> chunk;
        QStringList names;
        for(Fm::FilePath p = candidate; p && int(chunk.size()) < kChunk; p = p.parent()) {
            chunk.push_back(p);
            names << QString::fromUtf8(p.localPath().get());
        }
        std::vector<char> found;
        StartupGuard::unresponsiveNativePaths(names, kBudgetMs, nullptr, &found);
        for(size_t i = 0; i < chunk.size(); ++i) {
            if(found[i]) {
                return chunk[i];
            }
        }
        candidate = chunk.back().parent();
    }
    return Fm::FilePath::homeDir();
}
}  // namespace

void TabPage::onFolderRemoved() {
    // The folder we're showing was removed from outside (another program, a terminal). The Windows 11 Explorer keeps the window and goes to the
    // nearest ancestor that still exists; it never closes the tab (with one tab that was the whole window, and with it the application): the
    // "close the tab" choice of Preferences is for the UNMOUNT of a removable medium (onFolderUnmount), not for this. Several tabs behave alike:
    // each goes up on its own signal.
    qDebug("folder removed");
    if(!folder_) {
        return;
    }
    const Fm::FilePath gone = folder_->path();
    const quint64 generation = navGeneration_;
    // NOTE: not inside this GObject signal handler (the folder is freed by the chdir); when idle works, like the old deleteLater() did.
    QTimer::singleShot(0, this, [this, gone, generation] {
        if(navGeneration_ != generation) {
            return;   // the user already went somewhere else (or the tab left the folder some other way)
        }
        chdir(nearestExistingAncestor(gone));
        // chdir clears the temporary view choice and applies the destination's settings.
        Q_EMIT folderRemovalFallbackFinished();
    });
}

void TabPage::onFolderUnmount() {
    // the folder we're showing is unmounted, destroy the widget
    qDebug("folder unmount");
    // B1b: whatever deferred/nested work was started for this folder (the NOT_MOUNTED mount wait in
    // onFolderError, a pending C05 restore) is stale now: it must not act on the unmounted folder.
    ++navGeneration_;
    // NOTE: We cannot delete the page or change its directory here
    // because unmounting might be done from places view, in which case,
    // the mount operation is a child of the places view and should be
    // finished before doing anything else.
    if(static_cast<Application*>(qApp)->settings().closeOnUnmount()) {
        freeFolder();
    }
    else if (folder_) {
        // the folder shouldn't be freed here because the dir will be changed by
        // the slot of MainWindow but it should be disconnected from all signals
        disconnect(folder_.get(), nullptr, this, nullptr);
    }
    Q_EMIT folderUnmounted();
}

void TabPage::onFolderContentChanged() {
    /* update status text */
    statusText_[StatusTextNormal] = formatStatusText();
    Q_EMIT statusChanged(StatusTextNormal, statusText_[StatusTextNormal]);
}

QString TabPage::pathName() {
    // auto disp_path = path().displayName();
    // FIXME: displayName() returns invalid path sometimes.
    auto disp_path = path().toString();
    return QString::fromUtf8(disp_path.get());
}

bool TabPage::libraryAnswers(const Fm::FilePath& target) {
    const QString local = QString::fromUtf8(target.localPath().get());
    // it has just answered (below): asking again could be just as slow, and so for ever
    const bool justAnswered = answeredLibrary_ == target;
    answeredLibrary_ = Fm::FilePath();
    if(justAnswered || !ExplorerLibraries::isChosenFolder(local)) return true;
    struct Probe { std::atomic<bool> answered{false}, late{false}; };
    const auto probe = std::make_shared<Probe>();
    const QByteArray encoded = QFile::encodeName(local);
    const QPointer<TabPage> self(this);
    const auto generation = std::make_shared<quint64>(0);   // GUI thread only
    const auto ask = [probe, self, generation, encoded, target] {
#ifdef EXPLORER_TEST_HOOKS
        if(const int ms = explorerProbeDelayForTests()) ::usleep(useconds_t(ms) * 1000);
#endif
        struct stat st {};
        ::stat(encoded.constData(), &st);
        probe->answered = true;
        // a slow disk (spinning up): the folder is opened when it answers, unless the tab went elsewhere meanwhile
        if(probe->late) QMetaObject::invokeMethod(qApp, [self, generation, target] {
            if(!self || self->navGeneration_ != *generation) return;
            self->answeredLibrary_ = target;   // the window opens it on the next turn of the loop
            Q_EMIT self->computerOpenRequested(target, 0);
        }, Qt::QueuedConnection);
    };
    if(explorerRunBounded(ask, 200)) return true;
    probe->late = true;
    if(probe->answered) return true;
    if(!path().isValid()) chdir(Fm::FilePath::fromUri("computer:///"), true);   // a brand new tab must still show something
    *generation = navGeneration_;   // going anywhere else from here drops the late answer
    QTimer::singleShot(3000, this, [this, probe, generation, local] {
        if(!probe->answered && navGeneration_ == *generation) explorerShowNotAnswering(local, window());
    });
    return false;
}

void TabPage::chdir(Fm::FilePath newPath, bool addHistory) {
    // qDebug() << "TABPAGE CHDIR:" << newPath.toString().get();
    // Review 2: menu://applications/ is built with menu_cache_lookup_sync, which aborts the whole
    // process when menu-cached is missing. Refuse the navigation (non-blocking message).
    if(Launcher::isMenuCachePath(newPath) && !Launcher::appChooserAvailable()) {
        Launcher::showMenuUnavailableMessage(window());
        if(folder_) {
            return;
        }
        newPath = Fm::FilePath::homeDir(); // a brand new tab must still get a folder
    }
    // Opening a folder waits on it (libfm watches it from this thread): a library the user chose may sit on a mount that never answers
    if(newPath && newPath.isNative() && newPath != path() && !libraryAnswers(newPath)) return;
    if(filterBar_){
        filterBar_->clear();
    }
    if(search_ && !search_->text().isEmpty()) search_->setText(QString(), newPath, false);   // another folder: the search ends (as in Explorer)
    const bool toComputer = ExplorerComputerPage::isComputerPath(newPath);
    if(computerActive_ && toComputer) {
        return; // already on This PC
    }
    const bool toHome = ExplorerHomePage::isHomePath(newPath);
    if(homeActive_ && toHome) {
        return; // already on Home
    }
    if(folder_) {
        // we're already in the specified dir
        if(newPath == folder_->path()) {
            return;
        }

        if (newPath.hasUriScheme("admin") && !canOpenAdmin()) {
            return; // see canOpenAdmin() for a thorough explanation
        }
    }
    // L4: the folder being left never loaded (it failed, or the user typed another path while it was still loading): the previous folder to go
    // back to stays the last one that did, and the failed one leaves no entry in the history (typing several wrong paths in a row).
    const bool leavingAFailure = addHistory && folder_ && restorePath_ && (loadFailed_ || restorePending_);
    // Only a real navigation invalidates a pending restore (the early returns above must not).
    restorePending_ = false;
    loadFailed_ = false;
    if(typedPath_ && typedPath_ != newPath) {
        typedText_.clear(); // the typed text belongs to the navigation it was typed for
        typedPath_ = Fm::FilePath();
    }
    ++navGeneration_;
    answeredLibrary_ = Fm::FilePath();
    clearExplorerViewMode();
    if(computerActive_) {
        // leaving This PC: same bookkeeping as leaving a folder (the scroll position goes to the history item)
        statusText_[StatusTextSelectedFiles] = QString();
        lastFolderPath_ = computerPath_;
        restorePending_ = addHistory;
        if(restorePending_) {
            restorePath_ = computerPath_;
            restoreHistory_ = history_;
        }
        if(addHistory) {
            history_.currentItem().setScrollPos(scrollValue());
        }
        leaveComputer();
    }
    if(homeActive_) {
        // leaving Home: same bookkeeping as leaving This PC
        statusText_[StatusTextSelectedFiles] = QString();
        lastFolderPath_ = homePath_;
        restorePending_ = addHistory;
        if(restorePending_) {
            restorePath_ = homePath_;
            restoreHistory_ = history_;
        }
        if(addHistory) {
            history_.currentItem().setScrollPos(scrollValue());
        }
        leaveHome();
    }
    if(folder_) {

        // reset the status selected text
        statusText_[StatusTextSelectedFiles] = QString();

        // remember the previous folder path that we have browsed.
        lastFolderPath_ = folder_->path();

        // p21: its column filter stays with its entry of the history
        if(const auto filters = static_cast<ExplorerFolderProxy*>(proxyModel_)->columnFilters(); shownEntry_ >= 0) {
            if(filters.isEmpty()) historyFilters_.remove(shownEntry_);
            else historyFilters_.insert(shownEntry_, {folder_->path(), filters});
        }
        shownEntry_ = -1;

        // C05: remember how to undo this navigation if the new folder fails to load
        if(leavingAFailure) {
            history_ = restoreHistory_;   // restorePath_ / restoreHistory_ are those of the last folder that loaded
            restorePending_ = true;
        }
        else {
            restorePending_ = addHistory && folder_->isValid();
            if(restorePending_) {
                restorePath_ = folder_->path();
                restoreHistory_ = history_;
            }
        }

        if(addHistory && !leavingAFailure) {
            // store current scroll pos in the browse history
            BrowseHistoryItem& item = history_.currentItem();
            item.setScrollPos(scrollValue());
        }

        // free the previous model
        if(folderModel_) {
            ExplorerMemTrim::noteFolderLeft(folderModel_->rowCount());   // w28 (A2): a big folder is left: give its memory back after it is freed
            disconnect(folderModel_, &Fm::FolderModel::fileSizeChanged, this, &TabPage::onFileSizeChanged);
            disconnect(folderModel_, &Fm::FolderModel::filesAdded, this, &TabPage::onFilesAdded);
            proxyModel_->setSourceModel(nullptr);
            folderModel_->unref(); // unref the cached model
            folderModel_ = nullptr;
        }

        freeFolder();
    }

    if(toComputer) {
        // This PC: no Fm::Folder, no libfm model; the page reads the volumes through GIO
        restorePending_ = false;
        computerPath_ = newPath;
        title_ = tr("Este Computador");
        if(addHistory) {
            addToHistory(newPath);
        }
        enterComputer(newPath);
        Q_EMIT titleChanged();
        // a new tab chdirs from its constructor, before the window connects titleChanged: repeat it once the event loop runs
        QTimer::singleShot(0, this, [this] { if(computerActive_) Q_EMIT titleChanged(); });
        if(!addHistory && history_.size() > 0) {
            const int pos = history_.currentItem().scrollPos();
            QTimer::singleShot(0, computerPage_, [page = QPointer<ExplorerComputerPage>(computerPage_), pos] {
                if(page) page->verticalScrollBar()->setValue(pos);
            });
        }
        return;
    }

    if(toHome) {
        // Home: no Fm::Folder, no libfm model; the page reads its own lists (never the disk on the GUI thread)
        restorePending_ = false;
        homePath_ = newPath;
        title_ = tr("Início");
        if(addHistory) {
            addToHistory(newPath);
        }
        enterHome();
        Q_EMIT titleChanged();
        QTimer::singleShot(0, this, [this] { if(homeActive_) Q_EMIT titleChanged(); });   // a new tab chdirs before the window connects titleChanged
        if(!addHistory && history_.size() > 0) {
            const int pos = history_.currentItem().scrollPos();
            QTimer::singleShot(0, homePage_, [page = QPointer<ExplorerHomePage>(homePage_), pos] { if(page) page->verticalScrollBar()->setValue(pos); });
        }
        return;
    }

    changingDir_ = true;

    // remove the tooltip, if any
    QToolTip::showText(QPoint(), QString());
    // set title as with path button (will change if the new folder is loaded)
    title_ = QString::fromUtf8(newPath.baseName().get());
    localizeTitle(newPath);
    Q_EMIT titleChanged();

    folder_ = Fm::Folder::fromPath(newPath);
    if(addHistory && newPath.isNative()) {
        ExplorerHomeStore::instance()->recordFolderOpened(QString::fromUtf8(newPath.uri().get()));   // "Acesso rápido > frequentes" (only while the privacy switch is on)
    }
    if(addHistory) {
        // add current path to browse history
        addToHistory(path());
    }
    connect(folder_.get(), &Fm::Folder::startLoading, this, &TabPage::onFolderStartLoading);
    connect(folder_.get(), &Fm::Folder::finishLoading, this, &TabPage::onFolderFinishLoading);

    // FIXME: Fm::Folder::error() is a bad design and might be removed in the future.
    connect(folder_.get(), &Fm::Folder::error, this, &TabPage::onFolderError);
    connect(folder_.get(), &Fm::Folder::fileSystemChanged, this, &TabPage::onFolderFsInfo);
    /* destroy the page when the folder is unmounted or deleted. */
    connect(folder_.get(), &Fm::Folder::removed, this, &TabPage::onFolderRemoved);
    connect(folder_.get(), &Fm::Folder::unmount, this, &TabPage::onFolderUnmount);
    connect(folder_.get(), &Fm::Folder::contentChanged, this, &TabPage::onFolderContentChanged);

    Settings& settings = static_cast<Application*>(qApp)->settings();
    folderModel_ = CachedFolderModel::modelFromFolder(folder_);
    // always show display names in special places because real names may be unusual
    // (e.g., real names of trashed files may contain trash path with backslash)
    if(!settings.showFullNames()
       || newPath.hasUriScheme("menu") || newPath.hasUriScheme("trash")
       || newPath.hasUriScheme("network") || newPath.hasUriScheme("computer")) {
        folderModel_->setShowFullName(false);
        proxyFilter_->filterFullName(false);
    }
    else {
        folderModel_->setShowFullName(true);
        proxyFilter_->filterFullName(true);
    }

    settings.refreshFolderViewDefault();   // another process of this profile may have chosen another one
    folderSettings_ = settings.loadFolderSettings(path());
    const bool ownSettings = folderSettings_.isCustomized() || folderSettings_.inheritedPath().isValid();
    const Settings::FolderViewDefault viewDefault = folderViewDefaultFor(path());
    if(!ownSettings) {
        folderSettings_.setSortColumn(viewDefault.sortColumn);
        folderSettings_.setSortOrder(viewDefault.sortOrder);
    }
    // Wave 22: what the user chose in View / by clicking a column header in THIS folder (per-folder store, no disk access beyond its file)
    std::optional<ExplorerFolderViews::Entry> remembered;
    if(settings.rememberFolderViews()) {
        remembered = ExplorerFolderViews::instance()->lookup(viewKey(path()));
        if(remembered && remembered->sortColumn >= 0 && remembered->sortColumn < Fm::FolderModel::NumOfColumns) {
            folderSettings_.setSortColumn(static_cast<Fm::FolderModel::ColumnId>(remembered->sortColumn));
            folderSettings_.setSortOrder(remembered->sortOrder == int(Qt::DescendingOrder) ? Qt::DescendingOrder : Qt::AscendingOrder);
        }
    }
    lastSortColumn_ = int(folderSettings_.sortColumn());
    lastSortOrder_ = int(folderSettings_.sortOrder());
    // set sorting
    proxyModel_->sort(folderSettings_.sortColumn(), folderSettings_.sortOrder());
    proxyModel_->setFolderFirst(folderSettings_.sortFolderFirst());
    proxyModel_->setHiddenLast(folderSettings_.sortHiddenLast());
    proxyModel_->setShowHidden(folderSettings_.showHidden());
    proxyModel_->setSortCaseSensitivity(folderSettings_.sortCaseSensitive() ? Qt::CaseSensitive : Qt::CaseInsensitive);
    applyDetailsColumns();   // Wave 26: before the reset that follows, which re-applies the order and makes libfm lay the widths out
    proxyModel_->setSourceModel(folderModel_);
    shownEntry_ = history_.size() ? history_.currentIndex() : -1;
    if(!addHistory) {   // Back / Forward
        const auto kept = historyFilters_.value(shownEntry_);
        if(kept.first && kept.first == newPath) static_cast<ExplorerFolderProxy*>(proxyModel_)->restoreColumnFilters(kept.second);
    }
    // set view mode
    {
        const ExplorerViewModeSpec* chosen = nullptr;
        if(remembered && !remembered->mode.isEmpty()) {
            chosen = explorerViewModeSpec(remembered->mode.constData());
        }
        const bool fromDefault = !(chosen && chosen->available) && !ownSettings;
        if(fromDefault) {
            chosen = explorerViewModeSpec(viewDefault.mode.constData());
        }
        if(chosen && chosen->available) {
            explorerViewChoice_ = ExplorerViewChoice{path(), chosen, fromDefault, fromDefault ? viewDefault.iconPx : remembered && !remembered->mode.isEmpty() ? remembered->iconPx : 0};
            setViewMode(explorerViewChoice_->libfmMode());
        }
        else {
            setViewMode(folderSettings_.viewMode());
        }
    }

    if(folder_->isLoaded()) {
        onFolderStartLoading();
        onFolderFinishLoading();
        onFolderFsInfo();
    }
    else {
        onFolderStartLoading();
    }

    changingDir_ = false;
}

void TabPage::selectAll() {
    if(homeActive_) {
        homePage_->selectAll();
        return;
    }
    if(computerActive_) {
        computerPage_->selectAll();
        return;
    }
    folderView_->selectAll();
}

void TabPage::deselectAll() {
    if(homeActive_) {
        homePage_->clearSelection();
        return;
    }
    if(computerActive_) {
        computerPage_->clearSelection();
        return;
    }
    folderView_->selectionModel()->clearSelection();
}

void TabPage::invertSelection() {
    if(computerActive_ || homeActive_) {
        return;
    }
    folderView_->invertSelection();
}

void TabPage::windowActivated() {
    if(homeActive_ && homePage_) homePage_->windowActivated();
    else if(computerActive_ && computerPage_) computerPage_->windowActivated();
}

void TabPage::reload() {
    if(searchActive()) {   // F5 in the results: the same search again (the snapshot makes it quick)
        search_->setText(search_->text(), path(), proxyModel_->showHidden());
        return;
    }
    if(homeActive_) {
        homePage_->refresh();   // reads the lists again (on a worker); never mounts anything
        return;
    }
    if(computerActive_) {
        computerPage_->refresh();   // rescans the volumes; never mounts anything
        return;
    }
    if(folder_) {
        // don't select or scroll to the previous folder after reload
        lastFolderPath_ = Fm::FilePath();
        // but remember the current scroll position
        BrowseHistoryItem& item = history_.currentItem();
        item.setScrollPos(scrollValue());

        folder_->reload();
    }
}

// when the current selection in the folder view is changed
void TabPage::onSelChanged() {
    QString msg;
    if(folderView_->hasSelection()) {
        auto files = folderView_->selectedFiles();
        int numSel = files.size();
        // Windows 11: "1 item selecionado  90,0 KB" / "N itens selecionados  X"; no size when a folder is selected.
        // (Not counted for huge selections: that isn't lightweight.)
        qint64 sum = 0;
        bool sizeKnown = numSel < 1000;
        if(sizeKnown) {
            for(auto& fi: files) {
                if(fi->isDir()) { sizeKnown = false; break; }
                sum += fi->size();
            }
        }
        msg = explorerStatusSelectionText(numSel, sum, sizeKnown);
    }
    statusText_[StatusTextSelectedFiles] = msg;
    Q_EMIT statusChanged(StatusTextSelectedFiles, msg);
}


void TabPage::addToHistory(const Fm::FilePath& newPath) {
    // what Fm::BrowseHistory::add does to the entries: those after the current one go away, and the oldest when the history is full
    const int at = history_.size() ? history_.currentIndex() : -1;
    const bool full = at > 0 && at + 2 > history_.maxCount();
    QHash<int, QPair<Fm::FilePath, QHash<int, QSet<QString>>>> kept;
    for(auto it = historyFilters_.cbegin(); it != historyFilters_.cend(); ++it)
        if(it.key() <= at && !(full && it.key() == 0)) kept.insert(it.key() - (full ? 1 : 0), it.value());
    historyFilters_ = kept;
    history_.add(newPath);
}

void TabPage::backward() {
    // remember current scroll position
    BrowseHistoryItem& item = history_.currentItem();
    item.setScrollPos(scrollValue());

    history_.backward();
    chdir(history_.currentPath(), false);
}

void TabPage::forward() {
    // remember current scroll position
    BrowseHistoryItem& item = history_.currentItem();
    item.setScrollPos(scrollValue());

    history_.forward();
    chdir(history_.currentPath(), false);
}

void TabPage::jumpToHistory(int index) {
    if(index >= 0 && static_cast<size_t>(index) < history_.size()) {
        // remember current scroll position
        BrowseHistoryItem& item = history_.currentItem();
        item.setScrollPos(scrollValue());

        history_.setCurrentIndex(index);
        chdir(history_.currentPath(), false);
    }
}

bool TabPage::canUp() {
    auto _path = path();
    return (_path && _path.hasParent()) || ExplorerAddressIcon::desktopUpTarget(_path).isValid();
}

void TabPage::up() {
    auto _path = path();
    if(_path) {
        // Home, This PC, Recycle Bin, Network: Up goes to the Desktop (Windows, the UIA name of the button)
        if(const auto desktop = ExplorerAddressIcon::desktopUpTarget(_path); desktop.isValid()) {
            chdir(desktop, true);
            return;
        }
        auto parent = _path.parent();
        if(parent) {
            chdir(parent, true);
        }
    }
}

void TabPage::updateFromSettings(Settings& settings) {
    folderView_->updateFromSettings(settings);
    // Preferences supplies the default slots, not a new choice for this folder.
    if(explorerViewModeId()) {
        applyViewIconSize(folderView_->viewMode(), settings);
    }
    if(settings.noItemTooltip()) {
        folderView_->childView()->viewport()->removeEventFilter(this);
        folderView_->childView()->viewport()->installEventFilter(this);
    }
    else {
        folderView_->childView()->viewport()->removeEventFilter(this);
    }
}

const ExplorerViewModeSpec* TabPage::explorerViewModeFor(Fm::FolderView::ViewMode mode) const {
    if(explorerViewChoice_ && explorerViewChoice_->path == path() && explorerViewChoice_->libfmMode() == mode) {
        return explorerViewChoice_->spec;
    }
    return nullptr;
}

// The mode ids of the plain libfm modes (the status bar buttons, folders with settings of their own).
static const char* nearestModeId(Fm::FolderView::ViewMode mode) {
    return mode == Fm::FolderView::DetailedListMode ? "details" : mode == Fm::FolderView::CompactMode ? "list"
           : mode == Fm::FolderView::IconMode ? "m" : "l";
}

const char* TabPage::nearestExplorerViewModeId() const {
    const char* id = explorerViewModeId();
    return id ? id : nearestModeId(folderView_->viewMode());
}

// "Small icons" from 33 px on have the name under the icon, like the bigger ones.
Fm::FolderView::ViewMode TabPage::ExplorerViewChoice::libfmMode() const {
    return iconPx >= ExplorerZoom::kFirstIconsPx && spec->libfmMode == Fm::FolderView::CompactMode ? Fm::FolderView::IconMode : spec->libfmMode;
}

const char* TabPage::explorerViewModeId() const {
    if(computerActive_) {
        return computerPage_->currentModeId();
    }
    const auto* spec = explorerViewModeFor(folderView_->viewMode());
    return spec ? spec->id : nullptr;
}

void TabPage::applyViewIconSize(Fm::FolderView::ViewMode mode, const Settings& settings) {
    int size = settings.smallIconSize();
    const auto* spec = explorerViewModeFor(mode);
    // A mode picked in the folder has the size its name says. The default view uses the sizes of Preferences > Display, as an unadjusted folder always
    // did (the same numbers until the user changes them); "extra large" has no size of its own there.
    const int own = spec ? ExplorerZoom::sizeIn(spec->id, explorerViewChoice_->iconPx) : 0;   // Ctrl + wheel: between two of the named sizes
    if(spec && !own && explorerViewChoice_->fromDefault && qstrcmp(spec->id, "xl") != 0) spec = nullptr;
    if(spec) size = own ? own : spec->libfmIconPx;
    else if(mode == Fm::FolderView::IconMode) size = settings.bigIconSize();
    else if(mode == Fm::FolderView::ThumbnailMode) size = settings.thumbnailIconSize();
    const QSize pixels(size, size);
    if(folderView_->nominalIconSize(mode) != pixels || folderView_->betweenModes(mode) != (own > 0)) {   // nominal edge: "Ícones grandes" gives libfm 1.1x of it (View::setIconSize)
        folderView_->setIconSize(mode, pixels, own > 0);
    }
}

void TabPage::clearExplorerViewMode() {
    if(explorerViewChoice_) {
        const auto mode = explorerViewChoice_->libfmMode();
        explorerViewChoice_.reset();
        // libfm keeps a size per mode even when that mode is no longer visible.
        applyViewIconSize(mode, static_cast<Application*>(qApp)->settings());
    }
}

// A choice of a menu, a shortcut or a button: the selection, the current item and (in the same layout) the place stay, as with the wheel
void TabPage::chooseViewMode(const std::function<void()>& change) {
    if(computerActive_) return change();
    const auto layout = [this] { return ExplorerZoom::layoutOf({nearestExplorerViewModeId(), folderView_->nominalIconSize(folderView_->viewMode()).width()}); };
    const auto before = layout();
    folderView_->beginZoomStep();
    change();
    folderView_->endZoomStep(before == layout(), false);
    if(folderView_->isVisible()) folderView_->childView()->setFocus();
}

static QByteArray sComputerMode = "tiles";   // session-wide choice of the This PC mode (Windows default: Blocos)
void TabPage::forgetSessionStateForTesting() { sComputerMode = "tiles"; }

bool TabPage::setExplorerViewMode(const char* id) {
    if(computerActive_) {
        const bool ok = computerPage_->setModeId(id);
        if(ok) {
            sComputerMode = id;
            rememberViewMode(QStringLiteral("computer:///"), id);
        }
        return ok;
    }
    const auto* spec = explorerViewModeSpec(id);
    const auto currentPath = path();
    if(!spec || !spec->available || !currentPath) {
        return false;
    }
    viewBeforeSearch_.reset();   // a choice of the menu is the folder's, also when it is made in the results
    chooseViewMode([&] {
        if(!explorerViewModeFor(spec->libfmMode)) clearExplorerViewMode();
        explorerViewChoice_ = ExplorerViewChoice{currentPath, spec};
        setViewMode(spec->libfmMode);
    });
    rememberViewMode(viewKey(currentPath), id);
    return true;
}

int TabPage::explorerViewIconPx() const {
    return !computerActive_ && explorerViewModeFor(folderView_->viewMode()) ? explorerViewChoice_->iconPx : 0;
}

// Not inside the wheel event: a step out of or into Details deletes the list that is handling it. Turns that arrive before the step is made add up.
void TabPage::onZoomWheel(int steps) {
    const bool queued = zoomSteps_.has_value();
    zoomSteps_ = zoomSteps_.value_or(0) + steps;
    if(!queued) QTimer::singleShot(0, this, [this] { zoomBy(*std::exchange(zoomSteps_, std::nullopt)); });
}

// p20: docs/fidelity/ctrl-wheel-zoom.md
bool TabPage::zoomBy(int steps) {
    if(homeActive_ || steps == 0) return false;
    const bool remember = static_cast<Application*>(qApp)->settings().rememberFolderViews();
    if(computerActive_) {   // every named mode has a layout of its own there, and no size in between
        const auto to = ExplorerZoom::walkNamed(computerPage_->currentModeId(), steps);
        if(!to || !computerPage_->setModeId(to->mode)) return false;
        sComputerMode = to->mode;
        if(remember) ExplorerFolderViews::instance()->rememberZoom(QStringLiteral("computer:///"), to->mode, 0);
        return true;
    }
    const auto currentPath = path();
    if(!currentPath || !proxyModel_ || proxyModel_->rowCount() == 0) return false;   // (Windows: nothing in an empty folder)
    const ExplorerZoom::Stop from{nearestExplorerViewModeId(), folderView_->nominalIconSize(folderView_->viewMode()).width()};
    const auto to = ExplorerZoom::walk(from, steps, [](const QByteArray& mode) { return explorerViewModeSpec(mode.constData())->available; });
    if(!to) return false;
    const auto* spec = explorerViewModeSpec(to->mode.constData());
    const int iconPx = to->px == spec->libfmIconPx ? 0 : to->px;
    const bool results = searchActive();
    if(results && !viewBeforeSearch_) viewBeforeSearch_ = ViewBeforeSearch{explorerViewChoice_, folderView_->viewMode()};
    folderView_->beginZoomStep();
    const ExplorerViewChoice choice{currentPath, spec, false, iconPx};
    if(!explorerViewModeFor(choice.libfmMode())) clearExplorerViewMode();
    explorerViewChoice_ = choice;
    setViewMode(choice.libfmMode());
    if(auto* window = qobject_cast<MainWindow*>(this->window())) window->viewModeChanged(this);   // as after a choice in the View menu
    folderView_->endZoomStep(ExplorerZoom::layoutOf(from) == ExplorerZoom::layoutOf(*to));
    if(results) search_->attachEmptyLabel(folderView_->childView()->viewport());   // (a step into or out of Details makes another list)
    if(remember && !results) ExplorerFolderViews::instance()->rememberZoom(viewKey(currentPath), spec->id, iconPx);   // the size of the results is not the folder's
    return true;
}

// Wave 22: the user's choice survives closing the app, for the folder it was made in (when "Lembrar as configurações de exibição de cada pasta" is
// on), written at once. It is never the default of the other folders: that one is chosen in Preferences (Settings::folderViewDefault()). With the
// option off a choice lasts while the folder is open.
QString TabPage::viewKey(const Fm::FilePath& p) {
    return p ? QString::fromUtf8(p.toString().get()) : QString();
}

void TabPage::rememberViewMode(const QString& key, const char* id) {
    if(static_cast<Application*>(qApp)->settings().rememberFolderViews()) {
        ExplorerFolderViews::instance()->remember(key, QByteArray(id));
    }
}

// What a folder without a choice of its own shows. The Recycle Bin is not a common folder: its columns (Original Location, Date Deleted) are the
// point of it, so it opens in Details, by name, whatever the default of the folders is.
Settings::FolderViewDefault TabPage::folderViewDefaultFor(const Fm::FilePath& p) {
    if(explorerIsTrashRoot(p)) return {QByteArrayLiteral("details"), Fm::FolderModel::ColumnFileName, Qt::AscendingOrder};
    return static_cast<Application*>(qApp)->settings().folderViewDefault();
}

void TabPage::applyFolderViewDefault() {
    if(homeActive_ || computerActive_ || !folder_ || hasCustomizedView() || hasInheritedCustomizedView()) {
        return;
    }
    if(searchActive()) {
        defaultPending_ = true;   // the results keep their order and their view: see onSearchActiveChanged()
        return;
    }
    defaultPending_ = false;
    const Settings::FolderViewDefault def = folderViewDefaultFor(path());
    std::optional<ExplorerFolderViews::Entry> own;
    if(static_cast<Application*>(qApp)->settings().rememberFolderViews()) {
        own = ExplorerFolderViews::instance()->lookup(viewKey(path()));
    }
    if(!(own && own->sortColumn >= 0) && (folderSettings_.sortColumn() != def.sortColumn || folderSettings_.sortOrder() != def.sortOrder)) {
        lastSortColumn_ = int(def.sortColumn);   // not a choice made in this folder: saveFolderSorting() must not remember it
        lastSortOrder_ = int(def.sortOrder);
        proxyModel_->sort(def.sortColumn, def.sortOrder);
    }
    const auto* spec = explorerViewModeSpec(def.mode.constData());
    const bool shown = explorerViewChoice_ && explorerViewChoice_->spec == spec && explorerViewChoice_->iconPx == def.iconPx && explorerViewChoice_->fromDefault;
    if(!(own && !own->mode.isEmpty()) && !shown) {
        clearExplorerViewMode();
        explorerViewChoice_ = ExplorerViewChoice{path(), spec, true, def.iconPx};
        setViewMode(explorerViewChoice_->libfmMode());
    }
    if(auto* window = qobject_cast<MainWindow*>(this->window())) {
        window->viewModeChanged(this);   // the layout of a new tree, the tab icon, the checked rows of the menu
    }
}

// ---- Wave 26: the columns of the details view -----------------------------------------------------------------------------------------------
// Widths (logical px), order and hidden columns are remembered per folder (when "Lembrar as configurações de exibição de cada pasta" is on)
// and as the default of the folders that have none: the last change anywhere. All by LOGICAL column id: libfm keeps its
// widths per VISUAL position and (for the header menu) hides by visual index, which is wrong as soon as a column is not where its id says.
void TabPage::loadBaseColumns() {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    const QList<int> order = explorerDefaultDetailsOrder(Fm::FolderModel::NumOfColumns);
    const QList<int> widths = settings.getCustomColumnWidths();
    baseColumns_ = ExplorerFolderViews::Columns();
    baseAuto_ = widths.isEmpty();
    for(int v = 0; v < widths.size() && v < order.size(); ++v) if(widths.at(v) > 0) baseColumns_.widths.insert(order.at(v), widths.at(v));
    for(int id : settings.getHiddenColumns()) if(id > 0 && id < Fm::FolderModel::NumOfColumns) baseColumns_.hidden << id;
    baseColumns_.hiddenChosen = !baseColumns_.hidden.isEmpty();
    hiddenLogical_ = baseColumns_.hidden;
}

// "Redefinir Pastas": the store is empty again and Settings holds the factory widths: show them
void TabPage::resetDetailsColumns() {
    loadBaseColumns();
    hiddenTouched_ = false;
    applyDetailsColumns();
}

QTreeView* TabPage::detailsTree() const {
    return folderView_->viewMode() == Fm::FolderView::DetailedListMode ? qobject_cast<QTreeView*>(folderView_->childView()) : nullptr;
}

// the default set a folder's column changes are also remembered under ("details" for every folder, "trash" for the Recycle Bin only)
static QString detailsDefaultSet(bool trash) {
    return trash ? QStringLiteral("trash") : QStringLiteral("details");
}

QString TabPage::columnsKey() const {
    return viewKey(path());
}

void TabPage::applyDetailsColumns() {
    QTreeView* tree = detailsTree();
    if(!tree || homeActive_ || computerActive_ || !path()) return;
    Settings& settings = static_cast<Application*>(qApp)->settings();
    auto* store = ExplorerFolderViews::instance();
    ExplorerFolderViews::Columns folder;
    if(settings.rememberFolderViews()) folder = store->columnsFor(columnsKey()).value_or(ExplorerFolderViews::Columns());
    // Wave 45: the Recycle Bin has its own default set ("trash") and base: its order / hidden columns must never become the default of the other folders
    const bool trash = explorerIsTrashRoot(path());
    const ExplorerFolderViews::Columns def = store->defaultColumns(detailsDefaultSet(trash));
    // field by field: this folder > the default set > Settings
    ExplorerFolderViews::Columns eff = trash ? explorerTrashColumns() : baseColumns_;
    for(auto it = def.widths.constBegin(); it != def.widths.constEnd(); ++it) eff.widths.insert(it.key(), it.value());
    for(auto it = folder.widths.constBegin(); it != folder.widths.constEnd(); ++it) eff.widths.insert(it.key(), it.value());
    eff.order = !folder.order.isEmpty() ? folder.order : !def.order.isEmpty() ? def.order : eff.order;
    if(folder.hiddenChosen) { eff.hidden = folder.hidden; eff.hiddenChosen = true; }
    else if(def.hiddenChosen) { eff.hidden = def.hidden; eff.hiddenChosen = true; }
    applyingColumns_ = true;
    QVariantList order;
    for(int id : std::as_const(eff.order)) order << id;
    tree->setProperty("explorerColumnOrder", order);
    explorerApplyDetailsOrder(tree);
    hiddenLogical_ = eff.hidden;
    hiddenLogical_.removeAll(int(Fm::FolderModel::ColumnFileName));
    folderView_->setHiddenColumns(hiddenLogical_);
    QList<int> widths;
    if(!(baseAuto_ && eff.widths.isEmpty())) {
        const QList<int> factory = settings.getCustomColumnWidths().isEmpty() ? Settings::defaultColumnWidths() : settings.getCustomColumnWidths();
        const QList<int> defOrder = explorerDefaultDetailsOrder(Fm::FolderModel::NumOfColumns);
        QHeaderView* h = tree->header();
        for(int v = 0; v < Fm::FolderModel::NumOfColumns; ++v) {
            const int logical = h->count() > v ? h->logicalIndex(v) : v;
            int w = eff.widths.value(logical, 0);
            if(w <= 0) { const int slot = defOrder.indexOf(logical); w = slot >= 0 && slot < factory.size() && factory.at(slot) > 0 ? factory.at(slot) : 100; }
            widths << w;
        }
    }
    folderView_->setCustomColumnWidths(widths);
    applyingColumns_ = false;
    bindDetailsHeader();
}

// This PC (Details) and Home (Recent) draw their own columns: the page reports the widths, the store remembers them under
// "computer:///" / "home:///" and, as the default of the others, under "computer" / "home"
void TabPage::applyPageColumns(bool home) {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    auto* store = ExplorerFolderViews::instance();
    const QString key = home ? QStringLiteral("home:///") : QStringLiteral("computer:///"), set = home ? QStringLiteral("home") : QStringLiteral("computer");
    QMap<int, int> w = store->defaultColumns(set).widths;
    if(settings.rememberFolderViews()) if(auto f = store->columnsFor(key)) for(auto it = f->widths.constBegin(); it != f->widths.constEnd(); ++it) w.insert(it.key(), it.value());
    if(w.isEmpty()) return;
    if(home && homePage_) homePage_->setColumnWidths(w);
    else if(!home && computerPage_) computerPage_->setColumnWidths(w);
}

void TabPage::recordPageColumns(bool home) {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    auto* store = ExplorerFolderViews::instance();
    ExplorerFolderViews::Columns c;
    c.widths = home ? (homePage_ ? homePage_->columnWidths() : QMap<int, int>()) : (computerPage_ ? computerPage_->columnWidths() : QMap<int, int>());
    if(settings.rememberFolderViews()) store->rememberColumns(home ? QStringLiteral("home:///") : QStringLiteral("computer:///"), c);
    store->rememberDefaultColumns(home ? QStringLiteral("home") : QStringLiteral("computer"), c);
}

void TabPage::bindDetailsHeader() {
    QTreeView* tree = detailsTree();
    if(!tree || tree->property("explorerColumnsBound").toBool()) return;
    tree->setProperty("explorerColumnsBound", true);
    QHeaderView* h = tree->header();
    // the user dragged a header section: libfm's widths follow their VISUAL slot, so rebuild them for the new order, then remember it
    connect(h, &QHeaderView::sectionMoved, this, [this, h](int, int, int) {
        if(applyingColumns_ || h->property("explorerOrderApplying").toBool() || changingDir_) return;
        QList<int> widths;
        for(int v = 0; v < h->count(); ++v) widths << qMax(ExplorerFolderViews::kMinColumnWidth, h->sectionSize(h->logicalIndex(v)));
        if(!folderView_->getCustomColumnWidths().isEmpty()) folderView_->setCustomColumnWidths(widths);
        recordDetailsColumns();
    });
    // the header menu of libfm toggles `hiddenColumns_` with the VISUAL index, but layoutColumns() reads LOGICAL ids: correct it here (this slot
    // is connected after libfm's, so it runs after it)
    connect(tree, SIGNAL(columnHiddenByUser(int,bool)), this, SLOT(onDetailsColumnHidden(int,bool)));
}

void TabPage::onDetailsColumnHidden(int visualIndex, bool hidden) {
    QTreeView* tree = detailsTree();
    if(!tree) return;
    const int logical = tree->header()->logicalIndex(visualIndex);
    if(logical < 0 || logical == int(Fm::FolderModel::ColumnFileName)) {   // the name column is never hidden
        folderView_->setHiddenColumns(hiddenLogical_);
        return;
    }
    if(hidden) { if(!hiddenLogical_.contains(logical)) hiddenLogical_ << logical; }
    else hiddenLogical_.removeAll(logical);
    hiddenTouched_ = true;
    folderView_->setHiddenColumns(hiddenLogical_);
    if(!explorerIsTrashRoot(path())) static_cast<Application*>(qApp)->settings().setHiddenColumns(hiddenLogical_);   // the Recycle Bin's hidden columns are not the global ones
    recordDetailsColumns();
}

void TabPage::recordDetailsColumns() {
    QTreeView* tree = detailsTree();
    if(!tree || applyingColumns_ || changingDir_ || homeActive_ || computerActive_ || !path()) return;
    Settings& settings = static_cast<Application*>(qApp)->settings();
    auto* store = ExplorerFolderViews::instance();
    QHeaderView* h = tree->header();
    ExplorerFolderViews::Columns c;
    // widths the user can see; a hidden column keeps what was remembered
    ExplorerFolderViews::Columns previous = settings.rememberFolderViews() ? store->columnsFor(columnsKey()).value_or(ExplorerFolderViews::Columns()) : ExplorerFolderViews::Columns();
    const bool trash = explorerIsTrashRoot(path());
    const ExplorerFolderViews::Columns def = store->defaultColumns(detailsDefaultSet(trash));
    for(int logical = 0; logical < h->count(); ++logical) {
        if(h->isSectionHidden(logical) || hiddenLogical_.contains(logical)) {
            const int old = previous.widths.value(logical, def.widths.value(logical, 0));
            if(old > 0) c.widths.insert(logical, old);
            continue;
        }
        c.widths.insert(logical, h->sectionSize(logical));
    }
    for(int v = 0; v < h->count(); ++v) c.order << h->logicalIndex(v);
    c.hidden = hiddenLogical_;
    c.hiddenChosen = hiddenTouched_ || previous.hiddenChosen || def.hiddenChosen || !hiddenLogical_.isEmpty();
    if(settings.rememberFolderViews()) store->rememberColumns(columnsKey(), c);
    store->rememberDefaultColumns(detailsDefaultSet(trash), c);
}

void TabPage::setLegacyViewMode(Fm::FolderView::ViewMode mode, bool remember) {
    // Legacy commands opt out even when reselecting the same libfm mode.
    viewBeforeSearch_.reset();
    chooseViewMode([&] {
        clearExplorerViewMode();
        setViewMode(mode);
    });
    if(remember && !computerActive_ && path()) {   // the status bar buttons / legacy actions are choices too (the nearest Explorer id)
        rememberViewMode(viewKey(path()), nearestModeId(mode));
    }
}

void TabPage::setViewMode(Fm::FolderView::ViewMode mode) {
    if(computerActive_) {
        // status-bar buttons / legacy actions: closest This PC modes (mapping NOT measured)
        setExplorerViewMode(nearestModeId(mode));
        return;
    }
    Settings& settings = static_cast<Application*>(qApp)->settings();
    if(!explorerViewModeFor(mode)) {
        clearExplorerViewMode();
    }
    applyViewIconSize(mode, settings);
    if(folderSettings_.viewMode() != mode) {
        folderSettings_.setViewMode(mode);
        if(!changingDir_ && folderSettings_.isCustomized()) {
            settings.saveFolderSettings(path(), folderSettings_);
        }
    }
    Fm::FolderView::ViewMode prevMode = folderView_->viewMode();
    if(prevMode != mode) {   // w28 (UBSan F2): the old child view may be deleted inside setViewMode(); see View::setViewMode (the filters are put back below)
        if(auto* old = folderView_->childView()) {
            old->removeEventFilter(this);
            if(old->viewport()) old->viewport()->removeEventFilter(this);
        }
    }
    folderView_->setViewMode(mode);
    if(folderView_->isVisible() && !folderView_->zooming()) { // in the current tab (the wheel leaves the focus where it is)
        folderView_->childView()->setFocus();
    }
    if(prevMode != folderView_->viewMode()) {
        // FolderView::setViewMode() may delete the view to switch between list and tree.
        // So, the event filter should be re-installed and the status message should be updated.
        folderView_->childView()->removeEventFilter(this);
        folderView_->childView()->installEventFilter(this);
        if(settings.noItemTooltip()) {
            folderView_->childView()->viewport()->removeEventFilter(this);
            folderView_->childView()->viewport()->installEventFilter(this);
        }
        onSelChanged();
    }
    applyDetailsColumns();   // Wave 26: a recreated tree gets the folder's columns
}

void TabPage::sort(int col, Qt::SortOrder order) {
    if(computerActive_) {
        using S = ExplorerComputerPage::Sort;
        const S s = col == Fm::FolderModel::ColumnFileType ? S::Type : col == Fm::FolderModel::ColumnFileSize ? S::TotalSize
                  : col == Fm::FolderModel::ColumnFileDTime ? S::FreeSpace : S::Name;
        computerPage_->setSort(s, order);
        return;
    }
    if(proxyModel_) {
        proxyModel_->sort(col, order);
    }
}

void TabPage::setSortFolderFirst(bool value) {
    if(proxyModel_) {
        proxyModel_->setFolderFirst(value);
    }
}

void TabPage::setSortHiddenLast(bool value) {
    if(proxyModel_) {
        proxyModel_->setHiddenLast(value);
    }
}

void TabPage::setSortCaseSensitive(bool value) {
    if(proxyModel_) {
        proxyModel_->setSortCaseSensitivity(value ? Qt::CaseSensitive : Qt::CaseInsensitive);
    }
}

void TabPage::setShowHidden(bool showHidden) {
    if(proxyModel_) {
        proxyModel_->setShowHidden(showHidden);
    }
}

void TabPage::syncShowHiddenState() {
    if(!proxyModel_) {
        return;
    }
    folderSettings_.setShowHidden(proxyModel_->showHidden());
    statusText_[StatusTextNormal] = formatStatusText();
    Q_EMIT statusChanged(StatusTextNormal, statusText_[StatusTextNormal]);
}

void TabPage::setShowThumbnails(bool showThumbnails) {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    settings.setShowThumbnails(showThumbnails);
    if(proxyModel_) {
        proxyModel_->setShowThumbnails(showThumbnails);
    }
}

void TabPage::saveFolderSorting() {
    if (proxyModel_ == nullptr) {
        return;
    }
    folderSettings_.setSortOrder(proxyModel_->sortOrder());
    // w28 (ASan F1): a QSortFilterProxyModel that was never sorted answers -1 ("no sort column"), which is not a ColumnId; the sort filter signal
    // fires from the constructor (addFilter) before the first sort(). Keep the column the settings already hold until the proxy has a real one.
    const int proxyColumn = proxyModel_->sortColumn();
    const bool sortedProxy = proxyColumn >= 0 && proxyColumn < Fm::FolderModel::NumOfColumns;
    if(sortedProxy) folderSettings_.setSortColumn(static_cast<Fm::FolderModel::ColumnId>(proxyColumn));
    folderSettings_.setSortFolderFirst(proxyModel_->folderFirst());
    folderSettings_.setSortHiddenLast(proxyModel_->hiddenLast());
    folderSettings_.setSortCaseSensitive(proxyModel_->sortCaseSensitivity());
    if(folderSettings_.showHidden() != proxyModel_->showHidden()) {
        folderSettings_.setShowHidden(proxyModel_->showHidden());
        statusText_[StatusTextNormal] = formatStatusText();
        Q_EMIT statusChanged(StatusTextNormal, statusText_[StatusTextNormal]);
    }
    if(folderSettings_.isCustomized()) {
        static_cast<Application*>(qApp)->settings().saveFolderSettings(path(), folderSettings_);
    }
    // Wave 22: a new sort column/order chosen in THIS folder is remembered (a hidden-files toggle or a filter does not create an entry)
    const int col = int(folderSettings_.sortColumn()), ord = int(folderSettings_.sortOrder());
    if(sortedProxy && !changingDir_ && (col != lastSortColumn_ || ord != lastSortOrder_)) {
        lastSortColumn_ = col;
        lastSortOrder_ = ord;
        if(static_cast<Application*>(qApp)->settings().rememberFolderViews()) {
            ExplorerFolderViews::instance()->remember(viewKey(path()), QByteArray(), col, ord);
        }
    }
}

void TabPage::onColumnFilterChanged() {
    QToolTip::showText(QPoint(), QString());
    if(searchActive()) updateSearchStatus();
    else {
        statusText_[StatusTextNormal] = formatStatusText();
        Q_EMIT statusChanged(StatusTextNormal, statusText_[StatusTextNormal]);
    }
    // after the header has put the selection back (it listens to the same signal, and was connected later)
    QTimer::singleShot(0, this, [this] {
        onSelChanged();
        const QModelIndex current = folderView_->selectionModel()->currentIndex();
        if(current.isValid()) folderView_->childView()->scrollTo(current, QAbstractItemView::EnsureVisible);
    });
}

void TabPage::applyFilter() {
    if(proxyModel_ == nullptr) {
        return;
    }
    if(homeActive_) {
        homePage_->setFilter(proxyFilter_->getFilterStr());   // "Pesquisar em Início" filters the tiles and the rows by name
        updateHomeStatus();
        return;
    }
    if(computerActive_) {
        computerPage_->setFilter(proxyFilter_->getFilterStr());   // "Pesquisar em Este Computador" filters the tiles by name
        updateComputerStatus();
        return;
    }

    int prevSelSize = folderView_->selectionModel()->selectedIndexes().size();

    proxyModel_->updateFilters();

    QModelIndex firstIndx = proxyModel_->index(0, 0);
    if(proxyFilter_->getFilterStr().isEmpty()) {
        QModelIndex curIndex = folderView_->selectionModel()->currentIndex();
        if (curIndex.isValid()) {
            // scroll to the current item on removing filter
            folderView_->childView()->scrollTo(curIndex, QAbstractItemView::EnsureVisible);
        }
        else if (firstIndx.isValid()) {
            // if there is no current item, set the first item as current without changing the selection
            folderView_->selectionModel()->setCurrentIndex(firstIndx, QItemSelectionModel::NoUpdate);
        }
    }
    else {
        bool selectionMade = false;
        if(firstIndx.isValid()
           && !static_cast<Application*>(qApp)->settings().showFilter()) {
            // preselect an appropriate item if the filter-bar is transient
            auto indexList = proxyModel_->match(firstIndx, Qt::DisplayRole, proxyFilter_->getFilterStr());
            if(!indexList.isEmpty()) {
                if(!folderView_->selectionModel()->isSelected(indexList.at(0))) {
                    folderView_->childView()->setCurrentIndex(indexList.at(0));
                    selectionMade = true;
                }
            }
            else if(!folderView_->selectionModel()->isSelected(firstIndx)) {
                folderView_->childView()->setCurrentIndex(firstIndx);
                selectionMade = true;
            }
        }

        // if no new selection is made and some selected files are filtered out,
        // "View::selChanged()" won't be emitted
        if(!selectionMade
           && prevSelSize > folderView_->selectionModel()->selectedIndexes().size()) {
                onSelChanged();
        }

        // ensure that the current item exists and is visible
        QModelIndex curIndex = folderView_->selectionModel()->currentIndex();
        if (curIndex.isValid()) {
            folderView_->childView()->scrollTo(curIndex, QAbstractItemView::EnsureVisible);
        }
        else {
            QModelIndexList selIndexes = folderView_->selectionModel()->selectedIndexes();
            curIndex = selIndexes.isEmpty() ? firstIndx : selIndexes.last();
            if (curIndex.isValid()) {
                folderView_->selectionModel()->setCurrentIndex(curIndex, QItemSelectionModel::NoUpdate);
                folderView_->childView()->scrollTo(curIndex, QAbstractItemView::EnsureVisible);
            }
        }
    }

    statusText_[StatusTextNormal] = formatStatusText();
    Q_EMIT statusChanged(StatusTextNormal, statusText_[StatusTextNormal]);
}

void TabPage::setCustomizedView(bool value, bool recursive) {
    if(folderSettings_.isCustomized() == value && folderSettings_.recursive() == recursive) {
        return;
    }

    Settings& settings = static_cast<Application*>(qApp)->settings();
    if(value) { // save customized folder view settings
        folderSettings_.setCustomized(value);
        folderSettings_.setRecursive(recursive);
        settings.saveFolderSettings(path(), folderSettings_);
    }
    else { // use default or inherited folder view settings
        settings.clearFolderSettings(path());
        // get folderSettings_ again because, although it isn't customized, it may be inherited
        folderSettings_ = settings.loadFolderSettings(path());
        // folderSettings_ and the settings follow every signal TabPage::sortFilterChanged that is emitted
        // below (saveFolderSorting(), MainWindow::onTabPageSortFilterChanged), so we should remember the
        // relevant values before proceeding
        bool showHidden = folderSettings_.showHidden();
        bool sortCaseSensitive = folderSettings_.sortCaseSensitive();
        bool sortFolderFirst = folderSettings_.sortFolderFirst();
        bool sortHiddenLast = folderSettings_.sortHiddenLast();
        Fm::FolderModel::ColumnId sortColumn = folderSettings_.sortColumn();
        Qt::SortOrder sortOrder = folderSettings_.sortOrder();
        Fm::FolderView::ViewMode viewMode = folderSettings_.viewMode();
        setShowHidden(showHidden);
        setSortCaseSensitive(sortCaseSensitive);
        setSortFolderFirst(sortFolderFirst);
        setSortHiddenLast(sortHiddenLast);
        lastSortColumn_ = int(sortColumn); // going back to the default (or to the inherited settings) is no choice made in this folder: do not remember it
        lastSortOrder_ = int(sortOrder);
        sort(sortColumn, sortOrder);
        setViewMode(viewMode);
        applyFolderViewDefault();   // the exact mode ("Small icons" and "List" share a libfm mode)
    }
}

void TabPage::goToCustomizedViewSource() {
    if(const auto inheritedPath = folderSettings_.inheritedPath()) {
        chdir(inheritedPath);
    }
}

void TabPage::createShortcut() {
    if(folder_ && folder_->isLoaded()) {
        auto folderPath = folder_->path();
        if(folderPath && folderPath.isNative()) {
            DesktopEntryDialog* dlg = new DesktopEntryDialog(this, folderPath);
            dlg->setAttribute(Qt::WA_DeleteOnClose);
            connect(dlg, &DesktopEntryDialog::desktopEntryCreated, [this] (const Fm::FilePath& parent, const QString& name) {
                // if the current directory does not have a file monitor or is changed,
                // there will be no point to tracking the created shortcut
                if(folder_ && folder_->hasFileMonitor() && folder_->path() == parent) {
                    filesToTrust_ << name;
                }
            });
            dlg->show();
            if(!static_cast<Application*>(qApp)->underWayland()) {
                dlg->raise();
                dlg->activateWindow();
            }
        }
    }
}

bool TabPage::canOpenAdmin() {
    /* NOTE: "admin:///" requires a special handling because it first needs an invisible mount
       and then the password. Since its password prompt is shown with all GIO functions that
       query file info, a direct call to chdir() will show two password prompts if the first one
       is cancelled.

       Fm::uriExists() (= g_file_query_exists) is used to check Admin. It calls the password prompt
       if Admin is mounted. Four scenarios are possible:

       1. Admin is not supported. Then, the mount operation fails and this method returns "false"
          after showing an error message.

       2. Admin is supported but not mounted yet. Then, the first call to Fm::uriExists()
          does not show a password prompt. We mount Admin and ask for the password by calling
          Fm::uriExists() again.

       3. If Admin is already mounted but the correct password is not entered yet, the password
          will be asked by the first call to Fm::uriExists(). If the password is correct, "true"
          will be returned; if not, MountOperation::wait() will return "false" (because a repeated
          mount fails) and so, another password prompt will not be shown.

       4. If Admin is already mounted and the password was entered before, "true" will be returned.
    */
    const char* admin = "admin:///";
    if(Fm::uriExists(admin)) {
        return true;
    }
    MountOperation* op = new MountOperation(false, this);
    op->mountEnclosingVolume(Fm::FilePath::fromUri(admin));
    if(op->wait() && Fm::uriExists(admin)) {
        return true;
    }
    if(folder_) {
        QMessageBox::critical(parentWidget()->window(), QObject::tr("Error"), QObject::tr("Cannot open as Admin."));
    }
    return false;
}
// ---- This PC ------------------------------------------------------------------------------------------------

int TabPage::scrollValue() const {
    if(homeActive_ && homePage_) {
        return homePage_->verticalScrollBar()->value();
    }
    if(computerActive_ && computerPage_) {
        return computerPage_->verticalScrollBar()->value();
    }
    return folderView_->childView()->verticalScrollBar()->value();
}

int TabPage::computerSortColumn() const {
    using S = ExplorerComputerPage::Sort;
    switch(computerPage_->sortKey()) {
    case S::Type: return Fm::FolderModel::ColumnFileType;
    case S::TotalSize: return Fm::FolderModel::ColumnFileSize;
    case S::FreeSpace: return Fm::FolderModel::ColumnFileDTime;   // the toolbar menu has no "Espaço livre"; the hidden DTime row stands in
    default: return Fm::FolderModel::ColumnFileName;
    }
}

Qt::SortOrder TabPage::computerSortOrder() const {
    return computerPage_->sortOrder();
}

void TabPage::enterComputer(const Fm::FilePath& path) {
    Q_UNUSED(path);
    if(!computerPage_) {
        auto* source = explorerCreateComputerSource(this);
        computerPage_ = new ExplorerComputerPage(source, this);
        verticalLayout->insertWidget(0, computerPage_);
        connect(computerPage_, &ExplorerComputerPage::openRequested, this, [this](const QString& uri, int target) {
            Q_EMIT computerOpenRequested(Fm::FilePath::fromUri(uri.toUtf8().constData()), target);
        });
        connect(computerPage_, &ExplorerComputerPage::statusChanged, this, &TabPage::updateComputerStatus);
        connect(computerPage_, &ExplorerComputerPage::modeChanged, this, &TabPage::computerViewChanged);
        connect(computerPage_, &ExplorerComputerPage::sortChanged, this, &TabPage::computerViewChanged);
        connect(computerPage_, &ExplorerComputerPage::zoomWheel, this, &TabPage::onZoomWheel);
        connect(computerPage_, &ExplorerComputerPage::columnsResized, this, [this] { recordPageColumns(false); });
        connect(computerPage_, &ExplorerComputerPage::backRequested, this, &TabPage::backwardRequested);
        connect(computerPage_, &ExplorerComputerPage::forwardRequested, this, &TabPage::forwardRequested);
        // L4: a failed mount / eject is reported in the Windows wording, through the tab's one non-modal box
        connect(computerPage_, &ExplorerComputerPage::operationFailed, this, [this](const ExplorerNetErrors::Input& input, std::function<void()> retry) {
            errorPresenter()->report(input, std::move(retry));
        });
        connect(computerPage_, &ExplorerComputerPage::errorOccurred, this, [this](const QString& message) {
            QMessageBox::warning(window(), tr("Este Computador"), message);
        });
        computerPage_->fillViewMenu = [this](QMenu* menu) { Q_EMIT computerViewMenuRequested(menu); };
        computerPage_->addNetworkLocation = [this] { Q_EMIT computerAddNetworkRequested(); };
        computerPage_->isPinned = [](const QString& uri) {
            const Fm::FilePath p = Fm::FilePath::fromUri(uri.toUtf8().constData());
            return ExplorerQuickAccess::isPinned(p) || (p.isNative() && ExplorerLibraries::isMovedHere(QString::fromUtf8(p.localPath().get())));
        };
        computerPage_->showProperties = [this](const QString& uri) {
            // the mount root of a local volume (a sync query of a native root cannot stall); network roots offer no Properties
            const Fm::FilePath p = Fm::FilePath::fromUri(uri.toUtf8().constData());
            GFileInfo* gi = g_file_query_info(p.gfile().get(), "standard::*,filesystem::*,time::*,access::*,unix::*", G_FILE_QUERY_INFO_NONE, nullptr, nullptr);
            if(gi) {
                auto info = std::make_shared<const Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, p);
                showExplorerProperties(info, window());
            }
        };
        if(auto* app = qobject_cast<Application*>(QCoreApplication::instance()); app && !app->settings().terminal().isEmpty()) {
            computerPage_->openTerminal = [app](const QString& uri) { app->openFolderInTerminal(Fm::FilePath::fromUri(uri.toUtf8().constData())); };
        }
        computerPage_->togglePin = [](const QString& uri) {
            const Fm::FilePath p = Fm::FilePath::fromUri(uri.toUtf8().constData());
            const QString local = p.isNative() ? QString::fromUtf8(p.localPath().get()) : QString();
            const bool library = ExplorerLibraries::unpinMovedHere(local);
            if(ExplorerQuickAccess::isPinned(p)) ExplorerQuickAccess::unpin(p);
            else if(!library && !ExplorerLibraries::showMovedHere(local)) ExplorerQuickAccess::pin(p);
        };
    }
    if(!emptyModel_) {
        emptyModel_ = new Fm::FolderModel();
    }
    proxyModel_->setSourceModel(emptyModel_);   // no rows, no folder: the libfm view stays alive but hidden
    computerActive_ = true;
    folderView_->hide();
    folderView_->childView()->setFocusProxy(computerPage_);   // MainWindow focuses folderView()->childView(): the page gets it
    computerPage_->setFilter(QString());
    {
        QByteArray mode = sComputerMode;   // Wave 22: the stored choice of This PC wins over the session default
        if(static_cast<Application*>(qApp)->settings().rememberFolderViews()) {
            const auto stored = ExplorerFolderViews::instance()->lookup(QStringLiteral("computer:///"));
            if(stored && !stored->mode.isEmpty()) mode = stored->mode;
        }
        if(!computerPage_->setModeId(mode)) computerPage_->setModeId(sComputerMode);
        else sComputerMode = mode;
    }
    applyPageColumns(false);   // wave 26: the widths of This PC's Details columns
    computerPage_->show();
    computerPage_->setActive(true);   // the source listens to the volumes only while the page is shown
    statusText_[StatusTextFSInfo].clear();
    Q_EMIT statusChanged(StatusTextFSInfo, QString());
    updateComputerStatus();
}

void TabPage::leaveComputer() {
    if(!computerActive_) {
        return;
    }
    computerActive_ = false;
    if(computerPage_) {
        computerPage_->hide();
        computerPage_->setActive(false);   // pending mounts stop navigating; the GIO source stops listening
    }
    folderView_->childView()->setFocusProxy(nullptr);
    folderView_->show();
}

void TabPage::updateComputerStatus() {
    if(!computerActive_ || !computerPage_) {
        return;
    }
    statusText_[StatusTextNormal] = computerPage_->statusText();
    statusText_[StatusTextSelectedFiles] = computerPage_->selectionStatusText();
    Q_EMIT statusChanged(StatusTextNormal, statusText_[StatusTextNormal]);
    Q_EMIT statusChanged(StatusTextSelectedFiles, statusText_[StatusTextSelectedFiles]);
}

// ---- p12: recursive search ----------------------------------------------------------------------------------------------------------------
bool TabPage::searchActive() const {
    return search_ && search_->active();
}

QString TabPage::searchText() {
    if(search_ && !search_->text().isEmpty()) return search_->text();
    return getFilterStr();
}

void TabPage::setSearchText(const QString& text) {
    bool content = false;
    if(homeActive_ || computerActive_ || !ExplorerSearchSession::roots(path(), &content)) {
        if(search_) search_->setText(QString(), path(), false);
        setFilterStr(text);   // This PC, Home, the Recycle Bin, network locations: the name filter of what is shown
        applyFilter();
        return;
    }
    if(!search_) {
        search_ = new ExplorerSearchSession(this);
        search_->setSortedByRelevance([this] { return proxyModel_->sortColumn() == ExplorerFolderProxy::kRelevanceColumn; });
        connect(search_, &ExplorerSearchSession::activeChanged, this, &TabPage::onSearchActiveChanged);
        connect(search_, &ExplorerSearchSession::progressChanged, this, &TabPage::updateSearchStatus);
        connect(search_, &ExplorerSearchSession::rowsGone, this, [this] {
            static_cast<ExplorerFolderProxy*>(proxyModel_)->refreshSearchFilter();   // rows reported gone by a revalidated snapshot
        });
    }
    if(!getFilterStr().isEmpty()) {
        setFilterStr(QString());
        applyFilter();
    }
    search_->setText(text, path(), proxyModel_->showHidden());
}

void TabPage::onSearchActiveChanged(bool active) {
    auto* proxy = static_cast<ExplorerFolderProxy*>(proxyModel_);
    QAbstractItemView* view = folderView_->childView();
    if(active) {
        savedSortColumn_ = proxy->sortColumn();
        savedSortOrder_ = proxy->sortOrder();
        proxy->setSourceModel(search_->model());
        proxy->sort(ExplorerFolderProxy::kRelevanceColumn, Qt::AscendingOrder);   // relevance first; a click on a column sorts by it
        QList<int> hidden = hiddenLogical_;
        hidden.removeAll(int(Fm::FolderModel::ColumnFileOwner));   // "Pasta"
        if(!hidden.contains(ExplorerFolderProxy::kRelevanceColumn)) hidden << ExplorerFolderProxy::kRelevanceColumn;
        applyingColumns_ = true;
        folderView_->setHiddenColumns(hidden);
        applyingColumns_ = false;
        if(view) search_->attachEmptyLabel(view->viewport());
    }
    else {
        proxy->setSourceModel(folderModel_);
        if(savedSortColumn_ >= 0) proxy->sort(savedSortColumn_, savedSortOrder_);
        applyingColumns_ = true;
        folderView_->setHiddenColumns(hiddenLogical_);
        applyingColumns_ = false;
        if(viewBeforeSearch_) {
            const ViewBeforeSearch before = *std::exchange(viewBeforeSearch_, std::nullopt);
            clearExplorerViewMode();
            explorerViewChoice_ = before.choice;
            setViewMode(before.mode);
            if(auto* window = qobject_cast<MainWindow*>(this->window())) window->viewModeChanged(this);
        }
        applyDetailsColumns();
        if(defaultPending_) applyFolderViewDefault();   // the default changed during the search
    }
    updateSearchStatus();
}

void TabPage::updateSearchStatus() {
    if(!searchActive()) {
        statusText_[StatusTextNormal] = formatStatusText();
        Q_EMIT statusChanged(StatusTextNormal, statusText_[StatusTextNormal]);
        return;
    }
    const int shown = proxyModel_->rowCount();
    QString text;
    if(search_->running()) text = tr("Pesquisando… %1").arg(explorerStatusTotalText(shown));
    else if(shown == 0) text = QCoreApplication::translate("ExplorerFileDialog", "Nenhum item corresponde à pesquisa.");
    else text = explorerStatusTotalText(shown);
    if(!search_->running() && search_->pdfWithoutTool() > 0)   // PDFs were found but their text could not be read: say why, once, at the end
        text += QStringLiteral("  —  ") + tr("Conteúdo de PDFs não pesquisado: instale poppler-utils");
    statusText_[StatusTextNormal] = text;
    Q_EMIT statusChanged(StatusTextNormal, text);
}

} // namespace PCManFM
