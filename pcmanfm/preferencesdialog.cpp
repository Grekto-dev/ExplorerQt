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


#include "preferencesdialog.h"
#include <QScreen>
#include <QGuiApplication>
#include "explorericons.h"
#include "explorericontheme.h"
#include <QComboBox>
#include <QLabel>
#include <QPointer>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include "application.h"
#include "settings.h"
#include "explorerlanguage.h"
#include "explorermessagebox.h"
#include "explorerportalpage.h"
#include "explorerlibrariespage.h"
#include <QGroupBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QMenu>
#include <QDir>
#include <QHash>
#include <QStringBuilder>
#include <QSettings>
#include <QStandardPaths>

#include <cmath>
#include <algorithm>

#include <libfm-qt6/folderview.h>
#include <libfm-qt6/core/terminal.h>
#include <libfm-qt6/core/archiver.h>

namespace PCManFM {

PreferencesDialog::PreferencesDialog(const QString& activePage, QWidget* parent):
    QDialog(parent) {
    ui.setupUi(this);
    setAttribute(Qt::WA_DeleteOnClose);
    warningCounter_ = 0;
    ui.warningLabel->hide();

    initLanguagePage(static_cast<Application*>(qApp)->settings());   // adds its list item before the list is measured
    initPortalPage();
    initLibrariesPage();

    // resize the list widget according to the width of its content.
    ui.listWidget->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    ui.listWidget->setMaximumWidth(ui.listWidget->sizeHintForColumn(0) + ui.listWidget->frameWidth() * 2 + 4);

    connect(ui.terminal, &QComboBox::currentIndexChanged, this, &PreferencesDialog::terminalChanged);
    ui.terminal->lineEdit()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui.terminal->lineEdit(), &QWidget::customContextMenuRequested, this, &PreferencesDialog::terminalContextMenu);
    // do not insert into the list by pressing Enter; only libfm-qt gets the terminals list
    ui.terminal->setInsertPolicy(QComboBox::NoInsert);

    initFromSettings();

    // The choices are translated and can be longer than the width the layout gave the box ("Открывать в текущей вкладке"):
    // let each non-editable combo be as wide as its longest item instead of cutting the text.
    const auto combos = findChildren<QComboBox*>();
    for(auto* combo : combos) {
        if(!combo->isEditable()) combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    }

    selectPage(activePage);
    adjustSize();
    {   // adjustSize() stops at 2/3 of the screen; a translated page can need more than that, so use the layout's own hint (bounded by the screen)
        QSize wanted = sizeHint();
        if(const QScreen* screen = parent ? parent->screen() : QGuiApplication::primaryScreen()) wanted = wanted.boundedTo(screen->availableGeometry().size());
        resize(size().expandedTo(wanted));
    }

    connect(ui.buttonBox->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, &PreferencesDialog::applySettings);

    if(static_cast<Application*>(qApp)->underWayland()) {
        ui.suCommand->setEnabled(false);
        ui.suLabel->setEnabled(false);
    }
}

PreferencesDialog::~PreferencesDialog() = default;

