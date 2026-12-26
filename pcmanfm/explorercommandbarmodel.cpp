// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorercommandbarmodel.h"

#include <QCoreApplication>
#include <QRegularExpression>

namespace PCManFM {
namespace ExplorerCommandBarModel {

namespace {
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
    case Id::Mount: return 88;
    case Id::Eject: return kEjectMeasuredWidth + kEjectPaddingLeftAskedByUser;   // VM 79 (eject-commandbar.json) + the 14 px of left padding the user asked for
    case Id::More: return 48;
    case Id::Details: return 96;
    }
    return 0;
}

bool showsMeasuredText(Id id) {
    const char* measured = nullptr;
    switch(id) {
    case Id::New: measured = "Novo"; break;
    case Id::Sort: measured = "Classificar"; break;
    case Id::View: measured = "Visualizar"; break;
    case Id::Details: measured = "Detalhes"; break;
    case Id::EmptyTrash: measured = "Esvaziar Lixeira"; break;
    case Id::RestoreAll: measured = "Restaurar todos os itens"; break;
    case Id::RestoreSelected: measured = "Restaurar os itens selecionados"; break;
    case Id::SetAsBackground: measured = "Definir como fundo de tela"; break;
    case Id::RotateLeft: measured = "Girar para a esquerda"; break;
    case Id::RotateRight: measured = "Girar para a direita"; break;
    case Id::ExtractAll: measured = "Extrair tudo"; break;
    case Id::Mount: measured = "Montar"; break;
    case Id::Eject: measured = "Ejetar"; break;
    default: return false;
    }
    return sourceText(id) == QLatin1String(measured);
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
    case Id::Mount: {   // the word of the context menu, without its access key ("&Montar", or "(&M)" after the word)
        static const QRegularExpression key(QStringLiteral("\\s*\\(&.\\)"));
        return QCoreApplication::translate("QObject", "&Montar").remove(key).remove(QLatin1Char('&'));
    }
    case Id::Eject: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Ejetar");
    case Id::More: return QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Mais opções");   // the VM's accessible name; the app shows its own tooltip ("Ver mais")
    }
    return {};
}

bool isContextual(Id id) {
    switch(id) {
    case Id::EmptyTrash: case Id::RestoreAll: case Id::RestoreSelected: case Id::SetAsBackground: case Id::RotateLeft: case Id::RotateRight:
    case Id::ExtractAll: case Id::Mount: case Id::Eject: return true;
    default: return false;
    }
}

int requiredWidth(const QList<Button>& bar, const Metrics& m) {
    int total = m.left + m.right;
    for(int i = 0; i < bar.size(); ++i) {
        total += bar[i].width;
        if(i + 1 < bar.size()) {
            const Button& a = bar[i];
            const Button& b = bar[i + 1];
            if(b.id == Id::More && m.beforeMore >= 0) total += m.beforeMore;
            else if(a.id == Id::More) total += m.afterMore;
            else total += a.dividerAfter ? m.divider : ((a.menu && b.menu) ? m.menus : m.buttons);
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
    case Place::Home:                       // nothing is enabled, not even with a selection; Sort is dimmed too
        sort = false;
        break;
    case Place::Gallery:
        cut = copy = share = del = some;
        sort = false;
        break;
    case Place::Computer:                   // Copy (and Rename for a drive that has a label to set) with a drive selected
        copy = some;
        rename = some && c.canRename;
        break;
    case Place::Network:                    // measured empty only: with items the matrix is silent
        out.measured = !some;
        copy = rename = false;
        break;
    case Place::Trash:
        if(!c.trashEmpty) { cut = del = share = some; }   // Copy stays dimmed: items of the bin are not copied
        break;
    }

    out.bar << make(c, Id::New, newOn)
            << make(c, Id::Cut, cut) << make(c, Id::Copy, copy) << make(c, Id::Paste, paste) << make(c, Id::Rename, rename)
            << make(c, Id::Share, share) << make(c, Id::Delete, del)
            << make(c, Id::Sort, sort) << make(c, Id::View, true);

    // after View: the group that belongs to the place, then (after a divider) the group that belongs to the selection
    QList<Button> selectionGroup;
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
        selectionGroup << make(c, Id::SetAsBackground, true);
        if(c.rotatable) selectionGroup << make(c, Id::RotateLeft, true) << make(c, Id::RotateRight, true);
    }
    if(c.allArchives && fileFolder) selectionGroup << make(c, Id::ExtractAll, true);
    if(c.diskImage && fileFolder) selectionGroup << make(c, Id::Mount, true);
    // Ejetar (wave 35, VM): in This PC with EXACTLY ONE ejectable drive selected, and in the ROOT of an ejectable drive with nothing selected; never
    // elsewhere (not for two drives, not with an item selected in the root, not in a sub-folder, not for the system disk or a network drive). Always enabled.
    const bool eject = c.ejectable && ((c.place == Place::Computer && c.drivesSelected == 1 && c.selected == 1)
                                       || (fileFolder && c.atMediaRoot && c.selected == 0));
    if(eject) selectionGroup << make(c, Id::Eject, true);
    out.optimizeFormat = eject && c.removableDisk;
    out.bar << selectionGroup << make(c, Id::More, true) << make(c, Id::Details, true);

    // Dividers (VM): after New; after the last of Cut..Delete when something follows but "···"; after the place group when the selection group follows; before Details.
    const auto settleDividers = [&] {
        for(int i = 0; i < out.bar.size(); ++i) {
            Button& b = out.bar[i];
            const Id next = i + 1 < out.bar.size() ? out.bar[i + 1].id : Id::Details;
            b.dividerAfter = b.id == Id::New || b.id == Id::More || b.id == Id::Eject
                || (isIconOnly(b.id) && !isIconOnly(next) && next != Id::More && next != Id::Details)
                || (!isIconOnly(b.id) && b.id != Id::Details && isContextual(next) && !isContextual(b.id));
        }
    };
    settleDividers();

    // Narrow: the measured order of retreat, one button at a time, and only while the rest does not fit.
    const auto fits = [&] { settleDividers(); return c.width <= 0 || requiredWidth(out.bar, c.metrics) <= c.width; };
    const auto take = [&](Id id, bool toTheFront) {
        for(int i = 0; i < out.bar.size(); ++i) {
            if(out.bar[i].id != id) continue;
            out.overflow.insert(toTheFront ? 0 : out.overflow.size(), out.bar.takeAt(i));
            return;
        }
    };
    // 1. what follows the divider, the last one first; in "···" they keep the order of the bar (Definir, Girar para a esquerda, Girar para a direita)
    for(int i = int(selectionGroup.size()) - 1; i >= 0 && !fits(); --i) take(selectionGroup[i].id, true);
    if(!fits()) { out.viewAsSubmenu = true; take(Id::View, false); }   // 2. View (VM, wave 35: at 800 px), then Sort (at 640 px) become submenus of "···"
    if(!fits()) { out.sortAsSubmenu = true; take(Id::Sort, false); }
    if(!fits()) take(Id::Delete, false);                         // 3. Delete (VM, wave 35: at 560 px), then Compartilhar (at 480 px)
    if(!fits()) take(Id::Share, false);
    settleDividers();
    return out;
}

bool needsCompactPitch(const Context& c) {
    if(c.width <= 0) return false;
    Context plain = c;
    plain.width = 0;
    plain.allImages = plain.allArchives = plain.diskImage = plain.ejectable = false;
    plain.trashEmpty = true;
    return requiredWidth(layout(plain).bar, c.metrics) > c.width;
}

}  // namespace ExplorerCommandBarModel
}  // namespace PCManFM
