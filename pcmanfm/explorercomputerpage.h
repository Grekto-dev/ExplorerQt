// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Este Computador" page (computer:///): own Qt widget that replaces the Fm::FolderView for that location.
// Tiles view grouped by type ("Dispositivos e unidades", "Locais de rede"), drive tiles with a usage bar, measured on the
// Windows 11 reference (.state/p8/ref/REPORT.md item 4, frames full/pc-page-*.png). See docs/fidelity/this-computer-page.md for
// what was measured and what was not.
//
// Data comes from an ExplorerComputerSource (replaceable: the tests use a fixture, production uses GIO's GVolumeMonitor).
// Nothing here mounts or ejects by itself: only open()/eject() after an explicit user action.
#ifndef EXPLORERCOMPUTERPAGE_H
#define EXPLORERCOMPUTERPAGE_H

#include <QAbstractScrollArea>
#include <QMap>
#include <QColor>
#include <QList>
#include <QPointer>
#include <QSet>
#include <QIcon>
#include <QLineEdit>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <functional>
#include "explorerneterrors.h"
#include "explorervolumeactions.h"
#include "explorerscroll.h"
#include "explorerzoom.h"
#include <memory>

class QMenu;
namespace Fm { class FilePath; }

namespace PCManFM {

// One drive/location shown on the page.
struct ExplorerDriveEntry {
    enum Kind { Fixed, Removable, Optical, Network };
    QString id;                 // unique and stable (volume/mount identifier)
    QString name;               // first line ("Windows (C:)" / "Unidade de CD")
    QString label;              // optional second line (disc label), shown instead of the usage bar for optical drives
    Kind kind = Fixed;
    bool system = false;        // the system volume (sorted first, drive-system icon)
    bool mounted = false;
    bool connected = true;      // network only: false = known but not connected (no bar, no space text)
    qint64 total = -1;          // bytes; -1 = unknown (no space text, no bar)
    qint64 free = -1;
    QString fsType;             // "NTFS" in the Content mode
    QString uri;                // root of the mounted filesystem, empty while unmounted
    bool native = true;         // the root has a local path (pin to Quick access is possible)
    bool canEject = false;      // optical/removable media: "Ejetar"
    bool canDisconnect = false; // network mount: "Desconectar-se"
    QString device;             // block device of the volume ("/dev/sdb1"); empty: none (network share)
    QString typeText() const;   // "Disco Local", "Unidade de CD", ... (Details mode)
    // A usable capacity: mounted, connected, a non-zero total and a known free space. THE condition for every space text / bar / row
    // (tiles, Content and Details modes, the details pane): a mounted entry with total 0 or free -1 must not read "0 bytes".
    bool hasCapacity() const { return mounted && connected && total > 0 && free >= 0; }
    bool inNetworkGroup() const { return kind == Network; }
};

// Whether "Ejetar" is offered for a volume. GIO's can_eject is false for a USB disk in an enclosure without power-off (is_removable = 1, can_eject = can_stop = 0,
// only can_unmount = 1: the HD of the user), and Windows still calls it "Ejetar": a removable, mounted, unmountable volume is ejectable (the action unmounts it).
bool explorerVolumeEjectable(bool canEject, bool driveRemovable, bool mounted, bool canUnmount);

// Windows (StrFormatByteSize) style: "0 bytes", "836 MB", "10,3 GB", 3 significant digits TRUNCATED, binary units, pt-BR separators.
// The same formatter as the details pane (ExplorerDetails::formatSize): there is only one.
QString explorerComputerSizeText(qint64 bytes);
// "10,3 GB livre(s) de 62,8 GB"; empty when the capacity is unknown.
QString explorerComputerSpaceText(qint64 freeBytes, qint64 totalBytes);

// Geometry in logical px (= physical px at 100 %), from .state/p8/ref (frames full/pc-page-dark-*.png, measured by pixel).
namespace ExplorerComputerMetrics {
inline constexpr int kTopMargin = 6;       // content top (y136) -> first group header (y142)
inline constexpr int kHeaderHeight = 27;   // hover fill y142..168
inline constexpr int kHeaderToItems = 1;   // 1 px between the header and the first tile row (header 168, tile 170)
inline constexpr int kGroupGap = 3;        // last tile row bottom -> next group header (tile y221, header y225)
inline constexpr int kLeftMargin = 14;     // tile x182 with the content starting at x168
inline constexpr int kTileW = 250;         // x182..431 (hover fill / selection border)
inline constexpr int kTileH = 52;          // y170..221
inline constexpr int kPitchX = 254;        // CD tile at x436
inline constexpr int kPitchY = 56;         // A09 fixture (Tiles 254x56); with one row per group the page cannot show it
inline constexpr int kIconBox = 48;        // icon box; the measured ink is 43x34 inside it
inline constexpr int kIconX = 3;           // ink starts 6 px from the tile edge, 3 px of bearing inside the box
inline constexpr int kIconY = 2;
inline constexpr int kTextX = 56;          // text/bar origin from the tile edge (x238)
inline constexpr int kTextRight = 5;       // bar/text end 5 px before the tile edge (bar x238..426, tile ..431)
inline constexpr int kBarY = 19;           // bar top from the tile top (y189)
inline constexpr int kBarW = 189;          // x238..426 (border included)
inline constexpr int kBarH = 13;           // y189..201 (border included), no rounded corners
inline constexpr int kChevronX = 6;        // chevron x174 (content x168)
inline constexpr int kChevronW = 11;
inline constexpr int kChevronH = 6;
inline constexpr int kChevronY = 10;       // y152 with the header at y142
inline constexpr int kHeaderTextX = 22;    // x190
inline constexpr int kHeaderBaseline = 18; // header baseline: y160 (edge) for the header at y142
inline constexpr int kHeaderPx = 15;       // "Dispositivos e unidades" = 155 px wide at 15 px Selawik (measured 155)
inline constexpr int kTextPx = 12;         // 9 pt
// baselines from the tile top: name 14, label 29, space text 45 (3 lines); a tile with only the name: 21
inline constexpr int kBaseName3 = 14, kBaseMid3 = 29, kBaseLast3 = 45, kBaseSingle = 21;
}

class ExplorerComputerSource : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    ~ExplorerComputerSource() override = default;
    virtual QList<ExplorerDriveEntry> entries() const = 0;
    // Rescans (Refresh). Never mounts anything.
    virtual void refresh() = 0;
    // User action: mounts the entry when needed and reports the root URI. On failure uri is empty: a non-empty `error` is a message the page
    // must still show; an EMPTY error means "the user cancelled or the failure was already shown to the user" (libfm's MountOperation
    // already opens its own dialog): the page shows nothing. The callback runs at most once (never when the source dies first).
    virtual void open(const QString& id, std::function<void(const QString& uri, const QString& error)> done) = 0;
    // User action: eject / unmount / disconnect the entry.
    virtual void eject(const QString& id) = 0;
    // The tab left the page (false) or came back (true): an inactive source listens to nothing and queries nothing; becoming active again
    // rescans and emits changed(). Never mounts anything.
    virtual void setActive(bool active) { Q_UNUSED(active); }
    // The window is the active one again while the page is shown: other programs may have written to (or freed) the drives. Asks the capacities
    // again (the old numbers stay on screen until the new ones arrive); at most once per couple of seconds; no timer.
    virtual void viewed() {}
Q_SIGNALS:
    void changed();
    // An eject / unmount / disconnect ENDED without an error: `uri` is the root of the drive that went away (empty: unknown). The command bar's "Ejetar"
    // takes the tab that was inside it to This PC (Windows closes that window).
    void ejected(const QString& uri);
    // L4: a mount / eject failed with a GIO error (the operation is not interactive: libfm shows no box of its own). `retry` repeats the action.
    void operationFailed(const ExplorerNetErrors::Input& input, std::function<void()> retry);
};

