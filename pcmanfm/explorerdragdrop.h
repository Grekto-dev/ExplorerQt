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
#include <QStringList>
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
    QStringList sources;              // absolute local paths (localPathsOf)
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
QByteArray cachedMountOf(const QByteArray& path);   // empty also for remote (FUSE / gvfs / network) file systems
// Explorer's table: same volume = move, another volume = copy; Ctrl = copy; Shift = move; Alt or Ctrl+Shift = link.
Plan planDrop(const Request& request, const MountOf& mountOf = cachedMountOf);
// The URLs of a drop as absolute, normalised local paths. Anything else ("file://host/x", "http:", no scheme, relative, "/", NUL) makes
// `rejected` true: the drop is then refused as a whole (data from other applications is never trusted).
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
