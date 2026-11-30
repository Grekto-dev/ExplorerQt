// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// File dialog footer (FD-2c): "Name" (editable combo) + "Type" + Open / Save / Select folder and Cancel + autocomplete + boxes.
// Measurements: .state/p8/w31-ref (open-light, save-light, folder-light, dark, round2/B, C, F, I, J). What is only INFERRED is marked in the
// palette below and listed in the final report of the batch.
#include "explorerfdfooter.h"

#include "explorerbreadcrumb.h"
#include "explorerdialogchrome.h"
#include "explorermessagebox.h"
#include "explorersafetext.h"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFocusEvent>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QHash>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMetaObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QSignalBlocker>
#include <QTimer>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

#include <pthread.h>

namespace {

using ExplorerFd::AcceptMode;
using ExplorerFd::FileMode;
using ExplorerFd::Typed;

// ---- metrics (logical px at 100 %, measured) ---------------------------------------------------------------------------------------------------
constexpr int kOpenHeight = 81, kSaveHeight = 156, kSaveUpperHeight = 100;   // pixel-measured against the Windows frames: footer rows 391..471 (Open) / 316..471 (Save); row 472 is the frame border
constexpr int kRight = 17;                 // right margin of buttons and combos (the scroll bar column)
constexpr int kNameLeft = 171, kFolderFieldLeft = 166, kSaveFieldLeft = 125;
constexpr int kNameH = 24, kTypeH = 23, kFolderFieldH = 23;
constexpr int kTypeW = 188, kButtonW = 88, kFolderButtonW = 125, kButtonH = 26, kButtonGap = 12;
constexpr int kPopupRowH = 19, kPopupGrip = 19, kPopupMaxRows = 7, kPopupMaxMatches = 200;
constexpr int kDefaultCompletionTimeoutMs = 4000;
constexpr int kMaxLiveWorkers = 6;         // workers stuck in a hung folder are abandoned; never more than this many at once
constexpr int kNamesCacheMs = 5000;
constexpr int kBoxShieldDefaultMs = 400;
constexpr int kMaxShownChars = 64;

int g_boxShieldMs = kBoxShieldDefaultMs;
int g_completionTimeoutMs = kDefaultCompletionTimeoutMs;
std::atomic<int> g_liveWorkers{0};

// ---- colours: measured on the VM (light and dark); INFERRED ones are marked ---------------------------------------------------------------
struct Pal {
    bool dark = false;
    QColor strip, upper, text, textDim;
    QColor fieldFill, fieldFillIdle, fieldBorder, fieldBorderBottom, focusBorder;
    QColor comboFill, comboBorder, comboBorderBottom, comboHover;
    QColor btnFill, btnBorder, btnBorderBottom, btnHover, btnPressed, primaryBorder, primaryBorderBottom;
    QColor popupBg, popupBorder, popupText, popupSel, popupSelText, popupGrip;
    QColor selection, selectionText, glyph;
};

Pal palFor(bool dark) {
    Pal p;
    p.dark = dark;
    p.selection = QColor(0x00, 0x78, 0xD4);
    p.selectionText = QColor(0xFF, 0xFF, 0xFF);
    p.popupSel = QColor(0x00, 0x78, 0xD4);
    p.popupSelText = QColor(0xFF, 0xFF, 0xFF);
    p.focusBorder = dark ? QColor(0xFF, 0xFF, 0xFF) : QColor(0x00, 0x78, 0xD4);
    p.popupBorder = QColor(0x64, 0x64, 0x64);                       // dark: measured; light: INFERRED (same control)
    if(dark) {
        p.strip = p.upper = QColor(0x38, 0x38, 0x38);               // measured
        p.text = QColor(0xFF, 0xFF, 0xFF);
        p.textDim = QColor(0x9B, 0x9B, 0x9B);
        p.fieldFill = QColor(0x38, 0x38, 0x38);                     // measured with the field focused
        p.fieldFillIdle = QColor(0x33, 0x33, 0x33);                 // INFERRED (the combos' #333333)
        p.fieldBorder = p.fieldBorderBottom = QColor(0x9B, 0x9B, 0x9B);
        p.comboFill = QColor(0x33, 0x33, 0x33);
        p.comboBorder = p.comboBorderBottom = QColor(0x9B, 0x9B, 0x9B);
        p.comboHover = QColor(0x45, 0x45, 0x45);
        p.btnFill = QColor(0x33, 0x33, 0x33);
        p.btnBorder = QColor(0x9B, 0x9B, 0x9B);
        p.btnBorderBottom = QColor(0x9B, 0x9B, 0x9B);
        p.btnHover = QColor(0x45, 0x45, 0x45);
        p.btnPressed = QColor(0x5A, 0x5A, 0x5A);
        p.primaryBorder = QColor(0xFF, 0xFF, 0xFF);
        p.primaryBorderBottom = QColor(0xE5, 0xE5, 0xE5);
        p.popupBg = QColor(0x38, 0x38, 0x38);
        p.popupText = QColor(0xFF, 0xFF, 0xFF);
        p.popupGrip = QColor(0x9B, 0x9B, 0x9B);
        p.glyph = QColor(0xFF, 0xFF, 0xFF);
    } else {
        p.strip = QColor(0xF0, 0xF0, 0xF0);
        p.upper = QColor(0xF9, 0xF9, 0xF9);                         // Save: the block with the Name / Type rows
        p.text = QColor(0x00, 0x00, 0x00);
        p.textDim = QColor(0x6D, 0x6D, 0x6D);
        p.fieldFill = p.fieldFillIdle = QColor(0xFF, 0xFF, 0xFF);
        p.fieldBorder = QColor(0xD2, 0xD2, 0xD2);                   // idle border INFERRED from the type combo
        p.fieldBorderBottom = QColor(0xBC, 0xBC, 0xBC);
        p.comboFill = QColor(0xFD, 0xFD, 0xFD);
        p.comboBorder = QColor(0xD2, 0xD2, 0xD2);
        p.comboBorderBottom = QColor(0xBC, 0xBC, 0xBC);
        p.comboHover = QColor(0xE5, 0xF1, 0xFB);                    // INFERRED
        p.btnFill = QColor(0xFD, 0xFD, 0xFD);
        p.btnBorder = QColor(0xD0, 0xD0, 0xD0);
        p.btnBorderBottom = QColor(0xBA, 0xBA, 0xBA);
        p.btnHover = QColor(0xE0, 0xEE, 0xF9);
        p.btnPressed = QColor(0xCC, 0xE4, 0xF7);                    // INFERRED
        p.primaryBorder = QColor(0x00, 0x78, 0xD4);
        p.primaryBorderBottom = QColor(0x00, 0x6B, 0xBE);
        p.popupBg = QColor(0xFF, 0xFF, 0xFF);                       // INFERRED
        p.popupText = QColor(0x00, 0x00, 0x00);
        p.popupGrip = QColor(0x85, 0x85, 0x85);
        p.glyph = QColor(0x1A, 0x1A, 0x1A);
    }
    return p;
}

QString sheetFor(const Pal& p) {
    return QStringLiteral("QLabel { color: %1; background: transparent; }\n"
                          "QLineEdit { color: %1; background: transparent; border: none; padding: 0px; margin: 0px;"
                          " selection-background-color: %2; selection-color: %3; }\n"
                          "QComboBox QAbstractItemView { background: %4; color: %1; border: 1px solid %5; outline: 0;"
                          " selection-background-color: #0078D7; selection-color: #FFFFFF; }\n"
                          "QComboBox QAbstractItemView::item { min-height: 15px; padding-left: 4px; }\n")
        .arg(p.text.name(), p.selection.name(), p.selectionText.name(), p.popupBg.name(), p.popupBorder.name());
}

QColor lerp(const QColor& a, const QColor& b, double t) {
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t, a.blueF() + (b.blueF() - a.blueF()) * t);
}

QString stripMnemonic(const QString& text) {
    QString out;
    for(int i = 0; i < text.size(); ++i) {
        if(text.at(i) == QLatin1Char('&')) {
            if(i + 1 < text.size() && text.at(i + 1) == QLatin1Char('&')) { out += QLatin1Char('&'); ++i; }
            continue;
        }
        out += text.at(i);
    }
    return out;
}

// ---- the controls: painted by hand so that every pixel is the measured one ----------------------------------------------------------------------
void drawFrame(QPainter& p, const QRect& r, const QColor& fill, const QColor& border, const QColor& bottom, qreal radius = 4) {
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRectF outer(r);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawRoundedRect(outer, radius, radius);
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(border, 1));
    p.drawRoundedRect(outer.adjusted(0.5, 0.5, -0.5, -0.5), radius - 0.5, radius - 0.5);
    if(bottom != border) {   // Windows draws the lower edge of its controls one shade darker
        p.setPen(QPen(bottom, 1));
        p.drawLine(QPointF(outer.left() + radius, outer.bottom() - 0.5), QPointF(outer.right() - radius, outer.bottom() - 0.5));
    }
}

