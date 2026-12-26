// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorercomputerpage.h"
#include "explorernavmenu.h"
#include "explorertypeahead.h"

#include "exploreranimation.h"
#include "explorercontextmenu.h"
#include "explorerchrome.h"
#include <libfm-qt6/utilities.h>
#include <QClipboard>
#include <QKeySequence>
#include <QMimeData>
#include "explorercolumnfilter.h"
#include <QCoreApplication>
#include "explorercontent.h"
#include "explorericons.h"
#include "explorerstyle_nav.h"
#include "explorertokens.h"

#include <libfm-qt6/core/filepath.h>

#include <QApplication>
#include <QContextMenuEvent>
#include <QCursor>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QIcon>
#include <QKeyEvent>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QStyleHints>
#include <QToolTip>
#include <QWheelEvent>
#include <QActionGroup>
#include "explorerdetailspane.h"
#include <algorithm>
#include <cmath>

namespace PCManFM {

using namespace ExplorerComputerMetrics;

namespace {
// Marquee auto-scroll (NOT measured): the margin and the tick of Qt's item views; the step grows with the distance into / past the edge.
constexpr int kBandScrollMargin = 16, kBandScrollMaxStep = 48, kBandScrollIntervalMs = 50;
constexpr int kFirstTitleInset = 24;          // measured: the arrow of the first title is centred on what follows its indent
constexpr int kColumnTitleHeight = 25;        // measured: the titles of the columns, y136..160 of the window
constexpr int kDetailsHeaderBottom = 6 + kColumnTitleHeight;   // the Details column header covers the top of the viewport
}

// ---------------------------------------------------------------------------------------------------------------------
// texts

QString ExplorerDriveEntry::typeText() const {
    switch(kind) {
    case Fixed: return QCoreApplication::translate("ExplorerComputer", "Disco Local");
    case Removable: return QCoreApplication::translate("ExplorerComputer", "Disco Removível");
    case Optical: return QCoreApplication::translate("ExplorerComputer", "Unidade de CD");
    case Network:
        return connected ? QCoreApplication::translate("ExplorerComputer", "Unidade de Rede")
                         : QCoreApplication::translate("ExplorerComputer", "Unidade de Rede Desconectada");
    }
    return QString();
}

QString explorerComputerSizeText(qint64 bytes) {
    // ONE formatter for the page and the details pane (they used to disagree on "1.000 bytes", "1 byte" and the KB -> MB limit)
    return ExplorerDetails::formatSize(bytes < 0 ? 0 : qulonglong(bytes), ExplorerDetails::paneLocale());
}

QString explorerComputerSpaceText(qint64 freeBytes, qint64 totalBytes) {
    if(totalBytes < 0 || freeBytes < 0) return QString();
    return QCoreApplication::translate("ExplorerComputer", "%1 livre(s) de %2").arg(explorerComputerSizeText(freeBytes), explorerComputerSizeText(totalBytes));
}

namespace {
using ExplorerTypeAhead::fold;   // shared with the file lists (explorertypeahead.h)
bool hasCapacity(const ExplorerDriveEntry& e) { return e.hasCapacity(); }
bool hasBar(const ExplorerDriveEntry& e) { return hasCapacity(e) && e.kind != ExplorerDriveEntry::Optical; }
}

bool ExplorerComputerPage::isComputerPath(const Fm::FilePath& path) {
    return path && path.hasUriScheme("computer") && !path.hasParent();
}

const char* ExplorerComputerPage::modeId(Mode mode) {
    switch(mode) {
    case Mode::ExtraLarge: return "xl";
    case Mode::Large: return "l";
    case Mode::Medium: return "m";
    case Mode::Small: return "s";
    case Mode::List: return "list";
    case Mode::Details: return "details";
    case Mode::Tiles: return "tiles";
    case Mode::Content: return "content";
    }
    return "tiles";
}

bool ExplorerComputerPage::modeFromId(const QByteArray& id, Mode* out) {
    static const Mode all[] = {Mode::ExtraLarge, Mode::Large, Mode::Medium, Mode::Small, Mode::List, Mode::Details, Mode::Tiles, Mode::Content};
    for(Mode m : all)
        if(id == modeId(m)) { if(out) *out = m; return true; }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------------
// tokens: measured on pc-page-{dark,light}-*.png (REPORT 4.2)

struct ExplorerComputerPage::Tokens {
    QColor bg, text, secondary, header, chevron, hover, selFill, selBorder, ring, headerHover;
    QColor otherSelFill, otherSelBorder;   // selected tiles that are not the current one (multi-selection)
    QColor barBorder{188, 188, 188}, barTrack{230, 230, 230}, barFill{0, 112, 203};
    QColor barCritical{218, 38, 38};   // UNMEASURED (>= 90 % used): the Windows red, not captured
    QColor divider, columnText;
    explicit Tokens(bool dark) {
        const ExplorerContentTokens c = explorerContentTokens(dark);
        divider = c.headerDivider;
        if(dark) {
            bg = QColor(25, 25, 25); text = QColor(255, 255, 255); secondary = QColor(222, 222, 222); header = QColor(255, 255, 255);
            chevron = QColor(161, 161, 161); hover = QColor(77, 77, 77); selFill = QColor(80, 80, 80); selBorder = QColor(195, 195, 195);
            ring = QColor(255, 255, 255); headerHover = QColor(77, 77, 77);
        } else {
            bg = QColor(255, 255, 255); text = QColor(0, 0, 0); secondary = QColor(109, 109, 109); header = QColor(30, 50, 135);
            chevron = QColor(138, 138, 138); hover = QColor(229, 243, 255); selFill = QColor(204, 232, 255); selBorder = QColor(0, 0, 0);
            ring = QColor(0, 0, 0); headerHover = QColor(229, 243, 255);
        }
        // measured in dark only (marquee / Ctrl / Shift frames); light keeps one look for every selected tile (NOT MEASURED)
        otherSelFill = dark ? QColor(98, 98, 98) : selFill;
        otherSelBorder = dark ? QColor(96, 205, 255) : selBorder;
        columnText = c.headerText;
    }
};

// ---------------------------------------------------------------------------------------------------------------------

ExplorerComputerPage::ExplorerComputerPage(ExplorerComputerSource* source, QWidget* parent) : QAbstractScrollArea(parent), source_(source) {
    setObjectName(QStringLiteral("explorerComputerPage"));
    setFrameShape(QFrame::NoFrame);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_Hover, true);
    viewport()->setAutoFillBackground(false);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    typeAheadTimer_.setSingleShot(true);
    typeAheadTimer_.setInterval(1000);
    connect(&typeAheadTimer_, &QTimer::timeout, this, [this] { typeAhead_.clear(); });
    connect(verticalScrollBar(), &QScrollBar::valueChanged, viewport(), qOverload<>(&QWidget::update));
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { placeRenameEditor(); });
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, [this] { placeRenameEditor(); });
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, viewport(), qOverload<>(&QWidget::update));
    connect(horizontalScrollBar(), &QScrollBar::valueChanged, this, &ExplorerComputerPage::followColumnUnderPointer);
    for(QScrollBar* bar : {verticalScrollBar(), horizontalScrollBar()})   // the band follows a scroll (wheel or auto-scroll) under a still pointer
        connect(bar, &QScrollBar::valueChanged, this, [this] { if(band_.active) updateBandSelection(); });
    bandScrollTimer_.setParent(this);   // a member: it leaves the child list before QObject would delete it
    bandScrollTimer_.setObjectName(QStringLiteral("explorerComputerBandTimer"));
    bandScrollTimer_.setInterval(kBandScrollIntervalMs);
    connect(&bandScrollTimer_, &QTimer::timeout, this, [this] {
        const QPoint step = bandScrollStep();
        if(!band_.active || step.isNull()) { bandScrollTimer_.stop(); return; }
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() + step.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() + step.y());
    });
    ExplorerScroll::Area::watch(this, {[this](Qt::Orientation o) { return scrollUnits(o); }});
    if(source_) {
        connect(source_, &ExplorerComputerSource::changed, this, &ExplorerComputerPage::reload);
        connect(source_, &ExplorerComputerSource::operationFailed, this, &ExplorerComputerPage::operationFailed);
    }
    reload();
}

ExplorerComputerPage::~ExplorerComputerPage() {
    if(editor_) editor_->removeEventFilter(this);   // the editor dies with the viewport: its focus-out must not rename
}

QFont ExplorerComputerPage::textFont() const {
    QFont f = font();
    f.setFamilies({QStringLiteral("Selawik"), QStringLiteral("Noto Sans"), f.family()});
    f.setPixelSize(kTextPx);
    f.setWeight(QFont::Normal);
    return f;
}

QFont ExplorerComputerPage::headerFont() const {
    QFont f = textFont();
    f.setPixelSize(kHeaderPx);
    return f;
}

void ExplorerComputerPage::setDark(bool dark) {
    darkForced_ = true;
    dark_ = dark;
    viewport()->update();
}

bool ExplorerComputerPage::dark() const { return darkForced_ ? dark_ : ExplorerAnimation::darkMode(); }

void ExplorerComputerPage::changeEvent(QEvent* event) {
    QAbstractScrollArea::changeEvent(event);
    if(event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::FontChange) {
        if(event->type() == QEvent::FontChange) rebuild();
        viewport()->update();
    }
    else if(event->type() == QEvent::ActivationChange && !isActiveWindow()) endBand();   // the release may never arrive
}

void ExplorerComputerPage::reload() {
    entries_ = source_ ? source_->entries() : QList<ExplorerDriveEntry>();
    // drop selection/current/hover of entries that are gone
    QSet<QString> ids;
    for(const auto& e : std::as_const(entries_)) ids.insert(e.id);
    for(auto it = selection_.begin(); it != selection_.end();) it = ids.contains(*it) ? ++it : selection_.erase(it);
    if(!ids.contains(currentId_)) currentId_.clear();
    if(!ids.contains(anchorId_)) anchorId_.clear();
    if(!ids.contains(hoverId_)) hoverId_.clear();
    rebuild();
    Q_EMIT statusChanged();
}

void ExplorerComputerPage::refresh() {
    if(source_) source_->refresh();   // the source emits changed() -> reload()
    else reload();
}

namespace {
// The group of a drive in one column of Details (Name, Type, Total Size, Free space). Measured on This PC: Total Size "0 - 16 GB" and
// "16 GB - 80 GB", Free space in tenths ("10% - 19% livres"), what has neither is "Não Especificado". NOT measured: drives over 80 GB.
ExplorerFilterGroup driveGroup(const ExplorerDriveEntry& e, int column) {
    if(column == 0) return ExplorerFilterRules::nameGroup(e.name);
    if(column == 1) return ExplorerFilterRules::textGroup(e.typeText());
    if(!hasCapacity(e) || e.total <= 0) return ExplorerFilterRules::unspecifiedGroup();
    if(column == 2) {
        constexpr qint64 GB = qint64(1) << 30;
        if(e.total <= 16 * GB) return {QStringLiteral("to16"), QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "0 - 16 GB"), 0};
        if(e.total <= 80 * GB) return {QStringLiteral("to80"), QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "16 GB - 80 GB"), 1};
        return {QStringLiteral("over80"), QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Mais de 80 GB"), 2};
    }
    const int tenth = qBound(0, int(double(e.free) * 10 / double(e.total)), 9);
    return {QStringLiteral("free%1").arg(tenth),
            QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "%1% - %2% livres").arg(tenth * 10).arg(tenth == 9 ? 100 : tenth * 10 + 9), tenth};
}
}

