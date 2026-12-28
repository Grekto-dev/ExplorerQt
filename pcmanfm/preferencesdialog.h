/*

    Copyright (C) 2013  Hong Jen Yee (PCMan) <pcman.tw@gmail.com>

    This program is free software; you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation; either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License along
    with this program; if not, write to the Free Software Foundation, Inc.,
    51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
*/


#ifndef PCMANFM_PREFERENCESDIALOG_H
#define PCMANFM_PREFERENCESDIALOG_H

#include <QDialog>
#include <QComboBox>
#include "settings.h"
#include "ui_preferences.h"
#include <QString>

class ExplorerMessageBox;

namespace PCManFM {

class ExplorerLibrariesPage;

class PreferencesDialog : public QDialog {
    Q_OBJECT

public:
    // activePage is the name of page to select (general, display, advanced...)
    explicit PreferencesDialog(const QString& activePage = QString(), QWidget* parent = nullptr);
    virtual ~PreferencesDialog();

    virtual void accept();

    void selectPage(const QString& name);
    // Folder Options changed these keys while this non-modal window was open: refresh only them,
    // leaving any unsaved edit on other pages alone, so accepting here cannot restore the old values.
    void syncFolderOptions();
    // Everything was reset ("Reset everything…" here or in another process): every control shows the value in force, pending changes are dropped.
    void reloadControls();

    // Wave 31: the question asked after the user picks ANOTHER interface language ("restart the program to apply it correctly"): a modal
    // ExplorerMessageBox with "Reiniciar agora" and "Reiniciar depois"; the default, Esc and the X are "depois". Built here, in one place, so the
    // dialog and the tests / sweeps see the very same box. `parent` owns it. The box is not shown.
    struct LanguageRestartBox {
        ExplorerMessageBox* box = nullptr;
        int now = 0;     // id of "Reiniciar agora"
        int later = 0;   // id of "Reiniciar depois" (default and escape)
    };
    static LanguageRestartBox makeLanguageRestartBox(QWidget* parent);

protected Q_SLOTS:
    void lockMargins(bool lock);
    void terminalChanged(int index);
    void terminalContextMenu(const QPoint& p);
    bool applySettings();   // false when the choices could not be written

private:
    QComboBox* newTabOpens_ = nullptr;   // w20 (H6): "Abrir novas abas em: Início | Esta pasta" (Behavior/NewTabOpensHome)
    void askToResetEverything();   // the button of the footer (explorerresetdefaults.h)
    void askToRestartForLanguage();   // opens the box above over this dialog (one at a time); "agora" restarts through Application::restartForLanguage()
    void initLanguagePage(Settings& settings);   // w29: Idioma (a page added in code; docs/fidelity/i18n-l7.md)
    void initPortalPage();   // w31 FD-9: "Usar este diálogo em outros aplicativos" (opt-in of the file portal; docs/fidelity/file-dialog-portal.md)
    void initFoldersPage();   // Pastas: the default view and sort of the folders (docs/fidelity/folder-view-default.md)
    void syncFoldersPage();   // the page shows the default in force (a pending change of the user is dropped only when that one changed)
    bool applyFoldersPage(Settings& settings);   // true when the default changed
    void initLibrariesPage();   // Bibliotecas: the six user folders of the navigation pane (docs/fidelity/libraries.md)
    void initIconThemes(Settings& settings);
    void orderPages();   // the list on the left, and the pages with it
    void initWheelGroup(const Settings& settings);   // Display: "Rolagem com a roda do mouse" (docs/fidelity/wheel-scroll.md)
    void showWheelChoice(const ExplorerScroll::Choice& choice);
    ExplorerScroll::Choice chosenWheel() const;
    void initArchivers(Settings& settings);
    void initDisplayPage(Settings& settings);
    void initUiPage(Settings& settings);
    void initBehaviorPage(Settings& settings);
    void initThumbnailPage(Settings& settings);
    void initVolumePage(Settings& settings);
    void initAdvancedPage(Settings& settings);
    void initTerminals(Settings& settings);

    void applyTerminal(Settings& settings);

    void applyUiPage(Settings& settings);
    void applyDisplayPage(Settings& settings);
    void applyBehaviorPage(Settings& settings);
    void applyThumbnailPage(Settings& settings);
    void applyVolumePage(Settings& settings);
    void applyAdvancedPage(Settings& settings);

    void initFromSettings();
    bool saveSettings();   // false, and a warning over this window, when the file could not be written

    void restartWarning(bool warn);

private:
    Ui::PreferencesDialog ui;
    ExplorerLibrariesPage* libraries_ = nullptr;
    QComboBox* defaultMode_ = nullptr;
    QComboBox* defaultSort_ = nullptr;
    QComboBox* defaultOrder_ = nullptr;
    QLabel* defaultViewNote_ = nullptr;
    Settings::FolderViewDefault shownDefault_{};   // (no mode = not filled yet) what the page was filled with: OK writes the default only when the user changed it here
    // Moved here from Folder Options (User Interface page). OK writes them only when the user changed them here.
    QCheckBox* statusInfo_ = nullptr;
    QCheckBox* classicMenu_ = nullptr;
    bool shownStatusInfo_ = false;
    bool shownClassicMenu_ = false;
    QCheckBox* darkFilterMark_ = nullptr;
    bool shownDarkFilterMark_ = false;
    QCheckBox* wheelClassic_ = nullptr;
    QRadioButton* wheelWindows_ = nullptr;
    QRadioButton* wheelCustom_ = nullptr;
    QComboBox* wheelUnit_ = nullptr;
    QSpinBox* wheelLines_ = nullptr;
    QCheckBox* wheelSmooth_ = nullptr;
    QComboBox* wheelSpeed_ = nullptr;
    ExplorerScroll::Choice shownWheel_;   // what the group was filled with: OK writes the choice only when the user changed it here
    int warningCounter_;
};

}

#endif // PCMANFM_PREFERENCESDIALOG_H
