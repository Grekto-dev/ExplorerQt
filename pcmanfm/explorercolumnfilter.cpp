// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorercolumnfilter.h"
#include <QStyleOptionSlider>
#include <QLinearGradient>
#include <QFocusEvent>
#include <QApplication>
#include "explorercontextmenu.h"
#include "explorercontent.h"
#include "explorerscroll.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
#include <QTimer>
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
    c.nextWeek = start(week.addDays(7));
    c.afterNextWeek = start(week.addDays(14));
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
    if(bytes <= 16 * KB - 2) return {QStringLiteral("tiny"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Minúsculo (0 a 16 KB)") : QString(), 1};
    if(bytes <= MB) return {QStringLiteral("small"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Pequeno (16 KB a 1 MB)") : QString(), 2};
    if(bytes <= 128 * MB) return {QStringLiteral("medium"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Médio (1 a 128 MB)") : QString(), 3};
    if(bytes <= GB) return {QStringLiteral("large"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Grande (128 MB a 1 GB)") : QString(), 4};
    if(bytes <= 4 * GB) return {QStringLiteral("huge"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Enorme (1 a 4 GB)") : QString(), 5};
    return {QStringLiteral("giant"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Gigante (superior a 4 GB)") : QString(), 6};
}

ExplorerFilterGroup unspecifiedGroup(bool label) { return {QStringLiteral("unspecified"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Não Especificado") : QString(), 100}; }

ExplorerFilterGroup dateGroup(qint64 secs, const Calendar& c, bool label) {
    if(secs <= 0) return unspecifiedGroup(label);
    // names, order (oldest first) and limits measured; last year and before are all "a long time ago". NOT measured: the days of this week after
    // tomorrow (the reference's today was a Saturday) go to "some future date".
    if(secs >= c.afterNextWeek || (secs >= c.afterTomorrow && secs < c.nextWeek)) return {QStringLiteral("future"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Alguma data futura") : QString(), 10};
    if(secs >= c.afterTomorrow) return {QStringLiteral("nextweek"), label ? QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Próxima semana") : QString(), 9};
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
// Measured on the Windows 11 VM at 100 % (p21-notes/vm/MEASURE.md 6.8), logical px from the outer corner of the list: border 1, 2 above and below
// the rows, rows of 21 (21 n + 6 in all), check box 13x13 at x 9, highlight from x 33 to 3 px before the right edge, picture 13x16 at x 41, text at
// x 61; width = widest text + 136; shadow of 4 px right and below.
constexpr int kRowH = 21, kBorder = 1, kPad = 2, kEdge = kBorder + kPad, kCheckX = 9, kCheck = 13, kPlateX = 33, kPlateRight = 3, kIconX = 41, kIconW = 13,
              kIconH = 16, kTextX = 61, kExtraW = 136;
constexpr int kMaxW = 520, kBarW = 16, kShadow = 4, kFewestRows = 9;
constexpr int kShadowAlpha[kShadow] = {112, 84, 43, 15};   // 44, 33, 17, 6 %

// The picture of a group: a small stack of cards in cyan (our own drawing), the same for every group.
void paintGroupPicture(QPainter& p, const QRectF& box) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(QColor(0xf9, 0xf9, 0xf9), 0.8));
    QLinearGradient cyan(box.topLeft(), box.bottomRight());
    cyan.setColorAt(0, QColor(0x50, 0xe6, 0xff));
    cyan.setColorAt(1, QColor(0x2e, 0xa8, 0xd2));
    p.setBrush(cyan);
    p.drawRoundedRect(QRectF(box.x() + 3, box.y(), 10, 12), 1.5, 1.5);
    p.drawRoundedRect(QRectF(box.x() + 1.5, box.y() + 2, 10, 12), 1.5, 1.5);
    p.drawRoundedRect(QRectF(box.x(), box.y() + 4, 10, 12), 1.5, 1.5);
    p.restore();
}

// The bar of a long list (measured): a pale track of 16, a thin grey thumb that widens, with its two arrows, under the pointer.
class ListScrollBar : public QScrollBar {
public:
    explicit ListScrollBar(QWidget* parent) : QScrollBar(Qt::Vertical, parent) {
        setAttribute(Qt::WA_Hover, true);
        setStyleSheet(QStringLiteral("QScrollBar:vertical{width:16px;margin:16px 0;border:0}"
                                     "QScrollBar::sub-line:vertical{height:16px;subcontrol-origin:margin;subcontrol-position:top;border:0}"
                                     "QScrollBar::add-line:vertical{height:16px;subcontrol-origin:margin;subcontrol-position:bottom;border:0}"
                                     "QScrollBar::handle:vertical{min-height:18px}"));
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QStyleOptionSlider option;
        initStyleOption(&option);
        QPainter p(this);
        p.fillRect(rect(), QColor(0xf0, 0xf0, 0xf0));
        const QRect thumb = style()->subControlRect(QStyle::CC_ScrollBar, &option, QStyle::SC_ScrollBarSlider, this);
        const bool over = underMouse() || isSliderDown();
        const int w = over ? 6 : 2;
        p.fillRect(QRect((width() - w) / 2, thumb.y(), w, thumb.height()), QColor(0x85, 0x85, 0x85));
        if(!over) return;
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0x85, 0x85, 0x85));
        const qreal x = width() / 2.0;
        p.drawPolygon(QPolygonF({QPointF(x - 3, 10), QPointF(x + 3, 10), QPointF(x, 6)}));
        p.drawPolygon(QPolygonF({QPointF(x - 3, height() - 10), QPointF(x + 3, height() - 10), QPointF(x, height() - 6)}));
    }
};
}

ExplorerColumnFilterPopup::ExplorerColumnFilterPopup(QWidget* parent) : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint) {
    setObjectName(QStringLiteral("explorerColumnFilterPopup"));
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    if(ExplorerContextMenu::popupCompositingAvailable()) {   // our own shadow needs a see-through window
        setWindowFlag(Qt::NoDropShadowWindowHint, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        shadow_ = kShadow;
    } else {
        setAttribute(Qt::WA_OpaquePaintEvent, true);
    }
    bar_ = new ListScrollBar(this);
    bar_->hide();
    connect(bar_, &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
    setAccessibleName(QCoreApplication::translate("PCManFM::ExplorerColumnFilter", "Filtrar coluna"));
}

QRect ExplorerColumnFilterPopup::listRect() const { return QRect(0, 0, width() - shadow_, height() - shadow_); }

void ExplorerColumnFilterPopup::setRows(const QVector<Row>& rows) {
    rows_ = rows;
    current_ = rows_.isEmpty() ? -1 : 0;
    update();
}

int ExplorerColumnFilterPopup::visibleRows() const { return qMax(1, (listRect().height() - 2 * kEdge) / kRowH); }

QRect ExplorerColumnFilterPopup::rowRect(int row) const {
    const int place = row - bar_->value();
    if(row < 0 || row >= rows_.size() || place < 0 || place >= visibleRows()) return QRect();
    const int bar = bar_->isHidden() ? 0 : kBarW;
    return QRect(kBorder + (isRightToLeft() ? bar : 0), kEdge + place * kRowH, listRect().width() - 2 * kBorder - bar, kRowH);
}

QRect ExplorerColumnFilterPopup::checkRect(int row) const {
    const QRect r = rowRect(row);
    if(!r.isValid()) return QRect();
    return QStyle::visualRect(layoutDirection(), r, QRect(r.x() + kCheckX - kBorder, r.y() + (kRowH - kCheck) / 2, kCheck, kCheck));
}

// Measured: under the titles, on the line of the arrow; at the right edge of the screen it slides in; at the bottom it does NOT open upwards: it
// gets shorter (9 rows are the fewest seen) and then moves up over the titles, to the end of the work area.
void ExplorerColumnFilterPopup::popupAt(const QPoint& corner, int headerHeight, const QRect& anchor) {
    Q_UNUSED(headerHeight)
    anchor_ = anchor;
    cancelled_ = false;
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
    const int n = int(rows_.size());
    const int below = (avail.bottom() + 1 - corner.y() - 2 * kEdge) / kRowH;
    const int most = (avail.height() - 2 * kEdge) / kRowH;
    const int shown = qMax(1, qMin(qMin(n, qMax(below, kFewestRows)), most));
    const bool scrolls = shown < n;
    const int w = qMin(qMin(text + kExtraW + (scrolls ? kBarW : 0), kMaxW), avail.width());
    const int h = shown * kRowH + 2 * kEdge;
    int x = isRightToLeft() ? corner.x() - w : corner.x();
    x = qBound(avail.left(), x, avail.right() + 1 - w);
    const int y = qMax(avail.top(), qMin(corner.y(), avail.bottom() + 1 - h));
    setGeometry(x, y, w + shadow_, h + shadow_);
    bar_->setVisible(scrolls);
    bar_->setRange(0, qMax(0, n - shown));
    bar_->setPageStep(shown);
    bar_->setValue(0);
    bar_->setGeometry(isRightToLeft() ? kBorder : w - kBorder - kBarW, kBorder, kBarW, h - 2 * kBorder);
    show();
    setFocus(Qt::PopupFocusReason);
}

QSet<QString> ExplorerColumnFilterPopup::checkedKeys() const {
    QSet<QString> keys;
    for(const Row& r : rows_) if(r.checked) keys.insert(r.key);
    return keys;
}

void ExplorerColumnFilterPopup::toggle(int row) {
    if(row < 0 || row >= rows_.size()) return;
    rows_[row].checked = !rows_[row].checked;
    update();
    Q_EMIT changed(checkedKeys());
}

void ExplorerColumnFilterPopup::chooseOnly(int row) {
    if(row < 0 || row >= rows_.size()) return;
    const QSet<QString> only{rows_.at(row).key};
    for(int i = 0; i < rows_.size(); ++i) rows_[i].checked = i == row;
    Q_EMIT changed(only);
    hide();
}

int ExplorerColumnFilterPopup::rowAt(const QPoint& pos) const {
    if(!listRect().contains(pos) || pos.y() < kEdge) return -1;
    const int row = bar_->value() + (pos.y() - kEdge) / kRowH;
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
    const QRect list = listRect();
    for(int i = 0; i < shadow_; ++i) {   // right and below only
        const QColor shade(0, 0, 0, kShadowAlpha[i]);
        p.fillRect(QRect(list.right() + 1 + i, list.top() + shadow_, 1, list.height() - shadow_ + i), shade);
        p.fillRect(QRect(list.left() + shadow_, list.bottom() + 1 + i, list.width() - shadow_ + i + 1, 1), shade);
    }
    p.fillRect(list, QColor(0x64, 0x64, 0x64));                        // the border
    p.fillRect(list.adjusted(1, 1, -1, -1), QColor(0xf9, 0xf9, 0xf9));   // white in the dark theme too
    p.setRenderHint(QPainter::TextAntialiasing, true);
    const Qt::LayoutDirection dir = layoutDirection();
    const int last = qMin<int>(rows_.size(), bar_->value() + visibleRows());
    for(int i = bar_->value(); i < last; ++i) {
        const Row& row = rows_.at(i);
        const QRect r = rowRect(i);
        const int left = r.x() - kBorder;   // positions below are from the outer corner
        const int outer = r.width() + 2 * kBorder;
        const auto at = [&](int x, int y, int w, int h) { return QStyle::visualRect(dir, r, QRect(left + x, r.y() + y, w, h)); };
        p.setRenderHint(QPainter::Antialiasing, true);
        if(i == current_) {
            p.setPen(QPen(QColor(0x00, 0x78, 0xd4), 1));
            p.setBrush(QColor(0xc7, 0xe3, 0xfa));
            p.drawRoundedRect(QRectF(at(kPlateX, 0, outer - kPlateX - kPlateRight, kRowH)).adjusted(0.5, 0.5, -0.5, -0.5), 2, 2);
        }
        const QRectF box = QRectF(checkRect(i)).adjusted(0.5, 0.5, -0.5, -0.5);
        p.setPen(QPen(row.checked ? QColor(0x00, 0x5f, 0xb8) : QColor(0x62, 0x62, 0x62), 1));
        p.setBrush(row.checked ? QColor(0x00, 0x5f, 0xb8) : QColor(0xf3, 0xf3, 0xf3));
        p.drawRoundedRect(box, 3, 3);
        if(row.checked) {
            p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({box.topLeft() + QPointF(2.5, 6), box.topLeft() + QPointF(4.8, 8.3), box.topLeft() + QPointF(9.3, 3.6)}));
        }
        paintGroupPicture(p, QRectF(at(kIconX, (kRowH - kIconH) / 2, kIconW, kIconH)));
        p.setPen(Qt::black);
        const QRect textRect = at(kTextX, 0, qMax(0, outer - kTextX - 8), kRowH);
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
    if(!listRect().contains(pos)) {
        const QPoint global = e->globalPosition().toPoint();
        const bool onArrow = anchor_.contains(global);   // the arrow that opened the list closes it, and only that
        setAttribute(Qt::WA_NoMouseReplay, true);        // (where Qt would repeat the press itself, the click below is the only one)
        hide();
        if(onArrow || e->button() != Qt::LeftButton) return;
        for(const QPointer<QWidget>& target : std::as_const(through_)) {
            if(!target || !target->isVisible() || !target->rect().contains(target->mapFromGlobal(global))) continue;
            const Qt::KeyboardModifiers keys = e->modifiers();
            QTimer::singleShot(0, target.data(), [target = target.data(), global, keys] {
                const QPointF local = target->mapFromGlobal(global);
                QMouseEvent press(QEvent::MouseButtonPress, local, global, Qt::LeftButton, Qt::LeftButton, keys);
                QApplication::sendEvent(target, &press);
                QMouseEvent release(QEvent::MouseButtonRelease, local, global, Qt::LeftButton, Qt::NoButton, keys);
                QApplication::sendEvent(target, &release);
            });
            return;
        }
        return;
    }
    pressed_ = e->button() == Qt::LeftButton ? rowAt(pos) : -1;
}

void ExplorerColumnFilterPopup::mouseReleaseEvent(QMouseEvent* e) {
    const QPoint pos = e->position().toPoint();
    const int row = e->button() == Qt::LeftButton ? rowAt(pos) : -1;
    const int pressed = std::exchange(pressed_, -1);
    if(row < 0 || row != pressed) return;
    // the side of the check box toggles it; the picture and the name pick that group alone
    const int fromStart = isRightToLeft() ? rowRect(row).right() - pos.x() : pos.x() - rowRect(row).left();
    if(fromStart + kBorder < kPlateX) toggle(row);
    else chooseOnly(row);
}

void ExplorerColumnFilterPopup::wheelEvent(QWheelEvent* e) {
    e->accept();
    if(bar_->isHidden()) return;
    wheelRest_ += e->angleDelta().y();
    const int steps = wheelRest_ / 120;
    wheelRest_ -= steps * 120;
    if(steps != 0) {
        const ExplorerScroll::Choice& own = ExplorerScroll::choice();   // the numbers of Preferences go over the system's here too
        const int lines = !own.custom ? QApplication::wheelScrollLines() : own.page ? visibleRows() : own.lines;
        bar_->setValue(bar_->value() - steps * qMax(1, lines));
        setCurrent(rowAt(e->position().toPoint()));
    }
}

void ExplorerColumnFilterPopup::keyPressEvent(QKeyEvent* e) {
    const int n = int(rows_.size());
    int to = current_;
    switch(e->key()) {
    case Qt::Key_Escape: cancelled_ = true; hide(); return;
    case Qt::Key_Down: to = current_ + 1; break;
    case Qt::Key_Up: to = current_ - 1; break;
    case Qt::Key_PageDown: to = current_ + visibleRows(); break;
    case Qt::Key_PageUp: to = current_ - visibleRows(); break;
    case Qt::Key_Home: to = 0; break;
    case Qt::Key_End: to = n - 1; break;
    case Qt::Key_Space: if(!e->isAutoRepeat()) toggle(current_); return;
    case Qt::Key_Return: case Qt::Key_Enter:
        // measured: it closes and keeps the checks; with none checked it takes the highlighted group alone
        if(e->isAutoRepeat()) return;
        if(checkedKeys().isEmpty()) chooseOnly(current_);
        else hide();
        return;
    default:
        // a letter goes to the next group that starts with it
        if(n == 0 || e->text().isEmpty() || !e->text().at(0).isPrint()) return;
        for(int step = 1; step <= n; ++step) {
            to = (current_ + step) % n;
            if(rows_.at(to).label.startsWith(e->text(), Qt::CaseInsensitive)) break;
            to = current_;
        }
        break;
    }
    if(n == 0) return;
    to = qBound(0, to, n - 1);
    ensureVisible(to);
    setCurrent(to);
}

void ExplorerColumnFilterPopup::hideEvent(QHideEvent* e) {
    QWidget::hideEvent(e);
    Q_EMIT closed(cancelled_);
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

void ExplorerColumnFilterHeader::setKeyboardReach(QWidget* list) {
    if(header_->focusPolicy() == Qt::TabFocus) return;
    header_->setFocusPolicy(Qt::TabFocus);
    header_->installEventFilter(this);
    QWidget::setTabOrder(list, header_);
}

bool ExplorerColumnFilterHeader::keyOnTitles(QEvent* event) {
    if(event->type() == QEvent::FocusIn) {
        const auto reason = static_cast<QFocusEvent*>(event)->reason();
        if(reason != Qt::TabFocusReason && reason != Qt::BacktabFocusReason) return false;
        watchProxy();
        const bool known = lastColumn_ >= 0 && lastColumn_ < header_->count() && !header_->isSectionHidden(lastColumn_);
        setFocusSection(known ? lastColumn_ : qMax(0, header_->sortIndicatorSection()));
        return false;
    }
    if(event->type() == QEvent::FocusOut) {
        if(static_cast<QFocusEvent*>(event)->reason() != Qt::PopupFocusReason) setFocusSection(-1);
        return false;
    }
    if(event->type() != QEvent::KeyPress || focus_ < 0) return false;
    const auto* key = static_cast<QKeyEvent*>(event);
    if(key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
    switch(key->key()) {
    case Qt::Key_Left: case Qt::Key_Right: {   // as seen on the screen, around the ends
        const int step = (key->key() == Qt::Key_Right) != header_->isRightToLeft() ? 1 : -1;
        const int n = header_->count();
        for(int i = 1, visual = header_->visualIndex(focus_); i <= n; ++i) {
            const int section = header_->logicalIndex(((visual + step * i) % n + n) % n);
            if(header_->isSectionHidden(section)) continue;
            lastColumn_ = section;
            setFocusSection(section);
            break;
        }
        return true;
    }
    case Qt::Key_Down: open(focus_); return true;
    case Qt::Key_Space: case Qt::Key_Return: case Qt::Key_Enter: {   // they sort, and the keyboard goes back to the list (measured)
        const bool again = header_->sortIndicatorSection() == focus_ && header_->sortIndicatorOrder() == Qt::AscendingOrder;
        lastColumn_ = focus_;
        header_->setSortIndicator(focus_, again ? Qt::DescendingOrder : Qt::AscendingOrder);
        setFocusSection(-1);
        tree_->setFocus(Qt::OtherFocusReason);
        return true;
    }
    default: return false;
    }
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
    connect(now, &ExplorerFolderProxy::columnFilterAboutToChange, this, &ExplorerColumnFilterHeader::clearSelection);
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
    popup->passClicksTo({tree_->viewport(), header_->viewport()});
    connect(popup, &ExplorerColumnFilterPopup::changed, this, [this, section](const QSet<QString>& keys) {
        if(ExplorerFolderProxy* m = proxy()) m->setColumnFilter(section, keys);
    });
    connect(popup, &ExplorerColumnFilterPopup::closed, this, [this, popup, section, checked](bool cancelled) {
        if(popup != popup_) return;
        if(!cancelled) setFocusSection(-1);
        else if(ExplorerFolderProxy* m = proxy()) m->setColumnFilter(section, checked);   // Esc: as it was
        tree_->setFocus(Qt::PopupFocusReason);
        popup->deleteLater();
    });
    lastColumn_ = section;
    setFocusSection(section);
    const QRect cell = cellRect(section), arrow = arrowRect(section);
    const bool rtl = header_->isRightToLeft();
    const int height = qMin(cell.height(), 25);   // the titles are 25 high (the header keeps a gap under them)
    const QPoint corner = header_->viewport()->mapToGlobal(QPoint(rtl ? cell.left() + kArrowWidth : cell.right() - kArrowWidth, height));
    popup->popupAt(corner, height, QRect(header_->viewport()->mapToGlobal(arrow.topLeft()), arrow.size()));
}

// Measured: applying or changing a filter clears the selection, also of what stays in sight, and taking it off does not bring it back. Cleared
// BEFORE the rows change, so a selection of everything cannot grow over the rows that come back.
void ExplorerColumnFilterHeader::clearSelection() {
    if(QItemSelectionModel* selection = tree_->selectionModel()) selection->clearSelection();
}

bool ExplorerColumnFilterHeader::eventFilter(QObject* watched, QEvent* event) {
    if(watched == header_) return keyOnTitles(event);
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
namespace {
bool darkFilterMark = false;
}

void explorerSetDarkFilterMark(bool on) {
    if(darkFilterMark == on) return;
    darkFilterMark = on;
    // every widget: an opaque child (the titles) is not repainted with its window
    const auto all = QApplication::allWidgets();
    for(QWidget* w : all) w->update();
}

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
    if(filtered && dark && !darkFilterMark) {
        // Copied from Windows (unless the option says otherwise): in the dark theme a filtered title shows NO mark. The strip of the arrow stays the colour of the titles, under the
        // pointer too (the plate stops before it); a click there still opens the list.
        const QRect strip(rtl ? cell.left() + 1 : cell.right() - w, cell.top(), w, cell.height());
        painter->fillRect(focus ? strip.adjusted(0, 1, 0, -1) : strip, explorerContentTokens(dark).background);
        painter->restore();
        return;
    }
    const int line = rtl ? cell.left() + w - 1 : cell.right() - w;
    const QColor lineColor = sunken ? (dark ? QColor(0x90, 0x90, 0x90) : QColor(0xa9, 0xc6, 0xdb))
                             : hover ? (dark ? QColor(0x56, 0x56, 0x56) : QColor(0xc3, 0xd3, 0xe0))
                             : focus ? (dark ? QColor(0x42, 0x42, 0x42) : QColor(0xc3, 0xd3, 0xe0))
                             : explorerContentTokens(dark).headerDivider;
    painter->fillRect(QRect(line, cell.top(), 1, cell.height()), lineColor);
    painter->setRenderHint(QPainter::Antialiasing, true);
    const QColor ink = filtered ? (dark ? QColor(0xff, 0xff, 0xff) : QColor(0x00, 0x00, 0x00)) : (dark ? QColor(0xbb, 0xbb, 0xbb) : QColor(0x4a, 0x50, 0x55));
    painter->setPen(QPen(ink, filtered ? 1.8 : 1.0, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin));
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