bool ExplorerComputerPage::passesColumnFilters(const ExplorerDriveEntry& entry, int exceptColumn) const {
    for(auto it = columnFilters_.cbegin(), end = columnFilters_.cend(); it != end; ++it)
        if(it.key() != exceptColumn && !it.value().contains(driveGroup(entry, it.key()).key)) return false;
    return true;
}

void ExplorerComputerPage::setColumnFilter(int column, const QSet<QString>& keys) {
    if(columnFilters_.value(column) == keys) return;
    if(keys.isEmpty()) columnFilters_.remove(column);
    else columnFilters_.insert(column, keys);
    clearSelection();   // as in a folder (measured there)
    rebuild();
    dropHidden();
}

QRect ExplorerComputerPage::arrowRect(int i) const {
    const QRect cell = columnCell(i);
    const int grip = 4;   // the last pixels resize the column
    return QRect(cell.right() + 1 - ExplorerColumnFilterHeader::kArrowWidth, cell.top(), ExplorerColumnFilterHeader::kArrowWidth - grip, cell.height());
}

void ExplorerComputerPage::setFilterFocus(int column) {
    if(column == filterFocus_) return;
    filterFocus_ = column;
    viewport()->update(0, 0, viewport()->width(), kDetailsHeaderBottom);
}

void ExplorerComputerPage::openColumnFilter(int column) {
    QMap<QPair<qint64, QString>, ExplorerFilterGroup> found;   // in the order of the list
    const QSet<QString> checked = columnFilters_.value(column);
    for(const ExplorerDriveEntry& e : std::as_const(entries_)) {
        const ExplorerFilterGroup g = driveGroup(e, column);
        if(passesColumnFilters(e, column)) found.insert({g.order, g.label.toCaseFolded()}, g);
    }
    if(found.isEmpty()) return;
    QVector<ExplorerColumnFilterPopup::Row> rows;
    for(const ExplorerFilterGroup& g : std::as_const(found)) rows.append({g.key, g.label, checked.contains(g.key)});
    if(filterPopup_) filterPopup_->deleteLater();
    auto* popup = new ExplorerColumnFilterPopup(viewport());
    filterPopup_ = popup;
    popup->setFont(textFont());
    popup->setRows(rows);
    popup->passClicksTo({viewport()});
    connect(popup, &ExplorerColumnFilterPopup::changed, this, [this, column](const QSet<QString>& keys) { setColumnFilter(column, keys); });
    connect(popup, &ExplorerColumnFilterPopup::closed, this, [this, popup, column, checked](bool cancelled) {
        if(popup != filterPopup_) return;
        if(!cancelled) setFilterFocus(-1);
        else setColumnFilter(column, checked);   // Esc: as it was
        setFocus(Qt::PopupFocusReason);
        popup->deleteLater();
    });
    setFilterFocus(column);
    const QRect cell = columnCell(column), arrow = arrowRect(column);
    popup->popupAt(viewport()->mapToGlobal(QPoint(cell.right() - ExplorerColumnFilterHeader::kArrowWidth, kColumnTitleHeight)), kColumnTitleHeight,
                   QRect(viewport()->mapToGlobal(arrow.topLeft()), arrow.size()));
}

void ExplorerComputerPage::setFilter(const QString& text) {
    if(filter_ == text) return;
    filter_ = text;
    rebuild();
    dropHidden();
}

// A filtered-out tile cannot stay selected.
void ExplorerComputerPage::dropHidden() {
    const QStringList vis = visibleIds();
    for(auto it = selection_.begin(); it != selection_.end();) it = vis.contains(*it) ? ++it : selection_.erase(it);
    if(!vis.contains(currentId_)) currentId_.clear();
    viewport()->update();
    Q_EMIT statusChanged();
}

void ExplorerComputerPage::setMode(Mode mode) {
    if(mode_ == mode) return;
    endBand();   // the rectangle means nothing in another layout
    mode_ = mode;
    rebuild();
    verticalScrollBar()->setValue(0);
    horizontalScrollBar()->setValue(0);
    viewport()->update();
    Q_EMIT modeChanged();
}

bool ExplorerComputerPage::setModeId(const QByteArray& id) {
    Mode m;
    if(!modeFromId(id, &m)) return false;
    setMode(m);
    return true;
}

void ExplorerComputerPage::setSort(Sort sort, Qt::SortOrder order) {
    if(sort_ == sort && order_ == order) return;
    sort_ = sort;
    order_ = order;
    rebuild();
    viewport()->update();
    Q_EMIT sortChanged();
}

void ExplorerComputerPage::setGrouped(bool grouped) {
    if(grouped_ == grouped) return;
    grouped_ = grouped;
    rebuild();
    viewport()->update();
    Q_EMIT sortChanged();
}

// ---------------------------------------------------------------------------------------------------------------------
// layout

void ExplorerComputerPage::rebuild() {
    const Tokens unusedTokens(dark());
    Q_UNUSED(unusedTokens);
    // filter
    visible_.clear();
    const QString needle = fold(filter_.trimmed());
    for(int i = 0; i < entries_.size(); ++i) {
        const auto& e = entries_.at(i);
        if(!needle.isEmpty() && !fold(e.name + QLatin1Char(' ') + e.label).contains(needle)) continue;
        if(!columnFilters_.isEmpty() && !passesColumnFilters(e, -1)) continue;
        visible_ << i;
    }
    // sort: the Windows page sorts by drive letter; Linux has none, so the system volume goes first and then the chosen key
    const auto cmpText = [](const QString& a, const QString& b) { return QString::localeAwareCompare(a, b); };
    std::stable_sort(visible_.begin(), visible_.end(), [&](int ia, int ib) {
        const auto& a = entries_.at(ia);
        const auto& b = entries_.at(ib);
        int c = 0;
        switch(sort_) {
        case Sort::Name: c = (a.system != b.system) ? (a.system ? -1 : 1) : cmpText(a.name, b.name); break;
        case Sort::Type: c = cmpText(a.typeText(), b.typeText()); if(!c) c = cmpText(a.name, b.name); break;
        case Sort::TotalSize: c = a.total < b.total ? -1 : (a.total > b.total ? 1 : cmpText(a.name, b.name)); break;
        case Sort::FreeSpace: c = a.free < b.free ? -1 : (a.free > b.free ? 1 : cmpText(a.name, b.name)); break;
        }
        return order_ == Qt::AscendingOrder ? c < 0 : c > 0;
    });
    if(grouped_)   // display order = group order (devices, then network): keyboard, ranges and visibleIds() follow it
        std::stable_partition(visible_.begin(), visible_.end(), [&](int i) { return !entries_.at(i).inNetworkGroup(); });
    // groups (by type): devices first, network second; empty groups are not shown
    groups_.clear();
    items_.clear();
    items_.reserve(visible_.size());
    for(int e : std::as_const(visible_)) { Item it; it.entry = e; items_ << it; }
    if(grouped_) {
        for(int key = 0; key < 2; ++key) {
            Group g;
            g.key = key;
            g.title = key == 0 ? tr("Dispositivos e unidades") : tr("Locais de rede");
            g.collapsed = collapsedKeys_.contains(key);
            for(int i = 0; i < items_.size(); ++i)
                if(entries_.at(items_.at(i).entry).inNetworkGroup() == (key == 1)) g.items << i;
            if(!g.items.isEmpty()) groups_ << g;
        }
    } else if(!items_.isEmpty()) {
        Group g;
        g.shown = false;
        for(int i = 0; i < items_.size(); ++i) g.items << i;
        groups_ << g;
    }
    const int width = viewport()->width();
    const int top = kTopMargin;
    switch(mode_) {
    case Mode::Tiles: layoutTiles(top, width); break;
    case Mode::ExtraLarge:
    case Mode::Large:
    case Mode::Medium: layoutIconCells(top, width); break;
    case Mode::Small: layoutSingleLine(top, width); break;
    case Mode::List: layoutList(top, width); break;
    case Mode::Details: layoutDetails(top, width); break;
    case Mode::Content: layoutContent(top, width); break;
    }
    // scroll ranges
    const int vh = viewport()->height();
    verticalScrollBar()->setRange(0, std::max(0, contentHeight_ - vh));
    verticalScrollBar()->setPageStep(vh);
    verticalScrollBar()->setSingleStep(kPitchY);
    horizontalScrollBar()->setRange(0, std::max(0, contentWidth_ - width));
    horizontalScrollBar()->setPageStep(width);
    horizontalScrollBar()->setSingleStep(kPitchX / 2);
    placeRenameEditor();
    if(band_.active) updateBandSelection();   // the items moved under the rectangle (resize, volume added / removed)
    followColumnUnderPointer();   // another mode, another width
    viewport()->update();
}

void ExplorerComputerPage::resizeEvent(QResizeEvent* event) {
    QAbstractScrollArea::resizeEvent(event);
    rebuild();
}

// What the wheel counts: the rows of the tiles, whatever the group; the columns of List
std::optional<ExplorerScroll::Units> ExplorerComputerPage::scrollUnits(Qt::Orientation orientation) const {
    const bool columns = mode_ == Mode::List;
    if(columns != (orientation == Qt::Horizontal)) return std::nullopt;
    auto rects = std::make_shared<QList<QRect>>();
    for(const Item& item : items_) if(!item.rect.isNull()) rects->append(item.rect);   // (not those of a collapsed group)
    if(rects->isEmpty()) return std::nullopt;
    return ExplorerScroll::Units{int(rects->size()), [rects, columns](int i) { return columns ? rects->at(i).left() : rects->at(i).top(); },
                                 [rects, columns](int i) { return columns ? rects->at(i).right() + 1 : rects->at(i).bottom() + 1; }, columns, false,
                                 mode_ == Mode::Details ? kDetailsHeaderBottom : 0};
}

void ExplorerComputerPage::wheelEvent(QWheelEvent* event) {
    if(!ExplorerZoom::wants(*event)) {
        zoomWheel_.reset();   // (ExplorerScroll::Area took it, unless the wheel was tilted)
        QAbstractScrollArea::wheelEvent(event);
        return;
    }
    if(const int steps = zoomWheel_.feed(*event)) Q_EMIT zoomWheel(steps);
    event->accept();
}

// Fills the per-tile text geometry of the Tiles mode (positions measured from the tile top).
static void measureTile(const ExplorerDriveEntry& e, const QFontMetrics& fm, int textW, int* baseName, int* baseLabel, int* baseSpace, bool* bar,
                        double* fraction, bool* elided) {
    const QString space = hasCapacity(e) ? explorerComputerSpaceText(e.free, e.total) : QString();
    *bar = hasBar(e);
    *fraction = (*bar && e.total > 0) ? std::clamp(double(e.total - e.free) / double(e.total), 0.0, 1.0) : 0.0;
    const bool label = !e.label.isEmpty();
    if(*bar) { *baseName = kBaseName3; *baseLabel = -1; *baseSpace = kBaseLast3; }
    else if(label || !space.isEmpty()) {
        *baseName = kBaseName3;
        *baseLabel = label ? kBaseMid3 : -1;
        *baseSpace = space.isEmpty() ? -1 : (label ? kBaseLast3 : kBaseMid3);
    } else { *baseName = kBaseSingle; *baseLabel = -1; *baseSpace = -1; }
    *elided = fm.horizontalAdvance(e.name) > textW || (label && fm.horizontalAdvance(e.label) > textW) || (!space.isEmpty() && fm.horizontalAdvance(space) > textW);
}

