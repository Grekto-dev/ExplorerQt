// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerframeddialog.h"
#include "explorerdialogskin.h"
#include "explorermessagebox.h"

#include <QApplication>
#include <QCursor>
#include <QEvent>
#include <QGuiApplication>
#include <QLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <algorithm>

ExplorerDialogTheme ExplorerFramedDialog::classicTheme() {
    ExplorerDialogTheme t = ExplorerDialogTheme::of(false);
    // Windows' own dialogs (M-G: "Permissões para ...", "Confirmar Alterações de Atributo"): the body is #F0F0F0 down to the 1 px #B2B2B2 / #ADADAD
    // border (MEASURED, identical in light and dark); the strip is the Mica-tinted one of the VM (#F9F0F1 on that wallpaper): the neutral
    // #F3F3F3 of the message boxes is INFERRED.
    t.body = QColor(0xf0, 0xf0, 0xf0);
    t.titleText = QColor(0x1b, 0x1b, 0x1b);
    t.text = QColor(0x1b, 0x1b, 0x1b);
    return t;
}

QPalette ExplorerFramedDialog::classicPalette() {
    QPalette light;
    light.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0));
    light.setColor(QPalette::Base, Qt::white);
    light.setColor(QPalette::Button, QColor(0xfd, 0xfd, 0xfd));
    for(auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) light.setColor(role, QColor(0x1b, 0x1b, 0x1b));
    light.setColor(QPalette::Highlight, QColor(0x00, 0x78, 0xd4));
    light.setColor(QPalette::HighlightedText, Qt::white);
    light.setColor(QPalette::ToolTipBase, QColor(0xf9, 0xf9, 0xf9));
    light.setColor(QPalette::ToolTipText, QColor(0x1b, 0x1b, 0x1b));
    return light;
}

ExplorerFramedDialog::ExplorerFramedDialog(QWidget* parent, const QString& title, const ExplorerDialogTheme& theme, bool titleStrip)
    : QDialog(parent), titleStrip_(titleStrip) {
    chrome_ = new ExplorerDialogChrome(this, 100, 100, ExplorerDialogChrome::Mode::Dialog, "EXPLORER_FRAMED");
    chrome_->setCaption(ExplorerDialogChrome::Caption::CloseOnly);
    chrome_->setCrisp(true);
    client_ = new QWidget(this);
    client_->setObjectName(QStringLiteral("framedDialogClient"));
    client_->setStyleSheet(QStringLiteral("QWidget#framedDialogClient { background: transparent; border: 0; }"));
    setTheme(theme);
    if(titleStrip_) {
        chrome_->setTitle(title);
        setWindowTitle(title);
    } else {
        chrome_->closeButton()->hide();
        setWindowTitle(title);   // the window manager's list / the accessible name; nothing is drawn
    }
    connect(chrome_, &ExplorerDialogChrome::closeRequested, this, &QDialog::reject);
    setSizeGripEnabled(false);
    setClientSize(QSize(300, 200));
}

void ExplorerFramedDialog::setTheme(const ExplorerDialogTheme& theme) {
    ExplorerDialogTheme t = theme;
    if(!titleStrip_) t.titleBar = t.body;   // no strip: the top of the body is just body
    chrome_->setTheme(t);
}

void ExplorerFramedDialog::setClientSize(const QSize& size) {
    clientSize_ = size;
    const int top = titleStrip_ ? ExplorerDialogChrome::kTitleHeight : 1;
    chrome_->setVisibleSize(size.width() + 2, size.height() + top + 1);
    layoutClient();
}

void ExplorerFramedDialog::layoutClient() {
    const int m = chrome_->margin();
    const int top = titleStrip_ ? ExplorerDialogChrome::kTitleHeight : 1;
    client_->setGeometry(m + 1, m + top, clientSize_.width(), clientSize_.height());
    if(chrome_->closeButton()) chrome_->closeButton()->raise();
}

void ExplorerFramedDialog::fitToLayout(int width) {
    QLayout* l = client_->layout();
    if(!l) return;
    const QScreen* screen = parentWidget() ? parentWidget()->screen() : QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 800);
    const int top = titleStrip_ ? ExplorerDialogChrome::kTitleHeight : 1;
    const int maxW = std::max(200, int(avail.width() * 0.9) - 2);
    const int maxH = std::max(150, int(avail.height() * 0.9) - top - 1);
    const int w = std::min(maxW, std::max(width, l->totalMinimumSize().width()));
    int h = l->hasHeightForWidth() ? l->totalHeightForWidth(w) : l->totalSizeHint().height();
    h = std::min(maxH, std::max(h, l->totalMinimumSize().height()));
    setClientSize(QSize(w, h));
    l->activate();
}

void ExplorerFramedDialog::followApp(const QString& lightSheet, const QString& darkExtra) {
    lightSheet_ = lightSheet;
    darkExtra_ = darkExtra;
    followApp_ = true;
    applyAppLook();
}

void ExplorerFramedDialog::applyAppLook() {
    const bool dark = ExplorerDialogTheme::paletteIsDark();
    setTheme(dark ? ExplorerDialogTheme::of(true) : classicTheme());
    // (the sheet is the dialog's own: the application's `QWidget { color }` reaches a child window and beats a palette). Sheet first, palette second: a new
    // sheet re-polishes the widget and restores the palette saved before the old one.
    setStyleSheet(dark ? ExplorerDialogSkin::styleSheetFor(true) + darkExtra_ : lightSheet_);
    setPalette(dark ? ExplorerDialogSkin::paletteFor(true) : classicPalette());
    update();
}

