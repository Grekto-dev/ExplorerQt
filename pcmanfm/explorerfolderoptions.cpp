// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorersearchmodel.h"
#include "explorercontent.h"
#include "explorerfolderviews.h"
#include "explorerfolderoptions.h"

#include "application.h"
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorerhomestore.h"
#include "explorericons.h"
#include "explorericontheme.h"
#include "explorermenueditor.h"
#include "explorermessagebox.h"
#include "explorerthumbcache.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "tabpage.h"

#include <QCheckBox>
#include <QDir>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QGuiApplication>
#include <QScreen>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QTimer>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>
#include <optional>

namespace PCManFM {
namespace {

constexpr int kPageWidth = 376;    // client of the tab widget: the window is ~400 px wide (it grows with the text)
constexpr int kPageHeight = 468;   // ... and ~556 px high (was 487): rows breathe, nothing is squeezed at 120 % / 150 % text

struct Options {
    bool ownWindow, singleClick, hidden, iconsOnly, recursive, searchHidden;
    bool showRecent = true, showFrequent = true;   // Privacidade: the Home page's switches (ExplorerHomeStore, wave 19 integration)
    bool rememberViews = true;                     // "Lembrar as configurações de exibição de cada pasta" (wave 22; Windows default: on)
    bool operator==(const Options&) const = default;

    // Factory values of the same keys as Settings::Settings(); a static struct because constructing a
    // Settings probes GIO (trash:///) synchronously.
    static constexpr Options defaults() { return {false, false, false, false, false, false, true, true, true}; }

    static Options read(const Settings& settings) {
        return {settings.openActivatedFoldersInNewWindow(), settings.singleClick(), settings.showHidden(),
                !settings.showThumbnails(), settings.searchRecursive(), settings.searchhHidden(),
                ExplorerHomeStore::instance()->showRecent(), ExplorerHomeStore::instance()->showFrequent(),
                settings.rememberFolderViews()};
    }
};

class ExplorerFolderOptions final : public QDialog {
    Q_DECLARE_TR_FUNCTIONS(ExplorerFolderOptions)
public:
    explicit ExplorerFolderOptions(MainWindow* window) :
        QDialog(window, Qt::Dialog), window_(window),
        settings_(static_cast<Application*>(qApp)->settings()), saved_(Options::read(settings_)) {
        // Wave 19: an ordinary dialog. ExplorerDialogSkin dresses it like every other one (rounded Windows 11 frame, the X in the theme, Fluent controls,
        // light / dark of the application, also while it is open) and the app's ProxyStyle lays the buttons out the Windows way (OK, Cancel, Apply).
        setObjectName(QStringLiteral("explorerFolderOptions"));
        setWindowTitle(tr("Opções de Pasta"));
        setWindowModality(Qt::ApplicationModal);
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_AlwaysShowToolTips);

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(12, 10, 12, 12);
        root->setSpacing(10);
        // Not resizable (like the Windows property sheet) but never smaller than its content: the window follows the layout's size, at any font size,
        // DPR and style sheet (a fixed pixel size would clip the text at 120 % / 150 %).
        root->setSizeConstraint(QLayout::SetFixedSize);

        tabs_ = new QTabWidget;
        tabs_->setObjectName(QStringLiteral("folderOptionsTabWidget"));
        tabs_->tabBar()->setObjectName(QStringLiteral("folderOptionsTabs"));
        tabs_->tabBar()->setExpanding(false);
        tabs_->tabBar()->setUsesScrollButtons(false);
        tabs_->setMinimumSize(kPageWidth, kPageHeight);   // the height the text needs room for: about 15 % more than the old 487 px window
        root->addWidget(tabs_, 1);
        tabs_->addTab(generalPage(), tr("Geral"));
        tabs_->addTab(viewPage(), tr("Modo de Exibição"));
        tabs_->addTab(searchPage(), tr("Pesquisar"));
        tabs_->addTab(preferencesPage(), tr("Preferências"));

        auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply);
        box->button(QDialogButtonBox::Ok)->setText(tr("OK"));
        box->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));
        apply_ = box->button(QDialogButtonBox::Apply);
        apply_->setText(tr("Aplicar"));
        box->button(QDialogButtonBox::Ok)->setDefault(true);
        connect(box, &QDialogButtonBox::accepted, this, &ExplorerFolderOptions::accept);
        connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(apply_, &QPushButton::clicked, this, &ExplorerFolderOptions::apply);
        root->addWidget(box);

        loadControls(saved_);
        tabs_->tabBar()->setFocus(Qt::OtherFocusReason);
    }

protected:
    // Centred on the window it belongs to, kept inside the screen. (A move() in the constructor used the size BEFORE the layout had run, so the
    // dialog came out with its top-left corner at the window's centre and its bottom edge off a 1080 px screen.)
    void setVisible(bool visible) override {
        if(visible && !placed_) {
            placed_ = true;
            layout()->activate();
            place(size().expandedTo(layout()->totalMinimumSize()));
            // the dialog skin adds its frame right after the first show: centre again with the final size, unless the user already moved it
            QTimer::singleShot(0, this, [this] { if(isVisible() && pos() == placedAt_) place(frameSize()); });
        }
        QDialog::setVisible(visible);
    }
    void place(const QSize& size) {
        QRect r(QPoint(), size);
        r.moveCenter(window_->frameGeometry().center());
        const QScreen* screen = window_->screen() ? window_->screen() : QGuiApplication::primaryScreen();
        if(screen) {
            const QRect avail = screen->availableGeometry();
            r.moveLeft(qMax(avail.left(), qMin(r.left(), avail.right() + 1 - r.width())));
            r.moveTop(qMax(avail.top(), qMin(r.top(), avail.bottom() + 1 - r.height())));
        }
        move(r.topLeft());
        placedAt_ = pos();
    }
    // The group illustrations are drawn for the scheme in force: they follow it live.
    bool event(QEvent* event) override {
        if(event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::ThemeChange) refreshGroupGlyphs();
        return QDialog::event(event);
    }

    void accept() override {
        if(apply()) QDialog::accept();
    }

