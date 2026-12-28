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
#include "explorerresetdefaults.h"
#include "explorercontent.h"
#include "explorermenueditor.h"
#include "mainwindow.h"
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QRadioButton>
#include <QSpinBox>
#include <QGroupBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QMenu>
#include <QMessageBox>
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
    initFoldersPage();
    orderPages();

    // resize the list widget according to the width of its content.
    ui.listWidget->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    ui.listWidget->setMaximumWidth(ui.listWidget->sizeHintForColumn(0) + ui.listWidget->frameWidth() * 2 + 4);

    connect(ui.terminal, &QComboBox::currentIndexChanged, this, &PreferencesDialog::terminalChanged);
    ui.terminal->lineEdit()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(ui.terminal->lineEdit(), &QWidget::customContextMenuRequested, this, &PreferencesDialog::terminalContextMenu);
    // do not insert into the list by pressing Enter; only libfm-qt gets the terminals list
    ui.terminal->setInsertPolicy(QComboBox::NoInsert);

    initFromSettings();

    // At the other end of the footer, away from OK / Cancel / Apply, and on every page
    auto* resetAll = ui.buttonBox->addButton(tr("Redefinir tudo…"), QDialogButtonBox::ResetRole);
    resetAll->setObjectName(QStringLiteral("resetEverything"));
    resetAll->setAutoDefault(false);
    resetAll->setToolTip(tr("Volta todas as opções ao padrão, em todas as páginas. Pede confirmação antes."));
    connect(resetAll, &QPushButton::clicked, this, &PreferencesDialog::askToResetEverything);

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

// The order of the list on the left, which the pages share (one index for both): how it looks, how it behaves, the system around it. The pages are
// made above and in the .ui, each wherever it lands; this is the one place that says where they are listed. A window opened for no page shows the first.
void PreferencesDialog::orderPages() {
    const char* const order[] = {"uiPage", "displayPage", "thumbnailPage", "languagePage",
                                 "behaviorPage", "foldersPage", "librariesPage",
                                 "volumePage", "portalPage", "advancedPage"};
    int to = 0;
    for(const char* name : order) {
        QWidget* page = ui.stackedWidget->findChild<QWidget*>(QString::fromLatin1(name), Qt::FindDirectChildrenOnly);
        const int from = ui.stackedWidget->indexOf(page);
        if(from < 0) continue;
        if(from != to) {
            const QSignalBlocker quiet(ui.listWidget);   // the pages follow the list: both are put right below
            ui.listWidget->insertItem(to, ui.listWidget->takeItem(from));
            ui.stackedWidget->removeWidget(page);
            ui.stackedWidget->insertWidget(to, page);
        }
        ++to;
    }
    ui.listWidget->setCurrentRow(0);
    ui.stackedWidget->setCurrentIndex(0);
}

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
        saveSettings();   // at once, like the theme: the app may be killed, and the choice is not part of OK / Cancel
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

