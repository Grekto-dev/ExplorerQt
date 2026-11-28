// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorermessagebox.h"
#include "explorerdialogchrome.h"
#include "explorertextfit.h"

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFontInfo>
#include <QFontMetrics>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSvgRenderer>
#include <QTextDocumentFragment>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <typeinfo>

using Spec = ExplorerMessageBoxSpec;

// ------------------------------------------------------------------------------------------------------------------------------
// Spec rules
// ------------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int kFirstNamed = ExplorerMessageBoxSpec::kFirstNamedId;
bool isStandard(int id) { return id > 0 && id < kFirstNamed; }

Spec::Role roleOfStandard(QMessageBox::StandardButton b) {
    switch(b) {
    case QMessageBox::Ok: case QMessageBox::Open: case QMessageBox::Save: case QMessageBox::SaveAll: case QMessageBox::Yes:
    case QMessageBox::YesToAll: case QMessageBox::Retry: case QMessageBox::Ignore:
        return Spec::Role::Accept;
    case QMessageBox::No: case QMessageBox::NoToAll: case QMessageBox::Cancel: case QMessageBox::Abort: case QMessageBox::Close:
        return Spec::Role::Reject;
    case QMessageBox::Discard:
        return Spec::Role::Destructive;
    default:
        return Spec::Role::Normal;
    }
}

QString stripMnemonic(QString s) {
    s.replace(QStringLiteral("&&"), QStringLiteral("\x01"));
    s.remove(QLatin1Char('&'));
    s.replace(QLatin1Char('\x01'), QLatin1Char('&'));
    return s;
}
}  // namespace

int Spec::standardRank(int id) {
    switch(id) {
    case QMessageBox::Ok: return 10;
    case QMessageBox::Save: return 11;
    case QMessageBox::SaveAll: return 12;
    case QMessageBox::Open: return 13;
    case QMessageBox::Yes: return 20;
    case QMessageBox::YesToAll: return 21;
    case QMessageBox::No: return 22;
    case QMessageBox::NoToAll: return 23;
    case QMessageBox::Abort: return 30;
    case QMessageBox::Retry: return 31;
    case QMessageBox::Ignore: return 32;
    case QMessageBox::Discard: return 40;
    case QMessageBox::Apply: return 41;
    case QMessageBox::Reset: return 42;
    case QMessageBox::RestoreDefaults: return 43;
    case QMessageBox::Close: return 44;
    case QMessageBox::Cancel: return 90;
    case QMessageBox::Help: return 99;
    default: return 60;
    }
}

// The mnemonics Windows' MessageBox shows (M-A / M-B captures): "&Sim" and "&Nao" are underlined, "OK" and "Cancelar" are not. Qt's text of a
// standard button depends on the platform theme ("&Yes", "_Yes" -> "&Yes", a bare "Cancel" or an underlined "&Cancel"), so the four measured
// ones are normalised; the others keep the theme's text.
static QString windowsMnemonic(int id, QString text) {
    if(id == QMessageBox::Ok || id == QMessageBox::Cancel) return stripMnemonic(text);
    if((id == QMessageBox::Yes || id == QMessageBox::No) && !text.contains(QLatin1Char('&')) && !text.isEmpty()) return QLatin1Char('&') + text;
    return text;
}

Spec::Button Spec::standard(QMessageBox::StandardButton button, const QString& text) {
    Button b;
    b.id = int(button);
    b.role = roleOfStandard(button);
    if(!text.isEmpty()) {
        b.text = text;
    } else {   // Qt's own translated text (qt_<locale>.qm), mnemonic included
        const QDialogButtonBox::StandardButtons flag{int(button)};
        QDialogButtonBox box(flag);
        if(QAbstractButton* real = box.button(QDialogButtonBox::StandardButton(int(button)))) b.text = real->text();
    }
    b.text = windowsMnemonic(b.id, b.text);
    return b;
}

QList<Spec::Button> Spec::orderedButtons() const {
    auto rank = [](const Button& b) {
        if(isStandard(b.id)) return standardRank(b.id);
        switch(b.role) {
        case Role::Accept: return 50;
        case Role::Normal: return 60;
        case Role::Destructive: return 70;
        case Role::Reject: return 80;
        }
        return 60;
    };
    QList<Button> out = buttons;
    std::stable_sort(out.begin(), out.end(), [&](const Button& a, const Button& b) { return rank(a) < rank(b); });
    return out;
}

int Spec::resolvedEscapeId() const {
    auto has = [&](int id) { return std::any_of(buttons.begin(), buttons.end(), [&](const Button& b) { return b.id == id; }); };
    if(escapeId == -2) return -1;                 // declared: none
    if(escapeId != -1 && has(escapeId)) return escapeId;
    if(has(QMessageBox::Cancel)) return QMessageBox::Cancel;
    if(buttons.size() == 1) return buttons.first().id;
    // A lone negative button (No / Abort ...): the Explorer's own boxes (Profile::Shell: "Renomear Arquivo" and "Excluir Arquivo", M-B:
    // Esc and the X = Não) close with it; Windows' MessageBox with Sim / Não does NOT (measured by M-A: X disabled, Esc and Alt+F4
    // ignored). Stock Qt closes a Yes / No QMessageBox with No, so the filter enforces the Win32 rule itself.
    if(profile == Profile::Win32) return -1;
    int reject = -1, rejects = 0;
    for(const Button& b : buttons) if(b.role == Role::Reject) { reject = b.id; ++rejects; }
    return rejects == 1 ? reject : -1;
}

int Spec::resolvedDefaultId() const {
    if(buttons.isEmpty()) return -1;
    auto has = [&](int id) { return std::any_of(buttons.begin(), buttons.end(), [&](const Button& b) { return b.id == id; }); };
    if(defaultId != -1 && has(defaultId)) return defaultId;
    const QList<Button> ordered = orderedButtons();
    // Windows' MessageBox (Win32) defaults to its FIRST button whatever the icon (M-A: Sim in Yes / No with the warning and error icons too),
    // as stock Qt does; the safe default is the Explorer's own boxes' rule.
    if(safeDefault && profile != Profile::Win32 && (severity == Severity::Warning || severity == Severity::Critical)) {
        // A "Yes / No" style question with something irreversible behind Yes: the default is the negative answer.
        const bool risky = std::any_of(buttons.begin(), buttons.end(), [](const Button& b) {
            return b.role == Role::Destructive || b.id == QMessageBox::Yes || b.id == QMessageBox::YesToAll; });
        if(risky) {
            if(has(QMessageBox::No)) return QMessageBox::No;
            const int esc = resolvedEscapeId();
            for(const Button& b : buttons) if(b.id == esc && b.role == Role::Reject) return esc;
            for(const Button& b : ordered) if(b.role == Role::Reject) return b.id;
        }
    }
    for(const Button& b : ordered) if(b.role == Role::Accept) return b.id;   // Windows: the first button
    for(const Button& b : ordered) if(b.role != Role::Destructive) return b.id;
    return ordered.first().id;
}

ExplorerMessageBoxMetrics ExplorerMessageBoxMetrics::of(Spec::Profile profile) {
    ExplorerMessageBoxMetrics m{};
    m.titleHeight = 31;
    m.iconSize = 32;
    m.iconSlotW = m.iconSlotH = 0;
    m.dataGap = 12; m.thumbW = 40; m.thumbH = 52; m.fixedLines = false;
    if(profile == Spec::Profile::Confirm) {
        // "Excluir Arquivo" (M-B, frame px = measured px; the strip is part of the body): icon slot 37 x 39 at (12, 42), the question at
        // (61, 42) 410 px wide, the 60 x 60 thumbnail at (61, 68) and the data lines at x = 132 with a 15 px pitch, the buttons 89 x 26 (87 x 24
        // drawn) with their top 15 px under the content: 482 x 182 with four data lines, 482 x 212 with six, 482 x 111 without any.
        m.iconSlotW = 37; m.iconSlotH = 39;
        m.iconX = 12; m.iconTop = 11; m.textX = 61; m.textXNoIcon = 61; m.textTop = 11; m.textRight = 11; m.textRightNoIcon = 11; m.textBottom = 15;
        m.instructionTop = 11; m.minBodyHeight = 0; m.footerPadTop = 0; m.footerPadBottom = 12; m.buttonHeight = 26; m.buttonMinWidth = 89; m.buttonGap = 12;
        m.buttonRight = 16; m.buttonLeftMin = 16; m.buttonTextPad = 14; m.footerSeparator = 0; m.maxTextWidth = 410; m.minWidth = 482;
        m.buttonInset = 1; m.buttonGapAlt = 0; m.minWidthWithIcon = 0; m.textTopCentered = -1; m.multiLineAtIconTop = false;
        m.dataThumbX = 0; m.dataTextX = 71; m.dataLinePitch = 15; m.dataGap = 11; m.thumbW = 60; m.thumbH = 60; m.fixedLines = true;
        return m;
    }
    if(profile == Spec::Profile::Win32) {
        // MessageBox() of Windows 11 (VM, session M-A, .state/p8/w8-ref/M-A/RESUMO.md). Client coordinates + the 1 px border = frame:
        // icon 32 x 32 at client (21, 23); text at x = 62 (one line: y = 33, centred on the icon; taller than the icon: y = 23), at most
        // 320 px wide, 28 px of air to its right, 20-21 under it; body = 23 + max(32, text) + 21 (78 with an icon and one line); strip 42 px
        // #F0F0F0 without a line, slot 75 x 23 (73 x 21 drawn) at strip top + 10, gaps 8/9, 15 px (slot) from the right edge, the row
        // starting at 27 px from the left at least; widths 152 / 200 / 284 for 1 / 2 / 3 buttons with an icon and a short text.
        m.iconX = 22; m.iconTop = 23; m.textX = 63; m.textXNoIcon = 12; m.textTop = 23; m.textRight = 29; m.textRightNoIcon = 29; m.textBottom = 21; m.instructionTop = 23;
        m.minBodyHeight = 78; m.footerPadTop = 10; m.footerPadBottom = 9; m.buttonHeight = 23; m.buttonMinWidth = 75; m.buttonGap = 8;
        m.buttonRight = 16; m.buttonLeftMin = 28; m.buttonTextPad = 14; m.footerSeparator = 0; m.maxTextWidth = 320; m.minWidth = 119;
        m.buttonInset = 1; m.buttonGapAlt = 1; m.minWidthWithIcon = 154; m.textTopCentered = 2; m.multiLineAtIconTop = true;
    } else {
        // "Renomear" / "Renomear Arquivo" (VM, light): frame 544 x 147, strip 31, body 75 (two paragraphs), line #DFDFDF, strip 39 (9 + 21
        // + 9), buttons 66 x 21 8 px apart ending 12 px before the right edge; text x = 53, 21 px of air to its right. Without an icon
        // ("Renomear Arquivo", 352 x 149): text x = 11, 15 px of air, a 12 pt #003399 instruction 10 px under the strip, then the 9 pt text.
        m.iconX = 11; m.iconTop = 10; m.textX = 53; m.textXNoIcon = 11; m.textTop = 16; m.textRight = 21; m.textRightNoIcon = 15; m.textBottom = 13; m.instructionTop = 10;
        m.minBodyHeight = 52; m.footerPadTop = 9; m.footerPadBottom = 9; m.buttonHeight = 21; m.buttonMinWidth = 66; m.buttonGap = 8;
        m.buttonRight = 12; m.buttonLeftMin = 12; m.buttonTextPad = 14; m.footerSeparator = 1; m.maxTextWidth = 480; m.minWidth = 164;
        m.buttonInset = 0; m.buttonGapAlt = 0; m.minWidthWithIcon = 0; m.textTopCentered = -1; m.multiLineAtIconTop = false;
    }
    m.dataThumbX = 9; m.dataTextX = 71; m.dataLinePitch = 15;   // 15 px = Segoe UI 9 pt line; the panel raises it to the font's line
    return m;
}

