// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "exploreranimation.h"
#include "explorerchrome.h"
#include <QHash>
#include <QPointer>
#include "explorernavmenu.h"
#include "explorercleanicon.h"
#include "explorercontextmenu.h"
#include "explorericons.h"
#include <QAction>
#include <QCoreApplication>
#include <QFont>
#include <QMenu>
#include <QPointer>
#include <QSet>
#include <algorithm>

namespace PCManFM {
namespace ExplorerNavMenu {
namespace {

QString tr(const char* s) { return QCoreApplication::translate("PCManFM::ExplorerNavMenu", s); }

using C = Cmd;

// ---- the measured tables (REPORT §3.3, dark, opening "b"; light has the same text and order) ---------------------------------
// Rows the Windows menu shows only intermittently (Defender) are part of the table; the app omits them anyway.
const QList<Cmd> kHome{C::Expand, C::Sep, C::NewTab, C::NewWindow, C::PinCurrent, C::PinToStart};
const QList<Cmd> kHomeShift{C::Expand, C::Sep, C::NewProcess, C::NewTab, C::NewWindow, C::PinCurrent, C::PinToStart};
const QList<Cmd> kGallery{C::Expand, C::Sep, C::NewTab, C::NewWindow, C::Pin, C::PinToStart, C::Sep, C::Grant};
const QList<Cmd> kGalleryShift{C::Expand, C::Sep, C::NewProcess, C::NewTab, C::NewWindow, C::Pin, C::PinToStart, C::Sep, C::Grant};
const QList<Cmd> kPinned{C::Expand, C::Sep, C::Pin, C::NewTab, C::NewWindow, C::Terminal, C::Sep, C::Grant, C::RestoreVersions,
                         C::IncludeLibrary, C::PinToStart, C::CopyPath, C::Sep, C::SendTo, C::Sep, C::Copy, C::Sep, C::New, C::Sep, C::Properties};
const QList<Cmd> kPinnedShift{C::Expand, C::Sep, C::NewProcess, C::NewTab, C::NewWindow, C::Terminal, C::PowerShell, C::Defender, C::Sep,
                              C::Pin, C::Grant, C::RestoreVersions, C::IncludeLibrary, C::PinToStart, C::CopyPath, C::Sep, C::SendTo,
                              C::Sep, C::Copy, C::Sep, C::New, C::Sep, C::Properties};
const QList<Cmd> kFrequent{C::Expand, C::Sep, C::RemoveFrequent, C::NewTab, C::NewWindow, C::Pin, C::Terminal, C::Sep, C::Grant,
                           C::RestoreVersions, C::IncludeLibrary, C::PinToStart, C::CopyPath, C::Sep, C::SendTo, C::Sep, C::Copy, C::Sep,
                           C::New, C::Sep, C::Properties};
const QList<Cmd> kFrequentShift{C::Expand, C::Sep, C::NewProcess, C::NewTab, C::NewWindow, C::Pin, C::Terminal, C::PowerShell, C::Sep,
                                C::RemoveFrequent, C::Grant, C::RestoreVersions, C::IncludeLibrary, C::PinToStart, C::CopyPath, C::Sep,
                                C::SendTo, C::Sep, C::Copy, C::Sep, C::New, C::Sep, C::Properties};
// "Usuários": a folder with subfolders
const QList<Cmd> kTreeWithChildren{C::Expand, C::Sep, C::Terminal, C::Defender, C::Sep, C::NewTab, C::NewWindow, C::Pin, C::Grant,
                                   C::RestoreVersions, C::IncludeLibrary, C::PinToStart, C::CopyPath, C::Sep, C::SendTo, C::Sep, C::Cut,
                                   C::Copy, C::Sep, C::Delete, C::Sep, C::New, C::Sep, C::Properties};
// "OEM": a folder without subfolders
const QList<Cmd> kTreeLeaf{C::Expand, C::Sep, C::NewTab, C::NewWindow, C::Pin, C::Terminal, C::Sep, C::Grant, C::RestoreVersions,
                           C::IncludeLibrary, C::PinToStart, C::CopyPath, C::Sep, C::SendTo, C::Sep, C::Cut, C::Copy, C::Sep, C::Delete,
                           C::Rename, C::Sep, C::New, C::Sep, C::Properties};
const QList<Cmd> kUser{C::Expand, C::Sep, C::Terminal, C::Defender, C::Sep, C::NewTab, C::NewWindow, C::Pin, C::Grant, C::RestoreVersions,
                       C::IncludeLibrary, C::PinToStart, C::CopyPath, C::Sep, C::SendTo, C::Sep, C::Copy, C::Sep, C::Delete, C::Sep, C::New};
const QList<Cmd> kComputer{C::Expand, C::Sep, C::Manage, C::PinToStart, C::MapDrive, C::NewTab, C::NewWindow, C::Pin, C::DisconnectDrive,
                           C::Sep, C::AddNetworkPlace, C::Sep, C::Delete, C::Rename, C::Sep, C::Properties};
const QList<Cmd> kComputerShift{C::Expand, C::Sep, C::Manage, C::PinToStart, C::MapDrive, C::NewProcess, C::NewTab, C::NewWindow, C::Pin,
                                C::DisconnectDrive, C::Sep, C::AddNetworkPlace, C::Sep, C::Delete, C::Rename, C::Sep, C::Properties};
const QList<Cmd> kLocal{C::Expand, C::Sep, C::BitLocker, C::Pin, C::Defender, C::Sep, C::NewTab, C::NewWindow, C::Grant, C::RestoreVersions,
                        C::PinToStart, C::Format, C::Sep, C::Terminal, C::Sep, C::Copy, C::Sep, C::Rename, C::Sep, C::New, C::Sep, C::Properties};
const QList<Cmd> kLocalShift{C::Expand, C::Sep, C::BitLocker, C::Pin, C::PowerShell, C::Defender, C::Sep, C::NewProcess, C::NewTab,
                             C::NewWindow, C::Grant, C::RestoreVersions, C::PinToStart, C::Format, C::Sep, C::Terminal, C::Sep, C::Copy,
                             C::Sep, C::Rename, C::Sep, C::New, C::Sep, C::Properties};
const QList<Cmd> kOptical{C::Expand, C::Sep, C::Pin, C::Defender, C::Sep, C::NewTab, C::NewWindow, C::Grant, C::PinToStart, C::Eject, C::Sep,
                          C::Terminal, C::Sep, C::Copy, C::Sep, C::Properties};
const QList<Cmd> kOpticalShift{C::Expand, C::Sep, C::Pin, C::PowerShell, C::Sep, C::NewProcess, C::NewTab, C::NewWindow, C::Grant,
                               C::PinToStart, C::Eject, C::Sep, C::Terminal, C::Sep, C::Copy, C::Sep, C::Properties};
const QList<Cmd> kNetDrive{C::Expand, C::Sep, C::Pin, C::RestoreVersions, C::NewTab, C::NewWindow, C::PinToStart, C::Disconnect, C::Sep,
                           C::Terminal, C::Sep, C::Copy, C::Sep, C::Rename, C::Sep, C::New, C::Sep, C::Properties};
const QList<Cmd> kNetDriveShift{C::Expand, C::Sep, C::Pin, C::PowerShell, C::Defender, C::RestoreVersions, C::NewProcess, C::NewTab,
                                C::NewWindow, C::PinToStart, C::Disconnect, C::Sep, C::Terminal, C::Sep, C::Copy, C::Sep, C::Rename, C::Sep,
                                C::New, C::Sep, C::Properties};
const QList<Cmd> kNetwork{C::Expand, C::Sep, C::NewTab, C::NewWindow, C::Pin, C::PinToStart, C::MapDrive, C::DisconnectDrive, C::Sep,
                          C::Delete, C::Sep, C::Properties};
const QList<Cmd> kNetworkShift{C::Expand, C::Sep, C::NewProcess, C::NewTab, C::NewWindow, C::Pin, C::PinToStart, C::MapDrive,
                               C::DisconnectDrive, C::Sep, C::Delete, C::Sep, C::Properties};
const QList<Cmd> kTrash{C::Expand, C::Sep, C::NewTab, C::NewWindow, C::Pin, C::EmptyTrash, C::PinToStart, C::Sep, C::Rename, C::Sep, C::Properties};
const QList<Cmd> kLibraryRoot{C::Expand, C::Sep, C::RestoreLibraries, C::Sep, C::PinToStart, C::Sep, C::NewTab, C::NewWindow, C::Pin, C::Sep,
                              C::Copy, C::Sep, C::New};
const QList<Cmd> kLibrary{C::Expand, C::Sep, C::NewTab, C::NewWindow, C::Pin, C::Sep, C::Grant, C::HideFromNav, C::PinToStart, C::Sep,
                          C::SendTo, C::Sep, C::Copy, C::Sep, C::Delete, C::Rename, C::Sep, C::New, C::Sep, C::Properties};
const QList<Cmd> kBackground{C::ShowLibraries, C::ExpandAll, C::ExpandToCurrent};

const QList<Cmd>& table(const Context& c) {
    switch(c.kind) {
    case Kind::Home: return c.shift ? kHomeShift : kHome;
    case Kind::Gallery: return c.shift ? kGalleryShift : kGallery;
    case Kind::PinnedFolder: return c.shift ? kPinnedShift : kPinned;
    case Kind::FrequentFolder: return c.shift ? kFrequentShift : kFrequent;
    case Kind::TreeFolder: return c.hasChildren ? kTreeWithChildren : kTreeLeaf;        // Shift: not captured, same table
    case Kind::UserFolder: return kUser;                                                 // Shift: not captured
    case Kind::Computer: return c.shift ? kComputerShift : kComputer;
    case Kind::LocalDrive: return c.shift ? kLocalShift : kLocal;
    case Kind::OpticalDrive: return c.shift ? kOpticalShift : kOptical;
    case Kind::NetworkDrive: return c.shift ? kNetDriveShift : kNetDrive;
    case Kind::Network: return c.shift ? kNetworkShift : kNetwork;
    case Kind::Trash: return kTrash;                                                     // Shift: not captured
    case Kind::LibraryRoot: return kLibraryRoot;
    case Kind::Library: return kLibrary;
    case Kind::Background: return kBackground;
    }
    return kBackground;
}

bool isSystemNode(Kind k) {
    return k == Kind::Computer || k == Kind::Network || k == Kind::Trash || k == Kind::LocalDrive || k == Kind::OpticalDrive ||
           k == Kind::NetworkDrive || k == Kind::Gallery || k == Kind::Library || k == Kind::LibraryRoot;
}

}  // namespace

QString plain(const QString& text) {
    QString t = text;
    t.replace(QLatin1String("&&"), QLatin1String("\x01"));
    t.remove(QLatin1Char('&'));
    t.replace(QLatin1Char('\x01'), QLatin1Char('&'));
    return t;
}

QList<Cmd> windowsRows(const Context& ctx) {
    QList<Cmd> rows = table(ctx);
    // Unmeasured: a removable (non optical) drive. The local-drive table plus the Ejetar row Windows shows for every removable drive,
    // in the place it has in the CD table (after "Fixar em Iniciar"). Formatar stays above it as in the local table.
    if(ctx.kind == Kind::LocalDrive && ctx.removable) {
        const int at = int(rows.indexOf(C::Format));
        if(at >= 0) rows.insert(at + 1, C::Eject);
    }
    // Not a Windows row (its Quick access renames nothing): a library's shown name is the user's to change. In the place of the tree folders'.
    if(ctx.library) {
        const int at = int(rows.indexOf(C::Copy));
        if(at >= 0) rows.insert(at + 1, C::Rename);
    }
    return rows;
}

int windowsHeight(const QList<Cmd>& rows) {
    int n = 0, seps = 0;
    for(Cmd c : rows) (c == C::Sep ? seps : n)++;
    return 24 * n + 7 * seps + 10;
}

QString windowsText(Cmd cmd, const Context& ctx) {
    switch(cmd) {
    case C::Sep: return {};
    case C::Expand: return ctx.expanded ? tr("Recol&her") : tr("Expan&dir");
    case C::NewProcess: return tr("Abrir em novo &processo");
    case C::NewTab: return tr("Abrir em nova &guia");
    case C::NewWindow: return tr("Abrir em nova jan&ela");
    case C::PinCurrent: return tr("Fixar pasta atual em Acesso rápido");
    case C::Pin:
        if(ctx.pinned) return tr("Desafixar do &Acesso rápido");
        // REPORT §3.3: drives (C:, CD under the PC and at the root, network drive; also with Shift) show it without an access key [-]
        if(ctx.kind == Kind::LocalDrive || ctx.kind == Kind::OpticalDrive || ctx.kind == Kind::NetworkDrive) return tr("Fixar no Acesso rápido");
        return tr("Fixar no &Acesso rápido");
    case C::RemoveFrequent: return tr("Remo&ver do Acesso rápido");
    case C::Terminal: return tr("Abrir no &Terminal");
    case C::PowerShell: return tr("Abrir janela do Power&Shell aqui");
    case C::Defender: return tr("Verificar com o Microsoft Defender...");
    case C::BitLocker: return tr("Ligar BitLoc&ker");
    case C::Grant: return tr("&Conceder acesso a");
    case C::RestoreVersions: return tr("Resta&urar versões anteriores");
    case C::IncludeLibrary: return tr("&Incluir na biblioteca");
    case C::PinToStart: return tr("&Fixar em Iniciar");
    case C::CopyPath: return tr("Cop&iar como caminho");
    case C::SendTo: return tr("E&nviar para");
    case C::Cut: return tr("Rec&ortar");
    case C::Copy: return tr("&Copiar");
    case C::Delete: return tr("E&xcluir");
    case C::Rename: return tr("&Renomear");
    case C::New: return tr("No&vo");
    case C::Properties: return tr("&Propriedades");
    case C::Format: return tr("Forma&tar...");
    case C::Eject: return tr("&Ejetar");
    case C::Disconnect: return tr("&Desconectar-se");
    case C::Manage: return tr("&Gerenciar");
    case C::MapDrive: return tr("Mapear u&nidade de rede...");
    case C::DisconnectDrive: return tr("Des&conectar unidade de rede...");
    case C::AddNetworkPlace: return tr("Adicionar u&m local de rede");
    case C::EmptyTrash: return tr("E&svaziar Lixeira");
    case C::RestoreLibraries: return tr("&Restaurar bibliotecas padrão");
    case C::HideFromNav: return tr("Não mostrar no painel de navegação");
    case C::ShowLibraries: return tr("Mostrar &bibliotecas");
    case C::ExpandAll: return tr("Expandir tod&as as pastas");
    case C::ExpandToCurrent: return tr("Expandir para pasta at&ual");
    case C::NewFolder: return tr("&Pasta");
    case C::Mount: return tr("&Montar");
    }
    return {};
}

// Developer documentation, never shown to the user: why a row of the measured Windows table is absent from the app's menu (the tests and the
// fidelity tables list them). Deliberately not translated; the row LABELS next to them (windowsText) are.
const char* omissionReason(Cmd cmd, const Context& c) {
    switch(cmd) {
    case C::Sep: return nullptr;
    case C::Expand: return nullptr;
    case C::NewProcess: return "the app is single-instance (D-Bus): another process would only forward the request to the window that already exists";
    case C::PowerShell: return "PowerShell is a Windows thing; the app's real equivalent is \"Abrir no Terminal\" (Open in Terminal)";
    case C::Defender: return "Windows antivirus";
    case C::BitLocker: return "Windows disk encryption";
    case C::Grant: return "Windows file sharing";
    case C::RestoreVersions: return "Windows VSS/file history";
    case C::IncludeLibrary: return "Windows libraries";
    case C::PinToStart: return "Windows Start menu";
    case C::Format: return c.canFormat ? nullptr : "no disk tool installed, or the volume belongs to the system (root, boot, fstab)";
    case C::Manage: return "Windows management console";
    case C::MapDrive: return "drive letters do not exist on Linux";
    case C::DisconnectDrive: return "drive letters do not exist on Linux (a mounted share has \"Desconectar-se\", Disconnect)";
    case C::RestoreLibraries: case C::HideFromNav: case C::ShowLibraries: return "the app has no libraries";
    case C::RemoveFrequent: return "the app keeps no list of frequent folders";
    case C::NewTab: case C::NewWindow: return c.openable ? nullptr : "volume without a mount: there is no place to open (clicking the item mounts it)";
    case C::PinCurrent: return c.currentFolderPinnable ? nullptr : "the current folder is not a local folder";
    case C::Pin: return c.pinnable ? nullptr : "only local folders go into Quick access (bookmarks); virtual places and volumes without a mount do not";
    case C::Terminal: return !c.native ? "the Terminal only opens in a local folder" : (!c.terminalConfigured ? "no terminal command configured" : nullptr);
    case C::CopyPath: return c.native ? nullptr : "the path only exists for local folders";
    case C::SendTo: return c.native ? nullptr : "Send to only applies to local folders";
    case C::Copy: return c.native ? nullptr : "only local folders go to the clipboard";
    case C::Cut: return c.native && c.kind == Kind::TreeFolder ? nullptr : "moving the personal/system folder from the sidebar is not offered";
    case C::Delete: return c.native && c.kind == Kind::TreeFolder ? nullptr
                          : (c.kind == Kind::UserFolder ? "the personal folder is protected" : "system object (This PC, Network, drive, library): not deleted from here");
    case C::Rename: return c.library || (c.native && c.kind == Kind::TreeFolder) || (c.kind == Kind::LocalDrive && c.volumeLabel) ? nullptr
                          : (isSystemNode(c.kind) ? "name of a system object (computer, drive, Recycle Bin, Network): not renamed from here" : "a pinned folder is not renamed from the sidebar");
    case C::New: return c.native ? nullptr : "New > Folder only applies to local folders";
    case C::Properties: return c.native && c.kind != Kind::UserFolder ? nullptr
                              : (c.kind == Kind::UserFolder ? "Windows does not offer Properties in this menu" : "virtual places have no properties window");
    case C::Eject: return c.canEject ? nullptr : "this drive is not removable";
    case C::Disconnect: return c.canDisconnect ? nullptr : "there is no mount to disconnect";
    case C::AddNetworkPlace: return nullptr;   // Connect to server (the app's own dialog)
    case C::EmptyTrash: return nullptr;        // shown greyed while the bin is empty
    case C::ExpandAll: case C::ExpandToCurrent: case C::NewFolder: case C::Mount: return nullptr;
    }
    return nullptr;
}

namespace {

QList<Entry> normalised(QList<Entry> in) {
    QList<Entry> out;
    for(const Entry& e : in) {
        if(e.isSeparator() && (out.isEmpty() || out.last().isSeparator())) continue;
        out << e;
    }
    while(!out.isEmpty() && out.last().isSeparator()) out.removeLast();
    return out;
}

Entry entryFor(Cmd cmd, const Context& c) {
    Entry e;
    e.cmd = cmd;
    e.text = windowsText(cmd, c);
    switch(cmd) {
    case C::Expand: e.enabled = c.hasChildren; e.bold = c.hasChildren; break;
    case C::Rename: if(c.kind == Kind::LocalDrive) e.enabled = c.canRename; break;
    case C::EmptyTrash: e.enabled = !c.trashEmpty; break;
    case C::SendTo: case C::New: e.submenu = true; break;
    case C::ExpandAll: e.checkable = true; e.checked = c.expandAllChecked; break;
    case C::ExpandToCurrent: e.checkable = true; e.checked = c.expandToCurrentChecked; break;
    default: break;
    }
    return e;
}

// The access key ('&' before a letter) of a text and its position; -1 when there is none ("&&" is a literal ampersand).
int markOf(const QString& t) {
    for(int i = 0; i + 1 < t.size(); ++i) {
        if(t.at(i) != QLatin1Char('&')) continue;
        if(t.at(i + 1) == QLatin1Char('&')) { ++i; continue; }
        return i;
    }
    return -1;
}
QChar letterOf(QChar c) {     // the key a keyboard types: case and accent folded ("Ç" is C)
    const QChar f = QString(c).normalized(QString::NormalizationForm_D).at(0).toLower();
    return f >= QLatin1Char('a') && f <= QLatin1Char('z') ? f : QChar();
}

}  // namespace

// One access key per row of a menu. The measured Windows tables repeat a letter in some menus ("Abrir em nova jan&ela" and "&Ejetar" in the
// drive menus, "Expan&dir"/"&Desconectar-se"; in English "Open in new &tab"/"Open in &Terminal"...): Alt+key would reach the first row only. The
// first row keeps its key; a later row with a taken key moves the '&' to another letter of its own text, preferring the start of a word and
// avoiding the keys the rows after it keep. The Windows tables themselves (windowsText) are not touched, so the measured keys stay testable.
void uniqueAccessKeys(const QList<QString*>& rows) {
    QSet<QChar> taken;
    for(int r = 0; r < rows.size(); ++r) {
        QString& text = *rows[r];
        const int mark = markOf(text);
        if(mark < 0) continue;
        const QChar key = letterOf(text.at(mark + 1));
        if(!key.isNull() && !taken.contains(key)) { taken.insert(key); continue; }
        QSet<QChar> later;
        for(int n = r + 1; n < rows.size(); ++n) {
            const int m = markOf(*rows[n]);
            if(m >= 0) later.insert(letterOf(rows[n]->at(m + 1)));
        }
        QString plainText = text; plainText.remove(mark, 1);
        int pick = -1;
        for(const bool avoidLater : {true, false}) {
            for(const bool wordStart : {true, false}) {
                for(int i = 0; i < plainText.size() && pick < 0; ++i) {
                    const QChar l = letterOf(plainText.at(i));
                    const bool starts = i == 0 || !plainText.at(i - 1).isLetter();
                    if(l.isNull() || taken.contains(l) || (avoidLater && later.contains(l)) || (wordStart && !starts)) continue;
                    pick = i;
                }
                if(pick >= 0) break;
            }
            if(pick >= 0) break;
        }
        if(pick < 0) { text = plainText; continue; }      // no free letter at all: no access key rather than a repeated one
        taken.insert(letterOf(plainText.at(pick)));
        plainText.insert(pick, QLatin1Char('&'));
        text = plainText;
    }
}

QList<Entry> entries(const Context& ctx) {
    QList<Entry> out;
    for(Cmd cmd : windowsRows(ctx)) {
        if(cmd == C::Sep) { out << Entry(); continue; }
        if(omissionReason(cmd, ctx)) continue;
        out << entryFor(cmd, ctx);
    }
    // Not a Windows row: an unmounted volume (Windows has none) keeps the old "Montar", right under the first group.
    if(ctx.unmounted && (ctx.kind == Kind::LocalDrive || ctx.kind == Kind::OpticalDrive)) {
        const int eject = [&] { for(int i = 0; i < out.size(); ++i) if(out[i].cmd == C::Eject) return i; return -1; }();
        const int sep = [&] { for(int i = 0; i < out.size(); ++i) if(out[i].isSeparator()) return i; return -1; }();
        out.insert(eject >= 0 ? eject : (sep >= 0 ? sep + 1 : out.size()), entryFor(C::Mount, ctx));    // next to Ejetar when there is one
    }
    QList<QString*> texts;
    for(Entry& e : out) if(!e.isSeparator()) texts << &e.text;
    uniqueAccessKeys(texts);
    return normalised(out);
}

QList<Entry> modernEntries(const Context& ctx) {
    if(ctx.kind == Kind::Background) return entries(ctx);
    QList<Cmd> rows;
    if(ctx.hasChildren && ctx.kind != Kind::Home) rows << C::Expand << C::Sep;   // measured: not there (instead of grey) when there is nothing to expand
    if(ctx.unmounted) rows << C::Mount;                                          // not a Windows row, see entries()
    rows << C::NewTab << C::NewWindow;
    switch(ctx.kind) {
    case Kind::Home: rows << C::PinCurrent; break;
    case Kind::Computer: rows << C::AddNetworkPlace << C::Properties; break;
    case Kind::LocalDrive: rows << C::Format << C::Eject << C::Pin << C::New << C::Properties; break;
    case Kind::OpticalDrive: rows << C::Eject << C::Pin << C::Properties; break;
    case Kind::NetworkDrive: rows << C::Disconnect << C::Pin << C::New << C::Properties; break;
    case Kind::Trash: rows << C::EmptyTrash; break;
    case Kind::PinnedFolder: case Kind::FrequentFolder: case Kind::TreeFolder: case Kind::UserFolder:
        rows << C::Pin << C::CopyPath << C::New << C::Properties << C::Sep << C::Terminal; break;
    default: break;
    }
    QList<Entry> out;
    for(Cmd cmd : std::as_const(rows)) {
        if(cmd == C::Sep) { out << Entry(); continue; }
        if(omissionReason(cmd, ctx) || (cmd == C::Eject && !ctx.canEject)) continue;
        Entry e = entryFor(cmd, ctx);
        e.bold = false;   // the Windows 11 list has no bold row
        out << e;
    }
    QList<QString*> texts;
    for(Entry& e : out) if(!e.isSeparator()) texts << &e.text;
    uniqueAccessKeys(texts);
    return normalised(out);
}

QList<Cmd> modernIconRow(const Context& ctx) {
    QList<Cmd> out;
    if(ctx.kind == Kind::Background) return out;
    for(Cmd cmd : {C::Cut, C::Copy, C::Rename, C::Delete}) {
        const QList<Cmd> classic = windowsRows(ctx);   // what the node has at all; the icon row never offers more
        if(classic.contains(cmd) && !omissionReason(cmd, ctx) && entryFor(cmd, ctx).enabled) out << cmd;
    }
    return out;
}

void uniqueAccessKeys(QMenu* menu) {
    if(!menu) return;
    QList<QAction*> acts; QStringList texts;
    for(QAction* a : menu->actions()) if(!a->isSeparator()) { acts << a; texts << a->text(); }
    QList<QString*> ptrs;
    for(QString& t : texts) ptrs << &t;
    uniqueAccessKeys(ptrs);
    for(int i = 0; i < acts.size(); ++i) {
        if(acts[i]->text() != texts[i]) acts[i]->setText(texts[i]);
        if(acts[i]->menu()) uniqueAccessKeys(acts[i]->menu());
    }
}

QList<Omitted> omitted(const Context& ctx) {
    QList<Omitted> out;
    for(Cmd cmd : windowsRows(ctx)) {
        if(cmd == C::Sep) continue;
        if(const char* why = omissionReason(cmd, ctx)) out << Omitted{cmd, plain(windowsText(cmd, ctx)), QString::fromUtf8(why)};
    }
    return out;
}

// The Windows 11 look of a menu that has its rows: icons, the icon row, "Mostrar mais opções" (the classic menu of the same node, at the same point).
static void dressModern(QMenu* menu, const Context& ctx, const Hooks& hooks, QWidget* parent) {
    static const QHash<Cmd, const char*> icons{{C::NewTab, "open-in-new-tab"}, {C::NewWindow, "open-in-new-window"}, {C::PinCurrent, "pin-to-quick-access"}, {C::CopyPath, "copy-as-path"},
                                               {C::New, "new"}, {C::Properties, "properties"}, {C::Terminal, "terminal"}, {C::Eject, "eject"}, {C::EmptyTrash, "recycle-empty"}};
    for(QAction* a : menu->actions()) {
        if(a->isSeparator()) continue;
        const Cmd cmd = Cmd(a->property("explorerNavCmd").toInt());
        const char* icon = cmd == C::Pin ? (ctx.pinned ? "unpin" : "pin-to-quick-access") : icons.value(cmd);
        a->setIcon(icon ? ExplorerContextMenu::modernRowIcon(QString::fromLatin1(icon)) : QIcon());
    }
    QList<ExplorerMenuRowButton> buttons;
    static const QHash<Cmd, std::pair<const char*, const char*>> glyphs{{C::Cut, {"menuCut", "cut"}}, {C::Copy, {"menuCopy", "copy"}}, {C::Rename, {"menuRename", "rename"}}, {C::Delete, {"menuDelete", "delete"}}};
    for(Cmd cmd : modernIconRow(ctx)) {
        auto* a = new QAction(windowsText(cmd, ctx), menu);
        a->setProperty("explorerNavCmd", int(cmd));
        QObject::connect(a, &QAction::triggered, menu, [run = hooks.run, cmd] { if(run) run(cmd); });
        const QString label = plain(windowsText(cmd, ctx));
        buttons << ExplorerMenuRowButton{a, QString::fromLatin1(glyphs.value(cmd).first), QString::fromLatin1(glyphs.value(cmd).second), label, label, cmd != C::Delete};
    }
    if(ctx.kind != Kind::Background) {
        const QPointer<QWidget> owner(parent);
        ExplorerContextMenu::addShowMoreRow(menu, [ctx, hooks, owner](const QPoint& at) {
            if(!owner) return;
            QMenu* classic = buildMenu(ctx, hooks, owner, true);
            classic->setAttribute(Qt::WA_DeleteOnClose);
            classic->popup(at);
        });
    }
    if(!buttons.isEmpty()) explorerInstallMenuIconRow(menu, buttons);
    else ExplorerAnimation::styleContextMenu(menu);
    ExplorerContextMenu::useModernListStyle(menu);
}

QMenu* buildMenu(const Context& ctx, const Hooks& hooks, QWidget* parent) { return buildMenu(ctx, hooks, parent, ctx.shift || ExplorerContextMenu::classicEnabled()); }

QMenu* buildMenu(const Context& ctx, const Hooks& hooks, QWidget* parent, bool classic) {
    auto* menu = new QMenu(parent);
    menu->setProperty("explorerNavMenu", true);
    QList<Entry> rows = classic ? entries(ctx) : modernEntries(ctx);
    QList<QAction*> acts;      // null = separator
    for(const Entry& e : std::as_const(rows)) {
        if(e.isSeparator()) { acts << nullptr; continue; }
        auto* a = new QAction(e.text, menu);
        a->setProperty("explorerNavCmd", int(e.cmd));
        a->setEnabled(e.enabled);
        if(e.bold) { QFont f = a->font(); f.setBold(true); a->setFont(f); }
        if(e.checkable) { a->setCheckable(true); a->setChecked(e.checked); }
        if(e.cmd == C::Terminal) {
            a->setIcon(ExplorerCleanIcon::cleanArt(QStringLiteral("terminal")));      // the `terminal` role of the icon set in use (both themes have it)
        } else if(e.cmd == C::EmptyTrash) {
            a->setIcon(ExplorerIcons::icon(QStringLiteral("trash")));
        }
        if(e.cmd == C::SendTo) {
            QMenu* sub = hooks.sendTo ? hooks.sendTo(menu) : nullptr;
            if(!sub) { delete a; continue; }              // no real target: the row is left out like the other omissions
            a->setMenu(sub);
        } else if(e.cmd == C::New) {
            auto* sub = new QMenu(menu);
            sub->setObjectName(QStringLiteral("explorerNavNewMenu"));
            auto* folder = new QAction(windowsText(C::NewFolder, ctx), sub);
            folder->setProperty("explorerNavCmd", int(C::NewFolder));
            QObject::connect(folder, &QAction::triggered, menu, [run = hooks.run] { if(run) run(C::NewFolder); });
            sub->addAction(folder);
            a->setMenu(sub);
        } else {
            QObject::connect(a, &QAction::triggered, menu, [run = hooks.run, cmd = e.cmd] { if(run) run(cmd); });
        }
        acts << a;
    }
    // separators around a dropped row collapse
    bool pendingSep = false, any = false;
    for(int i = 0; i < acts.size(); ++i) {
        if(!acts[i]) { pendingSep = any; continue; }
        if(pendingSep) menu->addSeparator();
        pendingSep = false; any = true;
        menu->addAction(acts[i]);
    }
    if(!classic) {
        dressModern(menu, ctx, hooks, parent);
        return menu;
    }
    ExplorerContextMenu::applyClassicStyle(menu);
    menu->setProperty("explorerNavMenu", true);   // applyClassicStyle renames the menu; the property is the stable handle
    return menu;
}

}  // namespace ExplorerNavMenu
}  // namespace PCManFM