void ExplorerComputerPage::layoutTiles(int top, int width) {
    const QFontMetrics fm(textFont(), viewport());
    const int textW = kTileW - kTextX - kTextRight - 2;   // 2 px of slack: hinted advances differ from the metrics at fractional DPR
    const int cols = std::max(1, (width - kLeftMargin + (kPitchX - kTileW)) / kPitchX);
    int y = top;
    contentWidth_ = kLeftMargin + std::max(0, cols) * kPitchX;
    for(Group& g : groups_) {
        int itemsTop;
        if(g.shown) {
            g.header = QRect(0, y, std::max(width, 1), kHeaderHeight);
            itemsTop = y + kHeaderHeight + kHeaderToItems;
        } else {
            itemsTop = y + 2;
        }
        int rows = 0;
        if(!(g.shown && g.collapsed)) {
            int n = 0;
            for(int idx : std::as_const(g.items)) {
                Item& it = items_[idx];
                const int r = n / cols, c = n % cols;
                ++n;
                it.rect = QRect(kLeftMargin + c * kPitchX, itemsTop + r * kPitchY, kTileW, kTileH);
                const auto& e = entries_.at(it.entry);
                measureTile(e, fm, textW, &it.baseName, &it.baseLabel, &it.baseSpace, &it.hasBar, &it.fraction, &it.elided);
                it.icon = QRect(it.rect.x() + kIconX, it.rect.y() + kIconY, kIconBox, kIconBox);
                it.text = QRect(it.rect.x() + kTextX, it.rect.y(), textW, kTileH);
                it.bar = it.hasBar ? QRect(it.rect.x() + kTextX, it.rect.y() + kBarY, kBarW, kBarH) : QRect();
                rows = r + 1;
            }
            y = itemsTop + (rows > 0 ? (rows - 1) * kPitchY + kTileH : 0) + kGroupGap;
        } else {
            for(int idx : std::as_const(g.items)) items_[idx].rect = QRect();   // collapsed: not laid out
            y = g.header.bottom() + 1 + kGroupGap;   // collapsed spacing: UNMEASURED
        }
    }
    contentHeight_ = y + kTopMargin;
}

// Centred label of the icon modes: "name label" as one text, wrapped inside the cell, at most three lines, the last one elided.
static QStringList iconLabelLines(const QString& text, int width, const QFontMetrics& fm) {
    QStringList lines;
    QString rest = text.trimmed();
    while(!rest.isEmpty() && lines.size() < 3) {
        if(fm.horizontalAdvance(rest) <= width) { lines << rest; rest.clear(); break; }
        int n = rest.size();
        while(n > 1 && fm.horizontalAdvance(rest.left(n)) > width) --n;
        int cut = n;
        const int sp = rest.lastIndexOf(QLatin1Char(' '), n - 1);
        if(sp > 0) cut = sp;
        lines << rest.left(cut).trimmed();
        rest = rest.mid(cut).trimmed();
    }
    if(!rest.isEmpty() && !lines.isEmpty()) lines.last() = fm.elidedText(lines.last() + QLatin1Char(' ') + rest, Qt::ElideRight, width);
    return lines;
}

void ExplorerComputerPage::layoutIconCells(int top, int width) {
    // Extra large / large / medium. Cell widths measured on the focus rings of pc-page-dark-mode-{extra-grandes,grandes,medios}
    // (271 / 105 / 74 px; the label wraps 4 px inside each side: with Selawik "Windows (C:)" then wraps at M as the Segoe text did); the height is 5 + icon + 15 px per text line (276 / 116 / 83 for one, one and two lines). Column pitch XL 311
    // (body of the drive icon, C: -> D:), L 116 and M 77 (A09 fixture); the vertical pitch (277 / 132 / 84, A09) is only a floor: a taller
    // cell (three lines) pushes the next row. NOT measured: the gap to a second row (the reference had one row per group).
    // Wave 21: the icons of "Ícones grandes" are ExplorerTokens::kLargeIconScale bigger than the measured 96 px (user: +10 %); the cell and both pitches grow by
    // the same number of pixels so the bigger icon fits (the measured 105/116/132 are the floor of the old size).
    const int largeIcon = qRound(96 * ExplorerTokens::kLargeIconScale), grow = largeIcon - 96;
    const int icon = mode_ == Mode::ExtraLarge ? 256 : (mode_ == Mode::Large ? largeIcon : 48);
    const int cellW = mode_ == Mode::ExtraLarge ? 271 : (mode_ == Mode::Large ? 105 + grow : 74);
    const int pitchX = mode_ == Mode::ExtraLarge ? 311 : (mode_ == Mode::Large ? 116 + grow : 77);
    const int pitchY = mode_ == Mode::ExtraLarge ? 277 : (mode_ == Mode::Large ? 132 + grow : 84);
    const int labelW = cellW - 8 - (mode_ == Mode::Large ? grow : 0);   // the label keeps the measured width (and its wrapping): only the icon grew
    const int cols = std::max(1, (width - kLeftMargin + (pitchX - cellW)) / pitchX);
    int y = top;
    contentWidth_ = kLeftMargin + cols * pitchX;
    const QFontMetrics fm(textFont(), viewport());
    for(Group& g : groups_) {
        int itemsTop;
        if(g.shown) { g.header = QRect(0, y, std::max(width, 1), kHeaderHeight); itemsTop = y + kHeaderHeight + kHeaderToItems; }
        else itemsTop = y + 2;
        if(g.shown && g.collapsed) {
            for(int idx : std::as_const(g.items)) items_[idx].rect = QRect();
            y = g.header.bottom() + 1 + kGroupGap;
            continue;
        }
        int rowTop = itemsTop, rowMax = 0, n = 0, bottom = itemsTop;
        for(int idx : std::as_const(g.items)) {
            Item& it = items_[idx];
            if(n > 0 && n % cols == 0) { rowTop += std::max(pitchY, rowMax + 1); rowMax = 0; }
            const int c = n % cols;
            ++n;
            const auto& e = entries_.at(it.entry);
            const QStringList lines = iconLabelLines(e.label.isEmpty() ? e.name : e.name + QLatin1Char(' ') + e.label, labelW, fm);
            const int h = 5 + icon + 15 * std::max<int>(1, lines.size());
            it.rect = QRect(kLeftMargin + c * pitchX, rowTop, cellW, h);
            it.icon = QRect(it.rect.x() + (cellW - icon) / 2, it.rect.y() + 5, icon, icon);
            it.text = QRect(it.rect.x() + (cellW - labelW) / 2, it.icon.bottom() + 1, labelW, 15 * std::max<int>(1, lines.size()));
            it.elided = lines.size() >= 3 && lines.last().endsWith(QChar(0x2026));
            rowMax = std::max(rowMax, h);
            bottom = std::max(bottom, rowTop + h);
        }
        y = bottom + kGroupGap;
    }
    contentHeight_ = y + kTopMargin;
}

void ExplorerComputerPage::layoutSingleLine(int top, int width) {
    // Small icons: cell 308x30, pitch 309x31 (focus ring of the Small frame; A09 pitch), 16 px icon 32 px inside the cell. Rows flow left to right.
    const QSize cell(308, 30), pitch(309, 31);
    const int cols = std::max(1, (width - kLeftMargin + 1) / pitch.width());
    int y = top;
    contentWidth_ = kLeftMargin + cols * pitch.width();
    const QFontMetrics fm(textFont(), viewport());
    for(Group& g : groups_) {
        int itemsTop;
        if(g.shown) { g.header = QRect(0, y, std::max(width, 1), kHeaderHeight); itemsTop = y + kHeaderHeight + kHeaderToItems; }
        else itemsTop = y + 2;
        if(g.shown && g.collapsed) {
            for(int idx : std::as_const(g.items)) items_[idx].rect = QRect();
            y = g.header.bottom() + 1 + kGroupGap;
            continue;
        }
        int n = 0, rows = 0;
        for(int idx : std::as_const(g.items)) {
            Item& it = items_[idx];
            const int r = n / cols, c = n % cols;
            ++n;
            rows = r + 1;
            it.rect = QRect(kLeftMargin + c * pitch.width(), itemsTop + r * pitch.height(), cell.width(), cell.height());
            it.icon = QRect(it.rect.x() + 32, it.rect.y() + (cell.height() - 16) / 2, 16, 16);
            it.text = QRect(it.icon.right() + 5, it.rect.y(), it.rect.right() - it.icon.right() - 9, cell.height());
            const auto& e = entries_.at(it.entry);
            const QString s = e.label.isEmpty() ? e.name : e.name + QLatin1Char(' ') + e.label;
            it.elided = fm.horizontalAdvance(s) > it.text.width();
        }
        y = itemsTop + (rows > 0 ? (rows - 1) * pitch.height() + cell.height() : 0) + kGroupGap;
    }
    contentHeight_ = y + kTopMargin;
}

void ExplorerComputerPage::layoutList(int top, int width) {
    // List: columns of 252x32 cells (pitch 33) flowing top to bottom; the groups sit side by side (REPORT 4.4, Lista frame:
    // second header text at x442 = first + 252).
    Q_UNUSED(width);
    const int cellW = 252, cellH = 32, pitchY = 33;
    const int vh = std::max(viewport()->height(), 1);
    const int itemsTopAbs = top + kHeaderHeight + kHeaderToItems;
    const int perCol = std::max(1, (vh - itemsTopAbs - kTopMargin + (pitchY - cellH)) / pitchY);
    const QFontMetrics fm(textFont(), viewport());
    int originX = 0, maxBottom = top;
    for(Group& g : groups_) {
        int itemsTop = g.shown ? top + kHeaderHeight + kHeaderToItems : top + 2;
        const int n = g.items.size();
        const bool collapsed = g.shown && g.collapsed;
        const int cols = collapsed ? 1 : std::max(1, (n + perCol - 1) / perCol);
        const int groupW = cols * cellW;
        if(g.shown) g.header = QRect(originX, top, groupW + kLeftMargin, kHeaderHeight);
        int k = 0, rows = 0;
        for(int idx : std::as_const(g.items)) {
            Item& it = items_[idx];
            if(collapsed) { it.rect = QRect(); continue; }
            const int c = k / perCol, r = k % perCol;
            ++k;
            rows = std::max(rows, r + 1);
            it.rect = QRect(originX + kLeftMargin + c * cellW, itemsTop + r * pitchY, cellW, cellH);
            it.icon = QRect(it.rect.x() + 32, it.rect.y() + (cellH - 16) / 2, 16, 16);
            it.text = QRect(it.icon.right() + 5, it.rect.y(), it.rect.right() - it.icon.right() - 9, cellH);
            const auto& e = entries_.at(it.entry);
            const QString s = e.label.isEmpty() ? e.name : e.name + QLatin1Char(' ') + e.label;
            it.elided = fm.horizontalAdvance(s) > it.text.width();
        }
        maxBottom = std::max(maxBottom, itemsTop + (rows > 0 ? (rows - 1) * pitchY + cellH : 0) + kGroupGap);
        originX += groupW;
    }
    contentWidth_ = originX + kLeftMargin;
    contentHeight_ = maxBottom + kTopMargin;
}