// Preferences > Folders: "Default folder view". The view and the sort of every folder the user did not adjust; what is changed inside a folder is
// about that folder only and never comes here. Waits for OK / Apply like the .ui pages.
void PreferencesDialog::initFoldersPage() {
    auto* page = new QWidget(ui.stackedWidget);
    page->setObjectName(QStringLiteral("foldersPage"));
    auto* pageLayout = new QVBoxLayout(page);
    auto* group = new QGroupBox(tr("Visualização padrão das pastas"), page);
    auto* form = new QFormLayout(group);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    const auto row = [&](const QString& text, const char* name) {
        auto* label = new QLabel(text, group);
        auto* combo = new QComboBox(group);
        combo->setObjectName(QString::fromLatin1(name));
        label->setBuddy(combo);
        form->addRow(label, combo);
        return combo;
    };

    // the names of the View menu, and only the modes a folder can have
    defaultMode_ = row(tr("Modo de exibição:"), "defaultViewMode");
    const QPair<const char*, QString> modes[] = {
        {"xl", QCoreApplication::translate("PCManFM::MainWindow", "Ícones extra grandes")},
        {"l", QCoreApplication::translate("PCManFM::MainWindow", "Ícones grandes")},
        {"m", QCoreApplication::translate("PCManFM::MainWindow", "Ícones médios")},
        {"s", QCoreApplication::translate("PCManFM::MainWindow", "Ícones pequenos")},
        {"list", QCoreApplication::translate("PCManFM::MainWindow", "Lista")},
        {"details", QCoreApplication::translate("PCManFM::MainWindow", "Detalhes")},
    };
    for(const auto& mode : modes) {
        const auto* spec = explorerViewModeSpec(mode.first);
        if(spec && spec->available) defaultMode_->addItem(mode.second, QByteArray(mode.first));
    }
    defaultSort_ = row(tr("Classificar por:"), "defaultSortColumn");
    defaultSort_->addItem(QCoreApplication::translate("PCManFM::ExplorerContextMenu", "Nome"), int(Fm::FolderModel::ColumnFileName));
    defaultSort_->addItem(QCoreApplication::translate("PCManFM::ExplorerContextMenu", "Data de modificação"), int(Fm::FolderModel::ColumnFileMTime));
    defaultSort_->addItem(QCoreApplication::translate("PCManFM::ExplorerContextMenu", "Tipo"), int(Fm::FolderModel::ColumnFileType));
    defaultSort_->addItem(QCoreApplication::translate("PCManFM::ExplorerContextMenu", "Tamanho"), int(Fm::FolderModel::ColumnFileSize));
    defaultOrder_ = row(tr("Ordem:"), "defaultSortOrder");
    defaultOrder_->addItem(QCoreApplication::translate("PCManFM::ExplorerContextMenu", "Crescente"), int(Qt::AscendingOrder));
    defaultOrder_->addItem(QCoreApplication::translate("PCManFM::ExplorerContextMenu", "Decrescente"), int(Qt::DescendingOrder));

    defaultViewNote_ = new QLabel(group);
    defaultViewNote_->setObjectName(QStringLiteral("defaultViewNote"));
    defaultViewNote_->setWordWrap(true);
    form->addRow(defaultViewNote_);
    auto* restore = new QPushButton(tr("Restaurar padrão"), group);
    restore->setObjectName(QStringLiteral("restoreDefaultView"));
    restore->setAutoDefault(false);
    auto* restoreRow = new QHBoxLayout;
    restoreRow->addStretch(1);
    restoreRow->addWidget(restore);
    form->addRow(restoreRow);
    connect(restore, &QPushButton::clicked, this, [this] {
        const Settings::FolderViewDefault& factory = Settings::factoryFolderViewDefault();
        defaultMode_->setCurrentIndex(defaultMode_->findData(factory.mode));
        defaultSort_->setCurrentIndex(defaultSort_->findData(int(factory.sortColumn)));
        defaultOrder_->setCurrentIndex(defaultOrder_->findData(int(factory.sortOrder)));
    });
    pageLayout->addWidget(group);
    pageLayout->addStretch(1);

    // right after Display: the pages and the entries of the list go by the same index
    const int at = ui.stackedWidget->indexOf(ui.displayPage) + 1;
    ui.stackedWidget->insertWidget(at, page);
    ui.listWidget->insertItem(at, tr("Pastas"));
    syncFoldersPage();
}

void PreferencesDialog::syncFoldersPage() {
    Settings& settings = static_cast<Application*>(qApp)->settings();
    defaultViewNote_->setText(settings.rememberFolderViews()
        ? tr("As pastas que você já ajustou não mudam. O que você muda dentro de uma pasta vale só para ela.")
        : tr("A opção de lembrar a exibição de cada pasta está desligada em Opções de Pasta: todas as pastas abrem com este padrão, e o que você muda dentro de uma pasta vale até sair dela."));
    // what the file says now, also when another process saved it; a pending change made here stays when the default is still the one that was shown
    const Settings::FolderViewDefault inForce = settings.refreshFolderViewDefault();
    if(inForce == shownDefault_) return;
    shownDefault_ = inForce;
    defaultMode_->setCurrentIndex(defaultMode_->findData(shownDefault_.mode));
    // "Apply to Folders" can make another column the default (Owner, Date created...): it is listed while it is in force
    while(defaultSort_->count() > 4) defaultSort_->removeItem(4);
    if(defaultSort_->findData(int(shownDefault_.sortColumn)) < 0) {
        const Fm::FolderModel columns;
        defaultSort_->addItem(columns.headerData(shownDefault_.sortColumn, Qt::Horizontal, Qt::DisplayRole).toString(), int(shownDefault_.sortColumn));
    }
    defaultSort_->setCurrentIndex(defaultSort_->findData(int(shownDefault_.sortColumn)));
    defaultOrder_->setCurrentIndex(defaultOrder_->findData(int(shownDefault_.sortOrder)));
}

