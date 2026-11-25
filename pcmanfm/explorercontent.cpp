// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 / content front. Measurements: .state/fidelity/reference/phase5/light-20261114T193431Z
//  - rows are 28 px; the selection "pill" is 24 px tall (2 px inset), spans all columns, 1 px short of
//    the last divider on the right (A03/A07: x 175..772, y 279..302 on a 277..305 row)
//  - header: 25 px tall dividers #e5e5e5, text #6d6d6d, hover fill #d9ebf9, sort chevron 8x5 at the top edge
//  - type/date/size text #6d6d6d when unselected, black when selected; names black
#include "explorercontent.h"
#include "application.h"
#include "exploreranimation.h"
#include "explorericons.h"
#include "tabpage.h"
#include "mainwindow.h"
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/fileinfo.h>
#include <QAbstractItemView>
#include <QCoreApplication>
#include <QDateTime>
#include <QFileInfo>
#include <QHash>
#include <QHeaderView>
#include <QIcon>
#include <QIconEngine>
#include <QLayout>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScrollBar>
#include <QStyleOption>
#include <QTreeView>
#include <cmath>

namespace PCManFM {
namespace {
QString ctr(const char* source) { return QCoreApplication::translate("ExplorerContent", source); }

constexpr int kRowHeight = 28;      // measured
constexpr int kPillInsetY = 2;      // measured (24 px pill in a 28 px row)
constexpr int kPillShortRight = 4;  // measured: pill ends 4 px before the last column edge
constexpr qreal kPillRadius = 1.0;  // R2: A03/A05/A07 corner = ONE blended pixel (radius ~1); the previous 4 px was a guess
constexpr int kListIndent = 15;     // A03: list area starts at x=160, header/rows at x=175
constexpr int kIconBoxLeft = 4;     // B00: row starts 343, folder ink 347 (16 px box at +4), file ink 349 (12 px glyph in the box)
constexpr int kTextOriginLeft = 24; // B00: text ink starts at +25 (368-343); glyph bearing 1 px
constexpr int kTextPad = 8;         // measured: 14/11/2026 starts 8 px after the divider
constexpr int kHeaderHeight = 29;   // 25 px of header (136..160) + 4 px gap before the first row (165)
constexpr int kHeaderDrawHeight = 25;
constexpr int kHeaderLabelLift = 4;       // text rect shortened at the bottom: the centred label rises 2 px (bars-alignment.md)

// ---- clean set: header sort arrows ------------------------------------------------------------------------------------
// header-sort-asc (8x5 "^", stroke 0.71, butt) and header-sort-desc (7x4 "v", stroke 0.58, round) are two different drawings on one
// 16x16 canvas (Windows: the descending chevron is NOT the mirror image). True when the clean set is in effect and draws `name`.
bool cleanArt(const QString& name) {
    return ExplorerIcons::cleanSetActive() && ExplorerIcons::resourcePath(name, false).contains(QLatin1String("win11-clean"));
}
// Ink box of the art on its canvas in DEVICE pixels (alpha >= 48 of the icon rasterised at this DPR), cached per set and DPR: the arrow
// is placed by its ink, not by the canvas, so a redrawn SVG moves with it.
QRect inkBoxOnCanvas(const QString& name, const QIcon& icon, qreal dpr) {
    static QHash<QString, QRect> cache;
    const QString key = ExplorerIcons::iconSetName() + QLatin1Char('/') + name + QLatin1Char('@') + QString::number(dpr, 'f', 3);
    const auto hit = cache.constFind(key);
    if(hit != cache.cend()) return hit.value();
    const QImage img = icon.pixmap(QSize(16, 16), dpr, QIcon::Normal, QIcon::Off).toImage().convertToFormat(QImage::Format_ARGB32);
    int x0 = img.width(), x1 = -1, y0 = img.height(), y1 = -1;
    for(int y = 0; y < img.height(); ++y)
        for(int x = 0; x < img.width(); ++x)
            if(qAlpha(img.pixel(x, y)) >= 48) { x0 = qMin(x0, x); x1 = qMax(x1, x); y0 = qMin(y0, y); y1 = qMax(y1, y); }
    const QRect box = x1 < 0 ? QRect() : QRect(QPoint(x0, y0), QPoint(x1, y1));
    cache.insert(key, box);
    return box;
}
// Paints header-sort-asc/-desc around `slot` (the section's arrow rect: centred horizontally, touching its top edge like the Windows
// A08 chevron, apex y=136 / feet y=140). Both arrows share ONE canvas offset taken from the ascending ink box (ink top on the slot's
// top row, ink centred on the slot), so their relative placement is the artist's. The offset is a whole number of DEVICE pixels (a
// logical-pixel offset clipped the top row of the arrow at 2x). False when there is nothing to paint.
bool paintCleanSortArrow(QPainter* painter, const QRect& slot, bool ascending) {
    const QString name = ascending ? QStringLiteral("header-sort-asc") : QStringLiteral("header-sort-desc");
    const QString anchor = QStringLiteral("header-sort-asc");
    if(!cleanArt(name) || !cleanArt(anchor)) return false;
    const QIcon icon = ExplorerIcons::icon(name), anchorIcon = ExplorerIcons::icon(anchor);
    if(icon.isNull() || anchorIcon.isNull()) return false;
    const qreal dpr = painter->device()->devicePixelRatioF();
    const QRect ink = inkBoxOnCanvas(anchor, anchorIcon, dpr);
    if(ink.isEmpty()) return false;
    const int dx = int(std::floor(((slot.center().x() + 0.5) * dpr) - (ink.x() + ink.width() / 2.0) + 0.5));   // device px
    const int dy = int(std::lround(slot.top() * dpr)) - ink.y();
    const QPixmap pm = icon.pixmap(QSize(16, 16), dpr, QIcon::Normal, QIcon::Off);
    painter->save();
    painter->translate(QPointF(dx / dpr, dy / dpr));
    painter->drawPixmap(QPointF(0, 0), pm);
    painter->restore();
    return true;
}
}

QString explorerSizeText(quint64 bytes, const QLocale& locale) {
    // Explorer's Details column always counts KB (rounded up) with the thousands separator.
    // Observed: 2..90 KB. Rounding up / separator / "always KB" follow the contract (UNMEASURED > 90 KB).
    const quint64 kb = (bytes + 1023) / 1024;
    return QLocale(locale).toString(kb) + QStringLiteral(" KB");
}

QString explorerDateText(qint64 secs) {
    return QDateTime::fromSecsSinceEpoch(secs).toString(QStringLiteral("dd/MM/yyyy HH:mm"));
}

QString explorerTypeText(const QString& fileName, bool isDir) {
    // Own table. Labels copied from what was observed in the reference (pt-BR): folder, zip, txt and the
    // generic "Arquivo <EXT>" form (pptx, csv, jpg, mp3, xlsx, docx, py, mp4).
    if(isDir) return ctr("File folder");
    const QString ext = QFileInfo(fileName).suffix();
    if(ext.isEmpty()) return ctr("File");
    const QString lower = ext.toLower();
    if(lower == QLatin1String("zip")) return ctr("Compressed folder");
    if(lower == QLatin1String("txt")) return ctr("Text Document");
    return ctr("%1 File").arg(ext.toUpper());
}

ExplorerContentTokens explorerContentTokens(bool dark) {
    ExplorerContentTokens t;
    if(!dark) {
        t.background = QColor(0xff, 0xff, 0xff);
        t.text = QColor(0x00, 0x00, 0x00);
        t.secondaryText = QColor(0x6d, 0x6d, 0x6d);
        t.selectedActive = QColor(0xcc, 0xe8, 0xff);
        t.selectedHover = QColor(0xcc, 0xe8, 0xff);   // measured: hover+selected == selected
        t.selectedInactive = QColor(0xd9, 0xd9, 0xd9);
        t.hover = QColor(0xd9, 0xee, 0xff);
        t.focusRect = QColor(0x00, 0x00, 0x00);   // R2: A07 pixel read #000000 (was #1b1b1b)
        t.selectedBorder = QColor(0x00, 0x78, 0xd4);
        t.selectedBorderCurrent = QColor(0x00, 0x00, 0x00);
        t.selectedBorderInactive = QColor(0x94, 0x94, 0x94);
        t.editorBorder = QColor(0x00, 0x78, 0xd4);
        t.headerDivider = QColor(0xe5, 0xe5, 0xe5);
        t.headerHover = QColor(0xd9, 0xeb, 0xf9);
        t.headerArrow = QColor(0x7f, 0x7f, 0x7f);
        t.scrollTrack = QColor(0xf0, 0xf0, 0xf0);
        t.scrollThumb = QColor(0x85, 0x85, 0x85);
        t.scrollThumbHover = QColor(0x85, 0x85, 0x85);  // hover colour not measured
    }
    else {
        // 2026-11-18, vm-dark-{details,selected}.png: base, active selection, current border, header divider.
        // Ink, hover/inactive states, standalone keyboard focus and non-current selection borders are unmeasured.
        t.background = QColor(0x19, 0x19, 0x19);
        t.text = QColor(0xff, 0xff, 0xff);
        t.secondaryText = QColor(0xa0, 0xa0, 0xa0);
        t.selectedActive = QColor(0x50, 0x50, 0x50);
        t.selectedHover = t.selectedActive;  // same fill as selected; dark hover was not captured
        t.selectedInactive = QColor(0x3a, 0x3a, 0x3a);
        t.hover = QColor(0x2e, 0x3a, 0x48);
        t.focusRect = QColor(0xff, 0xff, 0xff);
        t.selectedBorder = QColor(0x4c, 0xc2, 0xff);
        t.selectedBorderCurrent = QColor(0xc3, 0xc3, 0xc3);
        t.selectedBorderInactive = QColor(0x70, 0x70, 0x70);
        t.editorBorder = QColor(0x4c, 0xc2, 0xff);
        t.headerDivider = QColor(0x63, 0x63, 0x63);
        t.headerHover = QColor(0x33, 0x3d, 0x4a);
        t.headerArrow = QColor(0xa0, 0xa0, 0xa0);
        t.scrollTrack = QColor(0x17, 0x17, 0x17); // measured in the overflowing nav pane; reused for content
        t.scrollThumb = QColor(0x9a, 0x9a, 0x9a);
        t.scrollThumbHover = QColor(0xb4, 0xb4, 0xb4);
    }
    return t;
}

void explorerApplyContentTheme(QAbstractItemView* view, bool dark) {
    if(!view) return;
    const ExplorerContentTokens t = explorerContentTokens(dark);
    QPalette p = view->palette();
    for(const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        p.setColor(group, QPalette::Base, t.background);
        p.setColor(group, QPalette::AlternateBase, t.background);
        p.setColor(group, QPalette::Text, t.text);
        p.setColor(group, QPalette::HighlightedText, t.text);
        p.setColor(group, QPalette::Highlight, group == QPalette::Active ? t.selectedActive : t.selectedInactive);
    }
    view->setPalette(p);
    // A03: 15 px indent left of the list (header + rows). QSS padding / contents margins are ignored by the item views, so the
    // owning FolderView layout carries the margin and paints the same white/dark base behind it.
    if(QWidget* owner = view->parentWidget()) {
        if(owner->layout()) owner->layout()->setContentsMargins(kListIndent, 0, 0, 0);
        QPalette op = owner->palette();
        op.setColor(QPalette::Window, t.background);
        owner->setPalette(op);
        owner->setAutoFillBackground(true);
    }
    view->setAlternatingRowColors(false);
    view->setProperty("explorerContent", true);
    explorerInstallScrollBarHover();
    view->setStyleSheet(explorerContentStyleSheet(dark));
}

// ---- model ------------------------------------------------------------------------------------------------

QVariant ExplorerFolderProxy::data(const QModelIndex& index, int role) const {
    const int col = index.column();
    if(index.isValid() && (role == Qt::DisplayRole || role == Qt::TextAlignmentRole)) {
        if(role == Qt::TextAlignmentRole) {
            if(col == Fm::FolderModel::ColumnFileSize) return int(Qt::AlignRight | Qt::AlignVCenter);
        }
        else if(col == Fm::FolderModel::ColumnFileType || col == Fm::FolderModel::ColumnFileSize
                || col == Fm::FolderModel::ColumnFileMTime) {
            if(auto info = fileInfoFromIndex(index)) {
                switch(col) {
                case Fm::FolderModel::ColumnFileType:
                    return explorerTypeText(QString::fromStdString(info->name()), info->isDir());
                case Fm::FolderModel::ColumnFileSize:
                    return info->isDir() ? QString() : explorerSizeText(info->size());
                default:
                    return explorerDateText(qint64(info->mtime()));
                }
            }
        }
    }
    return Fm::ProxyFolderModel::data(index, role);
}

QVariant ExplorerFolderProxy::headerData(int section, Qt::Orientation orientation, int role) const {
    if(orientation == Qt::Horizontal && role == Qt::DisplayRole) {
        switch(section) {
        case Fm::FolderModel::ColumnFileName: return ctr("Name");
        case Fm::FolderModel::ColumnFileMTime: return ctr("Date modified");
        case Fm::FolderModel::ColumnFileType: return ctr("Type");
        case Fm::FolderModel::ColumnFileSize: return ctr("Size");
        default: break;
        }
    }
    if(orientation == Qt::Horizontal && role == Qt::TextAlignmentRole) return int(Qt::AlignLeft | Qt::AlignVCenter);
    return Fm::ProxyFolderModel::headerData(section, orientation, role);
}

// ---- style ------------------------------------------------------------------------------------------------

ExplorerContentStyle::ExplorerContentStyle(const QString& baseStyleName) : QProxyStyle(baseStyleName) {}

namespace {
bool isOurView(const QWidget* w) { return qobject_cast<const QAbstractItemView*>(w) != nullptr; }

// first section that is actually visible (visual order)
int firstVisibleLogical(const QHeaderView* h) {
    for(int v = 0; v < h->count(); ++v) {
        const int l = h->logicalIndex(v);
        if(!h->isSectionHidden(l)) return l;
    }
    return 0;
}

// Wave 6, item 3. QCommonStyle paints the icon of a selected row with QIcon::Selected, which Qt "generates" by tinting the pixmap with the
// palette's highlight (a yellow folder came out olive/grey). Windows keeps the icon's own colours and only changes the background, so the
// item is painted with an icon whose Selected mode is the Normal pixmap (Disabled and Active are untouched).
class NoSelectionTintIconEngine final : public QIconEngine {
public:
    explicit NoSelectionTintIconEngine(const QIcon& inner) : inner_(inner) {}
    static QIcon::Mode plain(QIcon::Mode m) { return m == QIcon::Selected ? QIcon::Normal : m; }
    void paint(QPainter* p, const QRect& r, QIcon::Mode m, QIcon::State s) override { inner_.paint(p, r, Qt::AlignCenter, plain(m), s); }
    QPixmap pixmap(const QSize& size, QIcon::Mode m, QIcon::State s) override { return inner_.pixmap(size, plain(m), s); }
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode m, QIcon::State s, qreal scale) override {
        return inner_.pixmap(size, scale, plain(m), s);
    }
    QSize actualSize(const QSize& size, QIcon::Mode m, QIcon::State s) override { return inner_.actualSize(size, plain(m), s); }
    QIconEngine* clone() const override { return new NoSelectionTintIconEngine(inner_); }
private:
    QIcon inner_;
};

void paintRowPill(const QStyleOptionViewItem* vo, QPainter* painter, const QAbstractItemView* view) {
        const bool dark = ExplorerAnimation::darkMode();
    const ExplorerContentTokens t = explorerContentTokens(dark);
    QRect rect = vo->rect;
    bool sliceToCell = false;
    const auto* tree = qobject_cast<const QTreeView*>(view);
    if(tree) {
        // One pill spans the whole row, but EVERY cell paints its own slice of it (clipped to the cell rectangle).
        // QTreeView::drawRow skips the cells that lie outside the bounding rectangle of the dirty region, so a pill
        // painted by the first column alone vanished whenever only the columns to its right were repainted -- e.g.
        // by the rubber band moving over them (libfm draws the band after QTreeView::paintEvent, inside the dirty
        // region only): the row fill was cleared to the background and the band came out opaque over selected rows.
        // The slices do not overlap, so translucent fills are blended exactly once per pixel.
        const int first = firstVisibleLogical(tree->header());
        const int left = tree->header()->sectionViewportPosition(first);
        rect = QRect(left, vo->rect.top(), qMax(0, tree->header()->length() - kPillShortRight), vo->rect.height());
        sliceToCell = true;
    }
    else {
        rect = vo->rect;
    }
    const QRect pill = rect.adjusted(0, kPillInsetY, 0, -kPillInsetY);
    const bool selected = vo->state & QStyle::State_Selected;
    const int row = vo->index.row();
    const bool hover = tree ? view->property("explorerHoverRow").toInt() == row + 1  // 1-based, 0 = none
                            : bool(vo->state & QStyle::State_MouseOver);
    QColor fill, border;
    const bool active = vo->state & QStyle::State_Active;
    // "current" = the view's current ROW while the view has focus. State_HasFocus is only set on the cell of
    // currentIndex() (one column), so a click in Data/Tipo/Tamanho would otherwise lose the black border of column 0.
    const bool current = view->hasFocus() && view->currentIndex().isValid() && view->currentIndex().row() == row
                         && view->currentIndex().parent() == vo->index.parent();
    if(selected) {
        fill = active ? t.selectedActive : t.selectedInactive;
        border = !active ? t.selectedBorderInactive : (current ? t.selectedBorderCurrent : t.selectedBorder);
    }
    else if(hover) fill = t.hover;
    painter->save();
    if(sliceToCell) painter->setClipRect(vo->rect, Qt::IntersectClip);
    painter->setRenderHint(QPainter::Antialiasing, true);
    if(fill.isValid()) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(fill);
        painter->drawRoundedRect(QRectF(pill), kPillRadius, kPillRadius);
    }
    if(border.isValid()) {   // 1 px border drawn inside the 24 px pill
        painter->setPen(QPen(border, 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(QRectF(pill).adjusted(0.5, 0.5, -0.5, -0.5), kPillRadius, kPillRadius);
    }
    // keyboard focus on an UNSELECTED row: 1 px rectangle without fill (A07), only after keyboard navigation
    else if(current && view->property("explorerKeyboardFocus").toBool()) {
        painter->setPen(QPen(t.focusRect, 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawRoundedRect(QRectF(pill).adjusted(0.5, 0.5, -0.5, -0.5), kPillRadius, kPillRadius);
    }
    painter->restore();
}
}

int ExplorerContentStyle::styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                                    QStyleHintReturn* returnData) const {
    // This local proxy has an independent base style: it never reaches Application::ProxyStyle.
    if(hint == SH_ItemView_ActivateItemOnSingleClick) {
        if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) {
            return app->settings().singleClick();
        }
    }
    return QProxyStyle::styleHint(hint, option, widget, returnData);
}

void ExplorerContentStyle::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                                         const QWidget* widget) const {
    const auto* view = qobject_cast<const QAbstractItemView*>(widget);
    if(view && option && (element == PE_PanelItemViewItem || element == PE_PanelItemViewRow || element == PE_FrameFocusRect)) {
        if(element == PE_FrameFocusRect) return;   // drawn together with the pill below
        const bool isTree = qobject_cast<const QTreeView*>(widget) != nullptr;
        // QTreeView paints PE_PanelItemViewRow per cell (hover tint over neighbours) and then ...Item;
        // we swallow the row primitive and let the first column's item primitive paint the whole pill.
        if(element == PE_PanelItemViewRow) return;
        // Details: the pill is painted from CE_ItemViewItem (a QSS ::item rule of an ancestor would otherwise win).
        // Icon/compact/thumbnail: libfm's FolderItemDelegate never calls CE_ItemViewItem; it asks this primitive for the
        // selection/hover background of the LABEL rectangle only (the icon is not highlighted: libfm exposes no item rect).
        // Horizontal modes (compact/list: decoration Left/Right) reach here from QCommonStyle's CE_ItemViewItem, which our
        // drawControl already painted the pill for: only the vertical layouts (decoration Top/Bottom) paint it here.
        if(!isTree && element == PE_PanelItemViewItem)
            if(const auto* vo = qstyleoption_cast<const QStyleOptionViewItem*>(option))
                if((vo->decorationPosition == QStyleOptionViewItem::Top || vo->decorationPosition == QStyleOptionViewItem::Bottom)
                   && (vo->state & (State_Selected | State_MouseOver))) paintRowPill(vo, painter, view);
        return;
    }
    if(element == PE_IndicatorHeaderArrow && qobject_cast<const QHeaderView*>(widget)) {
        const auto* ho = qstyleoption_cast<const QStyleOptionHeader*>(option);
        if(!ho) return;
        // QStyleSheetStyle also paints the sort arrow itself (right-aligned in the section) through this primitive;
        // only the chevron requested from our own CE_HeaderSection (centred, Windows A08) is drawn.
        if(!drawingOwnHeaderArrow_) return;
        // Qt: SortDown == ascending order. Clean set: the redrawn art in its own ink (see paintCleanSortArrow); Fluent keeps the
        // painter below with the headerArrow token.
        if(paintCleanSortArrow(painter, option->rect, ho->sortIndicator == QStyleOptionHeader::SortDown)) return;
        const QColor c = explorerContentTokens(ExplorerAnimation::darkMode()).headerArrow;
        // 8 px wide, 5 px tall chevron touching the top edge (A08: apex y=136, feet y=140)
        const qreal cx = option->rect.center().x() + 0.5;
        const bool up = ho->sortIndicator == QStyleOptionHeader::SortDown;  // Qt: SortDown == ascending order
        QPainterPath path;
        if(up) { path.moveTo(cx - 4, 4.5); path.lineTo(cx, 0.5); path.lineTo(cx + 4, 4.5); }
        else   { path.moveTo(cx - 4, 0.5); path.lineTo(cx, 4.5); path.lineTo(cx + 4, 0.5); }
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(QPen(c, 1.0));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(path);
        painter->restore();
        return;
    }
    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

void ExplorerContentStyle::drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                                       const QWidget* widget) const {
    if(element == CE_RubberBand && option) {
        painter->save();
        // SourceOver inferred from held/released reference pixels: white
        // -> (170,204,238), black -> (0,34,68). Keep backing text/icons.
        painter->fillRect(option->rect, QColor(0, 102, 204, 85));
        painter->setPen(QColor(0, 120, 212));
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(option->rect.adjusted(0, 0, -1, -1));
        painter->restore();
        return;
    }
    const auto* header = qobject_cast<const QHeaderView*>(widget);
    if(header && option && (element == CE_Header || element == CE_HeaderSection || element == CE_HeaderLabel)) {
        const auto* ho = qstyleoption_cast<const QStyleOptionHeader*>(option);
        if(!ho) return;
        const ExplorerContentTokens t = explorerContentTokens(ExplorerAnimation::darkMode());
        if(element == CE_Header) {
            drawControl(CE_HeaderSection, option, painter, widget);
            drawControl(CE_HeaderLabel, option, painter, widget);
            return;
        }
        if(element == CE_HeaderSection) {
            QRect r = option->rect;
            r.setHeight(qMin(r.height(), kHeaderDrawHeight));
            painter->save();
            painter->fillRect(option->rect, t.background);
            if(option->state & (State_MouseOver | State_Sunken)) painter->fillRect(r, t.headerHover);
            painter->fillRect(QRect(r.right(), r.top(), 1, r.height()), t.headerDivider);
            painter->restore();
            if(ho->sortIndicator != QStyleOptionHeader::None) {
                QStyleOptionHeader arrow = *ho;
                arrow.rect = QRect(r.center().x() - 5, r.top(), 10, 6);
                drawingOwnHeaderArrow_ = true;
                drawPrimitive(PE_IndicatorHeaderArrow, &arrow, painter, widget);
                drawingOwnHeaderArrow_ = false;
            }
            return;
        }
        // label
        const bool first = ho->position == QStyleOptionHeader::Beginning || ho->position == QStyleOptionHeader::OnlyOneSection;
        QRect textRect = option->rect.adjusted(first ? kTextPad + 8 : kTextPad - 1, 0, -kTextPad, 0);
        textRect.setHeight(qMin(textRect.height(), kHeaderDrawHeight) - kHeaderLabelLift);   // lifts the label: VM ink centre 12.0 below the header top, was 14.0
        painter->save();
        painter->setPen(t.secondaryText);
        painter->setFont(ho->fontMetrics.height() > 0 ? painter->font() : painter->font());
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                          ho->fontMetrics.elidedText(ho->text, Qt::ElideRight, textRect.width()));
        painter->restore();
        return;
    }
    if(element == CE_ItemViewItem && option) {
        const auto* vo = qstyleoption_cast<const QStyleOptionViewItem*>(option);
        const auto* tree = qobject_cast<const QTreeView*>(widget);
        if(vo && isOurView(widget)) paintRowPill(vo, painter, static_cast<const QAbstractItemView*>(widget));
        // the background of a selected row is ours (paintRowPill); the icon keeps its colours (no Selected-mode tint)
        QStyleOptionViewItem plainIcon;
        if(vo && isOurView(widget) && (vo->state & State_Selected) && !vo->icon.isNull()) {
            plainIcon = *vo;
            plainIcon.icon = QIcon(new NoSelectionTintIconEngine(vo->icon));
            option = &plainIcon; vo = &plainIcon;
        }
        if(vo && tree && vo->index.column() != Fm::FolderModel::ColumnFileName) {
            QStyleOptionViewItem opt(*vo);
            const ExplorerContentTokens t = explorerContentTokens(ExplorerAnimation::darkMode());
            const QColor c = (vo->state & State_Selected) ? t.text : t.secondaryText;
            opt.palette.setColor(QPalette::Text, c);
            opt.palette.setColor(QPalette::HighlightedText, c);
            QProxyStyle::drawControl(element, &opt, painter, widget);
            return;
        }
        if(option == &plainIcon) {   // the local copy dies with this block
            QProxyStyle::drawControl(element, option, painter, widget);
            return;
        }
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}