// A mouse button pressed on a window of this application that the dialog does not own = "clicked outside": the dialog goes away and the press does
// not reach the window behind (it must not act on stale state: a Properties window may close right under the caller of choose()). Release / wheel
// are left alone (a release without its press does nothing). Popups (a menu of the dialog) and windows the dialog owns count as inside.
class ExplorerFramedDialog::OutsideClickFilter : public QObject {
public:
    explicit OutsideClickFilter(ExplorerFramedDialog* dialog) : QObject(dialog), dialog_(dialog) {}
    bool eventFilter(QObject* watched, QEvent* e) override {
        if(e->type() != QEvent::MouseButtonPress && e->type() != QEvent::MouseButtonDblClick) return false;
        if(!e->spontaneous() || !dialog_ || !dialog_->isVisible() || QApplication::activePopupWidget()) return false;
        const auto* w = qobject_cast<QWidget*>(watched);
        if(!w || dialog_->owns(w)) return false;
        dialog_->dismissFromOutside();
        return true;
    }
private:
    QPointer<ExplorerFramedDialog> dialog_;
};

ExplorerFramedDialog::~ExplorerFramedDialog() {
    if(outsideFilter_) qApp->removeEventFilter(outsideFilter_);
}

bool ExplorerFramedDialog::owns(const QWidget* widget) const {
    for(const QWidget* top = widget ? widget->window() : nullptr; top; top = top->parentWidget() ? top->parentWidget()->window() : nullptr)
        if(top == this) return true;
    return false;
}

void ExplorerFramedDialog::dismissFromOutside() {
    // One turn later: never hide a window from inside the dispatch of the mouse event that is going to another one. Several presses before
    // the turn (a double click) close it once.
    QTimer::singleShot(0, this, [this] {
        if(isVisible() && closeOnDeactivate_) reject();
    });
}

void ExplorerFramedDialog::hideEvent(QHideEvent* e) {
    QDialog::hideEvent(e);
    if(outsideFilter_) qApp->removeEventFilter(outsideFilter_);
}

bool ExplorerFramedDialog::event(QEvent* e) {
    if(e->type() == QEvent::ApplicationPaletteChange && followApp_) QTimer::singleShot(0, this, [this] { applyAppLook(); });   // after Qt resolved the palettes
    if(e->type() == QEvent::WindowActivate) activatedOnce_ = true;
    if(e->type() == QEvent::WindowDeactivate && closeOnDeactivate_ && activatedOnce_) {
        // Wait one turn of the event loop: the activation moves from this window to the next one in two steps.
        QTimer::singleShot(0, this, [this] {
            if(!isVisible() || !closeOnDeactivate_ || isActiveWindow() || QApplication::activePopupWidget()) return;
            for(QWidget* w = QApplication::activeWindow(); w; w = w->parentWidget())
                if(w == this) return;   // a window of its own (an error box, a file picker) took the focus: still in use
            reject();
        });
    }
    return QDialog::event(e);
}

void ExplorerFramedDialog::paintEvent(QPaintEvent*) {
    QPainter p(this);
    chrome_->paint(p);
}

void ExplorerFramedDialog::showEvent(QShowEvent* e) {
    QDialog::showEvent(e);
    if(closeOnDeactivate_) {
        if(!outsideFilter_) outsideFilter_ = new OutsideClickFilter(this);
        qApp->removeEventFilter(outsideFilter_);   // (never twice)
        qApp->installEventFilter(outsideFilter_);
    }
    chrome_->onShow();
    if(autoPlace_ && !placed_) {
        placed_ = true;
        ExplorerMessageBoxPanel::centerOnScreen(this, chrome_->visibleSize(), chrome_->margin(), parentWidget(), true);
    }
}

void ExplorerFramedDialog::resizeEvent(QResizeEvent* e) {
    QDialog::resizeEvent(e);
    chrome_->onResize();
}

bool ExplorerFramedDialog::inDragArea(const QPoint& pos) const {
    if(titleStrip_) return chrome_->inTitle(pos);
    return chrome_->frameRect().contains(pos);
}

void ExplorerFramedDialog::mousePressEvent(QMouseEvent* e) {
    if(e->button() == Qt::LeftButton && inDragArea(e->position().toPoint())) {
        // The window manager's move first (it handles snapping and multi-screen); a bare X server and the offscreen platform have none.
        if(!titleStrip_ && chrome_->startMove()) { e->accept(); return; }
        dragging_ = true;
        dragOffset_ = e->globalPosition().toPoint() - frameGeometry().topLeft();
        e->accept();
        return;
    }
    QDialog::mousePressEvent(e);
}

void ExplorerFramedDialog::mouseMoveEvent(QMouseEvent* e) {
    if(dragging_) {
        move(e->globalPosition().toPoint() - dragOffset_);
        e->accept();
        return;
    }
    QDialog::mouseMoveEvent(e);
}

void ExplorerFramedDialog::mouseReleaseEvent(QMouseEvent* e) {
    if(dragging_ && e->button() == Qt::LeftButton) {
        dragging_ = false;
        e->accept();
        return;
    }
    QDialog::mouseReleaseEvent(e);
}