bool PreferencesDialog::applyFoldersPage(Settings& settings) {
    Settings::FolderViewDefault chosen{defaultMode_->currentData().toByteArray(), static_cast<Fm::FolderModel::ColumnId>(defaultSort_->currentData().toInt()),
                                             static_cast<Qt::SortOrder>(defaultOrder_->currentData().toInt())};
    if(chosen.mode == shownDefault_.mode) chosen.iconPx = shownDefault_.iconPx;   // (the page shows the mode; the size in between came with "Apply to Folders")
    if(chosen == shownDefault_) return false;
    settings.setFolderViewDefault(chosen);
    shownDefault_ = chosen;
    return true;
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
    connect(themeCombo, &QComboBox::activated, this, [this, &settings, themeCombo](int index) {
        const ThemePreference pref = ExplorerTheme::fromString(themeCombo->itemData(index).toString());
        if(pref == settings.themePreference()) return;
        settings.setThemePreference(pref);
        ExplorerTheme::apply(pref);
        saveSettings();   // at once: the app may be killed, and the choice is not part of OK / Cancel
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
    remove->setToolTip(QCoreApplication::translate("ExplorerFolderOptions", "Volta ao tema Fluent e apaga os ícones do Windows baixados."));
    auto* prefer = new QCheckBox(ExplorerIconTheme::preferDownloadedText(), note);
    prefer->setObjectName(QStringLiteral("iconThemePreferDownloaded"));
    prefer->setToolTip(ExplorerIconTheme::preferDownloadedNote());
    noteLayout->addWidget(noteLabel);
    noteLayout->addWidget(prefer);
    noteLayout->addWidget(remove, 0, Qt::AlignLeft);
    ui.formLayout_2->insertRow(2, QString(), note);   // below the icon theme combo (row 1; row 0 is Tema)
    const QPointer<QComboBox> combo = ui.iconTheme;
    const auto sync = [combo, remove, prefer] {
        if(!combo) return;
        const QSignalBlocker block(combo);
        combo->setCurrentIndex(ExplorerIconTheme::windowsActive() ? 1 : 0);
        remove->setEnabled(ExplorerIconTheme::hasDownloaded());
        prefer->setEnabled(ExplorerIconTheme::hasDownloaded());
        prefer->setChecked(static_cast<Application*>(qApp)->settings().preferDownloadedIcons());
    };
    sync();
    connect(ui.iconTheme, &QComboBox::activated, this, [this, combo, sync](int index) {
        if(index == 1) ExplorerIconTheme::requestWindows(this);
        else ExplorerIconTheme::useFluent();
        sync();
    });
    connect(remove, &QPushButton::clicked, this, [sync] { ExplorerIconTheme::removeDownloaded(); sync(); });
    connect(prefer, &QCheckBox::clicked, this, [](bool on) {   // at once, like the theme: not part of OK / Cancel
        static_cast<Application*>(qApp)->setPreferDownloadedIcons(on);
        Q_EMIT ExplorerIconTheme::instance()->changed();   // another Preferences window follows
    });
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
    // one more option of how files are shown, in the free row of that group
    darkFilterMark_ = new QCheckBox(tr("Marcar no tema escuro a coluna filtrada"), ui.groupBox_9);
    darkFilterMark_->setObjectName(QStringLiteral("darkFilterMark"));
    darkFilterMark_->setToolTip(tr("Por padrão a coluna filtrada não tem marca no tema escuro. Marque para mostrar o visto (✓) também nele."));
    darkFilterMark_->setChecked(shownDarkFilterMark_ = settings.refreshDarkFilterMark());
    qobject_cast<QGridLayout*>(ui.groupBox_9->layout())->addWidget(darkFilterMark_, 5, 0, 1, 6);
    initWheelGroup(settings);

    // app restart warning
    connect(ui.showFullNames, &QAbstractButton::toggled, [this, &settings] (bool checked) {
       restartWarning(settings.showFullNames() != checked);
    });
    connect(ui.shadowHidden, &QAbstractButton::toggled, [this, &settings] (bool checked) {
       restartWarning(settings.shadowHidden() != checked);
    });
}

// Display > "Rolagem com a roda do mouse", in the place of the check box that turned the smooth scrolling off. Waits for OK / Apply like the rest of the page.
void PreferencesDialog::initWheelGroup(const Settings& settings) {
    auto* group = new QGroupBox(tr("Rolagem com a roda do mouse"), ui.displayPage);
    group->setObjectName(QStringLiteral("wheelGroup"));
    auto* form = new QFormLayout(group);
    // over everything below, which keeps what was chosen: the wheel, the page keys and the track as up to 0.6.0
    wheelClassic_ = new QCheckBox(tr("Rolagem suave"), group);
    wheelClassic_->setObjectName(QStringLiteral("wheelClassic"));
    form->addRow(wheelClassic_);
    wheelWindows_ = new QRadioButton(tr("Como no Windows (padrão)"), group);
    wheelWindows_->setObjectName(QStringLiteral("wheelWindows"));
    wheelCustom_ = new QRadioButton(tr("Personalizada"), group);
    wheelCustom_->setObjectName(QStringLiteral("wheelCustom"));
    form->addRow(wheelWindows_);
    form->addRow(wheelCustom_);

    auto* unitLabel = new QLabel(tr("Cada giro rola:"), group);
    wheelUnit_ = new QComboBox(group);
    wheelUnit_->setObjectName(QStringLiteral("wheelUnit"));
    wheelUnit_->addItem(tr("Linhas"), false);
    wheelUnit_->addItem(tr("Uma tela"), true);
    unitLabel->setBuddy(wheelUnit_);
    wheelLines_ = new QSpinBox(group);
    wheelLines_->setObjectName(QStringLiteral("wheelLines"));
    wheelLines_->setAccessibleName(tr("Linhas por giro"));
    wheelLines_->setRange(1, ExplorerScroll::Choice::kMaxLines);
    auto* amount = new QHBoxLayout;
    amount->addWidget(wheelUnit_);
    amount->addWidget(wheelLines_);
    amount->addStretch(1);
    form->addRow(unitLabel, amount);

    wheelSmooth_ = new QCheckBox(tr("Animar o deslocamento"), group);
    wheelSmooth_->setObjectName(QStringLiteral("wheelSmooth"));
    form->addRow(wheelSmooth_);
    auto* speedLabel = new QLabel(tr("Velocidade:"), group);
    wheelSpeed_ = new QComboBox(group);
    wheelSpeed_->setObjectName(QStringLiteral("wheelSpeed"));
    wheelSpeed_->addItem(tr("Lenta"), ExplorerScroll::Choice::kSlow);
    wheelSpeed_->addItem(tr("Normal"), ExplorerScroll::Choice::kNormal);
    wheelSpeed_->addItem(tr("Rápida"), ExplorerScroll::Choice::kFast);
    speedLabel->setBuddy(wheelSpeed_);
    auto* speed = new QHBoxLayout;
    speed->addWidget(wheelSpeed_);
    speed->addStretch(1);
    form->addRow(speedLabel, speed);

    const auto enable = [this, unitLabel, speedLabel] {
        const bool classic = wheelClassic_->isChecked();
        wheelWindows_->setEnabled(!classic);
        wheelCustom_->setEnabled(!classic);
        const bool own = !classic && wheelCustom_->isChecked();
        unitLabel->setEnabled(own);
        wheelUnit_->setEnabled(own);
        wheelLines_->setEnabled(own && !wheelUnit_->currentData().toBool());
        wheelSmooth_->setEnabled(own);
        speedLabel->setEnabled(own && wheelSmooth_->isChecked());
        wheelSpeed_->setEnabled(own && wheelSmooth_->isChecked());
    };
    connect(wheelClassic_, &QCheckBox::toggled, group, enable);
    connect(wheelCustom_, &QRadioButton::toggled, group, enable);
    connect(wheelUnit_, &QComboBox::currentIndexChanged, group, enable);
    connect(wheelSmooth_, &QCheckBox::toggled, group, enable);
    showWheelChoice(settings.wheelScroll());
    enable();
    ui.verticalLayout_7->insertWidget(ui.verticalLayout_7->indexOf(ui.groupBox_9) + 1, group);
}

void PreferencesDialog::showWheelChoice(const ExplorerScroll::Choice& choice) {
    shownWheel_ = choice;
    wheelClassic_->setChecked(choice.classic);
    (choice.custom ? wheelCustom_ : wheelWindows_)->setChecked(true);
    wheelUnit_->setCurrentIndex(wheelUnit_->findData(choice.page));
    wheelLines_->setValue(choice.lines);
    wheelSmooth_->setChecked(choice.smooth);
    wheelSpeed_->setCurrentIndex(wheelSpeed_->findData(choice.speed));
}

ExplorerScroll::Choice PreferencesDialog::chosenWheel() const {
    ExplorerScroll::Choice c;
    c.classic = wheelClassic_->isChecked();
    c.custom = wheelCustom_->isChecked();
    c.page = wheelUnit_->currentData().toBool();
    c.lines = wheelLines_->value();
    c.smooth = wheelSmooth_->isChecked();
    c.speed = wheelSpeed_->currentData().toInt();
    return c;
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

    // The two rows below were in Folder Options until 0.4.1 (same texts, names and effect: every open window follows on Apply).
    shownStatusInfo_ = settings.centeredStatusInfo();
    statusInfo_ = new QCheckBox(QCoreApplication::translate("ExplorerFolderOptions", "Mostrar número de itens e espaço livre na barra de status"), ui.groupBox_5);
    statusInfo_->setObjectName(QStringLiteral("centeredStatusInfo"));
    statusInfo_->setToolTip(QCoreApplication::translate("ExplorerFolderOptions", "Mostra na barra de status, centralizado na janela, o número de itens da pasta e o espaço livre da unidade em que ela está (por exemplo, “9 itens, 52,5 GB livres”). Desmarcado, a barra mostra só o número de itens, à esquerda. Pastas virtuais, como Este Computador, não mostram espaço livre."));
    statusInfo_->setChecked(shownStatusInfo_);
    ui.formLayout_7->addRow(statusInfo_);

    shownClassicMenu_ = settings.refreshClassicContextMenu();   // what the file says now, also when another process saved it
    auto* menus = new QGroupBox(tr("Menus de contexto"), ui.uiPage);
    auto* menusLayout = new QVBoxLayout(menus);
    classicMenu_ = new QCheckBox(QCoreApplication::translate("ExplorerFolderOptions", "Usar menus de contexto clássicos\n(sem a barra de ações)").replace(QLatin1Char('\n'), QLatin1Char(' ')), menus);
    classicMenu_->setObjectName(QStringLiteral("classicContextMenu"));
    classicMenu_->setToolTip(QCoreApplication::translate("ExplorerFolderOptions", "Abre direto o menu clássico ao clicar com o botão direito, em vez do menu com a barra de ações. Vale para todas as janelas abertas."));
    classicMenu_->setChecked(shownClassicMenu_);
    menusLayout->addWidget(classicMenu_);
    auto* customize = new QPushButton(QCoreApplication::translate("ExplorerFolderOptions", "Personalizar…"), menus);
    customize->setObjectName(QStringLiteral("customizeContextMenu"));
    customize->setAutoDefault(false);
    customize->setToolTip(QCoreApplication::translate("ExplorerFolderOptions", "Personalizar menu de contexto…\nReordenar, adicionar entradas e subentradas com comandos próprios, exportar e importar."));
    customize->setAccessibleName(QCoreApplication::translate("ExplorerFolderOptions", "Personalizar menu de contexto"));
    connect(customize, &QPushButton::clicked, this, [this] { showExplorerMenuEditor(this); });
    menusLayout->addWidget(customize, 0, Qt::AlignLeft);
    ui.verticalLayout_5->insertWidget(1, menus);

    // the rows "Restore defaults" of Folder Options covered while they were there
    auto* restore = new QPushButton(tr("Restaurar padrão"), ui.uiPage);
    restore->setObjectName(QStringLiteral("restoreUiDefaults"));
    restore->setAutoDefault(false);
    restore->setToolTip(tr("Volta ao padrão: a barra de status, os menus de contexto e o que as novas abas abrem. Vale ao confirmar com OK ou Aplicar."));
    connect(restore, &QPushButton::clicked, this, [this] {
        const Settings factory;
        statusInfo_->setChecked(factory.centeredStatusInfo());
        classicMenu_->setChecked(factory.classicContextMenu());
        newTabOpens_->setCurrentIndex(factory.newTabOpensHome() ? 0 : 1);
    });
    ui.verticalLayout_5->insertWidget(2, restore, 0, Qt::AlignRight);
}

void PreferencesDialog::initBehaviorPage(Settings& settings) {
    ui.singleClick->setChecked(settings.singleClick());
    ui.autoSelectionDelay->setValue(double(settings.autoSelectionDelay()) / 1000);
    ui.ctrlRightClick->setChecked(settings.ctrlRightClick());

    ui.bookmarkOpenMethod->setCurrentIndex(settings.bookmarkOpenMethod());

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
    if(const auto wheel = chosenWheel(); wheel != shownWheel_) settings.setWheelScroll(shownWheel_ = wheel);
    settings.setFolderViewCellMargins(QSize(ui.hMargin->value(), ui.vMargin->value()));
    // only a change made here is written: another process of the profile is not undone
    if(darkFilterMark_->isChecked() != shownDarkFilterMark_) settings.setDarkFilterMark(shownDarkFilterMark_ = darkFilterMark_->isChecked());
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
    if(statusInfo_->isChecked() != shownStatusInfo_) settings.setCenteredStatusInfo(shownStatusInfo_ = statusInfo_->isChecked());
    // menus are built at every popup: no window needs refreshing
    if(classicMenu_->isChecked() != shownClassicMenu_) settings.setClassicContextMenu(shownClassicMenu_ = classicMenu_->isChecked());
}

void PreferencesDialog::applyBehaviorPage(Settings& settings) {
    settings.setSingleClick(ui.singleClick->isChecked());
    settings.setAutoSelectionDelay(int(ui.autoSelectionDelay->value() * 1000));
    settings.setCtrlRightClick(ui.ctrlRightClick->isChecked());

    settings.setBookmarkOpenMethod(OpenDirTargetType(ui.bookmarkOpenMethod->currentIndex()));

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


// Writes the settings; what cannot be written is said, as in Folder Options (the choices are in use in this session only).
bool PreferencesDialog::saveSettings() {
    if(static_cast<Application*>(qApp)->settings().save()) return true;
    const QString name = QStringLiteral("preferencesSaveError");
    if(findChild<QMessageBox*>(name, Qt::FindDirectChildrenOnly)) return false;   // said already, and still on the screen
    auto* box = new QMessageBox(QMessageBox::Warning, windowTitle(),
        QCoreApplication::translate("ExplorerFolderOptions", "Não foi possível gravar as configurações. As alterações valem só nesta sessão; verifique a permissão da pasta de configuração e tente Aplicar novamente."),
        QMessageBox::Ok, this);
    box->setObjectName(name);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
    return false;
}

bool PreferencesDialog::applySettings() {
    if(libraries_ && !libraries_->namesAccepted()) {   // a refused library name: shown, nothing applied yet
        selectPage(QStringLiteral("libraries"));
        libraries_->namesAccepted();
        return false;
    }
    Settings& settings = static_cast<Application*>(qApp)->settings();
    applyDisplayPage(settings);
    applyUiPage(settings);
    applyBehaviorPage(settings);
    applyThumbnailPage(settings);
    applyVolumePage(settings);
    applyAdvancedPage(settings);
    const bool viewDefaultChanged = applyFoldersPage(settings);
    if(libraries_) libraries_->apply();   // before the save: it may take places out of the hidden ones

    const bool saved = saveSettings();

    Application* app = static_cast<Application*>(qApp);
    app->updateFromSettings();
    if(viewDefaultChanged) {
        for(auto* widget : QApplication::topLevelWidgets()) {
            if(auto* window = qobject_cast<MainWindow*>(widget)) window->applyFolderViewDefault();
        }
    }
    return saved;
}

void PreferencesDialog::syncFolderOptions() {
    const Settings& settings = static_cast<Application*>(qApp)->settings();
    ui.singleClick->setChecked(settings.singleClick());
    ui.showThumbnails->setChecked(settings.showThumbnails());
    syncFoldersPage();
}

// The question and the notice are shown modal and answered through finished(), like the one of the language: closing this window deletes them.
void PreferencesDialog::askToResetEverything() {
    if(findChild<ExplorerMessageBox*>(QStringLiteral("resetEverythingBox"), Qt::FindDirectChildrenOnly)) return;
    ExplorerMessageBox* box = ExplorerResetDefaults::createQuestion(this);
    connect(box, &QDialog::finished, this, [this, box](int id) {
        box->setObjectName(QString());
        box->deleteLater();
        if(id != ExplorerResetDefaults::kBoxReset) return;
        ExplorerMessageBox* notice = ExplorerResetDefaults::createNotice(ExplorerResetDefaults::run(ExplorerResetDefaults::choiceIn(box)), this);
        connect(notice, &QDialog::finished, notice, &QObject::deleteLater);
        notice->setWindowModality(Qt::ApplicationModal);
        notice->show();
    });
    box->setWindowModality(Qt::ApplicationModal);
    box->show();
}

// A second window, never shown, is filled from the settings the usual way and its controls are copied one by one, by name: a control added to a page
// later is reloaded without being listed here. (Languages and Other applications act at once and have nothing pending.)
void PreferencesDialog::reloadControls() {
    const PreferencesDialog fresh;
    const auto each = [&](auto* type, const auto& copy) {
        using Control = std::remove_pointer_t<decltype(type)>;
        const auto controls = ui.stackedWidget->findChildren<Control*>();
        for(Control* control : controls) {
            if(control->objectName().isEmpty() || control->objectName().startsWith(QLatin1String("qt_"))) continue;   // (parts of another control)
            if(const auto* from = fresh.ui.stackedWidget->template findChild<Control*>(control->objectName())) copy(control, from);
        }
    };
    if(ui.lockMargins->isChecked()) lockMargins(false);
    each(static_cast<QCheckBox*>(nullptr), [](QCheckBox* to, const QCheckBox* from) { to->setChecked(from->isChecked()); });
    each(static_cast<QRadioButton*>(nullptr), [](QRadioButton* to, const QRadioButton* from) { if(from->isChecked()) to->setChecked(true); });
    each(static_cast<QSpinBox*>(nullptr), [](QSpinBox* to, const QSpinBox* from) { to->setValue(from->value()); });
    each(static_cast<QDoubleSpinBox*>(nullptr), [](QDoubleSpinBox* to, const QDoubleSpinBox* from) { to->setValue(from->value()); });
    each(static_cast<QComboBox*>(nullptr), [](QComboBox* to, const QComboBox* from) {
        to->setCurrentIndex(from->currentIndex());
        if(to->isEditable()) to->setEditText(from->currentText());
    });
    each(static_cast<QLineEdit*>(nullptr), [](QLineEdit* to, const QLineEdit* from) { if(!to->isReadOnly()) to->setText(from->text()); });
    shownStatusInfo_ = fresh.shownStatusInfo_;
    shownClassicMenu_ = fresh.shownClassicMenu_;
    shownWheel_ = fresh.shownWheel_;
    shownDarkFilterMark_ = fresh.shownDarkFilterMark_;
    shownDefault_ = {};
    syncFoldersPage();
    warningCounter_ = 0;   // what is on the screen is what the settings say
    ui.warningLabel->hide();

    const int at = ui.stackedWidget->indexOf(libraries_), current = ui.stackedWidget->currentIndex();
    auto* old = libraries_;
    libraries_ = new ExplorerLibrariesPage(ui.stackedWidget);   // its pending choices go with the old page
    ui.stackedWidget->insertWidget(at, libraries_);
    ui.stackedWidget->removeWidget(old);
    ui.stackedWidget->setCurrentIndex(current);
    // not "delete": a reset from another process can arrive while the old page's folder or icon chooser is up. The chooser is a child of the
    // page, on the stack of the page's own call: the page goes once that call has returned
    old->setObjectName(QString());
    old->deleteLater();
}

void PreferencesDialog::accept() {
    if(applySettings()) QDialog::accept();   // not written: the window stays, OK and Apply try again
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