int ExplorerContentStyle::pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const {
    if(isOurView(widget)) {
        // QCommonStyle's text margin is PM_FocusFrameHMargin+1: 8 px as measured (A03: icon/text 8 px in)
        if(metric == PM_FocusFrameHMargin) return 7;
    }
    return QProxyStyle::pixelMetric(metric, option, widget);
}

QRect ExplorerContentStyle::subElementRect(SubElement element, const QStyleOption* option, const QWidget* widget) const {
    QRect r = QProxyStyle::subElementRect(element, option, widget);
    const auto* tree = qobject_cast<const QTreeView*>(widget);
    const auto* vo = qstyleoption_cast<const QStyleOptionViewItem*>(option);
    if(tree && vo && vo->index.column() == Fm::FolderModel::ColumnFileName
       && (element == SE_ItemViewItemDecoration || element == SE_ItemViewItemText)) {
        const int left = vo->rect.left();
        if(element == SE_ItemViewItemDecoration) r.moveLeft(left + kIconBoxLeft);
        else {
            // text rect starts after the icon box (+4 +16) plus a 4 px gap; QCommonStyle draws text inset by PM_FocusFrameHMargin+1 (8)
            const int origin = left + kTextOriginLeft;
            r.setLeft(origin - (pixelMetric(PM_FocusFrameHMargin, option, widget) + 1));
        }
    }
    return r;
}