int ExplorerComputerPage::colRight(int i) const {
    int x = kLeftMargin;
    for(int k = 0; k <= i && k < 4; ++k) x += colW_[k];
    return x;
}

QMap<int, int> ExplorerComputerPage::columnWidths() const {
    QMap<int, int> m;
    for(int i = 0; i < 4; ++i) m.insert(i, colW_[i]);
    return m;
}

void ExplorerComputerPage::setColumnWidths(const QMap<int, int>& widths) {
    bool changed = false;
    for(int i = 0; i < 4; ++i) {
        if(!widths.contains(i)) continue;
        const int w = qBound(kColumnMin, widths.value(i), kColumnMax);
        if(w != colW_[i]) { colW_[i] = w; changed = true; }
    }
    if(changed) { rebuild(); viewport()->update(); }
}

int ExplorerComputerPage::dividerAt(const QPoint& vp) const {
    if(mode_ != Mode::Details || vp.y() >= 6 + 25) return -1;   // the column header strip
    const int hs = horizontalScrollBar()->value();
    for(int i = 0; i < 4; ++i) if(qAbs(vp.x() - (colRight(i) - hs)) <= 3) return i;
    return -1;
}

// As on Windows a title and the divider on its right are one cell (the divider is drawn right after the width of the column), and the first one
// begins at the edge of the list.
QRect ExplorerComputerPage::columnCell(int i) const {
    const int hs = horizontalScrollBar()->value();
    return QRect(QPoint((i > 0 ? colRight(i - 1) + 1 : 0) - hs, 0), QPoint(colRight(i) - hs, kColumnTitleHeight - 1));
}

int ExplorerComputerPage::columnAt(const QPoint& vp) const {
    if(mode_ != Mode::Details || vp.y() < 0 || vp.y() >= kColumnTitleHeight) return -1;
    if(const int i = dividerAt(vp); i >= 0) return i;   // where a divider can be dragged: the title it resizes
    for(int i = 0; i < 4; ++i) if(columnCell(i).contains(vp)) return i;
    return -1;
}

void ExplorerComputerPage::setHoverColumn(int i) {
    if(i == hoverColumn_) return;
    for(const int cell : {std::exchange(hoverColumn_, i), i}) if(cell >= 0) viewport()->update(columnCell(cell));
}

void ExplorerComputerPage::pressColumn(int i) {
    pressedColumn_ = i;
    setHoverColumn(i);
    viewport()->update(columnCell(i));
}

void ExplorerComputerPage::followColumnUnderPointer() {
    setHoverColumn(mode_ == Mode::Details && viewport()->underMouse() ? columnAt(viewport()->mapFromGlobal(QCursor::pos())) : -1);
}

void ExplorerComputerPage::fitColumn(int i) {   // double click on a divider: the width the content needs
    const QFontMetrics fm(textFont(), viewport());
    static const char* const titles[4] = {QT_TR_NOOP("Nome"), QT_TR_NOOP("Tipo"), QT_TR_NOOP("Tamanho Total"), QT_TR_NOOP("Espaço livre")};
    int need = fm.horizontalAdvance(tr(titles[i])) + (i == 0 ? 16 : 7) + 12;
    for(int idx : std::as_const(visible_)) {
        const auto& e = entries_.at(idx);
        switch(i) {
        case 0: need = std::max(need, 26 + fm.horizontalAdvance(e.label.isEmpty() ? e.name : e.name + QLatin1Char(' ') + e.label) + 8); break;
        case 1: need = std::max(need, fm.horizontalAdvance(e.typeText()) + 14); break;
        case 2: if(hasCapacity(e)) need = std::max(need, fm.horizontalAdvance(explorerComputerSizeText(e.total)) + 16); break;
        default: if(hasCapacity(e)) need = std::max(need, fm.horizontalAdvance(explorerComputerSizeText(e.free)) + 16); break;
        }
    }
    colW_[i] = qBound(kColumnMin, need, kColumnMax);
    rebuild();
    viewport()->update();
    Q_EMIT columnsResized();
}

void ExplorerComputerPage::layoutDetails(int top, int width) {
    // Details: column header y136..160 (25 px, outside the scroll), group headers, rows 24 px high on a 28 px pitch.
    // Columns (content x): Name [14,159) | Type [159,359) | Total Size [359,487) | Free space [487,615), dividers at the right edge of each.
    const int headH = 25;
    int y = top + headH;
    const int rowH = 24, pitch = 28, rowW = colRight(3) - kLeftMargin - 3;
    const QFontMetrics fm(textFont(), viewport());
    contentWidth_ = kLeftMargin + rowW + kTopMargin;
    for(Group& g : groups_) {
        int itemsTop;
        if(g.shown) { g.header = QRect(0, y, std::max(width, 1), kHeaderHeight); itemsTop = y + kHeaderHeight + kHeaderToItems; }
        else itemsTop = y + 2;
        if(g.shown && g.collapsed) {
            for(int idx : std::as_const(g.items)) items_[idx].rect = QRect();
            y = g.header.bottom() + 1 + kGroupGap;
            continue;
        }
        int n = 0;
        for(int idx : std::as_const(g.items)) {
            Item& it = items_[idx];
            it.rect = QRect(kLeftMargin, itemsTop + n * pitch, rowW, rowH);
            ++n;
            it.icon = QRect(it.rect.x() + 5, it.rect.y() + (rowH - 16) / 2, 16, 16);
            it.text = QRect(it.icon.right() + 5, it.rect.y(), colRight(0) - (it.icon.right() + 5) - 4, rowH);
            const auto& e = entries_.at(it.entry);
            const QString s = e.label.isEmpty() ? e.name : e.name + QLatin1Char(' ') + e.label;
            it.elided = fm.horizontalAdvance(s) > it.text.width();
        }
        y = itemsTop + (n > 0 ? (n - 1) * pitch + rowH : 0) + kGroupGap;
    }
    contentHeight_ = y + kTopMargin;
}

void ExplorerComputerPage::layoutContent(int top, int width) {
    // Content: full-width rows 49 px high on a 48 px pitch; icon 32 px at +34, name (15 px) at +73, usage bar 588x13 at +72/+29,
    // file system and space text in a column at +687 (positions from the Content frame, content x = absolute - 168).
    const int rowH = 49, pitch = 48;
    int y = top;
    const QFontMetrics fm(textFont(), viewport());
    contentWidth_ = 0;
    for(Group& g : groups_) {
        int itemsTop;
        if(g.shown) { g.header = QRect(0, y, std::max(width, 1), kHeaderHeight); itemsTop = y + kHeaderHeight + kHeaderToItems; }
        else itemsTop = y + 2;
        if(g.shown && g.collapsed) {
            for(int idx : std::as_const(g.items)) items_[idx].rect = QRect();
            y = g.header.bottom() + 1 + kGroupGap;
            continue;
        }
        int n = 0;
        for(int idx : std::as_const(g.items)) {
            Item& it = items_[idx];
            it.rect = QRect(kLeftMargin, itemsTop + n * pitch, std::max(width - kLeftMargin, 700), rowH);
            ++n;
            const auto& e = entries_.at(it.entry);
            it.icon = QRect(it.rect.x() + 34, it.rect.y() + 5, 32, 32);
            it.text = QRect(it.rect.x() + 73, it.rect.y(), 588, rowH);
            it.hasBar = hasBar(e);
            it.fraction = (it.hasBar && e.total > 0) ? std::clamp(double(e.total - e.free) / double(e.total), 0.0, 1.0) : 0.0;
            it.bar = it.hasBar ? QRect(it.rect.x() + 72, it.rect.y() + 29, 588, 13) : QRect();
            QFont big = textFont();
            big.setPixelSize(kHeaderPx);
            const QFontMetrics fb(big, viewport());
            it.elided = fb.horizontalAdvance(e.label.isEmpty() ? e.name : e.name + QLatin1Char(' ') + e.label) > 588;
        }
        contentWidth_ = std::max(contentWidth_, kLeftMargin + 700);
        y = itemsTop + (n > 0 ? (n - 1) * pitch + rowH : 0) + kGroupGap;
    }
    contentHeight_ = y + kTopMargin;
}

// ---------------------------------------------------------------------------------------------------------------------
// geometry queries

QPoint ExplorerComputerPage::toContent(const QPoint& vp) const {
    return QPoint(vp.x() + horizontalScrollBar()->value(), vp.y() + verticalScrollBar()->value());
}
QRect ExplorerComputerPage::toViewport(const QRect& r) const {
    return r.translated(-horizontalScrollBar()->value(), -verticalScrollBar()->value());
}

int ExplorerComputerPage::itemAt(const QPoint& c) const {
    for(int i = 0; i < items_.size(); ++i)
        if(items_.at(i).rect.isValid() && items_.at(i).rect.contains(c)) return i;
    return -1;
}
int ExplorerComputerPage::groupAt(const QPoint& c) const {
    for(int i = 0; i < groups_.size(); ++i)
        if(groups_.at(i).shown && groups_.at(i).header.contains(c)) return i;
    return -1;
}

ExplorerComputerPage::HitKind ExplorerComputerPage::hit(const QPoint& vp, QString* id, int* group) const {
    const QPoint c = toContent(vp);
    // the Details column header covers the scrolling content
    if(mode_ == Mode::Details && vp.y() < 6 + 25) return HitKind::None;
    const int i = itemAt(c);
    if(i >= 0) { if(id) *id = entries_.at(items_.at(i).entry).id; return HitKind::Tile; }
    const int g = groupAt(c);
    if(g >= 0) { if(group) *group = g; return HitKind::Header; }
    return HitKind::None;
}

static int indexOfId(const QList<ExplorerDriveEntry>& entries, const QList<int>& visible, const QString& id) {
    for(int i = 0; i < visible.size(); ++i)
        if(entries.at(visible.at(i)).id == id) return i;
    return -1;
}

QStringList ExplorerComputerPage::visibleIds() const {
    QStringList out;
    for(int e : visible_) out << entries_.at(e).id;
    return out;
}
QStringList ExplorerComputerPage::selectedIds() const {
    QStringList out;
    for(const QString& id : visibleIds()) if(selection_.contains(id)) out << id;
    return out;
}
QList<ExplorerDriveEntry> ExplorerComputerPage::selectedEntries() const {
    QList<ExplorerDriveEntry> out;
    for(int e : visible_) if(selection_.contains(entries_.at(e).id)) out << entries_.at(e);
    return out;
}
QString ExplorerComputerPage::currentId() const { return currentId_; }

