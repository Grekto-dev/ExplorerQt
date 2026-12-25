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


#include "explorersearchmodel.h"
#include "view.h"
#include <QDir>
#include <QContextMenuEvent>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>
#include "application.h"
#include "settings.h"
#include "application.h"
#include "mainwindow.h"
#include "tabpage.h"
#include "launcher.h"
#include "explorerbounded.h"
#include "explorerchrome.h"
#include "explorerrenameprompts.h"
#include "explorernewmenu.h"
#include "explorerproperties.h"
#include "explorerfileprompts.h"
#include "explorericons.h"
#include "explorercleanicon.h"
#include "explorercontextmenu.h"
#include <QAction>
#include <QApplication>
#include <QPainter>
#include <QProxyStyle>
#include <QStyleOption>
#include <QDropEvent>
#include <QLabel>
#include <QHeaderView>
#include <QCursor>
#include <QLineEdit>
#include <QTextEdit>
#include <QPointer>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTreeView>
#include <QListView>
#include <QScrollBar>
#include <QWheelEvent>
#include <QPaintEvent>
#include "explorercontent.h"
#include "explorerdragdrop.h"
#include <QChildEvent>
#include <QFileInfo>
#include "exploreranimation.h"
#include "explorertokens.h"
#include <QMimeData>
#include <QTimer>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/folderitemdelegate.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <functional>
#include <cstdlib>
#include <sys/stat.h>
#include <utility>

