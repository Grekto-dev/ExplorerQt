// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Início" page (home:///): own Qt widget that replaces the Fm::FolderView for that location, like the This PC page.
// Sections as measured in the Windows 11 reference (docs/fidelity/home-page.md, .state/p8/w19-ref/home/{a0.uia.txt,*.png}):
//   "Quick access" (collapsible tiles: known folders, pinned and frequent folders) and, below it, a collapsible list with three pills:
//   Recent (Name / Date accessed / Activity), Favorites, Shared.
// Data comes from an ExplorerHomeSource (replaceable); nothing here touches the disk or the network on the GUI thread.
#ifndef EXPLORERHOMEPAGE_H
#define EXPLORERHOMEPAGE_H

#include <QAbstractScrollArea>
#include <QColor>
#include <QHash>
#include <QMap>
#include <QIcon>
#include <QScrollBar>
#include <QPointer>
#include <QSet>
#include <functional>
#include "explorerhomesource.h"
#include "explorerhomefilter.h"

class QMenu;
namespace Fm { class FilePath; }

namespace PCManFM {

// Geometry in logical px (= physical px at 100 %); the viewport starts at (168,136) of the 1440x900 reference window.
namespace ExplorerHomeMetrics {
inline constexpr int kHeaderTop = 3;           // header group y139 (viewport y3)
inline constexpr int kHeaderH = 42;            // y139..181
inline constexpr int kChevronBox = 36;         // check box 182,142 36x36
inline constexpr int kChevronBoxX = 14;
inline constexpr int kChevronBoxDY = 3;        // from the header top
inline constexpr int kChevronW = 11, kChevronH = 6;
inline constexpr int kHeaderTextX = 58;        // x226
inline constexpr int kHeaderTextDY = 12;       // text rect y151 (header top 139) h19
inline constexpr int kQuickTop = 45;           // y181
inline constexpr int kTileW = 270, kTileH = 64;   // hit rectangle (UIA)
inline constexpr int kTilePitchX = 284, kTilePitchY = 60;
inline constexpr int kTileX = 11;              // x179
inline constexpr int kPlateInset = 3;          // the visible plate: 264x58
inline constexpr int kTileIconX = 79, kTileIconY = 8, kTileIcon = 48;
inline constexpr int kTileTextX = 139, kTileNameY = 8, kTileSubY = 24, kTileLineH = 16;
inline constexpr int kTilePinX = 148, kTilePinY = 48;       // centre of the pin glyph
inline constexpr int kTileTextMaxPinned = 106, kTileTextMax = 114;   // INFERRED: the frames elide "Armazenado local..." at 106 px and "Windows (C:\\Usuár..." at 114 px of Segoe UI ink; Selawik is ~8 % wider
inline constexpr int kQuickBottomPad = 4;      // the group is rows*60+4 high
inline constexpr int kGapExpanded = 5, kGapCollapsed = 6;     // quick group bottom -> pill group
inline constexpr int kPillGroupChevronDY = 6;
inline constexpr int kPillDY = 9, kPillH = 31;   // the capsule is the whole item: 104x31 (RESUMO: fill y379..409)
inline constexpr int kPillX = 58, kPillGap = 8;
inline constexpr int kPillW0 = 104, kPillW1 = 104, kPillW2 = 141;
inline constexpr int kPillIconX = 12, kPillTextX = 36, kPillRightPad = 12;
inline constexpr int kColHeaderDY = 62, kColHeaderH = 26;
inline constexpr int kRowsDY = 105;            // first row (y475 with the pill group at 370)
inline constexpr int kRowPitch = 44, kRowH = 46, kRowX = 11, kRowSideMargin = 22;
inline constexpr int kRowIconX = 90, kRowIconY = 7, kRowIcon = 32;
inline constexpr int kColNameHeaderX = 90, kColNameX = 134, kColDateX = 612, kColActivityX = 931;
inline constexpr int kRowNameY = 7, kRowLocY = 23, kRowDateY = 15;
inline constexpr int kRowButton = 24;          // inline buttons 24x24 (RESUMO), centres x672/712/752 = date-108/-68/-28, y = row+20; this app has no Copilot: only the first and the last
inline constexpr int kTextPx = 12;             // tile / row text (RESUMO: 12 px)
inline constexpr int kUiPx = 14;               // header (semibold), column headers, pills
inline constexpr int kFilteredListTop = 12;     // w22 (VM): with a type filter active "Acesso rápido" is gone and the pill group starts at viewport y 12 (pills at y 21..51)
inline constexpr int kEmptyIllustrationDY = 121, kEmptyTitleDY = 246, kEmptyBodyDY = 265, kEmptyBodyW = 384, kEmptyLine = 20, kEmptyLinkGap = 4;
}

class ExplorerHomePage : public QAbstractScrollArea {
    Q_OBJECT
public:
    enum class Pill { Recent = 0, Favorites = 1, Shared = 2 };
    enum class OpenTarget { Here = 0, NewTab = 1, NewWindow = 2 };
    enum class HitKind { None, QuickHeader, ListHeader, Pill, Tile, Row, RowLocationButton, RowMoreButton, PrivacyLink };

