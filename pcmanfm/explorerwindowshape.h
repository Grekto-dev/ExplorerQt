// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QObject>
#include <QPainterPath>
#include <QPointer>
#include <QRect>
#include <QSize>
#include <QImage>
#include <Qt>

class QWidget;
class QWindow;

namespace PCManFM {

// Shape of a frameless top-level window (rounded corners, 1 px border, shadow). Shared by the Properties window and the main window.
//  * Translucent: a compositor is PROVEN (_NET_WM_CM_S0 has an owner; the platform always composes: Wayland, offscreen) -> ARGB window,
//                 anti-aliased corners.
//  * Mask:        X11 without a compositor -> opaque window shaped with a region (jagged, but never black corners).
//  * Plain:       square corners (the user asked for them, or EXPLORER_*_CHROME=plain for diagnosis).
namespace ExplorerWindowShape {

enum class Chrome { Plain, Mask, Translucent };

// Corner radius of a Windows 11 window at 100 % (px): measured on the VM captures (.state/p5/props-20261121: the dark Explorer window's
// top-left arc runs from (169,128) to (177,121)) and on the Properties dialog (docs/fidelity/properties-reference.md). Scales with the DPR.
inline constexpr int kRadius = 8;
// Transparent margin (logical px) a composited window keeps around its visible frame for the shadow; `_GTK_FRAME_EXTENTS` tells the window
// manager about it. Fitted to the Windows 11 shadow of the same capture (about 30 px reach, strongest at the sides).
inline constexpr int kShadowMargin = 24;
// The same margin for the small dialog windows (transfer family, message boxes, framed dialogs). It IS the window's: the VM shows the
// same DWM shadow on a MessageBox as on a window (M-A: reach 36 / 22 / 68 px at a Δ>3 threshold, up to 30 % just under the border). The transfer
// windows used 12 before this constant; one value now, ExplorerDialogChrome::kShadowMargin names it.
inline constexpr int kDialogShadowMargin = kShadowMargin;
// The only part of that margin that still takes the pointer: a band this wide outside the visible frame resizes the window (the Windows 11
// invisible border); the rest of the margin is click-through. Inside the frame the resize band is kResizeInside wide.
inline constexpr int kResizeOutside = 8;
inline constexpr int kResizeInside = 5;
// The ONE switch of the main window's corners: the default of the `RoundedWindowCorners` profile setting (Settings::roundedWindowCorners()).
inline constexpr bool kRoundedByDefault = true;

// Proof that a compositing manager runs: the ICCCM selection `_NET_WM_CM_S0` has an owner (Muffin, Mutter, KWin and picom all take it).
// A window manager's NAME proves nothing (Mutter/KWin can run with compositing off, and an ARGB visual is offered by the X server with or
// without a compositor: without one an ARGB window shows black corners), so without the selection there is no compositor as far as we can
// tell and the window is opaque and shaped by a mask (never black). Wayland / offscreen always compose.
bool compositorPresent();
// Translucent when a compositor is proven, otherwise Mask.
Chrome automaticChrome();
// Parses "plain" / "mask" / "translucent" (an override for diagnosis and tests); `fallback` for anything else.
Chrome chromeFromName(const QByteArray& name, Chrome fallback);

QPainterPath roundedPath(const QRectF& rect, qreal radius);
// The shadow image of a window (device pixels, premultiplied ARGB) as the controller builds it; exposed for the pixel-exactness test (w28 A6).
QImage shadowImageForTests(const QSize& logical, qreal dpr, int margin, int radius);
// Opaque window: clip it to a rounded rectangle with a region (QWidget::setMask). Radius in logical px; 0 removes the mask.
void applyRoundedMask(QWidget* window, qreal radius);
// `_GTK_FRAME_EXTENTS` (left, right, top, bottom; logical px, published in device pixels): how much of the window is shadow, so the window
// manager positions, tiles and clamps by the visible frame. No-op off X11.
void publishFrameExtents(QWidget* window, int left, int right, int top, int bottom);
// WM_TRANSIENT_FOR of a window that is on the screen: the window manager keeps it above `owner` (null = above nothing in particular). For a window of
// the type Qt::Window, whose transient parent Qt keeps to itself: its xcb plugin writes the property for dialogs only, and removes it from any other
// window each time it is shown. Its window type is DIALOG meanwhile (NORMAL again without an owner). No-op off X11.
void publishTransientFor(QWidget* window, QWidget* owner);
// X11 (Shape extension, kind Input): the window takes pointer events only inside `rectDevicePx` (window coordinates in device pixels);
// everything outside it, e.g. a transparent shadow margin, lets clicks through to what is below. No-op off X11.
void setInputRect(QWidget* window, const QRect& rectDevicePx);
// Whether the raw Shape request may be sent: an X11 connection, and the server answered QueryExtension("SHAPE") with `present`. Without it
// the request is skipped (sending it would make xcb close the connection). Pure decision, no server needed.
bool shapeRequestAllowed(bool onX11, bool extensionKnown, bool extensionPresent);

}  // namespace ExplorerWindowShape

// Gives the main window (a frameless QMainWindow) its rounded corners. Attach once, before the window is shown.
//  * Translucent: WA_TranslucentBackground, a transparent margin around the visible frame holding the shadow (X11 only), the frame filled
//    and clipped with anti-aliasing by a backdrop child (lowest) and the corners/border finished by an overlay child (highest) that
//    replaces what the content painted outside the arc with the shadow;
//  * Mask: the window stays opaque and is shaped by a region; the overlay draws the rounded border;
//  * maximized / full screen / tiled (and Plain): square corners, no margin, no mask: re-applied on every window-state change.
// Mouse events pass through both children, so move/resize/snap keep working; FrameController asks visibleFrame() for the resize edges.
class ExplorerWindowShapeController : public QObject {
public:
    using Chrome = ExplorerWindowShape::Chrome;
    // `rounded` false (the profile setting) = Plain. EXPLORER_WINDOW_CHROME=plain|mask|translucent and EXPLORER_WINDOW_SHADOW=0|1 override
    // the automatic choice (diagnosis, offscreen tests). Idempotent: a second call returns the attached controller.
    static ExplorerWindowShapeController* attach(QWidget* window, bool rounded);
    static ExplorerWindowShapeController* of(const QWidget* window);

