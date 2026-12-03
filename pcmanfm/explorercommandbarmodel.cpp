// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorercommandbarmodel.h"

#include <QCoreApplication>

namespace PCManFM {
namespace ExplorerCommandBarModel {

namespace {
constexpr int kLeftMargin = 14;     // Novo starts at x=14 of the bar (VM)
constexpr int kRightMargin = 18;    // Detalhes ends 18 px before the right edge (VM: x 1326 + 96 of 1440)
constexpr int kGapMenus = 4;        // between two buttons with an arrow (Classificar -> Visualizar)
constexpr int kGapButtons = 8;      // between icon buttons and between text buttons
constexpr int kGapDivider = 11;     // across a divider

bool isIconOnly(Id id) { return id >= Id::Cut && id <= Id::Delete; }
}

int measuredWidth(Id id) {
    switch(id) {
    case Id::New: return 91;
    case Id::Cut: case Id::Copy: case Id::Paste: case Id::Rename: case Id::Share: case Id::Delete: return 40;
    case Id::Sort: return 115;
    case Id::View: return 113;
    case Id::Filter: return 89;
    case Id::Collection: return 105;
    case Id::AddPhonePhotos: return 197;
    case Id::EmptyTrash: return 129;
    case Id::RestoreAll: return 179;
    case Id::RestoreSelected: return 217;
    case Id::SetAsBackground: return 194;
    case Id::RotateLeft: return 165;
    case Id::RotateRight: return 149;
    case Id::ExtractAll: return 111;
    case Id::Eject: return kEjectMeasuredWidth + kEjectPaddingLeftAskedByUser;   // VM 79 (eject-commandbar.json) + the 14 px of left padding the user asked for
    case Id::More: return 48;
    case Id::Details: return 96;
    }
    return 0;
}

bool hasMenu(Id id) {
    switch(id) {
    case Id::New: case Id::Sort: case Id::View: case Id::Filter: case Id::Collection: case Id::More: return true;
    default: return false;
    }
}

QString sourceText(Id id) {
    // Words the window already translates keep their context (no new catalogue rows); the new ones live in ExplorerCommandBar.
    const auto main = [](const char* s) { return QCoreApplication::translate("PCManFM::MainWindow", s); };
    switch(id) {
    case Id::New: return main("Novo");
    case Id::Cut: return main("Recortar");
    case Id::Copy: return main("Copiar");
    case Id::Paste: return main("Colar");
    case Id::Rename: return main("Renomear");
    case Id::Share: return main("Compartilhar");
    case Id::Delete: return main("Excluir");
    case Id::Sort: return main("Classificar");
    case Id::View: return main("Visualizar");
    case Id::Details: return main("Detalhes");
    case Id::Filter: return QCoreApplication::translate("PCManFM::ExplorerHomeFilter", "Filtro");
    case Id::Collection: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Coleção");
    case Id::AddPhonePhotos: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Adicionar fotos do telefone");
    case Id::EmptyTrash: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Esvaziar Lixeira");
    case Id::RestoreAll: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Restaurar todos os itens");
    case Id::RestoreSelected: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Restaurar os itens selecionados");
    case Id::SetAsBackground: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Definir como fundo de tela");
    case Id::RotateLeft: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Girar para a esquerda");
    case Id::RotateRight: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Girar para a direita");
    case Id::ExtractAll: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Extrair tudo");
    case Id::Eject: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Ejetar");
    case Id::More: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Mais opções");   // the VM's accessible name; the app shows its own tooltip ("Ver mais")
    }
    return {};
}

int requiredWidth(const QList<Button>& bar) {
    int total = kLeftMargin + kRightMargin;
    for(int i = 0; i < bar.size(); ++i) {
        total += bar[i].width;
        if(i + 1 < bar.size()) {
            const Button& a = bar[i];
            const Button& b = bar[i + 1];
            total += a.dividerAfter ? kGapDivider : ((a.menu && b.menu) ? kGapMenus : kGapButtons);
        }
    }
    return total;
}

namespace {
Button make(const Context& c, Id id, bool enabled) {
    Button b;
    b.id = id;
    b.text = sourceText(id);
    b.menu = hasMenu(id);
    b.enabled = enabled;
    b.width = c.widths[int(id)] > 0 ? c.widths[int(id)] : measuredWidth(id);
    return b;
}
}

Layout layout(const Context& c) {
    Layout out;
    const bool some = c.selected > 0;
    const bool fileFolder = c.place == Place::Folder || c.place == Place::DriveRoot;

    bool newOn = fileFolder, cut = false, copy = false, paste = false, rename = false, share = false, del = false, sort = true;
    switch(c.place) {
    case Place::Folder:
    case Place::DriveRoot:
        cut = copy = del = some;
        paste = c.pasteable;
        rename = some && c.canRename;
        share = some && !c.hasFolder;
        break;
    case Place::Home:                       // nothing is enabled, not even with a selection; Classificar is dimmed too
        sort = false;
        break;
    case Place::Gallery:
        cut = copy = share = del = some;
        sort = false;
        break;
    case Place::Computer:                   // Copiar (and Renomear for a drive that has a label to set) with a drive selected
        copy = some;
        rename = some && c.canRename;
        break;
    case Place::Network:                    // measured empty only: with items the matrix is silent
        out.measured = !some;
        copy = rename = false;
        break;
    case Place::Trash:
        if(!c.trashEmpty) { cut = del = share = some; }   // Copiar stays dimmed: items of the bin are not copied
        break;
    }

    out.bar << make(c, Id::New, newOn)
            << make(c, Id::Cut, cut) << make(c, Id::Copy, copy) << make(c, Id::Paste, paste) << make(c, Id::Rename, rename)
            << make(c, Id::Share, share) << make(c, Id::Delete, del)
            << make(c, Id::Sort, sort) << make(c, Id::View, true);

    // after View: the group that belongs to the place, then (after a divider) the group that belongs to the selection
    QList<Button> selectionGroup;
    QList<Button> menuOnly;   // never on the bar: Girar para a direita (the VM keeps it in "···" almost always)
    switch(c.place) {
    case Place::Home: out.bar << make(c, Id::Filter, true); break;
    case Place::Gallery:
        out.bar << make(c, Id::Collection, true);
        if(!some) out.bar << make(c, Id::AddPhonePhotos, true);
        break;
    case Place::Trash:
        if(!c.trashEmpty) {
            selectionGroup << make(c, Id::EmptyTrash, true) << make(c, Id::RestoreAll, true);
            if(some) selectionGroup << make(c, Id::RestoreSelected, true);
        }
        break;
    default: break;
    }
    if(c.allImages && (fileFolder || c.place == Place::Gallery)) {
        selectionGroup << make(c, Id::SetAsBackground, true) << make(c, Id::RotateLeft, true);
        menuOnly << make(c, Id::RotateRight, true);
    }
    if(c.singleArchive && fileFolder) selectionGroup << make(c, Id::ExtractAll, true);
    // Ejetar (wave 35, VM): in Este Computador with EXACTLY ONE ejectable drive selected, and in the ROOT of an ejectable drive with nothing selected; never
    // elsewhere (not for two drives, not with an item selected in the root, not in a sub-folder, not for the system disk or a network drive). Always enabled.
    const bool eject = c.ejectable && ((c.place == Place::Computer && c.drivesSelected == 1 && c.selected == 1)
                                       || (fileFolder && c.atMediaRoot && c.selected == 0));
    if(eject) selectionGroup << make(c, Id::Eject, true);
    out.optimizeFormat = eject && c.removableDisk;
    out.bar << selectionGroup << make(c, Id::More, true) << make(c, Id::Details, true);

    // Dividers (VM): after Novo; after the last of Recortar..Excluir when something follows but "···"; after the place group when the selection group follows; before Detalhes.
    const auto isSelectionExtra = [&](Id id) { for(const Button& g : selectionGroup) if(g.id == id) return true; return false; };
    const auto settleDividers = [&] {
        for(int i = 0; i < out.bar.size(); ++i) {
            Button& b = out.bar[i];
            const Id next = i + 1 < out.bar.size() ? out.bar[i + 1].id : Id::Details;
            b.dividerAfter = b.id == Id::New || b.id == Id::More || b.id == Id::Eject
                || (isIconOnly(b.id) && !isIconOnly(next) && next != Id::More && next != Id::Details)
                || (!isIconOnly(b.id) && b.id != Id::Details && isSelectionExtra(next) && !isSelectionExtra(b.id));
        }
    };
    settleDividers();

    // Narrow: the measured order of retreat.
    const auto fits = [&] { settleDividers(); return c.width <= 0 || requiredWidth(out.bar) <= c.width; };
    const auto move = [&](Id id) {
        for(int i = 0; i < out.bar.size(); ++i) {
            if(out.bar[i].id != id) continue;
            out.overflow << out.bar.takeAt(i);
            return;
        }
    };
    if(!fits()) for(const Button& b : selectionGroup) move(b.id);   // 1. what follows the divider (Girar, Definir, Extrair, Esvaziar, Restaurar...)
    if(!fits()) { out.viewAsSubmenu = true; move(Id::View); }   // 2. Visualizar (VM, wave 35: at 800 px), then Classificar (at 640 px) become submenus of "···"
    if(!fits()) { out.sortAsSubmenu = true; move(Id::Sort); }
    if(!fits()) move(Id::Delete);                         // 3. Excluir (VM, wave 35: at 560 px), then Compartilhar (at 480 px)
    if(!fits()) move(Id::Share);
    for(const Button& b : menuOnly) out.overflow << b;   // Girar para a direita: always in the menu, after whatever else was left out
    settleDividers();
    return out;
}

}  // namespace ExplorerCommandBarModel
}  // namespace PCManFM