// ------------------------------------------------------------------------------------------------------------------------------
// Hand-drawn severity icons (own forms, no Windows asset); colours and proportions fitted by eye against the M-A 32 px icons.
// ------------------------------------------------------------------------------------------------------------------------------
namespace {
const char* kSvgHead = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 32 32\">";
// Flat Windows 11 style, redrawn from the M-A icons by eye: disc #E9601F -> #DB4207 with a thin white X; triangle #FFE000 -> #FFBC00 with
// an orange edge and a near-black mark; discs #1697E0 -> #047ED6 with a white i / ?.
const char* kSvgCritical =
    "<defs><linearGradient id=\"d\" x1=\"0\" y1=\"0\" x2=\"0.15\" y2=\"1\"><stop offset=\"0\" stop-color=\"#ea6322\"/><stop offset=\"1\" stop-color=\"#d94106\"/></linearGradient></defs>"
    "<circle cx=\"16\" cy=\"16\" r=\"15.6\" fill=\"url(#d)\"/>"
    "<path d=\"M10.2 10.2 L21.8 21.8 M21.8 10.2 L10.2 21.8\" stroke=\"#fafafa\" stroke-width=\"2.3\" stroke-linecap=\"butt\" fill=\"none\"/>";
const char* kSvgWarning =
    "<defs><linearGradient id=\"y\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\"><stop offset=\"0\" stop-color=\"#ffe000\"/><stop offset=\"1\" stop-color=\"#ffbc00\"/></linearGradient></defs>"
    "<path d=\"M16 1.2 C16.8 1.2 17.4 1.6 17.8 2.3 L31 26.6 C31.9 28.3 30.8 30.2 28.9 30.2 H3.1 C1.2 30.2 0.1 28.3 1 26.6 L14.2 2.3 C14.6 1.6 15.2 1.2 16 1.2 Z\" fill=\"url(#y)\" stroke=\"#dc9506\" stroke-width=\"0.9\" stroke-linejoin=\"round\"/>"
    "<rect x=\"14.9\" y=\"9\" width=\"2.2\" height=\"12\" rx=\"0.3\" fill=\"#1b1b1b\"/>"
    "<rect x=\"14.8\" y=\"23.4\" width=\"2.4\" height=\"2.4\" rx=\"0.4\" fill=\"#1b1b1b\"/>";
const char* kBlueDisc =
    "<defs><linearGradient id=\"b\" x1=\"0\" y1=\"0\" x2=\"0.15\" y2=\"1\"><stop offset=\"0\" stop-color=\"#1798e1\"/><stop offset=\"1\" stop-color=\"#047dd5\"/></linearGradient></defs>"
    "<circle cx=\"16\" cy=\"16\" r=\"15.6\" fill=\"url(#b)\"/>";
const char* kMarkInfo =
    "<rect x=\"14.9\" y=\"7.8\" width=\"2.2\" height=\"2.6\" rx=\"0.3\" fill=\"#ffffff\"/>"
    "<rect x=\"14.9\" y=\"12.6\" width=\"2.2\" height=\"11.8\" rx=\"0.3\" fill=\"#ffffff\"/>";
const char* kMarkQuestion =
    "<path d=\"M11.6 12 C11.6 9.3 13.4 7.9 16.1 7.9 C18.7 7.9 20.5 9.4 20.5 11.6 C20.5 13.5 19.4 14.4 18.2 15.3 C17.2 16.1 16.9 16.7 16.9 18.4\" stroke=\"#ffffff\" stroke-width=\"2.2\" fill=\"none\" stroke-linecap=\"butt\"/>"
    "<rect x=\"15.4\" y=\"21.6\" width=\"2.4\" height=\"2.6\" rx=\"0.3\" fill=\"#ffffff\"/>";

QByteArray svgFor(Spec::Severity s) {
    QByteArray b(kSvgHead);
    switch(s) {
    case Spec::Severity::Critical: b += kSvgCritical; break;
    case Spec::Severity::Warning: b += kSvgWarning; break;
    case Spec::Severity::Information: b += kBlueDisc; b += kMarkInfo; break;
    case Spec::Severity::Question: b += kBlueDisc; b += kMarkQuestion; break;
    case Spec::Severity::None: return QByteArray();
    }
    b += "</svg>";
    return b;
}
}  // namespace

QPixmap ExplorerMessageBoxPanel::severityPixmap(Spec::Severity severity, int logicalSize, qreal dpr) {
    if(severity == Spec::Severity::None) return QPixmap();
    static QHash<quint64, QPixmap> cache;
    const quint64 key = (quint64(int(severity)) << 48) | (quint64(logicalSize) << 32) | quint64(qRound(dpr * 100));
    const auto it = cache.constFind(key);
    if(it != cache.constEnd()) return *it;
    QSvgRenderer renderer(svgFor(severity));
    const int px = std::max(1, qRound(logicalSize * dpr));
    QImage img(px, px, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        renderer.render(&p, QRectF(0, 0, px, px));
    }
    img.setDevicePixelRatio(dpr);
    const QPixmap pm = QPixmap::fromImage(img);
    cache.insert(key, pm);
    return pm;
}

void ExplorerMessageBoxPanel::paintIcon(QPainter* painter, const QRectF& target, Spec::Severity severity, const QPixmap& custom, qreal dpr) {
    if(!custom.isNull()) {
        const QSizeF logical = QSizeF(custom.size()) / std::max<qreal>(1.0, custom.devicePixelRatio());
        const QSizeF fitted = logical.scaled(target.size(), Qt::KeepAspectRatio);
        const QRectF at(target.x() + (target.width() - fitted.width()) / 2, target.y() + (target.height() - fitted.height()) / 2, fitted.width(), fitted.height());
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->drawPixmap(at, custom, QRectF(QPointF(0, 0), QSizeF(custom.size())));
        return;
    }
    const QPixmap pm = severityPixmap(severity, qRound(target.width()), dpr);
    if(!pm.isNull()) painter->drawPixmap(target.topLeft(), pm);
}

