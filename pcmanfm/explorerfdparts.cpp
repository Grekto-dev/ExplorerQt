// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// File dialog, upper and middle part (FD-2b). Measured x chosen: docs/fidelity/file-dialog-parts.md.
#include "explorerfdparts.h"

#include "explorerbadges.h"
#include "explorerbreadcrumb.h"
#include "explorerchrome.h"
#include "exploreranimation.h"
#include "explorercontent.h"
#include "explorertextfit.h"
#include "explorerappicons.h"
#include "explorerfdthumbs.h"
#include "explorerfolderviews.h"
#include "explorerhoverselect.h"
#include "explorerlibraries.h"
#include "explorerfileprompts.h"
#include "explorericons.h"
#include "explorericontheme.h"
#include "explorerproperties.h"
#include "explorerrenameprompts.h"
#include "explorersafetext.h"
#include "explorerscroll.h"
#include "explorerstyle_nav.h"
#include "explorertokens.h"
#include "explorerzoom.h"
#include "settings.h"
#include "view.h"

#include <libfm-qt6/cachedfoldermodel.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/folder.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/pathbar.h>
#include <libfm-qt6/pathedit.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <libfm-qt6/sidepane.h>
#include <libfm-qt6/utilities.h>

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QChildEvent>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QHeaderView>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScrollArea>
#include "explorercolumnfilter.h"
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <QProxyStyle>
#include <QScopeGuard>
#include <QScrollBar>
#include <QShortcut>
#include <QStyleOptionViewItem>
#include <QTimer>
#include <algorithm>
#include <unordered_map>
#include <iterator>
#include <QToolButton>
#include <QToolTip>
#include <QTreeView>

#include <cmath>
#include <functional>

#include <sys/stat.h>

#include <cerrno>

namespace {

// ---- theme --------------------------------------------------------------------------------------------------------------------------------

bool paletteDark() { return PCManFM::ExplorerAnimation::darkMode(); }

QString safe(const QString& text) {
    const auto& env = ExplorerFd::environment();
    return env.safeText ? env.safeText(text) : PCManFM::explorerSafeText(text);
}

// "&" in an action text is a mnemonic marker: a file name must not create one.
QString noMnemonic(const QString& text) { QString t = text; return t.replace(QLatin1Char('&'), QStringLiteral("&&")); }

bool isRemote(const QString& path) {
    const auto& env = ExplorerFd::environment();
    if(env.isRemoteMount) return env.isRemoteMount(path);
    return PCManFM::CrumbIO::isRemoteMountCached(path.toLocal8Bit());   // never reads /proc, never blocks
}

QString folderLabel(const QString& path) {
    if(const QString library = PCManFM::ExplorerLibraries::titleForFolder(path); !library.isEmpty()) return library;
    const QString name = QFileInfo(path).fileName();
    return name.isEmpty() ? path : name;
}

// Plates of the rows: measured light (open-light: selection #CCE8FF + 1 px #0078D4, hover #E5F3FF) and dark (round2/G: selected with focus #505050 +
// 1 px #C3C3C3, selected without focus #333333 and no contour; the hover of the dark list was not measured: the main window's measured #4D4D4D).
struct Plates { QColor selFill, selBorder, blurFill, blurBorder, hover; };
Plates platesFor(bool dark) {
    Plates p;
    if(dark) {
        p.selFill = QColor(0x50, 0x50, 0x50); p.selBorder = QColor(0xc3, 0xc3, 0xc3);
        p.blurFill = QColor(0x33, 0x33, 0x33); p.blurBorder = QColor();
        p.hover = QColor(0x4d, 0x4d, 0x4d);
    }
    else {
        p.selFill = QColor(0xcc, 0xe8, 0xff); p.selBorder = QColor(0x00, 0x78, 0xd4);
        p.blurFill = QColor(0xcc, 0xe8, 0xff); p.blurBorder = QColor(0x00, 0x78, 0xd4);   // round 1 measured the light selection once: same look with/without focus
        p.hover = QColor(0xe5, 0xf3, 0xff);
    }
    return p;
}

constexpr int kPillInsetY = 2;       // 24 px plate in the 28 px row (measured)
constexpr int kPillShortRight = 4;

int firstVisibleLogical(const QHeaderView* h) {
    for(int v = 0; v < h->count(); ++v) {
        const int l = h->logicalIndex(v);
        if(!h->isSectionHidden(l)) return l;
    }
    return 0;
}

// The local style of the list: the Explorer content style (header, metrics, scroll bars) with the plates of THE DIALOG painted by this class. The
// content style paints the plate of a selected / hovered row from the main window's tokens; the dialog's measured ones differ, so the state flags it
// reads are stripped and the plate is painted here first.
class FdStyle final : public QProxyStyle {
public:
    explicit FdStyle(const QString& baseName): QProxyStyle(new PCManFM::ExplorerContentStyle(baseName)) {}

    void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const override {
        if(element == CE_HeaderEmptyArea && option && qobject_cast<const QHeaderView*>(widget)) {
            // The room right of the last section (a column narrower than the list, e.g. one the user dragged) is painted by QHeaderView itself with the
            // palette's Window colour (#F0F0F0 / #202020: a lighter band in the user's capture). It is part of the header bar: the colour of the sections.
            painter->fillRect(option->rect, PCManFM::explorerContentTokens(PCManFM::ExplorerAnimation::darkMode()).background);
            return;
        }
        const auto* view = qobject_cast<const QAbstractItemView*>(widget);
        const auto* vo = element == CE_ItemViewItem ? qstyleoption_cast<const QStyleOptionViewItem*>(option) : nullptr;
        if(view && vo) {
            paintPlate(vo, painter, view);
            QStyleOptionViewItem copy(*vo);
            copy.state &= ~(State_Selected | State_MouseOver | State_HasFocus);
            QProxyStyle::drawControl(element, &copy, painter, widget);
            return;
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }

private:
    static void paintPlate(const QStyleOptionViewItem* vo, QPainter* painter, const QAbstractItemView* view) {
        const bool selected = vo->state & QStyle::State_Selected;
        const int row = vo->index.row();
        const bool hover = view->property("fdHoverRow").toInt() == row + 1;
        if(!selected && !hover) return;
        const Plates p = platesFor(view->property("fdDark").toBool());
        QColor fill, border;
        if(selected) {
            const bool focus = view->hasFocus();
            fill = (focus || hover) ? p.selFill : p.blurFill;
            border = (focus || hover) ? p.selBorder : p.blurBorder;
        }
        else fill = p.hover;
        QRect rect = vo->rect;
        const auto* tree = qobject_cast<const QTreeView*>(view);
        bool slice = false;
        if(tree) {
            // One plate spans the whole row; every cell paints its own slice of it (a repaint of one column must not lose it).
            const int left = tree->header()->sectionViewportPosition(firstVisibleLogical(tree->header()));
            rect = QRect(left, vo->rect.top(), qMax(0, tree->header()->length() - kPillShortRight), vo->rect.height());
            slice = true;
        }
        const QRect pill = rect.adjusted(0, kPillInsetY, 0, -kPillInsetY);
        painter->save();
        if(slice) painter->setClipRect(vo->rect, Qt::IntersectClip);
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(fill);
        painter->drawRoundedRect(QRectF(pill), selected ? 1.0 : 2.0, selected ? 1.0 : 2.0);
        if(border.isValid()) {
            painter->setPen(QPen(border, 1));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(QRectF(pill).adjusted(0.5, 0.5, -0.5, -0.5), 1.0, 1.0);
        }
        painter->restore();
    }
};

// ---- the filter of the list ---------------------------------------------------------------------------------------------------------------

class FdFilter final : public Fm::ProxyFolderModelFilter {
public:
    bool filterAcceptsRow(const Fm::ProxyFolderModel*, const std::shared_ptr<const Fm::FileInfo>& info) const override {
        if(!info) return true;
        const QString name = QString::fromStdString(info->name());
        if(!search.isEmpty() && !name.contains(search, Qt::CaseInsensitive)) return false;
        if(info->isDir()) return true;                       // folders always pass the type filter (they are how one navigates)
        if(onlyDirs) return false;
        if(!filter.patterns.isEmpty() && !ExplorerFd::matches(filter, name)) return false;
        return true;
    }
    ExplorerFd::NameFilter filter;
    QString search;
    bool onlyDirs = false;
};

// Calls a function when a widget is resized (the parts place their children by hand: the measured positions are not a layout's).
// A right-to-left layout mirrors every manual placement: x of a child of a parent `total` px wide.
inline int mirrored(const QWidget* parent, int x, int width) { return parent->isRightToLeft() ? parent->width() - x - width : x; }

class ResizeHook final : public QObject {
public:
    ResizeHook(QWidget* w, std::function<void()> fn): QObject(w), fn_(std::move(fn)) { w->installEventFilter(this); }
    bool eventFilter(QObject* w, QEvent* e) override {
        switch(e->type()) {
        case QEvent::Resize: fn_(); break;
        case QEvent::FontChange: case QEvent::LayoutDirectionChange: case QEvent::LanguageChange:   // the room the text needs / the side it starts on changed: one turn later (children have their new font by then)
            QTimer::singleShot(0, this, [this, w] { if(qobject_cast<QWidget*>(w)) fn_(); });
            break;
        default: break;
        }
        return false;
    }
private:
    std::function<void()> fn_;
};

// Runs `fn` when the widget is shown or hidden.
class VisibilityHook final : public QObject {
public:
    VisibilityHook(QWidget* w, std::function<void()> fn): QObject(w), fn_(std::move(fn)) {}
    bool eventFilter(QObject*, QEvent* e) override {
        if(e->type() == QEvent::ShowToParent || e->type() == QEvent::HideToParent) fn_();
        return false;
    }
private:
    std::function<void()> fn_;
};

// The catch area of the divider between the navigation pane and the list: invisible (nothing is painted; the gap stays the colour of the parts),
// horizontal-resize cursor, a real drag (press, move, release) that reports the width the pane should have. In a mirrored layout the pane is at the
// right and the x movement counts the other way.
class NavGrip final : public QWidget {
public:
    NavGrip(QWidget* parent, std::function<int()> width, std::function<void(int)> set, std::function<void(int)> done)
        : QWidget(parent), width_(std::move(width)), set_(std::move(set)), done_(std::move(done)) {
        setObjectName(QStringLiteral("explorerFdNavGrip"));
        setCursor(Qt::SplitHCursor);
        setFocusPolicy(Qt::NoFocus);
    }
protected:
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button() != Qt::LeftButton) { e->ignore(); return; }
        dragging_ = true;
        startX_ = e->globalPosition().x();
        startWidth_ = width_();
        e->accept();
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if(!dragging_) { e->ignore(); return; }
        const int dx = qRound(e->globalPosition().x() - startX_);
        set_(startWidth_ + (isRightToLeft() ? -dx : dx));
        e->accept();
    }
    void mouseReleaseEvent(QMouseEvent* e) override {
        if(!dragging_ || e->button() != Qt::LeftButton) { e->ignore(); return; }
        dragging_ = false;
        done_(width_());
        e->accept();
    }
private:
    std::function<int()> width_;
    std::function<void(int)> set_, done_;
    bool dragging_ = false;
    qreal startX_ = 0;
    int startWidth_ = 0;
};

// Plain-text tooltips: a folder named "<b>x" must not be rendered as HTML (item 36(c) of the build skill): the text stays in toolTip(),
// the tip shown is the escaped rich text of it.
class PlainTips final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* watched, QEvent* e) override {
        if(e->type() != QEvent::ToolTip) return false;
        auto* w = qobject_cast<QWidget*>(watched);
        if(!w || w->toolTip().isEmpty()) return false;
        QToolTip::showText(static_cast<QHelpEvent*>(e)->globalPos(), Qt::convertFromPlainText(w->toolTip(), Qt::WhiteSpaceNormal), w);
        return true;
    }
};

}  // namespace

// ============================================================================================================================================
// ExplorerFdView
// ============================================================================================================================================

// The rows' model: Name and Type are the columns whose text may be elided in the middle (declared: the view paints ElideMiddle). When one IS cut,
// its tooltip is the exact text (the audit's rule); a text that fits keeps the Explorer infotip.
class FdProxy final : public PCManFM::ExplorerFolderProxy {
public:
    using PCManFM::ExplorerFolderProxy::ExplorerFolderProxy;
    std::function<bool(const QModelIndex&, const QString&)> isCut;
    // W70: the picture of a row when the dialog's own loader has it (ExplorerFdThumbs: a cache lookup, nothing is started here). Without one, the icon of the type.
    std::function<QImage(const std::shared_ptr<const Fm::FileInfo>&)> thumbnail;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override {
        if(thumbnail && role == Qt::DecorationRole && index.column() == 0) {
            if(const auto info = fileInfoFromIndex(index)) {
                QImage image = thumbnail(info);
                if(!image.isNull()) {
                    image.setDevicePixelRatio(qApp->devicePixelRatio());   // the edge asked for is in device pixels (libfm sets it the same way)
                    const QIcon stamped = PCManFM::ExplorerAppIcons::stampThumbnail(*info, image);   // a video frame keeps the application's stamp, as in the main window
                    return stamped.isNull() ? QVariant::fromValue(image) : QVariant::fromValue(stamped);
                }
            }
        }
        if(index.isValid() && (index.column() == Fm::FolderModel::ColumnFileName || index.column() == Fm::FolderModel::ColumnFileType)) {
            if(role == PCManFM::kTextFitElidableRole) return true;
            // what a name SHOWS is cleaned (a direction override or a line break must not spoof it: "x<RLO>exe.txt"); the real name is what the file has
            if(role == Qt::DisplayRole && index.column() == Fm::FolderModel::ColumnFileName)
                return PCManFM::explorerSafeText(PCManFM::ExplorerFolderProxy::data(index, Qt::DisplayRole).toString());
            if(role == Qt::ToolTipRole && isCut) {
                const QString text = data(index, Qt::DisplayRole).toString();
                if(!text.isEmpty() && isCut(index, text)) return text;
            }
        }
        return PCManFM::ExplorerFolderProxy::data(index, role);
    }
};