void drawChevron(QPainter& p, const QPointF& c, const QColor& color) {
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(color, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    p.drawPolyline(QPolygonF({c + QPointF(-3.5, -1.5), c + QPointF(0, 2.0), c + QPointF(3.5, -1.5)}));
}

void drawFocusDots(QPainter& p, const QRect& r, const QColor& color) {
    QPen pen(color, 1, Qt::DotLine);
    pen.setCosmetic(true);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    p.drawRect(r.adjusted(0, 0, -1, -1));
}

class FdCombo final : public QComboBox {
public:
    explicit FdCombo(QWidget* parent): QComboBox(parent) {
        setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        setMinimumContentsLength(1);
        setMaxVisibleItems(10);
        setCursor(Qt::ArrowCursor);
        setAttribute(Qt::WA_Hover, true);
    }
    const Pal* pal = nullptr;
    bool arrow = true;           // the Select folder field is a plain edit: no arrow
    Qt::FocusReason focusReason = Qt::OtherFocusReason;
    void fixLineEdit() {
        if(!lineEdit()) return;
        const int right = arrow ? 20 : 4;
        // the edit is 8 px shorter than the field (measured); a bigger font keeps the whole line (never a clipped glyph row)
        const int lineH = std::min(height() - 2, std::max(height() - 8, int(fontMetrics().height())));
        const int x = isRightToLeft() ? right : 4;
        lineEdit()->setGeometry(QRect(x, (height() - lineH) / 2, std::max(10, width() - 4 - right), std::max(10, lineH)));
    }
protected:
    void resizeEvent(QResizeEvent* e) override { QComboBox::resizeEvent(e); fixLineEdit(); }
    void showPopup() override { if(count() > 0) QComboBox::showPopup(); }
    bool event(QEvent* e) override {
        const bool r = QComboBox::event(e);
        if(e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverLeave || e->type() == QEvent::EnabledChange) update();
        return r;
    }
    void focusInEvent(QFocusEvent* e) override { focusReason = e->reason(); QComboBox::focusInEvent(e); update(); }
    void focusOutEvent(QFocusEvent* e) override { QComboBox::focusOutEvent(e); update(); }
    void paintEvent(QPaintEvent*) override {
        if(!pal) return;
        QPainter p(this);
        const bool edit = isEditable();
        const bool focused = edit ? (lineEdit() && lineEdit()->hasFocus()) : hasFocus();
        if(edit && !arrow) {
            // The Select-folder field (MEASURED, open folder-light): flat, no side border, a 2 px underline (#0067C0 focused) at its foot
            p.fillRect(rect(), focused ? pal->fieldFill : pal->fieldFillIdle);
            p.fillRect(QRect(0, height() - 2, width(), 2), focused ? (pal->dark ? pal->focusBorder : QColor(0x00, 0x67, 0xC0)) : pal->fieldBorderBottom);
        } else if(edit) {
            drawFrame(p, rect(), focused ? pal->fieldFill : pal->fieldFillIdle, focused ? pal->focusBorder : pal->fieldBorder,
                      focused ? pal->focusBorder : pal->fieldBorderBottom);
        } else {
            drawFrame(p, rect(), underMouse() && isEnabled() ? pal->comboHover : pal->comboFill, pal->comboBorder, pal->comboBorderBottom);
        }
        const bool rtl = isRightToLeft();
        if(arrow) drawChevron(p, QPointF(rtl ? 11.5 : width() - 11.5, height() / 2.0 + 0.5), isEnabled() ? pal->glyph : pal->textDim);
        if(!edit) {
            p.setPen(isEnabled() ? pal->text : pal->textDim);
            // declared elision: the middle goes, the combo's tooltip carries the whole text (ExplorerFdFooter keeps it in step)
            const QRect textR(rtl ? 22 : 7, 0, std::max(0, width() - 7 - 22), height());
            p.drawText(textR, Qt::AlignVCenter | (rtl ? Qt::AlignRight : Qt::AlignLeft), fontMetrics().elidedText(currentText(), Qt::ElideMiddle, textR.width()));
            if(hasFocus() && focusReason != Qt::MouseFocusReason) drawFocusDots(p, rect().adjusted(3, 3, -3, -3), pal->text);
        }
    }
};

class FdButton final : public QPushButton {
public:
    FdButton(const QString& text, QWidget* parent): QPushButton(text, parent) {
        setFocusPolicy(Qt::StrongFocus);
        setAutoDefault(true);
        setCursor(Qt::ArrowCursor);
        setAttribute(Qt::WA_Hover, true);
    }
    const Pal* pal = nullptr;
    bool primary = false;   // the accept button keeps its accent border while Cancel has the focus (measured)
    // what the caption needs: 1 px of frame + 6 px of air on each side (paintEvent); the footer gives the button at least this width
    QSize sizeHint() const override { return QSize(int(std::ceil(fontMetrics().horizontalAdvance(stripMnemonic(text())))) + 14, 26); }
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    bool event(QEvent* e) override {
        const bool r = QPushButton::event(e);
        if(e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverLeave || e->type() == QEvent::EnabledChange) update();
        return r;
    }
    void focusInEvent(QFocusEvent* e) override {
        keyFocus_ = e->reason() == Qt::TabFocusReason || e->reason() == Qt::BacktabFocusReason || e->reason() == Qt::ShortcutFocusReason;
        QPushButton::focusInEvent(e);
        update();
    }
    void focusOutEvent(QFocusEvent* e) override { QPushButton::focusOutEvent(e); update(); }
    void mousePressEvent(QMouseEvent* e) override { keyFocus_ = false; QPushButton::mousePressEvent(e); }
    void paintEvent(QPaintEvent*) override {
        if(!pal) return;
        QPainter p(this);
        const QRect body(1, 1, width() - 2, height() - 2);   // 86 x 24 inside the 88 x 26 slot
        QColor fill = pal->btnFill;
        if(isEnabled() && isDown()) fill = pal->btnPressed;
        else if(isEnabled() && underMouse()) fill = pal->btnHover;
        const QColor border = primary ? pal->primaryBorder : pal->btnBorder;
        const QColor bottom = primary ? pal->primaryBorderBottom : pal->btnBorderBottom;
        drawFrame(p, body, fill, isEnabled() ? border : lerp(border, pal->strip, 0.5), isEnabled() ? bottom : lerp(bottom, pal->strip, 0.5));
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(isEnabled() ? pal->text : pal->textDim);
        const QRect tr = body.adjusted(6, 0, -6, 0);
        p.drawText(tr, Qt::AlignCenter, fontMetrics().elidedText(stripMnemonic(text()), Qt::ElideRight, tr.width()));
        if(hasFocus() && keyFocus_) drawFocusDots(p, body.adjusted(3, 3, -3, -3), pal->text);
    }
private:
    bool keyFocus_ = false;
};

// "^ Ocultar pastas" / "v Procurar Pasta" (Save as, lower left; MEASURED: a focusable link between Type and Save in the Tab order)
class FdLink final : public QPushButton {
public:
    explicit FdLink(QWidget* parent): QPushButton(parent) {
        setFlat(true);
        setFocusPolicy(Qt::StrongFocus);
        setAutoDefault(false);
        setCursor(Qt::ArrowCursor);
        setAttribute(Qt::WA_Hover, true);
    }
    const Pal* pal = nullptr;
    bool hiddenState = false;   // the folders are hidden: the chevron points down
    QSize sizeHint() const override { return QSize(std::max(99, 16 + 6 + int(std::ceil(fontMetrics().horizontalAdvance(stripMnemonic(text())))) + 4), std::max(22, int(std::ceil(QFontMetricsF(font()).height())) + 2)); }
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    bool event(QEvent* e) override {
        const bool r = QPushButton::event(e);
        if(e->type() == QEvent::HoverEnter || e->type() == QEvent::HoverLeave || e->type() == QEvent::EnabledChange) update();
        return r;
    }
    void focusInEvent(QFocusEvent* e) override { keyFocus_ = e->reason() != Qt::MouseFocusReason; QPushButton::focusInEvent(e); update(); }
    void focusOutEvent(QFocusEvent* e) override { QPushButton::focusOutEvent(e); update(); }
    void paintEvent(QPaintEvent*) override {
        if(!pal) return;
        QPainter p(this);
        const bool rtl = isRightToLeft();
        // chevron 16 px box at the leading edge, then the text
        const QPointF c(rtl ? width() - 8.0 : 8.0, height() / 2.0);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(pal->text, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const double dy = hiddenState ? -1.5 : 1.5;   // down = hidden ("Procurar Pasta"), up = shown ("Ocultar pastas")
        p.drawPolyline(QPolygonF({c + QPointF(-3.5, dy), c + QPointF(0, -dy), c + QPointF(3.5, dy)}));
        p.setRenderHint(QPainter::Antialiasing, false);
        QFont f = font();
        f.setUnderline(underMouse());
        p.setFont(f);
        p.setPen(pal->text);
        const QRect textR(rtl ? 0 : 22, 0, std::max(0, width() - 22), height());
        p.drawText(textR, Qt::AlignVCenter | (rtl ? Qt::AlignRight : Qt::AlignLeft), fontMetrics().elidedText(stripMnemonic(text()), Qt::ElideMiddle, textR.width()));
        if(hasFocus() && keyFocus_) drawFocusDots(p, rect().adjusted(0, 1, 0, -1), pal->text);
    }
private:
    bool keyFocus_ = false;
};

// ---- the suggestion popup: 19 px rows, no icon, a 19 px strip with the resize grip under the last row (measured, dark) -----------------------------
class FdSuggest final : public QWidget {
public:
    explicit FdSuggest(QWidget* owner): QWidget(owner, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus) {
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setFocusPolicy(Qt::NoFocus);
        setMouseTracking(true);
    }
    const Pal* pal = nullptr;
    std::function<void(int)> clicked;
    void setRows(const QStringList& rows) {
        rows_ = rows;
        row_ = -1;
        first_ = 0;
        applySize();
    }
    void setRow(int row) {
        row_ = row;
        if(row_ >= 0) {
            if(row_ < first_) first_ = row_;
            if(row_ >= first_ + visibleRows()) first_ = row_ - visibleRows() + 1;
        }
        update();
    }
    int row() const { return row_; }
    const QStringList& rows() const { return rows_; }
    void setWidthPx(int w) { width_ = w; applySize(); }
    int visibleRows() const { return std::min<int>(int(rows_.size()), kPopupMaxRows); }
protected:
    void applySize() { setFixedSize(width_, 1 + visibleRows() * kPopupRowH + kPopupGrip + 1); update(); }
    void paintEvent(QPaintEvent*) override {
        if(!pal) return;
        QPainter p(this);
        p.fillRect(rect(), pal->popupBg);
        p.setPen(pal->popupBorder);
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(0.5, 0.5, width() - 1, height() - 1));   // a 1 px line inside the edge at any DPR
        for(int i = 0; i < visibleRows(); ++i) {
            const int idx = first_ + i;
            const QRect r(1, 1 + i * kPopupRowH, width() - 2, kPopupRowH);
            const bool sel = idx == row_;
            if(sel) p.fillRect(r, pal->popupSel);
            p.setPen(sel ? pal->popupSelText : pal->popupText);
            const QRect tr = r.adjusted(5, 0, -4, 0);
            p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(rows_.value(idx), Qt::ElideRight, tr.width()));
        }
        // the resize grip (decoration: the popup is not resizable here)
        p.setPen(pal->popupGrip);
        const int bx = width() - 4, by = height() - 4;
        for(int i = 0; i < 3; ++i) for(int j = 0; j <= i; ++j) p.drawPoint(bx - j * 3, by - (2 - i) * 3);
    }
    void mousePressEvent(QMouseEvent* e) override {
        const int i = (int(e->position().y()) - 1) / kPopupRowH;
        if(e->button() == Qt::LeftButton && i >= 0 && i < visibleRows() && clicked) clicked(first_ + i);
        e->accept();
    }
    void wheelEvent(QWheelEvent* e) override {
        const int maxFirst = std::max(0, int(rows_.size()) - visibleRows());
        first_ = std::clamp(first_ + (e->angleDelta().y() > 0 ? -1 : 1), 0, maxFirst);
        update();
        e->accept();
    }
private:
    QStringList rows_;
    int row_ = -1, first_ = 0, width_ = 292;
};

