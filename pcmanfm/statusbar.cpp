/*
    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with this program; if not, write to the Free Software Foundation, Inc.,
    51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/

#include "statusbar.h"
#include <QEvent>
#include <QPainter>
#include <QStyleOption>
#include <QAction>
#include <QToolButton>
#include <QHBoxLayout>
#include "explorerstyle_nav.h"
#include "exploreranimation.h"
#include "explorericons.h"

#define MESSAGE_DELAY 250

namespace PCManFM {

namespace {
// Status-bar mode button: 24x24, measured glyphs (A14): details = 4 lines x 12 px at y 8/11/14/17, large icons =
// 12x10 frame at x 6..17,y 6..15 with a line under it at y 17; active = 1px #0078d4 border + #e5f3fb fill.
class ModeButton : public QToolButton {
public:
    enum Kind { Details, LargeIcons };
    ModeButton(Kind kind, QWidget* parent) : QToolButton(parent), kind_(kind) {
        setFixedSize(kExplorerStatusButtonSize, kExplorerStatusButtonSize);
        setAutoRaise(true); setFocusPolicy(Qt::NoFocus); setCheckable(true);
    }
protected:
    void nextCheckState() override {}   // the checked state belongs to the view-mode action, not to the click
    void paintEvent(QPaintEvent*) override {
        const ExplorerNavTokens& t = explorerNavTokens(ExplorerAnimation::darkMode());
        QPainter p(this);
        p.fillRect(rect(), t.background);
        const bool active = isChecked();
        if(active) { p.fillRect(rect(), t.modeActiveFill); p.setPen(t.modeActiveBorder); p.drawRect(rect().adjusted(0, 0, -1, -1)); }
        else if(underMouse() || isDown()) p.fillRect(rect(), t.modeHover);
        // Clean set: the redrawn view-details / view-large-icons art (16x16 canvas) painted through the icon, so it follows the
        // scheme, the set and the device pixel ratio. The canvas sits where the measured ink does (A14): the details lines are
        // y 3/6/9/12 of the canvas -> button rows 8/11/14/17 (offset 5), the large-icons frame starts at canvas (2,2) -> button
        // (6,6) (offset 4). fill_dark #E0DFDF is the D4 adoption, NOT measured. Fluent (or no clean art): the painter below.
        const QString name = kind_ == Details ? QStringLiteral("view-details") : QStringLiteral("view-large-icons");
        if(ExplorerIcons::cleanSetActive() && ExplorerIcons::resourcePath(name, false).contains(QLatin1String("win11-clean"))) {
            const QIcon icon = ExplorerIcons::icon(name);
            if(!icon.isNull()) {
                const int offset = kind_ == Details ? 5 : 4;
                icon.paint(&p, QRect(offset, offset, 16, 16), Qt::AlignCenter, QIcon::Normal);
                return;
            }
        }
        p.setPen(t.glyph);
        if(kind_ == Details) {
            for(int y : {8, 11, 14, 17}) p.drawLine(7, y, 18, y);
        } else {
            p.drawRect(QRect(6, 6, 11, 9));
            p.drawLine(6, 17, 17, 17);
        }
    }
private:
    Kind kind_;
};
}

Label::Label(QWidget* parent, Qt::WindowFlags f):
  QLabel(parent, f),
  lastWidth_(0) {
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    // set a min width to prevent the window from widening with long texts
    setMinimumWidth(fontMetrics().averageCharWidth() * 10);
}

// A simplified version of QLabel::paintEvent()
// without pixmap or shortcut but with eliding.
void Label::paintEvent(QPaintEvent* /*event*/) {
    QRect cr = contentsRect().adjusted(margin(), margin(), -margin(), -margin());
    QString txt = text();
    // if the text is changed or its rect is resized (due to window resizing),
    // find whether it needs to be elided...
    if (txt != lastText_ || cr.width() != lastWidth_) {
        lastText_ = txt;
        lastWidth_ = cr.width();
        elidedText_ = fontMetrics().elidedText(txt, Qt::ElideMiddle, cr.width());
    }
    // ... then, draw the (elided) text
    if(!elidedText_.isEmpty()) {
        QPainter painter(this);
        QStyleOption opt;
        opt.initFrom(this);
        style()->drawItemText(&painter, cr, alignment(), opt.palette, isEnabled(), elidedText_, foregroundRole());
    }
}