// ------------------------------------------------------------------------------------------------------------------------------
// Push button
// ------------------------------------------------------------------------------------------------------------------------------
namespace {
class MsgButton final : public QAbstractButton, public PCManFM::TextFitProvider {
public:
    static constexpr int kGlyph = 16, kGlyphGap = 4;
    MsgButton(const QString& text, const ExplorerDialogTheme* theme, QWidget* parent) : QAbstractButton(parent), theme_(theme) {
        setText(text);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::ArrowCursor);
    }
    void setDefaultLook(bool on) { default_ = on; update(); }
    void setInset(int px) { inset_ = px; update(); }
    QList<PCManFM::TextFitCell> textFitCells() const override {
        return {{stripMnemonic(text()), QRectF(rect()).adjusted(6, 0, -6, 0), false, QString(), false}};
    }
    QSize naturalSize(int minWidth, int minHeight, int pad) const {
        const QFontMetrics fm(font());
        const int glyph = icon().isNull() ? 0 : kGlyph + kGlyphGap;   // a button with a glyph (the UAC shield of "Continuar") is that much wider
        return QSize(std::max(minWidth, fm.horizontalAdvance(stripMnemonic(text())) + glyph + 2 * pad), std::max(minHeight, fm.height() + 4));
    }
    QSize sizeHint() const override { return size().isEmpty() ? naturalSize(66, 21, 14) : size(); }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal px = 1.0 / std::max<qreal>(1.0, devicePixelRatioF());
        const bool on = isEnabled();
        const bool pressed = on && isDown();
        const bool hot = on && !pressed && underMouse();
        QColor fill = theme_->msgButtonFill, border = theme_->msgButtonBorder, bottom = theme_->msgButtonBorderBottom;
        if(on && default_) { border = theme_->msgDefaultBorder; bottom = theme_->dark ? QColor(229, 229, 229) : theme_->accentDark; }
        if(pressed) { fill = theme_->msgButtonPressed; border = bottom = theme_->msgButtonPressedBorder; }
        else if(hot) { fill = theme_->msgButtonHover; border = bottom = theme_->msgButtonHoverBorder; }
        // The outline is snapped to the DEVICE pixel grid (at 150 % a logical 1 px line at an odd offset straddles two device rows and blurs to
        // half its contrast: the border of a dark button then drops under 3:1 against its strip): the button's edges in window device pixels
        // are rounded, and the fill / border / bottom row are drawn in device units.
        const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
        const QPointF origin = QPointF(mapTo(window(), QPoint(0, 0))) * dpr;
        auto snap = [&](qreal logical, qreal o) { return std::round(o + logical * dpr) - o; };
        const QRectF dbox(QPointF(snap(inset_, origin.x()), snap(inset_, origin.y())), QPointF(snap(width() - inset_, origin.x()), snap(height() - inset_, origin.y())));
        const QRectF r = dbox.adjusted(0.5, 0.5, -0.5, -0.5);
        p.save();
        p.scale(1.0 / dpr, 1.0 / dpr);
        p.setPen(QPen(border, 1));
        p.setBrush(fill);
        p.drawRoundedRect(r, 3 * dpr, 3 * dpr);
        if(bottom != border) {   // the 1 px darker bottom row of the Windows 11 push button
            p.setPen(QPen(bottom, 1));
            p.drawLine(QPointF(r.left() + 3 * dpr, r.bottom()), QPointF(r.right() - 3 * dpr, r.bottom()));
        }
        p.restore();
        p.setPen(on ? theme_->text : theme_->msgDisabledText);
        if(icon().isNull()) {
            p.drawText(QRectF(rect()), Qt::AlignCenter | Qt::TextShowMnemonic, text());   // "&Sim": the S is underlined (M-A and M-B captures)
        } else {   // glyph + text centred as one block (L4: the shield of "Continuar")
            const qreal tw = QFontMetricsF(font()).horizontalAdvance(stripMnemonic(text()));
            const qreal x0 = std::floor((width() - (kGlyph + kGlyphGap + tw)) / 2);
            icon().paint(&p, QRect(int(x0), (height() - kGlyph) / 2, kGlyph, kGlyph), Qt::AlignCenter, on ? QIcon::Normal : QIcon::Disabled);
            p.drawText(QRectF(x0 + kGlyph + kGlyphGap, 0, tw + 4, height()), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextShowMnemonic, text());
        }
        if(on && hasFocus()) {   // dotted focus rectangle 2 px inside the border
            QPen dots(theme_->msgFocusDots, px, Qt::DotLine);
            p.setPen(dots);
            p.setBrush(Qt::NoBrush);
            p.setRenderHint(QPainter::Antialiasing, false);
            p.drawRect(QRectF(rect()).adjusted(inset_, inset_, -inset_, -inset_).adjusted(2.5, 2.5, -2.5, -2.5));
        }
    }
    void keyPressEvent(QKeyEvent* e) override {
        switch(e->key()) {
        case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space:
            if(!e->isAutoRepeat()) click();
            return;
        case Qt::Key_Left: case Qt::Key_Up: focusPreviousChild(); return;
        case Qt::Key_Right: case Qt::Key_Down: focusNextChild(); return;
        default: break;
        }
        e->ignore();   // Esc and the rest go to the host dialog
    }
    void focusInEvent(QFocusEvent* e) override { QAbstractButton::focusInEvent(e); update(); }
    void focusOutEvent(QFocusEvent* e) override { QAbstractButton::focusOutEvent(e); update(); }
    void enterEvent(QEnterEvent* e) override { QAbstractButton::enterEvent(e); update(); }
    void leaveEvent(QEvent* e) override { QAbstractButton::leaveEvent(e); update(); }

private:
    const ExplorerDialogTheme* theme_;
    bool default_ = false;
    int inset_ = 0;
};
}  // namespace

// ------------------------------------------------------------------------------------------------------------------------------
// Panel
// ------------------------------------------------------------------------------------------------------------------------------
namespace {
bool mightBeRich(const QString& t, Qt::TextFormat f) { return f == Qt::RichText || (f == Qt::AutoText && Qt::mightBeRichText(t)); }

int longestWord(const QString& text, Qt::TextFormat f, const QFontMetrics& fm) {
    const QString plain = mightBeRich(text, f) ? QTextDocumentFragment::fromHtml(text).toPlainText() : text;
    int best = 0;
    for(const QString& w : plain.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts)) best = std::max(best, fm.horizontalAdvance(w));
    return best;
}

// The screen a box belongs to (its owner's, else the cursor's, else the primary one).
const QScreen* screenFor(const QWidget* reference) {
    const QWidget* owner = reference ? reference->window() : nullptr;
    const QScreen* screen = owner ? owner->screen() : nullptr;
    if(!screen) screen = QGuiApplication::screenAt(QCursor::pos());
    if(!screen) screen = QGuiApplication::primaryScreen();
    return screen;
}

// A word that is longer than the text column breaks anywhere: a zero-width space gives QLabel the break opportunity it lacks (it only breaks at
// spaces and hyphens, so a 255-character name made the box wider than the monitor). Tags and entities of a rich text are left alone.
QString breakLongWords(const QString& text, bool rich, const QFontMetrics& fm, int maxPx) {
    if(maxPx <= 0) return text;
    QString out;
    out.reserve(text.size() + text.size() / 8);
    int wordW = 0;
    bool inTag = false;
    // Nothing to do unless some run of non-space characters is long enough to reach the limit even at the font's widest glyph (measuring every
    // character of a 10 000-line text costs a second).
    const int widest = std::max(1, fm.maxWidth());
    const int runNeeded = maxPx / widest;
    int run = 0, longestRun = 0;
    for(const QChar c : text) { if(c.isSpace() || c == QLatin1Char('-')) run = 0; else longestRun = std::max(longestRun, ++run); }
    if(longestRun <= runNeeded) return text;
    for(int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if(rich) {
            if(c == QLatin1Char('<')) inTag = true;
            if(inTag) { out += c; if(c == QLatin1Char('>')) inTag = false; continue; }
        }
        if(c.isSpace() || c == QLatin1Char('-')) { out += c; wordW = 0; continue; }
        QString raw(c), shown(c);
        if(rich && c == QLatin1Char('&')) {
            const int semi = text.indexOf(QLatin1Char(';'), i);
            if(semi > i && semi - i <= 10) { raw = text.mid(i, semi - i + 1); shown = QTextDocumentFragment::fromHtml(raw).toPlainText(); i = semi; }
        } else if(c.isHighSurrogate() && i + 1 < text.size()) {
            raw += text.at(i + 1);
            shown = raw;
            ++i;
        }
        const int w = fm.horizontalAdvance(shown);
        if(wordW > 0 && wordW + w > maxPx) { out += QChar(0x200B); wordW = 0; }
        out += raw;
        wordW += w;
    }
    return out;
}

// `link` colours the anchors of a rich text: QTextDocument takes the link colour of an HTML anchor from the APPLICATION palette (not from the
// label's), so a box that is white in a dark application would keep the dark theme's pale blue; an own <style> rule is the only way to set it.
QString richPrefix(const QColor& link) { return QStringLiteral("<style>a { color: %1; }</style>").arg(link.name()); }

QLabel* makeLabel(QWidget* parent, const QString& text, Qt::TextFormat f, const QString& name, const QColor& link, const QColor& ink) {
    auto* l = new QLabel(parent);
    l->setObjectName(name);
    // The colour comes first: a stylesheet applied to a label that already holds a 10 000-line text lays it out again.
    l->setStyleSheet(QStringLiteral("QLabel { color: %1; background: transparent; }").arg(ink.name()));
    if(mightBeRich(text, f)) {
        l->setTextFormat(Qt::RichText);
        l->setText(richPrefix(link) + text);
    } else {
        l->setTextFormat(f);
        l->setText(text);
    }
    l->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    l->setMargin(0);
    l->setIndent(0);
    l->setContentsMargins(0, 0, 0, 0);
    l->setOpenExternalLinks(true);   // as the stock box does: a link in a rich text opens
    l->setTextInteractionFlags(Qt::LinksAccessibleByMouse | Qt::TextSelectableByMouse);
    l->setAttribute(Qt::WA_TransparentForMouseEvents, false);
    return l;
}
}  // namespace

ExplorerMessageBoxPanel::ExplorerMessageBoxPanel(QDialog* host, const Spec& spec, const char* envPrefix)
    : QWidget(host), host_(host), spec_(spec) {
    setObjectName(QStringLiteral("explorerMessageBoxPanel"));
    setAttribute(Qt::WA_NoSystemBackground);
    chrome_ = new ExplorerDialogChrome(host, 300, 150, ExplorerDialogChrome::Mode::Dialog, envPrefix);
    chrome_->setCaption(ExplorerDialogChrome::Caption::CloseOnly);
    chrome_->setCrisp(true);
    connect(chrome_, &ExplorerDialogChrome::closeRequested, this, &ExplorerMessageBoxPanel::closeRequested);
    host->setWindowTitle(spec_.title);
    build();
}

namespace {
bool sameSpec(const Spec& a, const Spec& b) {
    if(a.severity != b.severity || a.iconPixmap.cacheKey() != b.iconPixmap.cacheKey() || a.title != b.title || a.text != b.text ||
       a.informativeText != b.informativeText || a.textFormat != b.textFormat || a.dataLines != b.dataLines ||
       a.dataPixmap.cacheKey() != b.dataPixmap.cacheKey() || a.reserveDataLines != b.reserveDataLines || a.reserveDataThumb != b.reserveDataThumb || a.defaultId != b.defaultId || a.escapeId != b.escapeId ||
       a.safeDefault != b.safeDefault || a.hostOwnsClose != b.hostOwnsClose || a.instruction != b.instruction || a.iconX != b.iconX || a.iconTop != b.iconTop || a.textX != b.textX || a.buttonHeight != b.buttonHeight || a.minButtonWidth != b.minButtonWidth || a.profile != b.profile || a.appearance != b.appearance ||
       a.buttons.size() != b.buttons.size())
        return false;
    for(int i = 0; i < a.buttons.size(); ++i) {
        const auto &x = a.buttons[i], &y = b.buttons[i];
        if(x.id != y.id || x.text != y.text || x.role != y.role || x.enabled != y.enabled) return false;
    }
    return true;
}
}  // namespace

