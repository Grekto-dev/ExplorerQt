// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Preferences page "Usar este diálogo em outros aplicativos": the GUI of the opt-in of the FileChooser portal backend
// (docs/fidelity/file-dialog-portal.md §10). All the work is done by ExplorerPortalOptIn (status/enable/disable); this page only shows its state,
// asks, and explains. Rules it keeps (each one has a test in tests/portalprefs):
//  * nothing is written until the user presses "Ativar"; nothing goes to Settings at all (the state lives in the module's own record);
//  * the program NEVER runs sudo and never writes under /usr: when the two system files are missing it shows the exact command of
//    scripts/portal-system-files.sh (with the real path of the installed script) and a button that copies it;
//  * the program never restarts the portal: after an enable/disable it shows `systemctl --user restart xdg-desktop-portal` and a button that copies it;
//  * a refusal or error of the module is an ExplorerMessageBox with PlainText and file names through explorerSafeText.
#include "explorerportaloptin.h"

#include <QScrollArea>
#include <QString>

class QLabel;
class QPushButton;
class QWidget;

namespace PCManFM {

class ExplorerPortalPage : public QScrollArea {
    Q_OBJECT
public:
    // Where the page looks: the module's directories and the directory of the running program (<prefix>/libexec of an installed copy).
    struct Environment {
        ExplorerPortalOptIn::Dirs dirs;
        QString appDir;
    };
    // Tests point the page at a sandbox; nullptr goes back to the real environment (Dirs::fromEnvironment, applicationDirPath).
    static void setEnvironmentForTesting(const Environment* environment);
    static Environment currentEnvironment();

    // The command the user runs to install the two system files of an installed copy (<prefix>/share/explorerqt/portal/portal-system-files.sh).
    struct SystemFilesCommand {
        QString script;    // absolute path of the script, empty when it was not found
        QString prefix;    // value of --prefix (the stable `current` link when the copy sits behind one)
        QString command;   // what to paste in a terminal; empty when `problem` is set
        QString problem;   // "" | "script-not-found" | "prefix-unsupported" (characters the script refuses)
    };
    static SystemFilesCommand systemFilesCommand(const QString& appDir);

    explicit ExplorerPortalPage(QWidget* parent = nullptr);

    // Reads the status again (done when the page is first shown and after each action).
    void refresh();

protected:
    void showEvent(QShowEvent* event) override;

private:
    void toggle();
    void showResult(const ExplorerPortalOptIn::Result& result, bool enabling);
    void copyText(const QString& text, QLabel* feedback);
    void updateStatus(const ExplorerPortalOptIn::Status& status);

    QPushButton* toggleButton_ = nullptr;
    QLabel* filesValue_ = nullptr;
    QLabel* backendValue_ = nullptr;
    QLabel* stateValue_ = nullptr;
    QLabel* confValue_ = nullptr;
    QLabel* sourceNote_ = nullptr;
    QWidget* filesBox_ = nullptr;
    QLabel* filesText_ = nullptr;
    QLabel* filesCommand_ = nullptr;
    QPushButton* filesCopy_ = nullptr;
    QLabel* filesCopied_ = nullptr;
    QWidget* restartBox_ = nullptr;
    QLabel* restartCopied_ = nullptr;
    ExplorerPortalOptIn::Status status_;
    SystemFilesCommand setup_;
    bool enabledNow_ = false;   // the button means "Desativar"
};

}  // namespace PCManFM