    explicit ExplorerHomePage(ExplorerHomeSource* source, QWidget* parent = nullptr);
    ~ExplorerHomePage() override;
    static bool isHomePath(const Fm::FilePath& path);   // home:///
    static QString homeUri() { return QStringLiteral("home:///"); }

    void setDark(bool dark);
    bool dark() const;
    void setFilter(const QString& text);
    // Wave 22: the "Filtro" button of the command bar (by file type). While a type is chosen "Acesso rápido" is hidden and the lists show only that type; the
    // state belongs to the page instance (leaving Home and coming back, or a new tab, starts with "Todos os Tipos de Arquivo").
    HomeTypeFilter typeFilter() const { return typeFilter_; }
    void setTypeFilter(HomeTypeFilter type);
    bool quickHidden() const { return typeFilter_ != HomeTypeFilter::All; }
    QString filter() const { return filter_; }
    void refresh();
    void setActive(bool active);
    bool isActive() const { return active_; }
    ExplorerHomeSource* source() const { return source_; }
    void windowActivated();   // the window is the active one again (see ExplorerHomeSource::viewed)

    Pill pill() const { return pill_; }
    void setPill(Pill pill);
    bool quickCollapsed() const { return quickCollapsed_; }
    void setQuickCollapsed(bool collapsed);
    bool listCollapsed() const { return listCollapsed_; }
    void setListCollapsed(bool collapsed);

    // ---- state (also used by the tests) ----
    int tileCount() const { return tiles_.size(); }
    int rowCount() const { return rows_.size(); }
    int itemCount() const { return tiles_.size() + rows_.size(); }     // "N itens" (INFERRED: the Windows counter is 9 tiles + 20 rows in the frames)
    QStringList tileUris() const;
    QStringList rowUris() const;
    QString tileName(int i) const { return tiles_.value(i).name; }
    QString tileSubtitle(int i) const { return tiles_.value(i).subtitle; }
    QString rowName(int i) const { return rows_.value(i).name; }
    QString rowLocation(int i) const { return rows_.value(i).location; }
    int columns() const { return cols_; }
    int selectedCount() const { return selection_.size(); }
    QStringList selectedKeys() const { return QStringList(selection_.begin(), selection_.end()); }
    QString currentKey() const { return current_; }
    QString hoveredKey() const { return hoverKey_; }
    void setCurrentKey(const QString& key, bool select = true);
    static QString tileKey(const QString& uri) { return QStringLiteral("q:") + uri; }
    static QString rowKey(const QString& uri) { return QStringLiteral("r:") + uri; }
    void clearSelection();
    void selectAll();
    QString statusText() const;            // "29 itens"
    QString selectionStatusText() const;   // "1 item selecionado" (+ size of one file)
    // Rectangles in viewport coordinates (scrolled)
    QRect quickHeaderRect() const;
    QRect quickChevronRect() const;
    QRect listChevronRect() const;
    QRect pillRect(Pill pill) const;
    QRect tilePlateRect(int i) const;      // the visible plate (264x58)
    QRect tileHitRect(int i) const;        // 270x64
    QRect rowPlateRect(int i) const;
    QRect rowHitRect(int i) const;
    QRect rowLocationButtonRect(int i) const;
    QRect rowMoreButtonRect(int i) const;
    QRect columnHeaderRect() const;
    int dateColumnX() const { return dateX_; }
    int contentHeight() const { return contentHeight_; }
    bool showsEmptyState() const;
    QString emptyTitle() const;
    QString emptyBody() const;
    QStringList emptyBodyLines() const;      // the body wrapped as it is drawn (20 px apart)
    bool recentsAreOff() const;              // Recent with "Mostrar arquivos usados recentemente" off: the permission state
    QRect emptyLinkRect() const;           // "Abrir configurações de privacidade em Opções de Pasta" (Recent off), empty otherwise
    QString emptyLinkText() const;
    QString tileToolTip(int i) const;
    QString rowToolTip(int i) const;
    HitKind hit(const QPoint& viewportPos, int* index = nullptr) const;
    QMenu* buildContextMenu(const QString& key);   // caller owns it; empty key = the background; the look the user chose
    QMenu* buildContextMenu(const QString& key, bool classic, bool extended);   // extended = Shift + right click
    void activateKey(const QString& key, OpenTarget target = OpenTarget::Here);
    void setMenuExecutor(std::function<void(QMenu*, const QPoint&)> exec) { menuExec_ = std::move(exec); }
    QSize sizeHint() const override { return QSize(900, 480); }