// GIO implementation (GVolumeMonitor); never mounts by itself.
class ExplorerGioComputerSource final : public ExplorerComputerSource {
    Q_OBJECT
public:
    // `capacities` false: no free-space queries (the window-level source that only answers "can this drive be ejected" for the command bar)
    explicit ExplorerGioComputerSource(QObject* parent = nullptr, bool capacities = true);
    ~ExplorerGioComputerSource() override;
    QList<ExplorerDriveEntry> entries() const override;
    void refresh() override;
    void open(const QString& id, std::function<void(const QString&, const QString&)> done) override;
    void eject(const QString& id) override;
    void setActive(bool active) override;
    void viewed() override;
    bool listening() const;   // the monitor handlers are connected AND unblocked (tests)
    void rescan();            // scans now (no debounce, keeps the cached capacities); tests
    QString nameOfEntry(const QString& id) const;
    void reportFailure(quint32 domain, int code, const QString& message, ExplorerNetErrors::Operation operation, const QString& name, std::function<void()> retry);
    int queriesStarted(const QString& id) const;   // capacity queries started for an entry since the source was created (tests)
    struct Private;
private:
    void ejectDrive(const QString& id);
    Private* d;
};

// Ids of the volumes of one scan: the keys (UUID, else device, else name) made unique in order ("k", "k#2", "k#3"; never equal to another key).
// Two volumes can share a UUID (btrfs subvolumes, cloned disks); open()/eject() find the same volume by the same function.
QStringList explorerDedupeIds(const QStringList& keys);

