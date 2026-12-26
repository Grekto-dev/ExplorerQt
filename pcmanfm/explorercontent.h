// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 / content front: Windows 11-like file list (columns, text formats, rows, header, scrollbars).
#ifndef EXPLORERCONTENT_H
#define EXPLORERCONTENT_H

#include <QColor>
#include <QHash>
#include <QSet>
#include <QLocale>
#include <QString>
#include <QStringList>
#include <QFont>
#include <QItemSelectionModel>
#include <QPoint>
#include <QRect>
#include <QProxyStyle>
#include <QSize>
#include <QVector>
#include <string>
#include <unordered_map>
#include <vector>
#include <QCollator>
#include "explorercolumnfilter.h"
#include "explorerfolderviews.h"
#include <libfm-qt6/folderview.h>
#include <libfm-qt6/proxyfoldermodel.h>

class QAbstractItemView;
class QTreeView;
class QListView;
class QPainter;
class QRegion;
class QHelpEvent;

namespace PCManFM {

class ExplorerTrashOrigins;

// Details-view "Tamanho": Explorer always shows KB rounded UP with the locale thousands separator;
// folders are blank (see docs/fidelity/content.md for what was measured vs. assumed).
QString explorerSizeText(quint64 bytes, const QLocale& locale = QLocale());
// Short date + time of the app language, local time (pt-BR "14/11/2026 16:35", en-US "11/14/2026 4:35 PM"): explorerdatetime.h.
QString explorerDateText(qint64 secsSinceEpoch);
// Windows pt-BR type labels derived from folder-ness/extension (own table; see explorercontent.cpp).
QString explorerTypeText(const QString& fileName, bool isDir);
// The same label from the UTF-8 name libfm keeps (what the Details model has at hand): no QString of the whole name, no QFileInfo per cell.
QString explorerTypeTextOfName(const std::string& utf8Name, bool isDir);
// The label of a file whose suffix (the bytes after the last '.', UTF-8, "" = none) is given: what explorerTypeTextOfName builds for it.
QString explorerTypeTextOfSuffix(const std::string& utf8Suffix);
// The label of a type followed by the name of the application that opens it, "<type> (<application>)", as the Windows file manager shows a type whose
// default application registered its own description (measured: "AVI Video File (VLC)", docs/fidelity/app-file-icons.md part 3). An empty application
// name leaves the label as it is. The "%1 (%2)" pattern is the one the interface already translates (context QObject).
QString explorerTypeTextWithApp(const QString& typeText, const QString& appName);
// What the Type column shows for a file: its label (folder / extension) followed by the default application of its MIME type once that is known
// (ExplorerAppIcons::appNameFor: one answer per type, cached, never a call per file). Folders, shortcuts, programs and types without an application: the plain label.
QString explorerTypeTextOfInfo(const Fm::FileInfo& info);
#ifdef EXPLORER_TEST_HOOKS
int explorerTypeTextBuildsForTests();   // type texts the sort cache had to build since the start of the process (once per (type, suffix), never per comparison)
int explorerColumnGroupCallsForTests();   // items classified for a column filter or its list
#endif
// The natural order of the names an infotip lists (digit runs by value, letters case-insensitively): exposed so a test can pit it against a reference.
bool explorerTipNameLess(const QString& a, const QString& b);

// Colours per theme. Light values are measured (phase5 light reference); dark ones are UNMEASURED
// counterparts chosen for contrast.
struct ExplorerContentTokens {
    QColor background, text, secondaryText;
    QColor selectedActive, selectedHover, selectedInactive, hover, focusRect;
    // Fill of a selected item that is neither current nor hovered (light: same as selectedActive; dark #626262, measured w7h).
    QColor selectedNonCurrent;
    // 1 px border of a selected row: non-current rows #0078d4 (dark #60cdff), the current OR hovered row #000000 (dark #c3c3c3),
    // inactive window #949494 (dark #2a2a2a) -- all measured in the VM (hover-states.md)
    QColor selectedBorder, selectedBorderCurrent, selectedBorderInactive;
    // The folder under a drag (wave 26, measured): the look of a selected non-current row: dark #626262 + #60cdff, light #cce8ff + #0078d4.
    QColor dropFill, dropBorder;
    QColor editorBorder;    // in-line rename editor border (MEASURED, M-C: #000 light / #fff dark)
    QColor headerDivider, headerText, headerHover, headerPressed, headerArrow;
    QColor scrollTrack, scrollThumb, scrollThumbHover;
};
ExplorerContentTokens explorerContentTokens(bool dark);

// Wave 7 (hover). Icon modes (libfm IconMode/ThumbnailMode, Windows: extra large/large/medium icons): Explorer lights the WHOLE item
// (icon + label), libfm's delegate only asks the style for the label rectangle. The view paints the plates of the hovered, selected
// and current items UNDER the delegate (View::eventFilter, QEvent::Paint of the viewport) with the same colours as the row pill.
// `clip` is the region of the paint event. Safe to call for any QListView; it paints nothing outside the vertical (icon) modes.
void explorerPaintCellPlates(QListView* list, QPainter* painter, const QRegion& clip);
// 1-based row under `pos` (viewport coordinates) that Explorer would light, 0 = none. In the icon modes the whole plate counts (libfm's
// own indexAt() only answers on the icon and the label), elsewhere it is indexAt().
int explorerHoverRowAt(QAbstractItemView* view, const QPoint& pos);
// The plate rectangle of one item of an icon-mode QListView (cell width, icon + wrapped label height), in viewport coordinates.
QRect explorerCellPlateRect(const QListView* list, const QModelIndex& index);
// p12 (hit area): the ONE answer to "which item is under `pos`" (viewport coordinates) for every pointer use of the content views: hover,
// click, double click, drag start, item tip, context menu, drop target. Icon modes: the item whose PLATE contains the point (the empty space
// under a short label in a cell made tall by longer names is background, as in Windows); elsewhere the view's indexAt().
QModelIndex explorerItemAt(QAbstractItemView* view, const QPoint& pos);
// A point of `index` that libfm's own precise indexAt() (icon + label) also answers with that item: the centre of the icon.
QPoint explorerLibfmHitPoint(const QListView* list, const QModelIndex& index);
// The selection rectangle (marquee) of the app, same colours in the light and dark themes: the content views (CE_RubberBand) and This PC draw it.
void explorerPaintRubberBand(QPainter* painter, const QRect& rect);
// Rubber band of an icon-mode view: QListView selects every item whose CELL the band touches, Windows only those whose plate it touches.
// The view's selection model is replaced by this one (View does it, with libfm's selection connection made again); while a band is being
// dragged (beginBand .. endBand, driven by the viewport's mouse events) every band selection is narrowed to the items whose plate
// intersects the band. Outside a band it is a plain QItemSelectionModel.
class ExplorerPlateSelectionModel : public QItemSelectionModel {
public:
    ExplorerPlateSelectionModel(QListView* list, QAbstractItemModel* model);
    void beginBand(const QPoint& viewportPos, bool keepAnchor);
    void moveBand(const QPoint& viewportPos);
    void endBand();
    bool banding() const { return banding_; }
    QRect bandRect() const;   // viewport coordinates, as QAbstractItemView builds it
    void select(const QModelIndex& index, QItemSelectionModel::SelectionFlags command) override;
    void select(const QItemSelection& selection, QItemSelectionModel::SelectionFlags command) override;
private:
    QPoint originOffset() const;   // viewport position of the content origin (follows scrolling)
    QListView* list_;
    bool banding_ = false, hasAnchor_ = false;
    QPoint anchor_, current_;   // anchor in content coordinates, current point in viewport coordinates
};
// Explorer's infotip text (pt-BR) for one file: "Tipo: ..." / "Tamanho: ..." / "Data de modificação: ..." (measured, see hover-states.md).
QString explorerInfoTipText(const QString& fileName, bool isDir, quint64 sizeBytes, qint64 mtimeSecs, qint64 crtimeSecs, const QString& localPath,
                            const QString& appName = QString());   // appName: the default application of the file's type (explorerTypeTextWithApp)
// Locale of the infotip numbers: the user's; pt-BR (the source language) under the C locale.
QLocale explorerInfoTipLocale();
// Explorer's byte size in infotips: "N bytes" below 1 KB, else 3 significant digits ("13,1 KB", "4,00 KB", "602 bytes").
QString explorerInfoTipSize(quint64 bytes, const QLocale& locale = QLocale());

// Shows Explorer's item infotip for a ToolTip help event on the viewport of an item view (w17, .state/p8/w11-ref/2-tooltips): the box is
// 15 px per line + 5 high and the text + 14 wide, ink #575757 on #f9f9f9 / #fff on #2b2b2b, border #e5e5e5 / #767676, corners 3 px (light,
// where the window system composites) / square (dark), its top-left corner 18 px under the pointer. False = nothing to show.
bool explorerShowItemTip(QAbstractItemView* view, const QHelpEvent* event);
// p11: the "Tamanho" (Size) line of a folder tip for a state of ExplorerFolderSize ("" = no line): the total, the partial sum while it is
// counted ("Tamanho: 1,20 GB (calculando…)"), "Tamanho: calculando…" before the first entry, or a known total while it is recounted.
QString explorerFolderSizeTipLine(const struct ExplorerFolderSizeStatus& status);
#ifdef EXPLORER_TEST_HOOKS
bool explorerFolderSizeTipActiveForTests();       // a folder tip is following a count (filters/connections installed)
bool explorerFolderSizeTipTimerActiveForTests();  // its refresh timer is running
int explorerFolderSizeTipUpdatesForTests();       // in-place text updates made so far
#endif
// The widget-level style sheet of that tip (one source for the test and the view).
QString explorerItemTipStyleSheet(bool dark, bool rounded);

// w61: Explorer starts the item tip with the COMPLETE name when the label of the item is cut with an ellipsis (it does not grow the label).
// True when the label of `nameIndex` (the Name cell) is cut in the current view: icon modes = libfm's own layout (the lines that fit under
// the icon at the cell width), Details/compact = the name is wider than its text rectangle. Cheap for ONE item; never call it per item.
bool explorerLabelIsCut(const QAbstractItemView* view, const QModelIndex& nameIndex);
// The name as the lines of the tip: wrapped at word boundaries (anywhere inside a token with no space) to at most `maxWidth` px.
QStringList explorerWrapTipName(const QString& name, const QFont& font, int maxWidth = 399);
#ifdef EXPLORER_TEST_HOOKS
// Number of explorerLabelIsCut() calls since the last reset (reset=true zeroes it): proves that nothing tests labels per item.
int explorerLabelCutCallsForTests(bool reset = false);
// p10: the cache of laid-out icon labels behind explorerCellPlateRect. command 0 = number of entries, 1 = clear, 2 = bypass the cache (every
// call lays the label out again: the reference a cached plate must equal), 3 = use it again, 4 = maximum number of entries.
int explorerPlateLabelCacheForTests(int command);
#endif

// QSS for scrollbars (16 px track, thin thumb, no arrows) and the file-list views. Scoped by the
// property explorerContent=true on the views; scroll bar rules are generic so the navigation pane
// can reuse the same function. Apply with widget->setStyleSheet() (or one line at the top level).
QString explorerContentStyleSheet(bool dark);
// The ONLY QScrollBar QSS in the app (file list and navigation pane share it).
QString explorerScrollBarStyleSheet(bool dark);


// A09: the eight Windows 11 "Visualizar" modes, measured in the VM (measurements.json view_modes_A09_item_positions_UIA:
// pitch = distance between neighbouring item origins, icon = glyph edge). Each is mapped to the libfm-qt mode that
// can express it; modes libfm-qt has no layout for are listed as unavailable (never faked by an unrelated mode).
struct ExplorerViewModeSpec {
    const char* id;                    // xl, l, m, s, list, details, tiles, content
    int windowsIconPx;                 // measured/nominal icon edge in the Windows mode
    QSize windowsPitch;                // measured item pitch (0 = single column / not applicable)
    bool available;                    // libfm-qt has an equivalent layout
    Fm::FolderView::ViewMode libfmMode;// meaningful only when available
    int libfmIconPx;                   // icon edge we configure for that libfm mode
    const char* note;
};
const QVector<ExplorerViewModeSpec>& explorerViewModeSpecs();
const ExplorerViewModeSpec* explorerViewModeSpec(const char* id);
// Configures the libfm icon size of the mode's spec and switches the TAB to it through TabPage::setViewMode (the
// production path, then MainWindow::viewModeChanged: tab icon, details layout, checked action): the recreated child view gets View::applyRubberBandStyle (local ExplorerContentStyle, theme, filters),
// folderSettings_ follows and the page re-installs its own filters. Returns false for unavailable modes (page untouched).
// NOT wired to the menu/shortcuts/status bar: see docs/fidelity/A09_VIEW_MODES_WIRING.md for the exact touch points.
class TabPage;
bool explorerApplyViewMode(TabPage* page, const char* id);
// Wave 6, item 2. Puts the sections of a Details tree in the Windows order (Name, Date modified, Type, Size, then the rest) and keeps
// them there: a model reset (every navigation of the tab) makes QHeaderView forget a moved section, and libfm lays the widths out per VISUAL
// column right after the reset. Idempotent; the reset hook is installed once per tree.
// Wave 26: honours the tree's "explorerColumnOrder" property (logical ids in visual order, set by TabPage from the folder store) when present.
void explorerApplyDetailsOrder(QTreeView* tree);
QList<int> explorerDefaultDetailsOrder(int count);   // Name, Date modified, Type, Size, then the rest
// Wave 45: the Recycle Bin (trash:/// itself, not a folder inside it) is not an ordinary Details folder. True for that URI only.
bool explorerIsTrashRoot(const Fm::FilePath& path);
// Its own columns as Explorer lays them out (measured on the VM, header dividers of the Recycle Bin with items, 100 %): Name 226 | Original Location 240
// (libfm's ColumnFileOwner carries it) | Date Deleted 160 (ColumnFileDTime) | Size 80 | Item type 120 | Date modified 144; the creation
// time and the group stay hidden. Used as the base of the Recycle Bin's columns (the user's choices per folder / in the "trash" default set override it).
ExplorerFolderViews::Columns explorerTrashColumns();
void explorerKeepDetailsOrder(QTreeView* tree);

// p21: the title under the pointer (docs/fidelity/hover-states.md, "Column titles"). explorerTrackHeader() makes the header of a Details tree follow
// the pointer (the main window's list and the one of the Open / Save dialog); explorerPaintHeaderPlate() is the plate of one cell, over its divider.
void explorerTrackHeader(QTreeView* tree);
void explorerPaintHeaderPlate(QPainter* painter, const QRect& cell, bool pressed, bool dark);

// Sets the palette/stylesheet/properties of a folder child view (tree or list) for the current theme.
void explorerApplyContentTheme(QAbstractItemView* view, bool dark);

// Proxy used by every TabPage: Explorer texts for the Type/Size/Date columns and header labels.
class ExplorerSearchModel;
class ExplorerFolderProxy : public Fm::ProxyFolderModel {
    Q_OBJECT
public:
    explicit ExplorerFolderProxy(QObject* parent = nullptr);
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    // Wave 21 ("Ícones grandes": icons 10 % bigger, thumbnails as before): while on, the picture of a thumbnail is handed to the view as an icon that paints it at its
    // OWN size, centred in the (bigger) icon box. libfm's own path (QIcon of a QPixmap) stretches the picture to the box at device pixel ratios above 1.
    void setCentreThumbnails(bool on);
    bool centreThumbnails() const { return centreThumbnails_; }
    // p20 (Ctrl + wheel, docs/fidelity/ctrl-wheel-zoom.md): libfm throws the pictures of a size away and loads them again at every new one. While the
    // icons are changing size nothing is loaded: the pictures already there are drawn at the new size. After releaseThumbnails() the final size is
    // loaded, for the items on screen, and each kept picture stands in until its own arrives.
    void holdThumbnails();      // before the size changes; the first call of a turn collects the pictures
    void releaseThumbnails();
    bool holdingThumbnails() const { return holding_; }
    qsizetype keptThumbnails() const { return qsizetype(kept_.size()); }
    // Off: data() gives the icons and the pictures that are there, and starts loading none.
    void askForThumbnails(bool on) { asking_ = on; }
    // True inside the dataChanged() that libfm emits for a picture that has arrived.
    bool pictureArriving() const;
    // Debug 6 (QA2 F1): sorting by the Type column follows the TEXT the column shows (explorerTypeTextOfName), as Explorer does, not the
    // description of the MIME type the base class compares. Folders-first / hidden-last / the name tie-break are the base class's rules.
    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;
    // Wave 45 (Recycle Bin): in trash:/// (and only there) the columns that libfm keeps hidden carry what Explorer shows there: ColumnFileOwner is
    // "Local Original" (the folder the item was deleted from, read by ExplorerTrashOrigins, one enumeration per load of the Recycle Bin) and
    // ColumnFileDTime is "Data de Exclusão" (libfm's own trash::deletion-date, formatted like the other dates); the Type header reads "Tipo de item".
    // Sorting by "Local Original" follows the text, by "Data de Exclusão" the date. The source model decides: setSourceModel() looks at its folder.
    void setSourceModel(QAbstractItemModel* model) override;
    bool isTrashRoot() const { return trashRoot_; }
    // p12 (recursive search): the source is an ExplorerSearchModel. ColumnFileOwner is "Pasta" (the folder of the result), the default order
    // is the relevance (kRelevanceColumn, a column the view never shows), rows the search reported gone are filtered out.
    static constexpr int kRelevanceColumn = 7;   // Fm::FolderModel::ColumnFileGroup
    bool isSearch() const { return search_ != nullptr; }
    void refreshSearchFilter() { invalidateRowsFilter(); }
    ExplorerTrashOrigins* trashOrigins() const { return origins_; }
    // p21: the filter of the column titles (explorercolumnfilter.h, docs/fidelity/column-filter.md). An item is shown when it is in a checked group
    // of EVERY filtered column (and passes what the base class and the name filter ask). Another folder drops the filters.
    bool isFilterColumn(int column) const;
    // The groups the list of that column offers: those of the items the OTHER filters let through. A checked group that another column leaves with
    // no item is not listed (and stays applied until a box of its column is clicked), as on Windows.
    QVector<ExplorerFilterGroup> columnFilterGroups(int column) const;
    QHash<int, QSet<QString>> columnFilters() const { return columnFilters_; }
    void restoreColumnFilters(const QHash<int, QSet<QString>>& filters);   // back to a folder of the history
    QSet<QString> columnFilter(int column) const { return columnFilters_.value(column); }
    void setColumnFilter(int column, const QSet<QString>& keys);   // empty = no filter on that column
    void clearColumnFilters();
    bool hasColumnFilter() const { return !columnFilters_.isEmpty(); }
Q_SIGNALS:
    void columnFilterAboutToChange();   // the rows are about to change: who holds a selection takes it out
    void columnFilterChanged();
protected:
    bool lessThan(const QModelIndex& left, const QModelIndex& right) const override;
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
public:
    // Fm::FolderModel answers the same flags for every row; asked here without mapToSource and with Qt::ItemNeverHasChildren (a flat list):
    // QTreeView's full relayout, which follows every insertion of rows, asks flags() and hasChildren() of EVERY row. Measured (search, 97 600
    // results, one core): flags + hasChildren were 59 % of that relayout, the relayout 57 % of the GUI thread's CPU.
    Qt::ItemFlags flags(const QModelIndex& index) const override;
private:
    bool folderModelSource_ = false;
private:
    void onOriginsChanged();
    ExplorerFilterGroup groupOf(int column, int sourceRow, bool label) const;
    // A filter only takes rows out and puts them back: the order does not change. The places of the rows are kept while the source does not change,
    // so the new layout compares integers instead of names (50 000 names: seconds).
    void takeRanks();
    void refilter();
    std::vector<int> ranks_;   // source row -> place in the ascending order; -1 = not known
    bool byRank_ = false;
    QList<QMetaObject::Connection> rankWatch_;
    bool passesColumnFilters(int sourceRow, int exceptColumn) const;
    void refilterColumn(int column);   // the groups of its items changed
    QHash<int, QSet<QString>> columnFilters_;
    mutable ExplorerFilterRules::Calendar calendar_;
    ExplorerSearchModel* search_ = nullptr;
    ExplorerTrashOrigins* origins_ = nullptr;
    bool trashRoot_ = false;
    const QString& typeTextOfInfo(const Fm::FileInfo& info) const;
    void onAppNamesChanged();
    bool centreThumbnails_ = false;
    struct KeptThumbnail {
        std::shared_ptr<const Fm::FileInfo> info;   // (keeps the key alive)
        QImage image, scaled;
        int size = 0, scaledFor = 0;                // device px of the box `image` was made for / `scaled` fits
    };
    QImage keptThumbnail(const QModelIndex& index) const;
    mutable std::unordered_map<const Fm::FileInfo*, KeptThumbnail> kept_;
    bool holding_ = false, asking_ = true;
    // Type text per (MIME type, file suffix): the label depends on the suffix and on the default application of the type (which can also change: the
    // cache is dropped by Notifier::namesChanged, onAppNamesChanged). A 50 000-row sort asks it ~1.6 million times. Dropped by every sort().
    struct TypeKey {
        const void* mime;
        std::string suffix;
        bool operator==(const TypeKey& o) const { return mime == o.mime && suffix == o.suffix; }
    };
    struct TypeKeyHash {
        size_t operator()(const TypeKey& k) const { return std::hash<std::string>()(k.suffix) * 31u + std::hash<const void*>()(k.mime); }
    };
    mutable std::unordered_map<TypeKey, QString, TypeKeyHash> typeTexts_;
    mutable QString folderTypeText_;
    mutable QCollator collator_;
    mutable bool collatorReady_ = false;
    mutable Qt::CaseSensitivity collatorCase_ = Qt::CaseInsensitive;
};

// p20: what a list of files (a QListView of libfm) does more than once, or for more items than it has to.
// A list in the making: every style, sheet and mode it is given lays all its items out at once. Between the two calls such a layout does one item. After
// release (which shows a list that is new: its room is known only then) the caller lays the list out, once. False when it was not held.
void explorerHoldLayout(QAbstractItemView* view);
bool explorerReleaseLayout(QAbstractItemView* view);
// QListView in the modes with the name beside the icon lays out ALL its items again whenever one of them changes. A picture that arrives changes no size
// (libfm gives every icon the size of the mode): its item is painted and that is all. (That layout also asked for the picture of every item, so all the
// pictures of the folder were loaded, not only the ones on the screen.) Call it after the list got its model; again does no harm.
void explorerPaintPicturesOnly(QAbstractItemView* view);

// Local style of a folder child view: Explorer rows (28 px, 2 px inset pill over all columns), header,
// focus rectangle and the existing rubber band. Never installed application-wide.
class ExplorerContentStyle final : public QProxyStyle {
public:
    explicit ExplorerContentStyle(const QString& baseStyleName);
    int styleHint(StyleHint hint, const QStyleOption* option = nullptr, const QWidget* widget = nullptr,
                  QStyleHintReturn* returnData = nullptr) const override;
    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                       const QWidget* widget = nullptr) const override;
    void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter,
                     const QWidget* widget = nullptr) const override;
    int pixelMetric(PixelMetric metric, const QStyleOption* option = nullptr, const QWidget* widget = nullptr) const override;
    QSize sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& size,
                           const QWidget* widget = nullptr) const override;
    // Details view: icon box at +4 px and text origin at +24 px from the row start (B00: 343 -> 347/368).
    QRect subElementRect(SubElement element, const QStyleOption* option, const QWidget* widget = nullptr) const override;
private:
    mutable bool drawingOwnHeaderArrow_ = false;
};

// Explorer's thin scroll thumb widens (2 -> 6 px) while the pointer is over the scroll bar (B15). QSS cannot see the
// widget hover, so one application-wide filter mirrors Enter/Leave of every QScrollBar into the property
// explorerHover (and re-polishes it); the QSS in explorerScrollBarStyleSheet() keys on that property.
void explorerInstallScrollBarHover();

} // namespace PCManFM
#endif
