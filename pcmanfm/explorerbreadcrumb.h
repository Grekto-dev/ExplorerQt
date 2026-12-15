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
#include <vector>
#include <libfm-qt6/core/filepath.h>

class QPainter;
class QScrollArea;
class QTimer;
class QToolButton;
class QVariantAnimation;
namespace Fm { class PathBar; }

namespace PCManFM {

// Everything that touches the disk for the breadcrumb lives here and runs on a worker thread (never on the GUI thread): the
// sub-folder listing of a flyout (local folders, folders of remote / user-space mounts such as rclone, sshfs, gvfs, NFS, and the GIO locations
// smb://, sftp://, mtp://...) and the "has a sub-folder" probe of the last crumb (local folders only). Pure functions are exposed for the tests.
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
    bool remote = false;        // FUSE / gvfs / sshfs / nfs / a GIO location: listed all the same (on the worker), never probed by the UI
    bool timedOut = false;      // the worker did not answer in time (a hung mount behind a link) or too many workers are stuck: nothing was read
    bool unreadable = false;
    bool truncated = false;     // the scan stopped at the limit
    bool hasSubfolder = false;  // probe mode only: a visible (non-dot) sub-folder exists
    bool hasHiddenSubfolder = false;  // probe mode only: a dot sub-folder exists
};
constexpr int kDefaultScanLimit = 100000;
QString foldKey(const QString& name);                                   // lower case + accents dropped (done once per name)
int compareKeys(const QString& foldedA, const QString& foldedB);        // StrCmpLogical-like on folded keys
// The mount table, interpreted ONCE: (mount point, file system) pairs sorted by mount point, so asking about a path is a few binary searches
// (the longest mount point that is a prefix decides; of two mounts on the same point the later, upper one does).
class MountTable {
public:
    static MountTable parse(const QByteArray& mountInfo);                // /proc/self/mountinfo text
    QByteArray fsTypeOf(const QByteArray& path) const;                   // file system of the longest mount point above `path` (empty: unknown)
    QByteArray mountPointOf(const QByteArray& path) const;               // that mount point itself (empty: unknown)
    bool isRemote(const QByteArray& path) const;                         // the gvfs path shape, or a remote / user-space file system
    int size() const { return int(entries_.size()); }
private:
    struct Entry { QByteArray mountPoint, fsType; };
    const Entry* topEntry(const QByteArray& path) const;
    std::vector<Entry> entries_;
};
// Whether `path` lies on a file system that must not be touched from the UI (FUSE, gvfs, sshfs, nfs, cifs...), given /proc/self/mountinfo.
// Interprets the text on every call: for tests and one-off use; the UI uses isRemoteMountCached().
bool isRemoteMount(const QByteArray& path, const QByteArray& mountInfo);
// A GIO location whose folders can be listed (smb://, sftp://, ftp://, dav://, afp://, nfs://, mtp://, gphoto2://, google-drive://...); not the virtual
// places (trash:///, computer:///, network:///, recent:///...) nor file:// (a local path). Text only.
bool isListableRemoteUri(const QByteArray& uri);
// GUI side: the same question answered from the shared, expiring, already-interpreted table. Never reads /proc and never blocks: until a
// worker has read the table (and when it is stale) only the gvfs path shape is known; a stale table is refreshed off the GUI thread.
bool isRemoteMountCached(const QByteArray& path);
// The mount point `path` lies on, from the same cached table (never reads /proc, never blocks). Empty when the table is not known yet or
// the place is remote: whoever decides between "move" and "copy" from it then copies (drag and drop, wave 26).
QByteArray mountPointOfCached(const QByteArray& path);
// Reads the table on a background thread now (so that the first question already has an answer).
void prewarmMountTable();
// Where `path` REALLY is, for a decision that must not be wrong (drag and drop: move or copy, a folder into itself): the links of the path are
// followed (readlink/lstat, one component at a time, and NEVER into a remote place: no network IO from the GUI thread) and the mount point of the
// result comes from the table. `ok` is false when the answer is not safe or not known: the table is older than kDecisionMaxAgeMs (a refresh is
// started on a short-lived thread, so the next question has it), the path is remote, relative or does not exist. Callers then take the
// conservative side (copy, no extra refusal).
struct RealPlace {
    bool ok = false;
    QByteArray canonical;    // absolute, no links, no ".."
    QByteArray mountPoint;   // the mount point of `canonical` (never empty when ok)
};
constexpr int kDecisionMaxAgeMs = 2000;
RealPlace realPlaceOfCached(const QByteArray& path);
// Test seams.
void setMountInfoForTests(const QByteArray& text, bool dropTable = true);   // use this text instead of /proc/self/mountinfo (and drop the table read so far)
void clearMountInfoForTests();
void setMountTableMaxAgeForTests(int ms);             // 0 = the default (10 s)
void setDecisionMaxAgeForTests(int ms);               // 0 = kDecisionMaxAgeMs
void refreshMountTableNowForTests();                  // reads the table now, on the calling thread
int mountTableParseCount();                           // how many times a mount table text was interpreted
// A worker that does not answer (a dead NFS/FUSE or a yanked disk reached through a symlink, invisible to the textual check) is abandoned after
// a timeout counted from the moment its scan STARTS (a request that waits in the queue is not stuck): the request gets an answer with
// `timedOut` and the worker stays counted as stuck until it returns. What is marked as hung is the PLACE: the mount point the worker was in
// (never "/") and the paths it was touching, so going deeper into the same mount fails at once instead of costing one more worker per level.
// Scans run on dedicated threads (at most kMaxActiveScans at once; lost workers do not count), so lost workers never starve other folders;
// the same folder is read by one worker at a time and a mount point (other than "/") by at most kMaxScansPerMount, so asking again and again for a
// dead place, or for many folders of one, never takes every slot (the waiting requests are told at once when the place is marked hung);
// a folder the mount table proves local is served whatever the number of stuck workers. When an abandoned worker comes back the place is cleared, and a valid
// answer is handed to the flyout that is still waiting for it / the listing cache (LateResults).
constexpr int kMaxStuckWorkers = 32;      // ceiling on lost workers: beyond it a request is only served when the mount table proves its place local
                                          // (a lost worker is a thread; the places already known to hang are refused whatever the count)