// The source a TabPage uses: GIO by default; tests install a fixture factory (never touches the host's volumes).
ExplorerComputerSource* explorerCreateComputerSource(QObject* parent);
// The source of a WINDOW (command bar "Ejetar" for a folder on a drive): GIO without capacity queries; tests install a fake with its own factory (the page's
// factory is not shared: tests that follow the page's source keep seeing exactly one per page).
ExplorerComputerSource* explorerCreateEjectSource(QObject* parent);
void explorerSetEjectSourceFactory(std::function<ExplorerComputerSource*(QObject*)> factory);
void explorerSetComputerSourceFactory(std::function<ExplorerComputerSource*(QObject*)> factory);

class ExplorerComputerPage : public QAbstractScrollArea {
    Q_OBJECT
public:
    enum class Mode { ExtraLarge, Large, Medium, Small, List, Details, Tiles, Content };
    enum class Sort { Name, Type, TotalSize, FreeSpace };
    enum class OpenTarget { Here, NewTab, NewWindow };
    enum class HitKind { None, Tile, Header };

    explicit ExplorerComputerPage(ExplorerComputerSource* source, QWidget* parent = nullptr);
    // computer:/// (the root of the "computer" scheme)
    static bool isComputerPath(const Fm::FilePath& path);
    // The icon of a drive (what the tile paints); `dim` is set when only the connected art exists for a disconnected network drive.
    // Shared with the details pane so a selected drive shows the same art.
    static QIcon iconForEntry(const ExplorerDriveEntry& entry, bool* dim = nullptr);
    ~ExplorerComputerPage() override;

    // ids used by the "Visualizar" menu (xl, l, m, s, list, details, tiles, content)
    static const char* modeId(Mode mode);
    static bool modeFromId(const QByteArray& id, Mode* out);
    Mode mode() const { return mode_; }
    const char* currentModeId() const { return modeId(mode_); }
    void setMode(Mode mode);
    bool setModeId(const QByteArray& id);

    void setSort(Sort sort, Qt::SortOrder order);
    Sort sortKey() const { return sort_; }
    Qt::SortOrder sortOrder() const { return order_; }
    void setGrouped(bool grouped);
    bool grouped() const { return grouped_; }

    void setDark(bool dark);
    bool dark() const;
    // "Pesquisar em Este Computador": filters the tiles by name (case/diacritics insensitive substring)
    void setFilter(const QString& text);
    QString filter() const { return filter_; }
    void refresh();
    ExplorerComputerSource* source() const { return source_; }
    // The tab shows the page (true) or left it (false: nothing the page started may navigate any more, and the source stops listening).
    void setActive(bool active);
    bool isActive() const { return active_; }

