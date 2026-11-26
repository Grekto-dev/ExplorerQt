// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include "explorertextfit.h"

#include <QColor>
#include <QLabel>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QString>

class QDialog;
class QPainter;
class QWidget;

// Window chrome of the transfer dialogs (copy progress, conflict, error): an independent top-level window drawn without the window
// manager's frame, like the Properties window — rounded corners (radius 8), 1 px border, 30 px title strip with icon, title and the
// minimize / maximize (disabled) / close buttons, soft shadow when a compositor blends the window. The corner mechanism is the shared
// helper pcmanfm/explorerwindowshape.{h,cpp}. Geometry: docs/fidelity/transfer-dialog.md.
struct ExplorerDialogTheme {
    bool dark = true;
    QColor body, border, titleBar, titleText;
    QColor text, textDim, link, separator;
    QColor barTrack, barBorder, barFill, barPaused;
    QColor glyph, glyphDim, hover, pressed, focusRing;
    QColor optionFill, optionBorder, buttonFill, buttonBorder;   // conflict dialog: highlighted row, outlined buttons
    // Measured palettes (dark #2C2C2C body, light white body), see the doc.
    static ExplorerDialogTheme of(bool dark);
    // Decided from the application palette (like the rest of the app); EXPLORER_TRANSFER_THEME=dark|light forces it.
    static bool paletteIsDark();
};

class ExplorerDialogChrome : public QObject {
    Q_OBJECT
public:
    static constexpr int kTitleHeight = 31;      // 1 px border + 30 px strip (y 152..182 on the VM)
    static constexpr int kShadowMargin = 12;     // transparent margin around the frame when composited on X11

    ExplorerDialogChrome(QDialog* dialog, int visibleWidth, int visibleHeight);

    // Visible frame (what Windows reports as the window), without the shadow margin.
    void setVisibleSize(int width, int height);
    QSize visibleSize() const { return visible_; }
    int margin() const { return margin_; }
    bool translucent() const;
    QRect frameRect() const { return QRect(margin_, margin_, visible_.width(), visible_.height()); }

    void setTheme(const ExplorerDialogTheme& theme);
    const ExplorerDialogTheme& theme() const { return theme_; }
    void setTitle(const QString& title);
    void setCloseEnabled(bool enabled);
    // The comparison list page of the VM has ONLY the close button and no title icon (the title starts at x = 12).
    void setCloseOnly(bool on);
    bool closeOnly() const { return closeOnly_; }

    // Called from the dialog's paintEvent (before the children paint) and from showEvent / resizeEvent.
    void paint(QPainter& painter);
    void onShow();
    void onResize();
    // Centres the window horizontally on the screen and puts it at 17 % of the height (measured: x 497, y 152 on 1440 x 900), moved
    // down/right by 32 px for every other transfer window already open so that simultaneous ones do not hide each other.
    void placeInitially(int cascadeIndex);
    // Title strip hit test (drag) in dialog coordinates.
    bool inTitle(const QPoint& pos) const;
    bool startMove();

Q_SIGNALS:
    void closeRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void layoutButtons();
    QPointer<QDialog> dialog_;
    QSize visible_;
    ExplorerDialogTheme theme_;
    QString title_;
    int margin_ = 0;
    int chrome_ = 0;   // ExplorerWindowShape::Chrome
    QWidget* minimize_ = nullptr;
    QWidget* maximize_ = nullptr;
    QWidget* close_ = nullptr;
    bool closeOnly_ = false;
};

// One-line label whose text may be elided in the middle (long file names). The shown (elided) text is text(), the full text is the tooltip;
// it publishes both to the text-fit audit as a declared elision (tests/textfit), like the Properties window's ElidedLabel.
class ExplorerElidedLabel final : public QLabel, public PCManFM::TextFitProvider {
public:
    using QLabel::QLabel;
    QList<PCManFM::TextFitCell> textFitCells() const override {
        const QString full = toolTip();
        return {{text(), QRectF(contentsRect()), wordWrap(), (!full.isEmpty() && full != text()) ? full : QString()}};
    }
};