constexpr int kMaxActiveScans = 8;        // simultaneous scans that are not abandoned; the rest waits in a queue
constexpr int kMaxScansPerMount = 2;      // simultaneous scans in one mount point other than "/" (a mount that does not answer takes this many slots, not all)
constexpr int kDefaultScanTimeoutMs = 6000;
void setScanHookForTests(const std::function<void(const QByteArray&)>& hook);   // runs on the worker right before the directory IO
void setScanTimeoutForTests(int ms);                                   // 0 = the default
void setMaxActiveScansForTests(int n);                                 // 0 = kMaxActiveScans
void setMaxStuckWorkersForTests(int n);                                // 0 = kMaxStuckWorkers
void setEntriesHookForTests(const std::function<void(const QByteArray&)>& hook);   // runs on the worker once the folder is open, before its entries are read
int stuckWorkerCount();                                                // abandoned workers that have not returned yet
int hungPlaceCount();                                                  // places (mount points / paths) currently marked as hung
// GUI thread: reads the sub-folders of `dir` on a worker (see above). The future is already started and is completed exactly once.
QFuture<Listing> startScan(const QByteArray& dir, qint64 knownMtimeNs, bool probeOnly);
// What an abandoned worker found after all (a slow but healthy folder): emitted on the GUI thread, only for a valid listing.
class LateResults : public QObject {
    Q_OBJECT
Q_SIGNALS:
    void arrived(const QByteArray& dir, bool probeOnly, const PCManFM::CrumbIO::Listing& listing);
};
LateResults& lateResults();
// The directory's sub-folders (symlinks to folders included). `probeOnly` stops at the first one. Runs off the GUI thread. `dir` is a local path
// or the URI of a GIO location (then read through GFile).
// `touching` (optional) is told every path before it is touched (each step of the link resolution, then the folder; an EMPTY path says the
// folder is open and its entries are being read: a slow listing is not a mount that does not answer): it records where the
// worker is for the watchdog, and returning false (that place is known to hang) ends the scan with `timedOut` before any IO.
Listing scan(const QByteArray& dir, qint64 knownMtimeNs, bool probeOnly, int limit, const std::function<bool()>& canceled,
             const std::function<bool(const QByteArray&)>& touching = {});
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
    // `loading` false: the line is a final answer ("Não foi possível…"), not a wait.
    void setMessage(const QString& text, bool loading = true);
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
    // Icon / Lead belong to the LEADING crumb of the Home and This PC pages (property explorerLead): the icon (inert: no plate, no press
    // state, arrow cursor) and the chevron box that follows it, which is its own group (docs/fidelity/address-bar-start.md).
    enum class Zone { None, Label, Chevron, Icon, Lead };
    static constexpr int kChevronWidth = 24;    // f60: chevron box 25 video px
    static constexpr int kLabelPad = 9;         // f60: ~10 video px each side of the text
    // Windows, measured (.state/p8/w23-ref/address-start/RESUMO.md, 96 dpi): icon 16 px at +13 from the bar edge, cell 25 px, then the chevron's 26x24 plate,
    // then the label (its plate starts at +64 and has the usual 9 px of room).
    static constexpr int kLeadPadLeft = 13;
    static constexpr int kLeadIconCell = 25;
    static constexpr int kLeadChevronWidth = 26;
    static constexpr int kLeadWidth = kLeadPadLeft + kLeadIconCell + kLeadChevronWidth;   // 64
    static bool isLead(const QToolButton* segment);
    // The lead crumb of a path of the file system: the root "/", icon only. Same group geometry as the places; its chevron is the sub-folder chevron.
    static bool isLeadFolders(const QToolButton* segment);
    static constexpr int kGroupInset = 4;       // f60: 4 px of bar above and below the 26 px group (video) -> 24 of 32
    BreadcrumbBehavior(Fm::PathBar* bar, QScrollArea* area, QWidget* overlay);
    ~BreadcrumbBehavior() override;
    // Called for every segment the bar creates (idempotent).
    void adopt(QToolButton* segment);
    // Recompute which crumbs show a chevron (the last one only when its folder has sub-folders).
    void refresh();
    // The folder of the last crumb changed (libfm told the tab): ask again, soon, whether it has sub-folders (a stat of its mtime on a worker; nothing
    // runs while nothing changes). A burst is folded into one question.
    static void contentChanged(Fm::PathBar* bar);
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
    void toggleLeadFlyout(QToolButton* segment);
    static QList<QPair<QString, QByteArray>> leadPlaces();   // the places list under the leading chevron (Home, This PC)
    void closeFlyout();
    void onDismissed();
    void listingArrived(const QByteArray& dir, const CrumbIO::Listing& listing);
    bool fillFlyout(const CrumbIO::Listing& listing);
    void cancelListing();
    void requestProbe(const QByteArray& dir);
    bool looksRemote(const QByteArray& dir) const;
    static QByteArray crumbDir(const Fm::FilePath& path);   // what the crumb's flyout lists (local path or GIO URI); empty: nothing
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
    bool openLead_ = false, turningLead_ = false;   // the open flyout / the turning glyph belong to the leading chevron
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
    QTimer* reprobe_ = nullptr;
    bool probeStale_ = false;
    void invalidateProbe();

public:
    // Test hooks: slow the worker down so the "Carregando…" state can be observed, and lower the scan limit to exercise the declared cut.
    static void setWorkerDelayForTests(int ms);
    static void setScanLimitForTests(int limit);
    static void clearListingCacheForTests();
    bool flyoutLoading() const { return flyout_ && flyout_->isLoading(); }
    bool probeBusyForTests() const { return probeBusy_; }
private:
    void lateArrived(const QByteArray& dir, bool probeOnly, const CrumbIO::Listing& listing);
};

}  // namespace PCManFM
