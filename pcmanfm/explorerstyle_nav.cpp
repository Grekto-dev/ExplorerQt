// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 "nav" front: navigation pane (libfm PlacesView restyled as the Windows 11 tree) and status bar helpers.
#include "explorerstyle_nav.h"
#include "explorercontent.h"
#include "explorericons.h"
#include "exploreranimation.h"
#include <libfm-qt6/sidepane.h>
#include <libfm-qt6/placesview.h>
#include <libfm-qt6/placesmodel.h>
#include <libfm-qt6/placesmodelitem.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/utilities.h>
#include <gio/gio.h>
#include <QApplication>
#include <QContextMenuEvent>
#include <QLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QSet>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QHelpEvent>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QSplitter>
#include <QStandardPaths>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QHash>
#include <QMimeData>
#include <QScrollBar>
#include <memory>
#include <QStyledItemDelegate>
#include <QToolTip>
#include <QTimer>
#include <QTreeView>
#include <QDir>

namespace PCManFM {

namespace {

constexpr int kRoleKey = Qt::UserRole + 100;     // semantic icon role we attach to items we create/rename
constexpr int kPinnedKey = Qt::UserRole + 101;   // bool: show the pin glyph
constexpr int kIconLeft = 36;                    // measured: icon box starts at x=37 in the crop (pane at x=1)
constexpr int kTextLeft = 55;                    // measured: label ink starts at x~56 in the crop
constexpr int kLabelRightPad = 4;
constexpr int kPinWidth = 18;

QString trNav(const char* s) { return QCoreApplication::translate("PCManFM::ExplorerNav", s); }

// True when the clean set is in effect AND has its own drawing of `name` (other names fall back to Fluent in
// ExplorerIcons::icon(); this surface keeps its painter for them).
bool cleanArt(const QString& name) {
    return ExplorerIcons::cleanSetActive() && ExplorerIcons::resourcePath(name, false).contains(QLatin1String("win11-clean"));
}

// Windows 11 light values measured on the reference (A10/A14).
const ExplorerNavTokens kLight{
    QColor(0xff, 0xff, 0xff), QColor(0xff, 0xff, 0xff),
    QColor(0xe5, 0xf3, 0xff), QColor(0xcc, 0xe8, 0xff), QColor(0xd9, 0xd9, 0xd9),
    QColor(0xd6, 0xd6, 0xd6), QColor(0xf7, 0xf7, 0xf7), QColor(0x1b, 0x1b, 0x1b), QColor(0x55, 0x55, 0x55),
    QColor(0xe5, 0xf3, 0xfb), QColor(0x00, 0x78, 0xd4),
    QColor(0xf0, 0xf0, 0xf0), QColor(0xf7, 0xf7, 0xf7)};
const ExplorerNavTokens kDark{
    QColor(0x1c, 0x1c, 0x1c), QColor(0x19, 0x19, 0x19),  // status, pane
    QColor(0x33, 0x33, 0x33), QColor(0x1d, 0x4e, 0x7a), QColor(0x3a, 0x3a, 0x3a),  // unmeasured nav states
    QColor(0x45, 0x45, 0x45), QColor(0x2b, 0x2b, 0x2b),  // group divider (unchanged), splitter
    QColor(0xf0, 0xf0, 0xf0), QColor(0xc0, 0xc0, 0xc0),  // retained ink (shared across nav/status states)
    QColor(0x4d, 0x4d, 0x4d), QColor(0x63, 0x63, 0x63),  // active status mode fill/border
    QColor(0x38, 0x38, 0x38), QColor(0xf7, 0xf7, 0xf7)}; // unmeasured mode hover, measured status separator

// "Copiar aqui / Mover aqui / Criar link simbólico aqui / Cancelar" (libfm's DndActionMenu is not exported, so this is our own).
Qt::DropAction askDropAction(Qt::DropActions possible, const QPoint& pos, QWidget* parent) {
    QMenu menu(parent);
    QAction* copy = possible.testFlag(Qt::CopyAction) ? menu.addAction(trNav("Copiar aqui")) : nullptr;
    QAction* move = possible.testFlag(Qt::MoveAction) ? menu.addAction(trNav("Mover aqui")) : nullptr;
    QAction* link = possible.testFlag(Qt::LinkAction) ? menu.addAction(trNav("Criar link simbólico aqui")) : nullptr;
    menu.addSeparator();
    menu.addAction(trNav("Cancelar"));
    const QAction* chosen = menu.exec(pos);
    if(chosen && chosen == copy) return Qt::CopyAction;
    if(chosen && chosen == move) return Qt::MoveAction;
    if(chosen && chosen == link) return Qt::LinkAction;
    return Qt::IgnoreAction;
}

Fm::PlacesModelItem* placesItem(const QModelIndex& proxyIndex) {
    auto* proxy = qobject_cast<QSortFilterProxyModel*>(const_cast<QAbstractItemModel*>(proxyIndex.model()));
    if(!proxy) return nullptr;
    auto* src = qobject_cast<QStandardItemModel*>(proxy->sourceModel());
    if(!src) return nullptr;
    QStandardItem* item = src->itemFromIndex(proxy->mapToSource(proxyIndex));
    if(!item || item->type() < Fm::PlacesModelItem::Places) return nullptr;
    return static_cast<Fm::PlacesModelItem*>(item);
}

QString semanticRole(const QModelIndex& index) {
    const QString own = index.data(kRoleKey).toString();       // our tree stores the role on its nodes
    if(!own.isEmpty()) return own;
    Fm::PlacesModelItem* item = placesItem(index);
    if(!item) return {};
    const QString key = item->data(kRoleKey).toString();
    if(!key.isEmpty()) return key;
    switch(item->type()) {
    case Fm::PlacesModelItem::Volume:
    case Fm::PlacesModelItem::Mount: return QStringLiteral("drive");
    case Fm::PlacesModelItem::Bookmark: return QStringLiteral("folder");
    default: return QStringLiteral("folder");
    }
}

class NavDelegate final : public QStyledItemDelegate {
public:
    // tree=false: the hidden libfm view (group headers are zero-height roots); tree=true: our own tree (real top-level rows).
    explicit NavDelegate(QObject* parent, bool tree = false) : QStyledItemDelegate(parent), tree_(tree) {}

