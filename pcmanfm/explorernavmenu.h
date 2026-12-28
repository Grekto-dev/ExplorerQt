// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Phase 8 item 5: context menu of the navigation pane, one table per node type, measured on Windows 11 (26300, pt-BR, 96 dpi,
// dark+light, with and without Shift): .state/p8/ref/REPORT.md §3.3 (rows, order, separators, bold/grey/arrow) and §3.1 (geometry).
// The classic look (ExplorerContextMenu::applyClassicStyle: 36 px + widest text + 76 px width, 24 px rows, 7 px separators) is the one of the
// "menus clássicos" option, of Shift + right click and of "Mostrar mais opções". Without them the pane has the Windows 11 menu, like the file list
// (measured in December 2026, docs/fidelity/context-menu-matrix.md): modernEntries().
//
// The module has no dependency on the tree: `windowsRows()` is the measured table as is, `entries()` is what this app shows
// (rows it cannot perform are left out, and `omitted()` says which and why), `buildMenu()` makes the styled QMenu and reports the
// clicked command through a callback. explorerstyle_nav.cpp supplies the context of a node and executes the commands.
#pragma once
#include <QList>
#include <QString>
#include <functional>

class QMenu;
class QWidget;

namespace PCManFM {
namespace ExplorerNavMenu {

// Node types of the Windows navigation pane (REPORT §3.3 headings).
enum class Kind {
    Home,            // Home
    Gallery,         // Gallery (the app has no such node; the table is kept for completeness and tested)
    PinnedFolder,    // folder pinned to Quick access (system folders, Desktop, bookmarks)
    FrequentFolder,  // frequent folder, not pinned (the app keeps no frequent list: no node reaches this table)
    TreeFolder,      // ordinary folder in a tree (hasChildren selects the "Usuários" table, otherwise the "OEM" one)
    UserFolder,      // user folder (personal folder under This PC)
    Computer,        // This PC
    LocalDrive,      // unidade local (C:)
    OpticalDrive,    // unidade de CD
    NetworkDrive,    // unidade de rede mapeada / compartilhamento montado
    Network,         // Network
    Trash,           // Recycle Bin
    LibraryRoot,     // Bibliotecas (no node in the app)
    Library,         // uma biblioteca (no node in the app)
    Background       // empty area of the sidebar
};

// A command of the menu. `Sep` is the separator marker of the tables.
enum class Cmd {
    Sep, Expand, NewProcess, NewTab, NewWindow, PinCurrent, Pin, RemoveFrequent, Terminal, PowerShell, Defender, BitLocker,
    Grant, RestoreVersions, IncludeLibrary, PinToStart, CopyPath, SendTo, Cut, Copy, Delete, Rename, New, Properties, Format,
    Eject, Disconnect, Manage, MapDrive, DisconnectDrive, AddNetworkPlace, EmptyTrash, RestoreLibraries, HideFromNav,
    ShowLibraries, ExpandAll, ExpandToCurrent,
    Mount,          // NOT a Windows row: Windows mounts every volume by itself. Kept for an unmounted volume (the old libfm "Montar")
    NewFolder       // the one entry of the "Novo" submenu (not a row of the tables)
};

// What the menu needs to know about the node. Defaults describe a plain, non-expandable node with nothing available.
struct Context {
    Kind kind = Kind::TreeFolder;
    bool shift = false;
    bool hasChildren = false;      // the node has children in the tree: Expandir/Recolher is enabled and the default (bold) row
    bool expanded = false;         // "Recolher" instead of "Expandir"
    bool pinned = false;           // the folder is already in the Quick access: "Unpin from Quick access"
    bool openable = true;          // has a location to open in a new tab/window (an unmounted volume has none)
    bool native = false;           // a local folder: Copy, Copy as path, Terminal, Send to, New, Properties
    bool pinnable = false;         // can enter the Quick access (a local folder)
    bool currentFolderPinnable = false;   // Home: "Fixar pasta atual em Acesso rápido" needs a local current folder
    bool terminalConfigured = false;
    bool trashEmpty = true;        // Esvaziar Recycle Bin stays in the menu, greyed (Windows greys it for an empty bin)
    bool unmounted = false;        // a volume that is not mounted: nothing to open, "Montar" is offered
    bool removable = false;        // a removable drive that is not optical (unmeasured on Windows: the local-drive table plus Ejetar)
    bool canEject = false;
    bool canDisconnect = false;
    bool volumeLabel = false;      // a disk volume with a block device: "Renomear" is in the menu ...
    bool canRename = false;        // ... enabled when the label can be changed (ExplorerVolume::canRename)
    bool canFormat = false;        // the system's disk tool can be opened on it (ExplorerVolume::canFormat)
    bool library = false;          // the row of a library: "Renomear" changes the name ExplorerQt shows, never the folder (explorerlibraryrename.h)
    bool expandAllChecked = false;       // background menu marks
    bool expandToCurrentChecked = true;
};

// One row of what the app shows.
struct Entry {
    Cmd cmd = Cmd::Sep;
    QString text;                  // pt-BR with the Windows access key marked by '&'
    bool enabled = true;
    bool bold = false;             // the default verb
    bool checkable = false, checked = false;
    bool submenu = false;          // ▸
    bool isSeparator() const { return cmd == Cmd::Sep; }
};

// A row of the Windows table the app does not show.
struct Omitted { Cmd cmd; QString label; QString reason; };

// The measured table of Windows for the node (separators included), before any omission.
QList<Cmd> windowsRows(const Context& ctx);
// Windows text of a command given the state (Expandir/Recolher, Fixar/Desafixar ...), access key marked by '&'.
QString windowsText(Cmd cmd, const Context& ctx);
// null when the app shows the command for this node; otherwise why it does not.
const char* omissionReason(Cmd cmd, const Context& ctx);
// The table after the omissions: no leading/trailing/double separators.
QList<Entry> entries(const Context& ctx);
// The rows of the Windows 11 menu of the node (without the icon row and "Mostrar mais opções"), after the omissions.
QList<Entry> modernEntries(const Context& ctx);
// The commands of its icon row: Cut, Copy, Rename, Delete, only those that apply.
QList<Cmd> modernIconRow(const Context& ctx);
// Rows of the Windows table the app leaves out for this node, with the reason.
QList<Omitted> omitted(const Context& ctx);
// Plain text (no access key) of a Windows row, for tables and tests.
QString plain(const QString& text);
// Windows height of a menu of the given rows (REPORT §3.1: 24 px rows, 7 px separators, +10 for border and padding).
int windowsHeight(const QList<Cmd>& rows);

// One access key ('&' before a letter) per row of a menu. The first row with a letter keeps it; a later row that repeats it moves its '&' to
// another letter of its own text (word starts first, avoiding the keys the rows after it keep), or loses it when no letter is free. Also applied to
// a QMenu and its submenus, for the menus of the app that are not these tables (This PC).
void uniqueAccessKeys(const QList<QString*>& texts);
void uniqueAccessKeys(QMenu* menu);

struct Hooks {
    std::function<void(Cmd)> run;                         // called when a row is triggered
    std::function<QMenu*(QMenu* parent)> sendTo;          // builds "Enviar para ▸"; null result drops the row
};
// Builds the popup in the look the user chose (Shift + right click: always the classic one). The caller pops it up. `parent` owns it
// (WA_DeleteOnClose is the caller's choice).
QMenu* buildMenu(const Context& ctx, const Hooks& hooks, QWidget* parent);
QMenu* buildMenu(const Context& ctx, const Hooks& hooks, QWidget* parent, bool classic);

}  // namespace ExplorerNavMenu
}  // namespace PCManFM