// Preferências > Idioma. The page is in the language IN USE like every other page (its entry in the list, the group title, the label and "follow the
// system" are plain tr()); what keeps it findable by someone who landed in a language they cannot read are the language NAMES in the list, which are
// always written in their own language (Deutsch, 日本語...), English first. The choice is saved at once (like the theme). Catalogues are looked up when the app starts and the app's
// windows build much of their text in code, so a running window is not retranslated: the page says the change applies on the next opening
// and offers "Reiniciar agora", which starts the app again with the same tabs (Application::restartForLanguage()).
void PreferencesDialog::initLanguagePage(Settings& settings) {
    auto* app = static_cast<Application*>(qApp);
    auto* page = new QWidget(ui.stackedWidget);
    page->setObjectName(QStringLiteral("languagePage"));
    auto* pageLayout = new QVBoxLayout(page);
    auto* group = new QGroupBox(tr("Idioma"), page);
    auto* form = new QFormLayout(group);
    auto* label = new QLabel(tr("Idioma:"), group);
    auto* combo = new QComboBox(group);
    combo->setObjectName(QStringLiteral("languageMode"));
    label->setBuddy(combo);
    combo->setMaxVisibleItems(18);
    const QList<ExplorerLanguage::Choice> choices = ExplorerLanguage::installedChoices(ExplorerLanguage::catalogueDirs());
    combo->addItem(choices.first().name, choices.first().code);                                       // English: first and the default
    combo->addItem(tr("Seguir o sistema"), ExplorerLanguage::systemCode());
    for(int i = 1; i < choices.size(); ++i) {
        combo->addItem(choices.at(i).name, choices.at(i).code);                                         // native names, sorted
    }
    const int saved = combo->findData(ExplorerLanguage::normalize(settings.language()));
    combo->setCurrentIndex(saved < 0 ? 0 : saved);   // a saved language without a catalogue shows English (what the app uses)
    form->addRow(label, combo);

    auto* envNote = new QLabel(tr("A variável de ambiente EXPLORERQT_LANG está definida (%1) e vale mais que esta escolha nesta sessão.").arg(ExplorerLanguage::fromEnvironment()), group);
    envNote->setObjectName(QStringLiteral("languageEnvNote"));
    envNote->setWordWrap(true);
    envNote->setVisible(!ExplorerLanguage::fromEnvironment().isEmpty());
    form->addRow(envNote);

    auto* restart = new QWidget(group);
    restart->setObjectName(QStringLiteral("languageRestart"));
    auto* restartLayout = new QHBoxLayout(restart);
    restartLayout->setContentsMargins(0, 0, 0, 0);
    auto* restartText = new QLabel(tr("A mudança vale na próxima abertura."), restart);
    restartText->setObjectName(QStringLiteral("languageRestartText"));
    restartText->setWordWrap(true);
    auto* restartButton = new QPushButton(tr("Reiniciar agora"), restart);
    restartButton->setObjectName(QStringLiteral("languageRestartButton"));
    restartLayout->addWidget(restartText, 1);
    restartLayout->addWidget(restartButton);
    restart->hide();
    form->addRow(restart);
    pageLayout->addWidget(group);

    pageLayout->addStretch(1);

    ui.stackedWidget->addWidget(page);
    ui.listWidget->addItem(tr("Idioma"));

    connect(combo, &QComboBox::activated, this, [this, &settings, app, combo, restart](int index) {
        const QString code = combo->itemData(index).toString();
        if(code == settings.language()) return;
        settings.setLanguage(code);
        settings.save();   // at once, like the theme: the app may be killed, and the choice is not part of OK / Cancel
        // EXPLORERQT_LANG wins over the choice in every session: restarting would change nothing, so neither the note nor the question.
        const bool differs = ExplorerLanguage::fromEnvironment().isEmpty() && ExplorerLanguage::effective(code) != app->languageChoice();
        restart->setVisible(differs);   // the reminder stays on the page when the user answers "Reiniciar depois"
        if(differs) askToRestartForLanguage();
    });
    connect(restartButton, &QPushButton::clicked, this, [app] { app->restartForLanguage(); });
}

PreferencesDialog::LanguageRestartBox PreferencesDialog::makeLanguageRestartBox(QWidget* parent) {
    LanguageRestartBox made;
    made.box = new ExplorerMessageBox(parent);
    made.box->setObjectName(QStringLiteral("languageRestartBox"));
    made.box->setSeverity(ExplorerMessageBox::Severity::Information);
    made.box->setTitle(tr("Idioma"));
    made.box->setTextFormat(Qt::PlainText);
    made.box->setText(tr("Para aplicar o novo idioma corretamente, é preciso reiniciar o programa."));
    made.now = made.box->addButton(tr("Reiniciar agora"), ExplorerMessageBox::Role::Accept);
    made.later = made.box->addButton(tr("Reiniciar depois"), ExplorerMessageBox::Role::Reject);
    made.box->setDefaultButton(made.later);   // Enter never closes the program by accident
    made.box->setEscapeButton(made.later);    // Esc and the X of the frame are "depois"
    return made;
}