class ExplorerFdView::Private {
public:
    int hover = -1;
    bool multi = false;
    QPointer<QAbstractItemView> filtered;   // the child the filters are installed on
    int dateW = 0, typeW = 0, sizeW = 0;    // the other columns' widths (measured, or the text's when wider); 0 = not dressed yet
    int user[4] = {0, 0, 0, 0};             // what the user gave each column (0 = automatic): wins over the calculated width
    QList<int> applied;                     // what fitColumns last asked for (to tell a drag from our own layout)
    QTimer changedTimer;                    // debounce of userColumnsChanged
    // W70 thumbnails (null = the option is off: no loader, no timer, no work)
    std::unique_ptr<ExplorerFdThumbs> thumbs;
    PCManFM::ExplorerHoverSelect* hoverSelect = nullptr;
    QTimer thumbTimer;                      // coalesces the refresh of the wanted rows (armed by a paint, never idle)
    bool thumbsPaused = true;               // the folder is loading: nothing is asked for (the listing is never made slower)
    QTimer zoomSettle;                      // runs from a step of the wheel until it rests: no picture is asked for meanwhile
    std::unordered_map<const Fm::FileInfo*, int> thumbRows;   // the rows asked for at the last refresh (proxy row), to repaint one when its picture arrives
};

ExplorerFdView::ExplorerFdView(QWidget* parent): Fm::FolderView(Fm::FolderView::DetailedListMode, parent), d(new Private) {
    setObjectName(QStringLiteral("explorerFdView"));
    d->hoverSelect = new PCManFM::ExplorerHoverSelect(this);
    setAcceptDrops(false);
    setIconSize(Fm::FolderView::DetailedListMode, QSize(16, 16));
    setIconSize(Fm::FolderView::CompactMode, QSize(16, 16));
    setIconSize(Fm::FolderView::IconMode, QSize(48, 48));
    setIconSize(Fm::FolderView::ThumbnailMode, QSize(48, 48));
    setHiddenColumns(PCManFM::Settings::defaultHiddenColumns());
    d->thumbTimer.setSingleShot(true);
    d->thumbTimer.setInterval(30);
    connect(&d->thumbTimer, &QTimer::timeout, this, [this] { refreshThumbnails(); });
    d->zoomSettle.setSingleShot(true);
    d->zoomSettle.setInterval(PCManFM::View::kZoomSettleMs);
    connect(&d->zoomSettle, &QTimer::timeout, this, [this] { syncThumbnailEdge(); });
    d->changedTimer.setSingleShot(true);
    d->changedTimer.setInterval(400);
    connect(&d->changedTimer, &QTimer::timeout, this, [this] { Q_EMIT userColumnsChanged(); });
    // libfm reports a divider the USER moved (a drag, or a double click that fits the content) and never its own layout; it keeps the new widths in its list
    connect(this, &Fm::FolderView::columnResizedByUser, this, [this] {
        const QList<int> now = getCustomColumnWidths();   // by visual column
        bool changed = false;
        if(now.isEmpty()) {   // "Auto-resize columns" of the header menu: everything automatic again
            for(int& w : d->user) { if(w != 0) changed = true; w = 0; }
        }
        else {
            for(int i = 0; i < 4 && i < now.size(); ++i) {
                if(now.at(i) <= 0 || (i < d->applied.size() && now.at(i) == d->applied.at(i))) continue;   // not a change we did not make
                const int w = std::clamp(now.at(i), kMinUserColumn, kMaxUserColumn);
                if(d->user[i] != w) { d->user[i] = w; changed = true; }
            }
        }
        if(changed) { d->applied = now.mid(0, 4); d->changedTimer.start(); }
    });
    dress();
}

ExplorerFdView::~ExplorerFdView() = default;

bool ExplorerFdView::dark() const { return paletteDark(); }
int ExplorerFdView::hoverRow() const { return d->hover; }

void ExplorerFdView::setMode(Fm::FolderView::ViewMode mode) { switchMode(mode, false); }

void ExplorerFdView::switchMode(Fm::FolderView::ViewMode mode, bool zooming) {
    using namespace PCManFM;
    if(auto* old = childView()) {   // libfm deletes the child when the mode crosses list <-> tree: leave its events alone first
        if(mode != viewMode()) { old->removeEventFilter(this); if(old->viewport()) old->viewport()->removeEventFilter(this); }
    }
    d->hoverSelect->park();
    explorerHoldLayout(childView());
    Fm::FolderView::setViewMode(mode);
    explorerHoldLayout(childView());
    dress();
    if(!zooming && explorerReleaseLayout(childView())) childView()->doItemsLayout();
}

void ExplorerFdView::zoomTo(Fm::FolderView::ViewMode mode, int px, bool sameLayout) {
    const PCManFM::ExplorerZoom::ListState before(childView());
    if(d->thumbs) d->zoomSettle.start();
    {
        const QSignalBlocker quiet(model());   // libfm tells every row changed at each thumbnail size; the new layout asks every row anyway
        setIconSize(mode, QSize(px, px));
        if(mode != viewMode()) switchMode(mode, true);   // laid out by restore()
    }
    before.restore(childView(), sameLayout);
}

void ExplorerFdView::useModel(Fm::ProxyFolderModel* model) {
    setModel(model);
    // W70: asked once, when the dialog is built; off = nothing below exists
    if(!d->thumbs && ExplorerFd::thumbnailsEnabled()) {
        if(auto* proxy = dynamic_cast<FdProxy*>(model)) {
            d->thumbs = std::make_unique<ExplorerFdThumbs>();
            ExplorerFdThumbs* loader = d->thumbs.get();
            proxy->thumbnail = [this, loader](const std::shared_ptr<const Fm::FileInfo>& info) { return loader->image(info, qRound(iconSize(viewMode()).width() * qApp->devicePixelRatio())); };
            loader->onReady = [this](const std::shared_ptr<const Fm::FileInfo>& info) { onThumbnailReady(info); };
        }
    }
    dress();
}

// ---- thumbnails (W70) ---------------------------------------------------------------------------------------------------------------------------
// Which rows are on the screen is read from the view, not guessed: the first row whose cell ends below the top of the viewport and the last one that
// starts above its bottom (two binary searches over visualRect: the rows follow the flow of the view, top to bottom, or left to right in the compact
// mode), plus one screen on each side. Rows come in order of nearness to the screen. Called from a coalescing timer that only a PAINT arms: a view
// that is not painted (hidden, loading, idle) costs nothing, and no model signal runs this while a 50 000 row folder is arriving.
void ExplorerFdView::scheduleThumbnails() {
    if(d->thumbs && !d->thumbTimer.isActive()) d->thumbTimer.start();
}

void ExplorerFdView::syncThumbnailEdge() {
    if(!d->thumbs || d->zoomSettle.isActive()) return;
    const int icon = iconSize(viewMode()).width();
    d->thumbs->changeEdge(qRound(icon * qApp->devicePixelRatio()));
    d->thumbRows.clear();
    scheduleThumbnails();
}

void ExplorerFdView::pauseThumbnails() {
    d->thumbsPaused = true;
    if(d->thumbs) { d->thumbs->reset(); d->thumbRows.clear(); d->thumbTimer.stop(); }
}

void ExplorerFdView::resumeThumbnails() {
    d->thumbsPaused = false;
    scheduleThumbnails();
}

ExplorerFdThumbs* ExplorerFdView::thumbnails() const { return d->thumbs.get(); }

void ExplorerFdView::onThumbnailReady(const std::shared_ptr<const Fm::FileInfo>& info) {
    QAbstractItemView* c = childView();
    Fm::ProxyFolderModel* proxy = model();
    if(!c || !proxy) return;
    const auto it = d->thumbRows.find(info.get());
    if(it != d->thumbRows.end()) {
        const QModelIndex idx = proxy->index(it->second, 0);
        if(idx.isValid() && proxy->fileInfoFromIndex(idx) == info) { proxy->dataChanged(idx, idx, {Qt::DecorationRole}); return; }   // that row only
    }
    c->viewport()->update();   // the rows moved since the request: repaint what is shown
}

void ExplorerFdView::refreshThumbnails() {
    if(!d->thumbs || d->thumbsPaused || d->zoomSettle.isActive()) return;
    QAbstractItemView* c = childView();
    Fm::ProxyFolderModel* proxy = model();
    if(!c || !proxy || d->thumbs->edge() <= 0) return;
    std::vector<std::shared_ptr<const Fm::FileInfo>> rows;
    d->thumbRows.clear();
    const int n = proxy->rowCount();
    if(n > 0 && c->viewport()->isVisible()) {
        const auto* list = qobject_cast<QListView*>(c);
        const bool vertical = !(list && list->flow() == QListView::TopToBottom && list->isWrapping());   // Details and the icon modes scroll down, the compact mode sideways
        const QRect vp = c->viewport()->rect();
        const int lo = vertical ? vp.top() : vp.left(), hi = vertical ? vp.bottom() : vp.right(), span = hi - lo + 1;
        const auto rectOf = [&](int r) { return c->visualRect(proxy->index(r, 0)); };
        const auto startOf = [&](const QRect& q) { return vertical ? q.top() : q.left(); };
        const auto endOf = [&](const QRect& q) { return vertical ? q.bottom() : q.right(); };
        // a cell that is not laid out yet has no rectangle: it counts as "after", so the (laid out) prefix is what the searches see
        const auto firstEndAtLeast = [&](int x) { int a = 0, b = n; while(a < b) { const int m = (a + b) / 2; const QRect q = rectOf(m); if(q.isValid() && endOf(q) < x) a = m + 1; else b = m; } return a; };
        const auto firstStartAfter = [&](int x) { int a = 0, b = n; while(a < b) { const int m = (a + b) / 2; const QRect q = rectOf(m); if(!q.isValid() || startOf(q) > x) b = m; else a = m + 1; } return a; };
        const int v0 = firstEndAtLeast(lo), v1 = firstStartAfter(hi) - 1;
        if(v0 <= v1 && v0 < n) {
            const int m0 = firstEndAtLeast(lo - span), m1 = std::min(n - 1, firstStartAfter(hi + span) - 1);
            const int budget = 2 * ExplorerFdThumbs::kMaxWanted;   // rows looked at, thumbnailable or not
            int looked = 0;
            const auto take = [&](int r) {
                ++looked;
                if(const auto info = proxy->fileInfoFromIndex(proxy->index(r, 0)); info && info->canThumbnail()) { rows.push_back(info); d->thumbRows[info.get()] = r; }
            };
            for(int r = v0; r <= v1 && looked < budget; ++r) take(r);            // on the screen
            for(int r = v1 + 1; r <= m1 && looked < budget; ++r) take(r);        // the screen below / to the right
            for(int r = v0 - 1; r >= m0 && looked < budget; --r) take(r);        // the screen above / to the left
        }
    }
    d->thumbs->setWanted(rows);
}

