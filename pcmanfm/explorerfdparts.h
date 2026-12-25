// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// File dialog, upper and middle part: address bar + navigation pane + file view + command bar (docs/fidelity/file-dialog-design.md 3.2, FD-2b;
// measured x chosen: docs/fidelity/file-dialog-parts.md).
//
// No `Application*>(qApp)` here: the configuration comes from ExplorerFd::environment() (explorerfdcore.h). No drag out, no app context menu, no
// thumbnails, no launcher: ExplorerFdView is a Fm::FolderView that only reports what the user chose.
#include "explorerfdcore.h"

#include <libfm-qt6/folderview.h>

#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <memory>

class QLineEdit;
class QMenu;
class QToolButton;
class ExplorerFdThumbs;
class QTreeView;
namespace Fm { class PathBar; }

// Minimal view of the dialog: Fm::FolderView without the main window's behaviour (context menus, DnD, launcher, opening on the 2nd click).
// Details by default; rows, header, columns and selection colours are the ones measured in the Windows dialog (file-dialog-parts.md).
class ExplorerFdView : public Fm::FolderView {
    Q_OBJECT
public:
    // MEASURED (open-light, round2/G): row pitch 28, header 25, columns Name 272 / Date modified 144 / Type 120 / Size 80.
    static constexpr int kRowHeight = 28;
    static constexpr int kHeaderHeight = 25;
    static constexpr int kColName = 272, kColDate = 144, kColType = 120, kColSize = 80;

    explicit ExplorerFdView(QWidget* parent = nullptr);
    ~ExplorerFdView() override;

    void useModel(Fm::ProxyFolderModel* model);   // setModel + the Windows column order kept across the model resets
    void setMultiSelection(bool on);   // ExtendedSelection (ExistingFiles) / SingleSelection (default)
    // The widths the USER gave the columns (dragged a divider or double-clicked it to fit the content), one per visible column (Name, Data, Type, Size);
    // 0 = automatic (never changed by the user: it follows the window and the language, and is never remembered). setUserColumnWidths restores remembered
    // ones: a value outside kMinUserColumn..kMaxUserColumn is "automatic"; it applies at once and survives every new folder, mode and resize.
    static constexpr int kMinUserColumn = 40, kMaxUserColumn = 4000;
    QList<int> userColumnWidths() const;
    void setUserColumnWidths(const QList<int>& widths);
    // Switches the mode and re-dresses the (new) child view: style, theme, no drag, uniform rows, the measured columns.
    void setMode(Fm::FolderView::ViewMode mode);
    // p20 (Ctrl + wheel): mode and size of one step; the selection, the current item and the focus stay, the pictures are read again when the wheel rests
    void zoomTo(Fm::FolderView::ViewMode mode, int px, bool sameLayout);
    bool dark() const;
    int hoverRow() const;
    // W70 thumbnails: the dialog's own loader (explorerfdthumbs.h), null while the option is off. The owner pauses it while a folder is loading (nothing is
    // asked for before the listing is complete: opening costs what it always cost) and resumes it when the listing is done.
    ExplorerFdThumbs* thumbnails() const;
    void pauseThumbnails();    // also forgets the rows and the pictures of the folder that was shown
    void resumeThumbnails();              // 0-based, -1 = none (follows the pointer over the list)

