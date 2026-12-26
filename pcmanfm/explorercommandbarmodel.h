// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The command bar by nature of folder and selection (wave 34). NO widgets: QtCore and plain types only, so the rule is tested against the measured matrix
// (tests/commandbar/commandbar-by-folder.json, taken from the Windows 11 VM; docs/fidelity/commandbar-by-folder.md says what was not measured).
//   * ONE bar, no contextual tabs: New..Delete, Sort and View are always there (dimmed when they do not apply); what changes is the set after View
//     (Filter, Collection + Add phone photos, Empty Recycle Bin + Restore..., Set as desktop background + Rotate..., Extract all, Mount).
//   * a narrow window moves things to the "···" menu in the measured order: the contextual extras first, one at a time and from the right, then View and
//     Sort (they become submenus), then Delete and Compartilhar. Details never leaves. Nothing is in "···" for lack of room while there is room for it.
#ifndef EXPLORERCOMMANDBARMODEL_H
#define EXPLORERCOMMANDBARMODEL_H

#include <QList>
#include <QString>

namespace PCManFM {
namespace ExplorerCommandBarModel {

enum class Place {
    Folder,       // any folder of the file system: user folders (Imagens, Music, Videos, Downloads, Documentos, Desktop), OneDrive-like, plain
    DriveRoot,    // the root of a drive / of the file system
    Home,         // Home (home:///)
    Gallery,      // Gallery (the app has no such page yet: the rule is kept, measured)
    Computer,     // This PC (computer:///)
    Network,      // Network (network:///)
    Trash         // Recycle Bin (trash:///)
};

enum class Id {
    New, Cut, Copy, Paste, Rename, Share, Delete,
    Sort, View,
    Filter, Collection, AddPhonePhotos,                          // after View, by place
    EmptyTrash, RestoreAll, RestoreSelected,                     // Recycle Bin with something in it
    SetAsBackground, RotateLeft, RotateRight, ExtractAll, Mount, // by what is selected
    Eject,                                                       // removable media (wave 35): a drive selected in This PC / the folder is on one
    More, Details
};
constexpr int kIdCount = int(Id::Details) + 1;

// What lies between the buttons. The defaults are the ones of the VM (tests/commandbar/commandbar-wide.json: they give its 12 thresholds to 3 px); the app passes those of its own tool bar, so the sum is the width its layout needs.
struct Metrics {
    int left = 14;                  // New starts at x=14 of the bar
    int right = 7;                  // with afterMore = 0: a button leaves when less than 103 px (Details, 96, and these 7) are left after "···"
    int menus = 4;                  // between two buttons with an arrow (Sort -> View)
    int buttons = 8;                // between icon buttons and between text buttons
    int divider = 11;               // across a divider
    int beforeMore = -1;            // before "···"; -1: like any other pair
    int afterMore = 0;              // between "···" and Details at the narrowest
};

struct Context {
    Place place = Place::Folder;
    bool trashEmpty = false;        // Place::Trash only: nothing in the bin
    int selected = 0;               // number of selected items
    bool hasFolder = false;         // the selection holds at least one folder (or, in This PC, a drive that is not a file)
    bool allImages = false;         // selected > 0 and every selected item is a picture that can be the background (not an .ico, not an .svg)
    bool rotatable = false;         // ... and one of them is of a type that is turned (measured: jpg, png, bmp, tif, heic; not gif, webp)
    bool allArchives = false;       // selected > 0 and every selected item is an archive (measured: zip, 7z, rar, tar.gz, alone or together)
    bool diskImage = false;         // exactly one selected item, a disk image this system can mount
    bool canRename = true;          // the system lets the selection be renamed (a protected folder or an optical drive does not)
    // Removable media (wave 35; measured: .state/p8/w33-ref/eject-commandbar.md). What the system says (GIO can_eject of the volume / mount) about the
    // drive. The app fills them from the entries of a computer source (a fake in the tests); a network mount is NEVER ejectable here (Windows shows no
    // Ejetar for it: its action is "Desconectar unidade de rede", in "···").
    bool ejectable = false;         // the ONE drive in question (This PC: the selected drive; a folder: the drive it is the root of) can be ejected
    bool removableDisk = false;     // that drive is a removable disk (USB, card), not an optical drive: "···" gets Otimizar and Formatar
    bool atMediaRoot = false;       // the folder IS the root of a mounted drive (Folder / DriveRoot only)
    int drivesSelected = 0;         // This PC: how many drives are selected (selected == drivesSelected there)
    bool pasteable = false;         // the clipboard holds files and the folder takes them (the matrix was measured with an empty clipboard)
    int width = 0;                  // width of the bar in px; 0 = unlimited
    int widths[kIdCount] = {};      // width of each button; 0 = the measured one (measuredWidth). The app passes its own.
    Metrics metrics;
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
    bool sortAsSubmenu = false;     // Sort / View became submenus of "···" (narrow)
    bool viewAsSubmenu = false;
    bool optimizeFormat = false;    // "···" gets Otimizar and Formatar (a removable disk selected in This PC, or the root of one with nothing selected)
    bool measured = true;           // false: this place + selection was not measured; the app keeps what it did before for the enabled state
};

// Ejetar: the user asked for 14 px more room on the LEFT of the button (their before/after captures of `Visualizar | Ejetar | ···`: icon 25 px after the divider, label
// end 24 px before the next one). The Windows VM has the button 79 px wide with the icon 13 px inside it (eject-commandbar.json); this is the ONE difference, kept apart from
// the measured number so the fixture still compares equal: measuredWidth(Eject) = the JSON's 79 + this, the stylesheet pads the left of the button by the same amount.
constexpr int kEjectPaddingLeftAskedByUser = 14;
constexpr int kEjectMeasuredWidth = 79;   // VM: Ejetar x=650 w=79 (eject-commandbar.json)

int measuredWidth(Id id);
// The measured widths belong to the pt-BR labels of the VM: false when a translation shows another label, whose button is as wide as it needs.
bool showsMeasuredText(Id id);
QString sourceText(Id id);          // the pt-BR text of a button, as the VM shows it (translated when a translator is installed)
bool hasMenu(Id id);
Layout layout(const Context& context);
// The buttons the place always has do not fit in `width` (whatever is selected): the app narrows the icon-only ones then.
bool needsCompactPitch(const Context& context);
// Belongs to the selection (or to the drive / the bin): it sits behind the divider after View and is what leaves a narrow bar first.
bool isContextual(Id id);
// Width the buttons of `bar` need in a window of this layout. Used by layout() and by the tests.
int requiredWidth(const QList<Button>& bar, const Metrics& metrics = {});

}  // namespace ExplorerCommandBarModel
}  // namespace PCManFM

#endif
