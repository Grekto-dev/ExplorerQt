// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// A QDialog with the Windows 11 frame of the app's small dialogs (batch L8/L9, docs/fidelity/dialogs-l8.md): rounded corners (radius 8),
// 1 px border, shadow when a compositor blends the window, a 30 px title strip with the title and the X (CloseOnly), dragged by the strip,
// light or dark. It is the ExplorerDialogChrome of the message boxes and transfer windows wrapped into a ready-made dialog: put the content
// into client() and size it with setClientSize() (or fitToLayout()).
//
//  * Esc, the X and the window manager's close request (Alt+F4) all reject(). The window is Qt::Dialog: modal for exec(), kept over its parent.
//  * Pressing the title strip moves the window (the window manager's own move when there is one, otherwise a manual drag, so a bare X server
//    and the offscreen platform move it too).
//  * titleStrip = false: no strip and no X (the Windows 11 XAML app chooser has none): client() is the whole frame inside the border and the
//    window is dragged from any part of the body that is not a control.
//  * setCloseOnDeactivate(true): the dialog dismisses itself when it stops being the active window and no window of its own took over
//    (the XAML chooser does: any background operation dismisses it), and when the user presses a mouse button on ANOTHER window of the application
//    (a flyout: click outside closes it; that press is consumed so it cannot act on the window behind). It must then NOT be modal: Qt discards the
//    mouse events of a window blocked by an application-modal dialog before any filter or activation change sees them (measured, docs/fidelity/
//    dialog-dismiss.md), so such a dialog is shown with show() and awaited with a local QEventLoop (ExplorerChooser::choose()).
#include "explorerdialogchrome.h"

#include <QDialog>
#include <QPalette>
#include <QPoint>
#include <QSize>

class ExplorerFramedDialog : public QDialog {
    Q_OBJECT
public:
    // Application-wide filter that turns a press outside the dialog into its dismissal (see setCloseOnDeactivate). Only alive while it is shown.
    class OutsideClickFilter;
    ~ExplorerFramedDialog() override;

    // Light colours of Windows' own (Win32) dialogs, the same in a dark app (M-G: pixel-identical in both themes): body #F0F0F0, light strip.
    static ExplorerDialogTheme classicTheme();
    // The light palette a classic dialog pins on itself (a palette does not propagate to a child WINDOW: the app's dark one would win otherwise).
    static QPalette classicPalette();
    // The app's own themed look (dark or light).
    static ExplorerDialogTheme themedTheme(bool dark) { return ExplorerDialogTheme::of(dark); }

    ExplorerFramedDialog(QWidget* parent, const QString& title, const ExplorerDialogTheme& theme, bool titleStrip = true);

    QWidget* client() const { return client_; }
    // Logical px of the area under the title strip (or the whole body without one), inside the 1 px border.
    void setClientSize(const QSize& size);
    QSize clientSize() const { return clientSize_; }
    // Sizes the client from client()'s layout: `width` (clamped to the layout's minimum) by the height the layout needs for it, then capped to
    // ~90 % of the screen (the content then shrinks to the layout's minimum heights).
    void fitToLayout(int width);
    ExplorerDialogChrome* chrome() const { return chrome_; }
    bool hasTitleStrip() const { return titleStrip_; }
    void setTheme(const ExplorerDialogTheme& theme);
    // Wave 19: the dialog follows the application's scheme (also while it is open). Light keeps the classic Win32 look (body #F0F0F0, `lightSheet` for its
    // controls, the measured values); dark takes the app's dark dialog palette + the dialog skin's control sheet.
    void followApp(const QString& lightSheet, const QString& darkExtra = QString());
    bool followsApp() const { return followApp_; }
    QRect visibleFrame() const { return chrome_->frameRect(); }   // in dialog coordinates
    void setCloseOnDeactivate(bool on) { closeOnDeactivate_ = on; }
    bool closesOnDeactivate() const { return closeOnDeactivate_; }
    // True when `widget` is this dialog, one of its children, or a window owned (parent chain) by it: a click there is "inside".
    bool owns(const QWidget* widget) const;
    // False: the dialog keeps the position the caller gave it (the default is centred over the parent window).
    void setAutoPlace(bool on) { autoPlace_ = on; }
    // Whole frame (visible size + shadow margin).
    QSize outerSize() const { return chrome_->visibleSize() + QSize(2 * chrome_->margin(), 2 * chrome_->margin()); }

protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void layoutClient();
    bool inDragArea(const QPoint& pos) const;
    ExplorerDialogChrome* chrome_ = nullptr;
    QWidget* client_ = nullptr;
    QSize clientSize_;
    bool titleStrip_ = true;
    bool closeOnDeactivate_ = false;
    bool followApp_ = false;
    QString lightSheet_, darkExtra_;
    void applyAppLook();
    bool autoPlace_ = true;
    bool placed_ = false;
    bool activatedOnce_ = false;
    OutsideClickFilter* outsideFilter_ = nullptr;
    void dismissFromOutside();
    bool dragging_ = false;
    QPoint dragOffset_;
};