void ExplorerMessageBoxPanel::setSpec(const Spec& spec) {
    if(sameSpec(spec_, spec) && !buttons_.isEmpty()) return;   // a re-show keeps the user's focus and costs nothing
    spec_ = spec;
    build();
}

void ExplorerMessageBoxPanel::changeEvent(QEvent* e) {
    QWidget::changeEvent(e);
    if(rebuilding_) return;
    if((e->type() == QEvent::FontChange || e->type() == QEvent::PaletteChange || e->type() == QEvent::ApplicationFontChange ||
        e->type() == QEvent::ApplicationPaletteChange) && isVisible())
        build();
}

QSize ExplorerMessageBoxPanel::visibleSize() const { return visible_; }
QSize ExplorerMessageBoxPanel::outerSize() const { return visible_ + QSize(2 * chrome_->margin(), 2 * chrome_->margin()); }
QRect ExplorerMessageBoxPanel::frameRect() const { return chrome_->frameRect(); }

QRect ExplorerMessageBoxPanel::footerRect() const {
    const QRect fr = frameRect();
    const int strip = chrome_->footerHeight();
    const int sep = m_.footerSeparator;
    return QRect(fr.x(), fr.bottom() - strip - sep, fr.width(), strip + sep);   // fr.bottom() is the border row
}

QRect ExplorerMessageBoxPanel::textRect() const {
    if(scroll_) return scroll_->geometry();   // the labels live in its scrolling content
    QRect r;
    for(const QLabel* l : {text_, info_}) if(l && l->isVisibleTo(this) && !l->text().isEmpty()) r = r.united(l->geometry());
    return r;
}

QAbstractButton* ExplorerMessageBoxPanel::buttonForId(int id) const {
    const int i = ids_.indexOf(id);
    return i < 0 ? nullptr : buttons_.at(i);
}
int ExplorerMessageBoxPanel::idOf(const QAbstractButton* b) const {
    const int i = buttons_.indexOf(const_cast<QAbstractButton*>(b));
    return i < 0 ? -1 : ids_.at(i);
}
QAbstractButton* ExplorerMessageBoxPanel::defaultButton() const { return buttonForId(spec_.resolvedDefaultId()); }

void ExplorerMessageBoxPanel::centerOnScreen(QWidget* host, const QSize& visible, int margin, const QWidget* reference, bool overOwner) {
    const QWidget* owner = reference ? reference->window() : nullptr;
    const QScreen* screen = screenFor(reference);
    if(!screen) return;
    QPoint c = screen->geometry().center();
    if(overOwner && owner && owner->isVisible() && !owner->isMinimized()) c = owner->frameGeometry().center();   // M-B: centred on the Explorer window
    int x = c.x() - visible.width() / 2 - margin + (visible.width() % 2 ? 1 : 0);
    int y = c.y() - visible.height() / 2 - margin + (visible.height() % 2 ? 1 : 0);
    // The whole frame (title bar and buttons) stays on the screen, whatever the owner's position or the box's size: a title bar above the top
    // edge cannot be dragged back by anyone.
    const QRect avail = screen->availableGeometry();
    x = std::max(avail.left() - margin, std::min(x, avail.right() + 1 - visible.width() - margin));
    y = std::max(avail.top() - margin, std::min(y, avail.bottom() + 1 - visible.height() - margin));
    host->move(x, y);
}

bool ExplorerMessageBoxPanel::pressMnemonic(const QKeyEvent* e) {
    // Windows dialogs fire "&Não" on a bare N (M-A: "tecla N -> Não"); Qt's own mnemonics need Alt, which stays as it is.
    if(e->modifiers() & ~Qt::ShiftModifier || e->text().isEmpty() || !e->text().at(0).isLetterOrNumber()) return false;
    const QChar c = e->text().at(0).toLower();
    for(QAbstractButton* b : buttons_) {
        const QKeySequence m = QKeySequence::mnemonic(b->text());
        if(b->isEnabled() && !m.isEmpty() && m.count() == 1 && QChar(m[0].key() & 0xffff).toLower() == c) { b->click(); return true; }
    }
    return false;
}

void ExplorerMessageBoxPanel::focusDefaultButton() {
    if(QWidget* w = window() ? window()->focusWidget() : nullptr)
        if(buttons_.contains(qobject_cast<QAbstractButton*>(w))) return;   // the user already moved it (a re-show must not undo that)
    if(QAbstractButton* b = defaultButton()) b->setFocus(Qt::OtherFocusReason);
}

bool ExplorerMessageBoxPanel::updateLateContent(const LateContent& c) {
    // Never a rebuild (that would delete and recreate the buttons, and with them the focus and the default): only the texts, the icon and the data
    // labels that already exist are changed, and only what fits the room the box has now. The caller's own window size stays exactly as it is.
    bool all = true;
    const QFontMetrics fm(font());
    if(!c.title.isEmpty() && c.title != spec_.title) { spec_.title = c.title; chrome_->setTitle(c.title); }
    if(!c.text.isEmpty() && c.text != spec_.text) {
        if(text_ && !scroll_ && !spec_.instruction && text_->width() > 0 && !Qt::mightBeRichText(c.text)) {
            const QString before = text_->text();
            text_->setText(c.text);
            if(text_->heightForWidth(text_->width()) <= text_->height()) spec_.text = c.text;     // wraps within the room it already takes
            else { text_->setText(before); all = false; }
        } else {
            all = false;
        }
    }
    if(!c.iconPixmap.isNull() && hasIcon_) { spec_.iconPixmap = c.iconPixmap; update(iconRect_); }
    if(c.setData) {
        if(c.dataLines.size() > dataLabels_.size() || (!c.dataPixmap.isNull() && thumbRect_.isNull())) {
            all = false;                                   // more lines (or a thumbnail) than the reserved room: the box keeps what it shows
        } else {
            spec_.dataLines = c.dataLines;
            spec_.dataPixmap = c.dataPixmap;
            for(int i = 0; i < dataLabels_.size(); ++i) {
                const QString line = i < c.dataLines.size() ? c.dataLines[i] : QString();
                const QString shown = fm.horizontalAdvance(line) <= dataWidth_ ? line : fm.elidedText(line, Qt::ElideMiddle, dataWidth_);
                dataLabels_[i]->setText(shown);
                dataLabels_[i]->setToolTip(shown != line ? line : QString());
            }
            update(thumbRect_);
        }
    }
    return all;
}

