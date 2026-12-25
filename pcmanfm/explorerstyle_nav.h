// SPDX-License-Identifier: GPL-2.0-or-later
// Phase 5 "nav" front: navigation pane (libfm PlacesView restyled as the Windows 11 tree) and status bar.
#ifndef EXPLORERSTYLE_NAV_H
#define EXPLORERSTYLE_NAV_H

#include <QByteArray>
#include <QColor>
#include <QJsonArray>
#include <QList>
#include <QModelIndex>
#include <QString>
#include <QStringList>
#include <QtGlobal>
#include <functional>

class QSplitter;
class QTreeView;
class QWidget;

namespace Fm { class SidePane; }

namespace PCManFM {

// Colours/metrics for the navigation pane and status bar. Light values are measured on Windows 11 (build 26300,
// 96 DPI, see .state/fidelity/reference/phase5/light-*/measurements.json and crops A10/A14).
// Dark surface/status samples are from .state/p5/visual-20261118/vm-dark-selected.png (96 DPI).
struct ExplorerNavTokens {
    QColor background;      // status bar and inactive status button background
    QColor paneBackground;  // navigation pane background
    QColor hover;           // hovered item (light: #e5f3ff measured in A10-hover-*)
    QColor selectedFocus;   // current item while the pane has keyboard focus (#cce8ff)
    QColor selectedBlur;    // current item without focus (#d9d9d9)
    QColor divider;         // thin group divider (#d6d6d6)
    QColor splitter;        // 1px line between pane and file area (#f7f7f7)
    QColor text;            // item text
    QColor glyph;           // pin / chevron / status mode glyphs (#555555 in the status bar)