QRect ExplorerComputerPage::tileRect(const QString& id) const {
    const int i = indexOfId(entries_, visible_, id);
    return i < 0 ? QRect() : toViewport(items_.at(i).rect);
}
QRect ExplorerComputerPage::groupHeaderRect(int group) const {
    return group >= 0 && group < groups_.size() && groups_.at(group).shown ? toViewport(groups_.at(group).header) : QRect();
}
QRect ExplorerComputerPage::barRect(const QString& id) const {
    const int i = indexOfId(entries_, visible_, id);
    return i < 0 || !items_.at(i).hasBar ? QRect() : toViewport(items_.at(i).bar);
}
QRect ExplorerComputerPage::textRect(const QString& id) const {
    const int i = indexOfId(entries_, visible_, id);
    return i < 0 ? QRect() : toViewport(items_.at(i).text);
}
QString ExplorerComputerPage::groupTitle(int group) const { return group >= 0 && group < groups_.size() ? groups_.at(group).title : QString(); }
bool ExplorerComputerPage::isGroupCollapsed(int group) const { return group >= 0 && group < groups_.size() && groups_.at(group).collapsed; }
void ExplorerComputerPage::setGroupCollapsed(int group, bool collapsed) {
    if(group < 0 || group >= groups_.size() || !groups_.at(group).shown) return;
    const int key = groups_.at(group).key;
    if(collapsed) collapsedKeys_.insert(key); else collapsedKeys_.remove(key);
    if(collapsed) {   // a hidden tile cannot keep the selection
        for(int idx : std::as_const(groups_.at(group).items)) selection_.remove(entries_.at(items_.at(idx).entry).id);
    }
    rebuild();
    Q_EMIT statusChanged();
}

QString ExplorerComputerPage::tileToolTip(const QString& id) const {
    const int i = indexOfId(entries_, visible_, id);
    if(i < 0 || !items_.at(i).elided) return QString();
    const auto& e = entries_.at(items_.at(i).entry);
    QStringList lines{e.name};
    if(!e.label.isEmpty()) lines << e.label;
    const QString space = explorerComputerSpaceText(e.free, e.total);
    if(!space.isEmpty()) lines << space;
    return lines.join(QLatin1Char('\n'));
}

QString ExplorerComputerPage::statusText() const { return explorerStatusTotalText(visible_.size()); }
QString ExplorerComputerPage::selectionStatusText() const {
    const int n = selectedIds().size();
    return n > 0 ? explorerStatusSelectionText(n, 0, false) : QString();
}

// ---------------------------------------------------------------------------------------------------------------------
// selection / keyboard

void ExplorerComputerPage::notifyStatus() { Q_EMIT statusChanged(); }

void ExplorerComputerPage::clearSelection() {
    if(selection_.isEmpty()) return;
    selection_.clear();
    viewport()->update();
    notifyStatus();
}
void ExplorerComputerPage::selectAll() {
    selection_.clear();
    for(const QString& id : visibleIds()) selection_.insert(id);
    viewport()->update();
    notifyStatus();
}

void ExplorerComputerPage::setCurrentId(const QString& id, bool select) {
    const int i = indexOfId(entries_, visible_, id);
    if(i < 0) return;
    currentId_ = id;
    anchorId_ = id;
    if(select) { selection_.clear(); selection_.insert(id); }
    ensureVisible(i);
    viewport()->update();
    notifyStatus();
}

void ExplorerComputerPage::ensureVisible(int i) {
    if(i < 0 || i >= items_.size() || !items_.at(i).rect.isValid()) return;
    const QRect r = items_.at(i).rect;
    const int vh = viewport()->height(), vw = viewport()->width();
    int v = verticalScrollBar()->value();
    int headTop = mode_ == Mode::Details ? 6 + 25 : 0;
    if(r.top() < v + headTop) v = r.top() - headTop - kTopMargin;
    else if(r.bottom() > v + vh) v = r.bottom() - vh + kTopMargin;
    verticalScrollBar()->setValue(std::max(0, v));
    int h = horizontalScrollBar()->value();
    if(r.left() < h) h = r.left() - kLeftMargin;
    else if(r.right() > h + vw) h = r.right() - vw + kLeftMargin;
    horizontalScrollBar()->setValue(std::max(0, h));
}

void ExplorerComputerPage::select(int i, Qt::KeyboardModifiers mods) {
    if(i < 0 || i >= items_.size()) return;
    const QString id = entries_.at(items_.at(i).entry).id;
    if(mods & Qt::ShiftModifier && !anchorId_.isEmpty()) {
        const int a = indexOfId(entries_, visible_, anchorId_);
        const int lo = std::min(a, i), hi = std::max(a, i);
        if(!(mods & Qt::ControlModifier)) selection_.clear();
        for(int k = lo; k <= hi; ++k) selection_.insert(entries_.at(items_.at(k).entry).id);
        currentId_ = id;
    } else if(mods & Qt::ControlModifier) {
        if(selection_.contains(id)) selection_.remove(id); else selection_.insert(id);
        currentId_ = id;
        anchorId_ = id;
    } else {
        selection_.clear();
        selection_.insert(id);
        currentId_ = id;
        anchorId_ = id;
    }
    ensureVisible(i);
    viewport()->update();
    notifyStatus();
}

void ExplorerComputerPage::moveCurrent(int dx, int dy) {
    if(items_.isEmpty()) return;
    int cur = indexOfId(entries_, visible_, currentId_);
    if(cur < 0) { select(0, Qt::NoModifier); return; }
    const QRect from = items_.at(cur).rect;
    int best = -1;
    long bestScore = 0;
    for(int i = 0; i < items_.size(); ++i) {
        if(i == cur || !items_.at(i).rect.isValid()) continue;
        const QRect r = items_.at(i).rect;
        const int ddx = r.center().x() - from.center().x();
        const int ddy = r.center().y() - from.center().y();
        long score;
        if(dx != 0) {   // same row (within half a cell), nearest on that side
            if(std::abs(ddy) > from.height() / 2 || (ddx * dx) <= 0) continue;
            score = std::abs(ddx);
        } else {        // nearest row on that side, then nearest column
            if((ddy * dy) <= from.height() / 2) continue;
            score = long(std::abs(ddy)) * 100000 + std::abs(ddx);
        }
        if(best < 0 || score < bestScore) { best = i; bestScore = score; }
    }
    // List/Small/Details: Left/Right at the end of a row is not a move; Up/Down at the end of a column continues in the order
    if(best < 0 && dx == 0) {
        const int next = cur + dy;
        if(next >= 0 && next < items_.size() && items_.at(next).rect.isValid()) best = next;
    }
    if(best >= 0) select(best, Qt::NoModifier);
}

