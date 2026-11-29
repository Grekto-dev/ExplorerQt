// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Drag and drop of files onto folders (file list) and onto folders of the navigation pane, as Explorer does it.
// Measured on Windows 11: docs/fidelity/drag-drop.md (every number below comes from that table; INFERIDO items are marked there).
#pragma once
#include <QObject>
#include <QPixmap>
#include <QPoint>
#include <QPointer>
#include <QString>
#include <QSet>
#include <QStringList>
#include <QList>
#include <QUrl>
#include <QTimer>
#include <QWidget>
#include <functional>
#include <libfm-qt6/core/filepath.h>
#include <QIcon>

class QDrag;
class QMimeData;
class QAbstractItemView;
class QAbstractScrollArea;
class QWindow;

namespace PCManFM {
namespace ExplorerDnd {

// ---- measured geometry (px, 96 DPI; the widgets scale with the device pixel ratio) ----
constexpr int kCardSize = 100;       // drag image: white 100x100 card ...
constexpr int kCardHotX = 50;        // ... the pointer sits 50 px from its left edge
constexpr int kCardHotY = 91;        // ... and 91 px from its top (9 px above the bottom edge)
constexpr int kBadgeSize = 15;       // count badge of a multi-item drag (#0074CC, white digits), centred on the card
constexpr int kTipDX = 11;           // tip label: 11 px right of and 13 px under the pointer
constexpr int kTipDY = 13;
constexpr int kTipHeight = 20;
constexpr int kSpringDelayMs = 1000; // pointer parked on a navigation-pane node expands it after about a second
constexpr int kScrollZonePx = 11;    // INFERIDO (DD_DEFSCROLLINSET); the rate below was measured
constexpr int kScrollFirstMs = 150;  // first step after entering the zone (measured 70-480 ms)
constexpr int kScrollStepMs = 270;   // one row per ~270-295 ms, no acceleration

// ---- decision (pure: no I/O, no widgets) ----
enum class Refusal { None, NoSources, IntoItself, AlreadyThere };
struct Request {
    QStringList sources;              // absolute local paths (localPathsOf); empty when nonLocalSources
    bool nonLocalSources = false;     // the URLs are not local files (trash:///, smb://, sftp://, mtp://...): see planDrop
    bool fromTrash = false;           // ... and all of them are in the Lixeira (trash:///)
    // Optional, from DropUrls (computed once per drag): the sources as a set and the distinct folders they live in. planDrop() builds them when
    // they are missing; it never looks at more than kMaxSourceFolders folders on disk (more: copy, no checks that need the file system).
    QSet<QString> sourceSet;
    QStringList sourceFolders;
    QString destLocal;                // the destination folder as a local path; empty = not a local folder (network, ...)
    Qt::KeyboardModifiers modifiers;
    Qt::DropActions possible = Qt::CopyAction | Qt::MoveAction | Qt::LinkAction;
};
struct Plan {
    Qt::DropAction action = Qt::IgnoreAction;
    Refusal refusal = Refusal::None;
    bool ok() const { return action != Qt::IgnoreAction && refusal == Refusal::None; }
};
// Which mount (point) a path is on, or empty when unknown. The default answers from the shared, cached mount table: it NEVER touches the
// disk nor blocks the GUI (an unknown table means "unknown", and unknown means COPY, the conservative choice).
using MountOf = std::function<QByteArray(const QByteArray& path)>;
// The real mount (links followed, never into a remote place, only from a table younger than 2 s: CrumbIO::realPlaceOfCached). Empty when
// unknown, old or remote: the drop then copies.
QByteArray cachedMountOf(const QByteArray& path);
// The real (link-free) absolute path of a local folder, or empty when it cannot be told without risk (same rules as above).
using CanonOf = std::function<QString(const QString& path)>;
QString cachedCanonicalOf(const QString& path);
// Explorer's table: same volume = move, another volume = copy; Ctrl = copy; Shift = move; Alt or Ctrl+Shift = link.
// A source that is not a local file (nonLocalSources) is never linked. It COPIES by default (nothing is deleted at a share / phone behind the
// user's back; Shift asks for a move), except the Lixeira: libfm moves out of trash:/// by design (g_file_move; the job copies and deletes the
// item only after the copy succeeded: \"restore elsewhere\", what Explorer does), so that is the default there. The folder-into-itself and same-volume tests look at the REAL paths (links followed) as well as at the text:
// a destination reached through a link to the source (or to a folder inside it) is refused, and a destination that is a link to another
// drive copies.
Plan planDrop(const Request& request, const MountOf& mountOf = cachedMountOf, const CanonOf& canonOf = cachedCanonicalOf);

// What a drop carries (data from other applications is never trusted):
//  - LocalFiles: every URL is file:///abs/path (host empty or "localhost"): `paths` are the absolute, normalised, de-duplicated (in order) paths.
//  - Gio: every URL is a local file or one of a short allow-list of schemes GIO/libfm know how to read (trash, smb, sftp, ftp, mtp, gphoto2, afp,
//    nfs, dav, davs, google-drive, onedrive); at least one is not a file. `paths` stays empty: the job takes the URLs themselves.
//  - Rejected: anything else ("file://host/x", "http:", "recent:", no scheme, relative, "/", NUL, a query or fragment, an unknown scheme).
enum class UrlKind { Rejected, LocalFiles, Gio };
struct DropUrls {
    UrlKind kind = UrlKind::Rejected;
    QStringList paths;       // LocalFiles only
    int count = 0;           // URLs in the drop (0: nothing to decide)
    bool allTrash = false;   // Gio: every URL is trash:///...
    QSet<QString> pathSet;   // LocalFiles: `paths` as a set (the answer to "is this one of the sources" without walking the list)
    QStringList folders;     // LocalFiles: the distinct folders the paths live in
};
constexpr int kMaxSourceFolders = 64;
// Linear in the number of URLs (hash based de-duplication) and computed ONCE per mime data and drag: the same QMimeData (while its URLs are the
// same) answers from a cache on every DragMove.
DropUrls classifyDrop(const QMimeData* mime);
quint64 dropClassificationsForTests();      // how many times a drop was really analysed (not answered from the cache)
bool isKnownGioScheme(const QString& scheme);   // the allow-list above (lower case, without the colon); "file" is not in it
// Same as classifyDrop(), local files only: anything else (also the allow-listed schemes) sets `rejected` and returns nothing.
QStringList localPathsOf(const QMimeData* mime, bool* rejected = nullptr);
bool isInsideOrSame(const QString& folder, const QString& candidate);   // candidate == folder or below it (text comparison)

// "Mover para %1" / "Copiar para %1" / "Criar link em %1" with the (sanitised, plain text) name; empty for Ignore.
QString tipText(Qt::DropAction action, const QString& name);
// The box shown when a folder is dropped into itself or into one of its subfolders.
void showRefusal(Refusal refusal, QWidget* parent, const QString& sourceName);
// Test seam: when set, showRefusal() reports the message text to it instead of opening the (modal) box.
void setRefusalHookForTests(std::function<void(const QString&)> hook);
// Runs the operation with the application's own jobs (transfer dialog, conflict box). Nothing here overwrites anything by itself.
void perform(const Plan& plan, const QStringList& sources, const Fm::FilePath& dest);
// The same for a drop that is not made of local files: the URLs become paths of the file jobs (trash:///, smb://...). Link is never done.
void performUrls(const Plan& plan, const QList<QUrl>& urls, const Fm::FilePath& dest);
// Test seam: when set, perform() calls it instead of starting a job (the plan, the sources and the destination as text).
void setPerformHookForTests(std::function<void(const Plan&, const QStringList&, const QString&)> hook);

// ---- feedback ----
// Drag image + tip label as ONE frameless window that follows the pointer (a card of the measured size, a tip under it).
class DragOverlay : public QWidget {
    Q_OBJECT
public:
    explicit DragOverlay(QWidget* parent = nullptr);
    void setCard(const QIcon& icon, int count);    // an empty icon with count 0: no card (a drag from another application)
    void setTip(Qt::DropAction action, const QString& name);   // Ignore: no tip
    void moveToPointer(const QPoint& globalPointer);
    QRect cardRect() const;                        // widget coordinates, empty without a card
    QRect tipRect() const;
    QString tipLabel() const { return tipText_; }
    Qt::DropAction tipAction() const { return tipAction_; }
    bool hasCard() const { return hasCard_; }
    // Test hook: paints the card + tip like the window does, at `dpr`.
    QPixmap renderForTest(qreal dpr) const;
    static QColor tipBackground();
    static QColor tipBorder();
    static QColor tipInk();
    static QColor cardBadge();
    static QColor cardBorder();   // follows the theme (see the .cpp)
protected:
    void paintEvent(QPaintEvent*) override;
private:
    void relayout();
    void paintInto(QPainter& p) const;
    bool hasCard_ = false;
    int count_ = 0;
    QIcon icon_;
    Qt::DropAction tipAction_ = Qt::IgnoreAction;
    QString tipText_;
    int tipWidth_ = 0;
    QPoint origin_;     // pointer position inside the widget
};

// One active drag at a time. The source side (an item view of this application starts a QDrag) calls watchChild() from its event filter;
// the targets call showTip()/hideTip().
class Session : public QObject {
    Q_OBJECT
public:
    static Session& instance();
    // The item view that owns `child` just got a QDrag child: dress that drag (card, arrow cursors) as soon as it is fully built.
    void watchChild(QObject* child, QAbstractItemView* view);
    void showTip(Qt::DropAction action, const QString& name);
    void hideTip();
    void dropped();                  // the drop happened: everything disappears at once (Explorer: no fly-back, no fade)
    DragOverlay* overlay() const { return overlay_; }
    bool active() const { return overlay_ && overlay_->isVisible(); }
    static QPixmap arrowCursor(qreal dpr);
    static void setForceTestWindows(bool on) { forceWindows_ = on; }
Q_SIGNALS:
    void ended();
private Q_SLOTS:
    void tick();
    void end();
private:
    explicit Session(QObject* parent = nullptr) : QObject(parent) {}
    void begin(QDrag* drag, QAbstractItemView* view);
    void ensureOverlay();
    QPointer<DragOverlay> overlay_;
    QPointer<QDrag> drag_;
    QPointer<QWindow> qtIconWindow_;
    QTimer* timer_ = nullptr;
    bool ownDrag_ = false;
    static inline bool forceWindows_ = false;
};

// Parked pointer over the same key for `delay` ms -> activated(). The delay is the measured one unless a test shortens it.
class HoverDwell : public QObject {
    Q_OBJECT
public:
    explicit HoverDwell(QObject* parent = nullptr);
    void pointerOver(quint64 key);     // 0 = nothing (cancels)
    void cancel();
    static void setDelayForTests(int ms) { delayOverride_ = ms; }
Q_SIGNALS:
    void activated(quint64 key);
private:
    QTimer timer_;
    quint64 key_ = 0;
    static inline int delayOverride_ = 0;
};

// Pointer within kScrollZonePx of the top/bottom edge of the viewport: scrolls one `rowStep` per kScrollStepMs (no acceleration).
class AutoScroller : public QObject {
    Q_OBJECT
public:
    AutoScroller(QAbstractScrollArea* area, QObject* parent = nullptr);
    void pointerMoved(const QPoint& viewportPos);
    void stop();
    int rowStep() const;
    static void setTimingForTests(int firstMs, int stepMs) { firstOverride_ = firstMs; stepOverride_ = stepMs; }
private:
    void tick();
    QPointer<QAbstractScrollArea> area_;
    QTimer timer_;
    int dir_ = 0;
    static inline int firstOverride_ = 0, stepOverride_ = 0;
};

}  // namespace ExplorerDnd
}  // namespace PCManFM