void ExplorerFdView::setMultiSelection(bool on) {
    d->multi = on;
    if(auto* c = childView()) c->setSelectionMode(on ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
}

// Everything the dialog does to the child view libfm made (called again whenever libfm recreates it).
void ExplorerFdView::dress() {
    QAbstractItemView* child = childView();
    if(!child) return;
    const bool dk = dark();
    QProxyStyle* local = nullptr;
    for(QObject* o : child->children()) if((local = dynamic_cast<FdStyle*>(o))) break;
    if(!local) {
        local = new FdStyle(qApp->style()->objectName());
        local->setParent(child);
        child->setStyle(local);
    }
    PCManFM::explorerPaintPicturesOnly(child);
    PCManFM::explorerPlaceLinkBadge(child);
    child->viewport()->installEventFilter(this);
    child->installEventFilter(this);
    PCManFM::ExplorerScroll::Area::watch(child, {{}, [this] { d->hoverSelect->park(); }, false, true});   // before this filter and libfm's
    PCManFM::ExplorerZoom::WheelArea::watch(child, [this](int steps) {
        d->hoverSelect->park();
        if(steps != 0) Q_EMIT zoomWheel(steps);
    });
    d->hoverSelect->watch(child);
    child->setMouseTracking(true);
    child->viewport()->setMouseTracking(true);
    child->setAttribute(Qt::WA_Hover, true);
    // no drag out, no drop in (security 6): the list is a chooser, not a file manager
    child->setDragEnabled(false);
    child->setAcceptDrops(false);
    child->viewport()->setAcceptDrops(false);
    child->setDragDropMode(QAbstractItemView::NoDragDrop);
    child->setSelectionMode(d->multi ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection);
    child->setEditTriggers(QAbstractItemView::NoEditTriggers);   // only F2 / "Nova pasta" / the menu start an edit
    PCManFM::explorerApplyContentTheme(child, dk);
    child->setProperty("fdDark", dk);
    child->setTextElideMode(Qt::ElideMiddle);   // declared elision (the cut cell's tooltip is its exact text, see FdProxy)
    if(QWidget* owner = child->parentWidget()) if(owner->layout()) owner->layout()->setContentsMargins(0, 0, 0, 0);   // the dialog's list has no 15 px indent
    if(auto* tree = qobject_cast<QTreeView*>(child)) {
        tree->setIndentation(0);
        // every Details row is kRowHeight tall (the style answers it for any cell): Qt may measure ONE row (50 000 rows). Item 45(b): the cache is
        // taken while the rows are laid out, so a tree that already laid them out without the flag lays them out again once.
        const bool wasUniform = tree->uniformRowHeights();
        tree->setUniformRowHeights(true);
        if(!wasUniform && tree->model() && tree->model()->rowCount() > 0) tree->doItemsLayout();
        QTimer::singleShot(0, this, [this] { healRows(); });
        tree->header()->setStyle(local);
        tree->header()->setSectionsClickable(true);
        tree->header()->setHighlightSections(false);
        PCManFM::explorerTrackHeader(tree);   // the title under the pointer lights up
        tree->header()->setMinimumSectionSize(40);
        tree->header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        if(tree->model()) PCManFM::explorerKeepDetailsOrder(tree);   // the order of the Windows columns survives every model reset (a new folder)
        // MEASURED: Name 272 / Date modified 144 / Type 120 / Size 80 (per visual column; 0 = hidden columns)
        // A bigger font makes the date / size texts wider than the measured columns: those two grow with the text (the name and the type are
        // elided in the middle with the full text as tooltip, as before).
        const QFontMetrics fm(tree->font());
        // the widest the locale's own date text gets (a 12-hour locale adds "PM"): measured on two sample moments, the way the model formats them
        int dateText = 0;
        for(const QDateTime& when : {QDateTime(QDate(2028, 8, 28), QTime(8, 48)), QDateTime(QDate(2028, 12, 28), QTime(12, 48)), QDateTime(QDate(2028, 8, 28), QTime(20, 48))})
            dateText = qMax(dateText, fm.horizontalAdvance(PCManFM::explorerDateText(qint64(when.toSecsSinceEpoch()))));
        const int dateW = qMax(kColDate, dateText + 20);
        const int sizeW = qMax(kColSize, fm.horizontalAdvance(QStringLiteral("888,8 KB")) + 20);
        // The type text the dialog meets most (a folder, a text document) in the language of the UI: "Documento de Texto" needs more than the measured 120
        // px in some fonts. The column grows with it (the Size column, mostly out of view at the measured width, moves right); any other type that is
        // still wider is elided in the middle with its full text as tooltip.
        int typeText = 0;
        for(const QString& type : {PCManFM::explorerTypeText(QStringLiteral("x"), true), PCManFM::explorerTypeText(QStringLiteral("x.txt"), false)}) typeText = qMax(typeText, fm.horizontalAdvance(type));
        const int typeW = qMax(kColType, typeText + 20);
        d->dateW = dateW; d->typeW = typeW; d->sizeW = sizeW;
        fitColumns();
    }
    syncThumbnailEdge();   // W70: the thumbnails are as big as this mode's icon
}

// Windows, resized (round2/H): the columns already measured keep their widths and Name is the one that grows. At the measured width (and under it)
// nothing changes: Name is 272 and the Size column is reached by scrolling, as on Windows.
// A width the user gave a column wins over the calculated one (and the calculated Name shrinks / grows with the others), so a resize of the window, a new
// folder or a new mode never undoes a drag.
void ExplorerFdView::fitColumns() {
    auto* tree = qobject_cast<QTreeView*>(childView());
    if(!tree || d->dateW <= 0) return;
    const int date = d->user[1] > 0 ? d->user[1] : d->dateW, type = d->user[2] > 0 ? d->user[2] : d->typeW, size = d->user[3] > 0 ? d->user[3] : d->sizeW;
    const int name = d->user[0] > 0 ? d->user[0] : std::max(int(kColName), tree->viewport()->width() - date - type - size);
    d->applied = {name, date, type, size};
    setCustomColumnWidths({name, date, type, size, 0, 0, 0, 0});
}

QList<int> ExplorerFdView::userColumnWidths() const { return QList<int>(std::begin(d->user), std::end(d->user)); }

void ExplorerFdView::setUserColumnWidths(const QList<int>& widths) {
    for(int i = 0; i < 4; ++i) {
        const int w = widths.value(i);
        d->user[i] = (w >= kMinUserColumn && w <= kMaxUserColumn) ? w : 0;
    }
    fitColumns();
}

// uniformRowHeights caches -1 when the first layout ran before the header had its sections: heal it (no hover plate / no rect otherwise).
void ExplorerFdView::healRows() {
    auto* tree = qobject_cast<QTreeView*>(childView());
    if(!tree || !tree->uniformRowHeights() || !tree->model() || tree->model()->rowCount() <= 0) return;
    if(tree->visualRect(tree->model()->index(0, 0)).height() <= 0) tree->doItemsLayout();
}

void ExplorerFdView::contextMenuEvent(QContextMenuEvent* event) { event->accept(); }   // no menu of libfm, none of the app
void ExplorerFdView::childDragEnterEvent(QDragEnterEvent* event) { event->ignore(); }
void ExplorerFdView::childDragMoveEvent(QDragMoveEvent* event) { event->ignore(); }
void ExplorerFdView::childDropEvent(QDropEvent* event) { event->ignore(); }

void ExplorerFdView::onFileClicked(int type, const std::shared_ptr<const Fm::FileInfo>& info) {
    if(type != ActivatedClick || !info) return;   // no menu on right / middle click, nothing is launched
    const auto local = info->path().localPath();
    if(!local) return;   // not a local item (phase 1: no remote places)
    Q_EMIT itemActivated(QString::fromLocal8Bit(local.get()), info->isDir());
}

bool ExplorerFdView::event(QEvent* e) {
    if(e->type() == QEvent::PaletteChange || e->type() == QEvent::ApplicationPaletteChange) {
        // QApplication::setPalette re-resolves every palette AFTER this event: dress again one turn later (the sheet first, the palette second)
        QTimer::singleShot(0, this, [this] {
            if(QAbstractItemView* c = childView()) { if(c->property("fdDark").toBool() != dark()) { dress(); c->viewport()->update(); } }
        });
    }
    return Fm::FolderView::event(e);
}

bool ExplorerFdView::eventFilter(QObject* watched, QEvent* e) {
    QAbstractItemView* child = childView();
    bool hoverClock = false;
    const auto handled = qScopeGuard([&] { if(hoverClock) d->hoverSelect->handled(); });
    if(child && watched == child->viewport()) {
        hoverClock = d->hoverSelect->viewportEvent(child, e);
        switch(e->type()) {
        case QEvent::MouseMove: case QEvent::HoverMove: case QEvent::HoverEnter: {
            const QPoint pos = e->type() == QEvent::MouseMove ? static_cast<QMouseEvent*>(e)->position().toPoint() : static_cast<QHoverEvent*>(e)->position().toPoint();
            const QModelIndex idx = child->indexAt(pos);
            const int row = idx.isValid() ? idx.row() : -1;
            if(row != d->hover) { d->hover = row; child->setProperty("fdHoverRow", row + 1); child->viewport()->update(); }
            break;
        }
        case QEvent::Resize:
            fitColumns();
            break;
        case QEvent::Leave: case QEvent::HoverLeave:
            if(d->hover != -1) { d->hover = -1; child->setProperty("fdHoverRow", 0); child->viewport()->update(); }
            break;
        case QEvent::Paint:
            scheduleThumbnails();   // what is painted is what the screen shows now: the loader follows it (30 ms coalescing, no timer when nothing is painted)
            if(auto* list = qobject_cast<QListView*>(child)) {
                if(list->viewMode() == QListView::IconMode) {   // the icon modes light the whole item: plates under the delegate's icon and label
                    child->setProperty("explorerHoverRow", d->hover + 1);
                    QPainter p(child->viewport());
                    PCManFM::explorerPaintCellPlates(list, &p, static_cast<QPaintEvent*>(e)->region());
                }
            }
            break;
        case QEvent::ChildAdded: {
            QPointer<QObject> editor = static_cast<QChildEvent*>(e)->child();
            ExplorerRename::EditorFilter::attach(this, editor.data());   // invalid-character balloon, extension / name-taken boxes
            break;
        }
        default: break;
        }
    }
    else if(child && watched == child && e->type() == QEvent::KeyPress) {
        auto* k = static_cast<QKeyEvent*>(e);
        const Qt::KeyboardModifiers m = k->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
        const auto fire = [this](Key key) { Q_EMIT keyCommand(key); return true; };
        if(m == Qt::AltModifier && k->key() == Qt::Key_Left) return fire(Key::Back);
        if(m == Qt::AltModifier && k->key() == Qt::Key_Right) return fire(Key::Forward);
        if(m == Qt::AltModifier && k->key() == Qt::Key_Up) return fire(Key::Up);
        if(m == Qt::NoModifier && k->key() == Qt::Key_Backspace) return fire(Key::Up);
        if(m == Qt::NoModifier && k->key() == Qt::Key_F2) return fire(Key::Rename);
        if(m == Qt::NoModifier && k->key() == Qt::Key_Delete) return fire(Key::Delete);
        if(m == Qt::NoModifier && k->key() == Qt::Key_F5) return fire(Key::Refresh);
    }
    return Fm::FolderView::eventFilter(watched, e);
}

// ============================================================================================================================================
// ExplorerFdParts
// ============================================================================================================================================

namespace {
using ViewMode = ExplorerFdParts::ViewMode;
// The rows of the view menu
struct Mode { const char* text; ViewMode mode; Fm::FolderView::ViewMode libfm; int icon; const char* id; };
const Mode modes[] = {
    {QT_TRANSLATE_NOOP("ExplorerFileDialog", "Ícones extra grandes"), ViewMode::Icons, Fm::FolderView::IconMode, 128, "xl"}, {QT_TRANSLATE_NOOP("ExplorerFileDialog", "Ícones grandes"), ViewMode::Icons, Fm::FolderView::IconMode, 96, "l"},
    {QT_TRANSLATE_NOOP("ExplorerFileDialog", "Ícones médios"), ViewMode::Icons, Fm::FolderView::IconMode, 48, "m"}, {QT_TRANSLATE_NOOP("ExplorerFileDialog", "Ícones pequenos"), ViewMode::List, Fm::FolderView::CompactMode, 16, "s"},
    {QT_TRANSLATE_NOOP("ExplorerFileDialog", "Lista"), ViewMode::List, Fm::FolderView::CompactMode, 16, "list"}, {QT_TRANSLATE_NOOP("ExplorerFileDialog", "Detalhes"), ViewMode::Details, Fm::FolderView::DetailedListMode, 16, "details"}};

const Mode& modeRow(const QByteArray& id) {
    const Mode* row = std::find_if(std::begin(modes), std::end(modes), [&](const Mode& m) { return id == m.id; });
    return row != std::end(modes) ? *row : modes[5];
}
}   // namespace

class ExplorerFdParts::Private {
public:
    ExplorerFdParts* q = nullptr;
    // children
    QWidget* row = nullptr; QWidget* command = nullptr; QWidget* nav = nullptr;
    Fm::PathBar* bar = nullptr;
    QToolButton *back = nullptr, *forward = nullptr, *recent = nullptr, *up = nullptr;
    QToolButton *barHistory = nullptr, *barRefresh = nullptr;   // inside the address box: the history chevron and Refresh (MEASURED: 68 px right of the crumbs)
    QLabel* barIcon = nullptr;                                  // the folder icon before the crumbs
    QLabel* filterCrumb = nullptr;   // p21: the checked groups of the column filter, one more piece of the address (measured: this dialog only)
    QString filterText;
    void syncFilterCrumb();
    void layoutAddressBox();
    QAction* searchAction = nullptr;
    QLineEdit* search = nullptr;
    QToolButton *organize = nullptr, *newFolder = nullptr, *viewButton = nullptr;
    QMenu *organizeMenu = nullptr, *viewMenu = nullptr, *layoutMenu = nullptr, *recentMenu = nullptr;
    QAction *actCut = nullptr, *actCopy = nullptr, *actPaste = nullptr, *actUndo = nullptr, *actRedo = nullptr, *actSelectAll = nullptr, *actLayout = nullptr, *actOptions = nullptr,
            *actDelete = nullptr, *actRename = nullptr, *actRemoveProps = nullptr, *actProps = nullptr, *actClose = nullptr, *actNavPane = nullptr;
    Fm::SidePane* side = nullptr;
    QPointer<QLabel> emptyLabel;         // libfm deletes the child view (and this label with its viewport) when the mode crosses list <-> tree
    ExplorerFdView* view = nullptr;
    // model
    PCManFM::ExplorerFolderProxy* proxy = nullptr;
    Fm::CachedFolderModel* model = nullptr;
    std::shared_ptr<Fm::Folder> folder;
    FdFilter filter;
    QTimer searchTimer;
    // state
    QString current;                     // the folder shown (cleaned absolute path)
    QStringList backList, forwardList;   // nearest last / nearest first
    bool browserHidden = false;   // "Ocultar pastas": only the address row is left (the nav pane, the commands and the list are hidden)
    bool readOnly = false, multi = false, navVisible = true, errored = false, darkNow = false, themeQueued = false;
    int errorCode = 0;
    quint64 generation = 0;
    ViewMode mode = ViewMode::Details;
    PCManFM::ExplorerZoom::Stop shown{"details", 16};   // the row of the view menu and the size of the icons
    PCManFM::ExplorerZoom::Stop chosen{"details", 16};  // the last choice in the menu: what a folder without a size of its own shows
    QHash<QString, PCManFM::ExplorerZoom::Stop> sizes;    // what the wheel left in the folders of this dialog
    std::unique_ptr<PCManFM::ExplorerFolderViews> views;  // ... and in earlier ones (null: this dialog remembers nothing)
    std::optional<PCManFM::ExplorerZoom::Stop> ownView(const QString& folder);
    void keepView(const QString& folder, const PCManFM::ExplorerZoom::Stop& stop);
    void show(const PCManFM::ExplorerZoom::Stop& to, bool step);
    void showViewOfFolder();
    int zoomSteps = 0;                                    // turns of the wheel waiting for the event loop
    QString pendingEdit;                 // the "Nova pasta" waiting for its row
    int pendingTries = 0;
    QTimer pendingTimer;

    QStringList recentAll() const {
        QStringList l;
        for(int i = backList.size() - 1; i >= 0; --i) l << backList.at(i);
        for(const QString& f : forwardList) l << f;
        return l;
    }

    bool navigate(const QString& raw, bool record);
    void leaveFolder();
    void syncChrome();
    void syncNames();
    void updateEmpty();
    QLabel* ensureEmptyLabel();
    void applyTabOrder();
    QList<QWidget*> tabChain() const;
    void applyFilter();
    void applyTheme();
    void buildAddressRow();
    void buildCommandBar();
    void buildNavPane();
    int navWidthNow() const;
    int navMaxNow() const;                        // half the parts, never the list under 240 px, never under the minimum
    void setUserNav(int width);                   // a drag step: clamp, remember, lay out again
    int userNav = 0;                              // the width the user chose (0: automatic, see navWidthNow)
    QWidget* grip = nullptr;
    std::function<void()> relayout;               // the layout of the parts (the resize hook runs it)
    QPointer<QAbstractItemModel> navModelHooked;
    bool relayoutQueued = false;
    int lastNavExtra = 0;   // the value navExtraWidthChanged last announced
    void hookNavModel();                          // the pane's rows arrive after the first layout (and change with the places): widen again then
    void refreshOrganize();
    void tryPendingEdit();
    QString emptyMessage() const;
    QString makeNewFolder();
    int itemCountNow() const;
};

// ---- stylesheets of the two strips ---------------------------------------------------------------------------------------------------------
namespace {

QString rowSheet(bool dark) {
    const auto& c = PCManFM::ExplorerTokens::chrome(dark);
    const QString bg = dark ? QStringLiteral("#191919") : QStringLiteral("#FFFFFF");               // MEASURED: navigation strip / fields
    const QString border = dark ? QStringLiteral("#3A3A3A") : QStringLiteral("#D9D9D9");           // light MEASURED (#D9D9D9); dark INFERRED
    return PCManFM::explorerStyleSheet(dark) + QStringLiteral(
        "QWidget#explorerFdAddressRow { background:%1; }\n"
        "QToolButton#explorerFdNav { background:transparent; border:0; border-radius:4px; padding:0; margin:0; min-height:0; }\n"
        "QToolButton#explorerFdNav:hover:enabled { background:%2; }\n"
        "QToolButton#explorerFdNav:pressed:enabled { background:%3; }\n"
        "QToolButton#explorerFdNav::menu-indicator { image:none; width:0; }\n"
        "QWidget#explorerAddress { background:%1; border:1px solid %4; border-radius:0; }\n"
        // the in-box history chevron / Refresh: the app's own sheet pads every QToolButton of the address bar (33 px) for the crumbs; these are glyph-only
        "QWidget#explorerAddress QToolButton#explorerFdBarBtn { background:transparent; border:0; border-radius:4px; padding:0; margin:0; min-height:0; max-height:32px; }\n"
        "QWidget#explorerAddress QToolButton#explorerFdBarBtn:hover:enabled { background:%2; }\n"
        "QWidget#explorerAddress QToolButton#explorerFdBarBtn:pressed:enabled { background:%3; }\n"
        "QWidget#explorerAddress QToolButton#explorerFdBarBtn::menu-indicator { image:none; width:0; }\n"
        "QLineEdit#explorerFdSearch { background:%1; color:%5; border:1px solid %4; border-radius:0; padding:0 6px; min-height:0; max-height:36px; selection-background-color:%6; selection-color:#ffffff; }\n"
        "QLineEdit#explorerFdSearch:focus { border:1px solid #0078D4; }\n")
        .arg(bg, QString::fromLatin1(c.navHover), QString::fromLatin1(c.navPressed), border, QString::fromLatin1(c.text), QString::fromLatin1(c.accent));
}

QString commandSheet(bool dark) {
    const auto& c = PCManFM::ExplorerTokens::chrome(dark);
    const QString bg = dark ? QStringLiteral("#202020") : QStringLiteral("#F5F6F7");               // MEASURED (claro #F5F6F7, fio #E8E9EA; escuro #202020)
    const QString line = dark ? QStringLiteral("#2B2B2B") : QStringLiteral("#E8E9EA");             // dark INFERRED
    const QString hover = dark ? QString::fromLatin1(c.cmdHover) : QStringLiteral("#DCEBF4");      // MEASURED (claro): hover de Organizar
    return QStringLiteral(
        "QWidget#explorerFdCommandBar { background:%1; border:0; border-bottom:1px solid %2; }\n"
        "QToolButton#explorerFdCmd { background:transparent; border:0; border-radius:4px; padding:0 8px; margin:0; min-height:0; color:%3; }\n"
        "QToolButton#explorerFdCmd:hover:enabled { background:%4; }\n"
        "QToolButton#explorerFdCmd:pressed:enabled { background:%5; }\n"
        "QToolButton#explorerFdCmd:disabled { color:%6; }\n"
        "QToolButton#explorerFdCmd[popupMode=\"2\"] { padding-right:20px; }\n"
        "QToolButton#explorerFdCmd::menu-indicator { image:url(%7); width:8px; height:8px; subcontrol-origin:padding; subcontrol-position:right center; right:6px; }\n"
        "QToolButton#explorerFdCmd[explorerNoIndicator=\"true\"]::menu-indicator { image:none; width:0; height:0; }\n")
        .arg(bg, line, QString::fromLatin1(c.text), hover, QString::fromLatin1(c.cmdPressed), QString::fromLatin1(c.textDisabled),
             PCManFM::ExplorerIcons::resourcePath(QStringLiteral("chevron-down"), dark));
}

// A themed Fluent glyph recoloured to `color` (the search lupa and the in-box buttons are grey in Windows, not the full-contrast ink of the app's own icons),
// `glyph` px of ink centred in a `box` px square, at the device pixel ratio of the screen.
QIcon tinted(const QString& name, int glyph, int box, const QColor& color) {
    QIcon out;
    const qreal dpr = qApp->devicePixelRatio() > 0 ? qApp->devicePixelRatio() : 1.0;
    const QIcon src = PCManFM::ExplorerIcons::icon(name);
    QPixmap pm(QSize(int(std::ceil(box * dpr)), int(std::ceil(box * dpr))));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    const QPixmap g = src.pixmap(QSize(glyph, glyph), dpr);
    QPixmap tint(g.size());
    tint.setDevicePixelRatio(g.devicePixelRatio());
    tint.fill(Qt::transparent);
    { QPainter t(&tint); t.drawPixmap(0, 0, g); t.setCompositionMode(QPainter::CompositionMode_SourceIn); t.fillRect(tint.rect(), color); }
    { QPainter p(&pm); p.drawPixmap(QPointF((box - tint.deviceIndependentSize().width()) / 2, (box - tint.deviceIndependentSize().height()) / 2), tint); }
    out.addPixmap(pm);
    return out;
}
// The view-mode glyph of the command bar (MEASURED: thin lines for Details; the app's "view" art is a list with bullets): drawn here, 16 px.
QIcon viewGlyph(bool dark, int mode) {
    const qreal dpr = qApp->devicePixelRatio() > 0 ? qApp->devicePixelRatio() : 1.0;
    QPixmap pm(QSize(int(std::ceil(16 * dpr)), int(std::ceil(16 * dpr))));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setPen(QPen(dark ? QColor(0xE6, 0xE6, 0xE6) : QColor(0x1A, 0x1A, 0x1A), 1));
    p.setRenderHint(QPainter::Antialiasing, false);
    if(mode == 2) { for(int r = 0; r < 2; ++r) for(int c = 0; c < 2; ++c) p.drawRect(QRect(2 + c * 7, 2 + r * 7, 5, 5)); }   // Icons: 2 x 2 tiles
    else for(int y : {3, 6, 9, 12}) p.drawLine(2, y, 13, y);   // Details / List: four thin lines
    p.end();
    return QIcon(pm);
}

QToolButton* flatButton(QWidget* parent, const char* name) {
    auto* b = new QToolButton(parent);
    b->setObjectName(QString::fromLatin1(name));
    b->setAutoRaise(false);
    b->setFocusPolicy(Qt::TabFocus);
    return b;
}

}  // namespace

void ExplorerFdParts::Private::buildAddressRow() {
    row = new QWidget(q);
    row->setObjectName(QStringLiteral("explorerFdAddressRow"));
    row->setAttribute(Qt::WA_StyledBackground, true);
    auto* tips = new PlainTips(row);
    const auto nav = [&](QToolButton*& b, const QString& icon, const QString& accessible) {
        b = flatButton(row, "explorerFdNav");
        b->setIconSize(QSize(16, 16));
        b->setIcon(PCManFM::ExplorerIcons::icon(icon));
        b->setAccessibleName(accessible);
        b->installEventFilter(tips);
    };
    nav(back, QStringLiteral("back"), QCoreApplication::translate("ExplorerFileDialog", "Voltar"));
    nav(forward, QStringLiteral("forward"), QCoreApplication::translate("ExplorerFileDialog", "Avançar"));
    nav(recent, QStringLiteral("chevron-down"), QCoreApplication::translate("ExplorerFileDialog", "Locais recentes"));
    nav(up, QStringLiteral("up"), QCoreApplication::translate("ExplorerFileDialog", "Subir"));
    for(QToolButton* b : {back, forward, recent}) b->setFocusPolicy(Qt::NoFocus);   // MEASURED (round2/F): Tab goes Up -> address -> search -> commands -> pane -> list; Alt+Left/Right and the menu reach these
    recent->setToolTip(QCoreApplication::translate("ExplorerFileDialog", "Locais recentes"));
    forward->setToolTip(QCoreApplication::translate("ExplorerFileDialog", "Avançar (Alt + Seta para a Direita)"));
    recentMenu = new QMenu(recent);
    PCManFM::ExplorerAnimation::styleMenu(recentMenu);
    recent->setMenu(recentMenu);
    recent->setPopupMode(QToolButton::InstantPopup);
    QObject::connect(recentMenu, &QMenu::aboutToShow, q, [this] {
        recentMenu->clear();
        for(const QString& path : recentAll()) {
            QAction* a = recentMenu->addAction(noMnemonic(safe(path)));
            QObject::connect(a, &QAction::triggered, q, [this, path] { navigate(path, true); });
        }
        if(recentMenu->isEmpty()) recentMenu->addAction(QCoreApplication::translate("ExplorerFileDialog", "(nenhum)"))->setEnabled(false);
    });
    QObject::connect(back, &QToolButton::clicked, q, [this] { q->goBack(); });
    QObject::connect(forward, &QToolButton::clicked, q, [this] { q->goForward(); });
    QObject::connect(up, &QToolButton::clicked, q, [this] { q->goUp(); });

    bar = new Fm::PathBar(row);
    bar->setObjectName(QStringLiteral("explorerAddress"));
    bar->setAttribute(Qt::WA_StyledBackground, true);
    bar->setAccessibleName(QCoreApplication::translate("ExplorerFileDialog", "Barra de endereços"));
    PCManFM::explorerPolishAddress(bar);
    if(auto* area = bar->findChild<QScrollArea*>()) area->setFocusPolicy(Qt::NoFocus);   // the crumbs are the tab stops, not their scroll area
    // inside the box (MEASURED): the folder icon before the crumbs; after them the history chevron and Refresh. The crumbs / the typing editor keep the room between.
    barIcon = new QLabel(bar);
    barIcon->setObjectName(QStringLiteral("explorerFdBarIcon"));
    barIcon->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    barIcon->setAttribute(Qt::WA_TranslucentBackground, true);
    barIcon->setFixedSize(16, 16);
    barHistory = flatButton(bar, "explorerFdBarBtn");
    barHistory->setIconSize(QSize(16, 16));
    barHistory->setAccessibleName(QCoreApplication::translate("ExplorerFileDialog", "Locais recentes"));
    barHistory->setToolTip(QCoreApplication::translate("ExplorerFileDialog", "Locais recentes"));
    barHistory->setFocusPolicy(Qt::TabFocus);   // MEASURED (behaviors): Up -> crumbs -> the address chevron -> search
    barHistory->installEventFilter(tips);
    barHistory->setMenu(recentMenu);
    barHistory->setPopupMode(QToolButton::InstantPopup);
    barRefresh = flatButton(bar, "explorerFdBarBtn");
    barRefresh->setIconSize(QSize(16, 16));
    barRefresh->setAccessibleName(QCoreApplication::translate("ExplorerFileDialog", "Atualizar"));
    barRefresh->setToolTip(QCoreApplication::translate("ExplorerFileDialog", "Atualizar (F5)"));
    barRefresh->setFocusPolicy(Qt::NoFocus);
    barRefresh->installEventFilter(tips);
    filterCrumb = new QLabel(bar);
    filterCrumb->setObjectName(QStringLiteral("explorerFdFilterCrumb"));
    filterCrumb->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    filterCrumb->setAttribute(Qt::WA_TranslucentBackground, true);
    filterCrumb->setTextFormat(Qt::PlainText);
    filterCrumb->hide();
    QObject::connect(proxy, &PCManFM::ExplorerFolderProxy::columnFilterChanged, q, [this] { syncFilterCrumb(); });
    // the crumbs hide while a path is typed in the box, and so does this piece of it
    if(auto* area = bar->findChild<QScrollArea*>()) area->installEventFilter(new VisibilityHook(area, [this] { QTimer::singleShot(0, q, [this] { layoutAddressBox(); }); }));
    QObject::connect(barRefresh, &QToolButton::clicked, q, [this] { if(folder) folder->reload(); });
    QObject::connect(bar, &Fm::PathBar::chdir, q, [this](const Fm::FilePath& p) {
        // PathBar::onReturnPressed -> setPath -> chdir: while its editor exists (closeEditor hides it explicitly, then deletes it) the path came from the
        // hand of the user. (A just-created editor is not yet shown: only an EXPLICIT hide counts as closed.)
        if(auto* edit = bar->findChild<Fm::PathEdit*>())
            if(!(edit->testAttribute(Qt::WA_WState_ExplicitShowHide) && edit->isHidden())) Q_EMIT q->currentPathEdited(edit->text());
        const auto local = p.isNative() ? p.localPath() : Fm::CStrPtr();
        if(!local) return;   // phase 1: local folders only (no sftp / smb / computer:///)
        navigate(QString::fromLocal8Bit(local.get()), true);
    });

    search = new QLineEdit(row);
    search->setObjectName(QStringLiteral("explorerFdSearch"));
    search->setClearButtonEnabled(true);
    searchAction = search->addAction(QIcon(), QLineEdit::TrailingPosition);   // the lupa: small and grey like the Windows one (themed in applyTheme)
    search->setAccessibleName(QCoreApplication::translate("ExplorerFileDialog", "Pesquisar"));
    searchTimer.setSingleShot(true);
    searchTimer.setInterval(150);   // debounce: the filter is one O(n) pass, not one per key
    QObject::connect(search, &QLineEdit::textChanged, q, [this] { searchTimer.start(); });
    QObject::connect(&searchTimer, &QTimer::timeout, q, [this] {
        if(filter.search == search->text()) return;
        filter.search = search->text();
        applyFilter();
    });

    new ResizeHook(row, [this] {
        const int w = row->width();
        back->setGeometry(mirrored(row, 4, 32), 11, 32, 32);
        forward->setGeometry(mirrored(row, 36, 32), 11, 32, 32);
        recent->setGeometry(mirrored(row, 68, 32), 11, 32, 32);
        up->setGeometry(mirrored(row, 100, 36), 11, 36, 36);
        const int barW = qMax(100, w - 4 - 96 - 36 - 1 - 11 - kSearchWidth - 11);
        bar->setGeometry(mirrored(row, 137, barW), 10, barW, kAddressBarHeight);
        // the box's contents: icon 9 px from the edge, crumbs from x = 28 up to 68 px before the other edge (history chevron centred 51 px, Refresh 17 px from it)
        layoutAddressBox();
        barIcon->move(mirrored(bar, 9, 16), 9);
        barHistory->setGeometry(mirrored(bar, barW - 67, 32), 1, 32, 32);
        barRefresh->setGeometry(mirrored(bar, barW - 33, 32), 1, 32, 32);
        barIcon->raise(); barHistory->raise(); barRefresh->raise();
        // MEASURED: the control is 204x36 (UIA) but the box it draws is 202x34, 1 px inside it (border x 491..692, y 41..74 of the frame)
        search->setGeometry(mirrored(row, w - 11 - kSearchWidth + 1, kSearchWidth - 2), 9 + 1, kSearchWidth - 2, kSearchHeight - 2);
    });
}

// p21 (measured): filtering a column of Open / Save adds one more piece to the address, the name of the group.
void ExplorerFdParts::Private::syncFilterCrumb() {
    QStringList names;
    const QHash<int, QSet<QString>> filters = proxy->columnFilters();
    QList<int> columns = filters.keys();
    std::sort(columns.begin(), columns.end());
    for(const int column : std::as_const(columns))
        for(const PCManFM::ExplorerFilterGroup& group : proxy->columnFilterGroups(column))
            if(filters.value(column).contains(group.key)) names << group.label;   // several at once: NOT measured, listed
    filterText = names.join(QStringLiteral(", "));
    layoutAddressBox();
    if(!filterText.isEmpty()) QTimer::singleShot(0, q, [this] { layoutAddressBox(); });   // the crumbs may not be laid out yet
}

void ExplorerFdParts::Private::layoutAddressBox() {
    QLayout* inner = bar->layout();
    if(!inner) return;
    const bool rtl = row->isRightToLeft();
    auto* area = bar->findChild<QScrollArea*>();
    const bool shown = !filterText.isEmpty() && area && !area->isHidden();
    int room = 0;
    if(shown) {
        const QString text = (rtl ? QStringLiteral("\u2039  ") : QStringLiteral("\u203a  ")) + filterText;
        room = qBound(0, filterCrumb->fontMetrics().horizontalAdvance(text) + 8, qMax(0, bar->width() / 2 - 68));
        filterCrumb->setText(filterCrumb->fontMetrics().elidedText(text, Qt::ElideRight, qMax(0, room - 8)));
    }
    inner->setContentsMargins(rtl ? 68 + room : 28, 0, rtl ? 28 : 68 + room, 0);
    filterCrumb->setVisible(shown);
    if(!shown) return;
    inner->activate();
    // right after the last crumb
    int x = rtl ? 68 : bar->width() - 68 - room;
    if(QWidget* content = area->widget())
        if(QLayout* crumbs = content->layout())
            for(int i = crumbs->count() - 1; i >= 0; --i)
                if(QWidget* w = crumbs->itemAt(i)->widget(); w && !w->isHidden() && w->objectName() != QLatin1String("explorerPathEnd")) {
                    const int edge = w->mapTo(bar, QPoint(rtl ? 0 : w->width(), 0)).x();
                    x = rtl ? qMax(68, edge - room) : qMin(x, edge + 4);
                    break;
                }
    filterCrumb->setGeometry(x, 1, room, kAddressBarHeight - 2);
    filterCrumb->setAlignment(Qt::AlignVCenter | (rtl ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignAbsolute);
    filterCrumb->raise();
}

void ExplorerFdParts::Private::buildCommandBar() {
    command = new QWidget(q);
    command->setObjectName(QStringLiteral("explorerFdCommandBar"));
    command->setAttribute(Qt::WA_StyledBackground, true);
    const auto cmd = [&](const QString& text) {
        QToolButton* b = flatButton(command, "explorerFdCmd");
        b->setText(text);
        b->setToolButtonStyle(Qt::ToolButtonTextOnly);
        return b;
    };
    organize = cmd(QCoreApplication::translate("ExplorerFileDialog", "Organizar"));
    newFolder = cmd(QCoreApplication::translate("ExplorerFileDialog", "Nova pasta"));
    viewButton = cmd(QString());
    viewButton->setToolButtonStyle(Qt::ToolButtonIconOnly);
    viewButton->setIconSize(QSize(16, 16));
    viewButton->setIcon(viewGlyph(paletteDark(), 0));
    viewButton->setAccessibleName(QCoreApplication::translate("ExplorerFileDialog", "Modo de exibição"));
    viewButton->setToolTip(QCoreApplication::translate("ExplorerFileDialog", "Modo de exibição"));
    viewButton->installEventFilter(new PlainTips(viewButton));

    // ---- Organizar: the 13 items in the MEASURED order (round2/A); the states follow the selection (see refreshOrganize) ----
    organizeMenu = new QMenu(organize);
    PCManFM::ExplorerAnimation::styleMenu(organizeMenu);
    const auto item = [&](const QString& text, const char* icon) {
        QAction* a = organizeMenu->addAction(text);
        if(icon) a->setIcon(PCManFM::ExplorerIcons::icon(QString::fromLatin1(icon)));
        return a;
    };
    actCut = item(QCoreApplication::translate("ExplorerFileDialog", "Recortar"), "cut");
    actCopy = item(QCoreApplication::translate("ExplorerFileDialog", "Copiar"), "copy");
    actPaste = item(QCoreApplication::translate("ExplorerFileDialog", "Colar"), "paste");
    actUndo = item(QCoreApplication::translate("ExplorerFileDialog", "Desfazer"), nullptr);
    actRedo = item(QCoreApplication::translate("ExplorerFileDialog", "Refazer"), nullptr);
    organizeMenu->addSeparator();
    actSelectAll = item(QCoreApplication::translate("ExplorerFileDialog", "Selecionar tudo"), nullptr);
    organizeMenu->addSeparator();
    layoutMenu = new QMenu(organizeMenu);
    PCManFM::ExplorerAnimation::styleMenu(layoutMenu);
    actNavPane = layoutMenu->addAction(QCoreApplication::translate("ExplorerFileDialog", "Painel de navegação"));
    actNavPane->setCheckable(true);
    actNavPane->setChecked(true);
    actLayout = organizeMenu->addMenu(layoutMenu);
    actLayout->setText(QCoreApplication::translate("ExplorerFileDialog", "Layout"));
    actOptions = item(QCoreApplication::translate("ExplorerFileDialog", "Opções"), nullptr);
    organizeMenu->addSeparator();
    actDelete = item(QCoreApplication::translate("ExplorerFileDialog", "Excluir"), "delete");
    actRename = item(QCoreApplication::translate("ExplorerFileDialog", "Renomear"), "rename");
    actRemoveProps = item(QCoreApplication::translate("ExplorerFileDialog", "Remover propriedades"), nullptr);
    actProps = item(QCoreApplication::translate("ExplorerFileDialog", "Propriedades"), "properties");
    organizeMenu->addSeparator();
    actClose = item(QCoreApplication::translate("ExplorerFileDialog", "Fechar"), nullptr);
    organize->setMenu(organizeMenu);
    organize->setPopupMode(QToolButton::InstantPopup);
    QObject::connect(organizeMenu, &QMenu::aboutToShow, q, [this] { refreshOrganize(); });

    QObject::connect(actCut, &QAction::triggered, q, [this] { if(!readOnly) Fm::cutFilesToClipboard(view->selectedFilePaths()); });
    QObject::connect(actCopy, &QAction::triggered, q, [this] { Fm::copyFilesToClipboard(view->selectedFilePaths()); });
    QObject::connect(actPaste, &QAction::triggered, q, [this] {
        if(!readOnly && folder && !isRemote(current)) Fm::pasteFilesFromClipboard(folder->path(), q->window());
    });
    QObject::connect(actSelectAll, &QAction::triggered, q, [this] { if(multi) view->selectAll(); });
    QObject::connect(actNavPane, &QAction::toggled, q, [this](bool on) { q->setNavigationPaneVisible(on); });
    QObject::connect(actDelete, &QAction::triggered, q, [this] { if(!readOnly) q->view()->keyCommand(ExplorerFdView::Key::Delete); });
    QObject::connect(actRename, &QAction::triggered, q, [this] { if(!readOnly) q->view()->keyCommand(ExplorerFdView::Key::Rename); });
    QObject::connect(actProps, &QAction::triggered, q, [this] {
        const auto files = view->selectedFiles();
        if(!files.empty()) PCManFM::showExplorerProperties(files, q->window());
        else if(auto info = view->folderInfo()) PCManFM::showExplorerProperties(info, q->window());
    });

    QObject::connect(newFolder, &QToolButton::clicked, q, [this] { q->createNewFolder(); });

    // ---- view mode (MEASURED: menu with extra large, large, medium, small, List, Details (+ Tiles, Content: libfm has no layout)) ----
    viewMenu = new QMenu(viewButton);
    PCManFM::ExplorerAnimation::styleMenu(viewMenu);
    auto* group = new QActionGroup(viewMenu);
    for(const Mode& m : modes) {
        QAction* a = viewMenu->addAction(QCoreApplication::translate("ExplorerFileDialog", m.text));
        a->setCheckable(true);
        a->setActionGroup(group);
        a->setChecked(m.mode == ViewMode::Details);
        QObject::connect(a, &QAction::triggered, q, [this, m] {
            chosen = {m.id, m.icon};
            if(ownView(current)) keepView(current, chosen);   // the wheel was used here before: the menu goes over it
            show(chosen, false);
        });
    }
    // p20: Ctrl + wheel (docs/fidelity/ctrl-wheel-zoom.md), one turn of the event loop later: a step into or out of Details deletes the list under the wheel
    QObject::connect(view, &ExplorerFdView::zoomWheel, q, [this](int steps) {
        const bool queued = zoomSteps != 0;
        zoomSteps += steps;
        if(queued) return;
        QTimer::singleShot(0, q, [this] {
            const int turn = std::exchange(zoomSteps, 0);
            if(!proxy || proxy->rowCount() == 0) return;   // (Windows: nothing in an empty folder)
            const auto to = PCManFM::ExplorerZoom::walk(shown, turn, [](const QByteArray& id) { return id == "list" || id == "details"; });
            if(!to) return;
            const int px = to->px > 0 ? to->px : modeRow(to->mode).icon;
            keepView(current, {to->mode, px});
            show({to->mode, px}, true);
        });
    });
    viewButton->setMenu(viewMenu);
    viewButton->setPopupMode(QToolButton::InstantPopup);

    new ResizeHook(command, [this] {
        // measured widths are the minimum; a caption that needs more (bigger font, a longer translation) widens its button and pushes the next one
        const int organizeW = qMax(95, organize->sizeHint().width()), newFolderW = qMax(89, newFolder->sizeHint().width());
        organize->setGeometry(mirrored(command, 3, organizeW), 2, organizeW, 26);
        newFolder->setGeometry(mirrored(command, 3 + organizeW, newFolderW), 2, newFolderW, 26);
        viewButton->setGeometry(mirrored(command, command->width() - 55 - 8, 55), 2, 55, 26);   // 8 px from the right edge: Windows keeps the preview-pane and help buttons to its right (not built here, so the gap they left, 73 px, was dropped at the user's request)
    });
    refreshOrganize();
}

void ExplorerFdParts::Private::refreshOrganize() {
    const bool any = view && view->hasSelection();
    const bool clipFiles = QApplication::clipboard() && QApplication::clipboard()->mimeData() && QApplication::clipboard()->mimeData()->hasUrls();
    actCut->setEnabled(any && !readOnly);
    actCopy->setEnabled(any);
    actPaste->setEnabled(!readOnly && clipFiles && folder);
    actUndo->setEnabled(false);          // MEASURED: always disabled (nothing to undo in a dialog)
    actRedo->setEnabled(false);
    actSelectAll->setEnabled(multi && itemCountNow() > 0);   // MEASURED: disabled; enabled here only where it selects (ExistingFiles): divergence, see the doc
    actLayout->setEnabled(true);
    actOptions->setEnabled(false);       // MEASURED: disabled
    actDelete->setEnabled(any && !readOnly);
    actRename->setEnabled(any && !readOnly);
    actRemoveProps->setEnabled(false);   // MEASURED: enabled for a file; not built (no property writer): disabled, documented divergence
    actProps->setEnabled(true);
    actClose->setEnabled(false);         // MEASURED: disabled in every state
}

void ExplorerFdParts::Private::buildNavPane() {
    nav = new QWidget(q);
    nav->setObjectName(QStringLiteral("explorerFdNavPane"));
    nav->setFixedWidth(kNavPaneWidth);   // navWidthNow() widens it when the rows need more
    auto* lay = new QVBoxLayout(nav);
    lay->setContentsMargins(0, 0, 0, 0);
    side = new Fm::SidePane(nav);
    lay->addWidget(side);
    if(auto* combo = side->findChild<QComboBox*>()) combo->hide();
    if(side->layout()) side->layout()->setContentsMargins(0, 0, 0, 0);
    side->setIconSize(QSize(16, 16));
    side->setMode(Fm::SidePane::ModePlaces);
    PCManFM::setupExplorerNav(side, nullptr);
    PCManFM::applyExplorerNavStyle(side, nullptr, paletteDark());
    // the pane navigates and can be changed (its menu pins and unpins, for the app too); nothing else: no drag out, no drop in
    if(QTreeView* tree = PCManFM::explorerNavTree(side)) {
        tree->setAcceptDrops(false);
        tree->viewport()->setAcceptDrops(false);
        tree->setDragEnabled(false);
        tree->setDragDropMode(QAbstractItemView::NoDragDrop);
        PCManFM::explorerNavSetChooser(tree);
    }
    QObject::connect(side, &Fm::SidePane::chdirRequested, q, [this](int type, const Fm::FilePath& p) {
        if(type != 0) return;                      // no new tab / window in a dialog
        if(p.hasUriScheme("home")) {   // "Início": the Windows start page has no equivalent here; the home folder is the nearest place
            const QString home = ExplorerFd::environment().homeDir.isEmpty() ? QDir::homePath() : ExplorerFd::environment().homeDir;
            navigate(home, true);
            return;
        }
        if(p.hasUriScheme("computer")) { navigate(QStringLiteral("/"), true); return; }   // "Este Computador" = the root of the file system (no drives page)
        const auto local = p.isNative() ? p.localPath() : Fm::CStrPtr();
        if(local) navigate(QString::fromLocal8Bit(local.get()), true);   // trash:/// network:/// and other places: phase 1 has no remote / virtual folders
    });
}

// The pane is 154 px at the measured size; a row whose text needs more (bigger font, a longer language: "Área de Trabalho" pinned, "Este Computador")
// widens it. The room a row needs is counted by the nav delegate itself (PCManFM::explorerNavRowWidth: label left, indent, right pad and the pin of a
// pinned row), plus the frame and the scroll bar of the tree. Never narrower than the measured width.
int ExplorerFdParts::Private::navWidthNow() const {
    QTreeView* tree = side ? PCManFM::explorerNavTree(side) : nullptr;
    if(userNav > 0) return qBound(kNavMinWidth, userNav, navMaxNow());   // what the user dragged to wins over what the rows need (their labels are cut, as in Windows)
    if(!tree || !tree->model()) return kNavPaneWidth;
    return qMax(kNavPaneWidth, PCManFM::explorerNavWidthFor(tree));
}
int ExplorerFdParts::Private::navMaxNow() const {
    return qMax(int(kNavMinWidth), qMin(q->width() / 2, q->width() - 6 - 240));
}
void ExplorerFdParts::Private::setUserNav(int width) {
    userNav = qBound(int(kNavMinWidth), width, navMaxNow());
    if(relayout) relayout();
}
void ExplorerFdParts::Private::hookNavModel() {
    QTreeView* tree = side ? PCManFM::explorerNavTree(side) : nullptr;
    QAbstractItemModel* m = tree ? tree->model() : nullptr;
    if(!m || m == navModelHooked) return;
    navModelHooked = m;
    const auto again = [this] {
        if(relayoutQueued) return;
        relayoutQueued = true;
        QTimer::singleShot(0, q, [this] { relayoutQueued = false; if(relayout) relayout(); });
    };
    QObject::connect(m, &QAbstractItemModel::rowsInserted, q, again);
    QObject::connect(m, &QAbstractItemModel::rowsRemoved, q, again);
    QObject::connect(m, &QAbstractItemModel::modelReset, q, again);
    QObject::connect(m, &QAbstractItemModel::dataChanged, q, again);
    QObject::connect(m, &QAbstractItemModel::layoutChanged, q, again);
    QObject::connect(tree, &QTreeView::expanded, q, again);       // an expanded row shows its children: they may need more room
    QObject::connect(tree, &QTreeView::collapsed, q, again);
    if(tree->verticalScrollBar()) QObject::connect(tree->verticalScrollBar(), &QAbstractSlider::rangeChanged, q, again);   // a scroll bar takes 16 px of the pane
    again();
}
int ExplorerFdParts::navExtraWidth() const {
    if(!d->navVisible || d->browserHidden) return 0;
    if(d->userNav > 0) return 0;   // a width the user chose: the window is not widened behind their back
    return qMax(0, d->navWidthNow() - kNavPaneWidth);
}
int ExplorerFdParts::chosenNavWidth() const { return d->userNav; }
void ExplorerFdParts::setNavWidth(int width) {
    d->userNav = width > 0 ? qBound(int(kNavMinWidth), width, 10000) : 0;   // the upper limit is applied against the width the parts have at each layout
    if(d->relayout) d->relayout();
}
QWidget* ExplorerFdParts::navGrip() const { return d->grip; }
// What the parts need to show everything without overlap: the address row (buttons + a 100 px crumb box + the search box), and the pane + 240 px of list.
QSize ExplorerFdParts::minimumSizeHint() const {
    const int row = 4 + 96 + 36 + 1 + 100 + 11 + kSearchWidth + 11;
    const int navAndList = (d->navVisible ? (d->userNav > 0 ? int(kNavMinWidth) : d->navWidthNow()) + 6 : 2) + 240;   // a pane the user sized may shrink down to the minimum
    if(d->browserHidden) return QSize(row, kAddressRowHeight);
    return QSize(qMax(row, navAndList), kAddressRowHeight + kCommandBarHeight + 25);   // 25 px of list: the measured Save minimum (299 = 31 + 111 + 156 + 1)
}

// ---- ExplorerFdParts ------------------------------------------------------------------------------------------------------------------------

ExplorerFdParts::ExplorerFdParts(QWidget* parent): QWidget(parent), d(new Private) {
    d->q = this;
    setObjectName(QStringLiteral("explorerFdParts"));
    d->darkNow = paletteDark();
    auto* fdProxy = new FdProxy(this);
    d->proxy = fdProxy;
    d->proxy->setShowHidden(false);
    d->proxy->setShowThumbnails(false);   // libfm's own loader stays OFF (it asks for every painted row and never withdraws): the dialog's loader is ExplorerFdThumbs
    d->proxy->setFolderFirst(true);
    d->proxy->addFilter(&d->filter);
    d->view = new ExplorerFdView(this);
    fdProxy->isCut = [this](const QModelIndex& idx, const QString& text) {   // is this cell's text wider than its column (details view)?
        auto* tree = qobject_cast<QTreeView*>(d->view->childView());
        if(!tree) return false;
        const int room = tree->columnWidth(idx.column()) - 2 * 8 - (idx.column() == 0 ? 24 : 0);
        return QFontMetrics(tree->font()).horizontalAdvance(text) > room;
    };
    d->view->useModel(d->proxy);
    d->proxy->sort(Fm::FolderModel::ColumnFileName, Qt::AscendingOrder);
    d->buildAddressRow();
    d->buildCommandBar();
    d->buildNavPane();
    connect(PCManFM::ExplorerLibraries::instance(), &PCManFM::ExplorerLibraries::changed, this, [this] { d->syncNames(); });
    d->grip = new NavGrip(this, [this] { return d->nav->width(); }, [this](int w) { d->setUserNav(w); }, [this](int w) { Q_EMIT navWidthDragged(w); });

    d->relayout = [this] {
        d->hookNavModel();
        const int w = width(), h = height();
        d->row->setGeometry(0, 0, w, kAddressRowHeight);
        d->command->setGeometry(0, kAddressRowHeight, w, kCommandBarHeight);
        d->command->setVisible(!d->browserHidden);
        d->view->setVisible(!d->browserHidden);
        const int top = kAddressRowHeight + kCommandBarHeight;
        d->nav->setVisible(d->navVisible && !d->browserHidden);
        const int navW = d->navWidthNow();
        if(d->navVisible) { d->nav->setFixedWidth(navW); d->nav->setGeometry(mirrored(this, 2, navW), top, navW, qMax(0, h - top)); }
        d->grip->setVisible(d->navVisible && !d->browserHidden);
        d->grip->setGeometry(mirrored(this, 2 + navW, kNavGripWidth), top, kNavGripWidth, qMax(0, h - top));   // the gap (4 px) + the first px of the list
        d->grip->raise();
        const int left = d->navVisible ? navW + 6 : 2;   // 160 at the measured 154 px pane
        d->view->setGeometry(mirrored(this, left, qMax(0, w - left)), top, qMax(0, w - left), qMax(0, h - top));
        if(const int extra = navExtraWidth(); extra != d->lastNavExtra) { d->lastNavExtra = extra; Q_EMIT navExtraWidthChanged(extra); }   // the owner widens the window by it
    };
    new ResizeHook(this, [this] { d->relayout(); });

    connect(d->view, &ExplorerFdView::itemActivated, this, [this](const QString& path, bool isDir) {
        Q_EMIT activated(path, isDir);
        if(isDir) QTimer::singleShot(0, this, [this, path] { d->navigate(path, true); });   // a folder is entered; the owner may also act on `activated`
    });
    connect(d->view, &Fm::FolderView::selChanged, this, [this] { d->refreshOrganize(); Q_EMIT selectionChanged(); });
    connect(d->view, &ExplorerFdView::keyCommand, this, [this](ExplorerFdView::Key key) {
        switch(key) {
        case ExplorerFdView::Key::Back: goBack(); break;
        case ExplorerFdView::Key::Forward: goForward(); break;
        case ExplorerFdView::Key::Up: goUp(); break;
        case ExplorerFdView::Key::Refresh: if(d->folder) d->folder->reload(); break;
        case ExplorerFdView::Key::Rename:
            if(!d->readOnly && d->view->childView()->currentIndex().isValid() && d->view->hasSelection()) d->view->childView()->edit(d->view->childView()->currentIndex());
            break;
        case ExplorerFdView::Key::Delete:
            if(!d->readOnly && d->view->hasSelection() && d->folder && !isRemote(d->current)) PCManFM::ExplorerFilePrompts::trashFiles(d->view->selectedFilePaths(), true, window());
            break;
        }
    });
    const auto kick = [this] { d->updateEmpty(); d->tryPendingEdit(); d->hookNavModel(); };
    connect(d->proxy, &QAbstractItemModel::rowsInserted, this, kick);
    connect(d->proxy, &QAbstractItemModel::rowsRemoved, this, kick);
    connect(d->proxy, &QAbstractItemModel::modelReset, this, kick);
    connect(d->proxy, &QAbstractItemModel::layoutChanged, this, kick);
    d->pendingTimer.setSingleShot(true);
    d->pendingTimer.setInterval(50);
    connect(&d->pendingTimer, &QTimer::timeout, this, [this] { d->tryPendingEdit(); });

    // keyboard: Alt+Left / Right / Up anywhere in the parts, F4 edits the address, Ctrl+E reaches the search box (Windows; Ctrl+L and Alt+D do nothing there)
    const auto key = [this](const QKeySequence& seq, std::function<void()> fn) {
        auto* sc = new QShortcut(seq, this);
        sc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(sc, &QShortcut::activated, this, std::move(fn));
    };
    key(QKeySequence(Qt::ALT | Qt::Key_Left), [this] { goBack(); });
    key(QKeySequence(Qt::ALT | Qt::Key_Right), [this] { goForward(); });
    key(QKeySequence(Qt::ALT | Qt::Key_Up), [this] { goUp(); });
    key(QKeySequence(Qt::Key_F4), [this] { d->bar->openEditor(); });
    key(QKeySequence(Qt::CTRL | Qt::Key_E), [this] { d->search->setFocus(); d->search->selectAll(); });

    d->applyTabOrder();
    d->applyTheme();
    connect(PCManFM::ExplorerIconTheme::instance(), &PCManFM::ExplorerIconTheme::changed, this, [this] { d->applyTheme(); });   // the pictures made above belong to one icon theme
    resize(704, 400);
}

ExplorerFdParts::~ExplorerFdParts() {
    d->pendingTimer.stop();
    d->searchTimer.stop();
    d->leaveFolder();
    d->proxy->removeFilter(&d->filter);
}

void ExplorerFdParts::Private::applyTheme() {
    darkNow = paletteDark();
    row->setStyleSheet(rowSheet(darkNow));
    command->setStyleSheet(commandSheet(darkNow));
    back->setIcon(PCManFM::ExplorerIcons::icon(QStringLiteral("back")));
    forward->setIcon(PCManFM::ExplorerIcons::icon(QStringLiteral("forward")));
    recent->setIcon(PCManFM::ExplorerIcons::icon(QStringLiteral("chevron-down")));
    up->setIcon(PCManFM::ExplorerIcons::icon(QStringLiteral("up")));
    viewButton->setIcon(viewGlyph(darkNow, mode == ViewMode::Icons ? 2 : 0));
    const QColor grey = darkNow ? QColor(0xC8, 0xC8, 0xC8) : QColor(0x6D, 0x6D, 0x6D);   // MEASURED: the Windows lupa / chevron / refresh ink is a mid grey
    searchAction->setIcon(tinted(QStringLiteral("search"), 12, 16, grey));
    barHistory->setIcon(tinted(QStringLiteral("chevron-down"), 14, 16, grey));
    barRefresh->setIcon(tinted(QStringLiteral("refresh"), 14, 16, grey));
    barIcon->setPixmap(PCManFM::ExplorerIcons::icon(QStringLiteral("folder")).pixmap(QSize(16, 16), qApp->devicePixelRatio()));
    PCManFM::applyExplorerNavStyle(side, nullptr, darkNow);
    if(emptyLabel) {
        QPalette p = emptyLabel->palette();
        p.setColor(QPalette::WindowText, PCManFM::explorerContentTokens(darkNow).secondaryText);
        emptyLabel->setPalette(p);
    }
}

void ExplorerFdParts::changeEvent(QEvent* e) {
    QWidget::changeEvent(e);
    if(e->type() == QEvent::PaletteChange || e->type() == QEvent::StyleChange) {
        if(!d->themeQueued) {
            d->themeQueued = true;   // QApplication::setPalette re-resolves palettes after this event: sheets first, one turn later
            QTimer::singleShot(0, this, [this] { d->themeQueued = false; if(paletteDark() != d->darkNow) d->applyTheme(); });
        }
    }
}

// ---- navigation ----------------------------------------------------------------------------------------------------------------------------

void ExplorerFdParts::Private::leaveFolder() {
    ++generation;
    if(folder) QObject::disconnect(folder.get(), nullptr, q, nullptr);
    if(model) {
        proxy->setSourceModel(nullptr);
        model->unref();
        model = nullptr;
    }
    folder.reset();
}

// `step`: a turn of the wheel, which leaves the selection, the focus and (with the layout) the place in the list
void ExplorerFdParts::Private::show(const PCManFM::ExplorerZoom::Stop& to, bool step) {
    const Mode& row = modeRow(to.mode);
    const auto before = std::exchange(shown, to);
    const bool icons = PCManFM::ExplorerZoom::layoutOf(shown) == "icons";   // ("Small icons" too, from 33 px on)
    mode = icons ? ViewMode::Icons : row.mode;
    viewButton->setIcon(viewGlyph(darkNow, mode == ViewMode::Icons ? 2 : 0));
    viewMenu->actions().at(int(&row - std::begin(modes)))->setChecked(true);
    const auto libfm = icons ? Fm::FolderView::IconMode : row.libfm;
    const QWidget* list = view->childView();
    if(step) view->zoomTo(libfm, shown.px, PCManFM::ExplorerZoom::layoutOf(before) == PCManFM::ExplorerZoom::layoutOf(shown));
    else {
        view->setIconSize(libfm, QSize(shown.px, shown.px));
        view->setMode(libfm);
    }
    if(!step || view->childView() != list) {
        updateEmpty();
        applyTabOrder();   // the new child view is a new widget at the end of the chain
    }
}

std::optional<PCManFM::ExplorerZoom::Stop> ExplorerFdParts::Private::ownView(const QString& folder) {
    if(const auto it = sizes.constFind(folder); it != sizes.constEnd()) return *it;
    if(!views) return std::nullopt;
    const auto own = views->lookup(folder);
    if(!own || own->mode.isEmpty()) return std::nullopt;
    const Mode& row = modeRow(own->mode);
    return PCManFM::ExplorerZoom::Stop{row.id, own->iconPx > 0 ? own->iconPx : row.icon};
}

void ExplorerFdParts::Private::keepView(const QString& folder, const PCManFM::ExplorerZoom::Stop& stop) {
    sizes.insert(folder, stop);
    if(views) views->rememberZoom(folder, stop.mode, stop.px == modeRow(stop.mode).icon ? 0 : stop.px);
}

// The size the wheel left in this folder; the others show what the menu chose last
void ExplorerFdParts::Private::showViewOfFolder() {
    const auto to = ownView(current).value_or(chosen);
    if(to == shown) return;
    const bool focused = view->childView() && view->childView()->hasFocus();
    show(to, false);
    if(focused) view->childView()->setFocus();
}

void ExplorerFdParts::setViewMemory(const QString& file) {
    if(d->views && d->views->file() == file) return;
    d->views = file.isEmpty() ? nullptr : std::make_unique<PCManFM::ExplorerFolderViews>(file);
    if(!d->current.isEmpty()) d->showViewOfFolder();
}
void ExplorerFdParts::flushViewMemory() { if(d->views) d->views->flush(); }

bool ExplorerFdParts::Private::navigate(const QString& raw, bool record) {
    const QString path = QDir::cleanPath(raw);
    if(path.isEmpty() || !QDir::isAbsolutePath(path)) return false;
    if(path == current && folder) return true;
    if(isRemote(path)) return false;   // phase 1: no remote places, and never a stat / open on a mount that may not answer
    errored = false; errorCode = 0;
    leaveFolder();
    view->pauseThumbnails();   // W70: nothing is asked for while the listing arrives, and the pictures of the old folder go
    const quint64 gen = generation;
    const QByteArray local = path.toLocal8Bit();
    folder = Fm::Folder::fromPath(Fm::FilePath::fromLocalPath(local.constData()));
    const QPointer<ExplorerFdParts> self(q);
    QObject::connect(folder.get(), &Fm::Folder::finishLoading, q, [this, gen] { if(gen == generation) { updateEmpty(); tryPendingEdit(); view->resumeThumbnails(); } });
    QObject::connect(folder.get(), &Fm::Folder::error, q, [self, this, gen](const Fm::GErrorPtr& err, Fm::Job::ErrorSeverity, Fm::Job::ErrorAction&) {
        const int code = err.domain() == G_IO_ERROR ? err.code() : -1;   // the default answer of the job stays: no box of libfm opens from here
        QMetaObject::invokeMethod(self.data(), [self, this, gen, code] { if(self && gen == generation) { errored = true; errorCode = code; updateEmpty(); } }, Qt::QueuedConnection);
    });
    model = Fm::CachedFolderModel::modelFromFolder(folder);
    model->setShowFullName(true);
    proxy->setSourceModel(model);
    if(folder->isLoaded()) view->resumeThumbnails();   // a folder libfm already had: no finishLoading will come
    if(record && !current.isEmpty() && current != path) {
        backList << current;
        while(backList.size() > 200) backList.removeFirst();
        forwardList.clear();
    }
    current = path;
    showViewOfFolder();
    if(!filter.search.isEmpty() || !search->text().isEmpty()) {   // a search belongs to the folder it was typed in
        searchTimer.stop();
        search->blockSignals(true); search->clear(); search->blockSignals(false);
        filter.search.clear();
        proxy->updateFilters();
    }
    syncChrome();
    updateEmpty();
    Q_EMIT q->directoryChanged(path);
    return true;
}

// MEASURED (round2/F, Tab from the footer): Up -> the address bar (its crumbs) -> search -> the command bar -> the navigation pane -> the list (last).
QList<QWidget*> ExplorerFdParts::Private::tabChain() const {
    QList<QWidget*> order;
    order << up;
    if(auto* more = bar->findChild<QToolButton*>(QStringLiteral("explorerPathMore"))) order << more;   // the overflow "..." comes first (it hides the first crumbs)
    if(auto* area = bar->findChild<QScrollArea*>())
        if(QWidget* content = area->widget())
            if(QLayout* lay = content->layout())
                for(int i = 0; i < lay->count(); ++i)
                    if(QWidget* w = lay->itemAt(i)->widget()) order << w;
    if(auto* end = bar->findChild<QToolButton*>(QStringLiteral("explorerPathEnd"))) order << end;
    order << barHistory << search << organize << newFolder << viewButton;
    if(QTreeView* tree = PCManFM::explorerNavTree(side)) order << tree;
    if(view->childView()) order << view->childView();
    return order;
}

void ExplorerFdParts::Private::applyTabOrder() {
    const QList<QWidget*> order = tabChain();
    for(int i = 0; i + 1 < order.size(); ++i) QWidget::setTabOrder(order.at(i), order.at(i + 1));
}

void ExplorerFdParts::Private::syncChrome() {
    const QByteArray local = current.toLocal8Bit();
    const Fm::FilePath fp = Fm::FilePath::fromLocalPath(local.constData());
    bar->setPath(fp);
    syncFilterCrumb();   // another folder has no filter
    applyTabOrder();   // the crumbs were just rebuilt: they are new widgets at the end of the focus chain
    side->setCurrentPath(fp);
    back->setEnabled(!backList.isEmpty());
    forward->setEnabled(!forwardList.isEmpty());
    up->setEnabled(q->canGoUp());
    syncNames();
}

// The texts that call a folder by its name (a library can be renamed while the dialog is open).
void ExplorerFdParts::Private::syncNames() {
    search->setPlaceholderText(QCoreApplication::translate("ExplorerFileDialog", "Pesquisar em %1").arg(safe(folderLabel(current))));
    back->setToolTip(backList.isEmpty() ? QCoreApplication::translate("ExplorerFileDialog", "Voltar (Alt + Seta para a Esquerda)")
                                        : QCoreApplication::translate("ExplorerFileDialog", "Voltar para %1 (Alt + Seta para a Esquerda)").arg(safe(folderLabel(backList.last()))));
    const int slash = current.lastIndexOf(QLatin1Char('/'));
    const QString parent = slash <= 0 ? QStringLiteral("/") : current.left(slash);
    up->setToolTip(q->canGoUp() ? QCoreApplication::translate("ExplorerFileDialog", "Até \"%1\" (Alt + Seta para Cima)").arg(safe(folderLabel(parent))) : QCoreApplication::translate("ExplorerFileDialog", "Subir (Alt + Seta para Cima)"));
}

void ExplorerFdParts::setDirectory(const QString& path) { d->navigate(path, true); }
QString ExplorerFdParts::directory() const { return d->current; }
bool ExplorerFdParts::canGoBack() const { return !d->backList.isEmpty(); }
bool ExplorerFdParts::canGoForward() const { return !d->forwardList.isEmpty(); }
bool ExplorerFdParts::canGoUp() const { return !d->current.isEmpty() && d->current != QLatin1String("/"); }
QStringList ExplorerFdParts::backHistory() const { QStringList l; for(int i = d->backList.size() - 1; i >= 0; --i) l << d->backList.at(i); return l; }

void ExplorerFdParts::goBack() {
    if(d->backList.isEmpty()) return;
    const QString target = d->backList.takeLast();
    const QString from = d->current;
    if(d->navigate(target, false)) d->forwardList.prepend(from);
    else d->backList << target;
    d->syncChrome();
}
void ExplorerFdParts::goForward() {
    if(d->forwardList.isEmpty()) return;
    const QString target = d->forwardList.takeFirst();
    const QString from = d->current;
    if(d->navigate(target, false)) d->backList << from;
    else d->forwardList.prepend(target);
    d->syncChrome();
}
void ExplorerFdParts::goUp() {
    if(!canGoUp()) return;
    const int slash = d->current.lastIndexOf(QLatin1Char('/'));
    d->navigate(slash <= 0 ? QStringLiteral("/") : d->current.left(slash), true);
}

// ---- selection / filters ------------------------------------------------------------------------------------------------------------------

QStringList ExplorerFdParts::selection() const {
    QStringList out;
    for(const Fm::FilePath& p : d->view->selectedFilePaths()) {
        const auto local = p.isNative() ? p.localPath() : Fm::CStrPtr();
        if(local) out << QString::fromLocal8Bit(local.get());
    }
    return out;
}

QStringList ExplorerFdParts::selectionInListOrder() const {
    QStringList sel = selection();
    if(sel.size() < 2) return sel;
    const QStringList names = visibleNames();   // the view's order (the sort the user sees)
    const QString dir = d->current.endsWith(QLatin1Char('/')) ? d->current : d->current + QLatin1Char('/');
    std::stable_sort(sel.begin(), sel.end(), [&](const QString& a, const QString& b) {
        const qsizetype ia = names.indexOf(a.startsWith(dir) ? a.mid(dir.size()) : a), ib = names.indexOf(b.startsWith(dir) ? b.mid(dir.size()) : b);
        return (ia < 0 ? names.size() : ia) < (ib < 0 ? names.size() : ib);
    });
    return sel;
}

QString ExplorerFdParts::currentPath() const {
    QAbstractItemView* c = d->view->childView();
    if(!c || !c->currentIndex().isValid() || !c->selectionModel() || !c->selectionModel()->isSelected(c->currentIndex())) return QString();
    const QStringList names = visibleNames();
    const int row = c->currentIndex().row();
    if(row < 0 || row >= names.size()) return QString();
    const QString dir = d->current.endsWith(QLatin1Char('/')) ? d->current : d->current + QLatin1Char('/');
    return dir + names.at(row);
}

void ExplorerFdParts::Private::applyFilter() {
    proxy->updateFilters();
    updateEmpty();
}

void ExplorerFdParts::setNameFilter(const ExplorerFd::NameFilter& filter) { d->filter.filter = filter; d->applyFilter(); }
void ExplorerFdParts::setShowOnlyDirs(bool on) { d->filter.onlyDirs = on; d->applyFilter(); }
bool ExplorerFdParts::showOnlyDirs() const { return d->filter.onlyDirs; }
void ExplorerFdParts::setMultiSelection(bool on) { d->multi = on; d->view->setMultiSelection(on); d->refreshOrganize(); }
void ExplorerFdParts::setReadOnly(bool on) { d->readOnly = on; d->newFolder->setEnabled(!on); d->refreshOrganize(); }
void ExplorerFdParts::setSearchText(const QString& text) {
    d->searchTimer.stop();
    d->search->setText(text);   // (starts the debounce, stopped right below: this call applies at once)
    d->searchTimer.stop();
    if(d->filter.search != text) { d->filter.search = text; d->applyFilter(); }
}
QString ExplorerFdParts::searchText() const { return d->search->text(); }

void ExplorerFdParts::setViewMode(ViewMode mode) {
    const int index = mode == ViewMode::Details ? 5 : (mode == ViewMode::List ? 4 : 2);   // Details / List / Medium icons
    if(QAction* a = d->viewMenu->actions().value(index)) a->trigger();
}
ExplorerFdParts::ViewMode ExplorerFdParts::viewMode() const { return d->mode; }
ExplorerFdView* ExplorerFdParts::view() const { return d->view; }
#ifdef EXPLORER_TEST_HOOKS
ExplorerFdParts::ThumbnailStats ExplorerFdParts::thumbnailStatsForTests() const {
    ThumbnailStats out;
    if(const ExplorerFdThumbs* t = d->view->thumbnails()) {
        const auto s = t->stats();
        out.active = true; out.edge = t->edge();
        out.started = s.started; out.cancelled = s.cancelled; out.loaded = s.loaded;
        out.pending = s.pending; out.inflight = s.inflight; out.abandoned = s.abandoned; out.cacheEntries = s.cacheEntries; out.cacheBytes = s.cacheBytes;
    }
    return out;
}
void ExplorerFdParts::setThumbnailDelayForTests(int ms) { ExplorerFdThumbs::setDelayForTests(ms); }
void ExplorerFdParts::setThumbnailStuckMsForTests(int ms) { ExplorerFdThumbs::setStuckMsForTests(ms); }
#endif

// ---- command bar ----------------------------------------------------------------------------------------------------------------------------

QString ExplorerFdParts::createNewFolder() { return d->makeNewFolder(); }

QString ExplorerFdParts::Private::makeNewFolder() {
    if(readOnly || current.isEmpty() || !folder || isRemote(current)) return QString();
    const QString base = QCoreApplication::translate("ExplorerFileDialog", "Nova pasta");
    for(int n = 1; n < 1000; ++n) {
        const QString name = n == 1 ? base : QStringLiteral("%1 (%2)").arg(base).arg(n);   // MEASURED: "Nova pasta"; the numbered form is Windows'
        // a local folder that has just answered the listing: mkdir(2) (Fm::Folder::makeDirectory is an unimplemented stub); EEXIST = take the next number
        const QString candidate = (current == QLatin1String("/") ? QString() : current) + QLatin1Char('/') + name;
        if(::mkdir(candidate.toLocal8Bit().constData(), 0777) == 0) {
            const QString path = (current == QLatin1String("/") ? QString() : current) + QLatin1Char('/') + name;
            pendingEdit = path;
            pendingTries = 0;
            tryPendingEdit();
            return path;
        }
        if(errno != EEXIST) return QString();
    }
    return QString();
}

// The new folder reaches the list through the file monitor: wait for its row, then select it and open the editor with the whole name selected.
void ExplorerFdParts::Private::tryPendingEdit() {
    if(pendingEdit.isEmpty()) return;
    const QByteArray local = pendingEdit.toLocal8Bit();
    const QModelIndex idx = proxy->indexFromPath(Fm::FilePath::fromLocalPath(local.constData()));
    if(!idx.isValid()) {
        if(++pendingTries > 80) pendingEdit.clear();   // filtered out or lost: give up silently after ~4 s
        else pendingTimer.start();
        return;
    }
    pendingEdit.clear();
    QAbstractItemView* c = view->childView();
    c->setFocus(Qt::OtherFocusReason);
    // whole rows only in Details: the other views show column 0, and Fm::FolderView::selectedFiles() returns a file once per selected column there
    c->selectionModel()->setCurrentIndex(idx, QItemSelectionModel::ClearAndSelect | (view->viewMode() == Fm::FolderView::DetailedListMode ? QItemSelectionModel::Rows : QItemSelectionModel::NoUpdate));
    c->scrollTo(idx);
    c->edit(idx);
}

void ExplorerFdParts::setBrowserHidden(bool hidden) {
    if(d->browserHidden == hidden) return;
    d->browserHidden = hidden;
    QResizeEvent ev(size(), size());
    QCoreApplication::sendEvent(this, &ev);
    updateGeometry();
}
bool ExplorerFdParts::browserHidden() const { return d->browserHidden; }

void ExplorerFdParts::setNavigationPaneVisible(bool on) {
    d->navVisible = on;
    if(d->actNavPane->isChecked() != on) { QSignalBlocker b(d->actNavPane); d->actNavPane->setChecked(on); }
    d->nav->setVisible(on);
    d->grip->setVisible(on && !d->browserHidden);
    QResizeEvent ev(size(), size());
    QCoreApplication::sendEvent(this, &ev);
}

// ---- what the user sees ----------------------------------------------------------------------------------------------------------------------

int ExplorerFdParts::Private::itemCountNow() const { return proxy ? proxy->rowCount() : 0; }

QString ExplorerFdParts::Private::emptyMessage() const {
    if(!folder) return QString();
    if(errored) {
        switch(errorCode) {
        case G_IO_ERROR_PERMISSION_DENIED: return QCoreApplication::translate("ExplorerFileDialog", "Você não tem permissão para acessar esta pasta.");   // INFERRED
        case G_IO_ERROR_NOT_FOUND: return QCoreApplication::translate("ExplorerFileDialog", "O caminho não existe.");                                       // MEASURED (round2/C, the same sentence)
        case G_IO_ERROR_NOT_DIRECTORY: return QCoreApplication::translate("ExplorerFileDialog", "O caminho não é uma pasta.");                              // INFERRED
        default: return QCoreApplication::translate("ExplorerFileDialog", "Não foi possível abrir esta pasta.");                                           // INFERRED
        }
    }
    if(!folder->isLoaded() || proxy->rowCount() > 0) return QString();
    const bool filtered = !filter.search.isEmpty() || !filter.filter.patterns.isEmpty() || filter.onlyDirs;
    if(filtered && model && model->rowCount() > 0) return QCoreApplication::translate("ExplorerFileDialog", "Nenhum item corresponde à pesquisa.");   // MEASURED (behaviors 5, round2/E)
    return QCoreApplication::translate("ExplorerFileDialog", "Esta pasta está vazia.");                                                                    // INFERRED (the VM text was lost, round2/E)
}

QLabel* ExplorerFdParts::Private::ensureEmptyLabel() {
    QWidget* viewport = view->childView() ? view->childView()->viewport() : nullptr;
    if(!viewport) return nullptr;
    if(!emptyLabel || emptyLabel->parentWidget() != viewport) {
        if(emptyLabel) delete emptyLabel;
        emptyLabel = new QLabel(viewport);
        emptyLabel->setObjectName(QStringLiteral("explorerFdEmptyLabel"));
        emptyLabel->setTextFormat(Qt::PlainText);   // the message can carry a folder name one day: never markup
        emptyLabel->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
        QPalette p = emptyLabel->palette();
        p.setColor(QPalette::WindowText, PCManFM::explorerContentTokens(paletteDark()).secondaryText);
        emptyLabel->setPalette(p);
        emptyLabel->hide();
    }
    return emptyLabel;
}

void ExplorerFdParts::Private::updateEmpty() {
    const QString text = emptyMessage();
    QLabel* label = text.isEmpty() ? emptyLabel.data() : ensureEmptyLabel();
    if(!label) return;
    if(text.isEmpty()) { label->hide(); return; }
    label->setText(text);
    label->adjustSize();
    label->move((view->childView()->viewport()->width() - label->width()) / 2, 10);
    label->show();
    label->raise();
}

QString ExplorerFdParts::emptyText() const { return d->emptyMessage(); }
int ExplorerFdParts::itemCount() const { return d->itemCountNow(); }
bool ExplorerFdParts::isLoading() const { return d->folder && !d->errored && !d->folder->isLoaded(); }

QList<QWidget*> ExplorerFdParts::tabChain() const { return d->tabChain(); }

QStringList ExplorerFdParts::visibleNames() const {
    QStringList out;
    for(int r = 0; r < d->proxy->rowCount(); ++r) out << d->proxy->index(r, 0).data(Qt::DisplayRole).toString();
    return out;
}

QWidget* ExplorerFdParts::addressRow() const { return d->row; }
QWidget* ExplorerFdParts::commandBar() const { return d->command; }
QWidget* ExplorerFdParts::navPane() const { return d->nav; }
QTreeView* ExplorerFdParts::navTree() const { return PCManFM::explorerNavTree(d->side); }
Fm::PathBar* ExplorerFdParts::pathBar() const { return d->bar; }
QToolButton* ExplorerFdParts::backButton() const { return d->back; }
QToolButton* ExplorerFdParts::forwardButton() const { return d->forward; }
QToolButton* ExplorerFdParts::recentButton() const { return d->recent; }
QToolButton* ExplorerFdParts::upButton() const { return d->up; }
QLineEdit* ExplorerFdParts::searchBox() const { return d->search; }
QToolButton* ExplorerFdParts::organizeButton() const { return d->organize; }
QToolButton* ExplorerFdParts::newFolderButton() const { return d->newFolder; }
QToolButton* ExplorerFdParts::viewModeButton() const { return d->viewButton; }
QMenu* ExplorerFdParts::organizeMenu() const { return d->organizeMenu; }
QMenu* ExplorerFdParts::viewMenu() const { return d->viewMenu; }