StatusBar::StatusBar(QWidget *parent):
  QStatusBar(parent),
  lastTimeOut_(0) {
    statusLabel_ = new Label();
    statusLabel_->setFrameShape(QFrame::NoFrame);
    // 4px space on both sides (not to be mixed with the permanent widget)
    statusLabel_->setContentsMargins(4, 0, 4, 0);
    addWidget(statusLabel_);
    statusLabel_->hide();   // transient text only (see showMessage); the permanent texts are the two labels below

    auto* left = new QWidget(this);
    auto* ll = new QHBoxLayout(left); ll->setContentsMargins(11, 0, 0, 0); ll->setSpacing(0);
    totalLabel_ = new QLabel(left); totalLabel_->setObjectName(QStringLiteral("explorerStatusTotal"));
    // Windows draws a divider after EVERY text of the bar (A14-sem-selecao: one after "N itens"; A03: also one after the
    // selection text), so the first one is always visible and the trailing one follows the selection label.
    separator_ = new QWidget(left); separator_->setFixedSize(1, 12);
    trailingSeparator_ = new QWidget(left); trailingSeparator_->setFixedSize(1, 12); trailingSeparator_->setVisible(false);
    separator_->setObjectName(QStringLiteral("explorerStatusDivider")); trailingSeparator_->setObjectName(QStringLiteral("explorerStatusTrailingDivider"));
    for(QWidget* d : {separator_, trailingSeparator_}) d->setAutoFillBackground(true);
    selectionLabel_ = new QLabel(left); selectionLabel_->setObjectName(QStringLiteral("explorerStatusSelection")); selectionLabel_->setVisible(false);
    for(QLabel* l : {totalLabel_, selectionLabel_}) l->setContentsMargins(0, 0, 0, 4);   // lifts the text 1 px above the centre line (A14 rows 624..632)
    ll->addWidget(totalLabel_); ll->addSpacing(9); ll->addWidget(separator_); ll->addSpacing(9); ll->addWidget(selectionLabel_); ll->addSpacing(9); ll->addWidget(trailingSeparator_); ll->addStretch(1);
    addWidget(left, 1);

    // QStatusBar's layout starts its items 3 px below the top (vbox->addSpacing(3)): a 24 px button put there ends 3 px under the bar (clipped by
    // the window edge) and its glyph sits 3 px low. Windows paints the 24 px button on the bar's full 24 px (VM, bars-alignment.md), so the box is
    // a free child at y = 0 and only a placeholder of the same width is a permanent widget.
    auto* right = new QWidget(this); modeBox_ = right;
    right->setFixedSize(2 * kExplorerStatusButtonSize + 4, kExplorerStatusBarHeight);
    auto* rl = new QHBoxLayout(right); rl->setContentsMargins(0, 0, 4, 0); rl->setSpacing(0);
    detailsButton_ = new ModeButton(ModeButton::Details, right); detailsButton_->setObjectName(QStringLiteral("explorerStatusDetails"));
    largeButton_ = new ModeButton(ModeButton::LargeIcons, right); largeButton_->setObjectName(QStringLiteral("explorerStatusLargeIcons"));
    detailsButton_->setToolTip(tr("Detalhes")); largeButton_->setToolTip(tr("Ícones grandes"));
    detailsButton_->setAccessibleName(tr("Detalhes")); largeButton_->setAccessibleName(tr("Ícones grandes"));
    rl->addWidget(detailsButton_); rl->addWidget(largeButton_);
    modeReserve_ = new QWidget(this); modeReserve_->setFixedSize(right->width(), 1); modeReserve_->installEventFilter(this);
    addPermanentWidget(modeReserve_);
    right->raise();
    setStatus(QString(), QString());                       // paints the divider colour before the first folder status arrives
    setSizeGripEnabled(false);
    setFixedHeight(kExplorerStatusBarHeight);
    setContentsMargins(0, 0, 0, 0);

    messageTimer_ = new QTimer (this);
    messageTimer_->setSingleShot(true);
    messageTimer_->setInterval(MESSAGE_DELAY);
    connect(messageTimer_, &QTimer::timeout, this, &StatusBar::reallyShowMessage);
}

StatusBar::~StatusBar() {
    if(messageTimer_) {
        messageTimer_->stop();
        delete messageTimer_;
    }
}

bool StatusBar::eventFilter(QObject* watched, QEvent* event) {
    if(watched == modeReserve_ && modeBox_ && (event->type() == QEvent::Move || event->type() == QEvent::Resize || event->type() == QEvent::Show)) {
        modeBox_->setGeometry(modeReserve_->x(), 0, modeBox_->width(), height());
        modeBox_->raise();
    }
    return QStatusBar::eventFilter(watched, event);
}

void StatusBar::setStatus(const QString& total, const QString& selection) {
    totalLabel_->setText(total);
    selectionLabel_->setText(selection);
    const bool has = !selection.isEmpty();
    selectionLabel_->setVisible(has); trailingSeparator_->setVisible(has);
    for(QWidget* d : {separator_, trailingSeparator_}) {      // re-read the token: the scheme can change between updates
        QPalette pal = d->palette();
        pal.setColor(QPalette::Window, explorerNavTokens(ExplorerAnimation::darkMode()).statusSeparator);
        d->setPalette(pal);
    }
}

void StatusBar::setFsInfo(const QString& text) {
    totalLabel_->setToolTip(text);
}

void StatusBar::setModeActions(QAction* details, QAction* largeIcons) {
    const auto bind = [](QToolButton* b, QAction* a) {
        if(!a) return;
        b->setChecked(a->isChecked());
        QObject::connect(a, &QAction::toggled, b, &QToolButton::setChecked);
        QObject::connect(b, &QToolButton::clicked, a, [a] { a->trigger(); });
    };
    bind(detailsButton_, details); bind(largeButton_, largeIcons);
    // the property is the testable mirror of the painted state
    for(QToolButton* b : {detailsButton_, largeButton_}) {
        b->setProperty("explorerActive", b->isChecked());
        QObject::connect(b, &QToolButton::toggled, b, [b](bool on) { b->setProperty("explorerActive", on); b->update(); });
    }
}

void StatusBar::showMessage(const QString &message, int timeout) {
    // don't show the message immediately
    lastMessage_ = message;
    lastTimeOut_ = timeout;
    if(!messageTimer_->isActive()) {
        messageTimer_->start();
    }
}

void StatusBar::reallyShowMessage() {
    if(lastTimeOut_ == 0) {
        // set the text on the label to prevent its disappearance on focusing menubar items
        // and also remove newlines and text tabs because they result in a wrong eliding
        statusLabel_->setText(lastMessage_.replace(QLatin1Char('\n'), QLatin1Char(' '))
                                          .replace(QLatin1Char('\t'), QLatin1Char(' ')));
    }
    else {
        QStatusBar::showMessage(lastMessage_, lastTimeOut_);
    }
}

}