// The question after a language change. Not exec(): the box is shown modal and answered through finished(), so closing the Preferences with the box up
// just deletes it (it is a child of this dialog) and a test never blocks. One box at a time (a second signal for the same change opens nothing).
void PreferencesDialog::askToRestartForLanguage() {
    const auto open = findChildren<ExplorerMessageBox*>(QStringLiteral("languageRestartBox"), Qt::FindDirectChildrenOnly);
    for(const ExplorerMessageBox* b : open) {
        if(b->isVisible()) return;
    }
    const LanguageRestartBox made = makeLanguageRestartBox(this);
    ExplorerMessageBox* box = made.box;
    const int now = made.now;
    connect(box, &QDialog::finished, this, [box, now](int id) {
        box->setObjectName(QString());   // answered: the next change asks again
        box->deleteLater();
        if(id == now) static_cast<Application*>(qApp)->restartForLanguage();
    });
    box->setWindowModality(Qt::ApplicationModal);
    box->show();
}

// Preferences > Outros aplicativos: the opt-in that lets other programs use this file dialog through the file portal. A page of its own, right
// after Idioma: it has a state (system files / program / on-off), a command to copy and two notices, too much for the Advanced page, and like
// Idioma it acts at once (OK / Cancel do not apply to it). Nothing here touches Settings.
void PreferencesDialog::initPortalPage() {
    auto* page = new ExplorerPortalPage(ui.stackedWidget);
    ui.stackedWidget->addWidget(page);
    ui.listWidget->addItem(tr("Outros aplicativos"));
}

// Preferences > Libraries. Unlike the pages above, its choices wait for OK / Apply (Cancel changes nothing).
void PreferencesDialog::initLibrariesPage() {
    libraries_ = new ExplorerLibrariesPage(ui.stackedWidget);
    ui.stackedWidget->addWidget(libraries_);
    ui.listWidget->addItem(tr("Bibliotecas"));
}

void PreferencesDialog::initIconThemes(Settings& settings) {
    // The application icon theme is Fluent (default) or the Windows icons the user downloads after the disclaimer popup. The choice is live and
    // immediate (it does not wait for OK, like "Remover ícones baixados"): selecting Windows from Fluent always opens the popup first.
    // Nothing here writes FallbackIconThemeName or swaps in an installed system theme.
    // Wave 22: "Tema" (claro / escuro / seguir o sistema): live and persisted at once, like the icon theme below it.
    auto* themeLabel = new QLabel(tr("Tema:"), ui.groupBox_2);
    auto* themeCombo = new QComboBox(ui.groupBox_2);
    themeCombo->setObjectName(QStringLiteral("themeMode"));
    themeLabel->setBuddy(themeCombo);
    themeCombo->addItem(tr("Usar configuração do sistema"), QStringLiteral("system"));
    themeCombo->addItem(tr("Claro"), QStringLiteral("light"));
    themeCombo->addItem(tr("Escuro"), QStringLiteral("dark"));
    themeCombo->setCurrentIndex(themeCombo->findData(ExplorerTheme::toString(settings.themePreference())));
    ui.formLayout_2->insertRow(0, themeLabel, themeCombo);
    connect(themeCombo, &QComboBox::activated, this, [&settings, themeCombo](int index) {
        const ThemePreference pref = ExplorerTheme::fromString(themeCombo->itemData(index).toString());
        if(pref == settings.themePreference()) return;
        settings.setThemePreference(pref);
        ExplorerTheme::apply(pref);
        settings.save();   // at once: the app may be killed, and the choice is not part of OK / Cancel
    });
    ui.iconThemeLabel->setText(tr("Tema de ícones:"));
    ui.iconThemeLabel->show();
    ui.iconTheme->show();
    ui.iconTheme->clear();
    ui.iconTheme->addItem(ExplorerIconTheme::comboFluentText(), QStringLiteral("fluent"));
    ui.iconTheme->addItem(ExplorerIconTheme::comboWindowsText(), QStringLiteral("windows"));
    ui.iconTheme->setToolTip(ExplorerIconTheme::windowsNote());
    auto* note = new QWidget(ui.groupBox_2);
    auto* noteLayout = new QVBoxLayout(note);
    noteLayout->setContentsMargins(0, 0, 0, 0);
    auto* noteLabel = new QLabel(ExplorerIconTheme::windowsNote(), note);
    noteLabel->setObjectName(QStringLiteral("iconThemeNote"));
    noteLabel->setWordWrap(true);
    auto* remove = new QPushButton(ExplorerIconTheme::removeButtonText(), note);
    remove->setObjectName(QStringLiteral("iconThemeRemove"));
    remove->setAutoDefault(false);
    noteLayout->addWidget(noteLabel);
    noteLayout->addWidget(remove, 0, Qt::AlignLeft);
    ui.formLayout_2->insertRow(2, QString(), note);   // below the icon theme combo (row 1; row 0 is Tema)
    const QPointer<QComboBox> combo = ui.iconTheme;
    const auto sync = [combo, remove] {
        if(!combo) return;
        const QSignalBlocker block(combo);
        combo->setCurrentIndex(ExplorerIconTheme::windowsActive() ? 1 : 0);
        remove->setEnabled(ExplorerIconTheme::hasDownloaded());
    };
    sync();
    connect(ui.iconTheme, &QComboBox::activated, this, [this, combo, sync](int index) {
        if(index == 1) ExplorerIconTheme::requestWindows(this);
        else ExplorerIconTheme::useFluent();
        sync();
    });
    connect(remove, &QPushButton::clicked, this, [sync] { ExplorerIconTheme::removeDownloaded(); sync(); });
    connect(ExplorerIconTheme::instance(), &ExplorerIconTheme::changed, this, sync);

    ui.hMargin->setValue(settings.folderViewCellMargins().width());
    ui.vMargin->setValue(settings.folderViewCellMargins().height());
    connect(ui.lockMargins, &QAbstractButton::clicked, this, &PreferencesDialog::lockMargins);
}