void ExplorerMessageBoxPanel::build() {
    rebuilding_ = true;
    // A rebuild (the platform delivers font / palette changes while the window is being shown) deletes the focused button, and Qt then hands
    // the window's focus to whichever neighbour it finds: it has to go back to the same button (or, if the box was shown, to the default one).
    int focusedId = -1;
    if(QWidget* w = window() ? window()->focusWidget() : nullptr) focusedId = idOf(qobject_cast<QAbstractButton*>(w));
    const bool wasVisible = isVisible();
    for(QWidget* w : QList<QWidget*>(buttons_.begin(), buttons_.end())) delete w;
    buttons_.clear();
    ids_.clear();
    qDeleteAll(dataLabels_);
    dataLabels_.clear();
    delete text_; delete info_;
    text_ = info_ = nullptr;
    delete scroll_;   // (the labels inside it went first)
    scroll_ = nullptr;

    const bool forcedDark = qgetenv("EXPLORER_MSGBOX_THEME") == "dark", forcedLight = qgetenv("EXPLORER_MSGBOX_THEME") == "light";
    dark_ = spec_.appearance == Spec::Appearance::Dark ||
            (spec_.appearance == Spec::Appearance::FollowApp && (forcedDark || (!forcedLight && ExplorerDialogTheme::paletteIsDark())));
    if(spec_.appearance == Spec::Appearance::Light) dark_ = false;
    if(spec_.profile == Spec::Profile::Win32 && spec_.appearance != Spec::Appearance::Dark) dark_ = false;   // measured: Windows' MessageBox is light in dark mode too
    ExplorerDialogTheme theme = ExplorerDialogTheme::of(dark_);
    m_ = ExplorerMessageBoxMetrics::of(spec_.profile);
    if(!m_.footerSeparator) theme.footerSeparator = QColor(Qt::transparent);
    if(spec_.profile == Spec::Profile::Confirm) theme.body = theme.footer;   // M-B: one uniform #F0F0F0 / #2C2C2C below the title strip
    chrome_->setTheme(theme);
    chrome_->setTitle(spec_.title);
    chrome_->setTitleFont(font());
    const int escape = spec_.resolvedEscapeId();
    chrome_->setCloseEnabled(escape != -1 || spec_.hostOwnsClose);

    const QFont f = font();
    const QFontMetrics fm(f);
    hasIcon_ = spec_.severity != Spec::Severity::None || !spec_.iconPixmap.isNull();
    if(spec_.iconX >= 0) m_.iconX = spec_.iconX;
    if(spec_.iconTop >= 0) m_.iconTop = spec_.iconTop;
    if(spec_.textX >= 0) m_.textX = spec_.textX;
    if(spec_.buttonHeight >= 0) m_.buttonHeight = spec_.buttonHeight;
    QFont instructionFont = f;
    if(spec_.instruction) {   // 12 pt next to a 9 pt body
        if(f.pixelSize() > 0) instructionFont.setPixelSize(qRound(f.pixelSize() * 4.0 / 3.0)); else instructionFont.setPointSizeF(f.pointSizeF() * 4.0 / 3.0);
    }
    const QFontMetrics ifm(instructionFont);
    chrome_->setFooter(m_.footerPadTop + m_.buttonHeight + m_.footerPadBottom);

    text_ = makeLabel(this, spec_.text, spec_.textFormat, QStringLiteral("explorerMsgText"), theme.link, spec_.instruction ? theme.instruction : theme.text);
    info_ = makeLabel(this, spec_.informativeText, spec_.textFormat, QStringLiteral("explorerMsgInformative"), theme.link, theme.text);
    text_->setWordWrap(true);
    info_->setWordWrap(true);
    info_->setVisible(!spec_.informativeText.isEmpty());
    text_->setVisible(!spec_.text.isEmpty());
    const int dataLabelCount = std::max(int(spec_.dataLines.size()), spec_.reserveDataLines);
    for(int i = 0; i < dataLabelCount; ++i) {
        auto* l = new ExplorerElidedLabel(this);
        l->setObjectName(QStringLiteral("explorerMsgData"));
        l->setTextFormat(Qt::PlainText);
        l->setText(i < spec_.dataLines.size() ? spec_.dataLines[i] : QString());
        l->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        l->setMargin(0);
        dataLabels_.append(l);
    }
    QPalette pal;
    pal.setColor(QPalette::WindowText, theme.text);
    pal.setColor(QPalette::Text, theme.text);
    pal.setColor(QPalette::Link, theme.link);
    // The palette alone is not enough: a QMessageBox is a child of the main window in the app, and that window's stylesheet carries
    // `QWidget { color: <the app's text> }` (near white in the dark theme), which cascades into every child window and beats a widget
    // palette. The painted body is the BOX's own (white in Win32, the theme's in Shell / Confirm), so each label states its colour in a
    // stylesheet of its own: the widget's own sheet is always preferred to an inherited one.
    for(QLabel* l : QList<QLabel*>{text_, info_}) l->setPalette(pal);
    for(QLabel* l : dataLabels_) { l->setStyleSheet(QStringLiteral("QLabel { color: %1; background: transparent; }").arg(theme.text.name())); l->setPalette(pal); }
    if(spec_.instruction) {
        text_->setFont(instructionFont);
        QPalette ip = pal;
        ip.setColor(QPalette::WindowText, theme.instruction);
        text_->setPalette(ip);
    }

    // Buttons, in Windows order.
    const QList<Spec::Button> ordered = spec_.orderedButtons();
    const int minW = spec_.minButtonWidth > 0 ? spec_.minButtonWidth : m_.buttonMinWidth;
    const int defId = spec_.resolvedDefaultId();
    for(const Spec::Button& b : ordered) {
        auto* btn = new MsgButton(b.text, &chrome_->theme(), this);
        btn->setObjectName(QStringLiteral("explorerMsgButton_%1").arg(b.id));
        btn->setEnabled(b.enabled);
        if(!b.icon.isNull()) btn->setIcon(b.icon);
        btn->setDefaultLook(b.id == defId);
        btn->setAccessibleName(stripMnemonic(b.text));
        btn->setInset(m_.buttonInset);
        btn->setFixedSize(btn->naturalSize(minW, m_.buttonHeight, m_.buttonTextPad));
        buttons_.append(btn);
        ids_.append(b.id);
        connect(btn, &QAbstractButton::clicked, this, [this, id = b.id] { Q_EMIT activated(id); });
        btn->show();
    }
    for(int i = 1; i < buttons_.size(); ++i) QWidget::setTabOrder(buttons_[i - 1], buttons_[i]);

    // ---- geometry (logical px) ----
    const qreal scale = std::max<qreal>(1.0, QFontInfo(f).pixelSize() / 12.0);
    const int maxW = qRound((spec_.maxTextWidth > 0 ? spec_.maxTextWidth : m_.maxTextWidth) * scale);
    const int textX = hasIcon_ ? m_.textX : m_.textXNoIcon;
    const int textRight = hasIcon_ ? m_.textRight : m_.textRightNoIcon;
    auto unwrapped = [&](QLabel* l) {
        if(!l->isVisibleTo(this) || l->text().isEmpty()) return 0;
        l->setWordWrap(false);
        l->setFixedSize(QSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX));
        l->setMinimumSize(0, 0);
        l->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        const int w = l->sizeHint().width();
        l->setWordWrap(true);
        return w;
    };
    // What a box may take of the screen it opens on: ~90 % of the available area (frame + shadow margin), like the stock box.
    const int mg = chrome_->margin();
    const int top = mg + m_.titleHeight;
    int limitW = 1 << 20, limitH = 1 << 20;
    if(const QScreen* screen = screenFor(host_ ? host_->parentWidget() : nullptr)) {
        const int sw = screen->availableGeometry().width();
        // QMessageBox::showEvent runs its own sizing AFTER ours and clips the window to a hard limit (QMessageBoxPrivate::updateSize: the
        // screen width - 480, at most 1000 px; the whole screen below 1025 px): a wider panel would be cropped, so it never asks for more.
        const int qtHardLimit = sw <= 1024 ? sw : std::min(sw - 480, 1000);
        limitW = std::min(qRound(sw * 0.9), qtHardLimit) - 2 * mg;
        limitH = qRound(screen->availableGeometry().height() * 0.9) - 2 * mg;
    }
    const int colLimit = std::max(120, limitW - textX - textRight);
    int wText = std::min(maxW, std::max(unwrapped(text_), unwrapped(info_)));
    wText = std::max({wText, longestWord(spec_.text, spec_.textFormat, spec_.instruction ? ifm : fm), longestWord(spec_.informativeText, spec_.textFormat, fm)});
    wText = std::min(wText, colLimit);
    // A word wider than the column breaks (see breakLongWords).
    auto breakLabel = [&](QLabel* l, const QString& source, const QFontMetrics& metrics) {
        const bool rich = mightBeRich(source, spec_.textFormat);
        const QString broken = breakLongWords(source, rich, metrics, wText);
        if(broken != source) l->setText(rich ? richPrefix(theme.link) + broken : broken);
    };
    breakLabel(text_, spec_.text, spec_.instruction ? ifm : fm);
    breakLabel(info_, spec_.informativeText, fm);
    int dataNatural = 0;
    for(const QString& line : spec_.dataLines) dataNatural = std::max(dataNatural, fm.horizontalAdvance(line));
    const bool thumb = !spec_.dataPixmap.isNull() || spec_.reserveDataThumb;     // a reserved slot keeps its room while the thumbnail is still to come
    const int dataOffset = thumb ? m_.dataTextX : 0;
    const int dataAvail = std::max(60, maxW - dataOffset);
    // room reserved for lines that arrive later: the column is as wide as it can be, so what comes never widens the window
    const int wData = spec_.reserveDataLines > 0 ? dataAvail : std::min(dataNatural, dataAvail);
    dataWidth_ = wData;
    int wCol = std::min(std::max(wText, dataLabelCount == 0 ? 0 : wData + dataOffset), colLimit);

    // Width of the button strip and of the title.
    auto gapBefore = [&](int i) { return m_.buttonGap + (((i - 1) % 2 == 1) ? m_.buttonGapAlt : 0); };
    int buttonsW = 0;
    for(int i = 0; i < buttons_.size(); ++i) buttonsW += buttons_[i]->width() + (i ? gapBefore(i) : 0);
    const int needButtons = buttonsW + m_.buttonLeftMin + m_.buttonRight;
    const int needTitle = 10 + QFontMetrics(f).horizontalAdvance(spec_.title) + 32 + 10;
    int W = std::max({textX + wCol + textRight, needButtons, std::min(needTitle, std::max(limitW, needButtons)), m_.minWidth});
    if(hasIcon_) W = std::max(W, m_.minWidthWithIcon);

    // The wrapped text must fit its label: size the labels, then stack them.
    const int lineH = fm.lineSpacing();
    const int colW = std::max(wText, 1);
    int mainH = 0, infoH = 0;
    int mainLabelH = 0;   // the label may be taller than the slot it takes (one line in a fixedLines profile)
    if(text_->isVisibleTo(this)) {
        text_->setFixedWidth(colW);
        mainLabelH = std::max(text_->heightForWidth(colW), spec_.instruction ? ifm.lineSpacing() : lineH);
        mainH = mainLabelH;
        if(m_.fixedLines && !spec_.instruction && mainLabelH <= lineH) mainH = std::min(mainLabelH, m_.dataLinePitch);
        text_->setFixedHeight(mainLabelH);
    }
    if(info_->isVisibleTo(this)) { info_->setFixedWidth(colW); infoH = std::max(info_->heightForWidth(colW), lineH); info_->setFixedHeight(infoH); }
    const int textBlock = mainH + (mainH && infoH ? lineH : 0) + infoH;
    const int footerH = m_.footerPadTop + m_.buttonHeight + m_.footerPadBottom;
    int H = 0, textCap = -1, sbW = 0;
    for(int pass = 0;; ++pass) {   // pass 1 only when the text block is taller than the screen allows: it then scrolls in a viewport
    int y = spec_.instruction && !hasIcon_ ? m_.instructionTop : m_.textTop;
    if(hasIcon_ && m_.textTopCentered >= 0 && textBlock <= m_.iconSize) y = m_.iconTop + (m_.iconSize - textBlock) / 2 + m_.textTopCentered;
    const int textTopY = y;
    int blockBottom = y;
    if(textCap >= 0 && textCap < textBlock) {
        if(!scroll_) {
            scroll_ = new QScrollArea(this);
            scroll_->setObjectName(QStringLiteral("explorerMsgScroll"));
            scroll_->setFrameShape(QFrame::NoFrame);
            scroll_->setFocusPolicy(Qt::NoFocus);
            scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
            scroll_->verticalScrollBar()->setFocusPolicy(Qt::NoFocus);
            auto* content = new QWidget;
            content->setAutoFillBackground(false);
            scroll_->setWidget(content);
            scroll_->viewport()->setAutoFillBackground(false);
            QPalette sp;   // the scroll bar is drawn by the application's style from THIS palette: the box's own colours, not the app's
            sp.setColor(QPalette::Window, theme.body); sp.setColor(QPalette::Base, theme.body); sp.setColor(QPalette::WindowText, theme.text);
            sp.setColor(QPalette::Text, theme.text); sp.setColor(QPalette::ButtonText, theme.text);
            sp.setColor(QPalette::Button, theme.msgButtonFill.alpha() ? theme.msgButtonFill : theme.footer);
            sp.setColor(QPalette::Mid, theme.msgButtonBorder); sp.setColor(QPalette::Dark, theme.msgButtonBorder);
            scroll_->setPalette(sp);
            for(QLabel* l : {text_, info_}) { l->setParent(content); l->show(); }
        }
        sbW = scroll_->verticalScrollBar()->sizeHint().width();
        QWidget* content = scroll_->widget();
        content->resize(colW, textBlock);
        text_->move(0, 0);
        info_->move(0, mainH ? mainH + lineH : 0);
        scroll_->setGeometry(mg + textX, top + y, colW + sbW, textCap);
        scroll_->show();
        y += textCap;
        blockBottom = y;
    } else {
        if(mainH) { text_->move(mg + textX, top + y - (mainLabelH - mainH) / 2); y += mainH; blockBottom = y; }
        if(infoH) { y += mainH ? lineH : 0; info_->move(mg + textX, top + y); y += infoH; blockBottom = y; }
    }
    dataRect_ = QRect();
    thumbRect_ = QRect();
    if(dataLabelCount > 0 || thumb) {
        y = blockBottom + (blockBottom > textTopY ? m_.dataGap : 0);
        const int lines = int(dataLabels_.size());
        const int pitch = m_.fixedLines ? m_.dataLinePitch : std::max(m_.dataLinePitch, fm.lineSpacing());
        int dataH = std::max(lines * pitch, 0);
        QSize ts;
        if(thumb) {
            const QSizeF lg = spec_.dataPixmap.isNull() ? QSizeF(m_.thumbW, m_.thumbH) : QSizeF(spec_.dataPixmap.size()) / std::max<qreal>(1.0, spec_.dataPixmap.devicePixelRatio());
            ts = lg.scaled(QSizeF(m_.thumbW, m_.thumbH), Qt::KeepAspectRatio).toSize();
            dataH = std::max(dataH, ts.height());
        }
        const int linesTop = y + (thumb && lines * pitch < dataH ? (dataH - lines * pitch) / 2 : 0);
        if(thumb) thumbRect_ = QRect(mg + textX + m_.dataThumbX, top + y + (dataH - ts.height()) / 2, ts.width(), ts.height());
        for(int i = 0; i < lines; ++i) {
            QLabel* l = dataLabels_[i];
            const QString line = i < spec_.dataLines.size() ? spec_.dataLines[i] : QString();
            const int w = spec_.reserveDataLines > 0 ? wData : std::max(10, std::min(fm.horizontalAdvance(line), wData));
            const QString shown = fm.horizontalAdvance(line) <= w ? line : fm.elidedText(line, Qt::ElideMiddle, w);   // elidedText also elides a text that exactly fits
            l->setText(shown);
            l->setToolTip(shown != line ? line : QString());
            const int lh = std::max(pitch, fm.height() + 1);
            l->setFixedSize(w, lh);
            l->move(mg + textX + dataOffset, top + linesTop + i * pitch - (lh - pitch) / 2);   // a taller font is centred on its 15 px line
            l->show();
        }
        dataRect_ = QRect(mg + textX + (thumb ? m_.dataThumbX : 0), top + y, wData + dataOffset - (thumb ? m_.dataThumbX : 0), dataH);
        if(thumb) dataRect_ = dataRect_.united(thumbRect_);
        blockBottom = y + dataH;
    }
    const int body = std::max(hasIcon_ ? m_.minBodyHeight : 0, blockBottom + m_.textBottom);
    H = m_.titleHeight + body + m_.footerSeparator + footerH + 1;
    if(pass == 0 && H > limitH && textBlock > 3 * lineH) { textCap = std::max(3 * lineH, textBlock - (H - limitH)); continue; }
    break;
    }
    if(scroll_) W += sbW;   // room for the scroll bar next to the column
    visible_ = QSize(W, H);
    chrome_->setVisibleSize(W, H);
    iconRect_ = hasIcon_ ? QRect(mg + m_.iconX, top + m_.iconTop, m_.iconSlotW ? m_.iconSlotW : m_.iconSize, m_.iconSlotH ? m_.iconSlotH : m_.iconSize) : QRect();
    // Buttons: right aligned inside the strip.
    const int stripTop = mg + H - 1 - footerH;
    int x = mg + W - m_.buttonRight - buttonsW;
    for(int i = 0; i < buttons_.size(); ++i) {
        if(i) x += gapBefore(i);
        buttons_[i]->move(x, stripTop + m_.footerPadTop);
        x += buttons_[i]->width();
    }
    setGeometry(0, 0, outerSize().width(), outerSize().height());
    for(QWidget* w : QList<QWidget*>{text_, info_}) w->raise();
    if(scroll_) scroll_->raise();
    for(QWidget* w : QList<QWidget*>(buttons_.begin(), buttons_.end())) w->raise();
    for(QWidget* w : QList<QWidget*>{chrome_->closeButton(), chrome_->minimizeButton()}) w->raise();
    chrome_->closeButton()->raise();
    updateGeometry();
    update();
    rebuilding_ = false;
    if(QAbstractButton* b = focusedId != -1 ? buttonForId(focusedId) : nullptr) b->setFocus(Qt::OtherFocusReason);
    else if(wasVisible) focusDefaultButton();
}

