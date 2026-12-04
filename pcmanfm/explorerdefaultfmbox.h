// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The box "Gerenciador de arquivos padrão" at the top of Preferences > Outros aplicativos: ONE button that makes ExplorerQt the application the
// system opens folders with, or puts the previous one back (docs/fidelity/default-file-manager.md). The work is ExplorerDefaultFm; this box
// shows what GIO answers, asks, and explains. Rules (each has a test in tests/defaultfm):
//  * the state is read from the system (not from a setting): when the page is first shown, after each action, and whenever mimeapps.list or the
//    applications change (the singleton watcher of ExplorerAppIcons: no new inotify instance);
//  * nothing is written until the user confirms; Cancelar is the default of the confirmation;
//  * the button says what it will do ("Definir como gerenciador de arquivos padrão" / "Reverter ao gerenciador anterior") and the line above it
//    says who the previous application was (name read from its .desktop now);
//  * without a launcher of ExplorerQt (a copy run from a build) the button is disabled and the hint says why;
//  * a failure is a message with the reason; nothing is left half done.
#include "explorerdefaultfm.h"

#include <QGroupBox>

class QLabel;
class QPushButton;

namespace PCManFM {

class ExplorerDefaultFmBox : public QGroupBox {
    Q_OBJECT
public:
    // Tests point the box at a sandbox (state directory, application id, mimeapps.list path); nullptr goes back to the real environment.
    static void setEnvironmentForTesting(const ExplorerDefaultFm::Environment* environment);
    static ExplorerDefaultFm::Environment currentEnvironment();

    explicit ExplorerDefaultFmBox(QWidget* parent = nullptr);

    // Reads the system again (done when first shown, after each action and when the associations change).
    void refresh();

protected:
    void showEvent(QShowEvent* event) override;

private:
    void clicked();
    bool confirm(const QString& text, const QString& info, const QString& acceptText);
    void tell(const ExplorerDefaultFm::Result& result);
    void applyStatus(const ExplorerDefaultFm::Status& status);
    static QString previousText(const ExplorerDefaultFm::Status& status);
    static QString notInstalledHint(const ExplorerDefaultFm::Status& status);
    ExplorerDefaultFm::Status currentStatus() const { return status_; }

    QLabel* currentValue_ = nullptr;
    QLabel* previousLabel_ = nullptr;
    QLabel* previousValue_ = nullptr;
    QLabel* hint_ = nullptr;
    QLabel* result_ = nullptr;
    QPushButton* button_ = nullptr;
    ExplorerDefaultFm::Status status_;
    bool busy_ = false;   // a confirmation or a message box is open: no second action
    bool read_ = false;
};

}  // namespace PCManFM