void PreferencesDialog::initArchivers(Settings& settings) {
    auto& allArchivers = Fm::Archiver::allArchivers();
    for(int i = 0; i < int(allArchivers.size()); ++i) {
        auto& archiver = allArchivers[i];
        ui.archiver->addItem(QString::fromUtf8(archiver->program()), QString::fromUtf8(archiver->program()));
        if(QString::fromUtf8(archiver->program()) == settings.archiver()) {
            ui.archiver->setCurrentIndex(i);
        }
    }
}

namespace {
// "48 x 48". In a right-to-left layout the bidi algorithm reads the letter "x" as a left-to-right run between two weak digit runs and shows
// "x 48 48" (QA2 V3): the whole size is one left-to-right ISOLATE there (U+2066 ... U+2069, no width), which keeps the digits and the x in order.
QString iconSizeText(int size) {
    const QString text = QStringLiteral("%1 x %1").arg(size);
    return QGuiApplication::layoutDirection() == Qt::RightToLeft ? QString(QChar(0x2066)) + text + QString(QChar(0x2069)) : text;
}
}

void PreferencesDialog::initDisplayPage(Settings& settings) {
    initIconThemes(settings);
    // icon sizes
    int i = 0;
    for (const auto & size : Settings::iconSizes(Settings::Big)) {
        ui.bigIconSize->addItem(iconSizeText(size), size);
        if(settings.bigIconSize() == size) {
            ui.bigIconSize->setCurrentIndex(i);
        }
        ++i;
    }
    i = 0;
    for (const auto & size : Settings::iconSizes(Settings::Small)) {
        QString text = iconSizeText(size);
        ui.smallIconSize->addItem(text, size);
        if(settings.smallIconSize() == size) {
            ui.smallIconSize->setCurrentIndex(i);
        }

        ui.sidePaneIconSize->addItem(text, size);
        if(settings.sidePaneIconSize() == size) {
            ui.sidePaneIconSize->setCurrentIndex(i);
        }
        ++i;
    }
    i = 0;
    for (const auto & size : Settings::iconSizes(Settings::Thumbnail)) {
        ui.thumbnailIconSize->addItem(iconSizeText(size), size);
        if(settings.thumbnailIconSize() == size) {
            ui.thumbnailIconSize->setCurrentIndex(i);
        }
        ++i;
    }

    ui.siUnit->setChecked(settings.siUnit());
    ui.backupAsHidden->setChecked(settings.backupAsHidden());

    ui.showFullNames->setChecked(settings.showFullNames());
    ui.shadowHidden->setChecked(settings.shadowHidden());
    ui.noItemTooltip->setChecked(settings.noItemTooltip());
    ui.noScrollPerPixel->setChecked(!settings.scrollPerPixel());

    // app restart warning
    connect(ui.showFullNames, &QAbstractButton::toggled, [this, &settings] (bool checked) {
       restartWarning(settings.showFullNames() != checked);
    });
    connect(ui.shadowHidden, &QAbstractButton::toggled, [this, &settings] (bool checked) {
       restartWarning(settings.shadowHidden() != checked);
    });
}

