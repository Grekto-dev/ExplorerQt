// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QHash>
#include <QIcon>
#include <QKeySequence>
#include <QPoint>
#include <functional>
#include <QString>
#include <QStringList>
#include <libfm-qt6/core/fileinfo.h>
#include <libfm-qt6/core/filepath.h>
#include "explorermenurules.h"

class QAction;
class QMenu;
class QWidget;
namespace Fm { class FileMenu; class FolderMenu; }

namespace PCManFM {

// Windows 10 style ("classic") context menus, enabled by Settings::classicContextMenu() (Folder Options > Geral).
// Geometry/palette measured on .state/p5/classic-ctx-20261121/*.png (Windows 11 26300, pt-BR, 96 dpi, dark+light):
// see docs/fidelity/context-menu-reference.md.
namespace ExplorerContextMenu {

inline constexpr int kItemHeight = 24;      // row step
inline constexpr int kSeparatorHeight = 7;  // 3 px + 1 px line + 3 px
inline constexpr int kVerticalPadding = 4;  // between border and first/last row
inline constexpr int kCornerRadius = 4;     // outer corner (reference rows 299-302: 4 px clipped)
inline constexpr int kSeparatorInset = 4;   // divider starts 4 px inside the 1 px border on both sides (offsets 5..300 of 306)
inline constexpr int kHoverInset = 4;       // hover pill: x422..717 of the 417..722 box (4 px inside the border), radius 4, full 24 px height
inline constexpr int kSubmenuOverlap = 5;   // submenu outer box starts 5 px left of the parent's right edge (sendto 717 vs 722, View 934 vs 939)
inline constexpr int kSubmenuTopOffset = 3;   // submenu box top = parent row top - 3 (Send to/Conceder acesso/Incluir na biblioteca/New: 535->532, 408->405, 456->453, 605->602)
inline constexpr int kSubmenuTopOptions = 5;  // option submenus (View): box top = parent row top - 5 (385->380): first row lines up with the parent row
inline constexpr int kShadowSide = 10;        // shadow window margins around the popup box (measured fall-off: ~9 px at the sides, 18 px below, none above)
inline constexpr int kShadowTop = 0;
inline constexpr int kShadowBottom = 19;
inline constexpr int kBulletOffset = 16;    // View option mark: 7x6 px dot, left edge 16 px inside the submenu box
inline constexpr int kTextOffset = 36;      // text left edge inside the border (text origin from the box's left edge)
// Width: the Windows classic menu has NO fixed minimum; its outer width is the widest row's text advance plus 36 px on the left and
// 76 px on the right (arrow/accelerator column + margin + 1 px border), for plain, submenu, icon and check rows alike. Measured on every
// complete menu/submenu of .state/p5/classic-ctx-20261121 (width = ink right of the widest row + 77: 240, 306, 321, 270, 220, 223, 181 px),
// dark and light. The old fixed 306 px (the width of the *folder* menu, set by "Restaurar versões anteriores", an entry we omit) made every
// other menu ~25-65 px too wide.
inline constexpr int kRightTail = 76;       // px from the widest text's advance end to the box's right edge (incl. border)
inline constexpr int kIconSize = 16;        // icon edge (px)
inline constexpr int kIndicatorSize = 8;    // check-mark (bullet) box edge in the style sheet
inline constexpr int kIconOffset = 10;      // 16 px icon left edge inside the border
inline constexpr int kIconInkCorrection = 3; // the style sheet draws the icon 3 px left of ::icon's padding (measured: ink x 8 instead of the reference's 11)

// Test seam of the context-menu customisation: what building its context cost for the menus opened so far (see explorercontextmenu.cpp).
struct CustomizationStats {
    int itemsBuilt = 0;        // selected files turned into model items (one MIME-database lookup each when a filter needs it)
    int mimeLookups = 0;       // MIME database queries
    int menusCustomized = 0;   // menus on which the engine was asked to act
    int menusSkipped = 0;      // menus left alone without building anything (factory configuration, or too many items)
    qint64 micros = 0;         // time spent in the customisation hooks
};
CustomizationStats customizationStats();
void resetCustomizationStats();

// Existing libfm/View actions the classic menu re-uses (never duplicated).
struct FileMenuParts {
    QAction* newTab = nullptr;      // "Abrir em nova guia" (folders)
    QAction* newWindow = nullptr;   // "Abrir em nova janela" (folders)
    QAction* terminal = nullptr;    // "Abrir no Terminal" (folders); hidden when no terminal command is configured
    QAction* openLocation = nullptr; // "Abrir local do arquivo" (one item of the box's search results, p12)
    QAction* targetLocation = nullptr;   // the same for ONE symbolic link: the folder of what it points to
    bool extended = false;          // the menu of Shift + right click
    ExplorerMenuRules::Place place = ExplorerMenuRules::Place::Folder;
    QAction* pin = nullptr;         // Home: its own pin / unpin (a known folder is unpinned another way); everywhere else the menu makes it
    QAction* favorite = nullptr;    // Home: its own row (the list keeps its own addresses)
    QAction* remove = nullptr;      // Home: "Remover da lista" / "Remover do Acesso rápido"
};

// Entries of the Windows menu with no real Linux function: NOT simulated, listed for the user to decide later.
// Documented in docs/fidelity/context-menu-reference.md.
struct OmittedEntry { const char* label; const char* where; const char* reason; };
inline constexpr OmittedEntry kWindowsOnlyOmitted[] = {
    {"Verificar com o Microsoft Defender…", "folder, file, multi", "Windows antivirus"},
    {"Conceder acesso a ▸", "folder, file, background", "Windows file sharing"},
    {"Restaurar versões anteriores", "folder, file", "VSS/file history"},
    {"Incluir na biblioteca ▸", "folder", "Windows libraries"},
    {"Fixar em Iniciar", "folder, file", "Start menu"},
    {"Perguntar ao Copilot", "file", "Copilot"},
    {"Compartilhar", "file (classic menu)", "the same destinations as Enviar para (Send to), right below it"},
    {"Fixar na barra de tarefas / Solucionar problemas de compatibilidade / Executar como administrador", "program", "Windows task bar, compatibility layer; would run any file as root"},
    {"Instalar para todos os usuários", "font", "needs administrator rights (Instalar, for this user, is there)"},
    {"Gravar imagem do disco", "disk image", "writes over a disk: left to the disk tool, under Abrir com (Open with)"},
    {"Salvar pesquisa", "search results, background", "Windows saved searches (.search-ms)"},
    {"Abrir em novo processo / Abrir janela do PowerShell aqui", "Shift + right click", "one process serves every window; Abrir no Terminal (Open in Terminal) is the equivalent"},
    {"Dispositivo Bluetooth / Destinatário de email", "Enviar para ▸", "no equivalent"},
    {"Personalizar esta pasta…", "background", "Windows folder properties"},
    {"Agrupar por ▸", "background", "the folder model does not group"},
    {"Editar (verbo edit)", "txt", "duplicates \"Editar no editor de texto\" (Edit in the text editor); no separate verb on Linux"},
    {"Imprimir", "txt, jpg", "no safe/portable print command (lpr depends on a print queue); not simulated"},
    {"Editar com Fotos / Editar com o Paint / Edite com o Clipchamp", "jpg, mp3", "Windows apps; the real apps are under Abrir com ▸ (Open with)"},
    {"Adicione à fila de reprodução / Toque com o Reprodutor Multimídia", "mp3", "Windows players; the real player is under Abrir com ▸ (Open with)"},
    {"Transmitir para Dispositivo ▸", "jpg, mp3", "Windows DLNA/Miracast"},
    {"Abrir em nova guia / nova janela / Fixar no Acesso rápido (arquivo compactado)", "zip", "Windows treats .zip as a folder; here it is a file (the real Open uses the archiver)"},
};

struct FolderMenuParts {
    QAction* terminal = nullptr;                          // "Abrir no Terminal"
    std::function<void(QMenu*)> fillViewMenu;             // fills "Exibir ▸" with the real View modes (exclusive, ● on the current)
    std::function<void()> refresh;                        // "Atualizar"
    bool extended = false;                                // the menu of Shift + right click
    ExplorerMenuRules::Place place = ExplorerMenuRules::Place::Folder;
};

// What the Windows 11 (modern) list needs from the window: real operations on the current selection. An empty hook = the entry is omitted
// (never a dead row). `showMore` opens the CLASSIC menu of the same target at the same point ("Mostrar mais opções").
struct ModernListHooks {
    std::function<void()> rotateRight, rotateLeft, setAsBackground;   // images (explorerimageactions.cpp)
    std::function<void()> compressToZip;                              // "Compactar para ▸ Arquivo ZIP"
    std::function<void(const QPoint& globalPos)> showMore;            // "Mostrar mais opções" (Shift+F10)
    std::function<void()> refresh;
    std::function<void(QMenu*)> fillViewMenu;                         // "Exibir ▸" (the real View modes)
};

// True when the running Application's settings ask for the classic menus (false without an Application).
bool classicEnabled();

// `textColumnShift`: px the style reserves before the text (icon/check column), taken out of the item's left padding so the text origin stays at kTextOffset.
QString classicStyleSheet(bool dark, int textColumnShift = 0);
// Outer width (logical px) of a classic menu whose widest row has the given text advance.
constexpr int classicMenuWidthFor(int widestTextAdvance) { return kTextOffset + widestTextAdvance + kRightTail; }
// Same for a menu: widest visible row (mnemonic marks removed, bold/own fonts honoured). Never smaller than the Qt-natural size (nothing is clipped).
int classicMenuWidth(const QMenu* menu);
// Applies the classic style (QSS, shadow, rounded corners, content-driven width) to a menu and every submenu it owns.
void applyClassicStyle(QMenu* menu);
// True when translucent top-levels composite (rounded corners/shadow possible): the test the menus use; reused by the other transient popups.
bool popupCompositingAvailable();
// Measured palette (docs/fidelity/context-menu-reference.md).
struct Palette { const char* bg; const char* border; const char* sep; const char* hover; const char* ink; const char* disabled; };
Palette palette(bool dark);

// Re-arranges an Fm::FileMenu in place (same QActions, same behaviour) into the Windows 10 order.
// Idempotent. `terminalConfigured` hides "Abrir no Terminal" when there is no terminal command.
// `hooks` gives the picture rows their operations (an empty hook = no row).
void styleClassicFileMenu(Fm::FileMenu* menu, const FileMenuParts& parts, bool terminalConfigured, const ModernListHooks& hooks = ModernListHooks());
// Same for the empty-area menu (no measured reference; same aesthetics).
void styleClassicFolderMenu(Fm::FolderMenu* menu, const FolderMenuParts& parts, bool terminalConfigured, const Fm::FilePath& folder = Fm::FilePath());

// The LIST of the Windows 11 (modern) menus, copied from the reference (docs/fidelity/context-menu-modern-list.md): the same real QActions the
// classic layout builds, re-labelled and re-ordered like Windows 11 with 16 px icons and the shortcut shown at the right. Windows entries without
// a Linux equivalent are omitted (table in the doc); everything the modern list does not name is one click away in the classic menu of the same
// target ("Mostrar mais opções", the last row). Idempotent; called after explorerStyleFileMenu / explorerStyleFolderMenu (the icon row).
void styleModernFileList(Fm::FileMenu* menu, const FileMenuParts& parts, bool terminalConfigured, const ModernListHooks& hooks);
void styleModernFolderList(Fm::FolderMenu* menu, const FolderMenuParts& parts, bool terminalConfigured, const Fm::FilePath& folder, const ModernListHooks& hooks);
// The 16 px icon of a row of the modern list (the clean set's art when it has the name, otherwise the active set's glyph; never empty for a name of the list).
QIcon modernRowIcon(const QString& name);
// "Enter", "Ctrl+Shift+C", "Alt+Enter": what a row shows at the right (native text of the key sequence, as the icon row's tooltips do).
QString modernShortcutText(const QKeySequence& keys);
// Submenu chevron (6 x 10 ink) and option mark of the modern list, drawn once per colour into the cache directory (a style sheet needs a file).
QString modernChevronImage(const QColor& ink);
QString modernBulletImage(const QColor& ink);

// Gives the entries libfm adds to the background menu of a folder the Windows wording of the language (libfm builds them in English:
// "Create New", "Sorting", "Show Hidden", ...). The entries it exposes are found by pointer; the items of its sort submenu, which it does not
// expose, by their exact libfm label (source or the libfm catalogue's translation). Idempotent; both layouts (Windows 11 and classic) call it.
void relabelFolderMenu(Fm::FolderMenu* menu);

// Context-menu customisation (docs/fidelity/context-menu-customization.md): re-orders the standard entries of a menu that already holds
// them and adds the user's custom entries, per the stored configuration. Standard entries are never removed. The classic styling calls
// this by itself; the Windows 11 style menus call these two right after they are built (View::prepareFileMenu / prepareFolderMenu).
void customizeModernFileMenu(Fm::FileMenu* menu, const FileMenuParts& parts);
void customizeModernFolderMenu(Fm::FolderMenu* menu, const FolderMenuParts& parts, const Fm::FilePath& folder);

// Rows of the menus the application builds itself (the drive menus of This PC) in the look of the Windows 11 list: the "Mostrar mais
// opções" row (also Shift+F10; `open` gets the point the menu was opened at) and the style with the shortcut column (the rows carry their
// text in the "explorerShortcut" property).
QAction* addShowMoreRow(QMenu* menu, std::function<void(const QPoint& globalPos)> open);
void useModernListStyle(QMenu* menu);

// The menus of the This Computer page (a drive row, or the empty area); the standard actions are found by their object names.
// `drives` = (name, URI) of each selected drive; empty = the menu of the empty area.
void customizeComputerMenu(QMenu* menu, const QList<std::pair<QString, QString>>& drives, bool classic);
void customizeComputerMenu(QMenu* menu, const QString& driveName, const QString& driveUri, bool drive);   // one drive, the configured style

// The submenus of the modern list (Send to, Compress to, View) make their rows when they are about to open. These run the pending ones by hand
// (a test, or a caller that wants to read the rows) / count the ones still waiting.
void fillLazyMenus(QMenu* menu);
int lazyMenusPending(QMenu* menu);
// What a popup has cost the process so far, in operations that must not repeat at every right click: icon files read, text-editor lookups, wallpaper
// capability computations (the cost test counts these, not milliseconds).
struct CostCounters { int iconFileReads; int editorLookups; int wallpaperProbes; int mountScans; };
CostCounters costCounters();

// "Enviar para ▸" of the file menu for the given local items (null when there is no real target). Used by the navigation pane menu.
QMenu* buildSendToMenu(QMenu* parent, const Fm::FileInfoList& files);
// "Compartilhar" of the modern menu's icon row. Linux has no share sheet to call (no cloud/contacts integration is invented): the button opens the
// SAME "Enviar para" menu as the classic layout (shortcut on the Desktop, copy to Documents / a mounted volume / a bookmark, compressed folder),
// anchored at the button. It is offered only when that menu has at least one real destination: hasSendToTargets() is the cheap check (a Desktop or
// Documents folder, or a bookmarked folder, exists); popupSendToMenu() builds the real menu when the button is pressed (owner = the view; the menu
// deletes itself when it closes, the FileMenu that asked is already gone).
bool hasSendToTargets();
void popupSendToMenu(QWidget* owner, const Fm::FileInfoList& files, const QPoint& globalAnchor, bool upward);

// Puts the given actions (by the names of explorermenurules.cpp) in `menu`, in the order and groups of the table, for a menu the application builds itself.
void arrangeByRule(QMenu* menu, const QHash<QString, QAction*>& actions, ExplorerMenuRules::Place place, ExplorerMenuRules::Kind kind, bool classic, bool extended);

// The clipboard holds something "Colar" can use.
bool clipboardHasFiles();

// Pure helpers (also used by the tests).
QString windowsQuotedPaths(const QStringList& paths);        // "C:\a"\n"C:\b" analogue: "/a"\n"/b"
QString shortcutNameFor(const QString& dir, const QString& baseName);  // "<name> - Atalho", " (2)"... until free

}  // namespace ExplorerContextMenu
}  // namespace PCManFM
