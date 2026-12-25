// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorersearchmodel.h"
#include "explorerfolderviews.h"
#include "explorerfolderoptions.h"

#include "application.h"
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorerfolderoptionslook.h"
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
#include <QKeyEvent>
#include <QScreen>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QTimer>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>
#include <optional>

namespace PCManFM {
namespace {

namespace Look = FolderOptionsLook;

// The measured property sheet (docs/fidelity/folder-options-look.md): a 382 x 488 window at 100 %. Numbers in the page builders are pixels of that
// capture; `u_` turns them into pixels at the application's text size.
constexpr int kSheetWidth = 366, kSheetHeight = 412;   // tabs + page
constexpr int kGroupGap = 19;                          // from the lower line of a group to the upper line of the next one

struct Options {
    bool ownWindow, singleClick, hidden, iconsOnly, recursive, searchHidden;
    bool showRecent = true, showFrequent = true;   // Privacidade: the Home page's switches (ExplorerHomeStore, wave 19 integration)
    bool rememberViews = true;                     // "Lembrar as configurações de exibição de cada pasta" (wave 22; Windows default: on)
    bool operator==(const Options&) const = default;

    // Factory values of the same keys as Settings::Settings(); a static struct because constructing a
    // Settings probes GIO (trash:///) synchronously.
    static constexpr Options defaults() { return {false, false, false, false, false, false, true, true, true}; }
    static constexpr Fm::FolderView::ViewMode defaultViewMode() { return Fm::FolderView::DetailedListMode; }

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
        setProperty("explorerPropertySheet", true);   // the skin paints one flat body (#F0F0F0) down to the buttons

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        // Not resizable (like the Windows property sheet) but never smaller than its content: the window follows the layout's size, at any font size,
        // DPR and style sheet (a fixed pixel size would clip the text at 120 % / 150 %).
        root->setSizeConstraint(QLayout::SetFixedSize);

        // One child carries the font (8 pt under the 9 pt title) and the style sheet of the property sheet: both reach every control, and neither
        // reaches the windows opened over this one (they are children of the dialog, not of `sheet_`).
        sheet_ = new QWidget;
        sheet_->setObjectName(QStringLiteral("folderOptionsSheet"));
        sheet_->setFont(u_.font);
        root->addWidget(sheet_);
        auto* sheet = new QVBoxLayout(sheet_);
        sheet->setContentsMargins(u_.margins(6, 7, 7, 8));
        sheet->setSpacing(u_(8));

        tabs_ = new Look::TabWidget(u_);
        tabs_->setObjectName(QStringLiteral("folderOptionsTabWidget"));
        tabs_->tabBar()->setObjectName(QStringLiteral("folderOptionsTabs"));
        tabs_->tabBar()->setExpanding(false);
        tabs_->tabBar()->setUsesScrollButtons(false);
        tabs_->setFont(u_.font);
        tabs_->tabBar()->setFont(u_.font);
        tabs_->setMinimumSize(u_(kSheetWidth), u_(kSheetHeight));
        auto* tabsRow = new QHBoxLayout;
        tabsRow->setContentsMargins(u_.margins(0, 0, 1, 0));   // the buttons end one pixel beyond the page
        tabsRow->addWidget(tabs_);
        sheet->addLayout(tabsRow, 1);
        tabs_->addTab(generalPage(), tr("Geral"));
        tabs_->addTab(viewPage(), tr("Modo de Exibição"));
        tabs_->addTab(searchPage(), tr("Pesquisar"));

        auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply);
        box->button(QDialogButtonBox::Ok)->setText(tr("OK"));
        box->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));
        apply_ = box->button(QDialogButtonBox::Apply);
        apply_->setText(tr("Aplicar"));
        connect(box, &QDialogButtonBox::accepted, this, &ExplorerFolderOptions::accept);
        connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(apply_, &QPushButton::clicked, this, &ExplorerFolderOptions::apply);
        box->layout()->setSpacing(u_(8));
        box->layout()->setContentsMargins(0, 0, 0, 0);
        sheet->addWidget(box);
        box->button(QDialogButtonBox::Ok)->setDefault(true);   // once it is in the dialog: that makes it the button the default comes back to
        applySheet();
        auto* cue = new Look::FocusCue(sheet_);
        for(auto* control : sheet_->findChildren<QWidget*>()) {
            if((qobject_cast<QAbstractButton*>(control) && !control->property("listRow").toBool()) || qobject_cast<QComboBox*>(control)) cue->watch(control);
        }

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
    // The sheet follows the scheme in force live (the pictures and the tabs read it at every paint).
    bool event(QEvent* event) override {
        if((event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::ThemeChange) && sheet_) applySheet();
        return QDialog::event(event);
    }
    void applySheet() {
        const bool dark = ExplorerDialogTheme::paletteIsDark();
        if(sheetScheme_ != int(dark)) {
            sheetScheme_ = int(dark);
            sheet_->setStyleSheet(Look::styleSheet(dark, u_));
        }
        refreshGroupGlyphs();
    }
    // The settings list is a tree in Windows: the up and down arrows walk its rows (they never choose a radio button on the way; Space does).
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() != QEvent::KeyPress || !advancedRows_.contains(qobject_cast<QAbstractButton*>(watched))) return QDialog::eventFilter(watched, event);
        const int key = static_cast<QKeyEvent*>(event)->key();
        if(key != Qt::Key_Up && key != Qt::Key_Down && key != Qt::Key_Home && key != Qt::Key_End) return QDialog::eventFilter(watched, event);
        QList<QAbstractButton*> rows;
        for(auto* row : std::as_const(advancedRows_)) if(row->isEnabled()) rows << row;
        const int at = rows.indexOf(static_cast<QAbstractButton*>(watched));
        const int to = key == Qt::Key_Home ? 0 : key == Qt::Key_End ? rows.size() - 1 : qBound(0, at + (key == Qt::Key_Down ? 1 : -1), int(rows.size()) - 1);
        rows.at(to)->setFocus(Qt::TabFocusReason);
        advanced_->ensureWidgetVisible(rows.at(to), 0, u_(2));
        advanced_->horizontalScrollBar()->setValue(advanced_->horizontalScrollBar()->minimum());
        return true;
    }

    void accept() override {
        if(apply()) QDialog::accept();
    }

