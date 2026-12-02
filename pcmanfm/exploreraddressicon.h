// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The glyph at the left of the breadcrumb: in the Windows 11 Explorer it is a monochrome silhouette (stroke ~1.1-1.4 px, 16x16 cell)
// of the ROOT of the path - a house (Inicio), a picture frame (Galeria), a globe with a small monitor (Rede) and a monitor for every
// other root (docs/fidelity/icons-clean-d7.md, .state/p8/ref/REPORT.md section 7). It never changes colour on hover or press.
// The four hand-drawn SVGs (icons/clean/svg/addressbar-*.svg, `currentColor`) are embedded on their own, so they are available in a
// Fluent-only build too; the ink is the theme's button text, like the separator chevron next to it.
#pragma once
#include <QColor>
#include <QIcon>
#include <QImage>
#include <QSize>
#include <QString>
#include <optional>
#include <libfm-qt6/core/filepath.h>

class QToolButton;

namespace PCManFM {
namespace ExplorerAddressIcon {

enum class Kind { Home = 0, Gallery, Computer, Network };

// The silhouette is the project's redrawn art (layer 2 of the Windows theme). false = the Fluent theme stays pure Fluent: its first crumb keeps
// the coloured Fluent `computer` icon; the Windows theme always shows the silhouette. Decided at every paint, so a live switch follows it.
inline constexpr bool kSilhouetteInFluent = false;

// Whether the silhouette is what the first crumb paints right now (Windows theme, or silhouetteInFluent()).
bool silhouetteActive();
// kSilhouetteInFluent, unless a test replaced it (so that the "false" branch of the revert point is exercised, not only promised).
bool silhouetteInFluent();
// Test seams (nullopt restores the production behaviour): replace kSilhouetteInFluent; replace the SVG bytes of every glyph (e.g. garbage,
// to simulate a Qt without a working SVG image plugin: render() then returns a null image and the crumb must fall back to its previous icon).
void setSilhouetteInFluentOverride(std::optional<bool> value);
void setSvgSourceOverride(std::optional<QByteArray> svg);

// Glyph for the root of `current` (the bar's path): trash://, computer://, native folders, bibliotecas -> Computer (the monitor serves all
// of them in the reference); the user's home folder -> Home (the Inicio page); network://, smb://, sftp://, ftp://... -> Network;
// gallery:// -> Gallery (the app has no Galeria location yet; the glyph is drawn and measured for when it does).
Kind kindFor(const Fm::FilePath& current, const QString& homePath);
Kind kindFor(const Fm::FilePath& current);   // homePath = QDir::homePath()

// The places the app opens that are not folders of the file system, with the name Windows shows in the bar (the navigation pane's own strings):
// home:/// Início, computer:/// Este Computador, trash:/// Lixeira, network:/// Rede. Their first crumb reads `glyph > name` (Windows) instead of
// the raw URI the PathBar makes of them (trash:///), and a folder inside (trash:///pasta) shows `glyph > Lixeira > pasta`.
// virtualRootUri: the root place `current` lives in ("" for a folder of the file system, a remote host...); virtualRootName: its name.
QString virtualRootUri(const Fm::FilePath& current);
QString virtualRootName(const Fm::FilePath& current);
// What a user may type for one of them (the localised name, any case, spaces around): its URI, "" for anything else.
QString uriForTypedName(const QString& typed);

// Subir (Alt+Up) out of one of those places. Windows (VM, address-bar-by-folder.md: the UIA name of the button reads `Até "Área de Trabalho"` in
// Este Computador, Rede, Início, Galeria and Lixeira): the Área de Trabalho. `desktopUpTarget` is the user's desktop folder when `current` IS the root of
// one of the four places (not a folder inside the Lixeira, not a folder of the file system) and the folder exists locally; invalid otherwise (then
// Subir keeps what the folder's own parent says). `desktopUpName` is the name of that folder, for the tooltip and the accessible name.
Fm::FilePath desktopUpTarget(const Fm::FilePath& current);
QString desktopUpName(const Fm::FilePath& current);
// The tooltip / accessible name of Subir for the page showing `current`: «Até "<desktop>" (Alt + Seta para Cima)» out of those places, «Uma pasta acima» elsewhere.
QString upToolTip(const Fm::FilePath& current);

QString kindName(Kind kind);    // "addressbar-home", ...
QString resourcePath(Kind kind);

// The SVG rasterised the way the app does it (QImageReader/qsvg at the physical size), `currentColor` replaced by `ink`.
// logical x dpr = physical pixels; the image carries devicePixelRatio = dpr.
QImage render(Kind kind, const QSize& logical, qreal dpr, const QColor& ink);

// Icon engine bound to `owner`: paints the glyph in owner->palette() ButtonText for every mode/state but Disabled (no hover colour).
QIcon icon(QToolButton* owner, Kind kind);

// Makes `segment` (the first crumb of the PathBar showing `current`) carry the glyph of `current`. Idempotent; native roots keep the
// icon-only form of the previous implementation (property explorerComputer), other roots keep their text beside the glyph.
void apply(QToolButton* segment, const Fm::FilePath& current);

}  // namespace ExplorerAddressIcon
}  // namespace PCManFM