    enum class Key { Back, Forward, Up, Rename, Delete, Refresh };

Q_SIGNALS:
    void userColumnsChanged();                              // the user changed a column width (debounced: once ~400 ms after the last change)
    void itemActivated(const QString& path, bool isDir);   // double click / Enter: the view itself opens nothing
    void zoomWheel(int steps);                              // Ctrl + wheel over the list: > 0 = bigger
    void keyCommand(ExplorerFdView::Key key);               // Alt+Left / Alt+Right / Alt+Up|Backspace / F2 / Delete / F5 in the list

protected:
    void contextMenuEvent(QContextMenuEvent* event) override;   // no menu of the app / of libfm
    void childDragEnterEvent(QDragEnterEvent* event) override;  // no drop
    void childDragMoveEvent(QDragMoveEvent* event) override;
    void childDropEvent(QDropEvent* event) override;
    void onFileClicked(int type, const std::shared_ptr<const Fm::FileInfo>& fileInfo) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    bool event(QEvent* event) override;

private:
    void switchMode(Fm::FolderView::ViewMode mode, bool zooming);
    void dress();
    void healRows();
    void refreshThumbnails();
    void scheduleThumbnails();
    void syncThumbnailEdge();
    void onThumbnailReady(const std::shared_ptr<const Fm::FileInfo>& info);
    void fitColumns();   // Name keeps its measured 272 px and takes the room the other columns leave (a window wider than the measured one)
    class Private;
    std::unique_ptr<Private> d;
};

class ExplorerFdParts : public QWidget {
    Q_OBJECT
public:
    enum class ViewMode { Details, List, Icons };

    // MEASURED (open-light/RESUMO.md, 96 dpi, client area of the 706x473 frame).
    static constexpr int kAddressRowHeight = 55;     // navigation strip
    static constexpr int kAddressBarHeight = 34;     // the address box: 341x34 at the dialog's default width
    static constexpr int kSearchWidth = 204, kSearchHeight = 36;
    static constexpr int kCommandBarHeight = 31;
    static constexpr int kNavPaneWidth = 154;
    // The divider between the pane and the list is draggable (Windows: a thin line with a wider catch area). The line is not drawn here; the catch
    // area is kNavGripWidth px (the 4 px between the pane and the list + 1 px of the list), the pane stays between kNavMinWidth (the main window's
    // minimum) and half the width of the parts (and never leaves the list under 240 px).
    static constexpr int kNavMinWidth = 100;
    static constexpr int kNavGripWidth = 5;

    explicit ExplorerFdParts(QWidget* parent = nullptr);
    QSize minimumSizeHint() const override;   // grows with the font: pane + list, and the address row
    ~ExplorerFdParts() override;

    void setDirectory(const QString& path);
    QString directory() const;
    QStringList selection() const;                          // absolute paths, in the view's selection order
    QStringList selectionInListOrder() const;               // the same paths in the order of the list (what the Windows dialog returns)
    QString currentPath() const;                            // the item with the focus when it is selected (the field shows it first); else empty
    void setNameFilter(const ExplorerFd::NameFilter& filter);   // what the "Type" combo selected; an empty filter shows everything
    void setShowOnlyDirs(bool on);                          // Directory mode + ShowDirsOnly
    bool showOnlyDirs() const;
    void setMultiSelection(bool on);                        // ExistingFiles
    void setReadOnly(bool on);                              // no "New folder", no rename / delete
    void setSearchText(const QString& text);                // phase 1: filters the CURRENT folder by substring (no recursion)
    QString searchText() const;
    void setViewMode(ViewMode mode);
    ViewMode viewMode() const;
    ExplorerFdView* view() const;
    // p20: where the size the wheel left in each folder is remembered (ExplorerFdMemory::viewsFile; empty = while the dialog is open). Written only after a turn.
    void setViewMemory(const QString& file);
    void flushViewMemory();

    // ---- history / navigation (the buttons call these) ----
    bool canGoBack() const;
    bool canGoForward() const;
    bool canGoUp() const;
    void goBack();
    void goForward();
    void goUp();
    QStringList backHistory() const;      // folders Back would visit, nearest first (the "Locais recentes" list shows them)

    // ---- command bar ----
    // Creates "Nova pasta" (or "Nova pasta (2)"...) in the current folder, selects it and opens the inline editor. Returns its path; empty when
    // read-only, remote, not writable or the folder does not exist. Never touches a remote path.
    QString createNewFolder();
    void setNavigationPaneVisible(bool on);
    void setBrowserHidden(bool hidden);                     // Save as, "Ocultar pastas": hides the pane, the command bar and the list (only the address row stays)
    bool browserHidden() const;