// ---- the modal boxes: Windows' TaskDialog look (light even in a dark app: the Win32 profile), input shield after they open -------------------------
class Shield final : public QObject {
public:
    explicit Shield(ExplorerMessageBox* box): box_(box) { qApp->installEventFilter(this); }
    ~Shield() override { if(qApp) qApp->removeEventFilter(this); }
    bool eventFilter(QObject* watched, QEvent* event) override {
        QWidget* w = qobject_cast<QWidget*>(watched);
        if(!box_ || !w || (w != box_.data() && !box_->isAncestorOf(w))) return false;
        const QEvent::Type t = event->type();
        if(t == QEvent::Show && w == box_.data()) { clock_.restart(); shown_ = true; }
        if(g_boxShieldMs <= 0 || !shown_ || clock_.elapsed() >= g_boxShieldMs) return false;
        switch(t) {
        case QEvent::KeyPress: case QEvent::KeyRelease: case QEvent::Shortcut: case QEvent::ShortcutOverride:
        case QEvent::MouseButtonPress: case QEvent::MouseButtonDblClick: case QEvent::MouseButtonRelease:
            return true;   // an Enter / letter / click aimed at the field that was here a moment ago answers nothing
        default: return false;
        }
    }
private:
    QPointer<ExplorerMessageBox> box_;
    QElapsedTimer clock_;
    bool shown_ = false;
};

// what the user is asked: returns the id of the button
int runBox(QWidget* owner, const QString& title, const QString& text, bool yesNo) {
    QWidget* top = owner ? owner->window() : nullptr;
    ExplorerMessageBox box(top);
    box.setProfile(ExplorerMessageBoxSpec::Profile::Win32);
    box.setSeverity(ExplorerMessageBox::Severity::Warning);
    box.setTitle(title);
    box.setTextFormat(Qt::PlainText);   // file names are text, never HTML
    box.setText(text);
    if(yesNo) {
        box.addButton(QCoreApplication::translate("ExplorerFileDialog", "&Sim"), ExplorerMessageBox::Role::Accept, QMessageBox::Yes);
        box.addButton(QCoreApplication::translate("ExplorerFileDialog", "&Não"), ExplorerMessageBox::Role::Reject, QMessageBox::No);
        box.setDefaultButton(QMessageBox::No);   // measured: "Não" is the default and has the focus
        box.setEscapeButton(QMessageBox::No);    // Esc never confirms
    } else {
        box.addButton(QCoreApplication::translate("ExplorerFileDialog", "OK"), ExplorerMessageBox::Role::Accept, QMessageBox::Ok);
        box.setDefaultButton(QMessageBox::Ok);
        box.setEscapeButton(QMessageBox::Ok);
    }
    // centred over the dialog (measured), not on the monitor
    box.ensureBuilt();
    if(top && box.panel()) {
        const QSize size = box.panel()->outerSize();
        QPoint at = top->frameGeometry().center() - QPoint(size.width() / 2, size.height() / 2);
        if(QScreen* screen = top->screen()) {
            const QRect avail = screen->availableGeometry();
            at.setX(std::clamp(at.x(), avail.left(), std::max(avail.left(), avail.right() - size.width())));
            at.setY(std::clamp(at.y(), avail.top(), std::max(avail.top(), avail.bottom() - size.height())));
        }
        box.setKeepPosition(true);
        box.move(at);
    }
    Shield shield(&box);
    return box.exec();
}

QString clampShown(QString s) {
    if(s.size() <= kMaxShownChars) return s;
    int n = kMaxShownChars;
    if(s.at(n - 1).isHighSurrogate()) --n;
    return s.left(n) + QChar(0x2026);
}

QString showable(const QString& name) {
    const auto& env = ExplorerFd::environment();
    const QString safe = env.safeText ? env.safeText(name) : PCManFM::explorerSafeText(name);
    return clampShown(safe);
}

QString baseName(const QString& path) {
    const int i = path.lastIndexOf(QLatin1Char('/'));
    return i < 0 ? path : path.mid(i + 1);
}

// ---- the names of a folder for the suggestions ---------------------------------------------------------------------------------------------------
struct Names {
    QStringList names;     // sorted by key
    QStringList keys;      // folded once, lower case and no accents (CrumbIO::foldKey), same order
    bool failed = false;   // timed out / remote / unreadable: nothing to suggest, nothing retried for a while
    QElapsedTimer age;
};