namespace PCManFM {
namespace {

// D6 modern context menu: the clean art (`open-in-new-tab`, `open-in-new-window`, `terminal`) only while the clean set is active and has
// the name; otherwise the previous freedesktop name resolves through the icon theme exactly as before.
QIcon menuIcon(const QString& cleanName, const QString& themeName) {
    if(const QIcon art = ExplorerCleanIcon::cleanArt(cleanName); !art.isNull()) return art;
    return QIcon::fromTheme(themeName);
}

bool g_shiftMenu = false;          // the menu being built was asked for with Shift + right click: the classic one, with its extra rows (as on Windows)
bool g_forceClassicMenu = false;   // set while showClassicMenu() builds the classic menu of a target the modern menu was opened on

} // namespace

View::View(Fm::FolderView::ViewMode _mode, QWidget* parent):
    Fm::FolderView(_mode, parent) {

    // Keep the observed selection treatment local to this folder view. Each
    // child style gets an independent base, never qApp's shared style.
    applyRubberBandStyle();

    Settings& settings = static_cast<Application*>(qApp)->settings();
    updateFromSettings(settings);
}

View::~View() = default;

void View::applyRubberBandStyle() {
    auto* child = childView();
    if(!child) {
        return;
    }
    // w39 (lote A): the uniform-height flag goes on BEFORE the style/palette/sheet below. A tree libfm creates for a mode switch already holds the
    // model (50 000 rows) and each of those calls re-polishes it and lays the rows out again: without the flag Qt asks the delegate and the style for
    // the height of EVERY row each time (9.4 s of CPU for 50 000 rows, 0.04 s with the flag first, same pixels). Only the flag moves up: the
    // re-layout further down (and healUniformRows) still cover the A4 trap (the uniform height cached as -1 by a layout that ran without sections).
    auto* tree = qobject_cast<QTreeView*>(child);
    const bool wasUniform = tree && tree->uniformRowHeights();
    if(tree) tree->setUniformRowHeights(true);
    // setViewMode(sameMode) keeps this widget. QSS may wrap child->style(),
    // so locate our explicitly parented proxy instead of inspecting that wrapper.
    ExplorerContentStyle* localStyle = nullptr;
    for(auto* object : child->children()) {
        if((localStyle = dynamic_cast<ExplorerContentStyle*>(object))) break;
    }
    if(!localStyle) {
        localStyle = new ExplorerContentStyle(qApp->style()->objectName());
        localStyle->setParent(child);
        child->setStyle(localStyle);
    }
    child->viewport()->installEventFilter(this);
    child->installEventFilter(this);
    // Phase 5 content: Explorer rows/header/scrollbars, local to this view (the QSS is ONE line for integration).
    explorerDark_ = ExplorerAnimation::darkMode();
    explorerApplyContentTheme(child, explorerDark_);
    if(tree) {
        tree->setIndentation(0);
        // w28 (A4): every Details row is kRowHeight tall (ExplorerContentStyle::sizeFromContents answers the same height for any cell: no multi-line
        // labels, no per-row icon size, no per-row font), so the tree may measure ONE row instead of asking the delegate/style for each of the
        // (50 000) rows on every layout: that was 26-49 % of the CPU of scrolling / sorting / opening in this mode. tests/w28perf proves the rows
        // and the pixels are the same as without it.
        // A tree that libfm created for a mode switch already holds the rows it laid out without the flag: Qt measures the uniform height while it
        // lays the rows out, so lay them out again once (without it the rows of a switch list/icons -> Details had height -1 and were not painted).
        if(!wasUniform && tree->model() && tree->model()->rowCount() > 0) tree->doItemsLayout();
        QTimer::singleShot(0, this, [this] { healUniformRows(); });
        tree->header()->setStyle(localStyle);   // header paints through the same local style (never the app style)
        tree->header()->setSectionsClickable(true);
        tree->header()->setHighlightSections(false);
        tree->header()->setMouseTracking(true);
        tree->header()->viewport()->setMouseTracking(true);
        tree->header()->viewport()->setAttribute(Qt::WA_Hover, true);   // hover fill on header sections
        tree->header()->setMinimumSectionSize(40);
        tree->header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    }
    if(!emptyLabel_) {
        emptyLabel_ = new QLabel(child->viewport());
        emptyLabel_->setObjectName(QStringLiteral("explorerEmptyLabel"));
        emptyLabel_->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        emptyLabel_->hide();
    }
    else if(emptyLabel_->parentWidget() != child->viewport()) {
        emptyLabel_->setParent(child->viewport());
    }
    // w28 (A3): the text is decided from the model's and the folder's signals (watchEmptyLabelSources), not by a 200 ms timer that woke the
    // process 5 times a second for ever (also with the window minimised); this is the update of a (re)created child view.
    scheduleEmptyLabelUpdate();
}

// The "folder is empty" text depends on: the rows of the (filtered) proxy, whether the folder finished loading, the palette/language/font
// and the viewport's size. Each of them calls this; the calls of one burst (50 000 inserted rows) run ONE update from the event loop.
void View::scheduleEmptyLabelUpdate() {
    if(emptyUpdateQueued_) return;
    emptyUpdateQueued_ = true;
    QTimer::singleShot(0, this, [this] {
        emptyUpdateQueued_ = false;
        watchFolderForEmptyLabel();
        updateEmptyLabel();
        healUniformRows();
    });
}

// w28 (A4): with uniformRowHeights Qt measures the one row height while it lays the rows out; a layout that ran before the header had its
// sections (or before the style was local) leaves the height at -1 and every row has an empty rect (no hover plate, no drop row, no auto-scroll).
// The rows are all kRowHeight tall, so when the first row has no height the tree lays itself out again.
void View::healUniformRows() {
    auto* tree = qobject_cast<QTreeView*>(childView());
    if(!tree || !tree->uniformRowHeights() || !tree->model() || tree->model()->rowCount() <= 0) return;
    if(tree->visualRect(tree->model()->index(0, 0)).height() <= 0) tree->doItemsLayout();
}

// FolderView::folder() dereferences the proxy's source model, which a page that has not entered a folder yet does not have.
std::shared_ptr<Fm::Folder> View::safeFolder() const {
    auto* proxy = model();
    auto* source = proxy ? qobject_cast<Fm::FolderModel*>(proxy->sourceModel()) : nullptr;
    return source ? source->folder() : nullptr;
}

void View::watchEmptyLabelSources() {
    for(const auto& c : std::as_const(emptyConnections_)) disconnect(c);
    emptyConnections_.clear();
    auto* proxy = model();
    if(proxy) {
        const auto schedule = [this] { scheduleEmptyLabelUpdate(); };
        emptyConnections_ << connect(proxy, &QAbstractItemModel::rowsInserted, this, schedule)
                          << connect(proxy, &QAbstractItemModel::rowsRemoved, this, schedule)
                          << connect(proxy, &QAbstractItemModel::modelReset, this, schedule)
                          << connect(proxy, &QAbstractItemModel::layoutChanged, this, schedule)
                          << connect(proxy, &QAbstractProxyModel::sourceModelChanged, this, [this] { watchFolderForEmptyLabel(); scheduleEmptyLabelUpdate(); });
    }
    watchFolderForEmptyLabel();
    scheduleEmptyLabelUpdate();
}

// The folder of the proxy's source model: its loading state flips the text (a folder that is still loading is not "empty").
void View::watchFolderForEmptyLabel() {
    const auto current = safeFolder();
    if(current.get() == watchedFolder_.data()) return;
    if(watchedFolder_) disconnect(watchedFolder_.data(), nullptr, this, nullptr);
    watchedFolder_ = current.get();
    if(watchedFolder_) {
        connect(watchedFolder_.data(), &Fm::Folder::startLoading, this, &View::scheduleEmptyLabelUpdate);
        connect(watchedFolder_.data(), &Fm::Folder::finishLoading, this, &View::scheduleEmptyLabelUpdate);
    }
}

void View::reapplyContentTheme() {
    auto* child = childView();
    if(!child) return;
    const bool dark = ExplorerAnimation::darkMode();
    const ExplorerContentTokens t = explorerContentTokens(dark);
    const QPalette p = child->palette();
    if(dark == explorerDark_ && p.color(QPalette::Active, QPalette::Text) == t.text && p.color(QPalette::Active, QPalette::Base) == t.background) return;   // still in step
    explorerDark_ = dark;
    explorerApplyContentTheme(child, dark);
}

void View::updateEmptyLabel() {
    auto* child = childView();
    if(!child || !emptyLabel_ || emptyLabel_->parentWidget() != child->viewport()) return;
    const auto shownFolder = safeFolder();
    const bool empty = model() && model()->rowCount() == 0 && shownFolder && shownFolder->isLoaded();
    if(empty) {
        const QColor c = explorerContentTokens(explorerDark_).secondaryText;
        QPalette p = emptyLabel_->palette();
        p.setColor(QPalette::WindowText, c);
        emptyLabel_->setPalette(p);
        emptyLabel_->setText(QCoreApplication::translate("ExplorerContent", "This folder is empty."));
        emptyLabel_->adjustSize();
        emptyLabel_->move((child->viewport()->width() - emptyLabel_->width()) / 2, 10);
        emptyLabel_->raise();
    }
    emptyLabel_->setVisible(empty);
}

// The menu is built from the SELECTION. A right press selects the item under the pointer, except with Shift or Ctrl held: Qt leaves the selection alone
// then, and the menu (Delete, Cut...) acted on whatever was selected before, or was the one of the empty area. An item outside the selection is always
// selected first; one that belongs to it keeps the whole selection.
void View::selectForMenu(const QPoint& pos) {
    auto* child = childView();
    auto* selection = child ? child->selectionModel() : nullptr;
    if(!selection) return;
    const QModelIndex index = child->indexAt(child->viewport()->mapFrom(this, pos));   // the item libfm takes for the menu
    if(!index.isValid() || selection->isSelected(index)) return;
    QItemSelectionModel::SelectionFlags how = QItemSelectionModel::ClearAndSelect;
    if(viewMode() == Fm::FolderView::DetailedListMode) how |= QItemSelectionModel::Rows;
    selection->setCurrentIndex(index, how);
}

bool View::event(QEvent* event) {
    if(event->type() == QEvent::ContextMenu) {
        // Menu key / Shift+F10 (not the right button): the first button of the icon row takes the focus when the menu opens (explorerSetKeyboardContextMenu).
        // The menu is built and run inside this event, so the flag only has to outlive the call.
        const auto* ce = static_cast<QContextMenuEvent*>(event);
        explorerSetKeyboardContextMenu(ce->reason() == QContextMenuEvent::Keyboard);
        if(ce->reason() == QContextMenuEvent::Mouse) selectForMenu(ce->pos());
        g_shiftMenu = ce->reason() == QContextMenuEvent::Mouse && ce->modifiers().testFlag(Qt::ShiftModifier);   // (Shift+F10 is the keyboard's own way to the menu)
        const bool handled = Fm::FolderView::event(event);
        g_shiftMenu = false;
        explorerSetKeyboardContextMenu(false);
        return handled;
    }
    switch(event->type()) {   // the label's ink / text / size follow these (w28: they used to be picked up by the 200 ms timer)
    case QEvent::LanguageChange: case QEvent::FontChange: case QEvent::ApplicationFontChange: case QEvent::StyleChange:
        scheduleEmptyLabelUpdate();
        break;
    default: break;
    }
    if(event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::PaletteChange) {
        const auto sync = [this] {
            const bool dark = ExplorerAnimation::darkMode();
            if(dark != explorerDark_ && childView()) {
                explorerDark_ = dark;
                explorerApplyContentTheme(childView(), dark);
            }
        };
        sync();
        // QApplication::setPalette re-resolves every widget's palette (and re-polishes the styled ones, which restores the palette saved before
        // their sheet) AFTER this event: the child view's ink must be set again one turn later or a live change leaves the old colour (wave 22).
        if(!themeRecheckQueued_) {
            themeRecheckQueued_ = true;
            QTimer::singleShot(0, this, [this] { themeRecheckQueued_ = false; reapplyContentTheme(); scheduleEmptyLabelUpdate(); });
        }
    }
    return Fm::FolderView::event(event);
}

void View::setViewMode(Fm::FolderView::ViewMode mode) {
    leftGesture_ = false;
    if(zoomStep_ && mode == viewMode()) return;   // only the size changes: the same list, already dressed (dressing it again lays every item out again)
    // w28 (UBSan F2): libfm deletes the child view when the mode crosses list <-> tree, while childView() still points at it: the filter would be
    // called with a half-destroyed widget (no QAbstractScrollArea left). Leave the old child's events alone first; applyRubberBandStyle() below
    // installs the filter again on whichever child the view has afterwards.
    if(mode != viewMode()) {
        if(auto* old = childView()) {
            old->removeEventFilter(this);
            if(old->viewport()) old->viewport()->removeEventFilter(this);
        }
    }
    Fm::FolderView::setViewMode(mode);
    installPlateSelection();   // a recreated child view has a new selection model
    syncThumbnailSize();   // libfm gives the thumbnail loader the edge of the mode, which in "Ícones grandes" is the (bigger) icon edge
    applyRubberBandStyle();
}

int View::iconEdgeFor(Fm::FolderView::ViewMode mode, int nominalEdge) {
    if(mode != Fm::FolderView::ThumbnailMode) return nominalEdge;
    const auto* xl = explorerViewModeSpec("xl");   // "Ícones extra grandes" keeps its 256 px: only the modes below it are "Ícones grandes"
    if(xl && nominalEdge >= xl->libfmIconPx) return nominalEdge;
    return qRound(nominalEdge * ExplorerTokens::kLargeIconScale);
}

int View::iconEdgeBetween(int px) {
    const int m = explorerViewModeSpec("m")->libfmIconPx, l = explorerViewModeSpec("l")->libfmIconPx, xl = explorerViewModeSpec("xl")->libfmIconPx;
    if(px <= m || px >= xl) return px;
    const double extra = l * (ExplorerTokens::kLargeIconScale - 1.0);   // at "l"; none at "m" and at "xl"
    return qRound(px + extra * (px <= l ? double(px - m) / (l - m) : double(xl - px) / (xl - l)));
}

void View::setIconSize(Fm::FolderView::ViewMode mode, QSize size, bool between) {
    nominalIcon_[mode - FirstViewMode] = size;
    between_[mode - FirstViewMode] = between;
    const int edge = between ? iconEdgeBetween(size.width()) : iconEdgeFor(mode, size.width());
    Fm::FolderView::setIconSize(mode, edge == size.width() ? size : QSize(edge, edge));
    syncThumbnailSize();
}

// ---- p20: Ctrl + wheel (docs/fidelity/ctrl-wheel-zoom.md) ------------------------------------------------------------------------------------
// The size of the icons changes in the view that is there; libfm makes another one only between Details and the rest, and that one starts with nothing
// selected and nothing current.
void View::beginZoomStep() {
    zoomStep_.reset();
    auto* child = childView();
    if(!child || !model()) return;
    ZoomStep step;
    if(auto* selection = child->selectionModel()) {
        step.selection = selection->selection();
        step.current = selection->currentIndex();
    }
    step.place = zoomPlace();
    step.focused = child->hasFocus();
    zoomStep_ = step;
    if(auto* proxy = dynamic_cast<ExplorerFolderProxy*>(model())) proxy->holdThumbnails();
    // libfm tells every row changed at each new thumbnail size; the new layout asks every row anyway
    model()->blockSignals(true);
}

// Where the list stands, for the rule of placeZoomStep(): the bar it scrolls with, the length of a row (icons) or of everything (small icons, whose columns
// are as wide as their names) and the part of the viewport under the first row's top.
View::ZoomPlace View::zoomPlace() const {
    ZoomPlace p;
    auto* list = qobject_cast<QListView*>(childView());
    if(!list || !list->model() || list->model()->rowCount() == 0) return p;   // Details has one size: nothing to scale
    const auto* delegate = qobject_cast<const Fm::FolderItemDelegate*>(list->itemDelegateForColumn(Fm::FolderModel::ColumnFileName));
    if(list->viewMode() == QListView::IconMode && delegate) {
        p.bar = list->verticalScrollBar();
        p.unit = delegate->itemSize().height();
        p.reach = list->viewport()->height() - (list->visualRect(list->model()->index(0, 0)).top() + p.bar->value());
    }
    else {
        p.bar = list->horizontalScrollBar();
        p.unit = p.bar->maximum() + p.bar->pageStep();
        p.reach = list->viewport()->width();
    }
    p.value = p.bar->value();
    return p;
}

// Windows scales the scroll position with the height of the rows, around the BOTTOM edge of the list, whatever is under the pointer or selected
// (measured); a list at its top stays there. A step to another mode starts at the top.
void View::placeZoomStep(const ZoomPlace& before, bool sameLayout) {
    auto* child = childView();
    const ZoomPlace now = zoomPlace();
    if(sameLayout && before.bar && before.bar == now.bar && before.value > 0 && before.unit > 0) now.bar->setValue(qRound((before.value + before.reach) * now.unit / before.unit - before.reach));
    else {
        child->verticalScrollBar()->setValue(0);
        child->horizontalScrollBar()->setValue(0);
    }
}

void View::endZoomStep(bool sameLayout) {
    if(!zoomStep_) return;
    const ZoomStep step = *std::exchange(zoomStep_, std::nullopt);
    model()->blockSignals(false);
    auto* child = childView();
    auto* selection = child ? child->selectionModel() : nullptr;
    if(selection && selection->selection() != step.selection) {
        // a list selects the name cells, the details view whole rows
        const int last = qobject_cast<QTreeView*>(child) ? model()->columnCount() - 1 : 0;
        QItemSelection rows;
        for(const auto& range : step.selection) rows.select(model()->index(range.top(), 0), model()->index(range.bottom(), last));
        selection->select(rows, QItemSelectionModel::ClearAndSelect);
    }
    if(selection && step.current.isValid() && selection->currentIndex() != step.current) selection->setCurrentIndex(step.current, QItemSelectionModel::NoUpdate);
    if(child) {
        if(step.focused && !child->hasFocus()) { child->show(); child->setFocus(); }   // (the new list of a step into or out of Details)
        child->doItemsLayout();   // now: the place in the list is found in the new layout
        placeZoomStep(step.place, sameLayout);
    }
    if(!zoomSettle_) {
        zoomSettle_ = new QTimer(this);
        zoomSettle_->setSingleShot(true);
        zoomSettle_->setInterval(kZoomSettleMs);
        connect(zoomSettle_, &QTimer::timeout, this, [this] {
            auto* proxy = dynamic_cast<ExplorerFolderProxy*>(model());
            if(!proxy) return;
            proxy->releaseThumbnails();
            if(childView()) childView()->viewport()->update();   // what is painted asks for its picture
        });
    }
    zoomSettle_->start();
}

void View::setModel(Fm::ProxyFolderModel* model) {
    Fm::FolderView::setModel(model);
    installPlateSelection();   // QAbstractItemView::setModel made a new selection model
    watchEmptyLabelSources();
    syncThumbnailSize();
    disconnect(hiddenConnection_);
    if(model) hiddenConnection_ = connect(model, &Fm::ProxyFolderModel::sortFilterChanged, this, &View::syncSearchHidden);
}

// "Show hidden files" switched while the results of a search are on screen (menu, Ctrl+H, Folder Options): the search looks for them now.
void View::syncSearchHidden() {
    auto* page = qobject_cast<TabPage*>(parentWidget());
    if(page && page->searchActive()) page->searchSession()->setShowHidden(model()->showHidden());
}

// libfm asks the model for thumbnails of the SAME edge as the icon of the mode. Where the icon edge was enlarged the thumbnails go back to the nominal
// edge (their cache, their size on disk and on screen are the old ones: the delegate centres the smaller picture in the cell). Nothing is loaded in
// between: thumbnails are requested lazily, from data(), after this returns.
void View::syncThumbnailSize() {
    const auto mode = viewMode();
    auto* proxy = model();
    const QSize nominal = nominalIcon_[mode - FirstViewMode];
    const bool enlarged = proxy && nominal.isValid() && iconSize(mode) != nominal;
    if(auto* explorerProxy = dynamic_cast<ExplorerFolderProxy*>(proxy)) explorerProxy->setCentreThumbnails(enlarged);
    if(!enlarged) return;
    proxy->setThumbnailSize(nominal.width());
}

namespace {
// The row under the REAL cursor (QCursor::pos mapped to the viewport), never from an event: events are queued, so on a fast move the
// event position lags behind the pointer (the row would blink off), and a stale/synthetic hover event must not light a row when the
// pointer is not over the viewport. `atPaint`: called with no pointer event; then only a pointer that really is over this viewport
// (not under a menu or another window) re-resolves the row; the Leave events keep deciding when it is elsewhere.
void syncHoverRow(QAbstractItemView* child, bool atPaint) {
    QWidget* vp = child->viewport();
    const QPoint global = QCursor::pos();
    const QPoint pos = vp->mapFromGlobal(global);
    const bool real = vp->rect().contains(pos);
    if(atPaint) {
        if(!real) return;
        const QWidget* top = QApplication::widgetAt(global);
        if(top && top != vp && !vp->isAncestorOf(top)) return;
    }
    const int row = real ? explorerHoverRowAt(child, pos) : 0;
    if(child->property("explorerHoverRow").toInt() != row) {
        child->setProperty("explorerHoverRow", row);
        vp->update();
    }
}
}

// p12 (hit area): QListView's rubber band selects by CELL; the plate selection model narrows a band to the plates it touches. libfm connects
// its selection slot to the model the view had: the connection is made again to the new one, and the old model goes away.
void View::installPlateSelection() {
    auto* list = qobject_cast<QListView*>(childView());
    if(!list || !list->model()) return;
    QItemSelectionModel* old = list->selectionModel();
    if(dynamic_cast<ExplorerPlateSelectionModel*>(old)) return;
    auto* plate = new ExplorerPlateSelectionModel(list, list->model());
    if(old) {
        plate->select(old->selection(), QItemSelectionModel::ClearAndSelect);
        if(old->currentIndex().isValid()) plate->setCurrentIndex(old->currentIndex(), QItemSelectionModel::NoUpdate);
    }
    connect(list->model(), &QObject::destroyed, plate, &QObject::deleteLater);
    list->setSelectionModel(plate);
    connect(plate, &QItemSelectionModel::selectionChanged, this, &Fm::FolderView::onSelectionChanged);
    if(old) {
        disconnect(old, nullptr, this, nullptr);
        old->deleteLater();
    }
}

// p12 (hit area): in the icon modes the item under the pointer is the one whose PLATE contains it (explorerItemAt), for clicks, double
// clicks, drags, context menus and the rubber band alike. libfm's own indexAt() answers only on the icon and the label: a press on the rest
// of the plate is delivered to the view at the same offset from the icon's centre (and so are its moves and its release, so Qt's drag
// distance is unchanged); a left press outside every plate starts a rubber band that only selects the plates it touches.
bool View::routePointer(QAbstractItemView* child, QEvent* event) {
    auto* list = qobject_cast<QListView*>(child);
    if(routing_ || !list || list->viewMode() != QListView::IconMode) return false;
    auto* plate = dynamic_cast<ExplorerPlateSelectionModel*>(list->selectionModel());
    QWidget* vp = list->viewport();
    const auto resend = [&](QMouseEvent* me, const QPoint& delta) {
        QMouseEvent moved(me->type(), me->position() + QPointF(delta), me->scenePosition() + QPointF(delta), me->globalPosition(), me->button(), me->buttons(),
                          me->modifiers(), me->pointingDevice());
        moved.setTimestamp(me->timestamp());
        routing_ = true;
        QCoreApplication::sendEvent(vp, &moved);
        routing_ = false;
        me->accept();   // handled at the moved point: QApplication must not offer the original to the parents as well
        return true;
    };
    switch(event->type()) {
    case QEvent::MouseButtonPress: case QEvent::MouseButtonDblClick: {
        auto* me = static_cast<QMouseEvent*>(event);
        const QPoint pos = me->position().toPoint();
        const QModelIndex hit = explorerItemAt(list, pos);
        if(plate && me->button() == Qt::LeftButton) {
            if(hit.isValid()) plate->endBand();
            else plate->beginBand(pos, me->modifiers() & Qt::ShiftModifier);
        }
        pressRouted_ = false;
        if(!hit.isValid() || list->indexAt(pos) == hit) return false;
        pressRouted_ = true;
        routeDelta_ = explorerLibfmHitPoint(list, hit) - pos;
        return resend(me, routeDelta_);
    }
    case QEvent::MouseMove: {
        auto* me = static_cast<QMouseEvent*>(event);
        if(plate && plate->banding()) plate->moveBand(me->position().toPoint());
        if(pressRouted_ && me->buttons() != Qt::NoButton) return resend(me, routeDelta_);
        return false;
    }
    case QEvent::MouseButtonRelease: {
        auto* me = static_cast<QMouseEvent*>(event);
        const QPoint delta = pressRouted_ ? routeDelta_ : QPoint();
        if(me->buttons() == Qt::NoButton) pressRouted_ = false;
        if(!plate || !plate->banding()) return delta.isNull() ? false : resend(me, delta);
        plate->moveBand(me->position().toPoint());
        resend(me, delta);   // Qt ends the band (and finalises its selection) while the filter still narrows it
        if(me->button() == Qt::LeftButton) plate->endBand();
        return true;
    }
    case QEvent::ContextMenu: {
        auto* ce = static_cast<QContextMenuEvent*>(event);
        const QModelIndex hit = explorerItemAt(list, ce->pos());
        if(!hit.isValid() || list->indexAt(ce->pos()) == hit) return false;
        QContextMenuEvent moved(ce->reason(), explorerLibfmHitPoint(list, hit), ce->globalPos(), ce->modifiers());
        routing_ = true;
        QCoreApplication::sendEvent(vp, &moved);
        routing_ = false;
        ce->accept();   // an ignored event would travel on to FolderView a second time (a second menu)
        return true;
    }
    default: return false;
    }
}

bool View::eventFilter(QObject* watched, QEvent* event) {
    if(auto* child = childView()) {
        if(watched == child->viewport()) {
            // p12: slow click to rename; fed with the event as the user made it (routePointer may re-send it at another point and eat it)
            if(!routing_) ExplorerRename::trackSlowClick(this, child, event);
            if(routePointer(child, event)) return true;
            if(event->type() == QEvent::Wheel) {
                auto* wheel = static_cast<QWheelEvent*>(event);
                const auto* delegate = qobject_cast<Fm::FolderItemDelegate*>(child->itemDelegateForColumn(Fm::FolderModel::ColumnFileName));
                if(ExplorerZoom::wants(*wheel) && !(delegate && delegate->hasEditor())) {   // (libfm keeps the list still while a name is edited)
                    const int steps = zoomWheel_.feed(*wheel);
                    if(steps != 0) Q_EMIT zoomWheel(steps);
                    wheel->accept();
                    return true;   // the list does not scroll
                }
                zoomWheel_.reset();
            }
            switch(event->type()) {
            case QEvent::MouseMove: case QEvent::HoverMove: case QEvent::HoverEnter:
                syncHoverRow(child, false);
                break;
            case QEvent::Paint:
                // The hovered item is a ROW NUMBER and only pointer events moved it: after a wheel scroll, a layout change (mode, window
                // size, grid reflow) or a model change with the pointer parked, the number named an item that is no longer under the
                // cursor. Every such change ends in a repaint of the viewport, so the row is resolved again before painting.
                syncHoverRow(child, true);
                // w7: Explorer lights the whole item in the icon modes; paint the plates under the delegate's icon and label
                if(auto* list = qobject_cast<QListView*>(child)) {
                    if(list->viewMode() == QListView::IconMode) {
                        QPainter p(child->viewport());
                        explorerPaintCellPlates(list, &p, static_cast<QPaintEvent*>(event)->region());
                    }
                }
                break;
            case QEvent::ToolTip:
                if(explorerShowItemTip(child, static_cast<QHelpEvent*>(event))) return true;   // w17: the measured Explorer infotip box
                break;
            case QEvent::Leave: case QEvent::HoverLeave:
                // also when the property was never set: the item views' own State_MouseOver (fallback) must not outlive the pointer
                if(!child->property("explorerHoverRow").isValid() || child->property("explorerHoverRow").toInt() != 0) {
                    child->setProperty("explorerHoverRow", 0);
                    child->viewport()->update();
                }
                break;
            case QEvent::MouseButtonPress:
                child->setProperty("explorerKeyboardFocus", false);   // focus rectangle only after keyboard use
                break;
            case QEvent::Resize:
                scheduleEmptyLabelUpdate();
                break;
            case QEvent::ChildAdded: {
                // An item editor was parented to the viewport. libfm-qt's FolderItemDelegate::setEditorData selects 0..lastIndexOf('.'),
                // which is empty for a dotfile ('.bashrc'); Windows selects the whole name. Wait two event-loop turns: libfm applies its
                // own selection from a queued 0 ms timer created after this child.
                QPointer<QObject> editor = static_cast<QChildEvent*>(event)->child();
                ExplorerRename::EditorFilter::attach(this, editor.data());   // L3: invalid-character balloon, extension / name-taken boxes
                QTimer::singleShot(0, this, [editor] {
                    if(!editor) return;   // the editor may already be gone: a null timer context would run the lambda anyway
                    QTimer::singleShot(0, editor.data(), [editor] {
                        if(auto* le = qobject_cast<QLineEdit*>(editor.data())) {
                            if(le->text().lastIndexOf(QLatin1Char('.')) == 0 && le->selectedText().isEmpty()) le->selectAll();
                        }
                        else if(auto* te = qobject_cast<QTextEdit*>(editor.data())) {
                            if(te->toPlainText().lastIndexOf(QLatin1Char('.')) == 0 && te->textCursor().selectedText().isEmpty()) te->selectAll();
                        }
                    });
                });
                break;
            }
            default: break;
            }
        }
        else if(watched == child && event->type() == QEvent::KeyPress) {
            if(!child->property("explorerKeyboardFocus").toBool()) {
                child->setProperty("explorerKeyboardFocus", true);
                child->viewport()->update();
            }
        }
    }
    // Wave 26: drag and drop as Explorer does it (docs/fidelity/drag-drop.md). A QDrag created by the child view is dressed by the session
    // (card, arrow cursor); the viewport's drag events pick the action, the target highlight, the tip label and the auto-scroll.
    if(childView() && watched == childView() && event->type() == QEvent::ChildAdded) {
        ExplorerDnd::Session::instance().watchChild(static_cast<QChildEvent*>(event)->child(), childView());
    }
    if(childView() && watched == childView()->viewport()) {
        switch(event->type()) {
        case QEvent::DragEnter: case QEvent::DragMove: case QEvent::DragLeave: case QEvent::Drop:
            if(handleDrag(event)) return true;
            break;
        default: break;
        }
    }
    return Fm::FolderView::eventFilter(watched, event);
}

void View::clearDropFeedback() {
    if(auto* c = childView()) {
        if(c->property("explorerDropRow").toInt() != 0) {
            c->setProperty("explorerDropRow", 0);
            c->viewport()->update();
        }
    }
    ExplorerDnd::Session::instance().hideTip();
    if(autoScroll_) autoScroll_->stop();
}

bool View::handleDrag(QEvent* event) {
    using namespace ExplorerDnd;
    const QEvent::Type type = event->type();
    if(type == QEvent::DragLeave) { leftGesture_ = false; clearDropFeedback(); return false; }
    auto* drop = dynamic_cast<QDropEvent*>(event);   // QDragEnterEvent and QDragMoveEvent derive from it (a bare QEvent of the type carries nothing)
    if(!drop) { leftGesture_ = false; return false; }
    if(!model() || !childView() || !drop->mimeData() || !drop->mimeData()->hasUrls()) return false;
    const DropUrls dropUrls = classifyDrop(drop->mimeData());   // (analysed once per drag, not at every move)
    if(dropUrls.count == 0) return false;   // (an empty list is nobody's drop)
    // Qt/XDND reports NoButton at the release: the gesture is the one seen during the moves
    const bool left = drop->buttons() == Qt::LeftButton || (type == QEvent::Drop && drop->buttons() == Qt::NoButton && leftGesture_);
    if(type != QEvent::Drop) leftGesture_ = drop->buttons() == Qt::LeftButton;
    if(!left || drop->mimeData()->hasFormat(QStringLiteral("XdndDirectSave0"))) { clearDropFeedback(); return false; }   // other buttons / direct save: the upstream rules (menu)
    Fm::FilePath destination = path();
    QString destinationName;
    int row = -1;
    const QModelIndex index = explorerItemAt(childView(), drop->position().toPoint());   // p12: the plate is the drop target in the icon modes
    const auto info = model()->fileInfoFromIndex(index);
    if(index.isValid() && info && info->isDir()) { destination = info->path(); destinationName = info->displayName(); row = index.row(); }
    else if(auto folder = folderInfo()) destinationName = folder->displayName();
    if(!destination || !destination.isNative()) { clearDropFeedback(); return false; }   // computer:///, trash:///, network...: not a drop onto a local folder
    const QString destinationLocal = QString::fromUtf8(destination.localPath().get());
    if(destinationName.isEmpty()) destinationName = QFileInfo(destinationLocal).fileName();
    // Local files are decided here; the Recycle Bin / network shares / phones (trash:///, smb://, sftp://, mtp://...) copy by default (Shift moves);
    // hostile or foreign URLs (file://host/..., no scheme, http:, recent:...) are refused.
    const QStringList& sources = dropUrls.paths;
    if(dropUrls.kind == UrlKind::Rejected) {
        clearDropFeedback();
        if(type == QEvent::Drop) ExplorerDnd::Session::instance().dropped();
        drop->setDropAction(Qt::IgnoreAction); drop->ignore();
        return true;
    }
    Request request;
    request.sources = sources;
    request.nonLocalSources = dropUrls.kind == UrlKind::Gio; request.fromTrash = dropUrls.allTrash;
    request.sourceSet = dropUrls.pathSet; request.sourceFolders = dropUrls.folders;
    request.destLocal = destinationLocal;
    request.modifiers = drop->modifiers();
    request.possible = drop->possibleActions();
    const Plan plan = planDrop(request);
    if(type == QEvent::Drop) {
        clearDropFeedback();
        Session::instance().dropped();
        leftGesture_ = false;
        if(plan.refusal == Refusal::IntoItself) {
            drop->setDropAction(Qt::IgnoreAction); drop->ignore();
            const QString name = QFileInfo(sources.first()).fileName();
            QTimer::singleShot(0, this, [this, name] { showRefusal(Refusal::IntoItself, window(), name); });
            return true;
        }
        if(!plan.ok()) { drop->setDropAction(Qt::IgnoreAction); drop->accept(); return true; }   // onto where it already is: nothing happens
        drop->setDropAction(plan.action);
        drop->accept();
        const QList<QUrl> urls = request.nonLocalSources ? drop->mimeData()->urls() : QList<QUrl>();
        QTimer::singleShot(0, this, [this, plan, sources, urls, destination] {
            Q_EMIT dropIsDecided(true);
            if(urls.isEmpty()) perform(plan, sources, destination);
            else performUrls(plan, urls, destination);
        });
        return true;
    }
    // enter / move
    const bool target = plan.ok() && row >= 0;
    const int wantRow = target ? row + 1 : 0;
    if(childView()->property("explorerDropRow").toInt() != wantRow) {
        childView()->setProperty("explorerDropRow", wantRow);
        childView()->viewport()->update();
    }
    if(!plan.ok()) {   // onto itself / onto where it already is: no label, no highlight, a plain arrow. Accepted on purpose: only an accepted
                       // drag gets its Drop, and the drop of a folder into itself must answer with the message (Explorer does)
        Session::instance().hideTip();
        drop->setDropAction(Qt::MoveAction); drop->accept();   // a plain arrow, nothing to do (Explorer shows no label here)
    } else {
        Session::instance().showTip(plan.action, destinationName);
        drop->setDropAction(plan.action); drop->accept();
    }
    if(!autoScroll_ || autoScrollArea_ != childView()) {
        delete autoScroll_;
        autoScroll_ = new AutoScroller(childView(), this);
        autoScrollArea_ = childView();
    }
    autoScroll_->pointerMoved(drop->position().toPoint());
    return true;
}

static ExplorerMenuRules::Place menuPlace(View* view) {
    using Place = ExplorerMenuRules::Place;
    if(view->model() && qobject_cast<ExplorerSearchModel*>(view->model()->sourceModel())) return Place::Search;
    const Fm::FilePath path = view->path();
    return !path ? Place::Folder : path.hasUriScheme("trash") ? Place::Trash : path.hasUriScheme("network") ? Place::Network : Place::Folder;
}

bool View::confirmOpenMany(QWidget* window, qsizetype count) {
    if(count <= 20) return true;
    return QMessageBox::question(window, tr("Many files"), tr("Do you want to open these %1 files?", nullptr, int(count)).arg(count),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes;
}

void View::onFileClicked(int type, const std::shared_ptr<const Fm::FileInfo>& fileInfo) {
    if(type == MiddleClick) {
        if(fileInfo && fileInfo->isDir()) {
            // fileInfo->path() shouldn't be used directly because
            // it won't work in places like computer:/// or network:///
            Fm::FileInfoList files;
            files.emplace_back(fileInfo);
            launchFiles(std::move(files), true);
        }
    }
    else {
        if(type == ActivatedClick) {
            if(fileLauncher()) { // launch all selected files
                auto files = selectedFiles();
                if(!files.empty() && files.front()->path().hasUriScheme("trash")) {   // Windows: an item of the Recycle Bin shows its properties, it is not opened
                    showExplorerProperties(files, window());
                    return;
                }
                if(!files.empty()) {
                    if(!confirmOpenMany(window(), qsizetype(files.size()))) {
                        return;
                    }
                    auto* launcher = dynamic_cast<Launcher*>(fileLauncher());
                    const auto& settings = static_cast<Application*>(qApp)->settings();
                    if(launcher && launcher->hasMainWindow() && settings.openActivatedFoldersInNewWindow()) {
                        // Only item activation in an Explorer view. Explicit new-tab actions,
                        // the location bar, sidebar, and CLI keep their existing routing.
                        Launcher newWindowLauncher;
                        newWindowLauncher.launchFiles(this, std::move(files));
                    }
                    else {
                        launchFiles(std::move(files));
                    }
                }
            }
        }
        else if(type == ContextMenuClick && !fileInfo && !folderInfo() && menuPlace(this) == ExplorerMenuRules::Place::Search) {
            // the empty area of the results: libfm has no menu without a folder
            Fm::FolderMenu menu(this, this);
            prepareFolderMenu(&menu);
            menu.exec(QCursor::pos());
        }
        else {
            Fm::FolderView::onFileClicked(type, fileInfo);
        }
    }
}

void View::onNewWindow() {
    Fm::FileMenu* menu = static_cast<Fm::FileMenu*>(sender()->parent());
    auto files = menu->files();
    if(files.size() == 1 && !files.front()->isDir()) {
        openFolderAndSelectFile(files.front());
    }
    else {
        Application* app = static_cast<Application*>(qApp);
        app->openFolders(std::move(files));
    }
}

void View::onNewTab() {
    Fm::FileMenu* menu = static_cast<Fm::FileMenu*>(sender()->parent());
    auto files = menu->files();
    if(files.size() == 1 && !files.front()->isDir()) {
        openFolderAndSelectFile(files.front(), true);
    }
    else {
        launchFiles(std::move(files), true);
    }
}

void View::onOpenInTerminal() {
    Application* app = static_cast<Application*>(qApp);
    Fm::FileMenu* menu = static_cast<Fm::FileMenu*>(sender()->parent());
    auto files = menu->files();
    for(auto& file: files) {
        app->openFolderInTerminal(file->path());
    }
}

void View::onSearch() {

}

// What a symbolic link of this machine points to, as an absolute path; empty for anything else and for a broken link. From what the list already
// read: nothing is asked to the disk here (the target may be on a mount that does not answer).
static QString linkTarget(const Fm::FileInfo& file) {
    if(!file.isSymlink() || !file.isNative() || file.target().empty() || !file.mimeType() || qstrcmp(file.mimeType()->name(), "inode/symlink") == 0) return QString();
    const QString target = QFile::decodeName(file.target().c_str());
    const QString dir = QFileInfo(QFile::decodeName(file.path().localPath().get())).path();
    return QDir::cleanPath(QDir::isAbsolutePath(target) ? target : dir + QLatin1Char('/') + target);
}

// Where that target really is: a ".." of the link starts at the REAL folder of the link, which is another one when the folder on screen was reached
// through a link itself. One step only (a link that points to another link shows the other link). A target beside the link keeps the path of the folder
// on screen. Empty when it is not there. Asks the disk: never on the GUI thread.
static QString realLinkTarget(const QByteArray& link, const QByteArray& target) {
    const auto real = [](const QByteArray& path) { char* r = ::realpath(path.constData(), nullptr); const QByteArray out(r); free(r); return out; };
    const QByteArray dir = link.left(qMax(link.lastIndexOf('/'), 1));
    QByteArray full = target.startsWith('/') ? target : dir + '/' + target;
    while(full.size() > 1 && full.endsWith('/')) full.chop(1);
    const QByteArray name = full.mid(full.lastIndexOf('/') + 1);
    if(name.isEmpty() || name == "." || name == "..") return QFile::decodeName(real(full));
    const QByteArray place = real(full.left(qMax(full.lastIndexOf('/'), 1)));
    struct stat st;
    if(place.isEmpty() || ::lstat(QByteArray(place + '/' + name).constData(), &st) != 0) return QString();
    const QByteArray shown = place == real(dir) ? dir : place;
    return QFile::decodeName((shown == "/" ? QByteArray() : shown) + '/' + name);
}

// Explorer opens the location in the same window (libfm's openFolderAndSelectFiles(false) would open a new one), with the item selected.
static void showInItsFolder(MainWindow* win, const Fm::FilePath& path) {
    const QPointer<TabPage> page = win->currentPage();
    if(!page) return;
    const Fm::FilePath dir = path.parent();
    if(!dir) { win->chdir(path); return; }   // the root folder is in no other
    const bool shown = page->path() == dir && page->folder() && page->folder()->isLoaded();
    win->chdir(dir);   // ends the search (TabPage::chdir)
    if(!shown) { page->setFilesToSelect(Fm::FilePathList{path}); return; }   // selected when the folder is loaded
    // the folder is on screen already (or behind the results of the search): nothing is loaded again, so nothing else would select the item
    QTimer::singleShot(0, page, [page, path, dir] {
        auto* view = page->folderView();
        if(page->searchActive() || !(page->path() == dir) || !view->model()) return;
        Fm::FileInfoList found;
        if(const auto info = view->model()->fileInfoFromPath(path)) found.push_back(info);
        view->selectFiles(found);
    });
}

void View::prepareFileMenu(Fm::FileMenu* menu) {
    Application* app = static_cast<Application*>(qApp);
    menu->setConfirmDelete(app->settings().confirmDelete());
    menu->setConfirmTrash(app->settings().confirmTrash());
    menu->setUseTrash(app->settings().useTrash());

    // D-02: "Other Applications" opens the libmenu-cache based chooser, which aborts the
    // process when its helper is missing; fall back to an executable picker in that case.
    Launcher::guardFileMenu(menu, window());

    // L3: "Renomear" edits the name in the list like F2 (the main window's action), not libfm's name dialog
    if(QAction* rename = menu->renameAction(); rename && window() && window()->metaObject()->indexOfMethod("on_actionRename_triggered()") >= 0) {
        QObject::disconnect(rename, &QAction::triggered, menu, nullptr);
        QPointer<QWidget> win(window());
        connect(rename, &QAction::triggered, this, [win] { if(win) QMetaObject::invokeMethod(win, "on_actionRename_triggered", Qt::QueuedConnection); });
    }

    // "Novo" of a selection: libfm creates in the selected folder (one folder) or in the current one -- the Windows rows, same rule
    if(QAction* create = menu->createAction()) {
        const auto& files = menu->files();
        const Fm::FilePath dir = files.size() == 1 && files.front()->isDir() ? files.front()->path() : path();
        ExplorerNewMenu::replaceLibfmMenu(create, this, dir);
    }

    // add some more menu items for dirs
    bool all_native = true;
    bool all_directory = true;
    auto files = menu->files();
    for(auto& fi: files) {
        if(!fi->isDir()) {
            all_directory = false;
        }
        else if(fi->isDir() && !fi->isNative()) {
            all_native = false;
        }
    }

    ExplorerContextMenu::FileMenuParts classicParts;   // the actions below, handed to the Windows 10 layout when it is enabled
    if(all_directory) {
        QAction* action = new QAction(menuIcon(QStringLiteral("open-in-new-tab"), QStringLiteral("tab-new")), tr("Abrir em nova &guia"), menu);
        connect(action, &QAction::triggered, this, &View::onNewTab);
        menu->insertAction(menu->separator1(), action);
        classicParts.newTab = action;

        action = new QAction(menuIcon(QStringLiteral("open-in-new-window"), QStringLiteral("window-new")), tr("Abrir em nova &janela"), menu);
        connect(action, &QAction::triggered, this, &View::onNewWindow);
        menu->insertAction(menu->separator1(), action);
        classicParts.newWindow = action;

        // TODO: add search
        // action = menu->addAction(_("Search"));

        if(all_native) {
            action = new QAction(menuIcon(QStringLiteral("terminal"), QStringLiteral("utilities-terminal")), tr("Abrir no &Terminal"), menu);
            connect(action, &QAction::triggered, this, &View::onOpenInTerminal);
            menu->insertAction(menu->separator1(), action);
            classicParts.terminal = action;
        }
    }
    else {
        if(menu->pasteAction()) { // nullptr for trash
            menu->pasteAction()->setVisible(false);
        }
        if(menu->createAction()) {
            menu->createAction()->setVisible(false);
        }

        if(folder() && folder()->path().hasUriScheme("search")
           && files.size() == 1 && !files.front()->isDir()) {
            QAction* action = new QAction(menuIcon(QStringLiteral("open-in-new-tab"), QStringLiteral("tab-new")), tr("Show in New T&ab"), menu);
            connect(action, &QAction::triggered, this, &View::onNewTab);
            menu->insertAction(menu->separator1(), action);

            action = new QAction(menuIcon(QStringLiteral("open-in-new-window"), QStringLiteral("window-new")), tr("Show in New Win&dow"), menu);
            connect(action, &QAction::triggered, this, &View::onNewWindow);
            menu->insertAction(menu->separator1(), action);
        }
    }
    // p12: in the results of the box's search, "Abrir local do arquivo" (Explorer's "Open file location") shows the item in its own folder, selected;
    // on a symbolic link, anywhere, the same row shows what the link points to (Windows: the row of a .lnk)
    if(files.size() == 1) {
        const auto file = files.front();
        const auto locationRow = [&](const QString& label, const char* name, std::function<void()> go) {
            auto* action = new QAction(label, menu);   // (no picture in the classic menu, as measured; the modern list gives it its own)
            action->setObjectName(QString::fromLatin1(name));
            connect(action, &QAction::triggered, this, std::move(go));
            menu->insertAction(menu->separator1(), action);
            return action;
        };
        const QString label = file->isDir() ? tr("Abrir &local de pasta") : tr("Abrir &local do arquivo");
        if(menuPlace(this) == ExplorerMenuRules::Place::Search)
            classicParts.openLocation = locationRow(label, "explorerOpenFileLocation", [this, path = file->path()] { if(auto* win = qobject_cast<MainWindow*>(window())) showInItsFolder(win, path); });
        else if(const QString lexical = linkTarget(*file); !lexical.isEmpty())
            classicParts.targetLocation = locationRow(label, "explorerOpenTargetLocation", [this, file, lexical] {
                const QPointer<MainWindow> win = qobject_cast<MainWindow*>(window());
                const QPointer<TabPage> page = win ? win->currentPage() : nullptr;
                if(!page) return;
                const QByteArray link(file->path().localPath().get()), target(file->target().c_str());
                explorerFindDetached([link, target] { return realLinkTarget(link, target); }, lexical, win, [win, page, from = page->path(), lexical](const QString& found) {
                    if(!win || !page || win->currentPage() != page || !(page->path() == from)) return;   // the user went somewhere else meanwhile
                    // not there any more: its folder, as far as the text of the link tells
                    showInItsFolder(win, Fm::FilePath::fromLocalPath(QFile::encodeName(found.isEmpty() ? lexical : found).constData()));
                });
            });
    }
    classicParts.place = menuPlace(this);
    classicParts.extended = g_shiftMenu;
    explorerInterceptProperties(menu, window());   // Properties opens the app's own dialog, not Fm::FilePropsDialog
    // Read at every popup, so toggling the option in Folder Options reaches all open windows immediately.
    if(ExplorerContextMenu::classicEnabled() || g_forceClassicMenu || g_shiftMenu) {
        ExplorerContextMenu::styleClassicFileMenu(menu, classicParts, !app->settings().terminal().isEmpty(), modernListHooks(menu->files()));
    }
    else {
        explorerStyleFileMenu(menu);   // top front: Windows 11 action bar (cut/copy/rename/delete) reusing these actions
        // the list of the Windows 11 menu: the same actions in the Windows order, with icons and shortcuts; "Mostrar mais opções" = the classic menu
        ExplorerContextMenu::styleModernFileList(menu, classicParts, !app->settings().terminal().isEmpty(), modernListHooks(menu->files()));
        ExplorerContextMenu::customizeModernFileMenu(menu, classicParts);   // user order / custom entries (no-op with the factory configuration)
    }
}

ExplorerContextMenu::ModernListHooks View::modernListHooks(const Fm::FileInfoList& files) {
    ExplorerContextMenu::ModernListHooks h;
    const QPointer<MainWindow> win = qobject_cast<MainWindow*>(window());
    if(win) {
        h.rotateRight = [win] { if(win) win->rotateSelectedImagesFromMenu(false); };
        h.rotateLeft = [win] { if(win) win->rotateSelectedImagesFromMenu(true); };
        h.setAsBackground = [win] { if(win) win->setSelectedImageAsBackgroundFromMenu(); };
        h.compressToZip = [win] { if(win) win->compressSelectedToZip(); };
        h.refresh = [win] { if(win) if(auto* page = win->currentPage()) page->reload(); };
        h.fillViewMenu = [win](QMenu* sub) { if(win) win->fillContextViewMenu(sub); };
    }
    const QPointer<View> self(this);
    // after the modern menu is gone (it closes before an entry triggers, and libfm deletes it when its exec() returns)
    h.showMore = [self, files](const QPoint& at) { QTimer::singleShot(0, qApp, [self, files, at] { if(self) self->showClassicMenu(files, at); }); };
    return h;
}

void View::showClassicMenu(const Fm::FileInfoList& files, const QPoint& globalPos) {
    QMenu* menu = nullptr;
    g_forceClassicMenu = true;
    if(!files.empty()) {   // what libfm's onFileClicked does for a context click on a selection
        Fm::FilePath folderPath;
        bool writable = true;
        if(files.size() == 1 && files.front()->isDir()) { folderPath = files.front()->path(); writable = files.front()->isWritable(); }
        if(!folderPath.isValid()) { folderPath = path(); if(auto info = folderInfo()) writable = info->isWritable(); }
        auto* fileMenu = new Fm::FileMenu(files, files.front(), folderPath, writable, QString(), this);
        fileMenu->setFileLauncher(fileLauncher());
        fileMenu->addTrustAction();
        prepareFileMenu(fileMenu);
        menu = fileMenu;
    }
    else if(folderInfo() || menuPlace(this) == ExplorerMenuRules::Place::Search) {
        auto* folderMenu = new Fm::FolderMenu(this, this);
        prepareFolderMenu(folderMenu);
        menu = folderMenu;
    }
    g_forceClassicMenu = false;
    if(!menu) return;
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->popup(globalPos);
}

void View::prepareFolderMenu(Fm::FolderMenu* menu) {
    ExplorerFilePrompts::interceptFolderMenu(menu, path(), window());   // the "Empty Trash" entry of the Recycle Bin asks with the app's box
    ExplorerContextMenu::relabelFolderMenu(menu);   // libfm's English / own-catalogue labels -> the Windows wording of the language
    ExplorerNewMenu::replaceLibfmMenu(menu->createAction(), this, path());   // the Windows "Novo" rows; each creates at once and edits the name in the list
    auto folder = folderInfo();
    explorerInterceptProperties(menu, folder, window());
    QAction* terminalAction = nullptr;
    if(folder && folder->isNative()) {
        QAction *action = new QAction(menuIcon(QStringLiteral("terminal"), QStringLiteral("utilities-terminal")), tr("Abrir no &Terminal"), menu);
        connect(action, &QAction::triggered, this, [folder] {
            Application* app = static_cast<Application*>(qApp);
            app->openFolderInTerminal(folder->path());
        });
        menu->insertAction(menu->createAction(), action);
        menu->insertSeparator(menu->createAction());
        terminalAction = action;
    }
    if(ExplorerContextMenu::classicEnabled() || g_forceClassicMenu || g_shiftMenu) {
        Application* app = static_cast<Application*>(qApp);
        ExplorerContextMenu::FolderMenuParts parts;
        parts.terminal = terminalAction;
        parts.place = menuPlace(this);
        parts.extended = g_shiftMenu;
        if(auto* win = qobject_cast<MainWindow*>(window())) {
            parts.fillViewMenu = [win](QMenu* sub) { win->fillContextViewMenu(sub); };
            parts.refresh = [win] { if(auto* page = win->currentPage()) page->reload(); };
        }
        ExplorerContextMenu::styleClassicFolderMenu(menu, parts, !app->settings().terminal().isEmpty(), folder ? folder->path() : Fm::FilePath());
    }
    else {
        ExplorerContextMenu::FolderMenuParts parts;
        parts.terminal = terminalAction;
        parts.place = menuPlace(this);
        explorerStyleFolderMenu(menu);   // no icon row, only Colar while the clipboard holds files; the libfm Paste row leaves the list
        ExplorerContextMenu::styleModernFolderList(menu, parts, !static_cast<Application*>(qApp)->settings().terminal().isEmpty(), path(),
                                                   modernListHooks(Fm::FileInfoList()));
        ExplorerContextMenu::customizeModernFolderMenu(menu, parts, folder ? folder->path() : Fm::FilePath());
    }
}

void View::updateFromSettings(Settings& settings) {

    setIconSize(Fm::FolderView::IconMode, QSize(settings.bigIconSize(), settings.bigIconSize()));
    setIconSize(Fm::FolderView::CompactMode, QSize(settings.smallIconSize(), settings.smallIconSize()));
    setIconSize(Fm::FolderView::ThumbnailMode, QSize(settings.thumbnailIconSize(), settings.thumbnailIconSize()));
    setIconSize(Fm::FolderView::DetailedListMode, QSize(settings.smallIconSize(), settings.smallIconSize()));

    setMargins(settings.folderViewCellMargins());

    setAutoSelectionDelay(settings.singleClick() ? settings.autoSelectionDelay() : 0);

    setCtrlRightClick(settings.ctrlRightClick());

    setScrollPerPixel(settings.scrollPerPixel());

    Fm::ProxyFolderModel* proxyModel = model();
    if(proxyModel) {
        proxyModel->setShowThumbnails(settings.showThumbnails());
        proxyModel->setBackupAsHidden(settings.backupAsHidden());
    }
}

void View::launchFiles(Fm::FileInfoList files, bool inNewTabs) {
    if(fileLauncher()) {
        if(auto launcher = dynamic_cast<Launcher*>(fileLauncher())) {
            // this happens on desktop
            if(!launcher->hasMainWindow()) {
                if(!inNewTabs && launcher->openWithDefaultFileManager()) {
                    launcher->launchFiles(nullptr, std::move(files));
                    return;
                }
                if(inNewTabs || static_cast<Application*>(qApp)->settings().singleWindowMode()) {
                    MainWindow* window = MainWindow::lastActive();
                    // if there is no last active window, find the last created window
                    if(window == nullptr) {
                        QWidgetList windows = qApp->topLevelWidgets();
                        for(int i = 0; i < windows.size(); ++i) {
                            auto win = windows.at(windows.size() - 1 - i);
                            if(win->inherits("PCManFM::MainWindow")) {
                                window = static_cast<MainWindow*>(win);
                                break;
                            }
                        }
                    }
                    auto tempLauncher = Launcher(window);
                    tempLauncher.openInNewTab();
                    tempLauncher.launchFiles(nullptr, std::move(files));
                    return;
                }
            }
            if(inNewTabs) {
                launcher->openInNewTab();
            }
        }
        fileLauncher()->launchFiles(nullptr, std::move(files));
    }
}

void View::openFolderAndSelectFile(const std::shared_ptr<const Fm::FileInfo>& fileInfo, bool inNewTab) {
    if(auto win = qobject_cast<MainWindow*>(window())) {
        Fm::FilePathList paths;
        paths.emplace_back(fileInfo->path());
        win->openFolderAndSelectFiles(std::move(paths), inNewTab);
    }
}

} // namespace PCManFM