    bool isRoot(const QModelIndex& i) const { return !tree_ && !i.parent().isValid(); }
    static bool startsGroup(const QModelIndex& i) { return i.data(kRoleKey).toString() == QLatin1String("computer"); }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        if(isRoot(index)) return QSize(0, 0);                       // "Locais/Dispositivos/Favoritos" headers take no pixels
        const int h = kExplorerNavItemHeight + (startsGroup(index) ? kExplorerNavDividerExtra : 0);
        return QSize(option.rect.width(), h);
    }

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        if(isRoot(index)) return;
        const ExplorerNavTokens& t = explorerNavTokens(ExplorerAnimation::darkMode());
        QRect row = option.rect;
        if(startsGroup(index)) {
            p->fillRect(row.left() + 10, row.top() + kExplorerNavDividerExtra / 2, 121, 1, t.divider);
            row.setTop(row.bottom() + 1 - kExplorerNavItemHeight);
        }
        const bool selected = option.state & QStyle::State_Selected;
        const bool hover = option.state & QStyle::State_MouseOver;
        const QWidget* w = option.widget;
        const bool focused = w && w->hasFocus() && w->window()->isActiveWindow();
        const int off = tree_ && index.parent().isValid() ? kExplorerNavChildIndent : 0;
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        if(selected || hover) {
            const QColor fill = selected ? (focused ? t.selectedFocus : t.selectedBlur) : t.hover;
            p->setPen(Qt::NoPen); p->setBrush(fill);
            p->drawRoundedRect(QRectF(row.adjusted(3, 0, -2, 0)), 4, 4);
        }
        p->setRenderHint(QPainter::Antialiasing, false);
        const QString role = semanticRole(index);
        const QIcon icon = ExplorerIcons::icon(role);
        const QRect iconRect(kIconLeft + off, row.top() + (kExplorerNavItemHeight - kExplorerNavIconSize) / 2, kExplorerNavIconSize, kExplorerNavIconSize);
        if(!icon.isNull()) icon.paint(p, iconRect, Qt::AlignCenter, QIcon::Normal);
        const bool pinned = index.data(kPinnedKey).toBool();
        const int right = row.right() - kLabelRightPad - (pinned ? kPinWidth : 0);
        const QRect textRect(kTextLeft + off, row.top(), qMax(0, right - kTextLeft - off + 1), kExplorerNavItemHeight);
        p->setPen(t.text);
        p->setFont(option.font);
        p->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, option.fontMetrics.elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight, textRect.width()));
        if(pinned) {
            const QPoint c(row.right() - 10, row.top() + kExplorerNavItemHeight / 2);
            // clean set: the 11x11 tilted pin of the set (pin-nav, ink centred on its 16 px canvas); Fluent keeps drawPin
            const QIcon pin = cleanArt(QStringLiteral("pin-nav")) ? ExplorerIcons::icon(QStringLiteral("pin-nav")) : QIcon();
            if(!pin.isNull()) pin.paint(p, QRect(c.x() - 8, c.y() - 8, 16, 16), Qt::AlignCenter, QIcon::Normal);
            else drawPin(p, c, t.glyph);
        }
        // expander, only while the pointer is over the pane (A10-hover-seta); right = collapsed, down = expanded
        if(tree_ && index.model()->hasChildren(index) && w) {
            const auto* view = qobject_cast<const QTreeView*>(w);
            if(view && view->viewport()->underMouse()) {
                const QRect box(kExplorerNavChevronX + off - 8, row.top() + (kExplorerNavItemHeight - 16) / 2, 16, 16);
                const bool expanded = view->isExpanded(index);
                const QIcon expand = cleanArt(QStringLiteral("tree-expand")) ? ExplorerIcons::icon(QStringLiteral("tree-expand")) : QIcon();
                if(!expand.isNull()) paintTreeExpander(p, expand, box, expanded, t.text);
                else {
                    const QIcon chev = ExplorerIcons::icon(expanded ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right"));
                    chev.paint(p, box, Qt::AlignCenter, QIcon::Normal);
                }
            }
        }
        p->restore();
    }

    bool helpEvent(QHelpEvent* event, QAbstractItemView* view, const QStyleOptionViewItem& option, const QModelIndex& index) override {
        // No duplicate tooltip: the label is the tooltip, shown only when it is elided.
        if(event->type() == QEvent::ToolTip && index.isValid() && !isRoot(index)) {
            const QString text = index.data(Qt::DisplayRole).toString();
            const bool pinned = index.data(kPinnedKey).toBool();
            const int avail = view->viewport()->width() - kLabelRightPad - (pinned ? kPinWidth : 0) - kTextLeft;
            if(option.fontMetrics.horizontalAdvance(text) > avail) QToolTip::showText(event->globalPos(), text, view);
            else QToolTip::hideText();
            return true;
        }
        return QStyledItemDelegate::helpEvent(event, view, option, index);
    }

private:
    bool tree_;
    // Clean `tree-expand` is the collapsed chevron (right), drawn as is: its ink is the set's own (#555555 / #D9D9D9, already
    // darker/lighter than the measured #8B8B8B / #D9D9D9 for 3:1 on the row fills). Expanded = the same art turned 90 degrees
    // clockwise about the canvas centre (the Windows nodes are one glyph, 5x9 ink -> 10x6) in the TEXT ink: the measured expanded
    // chevron is #1B1B1B / #FFFFFF, i.e. the label colour, and this state is also the more legible one. The tint is applied to the
    // device-resolution pixmap (alpha kept), so DPR, scheme and set changes are followed on every paint.
    static void paintTreeExpander(QPainter* p, const QIcon& icon, const QRect& box, bool expanded, const QColor& expandedInk) {
        if(!expanded) { icon.paint(p, box, Qt::AlignCenter, QIcon::Normal); return; }
        const qreal dpr = p->device()->devicePixelRatioF();
        QPixmap pm = icon.pixmap(box.size(), dpr, QIcon::Normal, QIcon::Off);
        {
            QPainter tint(&pm);
            tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
            tint.fillRect(pm.rect(), expandedInk);
        }
        p->save();
        p->translate(QPointF(box.x() + box.width() / 2.0, box.y() + box.height() / 2.0));
        p->rotate(90);
        p->drawPixmap(QRectF(-box.width() / 2.0, -box.height() / 2.0, box.width(), box.height()), pm, QRectF(pm.rect()));
        p->restore();
    }
    // Small pin glyph (UNMEASURED shape: the Windows one is a pushpin tilted 45 degrees).
    static void drawPin(QPainter* p, QPoint c, const QColor& colour) {
        p->save(); p->setRenderHint(QPainter::Antialiasing, true);
        p->translate(c); p->rotate(45);
        p->setPen(Qt::NoPen); p->setBrush(colour);
        p->drawRoundedRect(QRectF(-2.5, -6, 5, 7), 1, 1);       // head
        p->drawRect(QRectF(-4, 0.5, 8, 1.5));                    // flange
        p->drawRect(QRectF(-0.5, 2, 1, 4.5));                    // needle
        p->restore();
    }
};