    // hooks the host wires
    std::function<void(const QStringList& uris)> showProperties;

    // Wave 26: the widths of the two resizable columns of the Recent list, logical px: 0 = Name (from the header's text to where the date
    // column starts), 1 = Date accessed (to where Activity starts); dragged by their (invisible, like the Windows ones) dividers, double click
    // = fit to content. The host remembers them (folder-views.json: "home:///" + the "home" default).
    QMap<int, int> columnWidths() const;
    void setColumnWidths(const QMap<int, int>& widths);
    int dividerAtForTest(const QPoint& viewportPos) const { return dividerAt(viewportPos); }

Q_SIGNALS:
    void columnsResized();
    void openFolderRequested(const QString& uri, int target);   // OpenTarget; the host navigates
    void openFileRequested(const QString& uri);                 // the host launches it
    void openLocationRequested(const QString& uri, int target); // the folder that holds the file; the host selects the file
    void privacySettingsRequested();                            // the link of the "Recentes desativado" state: the host opens Folder Options
    void statusChanged();
    void backRequested();
    void typeFilterChanged();
    void forwardRequested();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    bool event(QEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    bool viewportEvent(QEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    struct Tokens;
    void reload();
    void relayout();
    int dividerAt(const QPoint& viewportPos) const;
    void fitColumn(int i);
    int nameColW_ = 0, dateColW_ = 0;       // user widths (0 = the measured default)
    int colDrag_ = -1, dragStartX_ = 0, dragStartW_ = 0;
    QFont textFont(int px = ExplorerHomeMetrics::kTextPx) const;
    QFont headerFont() const;
    int pillWidth(int pill) const;
    int rowTop(int i) const;               // content coordinates
    QRect toViewport(const QRect& r) const { return r.translated(0, -verticalScrollBar()->value()); }
    QStringList orderedKeys() const;
    QStringList selectedInOrder() const;
    void select(const QString& key, Qt::KeyboardModifiers mods);
    void openKeys(const QStringList& keys);   // the menu row and Enter; many items ask first
    void copySelection();
    void moveCurrent(int dx, int dy, Qt::KeyboardModifiers mods);
    void ensureVisible(const QString& key);
    QRect rectOfKey(const QString& key) const;
    void showMenuFor(const QString& key, const QPoint& globalPos);
    void showMenuFor(const QString& key, const QPoint& globalPos, bool classic, bool extended);
    QMenu* buildBackgroundMenu(bool classic, bool extended);
    void notifyStatus();
    QString uriOfKey(const QString& key) const;
    bool keyIsTile(const QString& key) const { return key.startsWith(QLatin1String("q:")); }
    void paintHeader(QPainter& p, const QRect& box, const QString& title, bool collapsed, bool hovered, const Tokens& t);
    void paintTile(QPainter& p, int i, const Tokens& t);
    // "Renomear" on the tile of a library: the name ExplorerQt shows, edited over the tile's own (explorerlibraryrename.h).
    int libraryOfTile(const QString& key) const;   // -1 = that tile is no library (or nothing could remember a name)
    void renameLibraryTile(const QString& key);
    void paintRow(QPainter& p, int i, const Tokens& t);
    void paintPill(QPainter& p, int pill, const Tokens& t);
    void paintEmpty(QPainter& p, const Tokens& t);
    void paintPlate(QPainter& p, const QRect& plate, bool selected, bool hover, bool current, const Tokens& t, bool borderOnHover);
    QIcon iconForRow(const ExplorerHomeFile& f) const;
    QString matchText(const QString& s) const;

    QPointer<ExplorerHomeSource> source_;
    ExplorerHomeSnapshot snap_;
    QList<ExplorerHomeFolder> tiles_;      // after the filter
    QList<ExplorerHomeFile> rows_;         // current pill, after the filter
    QSet<QString> selection_;
    int pointedTile_ = -1;   // the tile last pressed or right-clicked: two libraries on one folder share their key
    QString current_, anchor_, hoverKey_;
    int hoverButton_ = 0;                  // 1 = location, 2 = more (on hoverKey_)
    int hoverHeader_ = 0;                  // 1 quick, 2 list, 3-5 pills
    QString filter_;
    HomeTypeFilter typeFilter_ = HomeTypeFilter::All;
    Pill pill_ = Pill::Recent;
    bool quickCollapsed_ = false, listCollapsed_ = false;
    bool dark_ = true, darkForced_ = false, active_ = true;
    int cols_ = 1, quickRows_ = 0, listTop_ = 0, contentHeight_ = 0, dateX_ = 0, activityX_ = 0;
    std::function<void(QMenu*, const QPoint&)> menuExec_;
    QString pressedKey_;
};

}  // namespace PCManFM

#endif