std::shared_ptr<Names> buildNames(const ExplorerFd::Listing& l) {
    auto n = std::make_shared<Names>();
    if(l.timedOut || l.remote) { n->failed = true; return n; }
    std::vector<std::pair<QString, QString>> items;
    items.reserve(size_t(l.names.size()));
    for(const QString& name : l.names) items.emplace_back(PCManFM::CrumbIO::foldKey(name), name);
    std::sort(items.begin(), items.end(), [](const auto& a, const auto& b) { return a.first == b.first ? a.second < b.second : a.first < b.first; });
    n->names.reserve(int(items.size()));
    n->keys.reserve(int(items.size()));
    for(auto& it : items) { n->keys.append(std::move(it.first)); n->names.append(std::move(it.second)); }
    return n;
}

struct WorkerCtx {
    QString dir;
    const ExplorerFd::Fs* fs = nullptr;
    int limit = 0;
    std::function<void(std::shared_ptr<Names>)> deliver;
};

void* workerMain(void* arg) {
    std::unique_ptr<WorkerCtx> ctx(static_cast<WorkerCtx*>(arg));
    const ExplorerFd::Listing listing = ctx->fs->list(ctx->dir, ctx->limit);
    std::shared_ptr<Names> names = buildNames(listing);
    g_liveWorkers.fetch_sub(1);
    ctx->deliver(std::move(names));
    return nullptr;
}

// only the names that start with `prefix` (case / accents ignored), at most kPopupMaxMatches, dot files only when the prefix starts with a dot
QStringList matchesFor(const Names& n, const QString& prefix) {
    QStringList out;
    const QString key = PCManFM::CrumbIO::foldKey(prefix);
    const bool wantHidden = prefix.startsWith(QLatin1Char('.'));
    auto it = std::lower_bound(n.keys.begin(), n.keys.end(), key);
    for(; it != n.keys.end() && it->startsWith(key) && out.size() < kPopupMaxMatches; ++it) {
        const QString& name = n.names.at(int(it - n.keys.begin()));
        if(name.startsWith(QLatin1Char('.')) && !wantHidden) continue;
        out << name;
    }
    return out;
}

}  // namespace

// ==============================================================================================================================================
class ExplorerFdFooter::Private {
public:
    explicit Private(ExplorerFdFooter* owner): q(owner) {}

    ExplorerFdFooter* q;
    ExplorerFd::FileMode fileMode = ExplorerFd::FileMode::AnyFile;
    ExplorerFd::AcceptMode acceptMode = ExplorerFd::AcceptMode::AcceptOpen;
    QString directory;
    QList<ExplorerFd::NameFilter> filters;
    QString defaultSuffix;
    bool confirmOverwrite = true;
    ExplorerFd::Policy policy;
    const ExplorerFd::Fs* fs = nullptr;
    QString typedFilter;
    QHash<int, QString> labelOverrides;   // QFileDialog::DialogLabel -> caller's text

    Pal pal = palFor(false);
    FdCombo* name = nullptr;
    FdCombo* type = nullptr;
    FdButton* accept = nullptr;
    FdButton* cancel = nullptr;
    QLabel* nameLabel = nullptr;
    QLabel* typeLabel = nullptr;
    QShortcut* typeShortcut = nullptr;   // Alt+T while the Type label is hidden (Open)
    FdSuggest* popup = nullptr;
    FdLink* link = nullptr;               // Save as: "Ocultar pastas" / "Procurar Pasta"
    bool foldersHidden = false;

    // what the field shows may be cleaned (hostile names); what is returned is the real one: the field text -> the real strings
    QString overrideText;
    QStringList overrideItems;
    bool hasOverride = false;

    // suggestions
    QHash<QString, std::shared_ptr<Names>> cache;
    QHash<QString, quint64> pending;     // dir -> request id
    quint64 nextRequest = 1;
    QString original;                    // what the user had typed before moving through the rows
    QString dirPart;                     // "Livros/" of "Livros/ca"
    bool navigating = false;             // a row was copied into the field: not a typed change
    bool submitting = false;

    const ExplorerFd::Fs& theFs() const { return fs ? *fs : ExplorerFd::Fs::real(); }
    bool save() const { return acceptMode == AcceptMode::AcceptSave; }
    bool folder() const { return fileMode == FileMode::Directory; }
    QLineEdit* edit() const { return name->lineEdit(); }
    const ExplorerFd::NameFilter* currentFilter() const {
        const int i = type->currentIndex();
        return (i >= 0 && i < filters.size()) ? &filters.at(i) : nullptr;
    }

    void build() {
        name = new FdCombo(q);
        name->setEditable(true);
        name->setInsertPolicy(QComboBox::NoInsert);
        name->setCompleter(nullptr);
        name->setObjectName(QStringLiteral("explorerFdName"));
        edit()->setFrame(false);
        edit()->setMaxLength(policy.maxPathBytes);
        edit()->installEventFilter(q);
        type = new FdCombo(q);
        type->setObjectName(QStringLiteral("explorerFdType"));
        accept = new FdButton(QString(), q);
        accept->setObjectName(QStringLiteral("explorerFdAccept"));
        accept->primary = true;
        accept->setDefault(true);
        cancel = new FdButton(QString(), q);
        cancel->setObjectName(QStringLiteral("explorerFdCancel"));
        link = new FdLink(q);
        link->setObjectName(QStringLiteral("explorerFdFoldersLink"));
        QObject::connect(link, &QPushButton::clicked, q, [this] { q->setFoldersHidden(!foldersHidden); });
        nameLabel = new QLabel(q);
        nameLabel->setTextFormat(Qt::PlainText);
        nameLabel->setBuddy(name);
        typeLabel = new QLabel(q);
        typeLabel->setTextFormat(Qt::PlainText);
        typeLabel->setBuddy(type);
        typeShortcut = new QShortcut(QKeySequence(), q);
        typeShortcut->setContext(Qt::WindowShortcut);
        QObject::connect(typeShortcut, &QShortcut::activated, q, [this] { type->setFocus(Qt::ShortcutFocusReason); });
        QWidget::setTabOrder(name, type);
        QWidget::setTabOrder(type, link);
        QWidget::setTabOrder(link, accept);
        QWidget::setTabOrder(accept, cancel);
        QObject::connect(accept, &QPushButton::clicked, q, [this] { q->submit(); });
        QObject::connect(cancel, &QPushButton::clicked, q, [this] { hidePopup(); Q_EMIT q->rejectRequested(); });
        QObject::connect(type, &QComboBox::activated, q, [this](int index) {
            type->setToolTip(type->currentText());
            Q_EMIT q->filterChanged(index);
        });
        QObject::connect(edit(), &QLineEdit::textEdited, q, [this](const QString& text) { onTextEdited(text); });
        applyTheme();
        applyMode();
    }

    void applyTheme() {
        pal = palFor(ExplorerDialogTheme::paletteIsDark());
        // sheet first, the rest after (a new sheet re-polishes the widget and restores what was saved before the old one)
        q->setStyleSheet(sheetFor(pal));
        {   // the field paints its own fill (FdCombo::paintEvent): the line edit inside it must not paint the palette's Base over it
            QPalette pl = edit()->palette();
            pl.setColor(QPalette::Base, Qt::transparent);
            pl.setColor(QPalette::Text, pal.text);
            pl.setColor(QPalette::Highlight, pal.selection);
            pl.setColor(QPalette::HighlightedText, pal.selectionText);
            edit()->setPalette(pl);
            edit()->setAutoFillBackground(false);
        }
        for(FdCombo* c : {name, type}) c->pal = &pal;
        for(FdButton* b : {accept, cancel}) b->pal = &pal;
        link->pal = &pal;
        link->update();
        if(popup) popup->pal = &pal;
        q->update();
        name->update();
        type->update();
        accept->update();
        cancel->update();
        if(popup) popup->update();
    }

    void applyMode() {
        const bool sv = save(), dir = folder();
        type->setVisible(!dir);
        link->setVisible(sv && !dir);
        if(!(sv && !dir) && foldersHidden) { foldersHidden = false; QTimer::singleShot(0, q, [this] { Q_EMIT q->foldersToggled(false); }); }
        typeLabel->setVisible(sv && !dir);
        typeShortcut->setEnabled(!sv && !dir);
        name->arrow = !dir;
        name->fixLineEdit();
        applyTexts();
        q->setFixedHeight(heightNow());
        relayout();
        q->update();
    }

