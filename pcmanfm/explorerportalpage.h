// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Preferences page "Usar este diálogo em outros aplicativos": the GUI of the opt-in of the FileChooser portal backend
// (docs/fidelity/file-dialog-portal.md §10). All the work is done by ExplorerPortalOptIn (status/enable/disable); this page only shows its state,
// asks, and explains. Rules it keeps (each one has a test in tests/portalprefs):
//  * nothing is written until the user presses "Ativar"; nothing goes to Settings at all (the state lives in the module's own record);
//  * the program NEVER runs sudo and never writes under /usr by itself. When the two system files are missing it offers two things: the exact
//    command of scripts/portal-system-files.sh (copy it, run it in a terminal) and the buttons "Instalar/Remover arquivos do sistema", which ask
//    polkit (pkexec) for the system password window and run ONLY system binaries with fixed arguments (explorerportalelevate.h: why it is safe);
//    it asks first (confirmation box listing the two files and saying they are for every user of the machine), one action at a time,
//    asynchronous, never waited for (closing the page lets a running request go), and reads the state again by itself afterwards;
//  * the dialog the other apps get must look like THIS app's (icons, light/dark, language): "Ativar" records the name of the current profile in the
//    module's record (ExplorerPortalOptIn::enable) and the backend passes it to the dialog; a record made before that existed gets it with the button
//    "Usar o perfil atual (NOME)" (ExplorerPortalOptIn::setProfile: only the record changes, never the portals.conf);
//  * the program never restarts the portal: after an enable/disable it shows `systemctl --user restart xdg-desktop-portal` and a button that copies it;
//  * a refusal or error of the module is an ExplorerMessageBox with PlainText and file names through explorerSafeText.
#include "explorerportalelevate.h"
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
        // Profile of THIS app (the dialog of the other apps reads its settings.conf). Empty = the running Application's profile, else "default".
        QString profile;
        // Tests only (EXPLORER_TEST_HOOKS builds; ignored otherwise, nothing reads the environment): the program that stands in for pkexec and the
        // directory of the dpkg lists. Empty = /usr/bin/pkexec and /var/lib/dpkg/info.
        QString elevator;
        QString dpkgInfoDir;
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
    void useCurrentProfile();
    static QString currentProfile();
    void installClicked();
    void removeClicked();
    void cancelClicked();
    void onJobFinished(ExplorerPortalElevate::Kind kind, ExplorerPortalElevate::Result result, int exitCode, const QString& errorText);
    struct InstallPlan {
        bool possible = false;
        QString problem;   // stable code when !possible
        QString prefix;    // the prefix root will be given (validated)
    };
    InstallPlan installPlan() const;
    bool removePossible(QString* problem = nullptr) const;
    QString elevatorProgram() const;
    bool confirm(const QString& text, const QString& info, const QString& acceptText, const QString& cancelText = QString());
    void setActionResult(const QString& text, bool offerCommand);
    void applyBusy();
    void showResult(const ExplorerPortalOptIn::Result& result, bool enabling);
    void copyText(const QString& text, QLabel* feedback);
    void updateStatus(const ExplorerPortalOptIn::Status& status);

    QPushButton* toggleButton_ = nullptr;
    QLabel* filesValue_ = nullptr;
    QLabel* backendValue_ = nullptr;
    QLabel* stateValue_ = nullptr;
    QLabel* confValue_ = nullptr;
    QLabel* profileLabel_ = nullptr;
    QLabel* profileValue_ = nullptr;
    QLabel* profileNote_ = nullptr;
    QPushButton* profileButton_ = nullptr;
    QLabel* sourceNote_ = nullptr;
    QWidget* filesBox_ = nullptr;
    QLabel* filesText_ = nullptr;
    QLabel* filesCommand_ = nullptr;
    QPushButton* filesCopy_ = nullptr;
    QLabel* filesCopied_ = nullptr;
    QWidget* restartBox_ = nullptr;
    QLabel* restartCopied_ = nullptr;
    QPushButton* installButton_ = nullptr;
    QPushButton* removeButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QLabel* elevateState_ = nullptr;
    ExplorerPortalElevate::Job* job_ = nullptr;
    ExplorerPortalElevate::FileState portalFile_, serviceFile_;
    QString resultText_;
    bool offerCommand_ = false;
    bool busy_ = false;   // a confirmation box is open or the elevated program runs: no second action
    ExplorerPortalOptIn::Status status_;
    SystemFilesCommand setup_;
    bool enabledNow_ = false;   // the button means "Desativar"
};

}  // namespace PCManFM