private:
    static QVBoxLayout* pageLayout(QWidget* page) {
        auto* layout = new QVBoxLayout(page);
        layout->setContentsMargins(14, 10, 14, 8);
        layout->setSpacing(6);
        return layout;
    }

    // Group illustrations follow the active icon set (ExplorerIcons name) AND the scheme in force (the dark artwork has light lips/strokes that vanish
    // on a light pane and the other way round); a legacy resource path still works. Names without such a file fall back to icon().
    static QPixmap groupGlyph(const QString& nameOrPath) {
        const bool dark = ExplorerDialogTheme::paletteIsDark();
        if(!nameOrPath.startsWith(QLatin1Char(':')) && ExplorerIcons::hasWindowsArt(nameOrPath)) return ExplorerIcons::icon(nameOrPath).pixmap(27, 27);   // the user's Windows icon
        const QString art = nameOrPath.startsWith(QLatin1Char(':')) ? nameOrPath : ExplorerIcons::resourcePath(nameOrPath, dark, 32);   // the 32 px hinted redrawn art (whole-pixel lip) scaled to 27, when the Windows theme has it
        const QIcon icon = art.isEmpty() ? ExplorerIcons::icon(nameOrPath) : QIcon(art);
        return icon.pixmap(27, 27);
    }

    static QVBoxLayout* group(QVBoxLayout* parent, const QString& caption, const QString& glyph = {}) {
        auto* box = new QGroupBox(caption);
        auto* layout = new QVBoxLayout(box);
        layout->setContentsMargins(glyph.isEmpty() ? 10 : 46, 5, 10, 6);
        if(!glyph.isEmpty()) {
            auto* illustration = new QLabel(box);
            illustration->setObjectName(QStringLiteral("folderOptionsGlyph"));
            illustration->setProperty("iconName", glyph);
            illustration->setPixmap(groupGlyph(glyph));
            illustration->setGeometry(10, 20, 28, 28);
        }
        layout->setSpacing(3);
        parent->addWidget(box);
        return layout;
    }

    static QLabel* note(const QString& text) {
        auto* label = new QLabel(text);
        label->setWordWrap(true);
        return label;
    }

    static void unavailable(QWidget* widget, const QString& reason) {
        widget->setEnabled(false);
        widget->setToolTip(reason);
        widget->setAccessibleDescription(reason);
    }

    template<class Button>
    Button* option(QBoxLayout* layout, const QString& text, const QString& name = {}, const QString& reason = {}) {
        auto* control = new Button(text);
        control->setObjectName(name);
        layout->addWidget(control);
        if(reason.isEmpty()) {
            connect(control, &QAbstractButton::toggled, this, &ExplorerFolderOptions::updateDirty);
        }
        else {
            unavailable(control, reason);
        }
        return control;
    }

    QPushButton* action(const QString& text, const QString& name) {
        auto* result = new QPushButton(text);
        result->setObjectName(name);
        result->setAutoDefault(false);
        return result;
    }

    template<class Restore>
    void restoreButton(QVBoxLayout* page, const QString& id, Restore restore) {
        auto* button = action(tr("Restaurar Padrões"), id);
        page->addWidget(button, 0, Qt::AlignRight);
        connect(button, &QPushButton::clicked, this, restore);
    }

    QWidget* generalPage() {
        auto* page = new QWidget;
        auto* layout = pageLayout(page);
        layout->setSpacing(6);   // (the old 487 px page squeezed this to 1 px between the groups; wave 19 gives the rows their room back)
        const auto tighten = [](QVBoxLayout* groupLayout) { groupLayout->setSpacing(3); };
        auto* startup = new QHBoxLayout;
        startup->addWidget(note(tr("Abrir o gerenciador de arquivos em:")), 1);
        auto* startValue = new QComboBox;
        startValue->setAccessibleName(tr("Abrir o gerenciador de arquivos em"));
        startValue->addItem(tr("Pasta pessoal"));
        unavailable(startValue, tr("As páginas Início e Este Computador não são opções de inicialização deste aplicativo."));
        startup->addWidget(startValue, 1);
        layout->addLayout(startup);

        auto* browse = group(layout, tr("Navegar nas pastas"), QStringLiteral("folder"));
        tighten(browse);
        sameWindow_ = option<QRadioButton>(browse, tr("Abrir pastas na mesma janela"));
        ownWindow_ = option<QRadioButton>(browse, tr("Abrir pastas em nova janela"), QStringLiteral("openOwnWindow"));
        ownWindow_->setToolTip(tr("Ao abrir um item de pasta na lista. A barra de endereço, a lateral, Abrir em nova aba e o item Abrir do menu de contexto não seguem esta opção."));

        auto* clicks = group(layout, tr("Clicar nos itens como a seguir"), QStringLiteral("text-document"));
        tighten(clicks);
        singleClick_ = option<QRadioButton>(clicks, tr("Clicar uma vez para abrir um item"), QStringLiteral("openSingleClick"));
        singleClick_->setToolTip(tr("O atraso para selecionar ao apontar é definido em Preferências."));
        auto* underlines = option<QCheckBox>(clicks, tr("Sublinhar títulos de ícones ao apontar"), {},
            tr("A seleção ao apontar pode ser configurada, mas sublinhar títulos não é suportado."));
        underlines->setContentsMargins(16, 0, 0, 0);
        doubleClick_ = option<QRadioButton>(clicks, tr("Clicar duas vezes para abrir um item"));

        auto* privacy = group(layout, tr("Privacidade"), QStringLiteral("documents"));
        privacy->setSpacing(3);
        showRecent_ = option<QCheckBox>(privacy, tr("Mostrar arquivos usados recentemente"), QStringLiteral("showRecentFiles"));
        showFrequent_ = option<QCheckBox>(privacy, tr("Mostrar pastas usadas frequentemente"), QStringLiteral("showFrequentFolders"));
        option<QCheckBox>(privacy, tr("Mostrar recomendações da conta"), {}, tr("Recomendações de nuvem e de conta online não estão disponíveis."));
        auto* history = new QHBoxLayout;
        history->addWidget(note(tr("Limpar arquivos e buscas recentes")), 1);
        clear_ = action(tr("Limpar"), QStringLiteral("clearAppHistory"));
        clear_->setToolTip(tr("Limpa os arquivos e buscas recentes do aplicativo. A limpeza é confirmada ao Aplicar ou pressionar OK; não afeta o histórico do sistema."));
        history->addWidget(clear_);
        privacy->addLayout(history);
        connect(clear_, &QPushButton::clicked, this, [this] { clearPending_ = true; updateDirty(); });
        layout->addStretch();
        restoreButton(layout, QStringLiteral("restoreGeneralDefaults"), [this] {
            const auto defaults = Options::defaults();
            (defaults.ownWindow ? ownWindow_ : sameWindow_)->setChecked(true);
            (defaults.singleClick ? singleClick_ : doubleClick_)->setChecked(true);
            showRecent_->setChecked(defaults.showRecent);
            showFrequent_->setChecked(defaults.showFrequent);
            restoreNewTab();
        });
        buildNewTabRow(layout);             // stacks above the restore button (takes the item just added)
        return page;
    }

    // Icon theme row (Appearance/IconTheme): "Tema de ícones: [Fluent (padrão) | Windows]  [Remover ícones baixados]"; the note is a tooltip here.
    // Self-contained like the rows around it, but IMMEDIATE (it does not wait for Apply / OK, nor does Restore Defaults touch it): selecting
    // Windows opens the disclaimer popup and downloads, so it cannot be a deferred change. Same control, same state as Preferences (they
    // follow ExplorerIconTheme::changed).
    void buildIconSetRow(QVBoxLayout* layout) {
        auto* row = new QHBoxLayout;
        row->setSpacing(8);
        auto* label = note(tr("Tema de ícones:"));
        iconTheme_ = new QComboBox;
        iconTheme_->setObjectName(QStringLiteral("iconTheme"));
        iconTheme_->setAccessibleName(tr("Tema de ícones"));
        iconTheme_->addItem(ExplorerIconTheme::comboFluentText(), QStringLiteral("fluent"));
        iconTheme_->addItem(ExplorerIconTheme::comboWindowsText(), QStringLiteral("windows"));
        iconTheme_->setToolTip(ExplorerIconTheme::windowsNote());
        removeIcons_ = action(ExplorerIconTheme::removeButtonText(), QStringLiteral("removeDownloadedIcons"));
        removeIcons_->setToolTip(tr("Volta ao tema Fluent e apaga os ícones do Windows baixados.") + QLatin1Char('\n') + ExplorerIconTheme::windowsNote());
        row->addWidget(label);
        row->addWidget(iconTheme_, 1);
        row->addWidget(removeIcons_);
        // The note "Os ícones do Windows são baixados após sua confirmação." is the tooltip and the accessible description of the combo and of
        // the button; Preferences shows it as a visible line.
        iconTheme_->setAccessibleDescription(ExplorerIconTheme::windowsNote());
        removeIcons_->setAccessibleDescription(ExplorerIconTheme::windowsNote());
        layout->addLayout(row);
        syncIconTheme();
        connect(iconTheme_, &QComboBox::activated, this, [this](int index) {
            if(index == 1) ExplorerIconTheme::requestWindows(this);
            else ExplorerIconTheme::useFluent();
            syncIconTheme();
            refreshGroupGlyphs();
        });
        connect(removeIcons_, &QPushButton::clicked, this, [this] { ExplorerIconTheme::removeDownloaded(); syncIconTheme(); refreshGroupGlyphs(); });
        connect(ExplorerIconTheme::instance(), &ExplorerIconTheme::changed, this, [this] { syncIconTheme(); refreshGroupGlyphs(); });
    }
    void syncIconTheme() {
        if(!iconTheme_) return;
        const QSignalBlocker block(iconTheme_);
        iconTheme_->setCurrentIndex(ExplorerIconTheme::windowsActive() ? 1 : 0);
        removeIcons_->setEnabled(ExplorerIconTheme::hasDownloaded());
    }
    // "Mostrar número de itens e espaço livre na barra de status" (Behavior/CenteredStatusInfo, default off). Self-contained like the two rows
    // above: own control, own saved value, own apply step (live: every window's status bar follows through MainWindow::updateFromSettings).
    void buildStatusInfoRow(QVBoxLayout* layout) {
        savedStatusInfo_ = settings_.centeredStatusInfo();
        statusInfo_ = option<QCheckBox>(layout, tr("Mostrar número de itens e espaço livre na barra de status"), QStringLiteral("centeredStatusInfo"));
        statusInfo_->setToolTip(tr("Mostra na barra de status, centralizado na janela, o número de itens da pasta e o espaço livre da unidade em que ela está (por exemplo, “9 itens, 52,5 GB livres”). Desmarcado, a barra mostra só o número de itens, à esquerda. Pastas virtuais, como Este Computador, não mostram espaço livre."));
        statusInfo_->setChecked(savedStatusInfo_);
    }
    // w20 (H6) "Abrir novas abas em: [Início | Esta pasta]" (Behavior/NewTabOpensHome, default Home as measured on Windows 11): what "+", Ctrl+T and the
    // double click on the tab strip open. Same shape as the rows around it: own control, own saved value, own apply step (read at each new tab: nothing to refresh).
    void buildNewTabRow(QVBoxLayout* layout) {
        savedNewTabHome_ = settings_.newTabOpensHome();
        auto* below = layout->takeAt(layout->count() - 1);
        auto* stack = new QVBoxLayout;
        stack->setSpacing(4);
        auto* row = new QHBoxLayout;
        row->setSpacing(8);
        auto* label = note(tr("Abrir novas abas em:"));
        newTab_ = new QComboBox;
        newTab_->setObjectName(QStringLiteral("newTabOpensHome"));
        newTab_->setAccessibleName(tr("Abrir novas abas em"));
        newTab_->addItem(tr("Início"), true);
        newTab_->addItem(tr("Esta pasta"), false);
        newTab_->setToolTip(tr("O que o botão +, Ctrl+T e o clique duplo na barra de abas abrem: a página Início ou a pasta da aba atual. Alt+Home sempre abre o Início."));
        row->addWidget(label);
        row->addWidget(newTab_, 1);
        stack->addLayout(row);
        stack->addItem(below);
        layout->addLayout(stack);
        newTab_->setCurrentIndex(savedNewTabHome_ ? 0 : 1);
        connect(newTab_, &QComboBox::currentIndexChanged, this, [this] { updateDirty(); });
    }
    void restoreNewTab() { if(newTab_) newTab_->setCurrentIndex(0); }   // default: Home
    bool newTabDirty() const { return newTab_ && newTab_->currentData().toBool() != savedNewTabHome_; }
    void applyNewTab() { if(newTabDirty()) settings_.setNewTabOpensHome(newTab_->currentData().toBool()); }

    void restoreStatusInfo() { if(statusInfo_) statusInfo_->setChecked(false); }   // default: off
    bool statusInfoDirty() const { return statusInfo_ && statusInfo_->isChecked() != savedStatusInfo_; }
    void applyStatusInfo() { if(statusInfoDirty()) settings_.setCenteredStatusInfo(statusInfo_->isChecked()); }   // the windows follow in apply()

    // The icon theme changes at once (see buildIconSetRow): Restore Defaults, Apply and OK leave it as it is.
    void refreshGroupGlyphs() {
        for(auto* glyph : findChildren<QLabel*>(QStringLiteral("folderOptionsGlyph")))
            glyph->setPixmap(groupGlyph(glyph->property("iconName").toString()));
    }

    // "Menus de contexto" row (context-menu style). Self-contained: own control, own saved value, own apply step.
    // On the "Modo de Exibição" page, next to the status info and icon theme rows (they were on the Geral page until 0.2.4).
    void buildContextMenuStyleRow(QVBoxLayout* layout) {
        savedClassicMenu_ = settings_.refreshClassicContextMenu();   // what the file says now, also when another process saved it
        auto* row = new QHBoxLayout;
        row->setSpacing(8);
        classicMenu_ = option<QCheckBox>(row, tr("Usar menus de contexto clássicos\n(sem a barra de ações)"), QStringLiteral("classicContextMenu"));
        customizeMenu_ = action(tr("Personalizar…"), QStringLiteral("customizeContextMenu"));
        customizeMenu_->setToolTip(tr("Personalizar menu de contexto…\nReordenar, adicionar entradas e subentradas com comandos próprios, exportar e importar."));
        customizeMenu_->setAccessibleName(tr("Personalizar menu de contexto"));
        connect(customizeMenu_, &QPushButton::clicked, this, [this] { showExplorerMenuEditor(this); });
        row->addWidget(customizeMenu_, 0, Qt::AlignVCenter);
        layout->addLayout(row);
        classicMenu_->setToolTip(tr("Abre direto o menu clássico ao clicar com o botão direito, em vez do menu com a barra de ações. Vale para todas as janelas abertas."));
        classicMenu_->setChecked(savedClassicMenu_);
    }
    void restoreContextMenuStyle() { if(classicMenu_) classicMenu_->setChecked(false); }
    bool contextMenuStyleDirty() const { return classicMenu_ && classicMenu_->isChecked() != savedClassicMenu_; }
    // Menus are built at every popup, so no window needs refreshing.
    void applyContextMenuStyle() {
        if(!contextMenuStyleDirty()) return;
        settings_.setClassicContextMenu(classicMenu_->isChecked());   // the saved value follows only a successful save (apply())
    }

    QWidget* viewPage() {
        auto* page = new QWidget;
        auto* layout = pageLayout(page);
        auto* mode = group(layout, tr("Modos de exibição de pasta"), QStringLiteral("folder"));
        mode->addWidget(note(tr("Use o modo atual em todas as pastas e esqueça o modo e a classificação lembrados em cada uma. Não apaga as colunas salvas.")));
        auto* modeButtons = new QHBoxLayout;
        modeButtons->addStretch();
        auto* useCurrent = action(tr("Aplicar às Pastas"), QStringLiteral("applyFolderView"));
        auto* resetFolders = action(tr("Redefinir Pastas"), QStringLiteral("resetFolderView"));
        resetFolders->setToolTip(tr("Restaura o modo de exibição padrão e esquece o modo e a classificação lembrados em cada pasta."));
        // This PC, Home and the Recycle Bin have views of their own, which are not for the folders
        const TabPage* shown = window_->currentPage();
        useCurrent->setEnabled(shown && !shown->isComputerPage() && !shown->isHomePage() && !explorerIsTrashRoot(shown->path()));
        modeButtons->addWidget(useCurrent);
        modeButtons->addWidget(resetFolders);
        mode->addLayout(modeButtons);
        connect(useCurrent, &QPushButton::clicked, this, [this] {
            if(auto* current = window_->currentPage()) {
                pendingView_ = Settings::FolderViewDefault{current->nearestExplorerViewModeId(), static_cast<Fm::FolderModel::ColumnId>(current->sortColumn()), current->sortOrder()};
            }
            updateDirty();
        });
        connect(resetFolders, &QPushButton::clicked, this, [this] {
            pendingView_ = Settings::FolderViewDefault{};   // the folders forget what they had; the default chosen in Preferences stays
            updateDirty();
        });

        auto* advanced = new QLabel(tr("Configurações avançadas:"));
        layout->addWidget(advanced);
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setMinimumHeight(180);   // grows with the page, scrolls when the text needs more
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setAccessibleName(advanced->text());
        auto* items = new QWidget;
        items->setObjectName(QStringLiteral("folderOptionsAdvancedList"));
        auto* list = new QVBoxLayout(items);
        list->setContentsMargins(8, 4, 8, 4);
        list->setSpacing(3);
        list->addWidget(new QLabel(tr("Arquivos e Pastas")));
        option<QCheckBox>(list, tr("Exibir atributos de criptografia e compactação NTFS"), {},
                          tr("A opção depende de recursos do NTFS que este aplicativo não integra."));
        option<QCheckBox>(list, tr("Mostrar notificações do provedor de sincronização"), {},
                          tr("Provedores de armazenamento em nuvem não estão integrados."));
        option<QCheckBox>(list, tr("Ocultar arquivos protegidos do sistema operacional"), {},
                          tr("A proteção de arquivos do sistema não é configurada aqui."));
        auto* hiddenGroup = new QWidget;
        auto* hiddenItems = new QVBoxLayout(hiddenGroup);
        hiddenItems->setContentsMargins(13, 0, 0, 0);
        hiddenItems->setSpacing(3);
        list->addWidget(new QLabel(tr("Pastas e arquivos ocultos")));
        showHidden_ = option<QRadioButton>(hiddenItems, tr("Mostrar arquivos e pastas ocultos"), QStringLiteral("showHiddenFolders"));
        hideHidden_ = option<QRadioButton>(hiddenItems, tr("Não mostrar arquivos e pastas ocultos"));
        showHidden_->setToolTip(tr("Define o padrão das pastas sem exibição personalizada."));
        list->addWidget(hiddenGroup);
        alwaysIcons_ = option<QCheckBox>(list, tr("Sempre mostrar ícones, nunca miniaturas"), QStringLiteral("alwaysIcons"));
        // w78: the thumbnail cache of the freedesktop spec (~/.cache/thumbnails, shared with other programs). Its own row like the status-info one
        // (not part of `Options`): unticked = the cache is neither read nor written and, on Apply / OK, deleted after a confirmation.
        savedThumbCache_ = settings_.thumbnailCacheEnabled();
        thumbCache_ = option<QCheckBox>(list, tr("Guardar miniaturas em cache"), QStringLiteral("thumbnailCache"));
        thumbCache_->setToolTip(tr("As miniaturas ficam em ~/.cache/thumbnails e são usadas também por outros programas. Ao desmarcar e aplicar, esse cache é apagado."));
        thumbCache_->setChecked(savedThumbCache_);
        connect(thumbCache_, &QCheckBox::toggled, this, [this] { purgeConfirmed_ = false; });
        rememberViews_ = option<QCheckBox>(list, tr("Lembrar as configurações de exibição de cada pasta"), QStringLiteral("rememberFolderViews"));
        rememberViews_->setToolTip(tr("Ligado: o modo (Ícones, Lista, Detalhes…) e a classificação escolhidos em cada pasta voltam quando ela é aberta de novo."));
        option<QCheckBox>(list, tr("Restaurar janelas de pastas anteriores no logon"), {},
                          tr("O aplicativo não controla o logon; reabrir abas do próprio aplicativo é uma opção nas Preferências."));
        option<QCheckBox>(list, tr("Mostrar bibliotecas"), {}, tr("As bibliotecas não estão disponíveis."));
        list->addStretch();
        scroll->setWidget(items);
        layout->addWidget(scroll);
        buildStatusInfoRow(layout);         // the rows that used to sit at the bottom of the Geral page (moved here, same controls and names)
        buildIconSetRow(layout);
        buildContextMenuStyleRow(layout);
        restoreButton(layout, QStringLiteral("restoreViewDefaults"), [this] {
            const auto defaults = Options::defaults();
            restoreContextMenuStyle();
            restoreStatusInfo();
            (defaults.hidden ? showHidden_ : hideHidden_)->setChecked(true);
            alwaysIcons_->setChecked(defaults.iconsOnly);
            if(thumbCache_) thumbCache_->setChecked(true);   // default: the cache is kept (re-ticking never deletes or restores anything)
            rememberViews_->setChecked(defaults.rememberViews);
            pendingView_.reset();
            updateDirty();
        });
        layout->addStretch();
        return page;
    }

    QWidget* searchPage() {
        auto* page = new QWidget;
        auto* layout = pageLayout(page);
        auto* engine = group(layout, tr("Como pesquisar"));
        engine->addWidget(note(tr("A caixa da barra pesquisa a pasta atual e todas as subpastas, pelo nome e pelo texto dos documentos.")));
        option<QCheckBox>(engine, tr("Usar o índice de pesquisa do sistema"), QStringLiteral("windowsSearchIndexer"),
            tr("O aplicativo não usa um indexador de pesquisa do sistema."));

        // p12: what the recursive search keeps between searches (no index, no daemon: docs/fidelity/search.md)
        auto* speed = group(layout, tr("Pesquisas mais rápidas"));
        savedTextCache_ = settings_.searchTextCache();
        savedTextCacheMb_ = settings_.searchTextCacheMb();
        savedIdleRefresh_ = settings_.searchIdleRefresh();
        textCache_ = option<QCheckBox>(speed, tr("Guardar o texto dos documentos para pesquisas mais rápidas"), QStringLiteral("searchTextCache"));
        textCache_->setToolTip(tr("O texto de PDFs e documentos já lidos fica em ~/.cache/explorerqt/search. Ao desmarcar e aplicar, esse cache é apagado."));
        textCache_->setChecked(savedTextCache_);
        auto* sizeRow = new QHBoxLayout;
        auto* sizeLabel = note(tr("Tamanho máximo (MB):"));
        textCacheMb_ = new QSpinBox;
        textCacheMb_->setObjectName(QStringLiteral("searchTextCacheMb"));
        textCacheMb_->setRange(16, 16384);
        textCacheMb_->setValue(savedTextCacheMb_);
        textCacheMb_->setAccessibleName(tr("Tamanho máximo (MB):"));
        connect(textCacheMb_, &QSpinBox::valueChanged, this, &ExplorerFolderOptions::updateDirty);
        auto* clearCache = action(tr("Limpar"), QStringLiteral("searchTextCacheClear"));
        clearCache->setToolTip(tr("Apaga agora o texto guardado dos documentos."));
        connect(clearCache, &QPushButton::clicked, this, [] { ExplorerSearchSession::clearCacheAsync(); });
        sizeRow->addWidget(sizeLabel, 1);
        sizeRow->addWidget(textCacheMb_);
        sizeRow->addWidget(clearCache);
        speed->addLayout(sizeRow);
        idleRefresh_ = option<QCheckBox>(speed, tr("Atualizar em segundo plano as pastas pesquisadas quando o computador estiver ocioso"), QStringLiteral("searchIdleRefresh"));
        idleRefresh_->setChecked(savedIdleRefresh_);

        auto* search = group(layout, tr("Ao localizar arquivos (sem índice)"));
        recursive_ = option<QCheckBox>(search, tr("Pesquisar também nas subpastas"), QStringLiteral("searchRecursive"));
        searchHidden_ = option<QCheckBox>(search, tr("Incluir arquivos e pastas ocultos"), QStringLiteral("searchHidden"));
        option<QCheckBox>(search, tr("Pesquisar dentro de arquivos compactados (ZIP, CAB…)"), {},
            tr("A busca não lê o interior de arquivos compactados."));
        option<QCheckBox>(search, tr("Pesquisar com assistente virtual e nuvem"), {},
            tr("A busca não usa assistentes virtuais nem serviços de conta na nuvem."));
        restoreButton(layout, QStringLiteral("restoreSearchDefaults"), [this] {
            const auto defaults = Options::defaults();
            recursive_->setChecked(defaults.recursive);
            searchHidden_->setChecked(defaults.searchHidden);
        });
        layout->addStretch();
        return page;
    }

    // "Preferências": the Preferences window (Application::preferences, the same one the advanced menu opens) is reachable from here too.
    // Windows 11's Folder Options has no such tab: the button is the whole page, with one line saying what it opens.
    QWidget* preferencesPage() {
        auto* page = new QWidget;
        auto* layout = pageLayout(page);
        auto* what = group(layout, tr("Preferências do aplicativo"));
        what->addWidget(note(tr("Comportamento, exibição, interface do usuário, miniaturas, volume e as demais configurações avançadas do aplicativo.")));
        auto* open = action(tr("Abrir Preferências…"), QStringLiteral("openPreferences"));
        open->setToolTip(tr("Abre a janela de Preferências sobre esta. As alterações feitas aqui continuam pendentes até Aplicar ou OK."));
        open->setAccessibleDescription(open->toolTip());
        connect(open, &QPushButton::clicked, this, &ExplorerFolderOptions::openPreferences);
        what->addWidget(open, 0, Qt::AlignLeft);
        layout->addStretch();
        return page;
    }

    // Stacked MODAL over this window (Windows' property sheets open their child dialogs this way): this window and its pending choices stay as they are, OK /
    // Cancel / Apply here are untouched, Esc closes only the top one. There is never a second Preferences window: one that is already up is raised.
    void openPreferences() {
        // w20 (D1): a Preferences window opened earlier WITHOUT an owner (from the menu) is not just raised -- Folder Options is application-modal, so it would
        // stay visible and inert: Application::preferences makes it this window's modal child.
        static_cast<Application*>(qApp)->preferences(QString(), this);
        for(auto* widget : QApplication::topLevelWidgets()) {
            if(auto* prefs = qobject_cast<PreferencesDialog*>(widget); prefs && prefs->isVisible() && preferences_.data() != prefs) {
                preferences_ = prefs;
                connect(prefs, &QObject::destroyed, this, [this] { QTimer::singleShot(0, this, [this] { refreshAfterPreferences(); }); });
            }
        }
    }
    // Preferences may have changed the keys shown here: reload the controls unless the user has pending choices on this page (those win; Apply only
    // writes what differs from `saved_`, so it cannot put an old value back over a key Preferences wrote).
    void refreshAfterPreferences() {
        if(apply_ && !apply_->isEnabled()) {
            saved_ = Options::read(settings_);
            savedClassicMenu_ = settings_.refreshClassicContextMenu();
            savedStatusInfo_ = settings_.centeredStatusInfo();
            savedNewTabHome_ = settings_.newTabOpensHome();
            loadControls(saved_);
            if(newTab_) newTab_->setCurrentIndex(savedNewTabHome_ ? 0 : 1);
            if(classicMenu_) classicMenu_->setChecked(savedClassicMenu_);
            if(statusInfo_) statusInfo_->setChecked(savedStatusInfo_);
            savedThumbCache_ = settings_.thumbnailCacheEnabled();
            if(thumbCache_) thumbCache_->setChecked(savedThumbCache_);
            updateDirty();
        }
    }

    Options controls() const {
        return {ownWindow_->isChecked(), singleClick_->isChecked(), showHidden_->isChecked(),
                alwaysIcons_->isChecked(), recursive_->isChecked(), searchHidden_->isChecked(),
                showRecent_->isChecked(), showFrequent_->isChecked(), rememberViews_->isChecked()};
    }

    void loadControls(const Options& options) {
        (options.ownWindow ? ownWindow_ : sameWindow_)->setChecked(true);
        (options.singleClick ? singleClick_ : doubleClick_)->setChecked(true);
        (options.hidden ? showHidden_ : hideHidden_)->setChecked(true);
        alwaysIcons_->setChecked(options.iconsOnly);
        recursive_->setChecked(options.recursive);
        searchHidden_->setChecked(options.searchHidden);
        showRecent_->setChecked(options.showRecent);
        showFrequent_->setChecked(options.showFrequent);
        rememberViews_->setChecked(options.rememberViews);
        updateDirty();
    }

    void updateDirty() {
        if(!apply_) return;
        apply_->setEnabled(controls() != saved_ || pendingView_.has_value() || clearPending_ || contextMenuStyleDirty()
                               || statusInfoDirty() || newTabDirty() || thumbCacheDirty() || searchCacheDirty());
        clear_->setText(clearPending_ ? tr("Pendente") : tr("Limpar"));
        // Like Windows' Limpar it is always available (the system's own recent list is not countable here): it only waits for Apply / OK.
        clear_->setEnabled(!clearPending_);
    }

    bool thumbCacheDirty() const { return thumbCache_ && thumbCache_->isChecked() != savedThumbCache_; }
    bool searchCacheDirty() const {
        return textCache_ && (textCache_->isChecked() != savedTextCache_ || textCacheMb_->value() != savedTextCacheMb_ || idleRefresh_->isChecked() != savedIdleRefresh_);
    }

    // Unticking the cache deletes it, and the folder is shared with other programs: ask first. Cancel = nothing is applied (the box goes back to
    // ticked, the other pending choices stay pending), so the cache, the key and the live switch keep their values.
    bool confirmThumbCachePurge() {
        QString where = ExplorerThumbCache::defaultRoot();
        const QString home = QDir::homePath();
        if(!home.isEmpty() && home != QLatin1String("/") && where.startsWith(home + QLatin1Char('/'))) {
            where = QLatin1Char('~') + where.mid(home.size());
        }
        ExplorerMessageBox box(this);
        box.setObjectName(QStringLiteral("thumbnailCachePurgeBox"));
        box.setProfile(ExplorerMessageBox::Profile::Shell);
        box.setSeverity(ExplorerMessageBox::Severity::Warning);
        box.setTitle(tr("Opções de Pasta"));
        box.setTextFormat(Qt::PlainText);
        box.setText(tr("Apagar as miniaturas guardadas em cache?"));
        box.setInformativeText(tr("Os arquivos de miniaturas em %1 serão apagados. Outros programas usam a mesma pasta: as miniaturas deles também serão apagadas e precisarão ser geradas de novo, o que torna a primeira abertura de cada pasta mais lenta.").arg(where));
        const int erase = box.addButton(tr("Apagar miniaturas"), ExplorerMessageBox::Role::Destructive);
        const int cancel = box.addButton(tr("Cancelar"), ExplorerMessageBox::Role::Reject);
        box.setDefaultButton(cancel);
        box.setEscapeButton(cancel);
        return box.exec() == erase;
    }

    bool apply() {
        if(!apply_->isEnabled()) return true;
        const bool purgeCache = thumbCacheDirty() && savedThumbCache_ && !thumbCache_->isChecked();
        if(purgeCache && !purgeConfirmed_) {
            if(!confirmThumbCachePurge()) {
                thumbCache_->setChecked(true);
                return false;
            }
            purgeConfirmed_ = true;
        }
        const auto chosen = controls();
        const bool hiddenChanged = chosen.hidden != saved_.hidden;
        const bool liveSettingsChanged = chosen.singleClick != saved_.singleClick || chosen.iconsOnly != saved_.iconsOnly || statusInfoDirty();
        if(chosen.ownWindow != saved_.ownWindow) settings_.setOpenActivatedFoldersInNewWindow(chosen.ownWindow);
        if(chosen.singleClick != saved_.singleClick) settings_.setSingleClick(chosen.singleClick);
        if(hiddenChanged) settings_.setShowHidden(chosen.hidden);
        if(chosen.iconsOnly != saved_.iconsOnly) settings_.setShowThumbnails(!chosen.iconsOnly);
        if(chosen.rememberViews != saved_.rememberViews) settings_.setRememberFolderViews(chosen.rememberViews);
        if(pendingView_) {   // Windows' "Aplicar às Pastas" / "Redefinir Pastas": the view of every folder, the remembered ones included
            if(!pendingView_->mode.isEmpty()) settings_.setFolderViewDefault(*pendingView_);
            ExplorerFolderViews::instance()->clear();   // modes, sorts and (wave 26) the columns of every folder
            settings_.setCustomColumnWidths(Settings::defaultColumnWidths());
            settings_.setHiddenColumns({});
        }
        applyContextMenuStyle();
        applyStatusInfo();
        applyNewTab();
        if(thumbCacheDirty()) settings_.setThumbnailCacheEnabled(thumbCache_->isChecked());   // live at once (this process' windows and dialogs)
        const bool dropTextCache = textCache_ && savedTextCache_ && !textCache_->isChecked();
        if(textCache_) {
            settings_.setSearchTextCache(textCache_->isChecked());
            settings_.setSearchTextCacheMb(textCacheMb_->value());
            settings_.setSearchIdleRefresh(idleRefresh_->isChecked());
            savedTextCache_ = textCache_->isChecked();
            savedTextCacheMb_ = textCacheMb_->value();
            savedIdleRefresh_ = idleRefresh_->isChecked();
        }
        if(dropTextCache) ExplorerSearchSession::clearCacheAsync();   // off = nothing kept: the stored text goes too
        ExplorerSearchSession::syncIdleRefresh();
        if(chosen.recursive != saved_.recursive) settings_.setSearchRecursive(chosen.recursive);
        if(chosen.searchHidden != saved_.searchHidden) settings_.setSearchhHidden(chosen.searchHidden);
        // The Home page's own state (ExplorerHomeStore, its own file): the page, when open, follows the store's signals.
        auto* home = ExplorerHomeStore::instance();
        if(chosen.showRecent != saved_.showRecent) home->setShowRecent(chosen.showRecent);
        if(chosen.showFrequent != saved_.showFrequent) home->setShowFrequent(chosen.showFrequent);
        if(clearPending_) {
            settings_.clearRecentFiles();
            settings_.clearSearchHistory();
            home->clearHistory();
        }
        for(auto* widget : QApplication::topLevelWidgets()) {
            if(auto* window = qobject_cast<MainWindow*>(widget)) {
                if(liveSettingsChanged) window->updateFromSettings(settings_);
                if(hiddenChanged || pendingView_) window->applyExplorerFolderDefaults(settings_, hiddenChanged, pendingView_.has_value());
            }
        }
        if(liveSettingsChanged || pendingView_ || chosen.rememberViews != saved_.rememberViews) {
            // Same tail as the legacy thumbnails action; a no-op while this build has no desktop manager.
            if(liveSettingsChanged) static_cast<Application*>(qApp)->updateDesktopsFromSettings(false);
            for(auto* widget : QApplication::topLevelWidgets()) {
                if(auto* prefs = qobject_cast<PreferencesDialog*>(widget)) prefs->syncFolderOptions();
            }
        }
        if(!settings_.save()) {
            // The choices are live in this session but not on disk: stay dirty so Apply/OK retry.
            auto* box = new QMessageBox(QMessageBox::Warning, tr("Opções de Pasta"),
                tr("Não foi possível gravar as configurações. As alterações valem só nesta sessão; verifique a permissão da pasta de configuração e tente Aplicar novamente."),
                QMessageBox::Ok, this);
            box->setObjectName(QStringLiteral("folderOptionsSaveError"));
            box->setAttribute(Qt::WA_DeleteOnClose);
            box->open();
            return false;
        }
        // Only now, with the choice on disk: delete the cache (a failed save left the box dirty, so a retry deletes then)
        if(purgeCache) {
            purgeConfirmed_ = false;
            ExplorerThumbCache::purgeAsync(ExplorerThumbCache::defaultRoot(), qApp, [](const ExplorerThumbCache::Result& r) {
                if(r.refused) {
                    qWarning("thumbnail cache not deleted: %s", qPrintable(r.error));
                }
                else {
                    qInfo("thumbnail cache deleted: %d files (%d entries left alone, %d errors)", r.deleted, r.ignored, r.errors);
                }
            });
        }
        savedThumbCache_ = settings_.thumbnailCacheEnabled();
        pendingView_.reset();
        clearPending_ = false;
        saved_ = Options::read(settings_);
        savedClassicMenu_ = settings_.classicContextMenu();
        savedStatusInfo_ = settings_.centeredStatusInfo();
        savedNewTabHome_ = settings_.newTabOpensHome();
        loadControls(saved_);
        return true;
    }

    MainWindow* const window_;
    Settings& settings_;
    Options saved_;
    std::optional<Settings::FolderViewDefault> pendingView_;   // "Aplicar às Pastas" (the new default) / "Redefinir Pastas" (no mode: keep the default) waiting for Apply
    bool clearPending_ = false;
    bool placed_ = false;
    QPoint placedAt_;
    QCheckBox* classicMenu_ = nullptr;
    QPushButton* customizeMenu_ = nullptr;
    bool savedClassicMenu_ = false;
    QComboBox* iconTheme_ = nullptr;
    QPushButton* removeIcons_ = nullptr;
    QCheckBox* statusInfo_ = nullptr;
    bool savedStatusInfo_ = false;
    QCheckBox* thumbCache_ = nullptr;
    QCheckBox* textCache_ = nullptr;
    QCheckBox* idleRefresh_ = nullptr;
    QSpinBox* textCacheMb_ = nullptr;
    bool savedTextCache_ = true, savedIdleRefresh_ = false;
    int savedTextCacheMb_ = 256;
    bool savedThumbCache_ = true;
    bool purgeConfirmed_ = false;
    QComboBox* newTab_ = nullptr;
    bool savedNewTabHome_ = true;
    QTabWidget* tabs_ = nullptr;
    QPointer<QDialog> preferences_;
    QPushButton *apply_ = nullptr, *clear_ = nullptr;
    QRadioButton *sameWindow_, *ownWindow_, *singleClick_, *doubleClick_, *showHidden_, *hideHidden_;
    QCheckBox *rememberViews_ = nullptr, *alwaysIcons_, *recursive_, *searchHidden_, *showRecent_ = nullptr, *showFrequent_ = nullptr;
};

} // namespace

void showExplorerFolderOptions(MainWindow* window) {
    if(!window) return;
    for(auto* widget : QApplication::topLevelWidgets()) {
        if(auto* dialog = dynamic_cast<ExplorerFolderOptions*>(widget); dialog && dialog->isVisible()) {
            dialog->raise();
            dialog->activateWindow();
            return;
        }
    }
    (new ExplorerFolderOptions(window))->show();
}

} // namespace PCManFM
