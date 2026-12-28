// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 "nav" front: navigation pane (libfm PlacesView restyled as the Windows 11 tree) and status bar helpers.
#include "explorerstyle_nav.h"
#include "explorerscroll.h"
#include "explorerundo.h"
#include "application.h"
#include "explorercontent.h"
#include "explorercontextmenu.h"
#include "explorercomputerpage.h"
#include "explorernavmenu.h"
#include "explorersafetext.h"
#include "explorervolumeactions.h"
#include "explorerfileprompts.h"
#include "explorertransient.h"
#include "explorerproperties.h"
#include "explorerdetailspane.h"
#include "explorericons.h"
#include "explorerlibraries.h"
#include "explorerlibraryrename.h"
#include "explorerquickaccess.h"
#include "explorerbounded.h"
#include "exploreranimation.h"
#include <libfm-qt6/sidepane.h>
#include <libfm-qt6/placesview.h>
#include <libfm-qt6/placesmodel.h>
#include <libfm-qt6/placesmodelitem.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/utilities.h>
#include <libfm-qt6/mountoperation.h>
#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/fileinfo.h>
#include <gio/gio.h>
#include <QMessageBox>
#include <QLineEdit>
#include <QInputDialog>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QCursor>
#include <QEnterEvent>
#include <QHoverEvent>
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
#include <QDrag>
#include <QCryptographicHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QFileInfo>
#include "explorerdragdrop.h"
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
#include <functional>
#include <QTreeView>
#include <QDir>
#include "explorerneterrors.h"

namespace PCManFM {

namespace {

constexpr int kRoleKey = Qt::UserRole + 100;     // semantic icon role we attach to items we create/rename
constexpr int kPinnedKey = Qt::UserRole + 101;   // bool: show the pin glyph
constexpr int kTrashFullKey = Qt::UserRole + 104;   // bool, on the node of the Recycle Bin: it holds something (libfm's own count, refreshed live)
constexpr int kLibraryKey = Qt::UserRole + 105;    // on an item of the PlacesModel: the library it is ("downloads", ...), explorerlibraries.h
constexpr int kIconLeft = 36;                    // measured: icon box starts at x=37 in the crop (pane at x=1)
constexpr int kTextLeft = 55;                    // measured: label ink starts at x~56 in the crop
constexpr int kLabelRightPad = 4;
constexpr int kPinWidth = 18;


// True when the clean set is in effect AND has its own drawing of `name` (other names fall back to Fluent in
// ExplorerIcons::icon(); this surface keeps its painter for them).
bool cleanArt(const QString& name) {
    return ExplorerIcons::hasRedrawnArt(name);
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
    QColor(0x38, 0x38, 0x38), QColor(0x2b, 0x2b, 0x2b),  // group divider (measured VM dark: #383838, was #454545), splitter
    QColor(0xf0, 0xf0, 0xf0), QColor(0xc0, 0xc0, 0xc0),  // retained ink (shared across nav/status states)
    QColor(0x4d, 0x4d, 0x4d), QColor(0x63, 0x63, 0x63),  // active status mode fill/border
    QColor(0x38, 0x38, 0x38), QColor(0xf7, 0xf7, 0xf7)}; // unmeasured mode hover, measured status separator

// "Copiar aqui / Mover para cá / Criar atalhos aqui / Cancelar": the Windows menu (texts, classic style) lives in ExplorerTransient (L7);
// libfm's DndActionMenu is not exported, so the navigation pane builds its own and the views' one is dressed by the same module.
Qt::DropAction askDropAction(Qt::DropActions possible, const QPoint& pos, QWidget* parent) {
    return ExplorerTransient::askDropAction(possible, pos, parent);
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

// libfm's own test for an empty bin: PlacesModel watches trash:/// (GFileMonitor, 250 ms debounce), asks the item count and swaps the item's icon between
// "user-trash" (nothing in it) and "user-trash-full" (something in it). The row of the navigation pane follows that item at every change.
bool trashIsEmpty(Fm::PlacesModelItem* item) {
    if(!item) return true;
    auto icn = item->icon();
    return !icn || icn->qicon().name() == QLatin1String("user-trash");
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
    // Windows paints TWO group dividers (VM, .state/p8/polish-ref/full/nav-*-w0-default.png, same colour, same 10 px left inset, same 33 px gap):
    // one after Home/Gallery/OneDrive (above the pinned folders) and one above This PC. This app has no Gallery/OneDrive, so the
    // first one sits between Home and the first pinned folder (docs/fidelity/bars-alignment.md §3). Wave 6, item 1.
    static bool startsPinnedGroup(const QModelIndex& i) {
        if(!i.isValid() || i.row() < 1 || !i.data(kPinnedKey).toBool()) return false;
        return i.siblingAtRow(i.row() - 1).data(kRoleKey).toString() == QLatin1String("home");
    }
    static bool startsGroup(const QModelIndex& i) { return i.data(kRoleKey).toString() == QLatin1String("computer") || startsPinnedGroup(i); }
    // Item 11: the first top-level row owns the 13 px above its 32 px (the space between the pane edge and Home; 6 measured on Windows + the 7 the owner asked for in wave 47); like the divider
    // gap of This PC it is part of the row's rectangle and painted/hit-tested apart from the 32 px content.
    static bool isFirstRow(const QModelIndex& i) { return !i.parent().isValid() && i.row() == 0; }
    // The gap above a group's first row: 33 px above This PC, 26 above the first pinned folder (wave 47: the other 7 px are Home's, see
    // kExplorerNavTopInset); the divider line is always kExplorerNavDividerAbove px above the row's 32 px.
    static int groupGap(const QModelIndex& i) { return startsPinnedGroup(i) ? kExplorerNavPinnedGroupExtra : (startsGroup(i) ? kExplorerNavDividerExtra : 0); }
    static int extraTop(const QModelIndex& i, bool tree) { return groupGap(i) + (tree && isFirstRow(i) ? kExplorerNavTopInset : 0); }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        if(isRoot(index)) return QSize(0, 0);                       // "Locais/Dispositivos/Favoritos" headers take no pixels
        const int h = kExplorerNavItemHeight + extraTop(index, tree_);
        return QSize(option.rect.width(), h);
    }

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        if(isRoot(index)) return;
        const ExplorerNavTokens& t = explorerNavTokens(ExplorerAnimation::darkMode());
        QRect row = option.rect;
        if(startsGroup(index)) {
            // 1 px line from kExplorerNavDividerLeft right of the pane edge to kExplorerNavDividerRight before the last useful column of the
            // pane, at every pane width: it follows the splitter (10 px free at the left; wave 11: the same 10 px at the right, bars-alignment.md §1e). The last useful
            // column is the viewport's: a visible scroll bar is not painted over.
            const auto* area = qobject_cast<const QAbstractScrollArea*>(option.widget);
            const int paneWidth = area ? area->viewport()->width() : (option.widget ? option.widget->width() : row.width());
            const int w = paneWidth - kExplorerNavDividerLeft - kExplorerNavDividerRight;
            if(w > 0) p->fillRect(row.left() + kExplorerNavDividerLeft, row.top() + groupGap(index) - kExplorerNavDividerAbove, w, 1, t.divider);
        }
        if(extraTop(index, tree_) > 0) row.setTop(row.bottom() + 1 - kExplorerNavItemHeight);
        const bool selected = option.state & QStyle::State_Selected;
        const QWidget* w = option.widget;
        bool hover = option.state & QStyle::State_MouseOver;
        // A row with padding above its 32 px (13 px over Home, the divider gap of This PC) is "hovered" by the model while the
        // pointer is in that padding too; it only lights up while the tree says the pointer is over the content (same hitIndex as the hand/click).
        if(hover && tree_ && extraTop(index, tree_) > 0 && w) hover = w->property("explorerNavHit").value<QPersistentModelIndex>() == QPersistentModelIndex(index);
        const bool focused = w && w->hasFocus() && w->window()->isActiveWindow();
        const int off = tree_ && index.parent().isValid() ? kExplorerNavChildIndent : 0;
        // the row a context menu was opened on: accent fill + 1 px border (REPORT §3.1). Dark: (98,98,98)+(96,205,255), or (80,80,80)+(195,195,195)
        // on the current folder; light: (204,232,255)+black.
        const bool menuRow = tree_ && w && w->property("explorerNavCtx").value<QPersistentModelIndex>() == QPersistentModelIndex(index);
        p->save();
        p->setRenderHint(QPainter::Antialiasing, true);
        // the folder under a drag (wave 26, measured): the look of a selected non-current row, dark #626262 + #60cdff, light #cce8ff + #0078d4
        const bool dropRow = tree_ && w && w->property("explorerNavDrop").value<QPersistentModelIndex>() == QPersistentModelIndex(index);
        if(dropRow) {
            const bool dark = ExplorerAnimation::darkMode();
            p->setPen(QPen(dark ? QColor(0x60, 0xcd, 0xff) : QColor(0x00, 0x78, 0xd4), 1)); p->setBrush(dark ? QColor(0x62, 0x62, 0x62) : QColor(0xcc, 0xe8, 0xff));
            p->drawRoundedRect(QRectF(row.adjusted(3, 0, -2, 0)).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
        } else if(menuRow) {
            const bool dark = ExplorerAnimation::darkMode();
            const QColor fill = !dark ? QColor(204, 232, 255) : (selected ? QColor(80, 80, 80) : QColor(98, 98, 98));
            const QColor edge = !dark ? QColor(0, 0, 0) : (selected ? QColor(195, 195, 195) : QColor(96, 205, 255));
            p->setPen(QPen(edge, 1)); p->setBrush(fill);
            p->drawRoundedRect(QRectF(row.adjusted(3, 0, -2, 0)).adjusted(0.5, 0.5, -0.5, -0.5), 4, 4);
        } else if(selected || hover) {
            const QColor fill = selected ? (focused ? t.selectedFocus : t.selectedBlur) : t.hover;
            p->setPen(Qt::NoPen); p->setBrush(fill);
            p->drawRoundedRect(QRectF(row.adjusted(3, 0, -2, 0)), 4, 4);
        }
        p->setRenderHint(QPainter::Antialiasing, false);
        const QString role = semanticRole(index);
        // The Recycle Bin is the one row whose picture depends on what is inside it (Windows: empty / full bin), decided at every paint
        // like the theme: our tree keeps the state on the node, libfm's own view asks the item.
        const QVariant full = index.data(kTrashFullKey);
        QIcon icon = role == QLatin1String("trash") ? ExplorerIcons::trashIcon(full.isValid() ? full.toBool() : !trashIsEmpty(placesItem(index))) : ExplorerIcons::icon(role);
        if(ExplorerLibraries::hasCustomIcons()) {   // a library the user gave its own picture
            if(const int library = ExplorerLibraries::idOfKey(role); library >= 0) {
                if(const QIcon own = ExplorerLibraries::customIcon(ExplorerLibraries::Id(library)); !own.isNull()) icon = own;
            }
        }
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
//   Home, pinned XDG folders, desktop, user bookmarks, Recycle Bin | This PC (personal folder + drives) | Network (mounts).
// Every action is executed by the hidden Fm::PlacesView (open, middle-click new tab, mount-on-click, context menu with
// new tab/window, mount/unmount/eject, hide ...): the tree only translates its own indices to the places proxy.
constexpr int kUserKey = Qt::UserRole + 103;     // bool: the node of the personal folder (the home item under "Este Computador"), by identity
constexpr int kSrcRole = Qt::UserRole + 102;      // QPersistentModelIndex of the PlacesModel item behind a node

void installItems(Fm::PlacesModel* model);


// ---- context-menu helpers (item 5) ------------------------------------------------------------------------------------------
QString localPathOf(const Fm::FilePath& p) { return p && p.isNative() ? QString::fromUtf8(p.localPath().get()) : QString(); }
QString uriOf(const Fm::FilePath& p) { return p ? QString::fromUtf8(p.toString().get()) : QString(); }

// Quick access = the bookmarks of libfm (the same store as "Fixar no Acesso rápido" of the file menus).
void addBookmark(const Fm::FilePath& path) {
    if(path && path.isNative() && ExplorerLibraries::isMovedHere(QString::fromUtf8(path.localPath().get()))) return;   // the library's row is it
    ExplorerQuickAccess::pin(path);
}
// The item of a local path as FileInfo (the same object the file views hand to the Properties window / the rename dialog).
std::shared_ptr<const Fm::FileInfo> fileInfoOf(const Fm::FilePath& path) {
    if(!path) return {};
    // Properties / Rename of a library on a mount that does not answer: said, not waited for
    if(path.isNative() && !explorerAnswers(QString::fromUtf8(path.localPath().get()), QApplication::activeWindow())) return {};
    GError* err = nullptr;
    GFileInfo* gi = g_file_query_info(path.gfile().get(), "standard::*,unix::*,time::*,access::*,id::*,owner::*,filesystem::*", G_FILE_QUERY_INFO_NONE, nullptr, &err);
    if(!gi) { if(err) g_error_free(err); return {}; }
    auto info = std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path);
    return info;
}
// A FileInfo that only knows the path (name, display name, folder type): no I/O at all. "Enviar para" needs nothing else of the item (it
// uses the path of the sources), so the right click does not stat the folder on the GUI thread (a stalled NFS/CIFS mount would freeze
// the menu). Properties and Rename still use the full fileInfoOf() above: they run on an explicit action, once, and need the real data.
std::shared_ptr<const Fm::FileInfo> pathOnlyInfoOf(const Fm::FilePath& path) {
    if(!path) return {};
    GFileInfo* gi = g_file_info_new();
    const Fm::CStrPtr base = path.baseName();
    const char* name = base ? base.get() : "";
    g_file_info_set_name(gi, name);
    g_file_info_set_display_name(gi, name);
    // not G_FILE_TYPE_DIRECTORY: for a local folder libfm then looks for its ".directory" file (I/O). The content type alone says "folder".
    g_file_info_set_file_type(gi, G_FILE_TYPE_UNKNOWN);
    g_file_info_set_content_type(gi, "inode/directory");
    return std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr{gi, false}, path);
}
bool terminalConfigured() {
    auto* app = qobject_cast<Application*>(QCoreApplication::instance());
    return app && !app->settings().terminal().isEmpty();
}
std::function<QString(const QString&)>& emptyTrashTargetHook() { static std::function<QString(const QString&)> h; return h; }

class NavTree final : public QTreeView {
public:
    explicit NavTree(QWidget* parent) : QTreeView(parent), model_(new QStandardItemModel(this)), timer_(new QTimer(this)) {
        setObjectName(QStringLiteral("explorerNavTree"));
        setAccessibleName(QCoreApplication::translate("PCManFM::ExplorerNav", "Painel de navegação"));
        setAccessibleDescription(QCoreApplication::translate("PCManFM::ExplorerNav", "Locais fixados, Este Computador e Rede"));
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
        ExplorerScroll::Area::watch(this, {[this](Qt::Orientation o) { return o == Qt::Vertical ? scrollUnits() : std::nullopt; }, {}, false, false, {}, true});
        timer_->setSingleShot(true); timer_->setInterval(0);
        connect(timer_, &QTimer::timeout, this, [this] { rebuild(); });
        connect(this, &QTreeView::clicked, this, [this](const QModelIndex& i) { activate(i, 0); });
        // content moving under a still pointer changes what it is over
        connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { if(viewport()->underMouse()) updateCursor(viewport()->mapFromGlobal(QCursor::pos())); });
        applyStyle(ExplorerAnimation::darkMode());
        // Libraries changed in Preferences or by another process: the model follows by itself (installItems); here the pictures and the current row.
        connect(ExplorerLibraries::instance(), &ExplorerLibraries::changed, this, [this] {
            viewport()->update();
            QTimer::singleShot(0, this, [this] { findCurrent(); });
        });
        connect(ExplorerQuickAccess::instance(), &ExplorerQuickAccess::hiddenChanged, this, [this](const QStringList& added, const QStringList& removed) {
            for(const QString& place : added) showPlace(place, false);
            for(const QString& place : removed) showPlace(place, true);
        });
    }