void ExplorerMessageBoxPanel::paintEvent(QPaintEvent*) {
    QPainter p(this);
    chrome_->paint(p);
    p.setClipping(false);
    if(hasIcon_) {
        QRectF at(iconRect_);
        if(spec_.iconPixmap.isNull() && at.width() > m_.iconSize)   // a severity icon keeps its 32 px inside a bigger slot
            at = QRectF(at.x() + (at.width() - m_.iconSize) / 2.0, at.y() + (at.height() - m_.iconSize) / 2.0, m_.iconSize, m_.iconSize);
        paintIcon(&p, at, spec_.severity, spec_.iconPixmap, devicePixelRatioF());
    }
    if(!thumbRect_.isNull() && !spec_.dataPixmap.isNull()) {
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawPixmap(thumbRect_, spec_.dataPixmap);
    }
}

// ------------------------------------------------------------------------------------------------------------------------------
// ExplorerMessageBox
// ------------------------------------------------------------------------------------------------------------------------------
ExplorerMessageBox::ExplorerMessageBox(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("explorerMessageBox"));
    setModal(true);
}

ExplorerMessageBox::ExplorerMessageBox(Severity severity, const QString& title, const QString& text, QMessageBox::StandardButtons buttons, QWidget* parent)
    : ExplorerMessageBox(parent) {
    spec_.severity = severity;
    spec_.title = title;
    spec_.text = text;
    setStandardButtons(buttons);
}

ExplorerMessageBox::~ExplorerMessageBox() = default;

void ExplorerMessageBox::rebuild() {
    if(!panel_) {
        panel_ = new ExplorerMessageBoxPanel(this, spec_);
        connect(panel_, &ExplorerMessageBoxPanel::activated, this, &ExplorerMessageBox::finish);
        connect(panel_, &ExplorerMessageBoxPanel::closeRequested, this, [this] { close(); });
    } else {
        panel_->setSpec(spec_);
    }
    dirty_ = false;
}

void ExplorerMessageBox::ensureBuilt() { if(dirty_ || !panel_) rebuild(); }

#define EMB_SET(expr) do { expr; dirty_ = true; if(panel_ && isVisible()) rebuild(); } while(0)
void ExplorerMessageBox::setSeverity(Severity s) { EMB_SET(spec_.severity = s); }
void ExplorerMessageBox::setIconPixmap(const QPixmap& pm) { EMB_SET(spec_.iconPixmap = pm); }
void ExplorerMessageBox::setTitle(const QString& t) { EMB_SET(spec_.title = t); }
void ExplorerMessageBox::setText(const QString& t) { EMB_SET(spec_.text = t); }
void ExplorerMessageBox::setTextFormat(Qt::TextFormat f) { EMB_SET(spec_.textFormat = f); }
void ExplorerMessageBox::setInformativeText(const QString& t) { EMB_SET(spec_.informativeText = t); }
void ExplorerMessageBox::setDataLines(const QStringList& lines, const QPixmap& thumb) { EMB_SET((spec_.dataLines = lines, spec_.dataPixmap = thumb)); }
void ExplorerMessageBox::reserveDataBlock(int lines, bool thumbnail) { EMB_SET((spec_.reserveDataLines = std::max(0, lines), spec_.reserveDataThumb = thumbnail)); }
bool ExplorerMessageBox::updateLateContent(const ExplorerMessageBoxPanel::LateContent& c) {
    if(!panel_ || dirty_) {      // not on screen yet: the plain setters apply (the box is built from the spec when it is shown)
        if(!c.title.isEmpty()) spec_.title = c.title;
        if(!c.text.isEmpty()) spec_.text = c.text;
        if(!c.iconPixmap.isNull()) spec_.iconPixmap = c.iconPixmap;
        if(c.setData) { spec_.dataLines = c.dataLines; spec_.dataPixmap = c.dataPixmap; }
        dirty_ = true;
        return true;
    }
    const bool all = panel_->updateLateContent(c);
    spec_ = panel_->spec();     // what actually changed
    return all;
}
void ExplorerMessageBox::setDefaultButton(int id) { EMB_SET(spec_.defaultId = id); }
void ExplorerMessageBox::setEscapeButton(int id) { EMB_SET(spec_.escapeId = id); }
void ExplorerMessageBox::setSafeDefault(bool safe) { EMB_SET(spec_.safeDefault = safe); }
void ExplorerMessageBox::setMinimumButtonWidth(int px) { EMB_SET(spec_.minButtonWidth = px); }
void ExplorerMessageBox::setProfile(Profile p) { EMB_SET(spec_.profile = p); }
void ExplorerMessageBox::setInstruction(bool on) { EMB_SET(spec_.instruction = on); }
void ExplorerMessageBox::setMaxTextWidth(int px) { EMB_SET(spec_.maxTextWidth = px); }
void ExplorerMessageBox::setLayoutOverrides(int iconX, int iconTop, int textX, int buttonHeight) { EMB_SET((spec_.iconX = iconX, spec_.iconTop = iconTop, spec_.textX = textX, spec_.buttonHeight = buttonHeight)); }
void ExplorerMessageBox::setAppearance(Appearance a) { EMB_SET(spec_.appearance = a); }
#undef EMB_SET