void PreferencesDialog::initUiPage(Settings& settings) {
    ui.alwaysShowTabs->setChecked(settings.alwaysShowTabs());
    ui.showTabClose->setChecked(settings.showTabClose());
    ui.switchToNewTab->setChecked(settings.switchToNewTab());
    if(!newTabOpens_) {
        newTabOpens_ = new QComboBox(ui.uiPage);
        newTabOpens_->setObjectName(QStringLiteral("newTabOpensHome"));
        newTabOpens_->addItem(tr("Início"), true);
        newTabOpens_->addItem(tr("Esta pasta"), false);
        newTabOpens_->setToolTip(tr("O que o botão +, Ctrl+T e o clique duplo na barra de abas abrem: a página Início ou a pasta da aba atual. Alt+Home sempre abre o Início."));
        auto* label = new QLabel(tr("Abrir novas abas em:"), ui.uiPage);
        label->setBuddy(newTabOpens_);
        ui.formLayout_7->insertRow(3, label, newTabOpens_);   // right under "Switch to newly opened tab"
    }
    newTabOpens_->setCurrentIndex(settings.newTabOpensHome() ? 0 : 1);
    ui.reopenLastTabs->setChecked(settings.reopenLastTabs());
    ui.rememberWindowSize->setChecked(settings.rememberWindowSize());
    ui.fixedWindowWidth->setValue(settings.fixedWindowWidth());
    ui.fixedWindowHeight->setValue(settings.fixedWindowHeight());
}

void PreferencesDialog::initBehaviorPage(Settings& settings) {
    ui.singleClick->setChecked(settings.singleClick());
    ui.autoSelectionDelay->setValue(double(settings.autoSelectionDelay()) / 1000);
    ui.ctrlRightClick->setChecked(settings.ctrlRightClick());

    ui.bookmarkOpenMethod->setCurrentIndex(settings.bookmarkOpenMethod());

    ui.viewMode->addItem(tr("Icon View"), (int)Fm::FolderView::IconMode);
    ui.viewMode->addItem(tr("Compact View"), (int)Fm::FolderView::CompactMode);
    ui.viewMode->addItem(tr("Thumbnail View"), (int)Fm::FolderView::ThumbnailMode);
    ui.viewMode->addItem(tr("Detailed List View"), (int)Fm::FolderView::DetailedListMode);
    const Fm::FolderView::ViewMode modes[] = {
        Fm::FolderView::IconMode,
        Fm::FolderView::CompactMode,
        Fm::FolderView::ThumbnailMode,
        Fm::FolderView::DetailedListMode
    };
    for(std::size_t i = 0; i < G_N_ELEMENTS(modes); ++i) {
        if(modes[i] == settings.viewMode()) {
            ui.viewMode->setCurrentIndex(i);
            break;
        }
    }

    ui.configmDelete->setChecked(settings.confirmDelete());

    if(settings.supportTrash()) {
        ui.useTrash->setChecked(settings.useTrash());
    }
    else {
        ui.useTrash->hide();
    }

    ui.noUsbTrash->setChecked(settings.noUsbTrash());
    ui.confirmTrash->setChecked(settings.confirmTrash());
    // text set here (Portuguese source, tr()) so the catalogue carries the English; off by default = "Não" is the default button
    ui.confirmYesDefault->setText(tr("Usar \"Sim\" como botão padrão nas confirmações de exclusão"));
    ui.confirmYesDefault->setToolTip(tr("Desligado (padrão seguro): o foco inicial e a tecla Enter ficam em \"Não\". Ligado: ficam em \"Sim\". Esc, o X e Alt+F4 sempre respondem \"Não\"."));
    ui.confirmYesDefault->setChecked(settings.confirmDeleteYesDefault());
    ui.quickExec->setChecked(settings.quickExec());
    ui.selectNewFiles->setChecked(settings.selectNewFiles());
    ui.singleWindowMode->setChecked(settings.singleWindowMode());
    ui.recentFilesSpinBox->setValue(settings.getRecentFilesNumber());

    // app restart warning
    connect(ui.quickExec, &QAbstractButton::toggled, [this, &settings] (bool checked) {
       restartWarning(settings.quickExec() != checked);
    });
}