// ---- the visible tree ------------------------------------------------------------------------------------------------
// Mirrors the libfm places model (through the places proxy, so "hide" settings are honoured) in the Windows 11 layout:
//   Início, pinned XDG folders, desktop, user bookmarks, Lixeira | Este Computador (personal folder + drives) | Rede (mounts).
// Every action is executed by the hidden Fm::PlacesView (open, middle-click new tab, mount-on-click, context menu with
// new tab/window, mount/unmount/eject, hide ...): the tree only translates its own indices to the places proxy.
constexpr int kSrcRole = Qt::UserRole + 102;      // QPersistentModelIndex of the PlacesModel item behind a node

void installItems(Fm::PlacesModel* model);

class NavTree final : public QTreeView {
public:
    explicit NavTree(QWidget* parent) : QTreeView(parent), model_(new QStandardItemModel(this)), timer_(new QTimer(this)) {
        setObjectName(QStringLiteral("explorerNavTree"));
        setAccessibleName(trNav("Painel de navegação"));
        setAccessibleDescription(trNav("Locais fixados, Este Computador e Rede"));
        setModel(model_);
        setHeaderHidden(true);
        setIndentation(0);                       // indentation is painted by the delegate (8 px for children, measured in A10)
        setRootIsDecorated(false);
        setItemsExpandable(true);
        setExpandsOnDoubleClick(false);
        setAnimated(false);
        setUniformRowHeights(false);
        setEditTriggers(NoEditTriggers);
        setSelectionMode(SingleSelection);
        // Drops of files on a place and bookmark drags (see dragMoveEvent/dropEvent/startDrag below): the rules of Fm::PlacesView,
        // applied to the item the node maps to (the hidden view cannot receive them: Qt re-routes drag events by widget geometry).
        setAcceptDrops(true);
        setDragEnabled(true);
        setDragDropMode(DragDrop);
        setDefaultDropAction(Qt::MoveAction);
        setIconSize(QSize(kExplorerNavIconSize, kExplorerNavIconSize));
        setMouseTracking(true);
        setFrameShape(QFrame::NoFrame);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setItemDelegate(new NavDelegate(this, true));
        timer_->setSingleShot(true); timer_->setInterval(0);
        connect(timer_, &QTimer::timeout, this, [this] { rebuild(); });
        connect(this, &QTreeView::clicked, this, [this](const QModelIndex& i) { activate(i, 0); });
        applyStyle(ExplorerAnimation::darkMode());
    }

    // The six proxy signals (and the selection sync) are connected once per PlacesView: the connections are kept and cut when the
    // view changes or dies (the shared static proxy of libfm outlives every view and this tree's timer).
    void attach(Fm::PlacesView* places) {
        if(places_ == places) { rebuild(); return; }
        disconnectPlaces();
        places_ = places;
        signature_.clear(); built_.clear();      // another view/model: nothing built from the old one can be reused
        if(!places_) { model_->clear(); return; }
        QAbstractItemModel* pm = places_->model();
        const auto kick = [t = timer_] { t->start(); };
        conns_ << connect(pm, &QAbstractItemModel::rowsInserted, timer_, kick)
               << connect(pm, &QAbstractItemModel::rowsRemoved, timer_, kick)
               << connect(pm, &QAbstractItemModel::rowsMoved, timer_, kick)
               << connect(pm, &QAbstractItemModel::layoutChanged, timer_, kick)
               << connect(pm, &QAbstractItemModel::modelReset, timer_, kick)
               << connect(pm, &QAbstractItemModel::dataChanged, timer_, kick)
               << connect(places_->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] { syncSelection(); })
               << connect(places_, &QObject::destroyed, this, [this] { disconnectPlaces(); });
        setProperty("explorerNavConnections", int(conns_.size()));      // observable by the tests: constant over mode round trips
        rebuild();
    }

    void applyStyle(bool dark) { setStyleSheet(explorerNavStyleSheet(dark)); viewport()->update(); }