    // ---- state (also used by the tests) ----
    void windowActivated();                                            // the window is the active one again (see ExplorerComputerSource::viewed)
    int itemCount() const { return visible_.size(); }                 // tiles after the filter
    int selectedCount() const { return selection_.size(); }
    QStringList selectedIds() const;
    QList<ExplorerDriveEntry> selectedEntries() const;                 // the entries of the selected tiles, in display order (the command bar's "Ejetar")
    QStringList visibleIds() const;                                    // in display order
    QString currentId() const;
    QString hoveredId() const { return hoverId_; }
    void setCurrentId(const QString& id, bool select = true);
    void clearSelection();
    void selectAll();
    bool isGroupCollapsed(int group) const;
    void setGroupCollapsed(int group, bool collapsed);
    int groupCount() const { return groups_.size(); }
    QString groupTitle(int group) const;
    // Rectangles in viewport coordinates (scrolled).
    QRect tileRect(const QString& id) const;
    QRect groupHeaderRect(int group) const;
    QRect barRect(const QString& id) const;   // empty when the tile has no usage bar
    QRect textRect(const QString& id) const;  // first-line text rectangle
    QString tileToolTip(const QString& id) const;   // full name when the tile elides it, else empty
    QString statusText() const;                     // "3 itens"
    QString selectionStatusText() const;            // "1 item selecionado"
    QString lastOpenError() const { return lastError_; }
    // The right-click menu (explorercomputermenu.cpp); id empty = background menu; caller owns it. An id that is part of a selection of
    // several items builds the menu of the whole selection. `classic` = "Mostrar mais opções" / the classic-menus option; `shift` = the
    // menu was asked for with Shift (adds "Abrir no Terminal").
    QMenu* buildContextMenu(const QString& id);
    QMenu* buildContextMenu(const QString& id, bool classic, bool shift = false);
    // In-place rename of a volume label (F2 / Renomear); false when the volume cannot be renamed.
    bool startRename(const QString& id);
    QLineEdit* renameEditor() const { return editor_; }
    void commitRename() { finishRename(true); }   // the tab is being closed: as when it is left for another one
    // Opens the entry (mounting through the source only now, on user action).
    void openEntry(const QString& id, OpenTarget target = OpenTarget::Here);
    // Test seam: do not exec() menus
    void setMenuExecutor(std::function<void(QMenu*, const QPoint&)> exec) { menuExec_ = std::move(exec); }
    // Hooks the host (MainWindow) wires: view menu rows and actions of the background menu
    std::function<void(QMenu*)> fillViewMenu;
    std::function<void()> addNetworkLocation;
    std::function<bool(const QString& uri)> isPinned;
    std::function<void(const QString& uri)> togglePin;
    std::function<void(const QString& uri)> showProperties;   // native mounted entries only
    std::function<void(const QString& uri)> openTerminal;              // unset = no "Abrir no Terminal"

    HitKind hit(const QPoint& viewportPos, QString* id, int* group) const;
    // The selection rectangle being dragged, in viewport coordinates (it may reach outside the viewport); null when there is none.
    QRect selectionBandRect() const;
    QSize sizeHint() const override { return QSize(900, 480); }