    QColor modeActiveFill;  // active status-bar mode button fill (#e5f3fb)
    QColor modeActiveBorder;// active status-bar mode button border (#0078d4)
    QColor modeHover;       // UNMEASURED hover of the inactive mode button
    QColor statusSeparator; // vertical separator between "N itens" and the selection text (#f7f7f7)
};

constexpr int kExplorerNavItemHeight = 32;      // UIA: nav item height
constexpr int kExplorerNavIconSize = 16;
constexpr int kExplorerNavPaneWidth = 158;      // x 1..158 including the 16px scrollbar track
constexpr int kExplorerNavDividerExtra = 33;    // extra pitch where the "Este Computador" group starts (measured: 65 = 32 + 33)
constexpr int kExplorerNavDividerLeft = 10;     // group divider: first column, from the pane's left edge (VM measured, 3 pane widths)
constexpr int kExplorerNavDividerRight = kExplorerNavDividerLeft;   // group divider: columns left free at the right of the pane (the single constant, both dividers): EQUAL to the left inset,
                                                // so the line ends at width - 11 and 10 columns are free on each side. User request (wave 11, the third word after "0" and the
                                                // measured Windows 28): "vamos deixar 2 igual ao 1" (docs/fidelity/bars-alignment.md §1e).
constexpr int kExplorerNavInicioShift = 7;      // wave 47, the owner's request (crops .state/p8/w47/inicio-{hoje,quero}.png): Home 7 px lower, the divider under it and the folders below stay
constexpr int kExplorerNavTopInset = 6 + kExplorerNavInicioShift;   // item 11: Home starts 13 px under the top of the pane, light and dark (logical px). REPORT §5 measured 6 on Windows; the owner
                                                // asked for 7 more (docs/fidelity/bars-alignment.md §1f)
constexpr int kExplorerNavPinnedGroupExtra = kExplorerNavDividerExtra - kExplorerNavInicioShift;   // the gap above the first pinned folder (Downloads): the 7 px went to Home, so everything under it stays put
constexpr int kExplorerNavDividerAbove = 17;    // a group divider is the 1 px line 17 px above the 32 px of the row it announces (33 px gap: line at +16 of it; pinned group: at +9)
constexpr int kExplorerNavChildIndent = 8;      // A10 expanded: chevron 17->25, icon 36->44, label 56->64 for the children of "Este Computador"
constexpr int kExplorerNavChevronX = 17;        // centre of the 16px chevron box (A10 crop: x~17.5)
constexpr int kExplorerStatusBarHeight = 24;
constexpr int kExplorerStatusButtonSize = 24;

const ExplorerNavTokens& explorerNavTokens(bool dark);

// QSS for the navigation pane (scroll bar) and status bar. Chrome does not call it; the owner of the integration may
// also set it on the main window, but applyExplorerNavStyle() already applies it to the two widgets.
QString explorerNavStyleSheet(bool dark);

// Installs the Windows-like delegate, hides the Places/Devices/Bookmarks group headers, adds the pinned XDG folders
// and sets the pane width. Idempotent; reinstalls itself when the side pane switches back to the places mode.
void setupExplorerNav(Fm::SidePane* pane, QSplitter* splitter);
// The visible Windows-like tree of the pane (objectName "explorerNavTree"): a QTreeView over our own model that mirrors the
// libfm places model (Fm::PlacesView stays alive but hidden: it owns the mount/eject/hide/context-menu logic and is driven by
// the tree). nullptr when the pane is in the directory-tree mode.
QTreeView* explorerNavTree(Fm::SidePane* pane);
// The pane width (frame and scroll bar included) at which no label of `tree` is elided: for every row the label's left edge (plus the indent of a
// child row), the label, the right pad and the pin of a pinned row; hidden rows and the children of a collapsed row are not counted (nothing of them
// is on screen). The same constants as the delegate paints with.
int explorerNavWidthFor(QTreeView* tree);
// The pane belongs to an Open / Save dialog: its context menu keeps only the rows that change the pane itself (pin, unpin, expand) and "Copy as path".
void explorerNavSetChooser(QTreeView* tree);
// Test seam: runs a command of the pane menu (an ExplorerNavMenu::Cmd value) on `node` exactly as its menu row does (Delete, Rename and
// Esvaziar Recycle Bin show real dialogs; the Windows tables only offer Delete/Rename on tree folders, which this tree never builds).
void explorerNavRunCommand(QTreeView* tree, int cmd, const QModelIndex& node);
// Test seam: maps the URI that "Esvaziar Lixeira" deletes ("trash:///") to another one, so that a test can drive the real confirmation and the real
// deletion on a disposable folder and never on the bin of whoever runs it. An empty function restores the production behaviour.
void explorerNavSetEmptyTrashTarget(std::function<QString(const QString&)> hook);
#ifdef EXPLORER_TEST_HOOKS
// What the tree shows, row by row (text, icon role, pin, divider, place a click opens, expansion, current row) with a digest of the pixels its
// delegate paints for the row at a fixed width: two panes that give the same answer look the same.
QJsonArray explorerNavSnapshotForTests(QTreeView* tree);
#endif
// Re-applies the stylesheet/tokens after a light<->dark change.
void applyExplorerNavStyle(Fm::SidePane* pane, QWidget* statusBar, bool dark);

struct ExplorerMountEntry { QByteArray mountPoint, fsType, source; };
// Parses the text of /proc/self/mountinfo (pure; used instead of statfs so that a stalled network mount never blocks the GUI).
QList<ExplorerMountEntry> explorerParseMountInfo(const QByteArray& text);

// True when a mounted filesystem is a network share (shown under "Rede" instead of "Este Computador").
bool explorerIsNetworkFilesystem(const QByteArray& fsType, const QByteArray& device);

// Fluent icon role of a drive from its GIcon names ("drive-optical", "media-removable", ...) and whether it is removable.
QString explorerDriveRole(const QStringList& iconNames, bool removable);

// Status text rules of the Windows 11 Explorer (pt-BR). Pure functions so that they can be tested.
QString explorerStatusTotalText(int items);                                          // "0 itens" "1 item" "14 itens"
QString explorerStatusSelectionText(int selected, qint64 bytes, bool sizeKnown);    // "1 item selecionado  90,0 KB"
QString explorerFormatSize(qint64 bytes);                                            // 3 significant digits, KB/MB/GB (1024)
// Text of the optional centred status line (Folder Options > "Mostrar o número de itens e o espaço livre na barra de status"):
// "9 itens, 52,5 GB livres", "1 item, 900 MB livres", with a selection "2 itens selecionados (1,2 MB), 52,5 GB livres" (the selection text
// replaces the total; its size goes in parentheses). `freeBytes` < 0 = unknown/no capacity: the free-space part is omitted. The free space is
// formatted by ExplorerDetails::formatSize (the one size formatter of the app) in the current locale.
QString explorerStatusCenteredText(const QString& total, const QString& selection, qint64 freeBytes);

} // namespace PCManFM

#endif
