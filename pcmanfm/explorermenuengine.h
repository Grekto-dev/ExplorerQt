// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Engine of the context-menu customisation: turns a plan (explorermenuconfig.h) into the actions of a QMenu and runs custom commands.
//   * apply(): the menu already holds its standard entries (QActions made by libfm / the view / the classic layout). The engine only
//     re-orders them and adds custom entries; it never deletes, renames or replaces a standard action, and re-adds one that a plan
//     lost (so no configuration can remove a standard entry).
//   * custom entries are plain QActions whose `triggered` runs the command; NOTHING runs while a menu is being built.
//   * run(): program + argument list, no shell unless the entry says so; failures are reported in a non-blocking box.
#include "explorermenuconfig.h"
#include <QHash>
#include <QStringList>
#include <functional>

class QAction;
class QMenu;
class QWidget;

namespace PCManFM {
namespace ExplorerMenuEngine {

struct Builtins {
    QHash<QString, QAction*> actions;   // catalogue id -> the real action. One that is not in the menu (drawn by the modern action bar) is left alone.
};

struct Options {
    std::function<void(QMenu*)> styleSubmenu;   // style applied to every custom submenu created (the classic style adopts submenus later by itself)
};

// Applies the stored configuration (ExplorerMenuStore::current()). Returns notes (pt-BR) about anything it had to repair.
QStringList apply(QMenu* menu, const ExplorerMenuConfig::Context& ctx, const Builtins& builtins, const Options& options = {});
// Same with an explicit configuration (tests, the editor's preview).
QStringList apply(QMenu* menu, const ExplorerMenuConfig::Config& config, const ExplorerMenuConfig::Context& ctx, const Builtins& builtins,
                  const Options& options = {});

// Runs a command now (called from an action's `triggered`). `parent` only anchors error boxes.
void run(const ExplorerMenuConfig::Command& command, const ExplorerMenuConfig::Context& ctx, const QString& label, QWidget* parent);
// Hooks (tests): the terminal emulator command line and the error report.
void setTerminalCommandProvider(std::function<QString()> provider);
void setErrorSink(std::function<void(const QString& title, const QString& message)> sink);
// Terminal command configured in the application (Preferences > Advanced).
QString configuredTerminalCommand();

}  // namespace ExplorerMenuEngine
}  // namespace PCManFM
