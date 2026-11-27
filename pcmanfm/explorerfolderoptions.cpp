// SPDX-License-Identifier: GPL-2.0-or-later
#include "explorerfolderoptions.h"

#include "application.h"
#include "explorericons.h"
#include "explorercleanicon.h"
#include "explorericontheme.h"
#include "explorermenueditor.h"
#include "mainwindow.h"
#include "preferencesdialog.h"
#include "tabpage.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QStyleOptionButton>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QStyleFactory>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWindow>
#include <optional>

namespace PCManFM {
namespace {

struct Options {
    bool ownWindow, singleClick, hidden, iconsOnly, recursive, searchHidden;
    bool operator==(const Options&) const = default;

    // Factory values of the same keys as Settings::Settings(); a static struct because constructing a
    // Settings probes GIO (trash:///) synchronously.
    static constexpr Options defaults() { return {false, false, false, false, false, false}; }
    static constexpr Fm::FolderView::ViewMode defaultViewMode() { return Fm::FolderView::DetailedListMode; }

    static Options read(const Settings& settings) {
        return {settings.openActivatedFoldersInNewWindow(), settings.singleClick(), settings.showHidden(),
                !settings.showThumbnails(), settings.searchRecursive(), settings.searchhHidden()};
    }
};

class OptionsCheckBox;

class OptionsStyle final : public QProxyStyle {
public:
    OptionsStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}
    // Defined after OptionsCheckBox: skips the style's own indicator of a check box that is about to paint the redrawn SVG.
    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const override;
    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget,
                  QStyleHintReturn* result) const override {
        if(hint == SH_DialogButtonLayout) return QDialogButtonBox::WinLayout;
        if(hint == SH_DialogButtonBox_ButtonsHaveIcons) return 0;   // Windows' OK / Cancelar / Aplicar are text only
        return QProxyStyle::styleHint(hint, option, widget, result);
    }
};