int ExplorerMessageBox::addButton(const QString& text, Role role, int id) {
    if(id < 0) id = std::max(nextId_, kFirstNamed);
    nextId_ = std::max(nextId_, id) + 1;
    Spec::Button b;
    b.id = id;
    b.text = text;
    b.role = role;
    spec_.buttons.append(b);
    dirty_ = true;
    if(panel_ && isVisible()) rebuild();
    return id;
}

int ExplorerMessageBox::addStandardButton(QMessageBox::StandardButton button) {
    for(const auto& b : spec_.buttons) if(b.id == int(button)) return b.id;
    spec_.buttons.append(Spec::standard(button));
    dirty_ = true;
    if(panel_ && isVisible()) rebuild();
    return int(button);
}

void ExplorerMessageBox::setButtonIcon(int id, const QIcon& icon) {
    for(auto& b : spec_.buttons) if(b.id == id) { b.icon = icon; dirty_ = true; if(panel_ && isVisible()) rebuild(); return; }
}

void ExplorerMessageBox::setStandardButtons(QMessageBox::StandardButtons buttons) {
    spec_.buttons.erase(std::remove_if(spec_.buttons.begin(), spec_.buttons.end(), [](const Spec::Button& b) { return isStandard(b.id); }), spec_.buttons.end());
    for(uint bit = 1; bit < 0x10000000u; bit <<= 1)
        if(buttons & QMessageBox::StandardButton(bit)) spec_.buttons.append(Spec::standard(QMessageBox::StandardButton(bit)));
    dirty_ = true;
    if(panel_ && isVisible()) rebuild();
}

QAbstractButton* ExplorerMessageBox::button(int id) const { return panel_ ? panel_->buttonForId(id) : nullptr; }
QAbstractButton* ExplorerMessageBox::clickedButton() const { return button(clicked_); }

int ExplorerMessageBox::exec() {
    ensureBuilt();
    clicked_ = 0;
    return QDialog::exec();
}

void ExplorerMessageBox::setVisible(bool visible) {
    if(visible) ensureBuilt();
    QDialog::setVisible(visible);
}

void ExplorerMessageBox::finish(int id) {
    clicked_ = id;
    done(id);
}

void ExplorerMessageBox::showEvent(QShowEvent* e) {
    ensureBuilt();
    if(!keepPosition_) ExplorerMessageBoxPanel::centerOnScreen(this, panel_->visibleSize(), panel_->chrome()->margin(), parentWidget(), spec_.profile != Profile::Win32);
    panel_->chrome()->onShow();
    QDialog::showEvent(e);
    panel_->focusDefaultButton();
}

void ExplorerMessageBox::resizeEvent(QResizeEvent* e) {
    QDialog::resizeEvent(e);
    if(panel_) { panel_->setGeometry(rect()); panel_->chrome()->onResize(); }
}

void ExplorerMessageBox::keyPressEvent(QKeyEvent* e) {
    if(e->key() == Qt::Key_Escape && !e->modifiers()) {
        const int esc = spec_.resolvedEscapeId();
        if(esc != -1) finish(esc);
        e->accept();
        return;
    }
    if(panel_ && panel_->pressMnemonic(e)) { e->accept(); return; }
    if(e->matches(QKeySequence::Copy)) {   // Windows copies the whole box in this layout
        const QString rule(27, QLatin1Char('-'));
        QStringList names;
        for(const auto& b : spec_.orderedButtons()) names << stripMnemonic(b.text);
        QString plain = spec_.text;
        if(Qt::mightBeRichText(plain)) plain = QTextDocumentFragment::fromHtml(plain).toPlainText();
        QString all = rule + QLatin1Char('\n') + spec_.title + QLatin1Char('\n') + rule + QLatin1Char('\n') + plain + QLatin1Char('\n');
        if(!spec_.informativeText.isEmpty()) all += QLatin1Char('\n') + spec_.informativeText + QLatin1Char('\n');
        all += rule + QLatin1Char('\n') + names.join(QStringLiteral("   ")) + QLatin1Char('\n') + rule + QLatin1Char('\n');
        QGuiApplication::clipboard()->setText(all);
        e->accept();
        return;
    }
    QDialog::keyPressEvent(e);
}

void ExplorerMessageBox::closeEvent(QCloseEvent* e) {
    const int esc = spec_.resolvedEscapeId();
    if(esc == -1) {
        if(e->spontaneous()) { e->ignore(); return; }   // Alt+F4 / the window manager: no Esc button, nothing happens (M-A); code may still close it
        e->accept();
        return;
    }
    if(isVisible() && result() == 0 && clicked_ == 0) finish(esc);
    e->accept();
}

namespace {
QMessageBox::StandardButton runBox(ExplorerMessageBox::Severity sev, QWidget* parent, const QString& title, const QString& text,
                                   QMessageBox::StandardButtons buttons, QMessageBox::StandardButton def) {
    ExplorerMessageBox box(sev, title, text, buttons, parent);
    if(def != QMessageBox::NoButton) box.setDefaultButton(int(def));
    const int r = box.exec();
    return r > 0 && r < kFirstNamed ? QMessageBox::StandardButton(r) : QMessageBox::NoButton;
}
}  // namespace

QMessageBox::StandardButton ExplorerMessageBox::information(QWidget* p, const QString& t, const QString& x, QMessageBox::StandardButtons b, QMessageBox::StandardButton d) {
    return runBox(Severity::Information, p, t, x, b, d);
}
QMessageBox::StandardButton ExplorerMessageBox::warning(QWidget* p, const QString& t, const QString& x, QMessageBox::StandardButtons b, QMessageBox::StandardButton d) {
    return runBox(Severity::Warning, p, t, x, b, d);
}
QMessageBox::StandardButton ExplorerMessageBox::critical(QWidget* p, const QString& t, const QString& x, QMessageBox::StandardButtons b, QMessageBox::StandardButton d) {
    return runBox(Severity::Critical, p, t, x, b, d);
}
QMessageBox::StandardButton ExplorerMessageBox::question(QWidget* p, const QString& t, const QString& x, QMessageBox::StandardButtons b, QMessageBox::StandardButton d) {
    return runBox(Severity::Question, p, t, x, b, d);
}
void ExplorerMessageBox::about(QWidget* p, const QString& t, const QString& x) { runBox(Severity::Information, p, t, x, QMessageBox::Ok, QMessageBox::NoButton); }

// ------------------------------------------------------------------------------------------------------------------------------
// Application filter
// ------------------------------------------------------------------------------------------------------------------------------
namespace {
bool g_enabled = ExplorerMessageBoxFilter::kEnabledByDefault;
Spec::Profile g_profile = ExplorerMessageBoxFilter::kDefaultProfile;
Spec::Appearance g_appearance = Spec::Appearance::FollowApp;
bool g_yesNoEscapeIsNo = false;
QPointer<ExplorerMessageBoxFilter> g_filter;

// The record a dressed (or deliberately left alone) QMessageBox carries.
class Skin final : public QObject {
public:
    explicit Skin(QMessageBox* box) : QObject(box), box_(box) { setObjectName(QStringLiteral("explorerMsgSkin")); }
    QMessageBox* box_;
    ExplorerMessageBoxPanel* panel_ = nullptr;
    QString reason_;
    QHash<int, QPointer<QAbstractButton>> original_;
    QList<QPointer<QAbstractButton>> originalOrder_;
    int declaredDefault_ = -1;   // the default the caller declared before the FIRST Show: later Shows find the focus on a panel button, not on the original
};

Skin* skinOf(const QMessageBox* box) {
    for(QObject* c : box->children()) if(auto* s = dynamic_cast<Skin*>(c)) return s;
    return nullptr;
}

QString unsupportedReason(const QMessageBox* box) {
    if(box->property("explorerNativeMessageBox").toBool()) return QStringLiteral("opted out (explorerNativeMessageBox)");
    if(!box->detailedText().isEmpty()) return QStringLiteral("detailed text is not supported by the panel");
    if(box->checkBox()) return QStringLiteral("custom check box is not supported by the panel");
    // A widget the caller put into the box's layout by hand (a text field, a progress bar) has no place in the panel and would vanish: Qt draws it.
    if(const QLayout* l = box->layout())
        for(int i = 0; i < l->count(); ++i)
            if(const QWidget* w = l->itemAt(i) ? l->itemAt(i)->widget() : nullptr)
                if(!w->objectName().startsWith(QLatin1String("qt_msg")) && w->objectName() != QLatin1String("explorerMessageBoxPanel"))
                    return QStringLiteral("a custom widget in the layout is not supported by the panel");
    return QString();
}

Spec::Role mapRole(QMessageBox::ButtonRole r) {
    switch(r) {
    case QMessageBox::AcceptRole: case QMessageBox::YesRole: return Spec::Role::Accept;
    case QMessageBox::RejectRole: case QMessageBox::NoRole: return Spec::Role::Reject;
    case QMessageBox::DestructiveRole: return Spec::Role::Destructive;
    default: return Spec::Role::Normal;
    }
}
}  // namespace