    void applyTexts() {
        QString nameText, acceptText;
        if(folder()) {
            nameText = QCoreApplication::translate("ExplorerFileDialog", "&Pasta:");
            acceptText = QCoreApplication::translate("ExplorerFileDialog", "Selecionar pasta");
        } else {
            nameText = QCoreApplication::translate("ExplorerFileDialog", "&Nome:");
            acceptText = save() ? QCoreApplication::translate("ExplorerFileDialog", "&Salvar") : QCoreApplication::translate("ExplorerFileDialog", "&Abrir");
        }
        // MEDIDO (w31-ref save-light/RESUMO.md): the Windows pt-BR Save dialog says "Tipo:" too (not "Salvar como tipo:"), so the Portuguese source and every
        // language that has no entry of its own keep the one label of Open; only English tells them apart ("Files of &type:" / "Save as &type:"): Save asks
        // the same source with a disambiguation, and a translator without that entry answers the plain one.
        QString typeText = save() ? QCoreApplication::translate("ExplorerFileDialog", "&Tipo:", "Save dialog: the list of file types (Windows pt-BR says Tipo:, English says Save as type:)")
                                  : QCoreApplication::translate("ExplorerFileDialog", "&Tipo:");
        QString cancelText = QCoreApplication::translate("ExplorerFileDialog", "Cancelar");
        if(labelOverrides.contains(QFileDialog::FileName)) nameText = labelOverrides.value(QFileDialog::FileName);
        if(labelOverrides.contains(QFileDialog::FileType)) typeText = labelOverrides.value(QFileDialog::FileType);
        if(labelOverrides.contains(QFileDialog::Accept)) acceptText = labelOverrides.value(QFileDialog::Accept);
        if(labelOverrides.contains(QFileDialog::Reject)) cancelText = labelOverrides.value(QFileDialog::Reject);
        link->setText(foldersHidden ? QCoreApplication::translate("ExplorerFileDialog", "&Procurar Pasta") : QCoreApplication::translate("ExplorerFileDialog", "&Ocultar pastas"));
        link->hiddenState = foldersHidden;
        nameLabel->setText(nameText);
        typeLabel->setText(typeText);
        accept->setText(acceptText);
        cancel->setText(cancelText);
        // Alt+T also works in Open, where the Type combo has no visible label (measured): a shortcut from the same text
        typeShortcut->setKey(QKeySequence::mnemonic(typeText));
        accept->setToolTip(stripMnemonic(acceptText));   // an elided caption (font 150 %) stays readable
        cancel->setToolTip(stripMnemonic(cancelText));
    }

    // ---- geometry: the measured numbers are the MINIMUM; whatever the font needs beyond them makes the footer grow (never clip) ------------------
    struct Fit {
        int nameH = kNameH, typeH = kTypeH, folderH = kFolderFieldH, btnH = kButtonH;
        int acceptW = kButtonW, cancelW = kButtonW, folderW = kFolderButtonW;
        int nameLabelW = 0, typeLabelW = 0, linkW = 99, linkH = 22;
        int nameLeft = kNameLeft, folderLeft = kFolderFieldLeft, saveLeft = kSaveFieldLeft;
        int typeMinW = kTypeW, typeWantedW = kTypeW;
        int btnY = 0, height = 0;
    };
    static int labelWidth(const QLabel* l) { return std::max(36, int(std::ceil(QFontMetricsF(l->font()).horizontalAdvance(stripMnemonic(l->text())))) + 2); }
    Fit fit() const {
        Fit f;
        const int fh = int(std::ceil(QFontMetricsF(name->font()).height()));
        f.nameH = std::max(kNameH, fh + 4);
        f.typeH = std::max(kTypeH, fh + 4);
        f.folderH = std::max(kFolderFieldH, fh + 4);
        f.btnH = std::max(kButtonH, fh + 6);
        f.acceptW = std::max(kButtonW, accept->sizeHint().width());
        f.cancelW = std::max(kButtonW, cancel->sizeHint().width());
        f.folderW = std::max(kFolderButtonW, accept->sizeHint().width());
        f.linkW = link->sizeHint().width();
        f.linkH = link->sizeHint().height();
        f.nameLabelW = labelWidth(nameLabel);
        f.typeLabelW = labelWidth(typeLabel);
        f.nameLeft = std::max(kNameLeft, f.nameLabelW + 9);
        f.folderLeft = std::max(kFolderFieldLeft, f.nameLabelW + 10);
        f.saveLeft = std::max(kSaveFieldLeft, std::max(f.nameLabelW, f.typeLabelW) + 8);
        f.typeMinW = std::max(kTypeW, f.acceptW + kButtonGap + f.cancelW);
        // the combo's own text: 7 px before, the arrow strip (22 px) after (the paint's text rect)
        f.typeWantedW = std::max(f.typeMinW, int(std::ceil(type->fontMetrics().horizontalAdvance(type->currentText()))) + 7 + 22);
        if(save() && !folder()) { f.btnY = 10 + f.nameH + 1 + f.typeH + 55; }
        else if(folder()) { f.btnY = 10 + f.folderH + 5; }
        else { f.btnY = 9 + std::max(f.nameH, f.typeH) + 5; }
        f.height = f.btnY + f.btnH + 17;
        return f;
    }
    int heightNow() const { return fit().height; }
    // the width under which something would have to overlap or be cut: the dialog never goes below it
    int minimumWidthNow() const {
        const Fit f = fit();
        if(save() && !folder()) return std::max({f.saveLeft + 60 + 5, f.acceptW + kButtonGap + f.cancelW + kRight + 10, 10 + f.linkW + kButtonGap + f.acceptW + kButtonGap + f.cancelW + kRight});
        if(folder()) return std::max(f.folderLeft + 60 + kRight, f.folderW + kButtonGap + f.cancelW + kRight + 10);
        return f.nameLeft + 60 + kButtonGap + f.typeMinW + kRight;
    }

    // every manual placement goes through here: a right-to-left layout mirrors the footer
    void put(QWidget* w, int x, int y, int width, int height) {
        const int total = q->width();
        w->setGeometry(q->isRightToLeft() ? total - x - width : x, y, width, height);
    }
    void placeLabel(QLabel* label, int rightEdge, int fieldTop, int fieldHeight) {
        const QFontMetricsF fm(label->font());
        const int w = labelWidth(label);
        const int h = int(std::ceil(fm.height()));
        put(label, rightEdge - w, fieldTop + (fieldHeight - h) / 2, w, h);
        label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }

    void relayout() {
        if(!name) return;
        const Fit f = fit();
        if(q->minimumHeight() != f.height || q->maximumHeight() != f.height) q->setFixedHeight(f.height);
        const int w = q->width();
        const int right = w - kRight;
        if(save() && !folder()) {
            const int fieldW = std::max(60, w - f.saveLeft - 5);
            put(name, f.saveLeft, 10, fieldW, f.nameH);
            put(type, f.saveLeft, 10 + f.nameH + 1, fieldW, f.typeH);
            placeLabel(nameLabel, f.saveLeft - 4, 10, f.nameH);
            placeLabel(typeLabel, f.saveLeft - 4, 10 + f.nameH + 1, f.typeH);
            put(accept, right - f.cancelW - kButtonGap - f.acceptW, f.btnY, f.acceptW, f.btnH);
            put(cancel, right - f.cancelW, f.btnY, f.cancelW, f.btnH);
            put(link, 10, f.btnY + (f.btnH - f.linkH) / 2 + 3, f.linkW, f.linkH);   // MEASURED: x 10, 99 x 22, 5 px under the buttons' top
        } else if(folder()) {
            put(name, f.folderLeft, 10, std::max(60, right - f.folderLeft), f.folderH);
            placeLabel(nameLabel, f.folderLeft - 5, 10, f.folderH);
            put(accept, right - f.cancelW - kButtonGap - f.folderW, f.btnY, f.folderW, f.btnH);
            put(cancel, right - f.cancelW, f.btnY, f.cancelW, f.btnH);
        } else {
            // the Type combo grows with its text up to 45 % of the footer (the rest is elided in the middle, the tooltip has it all)
            const int typeW = std::max(f.typeMinW, std::min(f.typeWantedW, w * 45 / 100));
            const int typeX = right - typeW;
            put(type, typeX, 9, typeW, f.typeH);
            put(name, f.nameLeft, 9, std::max(60, typeX - kButtonGap - f.nameLeft), f.nameH);
            placeLabel(nameLabel, f.nameLeft - 5, 9, f.nameH);
            put(accept, typeX, f.btnY, f.acceptW, f.btnH);
            put(cancel, right - f.cancelW, f.btnY, f.cancelW, f.btnH);
        }
        name->fixLineEdit();
        type->setToolTip(type->currentText());
        type->setProperty("textFitFullText", type->currentText());   // declared elision (ElideMiddle in the paint): tooltip = the exact text
        q->update();
    }

    // ---- suggestions -------------------------------------------------------------------------------------------------------------------------
    void hidePopup() {
        if(popup) popup->hide();
    }
    bool popupOpen() const { return popup && popup->isVisible(); }

