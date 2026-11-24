// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Mouse behaviour of the address bar (breadcrumb), derived frame by frame from the Windows 11 recording analysed in
// docs/fidelity/address-bar-behavior.md. Fm::PathBar stays untouched: this layer rides on its segment buttons.
#pragma once
#include <QByteArray>
#include <functional>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QSharedPointer>
#include <QStringList>
#include <QWidget>
#include <libfm-qt6/core/filepath.h>

class QPainter;
class QScrollArea;
class QToolButton;
class QVariantAnimation;
namespace Fm { class PathBar; }

namespace PCManFM {

// Everything that touches the disk for the breadcrumb lives here and runs on a worker thread (never on the GUI thread): the
// sub-folder listing of a flyout and the "has a sub-folder" probe of the last crumb. Pure functions are exposed for the tests.
namespace CrumbIO {
struct Entry {
    QByteArray raw;    // the file name exactly as the file system stores it (may not be UTF-8)
    QString name;      // display text (invalid UTF-8 shows as U+FFFD; `raw` is what navigation uses)
    QString key;       // folded once: lower case, no accents; the natural order compares these
    bool hidden = false;
};
struct Listing {
    QList<Entry> entries;       // sorted in Explorer's order
    qint64 mtimeNs = -1;        // directory mtime when it was read (the cache key besides the path)
    bool unchanged = false;     // the mtime still equals the one the caller already has: `entries` is empty, keep the cached ones
    bool remote = false;        // FUSE / gvfs / sshfs / nfs...: never listed from here
    bool unreadable = false;
    bool truncated = false;     // the scan stopped at the limit
    bool hasSubfolder = false;  // probe mode only: a visible (non-dot) sub-folder exists
    bool hasHiddenSubfolder = false;  // probe mode only: a dot sub-folder exists
};
constexpr int kDefaultScanLimit = 100000;
QString foldKey(const QString& name);                                   // lower case + accents dropped (done once per name)
int compareKeys(const QString& foldedA, const QString& foldedB);        // StrCmpLogical-like on folded keys
// Whether `path` lies on a file system that must not be touched from the UI (FUSE, gvfs, sshfs, nfs, cifs...), given /proc/self/mountinfo.
bool isRemoteMount(const QByteArray& path, const QByteArray& mountInfo);
// The directory's sub-folders (symlinks to folders included). `probeOnly` stops at the first one. Runs off the GUI thread.
Listing scan(const QByteArray& dir, qint64 knownMtimeNs, bool probeOnly, int limit, const std::function<bool()>& canceled);
}  // namespace CrumbIO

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
    ~CrumbFlyout() override;
    // `raws` (optional) are the names as stored on disk, parallel to `names`; navigation uses them, the list shows `names`.
    void setItems(const QStringList& names, const QList<QByteArray>& raws = {});
    // A single non-selectable line instead of the items ("Carregando…", "Sem permissão…"); setItems() replaces it.
    void setMessage(const QString& text);
    // A non-selectable last line declaring that the list is cut (limit reached).
    void setNote(const QString& text);
    QStringList items() const { return items_; }
    QByteArray rawAt(int row) const { return row >= 0 && row < raws_.size() ? raws_[row] : QByteArray(); }
    int currentRow() const { return hover_; }
    void setCurrentRow(int row);
    bool isLoading() const { return loading_; }
    // `anchor` is the chevron box (global): the flyout's left edge sits on it (right edge in RTL) `top` px (global y) under the bar; a press
    // on the anchor closes without being replayed. The position is recomputed whenever the size changes (the list arrives later).
    void openAt(const QRect& anchor, int top, bool rtl);
    int rowCount() const;                 // selectable items + the note line
    int visibleRowCount() const { return qMin(rowCount(), kMaxRows); }
    QRect rowRect(int row) const;         // widget coordinates, scroll applied
    int scrollOffset() const { return scroll_; }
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
    friend class CrumbFlyoutAccessible;
    friend class CrumbRowAccessible;
    int rowAt(const QPoint& p) const;
    int contentHeight() const { return rowCount() * kRowHeight; }
    int viewHeight() const { return visibleRowCount() * kRowHeight; }
    void scrollTo(int row);
    void moveCurrent(int row);
    void relayout();
    void place();
    QStringList items_;
    QList<QByteArray> raws_;
    QString message_, note_;
    bool loading_ = false, rtl_ = false;
    int topY_ = 0;
    QHash<int, unsigned> a11yRows_;    // registered QAccessible ids of the row interfaces, released with the flyout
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
    ~BreadcrumbBehavior() override;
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
    void toggleFlyout(QToolButton* segment, bool byKeyboard = false);
    void closeFlyout();
    void onDismissed();
    void listingArrived(const QByteArray& dir, const CrumbIO::Listing& listing);
    bool fillFlyout(const CrumbIO::Listing& listing);
    void cancelListing();
    void requestProbe(const QByteArray& dir);
    bool looksRemote(const QByteArray& dir) const;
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
    Fm::FilePath flyoutPath_, barPathAtOpen_;
    QByteArray flyoutDir_;
    bool flyoutByKeyboard_ = false;
    quint64 generation_ = 0;
    QFutureWatcher<CrumbIO::Listing>* listWatch_ = nullptr;     // the flyout's listing, cancelled when it closes / the bar navigates
    QFutureWatcher<CrumbIO::Listing>* probeWatch_ = nullptr;    // the last crumb's "has a sub-folder" probe
    QByteArray probedDir_;      // last crumb's folder whose sub-folder presence is known (or being probed)
    qint64 probedMtime_ = -1;
    bool probedKnown_ = false, probedHas_ = false, probedHasHidden_ = false, probeBusy_ = false;
    QElapsedTimer probedAge_;

public:
    // Test hooks: slow the worker down so the "Carregando…" state can be observed, and lower the scan limit to exercise the declared cut.
    static void setWorkerDelayForTests(int ms);
    static void setScanLimitForTests(int limit);
    static void clearListingCacheForTests();
    bool flyoutLoading() const { return flyout_ && flyout_->isLoading(); }
};

}  // namespace PCManFM