QSize ExplorerContentStyle::sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& size,
                                             const QWidget* widget) const {
    if(type == CT_ItemViewItem && isOurView(widget)) {
        QSize s = QProxyStyle::sizeFromContents(type, option, size, widget);
        s.setHeight(kRowHeight);
        return s;
    }
    if(type == CT_HeaderSection && qobject_cast<const QHeaderView*>(widget)) {
        QSize s = QProxyStyle::sizeFromContents(type, option, size, widget);
        s.setHeight(kHeaderHeight);
        return s;
    }
    return QProxyStyle::sizeFromContents(type, option, size, widget);
}

namespace {
class ScrollBarHoverFilter final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::Enter || event->type() == QEvent::Leave || event->type() == QEvent::Hide) {
            if(auto* sb = qobject_cast<QScrollBar*>(watched)) {
                const bool on = event->type() == QEvent::Enter;   // Leave and Hide (a bar hidden under the pointer gets no Leave) clear
                if(sb->property("explorerHover").toBool() != on) {
                    sb->setProperty("explorerHover", on);
                    sb->style()->unpolish(sb);   // QSS re-evaluates dynamic-property selectors on polish
                    sb->style()->polish(sb);
                    sb->update();
                }
            }
        }
        return false;
    }
};
}

void explorerInstallScrollBarHover() {
    static QPointer<ScrollBarHoverFilter> filter;
    if(!filter && qApp) {
        filter = new ScrollBarHoverFilter(qApp);
        qApp->installEventFilter(filter);
    }
}