// Keep the indicator on the light surface even if a platform style draws a dark one.
class OptionsCheckBox final : public QCheckBox {
public:
    using QCheckBox::QCheckBox;
    bool paintsArtIndicator() const { return artIndicator_; }
private:
    bool artIndicator_ = false;
protected:
    void paintEvent(QPaintEvent* event) override {
        if(const QIcon art = ExplorerCleanIcon::checkboxArt(this); !art.isNull()) {
            // Label, mnemonic and focus are the style's own (QCheckBox::paintEvent, identical to the Fluent path); only the
            // indicator is withheld (OptionsStyle::drawPrimitive) and replaced by the SVG, over the real page background.
            artIndicator_ = true;
            QCheckBox::paintEvent(event);
            artIndicator_ = false;
            QStyleOptionButton button;
            initStyleOption(&button);
            const QRect r = style()->subElementRect(QStyle::SE_CheckBoxIndicator, &button, this);
            QPainter p(this);
            art.paint(&p, QRect(r.topLeft() + QPoint((r.width() - 13) / 2, (r.height() - 13) / 2), QSize(13, 13)));
            return;
        }
        QCheckBox::paintEvent(event);
        QStyleOptionButton button;
        initStyleOption(&button);
        const auto r = style()->subElementRect(QStyle::SE_CheckBoxIndicator, &button, this);
        QPainter p(this);
        const QColor accent(0, 103, 185);
        p.setPen(isChecked() ? accent : QColor(isEnabled() ? 0x6b6b6b : 0x999999));
        p.setBrush(isChecked() ? accent : QColor(isEnabled() ? 0xffffff : 0xf0f0f0));
        p.drawRect(r.adjusted(0, 0, -1, -1));
        if(isChecked()) {
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(Qt::white, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const auto c = r.center();
            const QPoint check[] = {c + QPoint(-3, 0), c + QPoint(-1, 2), c + QPoint(4, -3)};
            p.drawPolyline(check, 3);
        }
    }
};

void OptionsStyle::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const {
    if(element == PE_IndicatorCheckBox) {
        if(const auto* box = dynamic_cast<const OptionsCheckBox*>(widget); box && box->paintsArtIndicator()) return;
    }
    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

class ExplorerFolderOptions final : public QDialog {
    Q_DECLARE_TR_FUNCTIONS(ExplorerFolderOptions)
public:
    explicit ExplorerFolderOptions(MainWindow* window) :
        QDialog(window, Qt::Dialog | Qt::FramelessWindowHint), window_(window),
        settings_(static_cast<Application*>(qApp)->settings()), saved_(Options::read(settings_)) {
        setObjectName(QStringLiteral("explorerFolderOptions"));
        setWindowTitle(tr("Opções de Pasta"));
        setWindowModality(Qt::ApplicationModal);
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_AlwaysShowToolTips);
        setFixedSize(380, 487);

        auto* lightStyle = new OptionsStyle;
        lightStyle->setParent(this);
        setStyle(lightStyle);
        auto light = lightStyle->standardPalette();
        light.setColor(QPalette::Window, QColor(0xf0, 0xf0, 0xf0));
        light.setColor(QPalette::Base, Qt::white);
        light.setColor(QPalette::AlternateBase, QColor(0xf7, 0xf7, 0xf7));
        light.setColor(QPalette::Button, QColor(0xf0, 0xf0, 0xf0));
        light.setColor(QPalette::Light, Qt::white);
        light.setColor(QPalette::Midlight, QColor(0xe3, 0xe3, 0xe3));
        light.setColor(QPalette::Mid, QColor(0xb5, 0xb5, 0xb5));
        light.setColor(QPalette::Dark, QColor(0x86, 0x86, 0x86));
        for(const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) {
            light.setColor(role, QColor(0x16, 0x16, 0x16));
            light.setColor(QPalette::Disabled, role, QColor(0x67, 0x67, 0x67));
        }
        light.setColor(QPalette::Highlight, QColor(0x00, 0x67, 0xb9));
        light.setColor(QPalette::Accent, QColor(0x00, 0x67, 0xb9));
        setPalette(light);
        auto textFont = window->font();
        textFont.setPixelSize(11);
        setFont(textFont);

        auto* root = new QVBoxLayout(this);
        root->setContentsMargins(7, 0, 7, 8);
        root->setSpacing(7);
        title_ = new QWidget;
        title_->setObjectName(QStringLiteral("folderOptionsTitle"));
        title_->setFixedHeight(31);
        title_->installEventFilter(this);
        auto* heading = new QHBoxLayout(title_);
        heading->setContentsMargins(3, 0, 0, 0);
        auto* titleText = new QLabel(windowTitle());
        titleText->setAttribute(Qt::WA_TransparentForMouseEvents);
        heading->addWidget(titleText, 1);
        auto* close = new QPushButton(QStringLiteral("×"));
        close->setObjectName(QStringLiteral("folderOptionsClose"));
        close->setAccessibleName(tr("Fechar"));
        close->setToolTip(tr("Fechar"));
        close->setFixedSize(24, 23);
        close->setAutoDefault(false);
        // Keep the caption close accessible without making it the initial focus.
        close->setFocusPolicy(Qt::ClickFocus);
        connect(close, &QPushButton::clicked, this, &QDialog::reject);
        heading->addWidget(close);
        root->addWidget(title_);

        auto* tabs = new QTabWidget;
        tabs->tabBar()->setObjectName(QStringLiteral("folderOptionsTabs"));
        tabs->tabBar()->setExpanding(false);
        tabs->tabBar()->setUsesScrollButtons(false);
        root->addWidget(tabs, 1);
        tabs->addTab(generalPage(), tr("Geral"));
        tabs->addTab(viewPage(), tr("Modo de Exibição"));
        tabs->addTab(searchPage(), tr("Pesquisar"));

        auto* box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::Apply);
        box->button(QDialogButtonBox::Ok)->setText(tr("OK"));
        box->button(QDialogButtonBox::Cancel)->setText(tr("Cancelar"));
        apply_ = box->button(QDialogButtonBox::Apply);
        apply_->setText(tr("Aplicar"));
        for(auto* action : box->buttons()) action->setFixedSize(73, 21);
        box->button(QDialogButtonBox::Ok)->setDefault(true);
        connect(box, &QDialogButtonBox::accepted, this, &ExplorerFolderOptions::accept);
        connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(apply_, &QPushButton::clicked, this, &ExplorerFolderOptions::apply);
        root->addWidget(box);

        // Scope the light palette/style to this legacy-looking panel, not the shell or the desktop.
        for(auto* child : findChildren<QWidget*>()) {
            child->setStyle(lightStyle);
            child->setPalette(light);
        }
        setStyleSheet(QStringLiteral(R"(
            QDialog#explorerFolderOptions { background:#f0f0f0; border:1px solid #d4d4d4; }
            QWidget#folderOptionsTitle { background:#eef3f7; }
            QLabel, QGroupBox, QRadioButton, QCheckBox, QPushButton, QComboBox { color:#161616; }
            QComboBox:disabled { background:#f8f8f8; border:1px solid #d0d0d0; color:#676767; padding-left:4px; }
            QComboBox#iconTheme { background:#fdfdfd; color:#161616; border:1px solid #8a8a8a; border-radius:3px; padding-left:4px; }
            QComboBox#iconTheme QAbstractItemView { background:#ffffff; color:#161616; selection-background-color:#cce4f7; selection-color:#161616; }
            QPushButton#folderOptionsClose { background:transparent; border:0; font-size:16px; }
            QPushButton#folderOptionsClose:hover { color:white; background:#c42b1c; }
            QTabWidget::pane { background:#f7f7f7; border:1px solid #e0e0e0; top:-1px; }
            QTabBar#folderOptionsTabs::tab { color:#111; background:#f0f0f0; border:1px solid #e0e0e0;
                border-radius:0; padding:0 5px; margin:0; min-width:0; max-width:350px; height:17px; }
            QTabBar#folderOptionsTabs::tab:selected { background:#f7f7f7; border-bottom-color:#f7f7f7; }
            QGroupBox { border:1px solid #d9d9d9; margin-top:6px; padding-top:4px; }
            QGroupBox::title { subcontrol-origin:margin; left:7px; padding:0 1px; }
            QPushButton { background:#fff; border:1px solid #d0d0d0; border-radius:3px; padding:1px 8px; }
            QPushButton:default { border-color:#0067b9; }
            QPushButton:hover { background:#edf6ff; border-color:#0067b9; }
            QPushButton:pressed { background:#dceffc; }
            QPushButton:disabled { background:#f8f8f8; border-color:#e1e1e1; color:#818181; }
            QPushButton:focus, QRadioButton:focus, QCheckBox:focus, QTabBar::tab:focus { outline:1px dotted #5e6570; }
            QCheckBox:disabled, QRadioButton:disabled { color:#676767; }
            QRadioButton::indicator { width:11px; height:11px; border:1px solid #666; border-radius:6px; background:#fff; }
            QRadioButton::indicator:checked { width:5px; height:5px; border:4px solid #0067b9; background:#fff; }
            QScrollArea { border:1px solid #9b9b9b; }
            QWidget#folderOptionsAdvancedList { background:#fff; }
        )"));
        loadControls(saved_);
        tabs->tabBar()->setFocus(Qt::OtherFocusReason);
        move(window->frameGeometry().center() - rect().center());
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == title_ && event->type() == QEvent::MouseButtonPress && windowHandle() &&
           static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton && windowHandle()->startSystemMove()) {
            return true;
        }
        return QDialog::eventFilter(watched, event);
    }

    void accept() override {
        if(apply()) QDialog::accept();
    }

private:
    static QVBoxLayout* pageLayout(QWidget* page) {
        auto* layout = new QVBoxLayout(page);
        layout->setContentsMargins(13, 9, 14, 7);
        layout->setSpacing(8);
        return layout;
    }

    // Group illustrations follow the active icon set (ExplorerIcons name); a legacy resource path still works.
    // The pane is ALWAYS light (#F7F7F7), also under the dark application scheme, so the illustration asks for the LIGHT-scheme artwork
    // of the active set (the dark artwork has light lips/strokes that vanish on it). Names without such a file fall back to icon().
    static QPixmap groupGlyph(const QString& nameOrPath) {
        if(!nameOrPath.startsWith(QLatin1Char(':')) && ExplorerIcons::hasWindowsArt(nameOrPath)) return ExplorerIcons::icon(nameOrPath).pixmap(27, 27);   // the user's Windows icon
        const QString light = nameOrPath.startsWith(QLatin1Char(':')) ? nameOrPath : ExplorerIcons::resourcePath(nameOrPath, false, 32);   // the 32 px hinted redrawn art (whole-pixel lip) scaled to 27, when the Windows theme has it
        const QIcon icon = light.isEmpty() ? ExplorerIcons::icon(nameOrPath) : QIcon(light);
        return icon.pixmap(27, 27);
    }

    static QVBoxLayout* group(QVBoxLayout* parent, const QString& caption, const QString& glyph = {}) {
        auto* box = new QGroupBox(caption);
        auto* layout = new QVBoxLayout(box);
        layout->setContentsMargins(glyph.isEmpty() ? 8 : 43, 5, 7, 7);
        if(!glyph.isEmpty()) {
            auto* illustration = new QLabel(box);
            illustration->setObjectName(QStringLiteral("folderOptionsGlyph"));
            illustration->setProperty("iconName", glyph);
            illustration->setPixmap(groupGlyph(glyph));
            illustration->setGeometry(8, 16, 28, 28);
        }
        layout->setSpacing(2);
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
        result->setFixedHeight(21);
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
        // The icon set checkbox (buildIconSetRow) needs ~20 px more than the fixed 487 px page had spare: the vertical rhythm of the
        // lower half is tightened (spacing 8 -> 3, bottom margin 7 -> 2, Privacidade padding 5/7 -> 4/4 and row spacing 2 -> 1); the top row keeps its
        // measured position and the first group moves up 5 px.
        layout->setSpacing(1);
        layout->setContentsMargins(13, 9, 14, 2);
        // Wave 5: the "status bar" checkbox is one more line on this fixed 380x487 page: the two upper groups give back 4 px of bottom
        // margin and 1 px of row spacing each (Privacidade 4/4 -> 3/3), the page spacing 3 -> 1 (about 14 px in all).
        const auto tighten = [](QVBoxLayout* groupLayout) {
            const QMargins m = groupLayout->contentsMargins();
            groupLayout->setContentsMargins(m.left(), m.top(), m.right(), 2);
            groupLayout->setSpacing(1);
        };
        auto* startup = new QHBoxLayout;
        startup->addWidget(note(tr("Abrir Explorador de Arquivos para:")), 1);
        auto* startValue = new QComboBox;
        startValue->setAccessibleName(tr("Abrir Explorador de Arquivos para"));
        startValue->addItem(tr("Pasta pessoal"));
        unavailable(startValue, tr("As páginas Início e Meu Computador do Windows não são opções de inicialização deste aplicativo."));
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
        auto* underlines = option<OptionsCheckBox>(clicks, tr("Sublinhar títulos de ícones ao apontar"), {},
            tr("A seleção ao apontar pode ser configurada, mas sublinhar títulos não é suportado."));
        underlines->setContentsMargins(16, 0, 0, 0);
        doubleClick_ = option<QRadioButton>(clicks, tr("Clicar duas vezes para abrir um item"));

        auto* privacy = group(layout, tr("Privacidade"), QStringLiteral("documents"));
        privacy->setContentsMargins(43, 2, 7, 2);
        privacy->setSpacing(1);
        privacy->addWidget(note(tr("A lista de arquivos recentes é configurada nas Preferências deste aplicativo.")));
        option<OptionsCheckBox>(privacy, tr("Mostrar pastas usadas frequentemente"), {}, tr("Este aplicativo não mantém uma lista das pastas mais usadas."));
        option<OptionsCheckBox>(privacy, tr("Mostrar recomendações da conta"), {}, tr("OneDrive e recomendações da conta Microsoft não estão disponíveis."));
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
            restoreContextMenuStyle();
            restoreStatusInfo();
        });
        buildContextMenuStyleRow(layout);   // shares the restore button's row: the fixed 487 px page has no spare height for another row
        buildIconSetRow(layout);            // must run right after it: stacks above that row (takes the row just added)
        buildStatusInfoRow(layout);         // stacks above the icon set row (takes the layout just added)
        return page;
    }

    // Icon theme row (Appearance/IconTheme): "Tema de ícones: [Fluent (padrão) | Windows]  [Remover ícones baixados]"; the note is a tooltip here.
    // Self-contained like the rows around it, but IMMEDIATE (it does not wait for Aplicar / OK, nor does Restaurar Padrões touch it): selecting
    // Windows opens the disclaimer popup and downloads, so it cannot be a deferred change. Same control, same state as Preferências (they
    // follow ExplorerIconTheme::changed). The page is a fixed 487 px tall with ~22 px spare: one row, stacked 1 px apart right
    // above the classic-menu row (it takes the row just added by buildContextMenuStyleRow()).
    void buildIconSetRow(QVBoxLayout* layout) {
        auto* classicRow = layout->takeAt(layout->count() - 1);
        auto* bottom = new QVBoxLayout;
        bottom->setSpacing(1);
        auto* row = new QHBoxLayout;
        row->setSpacing(6);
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
        bottom->addLayout(row);
        // The fixed 487 px page has no room for a note line (a second line makes the Privacidade note wrap and clips Restaurar Padrões at
        // 120 % / 150 % text): the note "Os ícones do Windows são baixados após sua confirmação." is the tooltip and the accessible
        // description of the combo and of the button; Preferências shows it as a visible line.
        iconTheme_->setAccessibleDescription(ExplorerIconTheme::windowsNote());
        removeIcons_->setAccessibleDescription(ExplorerIconTheme::windowsNote());
        bottom->addItem(classicRow);
        layout->addLayout(bottom);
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
        auto* below = layout->takeAt(layout->count() - 1);
        auto* stack = new QVBoxLayout;
        stack->setSpacing(1);
        statusInfo_ = option<OptionsCheckBox>(stack, tr("Mostrar número de itens e espaço livre na barra de status"), QStringLiteral("centeredStatusInfo"));
        statusInfo_->setToolTip(tr("Mostra na barra de status, centralizado na janela, o número de itens da pasta e o espaço livre da unidade em que ela está (por exemplo, “9 itens, 52,5 GB livres”). Desmarcado, a barra mostra só o número de itens, à esquerda. Pastas virtuais, como Este Computador, não mostram espaço livre."));
        stack->addItem(below);
        layout->addLayout(stack);
        statusInfo_->setChecked(savedStatusInfo_);
    }
    void restoreStatusInfo() { if(statusInfo_) statusInfo_->setChecked(false); }   // default: off
    bool statusInfoDirty() const { return statusInfo_ && statusInfo_->isChecked() != savedStatusInfo_; }
    void applyStatusInfo() { if(statusInfoDirty()) settings_.setCenteredStatusInfo(statusInfo_->isChecked()); }   // the windows follow in apply()

    // The icon theme changes at once (see buildIconSetRow): Restaurar Padrões, Aplicar and OK leave it as it is.
    void refreshGroupGlyphs() {
        for(auto* glyph : findChildren<QLabel*>(QStringLiteral("folderOptionsGlyph")))
            glyph->setPixmap(groupGlyph(glyph->property("iconName").toString()));
    }

    // "Menus de contexto" row (context-menu style). Self-contained: own control, own saved value, own apply step.
    // Must run right after the page's restoreButton(): that last widget moves into one row with the checkbox (two text lines).
    void buildContextMenuStyleRow(QVBoxLayout* layout) {
        savedClassicMenu_ = settings_.classicContextMenu();
        auto* restoreItem = layout->takeAt(layout->count() - 1);
        QWidget* restore = restoreItem->widget();
        delete restoreItem;
        auto* row = new QHBoxLayout;
        row->setSpacing(8);
        classicMenu_ = option<OptionsCheckBox>(row, tr("Usar menus de contexto clássicos\n(estilo Windows 10)"), QStringLiteral("classicContextMenu"));
        // "Personalizar…" (context-menu editor window) stacks above the restore button: the fixed page has no room for another row.
        auto* buttons = new QVBoxLayout;
        buttons->setSpacing(1);
        customizeMenu_ = action(tr("Personalizar…"), QStringLiteral("customizeContextMenu"));
        customizeMenu_->setToolTip(tr("Personalizar menu de contexto…\nReordenar, adicionar entradas e subentradas com comandos próprios, exportar e importar."));
        customizeMenu_->setAccessibleName(tr("Personalizar menu de contexto"));
        connect(customizeMenu_, &QPushButton::clicked, this, [this] { showExplorerMenuEditor(this); });
        buttons->addWidget(customizeMenu_);
        buttons->addWidget(restore);
        row->addLayout(buttons);
        layout->addLayout(row);
        classicMenu_->setToolTip(tr("Abre direto o menu clássico ao clicar com o botão direito, em vez do menu do Windows 11. Vale para todas as janelas abertas."));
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
        layout->setContentsMargins(17, 12, 16, 7);
        auto* mode = group(layout, tr("Modos de exibição de pasta"), QStringLiteral("folder"));
        mode->addWidget(note(tr("Use o modo atual nas pastas sem exibição personalizada. Não apaga a classificação nem as colunas salvas.")));
        auto* modeButtons = new QHBoxLayout;
        modeButtons->addStretch();
        auto* useCurrent = action(tr("Aplicar às Pastas"), QStringLiteral("applyFolderView"));
        auto* resetFolders = action(tr("Redefinir Pastas"), QStringLiteral("resetFolderView"));
        resetFolders->setToolTip(tr("Restaura o modo de exibição padrão sem apagar configurações salvas para pastas específicas."));
        modeButtons->addWidget(useCurrent);
        modeButtons->addWidget(resetFolders);
        mode->addLayout(modeButtons);
        connect(useCurrent, &QPushButton::clicked, this, [this] {
            if(auto* current = window_->currentPage()) pendingMode_ = current->viewMode();
            updateDirty();
        });
        connect(resetFolders, &QPushButton::clicked, this, [this] {
            pendingMode_ = Options::defaultViewMode();
            updateDirty();
        });

        auto* advanced = new QLabel(tr("Configurações avançadas:"));
        layout->addWidget(advanced);
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        scroll->setFixedHeight(195);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setAccessibleName(advanced->text());
        auto* items = new QWidget;
        items->setObjectName(QStringLiteral("folderOptionsAdvancedList"));
        auto* list = new QVBoxLayout(items);
        list->setContentsMargins(6, 2, 5, 3);
        list->setSpacing(1);
        list->addWidget(new QLabel(tr("Arquivos e Pastas")));
        option<OptionsCheckBox>(list, tr("Exibir atributos de criptografia e compactação NTFS"), {},
                          tr("A opção depende da integração com NTFS do Windows."));
        option<OptionsCheckBox>(list, tr("Mostrar notificações do provedor de sincronização"), {},
                          tr("OneDrive e outros provedores de nuvem do Windows não estão integrados."));
        option<OptionsCheckBox>(list, tr("Ocultar arquivos protegidos do sistema operacional"), {},
                          tr("A proteção de arquivos do sistema Windows não é configurada aqui."));
        auto* hiddenGroup = new QWidget;
        auto* hiddenItems = new QVBoxLayout(hiddenGroup);
        hiddenItems->setContentsMargins(13, 0, 0, 0);
        hiddenItems->setSpacing(1);
        list->addWidget(new QLabel(tr("Pastas e arquivos ocultos")));
        showHidden_ = option<QRadioButton>(hiddenItems, tr("Mostrar arquivos e pastas ocultos"), QStringLiteral("showHiddenFolders"));
        hideHidden_ = option<QRadioButton>(hiddenItems, tr("Não mostrar arquivos e pastas ocultos"));
        showHidden_->setToolTip(tr("Define o padrão das pastas sem exibição personalizada."));
        list->addWidget(hiddenGroup);
        alwaysIcons_ = option<OptionsCheckBox>(list, tr("Sempre mostrar ícones, nunca miniaturas"), QStringLiteral("alwaysIcons"));
        option<OptionsCheckBox>(list, tr("Restaurar janelas de pastas anteriores no logon"), {},
                          tr("O aplicativo não controla o logon; reabrir abas do próprio aplicativo é uma opção nas Preferências."));
        option<OptionsCheckBox>(list, tr("Mostrar bibliotecas do Windows"), {}, tr("As bibliotecas do Windows não estão disponíveis."));
        list->addStretch();
        scroll->setWidget(items);
        layout->addWidget(scroll);
        layout->addSpacing(7);
        restoreButton(layout, QStringLiteral("restoreViewDefaults"), [this] {
            const auto defaults = Options::defaults();
            (defaults.hidden ? showHidden_ : hideHidden_)->setChecked(true);
            alwaysIcons_->setChecked(defaults.iconsOnly);
            pendingMode_.reset();
            updateDirty();
        });
        layout->addStretch();
        return page;
    }

    QWidget* searchPage() {
        auto* page = new QWidget;
        auto* layout = pageLayout(page);
        auto* engine = group(layout, tr("Como pesquisar"));
        engine->addWidget(note(tr("A caixa da barra filtra por nome apenas na pasta atual. Use Localizar Arquivos (Ctrl+F) para uma busca separada.")));
        option<OptionsCheckBox>(engine, tr("Usar o índice do Windows Search"), QStringLiteral("windowsSearchIndexer"),
            tr("O aplicativo não usa Windows Search nem o indexador do Windows."));

        auto* search = group(layout, tr("Ao localizar arquivos (sem índice)"));
        recursive_ = option<OptionsCheckBox>(search, tr("Pesquisar também nas subpastas"), QStringLiteral("searchRecursive"));
        searchHidden_ = option<OptionsCheckBox>(search, tr("Incluir arquivos e pastas ocultos"), QStringLiteral("searchHidden"));
        option<OptionsCheckBox>(search, tr("Pesquisar dentro de arquivos compactados (ZIP, CAB…)"), {},
            tr("A busca não lê o interior de arquivos compactados."));
        option<OptionsCheckBox>(search, tr("Pesquisar com Cortana e OneDrive"), {},
            tr("A busca não usa Cortana, OneDrive ou serviços de conta na nuvem."));
        restoreButton(layout, QStringLiteral("restoreSearchDefaults"), [this] {
            const auto defaults = Options::defaults();
            recursive_->setChecked(defaults.recursive);
            searchHidden_->setChecked(defaults.searchHidden);
        });
        layout->addStretch();
        return page;
    }

    Options controls() const {
        return {ownWindow_->isChecked(), singleClick_->isChecked(), showHidden_->isChecked(),
                alwaysIcons_->isChecked(), recursive_->isChecked(), searchHidden_->isChecked()};
    }

    void loadControls(const Options& options) {
        (options.ownWindow ? ownWindow_ : sameWindow_)->setChecked(true);
        (options.singleClick ? singleClick_ : doubleClick_)->setChecked(true);
        (options.hidden ? showHidden_ : hideHidden_)->setChecked(true);
        alwaysIcons_->setChecked(options.iconsOnly);
        recursive_->setChecked(options.recursive);
        searchHidden_->setChecked(options.searchHidden);
        updateDirty();
    }

    void updateDirty() {
        if(!apply_) return;
        apply_->setEnabled(controls() != saved_ || pendingMode_.has_value() || clearPending_ || contextMenuStyleDirty()
                               || statusInfoDirty());
        clear_->setText(clearPending_ ? tr("Pendente") : tr("Limpar"));
        clear_->setEnabled(!clearPending_ && (!settings_.getRecentFiles().isEmpty() ||
            !settings_.namePatterns().isEmpty() || !settings_.contentPatterns().isEmpty()));
    }

    bool apply() {
        if(!apply_->isEnabled()) return true;
        const auto chosen = controls();
        const bool hiddenChanged = chosen.hidden != saved_.hidden;
        const bool liveSettingsChanged = chosen.singleClick != saved_.singleClick || chosen.iconsOnly != saved_.iconsOnly || statusInfoDirty();
        if(chosen.ownWindow != saved_.ownWindow) settings_.setOpenActivatedFoldersInNewWindow(chosen.ownWindow);
        if(chosen.singleClick != saved_.singleClick) settings_.setSingleClick(chosen.singleClick);
        if(hiddenChanged) settings_.setShowHidden(chosen.hidden);
        if(chosen.iconsOnly != saved_.iconsOnly) settings_.setShowThumbnails(!chosen.iconsOnly);
        if(pendingMode_) settings_.setViewMode(*pendingMode_);
        applyContextMenuStyle();
        applyStatusInfo();
        if(chosen.recursive != saved_.recursive) settings_.setSearchRecursive(chosen.recursive);
        if(chosen.searchHidden != saved_.searchHidden) settings_.setSearchhHidden(chosen.searchHidden);
        if(clearPending_) {
            settings_.clearRecentFiles();
            settings_.clearSearchHistory();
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
        pendingMode_.reset();
        clearPending_ = false;
        saved_ = Options::read(settings_);
        savedClassicMenu_ = settings_.classicContextMenu();
        savedStatusInfo_ = settings_.centeredStatusInfo();
        loadControls(saved_);
        return true;
    }

    MainWindow* const window_;
    Settings& settings_;
    Options saved_;
    std::optional<Fm::FolderView::ViewMode> pendingMode_;
    bool clearPending_ = false;
    QCheckBox* classicMenu_ = nullptr;
    QPushButton* customizeMenu_ = nullptr;
    bool savedClassicMenu_ = false;
    QComboBox* iconTheme_ = nullptr;
    QPushButton* removeIcons_ = nullptr;
    QCheckBox* statusInfo_ = nullptr;
    bool savedStatusInfo_ = false;
    QWidget* title_ = nullptr;
    QPushButton *apply_ = nullptr, *clear_ = nullptr;
    QRadioButton *sameWindow_, *ownWindow_, *singleClick_, *doubleClick_, *showHidden_, *hideHidden_;
    QCheckBox *alwaysIcons_, *recursive_, *searchHidden_;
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
