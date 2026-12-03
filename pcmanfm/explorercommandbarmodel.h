// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The command bar by nature of folder and selection (wave 34). NO widgets: QtCore and plain types only, so the rule is tested against the measured matrix
// (tests/commandbar/commandbar-by-folder.json, taken from the Windows 11 VM; docs/fidelity/commandbar-by-folder.md says what was not measured).
//   * ONE bar, no contextual tabs: New..Delete, Sort and View are always there (dimmed when they do not apply); what changes is the set after View
//     (Filtro, Coleção + Adicionar fotos do telefone, Esvaziar Lixeira + Restaurar..., Definir como fundo de tela + Girar..., Extrair tudo).
//   * a narrow window moves things to the "···" menu in the measured order: the contextual extras first, then Sort and View (they become submenus),
//     then Compartilhar and Excluir. Details never leaves.
#ifndef EXPLORERCOMMANDBARMODEL_H
#define EXPLORERCOMMANDBARMODEL_H

#include <QList>
#include <QString>

namespace PCManFM {
namespace ExplorerCommandBarModel {

enum class Place {
    Folder,       // any folder of the file system: user folders (Imagens, Músicas, Vídeos, Downloads, Documentos, Área de Trabalho), OneDrive-like, plain
    DriveRoot,    // the root of a drive / of the file system
    Home,         // Início (home:///)
    Gallery,      // Galeria (the app has no such page yet: the rule is kept, measured)
    Computer,     // Este Computador (computer:///)
    Network,      // Rede (network:///)
    Trash         // Lixeira (trash:///)
};

enum class Id {
    New, Cut, Copy, Paste, Rename, Share, Delete,
    Sort, View,
    Filter, Collection, AddPhonePhotos,                          // after View, by place
    EmptyTrash, RestoreAll, RestoreSelected,                     // Lixeira with something in it
    SetAsBackground, RotateLeft, RotateRight, ExtractAll,        // by what is selected
    Eject,                                                       // removable media (wave 35): a drive selected in Este Computador / the folder is on one
    More, Details
};
constexpr int kIdCount = int(Id::Details) + 1;

struct Context {
    Place place = Place::Folder;
    bool trashEmpty = false;        // Place::Trash only: nothing in the bin
    int selected = 0;               // number of selected items
    bool hasFolder = false;         // the selection holds at least one folder (or, in Este Computador, a drive that is not a file)
    bool allImages = false;         // selected > 0 and every selected item is an image
    bool singleArchive = false;     // exactly one selected item and it is a .zip
    bool canRename = true;          // the system lets the selection be renamed (a protected folder or an optical drive does not)
    // Removable media (wave 35; measured: .state/p8/w33-ref/eject-commandbar.md). What the system says (GIO can_eject of the volume / mount) about the
    // drive. The app fills them from the entries of a computer source (a fake in the tests); a network mount is NEVER ejectable here (Windows shows no
    // Ejetar for it: its action is "Desconectar unidade de rede", in "···").
    bool ejectable = false;         // the ONE drive in question (Este Computador: the selected drive; a folder: the drive it is the root of) can be ejected
    bool removableDisk = false;     // that drive is a removable disk (USB, card), not an optical drive: "···" gets Otimizar and Formatar
    bool atMediaRoot = false;       // the folder IS the root of a mounted drive (Folder / DriveRoot only)
    int drivesSelected = 0;         // Este Computador: how many drives are selected (selected == drivesSelected there)
    bool pasteable = false;         // the clipboard holds files and the folder takes them (the matrix was measured with an empty clipboard)
    int width = 0;                  // width of the bar in px; 0 = unlimited
    int widths[kIdCount] = {};      // measured width of each button; 0 = the measured one (kMeasuredWidth). The app passes its own.
};

struct Button {
    Id id = Id::New;
    QString text;                   // pt-BR source text (the measured UIA name); the app translates it with tr()
    bool menu = false;              // has the drop-down arrow
    bool enabled = true;
    bool dividerAfter = false;      // a vertical divider follows it
    int width = 0;
};

struct Layout {
    QList<Button> bar;              // left to right, Details last
    QList<Button> overflow;         // moved to the top of the "···" menu, in order (a button listed here is NOT in `bar`)
    bool sortAsSubmenu = false;     // Classificar / Visualizar became submenus of "···" (narrow)
    bool viewAsSubmenu = false;
    bool optimizeFormat = false;    // "···" gets Otimizar and Formatar (a removable disk selected in Este Computador, or the root of one with nothing selected)
    bool measured = true;           // false: this place + selection was not measured; the app keeps what it did before for the enabled state
};

// Ejetar: the user asked for 14 px more room on the LEFT of the button (their before/after captures of `Visualizar | Ejetar | ···`: icon 25 px after the divider, label
// end 24 px before the next one). The Windows VM has the button 79 px wide with the icon 13 px inside it (eject-commandbar.json); this is the ONE difference, kept apart from
// the measured number so the fixture still compares equal: measuredWidth(Eject) = the JSON's 79 + this, the stylesheet pads the left of the button by the same amount.
constexpr int kEjectPaddingLeftAskedByUser = 14;
constexpr int kEjectMeasuredWidth = 79;   // VM: Ejetar x=650 w=79 (eject-commandbar.json)

int measuredWidth(Id id);
QString sourceText(Id id);          // the pt-BR text of a button, as the VM shows it (translated when a translator is installed)
bool hasMenu(Id id);
Layout layout(const Context& context);
// Width the buttons of `bar` need in a window of this layout (measured margins and gaps). Used by layout() and by the tests.
int requiredWidth(const QList<Button>& bar);

}  // namespace ExplorerCommandBarModel
}  // namespace PCManFM

#endif
