// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Keeps a screen reader (AT-SPI) from crashing the program on a tree. Qt 6.8: a QTreeView asked where one of its cells is first runs the
// layout it had put off (always the case of a hidden view, such as the libfm places view behind the navigation pane, after its rows
// changed), and that layout deletes every accessible object of the tree, the one answering included: a use after free. Every question of
// a reader arrives as a call to a D-Bus virtual object in this thread, so the layouts owed by all the trees are run just before it.
#pragma once

class QCoreApplication;

// Once per program, right after its QApplication is made. Costs nothing while no assistive technology is active.
void explorerInstallAccessibilityGuard(QCoreApplication* app);
