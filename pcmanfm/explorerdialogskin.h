// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Windows 11 frame + controls for the application's GENERIC dialogs (docs/fidelity/dialog-skin.md, batch L5).
//
// ExplorerDialogSkin is an opt-in, application-wide event filter (the same road as ExplorerMessageBoxFilter, explorermessagebox.h): when a
// QDialog is polished it
//   * gives it the frameless Windows 11 window of ExplorerDialogChrome (rounded corners, 1 px border, 30 px title strip with the title and
//     an X, soft shadow under a compositor) -- painted by an underlay child, so no paintEvent of the dialog is touched;
//   * lays the dialog's own layout inside the frame (contents margins), keeps the dialog resizable when it was (edge hit test + the window
//     manager's interactive resize), and paints the Windows button strip under a bottom QDialogButtonBox;
//   * sets an explicit palette and a style sheet of the controls (push buttons, fields, lists, tabs, check boxes, scroll bars ...) on the
//     dialog itself. The application's `QWidget { color: ... }` (explorerStyleSheet) cascades into every child window and beats a palette,
//     so every colour is declared in the dialog's OWN sheet, which Qt prefers over an inherited one.
// Nothing at the call sites changes: modality, owner, focus order, Esc / Alt+F4 / the X and the result codes stay the dialog's own.
//
// Left alone (notDressedReason): QMessageBox (ExplorerMessageBoxFilter), windows that already draw their own chrome (frameless: transfer,
// conflict, Properties, Folder Options, menu editor), a QFileDialog / QColorDialog / QFontDialog the platform shows natively (Portal / GTK),
// dialogs without a layout (except QProgressDialog), non-window or popup QDialogs, and any dialog with the property `explorerNativeDialog`.
// EXPLORER_DIALOG_SKIN=0 switches it off (=1 forces it on); setEnabled() is ignored while the variable is set.
#include <Qt>
#include <QObject>
#include <QPalette>
#include <QPoint>
#include <QString>

class QDialog;
class ExplorerDialogChrome;

class ExplorerDialogSkin : public QObject {
    Q_OBJECT
public:
    static constexpr bool kEnabledByDefault = true;
    static void install(QObject* application);   // idempotent
    static bool enabled();
    static void setEnabled(bool enabled);
    // Light-only dialogs (the Windows "Sobre"/winver, the wizards and the classic option sheets are light in a dark system, measured in M-E):
    // by class name; a dialog may also say so with the property `explorerDialogLook` = "light" | "dark" | "app".
    static bool alwaysLight(const QDialog* dialog);

    // After the dialog was polished.
    static bool isDressed(const QDialog* dialog);
    static QString notDressedReason(const QDialog* dialog);   // empty = dressed or never seen
    static ExplorerDialogChrome* chromeOf(const QDialog* dialog);
    static bool darkOf(const QDialog* dialog);
    static bool resizableOf(const QDialog* dialog);
    // Window-edge hit test (resizable dialogs): which edges the point (dialog coordinates) grabs.
    static Qt::Edges edgesAt(const QDialog* dialog, const QPoint& pos);

    // The pieces (exposed for the tests).
    static QString styleSheetFor(bool dark);
    static QPalette paletteFor(bool dark);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
};