    // What the wheel counts: the rows on the screen, without the space and the line above a group
    std::optional<ExplorerScroll::Units> scrollUnits() const {
        auto rows = std::make_shared<QList<int>>();   // where each one ends
        for(QModelIndex i = model_->index(0, 0); i.isValid(); i = indexBelow(i))
            if(const QRect r = visualRect(i); r.height() > 0) rows->append(verticalScrollBar()->value() + r.bottom() + 1);
        if(rows->isEmpty()) return std::nullopt;
        return ExplorerScroll::Units{int(rows->size()), [rows](int i) { return rows->at(i) - kExplorerNavItemHeight; }, [rows](int i) { return rows->at(i); }, false, true};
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
        // the places the user unpinned, as the profile says now (the proxy of libfm is shared by every pane of the process and outlives them)
        const auto* access = ExplorerQuickAccess::instance();
        const auto hidden = access->hiddenPlaces();
        for(const QString& place : hidden) showPlace(place, false);
        if(auto* pm = proxy() ? qobject_cast<QStandardItemModel*>(proxy()->sourceModel()) : nullptr)
            if(QStandardItem* root = pm->item(0))
                for(int i = 0; i < root->rowCount(); ++i) {
                    const QString place = uriOf(static_cast<Fm::PlacesModelItem*>(root->child(i, 0))->path());
                    if(!place.startsWith(QLatin1String("menu:")) && !access->isHidden(place)) showPlace(place, true);
                }
        rebuild();
        findCurrent();
    }

    void applyStyle(bool dark) { setStyleSheet(explorerNavStyleSheet(dark)); viewport()->update(); }
    // The pane of an Open / Save dialog: its menu only has what a chooser can do (see chooserOffers). Before the first menu.
    void setChooser() { chooser_ = true; }
    // Test seam (explorerNavRunCommand): the same execute() the menu rows call, on a chosen node.
    void runCommand(ExplorerNavMenu::Cmd cmd, const QModelIndex& node) { execute(cmd, targetOf(node), contextFor(node, false), volumeFacts(itemOf(node))); }

#ifdef EXPLORER_TEST_HOOKS
    QJsonArray snapshot() const {
        QJsonArray rows;
        std::function<void(const QModelIndex&, int)> walk = [&](const QModelIndex& parent, int depth) {
            for(int r = 0; r < model_->rowCount(parent); ++r) {
                const QModelIndex i = model_->index(r, 0, parent);
                QStyleOptionViewItem option;
                option.initFrom(this);
                option.font = font();
                option.fontMetrics = QFontMetrics(option.font);
                option.state = QStyle::State_Enabled;
                option.widget = nullptr;
                option.rect = QRect(0, 0, 260, 0);
                option.rect.setHeight(itemDelegate()->sizeHint(option, i).height());
                QImage image(option.rect.size(), QImage::Format_ARGB32);
                image.fill(explorerNavTokens(ExplorerAnimation::darkMode()).paneBackground);
                { QPainter p(&image); itemDelegate()->paint(&p, option, i); }
                const auto digest = [](const QImage& img) { return QString::fromLatin1(QCryptographicHash::hash(QByteArrayView(img.constBits(), img.sizeInBytes()), QCryptographicHash::Sha1).toHex().left(12)); };
                rows.append(QJsonObject{{QStringLiteral("depth"), depth}, {QStringLiteral("text"), i.data().toString()}, {QStringLiteral("role"), i.data(kRoleKey).toString()},
                    {QStringLiteral("pin"), i.data(kPinnedKey).toBool()}, {QStringLiteral("divider"), NavDelegate::startsGroup(i)}, {QStringLiteral("height"), option.rect.height()},
                    {QStringLiteral("opens"), uriOf(pathOf(i))}, {QStringLiteral("expanded"), isExpanded(i)}, {QStringLiteral("current"), selectionModel()->isSelected(i)},
                    {QStringLiteral("font"), QStringLiteral("%1 %2").arg(font().family()).arg(QFontInfo(font()).pixelSize())},
                    {QStringLiteral("art"), digest(image.copy(kIconLeft + (depth ? kExplorerNavChildIndent : 0), 0, kExplorerNavIconSize, image.height()))},
                    {QStringLiteral("pixels"), digest(image)}});
                walk(i, depth + 1);
            }
        };
        walk(QModelIndex(), 0);
        return rows;
    }
#endif

protected:
    void drawBranches(QPainter*, const QRect&, const QModelIndex&) const override {}

