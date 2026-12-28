// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerresetdefaults.h"

#include "application.h"
#include "explorerasyncsave.h"
#include "explorercomputerpage.h"
#include "explorerdetailspane.h"
#include "explorerdialogskin.h"
#include "explorerfolderoptionslook.h"
#include "explorerfolderviews.h"
#include "explorerhomepage.h"
#include "explorerhomestore.h"
#include "explorericons.h"
#include "explorericontheme.h"
#include "explorerlibraries.h"
#include "explorermenustore.h"
#include "explorermessagebox.h"
#include "explorerquickaccess.h"
#include "explorerscroll.h"
#include "explorersearchmodel.h"
#include "explorertheme.h"
#include "explorertransferdialog.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "settings.h"
#include "tabpage.h"

#include <QAction>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QStyle>
#include <QVBoxLayout>

#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/sidepane.h>

#include <algorithm>

namespace PCManFM {
namespace ExplorerResetDefaults {

namespace {

Application* theApp() { return qobject_cast<Application*>(QCoreApplication::instance()); }

constexpr QFile::Permissions kOwnerFile = QFile::ReadOwner | QFile::WriteOwner;
constexpr QFile::Permissions kOwnerFolder = kOwnerFile | QFile::ExeOwner;
constexpr qint64 kMaxViewsBytes = 8 * 1024 * 1024;

QString transferFile() { return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + QStringLiteral("/transfer-dialog.conf"); }

// ---- the copy ------------------------------------------------------------------------------------------------------------------------------
QStringList filesToKeep(const QString& profile, const Choice& choice) {
    QStringList files;
    const auto add = [&](const QString& name) { files << profile + QLatin1Char('/') + name; };
    add(QStringLiteral("settings.conf"));
    add(QStringLiteral("home.conf"));
    add(QStringLiteral("libraries.json"));
    add(QStringLiteral("folder-views.json"));        // (the columns every folder starts with are in there, also when the folders are kept)
    add(QStringLiteral("file-dialog-views.json"));
    files << transferFile();
    if(choice.folderViews) add(QStringLiteral("dir-settings.conf"));
    if(choice.contextMenu) for(const char* name : {"context-menu.json", "context-menu.json.bak", "context-menu.json.corrupt"}) add(QString::fromLatin1(name));
    return files;
}

bool copyFile(const QString& from, const QString& to) {
    const QFileInfo info(from);
    if(!info.exists()) return true;   // nothing chosen there
    if(!info.isFile()) return false;
    QFile in(from), out(to);
    if(!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly | QIODevice::NewOnly, kOwnerFile)) return false;
    const QByteArray bytes = in.readAll();
    return in.error() == QFile::NoError && out.write(bytes) == bytes.size() && out.flush();
}

bool copyFiles(const QString& profile, const Choice& choice, const QString& backup) {
    const QStringList files = filesToKeep(profile, choice);
    for(const QString& file : files) if(!copyFile(file, backup + QLatin1Char('/') + QFileInfo(file).fileName())) return false;
    const QString icons = QStringLiteral("/library-icons");
    const QStringList pictures = QDir(profile + icons).entryList(QDir::Files);
    if(pictures.isEmpty()) return true;
    if(!QDir().mkdir(backup + icons, kOwnerFolder)) return false;
    return std::all_of(pictures.begin(), pictures.end(), [&](const QString& name) {
        return copyFile(profile + icons + QLatin1Char('/') + name, backup + icons + QLatin1Char('/') + name);
    });
}

// An empty folder for the copy, "" when none can be made.
QString newBackup(const QString& profile) {
    QDateTime when = QDateTime::currentDateTime();
    for(int tries = 0; tries < 10; ++tries, when = when.addSecs(1)) {   // a second one within the same second takes the next name
        const QString folder = profile + QStringLiteral("/backup-") + when.toString(QStringLiteral("yyyyMMdd-HHmmss"));
        if(QFileInfo::exists(folder)) continue;
        return QDir().mkdir(folder, kOwnerFolder) ? folder : QString();
    }
    return {};
}

// ---- the stores beside settings.conf ----------------------------------------------------------------------------------------------------------
// The columns that folders without a choice of their own start with: the last ones used anywhere. What each folder remembers stays.
void forgetColumnDefaults(const QString& file) {
    const ExplorerFolderLock lock(QFileInfo(file).absolutePath());
    QJsonObject root = QJsonDocument::fromJson(ExplorerLibraries::readRegularFile(file, kMaxViewsBytes)).object();
    const QString key = QStringLiteral("defaults");
    if(!root.contains(key) || root.value(QStringLiteral("version")).toInt(1) > ExplorerFolderViews::kVersion) return;
    root.remove(key);
    QSaveFile out(file);
    if(!out.open(QIODevice::WriteOnly)) return;
    out.setPermissions(kOwnerFile);
    out.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    out.commit();
}

// The folders with settings of their own ("Preserve settings for this folder"), kept by libfm in one file and one copy per process.
void forgetFolderSettings(const QString& profile) {
    const QString file = profile + QStringLiteral("/dir-settings.conf");
    Fm::FolderConfig::finalize();
    // An empty list and not a missing file: libfm reads the one of the old file manager when there is none.
    if(QFileInfo::exists(file) || QFileInfo::exists(Settings::xdgUserConfigDir() + QStringLiteral("/libfm/dir-settings.conf"))) {
        QSaveFile out(file);
        if(out.open(QIODevice::WriteOnly)) {
            out.setPermissions(kOwnerFile);
            out.write("# \n");
            out.commit();
        }
    }
    Fm::FolderConfig::init(file.toLocal8Bit().constData());
}

void resetFolderViews(const QString& profile, bool folders) {
    auto* views = ExplorerFolderViews::instance();
    const QString dialogViews = profile + QStringLiteral("/file-dialog-views.json");   // of the Open / Save dialog
    views->flush();
    if(folders) {
        views->clear();
        views->flush();
        if(QFileInfo(dialogViews).isFile()) ExplorerFolderViews(dialogViews).clear();
        forgetFolderSettings(profile);
        TabPage::forgetSessionStateForTesting();   // the mode of This PC in this session
    }
    else {
        forgetColumnDefaults(profile + QStringLiteral("/folder-views.json"));
        forgetColumnDefaults(dialogViews);
        views->reload();
    }
}

// Where the six are, whether they show, in which order and with which icon. No file is moved and user-dirs.dirs is not touched.
void resetLibraries() {
    QStringList unpinned;
    for(int i = 0; i < ExplorerLibraries::kCount; ++i) {
        const QString place = ExplorerLibraries::placeOf(ExplorerLibraries::defaultPath(ExplorerLibraries::Id(i)));
        if(ExplorerQuickAccess::instance()->isHidden(place)) unpinned << place;
    }
    ExplorerLibraries::instance()->apply(ExplorerLibraries::State(), unpinned);
    ExplorerQuickAccess::flush();
}

// ---- the windows ---------------------------------------------------------------------------------------------------------------------------
void setChecked(MainWindow* window, const char* action, bool on, const char* slot) {
    auto* a = window->findChild<QAction*>(QLatin1String(action));
    if(!a || a->isChecked() == on) return;
    a->setChecked(on);
    QMetaObject::invokeMethod(window, slot, Qt::DirectConnection, Q_ARG(bool, on));
}

// This PC and Home draw their own columns: those of a page nobody has touched, unless this folder remembers its own.
void resetPageColumns(TabPage* page, bool foldersForgotten) {
    auto* views = ExplorerFolderViews::instance();
    if(auto* computer = page->computerPage()) {
        if(foldersForgotten) {   // (the order and the groups of This PC are its view too: a click on a title changes them)
            computer->setModeId("tiles");
            computer->setSort(ExplorerComputerPage::Sort::Name, Qt::AscendingOrder);
            computer->setGrouped(true);
        }
        if(!views->columnsFor(QStringLiteral("computer:///"))) computer->setColumnWidths(ExplorerComputerPage(nullptr).columnWidths());
    }
    if(auto* home = page->homePage(); home && !views->columnsFor(QStringLiteral("home:///"))) {
        ExplorerHomePage fresh(nullptr);
        fresh.resize(home->size());
        fresh.grab(QRect(0, 0, 1, 1));   // (a widget that is not shown is only laid out when it is painted)
        home->setColumnWidths(fresh.columnWidths());
    }
}

// What a page shows is taken for a choice of the user each time something in it changes (MainWindow::onTabPageSortFilterChanged): every page shows the
// new values before anything else is touched, or the old ones would be saved again.
void updateSwitches(MainWindow* window, const Settings& settings) {
    const QList<TabPage*> pages = window->findChildren<TabPage*>();
    for(TabPage* page : pages) {
        if(page->hasCustomizedView() || page->hasInheritedCustomizedView()) continue;
        const QSignalBlocker quiet(page);
        page->setShowHidden(settings.showHidden());
        page->setSortFolderFirst(settings.sortFolderFirst());
        page->setSortHiddenLast(settings.sortHiddenLast());
        page->setSortCaseSensitive(settings.sortCaseSensitive());
    }
}

void updateWindow(MainWindow* window, Settings& settings, bool foldersForgotten) {
    // the split first: it makes the address bar again
    if(settings.splitView() != window->findChild<QAction*>(QStringLiteral("actionSplitView"))->isChecked())
        setChecked(window, "actionSplitView", settings.splitView(), "on_actionSplitView_triggered");
    setChecked(window, settings.pathBarButtons() ? "actionPathButtons" : "actionLocationBar", true,
               settings.pathBarButtons() ? "on_actionPathButtons_triggered" : "on_actionLocationBar_triggered");
    setChecked(window, "actionFilter", settings.showFilter(), "on_actionFilter_triggered");
    if(auto* pane = window->findChild<Fm::SidePane*>(QStringLiteral("sidePane")); pane && pane->mode() != settings.sidePaneMode()) pane->setMode(settings.sidePaneMode());
    if(auto* a = window->findChild<QAction*>(QStringLiteral("actionSidePane"))) a->setChecked(settings.isSidePaneVisible());
    QMetaObject::invokeMethod(window, "on_actionSidePane_triggered", Qt::DirectConnection, Q_ARG(bool, settings.isSidePaneVisible()));   // and its width
    if(auto* details = window->findChild<ExplorerDetailsPane*>()) {
        details->restorePaneWidth(settings.detailsPaneWidth());
        details->setPaneVisible(settings.detailsPaneVisible());
        if(settings.detailsPaneVisible()) details->setPage(window->currentPage());
    }
    const QList<TabPage*> pages = window->findChildren<TabPage*>();
    for(TabPage* page : pages) {
        if(foldersForgotten) {
            if(page->hasInheritedCustomizedView()) page->setCustomizedView(true);   // (only its own settings can be dropped)
            page->setCustomizedView(false);
        }
        resetPageColumns(page, foldersForgotten);
    }
    window->updateFromSettings(settings);
    window->applyExplorerFolderDefaults(settings, true, true);
}

// What a window that is open keeps until the program starts again.
struct OnlyAtStart {
    bool fullNames, shadowHidden, rounded;
    explicit OnlyAtStart(const Settings& s) : fullNames(s.showFullNames()), shadowHidden(s.shadowHidden()), rounded(s.roundedWindowCorners()) {}
    bool operator==(const OnlyAtStart&) const = default;
};

// The settings in memory were just reset: everything on the screen follows.
void showEverywhere(Application* app, bool foldersForgotten) {
    Settings& settings = app->settings();
    QList<QPointer<QWidget>> tops;   // (menus and tips of a window go while it changes)
    for(QWidget* top : QApplication::topLevelWidgets()) tops << top;
    for(const auto& top : std::as_const(tops)) if(auto* window = qobject_cast<MainWindow*>(top.data())) updateSwitches(window, settings);
    ExplorerTheme::apply(settings.themePreference());
    if(ExplorerIconTheme::windowsActive() != settings.windowsIconTheme()) app->setWindowsIconTheme(settings.windowsIconTheme());
    if(ExplorerIcons::downloadedIconsPreferred() != settings.preferDownloadedIcons()) app->setPreferDownloadedIcons(settings.preferDownloadedIcons());
    auto* home = ExplorerHomeStore::instance();
    home->setShowRecent(true);
    home->setShowFrequent(true);
    ExplorerSearchSession::syncIdleRefresh();
    for(const auto& top : std::as_const(tops)) if(auto* window = qobject_cast<MainWindow*>(top.data())) updateWindow(window, settings, foldersForgotten);
    for(const auto& top : std::as_const(tops)) if(auto* preferences = qobject_cast<PreferencesDialog*>(top.data())) preferences->reloadControls();
}

// ---- the question ----------------------------------------------------------------------------------------------------------------------------
// The message box has no check boxes of its own: these take the room it reserves for a data block, and take it again each time it is laid out anew
// (another font, another colour scheme).
class BoxOptions final : public QWidget {
public:
    BoxOptions(ExplorerMessageBox* box, bool menu) : QWidget(box), box_(box) {
        setObjectName(QStringLiteral("resetOptions"));
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(6);
        add("resetFolderViews", QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Também esquecer a exibição de cada pasta"));
        if(menu) add("resetContextMenu", QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Também apagar as personalizações do menu de contexto"));
        box_->reserveDataBlock(1, false);
        box_->ensureBuilt();
        setParent(box_->panel());
        box_->panel()->installEventFilter(this);
        fit();
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::LayoutRequest || event->type() == QEvent::Resize || event->type() == QEvent::Show) fit();
        return QWidget::eventFilter(watched, event);
    }

private:
    void add(const char* name, const QString& text) {
        auto* option = new QCheckBox(this);
        option->setObjectName(QLatin1String(name));
        option->setAccessibleName(text);
        layout()->addWidget(option);
        options_.append({option, text});
    }

    void fit() {
        if(fitting_) return;
        fitting_ = true;
        const auto done = qScopeGuard([this] { fitting_ = false; });
        auto* panel = box_->panel();
        if(const QString sheet = ExplorerDialogSkin::styleSheetFor(panel->dark()); sheet != styleSheet()) setStyleSheet(sheet);
        if(font() != panel->font()) setFont(panel->font());
        const int width = panel->dataRect().width();
        for(const auto& [option, text] : std::as_const(options_)) {
            option->ensurePolished();
            const int beside = option->style()->pixelMetric(QStyle::PM_IndicatorWidth, nullptr, option) + option->style()->pixelMetric(QStyle::PM_CheckBoxLabelSpacing, nullptr, option) + 8;
            if(const QString lines = FolderOptionsLook::wrapped(text, option->font(), width - beside); lines != option->text()) option->setText(lines);
        }
        layout()->activate();
        const int height = layout()->sizeHint().height();
        const int reserved = std::max(1, box_->spec().reserveDataLines), pitch = std::max(1, panel->dataRect().height() / reserved);
        if(const int lines = (height + pitch - 1) / pitch; lines != reserved) {
            box_->reserveDataBlock(lines, false);
            box_->ensureBuilt();
            box_->resize(panel->outerSize());
        }
        setGeometry(panel->dataRect().x(), panel->dataRect().y(), width, height);
        show();
        raise();
    }

    ExplorerMessageBox* const box_;
    QList<QPair<QCheckBox*, QString>> options_;
    bool fitting_ = false;
};

}  // namespace

QStringList backupsIn(const QString& profileDirectory) {
    static const QRegularExpression ours(QStringLiteral("^backup-\\d{8}-\\d{6}$"));
    return QDir(profileDirectory).entryList(QDir::Dirs | QDir::NoSymLinks | QDir::NoDotAndDotDot, QDir::Name).filter(ours);
}

Result run(const Choice& choice) {
    Result result;
    Application* app = theApp();
    if(!app) return result;
    Settings& settings = app->settings();
    const QString profile = settings.profileDir(settings.profileName());
    ExplorerQuickAccess::createProfile(profile);
    result.backup = newBackup(profile);
    const auto refuse = [&](const QString& why) {
        if(!result.backup.isEmpty()) QDir(result.backup).removeRecursively();
        result.backup.clear();
        result.error = why;
        return result;
    };
    const QString noCopy = QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Não foi possível guardar a cópia das configurações na pasta %1. Nada foi redefinido.").arg(profile);
    const QString notWritten = QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Não foi possível gravar as configurações na pasta %1. Nada foi redefinido.").arg(profile);
    if(result.backup.isEmpty()) return refuse(noCopy);
    // the copy has what is in use now, also the changes still waiting to be written
    ExplorerFolderViews::instance()->flush();
    ExplorerQuickAccess::flush();
    ExplorerHomeStore::instance()->flushNow();
    if(!settings.save()) return refuse(notWritten);
    if(!copyFiles(profile, choice, result.backup)) return refuse(noCopy);

    const OnlyAtStart before(settings);
    if(!settings.resetToDefaults(choice.folderViews)) return refuse(notWritten);
    result.done = true;
    result.nextStart = !(before == OnlyAtStart(settings));
    resetLibraries();
    ExplorerTransferDialog::forgetRememberedDetails();
    if(choice.contextMenu) {
        const QString menu = ExplorerMenuStore::filePath();
        for(const char* suffix : {"", ".bak", ".corrupt"}) QFile::remove(menu + QLatin1String(suffix));
        ExplorerMenuStore::invalidate();
    }
    resetFolderViews(profile, choice.folderViews);
    showEverywhere(app, choice.folderViews);
    ExplorerHomeStore::instance()->flushNow();
    settings.save();

    QStringList backups = backupsIn(profile);
    backups.removeAll(QFileInfo(result.backup).fileName());   // never the one just made, also when the clock was set back
    while(backups.size() > kBackupsKept - 1) QDir(profile + QLatin1Char('/') + backups.takeFirst()).removeRecursively();
    return result;
}

ExplorerMessageBox* createQuestion(QWidget* parent) {
    auto* box = new ExplorerMessageBox(parent);
    box->setObjectName(QStringLiteral("resetEverythingBox"));
    box->setSeverity(ExplorerMessageBox::Severity::Warning);
    box->setTitle(QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Redefinir tudo"));
    box->setTextFormat(Qt::PlainText);
    box->setText(QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Voltar todas as opções ao padrão?"));
    box->setInformativeText(QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Volta ao padrão: tudo o que está em Preferências e em Opções de Pasta, como o tema, os ícones, os painéis e a aparência das bibliotecas.\n\n"
                                "Não muda: o idioma, seus arquivos, os favoritos e as pastas fixadas, os itens recentes, os ícones já baixados, o gerenciador de arquivos padrão e a integração com outros aplicativos.\n\n"
                                "Uma cópia das configurações atuais é guardada antes."));
    box->addButton(QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Redefinir"), ExplorerMessageBox::Role::Destructive, kBoxReset);
    box->addButton(QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Cancelar"), ExplorerMessageBox::Role::Reject, kBoxCancel);
    box->setDefaultButton(kBoxCancel);
    box->setEscapeButton(kBoxCancel);
    new BoxOptions(box, ExplorerMenuStore::isCustomized());
    return box;
}

Choice choiceIn(const ExplorerMessageBox* question) {
    const auto ticked = [question](const char* name) {
        const auto* option = question->findChild<QCheckBox*>(QLatin1String(name));
        return option && option->isChecked();
    };
    return {ticked("resetFolderViews"), ticked("resetContextMenu")};
}

ExplorerMessageBox* createNotice(const Result& result, QWidget* parent) {
    auto* box = new ExplorerMessageBox(parent);
    box->setObjectName(QStringLiteral("resetEverythingNotice"));
    box->setSeverity(result.done ? ExplorerMessageBox::Severity::Information : ExplorerMessageBox::Severity::Warning);
    box->setTitle(QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Redefinir tudo"));
    box->setTextFormat(Qt::PlainText);
    if(result.done) {
        box->setText(QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Todas as opções voltaram ao padrão."));
        QString more = QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "A cópia das configurações anteriores está em:\n%1").arg(result.backup);
        if(result.nextStart) more += QStringLiteral("\n\n") + QCoreApplication::translate("PCManFM::ExplorerResetDefaults", "Os cantos da janela, os nomes completos dos arquivos e o esmaecimento dos itens ocultos só mudam por completo ao reiniciar o programa.");
        box->setInformativeText(more);
    }
    else box->setText(result.error);
    const int ok = box->addStandardButton(QMessageBox::Ok);
    box->setDefaultButton(ok);
    box->setEscapeButton(ok);
    return box;
}

void follow(const Settings* settings) {
    static bool following = false;
    Application* app = theApp();
    if(following || !app || settings != &app->settings()) return;
    following = true;
    // once the event loop runs, so that starting the program does not wait for it
    QMetaObject::invokeMethod(app, [app] {
        ExplorerQuickAccess::instance()->follow();
        QObject::connect(ExplorerQuickAccess::instance(), &ExplorerQuickAccess::settingsFileChanged, app, [app] {
            ExplorerScroll::setChoice(app->settings().refreshWheelScroll());   // how the wheel scrolls counts at once here too
            bool foldersForgotten = false;
            if(!app->settings().adoptReset(&foldersForgotten)) return;
            resetFolderViews(app->settings().profileDir(app->settings().profileName()), foldersForgotten);
            showEverywhere(app, foldersForgotten);
        });
    }, Qt::QueuedConnection);
}

}  // namespace ExplorerResetDefaults
}  // namespace PCManFM