void ExplorerComputerPage::keyPressEvent(QKeyEvent* event) {
    // keys the rename editor does not use bubble up to here: they must not move the selection or restart the editor
    if(editor_ && editor_->hasFocus()) { event->accept(); return; }
    if(band_.active) {   // during a marquee drag only Esc means something
        if(event->key() == Qt::Key_Escape) cancelBand();
        event->accept();
        return;
    }
    const auto mods = event->modifiers();
    const bool shift = mods & Qt::ShiftModifier;
    // What a key acts on: the tile with the focus, only while it is selected (a click on empty ground leaves the focus rectangle on the
    // last tile and selects nothing: F2 there renamed a disk nobody had chosen)
    const QString target = selection_.contains(currentId_) ? currentId_ : QString();
    const auto showMenuByKey = [this, &target] {
        const QString id = !target.isEmpty() ? target : selectedIds().value(0);   // nothing selected: the menu of the background
        const int i = id.isEmpty() ? -1 : indexOfId(entries_, visible_, id);
        const int at = i >= 0 ? i : indexOfId(entries_, visible_, currentId_);
        const QRect r = at >= 0 ? toViewport(items_.at(at).rect) : QRect(0, 0, 1, 1);
        showMenuFor(i, viewport()->mapToGlobal(QPoint(r.x() + 12, r.y() + 12)));
    };
    const Qt::KeyboardModifiers selMods = mods & (Qt::ShiftModifier | Qt::ControlModifier);
    const auto move = [&](int dx, int dy) {
        const QString before = currentId_;
        moveCurrent(dx, dy);
        if(shift && !before.isEmpty() && before != currentId_) {   // Shift extends from the anchor
            const QString target = currentId_;
            currentId_ = before;
            select(indexOfId(entries_, visible_, target), Qt::ShiftModifier);
        }
    };
    switch(event->key()) {
    case Qt::Key_Left: move(-1, 0); return;
    case Qt::Key_Right: move(1, 0); return;
    case Qt::Key_Up: move(0, -1); return;
    case Qt::Key_Down: move(0, 1); return;
    case Qt::Key_Home: if(!items_.isEmpty()) select(0, selMods); return;
    case Qt::Key_End: if(!items_.isEmpty()) select(items_.size() - 1, selMods); return;
    case Qt::Key_PageDown: case Qt::Key_PageUp: {
        const int dir = event->key() == Qt::Key_PageDown ? 1 : -1;
        verticalScrollBar()->setValue(verticalScrollBar()->value() + dir * verticalScrollBar()->pageStep());
        return;
    }
    case Qt::Key_Return: case Qt::Key_Enter: {
        if(target.isEmpty()) return;
        if(event->modifiers() & Qt::AltModifier) {   // Alt+Enter: Properties
            // like the menu: a selection of several items has no Properties
            if(menuTargets(target).size() == 1) propertiesOf(target);
            return;
        }
        openEntry(target, (mods & Qt::ControlModifier) ? OpenTarget::NewTab : OpenTarget::Here);
        return;
    }
    case Qt::Key_Space:
        if((mods & Qt::ControlModifier) && !currentId_.isEmpty()) { select(indexOfId(entries_, visible_, currentId_), Qt::ControlModifier); return; }
        break;
    case Qt::Key_F2:
        if(!target.isEmpty() && selection_.size() == 1) startRename(target);
        return;
    case Qt::Key_C:
        if(mods & Qt::ControlModifier) {
            QStringList uris;
            // never the root of the running system (see the menu's "Copiar")
            for(const ExplorerDriveEntry& e : selectedEntries()) if(!e.system && e.mounted && e.native && !e.uri.isEmpty()) uris << e.uri;
            copyDrives(uris);
            return;
        }
        break;
    case Qt::Key_A:
        if(mods & Qt::ControlModifier) { selectAll(); return; }
        break;
    case Qt::Key_Escape:
        clearSelection();
        return;
    case Qt::Key_Menu:
        showMenuByKey();
        return;
    case Qt::Key_F10:
        if(shift) { showMenuByKey(); return; }
        break;
    default: break;
    }
    // type-ahead: the first tile whose name starts with the typed text (like the Explorer item views)
    const QString t = event->text();
    if(!t.isEmpty() && t.at(0).isPrint() && !(mods & (Qt::ControlModifier | Qt::AltModifier))) {
        typeAhead_ += t;
        typeAheadTimer_.start();
        const QString needle = fold(typeAhead_);
        for(int i = 0; i < items_.size(); ++i) {
            if(fold(entries_.at(items_.at(i).entry).name).startsWith(needle) && items_.at(i).rect.isValid()) { select(i, Qt::NoModifier); return; }
        }
        return;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

// ---------------------------------------------------------------------------------------------------------------------
// rubber band (marquee): docs/fidelity/this-computer-page.md

void ExplorerComputerPage::armBand(const QPoint& vp, Qt::KeyboardModifiers mods, const QSet<QString>& before, const QString& current, const QString& anchor) {
    band_.armed = true;
    band_.active = false;
    band_.mods = mods;
    band_.anchor = toContent(vp);
    band_.press = band_.pointer = vp;
    band_.before = before;
    band_.currentBefore = current;
    band_.anchorBefore = anchor;
}

QRect ExplorerComputerPage::bandContentRect() const {
    const QPoint a = band_.anchor, b = toContent(band_.pointer);
    return QRect(QPoint(std::min(a.x(), b.x()), std::min(a.y(), b.y())), QPoint(std::max(a.x(), b.x()), std::max(a.y(), b.y())));
}

QRect ExplorerComputerPage::selectionBandRect() const { return band_.active ? toViewport(bandContentRect()) : QRect(); }

void ExplorerComputerPage::moveBand(const QPoint& vp) {
    band_.pointer = vp;
    if(!band_.active) {
        if((vp - band_.press).manhattanLength() < QApplication::startDragDistance()) return;   // still a click
        band_.active = true;
        QToolTip::hideText();
    }
    updateBandSelection();
    if(bandScrollStep().isNull()) bandScrollTimer_.stop();
    else if(!bandScrollTimer_.isActive()) bandScrollTimer_.start();
}

void ExplorerComputerPage::updateBandSelection() {
    const QRect band = bandContentRect();
    const QPoint pointer = toContent(band_.pointer);
    QSet<QString> selected;
    for(const Item& it : std::as_const(items_)) {
        if(!it.rect.isValid()) continue;   // collapsed group
        const QString id = entries_.at(it.entry).id;
        const bool inBand = it.rect.intersects(band), was = band_.before.contains(id);
        const bool on = (band_.mods & Qt::ControlModifier) ? was != inBand : (band_.mods & Qt::ShiftModifier) ? was || inBand : inBand;
        if(!on) continue;
        selected.insert(id);
        if(inBand && it.rect.contains(pointer)) currentId_ = anchorId_ = id;   // focus follows the pointer, as in the file views
    }
    // The pointer may never have entered a tile: F2 / Menu / Enter must not act on a drive the drag left out. (Ctrl keeps the focus on
    // a tile it has just deselected, as measured.)
    if(!(band_.mods & Qt::ControlModifier) && !selected.isEmpty() && !selected.contains(currentId_)) {
        for(const Item& it : std::as_const(items_)) {
            const QString id = entries_.at(it.entry).id;
            if(selected.contains(id)) { currentId_ = anchorId_ = id; break; }
        }
    }
    viewport()->update();
    if(selected != selection_) {
        selection_ = selected;
        notifyStatus();
    }
}

void ExplorerComputerPage::endBand() {
    bandScrollTimer_.stop();
    if(band_.active) viewport()->update();
    band_.armed = band_.active = false;
    band_.before.clear();
}

void ExplorerComputerPage::cancelBand() {
    QSet<QString> restored;
    for(const QString& id : visibleIds())
        if(band_.before.contains(id)) restored.insert(id);
    currentId_ = band_.currentBefore;
    anchorId_ = band_.anchorBefore;
    endBand();
    if(restored != selection_) {
        selection_ = restored;
        notifyStatus();
    }
}

QPoint ExplorerComputerPage::bandScrollStep() const {
    const auto axis = [](int pos, int low, int high, const QScrollBar* bar) {
        int step = 0;
        if(pos < low + kBandScrollMargin) step = -std::min(low + kBandScrollMargin - pos, kBandScrollMaxStep);
        else if(pos > high - kBandScrollMargin) step = std::min(pos - (high - kBandScrollMargin), kBandScrollMaxStep);
        const bool stuck = (step < 0 && bar->value() <= bar->minimum()) || (step > 0 && bar->value() >= bar->maximum());
        return stuck ? 0 : step;
    };
    return QPoint(axis(band_.pointer.x(), 0, viewport()->width() - 1, horizontalScrollBar()),
                  axis(band_.pointer.y(), mode_ == Mode::Details ? kDetailsHeaderBottom : 0, viewport()->height() - 1, verticalScrollBar()));
}

void ExplorerComputerPage::hideEvent(QHideEvent* event) {
    endBand();
    QAbstractScrollArea::hideEvent(event);
}

// The window binds Esc (clear the search), F2, Ctrl+C and Alt+Enter to its own actions (the file list has no rows here): on This PC
// F2, Ctrl+C and Alt+Enter are the page's, and so is Esc while the rectangle is being dragged.
bool ExplorerComputerPage::event(QEvent* event) {
    if(event->type() == QEvent::ShortcutOverride) {
        const auto* key = static_cast<QKeyEvent*>(event);
        const Qt::KeyboardModifiers mods = key->modifiers() & ~Qt::KeypadModifier;
        if((band_.active && key->key() == Qt::Key_Escape) || (key->key() == Qt::Key_F2 && mods == Qt::NoModifier)
           || (key->key() == Qt::Key_C && mods == Qt::ControlModifier)
           || ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && mods == Qt::AltModifier)) {
            event->accept();
            return true;
        }
    }
    return QAbstractScrollArea::event(event);
}

// ---------------------------------------------------------------------------------------------------------------------
// mouse

void ExplorerComputerPage::mousePressEvent(QMouseEvent* event) {
    if(event->button() == Qt::BackButton) { Q_EMIT backRequested(); event->accept(); return; }
    if(event->button() == Qt::ForwardButton) { Q_EMIT forwardRequested(); event->accept(); return; }
    if(band_.active && event->button() != Qt::LeftButton) { event->accept(); return; }   // another button during a drag changes nothing
    endBand();   // a left press while still armed / active: its release was lost
    setFocus(Qt::MouseFocusReason);
    const QPoint pos = event->position().toPoint();
    if(event->button() == Qt::LeftButton && dividerAt(pos) >= 0) {   // Wave 26: a column divider of the Details header
        colDrag_ = dividerAt(pos); dragStartX_ = pos.x(); dragStartW_ = colW_[colDrag_];
        event->accept();
        return;
    }
    if(event->button() == Qt::LeftButton && columnAt(pos) >= 0) {   // a title of Details
        if(arrowRect(columnAt(pos)).contains(pos)) { pressedArrow_ = columnAt(pos); event->accept(); return; }   // its arrow: no sort, no held colour
        setFilterFocus(-1);
        pressColumn(columnAt(pos));
        event->accept();
        return;
    }
    QString id;
    int group = -1;
    const HitKind kind = hit(pos, &id, &group);
    pressedItem_ = -1;
    if(event->button() == Qt::MiddleButton) {
        if(kind == HitKind::Tile) openEntry(id, OpenTarget::NewTab);
        event->accept();
        return;
    }
    if(event->button() == Qt::RightButton) {
        if(kind == HitKind::Tile) {
            const int i = indexOfId(entries_, visible_, id);
            if(!selection_.contains(id)) select(i, Qt::NoModifier);   // a right click inside the selection keeps it
            else { currentId_ = id; viewport()->update(); }
        } else if(kind == HitKind::None) {
            clearSelection();
        }
        event->accept();
        return;
    }
    if(event->button() != Qt::LeftButton) { QAbstractScrollArea::mousePressEvent(event); return; }
    const Qt::KeyboardModifiers selMods = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
    const QSet<QString> before = selection_;
    const QString currentBefore = currentId_, anchorBefore = anchorId_;
    if(kind == HitKind::Tile) {
        pressedItem_ = indexOfId(entries_, visible_, id);
        select(pressedItem_, selMods);
        // Details: as in the file views, a drag that starts on a row outside the Name column draws the rectangle
        if(mode_ == Mode::Details && toContent(pos).x() >= colRight(0)) armBand(pos, selMods, before, currentBefore, anchorBefore);
    } else if(kind == HitKind::Header) {
        // chevron zone (x < text origin): collapse/expand. Header text: selects the group's tiles. The ACTIONS are not measured.
        const QRect h = groupHeaderRect(group);
        const int hx = pos.x() - h.x();
        if(hx < kHeaderTextX - 2 + 0) {
            setGroupCollapsed(group, !groups_.at(group).collapsed);
        } else {
            selection_.clear();
            for(int idx : std::as_const(groups_.at(group).items)) selection_.insert(entries_.at(items_.at(idx).entry).id);
            viewport()->update();
            notifyStatus();
        }
    } else {
        if(!selMods) clearSelection();   // empty area: deselect, the focus ring stays on the current tile (measured: focus without selection)
        if(!(mode_ == Mode::Details && pos.y() < kDetailsHeaderBottom)) armBand(pos, selMods, before, currentBefore, anchorBefore);
    }
    event->accept();
}

void ExplorerComputerPage::mouseReleaseEvent(QMouseEvent* event) {
    if(colDrag_ >= 0) { colDrag_ = -1; event->accept(); return; }
    if(pressedArrow_ >= 0 && event->button() == Qt::LeftButton) {
        const int i = std::exchange(pressedArrow_, -1);
        if(columnAt(event->position().toPoint()) == i && arrowRect(i).contains(event->position().toPoint())) openColumnFilter(i);
        event->accept();
        return;
    }
    if(pressedColumn_ >= 0 && event->button() == Qt::LeftButton) {
        const int i = std::exchange(pressedColumn_, -1);
        const QPoint pos = event->position().toPoint();
        setHoverColumn(columnAt(pos));
        viewport()->update(columnCell(i));
        // the same title again turns the order around; another one starts ascending, as the titles of a folder do
        if(columnAt(pos) == i) setSort(Sort(i), sort_ == Sort(i) && order_ == Qt::AscendingOrder ? Qt::DescendingOrder : Qt::AscendingOrder);
        event->accept();
        return;
    }
    if(event->button() == Qt::LeftButton) {
        if(band_.active) { moveBand(event->position().toPoint()); endBand(); event->accept(); return; }
        band_.armed = false;
    }
    else if(band_.active) { event->accept(); return; }
    pressedItem_ = -1;
    QAbstractScrollArea::mouseReleaseEvent(event);
}

void ExplorerComputerPage::mouseDoubleClickEvent(QMouseEvent* event) {
    if(event->button() != Qt::LeftButton) { QAbstractScrollArea::mouseDoubleClickEvent(event); return; }
    if(const int d = dividerAt(event->position().toPoint()); d >= 0) { colDrag_ = -1; fitColumn(d); event->accept(); return; }
    if(const int i = columnAt(event->position().toPoint()); i >= 0) {   // the second click of two
        if(arrowRect(i).contains(event->position().toPoint())) pressedArrow_ = i;
        else pressColumn(i);
        event->accept();
        return;
    }
    QString id;
    int group = -1;
    const HitKind kind = hit(event->position().toPoint(), &id, &group);
    if(kind == HitKind::Tile) openEntry(id, OpenTarget::Here);
    else if(kind == HitKind::Header) setGroupCollapsed(group, !groups_.at(group).collapsed);   // not measured; mirrors the chevron
    else {   // the second press of a double click on the background can be dragged too
        const QPoint pos = event->position().toPoint();
        const Qt::KeyboardModifiers selMods = event->modifiers() & (Qt::ShiftModifier | Qt::ControlModifier);
        if(!(mode_ == Mode::Details && pos.y() < kDetailsHeaderBottom)) armBand(pos, selMods, selection_, currentId_, anchorId_);
    }
    event->accept();
}

void ExplorerComputerPage::mouseMoveEvent(QMouseEvent* event) {
    if(colDrag_ >= 0 && (event->buttons() & Qt::LeftButton)) {
        const int w = qBound(kColumnMin, dragStartW_ + event->position().toPoint().x() - dragStartX_, kColumnMax);
        if(w != colW_[colDrag_]) { colW_[colDrag_] = w; rebuild(); viewport()->update(); Q_EMIT columnsResized(); }
        event->accept();
        return;
    }
    if(band_.armed || band_.active) {
        if(event->buttons() & Qt::LeftButton) moveBand(event->position().toPoint());
        else endBand();   // the release was lost (grab taken by another window)
    }
    if(pressedColumn_ >= 0 && (event->buttons() & Qt::LeftButton)) { event->accept(); return; }   // while a title is held the pointer lights nothing else
    pressedColumn_ = -1;   // (the release was lost)
    setHoverColumn(band_.active ? -1 : columnAt(event->position().toPoint()));
    viewport()->setCursor(!band_.active && dividerAt(event->position().toPoint()) >= 0 ? Qt::SplitHCursor : Qt::ArrowCursor);
    QString id;
    int group = -1;
    const HitKind kind = hit(event->position().toPoint(), &id, &group);
    const QString newHover = kind == HitKind::Tile ? id : QString();
    const int newHeader = kind == HitKind::Header ? group : -1;
    if(newHover != hoverId_ || newHeader != hoverHeader_) {
        hoverId_ = newHover;
        hoverHeader_ = newHeader;
        viewport()->update();
        QToolTip::hideText();
    }
    QAbstractScrollArea::mouseMoveEvent(event);
}

void ExplorerComputerPage::leaveEvent(QEvent* event) {
    if(!hoverId_.isEmpty() || hoverHeader_ >= 0) { hoverId_.clear(); hoverHeader_ = -1; viewport()->update(); }
    QAbstractScrollArea::leaveEvent(event);
}

void ExplorerComputerPage::focusInEvent(QFocusEvent* e) {
    QAbstractScrollArea::focusInEvent(e);
    viewport()->update();   // the ring only exists once a tile is current (frame pc-page-dark-base: focused window, no ring)
}
void ExplorerComputerPage::focusOutEvent(QFocusEvent* e) { QAbstractScrollArea::focusOutEvent(e); endBand(); viewport()->update(); }

bool ExplorerComputerPage::viewportEvent(QEvent* event) {
    if(event->type() == QEvent::UngrabMouse) endBand();
    if(event->type() == QEvent::Leave) setHoverColumn(-1);
    if(band_.active && (event->type() == QEvent::ContextMenu || event->type() == QEvent::ToolTip)) { event->accept(); return true; }
    if(event->type() == QEvent::ToolTip) {
        auto* he = static_cast<QHelpEvent*>(event);
        QString id;
        int group;
        if(hit(he->pos(), &id, &group) == HitKind::Tile) {
            const QString tip = tileToolTip(id);   // only when the tile elides its text; the Windows tile showed none within 3,4 s
            if(!tip.isEmpty()) { QToolTip::showText(he->globalPos(), tip, viewport(), toViewport(items_.at(indexOfId(entries_, visible_, id)).rect)); return true; }
        }
        QToolTip::hideText();
        event->ignore();
        return true;
    }
    return QAbstractScrollArea::viewportEvent(event);
}

void ExplorerComputerPage::contextMenuEvent(QContextMenuEvent* event) {
    QString id;
    int group = -1;
    const HitKind kind = hit(event->pos(), &id, &group);
    const int i = kind == HitKind::Tile ? indexOfId(entries_, visible_, id) : -1;
    showMenuFor(i, event->globalPos(), event->reason() == QContextMenuEvent::Mouse && (event->modifiers() & Qt::ShiftModifier));
    event->accept();
}

// ---------------------------------------------------------------------------------------------------------------------
// open / menus

void ExplorerComputerPage::windowActivated() {
    if(active_ && source_) source_->viewed();
}

void ExplorerComputerPage::setActive(bool active) {
    if(active == active_) return;
    active_ = active;
    if(!active) {
        finishRename(false);
        ++openGeneration_;   // a mount that ends from now on belongs to a page nobody is looking at: it must not navigate nor complain
        viewport()->unsetCursor();
        endBand();
        if(filterPopup_) filterPopup_->hide();
        setFilterFocus(-1);
        if(!columnFilters_.isEmpty()) { columnFilters_.clear(); rebuild(); }   // coming back is another visit: nothing is filtered
    }
    if(source_) source_->setActive(active);
}

void ExplorerComputerPage::openEntry(const QString& id, OpenTarget target) {
    const int vi = indexOfId(entries_, visible_, id);
    if(vi < 0 || opening_.contains(id)) return;
    const ExplorerDriveEntry e = entries_.at(visible_.at(vi));
    lastError_.clear();
    if(e.mounted && !e.uri.isEmpty()) {
        Q_EMIT openRequested(e.uri, int(target));
        return;
    }
    if(!source_) return;
    opening_.insert(id);
    viewport()->setCursor(Qt::BusyCursor);
    QPointer<ExplorerComputerPage> self(this);
    const quint64 generation = openGeneration_;
    // the one place that mounts anything, and only because the user asked (double click, Enter, Open)
    source_->open(id, [self, id, target, generation](const QString& uri, const QString& error) {
        if(!self) return;
        self->opening_.remove(id);
        if(self->openGeneration_ != generation) return;   // the tab left the page meanwhile: no navigation, no dialog
        if(self->opening_.isEmpty()) self->viewport()->unsetCursor();
        if(uri.isEmpty()) {
            // an empty message = cancelled by the user or already shown by the mount operation (libfm opens its own dialog): stay silent
            self->lastError_ = error;
            if(!error.isEmpty()) Q_EMIT self->errorOccurred(error);
            return;
        }
        Q_EMIT self->openRequested(uri, int(target));
    });
}

// ---------------------------------------------------------------------------------------------------------------------
// painting

QIcon ExplorerComputerPage::iconForEntry(const ExplorerDriveEntry& e, bool* dimOut) {
    QStringList names;
    bool dim = false;
    switch(e.kind) {
    case ExplorerDriveEntry::Network:
        if(e.connected) names = {QStringLiteral("drive-network"), QStringLiteral("network")};
        else { names = {QStringLiteral("drive-network-disconnected"), QStringLiteral("drive-network"), QStringLiteral("network")}; }
        break;
    case ExplorerDriveEntry::Optical: names = {QStringLiteral("optical-drive"), QStringLiteral("drive")}; break;
    case ExplorerDriveEntry::Removable: names = {QStringLiteral("usb"), QStringLiteral("drive")}; break;
    case ExplorerDriveEntry::Fixed: names = e.system ? QStringList{QStringLiteral("drive-system"), QStringLiteral("drive")} : QStringList{QStringLiteral("drive")}; break;
    }
    QIcon icon;
    for(int i = 0; i < names.size() && icon.isNull(); ++i) {
        // the specific "disconnected" art is the one that carries the X; without it the connected art is dimmed
        icon = ExplorerIcons::icon(names.at(i));
        if(!icon.isNull() && !e.connected && e.kind == ExplorerDriveEntry::Network && i > 0) dim = true;
    }
    if(icon.isNull()) icon = QIcon::fromTheme(QStringLiteral("drive-harddisk"));
    if(dimOut) *dimOut = dim;
    return icon;
}

void ExplorerComputerPage::drawIcon(QPainter& p, const ExplorerDriveEntry& e, const QRect& box) {
    bool dim = false;
    const QIcon icon = iconForEntry(e, &dim);
    const qreal dpr = devicePixelRatioF();
    const QPixmap pm = icon.pixmap(box.size(), dpr);
    if(pm.isNull()) return;
    p.save();
    if(dim) p.setOpacity(0.5);
    const QSizeF logical = pm.deviceIndependentSize();
    p.drawPixmap(QPointF(box.x() + (box.width() - logical.width()) / 2.0, box.y() + (box.height() - logical.height()) / 2.0), pm);
    p.restore();
}

void ExplorerComputerPage::drawBar(QPainter& p, const QRect& r, double fraction, bool critical, const Tokens& t) {
    p.fillRect(r, t.barBorder);
    const QRect inner = r.adjusted(1, 1, -1, -1);
    p.fillRect(inner, t.barTrack);
    const int w = int(std::lround(inner.width() * fraction));
    if(w > 0) p.fillRect(QRect(inner.x(), inner.y(), std::min(w, inner.width()), inner.height()), critical ? t.barCritical : t.barFill);
}

void ExplorerComputerPage::drawStateBackground(QPainter& p, const Item& it, const QRect& r, const Tokens& t, bool ring) {
    const QString id = entries_.at(it.entry).id;
    const bool selected = selection_.contains(id);
    const bool hover = hoverId_ == id;
    if(selected) {
        const bool current = currentId_ == id;
        p.fillRect(r, current ? t.selFill : t.otherSelFill);   // measured: selected = selected + hover
        p.setPen(current ? t.selBorder : t.otherSelBorder);
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(r.x() + 0.5, r.y() + 0.5, r.width() - 1, r.height() - 1));
    } else if(hover) {
        p.fillRect(r, t.hover);                         // measured: fill, no border
    }
    if(!selected && ring && hasFocus() && currentId_ == id) {   // measured: focus without selection = 1 px rectangle, no fill
        p.setPen(t.ring);
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(r.x() + 0.5, r.y() + 0.5, r.width() - 1, r.height() - 1));
    }
}