    QString absoluteDirOf(const QString& part) const {
        if(part.isEmpty()) return directory;
        QString d = part;
        if(d.startsWith(QStringLiteral("~/")) && policy.expandTilde) {
            const QString home = ExplorerFd::environment().homeDir.isEmpty() ? QDir::homePath() : ExplorerFd::environment().homeDir;
            d = home + QLatin1Char('/') + d.mid(2);
        } else if(!d.startsWith(QLatin1Char('/'))) {
            if(!policy.allowRelative) return QString();
            d = directory + QLatin1Char('/') + d;
        }
        return QDir::cleanPath(d);
    }

    void onTextEdited(const QString& text) {
        if(navigating) return;
        original = text;
        Q_EMIT q->typedTextChanged(text);
        refresh();
    }

    void refresh() {
        const QString text = edit()->text();
        if(text.isEmpty() || text.contains(QLatin1Char('"')) || !q->isVisible() || !edit()->hasFocus() || directory.isEmpty()) { hidePopup(); return; }
        const int slash = text.lastIndexOf(QLatin1Char('/'));
        dirPart = slash < 0 ? QString() : text.left(slash + 1);
        const QString prefix = slash < 0 ? text : text.mid(slash + 1);
        const QString dir = absoluteDirOf(dirPart);
        if(dir.isEmpty()) { hidePopup(); return; }
        auto it = cache.constFind(dir);
        if(it == cache.constEnd()) {
            request(dir);   // nothing to show until the first answer
            return;
        }
        if(it.value()->age.isValid() && it.value()->age.elapsed() > kNamesCacheMs && !pending.contains(dir)) request(dir);   // refresh behind the old list
        const std::shared_ptr<Names> names = cache.value(dir);
        if(!names || names->failed) { hidePopup(); return; }
        const QStringList rows = matchesFor(*names, prefix);
        if(rows.isEmpty()) { hidePopup(); return; }
        showRows(rows);
    }

    void showRows(const QStringList& rows) {
        if(!popup) {
            popup = new FdSuggest(q);
            popup->pal = &pal;
            popup->clicked = [this](int row) { chooseRow(row, true); };
        }
        if(popup->isVisible() && popup->rows() == rows) return;
        const int width = std::max(60, name->width() - (name->arrow ? 24 : 8));
        popup->setWidthPx(width);
        popup->setRows(rows);
        popup->move(name->mapToGlobal(QPoint(4, name->height() - 4)));   // measured: the top edge is 4 px above the combo's bottom edge
        popup->show();
        popup->raise();
    }

    void markFailed(const QString& dir) {
        auto n = std::make_shared<Names>();
        n->failed = true;
        n->age.start();
        cache.insert(dir, n);
    }

    void request(const QString& dir) {
        if(pending.contains(dir)) return;
        const bool remote = ExplorerFd::environment().isRemoteMount ? ExplorerFd::environment().isRemoteMount(dir) : false;
        if(remote || PCManFM::CrumbIO::isRemoteMountCached(dir.toUtf8())) { markFailed(dir); return; }   // never listed from the GUI side
        if(g_liveWorkers.load() >= kMaxLiveWorkers) { markFailed(dir); return; }
        const quint64 id = nextRequest++;
        QPointer<ExplorerFdFooter> guard(q);
        auto ctx = std::make_unique<WorkerCtx>();
        ctx->dir = dir;
        ctx->fs = &theFs();
        ctx->limit = PCManFM::CrumbIO::kDefaultScanLimit;
        ctx->deliver = [guard, id, dir](std::shared_ptr<Names> names) {
            // from the worker: hop to the GUI thread; the footer may be gone by then
            QMetaObject::invokeMethod(qApp, [guard, id, dir, names] { if(guard) guard->d->arrived(dir, id, names); }, Qt::QueuedConnection);
        };
        g_liveWorkers.fetch_add(1);
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        pthread_t th;
        WorkerCtx* raw = ctx.release();
        const int rc = pthread_create(&th, &attr, &workerMain, raw);
        pthread_attr_destroy(&attr);
        if(rc != 0) {
            g_liveWorkers.fetch_sub(1);
            delete raw;
            markFailed(dir);
            return;
        }
        pending.insert(dir, id);
        // the deadline: a folder that does not list in time is given up (its worker stays lost until it returns, see kMaxLiveWorkers)
        QTimer::singleShot(g_completionTimeoutMs, q, [this, dir, id] {
            if(pending.value(dir) != id) return;
            pending.remove(dir);
            markFailed(dir);
            hidePopup();
        });
    }

    void arrived(const QString& dir, quint64 id, std::shared_ptr<Names> names) {
        if(pending.value(dir) != id) return;   // abandoned (deadline), superseded or the folder changed
        pending.remove(dir);
        names->age.start();
        cache.insert(dir, names);
        if(edit()->hasFocus()) refresh();
    }

    void chooseRow(int row, bool fromMouse) {
        if(!popup || row < 0 || row >= popup->rows().size()) return;
        popup->setRow(row);
        navigating = true;
        edit()->setText(dirPart + popup->rows().at(row));
        edit()->setCursorPosition(int(edit()->text().size()));
        navigating = false;
        if(fromMouse) hidePopup();   // a click fills the field (it does not accept: not measured, the safe reading)
    }

    bool keyInField(QKeyEvent* e) {
        if(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) return false;
        switch(e->key()) {
        case Qt::Key_Return:
        case Qt::Key_Enter:
            hidePopup();
            q->submit();
            return true;
        case Qt::Key_Escape:
            if(popupOpen()) { hidePopup(); return true; }   // only the popup: the dialog stays
            return false;
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
            hidePopup();
            return false;                                    // the focus moves on to the type combo
        case Qt::Key_Down:
            if(!popupOpen()) { refresh(); return popupOpen(); }
            if(popup->row() < popup->rows().size() - 1) chooseRow(popup->row() + 1, false);
            return true;
        case Qt::Key_Up:
            if(!popupOpen() || popup->row() < 0) return false;
            if(popup->row() == 0) {
                popup->setRow(-1);
                navigating = true;
                edit()->setText(original);   // back to the field: what was typed returns
                edit()->setCursorPosition(int(edit()->text().size()));
                navigating = false;
            } else {
                chooseRow(popup->row() - 1, false);
            }
            return true;
        default: return false;
        }
    }

    // ---- what Enter does ---------------------------------------------------------------------------------------------------------------------
    QString boxTitle() const {
        if(folder()) return QCoreApplication::translate("ExplorerFileDialog", "Selecionar pasta");
        return save() ? QCoreApplication::translate("ExplorerFileDialog", "Salvar como") : QCoreApplication::translate("ExplorerFileDialog", "Abrir");
    }
    void backToField() {
        if(QWidget* w = q->window()) w->activateWindow();   // the box closed: the dialog takes the activation back (some window managers do not)
        edit()->setFocus(Qt::OtherFocusReason);              // the text stays; the focus returns to the field
    }
    void say(const QString& first, const QString& message) {
        runBox(q->window(), boxTitle(), showable(first) + QLatin1Char('\n') + message, false);
        backToField();
    }
    void sayNotFound(const QString& typed) {
        const QString shown = typed.contains(QLatin1Char('/')) ? baseName(typed) : typed;   // measured: only the last component
        if(folder()) say(shown, QCoreApplication::translate("ExplorerFileDialog", "O caminho não existe.\nVerifique o caminho e tente novamente."));
        else say(shown, QCoreApplication::translate("ExplorerFileDialog", "Arquivo não encontrado.\nVerifique o nome do arquivo e tente novamente."));
    }
    void sayPathMissing(const QString& typed) {
        say(typed, QCoreApplication::translate("ExplorerFileDialog", "O caminho não existe.\nVerifique o caminho e tente novamente."));
    }
    void sayInvalid(const QString& typed) {
        say(typed, QCoreApplication::translate("ExplorerFileDialog", "O nome do arquivo não é válido."));
    }
    void sayTooLong(const QString& typed) {
        say(typed, QCoreApplication::translate("ExplorerFileDialog",
                                               "A sintaxe do nome do arquivo, do nome do diretório ou do rótulo do volume está incorreta."));
    }
    void sayInaccessible(const QString& typed) {
        say(typed, QCoreApplication::translate("ExplorerFileDialog", "Não foi possível acessar este local.\nVerifique o caminho e tente novamente."));
    }
    bool askOverwrite(const QString& path) {
        const QString text = QCoreApplication::translate("ExplorerFileDialog", "%1 já existe.\nDeseja substituí-lo?").arg(showable(baseName(path)));
        const int id = runBox(q->window(), QCoreApplication::translate("ExplorerFileDialog", "Confirmar Salvar como"), text, true);
        backToField();
        return id == QMessageBox::Yes;
    }