protected:
    void drawBranches(QPainter*, const QRect&, const QModelIndex&) const override {}

    bool viewportEvent(QEvent* e) override {
        if(e->type() == QEvent::Enter || e->type() == QEvent::Leave || e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverLeave) viewport()->update();
        return QTreeView::viewportEvent(e);
    }
    void focusInEvent(QFocusEvent* e) override { QTreeView::focusInEvent(e); viewport()->update(); }

    void mousePressEvent(QMouseEvent* e) override {
        const QModelIndex idx = indexAt(e->pos());
        if(e->button() == Qt::MiddleButton && idx.isValid()) { activate(idx, 1); return; }   // middle click opens a new tab (libfm rule)
        QTreeView::mousePressEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        const QModelIndex idx = indexAt(e->pos());
        if(e->button() == Qt::LeftButton && idx.isValid() && model_->hasChildren(idx)) {
            const int off = idx.parent().isValid() ? kExplorerNavChildIndent : 0;
            if(e->pos().x() < kExplorerNavChevronX + off + 9) {     // the 16 px chevron box (plus the pane edge): expand/collapse only
                setExpanded(idx, !isExpanded(idx));
                e->accept();
                return;
            }
        }
        QTreeView::mouseReleaseEvent(e);
    }
    // Enter: a node WITH children (Este Computador, Rede) expands/collapses and does not navigate - the same rule as the
    // libfm PlacesView, where Enter on a group root toggles it and Enter on a child opens it. A leaf node opens its place.
    // Clicking the label of a parent still navigates (computer:///, network:///), only the keyboard follows the PlacesView.
    void keyPressEvent(QKeyEvent* e) override {
        if((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            const QModelIndex idx = currentIndex();
            if(idx.isValid()) {
                if(model_->hasChildren(idx)) setExpanded(idx, !isExpanded(idx));
                else activate(idx, 0);
                return;
            }
        }
        if(e->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return;   // same as Fm::PlacesView: keep the shortcuts of the window
        QTreeView::keyPressEvent(e);
    }
    void contextMenuEvent(QContextMenuEvent* e) override {
        QPoint p;
        if(!mapToPlaces(viewport()->mapFromGlobal(e->globalPos()), &p)) return;
        // The hidden libfm view builds the menu for the row under the event position (the item is carried by each QAction as a
        // source index) and pops it up at its own mapToGlobal(): place it so that the row maps to the real click position.
        // The tree selection is NOT moved: the right click must not displace the highlight of the current folder.
        places_->move(places_->pos() + (e->globalPos() - places_->viewport()->mapToGlobal(p)));
        QContextMenuEvent forwarded(QContextMenuEvent::Mouse, p, e->globalPos());
        QApplication::sendEvent(places_->viewport(), &forwarded);
        e->accept();
    }

    // ---- drag and drop: same rules as Fm::PlacesView::dropEvent / PlacesModel::dropMimeData, applied to the place under the pointer ----
    //  - files (text/uri-list) on a place: copy / move / symlink into its folder (menu "Copiar aqui / Mover aqui ..."), on the Lixeira: trash;
    //    not on an unmounted volume, a mount, "Este Computador", "Rede" or the applications menu;
    //  - a bookmark row (application/x-bookmark-row) on another bookmark: reorders the bookmarks (PlacesModel does it).
    // Dropping a folder BETWEEN bookmarks to create one, and the insertion line between rows, are not restored (drop on the item only).
    void dragEnterEvent(QDragEnterEvent* e) override { checkDrag(e); }
    void dragMoveEvent(QDragMoveEvent* e) override { checkDrag(e); }
    void dragLeaveEvent(QDragLeaveEvent* e) override { e->accept(); }
    void dropEvent(QDropEvent* e) override {
        const QModelIndex pidx = dropTarget(e->mimeData(), e->position().toPoint());
        if(!pidx.isValid()) { e->ignore(); return; }
        if(e->mimeData()->hasFormat(QStringLiteral("application/x-bookmark-row"))) {
            e->setDropAction(Qt::MoveAction);
            e->setAccepted(places_->model()->dropMimeData(e->mimeData(), Qt::MoveAction, -1, -1, pidx));
            return;
        }
        Fm::PlacesModelItem* item = placesItem(pidx);
        const Fm::FilePath dest = item->path();
        const Fm::FilePathList sources = Fm::pathListFromQUrls(e->mimeData()->urls());
        const QPoint where = viewport()->mapToGlobal(e->position().toPoint());
        e->setDropAction(Qt::CopyAction); e->accept();
        QTimer::singleShot(0, this, [this, dest, sources, where] {      // the menu runs a nested loop: leave the event first
            if(strcmp(dest.toString().get(), "trash:///") == 0) {
                if(askDropAction(Qt::MoveAction, where, viewport()) == Qt::MoveAction) Fm::FileOperation::trashFiles(sources, false);
                return;
            }
            switch(askDropAction(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, where, viewport())) {
            case Qt::CopyAction: Fm::FileOperation::copyFiles(sources, dest); break;
            case Qt::MoveAction: Fm::FileOperation::moveFiles(sources, dest); break;
            case Qt::LinkAction: Fm::FileOperation::symlinkFiles(sources, dest); break;
            default: break;
            }
        });
    }
    void startDrag(Qt::DropActions) override {      // only bookmark rows produce a payload (PlacesModel::mimeData)
        const QModelIndex pidx = proxyIndex(currentIndex());
        if(!places_ || !pidx.isValid()) return;
        QMimeData* data = places_->model()->mimeData({pidx});
        if(!data) return;
        auto* drag = new QDrag(this);
        drag->setMimeData(data);
        drag->exec(Qt::MoveAction);
    }

private:
    // Proxy index of the place a drop at `pos` would land on, or invalid when the PlacesView rules refuse it.
    QModelIndex dropTarget(const QMimeData* mime, const QPoint& pos) const {
        if(!places_ || !mime) return {};
        const QModelIndex pidx = proxyIndex(indexAt(pos));
        if(!pidx.isValid() || !pidx.parent().isValid()) return {};
        if(mime->hasFormat(QStringLiteral("application/x-bookmark-row"))) return places_->model()->canDropMimeData(mime, Qt::MoveAction, -1, -1, pidx) ? pidx : QModelIndex();
        if(!mime->hasUrls()) return {};
        // PlacesView refuses an empty list; here also a URL no job could read (no scheme, or a scheme GVfs does not know)
        const QList<QUrl> urls = mime->urls();
        if(urls.isEmpty()) return {};
        const char* const* known = g_vfs_get_supported_uri_schemes(g_vfs_get_default());
        for(const QUrl& u : urls) {
            bool ok = false;
            const QByteArray scheme = u.scheme().toLatin1();
            for(int i = 0; u.isValid() && !scheme.isEmpty() && known && known[i] && !ok; ++i) ok = scheme.compare(known[i], Qt::CaseInsensitive) == 0;
            if(!ok) return {};
        }
        Fm::PlacesModelItem* item = placesItem(pidx);
        if(!item || item->type() == Fm::PlacesModelItem::Mount) return {};
        if(item->type() == Fm::PlacesModelItem::Volume && !static_cast<Fm::PlacesModelVolumeItem*>(item)->isMounted()) return {};
        const Fm::FilePath path = item->path();
        if(!path) return {};
        const QByteArray uri(path.toString().get());
        if(uri == "menu://applications/" || uri == "network:///" || uri == "computer:///") return {};
        return pidx;
    }
    void checkDrag(QDragMoveEvent* e) {
        const bool ok = dropTarget(e->mimeData(), e->position().toPoint()).isValid();
        e->setAccepted(ok);
        if(ok) e->setDropAction(e->mimeData()->hasFormat(QStringLiteral("application/x-bookmark-row")) ? Qt::MoveAction : Qt::CopyAction);
    }
    // Gives the hidden PlacesView the size of this tree and maps a position of this viewport to the point of the hidden view's
    // viewport that lies on the same row (its context menu is built for the row under the event position).
    bool mapToPlaces(const QPoint& pos, QPoint* out) {
        if(!places_) return false;
        const QModelIndex idx = indexAt(pos);
        if(!idx.isValid()) return false;
        const QModelIndex pidx = proxyIndex(idx);
        if(!pidx.isValid()) return false;
        places_->resize(size());
        places_->expandAll();
        places_->scrollToTop();
        *out = places_->visualRect(pidx).center();
        return true;
    }
    void disconnectPlaces() {
        for(const QMetaObject::Connection& c : std::as_const(conns_)) disconnect(c);
        conns_.clear();
        setProperty("explorerNavConnections", 0);
    }

    QModelIndex proxyIndex(const QModelIndex& node) const {
        auto* proxy = places_ ? qobject_cast<QSortFilterProxyModel*>(places_->model()) : nullptr;
        if(!proxy || !node.isValid()) return {};
        const QModelIndex src(node.data(kSrcRole).value<QPersistentModelIndex>());
        return src.isValid() ? proxy->mapFromSource(src) : QModelIndex();
    }

    // type 0 = open here, 1 = new tab. The hidden view runs its own click/press slots: mounting an unmounted volume first,
    // then emitting chdirRequested() to the side pane that MainWindow listens to.
    void activate(const QModelIndex& node, int type) {
        if(!places_) return;
        const QModelIndex pidx = proxyIndex(node);
        if(!pidx.isValid()) return;
        if(type == 1) Q_EMIT places_->pressed(pidx); else Q_EMIT places_->clicked(pidx);
    }

    void syncSelection() {
        if(!places_ || !places_->selectionModel()) return;
        auto* proxy = qobject_cast<QSortFilterProxyModel*>(places_->model());
        if(!proxy) return;
        const QModelIndexList sel = places_->selectionModel()->selectedIndexes();
        if(sel.isEmpty()) { selectionModel()->clearSelection(); return; }
        const QPersistentModelIndex want(proxy->mapToSource(sel.first().sibling(sel.first().row(), 0)));
        const QModelIndex node = find(QModelIndex(), want);
        if(node.isValid()) {
            // a place inside a collapsed parent (a drive of "Este Computador") must be visible when it is the current one
            for(QModelIndex p = node.parent(); p.isValid(); p = p.parent()) if(!isExpanded(p)) setExpanded(p, true);
            selectionModel()->setCurrentIndex(node, QItemSelectionModel::ClearAndSelect);
        } else selectionModel()->clearSelection();
    }
    QModelIndex find(const QModelIndex& parent, const QPersistentModelIndex& src) const {
        for(int r = 0; r < model_->rowCount(parent); ++r) {
            const QModelIndex i = model_->index(r, 0, parent);
            if(QPersistentModelIndex(i.data(kSrcRole).value<QPersistentModelIndex>()) == src) return i;
            const QModelIndex c = find(i, src);
            if(c.isValid()) return c;
        }
        return {};
    }

    // Fluent role of a volume/mount node: internal disk, USB/removable or optical, from the GIcon names and the drive flag.
    static QString driveRole(Fm::PlacesModelItem* it) {
        GIcon* icon = nullptr; bool removable = false;
        if(it->type() == Fm::PlacesModelItem::Volume) {
            GVolume* v = static_cast<Fm::PlacesModelVolumeItem*>(it)->volume();
            icon = g_volume_get_icon(v);
            if(GDrive* d = g_volume_get_drive(v)) { removable = g_drive_is_removable(d) || g_drive_is_media_removable(d); g_object_unref(d); }
        } else if(it->type() == Fm::PlacesModelItem::Mount) {
            GMount* m = static_cast<Fm::PlacesModelMountItem*>(it)->mount();
            icon = g_mount_get_icon(m);
            if(GVolume* v = g_mount_get_volume(m)) {
                if(GDrive* d = g_volume_get_drive(v)) { removable = g_drive_is_removable(d) || g_drive_is_media_removable(d); g_object_unref(d); }
                g_object_unref(v);
            }
        }
        QStringList names;
        if(icon && G_IS_THEMED_ICON(icon)) for(const char* const* n = g_themed_icon_get_names(G_THEMED_ICON(icon)); n && *n; ++n) names << QString::fromUtf8(*n);
        if(icon) g_object_unref(icon);
        return explorerDriveRole(names, removable);
    }

    // Network or local? Decided without touching the mounted filesystem (a stalled NFS/CIFS must not freeze the GUI thread):
    // the item gives its GMount (GIO objects hold the cached state, no I/O); a non-native root (smb://, sftp://, ...) is a share; a
    // native root is looked up in /proc/self/mountinfo (kernel memory, never blocks) for its filesystem type and source.
    // No QStorageInfo/statfs/stat on the mount point anywhere. An unmounted volume is local.
    static bool isNetwork(Fm::PlacesModelItem* it, const QHash<QByteArray, ExplorerMountEntry>& mounts) {
        GMount* mount = nullptr;
        if(it->type() == Fm::PlacesModelItem::Volume) mount = g_volume_get_mount(static_cast<Fm::PlacesModelVolumeItem*>(it)->volume());
        else if(it->type() == Fm::PlacesModelItem::Mount) mount = G_MOUNT(g_object_ref(static_cast<Fm::PlacesModelMountItem*>(it)->mount()));
        else return false;
        if(!mount) return false;
        bool net = false;
        if(GFile* root = g_mount_get_root(mount)) {
            if(!g_file_is_native(root)) net = true;
            else if(char* local = g_file_get_path(root)) {
                const auto found = mounts.constFind(QByteArray(local));
                if(found != mounts.cend()) net = explorerIsNetworkFilesystem(found->fsType, found->source);
                g_free(local);
            }
            g_object_unref(root);
        }
        g_object_unref(mount);
        return net;
    }

    QStandardItem* makeNode(Fm::PlacesModelItem* src, const QString& role, const QString& text, bool pinned) const {
        auto* node = new QStandardItem(text);
        node->setEditable(false);
        node->setData(role, kRoleKey);
        node->setData(pinned, kPinnedKey);
        node->setData(QVariant::fromValue(QPersistentModelIndex(src->index())), kSrcRole);
        node->setToolTip(QString());
        return node;
    }

    // One planned node of the tree: where it comes from, how it shows and under which parent (index in the plan, -1 = top).
    struct Plan { Fm::PlacesModelItem* src; QString role, text; bool pinned; int parent; };

    void rebuild() {
        // The proxy and its source come from the live view: nothing is built (and no global PlacesModel is created) in the
        // directory-tree mode, when no PlacesView exists.
        if(!places_) return;
        auto* proxy = qobject_cast<QSortFilterProxyModel*>(places_->model());
        auto* pm = proxy ? qobject_cast<Fm::PlacesModel*>(proxy->sourceModel()) : nullptr;
        if(!pm) return;
        QStandardItem* placesRoot = pm->item(0); QStandardItem* devicesRoot = pm->item(1); QStandardItem* bookmarksRoot = pm->item(2);
        // items created after installItems() (the Lixeira of setShowTrash(true), ...) get their role/name now
        for(int i = 0; placesRoot && i < placesRoot->rowCount(); ++i) {
            QStandardItem* it = placesRoot->child(i, 0);
            if(it && !it->data(kRoleKey).isValid()) { installItems(pm); break; }
        }
        const auto visible = [&](QStandardItem* it) { return proxy->mapFromSource(it->index()).isValid(); };
        QHash<QByteArray, ExplorerMountEntry> mounts;
        for(const ExplorerMountEntry& m : explorerParseMountInfo(readMountInfo())) mounts.insert(m.mountPoint, m);

        QList<Plan> plan;
        const auto add = [&](Fm::PlacesModelItem* src, const QString& role, const QString& text, bool pinned, int parent) { plan.append({src, role, text, pinned, parent}); return int(plan.size()) - 1; };
        Fm::PlacesModelItem* computer = nullptr; Fm::PlacesModelItem* network = nullptr; Fm::PlacesModelItem* trash = nullptr; Fm::PlacesModelItem* home = nullptr;
        for(int i = 0; placesRoot && i < placesRoot->rowCount(); ++i) {
            auto* item = static_cast<Fm::PlacesModelItem*>(placesRoot->child(i, 0));
            if(!item || !visible(item)) continue;
            const QString role = item->data(kRoleKey).toString();
            if(role == QLatin1String("hidden")) continue;
            if(role == QLatin1String("computer")) { computer = item; continue; }
            if(role == QLatin1String("network")) { network = item; continue; }
            if(role == QLatin1String("trash")) { trash = item; continue; }
            if(role == QLatin1String("home")) home = item;
            add(item, role.isEmpty() ? QStringLiteral("folder") : role, item->text(), item->data(kPinnedKey).toBool(), -1);
        }
        for(int i = 0; bookmarksRoot && i < bookmarksRoot->rowCount(); ++i) {
            auto* item = static_cast<Fm::PlacesModelItem*>(bookmarksRoot->child(i, 0));
            if(item && visible(item)) add(item, QStringLiteral("folder"), item->text(), false, -1);
        }
        if(trash) add(trash, QStringLiteral("trash"), trash->text(), false, -1);
        if(computer) {
            const int pc = add(computer, QStringLiteral("computer"), computer->text(), false, -1);
            if(home) add(home, QStringLiteral("folder"), QDir::home().dirName().isEmpty() ? home->text() : QDir::home().dirName(), false, pc);
            for(int i = 0; devicesRoot && i < devicesRoot->rowCount(); ++i) {
                auto* item = static_cast<Fm::PlacesModelItem*>(devicesRoot->child(i, 0));
                if(item && visible(item) && !isNetwork(item, mounts)) add(item, driveRole(item), item->text(), false, pc);
            }
        }
        if(network) {
            const int net = add(network, QStringLiteral("network"), network->text(), false, -1);
            for(int i = 0; devicesRoot && i < devicesRoot->rowCount(); ++i) {
                auto* item = static_cast<Fm::PlacesModelItem*>(devicesRoot->child(i, 0));
                if(item && visible(item) && isNetwork(item, mounts)) add(item, QStringLiteral("network"), item->text(), false, net);
            }
        }
        // Nothing the tree shows changed (an icon refresh of the trash, a mount update ...): keep everything as it is,
        // scroll position, keyboard cursor and expansions included.
        QStringList sig;
        for(const Plan& p : std::as_const(plan)) sig << QStringLiteral("%1|%2|%3|%4|%5").arg(p.src ? QString::fromUtf8(p.src->path() ? p.src->path().toString().get() : "") : QString()).arg(p.role, p.text).arg(p.pinned).arg(p.parent);
        // The signature is made of VALUES (uri, role, text, pin, parent), never of item addresses: the PlacesModel recreates its
        // items on every bookmark change and a freed address is reused. Skipping also needs every node to still point to the
        // live item of the plan (a valid persistent index equal to the planned one).
        QList<QPersistentModelIndex> now;
        for(const Plan& p : std::as_const(plan)) now << QPersistentModelIndex(p.src->index());
        bool nodesLive = model_->rowCount() > 0 && built_.size() == now.size();
        for(int i = 0; nodesLive && i < now.size(); ++i) nodesLive = built_[i].isValid() && built_[i] == now[i];
        if(sig == signature_ && nodesLive) return;
        signature_ = sig;
        built_ = now;
        setProperty("explorerNavRebuilds", property("explorerNavRebuilds").toInt() + 1);

        // state to carry over the rebuild: expanded parents, scroll value and the keyboard cursor (by source item)
        QSet<QString> open;
        for(const QString& k : {QStringLiteral("computer"), QStringLiteral("network")}) {
            const QModelIndex i = findRole(k);
            if(i.isValid() ? isExpanded(i) : expandedKeys_.contains(k)) open.insert(k);
        }
        expandedKeys_ = open;
        const int scroll = verticalScrollBar()->value();
        const QPersistentModelIndex cursor(currentIndex().isValid() ? QPersistentModelIndex(currentIndex().data(kSrcRole).value<QPersistentModelIndex>()) : QPersistentModelIndex());
        const bool keepCursor = hasFocus() && cursor.isValid();

        setUpdatesEnabled(false);
        model_->clear();
        QList<QStandardItem*> nodes;
        for(const Plan& p : std::as_const(plan)) {
            QStandardItem* node = makeNode(p.src, p.role, p.text, p.pinned);
            (p.parent < 0 ? model_->invisibleRootItem() : nodes[p.parent])->appendRow(node);
            nodes << node;
        }
        for(const QString& k : std::as_const(expandedKeys_)) { const QModelIndex i = findRole(k); if(i.isValid()) setExpanded(i, true); }
        if(keepCursor && find(QModelIndex(), cursor).isValid()) selectionModel()->setCurrentIndex(find(QModelIndex(), cursor), QItemSelectionModel::ClearAndSelect);
        else syncSelection();
        doItemsLayout();
        verticalScrollBar()->setValue(qMin(scroll, verticalScrollBar()->maximum()));
        setUpdatesEnabled(true);
    }
    static QByteArray readMountInfo() {
        // EXPLORER_NAV_MOUNTINFO: test seam (a file in the mountinfo format); the real table lives in /proc and never blocks
        const QString over = qEnvironmentVariable("EXPLORER_NAV_MOUNTINFO");
        QFile f(over.isEmpty() ? QStringLiteral("/proc/self/mountinfo") : over);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    QModelIndex findRole(const QString& role) const {
        for(int r = 0; r < model_->rowCount(); ++r) {
            const QModelIndex i = model_->index(r, 0);
            if(i.data(kRoleKey).toString() == role) return i;
        }
        return {};
    }

    QStandardItemModel* model_;
    QTimer* timer_;
    QPointer<Fm::PlacesView> places_;
    QSet<QString> expandedKeys_;
    QList<QMetaObject::Connection> conns_;
    QStringList signature_;
    QList<QPersistentModelIndex> built_;       // source index each planned node was built from (liveness check of the skip path)
};


NavTree* navTreeOf(QWidget* pane) {     // no Q_OBJECT here: look it up by name as a QTreeView
    return pane ? static_cast<NavTree*>(pane->findChild<QTreeView*>(QStringLiteral("explorerNavTree"), Qt::FindDirectChildrenOnly)) : nullptr;
}

struct Pinned { QStandardPaths::StandardLocation loc; const char* role; const char* label; };

void installItems(Fm::PlacesModel* model) {
    QStandardItem* root = model->item(0);
    if(!root) return;
    // rename the stock items to the Windows names, tag them with their icon role
    for(int i = 0; i < root->rowCount(); ++i) {
        auto* item = static_cast<Fm::PlacesModelItem*>(root->child(i, 0));
        if(!item || item->data(kRoleKey).isValid()) continue;
        const QString uri = item->path() ? QString::fromUtf8(item->path().toString().get()) : QString();
        const QString local = item->path() && item->path().isNative() ? QString::fromUtf8(item->path().localPath().get()) : QString();
        if(i == 0) { item->setText(trNav("Início")); item->setData(QStringLiteral("home"), kRoleKey); }
        else if(uri == QLatin1String("trash:///")) { item->setText(trNav("Lixeira")); item->setData(QStringLiteral("trash"), kRoleKey); }
        else if(uri == QLatin1String("computer:///")) { item->setText(trNav("Este Computador")); item->setData(QStringLiteral("computer"), kRoleKey); }
        else if(uri == QLatin1String("network:///")) { item->setText(trNav("Rede")); item->setData(QStringLiteral("network"), kRoleKey); }
        else if(uri.startsWith(QLatin1String("menu:"))) { item->setData(QStringLiteral("hidden"), kRoleKey); }
        else if(!local.isEmpty() && local == QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)) {
            item->setText(trNav("Área de Trabalho")); item->setData(QStringLiteral("desktop"), kRoleKey); item->setData(true, kPinnedKey);
        }
    }
    // pinned XDG folders (only those that exist and are not the home itself), right after "Início"
    static const Pinned pins[] = {
        {QStandardPaths::DownloadLocation, "downloads", "Downloads"}, {QStandardPaths::DocumentsLocation, "documents", "Documentos"},
        {QStandardPaths::PicturesLocation, "pictures", "Imagens"}, {QStandardPaths::MusicLocation, "music", "Músicas"},
        {QStandardPaths::MoviesLocation, "videos", "Vídeos"}};
    const QString home = QDir::homePath();
    int at = 1;
    for(const Pinned& pin : pins) {
        const QString dir = QStandardPaths::writableLocation(pin.loc);
        if(dir.isEmpty() || dir == home || !QDir(dir).exists()) continue;
        bool have = false;
        for(int i = 0; i < root->rowCount(); ++i) {
            QStandardItem* it = root->child(i, 0);
            if(it && it->data(kRoleKey).toString() == QLatin1String(pin.role)) { have = true; break; }
        }
        if(have) { ++at; continue; }
        auto* item = new Fm::PlacesModelItem(QIcon(), trNav(pin.label), Fm::FilePath::fromLocalPath(dir.toLocal8Bit().constData()));
        item->setData(QString::fromLatin1(pin.role), kRoleKey); item->setData(true, kPinnedKey);
        root->insertRow(at++, item);
    }
    // the desktop is pinned after the XDG folders
    for(int i = 0; i < root->rowCount(); ++i) {
        QStandardItem* it = root->child(i, 0);
        if(it && it->data(kRoleKey).toString() == QLatin1String("desktop") && i != at && at < root->rowCount()) {
            const QList<QStandardItem*> row = root->takeRow(i);
            root->insertRow(at, row);
            break;
        }
    }
}

void refreshView(QTreeView* view) {
    if(!view) return;
    QAbstractItemModel* m = view->model();
    for(int r = 0; r < m->rowCount(); ++r) {
        const QModelIndex root = m->index(r, 0);
        for(int c = 0; c < m->rowCount(root); ++c) {
            const QModelIndex idx = m->index(c, 0, root);
            view->setRowHidden(c, root, idx.data(kRoleKey).toString() == QLatin1String("hidden"));
        }
    }
    view->setColumnHidden(1, true);     // eject column: "Ejetar" stays in the context menu (Windows has no button here)
}

void styleView(QTreeView* view, bool dark) {
    view->setIndentation(0);
    view->setRootIsDecorated(false);
    view->setIconSize(QSize(kExplorerNavIconSize, kExplorerNavIconSize));
    view->setMouseTracking(true);
    view->setFrameShape(QFrame::NoFrame);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setStyleSheet(explorerNavStyleSheet(dark));
}

} // namespace

