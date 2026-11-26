// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorermessagebox.h"
#include "explorerdialogchrome.h"
#include "explorertextfit.h"

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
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
#include <QSvgRenderer>
#include <QTextDocumentFragment>
#include <algorithm>
#include <cmath>

using Spec = ExplorerMessageBoxSpec;

// ------------------------------------------------------------------------------------------------------------------------------
// Spec rules
// ------------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int kFirstNamed = 0x10000000;   // above every QMessageBox::StandardButton value (RestoreDefaults = 0x08000000)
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
    int reject = -1, rejects = 0;
    for(const Button& b : buttons) if(b.role == Role::Reject) { reject = b.id; ++rejects; }
    return rejects == 1 ? reject : -1;
}

int Spec::resolvedDefaultId() const {
    if(buttons.isEmpty()) return -1;
    auto has = [&](int id) { return std::any_of(buttons.begin(), buttons.end(), [&](const Button& b) { return b.id == id; }); };
    if(defaultId != -1 && has(defaultId)) return defaultId;
    const QList<Button> ordered = orderedButtons();
    if(safeDefault && (severity == Severity::Warning || severity == Severity::Critical)) {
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
    if(profile == Spec::Profile::Win32) {
        // MessageBox() of Windows 11 (VM, session M-A): dwm frame 154 x 152, client 152 x 120 under a 31 px strip; icon 32 x 32 at
        // client (21, 23), text at x = 62, OK 75 x 23 at (62, 88), strip #F0F0F0 from y = 109 (no line), body #FFFFFF.
        m.iconX = 22; m.iconTop = 23; m.textX = 63; m.textXNoIcon = 22; m.textTop = 33; m.textRight = 30; m.textBottom = 23;
        m.minBodyHeight = 78; m.footerPadTop = 10; m.footerPadBottom = 9; m.buttonHeight = 23; m.buttonMinWidth = 75; m.buttonGap = 8;
        m.buttonRight = 16; m.buttonLeftMin = 16; m.buttonTextPad = 14; m.footerSeparator = 0; m.maxTextWidth = 480; m.minWidth = 154;
    } else {
        // "Renomear" / "Renomear Arquivo" (VM, light): frame 544 x 147, strip 31, body 75 (two paragraphs), line #DFDFDF, strip 39 (9 + 21
        // + 9), buttons 66 x 21 8 px apart ending 12 px before the right edge; text x = 53, 21 px of air to its right.
        m.iconX = 11; m.iconTop = 10; m.textX = 53; m.textXNoIcon = 21; m.textTop = 16; m.textRight = 21; m.textBottom = 13;
        m.minBodyHeight = 52; m.footerPadTop = 9; m.footerPadBottom = 9; m.buttonHeight = 21; m.buttonMinWidth = 66; m.buttonGap = 8;
        m.buttonRight = 12; m.buttonLeftMin = 12; m.buttonTextPad = 14; m.footerSeparator = 1; m.maxTextWidth = 480; m.minWidth = 164;
    }
    m.dataThumbX = 9; m.dataTextX = 71; m.dataLinePitch = 15;   // 15 px = Segoe UI 9 pt line; the panel raises it to the font's line
    return m;
}

// ------------------------------------------------------------------------------------------------------------------------------
// Hand-drawn severity icons (own forms, no Windows asset). Palette fitted by eye against the VM crops: the ring grey #6F6E6E, the red
// disc #E65A5A -> #A40A0A, the yellow triangle #FFE016 -> #FFB800 with a #D98E00 edge and a #262626 mark.
// ------------------------------------------------------------------------------------------------------------------------------
namespace {
const char* kSvgHead = "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 32 32\">";
const char* kSvgCritical =
    "<defs>"
    "<linearGradient id=\"d\" x1=\"0\" y1=\"0\" x2=\"0.3\" y2=\"1\"><stop offset=\"0\" stop-color=\"#e86060\"/><stop offset=\"0.55\" stop-color=\"#c93232\"/><stop offset=\"1\" stop-color=\"#a30909\"/></linearGradient>"
    "<linearGradient id=\"x\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\"><stop offset=\"0\" stop-color=\"#ffffff\"/><stop offset=\"1\" stop-color=\"#c9c9c9\"/></linearGradient>"
    "</defs>"
    "<circle cx=\"16\" cy=\"16\" r=\"15.5\" fill=\"#ffffff\" stroke=\"#6f6e6e\" stroke-width=\"1\"/>"
    "<circle cx=\"16\" cy=\"16\" r=\"13.3\" fill=\"url(#d)\"/>"
    "<path d=\"M10.4 10.4 L21.6 21.6 M21.6 10.4 L10.4 21.6\" stroke=\"url(#x)\" stroke-width=\"3.8\" stroke-linecap=\"round\" fill=\"none\"/>";
const char* kSvgWarning =
    "<defs><linearGradient id=\"y\" x1=\"0\" y1=\"0\" x2=\"0\" y2=\"1\"><stop offset=\"0\" stop-color=\"#ffe016\"/><stop offset=\"1\" stop-color=\"#ffb800\"/></linearGradient></defs>"
    "<path d=\"M16 2.6 C16.9 2.6 17.6 3.1 18.1 3.9 L29.4 24.6 C30.5 26.6 29.1 28.8 26.8 28.8 H5.2 C2.9 28.8 1.5 26.6 2.6 24.6 L13.9 3.9 C14.4 3.1 15.1 2.6 16 2.6 Z\" fill=\"url(#y)\" stroke=\"#d98e00\" stroke-width=\"1\" stroke-linejoin=\"round\"/>"
    "<path d=\"M14.2 10.4 H17.8 L17.2 20.2 H14.8 Z\" fill=\"#262626\"/>"
    "<circle cx=\"16\" cy=\"24\" r=\"1.8\" fill=\"#262626\"/>";
const char* kBlueDisc =
    "<defs><linearGradient id=\"b\" x1=\"0\" y1=\"0\" x2=\"0.3\" y2=\"1\"><stop offset=\"0\" stop-color=\"#5ab2f6\"/><stop offset=\"0.6\" stop-color=\"#2878d2\"/><stop offset=\"1\" stop-color=\"#14529e\"/></linearGradient></defs>"
    "<circle cx=\"16\" cy=\"16\" r=\"15.5\" fill=\"#ffffff\" stroke=\"#6f6e6e\" stroke-width=\"1\"/>"
    "<circle cx=\"16\" cy=\"16\" r=\"13.3\" fill=\"url(#b)\"/>";
const char* kMarkInfo =
    "<circle cx=\"16\" cy=\"10\" r=\"2.1\" fill=\"#ffffff\"/>"
    "<path d=\"M13.4 13.6 H18.2 V22.8 H19.8 V25 H12.2 V22.8 H13.8 V15.8 H13.4 Z\" fill=\"#ffffff\"/>";
const char* kMarkQuestion =
    "<path d=\"M11.5 12.6 C11.5 9.3 13.6 7.6 16.2 7.6 C18.9 7.6 20.8 9.2 20.8 11.7 C20.8 13.5 19.8 14.5 18.6 15.5 C17.6 16.3 17.1 17 17.1 18.5 H14.6 C14.6 16.4 15.3 15.4 16.5 14.4 C17.4 13.6 18.1 13.1 18.1 12 C18.1 10.9 17.3 10.2 16.2 10.2 C15 10.2 14.2 11 14.1 12.6 Z\" fill=\"#ffffff\"/>"
    "<circle cx=\"15.9\" cy=\"22.6\" r=\"1.8\" fill=\"#ffffff\"/>";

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
    MsgButton(const QString& text, const ExplorerDialogTheme* theme, QWidget* parent) : QAbstractButton(parent), theme_(theme) {
        setText(text);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::ArrowCursor);
    }
    void setDefaultLook(bool on) { default_ = on; update(); }
    QList<PCManFM::TextFitCell> textFitCells() const override {
        return {{stripMnemonic(text()), QRectF(rect()).adjusted(6, 0, -6, 0), false, QString(), false}};
    }
    QSize naturalSize(int minWidth, int minHeight, int pad) const {
        const QFontMetrics fm(font());
        return QSize(std::max(minWidth, fm.horizontalAdvance(stripMnemonic(text())) + 2 * pad), std::max(minHeight, fm.height() + 4));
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
        if(on && default_) { border = theme_->msgDefaultBorder; bottom = theme_->dark ? theme_->msgDefaultBorder : theme_->accentDark; }
        if(pressed) { fill = theme_->msgButtonPressed; border = bottom = theme_->msgButtonPressedBorder; }
        else if(hot) { fill = theme_->msgButtonHover; border = bottom = theme_->msgButtonHoverBorder; }
        const QRectF r = QRectF(rect()).adjusted(px / 2, px / 2, -px / 2, -px / 2);
        p.setPen(QPen(border, px));
        p.setBrush(fill);
        p.drawRoundedRect(r, 3, 3);
        if(bottom != border) {   // the 1 px darker bottom row of the Windows 11 push button
            p.setPen(QPen(bottom, px));
            p.drawLine(QPointF(r.left() + 3, r.bottom()), QPointF(r.right() - 3, r.bottom()));
        }
        p.setPen(on ? theme_->text : theme_->msgDisabledText);
        p.drawText(QRectF(rect()), Qt::AlignCenter | Qt::TextHideMnemonic, text());
        if(on && hasFocus()) {   // dotted focus rectangle 2 px inside the border
            QPen dots(theme_->msgFocusDots, px, Qt::DotLine);
            p.setPen(dots);
            p.setBrush(Qt::NoBrush);
            p.setRenderHint(QPainter::Antialiasing, false);
            p.drawRect(QRectF(rect()).adjusted(2.5, 2.5, -2.5, -2.5));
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

QLabel* makeLabel(QWidget* parent, const QString& text, Qt::TextFormat f, const QString& name) {
    auto* l = new QLabel(parent);
    l->setObjectName(name);
    l->setTextFormat(f);
    l->setText(text);
    l->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    l->setMargin(0);
    l->setIndent(0);
    l->setContentsMargins(0, 0, 0, 0);
    l->setOpenExternalLinks(false);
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
       a.dataPixmap.cacheKey() != b.dataPixmap.cacheKey() || a.defaultId != b.defaultId || a.escapeId != b.escapeId ||
       a.safeDefault != b.safeDefault || a.minButtonWidth != b.minButtonWidth || a.profile != b.profile || a.appearance != b.appearance ||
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

void ExplorerMessageBoxPanel::focusDefaultButton() {
    if(QWidget* w = window() ? window()->focusWidget() : nullptr)
        if(buttons_.contains(qobject_cast<QAbstractButton*>(w))) return;   // the user already moved it (a re-show must not undo that)
    if(QAbstractButton* b = defaultButton()) b->setFocus(Qt::OtherFocusReason);
}

void ExplorerMessageBoxPanel::build() {
    rebuilding_ = true;
    for(QWidget* w : QList<QWidget*>(buttons_.begin(), buttons_.end())) delete w;
    buttons_.clear();
    ids_.clear();
    qDeleteAll(dataLabels_);
    dataLabels_.clear();
    delete text_; delete info_;
    text_ = info_ = nullptr;

    const bool forcedDark = qgetenv("EXPLORER_MSGBOX_THEME") == "dark", forcedLight = qgetenv("EXPLORER_MSGBOX_THEME") == "light";
    dark_ = spec_.appearance == Spec::Appearance::Dark ||
            (spec_.appearance == Spec::Appearance::FollowApp && (forcedDark || (!forcedLight && ExplorerDialogTheme::paletteIsDark())));
    if(spec_.appearance == Spec::Appearance::Light) dark_ = false;
    ExplorerDialogTheme theme = ExplorerDialogTheme::of(dark_);
    m_ = ExplorerMessageBoxMetrics::of(spec_.profile);
    if(!m_.footerSeparator) theme.footerSeparator = QColor(Qt::transparent);
    chrome_->setTheme(theme);
    chrome_->setTitle(spec_.title);
    chrome_->setTitleFont(font());
    chrome_->setFooter(m_.footerPadTop + m_.buttonHeight + m_.footerPadBottom);
    const int escape = spec_.resolvedEscapeId();
    chrome_->setCloseEnabled(escape != -1);

    const QFont f = font();
    const QFontMetrics fm(f);
    hasIcon_ = spec_.severity != Spec::Severity::None || !spec_.iconPixmap.isNull();

    text_ = makeLabel(this, spec_.text, spec_.textFormat, QStringLiteral("explorerMsgText"));
    info_ = makeLabel(this, spec_.informativeText, spec_.textFormat, QStringLiteral("explorerMsgInformative"));
    text_->setWordWrap(true);
    info_->setWordWrap(true);
    info_->setVisible(!spec_.informativeText.isEmpty());
    text_->setVisible(!spec_.text.isEmpty());
    for(const QString& line : spec_.dataLines) {
        auto* l = new ExplorerElidedLabel(this);
        l->setObjectName(QStringLiteral("explorerMsgData"));
        l->setTextFormat(Qt::PlainText);
        l->setText(line);
        l->setAlignment(Qt::AlignLeft | Qt::AlignTop);
        l->setMargin(0);
        dataLabels_.append(l);
    }
    QPalette pal;
    pal.setColor(QPalette::WindowText, theme.text);
    pal.setColor(QPalette::Text, theme.text);
    pal.setColor(QPalette::Link, theme.link);
    for(QLabel* l : QList<QLabel*>{text_, info_}) l->setPalette(pal);
    for(QLabel* l : dataLabels_) l->setPalette(pal);

    // Buttons, in Windows order.
    const QList<Spec::Button> ordered = spec_.orderedButtons();
    const int minW = spec_.minButtonWidth > 0 ? spec_.minButtonWidth : m_.buttonMinWidth;
    const int defId = spec_.resolvedDefaultId();
    for(const Spec::Button& b : ordered) {
        auto* btn = new MsgButton(b.text, &chrome_->theme(), this);
        btn->setObjectName(QStringLiteral("explorerMsgButton_%1").arg(b.id));
        btn->setEnabled(b.enabled);
        btn->setDefaultLook(b.id == defId);
        btn->setAccessibleName(stripMnemonic(b.text));
        btn->setFixedSize(btn->naturalSize(minW, m_.buttonHeight, m_.buttonTextPad));
        buttons_.append(btn);
        ids_.append(b.id);
        connect(btn, &QAbstractButton::clicked, this, [this, id = b.id] { Q_EMIT activated(id); });
        btn->show();
    }
    for(int i = 1; i < buttons_.size(); ++i) QWidget::setTabOrder(buttons_[i - 1], buttons_[i]);

    // ---- geometry (logical px) ----
    const qreal scale = std::max<qreal>(1.0, QFontInfo(f).pixelSize() / 12.0);
    const int maxW = qRound(m_.maxTextWidth * scale);
    const int textX = hasIcon_ ? m_.textX : m_.textXNoIcon;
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
    int wText = std::min(maxW, std::max(unwrapped(text_), unwrapped(info_)));
    wText = std::max({wText, longestWord(spec_.text, spec_.textFormat, fm), longestWord(spec_.informativeText, spec_.textFormat, fm)});
    int dataNatural = 0;
    for(const QString& line : spec_.dataLines) dataNatural = std::max(dataNatural, fm.horizontalAdvance(line));
    const bool thumb = !spec_.dataPixmap.isNull();
    const int dataOffset = thumb ? m_.dataTextX : 0;
    const int dataAvail = std::max(60, maxW - dataOffset);
    const int wData = std::min(dataNatural, dataAvail);
    int wCol = std::max(wText, spec_.dataLines.isEmpty() ? 0 : wData + dataOffset);

    // Width of the button strip and of the title.
    int buttonsW = 0;
    for(QAbstractButton* b : buttons_) buttonsW += b->width();
    if(!buttons_.isEmpty()) buttonsW += (buttons_.size() - 1) * m_.buttonGap;
    const int needButtons = buttonsW + m_.buttonLeftMin + m_.buttonRight;
    const int needTitle = 10 + QFontMetrics(f).horizontalAdvance(spec_.title) + 46 + 10;
    int W = std::max({textX + wCol + m_.textRight, needButtons, needTitle, m_.minWidth});
    wCol = std::max(wCol, W - textX - m_.textRight);   // the text column may use the extra width

    // The wrapped text must fit its label: size the labels and stack them.
    const int lineH = fm.lineSpacing();
    int y = m_.textTop;
    const int colW = std::max(wText, 1);
    int mainH = 0, infoH = 0;
    if(text_->isVisibleTo(this)) { text_->setFixedWidth(colW); mainH = std::max(text_->heightForWidth(colW), lineH); text_->setFixedHeight(mainH); }
    if(info_->isVisibleTo(this)) { info_->setFixedWidth(colW); infoH = std::max(info_->heightForWidth(colW), lineH); info_->setFixedHeight(infoH); }
    const int mg = chrome_->margin();
    const int top = mg + m_.titleHeight;
    int blockBottom = y;
    if(mainH) { text_->move(mg + textX, top + y); y += mainH; blockBottom = y; }
    if(infoH) { y += mainH ? lineH : 0; info_->move(mg + textX, top + y); y += infoH; blockBottom = y; }
    dataRect_ = QRect();
    thumbRect_ = QRect();
    if(!spec_.dataLines.isEmpty() || thumb) {
        y = blockBottom + (blockBottom > m_.textTop ? 12 : 0);
        const int lines = int(dataLabels_.size());
        const int pitch = std::max(m_.dataLinePitch, fm.lineSpacing());
        int dataH = std::max(lines * pitch, 0);
        QSize ts;
        if(thumb) {
            const QSizeF lg = QSizeF(spec_.dataPixmap.size()) / std::max<qreal>(1.0, spec_.dataPixmap.devicePixelRatio());
            ts = lg.scaled(QSizeF(40, 52), Qt::KeepAspectRatio).toSize();
            dataH = std::max(dataH, ts.height());
        }
        const int textTopY = y + (thumb && lines * pitch < dataH ? (dataH - lines * pitch) / 2 : 0);
        if(thumb) thumbRect_ = QRect(mg + textX + m_.dataThumbX, top + y + (dataH - ts.height()) / 2, ts.width(), ts.height());
        for(int i = 0; i < lines; ++i) {
            QLabel* l = dataLabels_[i];
            const int w = std::max(10, std::min(fm.horizontalAdvance(spec_.dataLines[i]), wData));
            const QString shown = fm.elidedText(spec_.dataLines[i], Qt::ElideMiddle, w);
            l->setText(shown);
            l->setToolTip(shown != spec_.dataLines[i] ? spec_.dataLines[i] : QString());
            l->setFixedSize(w, std::max(pitch, fm.height() + 1));
            l->move(mg + textX + dataOffset, top + textTopY + i * pitch);
            l->show();
        }
        dataRect_ = QRect(mg + textX + (thumb ? m_.dataThumbX : 0), top + y, wData + dataOffset - (thumb ? m_.dataThumbX : 0), dataH);
        if(thumb) dataRect_ = dataRect_.united(thumbRect_);
        blockBottom = y + dataH;
    }
    const int body = std::max(m_.minBodyHeight, blockBottom + m_.textBottom);
    const int footerH = m_.footerPadTop + m_.buttonHeight + m_.footerPadBottom;
    const int H = m_.titleHeight + body + m_.footerSeparator + footerH + 1;
    visible_ = QSize(W, H);
    chrome_->setVisibleSize(W, H);
    iconRect_ = hasIcon_ ? QRect(mg + m_.iconX, top + m_.iconTop, m_.iconSize, m_.iconSize) : QRect();
    // Buttons: right aligned inside the strip.
    const int stripTop = mg + H - 1 - footerH;
    int x = mg + W - m_.buttonRight - buttonsW;
    for(QAbstractButton* b : buttons_) {
        b->move(x, stripTop + m_.footerPadTop);
        x += b->width() + m_.buttonGap;
    }
    setGeometry(0, 0, outerSize().width(), outerSize().height());
    for(QWidget* w : QList<QWidget*>{text_, info_}) w->raise();
    for(QWidget* w : QList<QWidget*>(buttons_.begin(), buttons_.end())) w->raise();
    for(QWidget* w : QList<QWidget*>{chrome_->closeButton(), chrome_->minimizeButton()}) w->raise();
    chrome_->closeButton()->raise();
    updateGeometry();
    update();
    rebuilding_ = false;
}

void ExplorerMessageBoxPanel::paintEvent(QPaintEvent*) {
    QPainter p(this);
    chrome_->paint(p);
    p.setClipping(false);
    if(hasIcon_) paintIcon(&p, QRectF(iconRect_), spec_.severity, spec_.iconPixmap, devicePixelRatioF());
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
void ExplorerMessageBox::setDefaultButton(int id) { EMB_SET(spec_.defaultId = id); }
void ExplorerMessageBox::setEscapeButton(int id) { EMB_SET(spec_.escapeId = id); }
void ExplorerMessageBox::setSafeDefault(bool safe) { EMB_SET(spec_.safeDefault = safe); }
void ExplorerMessageBox::setMinimumButtonWidth(int px) { EMB_SET(spec_.minButtonWidth = px); }
void ExplorerMessageBox::setProfile(Profile p) { EMB_SET(spec_.profile = p); }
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
    if(esc == -1) { e->ignore(); return; }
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
Spec::Profile g_profile = Spec::Profile::Shell;
Spec::Appearance g_appearance = Spec::Appearance::FollowApp;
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
};

Skin* skinOf(const QMessageBox* box) {
    for(QObject* c : box->children()) if(auto* s = dynamic_cast<Skin*>(c)) return s;
    return nullptr;
}

QString unsupportedReason(const QMessageBox* box) {
    if(box->property("explorerNativeMessageBox").toBool()) return QStringLiteral("opted out (explorerNativeMessageBox)");
    if(!box->detailedText().isEmpty()) return QStringLiteral("detailed text is not supported by the panel");
    if(box->checkBox()) return QStringLiteral("custom check box is not supported by the panel");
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
    int index = 0;
    const QList<QAbstractButton*> list = box->buttons();
    for(QAbstractButton* b : list) {
        Spec::Button sb;
        const QMessageBox::StandardButton std = box->standardButton(b);
        sb.id = std != QMessageBox::NoButton ? int(std) : kFirstNamed + index;
        sb.text = b->text();
        sb.role = std != QMessageBox::NoButton ? roleOfStandard(std) : mapRole(box->buttonRole(b));
        sb.enabled = b->isEnabled();
        s.buttons.append(sb);
        ++index;
    }
    auto idOf = [&](const QAbstractButton* b) {
        for(int i = 0; i < list.size(); ++i) if(list[i] == b) return s.buttons[i].id;
        return -1;
    };
    if(box->defaultButton()) s.defaultId = idOf(box->defaultButton());
    // Escape: Qt's own detection (explicit, a lone button, a lone Reject, a lone No), declared to the panel so X and Esc agree with
    // what the QMessageBox itself will do.
    int esc = -2;
    if(box->escapeButton()) esc = idOf(box->escapeButton());
    else if(list.size() == 1) esc = s.buttons.first().id;
    else {
        int rejects = 0, nos = 0, rejectId = -2, noId = -2;
        for(int i = 0; i < list.size(); ++i) {
            const auto role = box->buttonRole(list[i]);
            if(role == QMessageBox::RejectRole) { ++rejects; rejectId = s.buttons[i].id; }
            if(role == QMessageBox::NoRole) { ++nos; noId = s.buttons[i].id; }
        }
        if(rejects == 1) esc = rejectId;
        else if(nos == 1) esc = noId;
    }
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
    if((t != QEvent::Polish && t != QEvent::Show) || !watched->isWidgetType()) return false;
    auto* box = qobject_cast<QMessageBox*>(watched);
    if(!box || !enabled()) return false;
    Skin* skin = skinOf(box);
    if(t == QEvent::Polish) {
        if(skin) return false;
        skin = new Skin(box);
        skin->reason_ = unsupportedReason(box);
        if(!skin->reason_.isEmpty()) return false;
        skin->panel_ = new ExplorerMessageBoxPanel(box, specFor(box));   // sets the frameless dialog flags: still before the window exists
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
    const Spec spec = specFor(box);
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
    skin->panel_->chrome()->onShow();
    box->setFixedSize(skin->panel_->outerSize());
    skin->panel_->focusDefaultButton();
    return false;
}