    QStringList typedItems(const QString& text) const {
        if(hasOverride && text == overrideText) return overrideItems;
        return ExplorerFd::typedNamesForMode(text, fileMode);   // measured: without multi-selection `"a" "b"` is ONE name
    }

    // An item that came from the view's selection is a REAL path of an entry that was listed: it does not go through the typed-text rules (a
    // name with a bidi character or a newline is a perfectly good file name there), only through what the file system says now.
    ExplorerFd::Resolved resolveChosen(const QString& path) const {
        ExplorerFd::Resolved r;
        r.path = QDir::cleanPath(path);
        const ExplorerFd::FileFacts f = theFs().lstat(r.path);
        if(f.inconclusive) { r.kind = Typed::Remote; return r; }
        const ExplorerFd::FileFacts st = theFs().stat(r.path);
        if(!f.exists) r.kind = Typed::MissingFile;
        else if(st.exists && st.type == ExplorerFd::FileType::Directory) r.kind = Typed::ExistingFolder;
        else r.kind = Typed::File;
        return r;
    }
    bool itemsAreChosen(const QString& text) const { return hasOverride && text == overrideText && !overrideItems.isEmpty() && overrideItems.first().startsWith(QLatin1Char('/')); }

    void submit() {
        if(submitting) return;
        submitting = true;
        struct Reset { bool& f; ~Reset() { f = false; } } reset{submitting};
        hidePopup();
        const QString text = edit()->text();
        const ExplorerFd::Fs& fsys = theFs();
        if(text.trimmed().isEmpty()) {
            if(folder() && !directory.isEmpty()) acceptFinal({QDir::cleanPath(directory)});   // measured: the button stays enabled and selects the folder shown
            return;
        }
        const QStringList items = typedItems(text);
        QStringList finalPaths;
        for(const QString& item : items) {
            const bool chosen = itemsAreChosen(text);
            ExplorerFd::Resolved r = chosen ? resolveChosen(item) : ExplorerFd::resolveTyped(item, directory, fileMode, acceptMode, fsys, policy);
            if(r.kind == Typed::Empty) { if(items.size() == 1) return; continue; }
            // Save: the default suffix goes on the name BEFORE the existence check (a folder name must still navigate, hence resolve first)
            if(!chosen && save() && !folder() && !defaultSuffix.isEmpty() && (r.kind == Typed::File || r.kind == Typed::MissingFile)) {
                const QString withSuffix = ExplorerFd::withDefaultSuffix(item, defaultSuffix, currentFilter());
                if(withSuffix != item) r = ExplorerFd::resolveTyped(withSuffix, directory, fileMode, acceptMode, fsys, policy);
            }
            const QString shownItem = items.size() == 1 ? item : text;
            switch(r.kind) {
            case Typed::Wildcard:
                if(items.size() != 1) { sayInvalid(text); return; }
                typedFilter = r.filterToApply.isEmpty() ? item : r.filterToApply;
                edit()->selectAll();
                Q_EMIT q->wildcardApplied(typedFilter);
                return;
            case Typed::ExistingFolder:
                if(folder() && items.size() == 1) { finalPaths << r.path; break; }
                if(items.size() == 1 && !folder()) {
                    edit()->clear();
                    hasOverride = false;
                    Q_EMIT q->directoryChanged(r.path);   // measured: a typed folder navigates and the field is cleared
                    return;
                }
                sayInvalid(text);
                return;
            case Typed::File:
                finalPaths << r.path;
                break;
            case Typed::MissingFile:
                if(fileMode == FileMode::AnyFile && !folder()) { finalPaths << r.path; break; }   // Save, or Open of a name that does not exist yet
                sayNotFound(shownItem);
                return;
            case Typed::MissingFolder: sayPathMissing(shownItem); return;
            case Typed::TooLong: sayTooLong(shownItem); return;
            case Typed::Remote: sayInaccessible(shownItem); return;
            case Typed::InvalidName:
            case Typed::NotAllowedHere:
            default: sayInvalid(shownItem); return;
            }
        }
        if(finalPaths.isEmpty()) return;
        if(fileMode != FileMode::ExistingFiles && finalPaths.size() > 1) { sayInvalid(text); return; }
        finalize(finalPaths);
    }

    // The overwrite question is asked about each file AS IT IS NOW (lstat before the box); commit() re-checks the identity right before
    // returning and a path that changed since its answer is asked again (TOCTOU, design 6.2).
    void finalize(const QStringList& finalPaths) {
        const ExplorerFd::Fs& fsys = theFs();
        QList<ExplorerFd::Confirmation> confirmed;
        auto confirmationFor = [&confirmed](const QString& path) -> int {
            for(int i = 0; i < confirmed.size(); ++i) if(confirmed.at(i).path == path) return i;
            return -1;
        };
        auto remember = [&](const QString& path, const ExplorerFd::FileFacts& facts) {
            const int at = confirmationFor(path);
            if(at >= 0) confirmed[at] = ExplorerFd::Confirmation{path, facts};
            else confirmed.append(ExplorerFd::Confirmation{path, facts});
        };
        auto ask = [&](const QString& path) -> bool {
            const ExplorerFd::FileFacts facts = fsys.lstat(path);   // BEFORE the box: "the answer is about the file as it was then"
            if(!askOverwrite(path)) return false;
            remember(path, facts);
            return true;
        };
        for(int round = 0; round < 6; ++round) {
            if(save() && confirmOverwrite) {
                for(const QString& path : finalPaths) {
                    const ExplorerFd::FileFacts facts = fsys.lstat(path);
                    const ExplorerFd::Overwrite now = ExplorerFd::overwritePolicy(facts, true);
                    if(now == ExplorerFd::Overwrite::Refuse) { sayInvalid(baseName(path)); return; }
                    if(now != ExplorerFd::Overwrite::AskUser) continue;
                    const int at = confirmationFor(path);
                    if(at >= 0 && ExplorerFd::sameIdentity(confirmed.at(at).facts, facts)) continue;
                    if(!ask(path)) return;
                }
            }
            const ExplorerFd::Result res = ExplorerFd::commit(finalPaths, confirmed, fileMode, acceptMode, confirmOverwrite, fsys);
            switch(res.status) {
            case ExplorerFd::Result::Status::Accepted:
                acceptFinal(res.paths.isEmpty() ? finalPaths : res.paths);
                return;
            case ExplorerFd::Result::Status::NeedsConfirmation:
            case ExplorerFd::Result::Status::Changed:
                for(const QString& path : res.toConfirm) {
                    const ExplorerFd::FileFacts facts = fsys.lstat(path);
                    if(!facts.exists) { remember(path, facts); continue; }
                    if(!ask(path)) return;
                }
                continue;
            case ExplorerFd::Result::Status::Refused:
            case ExplorerFd::Result::Status::Error:
            default:
                if(!save() && !folder()) sayNotFound(baseName(finalPaths.value(0)));
                else sayInvalid(baseName(finalPaths.value(0)));
                return;
            }
        }
    }

    void acceptFinal(const QStringList& paths) { Q_EMIT q->acceptRequested(paths); }
};

// ==============================================================================================================================================
ExplorerFdFooter::ExplorerFdFooter(QWidget* parent): QWidget(parent), d(new Private(this)) {
    setObjectName(QStringLiteral("ExplorerFdFooter"));
    setMouseTracking(true);
    d->build();
    resize(sizeHint());
}
ExplorerFdFooter::~ExplorerFdFooter() {
    // a worker may still be running: it only touches its own context and posts to the application, guarded by a QPointer
}

int ExplorerFdFooter::heightFor(ExplorerFd::FileMode mode, ExplorerFd::AcceptMode accept) {
    return (accept == AcceptMode::AcceptSave && mode != FileMode::Directory) ? kSaveHeight : kOpenHeight;
}
QSize ExplorerFdFooter::sizeHint() const { return QSize(std::max(704, d->minimumWidthNow()), d->heightNow()); }
QSize ExplorerFdFooter::minimumSizeHint() const { return QSize(d->minimumWidthNow(), d->heightNow()); }
int ExplorerFdFooter::heightNow() const { return d->heightNow(); }

void ExplorerFdFooter::setFileMode(ExplorerFd::FileMode mode) { d->fileMode = mode; d->applyMode(); }
void ExplorerFdFooter::setAcceptMode(ExplorerFd::AcceptMode mode) { d->acceptMode = mode; d->applyMode(); }
void ExplorerFdFooter::setDirectory(const QString& path) {
    d->directory = path;
    d->cache.clear();
    d->pending.clear();
    d->hidePopup();
}
QString ExplorerFdFooter::directory() const { return d->directory; }