private:
    // `left` and `right` are the distances from the inside of the page to the lines of its groups.
    QVBoxLayout* pageLayout(QWidget* page, int left, int top, int right, int bottom) const {
        auto* layout = new QVBoxLayout(page);
        layout->setContentsMargins(u_.margins(left, top, right, bottom));
        layout->setSpacing(0);
        return layout;
    }
    int titleHalf() const { return QFontMetrics(u_.font).height() / 2; }   // a group's line runs through the middle of its title

    // A group whose upper line is `gap` px below what precedes it. `text` = from its left line to the first column, `top` / `bottom` = room inside.
    QVBoxLayout* group(QVBoxLayout* parent, const QString& caption, int gap, const QMargins& room) const {
        auto* box = new QGroupBox(caption);
        auto* layout = new QVBoxLayout(box);
        layout->setContentsMargins(u_.margins(room.left(), room.top(), room.right(), room.bottom()));
        layout->setSpacing(0);
        parent->addSpacing(qMax(0, u_(gap) - 1 - titleHalf()));
        parent->addWidget(box);
        return layout;
    }
    // Room up to the lower line of a group that is taller than its rows (`inside` = px between its two lines, `used` = what is there).
    void fillGroup(QVBoxLayout* groupLayout, int inside, int used) const { groupLayout->addSpacing(qMax(u_(7), u_(inside) - used)); }

    static QLabel* note(const QString& text) {
        auto* label = new QLabel(text);
        label->setWordWrap(true);
        return label;
    }
    // A caption that shares its row with a control: QLabel asks for the width of a nicely balanced paragraph and would widen the page. Its longest word
    // is enough, the layout gives it the rest of the row.
    QLabel* caption(const QString& text) const {
        auto* label = note(text);
        const QFontMetrics fm(u_.font);
        int word = 0;
        for(const auto& part : text.split(QLatin1Char(' '))) word = qMax(word, fm.horizontalAdvance(part));
        label->setMinimumWidth(word + 2);
        QSizePolicy policy = label->sizePolicy();
        policy.setHorizontalPolicy(QSizePolicy::Ignored);
        label->setSizePolicy(policy);
        return label;
    }

    static void unavailable(QWidget* widget, const QString& reason) {
        widget->setEnabled(false);
        widget->setToolTip(reason);
        widget->setAccessibleDescription(reason);
    }

    // A check box or radio button in a row of `rowHeight_` px, its caption broken at `wrapWidth_` (0 = one line).
    template<class Button>
    Button* option(QBoxLayout* layout, const QString& text, const QString& name = {}, const QString& reason = {}) {
        const QString caption = Look::wrapped(text, u_.font, u_(wrapWidth_));
        auto* control = new Look::Mark<Button>(caption);
        control->setObjectName(name);
        const QFontMetrics fm(u_.font);
        const int more = int(caption.count(QLatin1Char('\n')));
        control->setMinimumHeight(qMax(u_(rowHeight_), fm.height()) + more * fm.lineSpacing());
        if(more > 0) control->setProperty("rowHeight", rowHeight_);   // the box stays on the first line
        layout->addWidget(control);
        if(reason.isEmpty()) {
            connect(control, &QAbstractButton::toggled, this, &ExplorerFolderOptions::updateDirty);
        }
        else {
            unavailable(control, reason);
        }
        return control;
    }

    // Rows of the settings list: 16 px, one step of 19 px per level (level 1 = the first folder).
    void advancedHeader(QVBoxLayout* list, int level, const QString& text, Look::Picture::Kind kind) const {
        auto* row = new QHBoxLayout;
        row->setContentsMargins(u_.margins(1 + 19 * (level - 1), 0, 4, 0));
        row->setSpacing(u_(4));
        row->addWidget(new Look::Picture(kind, u_(16)));
        auto* label = new QLabel(text);
        label->setMinimumHeight(u_(16));
        row->addWidget(label, 1);
        list->addLayout(row);
    }
    template<class Button>
    Button* advancedRow(QVBoxLayout* list, int level, const QString& text, const QString& name = {}, const QString& reason = {}) {
        auto* row = new QHBoxLayout;
        row->setContentsMargins(u_.margins(3 + 19 * (level - 1), 0, 4, 0));
        auto* control = option<Button>(row, text, name, reason);
        row->addStretch();
        list->addLayout(row);
        control->setProperty("listRow", true);   // its focus is the blue row of the tree
        advancedRows_ << control;
        control->installEventFilter(this);
        return control;
    }

    QPushButton* action(const QString& text, const QString& name) {
        auto* result = new QPushButton(text);
        result->setObjectName(name);
        result->setAutoDefault(true);   // as in Windows the blue border and Enter go with the focus; without one they are OK's
        return result;
    }

    template<class Restore>
    QPushButton* restoreButton(const QString& id, Restore restore) {
        auto* button = action(tr("Restaurar Padrões"), id);
        connect(button, &QPushButton::clicked, this, restore);
        return button;
    }
    void addRestoreRow(QVBoxLayout* page, QPushButton* restore, int right, QWidget* atStart = nullptr) const {
        auto* row = new QHBoxLayout;
        row->setContentsMargins(u_.margins(0, 0, right, 0));
        if(atStart) row->addWidget(atStart);
        row->addStretch();
        row->addWidget(restore);
        page->addLayout(row);
    }
    // Rows that Windows does not have and that move to Preferences: one block per page, outside the measured layout.
    static QVBoxLayout* movedRows(QVBoxLayout* page, int index) {
        auto* block = new QWidget;
        block->setObjectName(QStringLiteral("folderOptionsMovedRows"));
        auto* rows = new QVBoxLayout(block);
        rows->setContentsMargins(0, 6, 0, 6);
        rows->setSpacing(4);
        page->insertWidget(index, block);
        return rows;
    }

    QWidget* generalPage() {
        auto* page = new QWidget;
        auto* layout = pageLayout(page, 14, 6, 21, 6);
        rowHeight_ = 21;
        wrapWidth_ = 250;
        auto* startup = new QHBoxLayout;
        startup->setSpacing(u_(6));
        startup->addStrut(u_(30));
        startup->addWidget(caption(tr("Abrir o gerenciador de arquivos em:")), 1);
        auto* startValue = new QComboBox;
        startValue->setMinimumWidth(u_(178));
        startValue->setAccessibleName(tr("Abrir o gerenciador de arquivos em"));
        startValue->addItem(tr("Pasta pessoal"));
        unavailable(startValue, tr("As páginas Início e Este Computador não são opções de inicialização deste aplicativo."));
        auto* startColumn = new QVBoxLayout;
        startColumn->setSpacing(0);
        startColumn->addSpacing(u_(6));
        startColumn->addWidget(startValue);
        startup->addLayout(startColumn);
        startup->setAlignment(startColumn, Qt::AlignTop);
        layout->addLayout(startup);

        auto* browse = group(layout, tr("Navegar nas pastas"), 8, {50, 6, 7, 5});
        (new Look::Picture(Look::Picture::Window, u_(32), browse->parentWidget()))->pin(u_(10), titleHalf() + u_(14));
        sameWindow_ = option<QRadioButton>(browse, tr("Abrir pastas na mesma janela"));
        ownWindow_ = option<QRadioButton>(browse, tr("Abrir pastas em nova janela"), QStringLiteral("openOwnWindow"));
        ownWindow_->setToolTip(tr("Ao abrir um item de pasta na lista. A barra de endereço, a lateral, Abrir em nova aba e o item Abrir do menu de contexto não seguem esta opção."));

        auto* clicks = group(layout, tr("Clicar nos itens como a seguir"), kGroupGap, {50, 9, 7, 5});
        (new Look::Picture(Look::Picture::Click, u_(32), clicks->parentWidget()))->pin(u_(10), titleHalf() + u_(15));
        rowHeight_ = 20;
        singleClick_ = option<QRadioButton>(clicks, tr("Clicar uma vez para abrir um item"), QStringLiteral("openSingleClick"));
        singleClick_->setToolTip(tr("O atraso para selecionar ao apontar é definido em Preferências."));
        auto* underlineRow = new QWidget;   // its own parent: not one of the two exclusive choices
        auto* underline = new QVBoxLayout(underlineRow);
        underline->setContentsMargins(u_.margins(19, 0, 0, 0));
        rowHeight_ = 16;
        wrapWidth_ -= 19;
        option<QRadioButton>(underline, tr("Sublinhar títulos de ícones ao apontar"), QStringLiteral("underlineOnHover"),
            tr("A seleção ao apontar pode ser configurada, mas sublinhar títulos não é suportado."));
        rowHeight_ = 21;
        wrapWidth_ += 19;
        clicks->addWidget(underlineRow);
        doubleClick_ = option<QRadioButton>(clicks, tr("Clicar duas vezes para abrir um item"));

        auto* privacy = group(layout, tr("Privacidade"), kGroupGap, {50, 6, 7, 7});
        (new Look::Picture(Look::Picture::History, u_(32), privacy->parentWidget()))->pin(u_(10), titleHalf() + u_(10));
        showRecent_ = option<QCheckBox>(privacy, tr("Mostrar arquivos usados recentemente"), QStringLiteral("showRecentFiles"));
        showFrequent_ = option<QCheckBox>(privacy, tr("Mostrar pastas usadas frequentemente"), QStringLiteral("showFrequentFolders"));
        option<QCheckBox>(privacy, tr("Mostrar recomendações da conta"), {}, tr("Recomendações de nuvem e de conta online não estão disponíveis."));
        privacy->addSpacing(u_(3));
        auto* history = new QHBoxLayout;
        history->setSpacing(u_(6));
        history->addWidget(caption(tr("Limpar arquivos e buscas recentes")), 1, Qt::AlignTop);
        clear_ = action(tr("Limpar"), QStringLiteral("clearAppHistory"));
        clear_->setToolTip(tr("Limpa os arquivos e buscas recentes do aplicativo. A limpeza é confirmada ao Aplicar ou pressionar OK; não afeta o histórico do sistema."));
        history->addWidget(clear_, 0, Qt::AlignTop);
        privacy->addLayout(history);
        connect(clear_, &QPushButton::clicked, this, [this] { clearPending_ = true; updateDirty(); });

        const int movedAt = layout->count();
        layout->addSpacing(u_(2));
        layout->addStretch();   // the buttons of the page sit at its lower edge
        auto* restore = restoreButton(QStringLiteral("restoreGeneralDefaults"), [this] {
            const auto defaults = Options::defaults();
            (defaults.ownWindow ? ownWindow_ : sameWindow_)->setChecked(true);
            (defaults.singleClick ? singleClick_ : doubleClick_)->setChecked(true);
            showRecent_->setChecked(defaults.showRecent);
            showFrequent_->setChecked(defaults.showFrequent);
            restoreNewTab();
        });
        // The link takes the free corner beside the button, or its own line above when the two captions are too long for one.
        auto* link = preferencesLink();
        const QFontMetrics fm(u_.font);
        const bool together = fm.horizontalAdvance(link->text()) + qMax(u_(92), fm.horizontalAdvance(restore->text())) + u_(6 + 14 + 8) <= u_(327);
        if(!together) layout->addWidget(link, 0, Qt::AlignLeft);
        addRestoreRow(layout, restore, 2, together ? link : nullptr);

        buildNewTabRow(movedRows(layout, movedAt));   // on its way to Preferences: delete this line (and `movedAt`) with the row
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
        layout->addLayout(row);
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
        for(auto* glyph : findChildren<QWidget*>(QStringLiteral("folderOptionsGlyph"))) glyph->update();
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
        auto* layout = pageLayout(page, 18, 0, 16, 0);
        auto* mode = group(layout, tr("Modos de exibição de pasta"), 16, {14, 7, 14, 8});
        (new Look::Picture(Look::Picture::FolderView, u_(32), mode->parentWidget()))->pin(u_(16), titleHalf() + u_(16));
        auto* what = new QHBoxLayout;
        what->setContentsMargins(u_.margins(54, 0, 0, 0));   // beside the picture; long buttons may run under it
        what->addStrut(u_(52));
        what->addWidget(caption(tr("Você pode aplicar este modo de exibição (como Detalhes ou Ícones) a todas as pastas.")), 1, Qt::AlignTop);
        mode->addLayout(what);
        auto* modeButtons = new QHBoxLayout;
        modeButtons->setSpacing(u_(17));
        modeButtons->addStretch();
        auto* useCurrent = action(tr("Aplicar às Pastas"), QStringLiteral("applyFolderView"));
        useCurrent->setToolTip(tr("Usa o modo atual em todas as pastas e esquece o modo, a classificação e as colunas lembrados em cada uma."));
        auto* resetFolders = action(tr("Redefinir Pastas"), QStringLiteral("resetFolderView"));
        resetFolders->setToolTip(tr("Restaura o modo de exibição padrão e esquece o modo e a classificação lembrados em cada pasta."));
        modeButtons->addWidget(useCurrent);
        modeButtons->addWidget(resetFolders);
        mode->addLayout(modeButtons);
        connect(useCurrent, &QPushButton::clicked, this, [this] {
            if(auto* current = window_->currentPage()) {
                pendingMode_ = current->viewMode();
                pendingModeId_ = current->explorerViewModeId() ? QByteArray(current->explorerViewModeId()) : QByteArray();
            }
            updateDirty();
        });
        connect(resetFolders, &QPushButton::clicked, this, [this] {
            pendingMode_ = Options::defaultViewMode();
            pendingModeId_.clear();
            updateDirty();
        });

        auto* advanced = new QLabel(tr("Configurações avançadas:"));
        advanced->setMinimumHeight(u_(17));
        layout->addSpacing(u_(8));
        layout->addWidget(advanced);
        advanced_ = new QScrollArea;
        advanced_->setObjectName(QStringLiteral("folderOptionsAdvanced"));
        advanced_->setWidgetResizable(true);
        advanced_->setFrameShape(QFrame::StyledPanel);
        advanced_->setFixedHeight(u_(195));   // longer captions and more rows scroll, both ways, as in Windows
        advanced_->setMinimumWidth(u_(320));
        advanced_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        advanced_->setFocusPolicy(Qt::NoFocus);
        advanced_->setAccessibleName(advanced->text());
        auto* items = new QWidget;
        items->setObjectName(QStringLiteral("folderOptionsAdvancedList"));
        auto* list = new QVBoxLayout(items);
        list->setContentsMargins(0, 0, 0, u_(2));
        list->setSpacing(0);
        rowHeight_ = 16;
        wrapWidth_ = 0;
        advancedHeader(list, 1, tr("Arquivos e Pastas"), Look::Picture::Folder);
        advancedRow<QCheckBox>(list, 2, tr("Exibir atributos de criptografia e compactação NTFS"), {},
                               tr("A opção depende de recursos do NTFS que este aplicativo não integra."));
        advancedRow<QCheckBox>(list, 2, tr("Mostrar notificações do provedor de sincronização"), {},
                               tr("Provedores de armazenamento em nuvem não estão integrados."));
        advancedRow<QCheckBox>(list, 2, tr("Ocultar arquivos protegidos do sistema operacional"), {},
                               tr("A proteção de arquivos do sistema não é configurada aqui."));
        advancedHeader(list, 2, tr("Pastas e arquivos ocultos"), Look::Picture::Folder);
        showHidden_ = advancedRow<QRadioButton>(list, 3, tr("Mostrar arquivos e pastas ocultos"), QStringLiteral("showHiddenFolders"));
        hideHidden_ = advancedRow<QRadioButton>(list, 3, tr("Não mostrar arquivos e pastas ocultos"));
        showHidden_->setToolTip(tr("Define o padrão das pastas sem exibição personalizada."));
        advancedRow<QCheckBox>(list, 2, tr("Restaurar janelas de pastas anteriores no logon"), {},
                               tr("O aplicativo não controla o logon; reabrir abas do próprio aplicativo é uma opção nas Preferências."));
        alwaysIcons_ = advancedRow<QCheckBox>(list, 2, tr("Sempre mostrar ícones, nunca miniaturas"), QStringLiteral("alwaysIcons"));
        // w78: the thumbnail cache of the freedesktop spec (~/.cache/thumbnails, shared with other programs). Its own row like the status-info one
        // (not part of `Options`): unticked = the cache is neither read nor written and, on Apply / OK, deleted after a confirmation.
        savedThumbCache_ = settings_.thumbnailCacheEnabled();
        thumbCache_ = advancedRow<QCheckBox>(list, 2, tr("Guardar miniaturas em cache"), QStringLiteral("thumbnailCache"));
        thumbCache_->setToolTip(tr("As miniaturas ficam em ~/.cache/thumbnails e são usadas também por outros programas. Ao desmarcar e aplicar, esse cache é apagado."));
        thumbCache_->setChecked(savedThumbCache_);
        connect(thumbCache_, &QCheckBox::toggled, this, [this] { purgeConfirmed_ = false; });
        rememberViews_ = advancedRow<QCheckBox>(list, 2, tr("Lembrar as configurações de exibição de cada pasta"), QStringLiteral("rememberFolderViews"));
        rememberViews_->setToolTip(tr("Ligado: o modo (Ícones, Lista, Detalhes…) e a classificação escolhidos em cada pasta voltam quando ela é aberta de novo."));
        advancedHeader(list, 1, tr("Painel de navegação"), Look::Picture::FolderTree);
        advancedRow<QCheckBox>(list, 2, tr("Mostrar bibliotecas"), {}, tr("Cada biblioteca é mostrada ou ocultada na página Bibliotecas das Preferências."));
        list->addStretch();
        advanced_->setWidget(items);
        layout->addWidget(advanced_);
        layout->addSpacing(u_(17));
        addRestoreRow(layout, restoreButton(QStringLiteral("restoreViewDefaults"), [this] {
            const auto defaults = Options::defaults();
            restoreContextMenuStyle();
            restoreStatusInfo();
            (defaults.hidden ? showHidden_ : hideHidden_)->setChecked(true);
            alwaysIcons_->setChecked(defaults.iconsOnly);
            if(thumbCache_) thumbCache_->setChecked(true);   // default: the cache is kept (re-ticking never deletes or restores anything)
            rememberViews_->setChecked(defaults.rememberViews);
            pendingMode_.reset();
            updateDirty();
        }), 1);
        const int movedAt = layout->count();
        layout->addStretch();

        // On their way to Preferences: delete this block with the rows.
        rowHeight_ = 21;
        auto* moved = movedRows(layout, movedAt);
        buildStatusInfoRow(moved);
        buildIconSetRow(moved);
        buildContextMenuStyleRow(moved);
        return page;
    }

    QWidget* searchPage() {
        auto* page = new QWidget;
        auto* layout = pageLayout(page, 14, 0, 14, 6);
        rowHeight_ = 21;
        wrapWidth_ = 288;
        auto* engine = group(layout, tr("Como pesquisar"), 19, {18, 10, 7, 0});
        engine->parentWidget()->setToolTip(tr("A caixa da barra pesquisa a pasta atual e todas as subpastas, pelo nome e pelo texto dos documentos."));
        auto* index = option<QCheckBox>(engine, tr("Usar o índice de pesquisa do sistema"), QStringLiteral("windowsSearchIndexer"),
            tr("O aplicativo não usa um indexador de pesquisa do sistema."));
        fillGroup(engine, 41, index->minimumHeight());

        rowHeight_ = 18;
        auto* search = group(layout, tr("Ao localizar arquivos (sem índice)"), 20, {18, 9, 7, 0});
        recursive_ = option<QCheckBox>(search, tr("Pesquisar também nas subpastas"), QStringLiteral("searchRecursive"));
        searchHidden_ = option<QCheckBox>(search, tr("Incluir arquivos e pastas ocultos"), QStringLiteral("searchHidden"));
        auto* archives = option<QCheckBox>(search, tr("Pesquisar dentro de arquivos compactados (ZIP, CAB…)"), {},
            tr("A busca não lê o interior de arquivos compactados."));
        fillGroup(search, 78, recursive_->minimumHeight() + searchHidden_->minimumHeight() + archives->minimumHeight());

        // p12: what the recursive search keeps between searches (no index, no daemon: docs/fidelity/search.md). Windows has nothing below the
        // second group: ours goes there and leaves the measured ones where they are.
        auto* speed = group(layout, tr("Pesquisas mais rápidas"), 20, {18, 10, 7, 9});
        savedTextCache_ = settings_.searchTextCache();
        savedTextCacheMb_ = settings_.searchTextCacheMb();
        savedIdleRefresh_ = settings_.searchIdleRefresh();
        textCache_ = option<QCheckBox>(speed, tr("Guardar o texto dos documentos para pesquisas mais rápidas"), QStringLiteral("searchTextCache"));
        textCache_->setToolTip(tr("O texto de PDFs e documentos já lidos fica em ~/.cache/explorerqt/search. Ao desmarcar e aplicar, esse cache é apagado."));
        textCache_->setChecked(savedTextCache_);
        auto* sizeRow = new QHBoxLayout;
        sizeRow->setContentsMargins(u_.margins(17, 2, 0, 2));
        sizeRow->setSpacing(u_(8));
        auto* sizeLabel = caption(tr("Tamanho máximo (MB):"));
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

        layout->addSpacing(u_(10));
        addRestoreRow(layout, restoreButton(QStringLiteral("restoreSearchDefaults"), [this] {
            const auto defaults = Options::defaults();
            recursive_->setChecked(defaults.recursive);
            searchHidden_->setChecked(defaults.searchHidden);
        }), 1);
        layout->addStretch();
        return page;
    }

    // The way to the Preferences window (Application::preferences, the same one the advanced menu opens). Windows 11's Folder Options has no such page, so
    // it is not a tab: a link in the free corner of Geral, left of "Restaurar Padrões", in every other respect the button it always was.
    QPushButton* preferencesLink() {
        auto* open = action(tr("Abrir Preferências…"), QStringLiteral("openPreferences"));
        open->setToolTip(tr("Abre a janela de Preferências sobre esta. As alterações feitas aqui continuam pendentes até Aplicar ou OK."));
        open->setAccessibleDescription(open->toolTip());
        open->setCursor(Qt::PointingHandCursor);
        connect(open, &QPushButton::clicked, this, &ExplorerFolderOptions::openPreferences);
        return open;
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
        apply_->setEnabled(controls() != saved_ || pendingMode_.has_value() || clearPending_ || contextMenuStyleDirty()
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
        if(pendingMode_) {   // Windows' "Aplicar às Pastas" / "Redefinir Pastas": the mode of every folder, the remembered ones included
            settings_.setViewMode(*pendingMode_);
            settings_.setExplorerViewModeDefault(pendingModeId_);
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
                if(hiddenChanged || pendingMode_) window->applyExplorerFolderDefaults(settings_, hiddenChanged, pendingMode_.has_value());
            }
        }
        if(liveSettingsChanged || pendingMode_) {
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
        pendingMode_.reset();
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
    std::optional<Fm::FolderView::ViewMode> pendingMode_;
    QByteArray pendingModeId_;   // Explorer id of the mode (empty = the plain default)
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
    const Look::Scale u_;
    QWidget* sheet_ = nullptr;
    int sheetScheme_ = -1;
    int rowHeight_ = 21, wrapWidth_ = 0;   // of the options the page builder is adding
    QScrollArea* advanced_ = nullptr;
    QList<QAbstractButton*> advancedRows_;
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