Spec ExplorerMessageBoxFilter::specFor(const QMessageBox* box) {
    Spec s;
    switch(box->icon()) {
    case QMessageBox::Information: s.severity = Spec::Severity::Information; break;
    case QMessageBox::Warning: s.severity = Spec::Severity::Warning; break;
    case QMessageBox::Critical: s.severity = Spec::Severity::Critical; break;
    case QMessageBox::Question: s.severity = Spec::Severity::Question; break;
    default:
        s.severity = Spec::Severity::None;
        if(!box->iconPixmap().isNull()) s.iconPixmap = box->iconPixmap();   // setIconPixmap(): the caller's own art wins
        break;
    }
    s.title = box->windowTitle().isEmpty() ? QApplication::applicationDisplayName() : box->windowTitle();
    s.text = box->text();
    s.informativeText = box->informativeText();
    s.textFormat = box->textFormat();
    s.profile = g_profile;
    s.appearance = g_appearance;
    s.hostOwnsClose = typeid(*box) != typeid(QMessageBox);   // (typeid, not metaObject(): a subclass without Q_OBJECT reports its base's) a subclass keeps its own close handling (F-02)
    int index = 0;
    const QList<QAbstractButton*> list = box->buttons();
    for(QAbstractButton* b : list) {
        Spec::Button sb;
        const QMessageBox::StandardButton std = box->standardButton(b);
        sb.id = std != QMessageBox::NoButton ? int(std) : kFirstNamed + index;
        sb.text = std != QMessageBox::NoButton ? windowsMnemonic(int(std), b->text()) : b->text();
        sb.role = std != QMessageBox::NoButton ? roleOfStandard(std) : mapRole(box->buttonRole(b));
        sb.enabled = b->isEnabled();
        s.buttons.append(sb);
        ++index;
    }
    auto idOf = [&](const QAbstractButton* b) {
        for(int i = 0; i < list.size(); ++i) if(list[i] == b) return s.buttons[i].id;
        return -1;
    };
    // QMessageBox::defaultButton() is also "whichever stock button Qt's own auto-default logic made default" (on X11 that is a different button on
    // about one box in twenty, before anything was declared); setDefaultButton() also gives that button the window's focus, which the
    // auto-default does not: only a default that holds the focus is a declared one.
    if(box->defaultButton() && box->focusWidget() == box->defaultButton()) s.defaultId = idOf(box->defaultButton());
    // Escape: the explicit escape button, a lone button or a lone RejectRole (Cancel) -- the cases where Windows' MessageBox also closes.
    // Anything else (Yes / No) stays -2 = none for Win32: Qt would close it with No, Windows ignores Esc and disables the X (M-A);
    // the eventFilter enforces it.
    int esc = -2;
    if(box->escapeButton()) esc = idOf(box->escapeButton());
    else if(list.size() == 1) esc = s.buttons.first().id;
    else {
        int rejects = 0, rejectId = -2;
        for(int i = 0; i < list.size(); ++i)
            if(box->buttonRole(list[i]) == QMessageBox::RejectRole) { ++rejects; rejectId = s.buttons[i].id; }
        if(rejects == 1) esc = rejectId;
        // The app's own policy (ExplorerMessageBoxFilter::setYesNoEscapeIsNo): a Yes / No question without Cancel closes with No on Esc / X,
        // as it did before the boxes were dressed; the Win32 rule (nothing happens) stays for every other box.
        if(esc == -2 && g_yesNoEscapeIsNo) {
            int yes = 0, no = 0, noId = -2;
            for(int i = 0; i < list.size(); ++i) {
                const QMessageBox::ButtonRole r = box->buttonRole(list[i]);
                if(r == QMessageBox::YesRole) ++yes;
                if(r == QMessageBox::NoRole) { ++no; noId = s.buttons[i].id; }
            }
            if(yes == 1 && no == 1 && list.size() == 2) esc = noId;
        }
    }
    if(esc == -2 && g_profile != Spec::Profile::Win32) esc = -1;   // the Explorer's own rule (resolvedEscapeId) decides: a lone No closes
    s.escapeId = esc;
    return s;
}

void ExplorerMessageBoxFilter::install(QObject* application) {
    if(g_filter || !application) return;
    g_filter = new ExplorerMessageBoxFilter();
    g_filter->setParent(application);
    application->installEventFilter(g_filter);
}

bool ExplorerMessageBoxFilter::enabled() {
    const QByteArray env = qgetenv("EXPLORER_MSGBOX_SKIN");
    if(env == "0" || env == "false" || env == "off") return false;
    if(env == "1" || env == "true" || env == "on") return true;
    return g_enabled;
}
void ExplorerMessageBoxFilter::setEnabled(bool on) { g_enabled = on; }
void ExplorerMessageBoxFilter::setProfile(Spec::Profile p) { g_profile = p; }
Spec::Profile ExplorerMessageBoxFilter::profile() { return g_profile; }
void ExplorerMessageBoxFilter::setYesNoEscapeIsNo(bool on) { g_yesNoEscapeIsNo = on; }
bool ExplorerMessageBoxFilter::yesNoEscapeIsNo() { return g_yesNoEscapeIsNo; }
void ExplorerMessageBoxFilter::setAppearance(Spec::Appearance a) { g_appearance = a; }

ExplorerMessageBoxPanel* ExplorerMessageBoxFilter::panelOf(const QMessageBox* box) {
    const Skin* s = box ? skinOf(box) : nullptr;
    return s ? s->panel_ : nullptr;
}
QString ExplorerMessageBoxFilter::notDressedReason(const QMessageBox* box) {
    const Skin* s = box ? skinOf(box) : nullptr;
    return s ? s->reason_ : QString();
}

bool ExplorerMessageBoxFilter::eventFilter(QObject* watched, QEvent* event) {
    const QEvent::Type t = event->type();
    if((t != QEvent::Polish && t != QEvent::Show && t != QEvent::KeyPress && t != QEvent::Close) || !watched->isWidgetType()) return false;
    auto* box = qobject_cast<QMessageBox*>(watched);
    if(!box || !enabled()) return false;
    Skin* skin = skinOf(box);
    if(t == QEvent::KeyPress || t == QEvent::Close) {
        // Esc and the window's close request follow the PANEL's rule (resolvedEscapeId), not Qt's own detection: Qt closes a Yes / No box
        // with No (measured on 6.8: result 65536), Windows' MessageBox ignores both (M-A: X disabled, Esc and Alt+F4 do nothing).
        if(!skin || !skin->panel_ || !skin->reason_.isEmpty() || !box->isVisible()) return false;
        if(skin->panel_->spec().hostOwnsClose) return false;   // a QMessageBox subclass decides what Esc / the X / Alt+F4 mean
        const int esc = skin->panel_->spec().resolvedEscapeId();
        if(t == QEvent::KeyPress) {
            auto* k = static_cast<QKeyEvent*>(event);
            if(k->key() != Qt::Key_Escape || k->modifiers()) return false;
            if(esc == -1) return true;               // consumed: nothing happens
            if(QAbstractButton* b = skin->original_.value(esc)) { b->click(); return true; }
            return false;
        }
        // The window manager's close request (Alt+F4, the title bar of a bare window) is spontaneous: ignored, like Windows. A programmatic
        // close() / reject() (a test, the application shutting its windows) is NOT: dismissing a box from code must never hang.
        if(esc != -1 || box->result() != 0 || !event->spontaneous()) return false;
        event->ignore();
        return true;
    }
    if(t == QEvent::Polish) {
        if(skin) return false;
        skin = new Skin(box);
        skin->reason_ = unsupportedReason(box);
        if(!skin->reason_.isEmpty()) return false;
        skin->panel_ = new ExplorerMessageBoxPanel(box, specFor(box));   // sets the frameless dialog flags: still before the window exists
        // Qt creates the window of a QMessageBox before it polishes it; a window made without the alpha attribute keeps its 24-bit visual even
        // if the attribute is set afterwards (opaque corners and no shadow under a compositor), so it is destroyed here: show() creates it
        // again with the frameless flags and the attribute the chrome has just set.
        if(skin->panel_->chrome()->translucent() && !box->isVisible())
            if(QWindow* w = box->windowHandle()) w->destroy();
        Skin* sk = skin;
        QObject::connect(skin->panel_, &ExplorerMessageBoxPanel::activated, skin, [sk](int id) {
            if(QAbstractButton* b = sk->original_.value(id)) b->click();
        });
        QObject::connect(skin->panel_, &ExplorerMessageBoxPanel::closeRequested, skin, [sk] { sk->box_->close(); });
        return false;
    }
    // Show (before QMessageBox::showEvent runs its own size computation): refresh from the final state of the box, hide the stock
    // content and make the panel the only thing the box's layout sizes.
    if(!skin || !skin->panel_) return false;
    skin->reason_ = unsupportedReason(box);
    if(!skin->reason_.isEmpty()) return false;
    Spec spec = specFor(box);
    // F-03: the first Show moves the focus to a button of the panel, so a second Show of the SAME box no longer sees the declared default
    // (setDefaultButton() puts the focus on the original button) and would fall back to the Win32 rule (Yes): remember what was declared.
    if(spec.defaultId != -1) skin->declaredDefault_ = spec.defaultId;
    else spec.defaultId = skin->declaredDefault_;
    skin->original_.clear();
    const QList<QAbstractButton*> list = box->buttons();
    for(int i = 0; i < list.size() && i < spec.buttons.size(); ++i) skin->original_.insert(spec.buttons[i].id, list[i]);
    skin->panel_->setSpec(spec);
    ExplorerDialogChrome* chrome = skin->panel_->chrome();
    for(QWidget* w : box->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {   // the stock content (and only it) goes away
        const bool ours = w == skin->panel_ || w == chrome->closeButton() || w == chrome->minimizeButton() ||
                          w->objectName() == QStringLiteral("transferMaximize");
        if(!ours) w->hide();
    }
    QLayout* l = box->layout();
    if(!l) { l = new QGridLayout(box); }
    if(!(l->count() == 1 && l->indexOf(skin->panel_) == 0)) {
        while(QLayoutItem* it = l->takeAt(0)) { if(QWidget* w = it->widget()) if(w != skin->panel_) w->hide(); delete it; }
        l->setContentsMargins(0, 0, 0, 0);
        l->setSpacing(0);
        l->addWidget(skin->panel_);
        l->setSizeConstraint(QLayout::SetNoConstraint);
    }
    skin->panel_->show();
    box->setFixedSize(skin->panel_->outerSize());
    if(!box->property("explorerKeepPosition").toBool())
        ExplorerMessageBoxPanel::centerOnScreen(box, skin->panel_->visibleSize(), skin->panel_->chrome()->margin(), box->parentWidget(), skin->panel_->spec().profile != Spec::Profile::Win32);
    skin->panel_->chrome()->onShow();
    skin->panel_->focusDefaultButton();
    return false;
}
