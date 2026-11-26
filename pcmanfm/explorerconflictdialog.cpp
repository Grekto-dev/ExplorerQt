// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerconflictdialog.h"
#include "explorertransferformat.h"

#include <QApplication>
#include <QCheckBox>
#include <QEvent>
#include <QFocusEvent>
#include <QFileInfo>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QLabel>
#include <QLocale>
#include <QMimeDatabase>
#include <QMimeType>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QPushButton>
#include <QShowEvent>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QScrollBar>
#include <QSet>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>
#include <QAccessible>
#include <algorithm>
#include <cmath>
#include <functional>

namespace {
constexpr int kWidth = 449;
constexpr int kOptionsHeight = 286;     // measured 152..437
constexpr int kErrorHeight = 268;       // measured "Arquivo em Uso" 152..419
constexpr int kOptionX = 27, kOptionW = 395, kOptionH = 40, kOptionY0 = 103, kOptionPitch = 41;
constexpr int kOptionsFooterY = 240, kErrorFooterY = 223;

// Row of the three-choice list: icon at x+10, text at x+31 (15 px). The highlighted row IS the focused row: pointer movement,
// Tab/Shift+Tab and the arrows all move the one focus, and Enter/Space/click act on exactly the row that is drawn highlighted.
class OptionButton final : public QPushButton {
public:
    OptionButton(int glyph, const ExplorerDialogTheme* theme, QWidget* parent)
        : QPushButton(parent), glyph_(glyph), theme_(theme) {
        setFlat(true);
        setAutoDefault(false);
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        setCursor(Qt::ArrowCursor);
        QFont f = font();
        f.setPixelSize(15);
        setFont(f);   // painted at 15 px: the layout and the text-fit audit must measure that font, not the system size
    }
    QSize sizeHint() const override { return {31 + fontMetrics().horizontalAdvance(text()) + 8, kOptionH}; }
    // The window's focus widget (independent of whether the window is active, so a grab shows the same state a keypress would act on).
    bool highlighted() const { return window() && window()->focusWidget() == this; }
protected:
    // Real pointer movement (not the synthetic enter of a dialog that opens under a resting pointer) moves the focus here.
    void mouseMoveEvent(QMouseEvent* e) override {
        if(!highlighted()) setFocus(Qt::MouseFocusReason);
        QPushButton::mouseMoveEvent(e);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool highlighted = this->highlighted();
        if(highlighted) {
            p.setPen(QPen(theme_->optionBorder, 1));
            p.setBrush(theme_->optionFill);
            p.drawRect(QRectF(0.5, 0.5, width() - 1, height() - 1));
        }
        const QColor ink = highlighted && theme_->dark ? QColor(255, 255, 255) : theme_->text;
        const QPointF c(10 + 8, height() / 2.0);
        p.setBrush(Qt::NoBrush);
        if(glyph_ == 0) {                                // Substituir: green check
            p.setPen(QPen(theme_->dark ? QColor(108, 203, 95) : QColor(15, 123, 15), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({c + QPointF(-6, 0), c + QPointF(-2, 4), c + QPointF(6, -5)}));
        } else if(glyph_ == 1) {                         // Ignorar: return arrow
            p.setPen(QPen(theme_->dark ? QColor(96, 205, 255) : QColor(0, 103, 184), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            QPainterPath arrow;
            arrow.moveTo(c + QPointF(5, -5));
            arrow.cubicTo(c + QPointF(9, -1), c + QPointF(5, 5), c + QPointF(-3, 5));
            p.drawPath(arrow);
            p.drawPolyline(QPolygonF({c + QPointF(-3, 5), c + QPointF(-3 + 4.5, 5 - 4.5)}));
            p.drawPolyline(QPolygonF({c + QPointF(-3, 5), c + QPointF(-3 + 4.5, 5 + 4.5)}));
        } else {                                         // Comparar / decidir: two squares with arrows
            p.setPen(QPen(theme_->dark ? QColor(108, 203, 95) : QColor(15, 123, 15), 1.3));
            p.drawRect(QRectF(c.x() - 7, c.y() - 7, 7, 7));
            p.setPen(QPen(theme_->dark ? QColor(96, 205, 255) : QColor(0, 103, 184), 1.3));
            p.drawRect(QRectF(c.x(), c.y(), 7, 7));
        }
        QFont f = font();
        f.setPixelSize(15);
        p.setFont(f);
        p.setPen(ink);
        p.drawText(QRectF(31, 0, width() - 31, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    }
private:
    int glyph_;
    const ExplorerDialogTheme* theme_;
};

// Outlined push button ("Tentar novamente", "Cancelar", "Continuar").
class OutlineButton final : public QPushButton {
public:
    OutlineButton(const QString& text, const ExplorerDialogTheme* theme, QWidget* parent) : QPushButton(text, parent), theme_(theme) {
        setAutoDefault(false);
        setFlat(true);
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::ArrowCursor);
        QFont f = font();
        f.setPixelSize(12);
        setFont(f);   // the caption is painted at 12 px: the layout (sizeHint, text-fit audit) must measure the same font
    }
    QSize sizeHint() const override { return {fontMetrics().horizontalAdvance(text()) + 14, 23}; }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool on = isEnabled();
        p.setPen(QPen(on ? theme_->buttonBorder : theme_->separator, 1));
        QColor fill = theme_->buttonFill;
        if(on && underMouse()) fill = theme_->dark ? QColor(60, 60, 60) : QColor(243, 243, 243);
        if(on && isDown()) fill = theme_->dark ? QColor(52, 52, 52) : QColor(235, 235, 235);
        p.setBrush(fill);
        p.drawRoundedRect(QRectF(0.5, 0.5, width() - 1, height() - 1), 3, 3);
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        p.setPen(on ? theme_->text : theme_->textDim);
        p.drawText(rect(), Qt::AlignCenter, text());
        if(hasFocus()) {
            p.setPen(QPen(theme_->focusRing, 1));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(1.5, 1.5, width() - 3, height() - 3), 2, 2);
        }
    }
private:
    const ExplorerDialogTheme* theme_;
};

QString mimeName(const QString& name) {
    const QMimeType t = QMimeDatabase().mimeTypeForFile(name, QMimeDatabase::MatchExtension);
    return t.isValid() ? t.comment() : QString();
}
}  // namespace

ExplorerConflictDialog::ExplorerConflictDialog(Kind kind, const QString& title, const QString& summaryHtml, const QString& headline, QWidget* parent)
    : QDialog(parent), kind_(kind), chrome_(new ExplorerDialogChrome(this, kWidth, kind == Kind::Error ? kErrorHeight : kOptionsHeight)) {
    setObjectName(QStringLiteral("explorerTransferConflict"));
    setModal(true);
    footerY_ = kind == Kind::Error ? kErrorFooterY : kOptionsFooterY;
    const int m = chrome_->margin();
    chrome_->setTitle(title);
    connect(chrome_, &ExplorerDialogChrome::closeRequested, this, &ExplorerConflictDialog::reject);
    summary_ = new QLabel(this);
    summary_->setObjectName(QStringLiteral("conflictSummary"));
    summary_->setTextFormat(Qt::RichText);
    summary_->setText(summaryHtml);
    summary_->setGeometry(m + 27, m + 43, 395, 18);
    headline_ = new ExplorerElidedLabel(this);
    headline_->setObjectName(QStringLiteral("conflictHeadline"));
    headline_->setTextFormat(Qt::PlainText);
    headline_->setText(headline);
    if(kind == Kind::Error) headline_->setGeometry(m + 27, m + 43, 395, 66);   // up to 4 lines of 15 px (sentence, blank line, advice)
    else {
        headline_->setGeometry(m + 27, m + 68, 410, 22);   // the right margin is 27 px: 12 px of it hold the longest count of items
        QFont f = headline_->font();
        f.setPixelSize(15);
        const QString shown = QFontMetrics(f).elidedText(headline, Qt::ElideMiddle, 410, Qt::TextSingleLine);
        headline_->setText(shown);
        if(shown != headline) headline_->setToolTip(headline);   // a long file name: the full sentence stays in the tooltip
    }
    headline_->setWordWrap(kind == Kind::Error);
    summary_->setVisible(kind != Kind::Error);
    applyTheme();
}

void ExplorerConflictDialog::applyTheme() {
    const ExplorerDialogTheme t = ExplorerDialogTheme::of(ExplorerDialogTheme::paletteIsDark());
    chrome_->setTheme(t);
    const QString css = QStringLiteral("QLabel{background:transparent;color:%1;}").arg(t.text.name());
    summary_->setStyleSheet(css + QStringLiteral("QLabel{font-size:12px;}"));
    headline_->setStyleSheet(css + QStringLiteral("QLabel{font-size:%1px;}").arg(kind_ == Kind::Error ? 12 : 15));
    if(facts_) facts_->setStyleSheet(css + QStringLiteral("QLabel{font-size:12px;}"));
    update();
}

void ExplorerConflictDialog::changeEvent(QEvent* e) {
    QDialog::changeEvent(e);
    if(e->type() == QEvent::PaletteChange || e->type() == QEvent::ApplicationPaletteChange) applyTheme();
}

ExplorerConflictDialog* ExplorerConflictDialog::single(const QString& summaryHtml, const FileFacts& src, const FileFacts& dest, QWidget* parent) {
    auto* d = new ExplorerConflictDialog(Kind::Single, QStringLiteral("Substituir ou Ignorar Arquivos"), summaryHtml,
                                         QStringLiteral("O destino já tem um arquivo chamado \"%1\"").arg(dest.name), parent);
    d->src_ = src;
    d->dest_ = dest;
    d->addOption(Result::Replace, QStringLiteral("Substituir o arquivo no destino"), 0);
    d->addOption(Result::Skip, QStringLiteral("Ignorar este arquivo"), 1);
    d->addOption(Result::DecideEach, QStringLiteral("Comparar informações para ambos os arquivos"), 2);
    d->focusSafeOption();
    return d;
}

ExplorerConflictDialog* ExplorerConflictDialog::multiple(const QString& summaryHtml, int count, QWidget* parent, bool atLeast) {
    // pt-BR number agreement, and "pelo menos" when the walk that counted was cut short: the figure is then a lower bound, never exact.
    // ("O destino tem pelo menos 20.000 ..." does not fit the 410 px line at 15 px and would be elided in the middle, losing the figure;
    // "Há pelo menos 20.000 ..." fits, and the summary line above already names the destination.)
    const QString n = ExplorerTransferFormat::count(quint64(count));
    const QString what = count == 1 ? QStringLiteral("arquivo com o mesmo nome") : QStringLiteral("arquivos com os mesmos nomes");
    const QString headline = atLeast ? QStringLiteral("Há pelo menos %1 %2").arg(n, what) : QStringLiteral("O destino tem %1 %2").arg(n, what);
    auto* d = new ExplorerConflictDialog(Kind::Multiple, QStringLiteral("Substituir ou Ignorar Arquivos"), summaryHtml, headline, parent);
    d->addOption(Result::Replace, QStringLiteral("Substituir os arquivos no destino"), 0);
    d->addOption(Result::Skip, QStringLiteral("Ignorar estes arquivos"), 1);
    d->addOption(Result::DecideEach, QStringLiteral("Deixe-me decidir para cada arquivo"), 2);
    d->focusSafeOption();
    return d;
}

ExplorerConflictDialog* ExplorerConflictDialog::error(const QString& title, const QString& message, const FileFacts& file, QWidget* parent, ErrorChoices choices) {
    auto* d = new ExplorerConflictDialog(Kind::Error, title, QString(), message, parent);
    d->dest_ = file;
    const int m = d->chrome_->margin();
    if(!file.name.isEmpty()) {
        d->preview_ = new QLabel(d);
        d->preview_->setGeometry(m + 40, m + 111, 36, 46);   // generic file-page icon (drawn, no system asset)
        d->preview_->setObjectName(QStringLiteral("conflictPreview"));
        d->facts_ = new QLabel(d);
        d->facts_->setObjectName(QStringLiteral("conflictFacts"));
        d->facts_->setTextFormat(Qt::PlainText);
        auto* nameLabel = new ExplorerElidedLabel(d);
        nameLabel->setObjectName(QStringLiteral("conflictFactName"));
        nameLabel->setTextFormat(Qt::PlainText);
        nameLabel->setGeometry(m + 96, m + 110, 320, 18);
        nameLabel->setStyleSheet(QStringLiteral("QLabel{background:transparent;color:%1;font-size:12px;}").arg(d->chrome_->theme().text.name()));
        {
            QFont nf = nameLabel->font();
            nf.setPixelSize(12);
            const QString shown = QFontMetrics(nf).elidedText(file.name, Qt::ElideMiddle, 320, Qt::TextSingleLine);
            nameLabel->setText(shown);
            if(shown != file.name) nameLabel->setToolTip(file.name);
        }
        QStringList lines;
        const QString type = mimeName(file.name);
        if(!type.isEmpty()) lines << QStringLiteral("Tipo: %1").arg(type);
        lines << QStringLiteral("Tamanho: %1").arg(ExplorerTransferFormat::dataSize(file.size));
        if(file.modified.isValid()) lines << QStringLiteral("Data de modificação: %1").arg(file.modified.toString(QStringLiteral("dd/MM/yyyy HH:mm")));
        d->facts_->setText(lines.join(QLatin1Char('\n')));
        d->facts_->setGeometry(m + 96, m + 128, 320, 52);
    }
    const bool retry = choices == ErrorChoices::RetryCancel || choices == ErrorChoices::RetrySkipCancel;
    const bool skip = choices == ErrorChoices::RetrySkipCancel || choices == ErrorChoices::SkipCancel;
    d->cancel_ = new OutlineButton(choices == ErrorChoices::OkOnly ? QStringLiteral("OK") : QStringLiteral("Cancelar"), &d->chrome_->theme(), d);
    d->cancel_->setObjectName(QStringLiteral("conflictCancel"));
    d->cancel_->setGeometry(m + 330, m + 184, 92, 23);
    connect(d->cancel_, &QPushButton::clicked, d, [d] { d->finish(Result::Cancel); });   // OK = acknowledge: nothing is retried or skipped
    int left = m + 318;
    if(retry) {
        d->retry_ = new OutlineButton(QStringLiteral("Tentar novamente"), &d->chrome_->theme(), d);
        d->retry_->setObjectName(QStringLiteral("conflictRetry"));
        // measured 104 px; widened to the caption + 7 px each side when the font is wider (the text-fit contract), right edge fixed at 318
        const int w = std::max(104, int(std::ceil(QFontMetricsF(d->retry_->font()).horizontalAdvance(d->retry_->text()))) + 14);
        d->retry_->setGeometry(left - w, m + 184, w, 23);
        left -= w;
        connect(d->retry_, &QPushButton::clicked, d, [d] { d->finish(Result::Retry); });
    }
    if(skip) {   // not measured on Windows: "Ignorar" skips this item and the copy goes on; without "Tentar novamente" it takes that slot
        d->skip_ = new OutlineButton(QStringLiteral("Ignorar"), &d->chrome_->theme(), d);
        d->skip_->setObjectName(QStringLiteral("conflictSkip"));
        const int w = std::max(92, int(std::ceil(QFontMetricsF(d->skip_->font()).horizontalAdvance(d->skip_->text()))) + 14);
        d->skip_->setGeometry(left - (retry ? 8 : 0) - w, m + 184, w, 23);
        connect(d->skip_, &QPushButton::clicked, d, [d] { d->finish(Result::Skip); });
    }
    (retry ? d->retry_ : skip ? d->skip_ : d->cancel_)->setFocus(Qt::OtherFocusReason);
    d->applyTheme();
    return d;
}

void ExplorerConflictDialog::addOption(Result result, const QString& text, int glyph) {
    const int m = chrome_->margin();
    const int index = int(options_.size());
    auto* b = new OptionButton(glyph, &chrome_->theme(), this);
    b->setText(text);
    b->setObjectName(QStringLiteral("conflictOption%1").arg(index));
    b->setGeometry(m + kOptionX, m + kOptionY0 + index * kOptionPitch, kOptionW, kOptionH);
    b->setAccessibleName(text);
    connect(b, &QPushButton::clicked, this, [this, result] { finish(result); });
    options_ << b;
    optionResults_ << result;
}

// Safe default: the dialog opens by itself, so a key typed (or held) before the user looks at it must never destroy data. The
// Windows page opens with the first row (replace) focused; here the non-destructive "Ignorar" row takes the focus instead.
void ExplorerConflictDialog::focusSafeOption() {
    for(int i = 0; i < optionResults_.size(); ++i)
        if(optionResults_[i] == Result::Skip) { options_[i]->setFocus(Qt::OtherFocusReason); break; }
    for(QPushButton* o : options_) o->update();
}

int ExplorerConflictDialog::focusedOption() const {
    QWidget* f = focusWidget();
    for(int i = 0; i < options_.size(); ++i) if(options_[i] == f) return i;
    return -1;
}

QPushButton* ExplorerConflictDialog::optionButton(int i) const { return i >= 0 && i < options_.size() ? options_[i] : nullptr; }
QString ExplorerConflictDialog::headline() const { return headline_->toolTip().isEmpty() ? headline_->text() : headline_->toolTip(); }

namespace { int g_inputShieldMs = ExplorerConflictDialog::kDefaultInputShieldMs; }
void ExplorerConflictDialog::setInputShieldMsForTesting(int ms) { g_inputShieldMs = ms; }
int ExplorerConflictDialog::inputShieldMs() { return g_inputShieldMs; }

bool ExplorerConflictDialog::inputShielded() const {
    const int ms = g_inputShieldMs;
    return ms > 0 && shownAt_.isValid() && shownAt_.elapsed() < ms;
}

void ExplorerConflictDialog::finish(Result r) {
    if(inputShielded()) return;   // a click / Enter aimed at the page that was here a moment ago (double click) answers nothing
    result_ = r;
    QDialog::done(r == Result::Cancel ? Rejected : Accepted);
}

void ExplorerConflictDialog::reject() { result_ = Result::Cancel; QDialog::reject(); }

void ExplorerConflictDialog::moveFocus(int delta) {
    const int n = int(options_.size());
    if(n == 0) return;
    const int cur = focusedOption();
    const int next = cur < 0 ? (delta > 0 ? 0 : n - 1) : (cur + delta + n) % n;
    options_[next]->setFocus(Qt::TabFocusReason);
    for(QPushButton* o : options_) o->update();
}

void ExplorerConflictDialog::keyPressEvent(QKeyEvent* e) {
    if(e->key() == Qt::Key_Down) { moveFocus(1); return; }
    if(e->key() == Qt::Key_Up) { moveFocus(-1); return; }
    if(e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        // Enter acts on the FOCUSED button (the one drawn highlighted / with the ring) and on nothing else; a held key does not repeat it.
        if(!e->isAutoRepeat())
            if(auto* b = qobject_cast<QPushButton*>(focusWidget()); b && b->isEnabled() && b->isVisible()) b->click();
        return;
    }
    QDialog::keyPressEvent(e);
}

void ExplorerConflictDialog::showEvent(QShowEvent* e) {
    QDialog::showEvent(e);
    chrome_->onShow();
    shownAt_.start();
    if(!testAttribute(Qt::WA_Moved)) chrome_->placeInitially(0);
}

void ExplorerConflictDialog::resizeEvent(QResizeEvent* e) { QDialog::resizeEvent(e); chrome_->onResize(); }

void ExplorerConflictDialog::paintEvent(QPaintEvent*) {
    QPainter p(this);
    chrome_->paint(p);
    const ExplorerDialogTheme& t = chrome_->theme();
    const int m = chrome_->margin();
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(QRect(m + 1, m + footerY_, kWidth - 2, 1), t.separator);
    // Footer "Mais detalhes": disabled on Windows while a decision is pending (greyed chevron and text).
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(t.textDim, 1.1));
    const double cy = m + footerY_ + 22;
    p.drawPolyline(QPolygonF({QPointF(m + 31, cy + 2), QPointF(m + 35.5, cy - 2), QPointF(m + 40, cy + 2)}));
    QFont f = font();
    f.setPixelSize(12);
    p.setFont(f);
    p.drawText(QRectF(m + 51, cy - 10, 200, 20), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("Menos detalhes"));
    if(preview_) {   // page icon: folded corner, drawn
        const QRectF r(preview_->geometry());
        QPainterPath page;
        page.moveTo(r.left(), r.top());
        page.lineTo(r.right() - 10, r.top());
        page.lineTo(r.right(), r.top() + 10);
        page.lineTo(r.right(), r.bottom());
        page.lineTo(r.left(), r.bottom());
        page.closeSubpath();
        p.setPen(QPen(t.dark ? QColor(160, 160, 160) : QColor(140, 140, 140), 1));
        p.setBrush(t.dark ? QColor(236, 236, 236) : QColor(250, 250, 250));
        p.drawPath(page);
    }
}

QByteArray ExplorerConflictDialog::numberedNameBytes(const QByteArray& name, int number, bool directory) {
    // The extension starts at the last dot that is neither the first character (a dotfile: ".bashrc" has none) nor the last one; a
    // folder has none at all. ".tar" before it belongs to it ("a.tar.gz" -> "a (2).tar.gz"). Works on raw bytes: '.' never occurs inside
    // a UTF-8 sequence and names that are not valid UTF-8 are left untouched.
    int ext = -1;
    if(!directory) {
        const int dot = name.lastIndexOf('.');
        if(dot > 0 && dot < name.size() - 1) {
            ext = dot;
            const int prev = name.lastIndexOf('.', dot - 1);
            if(prev > 0 && name.mid(prev + 1, dot - prev - 1).toLower() == "tar") ext = prev;
        }
    }
    const QByteArray tag = " (" + QByteArray::number(number) + ")";
    if(ext < 0) return QByteArray(name + tag);
    return QByteArray(name.left(ext) + tag + name.mid(ext));
}

QString ExplorerConflictDialog::numberedName(const QString& name, int number, bool directory) {
    return QString::fromUtf8(numberedNameBytes(name.toUtf8(), number, directory));
}

void ExplorerConflictDialog::setCompareChoiceForTesting(bool keepSource, bool keepDestination) {
    haveCompareTestChoice_ = true;
    keepSource_ = keepSource;
    keepDestination_ = keepDestination;
}

namespace {
const ExplorerConflictDialog::Script* g_script = nullptr;

// 13 x 13 check box (measured: 1 px #AAAAAA border, rounded 3 px; checked = accent fill with a dark tick; partial = accent fill with a dash)
// with the caption at +18 px. Replaces the style-sheet driven native indicator that disappears on the dark palette.
class FlatCheck final : public QCheckBox {
public:
    FlatCheck(const QString& text, const ExplorerDialogTheme* theme, QWidget* parent) : QCheckBox(text, parent), theme_(theme) {
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::ArrowCursor);
        QFont f = font();
        f.setPixelSize(12);
        setFont(f);
    }
    void setTheme(const ExplorerDialogTheme* t) { theme_ = t; update(); }
    QSize sizeHint() const override { return {18 + fontMetrics().horizontalAdvance(text()) + 2, 18}; }
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    void focusInEvent(QFocusEvent* e) override {
        // the first focus given while the window opens is not a keyboard action: no ring until the user tabs
        keyboardFocus_ = window()->property("conflictSettled").toBool() &&
                         (e->reason() == Qt::TabFocusReason || e->reason() == Qt::BacktabFocusReason || e->reason() == Qt::ShortcutFocusReason);
        QCheckBox::focusInEvent(e);
    }
    void nextCheckState() override { setCheckState(checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF box(0.5, (height() - 13) / 2.0 + 0.5, 12, 12);
        const bool on = checkState() != Qt::Unchecked;
        const QColor edge = theme_->dark ? QColor(170, 170, 170) : QColor(96, 96, 96);
        p.setPen(QPen(on ? theme_->barFill : edge, 1));
        p.setBrush(on ? QBrush(theme_->barFill) : QBrush(Qt::NoBrush));
        if(!isEnabled()) p.setOpacity(0.5);
        p.drawRoundedRect(box, 3, 3);
        const QColor tick = theme_->dark ? QColor(0, 0, 0) : QColor(255, 255, 255);
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(tick, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if(checkState() == Qt::Checked)
            p.drawPolyline(QPolygonF({QPointF(box.left() + 3, box.center().y() + 0.3), QPointF(box.left() + 5.2, box.center().y() + 2.6), QPointF(box.right() - 2.6, box.top() + 3.4)}));
        else if(checkState() == Qt::PartiallyChecked)
            p.drawLine(QPointF(box.left() + 3, box.center().y()), QPointF(box.right() - 3, box.center().y()));
        if(hasFocus() && keyboardFocus_) {   // the ring shows for keyboard focus only (the dialog opens without one, as on Windows)
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(theme_->focusRing, 1, Qt::DotLine));
            p.drawRect(QRectF(0, 0, width() - 1, height() - 1));
        }
        p.setPen(isEnabled() ? theme_->text : theme_->textDim);
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        p.setOpacity(1);
        p.drawText(QRectF(18, 0, width() - 18, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    }
private:
    const ExplorerDialogTheme* theme_;
    bool keyboardFocus_ = false;
};
}  // namespace

// The scrolling list of the comparison page: virtual rows painted here (a transfer can conflict on thousands of files), 104 px apart.
class ConflictListView final : public QWidget, public PCManFM::TextFitProvider {
public:
    struct Row {
        ExplorerConflictDialog::ConflictItem item;
        bool keepSource = false, keepDest = false, identical = false;
        QString srcDate, dstDate, srcSize, dstSize;
        bool srcDateBold = false, dstDateBold = false, srcSizeBold = false, dstSizeBold = false;
    };
    static constexpr int kSrcBoxX = 26, kDstBoxX = 268, kBoxY = 30, kBox = 13, kSrcIconX = 56, kDstIconX = 298, kIconY = 31, kSrcFactX = 113, kDstFactX = 356;

    ConflictListView(const QVector<ExplorerConflictDialog::ConflictItem>& items, const ExplorerDialogTheme* theme, ExplorerConflictListDialog* owner)
        : QWidget(owner), owner_(owner), theme_(theme) {
        setObjectName(QStringLiteral("conflictList"));
        setFocusPolicy(Qt::StrongFocus);
        setMouseTracking(true);
        setCursor(Qt::ArrowCursor);
        rows_.reserve(items.size());
        for(const auto& it : items) {
            Row r;
            r.item = it;
            r.identical = it.source.size == it.dest.size && it.source.modified.toSecsSinceEpoch() == it.dest.modified.toSecsSinceEpoch();
            r.srcDate = ExplorerConflictListDialog::dateText(it.source.modified);
            r.dstDate = ExplorerConflictListDialog::dateText(it.dest.modified);
            r.srcSize = ExplorerTransferFormat::dataSize(it.source.size);
            r.dstSize = ExplorerTransferFormat::dataSize(it.dest.size);
            // The newer date and the larger size of a pair are bold (only when the shown texts differ), on either side.
            if(r.srcDate != r.dstDate) { (it.source.modified > it.dest.modified ? r.srcDateBold : r.dstDateBold) = true; }
            if(r.srcSize != r.dstSize) { (it.source.size > it.dest.size ? r.srcSizeBold : r.dstSizeBold) = true; }
            rows_.append(r);
        }
        rebuildVisible();
        QFont f = font();
        f.setPixelSize(12);
        setFont(f);
    }
    void setTheme(const ExplorerDialogTheme* t) { theme_ = t; update(); }
    int rowCount() const { return int(rows_.size()); }
    const Row& row(int i) const { return rows_[i]; }
    Row& row(int i) { return rows_[i]; }
    int visibleCount() const { return int(visible_.size()); }
    int identicalCount() const { int n = 0; for(const Row& r : rows_) n += r.identical; return n; }
    bool ignoreIdentical() const { return ignore_; }
    void setIgnoreIdentical(bool on) {
        if(ignore_ == on) return;
        ignore_ = on;
        rebuildVisible();
        setOffset(offset_);
        update();
    }
    bool hidden(int i) const { return ignore_ && rows_[i].identical; }
    int offset() const { return offset_; }
    int maxOffset() const { return std::max(0, int(visible_.size()) * ExplorerConflictListDialog::kRowPitch + 1 - height()); }
    void setOffset(int v) { offset_ = std::clamp(v, 0, maxOffset()); update(); }
    // Row of `item` inside the visible list, -1 when hidden.
    int slotOf(int item) const { return int(visible_.indexOf(item)); }
    QRect boxRect(int item, bool source) const {
        const int slot = slotOf(item);
        if(slot < 0) return QRect();
        return QRect(source ? kSrcBoxX : kDstBoxX, slot * ExplorerConflictListDialog::kRowPitch - offset_ + kBoxY, kBox, kBox);
    }
    void hoverRow(int item) {
        const Row& r = rows_[item];
        const QString shown = elide(r.item.dest.name);
        setToolTip(shown != r.item.dest.name ? r.item.dest.name : QString());
    }
    void toggle(int item, bool source) {
        Row& r = rows_[item];
        (source ? r.keepSource : r.keepDest) = !(source ? r.keepSource : r.keepDest);
        changed();
    }
    void setAll(bool source, bool on) {
        for(int i : visible_) (source ? rows_[i].keepSource : rows_[i].keepDest) = on;
        changed();
    }
    void changed() { update(); owner_->syncHeaders(); }
    Qt::CheckState state(bool source) const {
        int on = 0;
        for(int i : visible_) on += (source ? rows_[i].keepSource : rows_[i].keepDest);
        if(on == 0) return Qt::Unchecked;
        return on == int(visible_.size()) ? Qt::Checked : Qt::PartiallyChecked;
    }
    QList<PCManFM::TextFitCell> textFitCells() const override {
        QList<PCManFM::TextFitCell> out;
        const int h = height();
        for(int slot = 0; slot < visible_.size(); ++slot) {
            const int top = slot * ExplorerConflictListDialog::kRowPitch - offset_;
            if(top < 0 || top + ExplorerConflictListDialog::kRowPitch > h + 1) continue;   // only the rows fully inside the viewport
            const Row& r = rows_[visible_[slot]];
            const QString shown = elide(r.item.dest.name);
            PCManFM::TextFitCell c;
            c.text = shown;
            c.rect = nameRect(top);
            if(shown != r.item.dest.name) c.fullText = r.item.dest.name;
            out << c;
            out << PCManFM::TextFitCell{r.srcDate, factRect(top, true, 0), false, QString(), false};
            out << PCManFM::TextFitCell{r.srcSize, factRect(top, true, 1), false, QString(), false};
            out << PCManFM::TextFitCell{r.dstDate, factRect(top, false, 0), false, QString(), false};
            out << PCManFM::TextFitCell{r.dstSize, factRect(top, false, 1), false, QString(), false};
        }
        return out;
    }
    QSize sizeHint() const override { return {526, ExplorerConflictListDialog::kListHeight}; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const ExplorerDialogTheme& t = *theme_;
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        const QFontMetrics fm(f);
        const int pitch = ExplorerConflictListDialog::kRowPitch;
        const int contentW = scrollbarVisible() ? width() - 14 : width();
        for(int slot = 0; slot < visible_.size(); ++slot) {
            const int top = slot * pitch - offset_;
            if(top + pitch < 0) continue;
            if(top > height()) break;
            const Row& r = rows_[visible_[slot]];
            p.fillRect(QRect(0, top, contentW, 1), t.separator);
            p.setPen(t.dark ? QColor(206, 206, 206) : QColor(96, 96, 96));
            p.setFont(f);
            p.drawText(nameRect(top), Qt::AlignVCenter | Qt::AlignLeft, elide(r.item.dest.name));
            for(const bool source : {true, false}) {
                const QRect box(source ? kSrcBoxX : kDstBoxX, top + kBoxY, kBox, kBox);
                drawBox(p, box, source ? r.keepSource : r.keepDest);
                if(hasFocus() && keyboard_ && cur_ == visible_[slot] && curSource_ == source) {
                    p.setPen(QPen(t.focusRing, 1, Qt::DotLine));
                    p.setBrush(Qt::NoBrush);
                    p.drawRect(box.adjusted(-3, -3, 3, 3));
                }
                drawPage(p, QRectF(source ? kSrcIconX : kDstIconX, top + kIconY, 42, 55));
                p.setPen(t.text);
                QFont b = f;
                for(int line = 0; line < 2; ++line) {
                    const bool bold = line == 0 ? (source ? r.srcDateBold : r.dstDateBold) : (source ? r.srcSizeBold : r.dstSizeBold);
                    b.setBold(bold);
                    p.setFont(b);
                    p.drawText(factRect(top, source, line), Qt::AlignVCenter | Qt::AlignLeft,
                               line == 0 ? (source ? r.srcDate : r.dstDate) : (source ? r.srcSize : r.dstSize));
                }
            }
        }
        const int endTop = int(visible_.size()) * pitch - offset_;
        if(endTop >= 0 && endTop < height()) p.fillRect(QRect(0, endTop, contentW, 1), t.separator);
        if(scrollbarVisible()) {   // thin overlay scroll bar: a 3 px thumb in a 14 px track
            const int track = height();
            const int total = int(visible_.size()) * pitch;
            const int thumbH = std::max(24, track * track / std::max(total, 1));
            const int thumbY = maxOffset() ? int(double(track - thumbH) * offset_ / maxOffset()) : 0;
            p.fillRect(QRect(width() - 14, 0, 14, track), t.dark ? QColor(38, 38, 38) : QColor(240, 240, 240));
            p.fillRect(QRect(width() - 8, thumbY, 3, thumbH), t.dark ? QColor(160, 160, 160) : QColor(130, 130, 130));
        }
    }
    void mousePressEvent(QMouseEvent* e) override {
        if(e->button() != Qt::LeftButton) { QWidget::mousePressEvent(e); return; }   // only the primary button marks a box
        setFocus();
        const QPoint pos = e->position().toPoint();
        for(int slot = 0; slot < visible_.size(); ++slot) {
            const int item = visible_[slot];
            for(const bool source : {true, false}) {
                if(boxRect(item, source).adjusted(-3, -3, 3, 3).contains(pos)) { cur_ = item; curSource_ = source; toggle(item, source); return; }
            }
        }
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        const int slot = (e->position().toPoint().y() + offset_) / ExplorerConflictListDialog::kRowPitch;
        if(slot >= 0 && slot < visible_.size()) hoverRow(visible_[slot]);
        else setToolTip(QString());
        QWidget::mouseMoveEvent(e);
    }
    void wheelEvent(QWheelEvent* e) override {
        // measured: 3 notches moved the list by 92 px
        wheelCarry_ += e->angleDelta().y() / 120.0 * 30.67;
        const int step = int(wheelCarry_);
        wheelCarry_ -= step;
        setOffset(offset_ - step);
        e->accept();
    }
    // Focus == what is drawn == what a key acts on: the dotted ring marks the cell Space toggles. A key that finds the ring hidden (focus
    // arrived by the mouse, the row was hidden by "Ignorar N arquivos...", the cell was scrolled out of view) only brings the ring back
    // (and the cell into view); it never acts on a cell the user cannot see. Enter is not handled here: it presses buttons, it does not
    // mark boxes.
    void keyPressEvent(QKeyEvent* e) override {
        const int key = e->key();
        const bool ours = key == Qt::Key_Down || key == Qt::Key_Up || key == Qt::Key_Left || key == Qt::Key_Right || key == Qt::Key_PageDown ||
                          key == Qt::Key_PageUp || key == Qt::Key_Home || key == Qt::Key_End || key == Qt::Key_Space;
        if(!ours || visible_.isEmpty()) { QWidget::keyPressEvent(e); return; }
        if(!ringShown()) {   // reveal first, act on the next key
            keyboard_ = true;
            if(cur_ < 0 || slotOf(cur_) < 0) { cur_ = visible_.first(); curSource_ = true; }
            scrollToCurrent();
            update();
            return;
        }
        int slot = slotOf(cur_);
        switch(key) {
        case Qt::Key_Down: slot = std::min(slot + 1, int(visible_.size()) - 1); break;
        case Qt::Key_Up: slot = std::max(slot - 1, 0); break;
        case Qt::Key_Left: curSource_ = true; break;
        case Qt::Key_Right: curSource_ = false; break;
        case Qt::Key_PageDown: setOffset(offset_ + height() - ExplorerConflictListDialog::kRowPitch); update(); return;
        case Qt::Key_PageUp: setOffset(offset_ - height() + ExplorerConflictListDialog::kRowPitch); update(); return;
        case Qt::Key_Home: slot = 0; break;
        case Qt::Key_End: slot = int(visible_.size()) - 1; break;
        case Qt::Key_Space:
            if(!e->isAutoRepeat()) toggle(cur_, curSource_);   // a held Space does not flip the box back and forth
            return;
        default: return;
        }
        cur_ = visible_[slot];
        scrollToCurrent();
        update();
    }
    void resizeEvent(QResizeEvent* e) override { QWidget::resizeEvent(e); setOffset(offset_); }
    void focusInEvent(QFocusEvent* e) override {
        keyboard_ = window()->property("conflictSettled").toBool() &&
                    (e->reason() == Qt::TabFocusReason || e->reason() == Qt::BacktabFocusReason || e->reason() == Qt::ShortcutFocusReason);
        if(keyboard_ && !visible_.isEmpty() && (cur_ < 0 || slotOf(cur_) < 0)) { cur_ = visible_.first(); curSource_ = true; }
        if(keyboard_) scrollToCurrent();
        QWidget::focusInEvent(e);
        update();
    }
    void focusOutEvent(QFocusEvent* e) override { QWidget::focusOutEvent(e); update(); }
    bool event(QEvent* e) override {
        if(e->type() == QEvent::ToolTip) {
            auto* h = static_cast<QHelpEvent*>(e);
            const int slot = (h->pos().y() + offset_) / ExplorerConflictListDialog::kRowPitch;
            if(slot >= 0 && slot < visible_.size()) hoverRow(visible_[slot]);
        }
        return QWidget::event(e);
    }

private:
    // The ring is drawn (so the cell is the one Space would toggle) only for a focused list, keyboard focus, a visible row, fully in view.
    bool ringShown() const {
        if(!hasFocus() || !keyboard_ || cur_ < 0) return false;
        const int slot = slotOf(cur_);
        if(slot < 0) return false;
        const int top = slot * ExplorerConflictListDialog::kRowPitch - offset_;
        return top >= 0 && top + ExplorerConflictListDialog::kRowPitch <= height() + 1;
    }
    void scrollToCurrent() {
        const int slot = slotOf(cur_);
        if(slot < 0) return;
        const int top = slot * ExplorerConflictListDialog::kRowPitch;
        if(top < offset_) setOffset(top);
        else if(top + ExplorerConflictListDialog::kRowPitch > offset_ + height()) setOffset(top + ExplorerConflictListDialog::kRowPitch - height());
    }
    bool scrollbarVisible() const { return maxOffset() > 0; }
    int nameWidth() const { return (scrollbarVisible() ? width() - 14 : width()) - 27 - 8; }
    QRectF nameRect(int top) const { return QRectF(27, top + 5, nameWidth(), 18); }
    QRectF factRect(int top, bool source, int line) const { return QRectF(source ? kSrcFactX : kDstFactX, top + 28 + line * 15, 150, 16); }
    QString elide(const QString& name) const {
        QFont f = font();
        f.setPixelSize(12);
        return QFontMetrics(f).elidedText(name, Qt::ElideMiddle, nameWidth(), Qt::TextSingleLine);
    }
    void rebuildVisible() {
        visible_.clear();
        for(int i = 0; i < rows_.size(); ++i)
            if(!hidden(i)) visible_.append(i);
    }
    void drawBox(QPainter& p, const QRect& box, bool on) const {
        const ExplorerDialogTheme& t = *theme_;
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF b = QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5);
        const QColor edge = t.dark ? QColor(170, 170, 170) : QColor(96, 96, 96);
        p.setPen(QPen(on ? t.barFill : edge, 1));
        p.setBrush(on ? QBrush(t.barFill) : QBrush(Qt::NoBrush));
        p.drawRoundedRect(b, 3, 3);
        if(on) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(t.dark ? QColor(0, 0, 0) : QColor(255, 255, 255), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({QPointF(b.left() + 3, b.center().y() + 0.3), QPointF(b.left() + 5.2, b.center().y() + 2.6), QPointF(b.right() - 2.6, b.top() + 3.4)}));
        }
        p.restore();
    }
    void drawPage(QPainter& p, const QRectF& rect) const {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = rect.adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath page;
        page.moveTo(r.left(), r.top());
        page.lineTo(r.right() - 12, r.top());
        page.lineTo(r.right(), r.top() + 12);
        page.lineTo(r.right(), r.bottom());
        page.lineTo(r.left(), r.bottom());
        page.closeSubpath();
        const bool dark = theme_->dark;
        p.setPen(QPen(dark ? QColor(160, 160, 160) : QColor(140, 140, 140), 1));
        p.setBrush(dark ? QColor(250, 250, 250) : QColor(252, 252, 252));
        p.drawPath(page);
        p.setBrush(dark ? QColor(214, 214, 214) : QColor(228, 228, 228));
        p.drawPolygon(QPolygonF({QPointF(r.right() - 12, r.top()), QPointF(r.right() - 12, r.top() + 12), QPointF(r.right(), r.top() + 12)}));
        p.restore();
    }