    // Wave 26: the widths of the Details columns (0 Name, 1 Type, 2 Total Size, 3 Free space) in logical px, user-resizable (divider drag,
    // double click = fit to content); the host remembers them (folder-views.json: "computer:///" + the "computer" default)
    QMap<int, int> columnWidths() const;
    void setColumnWidths(const QMap<int, int>& widths);
    static constexpr int kColumnMin = 40, kColumnMax = 1200;

Q_SIGNALS:
    void columnsResized();                                  // a divider was moved / a column fitted by the user
    void openRequested(const QString& uri, int target);   // OpenTarget; the host navigates
    void statusChanged();                                   // item count / selection changed
    void modeChanged();
    void zoomWheel(int steps);   // Ctrl + wheel: > 0 = bigger
    void sortChanged();
    void backRequested();
    void forwardRequested();
    void operationFailed(const ExplorerNetErrors::Input& input, std::function<void()> retry);   // from the source (L4)
    void errorOccurred(const QString& message);             // mount failure (also kept in lastOpenError())

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;   // p20: with Ctrl it changes the mode
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    bool viewportEvent(QEvent* event) override;
    bool event(QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Item {
        int entry = -1;       // index into entries_
        QRect rect;           // content coordinates (unscrolled)
        QRect icon, text, bar, label, space;
        int baseName = 0, baseLabel = 0, baseSpace = 0;
        bool hasBar = false;
        double fraction = 0;
        bool elided = false;
    };
    struct Group {
        QString title;
        QRect header;         // content coordinates
        QList<int> items;     // indexes into items_
        bool collapsed = false;
        bool shown = true;    // header drawn (grouping on)
        int key = 0;          // 0 devices, 1 network
    };
    struct Tokens;
    // A marquee drag: armed by the left press, active once the pointer moved the drag distance.
    struct Band {
        bool armed = false, active = false;
        Qt::KeyboardModifiers mods;                   // at the press: Ctrl toggles, Shift adds
        QPoint anchor;                                // content coordinates (stays with the items while scrolling)
        QPoint press, pointer;                        // viewport coordinates
        QSet<QString> before;                         // the selection before the press (Esc; base of Ctrl / Shift)
        QString currentBefore, anchorBefore;
    };

    void armBand(const QPoint& viewportPos, Qt::KeyboardModifiers mods, const QSet<QString>& before, const QString& current, const QString& anchor);
    void moveBand(const QPoint& viewportPos);
    void updateBandSelection();
    void endBand();                     // keeps the selection
    void cancelBand();                  // restores the selection of before the press
    QRect bandContentRect() const;
    QPoint bandScrollStep() const;      // auto-scroll per tick for the pointer position; null away from the edges

    void reload();                      // takes the entries from the source
    void rebuild();                     // order, groups, layout, scroll range
    void layoutTiles(int top, int width);
    void layoutIconCells(int top, int width);
    void layoutSingleLine(int top, int width);
    void layoutList(int top, int width);
    void layoutDetails(int top, int width);
    int colRight(int i) const;                    // content x of the right edge of Details column i
    int dividerAt(const QPoint& viewportPos) const;
    int columnAt(const QPoint& viewportPos) const;   // the title cell of Details under a point, its divider included; -1 = none
    QRect columnCell(int i) const;                   // that cell, in the viewport
    void setHoverColumn(int i);                      // repaints the title that goes out and the one that lights up
    void followColumnUnderPointer();                 // the titles moved under a pointer that rests
    int hoverColumn_ = -1;
    void pressColumn(int i);                         // a title held down: the order changes when it is let go on it
    int pressedColumn_ = -1;
    // p21: the filter of the column titles (docs/fidelity/column-filter.md): an item is shown when it is in a checked group of every filtered column
    QRect arrowRect(int i) const;                    // the arrow of a title, in the viewport
    void openColumnFilter(int i);
    void setColumnFilter(int column, const QSet<QString>& keys);
    void setFilterFocus(int column);
    bool passesColumnFilters(const ExplorerDriveEntry& entry, int exceptColumn) const;
    void dropHidden();                               // what the name filter hides is not selected
    QHash<int, QSet<QString>> columnFilters_;
    QPointer<class ExplorerColumnFilterPopup> filterPopup_;
    int filterFocus_ = -1, pressedArrow_ = -1;
    void fitColumn(int i);
    int colW_[4] = {145, 200, 128, 128};          // measured Windows widths: Name [14,159) Type [159,359) Total [359,487) Livre [487,615)
    int colDrag_ = -1, dragStartX_ = 0, dragStartW_ = 0;
    void layoutContent(int top, int width);
    int itemAt(const QPoint& contentPos) const;
    int groupAt(const QPoint& contentPos) const;
    QPoint toContent(const QPoint& vp) const;
    QRect toViewport(const QRect& r) const;
    void ensureVisible(int itemIndex);
    void moveCurrent(int dx, int dy);
    void select(int itemIndex, Qt::KeyboardModifiers mods);
    void notifyStatus();
    void showMenuFor(int itemIndex, const QPoint& globalPos, bool shift = false);
    void showMenu(const QString& id, const QPoint& globalPos, bool classic, bool shift = false);
    QMenu* buildItemMenu(const QList<ExplorerDriveEntry>& targets, const QString& clicked, bool classic, bool shift);
    QMenu* buildBackgroundMenu(bool classic);
    QList<ExplorerDriveEntry> menuTargets(const QString& id) const;
    int indexOfEntry(const QString& id) const;   // into entries_, shown entries only; -1 = gone
    void copyDrives(const QStringList& uris);
    void createShortcuts(const QStringList& ids);
    void formatVolume(const ExplorerVolume::Facts& facts);   // `facts` of when the menu was opened
    void propertiesOf(const QString& id);
    void finishRename(bool commit);
    void placeRenameEditor();
    QFont textFont() const;
    QFont headerFont() const;
    void paintTile(QPainter& p, const Item& it, const QRect& r, const Tokens& t);
    void paintIconCell(QPainter& p, const Item& it, const QRect& r, const Tokens& t);
    void paintSingleLine(QPainter& p, const Item& it, const QRect& r, const Tokens& t);
    void paintContentRow(QPainter& p, const Item& it, const QRect& r, const Tokens& t);
    void paintDetailsRow(QPainter& p, const Item& it, const QRect& r, const Tokens& t);
    void paintHeader(QPainter& p, const Group& g, const QRect& r, const Tokens& t, bool hovered);
    void paintColumnHeader(QPainter& p, const QRect& r, const Tokens& t);
    void drawIcon(QPainter& p, const ExplorerDriveEntry& e, const QRect& box);
    void drawBar(QPainter& p, const QRect& r, double fraction, bool critical, const Tokens& t);
    void drawStateBackground(QPainter& p, const Item& it, const QRect& r, const Tokens& t, bool ring);

    QPointer<ExplorerComputerSource> source_;
    QList<ExplorerDriveEntry> entries_;
    QList<int> visible_;           // entry indexes in display order
    QList<Item> items_;            // parallel to visible_
    QList<Group> groups_;
    QSet<int> collapsedKeys_;      // group keys collapsed by the user (survive rebuilds)
    QSet<QString> selection_;
    std::optional<ExplorerScroll::Units> scrollUnits(Qt::Orientation orientation) const;
    ExplorerZoom::Wheel zoomWheel_;
    QString currentId_;
    QString anchorId_;
    QString hoverId_;
    int hoverHeader_ = -1;
    QString filter_;
    Mode mode_ = Mode::Tiles;
    Sort sort_ = Sort::Name;
    Qt::SortOrder order_ = Qt::AscendingOrder;
    bool grouped_ = true;
    bool dark_ = true;
    bool darkForced_ = false;   // setDark() (tests); otherwise the application palette decides at every paint
    int contentHeight_ = 0;
    int contentWidth_ = 0;
    QString lastError_;
    int pressedItem_ = -1;
    Band band_;
    QTimer bandScrollTimer_;       // runs only while a band is dragged at an edge that can still scroll
    QString typeAhead_;
    QTimer typeAheadTimer_;
    std::function<void(QMenu*, const QPoint&)> menuExec_;
    QSet<QString> opening_;        // ids with a mount in flight (a second double click does nothing)
    bool active_ = true;
    QPointer<QLineEdit> editor_;   // in-place rename
    QString editingId_, editingLabel_;
    std::shared_ptr<const ExplorerVolume::Facts> editingFacts_;   // the volume the editor was opened on
    quint64 openGeneration_ = 0;   // bumped when the page is left: a mount finishing later must not navigate nor complain
};

}  // namespace PCManFM

#endif