    // The visible frame in window coordinates (the whole window when nothing is attached, the shadow margin is excluded otherwise).
    static QRect visibleFrame(const QWidget* window);
    // The same in global coordinates (the window's geometry() minus the shadow margin).
    static QRect visibleFrameGlobal(const QWidget* window);
    // Whole-window size that has `visible` as its visible frame now (adds the shadow margin), and the opposite.
    static QSize outerSize(const QWidget* window, const QSize& visible);
    static QSize visibleSize(const QWidget* window);

    Chrome chrome() const { return chrome_; }
    int margin() const { return margin_; }        // shadow margin in force now (0 when square)
    bool square() const { return square_; }       // maximized, full screen, tiled or Plain
    int radius() const { return square_ ? 0 : ExplorerWindowShape::kRadius; }
    bool tiled() const { return tiled_; }
    // Which edges a pointer at `windowPos` (window coordinates) grabs: kResizeInside px inside the visible frame, kResizeOutside px outside it.
    Qt::Edges resizeEdgesAt(const QPoint& windowPos) const;
    // The part of the window that takes input (window coordinates): the visible frame plus the outer resize band; the whole window when square.
    QRect inputRect() const;
    // Test seams.
    QSize shadowImageSizeForTests() const { return shadow_.size(); }
    qreal shadowImageDprForTests() const { return shadow_.devicePixelRatio(); }
    int extentsPublishCountForTests() const { return publishCount_; }
    int shadowBuildCountForTests() const { return shadowBuilds_; }
    int backdropPathBuildsForTests() const;          // how many times the backdrop rebuilt its rounded paths (once per size/radius, not per repaint)   // how many times the shadow image was really computed (w28 A6)
    void setDevicePixelRatioForTests(qreal dpr);   // pretend the window moved to a screen with another scale (0 = the real one)
    static int lookupScansForTests();              // how many times a lookup had to walk the window's children (0 now: the controllers are registered)
    void setTiled(bool tiled);                    // fed by the X11 edge-constraints watcher (and by tests)

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    ExplorerWindowShapeController(QWidget* window, Chrome chrome, int margin);
    void applyState();
    void restack();
    void updateInputRegion();
    void screenOrScaleChanged();
    void watchScreen();
    void updateChildren();
    void rebuildShadow();
    QRect frame() const;
    qreal dpr() const;
    friend class WindowBackdrop;
    friend class WindowCorners;

    QWidget* window_;
    Chrome chrome_;
    int marginWanted_;
    int margin_ = 0;
    bool square_ = false;
    bool tiled_ = false;
    bool restackQueued_ = false;
    QSize baseMinimum_;
    QSize baseMaximum_;
    QImage shadow_;           // device pixels, premultiplied: the margin ring and the corner squares only
    QImage corner_;           // the shadow inside the four corner squares scaled by the arc coverage (Translucent, rounded)
    QSize shadowFor_;
    qreal shadowDpr_ = 0;
    int shadowMargin_ = -1;
    int publishCount_ = 0;
    int shadowBuilds_ = 0;
    qreal dprOverride_ = 0;
    QPointer<QWindow> watchedWindow_;
    QPointer<QWidget> backdrop_;
    QPointer<QWidget> corners_;
};

}  // namespace PCManFM