    ExplorerConflictListDialog* owner_;
    const ExplorerDialogTheme* theme_;
    QVector<Row> rows_;
    QVector<int> visible_;
    bool ignore_ = false;
    int offset_ = 0;
    int cur_ = -1;
    bool curSource_ = true;
    double wheelCarry_ = 0;
    bool keyboard_ = false;
};

// The folder the header boxes speak for: its name when every row comes from one folder, else how many folders there are (the first row's
// name would label the whole column, and the box would look like it only marks that folder's files).
QString ExplorerConflictListDialog::foldersText(const QVector<Item>& items, bool source) {
    if(items.isEmpty()) return QString();
    QSet<QString> folders;
    for(const Item& it : items) folders.insert(source ? it.source.folder : it.dest.folder);
    if(folders.size() <= 1) return source ? items.first().source.folder : items.first().dest.folder;
    return source ? tr("%1 pastas de origem").arg(folders.size()) : tr("%1 pastas de destino").arg(folders.size());
}

QString ExplorerConflictListDialog::titleFor(int count) {
    return count == 1 ? QStringLiteral("Conflito de Arquivo 1")
                      : QStringLiteral("%1 Conflitos de arquivo no Total").arg(ExplorerTransferFormat::count(quint64(count)));
}
QString ExplorerConflictListDialog::dateText(const QDateTime& t) { return t.isValid() ? t.toString(QStringLiteral("dd/MM/yyyy HH:mm")) : QString(); }

ExplorerConflictListDialog::ExplorerConflictListDialog(const QVector<Item>& items, QWidget* parent)
    : QDialog(parent), items_(items), chrome_(new ExplorerDialogChrome(this, kWidth, kHeight)) {
    setObjectName(QStringLiteral("explorerTransferCompare"));
    setModal(true);
    const int m = chrome_->margin();
    chrome_->setCloseOnly(true);
    chrome_->setTitle(titleFor(int(items.size())));
    connect(chrome_, &ExplorerDialogChrome::closeRequested, this, [this] { finish(Outcome::Cancel); });
    const ExplorerDialogTheme& th = chrome_->theme();
    headline_ = new QLabel(QStringLiteral("Quais arquivos você deseja manter?"), this);
    headline_->setObjectName(QStringLiteral("conflictListHeadline"));
    headline_->setGeometry(m + 26, m + 42, 470, 22);
    sub_ = new QLabel(QStringLiteral("Se você selecionar as duas versões, um número será adicionado ao nome do arquivo copiado."), this);
    sub_->setObjectName(QStringLiteral("conflictListSub"));
    sub_->setWordWrap(true);
    sub_->setGeometry(m + 26, m + 64, 470, 36);   // two lines of 12 px text (the text-fit audit asked for 34 px with a wide fallback font)
    const QString srcFolder = foldersText(items, true);
    const QString dstFolder = foldersText(items, false);
    sourceAll_ = new FlatCheck(QString(), &th, this);
    sourceAll_->setObjectName(QStringLiteral("conflictSourceAll"));
    sourceAll_->setGeometry(m + 26 - 1, m + 119 - 3, 13 + 1 + 5, 19);
    destAll_ = new FlatCheck(QString(), &th, this);
    destAll_->setObjectName(QStringLiteral("conflictDestinationAll"));
    destAll_->setGeometry(m + 268 - 1, m + 119 - 3, 13 + 1 + 5, 19);
    // "Arquivos de <folder>": the folder name is a link-coloured, middle-elided run of its own
    sourcePrefix_ = new QLabel(QStringLiteral("Arquivos de"), this);
    sourcePrefix_->setObjectName(QStringLiteral("conflictSourceLabel"));
    sourceFolder_ = new ExplorerElidedLabel(this);
    sourceFolder_->setObjectName(QStringLiteral("conflictSourceFolder"));
    destPrefix_ = new QLabel(QStringLiteral("Arquivos já em"), this);
    destPrefix_->setObjectName(QStringLiteral("conflictDestinationLabel"));
    destFolder_ = new ExplorerElidedLabel(this);
    destFolder_->setObjectName(QStringLiteral("conflictDestinationFolder"));
    for(QLabel* l : {sourceFolder_, destFolder_}) l->setTextFormat(Qt::PlainText);
    (void)srcFolder;
    (void)dstFolder;
    sourceAll_->setAccessibleName(QStringLiteral("Arquivos de %1").arg(srcFolder));
    destAll_->setAccessibleName(QStringLiteral("Arquivos já em %1").arg(dstFolder));
    auto* view = new ConflictListView(items, &th, this);
    list_ = view;
    list_->setGeometry(m + 1, m + kListTop, kWidth - 2, kListHeight);
    list_->setAccessibleName(QStringLiteral("Lista de conflitos de arquivo"));
    ignore_ = new FlatCheck(QStringLiteral("Ignorar %1 arquivos com mesma data e tamanho").arg(view->identicalCount()), &th, this);
    ignore_->setObjectName(QStringLiteral("conflictIgnoreIdentical"));
    ignore_->setGeometry(m + 11, m + 494, int(ignore_->sizeHint().width()) + 4, 18);
    ignore_->setEnabled(view->identicalCount() > 0);   // NOT MEASURED with zero identical pairs: the box stays but cannot be used
    continue_ = new OutlineButton(QStringLiteral("Continuar"), &th, this);
    continue_->setObjectName(QStringLiteral("conflictContinue"));
    continue_->setGeometry(m + 326, m + 491, 91, 24);
    cancel_ = new OutlineButton(QStringLiteral("Cancelar"), &th, this);
    cancel_->setObjectName(QStringLiteral("conflictListCancel"));
    cancel_->setGeometry(m + 425, m + 491, 91, 24);
    connect(sourceAll_, &QCheckBox::clicked, this, [view](bool) { view->setAll(true, view->state(true) != Qt::Checked); });
    connect(destAll_, &QCheckBox::clicked, this, [view](bool) { view->setAll(false, view->state(false) != Qt::Checked); });
    connect(static_cast<QCheckBox*>(ignore_), &QCheckBox::toggled, this, [this, view](bool on) { view->setIgnoreIdentical(on); syncHeaders(); });
    connect(continue_, &QPushButton::clicked, this, [this] { finish(Outcome::Continue); });
    connect(cancel_, &QPushButton::clicked, this, [this] { finish(Outcome::Cancel); });
    applyTheme();
    setTabOrder(sourceAll_, destAll_);
    setTabOrder(destAll_, list_);
    setTabOrder(list_, ignore_);
    setTabOrder(ignore_, continue_);
    setTabOrder(continue_, cancel_);
    syncHeaders();
    // This page opens by itself and a decision on it is a decision about overwriting: it opens on the non-destructive "Cancelar" (nothing
    // is marked, Continuar would skip everything), never on a box. See inputShielded() for the clicks/keys aimed at the previous page.
    cancel_->setFocus(Qt::OtherFocusReason);
    for(QWidget* w : {static_cast<QWidget*>(sourceAll_), static_cast<QWidget*>(destAll_), static_cast<QWidget*>(ignore_), list_,
                      static_cast<QWidget*>(continue_), static_cast<QWidget*>(cancel_), static_cast<QWidget*>(this)})
        w->installEventFilter(this);
}

// A click or Enter/Space aimed at the page that was here a moment ago (the second click of a double click on "Deixe-me decidir", a held
// Enter) must not mark a box or press a button of this one: for kDefaultInputShieldMs after it is shown, presses, double clicks and
// Enter/Return/Space are swallowed. Esc, the close button and keyboard navigation (Tab, arrows) are never held back: giving up is always possible.
bool ExplorerConflictListDialog::inputShielded() const {
    const int ms = ExplorerConflictDialog::inputShieldMs();
    return ms > 0 && shownAt_.isValid() && shownAt_.elapsed() < ms;
}

bool ExplorerConflictListDialog::eventFilter(QObject* watched, QEvent* e) {
    if(inputShielded()) {
        switch(e->type()) {
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
            if(watched != this) return true;
            break;
        case QEvent::KeyPress:
        case QEvent::KeyRelease: {
            const int k = static_cast<QKeyEvent*>(e)->key();
            if(k == Qt::Key_Return || k == Qt::Key_Enter || k == Qt::Key_Space) return true;
            break;
        }
        default: break;
        }
    }
    return QDialog::eventFilter(watched, e);
}

void ExplorerConflictListDialog::applyTheme() {
    const ExplorerDialogTheme t = ExplorerDialogTheme::of(ExplorerDialogTheme::paletteIsDark());
    chrome_->setTheme(t);
    const QString css = QStringLiteral("QLabel{background:transparent;color:%1;font-size:12px;}").arg(t.text.name());
    sub_->setStyleSheet(css);
    sourcePrefix_->setStyleSheet(css);
    destPrefix_->setStyleSheet(css);
    const QString linkCss = QStringLiteral("QLabel{background:transparent;color:%1;font-size:12px;}").arg(t.link.name());
    sourceFolder_->setStyleSheet(linkCss);
    destFolder_->setStyleSheet(linkCss);
    headline_->setStyleSheet(QStringLiteral("QLabel{background:transparent;color:%1;font-size:15px;}").arg(t.link.name()));
    layoutHeaderLabels();
    for(QAbstractButton* b : {sourceAll_, destAll_, ignore_}) static_cast<FlatCheck*>(b)->setTheme(&chrome_->theme());
    static_cast<ConflictListView*>(list_)->setTheme(&chrome_->theme());
    update();
}

// "Arquivos de <pasta>" / "Arquivos já em <pasta>": the prefix keeps its width, the folder name takes (and is elided to) what is left of the
// column; the full name stays in the tooltip.
void ExplorerConflictListDialog::layoutHeaderLabels() {
    const int m = chrome_->margin();
    QFont f = font();
    f.setPixelSize(12);
    const QFontMetrics fm(f);
    const auto place = [&](QLabel* prefix, QLabel* folder, int x, int width, const QString& name) {
        const int pw = fm.horizontalAdvance(prefix->text()) + 4;
        prefix->setGeometry(m + x, m + 117, pw, 18);
        const int room = std::max(20, width - pw);
        folder->setGeometry(m + x + pw, m + 117, room, 18);
        const QString shown = fm.elidedText(name, Qt::ElideMiddle, room, Qt::TextSingleLine);
        folder->setText(shown);
        folder->setToolTip(shown != name ? name : QString());
    };
    const QString src = foldersText(items_, true);
    const QString dst = foldersText(items_, false);
    place(sourcePrefix_, sourceFolder_, 44, 214, src);
    place(destPrefix_, destFolder_, 286, 230, dst);
}

void ExplorerConflictListDialog::changeEvent(QEvent* e) {
    QDialog::changeEvent(e);
    if(e->type() == QEvent::PaletteChange || e->type() == QEvent::ApplicationPaletteChange) applyTheme();
}

void ExplorerConflictListDialog::syncHeaders() {
    auto* view = static_cast<ConflictListView*>(list_);
    const QSignalBlocker a(sourceAll_), b(destAll_);
    static_cast<QCheckBox*>(sourceAll_)->setTristate(true);
    static_cast<QCheckBox*>(destAll_)->setTristate(true);
    static_cast<QCheckBox*>(sourceAll_)->setCheckState(view->state(true));
    static_cast<QCheckBox*>(destAll_)->setCheckState(view->state(false));
    sourceAll_->update();
    destAll_->update();
}

int ExplorerConflictListDialog::visibleItemCount() const { return static_cast<ConflictListView*>(list_)->visibleCount(); }
int ExplorerConflictListDialog::identicalCount() const { return static_cast<ConflictListView*>(list_)->identicalCount(); }
bool ExplorerConflictListDialog::keepSource(int i) const { return static_cast<ConflictListView*>(list_)->row(i).keepSource; }
bool ExplorerConflictListDialog::keepDestination(int i) const { return static_cast<ConflictListView*>(list_)->row(i).keepDest; }
void ExplorerConflictListDialog::setKeep(int i, bool s, bool d) {
    auto* view = static_cast<ConflictListView*>(list_);
    view->row(i).keepSource = s;
    view->row(i).keepDest = d;
    view->changed();
}
bool ExplorerConflictListDialog::ignoreIdentical() const { return static_cast<ConflictListView*>(list_)->ignoreIdentical(); }
void ExplorerConflictListDialog::setIgnoreIdentical(bool on) { static_cast<QCheckBox*>(ignore_)->setChecked(on); }
Qt::CheckState ExplorerConflictListDialog::sourceHeaderState() const { return static_cast<QCheckBox*>(sourceAll_)->checkState(); }
Qt::CheckState ExplorerConflictListDialog::destinationHeaderState() const { return static_cast<QCheckBox*>(destAll_)->checkState(); }
int ExplorerConflictListDialog::scrollOffset() const { return static_cast<ConflictListView*>(list_)->offset(); }
void ExplorerConflictListDialog::scrollTo(int offset) { static_cast<ConflictListView*>(list_)->setOffset(offset); }
QRect ExplorerConflictListDialog::boxRect(int item, bool source) const { return static_cast<ConflictListView*>(list_)->boxRect(item, source); }
void ExplorerConflictListDialog::hoverRowForTesting(int item) { static_cast<ConflictListView*>(list_)->hoverRow(item); }

QVector<ExplorerConflictDialog::Decision> ExplorerConflictListDialog::decisions() const {
    using R = ExplorerConflictDialog::Result;
    auto* view = static_cast<ConflictListView*>(list_);
    QVector<ExplorerConflictDialog::Decision> out;
    out.reserve(items_.size());
    for(int i = 0; i < items_.size(); ++i) {
        ExplorerConflictDialog::Decision d;
        d.key = items_[i].key;
        const auto& r = view->row(i);
        // The destination is never overwritten unless the source box is the only one ticked; nothing ticked (or hidden by the
        // "Ignorar ... mesma data e tamanho" box) keeps what is there. Observed on the VM.
        if(view->hidden(i)) d.result = R::Skip;
        else if(r.keepSource && r.keepDest) d.result = R::KeepBoth;
        else if(r.keepSource) d.result = R::Replace;
        else d.result = R::Skip;
        out << d;
    }
    return out;
}

void ExplorerConflictListDialog::finish(Outcome o) {
    outcome_ = o;
    QDialog::done(o == Outcome::Continue ? Accepted : Rejected);
}
void ExplorerConflictListDialog::reject() { finish(Outcome::Cancel); }

void ExplorerConflictListDialog::keyPressEvent(QKeyEvent* e) {
    if(e->key() == Qt::Key_Escape) { finish(Outcome::Back); return; }   // observed: Esc goes back to the three-choice page
    if(e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        // Enter presses the FOCUSED button and nothing else (there is no default button: Continuar is never pressed by an Enter that was
        // aimed elsewhere); a held key does not repeat it.
        if(!e->isAutoRepeat())
            if(auto* b = qobject_cast<QPushButton*>(focusWidget()); b && b->isEnabled() && b->isVisible()) b->click();
        return;
    }
    QDialog::keyPressEvent(e);
}

void ExplorerConflictListDialog::showEvent(QShowEvent* e) {
    QDialog::showEvent(e);
    chrome_->onShow();
    shownAt_.start();
    if(!testAttribute(Qt::WA_Moved)) chrome_->placeInitially(0);
    QTimer::singleShot(0, this, [this] { setProperty("conflictSettled", true); });
}
void ExplorerConflictListDialog::resizeEvent(QResizeEvent* e) { QDialog::resizeEvent(e); chrome_->onResize(); }

void ExplorerConflictListDialog::paintEvent(QPaintEvent*) {
    QPainter p(this);
    chrome_->paint(p);
    const ExplorerDialogTheme& t = chrome_->theme();
    const int m = chrome_->margin();
    p.setRenderHint(QPainter::Antialiasing, false);
    // footer strip (measured #202020 in the dark theme) under a 1 px separator at y = 481
    p.fillRect(QRect(m + 1, m + 482, kWidth - 2, kHeight - 483), t.dark ? QColor(32, 32, 32) : QColor(243, 243, 243));
    p.fillRect(QRect(m + 1, m + 481, kWidth - 2, 1), t.separator);
}

// "Conflito de Arquivo 1": which versions to keep. Both -> keep both (numbered), only the new one -> replace, only the old one -> skip.
void ExplorerConflictDialog::setScriptForTesting(const Script* script) { g_script = script; }

ExplorerConflictDialog::ListOutcome ExplorerConflictDialog::decideEach(const QVector<ConflictItem>& items, QVector<Decision>* decisions, QWidget* parent) {
    if(g_script && g_script->list) return g_script->list(items, decisions);
    // Heap-allocated and watched, like every page: it is a child of `parent` (the progress window), and if that window is destroyed inside the
    // nested loop the destructor deletes this page too. Nothing of it is read afterwards unless it is still alive, and it is deleted exactly once.
    QPointer<ExplorerConflictListDialog> dlg(new ExplorerConflictListDialog(items, parent));
    dlg->exec();
    if(!dlg) return ListOutcome::Cancel;
    const ListOutcome outcome = dlg->outcome();
    if(outcome == ListOutcome::Continue && decisions) *decisions = dlg->decisions();
    delete dlg.data();
    return outcome;
}

void ExplorerConflictDialog::run() {
    if(g_script && g_script->choicePage) {
        result_ = g_script->choicePage(kind_);
        return;
    }
    exec();
}

ExplorerConflictDialog::Result ExplorerConflictDialog::compare() {
    ConflictItem item;
    item.key = dest_.name;
    item.source = src_;
    item.dest = dest_;
    if(haveCompareTestChoice_) {
        return keepSource_ && keepDestination_ ? Result::KeepBoth : keepSource_ ? Result::Replace : keepDestination_ ? Result::Skip : Result::Cancel;
    }
    QVector<Decision> d;
    const ListOutcome o = decideEach({item}, &d, this);
    if(o == ListOutcome::Back) return Result::Back;
    if(o == ListOutcome::Cancel || d.isEmpty()) return Result::Cancel;
    return d.first().result;
}