void PreferencesDialog::initThumbnailPage(Settings& settings) {
    ui.showThumbnails->setChecked(settings.showThumbnails());
    ui.thumbnailLocal->setChecked(settings.thumbnailLocalFilesOnly());

    // the max. thumbnail size spinboxes are in MiB
    double m = settings.maxThumbnailFileSize();
    ui.maxThumbnailFileSize->setValue(std::clamp(m / 1024, 0.0, 1024.0));
    int m1 = settings.maxExternalThumbnailFileSize();
    ui.maxExternalThumbnailFileSize->setValue(m1 < 0 ? -1 : std::min(m1 / 1024, 2048));
}

void PreferencesDialog::initVolumePage(Settings& settings) {
    for(auto* checkbox : {ui.mountOnStartup, ui.mountRemovable, ui.autoRun}) {
        checkbox->setEnabled(false);
        checkbox->setToolTip(tr("Montagem automática e execução de mídia continuam sob responsabilidade do sistema, não deste aplicativo."));
    }
    ui.mountOnStartup->setChecked(settings.mountOnStartup());
    ui.mountRemovable->setChecked(settings.mountRemovable());
    ui.autoRun->setChecked(settings.autoRun());
    if(settings.closeOnUnmount()) {
        ui.closeOnUnmount->setChecked(true);
    }
    else {
        ui.goHomeOnUnmount->setChecked(true);
    }
}

void PreferencesDialog::initTerminals(Settings& settings) {
    // load the known terminal list from the terminal.list file of libfm
    for(auto& terminal: Fm::allKnownTerminals()) {
        ui.terminal->addItem(QString::fromUtf8(terminal.get()));
    }
    int index = ui.terminal->findText(settings.terminal());
    ui.terminal->setCurrentIndex(index); // the options are set in "terminalChanged"
    if(index == -1) {
        ui.terminal->setEditText(settings.terminal());
    }
}

void PreferencesDialog::terminalChanged(int index) {
    // set the options if they exist in the local file
    QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if(!dataDir.isEmpty()) {
        const QString term = ui.terminal->itemText(index);
        QSettings termList(dataDir + QStringLiteral("/libfm-qt/terminals.list"), QSettings::IniFormat);
        if(termList.childGroups().contains(term)) {
            termList.beginGroup(term);
            ui.terminalExec->setText(termList.value(QStringLiteral("open_arg")).toString());
            ui.terminalCustom->setText(termList.value(QStringLiteral("custom_args")).toString());
            termList.endGroup();
        }
        else {
            ui.terminalExec->clear();
            ui.terminalCustom->clear();
        }
    }
}

void PreferencesDialog::terminalContextMenu(const QPoint& p) {
    QMenu menu(this);
    if(!ui.terminal->currentText().isEmpty()) {
        QAction* rmAct = menu.addAction(tr("Remove if added by user"));
        connect(rmAct, &QAction::triggered, this, [this] {
            QString term = ui.terminal->currentText();
            auto parts = term.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
            if(parts.isEmpty()) {
                return;
            }
            QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
            if(dataDir.isEmpty()) {
                return;
            }
            QSettings termList(dataDir + QStringLiteral("/libfm-qt/terminals.list"), QSettings::IniFormat);
            term = parts.at(0);
            if(termList.childGroups().contains(term)) {
                termList.remove(term);
                ui.terminal->clear();
                ui.terminal->clearEditText();
                termList.sync(); // let libfm-qt pick it up here
                for(auto& terminal: Fm::allKnownTerminals()) {
                    ui.terminal->addItem(QString::fromUtf8(terminal.get()));
                }
            }
        });
    }
    QAction* openAct = menu.addAction(tr("Open user-defined list"));
    connect(openAct, &QAction::triggered, this, [] {
        QString termList = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/libfm-qt/terminals.list");
        static_cast<Application*>(qApp)->launchFiles(QDir::currentPath(), QStringList() << termList, false, false);
    });
    menu.exec(ui.terminal->lineEdit()->mapToGlobal(p));
}

void PreferencesDialog::initAdvancedPage(Settings& settings) {
    initArchivers(settings);
    initTerminals(settings);
    ui.suCommand->setText(settings.suCommand());

    ui.onlyUserTemplates->setChecked(settings.onlyUserTemplates());
    ui.templateTypeOnce->setChecked(settings.templateTypeOnce());

    ui.templateRunApp->setChecked(settings.templateRunApp());

    // FIXME: Hide options that we don't support yet.
    ui.templateRunApp->hide();

    ui.maxSearchHistory->setValue(settings.maxSearchHistory());
}

