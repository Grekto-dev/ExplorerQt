// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
#include <QPoint>
#include <functional>
#include <QString>
#include <QStringList>

class QAction;
class QMenu;
namespace Fm { class FileMenu; class FolderMenu; }

namespace PCManFM {

// Windows 10 style ("classic") context menus, enabled by Settings::classicContextMenu() (Folder Options > Geral).
// Geometry measured on .state/p5/props-20261121/ctx-classic-folder.png (Windows 11 "Mostrar mais opções", dark, 96 dpi):
// see docs/fidelity/context-menu-reference.md.
namespace ExplorerContextMenu {

inline constexpr int kItemHeight = 24;      // row step
inline constexpr int kSeparatorHeight = 7;  // 3 px + 1 px line + 3 px
inline constexpr int kVerticalPadding = 4;  // between border and first/last row
inline constexpr int kCornerRadius = 4;     // outer corner (reference rows 299-302: 4 px clipped)
inline constexpr int kSeparatorInset = 4;   // divider starts 4 px inside the 1 px border on both sides (offsets 5..300 of 306)
inline constexpr int kHoverInset = 4;       // hover pill: x422..717 of the 417..722 box (4 px inside the border), radius 4, full 24 px height
inline constexpr int kSubmenuOverlap = 5;   // submenu outer box starts 5 px left of the parent's right edge (sendto 717 vs 722, Exibir 934 vs 939)
inline constexpr int kBulletOffset = 16;    // Exibir option mark: 7x6 px dot, left edge 16 px inside the submenu box
inline constexpr int kMinimumWidth = 306;   // outer width incl. 1 px border
inline constexpr int kTextOffset = 36;      // text left edge inside the border
inline constexpr int kIconOffset = 10;      // 16 px icon left edge inside the border

// Existing libfm/View actions the classic menu re-uses (never duplicated).
struct FileMenuParts {
    QAction* newTab = nullptr;      // "Abrir em nova guia" (folders)
    QAction* newWindow = nullptr;   // "Abrir em nova janela" (folders)
    QAction* terminal = nullptr;    // "Abrir no Terminal" (folders); hidden when no terminal command is configured
};

// Entries of the Windows menu with no real Linux function: NOT simulated, listed for the user to decide later.
// Documented in docs/fidelity/context-menu-reference.md.
struct OmittedEntry { const char* label; const char* where; const char* reason; };
inline constexpr OmittedEntry kWindowsOnlyOmitted[] = {
    {"Verificar com o Microsoft Defender…", "pasta, arquivo, multi", "antivírus do Windows"},
    {"Conceder acesso a ▸", "pasta, arquivo, fundo", "compartilhamento do Windows"},
    {"Restaurar versões anteriores", "pasta, arquivo", "VSS/histórico de arquivos"},
    {"Incluir na biblioteca ▸", "pasta", "bibliotecas do Windows"},
    {"Fixar em Iniciar", "pasta, arquivo", "menu Iniciar"},
    {"Perguntar ao Copilot", "arquivo", "Copilot"},
    {"Compartilhar", "arquivo", "Compartilhamento do Windows"},
    {"Dispositivo Bluetooth / Destinatário de email", "Enviar para ▸", "sem equivalente"},
    {"Personalizar esta pasta…", "fundo", "propriedades de pasta do Windows"},
    {"Agrupar por ▸", "fundo", "o modelo de pasta não agrupa"},
    {"Editar / Imprimir / Editar com Fotos|Paint|Clipchamp|Reproduzir / Adicionar à fila|Girar|Definir como fundo", "arquivos por tipo", "verbos de associação de arquivos do Windows (os verbos reais ficam em Abrir com ▸)"},
    {"Adicionar aos Favoritos", "arquivo", "sem persistência real"},
};

struct FolderMenuParts {
    QAction* terminal = nullptr;                          // "Abrir no Terminal"
    std::function<void(QMenu*)> fillViewMenu;             // fills "Exibir ▸" with the real Visualizar modes (exclusive, ● on the current)
    std::function<void()> refresh;                        // "Atualizar"
};

// True when the running Application's settings ask for the classic menus (false without an Application).
bool classicEnabled();

QString classicStyleSheet(bool dark);
// Measured palette (docs/fidelity/context-menu-reference.md).
struct Palette { const char* bg; const char* border; const char* sep; const char* hover; const char* ink; const char* disabled; };
Palette palette(bool dark);

// Re-arranges an Fm::FileMenu in place (same QActions, same behaviour) into the Windows 10 order.
// Idempotent. `terminalConfigured` hides "Abrir no Terminal" when there is no terminal command.
void styleClassicFileMenu(Fm::FileMenu* menu, const FileMenuParts& parts, bool terminalConfigured);
// Same for the empty-area menu (no measured reference; same aesthetics).
void styleClassicFolderMenu(Fm::FolderMenu* menu, const FolderMenuParts& parts, bool terminalConfigured);

// Pure helpers (also used by the tests).
QString windowsQuotedPaths(const QStringList& paths);        // "C:\a"\n"C:\b" analogue: "/a"\n"/b"
QString shortcutNameFor(const QString& dir, const QString& baseName);  // "<name> - Atalho", " (2)"... until free

}  // namespace ExplorerContextMenu
}  // namespace PCManFM