void ExplorerFdFooter::setFileName(const QString& text) {
    const QString shown = showable(text);   // display only; what Enter resolves is the real text
    d->hasOverride = shown != text;
    d->overrideText = shown;
    d->overrideItems = QStringList{text};
    d->navigating = true;
    d->edit()->setText(shown);
    d->navigating = false;
    d->hidePopup();
    if(d->save()) d->edit()->selectAll();   // measured: the whole name is selected, extension included
}
QString ExplorerFdFooter::fileName() const { return d->edit()->text(); }

void ExplorerFdFooter::setNameFilters(const QList<ExplorerFd::NameFilter>& filters) {
    d->filters = filters;
    QSignalBlocker block(d->type);
    d->type->clear();
    for(const auto& f : filters) d->type->addItem(f.display.isEmpty() ? f.label : f.display);
    d->type->setToolTip(d->type->currentText());
}
void ExplorerFdFooter::setCurrentFilter(int index) {
    QSignalBlocker block(d->type);
    d->type->setCurrentIndex(index);
    d->type->setToolTip(d->type->currentText());
}
int ExplorerFdFooter::currentFilter() const { return d->type->currentIndex(); }
void ExplorerFdFooter::setDefaultSuffix(const QString& suffix) { d->defaultSuffix = suffix; }
void ExplorerFdFooter::setConfirmOverwrite(bool on) { d->confirmOverwrite = on; }
void ExplorerFdFooter::setPolicy(const ExplorerFd::Policy& policy) {
    d->policy = policy;
    d->edit()->setMaxLength(policy.maxPathBytes);
}
void ExplorerFdFooter::setFs(const ExplorerFd::Fs* fs) {
    d->fs = fs;
    d->cache.clear();
    d->pending.clear();
}
void ExplorerFdFooter::setLabelText(QFileDialog::DialogLabel label, const QString& text) {
    if(text.isEmpty()) d->labelOverrides.remove(int(label));
    else d->labelOverrides.insert(int(label), text);   // labels are PlainText and the buttons paint plain text
    d->applyTexts();
    d->relayout();
    update();
}

void ExplorerFdFooter::setSelectionFromView(const QStringList& absolutePaths, int focusIndex) {
    if(absolutePaths.isEmpty()) return;
    QStringList shown;
    for(const QString& p : absolutePaths) shown << showable(baseName(p));
    QString text;
    if(shown.size() == 1) {
        text = shown.first();
    } else {
        // measured: every name between quotes, separated by a space; the item WITH FOCUS first, then the others in list order. The answer stays in
        // list order while the field is untouched (overrideItems below), as the Windows dialog returned it.
        text = ExplorerFd::selectionFieldText(shown, focusIndex);
    }
    d->hasOverride = true;
    d->overrideText = text;
    d->overrideItems = absolutePaths;           // what Enter resolves while the text is untouched: the REAL paths
    d->navigating = true;
    d->edit()->setText(text);
    d->navigating = false;
    d->hidePopup();
}

QComboBox* ExplorerFdFooter::nameCombo() const { return d->name; }
QPushButton* ExplorerFdFooter::foldersLink() const { return d->link; }
bool ExplorerFdFooter::foldersHidden() const { return d->foldersHidden; }
void ExplorerFdFooter::setFoldersHidden(bool hidden) {
    if(hidden == d->foldersHidden) return;
    if(hidden && !(d->save() && !d->folder())) return;   // only Save as has the link
    d->foldersHidden = hidden;
    d->applyTexts();
    d->relayout();
    updateGeometry();
    Q_EMIT foldersToggled(hidden);
}
QComboBox* ExplorerFdFooter::typeCombo() const { return d->type; }
QPushButton* ExplorerFdFooter::acceptButton() const { return d->accept; }
QPushButton* ExplorerFdFooter::cancelButton() const { return d->cancel; }
void ExplorerFdFooter::submit() { d->submit(); }
QString ExplorerFdFooter::typedFilter() const { return d->typedFilter; }

bool ExplorerFdFooter::suggestionsOpen() const { return d->popupOpen(); }
QStringList ExplorerFdFooter::suggestions() const { return d->popup && d->popup->isVisible() ? d->popup->rows() : QStringList(); }
int ExplorerFdFooter::suggestionRow() const { return d->popup ? d->popup->row() : -1; }
QWidget* ExplorerFdFooter::suggestionPopup() const { return d->popup; }

void ExplorerFdFooter::setBoxShieldMsForTesting(int ms) { g_boxShieldMs = ms; }
int ExplorerFdFooter::boxShieldMs() { return g_boxShieldMs; }
void ExplorerFdFooter::setCompletionTimeoutMsForTesting(int ms) { g_completionTimeoutMs = ms > 0 ? ms : kDefaultCompletionTimeoutMs; }

void ExplorerFdFooter::paintEvent(QPaintEvent*) {
    QPainter p(this);
    if(d->save() && !d->folder()) {
        const int upper = d->fit().btnY - (113 - kSaveUpperHeight);   // 100 px at the measured size, it follows the rows when a bigger font made them taller
        p.fillRect(QRect(0, 0, width(), upper), d->pal.upper);
        p.fillRect(QRect(0, upper, width(), height() - upper), d->pal.strip);
    } else {
        p.fillRect(rect(), d->pal.strip);
    }
    // the size grip in the lower right corner (MEASURED: three rows of dots, 3 px apart, 4 px from the corner; it resizes like the frame edges)
    p.setPen(d->pal.dark ? QColor(0x9B, 0x9B, 0x9B) : QColor(0x8C, 0x8C, 0x8C));
    for(int row = 0; row < 3; ++row)
        for(int k = 0; k <= row; ++k) {
            const int x = isRightToLeft() ? 4 + 3 * (2 - row + k) : width() - 5 - 3 * (2 - row + k);
            p.drawPoint(x, height() - 5 - 3 * (2 - row));
        }
}

QRect ExplorerFdFooter::gripRect() const {
    return isRightToLeft() ? QRect(0, height() - 16, 16, 16) : QRect(width() - 16, height() - 16, 16, 16);
}
void ExplorerFdFooter::mouseMoveEvent(QMouseEvent* e) {
    setCursor(gripRect().contains(e->pos()) ? (isRightToLeft() ? Qt::SizeBDiagCursor : Qt::SizeFDiagCursor) : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(e);
}
void ExplorerFdFooter::mousePressEvent(QMouseEvent* e) {
    if(e->button() == Qt::LeftButton && gripRect().contains(e->pos()) && window() && window()->windowHandle()) {
        window()->windowHandle()->startSystemResize(isRightToLeft() ? (Qt::LeftEdge | Qt::BottomEdge) : (Qt::RightEdge | Qt::BottomEdge));
        e->accept();
        return;
    }
    QWidget::mousePressEvent(e);
}

QSize ExplorerFdFooter::gripSize() { return QSize(16, 16); }
void ExplorerFdFooter::resizeEvent(QResizeEvent* e) {
    QWidget::resizeEvent(e);
    d->relayout();
}

void ExplorerFdFooter::changeEvent(QEvent* e) {
    QWidget::changeEvent(e);
    switch(e->type()) {
    case QEvent::LanguageChange:
        d->applyTexts();
        d->relayout();
        break;
    case QEvent::FontChange:
        d->relayout();
        updateGeometry();
        break;
    default: break;
    }
}

bool ExplorerFdFooter::event(QEvent* e) {
    if(e->type() == QEvent::ApplicationPaletteChange || e->type() == QEvent::PaletteChange) {
        // Qt resolves every widget's palette AFTER this event: one turn later (the sheet first, then what depends on it); only when the scheme changed
        QTimer::singleShot(0, this, [this] { if(ExplorerDialogTheme::paletteIsDark() != d->pal.dark) d->applyTheme(); });
    }
    return QWidget::event(e);
}

void ExplorerFdFooter::hideEvent(QHideEvent* e) {
    d->hidePopup();
    QWidget::hideEvent(e);
}

bool ExplorerFdFooter::eventFilter(QObject* watched, QEvent* e) {
    if(d && d->name && watched == d->edit()) {
        switch(e->type()) {
        case QEvent::KeyPress:
            if(d->keyInField(static_cast<QKeyEvent*>(e))) return true;
            break;
        case QEvent::FocusOut:
            d->hidePopup();
            d->name->update();
            break;
        case QEvent::FocusIn:
            d->name->update();
            break;
        default: break;
        }
    }
    return QWidget::eventFilter(watched, e);
}