    // ---- what the user sees (tests and the footer) ----
    QString emptyText() const;            // "Esta pasta está vazia." / "Nenhum item corresponde à pesquisa." / the permission message; empty = items shown
    QStringList visibleNames() const;     // file names in the order of the view
    int itemCount() const;
    bool isLoading() const;

    // The Tab stops of the whole upper part in the MEASURED order (Up, address crumbs, search, commands, navigation pane, list last). The owner
    // chains its footer in front of it with QWidget::setTabOrder (the chain is rebuilt by the parts whenever the crumbs / the list are recreated).
    QList<QWidget*> tabChain() const;

    // ---- children (objectNames explorerFdAddressRow, explorerFdCommandBar, explorerFdNavPane, explorerFdSearch, ...) ----
    QWidget* addressRow() const;
    QWidget* commandBar() const;
    QWidget* navPane() const;
    // How many px the pane is wider than the measured 154 (pt-BR labels, a scroll bar, a bigger font): the dialog grows by the same amount so the
    // LIST keeps the measured width. 0 while the pane or the browser is hidden.
    int navExtraWidth() const;
    // The width the user dragged the pane to (0 = none: the pane is as wide as its rows need). setNavWidth() restores a remembered one (clamped).
    int chosenNavWidth() const;
    void setNavWidth(int width);
    QWidget* navGrip() const;             // the invisible catch area of the divider (cursor: horizontal resize)
    QTreeView* navTree() const;           // the Windows-like places tree (null until the first event-loop turn)
    Fm::PathBar* pathBar() const;
    QToolButton* backButton() const;
    QToolButton* forwardButton() const;
    QToolButton* recentButton() const;
    QToolButton* upButton() const;
    QLineEdit* searchBox() const;
    QToolButton* organizeButton() const;
    QToolButton* newFolderButton() const;
    QToolButton* viewModeButton() const;
    QMenu* organizeMenu() const;
    QMenu* viewMenu() const;

#ifdef EXPLORER_TEST_HOOKS
    // W70, test builds only: the counters of the thumbnail loader of THIS dialog (all zero and `active` false when the option is off).
    struct ThumbnailStats {
        bool active = false;      // a loader exists (the option was on when the dialog was built)
        int edge = 0;             // device pixels of the thumbnails asked for now (the mode's icon x the device pixel ratio)
        int started = 0;          // jobs handed to a worker since the dialog opened
        int cancelled = 0;        // requests dropped (still queued) or cancelled (running) because their row left the screen
        int loaded = 0;           // pictures that came back
        int pending = 0;          // asked, not yet handed to a worker
        int inflight = 0;         // with a worker now
        int abandoned = 0;        // jobs given up because the thumbnailer did not answer in time (a hung external decoder)
        int cacheEntries = 0;     // pictures (and "no picture" answers) kept
        qint64 cacheBytes = 0;
    };
    ThumbnailStats thumbnailStatsForTests() const;
    static void setThumbnailDelayForTests(int ms);   // every thumbnail job sleeps this long first (a slow disk / a big picture)
    static void setThumbnailStuckMsForTests(int ms); // the time after which a thumbnail job counts as stuck (0 = the default)
#endif

Q_SIGNALS:
    void activated(const QString& path, bool isDir);        // double click / Enter on an item
    void currentPathEdited(const QString& text);            // the address bar was edited by hand
    void directoryChanged(const QString& path);             // navigation finished (also when the footer asked for it)
    void selectionChanged();
    void navWidthDragged(int width);                        // the user let go of the divider at this pane width (the owner remembers it)
    void navExtraWidthChanged(int extra);                   // the pane needs more / less room than before (see navExtraWidth)

protected:
    void changeEvent(QEvent* event) override;

private:
    class Private;
    std::unique_ptr<Private> d;
};