void ExplorerComputerPage::paintTile(QPainter& p, const Item& it, const QRect& r, const Tokens& t) {
    const auto& e = entries_.at(it.entry);
    drawStateBackground(p, it, r, t, true);
    drawIcon(p, e, QRect(r.x() + kIconX, r.y() + kIconY, kIconBox, kIconBox));
    const int textW = kTileW - kTextX - kTextRight - 2;   // 2 px of slack: hinted advances differ from the metrics at fractional DPR
    const QFont f = textFont();
    const QFontMetrics fm(f, viewport());
    p.setFont(f);
    const int x = r.x() + kTextX;
    p.setPen(t.text);
    if(e.id != editingId_) p.drawText(QPoint(x, r.y() + it.baseName), fm.elidedText(e.name, Qt::ElideRight, textW));
    if(it.baseLabel >= 0 && !e.label.isEmpty()) p.drawText(QPoint(x, r.y() + it.baseLabel), fm.elidedText(e.label, Qt::ElideRight, textW));
    if(it.hasBar) drawBar(p, QRect(x, r.y() + kBarY, kBarW, kBarH), it.fraction, it.fraction >= 0.9, t);
    if(it.baseSpace >= 0) {
        p.setPen(t.secondary);
        p.drawText(QPoint(x, r.y() + it.baseSpace), fm.elidedText(explorerComputerSpaceText(e.free, e.total), Qt::ElideRight, textW));
    }
}

