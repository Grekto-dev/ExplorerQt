// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include "explorertextfit.h"

#include <QColor>
#include <QDialog>
#include <QFont>
#include <QIcon>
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
    // Message boxes (pcmanfm/explorermessagebox.*, docs/fidelity/message-boxes.md). Light: button strip #F0F0F0 under a #DFDFDF line;
    // dark: the strip is the body colour (measured on "Excluir Arquivo"), no line.
    QColor footer, footerSeparator;
    QColor accent, accentDark;                                      // default button border (top/sides, bottom row)
    QColor msgButtonFill, msgButtonBorder, msgButtonBorderBottom;   // ordinary push button
    QColor msgButtonHover, msgButtonHoverBorder, msgButtonPressed, msgButtonPressedBorder;
    QColor msgDefaultBorder, msgFocusDots, msgDisabledText;
    QColor instruction;   // TaskDialog main instruction ("Deseja renomear ...?"): #003399 measured in light, the dark one is INFERRED
    // Measured palettes (dark #2C2C2C body, light white body), see the doc.
    static ExplorerDialogTheme of(bool dark);
    // Decided from the application palette (like the rest of the app); EXPLORER_TRANSFER_THEME=dark|light forces it.
    static bool paletteIsDark();
};

class ExplorerDialogChrome : public QObject {
    Q_OBJECT
public:
    static constexpr int kTitleHeight = 31;      // 1 px border + 30 px strip (y 152..182 on the VM)
    static constexpr int kShadowMargin = 24;     // transparent margin around the frame when composited on X11 (= ExplorerWindowShape::kDialogShadowMargin)
    // Window: an independent top-level (the transfer family). Dialog: Qt::Dialog, so the window manager keeps it transient for, and
    // centred over, its parent and the modality of QDialog::exec() works (message boxes).
    enum class Mode { Window, Dialog };
    // Full: icon + minimize + (disabled) maximize + close (transfer windows). CloseOnly: no icon, only the X, title at x = 10 (Windows
    // message boxes and common dialogs). ListClose: no icon, only the 46 px X, title at x = 12 (the conflict comparison list page).
    enum class Caption { Full, CloseOnly, ListClose };

    // `envPrefix` names the diagnosis overrides read at construction: <prefix>_CHROME = plain|mask|translucent, <prefix>_SHADOW = 0|1.
    ExplorerDialogChrome(QDialog* dialog, int visibleWidth, int visibleHeight, Mode mode = Mode::Window,
                         const char* envPrefix = "EXPLORER_TRANSFER", bool resizable = false);

    // Visible frame (what Windows reports as the window), without the shadow margin.
    void setVisibleSize(int width, int height);
    QSize visibleSize() const { return visible_; }
    int margin() const { return margin_; }
    // A resizable chrome never fixes the size of the dialog: setVisibleSize() only follows it (explorerdialogskin.* keeps it in step with resizeEvent).
    bool resizable() const { return resizable_; }
    bool translucent() const;
    QRect frameRect() const { return QRect(margin_, margin_, visible_.width(), visible_.height()); }

    void setTheme(const ExplorerDialogTheme& theme);
    const ExplorerDialogTheme& theme() const { return theme_; }
    void setTitle(const QString& title);
    void setCloseEnabled(bool enabled);
    // A 16 x 16 icon before the title (the app's, like the Windows common dialogs); the title then starts at x = 31. A null icon = none.
    void setTitleIcon(const QIcon& icon) { titleIcon_ = icon; if(dialog_) dialog_->update(QRect(margin_, margin_, visible_.width(), kTitleHeight)); }
    bool hasTitleIcon() const { return !titleIcon_.isNull(); }
    const QIcon& titleIcon() const { return titleIcon_; }   // what the title draws (tests compare it with the application's icon)
    // The comparison list page of the VM has ONLY the close button and no title icon (the title starts at x = 12): Caption::ListClose.
    void setCloseOnly(bool on);
    bool closeOnly() const { return caption_ == Caption::ListClose; }
    bool closeEnabled() const;
    void setCaption(Caption caption);
    Caption caption() const { return caption_; }
    void setTitleFont(const QFont& font) { titleFont_ = font; titleFontSet_ = true; if(dialog_) dialog_->update(); }
    // Button strip at the bottom of the frame: `height` px of theme().footer under a 1 px theme().footerSeparator line (when it has
    // alpha) and above the bottom border; 0 = none (the transfer family).
    void setFooter(int height) { footerHeight_ = height; if(dialog_) dialog_->update(); }
    int footerHeight() const { return footerHeight_; }
    // 1 device pixel borders instead of 1 logical pixel (sharp at 150 %); the transfer windows keep their measured logical hairline.
    void setCrisp(bool crisp) { crisp_ = crisp; if(dialog_) dialog_->update(); }
    QRect closeButtonRect() const;   // in dialog coordinates
    QWidget* closeButton() const { return close_; }
    QWidget* minimizeButton() const { return minimize_; }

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
    QObject* watched_ = nullptr;   // the dialog as a plain QObject: the filter sees events while the dialog is being destroyed, when a QPointer<QDialog> conversion is not valid any more (w28)
    QSize visible_;
    ExplorerDialogTheme theme_;
    QString title_;
    QFont titleFont_;
    bool titleFontSet_ = false;
    QIcon titleIcon_;
    Caption caption_ = Caption::Full;
    int footerHeight_ = 0;
    bool crisp_ = false;
    bool resizable_ = false;
    int margin_ = 0;
    int chrome_ = 0;   // ExplorerWindowShape::Chrome
    QWidget* minimize_ = nullptr;
    QWidget* maximize_ = nullptr;
    QWidget* close_ = nullptr;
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
