// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The two actions of the command bar that work on image files (wave 37): "Definir como fundo de tela" and "Girar para a esquerda / direita".
// The logic is in explorerwallpaper.* and explorerimagerotate.*; MainWindow glues them to the bar (explorerimageactions.cpp). Test seam only here.
#ifndef EXPLORERIMAGEACTIONS_H
#define EXPLORERIMAGEACTIONS_H

#include <QString>
#include <functional>

class QWidget;

namespace PCManFM {
namespace ExplorerImageActions {

// The report of a failure goes to the app's message box; a test replaces it (title, text) so no modal box is left open.
void setReportForTesting(std::function<void(const QString& title, const QString& text)> report);

}  // namespace ExplorerImageActions
}  // namespace PCManFM

#endif