// ---- A09 view modes ------------------------------------------------------------------------------
// Pitches: UIA distinct item origins of /tmp A09 fixture (xl 303x277, l 116x132, m 77x84, s 309x31, list 33 rows, details
// 28 rows, tiles 254x56, content 48 rows). Icon edges 256/96/48/16/16/16/48/32 are the Windows sizes of those modes.
// libfm-qt equivalents: thumbnail (any 64..256), icon (32..96), compact (16..48 flowing top-to-bottom), detailed.
// Tiles (icon + 2 text lines beside it) and Content (rows with a thumbnail and metadata) have no libfm-qt layout.
const QVector<ExplorerViewModeSpec>& explorerViewModeSpecs() {
    static const QVector<ExplorerViewModeSpec> specs = {
        {"xl", 256, QSize(303, 277), true, Fm::FolderView::ThumbnailMode, 256, "thumbnail mode at its 256 px size"},
        {"l", 96, QSize(116, 132), true, Fm::FolderView::ThumbnailMode, 96, "thumbnail mode at 96 px (our default)"},
        {"m", 48, QSize(77, 84), true, Fm::FolderView::IconMode, 48, "icon mode at 48 px"},
        {"s", 16, QSize(309, 31), true, Fm::FolderView::CompactMode, 16, "approximation: libfm compact flows top-to-bottom; Windows small icons flow left-to-right"},
        {"list", 16, QSize(0, 33), true, Fm::FolderView::CompactMode, 16, "compact mode (columns flowing top-to-bottom, like Windows List)"},
        {"details", 16, QSize(0, 28), true, Fm::FolderView::DetailedListMode, 16, "detailed list"},
        {"tiles", 48, QSize(254, 56), false, Fm::FolderView::IconMode, 48, "NOT AVAILABLE: libfm-qt has no icon-with-two-text-lines tile layout"},
        {"content", 32, QSize(0, 48), false, Fm::FolderView::DetailedListMode, 32, "NOT AVAILABLE: libfm-qt has no content rows (thumbnail + metadata lines)"},
    };
    return specs;
}