void ExplorerComputerPage::paintIconCell(QPainter& p, const Item& it, const QRect& r, const Tokens& t) {
    const auto& e = entries_.at(it.entry);
    drawStateBackground(p, it, r, t, true);
    const QPoint d = r.topLeft() - it.rect.topLeft();
    drawIcon(p, e, it.icon.translated(d));
    const QRect tr_ = it.text.translated(d);
    const QFont f = textFont();
    const QFontMetrics fm(f, viewport());
    p.setFont(f);
    p.setPen(t.text);
    const QStringList lines = iconLabelLines(e.label.isEmpty() ? e.name : e.name + QLatin1Char(' ') + e.label, tr_.width(), fm);
    int y = tr_.y();
    if(e.id == editingId_) return;   // the rename editor stands where the label is
    for(const QString& l : lines) {
        p.drawText(QRect(tr_.x(), y, tr_.width(), 15), Qt::AlignHCenter | Qt::AlignVCenter, l);
        y += 15;
    }
}

void ExplorerComputerPage::paintSingleLine(QPainter& p, const Item& it, const QRect& r, const Tokens& t) {
    const auto& e = entries_.at(it.entry);
    drawStateBackground(p, it, r, t, true);
    const QPoint d = r.topLeft() - it.rect.topLeft();
    drawIcon(p, e, it.icon.translated(d));
    const QRect tr_ = it.text.translated(d);
    const QFont f = textFont();
    const QFontMetrics fm(f, viewport());
    p.setFont(f);
    p.setPen(t.text);
    const QString s = e.label.isEmpty() ? e.name : e.name + QLatin1Char(' ') + e.label;
    if(e.id != editingId_) p.drawText(QRect(tr_.x(), tr_.y(), tr_.width(), tr_.height()), Qt::AlignVCenter | Qt::AlignLeft, fm.elidedText(s, Qt::ElideRight, tr_.width()));
}

void ExplorerComputerPage::paintContentRow(QPainter& p, const Item& it, const QRect& r, const Tokens& t) {
    const auto& e = entries_.at(it.entry);
    drawStateBackground(p, it, r, t, true);
    const QPoint d = r.topLeft() - it.rect.topLeft();
    drawIcon(p, e, it.icon.translated(d));
    QFont big = textFont();
    big.setPixelSize(kHeaderPx);
    const QFontMetrics fb(big, viewport());
    const QFontMetrics fm(textFont(), viewport());
    p.setFont(big);
    p.setPen(t.text);
    const int x = r.x() + 73;
    const QString name = e.label.isEmpty() ? e.name : e.name + QLatin1Char(' ') + e.label;
    if(e.id != editingId_) p.drawText(QPoint(x, r.y() + (it.hasBar ? 21 : 20)), fb.elidedText(name, Qt::ElideRight, 588));
    if(it.hasBar) drawBar(p, it.bar.translated(d), it.fraction, it.fraction >= 0.9, t);
    p.setFont(textFont());
    p.setPen(t.secondary);
    const int cx = r.x() + 687;
    if(!e.fsType.isEmpty()) p.drawText(QPoint(cx, r.y() + 22), e.fsType);
    const QString space = explorerComputerSpaceText(e.free, e.total);
    if(!space.isEmpty()) p.drawText(QPoint(cx, r.y() + 39), fm.elidedText(space, Qt::ElideRight, 180));
}

void ExplorerComputerPage::paintDetailsRow(QPainter& p, const Item& it, const QRect& r, const Tokens& t) {
    const auto& e = entries_.at(it.entry);
    drawStateBackground(p, it, r, t, true);
    const QPoint d = r.topLeft() - it.rect.topLeft();
    drawIcon(p, e, it.icon.translated(d));
    const QFont f = textFont();
    const QFontMetrics fm(f, viewport());
    p.setFont(f);
    const int base = r.y() + (r.height() + fm.ascent() - fm.descent()) / 2;
    const int cx = r.x() - kLeftMargin;   // content x of this row's frame
    p.setPen(t.text);
    const QString name = e.label.isEmpty() ? e.name : e.name + QLatin1Char(' ') + e.label;
    const QRect nameRect = it.text.translated(d);
    if(e.id != editingId_) p.drawText(QPoint(nameRect.x(), base), fm.elidedText(name, Qt::ElideRight, nameRect.width()));
    p.drawText(QPoint(cx + colRight(0) + 7, base), fm.elidedText(e.typeText(), Qt::ElideRight, colW_[1] - 14));
    if(hasCapacity(e)) {
        const QString total = explorerComputerSizeText(e.total), free = explorerComputerSizeText(e.free);
        p.drawText(QPoint(cx + colRight(2) - 8 - fm.horizontalAdvance(total), base), total);
        p.drawText(QPoint(cx + colRight(3) - 8 - fm.horizontalAdvance(free), base), free);
    }
}

void ExplorerComputerPage::paintColumnHeader(QPainter& p, const QRect& r, const Tokens& t) {
    p.fillRect(r, t.bg);
    const QFont f = textFont();
    p.setFont(f);
    p.setPen(t.columnText);
    const int hs = horizontalScrollBar()->value();
    const struct { int left; int right; const char* title; } cols[] = {
        {kLeftMargin, colRight(0), QT_TR_NOOP("Nome")}, {colRight(0), colRight(1), QT_TR_NOOP("Tipo")}, {colRight(1), colRight(2), QT_TR_NOOP("Tamanho Total")}, {colRight(2), colRight(3), QT_TR_NOOP("Espaço livre")}};
    for(const auto& c : cols) p.fillRect(QRect(c.right - hs, r.y(), 1, kColumnTitleHeight), t.divider);
    if(hoverColumn_ >= 0) explorerPaintHeaderPlate(&p, columnCell(hoverColumn_), hoverColumn_ == pressedColumn_, dark());
    for(int i = 0; i < 4; ++i) {
        const auto& c = cols[i];
        const int left = c.left - hs + (c.left == kLeftMargin ? 16 : 7);
        int room = kColumnMax;
        const bool filtered = columnFilters_.contains(i), focus = filterFocus_ == i, hover = hoverColumn_ == i;
        if(hover || focus || filtered) {   // the arrow of the filter
            const bool held = pressedColumn_ == i;
            if(focus && !held) explorerPaintFilterFocus(&p, columnCell(i), dark());
            explorerPaintFilterArrow(&p, columnCell(i), false, hover, held, focus, filtered, dark());
            room = qMax(0, columnCell(i).right() - ExplorerColumnFilterHeader::kArrowWidth - 2 - left);
        }
        p.setFont(f);
        p.setPen(t.columnText);   // as high as the titles of a folder (tst_headerhover compares them)
        p.drawText(QRect(left, r.y(), room, kColumnTitleHeight), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                   room == kColumnMax ? tr(c.title) : p.fontMetrics().elidedText(tr(c.title), Qt::ElideRight, room));
    }
    // sort arrow of the active column, centred at the top edge like the Win32 header (UNMEASURED beyond the Name column)
    const int idx = sort_ == Sort::Name ? 0 : sort_ == Sort::Type ? 1 : sort_ == Sort::TotalSize ? 2 : 3;
    const int cx = ((idx > 0 ? cols[idx].left : kFirstTitleInset) + cols[idx].right) / 2 - hs;
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(t.chevron, 1.0));
    const bool asc = order_ == Qt::AscendingOrder;
    const QPointF a(cx - 3.5, asc ? r.y() + 4.5 : r.y() + 0.5), b(cx, asc ? r.y() + 0.5 : r.y() + 4.5), c2(cx + 3.5, asc ? r.y() + 4.5 : r.y() + 0.5);
    p.drawPolyline(QPolygonF({a, b, c2}));
    p.setRenderHint(QPainter::Antialiasing, false);
}

void ExplorerComputerPage::paintHeader(QPainter& p, const Group& g, const QRect& r, const Tokens& t, bool hovered) {
    if(hovered) p.fillRect(r, t.headerHover);   // measured: the fill covers the whole header row
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(t.chevron, 1.0, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    const qreal cx = r.x() + kChevronX, cy = r.y() + kChevronY;
    if(!g.collapsed) {   // expanded: chevron pointing down, 11x6 at (6,10) from the header's corner (measured)
        p.drawPolyline(QPolygonF({QPointF(cx + 0.5, cy + 0.5), QPointF(cx + 5.5, cy + 5.5), QPointF(cx + 10.5, cy + 0.5)}));
    } else {             // collapsed: pointing right (UNMEASURED: not captured)
        p.drawPolyline(QPolygonF({QPointF(cx + 3.5, cy - 2.5), QPointF(cx + 8.5, cy + 2.5), QPointF(cx + 3.5, cy + 7.5)}));
    }
    p.restore();
    p.setFont(headerFont());
    p.setPen(t.header);
    p.drawText(QPoint(r.x() + kHeaderTextX, r.y() + kHeaderBaseline), g.title);
}

void ExplorerComputerPage::paintEvent(QPaintEvent* event) {
    const Tokens t(dark());
    QPainter p(viewport());
    if(mode_ == Mode::Details && event->rect().bottom() < kDetailsHeaderBottom) {   // only titles changed: the drives below are not drawn again
        p.setRenderHint(QPainter::TextAntialiasing, true);
        paintColumnHeader(p, QRect(0, 0, viewport()->width(), kDetailsHeaderBottom), t);
        return;
    }
    p.fillRect(viewport()->rect(), t.bg);
    const int hs = horizontalScrollBar()->value(), vs = verticalScrollBar()->value();
    p.setRenderHint(QPainter::TextAntialiasing, true);
    for(int gi = 0; gi < groups_.size(); ++gi) {
        const Group& g = groups_.at(gi);
        if(g.shown) paintHeader(p, g, toViewport(g.header), t, hoverHeader_ == gi);
        if(g.shown && g.collapsed) continue;
        for(int idx : g.items) {
            const Item& it = items_.at(idx);
            if(!it.rect.isValid()) continue;
            const QRect r = it.rect.translated(-hs, -vs);
            if(!r.intersects(viewport()->rect())) continue;
            switch(mode_) {
            case Mode::Tiles: paintTile(p, it, r, t); break;
            case Mode::ExtraLarge: case Mode::Large: case Mode::Medium: paintIconCell(p, it, r, t); break;
            case Mode::Small: case Mode::List: paintSingleLine(p, it, r, t); break;
            case Mode::Details: paintDetailsRow(p, it, r, t); break;
            case Mode::Content: paintContentRow(p, it, r, t); break;
            }
        }
    }
    if(band_.active) explorerPaintRubberBand(&p, selectionBandRect());   // under the Details column header
    if(mode_ == Mode::Details) paintColumnHeader(p, QRect(0, 6 - 6, viewport()->width(), 25 + 6), t);
    if(items_.isEmpty()) {   // empty state / nothing matches the filter (Windows wording, NOT measured)
        p.setFont(textFont());
        p.setPen(t.secondary);
        p.drawText(QRect(0, kTopMargin + 24, viewport()->width(), 24), Qt::AlignHCenter | Qt::AlignTop,
                   filter_.trimmed().isEmpty() ? tr("Esta pasta está vazia.") : tr("Nenhum item corresponde à sua pesquisa."));
    }
}

}  // namespace PCManFM
