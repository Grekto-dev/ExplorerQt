// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Mouse behaviour of the address bar (breadcrumb), derived frame by frame from the Windows 11 recording analysed in
// docs/fidelity/address-bar-behavior.md. Fm::PathBar stays untouched: this layer rides on its segment buttons.
#pragma once
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QStringList>
#include <QWidget>
#include <libfm-qt6/core/filepath.h>

class QPainter;
class QScrollArea;
class QToolButton;
class QVariantAnimation;
namespace Fm { class PathBar; }

namespace PCManFM {

// The sub-folder list that opens under a chevron: text only, rounded, anchored to the chevron box, at most kMaxRows visible.
class CrumbFlyout : public QWidget {
    Q_OBJECT
public:
    static constexpr int kRowHeight = 34;   // f100: 35 video px between rows (video/guest scale ~1.04)
    static constexpr int kMaxRows = 10;     // f250: ten rows, the tenth cut by the list's end
    static constexpr int kPad = 4;          // between the border and the first/last row
    static constexpr int kTextOffset = 15;  // f100: text starts 15-16 px inside the left edge
    static constexpr int kMinWidth = 96;    // f160: two short names still gave a ~100 px wide flyout
    static constexpr int kSlideMs = 170;    // f92-f97 / f156-f160: 5-6 frames at 30 fps
    explicit CrumbFlyout(QWidget* owner);
    void setItems(const QStringList& names);
    QStringList items() const { return items_; }
    // Opens with its top-left at `topLeft` (global); `anchor` is the chevron box (global): a press on it closes without being replayed.
    void openAt(const QPoint& topLeft, const QRect& anchor);
Q_SIGNALS:
    void chosen(int row);
    void pointerAt(const QPoint& global);   // where the closing press / last pointer event landed
    void dismissed();
protected:
    void paintEvent(QPaintEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void leaveEvent(QEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void hideEvent(QHideEvent*) override;
private:
    int rowAt(const QPoint& p) const;
    int contentHeight() const { return int(items_.size()) * kRowHeight; }
    int viewHeight() const { return qMin(int(items_.size()), kMaxRows) * kRowHeight; }
    void scrollTo(int row);
    QStringList items_;
    int hover_ = -1, pressed_ = -1, scroll_ = 0;
    double slide_ = 1.0;
    QRect anchor_;
    QVariantAnimation* anim_ = nullptr;
    bool translucent_ = false;
};

class BreadcrumbBehavior : public QObject {
    Q_OBJECT
public:
    enum class Zone { None, Label, Chevron };
    static constexpr int kChevronWidth = 24;    // f60: chevron box 25 video px
    static constexpr int kLabelPad = 9;         // f60: ~10 video px each side of the text
    static constexpr int kGroupInset = 4;       // f60: 4 px of bar above and below the 26 px group (video) -> 24 of 32
    BreadcrumbBehavior(Fm::PathBar* bar, QScrollArea* area, QWidget* overlay);
    // Called for every segment the bar creates (idempotent).
    void adopt(QToolButton* segment);
    // Recompute which crumbs show a chevron (the last one only when its folder has sub-folders).
    void refresh();
    // Paints hover/pressed/open fills, the group outline and the (possibly turned) chevron of one segment, in overlay coordinates.
    void paintSegment(QPainter& painter, QToolButton* segment, const QRect& bounds);
    Zone zoneAt(QToolButton* segment, const QPoint& local) const;
protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
private:
    bool isSegment(QObject* object) const;
    bool filterSegment(QToolButton* segment, QEvent* event);
    void pointer(QToolButton* segment, const QPoint& local, const QPoint& global);
    void clearHot(QToolButton* segment);
    void setBarHot(bool on);
    void updateBarHot();
    void toggleFlyout(QToolButton* segment);
    void closeFlyout();
    void onDismissed();
    void turnChevron(QToolButton* segment, double to, int ms);
    QList<QToolButton*> segments() const;
    Fm::FilePath segmentPath(QToolButton* segment) const;
    bool chevronPainted(const QToolButton* segment) const;
    bool chevronActive(const QToolButton* segment) const;
    QRect chevronRect(const QRect& bounds, bool rtl) const;
    void polishEditor();

    Fm::PathBar* bar_;
    QScrollArea* area_;
    QWidget* viewport_;
    QWidget* content_;
    QWidget* overlay_;
    QPointer<QToolButton> hot_, pressed_, open_, turning_;
    Zone hotZone_ = Zone::None, pressedZone_ = Zone::None;
    bool pointerInBar_ = false, barHot_ = false, suppressHover_ = false;
    QPoint lastGlobal_, suppressAt_;
    double angle_ = 0.0;
    QVariantAnimation* turn_ = nullptr;
    QPointer<CrumbFlyout> flyout_;
    Fm::FilePath flyoutPath_;
    QString probedPath_;        // last crumb's folder whose sub-folder presence was probed
    qint64 probedStamp_ = -1;
    bool probedHas_ = false;
};

}  // namespace PCManFM
