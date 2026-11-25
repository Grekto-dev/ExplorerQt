// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerconflictdialog.h"
#include "explorertransferformat.h"

#include <QApplication>
#include <QCheckBox>
#include <QEvent>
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

// Check box of the comparison page: a 16 x 16 square with a 1 px border and a check mark (the style-sheet driven native indicator
// disappears on the dark palette; the Windows one is a plain outlined square, filled with the accent colour when checked).
class ChoiceBox final : public QCheckBox {
public:
    ChoiceBox(const QString& text, const ExplorerDialogTheme* theme, QWidget* parent) : QCheckBox(text, parent), theme_(theme) {
        setFocusPolicy(Qt::StrongFocus);
        setCursor(Qt::ArrowCursor);
    }
    QSize sizeHint() const override {
        const QFontMetrics fm(font());
        return {16 + 8 + fm.horizontalAdvance(text()), 18};
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF box(0.5, (height() - 16) / 2.0 + 0.5, 15, 15);
        p.setPen(QPen(isChecked() ? theme_->barFill : theme_->glyph, 1));
        if(isChecked()) p.setBrush(theme_->barFill);
        else p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box, 2.5, 2.5);
        if(isChecked()) {
            p.setPen(QPen(theme_->dark ? QColor(0, 0, 0) : QColor(255, 255, 255), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF({QPointF(box.left() + 3.6, box.center().y()), QPointF(box.left() + 6.4, box.center().y() + 3), QPointF(box.right() - 3.2, box.top() + 4)}));
        }
        if(hasFocus()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(theme_->focusRing, 1, Qt::DotLine));
            p.drawRect(QRectF(box).adjusted(-2, -2, 2, 2));
        }
        p.setPen(theme_->text);
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        p.drawText(QRectF(24, 0, width() - 24, height()), Qt::AlignVCenter | Qt::AlignLeft, text());
    }
private:
    const ExplorerDialogTheme* theme_;
};

// Generic file-page icon (white page with a folded corner), drawn: the VM showed the same blank page for every unknown type.
class PageIcon final : public QWidget {
public:
    PageIcon(const ExplorerDialogTheme* theme, QWidget* parent) : QWidget(parent), theme_(theme) { setAttribute(Qt::WA_TransparentForMouseEvents); }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath page;
        page.moveTo(r.left(), r.top());
        page.lineTo(r.right() - 12, r.top());
        page.lineTo(r.right(), r.top() + 12);
        page.lineTo(r.right(), r.bottom());
        page.lineTo(r.left(), r.bottom());
        page.closeSubpath();
        p.setPen(QPen(theme_->dark ? QColor(160, 160, 160) : QColor(140, 140, 140), 1));
        p.setBrush(theme_->dark ? QColor(250, 250, 250) : QColor(252, 252, 252));
        p.drawPath(page);
        p.setBrush(theme_->dark ? QColor(214, 214, 214) : QColor(228, 228, 228));
        p.drawPolygon(QPolygonF({QPointF(r.right() - 12, r.top()), QPointF(r.right() - 12, r.top() + 12), QPointF(r.right(), r.top() + 12)}));
    }
private:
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