    bool viewportEvent(QEvent* e) override {
        if(e->type() == QEvent::Enter || e->type() == QEvent::Leave || e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverLeave) viewport()->update();
        // Item 7: the hand of a link over a place (its 32 px row), the arrow over the background (13 px above Home, the divider gap of
        // This PC, the empty area) and outside the pane. The label is never underlined: nothing here changes the font on hover.
        switch(e->type()) {
        case QEvent::MouseMove: updateCursor(static_cast<QMouseEvent*>(e)->position().toPoint()); break;
        case QEvent::HoverMove: case QEvent::HoverEnter: updateCursor(static_cast<QHoverEvent*>(e)->position().toPoint()); break;
        case QEvent::Enter: updateCursor(static_cast<QEnterEvent*>(e)->position().toPoint()); break;
        case QEvent::Leave: case QEvent::HoverLeave: viewport()->unsetCursor(); setHit(QModelIndex()); break;
        default: break;
        }
        return QTreeView::viewportEvent(e);
    }
    void focusInEvent(QFocusEvent* e) override { QTreeView::focusInEvent(e); viewport()->update(); }

    // The padding of a row (13 px above Home, the divider gap above This PC) is background: no press, click, double click or
    // drag starts there, exactly like the hand cursor, the hover and the context menu (all decided by hitIndex()).
    bool inRowPadding(const QPoint& pos) const { return indexAt(pos).isValid() && !hitIndex(pos).isValid(); }
    void mouseDoubleClickEvent(QMouseEvent* e) override { if(inRowPadding(e->pos())) { e->accept(); return; } QTreeView::mouseDoubleClickEvent(e); }
    void mousePressEvent(QMouseEvent* e) override {
        if(inRowPadding(e->pos())) { e->accept(); return; }
        const QModelIndex idx = indexAt(e->pos());
        if(e->button() == Qt::MiddleButton && idx.isValid()) { activate(idx, 1); return; }   // middle click opens a new tab (libfm rule)
        QTreeView::mousePressEvent(e);
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if(inRowPadding(e->pos())) { e->accept(); return; }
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
    // Enter: a node WITH children (This PC, Network) expands/collapses and does not navigate - the same rule as the
    // libfm PlacesView, where Enter on a group root toggles it and Enter on a child opens it. A leaf node opens its place.
    // Clicking the label of a parent still navigates (computer:///, network:///), only the keyboard follows the PlacesView.
    // F2 with the keyboard on the pane is the pane's: a library row renames what the pane calls it, any other row does nothing. The window's own F2
    // (the files selected in the list) must not fire: the focus is not there.
    bool event(QEvent* e) override {
        if(e->type() == QEvent::ShortcutOverride) {
            const auto* key = static_cast<QKeyEvent*>(e);
            if(key->key() == Qt::Key_F2 && key->modifiers() == Qt::NoModifier) { e->accept(); return true; }
        }
        return QTreeView::event(e);
    }
    void keyPressEvent(QKeyEvent* e) override {
        if(e->key() == Qt::Key_F2 && e->modifiers() == Qt::NoModifier) {
            if(const int library = libraryOf(currentIndex()); library >= 0) renameLibrary(library);
            return;
        }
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
    // The menu of the pane (item 5): one Windows table per node type, built by ExplorerNavMenu and executed here. The libfm PlacesView
    // menu (Open in new tab/window, Hide, Show all entries, ...) is not used any more: the hidden view stays the engine for
    // clicks, mounting and drops only. The tree selection is NOT moved: the right click must not displace the highlight of the current folder.
    void contextMenuEvent(QContextMenuEvent* e) override {
        if(!places_) return;
        QPoint pos = viewport()->mapFromGlobal(e->globalPos());
        QPoint global = e->globalPos();
        QModelIndex node;
        if(e->reason() == QContextMenuEvent::Keyboard) {            // the Menu key: the current row
            node = currentIndex();
            if(node.isValid()) { pos = contentRect(node).center(); global = viewport()->mapToGlobal(pos); }
        } else node = hitIndex(pos);
        if(node.isValid() && !itemOf(node)) { e->accept(); return; }     // a node of the previous build (libfm rebuilt the places a moment ago): no menu for a ghost
        const bool shift = e->modifiers() & Qt::ShiftModifier;
        ExplorerNavMenu::Context ctx = node.isValid() ? contextFor(node, shift) : backgroundContext();
        const QPersistentModelIndex target(node);
        ExplorerNavMenu::Hooks hooks;
        // the drive as it is while the menu opens: what Rename and Format act on, or nothing if another one took its place
        const ExplorerVolume::Facts volume = ctx.kind == ExplorerNavMenu::Kind::LocalDrive ? volumeFacts(itemOf(node)) : ExplorerVolume::Facts();
        hooks.run = [this, what = targetOf(node), ctx, volume](ExplorerNavMenu::Cmd cmd) { execute(cmd, what, ctx, volume); };
        if(!chooser_) hooks.sendTo = [this, target](QMenu* parent) -> QMenu* {
            const auto info = pathOnlyInfoOf(pathOf(target));
            if(!info) return nullptr;
            Fm::FileInfoList list; list.push_back(info);
            return ExplorerContextMenu::buildSendToMenu(parent, list);
        };
        // An Open / Save dialog has the classic list whatever the option says: the icon row of the other one (Cut, Rename, Delete ...) joins the menu when
        // it is shown, after keepChooserRows() looked at it.
        QMenu* menu = chooser_ ? ExplorerNavMenu::buildMenu(ctx, hooks, this, true) : ExplorerNavMenu::buildMenu(ctx, hooks, this);
        if(chooser_ && !keepChooserRows(menu, ctx.library)) { delete menu; e->accept(); return; }
        menu->setAttribute(Qt::WA_DeleteOnClose);
        if(node.isValid()) {
            setProperty("explorerNavCtx", QVariant::fromValue(target));
            viewport()->update();
            connect(menu, &QMenu::aboutToHide, this, [this] { setProperty("explorerNavCtx", QVariant()); viewport()->update(); });
        }
        menu->popup(global);
        e->accept();
    }
    // What the menu of the pane offers in an Open / Save dialog: the rows that change the pane itself, and the path. Nothing that opens a window
    // or a tab, or acts on the folder, the drive or the Recycle Bin behind the row. False when nothing usable is left.
    static bool chooserOffers(ExplorerNavMenu::Cmd cmd) {
        using ExplorerNavMenu::Cmd;
        return cmd == Cmd::Expand || cmd == Cmd::Pin || cmd == Cmd::PinCurrent || cmd == Cmd::CopyPath || cmd == Cmd::ExpandAll || cmd == Cmd::ExpandToCurrent;
    }
    static bool keepChooserRows(QMenu* menu, bool library) {
        const auto actions = menu->actions();
        QAction* separator = nullptr;    // kept only between two rows
        bool any = false, usable = false;
        for(QAction* a : actions) {
            if(a->isSeparator()) {
                if(any && !separator) separator = a;
                else delete a;
            }
            else if(const QVariant cmd = a->property("explorerNavCmd"); cmd.isValid() && (chooserOffers(ExplorerNavMenu::Cmd(cmd.toInt()))
                    || (library && cmd.toInt() == int(ExplorerNavMenu::Cmd::Rename)))) {   // the shown name of a library: the pane's own
                any = true;
                separator = nullptr;
                usable = usable || a->isEnabled();
            }
            else delete a;
        }
        delete separator;
        return usable;
    }
    // The 32 px of a row without the padding above it (13 px above Home, the divider gap above This PC).
    QRect contentRect(const QModelIndex& i) const {
        QRect r = visualRect(i);
        if(NavDelegate::extraTop(i, true) > 0) r.setTop(r.bottom() + 1 - kExplorerNavItemHeight);
        return r;
    }
    QModelIndex hitIndex(const QPoint& pos) const {
        const QModelIndex i = indexAt(pos);
        return i.isValid() && contentRect(i).contains(pos) ? i : QModelIndex();
    }
    void updateCursor(const QPoint& pos) {
        const QModelIndex hit = hitIndex(pos);
        if(hit.isValid()) viewport()->setCursor(Qt::PointingHandCursor); else viewport()->unsetCursor();
        setHit(hit);
    }
    // The row whose content the pointer is over (read by the delegate through the "explorerNavHit" property).
    void setHit(const QModelIndex& hit) {
        const QPersistentModelIndex now(hit);
        if(property("explorerNavHit").value<QPersistentModelIndex>() == now) return;
        setProperty("explorerNavHit", QVariant::fromValue(now));
        viewport()->update();
    }

    // ---- drag and drop: same rules as Fm::PlacesView::dropEvent / PlacesModel::dropMimeData, applied to the place under the pointer ----
    //  - files (text/uri-list) on a place: copy / move / symlink into its folder (menu "Copiar aqui / Mover aqui ..."), on the Recycle Bin: trash;
    //    not on an unmounted volume, a mount, "Este Computador", "Rede" or the applications menu;
    //  - a bookmark row (application/x-bookmark-row) on another bookmark: reorders the bookmarks (PlacesModel does it).
    // Dropping a folder BETWEEN bookmarks to create one, and the insertion line between rows, are not restored (drop on the item only).
    void dragEnterEvent(QDragEnterEvent* e) override { leftGesture_ = e->buttons() == Qt::LeftButton; checkDrag(e); }
    void dragMoveEvent(QDragMoveEvent* e) override { leftGesture_ = e->buttons() == Qt::LeftButton; checkDrag(e); }
    void dragLeaveEvent(QDragLeaveEvent* e) override { clearDrop(); e->accept(); }
    void dropEvent(QDropEvent* e) override {
        const QModelIndex pidx = dropTarget(e->mimeData(), e->position().toPoint());
        clearDrop();
        ExplorerDnd::Session::instance().dropped();
        if(!pidx.isValid()) { e->ignore(); return; }
        if(e->mimeData()->hasFormat(QStringLiteral("application/x-bookmark-row"))) {
            // what PlacesModel::mimeData() put there: the row and the path of the bookmark
            QByteArray payload = e->mimeData()->data(QStringLiteral("application/x-bookmark-row"));
            QDataStream stream(&payload, QIODevice::ReadOnly);
            int from = -1;
            char* path = nullptr;
            stream >> from >> path;
            const std::unique_ptr<char[]> owned(path);
            e->setDropAction(Qt::MoveAction);
            e->setAccepted(path && ExplorerQuickAccess::movePinned(Fm::FilePath::fromPathStr(path), from, proxy()->mapToSource(pidx).row()));
            return;
        }
        Fm::PlacesModelItem* item = placesItem(pidx);
        const Fm::FilePath dest = item->path();
        const bool trash = strcmp(dest.toString().get(), "trash:///") == 0;
        const bool left = e->buttons() == Qt::LeftButton || (e->buttons() == Qt::NoButton && leftGesture_);
        leftGesture_ = false;
        const QString destLocal = localPathOf(dest);
        if(left && !trash && !destLocal.isEmpty()) {
            // a plain drag onto a local folder: Explorer's action (same volume moves, another copies, Ctrl/Shift/Alt choose), no menu
            const ExplorerDnd::DropUrls dropUrls = ExplorerDnd::classifyDrop(e->mimeData());
            if(dropUrls.kind == ExplorerDnd::UrlKind::Rejected) { e->setDropAction(Qt::IgnoreAction); e->ignore(); return; }
            const QStringList sources = dropUrls.paths;
            ExplorerDnd::Request request;
            request.sources = sources; request.nonLocalSources = dropUrls.kind == ExplorerDnd::UrlKind::Gio; request.fromTrash = dropUrls.allTrash; request.sourceSet = dropUrls.pathSet; request.sourceFolders = dropUrls.folders; request.destLocal = destLocal; request.modifiers = e->modifiers(); request.possible = e->possibleActions();
            const ExplorerDnd::Plan plan = ExplorerDnd::planDrop(request);
            if(plan.refusal == ExplorerDnd::Refusal::IntoItself) {
                e->setDropAction(Qt::IgnoreAction); e->ignore();
                const QString name = QFileInfo(sources.first()).fileName();
                QTimer::singleShot(0, this, [this, name] { ExplorerDnd::showRefusal(ExplorerDnd::Refusal::IntoItself, window(), name); });
                return;
            }
            if(!plan.ok()) { e->setDropAction(Qt::IgnoreAction); e->accept(); return; }
            e->setDropAction(plan.action); e->accept();
            const QList<QUrl> urls = request.nonLocalSources ? e->mimeData()->urls() : QList<QUrl>();
            QTimer::singleShot(0, this, [plan, sources, urls, dest] {
                if(urls.isEmpty()) ExplorerDnd::perform(plan, sources, dest);
                else ExplorerDnd::performUrls(plan, urls, dest);
            });
            return;
        }
        const Fm::FilePathList sources = Fm::pathListFromQUrls(e->mimeData()->urls());
        const QPoint where = viewport()->mapToGlobal(e->position().toPoint());
        e->setDropAction(Qt::CopyAction); e->accept();
        QTimer::singleShot(0, this, [this, dest, sources, where] {      // the menu runs a nested loop: leave the event first
            if(strcmp(dest.toString().get(), "trash:///") == 0) {
                if(askDropAction(Qt::MoveAction, where, viewport()) == Qt::MoveAction) ExplorerFilePrompts::trashFiles(sources, false, window());   // a medium with no Recycle Bin gets the app's permanent-deletion box
                return;
            }
            switch(askDropAction(Qt::CopyAction | Qt::MoveAction | Qt::LinkAction, where, viewport())) {
            case Qt::CopyAction: ExplorerUndo::watch(Fm::FileOperation::copyFiles(sources, dest), sources, dest); break;
            case Qt::MoveAction: ExplorerUndo::watch(Fm::FileOperation::moveFiles(sources, dest), sources, dest); break;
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
    bool leftGesture_ = false;
    ExplorerDnd::HoverDwell* spring_ = nullptr;
    ExplorerDnd::AutoScroller* scroller_ = nullptr;
    Fm::SidePane* pane() const { for(QWidget* w = parentWidget(); w; w = w->parentWidget()) if(auto* p = qobject_cast<Fm::SidePane*>(w)) return p; return nullptr; }
    Fm::PlacesModelItem* itemOf(const QModelIndex& node) const { return node.isValid() ? placesItem(proxyIndex(node)) : nullptr; }
    // The first row (Home) opens the Home page (home:///, docs/fidelity/home-page.md); the personal folder node under This PC
    // shares the libfm "home" item and keeps opening the real folder.
    static bool isStartRow(const QModelIndex& node) { return node.isValid() && node.data(kRoleKey).toString() == QLatin1String("home") && !node.data(kUserKey).toBool(); }
    Fm::FilePath pathOf(const QModelIndex& node) const {
        if(isStartRow(node)) return Fm::FilePath::fromUri("home:///");
        Fm::PlacesModelItem* it = itemOf(node);
        return it ? it->path() : Fm::FilePath();
    }
    Fm::PlacesProxyModel* proxy() const { return places_ ? static_cast<Fm::PlacesProxyModel*>(qobject_cast<QSortFilterProxyModel*>(places_->model())) : nullptr; }

    ExplorerNavMenu::Context backgroundContext() const {
        ExplorerNavMenu::Context c;
        c.kind = ExplorerNavMenu::Kind::Background;
        c.expandAllChecked = expandAll_;
        c.expandToCurrentChecked = expandToCurrent_;
        return c;
    }
    // What the menu needs to know about a node: its Windows type (REPORT §3.3 headings) and what the app can really do with it.
    ExplorerNavMenu::Context contextFor(const QModelIndex& node, bool shift) const {
        using namespace ExplorerNavMenu;
        Context c;
        c.shift = shift;
        c.hasChildren = model_->hasChildren(node);
        c.expanded = isExpanded(node);
        c.terminalConfigured = terminalConfigured();
        Fm::PlacesModelItem* item = itemOf(node);
        const Fm::FilePath path = item ? item->path() : Fm::FilePath();
        const QString local = localPathOf(path);
        const QString role = node.data(kRoleKey).toString();
        const bool child = node.parent().isValid();
        c.native = !local.isEmpty();
        c.openable = bool(path);
        if(item && item->type() == Fm::PlacesModelItem::Volume) {
            auto* vol = static_cast<Fm::PlacesModelVolumeItem*>(item);
            c.unmounted = !vol->isMounted();
            c.openable = !c.unmounted && bool(path);
            c.native = c.native && !c.unmounted;
        }
        if(role == QLatin1String("home")) c.kind = Kind::Home;
        else if(role == QLatin1String("computer")) c.kind = Kind::Computer;
        else if(role == QLatin1String("network")) c.kind = child ? Kind::NetworkDrive : Kind::Network;
        else if(role == QLatin1String("trash")) c.kind = Kind::Trash;
        else if(role == QLatin1String("optical-drive")) c.kind = Kind::OpticalDrive;
        else if(role == QLatin1String("usb") || role == QLatin1String("drive")) { c.kind = Kind::LocalDrive; c.removable = role == QLatin1String("usb"); }
        else if(node.data(kUserKey).toBool()) c.kind = Kind::UserFolder;      // marked at the rebuild by the identity of the home item
        else if(node.data(kPinnedKey).toBool() || (item && item->type() == Fm::PlacesModelItem::Bookmark)) c.kind = Kind::PinnedFolder;
        else c.kind = Kind::TreeFolder;
        c.library = c.kind == Kind::PinnedFolder && libraryOf(node) >= 0 && ExplorerLibraries::keepsChoices();
        // Quick access: local folders only (virtual places and unmounted volumes do not pin)
        c.pinnable = c.native && c.kind != Kind::Trash && c.kind != Kind::Network && c.kind != Kind::Computer;
        c.pinned = c.pinnable && (node.data(kPinnedKey).toBool() || ExplorerQuickAccess::isPinned(path) || ExplorerLibraries::isMovedHere(local));
        if(c.kind == Kind::Home) {
            const Fm::FilePath cur = pane() ? pane()->currentPath() : Fm::FilePath();
            c.currentFolderPinnable = cur && cur.isNative();
        }
        c.canDisconnect = item && item->type() == Fm::PlacesModelItem::Mount;
        const bool ejectable = c.kind == Kind::OpticalDrive || c.removable;
        if(item && ejectable) {
            if(item->type() == Fm::PlacesModelItem::Volume) {
                // a removable USB disk answers can_eject = false and is still \"Ejetar\" (explorerVolumeEjectable): the action unmounts it
                auto* vol = static_cast<Fm::PlacesModelVolumeItem*>(item);
                bool canUnmount = false;
                if(GMount* m = vol->isMounted() ? g_volume_get_mount(vol->volume()) : nullptr) { canUnmount = g_mount_can_unmount(m); g_object_unref(m); }
                c.canEject = explorerVolumeEjectable(vol->canEject(), c.removable, vol->isMounted(), canUnmount);
            }
            else if(item->type() == Fm::PlacesModelItem::Mount) c.canEject = true;
        }
        if(c.kind == Kind::Trash) c.trashEmpty = trashIsEmpty(item);
        if(c.kind == Kind::LocalDrive && item && item->type() == Fm::PlacesModelItem::Volume) {
            const ExplorerVolume::Facts facts = volumeFacts(item);
            c.volumeLabel = !facts.device.isEmpty();
            c.canRename = ExplorerVolume::canRename(facts);
            c.canFormat = ExplorerVolume::canFormat(facts);
        }
        return c;
    }

    // The volume of a drive node as the This PC menus see it (text files only: no query of the mount point).
    static ExplorerVolume::Facts volumeFacts(Fm::PlacesModelItem* item) {
        if(!item || item->type() != Fm::PlacesModelItem::Volume) return {};
        auto* vol = static_cast<Fm::PlacesModelVolumeItem*>(item);
        QString device;
        if(char* dev = g_volume_get_identifier(vol->volume(), G_VOLUME_IDENTIFIER_KIND_UNIX_DEVICE)) { device = QString::fromUtf8(dev); g_free(dev); }
        return ExplorerVolume::probe(device, vol->isMounted() ? localPathOf(item->path()) : QString());
    }
    void renameVolume(const ExplorerVolume::Facts& facts) {
        auto* box = new QInputDialog(window());
        box->setObjectName(QStringLiteral("explorerNavRenameVolume"));
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setWindowTitle(QCoreApplication::translate("PCManFM::ExplorerNav", "Renomear"));
        box->setLabelText(QCoreApplication::translate("PCManFM::ExplorerNav", "Novo nome do volume:"));
        box->setTextValue(facts.label);
        if(auto* edit = box->findChild<QLineEdit*>()) edit->setMaxLength(ExplorerVolume::labelLimit(facts.fsType));
        connect(box, &QInputDialog::textValueSelected, this, [this, facts](const QString& text) {
            if(text.trimmed() == facts.label) return;
            ExplorerVolume::rename(facts, text.trimmed(), this, [this](bool ok, const QString& error) {
                if(!ok && !error.isEmpty()) QMessageBox::warning(window(), QCoreApplication::translate("PCManFM::ExplorerNav", "Renomear"),
                    QCoreApplication::translate("PCManFM::ExplorerNav", "Não foi possível renomear o volume.") + QLatin1Char('\n') + explorerSafeText(error));
            });
        });
        box->open();
    }

    // What a menu was opened for. The tree may be rebuilt under an open menu (another process pinned something): the folder is known by then,
    // only what needs the volume or the mount itself has nothing to act on any more.
    struct Target {
        QPersistentModelIndex node;
        Fm::FilePath path;
        bool generated = false;   // a place, not a bookmark
        int library = -1;
    };
    Target targetOf(const QModelIndex& node) const {
        Fm::PlacesModelItem* item = itemOf(node);
        const bool generated = item && item->type() != Fm::PlacesModelItem::Bookmark;
        return {node, pathOf(node), generated, libraryOf(node)};
    }
    // The library a row is (the row ExplorerQt makes for it, not a pinned folder that happens to be the same one); -1 = none.
    int libraryOf(const QModelIndex& node) const {
        Fm::PlacesModelItem* item = itemOf(node);
        return item && item->type() != Fm::PlacesModelItem::Bookmark ? ExplorerLibraries::idOfKey(item->data(kLibraryKey).toString()) : -1;
    }
    // Where the label of a library's row is now (found by the library: the rows may be built anew under the editor).
    QRect libraryLabel(int library) const {
        for(int r = 0; r < model_->rowCount(); ++r) {
            const QModelIndex node = model_->index(r, 0);
            if(libraryOf(node) != library) continue;
            const QRect row = contentRect(node);
            const int height = qMin(row.height() - 4, QFontMetrics(font()).height() + 8);
            return QRect(kTextLeft - 5, row.top() + (row.height() - height) / 2, viewport()->width() - kTextLeft + 3, height);
        }
        return {};
    }
    // The displayed name of the library, edited over its row; the folder on disk keeps its own.
    void renameLibrary(int library) {
        const QPointer<NavTree> self(this);
        ExplorerLibraryRename::start(this, ExplorerLibraries::Id(library), [self, library] { return self ? self->libraryLabel(library) : QRect(); });
    }
    // Executes a command of the menu on the node it was opened for.
    void execute(ExplorerNavMenu::Cmd cmd, const Target& target, const ExplorerNavMenu::Context& ctx, const ExplorerVolume::Facts& volume) {
        using ExplorerNavMenu::Cmd;
        const QModelIndex node(target.node);
        Fm::SidePane* sp = pane();
        const Fm::FilePath path = target.path;
        Fm::PlacesModelItem* item = itemOf(node);
        opName_ = node.data(Qt::DisplayRole).toString();   // L4: the device / share the mount operation below reports on
        switch(cmd) {
        case Cmd::Expand: if(node.isValid()) setExpanded(node, !isExpanded(node)); break;
        case Cmd::NewTab: if(sp && path) Q_EMIT sp->chdirRequested(1, path); break;
        case Cmd::NewWindow: if(sp && path) Q_EMIT sp->chdirRequested(2, path); break;
        case Cmd::PinCurrent: if(sp && sp->currentPath() && sp->currentPath().isNative()) addBookmark(sp->currentPath()); break;
        case Cmd::Pin:
            if(!path) break;
            if(ctx.pinned) unpin(target); else pin(path);
            break;
        case Cmd::Terminal: if(sp && path) Q_EMIT sp->openFolderInTerminalRequested(path); break;
        case Cmd::CopyPath: if(!localPathOf(path).isEmpty()) QApplication::clipboard()->setText(ExplorerContextMenu::windowsQuotedPaths({localPathOf(path)}), QClipboard::Clipboard); break;
        case Cmd::Copy: if(path) Fm::copyFilesToClipboard(Fm::FilePathList{path}); break;
        case Cmd::Cut: if(path) Fm::cutFilesToClipboard(Fm::FilePathList{path}); break;
        case Cmd::NewFolder: if(sp && path) Q_EMIT sp->createNewFolderRequested(path); break;
        case Cmd::Properties: if(const auto info = fileInfoOf(path)) showExplorerProperties(info, window()); break;
        case Cmd::Delete: if(path) QTimer::singleShot(0, this, [path, w = QPointer<QWidget>(window())] { ExplorerFilePrompts::trashFiles(Fm::FilePathList{path}, true, w); }); break;
        case Cmd::Format: ExplorerVolume::openFormatTool(volume); break;
        case Cmd::Rename: if(ctx.kind == ExplorerNavMenu::Kind::LocalDrive) { renameVolume(volume); break; }
            if(target.library >= 0) {   // never the folder: after the menu has given the keyboard back
                QTimer::singleShot(0, this, [this, library = target.library] { renameLibrary(library); });
                break;
            }
            if(const auto info = fileInfoOf(path)) QTimer::singleShot(0, this, [info, w = QPointer<QWidget>(window())] { Fm::renameFile(info, w); }); break;
        case Cmd::Mount: if(item && item->type() == Fm::PlacesModelItem::Volume) mountOp([v = static_cast<Fm::PlacesModelVolumeItem*>(item)->volume()](Fm::MountOperation* op) { op->mount(v); }, ExplorerNetErrors::Operation::Mount); break;
        case Cmd::Eject:
            if(item && item->type() == Fm::PlacesModelItem::Volume) {
                auto* vol = static_cast<Fm::PlacesModelVolumeItem*>(item);
                mountOp([v = vol->volume(), can = vol->canEject()](Fm::MountOperation* op) { if(can) op->eject(v); else op->unmount(v); });
            } else if(item && item->type() == Fm::PlacesModelItem::Mount) mountOp([m = static_cast<Fm::PlacesModelMountItem*>(item)->mount()](Fm::MountOperation* op) { op->unmount(m); });
            break;
        case Cmd::Disconnect:
            if(item && item->type() == Fm::PlacesModelItem::Mount) mountOp([m = static_cast<Fm::PlacesModelMountItem*>(item)->mount()](Fm::MountOperation* op) { op->unmount(m); });
            else if(item && item->type() == Fm::PlacesModelItem::Volume) mountOp([v = static_cast<Fm::PlacesModelVolumeItem*>(item)->volume()](Fm::MountOperation* op) { op->unmount(v); });
            break;
        case Cmd::EmptyTrash:
            // a nested loop (the confirmation) must not run inside this slot (same precaution as libfm's PlacesView)
            QTimer::singleShot(0, this, [w = QPointer<QWidget>(window())] {
                QString target = QStringLiteral("trash:///");
                if(emptyTrashTargetHook()) target = emptyTrashTargetHook()(target);      // tests only: a disposable stand-in for the real bin
                ExplorerFilePrompts::emptyTrash(Fm::FilePath::fromUri(target.toUtf8().constData()), w);   // L2: counts, asks, then deletes
            });
            break;
        case Cmd::AddNetworkPlace:
            QTimer::singleShot(0, this, [] { if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) app->connectToServer(); });
            break;
        case Cmd::ExpandAll:
            expandAll_ = !expandAll_;
            if(expandAll_) expandAll(); else { collapseAll(); syncSelection(); }
            break;
        case Cmd::ExpandToCurrent:
            expandToCurrent_ = !expandToCurrent_;
            if(expandToCurrent_) syncSelection();
            break;
        default: break;      // the Windows-only rows never reach here
        }
    }
    // Same MountOperation protocol as Fm::PlacesView: created on this widget, waited for from the event loop.
    // L4: not interactive (libfm would open its English "Error" box); a failure is reported through the window's one non-modal box in the
    // Windows wording (explorerneterrors.h).
    template<class F> void mountOp(F&& start, ExplorerNetErrors::Operation what = ExplorerNetErrors::Operation::Eject) {
        auto* op = new Fm::MountOperation(false, this);
        if(!errors_) errors_ = new ExplorerNetErrors::Presenter(window());
        ExplorerNetErrors::reportOperation(op, errors_, what, opName_);
        start(op);
        QTimer::singleShot(0, op, [op] { op->wait(); });
    }
    // Shows or hides a generated place on every pane of this process.
    void showPlace(const QString& place, bool show) {
        Fm::PlacesProxyModel* pm = proxy();
        if(!pm || pm->isHidden(place) != show) return;
        pm->setHidden(place, !show);
        Q_EMIT places_->hiddenItemSet(place, !show);
    }
    // Lights the row of the folder shown: libfm looks for it when the folder changes, and the libraries may come later than that.
    void findCurrent() {
        Fm::SidePane* sp = pane();
        if(places_ && sp && sp->currentPath()) places_->setCurrentPath(sp->currentPath());
        syncSelection();
    }
    // Fixar: a place hidden earlier is shown again, anything else becomes a bookmark. Desafixar: a system folder (the pinned XDG
    // places and the desktop, which are generated and not bookmarks) is hidden through the same "hidden places" setting libfm persists;
    // a bookmark is removed (all its duplicates).
    void pin(const Fm::FilePath& path) {
        const QString uri = uriOf(path);
        if(Fm::PlacesProxyModel* pm = proxy(); pm && pm->isHidden(uri)) { ExplorerQuickAccess::instance()->setHidden(uri, false); return; }
        // a library switched off comes back as the library, not as a second (bookmark) row
        const ExplorerLibraries::State& state = ExplorerLibraries::instance()->state();
        for(int i = 0; i < ExplorerLibraries::kCount; ++i) {
            const auto library = ExplorerLibraries::Id(i);
            if(state.libraries[i].shown == std::optional<bool>(false) && localPathOf(path) == ExplorerLibraries::path(library)) {
                ExplorerLibraries::instance()->setShown(library, true);
                return;
            }
        }
        addBookmark(path);
    }
    void unpin(const Target& target) {
        const Fm::FilePath path = target.path;
        const int library = target.library;
        ExplorerQuickAccess::unpin(path);
        // a drive (or a tree folder) a moved library points at: unpinning it is unpinning the library, not hiding the place
        if(library < 0 && ExplorerLibraries::unpinMovedHere(localPathOf(path))) return;
        if(library >= 0) {
            // A library that was moved or set in Preferences is switched off as a library (its folder may be another place's too, the
            // personal folder for one); an untouched one is hidden as before.
            const auto id = ExplorerLibraries::Id(library);
            if(ExplorerLibraries::instance()->state().libraries[id].shown.has_value() || ExplorerLibraries::isCustomPath(id)) {
                ExplorerLibraries::instance()->setShown(id, false);
                return;
            }
        }
        if(target.generated) ExplorerQuickAccess::instance()->setHidden(uriOf(path), true);
    }

    // Proxy index of the place a drop at `pos` would land on, or invalid when the PlacesView rules refuse it.
    QModelIndex dropTarget(const QMimeData* mime, const QPoint& pos) const {
        if(!places_ || !mime) return {};
        const QModelIndex pidx = proxyIndex(indexAt(pos));
        if(!pidx.isValid() || !pidx.parent().isValid()) return {};
        if(mime->hasFormat(QStringLiteral("application/x-bookmark-row"))) return places_->model()->canDropMimeData(mime, Qt::MoveAction, -1, -1, pidx) ? pidx : QModelIndex();
        if(!mime->hasUrls()) return {};
        // PlacesView refuses an empty list; here also a URL no job could read (no scheme, or a scheme GVfs does not know). Local files are settled by
        // the cached analysis of the drag (linear, once per drag: this runs at every move); the others are checked scheme by scheme, not URL by URL.
        const ExplorerDnd::DropUrls analysed = ExplorerDnd::classifyDrop(mime);
        if(analysed.count == 0) return {};
        if(analysed.kind != ExplorerDnd::UrlKind::LocalFiles) {
            const QList<QUrl> urls = mime->urls();
            const char* const* known = g_vfs_get_supported_uri_schemes(g_vfs_get_default());
            QSet<QString> checked;
            for(const QUrl& u : urls) {
                if(u.scheme() == QLatin1String("file") && !u.host().isEmpty() && u.host() != QLatin1String("localhost")) return {};   // file://host/...: never a local file
                if(u.isValid() && checked.contains(u.scheme())) continue;
                bool ok = false;
                const QByteArray scheme = u.scheme().toLatin1();
                for(int i = 0; u.isValid() && !scheme.isEmpty() && known && known[i] && !ok; ++i) ok = scheme.compare(known[i], Qt::CaseInsensitive) == 0;
                if(!ok) return {};
                checked.insert(u.scheme());
            }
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
    void clearDrop() {
        if(property("explorerNavDrop").value<QPersistentModelIndex>().isValid()) { setProperty("explorerNavDrop", QVariant::fromValue(QPersistentModelIndex())); viewport()->update(); }
        if(spring_) spring_->cancel();
        if(scroller_) scroller_->stop();
        ExplorerDnd::Session::instance().hideTip();
    }
    void checkDrag(QDragMoveEvent* e) {
        const QModelIndex pidx = dropTarget(e->mimeData(), e->position().toPoint());
        const bool ok = pidx.isValid();
        e->setAccepted(ok);
        if(!ok) { clearDrop(); return; }
        if(e->mimeData()->hasFormat(QStringLiteral("application/x-bookmark-row"))) { e->setDropAction(Qt::MoveAction); return; }
        const QModelIndex node = indexAt(e->position().toPoint());
        Fm::PlacesModelItem* item = placesItem(pidx);
        const Fm::FilePath dest = item->path();
        const QString destLocal = localPathOf(dest);
        const bool trash = strcmp(dest.toString().get(), "trash:///") == 0;
        const bool direct = leftGesture_ && !trash && !destLocal.isEmpty();
        ExplorerDnd::Plan plan;
        bool rejected = false;
        if(direct) {
            const ExplorerDnd::DropUrls dropUrls = ExplorerDnd::classifyDrop(e->mimeData());
            rejected = dropUrls.kind == ExplorerDnd::UrlKind::Rejected;
            ExplorerDnd::Request request;
            request.sources = dropUrls.paths;
            request.nonLocalSources = dropUrls.kind == ExplorerDnd::UrlKind::Gio; request.fromTrash = dropUrls.allTrash; request.sourceSet = dropUrls.pathSet; request.sourceFolders = dropUrls.folders;
            request.destLocal = destLocal; request.modifiers = e->modifiers(); request.possible = e->possibleActions();
            plan = ExplorerDnd::planDrop(request);
        }
        if(direct && (rejected || plan.refusal == ExplorerDnd::Refusal::NoSources)) {
            e->setAccepted(false);   // hostile / foreign URLs: refused, no highlight, no label
            clearDrop();
            return;
        }
        if(direct && plan.refusal == ExplorerDnd::Refusal::IntoItself) {
            e->setDropAction(Qt::MoveAction); e->accept();   // accepted on purpose: its Drop answers with the message; no highlight, no label
            clearDrop();
            return;
        }
        // highlight of the node under the pointer
        const QPersistentModelIndex now(node);
        if(property("explorerNavDrop").value<QPersistentModelIndex>() != now) { setProperty("explorerNavDrop", QVariant::fromValue(now)); viewport()->update(); }
        if(direct && plan.ok()) {
            e->setDropAction(plan.action);
            ExplorerDnd::Session::instance().showTip(plan.action, node.data(Qt::DisplayRole).toString());
        } else {
            e->setDropAction(direct ? Qt::MoveAction : Qt::CopyAction);   // (the menu of the old rules, or nothing to do)
            ExplorerDnd::Session::instance().hideTip();
        }
        // spring-loaded: parked on a node with children for ~1 s expands it (measured on the navigation pane only)
        if(!spring_) {
            spring_ = new ExplorerDnd::HoverDwell(this);
            connect(spring_, &ExplorerDnd::HoverDwell::activated, this, [this](quint64 key) {
                const QModelIndex n = property("explorerNavDrop").value<QPersistentModelIndex>();
                if(n.isValid() && quint64(quintptr(n.internalPointer())) == key && model_->hasChildren(n) && !isExpanded(n)) setExpanded(n, true);
            });
        }
        spring_->pointerOver(model_->hasChildren(node) && !isExpanded(node) ? quint64(quintptr(node.internalPointer())) : 0);
        if(!scroller_) scroller_ = new ExplorerDnd::AutoScroller(this, this);
        scroller_->pointerMoved(e->position().toPoint());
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
        if(isStartRow(node)) { if(auto* sp = pane()) Q_EMIT sp->chdirRequested(type, pathOf(node)); return; }   // Home: the page, not the personal folder
        const QModelIndex pidx = proxyIndex(node);
        if(!pidx.isValid()) return;
        if(type == 1) Q_EMIT places_->pressed(pidx); else Q_EMIT places_->clicked(pidx);
    }

    void syncSelection() {
        if(!places_ || !places_->selectionModel()) return;
        auto* proxy = qobject_cast<QSortFilterProxyModel*>(places_->model());
        if(!proxy) return;
        // Home (home:///) is not a place of the model: it lights its own first row
        if(Fm::SidePane* sp = pane(); sp && sp->currentPath() && sp->currentPath().hasUriScheme("home")) {
            const QModelIndex start = findRole(QStringLiteral("home"));
            if(start.isValid()) { selectionModel()->setCurrentIndex(start, QItemSelectionModel::ClearAndSelect); return; }
        }
        const QModelIndexList sel = places_->selectionModel()->selectedIndexes();
        if(sel.isEmpty()) { selectionModel()->clearSelection(); return; }
        const QPersistentModelIndex want(proxy->mapToSource(sel.first().sibling(sel.first().row(), 0)));
        QModelIndex node = find(QModelIndex(), want);
        // the libfm "home" item is both rows (Home and the personal folder): browsing the real folder lights the personal folder one
        if(isStartRow(node)) { const QModelIndex user = findUser(QModelIndex()); if(user.isValid()) node = user; }
        if(node.isValid()) {
            // a place inside a collapsed parent (a drive of "Este Computador") must be visible when it is the current one
            if(expandToCurrent_) for(QModelIndex p = node.parent(); p.isValid(); p = p.parent()) if(!isExpanded(p)) setExpanded(p, true);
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

    QStandardItem* makeNode(Fm::PlacesModelItem* src, const QString& role, const QString& text, bool pinned, bool user) const {
        auto* node = new QStandardItem(text);
        node->setData(user, kUserKey);
        node->setEditable(false);
        node->setData(role, kRoleKey);
        node->setData(pinned, kPinnedKey);
        node->setData(QVariant::fromValue(QPersistentModelIndex(src->index())), kSrcRole);
        node->setToolTip(QString());
        return node;
    }

    // One planned node of the tree: where it comes from, how it shows and under which parent (index in the plan, -1 = top).
    struct Plan { Fm::PlacesModelItem* src; QString role, text; bool pinned; int parent; bool user = false; };

    void rebuild() {
        // The proxy and its source come from the live view: nothing is built (and no global PlacesModel is created) in the
        // directory-tree mode, when no PlacesView exists.
        if(!places_) return;
        auto* proxy = qobject_cast<QSortFilterProxyModel*>(places_->model());
        auto* pm = proxy ? qobject_cast<Fm::PlacesModel*>(proxy->sourceModel()) : nullptr;
        if(!pm) return;
        QStandardItem* placesRoot = pm->item(0); QStandardItem* devicesRoot = pm->item(1); QStandardItem* bookmarksRoot = pm->item(2);
        // items created after installItems() (the Recycle Bin of setShowTrash(true), ...) get their role/name now
        for(int i = 0; placesRoot && i < placesRoot->rowCount(); ++i) {
            QStandardItem* it = placesRoot->child(i, 0);
            if(it && !it->data(kRoleKey).isValid()) { installItems(pm); break; }
        }
        const auto visible = [&](QStandardItem* it) { return proxy->mapFromSource(it->index()).isValid(); };
        QHash<QByteArray, ExplorerMountEntry> mounts;
        for(const ExplorerMountEntry& m : explorerParseMountInfo(readMountInfo())) mounts.insert(m.mountPoint, m);

        QList<Plan> plan;
        const auto add = [&](Fm::PlacesModelItem* src, const QString& role, const QString& text, bool pinned, int parent, bool user = false) { plan.append({src, role, text, pinned, parent, user}); return int(plan.size()) - 1; };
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
            // the personal folder is marked by the identity of the item (the "home" place), not by comparing its path with $HOME
            if(home) add(home, QStringLiteral("folder"), QDir::home().dirName().isEmpty() ? home->text() : QDir::home().dirName(), false, pc, true);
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
        for(const Plan& p : std::as_const(plan)) sig << QStringLiteral("%1|%2|%3|%4|%5").arg(p.src ? QString::fromUtf8(p.src->path() ? p.src->path().toString().get() : "") : QString()).arg(p.role, p.text).arg(p.pinned).arg(p.parent) + (p.user ? QStringLiteral("|u") : QString());
        // The signature is made of VALUES (uri, role, text, pin, parent), never of item addresses: the PlacesModel recreates its
        // items on every bookmark change and a freed address is reused. Skipping also needs every node to still point to the
        // live item of the plan (a valid persistent index equal to the planned one).
        QList<QPersistentModelIndex> now;
        for(const Plan& p : std::as_const(plan)) now << QPersistentModelIndex(p.src->index());
        bool nodesLive = model_->rowCount() > 0 && built_.size() == now.size();
        for(int i = 0; nodesLive && i < now.size(); ++i) nodesLive = built_[i].isValid() && built_[i] == now[i];
        const bool trashFull = trash && !trashIsEmpty(trash);
        if(sig == signature_ && nodesLive) { applyTrashState(trashFull); return; }   // the bin filling / emptying changes only its glyph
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
            QStandardItem* node = makeNode(p.src, p.role, p.text, p.pinned, p.user);
            (p.parent < 0 ? model_->invisibleRootItem() : nodes[p.parent])->appendRow(node);
            nodes << node;
        }
        applyTrashState(trashFull);
        for(const QString& k : std::as_const(expandedKeys_)) { const QModelIndex i = findRole(k); if(i.isValid()) setExpanded(i, true); }
        if(expandAll_) expandAll();
        if(keepCursor && find(QModelIndex(), cursor).isValid()) selectionModel()->setCurrentIndex(find(QModelIndex(), cursor), QItemSelectionModel::ClearAndSelect);
        else syncSelection();
        doItemsLayout();
        verticalScrollBar()->setValue(qMin(scroll, verticalScrollBar()->maximum()));
        setUpdatesEnabled(true);
    }
    // The Recycle Bin node shows the empty or the full bin: set from libfm's item at every rebuild (PlacesModel refreshes that item's icon when
    // trash:/// changes, whoever changed it) and repainted only when the state really flipped.
    void applyTrashState(bool full) {
        const QModelIndex node = findRole(QStringLiteral("trash"));
        if(!node.isValid()) return;
        const QVariant now = node.data(kTrashFullKey);
        if(window()) window()->setProperty("explorerTrashFull", full);   // wave 34: the command bar of the window reads it (one monitor of trash:/// for the window)
        if(now.isValid() && now.toBool() == full) return;
        model_->setData(node, full, kTrashFullKey);
        viewport()->update();
    }
    static QByteArray readMountInfo() {
        // EXPLORER_NAV_MOUNTINFO: test seam (a file in the mountinfo format); the real table lives in /proc and never blocks
        const QString over = qEnvironmentVariable("EXPLORER_NAV_MOUNTINFO");
        QFile f(over.isEmpty() ? QStringLiteral("/proc/self/mountinfo") : over);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    QModelIndex findUser(const QModelIndex& parent) const {
        for(int r = 0; r < model_->rowCount(parent); ++r) {
            const QModelIndex i = model_->index(r, 0, parent);
            if(i.data(kUserKey).toBool()) return i;
            const QModelIndex c = findUser(i);
            if(c.isValid()) return c;
        }
        return {};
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
    ExplorerNetErrors::Presenter* errors_ = nullptr;   // L4: the window's non-modal mount / eject error box
    QString opName_;                                    // L4: display name of the node the running command was opened for
    bool chooser_ = false;
    bool expandAll_ = false;               // background menu marks: "Expandir todas as pastas" (off, as on Windows) and
    bool expandToCurrent_ = true;          // "Expandir para pasta atual" (on: the pane always showed the current folder; a mark now)
    QSet<QString> expandedKeys_;
    QList<QMetaObject::Connection> conns_;
    QStringList signature_;
    QList<QPersistentModelIndex> built_;       // source index each planned node was built from (liveness check of the skip path)
};


NavTree* navTreeOf(QWidget* pane) {     // no Q_OBJECT here: look it up by name as a QTreeView
    return pane ? static_cast<NavTree*>(pane->findChild<QTreeView*>(QStringLiteral("explorerNavTree"), Qt::FindDirectChildrenOnly)) : nullptr;
}

// The libraries of the pane, right after "Início": which ones, in which order and in which folder comes from ExplorerLibraries. The desktop
// is libfm's own item (moved and retargeted), the others are items added here. The model is left alone when it already is as wanted.
void applyLibraries(Fm::PlacesModel* model) {
    QStandardItem* root = model->item(0);
    if(!root) return;
    const ExplorerLibraries::State& state = ExplorerLibraries::instance()->state();
    QList<QStandardItem*> present;                 // the library items, as the model has them
    Fm::PlacesModelItem* desktop = nullptr;
    for(int i = 0; i < root->rowCount(); ++i) {
        QStandardItem* it = root->child(i, 0);
        if(!it || !it->data(kLibraryKey).isValid()) continue;
        present << it;
        if(it->data(kLibraryKey).toString() == QLatin1String(ExplorerLibraries::key(ExplorerLibraries::Desktop))) desktop = static_cast<Fm::PlacesModelItem*>(it);
    }
    const auto pathOfItem = [](QStandardItem* it) {
        const Fm::FilePath& p = static_cast<Fm::PlacesModelItem*>(it)->path();
        return p && p.isNative() ? QDir::cleanPath(QString::fromUtf8(p.localPath().get())) : QString();
    };
    struct Want { ExplorerLibraries::Id id; QString dir; bool shown; };
    QList<Want> wanted;
    const QString home = QDir::cleanPath(QDir::homePath());
    for(const ExplorerLibraries::Id id : state.order) {
        const bool shown = state.libraries[id].shown.value_or(true);   // a place unpinned on the pane stays hidden by the proxy
        const QString dir = ExplorerLibraries::path(id);
        if(id == ExplorerLibraries::Desktop) {
            if(desktop) wanted.append({id, dir, shown});
            continue;
        }
        if(!shown) continue;
        // A standard folder needs to exist and not be the personal folder itself. A folder the user chose is shown as it is, never
        // looked at here (a dead mount must not stop the window): opening it reports what is wrong.
        if(!ExplorerLibraries::isCustomPath(id)) {
            const bool there = std::any_of(present.cbegin(), present.cend(), [&](QStandardItem* it) {
                return it->data(kLibraryKey).toString() == QLatin1String(ExplorerLibraries::key(id)) && pathOfItem(it) == dir;
            });
            if(!there && (dir.isEmpty() || dir == home || !QDir(dir).exists())) continue;
        }
        wanted.append({id, dir, true});
    }
    std::stable_partition(wanted.begin(), wanted.end(), [](const Want& w) { return w.shown; });
    const auto roleOf = [](const Want& w) { return w.shown ? QLatin1String(ExplorerLibraries::key(w.id)) : QLatin1String("hidden"); };
    bool same = present.size() == wanted.size();
    for(int i = 0; same && i < wanted.size(); ++i) {
        same = present[i]->row() == i + 1 && present[i]->data(kLibraryKey).toString() == QLatin1String(ExplorerLibraries::key(wanted[i].id))
               && pathOfItem(present[i]) == wanted[i].dir && present[i]->data(kRoleKey).toString() == roleOf(wanted[i]);
    }
    if(same) {   // the rows stay; a library renamed in Preferences (or by another process) gets its new text
        for(QStandardItem* it : std::as_const(present)) {
            const int id = ExplorerLibraries::idOfKey(it->data(kLibraryKey).toString());
            if(id >= 0 && it->text() != ExplorerLibraries::name(ExplorerLibraries::Id(id))) it->setText(ExplorerLibraries::name(ExplorerLibraries::Id(id)));
        }
        return;
    }
    QList<QStandardItem*> desktopRow;
    for(int i = root->rowCount() - 1; i >= 0; --i) {
        QStandardItem* it = root->child(i, 0);
        if(!it || !it->data(kLibraryKey).isValid()) continue;
        if(it == desktop) desktopRow = root->takeRow(i);
        else root->removeRow(i);
    }
    int at = 1;
    for(const Want& w : std::as_const(wanted)) {
        const Fm::FilePath path = Fm::FilePath::fromLocalPath(QFile::encodeName(w.dir).constData());
        if(w.id == ExplorerLibraries::Desktop) {
            desktop->setText(ExplorerLibraries::name(ExplorerLibraries::Desktop));
            desktop->setPath(path);
            desktop->setData(roleOf(w), kRoleKey);
            root->insertRow(at++, desktopRow);
            continue;
        }
        auto* item = new Fm::PlacesModelItem(QIcon(), ExplorerLibraries::name(w.id), path);
        item->setData(QString(roleOf(w)), kRoleKey); item->setData(true, kPinnedKey);
        item->setData(QLatin1String(ExplorerLibraries::key(w.id)), kLibraryKey);
        root->insertRow(at++, item);
    }
}

void installItems(Fm::PlacesModel* model) {
    QStandardItem* root = model->item(0);
    if(!root) return;
    // rename the stock items to the Windows names, tag them with their icon role
    for(int i = 0; i < root->rowCount(); ++i) {
        auto* item = static_cast<Fm::PlacesModelItem*>(root->child(i, 0));
        if(!item || item->data(kRoleKey).isValid()) continue;
        const QString uri = item->path() ? QString::fromUtf8(item->path().toString().get()) : QString();
        const QString local = item->path() && item->path().isNative() ? QString::fromUtf8(item->path().localPath().get()) : QString();
        if(i == 0) { item->setText(QCoreApplication::translate("PCManFM::ExplorerNav", "Início")); item->setData(QStringLiteral("home"), kRoleKey); }
        else if(uri == QLatin1String("trash:///")) { item->setText(QCoreApplication::translate("PCManFM::ExplorerNav", "Lixeira")); item->setData(QStringLiteral("trash"), kRoleKey); }
        else if(uri == QLatin1String("computer:///")) { item->setText(QCoreApplication::translate("PCManFM::ExplorerNav", "Este Computador")); item->setData(QStringLiteral("computer"), kRoleKey); }
        else if(uri == QLatin1String("network:///")) { item->setText(QCoreApplication::translate("PCManFM::ExplorerNav", "Rede")); item->setData(QStringLiteral("network"), kRoleKey); }
        else if(uri.startsWith(QLatin1String("menu:"))) { item->setData(QStringLiteral("hidden"), kRoleKey); }
        else if(!local.isEmpty() && QDir::cleanPath(local) == ExplorerLibraries::defaultPath(ExplorerLibraries::Desktop)) {
            item->setText(ExplorerLibraries::name(ExplorerLibraries::Desktop)); item->setData(QStringLiteral("desktop"), kRoleKey); item->setData(true, kPinnedKey);
            item->setData(QStringLiteral("desktop"), kLibraryKey);
        }
    }
    applyLibraries(model);
    // one follower per model, for as long as it lives: every pane of every window shares it
    if(!model->property("explorerLibraries").toBool()) {
        model->setProperty("explorerLibraries", true);
        QObject::connect(ExplorerLibraries::instance(), &ExplorerLibraries::changed, model, [model] { applyLibraries(model); });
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
        ExplorerQuickAccess::instance()->follow();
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

void explorerNavSetChooser(QTreeView* tree) {
    if(tree && tree->objectName() == QLatin1String("explorerNavTree")) static_cast<NavTree*>(tree)->setChooser();
}

void explorerNavSetEmptyTrashTarget(std::function<QString(const QString&)> hook) { emptyTrashTargetHook() = std::move(hook); }

void explorerNavRunCommand(QTreeView* tree, int cmd, const QModelIndex& node) {
    if(tree && tree->objectName() == QLatin1String("explorerNavTree")) static_cast<NavTree*>(tree)->runCommand(ExplorerNavMenu::Cmd(cmd), node);
}

#ifdef EXPLORER_TEST_HOOKS
QJsonArray explorerNavSnapshotForTests(QTreeView* tree) {
    return tree && tree->objectName() == QLatin1String("explorerNavTree") ? static_cast<NavTree*>(tree)->snapshot() : QJsonArray();
}
#endif

int explorerNavWidthFor(QTreeView* tree) {
    if(!tree || !tree->model()) return 0;
    const QFontMetrics fm(tree->font());
    int need = 0;
    std::function<void(const QModelIndex&)> walk = [&](const QModelIndex& parent) {
        QAbstractItemModel* m = tree->model();
        for(int r = 0; r < m->rowCount(parent) && r < 200; ++r) {
            if(tree->isRowHidden(r, parent)) continue;   // a hidden row (a group header, a place the user hid) needs no room
            const QModelIndex i = m->index(r, 0, parent);
            const int off = parent.isValid() ? kExplorerNavChildIndent : 0;
            const int row = kTextLeft + off + fm.horizontalAdvance(i.data(Qt::DisplayRole).toString()) + kLabelRightPad + (i.data(kPinnedKey).toBool() ? kPinWidth : 0) + 1;
            need = qMax(need, row);
            if(tree->isExpanded(i) && m->rowCount(i) > 0) walk(i);   // the children of a collapsed row are not on screen
        }
    };
    walk(QModelIndex());
    QScrollBar* vsb = tree->verticalScrollBar();
    const bool scrolls = vsb && tree->verticalScrollBarPolicy() != Qt::ScrollBarAlwaysOff && (tree->verticalScrollBarPolicy() == Qt::ScrollBarAlwaysOn || vsb->maximum() > vsb->minimum());   // by the range: the bar is shown a moment later
    return need + 2 * tree->frameWidth() + (scrolls ? qMax(tree->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, tree), vsb->sizeHint().width()) : 0);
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
    if(items == 1) return QCoreApplication::translate("PCManFM::ExplorerNav", "1 item");
    return QCoreApplication::translate("PCManFM::ExplorerNav", "%1 itens").arg(QLocale().toString(items));
}

namespace {
// Between the count and the size of a selection text ("1 item selecionado  90,0 KB"); explorerStatusCenteredText() splits on it.
const QString& selectionSizeSeparator() { static const QString s = QStringLiteral("  "); return s; }
}

QString explorerStatusSelectionText(int selected, qint64 bytes, bool sizeKnown) {
    if(selected <= 0) return {};
    QString text = selected == 1 ? QCoreApplication::translate("PCManFM::ExplorerNav", "1 item selecionado") : QCoreApplication::translate("PCManFM::ExplorerNav", "%1 itens selecionados").arg(QLocale().toString(selected));
    if(sizeKnown) text += selectionSizeSeparator() + explorerFormatSize(bytes);
    return text;
}

QString explorerStatusCenteredText(const QString& total, const QString& selection, qint64 freeBytes) {
    QString text = total;
    if(!selection.isEmpty()) {
        const int cut = selection.indexOf(selectionSizeSeparator());
        text = cut < 0 ? selection : selection.left(cut) + QStringLiteral(" (") + selection.mid(cut + selectionSizeSeparator().size()).trimmed() + QLatin1Char(')');
    }
    if(freeBytes >= 0) {
        const QString free = QCoreApplication::translate("PCManFM::ExplorerNav", "%1 livres").arg(ExplorerDetails::formatSize(qulonglong(freeBytes), QLocale()));
        text = text.isEmpty() ? free : text + QStringLiteral(", ") + free;
    }
    return text;
}

QString explorerFormatSize(qint64 bytes) {
    // Windows shows three significant digits with binary units: 90,0 KB / 1,50 MB / 130 KB; below 1 KB "512 bytes".
    if(bytes < 1024) return QCoreApplication::translate("PCManFM::ExplorerNav", "%1 bytes").arg(QLocale().toString(bytes));
    static const char* units[] = {"KB", "MB", "GB", "TB"};
    double v = bytes / 1024.0; int u = 0;
    while(v >= 1000.0 && u < 3) { v /= 1024.0; ++u; }
    const int decimals = v < 10.0 ? 2 : (v < 100.0 ? 1 : 0);
    return QLocale().toString(v, 'f', decimals) + QLatin1Char(' ') + QLatin1String(units[u]);
}

} // namespace PCManFM