const ExplorerNavTokens& explorerNavTokens(bool dark) { return dark ? kDark : kLight; }

QString explorerNavStyleSheet(bool dark) {
    const ExplorerNavTokens& t = explorerNavTokens(dark);
    // Scrollbars are owned by the content front (explorerScrollBarStyleSheet): one definition for both panes.
    return QStringLiteral(
        "QTreeView { background:%1; border:0; outline:0; }\n"
        "QTreeView::item { min-height:0; padding:0; border:0; }\n"
        "QStatusBar { background:%2; border:0; min-height:%3px; max-height:%3px; }\n"
        "QStatusBar::item { border:0; }\n")
        .arg(t.paneBackground.name(), t.background.name()).arg(kExplorerStatusBarHeight)
        + explorerScrollBarStyleSheet(dark);
}

void setupExplorerNav(Fm::SidePane* pane, QSplitter* splitter) {
    if(!pane) return;
    if(!qobject_cast<Fm::PlacesView*>(pane->view())) {
        if(auto* t = navTreeOf(pane)) t->hide();   // directory-tree mode
    }
    if(auto* places = qobject_cast<Fm::PlacesView*>(pane->view())) {
        if(auto model = Fm::PlacesModel::globalInstance()) installItems(model.get());
        places->setItemDelegateForColumn(0, new NavDelegate(places));
        styleView(places, ExplorerAnimation::darkMode());
        refreshView(places);
        QPointer<QTreeView> guard(places);
        auto* timer = new QTimer(places); timer->setSingleShot(true); timer->setInterval(0);
        QObject::connect(timer, &QTimer::timeout, places, [guard] { refreshView(guard); });
        for(auto sig : {&QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved}) {
            QObject::connect(places->model(), sig, timer, [timer] { timer->start(); });
        }
        QObject::connect(places->model(), &QAbstractItemModel::layoutChanged, timer, [timer] { timer->start(); });
        // The visible pane is our own tree; the libfm view stays alive (hidden) as the engine behind it.
        auto* tree = navTreeOf(pane);
        if(!tree) { tree = new NavTree(pane); if(pane->layout()) pane->layout()->addWidget(tree); }
        places->hide();
        tree->show();
        tree->attach(places);
    } else if(auto* tree = qobject_cast<QTreeView*>(pane->view())) {
        styleView(tree, ExplorerAnimation::darkMode());   // directory-tree mode keeps the libfm delegate, only the pane look changes
    }
    if(splitter) {
        splitter->setStyleSheet(QStringLiteral("QSplitter::handle { background:%1; width:1px; }")
                                    .arg(explorerNavTokens(ExplorerAnimation::darkMode()).splitter.name()));
        // the width is applied once the splitter has its real geometry (the saved "SplitterPos" of upstream is ignored)
        QPointer<QSplitter> sp(splitter);
        QTimer::singleShot(0, splitter, [sp] {
            if(!sp) return;
            const int total = sp->width() - sp->handleWidth();
            sp->setStretchFactor(0, 0); sp->setStretchFactor(1, 1);
            if(total > kExplorerNavPaneWidth) sp->setSizes({kExplorerNavPaneWidth, total - kExplorerNavPaneWidth});
        });
    }
}