// "Conflito de Arquivo 1": which versions to keep. Both -> keep both (numbered), only the new one -> replace, only the old one -> skip.
ExplorerConflictDialog::Result ExplorerConflictDialog::compare() {
    const auto decide = [](bool s, bool d) { return s && d ? Result::KeepBoth : s ? Result::Replace : d ? Result::Skip : Result::Cancel; };
    if(haveCompareTestChoice_) return decide(keepSource_, keepDestination_);
    // The window is heap-allocated and watched: it is a child of this page, so it dies with it, and the page dies with the progress window
    // (a destroyed owner inside the nested loop below). Nothing of `this` or of the child widgets is touched after exec() unless both are
    // still alive, and the dialog is deleted exactly once, here.
    QPointer<ExplorerConflictDialog> self(this);
    QPointer<QDialog> guard(new QDialog(this));
    QDialog& dlg = *guard;
    dlg.setObjectName(QStringLiteral("explorerTransferCompare"));
    dlg.setModal(true);
    auto* chrome = new ExplorerDialogChrome(&dlg, 527, 525);
    const ExplorerDialogTheme th = ExplorerDialogTheme::of(ExplorerDialogTheme::paletteIsDark());
    chrome->setTheme(th);
    chrome->setTitle(QStringLiteral("Conflito de Arquivo 1"));
    const int m = chrome->margin();
    const QString css = QStringLiteral("QLabel,QCheckBox{background:transparent;color:%1;font-size:12px;}").arg(th.text.name());
    dlg.setStyleSheet(css);
    auto* head = new QLabel(QStringLiteral("Quais arquivos você deseja manter?"), &dlg);
    head->setStyleSheet(QStringLiteral("QLabel{background:transparent;color:%1;font-size:15px;}").arg(th.link.name()));
    head->setGeometry(m + 26, m + 42, 470, 22);
    auto* sub = new QLabel(QStringLiteral("Se você selecionar as duas versões, um número será adicionado ao nome do arquivo copiado."), &dlg);
    sub->setWordWrap(true);
    sub->setGeometry(m + 26, m + 64, 470, 32);
    auto* srcAll = new ChoiceBox(QStringLiteral("Arquivos de %1").arg(src_.folder), &th, &dlg);
    srcAll->setGeometry(m + 26, m + 117, 230, 18);
    auto* dstAll = new ChoiceBox(QStringLiteral("Arquivos já em %1").arg(dest_.folder), &th, &dlg);
    dstAll->setGeometry(m + 267, m + 117, 230, 18);
    auto* name = new QLabel(dest_.name, &dlg);
    name->setGeometry(m + 26, m + 150, 470, 16);
    auto* srcOne = new ChoiceBox(QString(), &th, &dlg);
    srcOne->setGeometry(m + 26, m + 180, 18, 18);
    auto* dstOne = new ChoiceBox(QString(), &th, &dlg);
    dstOne->setGeometry(m + 267, m + 180, 18, 18);
    for(const int x : {m + 54, m + 294}) {
        auto* icon = new PageIcon(&th, &dlg);
        icon->setGeometry(x, m + 174, 42, 54);
    }
    const auto facts = [&](const FileFacts& f, int x) {
        auto* l = new QLabel(QStringLiteral("%1\n%2").arg(f.modified.isValid() ? f.modified.toString(QStringLiteral("dd/MM/yyyy HH:mm")) : QString(),
                                                           ExplorerTransferFormat::dataSize(f.size)), &dlg);
        l->setGeometry(m + x, m + 174, 150, 40);
    };
    facts(src_, 112);
    facts(dest_, 354);
    connect(srcAll, &QCheckBox::toggled, srcOne, &QCheckBox::setChecked);
    connect(dstAll, &QCheckBox::toggled, dstOne, &QCheckBox::setChecked);
    auto* go = new OutlineButton(QStringLiteral("Continuar"), &th, &dlg);
    go->setGeometry(m + 325, m + 491, 91, 23);
    auto* no = new OutlineButton(QStringLiteral("Cancelar"), &th, &dlg);
    no->setGeometry(m + 424, m + 491, 91, 23);
    go->setEnabled(false);
    const auto refresh = [&] { go->setEnabled(srcOne->isChecked() || dstOne->isChecked()); go->update(); };
    connect(srcOne, &QCheckBox::toggled, &dlg, refresh);
    connect(dstOne, &QCheckBox::toggled, &dlg, refresh);
    connect(go, &QPushButton::clicked, &dlg, &QDialog::accept);
    connect(no, &QPushButton::clicked, &dlg, &QDialog::reject);
    connect(chrome, &ExplorerDialogChrome::closeRequested, &dlg, &QDialog::reject);
    // Paint the chrome through an event filter-free approach: a child painter widget would be overkill; QDialog::paintEvent is not virtual-
    // overridable on a local dialog, so the body is drawn by a transparent overlay widget lowered under the controls.
    class Backdrop final : public QWidget {
    public:
        Backdrop(ExplorerDialogChrome* c, QWidget* parent) : QWidget(parent), chrome_(c) { setAttribute(Qt::WA_TransparentForMouseEvents); }
    protected:
        void paintEvent(QPaintEvent*) override {
            QPainter p(this);
            chrome_->paint(p);
            const auto& t = chrome_->theme();
            const int m = chrome_->margin();
            p.fillRect(QRect(m + 1, m + 143, 525, 1), t.separator);
            p.fillRect(QRect(m + 1, m + 481, 525, 1), t.separator);
        }
    private:
        ExplorerDialogChrome* chrome_;
    };
    auto* back = new Backdrop(chrome, &dlg);
    back->setGeometry(0, 0, dlg.width(), dlg.height());
    back->lower();
    dlg.move(pos());
    chrome->placeInitially(0);
    QPointer<QCheckBox> keepSrc(srcOne), keepDst(dstOne);
    const int code = dlg.exec();
    if(!self || !guard || !keepSrc || !keepDst) {   // the owner went away while the page was open
        delete guard.data();
        return Result::Cancel;
    }
    const Result r = code == QDialog::Accepted ? decide(keepSrc->isChecked(), keepDst->isChecked()) : Result::Cancel;
    delete guard.data();
    return r;
}