const ExplorerViewModeSpec* explorerViewModeSpec(const char* id) {
    for(const auto& s : explorerViewModeSpecs())
        if(qstrcmp(s.id, id) == 0) return &s;
    return nullptr;
}

bool explorerApplyViewMode(TabPage* page, const char* id) {
    if(!page || !page->setExplorerViewMode(id)) return false;
    // same tail as MainWindow::on_action*_triggered: details layout of the recreated tree, tab icon, checked menu action
    if(auto* mw = qobject_cast<MainWindow*>(page->window())) mw->viewModeChanged(page);
    return true;
}

void explorerApplyDetailsOrder(QTreeView* tree) {
    if(!tree) return;
    QHeaderView* h = tree->header();
    QList<int> want{Fm::FolderModel::ColumnFileName, Fm::FolderModel::ColumnFileMTime, Fm::FolderModel::ColumnFileType, Fm::FolderModel::ColumnFileSize};
    for(int l = 0; l < h->count(); ++l) if(!want.contains(l)) want << l;
    bool moved = false;
    for(int v = 0; v < want.size() && v < h->count(); ++v) {
        const int from = h->visualIndex(want.at(v));
        if(from >= 0 && from != v) { h->moveSection(from, v); moved = true; }
    }
    // libfm keeps the widths per VISUAL column: a layout that ran before the move put them on the wrong columns (a fresh tab, where the
    // folder's rows may arrive before and after the move). layoutColumns() is libfm's private slot; this is its own idempotent relayout.
    if(moved) QMetaObject::invokeMethod(tree, "layoutColumns", Qt::QueuedConnection);
}

void explorerKeepDetailsOrder(QTreeView* tree) {
    if(!tree || tree->property("explorerOrderKept").toBool()) return;
    tree->setProperty("explorerOrderKept", true);
    explorerApplyDetailsOrder(tree);
    // connected after the view's own slot (setModel() came first), so it runs after QHeaderView::reset() and before libfm's queued layout
    if(auto* model = tree->model())
        QObject::connect(model, &QAbstractItemModel::modelReset, tree, [tree] { explorerApplyDetailsOrder(tree); });
}

} // namespace PCManFM