QTreeView* explorerNavTree(Fm::SidePane* pane) {
    auto* t = navTreeOf(pane);
    return t && !t->isHidden() ? t : nullptr;
}

void applyExplorerNavStyle(Fm::SidePane* pane, QWidget* statusBar, bool dark) {
    if(pane) if(auto* tree = qobject_cast<QTreeView*>(pane->view())) { tree->setStyleSheet(explorerNavStyleSheet(dark)); tree->viewport()->update(); }
    if(pane) if(auto* nav = navTreeOf(pane)) nav->applyStyle(dark);
    if(statusBar) { statusBar->setStyleSheet(explorerNavStyleSheet(dark)); statusBar->update(); }
}

QString explorerDriveRole(const QStringList& iconNames, bool removable) {
    for(const QString& n : iconNames) if(n.contains(QLatin1String("optical")) || n.contains(QLatin1String("cdrom")) || n.contains(QLatin1String("dvd"))) return QStringLiteral("optical-drive");
    return removable ? QStringLiteral("usb") : QStringLiteral("drive");
}

bool explorerIsNetworkFilesystem(const QByteArray& fsType, const QByteArray& device) {
    static const QSet<QByteArray> net{"cifs", "smb3", "smbfs", "nfs", "nfs4", "davfs", "9p", "afs", "ncpfs", "ceph", "glusterfs", "lustre", "orangefs",
                                      "fuse.sshfs", "fuse.davfs", "fuse.davfs2", "fuse.rclone", "fuse.curlftpfs", "fuse.s3fs", "fuse.gcsfuse",
                                      "fuse.ceph-fuse", "fuse.glusterfs", "fuse.smbnetfs", "fuse.cifs", "fuse.nfs", "fuse.mergerfs-remote"};
    if(net.contains(fsType)) return true;                       // "fuse.gvfsd-fuse" is the GVfs root, not a share: its shares are non-native mounts
    // "//server/share" (any filesystem) and "host:/export" (a source that is not a path)
    if(device.startsWith("//")) return true;
    return !device.startsWith('/') && device.contains(":/") && !device.contains(' ');
}

