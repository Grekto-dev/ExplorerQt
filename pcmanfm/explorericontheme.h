// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// The icon theme choice, shared by Preferências and Opções de Pasta (docs/fidelity/icon-themes.md): Fluent (default) | Windows.
//
// "Windows" is never applied without the user's consent: selecting it from Fluent ALWAYS opens the disclaimer popup (also when the
// verified files are already on disk); only "Baixar e usar" goes on, Cancelar / Esc / the X / Alt+F4 keep Fluent. The download (or, with a
// valid cache, just the verification) and the switch happen here, live in every open window. A failure anywhere leaves Fluent in place
// and says why with the engine's message box; nothing is ever applied halfway.
#include <QCoreApplication>
#include <QObject>
#include <QString>

class QWidget;
class ExplorerMessageBox;

namespace PCManFM {

class ExplorerIconTheme : public QObject {
    Q_OBJECT
public:
    static ExplorerIconTheme* instance();   // the hub both settings pages listen to
    // Pages repaint their control from this after ANY change (switch, removal, startup fallback).
    Q_SIGNAL void changed();

    // The user picked "Windows": popup -> (download +) verify -> live switch. True when Windows is active afterwards.
    static bool requestWindows(QWidget* parent);
    // Back to Fluent (the downloaded files stay).
    static void useFluent();
    // Fluent + the downloaded files deleted.
    static bool removeDownloaded();
    // Files of a downloaded set are on disk (valid or not): the "Remover ícones baixados" button is enabled by this.
    static bool hasDownloaded();
    static bool windowsActive();

    // The disclaimer, built but not shown (the tests drive it like the user does). Default and Esc button: Cancelar.
    static constexpr int kInputShieldMs = 400;
    static constexpr int kBoxDownload = 1;
    static constexpr int kBoxCancel = 2;
    static ExplorerMessageBox* createDisclaimer(QWidget* parent);
    static QString disclaimerTitle();
    static QString disclaimerText();
    static QString disclaimerDetails();
    static QString windowsNote();             // "Os ícones do Windows são baixados após sua confirmação"
    static QString removeButtonText();        // "Remover ícones baixados"
    static QString comboFluentText();
    static QString comboWindowsText();

    // Test seam: shortens the wait the progress window gives the transfer (production: the downloader's 30 s / 180 s).
    static void setTimeoutsForTesting(int perFileMs, int totalMs);
};

}   // namespace PCManFM