void PreferencesDialog::initFromSettings() {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    initDisplayPage(settings);
    initUiPage(settings);
    initBehaviorPage(settings);
    initThumbnailPage(settings);
    initVolumePage(settings);
    initAdvancedPage(settings);

    connect(ui.clearSearchHistory, &QAbstractButton::clicked, this, [&settings] {
        settings.clearSearchHistory();
    });
}

void PreferencesDialog::applyDisplayPage(Settings& settings) {
    // The icon theme combo is informational (disabled): no theme is applied or saved here.

    settings.setBigIconSize(ui.bigIconSize->itemData(ui.bigIconSize->currentIndex()).toInt());
    settings.setSmallIconSize(ui.smallIconSize->itemData(ui.smallIconSize->currentIndex()).toInt());
    settings.setThumbnailIconSize(ui.thumbnailIconSize->itemData(ui.thumbnailIconSize->currentIndex()).toInt());
    settings.setSidePaneIconSize(ui.sidePaneIconSize->itemData(ui.sidePaneIconSize->currentIndex()).toInt());

    settings.setSiUnit(ui.siUnit->isChecked());
    settings.setBackupAsHidden(ui.backupAsHidden->isChecked());
    settings.setShowFullNames(ui.showFullNames->isChecked());
    settings.setShadowHidden(ui.shadowHidden->isChecked());
    settings.setNoItemTooltip(ui.noItemTooltip->isChecked());
    settings.setScrollPerPixel(!ui.noScrollPerPixel->isChecked());
    settings.setFolderViewCellMargins(QSize(ui.hMargin->value(), ui.vMargin->value()));
}

void PreferencesDialog::applyUiPage(Settings& settings) {
    settings.setAlwaysShowTabs(ui.alwaysShowTabs->isChecked());
    settings.setShowTabClose(ui.showTabClose->isChecked());
    settings.setSwitchToNewTab(ui.switchToNewTab->isChecked());
    if(newTabOpens_) settings.setNewTabOpensHome(newTabOpens_->currentData().toBool());
    settings.setReopenLastTabs(ui.reopenLastTabs->isChecked());
    settings.setRememberWindowSize(ui.rememberWindowSize->isChecked());
    settings.setFixedWindowWidth(ui.fixedWindowWidth->value());
    settings.setFixedWindowHeight(ui.fixedWindowHeight->value());
}

void PreferencesDialog::applyBehaviorPage(Settings& settings) {
    settings.setSingleClick(ui.singleClick->isChecked());
    settings.setAutoSelectionDelay(int(ui.autoSelectionDelay->value() * 1000));
    settings.setCtrlRightClick(ui.ctrlRightClick->isChecked());

    settings.setBookmarkOpenMethod(OpenDirTargetType(ui.bookmarkOpenMethod->currentIndex()));

    // FIXME: bug here?
    Fm::FolderView::ViewMode mode = Fm::FolderView::ViewMode(ui.viewMode->itemData(ui.viewMode->currentIndex()).toInt());
    settings.setViewMode(mode);
    settings.setConfirmDelete(ui.configmDelete->isChecked());

    if(settings.supportTrash()) {
        settings.setUseTrash(ui.useTrash->isChecked());
    }

    settings.setNoUsbTrash(ui.noUsbTrash->isChecked());
    settings.setConfirmTrash(ui.confirmTrash->isChecked());
    settings.setConfirmDeleteYesDefault(ui.confirmYesDefault->isChecked());
    settings.setQuickExec(ui.quickExec->isChecked());
    settings.setSelectNewFiles(ui.selectNewFiles->isChecked());
    settings.setSingleWindowMode(ui.singleWindowMode->isChecked());
    settings.setRecentFilesNumber(ui.recentFilesSpinBox->value());
}

void PreferencesDialog::applyThumbnailPage(Settings& settings) {
    settings.setShowThumbnails(ui.showThumbnails->isChecked());
    settings.setThumbnailLocalFilesOnly(ui.thumbnailLocal->isChecked());
    // the max. thumbnail size spinboxes are in MiB
    settings.setMaxThumbnailFileSize(std::round(ui.maxThumbnailFileSize->value() * 1024));
    int m = ui.maxExternalThumbnailFileSize->value();
    settings.setMaxExternalThumbnailFileSize(m < 0 ? -1 : m * 1024);
}

