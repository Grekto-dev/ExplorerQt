// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorercolumnfilter.h"
#include "explorercontent.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
#include <QTreeView>
#include <QWheelEvent>

namespace PCManFM {
// ---- the groups -----------------------------------------------------------------------------------------------------------------------------
namespace ExplorerFilterRules {

Calendar Calendar::at(const QDateTime& now, Qt::DayOfWeek firstDayOfWeek) {
    const QDate d = now.date();
    const auto start = [](const QDate& day) { return day.startOfDay().toSecsSinceEpoch(); };
    Calendar c;
    c.afterTomorrow = start(d.addDays(2));
    c.tomorrow = start(d.addDays(1));
    c.today = start(d);
    c.yesterday = start(d.addDays(-1));
    const QDate week = d.addDays(-((d.dayOfWeek() - int(firstDayOfWeek) + 7) % 7));
    c.week = start(week);
    c.lastWeek = start(week.addDays(-7));
    const QDate month(d.year(), d.month(), 1);
    c.month = start(month);
    c.lastMonth = start(month.addMonths(-1));
    c.year = start(QDate(d.year(), 1, 1));
    return c;
}

ExplorerFilterGroup nameGroup(const QString& displayName, bool label) {
    struct Range { char first, last; const char* key; };
    static constexpr Range ranges[] = {{'0', '9', "n09"}, {'a', 'e', "ae"}, {'f', 'l', "fl"}, {'m', 'r', "mr"}, {'s', 'z', "sz"}};   // measured
    QChar c = displayName.isEmpty() ? QChar() : displayName.at(0);
    if(c.unicode() > 127) {   // an accented letter counts as its base letter (measured: Æ with A, Ø with O)
        switch(c.toLower().unicode()) {
        case 0x00e6: c = QLatin1Char('a'); break;   // æ
        case 0x00f8: case 0x0153: c = QLatin1Char('o'); break;   // ø, œ
        case 0x00f0: case 0x0111: c = QLatin1Char('d'); break;   // ð, đ (NOT MEASURED, as below)
        case 0x0142: c = QLatin1Char('l'); break;   // ł
        case 0x00df: c = QLatin1Char('s'); break;   // ß
        default:
            if(const QString parts = c.decomposition(); !parts.isEmpty()) c = parts.at(0);
        }
    }
    const char l = c.unicode() < 128 ? char(c.toLower().unicode()) : 0;
    int order = 0;
    for(const Range& r : ranges) {
        if(l >= r.first && l <= r.last)
            return {QString::fromLatin1(r.key), !label ? QString() : QString(QLatin1Char(r.first)).toUpper() + QStringLiteral(" \u2013 ") + QString(QLatin1Char(r.last)).toUpper(), order};
        ++order;
    }
    return {QStringLiteral("other"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Outros") : QString(), order};
}

ExplorerFilterGroup sizeGroup(quint64 bytes, bool label) {
    constexpr quint64 KB = 1024, MB = KB * 1024, GB = MB * 1024;
    if(bytes == 0) return {QStringLiteral("empty"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Vazio (0 KB)") : QString(), 0};
    if(bytes <= 16 * KB) return {QStringLiteral("tiny"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Minúsculo (0 a 16 KB)") : QString(), 1};
    if(bytes <= MB) return {QStringLiteral("small"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Pequeno (16 KB a 1 MB)") : QString(), 2};
    if(bytes <= 128 * MB) return {QStringLiteral("medium"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Médio (1 a 128 MB)") : QString(), 3};
    if(bytes <= GB) return {QStringLiteral("large"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Grande (128 MB a 1 GB)") : QString(), 4};
    if(bytes <= 4 * GB) return {QStringLiteral("huge"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Enorme (1 a 4 GB)") : QString(), 5};
    return {QStringLiteral("giant"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Gigante (superior a 4 GB)") : QString(), 6};
}

ExplorerFilterGroup unspecifiedGroup(bool label) { return {QStringLiteral("unspecified"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Não Especificado") : QString(), 100}; }

ExplorerFilterGroup dateGroup(qint64 secs, const Calendar& c, bool label) {
    if(secs <= 0) return unspecifiedGroup(label);
    // the names and the order (oldest first) are the list's on the reference; last year and before are all "a long time ago"
    if(secs >= c.afterTomorrow) return {QStringLiteral("future"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Alguma data futura") : QString(), 9};
    if(secs >= c.tomorrow) return {QStringLiteral("tomorrow"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Amanhã") : QString(), 8};
    if(secs >= c.today) return {QStringLiteral("today"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Hoje") : QString(), 7};
    if(secs >= c.yesterday) return {QStringLiteral("yesterday"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Ontem") : QString(), 6};
    if(secs >= c.week) return {QStringLiteral("week"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Anteriormente nesta semana") : QString(), 5};
    if(secs >= c.lastWeek) return {QStringLiteral("lastweek"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Semana passada") : QString(), 4};
    if(secs >= c.month) return {QStringLiteral("month"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Anteriormente neste mês") : QString(), 3};
    if(secs >= c.lastMonth) return {QStringLiteral("lastmonth"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Último mês") : QString(), 2};
    if(secs >= c.year) return {QStringLiteral("year"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Anteriormente neste ano") : QString(), 1};
    return {QStringLiteral("older"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Há muito tempo") : QString(), 0};
}

ExplorerFilterGroup textGroup(const QString& text, bool label) {
    if(text.isEmpty()) return unspecifiedGroup(label);
    return {text, text, 0};
}

} // namespace ExplorerFilterRules

// ---- the list -------------------------------------------------------------------------------------------------------------------------------
namespace {
// Measured on the Windows 11 VM at 100 % (p21-notes/vm/shots/hdr/*-menu-*.png), logical px from the outer corner of the list:
// border 1, rows of 25, check box 13x13 at x 9, plate of the current row from x 33 to width-4 (21 high), picture at x 40, text at x 61;
// width = widest text + 136.
constexpr int kRowH = 25, kBorder = 1, kCheckX = 9, kCheck = 13, kPlateX = 33, kPlateRight = 3, kPlateH = 21, kIconX = 40, kIconW = 15, kTextX = 61, kExtraW = 136;
constexpr int kMaxW = 520, kMaxRows = 16, kBarW = 16;

// The picture of a group: a small stack of cards in the accent colour (our own drawing).
void paintGroupPicture(QPainter& p, const QRectF& box) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x1a, 0x8c, 0xd8));
    p.drawRoundedRect(QRectF(box.x() + 3, box.y(), 11, 12), 2, 2);
    p.setBrush(QColor(0xc7, 0xe3, 0xfa));
    p.drawRoundedRect(QRectF(box.x(), box.y() + 2, 12, 13), 2, 2);
    p.setBrush(QColor(0x4c, 0xc2, 0xff));
    p.drawRoundedRect(QRectF(box.x() + 1, box.y() + 3, 10, 11), 1.5, 1.5);
    p.restore();
}
}

ExplorerColumnFilterPopup::ExplorerColumnFilterPopup(QWidget* parent) : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint) {
    setObjectName(QStringLiteral("explorerColumnFilterPopup"));
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    bar_ = new QScrollBar(Qt::Vertical, this);
    bar_->setStyleSheet(explorerScrollBarStyleSheet(false));
    bar_->hide();
    connect(bar_, &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
    setAccessibleName(QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Filtrar coluna"));
}

void ExplorerColumnFilterPopup::setRows(const QVector<Row>& rows) {
    rows_ = rows;
    current_ = rows_.isEmpty() ? -1 : 0;
    update();
}

int ExplorerColumnFilterPopup::visibleRows() const { return qMax(1, (height() - 2 * kBorder) / kRowH); }

QRect ExplorerColumnFilterPopup::rowRect(int row) const {
    const int place = row - bar_->value();
    if(row < 0 || row >= rows_.size() || place < 0 || place >= visibleRows()) return QRect();
    const int w = width() - 2 * kBorder - (bar_->isHidden() ? 0 : kBarW);
    return QRect(kBorder + (isRightToLeft() && !bar_->isHidden() ? kBarW : 0), kBorder + place * kRowH, w, kRowH);
}

QRect ExplorerColumnFilterPopup::checkRect(int row) const {
    const QRect r = rowRect(row);
    if(!r.isValid()) return QRect();
    return QStyle::visualRect(layoutDirection(), r, QRect(r.x() + kCheckX - kBorder, r.y() + (kRowH - kCheck) / 2, kCheck, kCheck));
}

void ExplorerColumnFilterPopup::popupAt(const QPoint& corner, int headerHeight, const QRect& anchor) {
    anchor_ = anchor;
    byKeyboard_ = false;
    pressed_ = -1;
    const QScreen* screen = QGuiApplication::screenAt(corner);
    if(!screen) screen = this->screen();
    const QRect avail = screen->availableGeometry();
    const QFontMetrics fm(font());
    int text = 0;
    for(const Row& r : std::as_const(rows_)) {
        text = qMax(text, fm.horizontalAdvance(r.label));
        if(text + kExtraW >= kMaxW) break;
    }
    const int wanted = qMin<int>(rows_.size(), kMaxRows);
    int below = (avail.bottom() + 1 - corner.y() - 2 * kBorder) / kRowH;
    const int above = (corner.y() - headerHeight - avail.top() - 2 * kBorder) / kRowH;
    const bool up = below < qMin(wanted, 4) && above > below;
    const int shown = qBound(1, up ? above : below, qMax(1, wanted));
    const bool scrolls = shown < rows_.size();
    const int w = qMin(qMin(text + kExtraW + (scrolls ? kBarW : 0), kMaxW), avail.width());
    const int h = shown * kRowH + 2 * kBorder;
    int x = isRightToLeft() ? corner.x() - w : corner.x();
    x = qBound(avail.left(), x, avail.right() + 1 - w);
    const int y = up ? corner.y() - headerHeight - h : corner.y();
    setGeometry(x, y, w, h);
    bar_->setVisible(scrolls);
    bar_->setRange(0, qMax<int>(0, rows_.size() - shown));
    bar_->setPageStep(shown);
    bar_->setValue(0);
    bar_->setGeometry(isRightToLeft() ? kBorder : w - kBorder - kBarW, kBorder, kBarW, h - 2 * kBorder);
    show();
    setFocus(Qt::PopupFocusReason);
}

void ExplorerColumnFilterPopup::toggle(int row) {
    if(row < 0 || row >= rows_.size()) return;
    rows_[row].checked = !rows_[row].checked;
    update();
    const Row r = rows_.at(row);
    Q_EMIT toggled(r.key, r.checked);
}

int ExplorerColumnFilterPopup::rowAt(const QPoint& pos) const {
    if(!rect().contains(pos) || pos.y() < kBorder) return -1;
    const int row = bar_->value() + (pos.y() - kBorder) / kRowH;
    return rowRect(row).contains(pos) ? row : -1;
}

void ExplorerColumnFilterPopup::setCurrent(int row) {
    if(row == current_) return;
    current_ = row;
    update();
}

void ExplorerColumnFilterPopup::ensureVisible(int row) {
    if(row < bar_->value()) bar_->setValue(row);
    else if(row >= bar_->value() + visibleRows()) bar_->setValue(row - visibleRows() + 1);
}

void ExplorerColumnFilterPopup::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(0x64, 0x64, 0x64));                        // the border
    p.fillRect(rect().adjusted(1, 1, -1, -1), QColor(0xf9, 0xf9, 0xf9));   // white in the dark theme too
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const Qt::LayoutDirection dir = layoutDirection();
    const int last = qMin<int>(rows_.size(), bar_->value() + visibleRows());
    for(int i = bar_->value(); i < last; ++i) {
        const Row& row = rows_.at(i);
        const QRect r = rowRect(i);
        const int left = r.x() - kBorder;   // positions below are from the outer corner
        const auto at = [&](int x, int y, int w, int h) { return QStyle::visualRect(dir, r, QRect(left + x, r.y() + y, w, h)); };
        const int plateW = r.width() + 2 * kBorder - kPlateX - kPlateRight;
        p.setRenderHint(QPainter::Antialiasing, true);
        if(i == current_) {
            p.setPen(QPen(QColor(0x00, 0x78, 0xd4), 1));
            p.setBrush(QColor(0xc7, 0xe3, 0xfa));
            p.drawRoundedRect(QRectF(at(kPlateX, (kRowH - kPlateH) / 2, plateW, kPlateH)).adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
        }
        const QRectF box = QRectF(checkRect(i)).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(row.checked ? QColor(0x00, 0x5f, 0xb8) : QColor(0x62, 0x62, 0x62), 1));
        p.setBrush(row.checked ? QColor(0x00, 0x5f, 0xb8) : QColor(0xf3, 0xf3, 0xf3));
        p.drawRoundedRect(box, 3, 3);
        if(row.checked) {
            p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({box.topLeft() + QPointF(2.5, 6), box.topLeft() + QPointF(4.8, 8.3), box.topLeft() + QPointF(9.3, 3.6)}));
        }
        paintGroupPicture(p, QRectF(at(kIconX, (kRowH - kIconW) / 2, kIconW, kIconW)));
        p.setPen(QColor(0x10, 0x10, 0x10));
        const QRect textRect = at(kTextX, 0, qMax(0, r.width() + 2 * kBorder - kTextX - 8), kRowH);
        p.drawText(textRect, int(QStyle::visualAlignment(dir, Qt::AlignLeft | Qt::AlignVCenter)) | Qt::TextSingleLine,
                   fontMetrics().elidedText(row.label, Qt::ElideRight, textRect.width()));
    }
}

void ExplorerColumnFilterPopup::mouseMoveEvent(QMouseEvent* e) {
    const int row = rowAt(e->position().toPoint());
    if(row >= 0) setCurrent(row);
}

void ExplorerColumnFilterPopup::mousePressEvent(QMouseEvent* e) {
    const QPoint pos = e->position().toPoint();
    if(!rect().contains(pos)) {
        // a press on the arrow that opened the list closes it, and only that
        setAttribute(Qt::WA_NoMouseReplay, anchor_.contains(e->globalPosition().toPoint()));
        hide();
        return;
    }
    pressed_ = e->button() == Qt::LeftButton ? rowAt(pos) : -1;
}

void ExplorerColumnFilterPopup::mouseReleaseEvent(QMouseEvent* e) {
    const int row = e->button() == Qt::LeftButton ? rowAt(e->position().toPoint()) : -1;
    if(row >= 0 && row == pressed_) toggle(row);
    pressed_ = -1;
}

void ExplorerColumnFilterPopup::wheelEvent(QWheelEvent* e) {
    e->accept();
    if(bar_->isHidden()) return;
    wheelRest_ += e->angleDelta().y();
    const int steps = wheelRest_ / 120;
    wheelRest_ -= steps * 120;
    if(steps != 0) {
        bar_->setValue(bar_->value() - steps * 3);
        setCurrent(rowAt(e->position().toPoint()));
    }
}

void ExplorerColumnFilterPopup::keyPressEvent(QKeyEvent* e) {
    const int n = int(rows_.size());
    int to = current_;
    switch(e->key()) {
    case Qt::Key_Escape: byKeyboard_ = true; hide(); return;
    case Qt::Key_Down: to = current_ + 1; break;
    case Qt::Key_Up: to = current_ - 1; break;
    case Qt::Key_PageDown: to = current_ + visibleRows(); break;
    case Qt::Key_PageUp: to = current_ - visibleRows(); break;
    case Qt::Key_Home: to = 0; break;
    case Qt::Key_End: to = n - 1; break;
    case Qt::Key_Space: case Qt::Key_Return: case Qt::Key_Enter:
        if(!e->isAutoRepeat()) toggle(current_);
        return;
    default: return;
    }
    if(n == 0) return;
    to = qBound(0, to, n - 1);
    ensureVisible(to);
    setCurrent(to);
}

void ExplorerColumnFilterPopup::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    Q_EMIT closed(byKeyboard_);
}

// ---- the arrows of a header -----------------------------------------------------------------------------------------------------------------
namespace {
constexpr char kHeaderFilter[] = "explorerColumnFilterHeader";
}

ExplorerColumnFilterHeader::ExplorerColumnFilterHeader(QTreeView* tree) : QObject(tree->header()), tree_(tree), header_(tree->header()) {
    setObjectName(QString::fromLatin1(kHeaderFilter));
    header_->viewport()->installEventFilter(this);
    watchProxy();
}

void ExplorerColumnFilterHeader::install(QTreeView* tree) {
    if(tree && !of(tree->header())) new ExplorerColumnFilterHeader(tree);
}

ExplorerColumnFilterHeader* ExplorerColumnFilterHeader::of(const QHeaderView* header) {
    return header ? header->findChild<ExplorerColumnFilterHeader*>(Qt::FindDirectChildrenOnly) : nullptr;
}

ExplorerFolderProxy* ExplorerColumnFilterHeader::proxy() const { return qobject_cast<ExplorerFolderProxy*>(header_->model()); }

// The model of a tree can be set after the tree was dressed: the connections follow the one the header shows.
void ExplorerColumnFilterHeader::watchProxy() {
    ExplorerFolderProxy* now = proxy();
    if(now == watched_) return;
    if(watched_) watched_->disconnect(this);
    watched_ = now;
    if(!now) return;
    connect(now, &ExplorerFolderProxy::columnFilterAboutToChange, this, &ExplorerColumnFilterHeader::saveSelection);
    connect(now, &ExplorerFolderProxy::columnFilterChanged, this, &ExplorerColumnFilterHeader::restoreSelection);
    connect(now, &QAbstractItemModel::modelAboutToBeReset, this, [this] {   // another folder
        if(popup_) popup_->hide();
        setFocusSection(-1);
    });
}

bool ExplorerColumnFilterHeader::hasArrow(int section) const {
    const ExplorerFolderProxy* p = proxy();
    return p && section >= 0 && !header_->isSectionHidden(section) && header_->sectionSize(section) > kArrowWidth + 4 && p->isFilterColumn(section);
}

QRect ExplorerColumnFilterHeader::cellRect(int section) const {
    return QRect(header_->sectionViewportPosition(section), 0, header_->sectionSize(section), header_->viewport()->height());
}

QRect ExplorerColumnFilterHeader::arrowRect(int section) const {
    if(!hasArrow(section)) return QRect();
    const QRect cell = cellRect(section);
    // the last pixels stay with the divider: that is where Qt starts a resize
    const int grip = header_->style()->pixelMetric(QStyle::PM_HeaderGripMargin, nullptr, header_);
    const int x = header_->isRightToLeft() ? cell.left() + grip : cell.right() + 1 - kArrowWidth;
    return QRect(x, cell.top(), kArrowWidth - grip, cell.height());
}

int ExplorerColumnFilterHeader::arrowAt(const QPoint& pos) const {
    const int section = header_->logicalIndexAt(pos);
    return section >= 0 && arrowRect(section).contains(pos) ? section : -1;
}

void ExplorerColumnFilterHeader::setFocusSection(int section) {
    if(section == focus_) return;
    focus_ = section;
    header_->viewport()->update();
    if(QWidget* margin = tree_->parentWidget() ? tree_->parentWidget()->findChild<QWidget*>(QStringLiteral("explorerHeaderMargin"), Qt::FindDirectChildrenOnly) : nullptr) margin->update();
}

void ExplorerColumnFilterHeader::open(int section) {
    watchProxy();
    ExplorerFolderProxy* model = proxy();
    if(!model || !hasArrow(section)) return;
    const QVector<ExplorerFilterGroup> groups = model->columnFilterGroups(section);
    if(groups.isEmpty()) return;   // an empty folder: there is nothing to check
    const QSet<QString> checked = model->columnFilter(section);
    QVector<ExplorerColumnFilterPopup::Row> rows;
    rows.reserve(groups.size());
    for(const ExplorerFilterGroup& g : groups) rows.append({g.key, g.label, checked.contains(g.key)});
    if(popup_) popup_->deleteLater();
    auto* popup = new ExplorerColumnFilterPopup(header_);
    popup_ = popup;
    popup->setLayoutDirection(header_->layoutDirection());
    popup->setFont(header_->font());
    popup->setRows(rows);
    connect(popup, &ExplorerColumnFilterPopup::toggled, this, [this, section](const QString& key, bool on) {
        if(ExplorerFolderProxy* m = proxy()) {
            QSet<QString> keys = m->columnFilter(section);
            if(on) keys.insert(key);
            else keys.remove(key);
            m->setColumnFilter(section, keys);
        }
    });
    connect(popup, &ExplorerColumnFilterPopup::closed, this, [this, popup](bool byKeyboard) {
        if(popup != popup_) return;
        if(!byKeyboard) setFocusSection(-1);
        tree_->setFocus(Qt::PopupFocusReason);
        popup->deleteLater();
    });
    setFocusSection(section);
    const QRect cell = cellRect(section), arrow = arrowRect(section);
    const bool rtl = header_->isRightToLeft();
    const int height = qMin(cell.height(), 25);   // the titles are 25 high (the header keeps a gap under them)
    const QPoint corner = header_->viewport()->mapToGlobal(QPoint(rtl ? cell.left() + kArrowWidth : cell.right() - kArrowWidth, height));
    popup->popupAt(corner, height, QRect(header_->viewport()->mapToGlobal(arrow.topLeft()), arrow.size()));
}

// A filter changes which rows exist. The selection is taken out before and only what is still there is selected again: a selection that covers the
// whole list would otherwise grow to cover the rows that come back (QItemSelectionModel keeps "everything selected" across a new layout).
void ExplorerColumnFilterHeader::saveSelection() {
    saved_.clear();
    savedCurrent_ = nullptr;
    ExplorerFolderProxy* model = proxy();
    QItemSelectionModel* selection = tree_->selectionModel();
    if(!model || !selection) return;
    savedCurrent_ = model->fileInfoFromIndex(selection->currentIndex()).get();
    const QItemSelection ranges = selection->selection();
    for(const QItemSelectionRange& range : ranges) {
        for(int row = range.top(); row <= range.bottom(); ++row)
            if(const auto info = model->fileInfoFromIndex(model->index(row, 0))) saved_.insert(info.get());
    }
    if(!saved_.isEmpty()) selection->clearSelection();
}

void ExplorerColumnFilterHeader::restoreSelection() {
    ExplorerFolderProxy* model = proxy();
    QItemSelectionModel* selection = tree_->selectionModel();
    if(!model || !selection || (saved_.isEmpty() && !savedCurrent_)) return;
    QItemSelection again;
    QModelIndex current;
    const int rows = model->rowCount();
    int from = -1;
    for(int row = 0; row <= rows; ++row) {
        const void* info = row < rows ? static_cast<const void*>(model->fileInfoFromIndex(model->index(row, 0)).get()) : nullptr;
        if(info && info == savedCurrent_) current = model->index(row, 0);
        const bool wanted = info && saved_.contains(info);
        if(wanted && from < 0) from = row;
        else if(!wanted && from >= 0) {
            again.append(QItemSelectionRange(model->index(from, 0), model->index(row - 1, 0)));
            from = -1;
        }
    }
    saved_.clear();
    savedCurrent_ = nullptr;
    // Qt's selection costs the square of its number of pieces (10 000 scattered ones took 36 s to put back in a list of 50 000): past this a
    // scattered selection is not put back. Nothing hidden is selected either way.
    constexpr int kMostPieces = 500;
    if(again.size() > kMostPieces) again.clear();
    if(!current.isValid() && rows > 0) current = model->index(0, 0);
    if(current.isValid()) selection->setCurrentIndex(current, QItemSelectionModel::NoUpdate);
    if(!again.isEmpty()) selection->select(again, QItemSelectionModel::Select | QItemSelectionModel::Rows);
}

bool ExplorerColumnFilterHeader::eventFilter(QObject* watched, QEvent* event) {
    if(watched != header_->viewport()) return false;
    switch(event->type()) {
    case QEvent::MouseButtonPress: case QEvent::MouseButtonDblClick: {
        watchProxy();
        const auto* mouse = static_cast<QMouseEvent*>(event);
        const int section = mouse->button() == Qt::LeftButton ? arrowAt(mouse->position().toPoint()) : -1;
        if(section < 0) {
            setFocusSection(-1);   // measured: the frame stays until another column is clicked
            return false;
        }
        pressedArrow_ = section;
        return true;   // the header never sees it: no pressed colour, no sort
    }
    case QEvent::MouseMove:
        return pressedArrow_ >= 0;
    case QEvent::MouseButtonRelease: {
        const auto* mouse = static_cast<QMouseEvent*>(event);
        if(pressedArrow_ < 0 || mouse->button() != Qt::LeftButton) return false;
        const int section = std::exchange(pressedArrow_, -1);
        if(arrowAt(mouse->position().toPoint()) == section) open(section);
        return true;
    }
    default: break;
    }
    return false;
}

// ---- painting -------------------------------------------------------------------------------------------------------------------------------
void explorerPaintFilterFocus(QPainter* painter, const QRect& cell, bool dark) {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->fillRect(cell, dark ? QColor(0x2c, 0x2c, 0x2c) : QColor(0xd9, 0xeb, 0xf9));
    painter->setPen(QPen(dark ? QColor(0xac, 0xac, 0xac) : QColor(0x00, 0x00, 0x00), 1));
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(cell.adjusted(0, 0, -1, -1));
    painter->restore();
}

namespace {
bool arrowShown(const ExplorerColumnFilterHeader* filter, int section, QStyle::State state) {
    if(!filter || !filter->hasArrow(section)) return false;
    if(state & (QStyle::State_MouseOver | QStyle::State_Sunken)) return true;
    if(filter->focusSection() == section) return true;
    const ExplorerFolderProxy* model = filter->proxy();
    return model && !model->columnFilter(section).isEmpty();
}
}

int explorerFilterTitleRoom(const QHeaderView* header, int section, QStyle::State state) {
    return arrowShown(ExplorerColumnFilterHeader::of(header), section, state) ? ExplorerColumnFilterHeader::kArrowWidth : 0;
}

void explorerPaintFilterArrow(QPainter* painter, const QRect& cell, bool rtl, bool hover, bool sunken, bool focus, bool filtered, bool dark) {
    const int w = ExplorerColumnFilterHeader::kArrowWidth;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    const int line = rtl ? cell.left() + w - 1 : cell.right() - w;
    const QColor lineColor = sunken ? (dark ? QColor(0x90, 0x90, 0x90) : QColor(0xa9, 0xc6, 0xdb))
                             : hover ? (dark ? QColor(0x56, 0x56, 0x56) : QColor(0xc3, 0xd3, 0xe0))
                             : focus ? (dark ? QColor(0x42, 0x42, 0x42) : QColor(0xc3, 0xd3, 0xe0))
                             : explorerContentTokens(dark).headerDivider;
    painter->fillRect(QRect(line, cell.top(), 1, cell.height()), lineColor);
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(QPen(dark ? QColor(0xbb, 0xbb, 0xbb) : QColor(0x4a, 0x50, 0x55), filtered ? 1.4 : 1.0, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
    painter->setBrush(Qt::NoBrush);
    const qreal cx = rtl ? cell.left() + w / 2.0 : cell.right() + 1 - w / 2.0, top = cell.top() + 10.5;
    if(filtered) painter->drawPolyline(QPolygonF({QPointF(cx - 4.5, top + 1.5), QPointF(cx - 1.5, top + 4.5), QPointF(cx + 4.5, top - 1.5)}));
    else painter->drawPolyline(QPolygonF({QPointF(cx - 3, top), QPointF(cx, top + 3), QPointF(cx + 3, top)}));   // a "v" of 7 x 4
    painter->restore();
}

void explorerPaintFilterTitle(QPainter* painter, const QHeaderView* header, int section, const QRect& cell, QStyle::State state, bool dark) {
    const ExplorerColumnFilterHeader* filter = ExplorerColumnFilterHeader::of(header);
    if(!arrowShown(filter, section, state)) return;
    const bool focus = filter->focusSection() == section, sunken = state & QStyle::State_Sunken, hover = state & QStyle::State_MouseOver;
    if(focus && !sunken) explorerPaintFilterFocus(painter, cell, dark);
    const ExplorerFolderProxy* model = filter->proxy();
    explorerPaintFilterArrow(painter, cell, header->isRightToLeft(), hover, sunken, focus, model && !model->columnFilter(section).isEmpty(), dark);
}

} // namespace PCManFM