QList<ExplorerMountEntry> explorerParseMountInfo(const QByteArray& text) {
    // "36 35 98:0 /mnt1 /mnt2 rw,noatime master:1 - ext3 /dev/root rw": field 5 = mount point, after " - " the type and the source.
    // Spaces, tabs, newlines and backslashes inside a field are written as octal escapes (040, 011, 012, 134 after a backslash).
    const auto unescape = [](const QByteArray& f) {
        QByteArray out;
        for(int i = 0; i < f.size(); ++i) {
            if(f[i] == '\\' && i + 3 < f.size() && f[i + 1] >= '0' && f[i + 1] <= '3') { out.append(char(f.mid(i + 1, 3).toInt(nullptr, 8))); i += 3; }
            else out.append(f[i]);
        }
        return out;
    };
    QList<ExplorerMountEntry> list;
    for(const QByteArray& line : text.split('\n')) {
        const int dash = line.indexOf(" - ");
        if(dash < 0) continue;
        const QList<QByteArray> head = line.left(dash).split(' ');
        const QList<QByteArray> tail = line.mid(dash + 3).split(' ');
        if(head.size() < 5 || tail.size() < 2) continue;
        list.append({unescape(head[4]), tail[0], unescape(tail[1])});
    }
    return list;
}

QString explorerStatusTotalText(int items) {
    if(items == 1) return trNav("1 item");
    return trNav("%1 itens").arg(QLocale().toString(items));
}

QString explorerStatusSelectionText(int selected, qint64 bytes, bool sizeKnown) {
    if(selected <= 0) return {};
    QString text = selected == 1 ? trNav("1 item selecionado") : trNav("%1 itens selecionados").arg(QLocale().toString(selected));
    if(sizeKnown) text += QStringLiteral("  ") + explorerFormatSize(bytes);
    return text;
}

QString explorerFormatSize(qint64 bytes) {
    // Windows shows three significant digits with binary units: 90,0 KB / 1,50 MB / 130 KB; below 1 KB "512 bytes".
    if(bytes < 1024) return trNav("%1 bytes").arg(QLocale().toString(bytes));
    static const char* units[] = {"KB", "MB", "GB", "TB"};
    double v = bytes / 1024.0; int u = 0;
    while(v >= 1000.0 && u < 3) { v /= 1024.0; ++u; }
    const int decimals = v < 10.0 ? 2 : (v < 100.0 ? 1 : 0);
    return QLocale().toString(v, 'f', decimals) + QLatin1Char(' ') + QLatin1String(units[u]);
}

} // namespace PCManFM