void PreferencesDialog::applyVolumePage(Settings& settings) {
    settings.setAutoRun(ui.autoRun->isChecked());
    settings.setMountOnStartup(ui.mountOnStartup->isChecked());
    settings.setMountRemovable(ui.mountRemovable->isChecked());
    settings.setCloseOnUnmount(ui.closeOnUnmount->isChecked());
}

void PreferencesDialog::applyTerminal(Settings& settings) {
    // set the terminal, and if needed, add it to the custom list
    QString term = ui.terminal->currentText();
    auto parts = term.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    if(parts.isEmpty()) {
        return;
    }
    term = parts.at(0);
    QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if(!dataDir.isEmpty()) {
        bool isGlobal(false);
        for(auto& terminal: Fm::internalTerminals()) {
            if(term == QString::fromUtf8(terminal.get())) {
                isGlobal = true;
                break;
            }
        }
        QSettings termList(dataDir + QStringLiteral("/libfm-qt/terminals.list"), QSettings::IniFormat);
        if(!isGlobal
           || !ui.terminalExec->text().isEmpty()
           || !ui.terminalCustom->text().isEmpty()) {
            termList.beginGroup(term);
            termList.setValue(QStringLiteral("open_arg"), ui.terminalExec->text());
            termList.setValue(QStringLiteral("custom_args"), ui.terminalCustom->text());
            termList.endGroup();
        }
        else if(termList.childGroups().contains(term)) {
            termList.remove(term);
        }
    }
    settings.setTerminal(term);
}

void PreferencesDialog::applyAdvancedPage(Settings& settings) {
    applyTerminal(settings);
    settings.setSuCommand(ui.suCommand->text());
    settings.setArchiver(ui.archiver->itemData(ui.archiver->currentIndex()).toString());

    settings.setOnlyUserTemplates(ui.onlyUserTemplates->isChecked());
    settings.setTemplateTypeOnce(ui.templateTypeOnce->isChecked());
    settings.setTemplateRunApp(ui.templateRunApp->isChecked());

    settings.setMaxSearchHistory(ui.maxSearchHistory->value());
}


void PreferencesDialog::applySettings() {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    applyDisplayPage(settings);
    applyUiPage(settings);
    applyBehaviorPage(settings);
    applyThumbnailPage(settings);
    applyVolumePage(settings);
    applyAdvancedPage(settings);
    if(libraries_) libraries_->apply();   // before the save: it may take places out of the hidden ones

    settings.save();

    Application* app = static_cast<Application*>(qApp);
    app->updateFromSettings();
}

void PreferencesDialog::syncFolderOptions() {
    const Settings& settings = static_cast<Application*>(qApp)->settings();
    ui.singleClick->setChecked(settings.singleClick());
    ui.showThumbnails->setChecked(settings.showThumbnails());
    if(const int i = ui.viewMode->findData(int(settings.viewMode())); i >= 0) {
        ui.viewMode->setCurrentIndex(i);
    }
}

void PreferencesDialog::accept() {
    applySettings();
    QDialog::accept();
}

void PreferencesDialog::selectPage(const QString& name) {
    if(!name.isEmpty()) {
        QWidget* page = findChild<QWidget*>(name + QStringLiteral("Page"));
        if(page) {
            int index = ui.stackedWidget->indexOf(page);
            ui.listWidget->setCurrentRow(index);
        }
    }
}

void PreferencesDialog::lockMargins(bool lock) {
    ui.vMargin->setDisabled(lock);
    if(lock) {
        ui.vMargin->setValue(ui.hMargin->value());
        connect(ui.hMargin, &QSpinBox::valueChanged, ui.vMargin, &QSpinBox::setValue);
    }
    else {
        disconnect(ui.hMargin, &QSpinBox::valueChanged, ui.vMargin, &QSpinBox::setValue);
    }
}

void PreferencesDialog::restartWarning(bool warn) {
    if(warn) {
        ++warningCounter_;
    }
    else {
        --warningCounter_;
    }
    ui.warningLabel->setVisible(warningCounter_ > 0);
}

} // namespace PCManFM
