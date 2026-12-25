// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorermenueditor.h"
#include "exploreranimation.h"
#include "explorermenustore.h"
#include "explorertextfit.h"
#include "explorertokens.h"
#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include "explorerfiledialog.h"
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMimeData>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QTextEdit>
#include <QSettings>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QTimer>
#include <QTabBar>
#include <QTabWidget>
#include <QTreeWidgetItemIterator>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>
#include <algorithm>

namespace PCManFM {

static ExplorerDialogTheme editorDialogTheme();   // defined with the import dialog
namespace EMC = ExplorerMenuConfig;
using EMC::Config;
using EMC::Entry;
using EMC::Kind;
using EMC::Surface;

namespace {

constexpr int kIdRole = Qt::UserRole;
constexpr int kLongLine = 200;      // an argument longer than this is flagged in the review of an import
constexpr int kKindRole = Qt::UserRole + 1;
constexpr int kEdgeMargin = 6;

std::function<ExplorerMenuEditor::Conflict(QWidget*)>& conflictHandler() { static std::function<ExplorerMenuEditor::Conflict(QWidget*)> h; return h; }
std::function<bool(QWidget*, const QString&, const QString&)>& confirmHandler() { static std::function<bool(QWidget*, const QString&, const QString&)> h; return h; }


QString plainLabel(QString s) {   // accelerator marks out
    s.replace(QLatin1String("&&"), QStringLiteral("\x01"));
    s.remove(QLatin1Char('&'));
    s.replace(QLatin1Char('\x01'), QLatin1Char('&'));
    return s;
}

struct Loc { QList<Entry>* list = nullptr; int index = -1; QString parentId; int depth = 0; };

bool locate(QList<Entry>& list, const QString& id, Loc* out, const QString& parentId = QString(), int depth = 0) {
    for(int i = 0; i < list.size(); ++i) {
        if(list.at(i).id == id) { out->list = &list; out->index = i; out->parentId = parentId; out->depth = depth; return true; }
        if(list.at(i).kind == Kind::Submenu && locate(list[i].children, id, out, list.at(i).id, depth + 1)) return true;
    }
    return false;
}
const Entry* findEntry(const QList<Entry>& list, const QString& id) {
    for(const auto& e : list) {
        if(e.id == id) return &e;
        if(const Entry* c = findEntry(e.children, id)) return c;
    }
    return nullptr;
}
int heightOf(const Entry& e) {   // submenu levels the entry carries (a submenu without submenus = 1)
    if(e.kind != Kind::Submenu) return 0;
    int h = 0;
    for(const auto& c : e.children) h = qMax(h, heightOf(c));
    return h + 1;
}
bool contains(const Entry& e, const QString& id) {
    for(const auto& c : e.children) if(c.id == id || contains(c, id)) return true;
    return false;
}
QList<Entry>* listOf(QList<Entry>& root, const QString& parentId, int* depth) {
    *depth = 0;
    if(parentId.isEmpty()) return &root;
    Loc l;
    if(!locate(root, parentId, &l)) return nullptr;
    *depth = l.depth + 1;
    Entry& e = (*l.list)[l.index];
    return e.kind == Kind::Submenu ? &e.children : nullptr;
}
void collectUsedIds(const QList<Entry>& l, QSet<QString>* ids) { for(const auto& e : l) { ids->insert(e.id); collectUsedIds(e.children, ids); } }
void renew(Entry* e, QSet<QString>* used) {
    QString id;
    do id = e->kind == Kind::Separator ? EMC::newSeparatorId() : EMC::newCustomId(); while(used->contains(id));
    e->id = id;
    used->insert(id);
    for(auto& c : e->children) renew(&c, used);
}

QString glue(const QStringList& l) { return l.join(QStringLiteral("; ")); }
QStringList split(const QString& s) {
    QStringList out;
    for(const QString& part : s.split(QLatin1Char(';'))) { const QString t = part.trimmed(); if(!t.isEmpty()) out << t; }
    return out;
}

QIcon lockIcon(const QColor& color, qreal dpr) {
    QPixmap pm(QSize(16, 16) * dpr);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.4));
    p.setBrush(Qt::NoBrush);
    p.drawArc(QRectF(4.5, 1.5, 7, 8), 0, 180 * 16);
    p.drawLine(QPointF(4.5, 5.5), QPointF(4.5, 7.5));
    p.drawLine(QPointF(11.5, 5.5), QPointF(11.5, 7.5));
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawRoundedRect(QRectF(3, 7.5, 10, 7), 1.5, 1.5);
    return QIcon(pm);
}

class CloseButton final : public QAbstractButton {
public:
    explicit CloseButton(QWidget* parent) : QAbstractButton(parent) { setFixedSize(46, 30); setFocusPolicy(Qt::NoFocus); setAccessibleName(QCoreApplication::translate("PCManFM::ExplorerMenuEditor", "Fechar")); }
    QColor ink = Qt::black;
    qreal radius = 0;
protected:
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool hot = underMouse();
        if(hot) {
            QPainterPath path;
            const qreal w = width(), h = height(), r = radius;
            path.moveTo(0, 0);
            if(r > 0) { path.lineTo(w - r, 0); path.arcTo(QRectF(w - 2 * r, 0, 2 * r, 2 * r), 90, -90); } else path.lineTo(w, 0);
            path.lineTo(w, h); path.lineTo(0, h); path.closeSubpath();
            p.fillPath(path, QColor(0xc4, 0x2b, 0x1c));
        }
        p.setPen(QPen(hot ? Qt::white : ink, 1));
        const QPointF c(width() / 2.0, height() / 2.0);
        p.drawLine(c + QPointF(-5, -5), c + QPointF(5, 5));
        p.drawLine(c + QPointF(-5, 5), c + QPointF(5, -5));
    }
};

QString kindText(const Entry& e) {
    switch(e.kind) {
    case Kind::Builtin: return QCoreApplication::translate("PCManFM::ExplorerMenuEditor", "Padrão");
    case Kind::Custom: return QCoreApplication::translate("PCManFM::ExplorerMenuEditor", "Comando");
    case Kind::Submenu: return QCoreApplication::translate("PCManFM::ExplorerMenuEditor", "Submenu");
    case Kind::Separator: return QCoreApplication::translate("PCManFM::ExplorerMenuEditor", "Separador");
    }
    return {};
}

}  // namespace

// ============================================================================================================================
// tree
// ============================================================================================================================
bool ExplorerMenuTree::dropTarget(const QPoint& pos, DropIndicatorPosition indicator, QString* parentId, int* index) const {
    QTreeWidgetItem* target = itemAt(pos);
    if(!target || indicator == OnViewport) { *parentId = QString(); *index = topLevelItemCount(); return true; }
    QTreeWidgetItem* parent = target->parent();
    const auto indexOfIn = [&](QTreeWidgetItem* it) { return parent ? parent->indexOfChild(it) : indexOfTopLevelItem(it); };
    if(indicator == AboveItem) { *parentId = parent ? parent->data(0, kIdRole).toString() : QString(); *index = indexOfIn(target); return true; }
    if(indicator == BelowItem) { *parentId = parent ? parent->data(0, kIdRole).toString() : QString(); *index = indexOfIn(target) + 1; return true; }
    // On an item: inside it when it is a submenu, otherwise right after it
    if(target->data(0, kKindRole).toInt() == int(Kind::Submenu)) { *parentId = target->data(0, kIdRole).toString(); *index = target->childCount(); return true; }
    *parentId = parent ? parent->data(0, kIdRole).toString() : QString();
    *index = indexOfIn(target) + 1;
    return true;
}

void ExplorerMenuTree::dropEvent(QDropEvent* event) {
    const QList<QTreeWidgetItem*> sel = selectedItems();
    QString parentId;
    int index = 0;
    const QPoint pos = event->position().toPoint();
    if(!sel.isEmpty() && dropTarget(pos, dropIndicatorPosition(), &parentId, &index)) {
        const QString id = sel.first()->data(0, kIdRole).toString();
        event->setDropAction(Qt::IgnoreAction);
        event->accept();
        stopAutoScroll();
        setState(NoState);
        viewport()->update();
        Q_EMIT dropRequested(id, parentId, index);   // the editor moves it in the model and rebuilds the tree
        return;
    }
    event->ignore();
    stopAutoScroll();
    setState(NoState);
    viewport()->update();
}

bool ExplorerMenuTree::simulateDrop(const QString& id, const QPoint& viewportPos) {
    QTreeWidgetItem* src = nullptr;
    for(QTreeWidgetItemIterator it(this); *it; ++it) if((*it)->data(0, kIdRole).toString() == id) { src = *it; break; }
    if(!src) return false;
    const int scroll = verticalScrollBar()->value();   // selecting the dragged row must not scroll the target away
    setCurrentItem(src);
    verticalScrollBar()->setValue(scroll);
    bool dropped = false;
    const QMetaObject::Connection c = connect(this, &ExplorerMenuTree::dropRequested, this, [&dropped] { dropped = true; });
    const QMimeData* mime = mimeData({src});
    QDragEnterEvent enter(viewportPos, Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport(), &enter);
    QDragMoveEvent move(viewportPos, Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport(), &move);
    QDropEvent drop(viewportPos, Qt::MoveAction, mime, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport(), &drop);
    disconnect(c);
    delete mime;
    return dropped;
}

// ============================================================================================================================
// panel
// ============================================================================================================================
struct ExplorerMenuEditor::Panel {
    QWidget* page = nullptr;
    QLabel* note = nullptr;
    QCheckBox* onlyCompatible = nullptr;   // the built-in "Editar no editor de texto" only: "only on compatible files"
    QGroupBox *general = nullptr, *command = nullptr, *filter = nullptr;
    QLineEdit *label = nullptr, *icon = nullptr, *program = nullptr, *workDir = nullptr, *include = nullptr, *exclude = nullptr;
    QPlainTextEdit* args = nullptr;
    QCheckBox *enabled = nullptr, *terminal = nullptr, *wait = nullptr, *shell = nullptr, *classic = nullptr, *modern = nullptr;
    QCheckBox *tFile = nullptr, *tFolder = nullptr, *tDrive = nullptr, *tBackground = nullptr;
    QSpinBox *minSel = nullptr, *maxSel = nullptr;
    QLabel *error = nullptr, *shellWarn = nullptr, *hint = nullptr;
    // preview controls
    QComboBox *pvTarget = nullptr, *pvCount = nullptr, *pvStyle = nullptr;
    QLineEdit* pvName = nullptr;
    // buttons
    QPushButton *up = nullptr, *down = nullptr, *outdent = nullptr, *indent = nullptr, *add = nullptr, *addSub = nullptr, *addChild = nullptr, *addSep = nullptr,
                *dup = nullptr, *remove = nullptr, *undo = nullptr, *redo = nullptr, *restore = nullptr, *import = nullptr, *exportBtn = nullptr;
};

QString ExplorerMenuEditor::argsToText(const QStringList& args) {
    QStringList lines;
    for(QString a : args) {
        a.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        a.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
        a.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
        lines << a;
    }
    return lines.join(QLatin1Char('\n'));
}
QStringList ExplorerMenuEditor::textToArgs(const QString& text) {
    QStringList out;
    if(text.isEmpty()) return out;
    QStringList lines = text.split(QLatin1Char('\n'));
    while(!lines.isEmpty() && lines.last().isEmpty()) lines.removeLast();   // trailing blank lines are not arguments
    for(const QString& line : std::as_const(lines)) {
        QString a;
        for(int i = 0; i < line.size(); ++i) {
            if(line.at(i) == QLatin1Char('\\') && i + 1 < line.size()) {
                const QChar n = line.at(i + 1);
                if(n == QLatin1Char('\\')) { a += QLatin1Char('\\'); ++i; continue; }
                if(n == QLatin1Char('n')) { a += QLatin1Char('\n'); ++i; continue; }
                if(n == QLatin1Char('r')) { a += QLatin1Char('\r'); ++i; continue; }
            }
            a += line.at(i);
        }
        out << a;
    }
    return out;
}

void ExplorerMenuEditor::setConflictHandler(std::function<Conflict(QWidget*)> handler) { conflictHandler() = std::move(handler); }
void ExplorerMenuEditor::setConfirmHandler(std::function<bool(QWidget*, const QString&, const QString&)> handler) { confirmHandler() = std::move(handler); }

// ============================================================================================================================
// window
// ============================================================================================================================
namespace {
QPointer<ExplorerMenuEditor>& instance() { static QPointer<ExplorerMenuEditor> p; return p; }
QString editorSettingsPath() { return QFileInfo(ExplorerMenuStore::filePath()).absolutePath() + QStringLiteral("/context-menu-editor.conf"); }
}  // namespace

static QWidget* dialogOwnerOf(QWidget* owner);

ExplorerMenuEditor* ExplorerMenuEditor::showFor(QWidget* owner) {
    if(instance() && instance()->isVisible()) {
        // The editor may have been opened from another window (or from a dialog that is gone) and is now asked for by this one: raised only, it would
        // stay behind it, and BLOCKED when the dialog is application-modal. It becomes a transient window of the dialog that asks.
        if(QWidget* dialog = dialogOwnerOf(owner)) instance()->attachToDialog(dialog);
        if(instance()->isMinimized()) instance()->showNormal();
        instance()->raise();
        instance()->activateWindow();
        return instance();
    }
    delete instance().data();
    auto* editor = new ExplorerMenuEditor(owner);
    instance() = editor;
    editor->show();
    ExplorerWindowShape::publishTransientFor(editor, editor->dialogOwner_);
    editor->raise();            // a parentless window can open behind the one that asked for it under strict focus policies
    editor->activateWindow();
    return editor;
}

void showExplorerMenuEditor(QWidget* owner) { ExplorerMenuEditor::showFor(owner); }

// When it is opened from a dialog the editor must be a TRANSIENT window of that dialog. Preferences is one, modal or not: Qt gives a dialog without an
// owner the window group as its WM_TRANSIENT_FOR, so the window manager keeps it above every plain window of the application, the editor included, and
// raising the editor changes nothing (WM_TRANSIENT_FOR and the window type: ExplorerWindowShape::publishTransientFor). And when an application-modal dialog is up, Qt blocks input to every other top-level window but its transient
// children. It is NOT made a QObject child of the dialog (an earlier version was, and that crashed the application when the dialog
// was dismissed: the editor shared the dialog's style-sheet proxy, whose base style the dialog owned and deleted; it also made the dialog's own
// style sheet cascade over the editor). It stays non-modal itself, and once the dialog is gone it is simply the independent window it is meant to be.
static QWidget* dialogOwnerOf(QWidget* owner) {
    QWidget* w = owner ? owner->window() : nullptr;
    return w && w->isVisible() && (w->windowModality() != Qt::NonModal || qobject_cast<QDialog*>(w)) ? w : nullptr;
}

ExplorerMenuEditor::ExplorerMenuEditor(QWidget* owner) : QDialog(nullptr, Qt::Window | Qt::FramelessWindowHint), panel_(new Panel) {
    setObjectName(QStringLiteral("explorerMenuEditor"));
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_AlwaysShowToolTips);
    setWindowModality(Qt::NonModal);
    setWindowTitle(tr("Personalizar menu de contexto"));
    setSizeGripEnabled(false);
    setMouseTracking(true);
    chrome_ = ExplorerWindowShape::chromeFromName(qgetenv("EXPLORER_MENUEDITOR_CHROME"), ExplorerWindowShape::automaticChrome());
    if(chrome_ == ExplorerWindowShape::Chrome::Translucent) { setAttribute(Qt::WA_TranslucentBackground); setAutoFillBackground(false); }
    radius_ = chrome_ == ExplorerWindowShape::Chrome::Plain ? 0 : ExplorerWindowShape::kRadius;
    // The configuration shown and the fingerprint registered as "what I opened" come from ONE read of the file (see Store::snapshot).
    const ExplorerMenuStore::Snapshot snap = ExplorerMenuStore::snapshot();
    const auto loaded = snap.load.config;
    working_ = loaded;
    applied_ = loaded;
    history_ = {working_};
    pos_ = 0;
    buildUi();
    applyTheme();
    setMinimumSize(minimumSizeHint());   // resizable, but never smaller than the layout needs (grows with the font)
    rebuildTree();
    const QStringList warnings = snap.load.warnings;
    if(!warnings.isEmpty()) { banner_->setText(warnings.join(QLatin1Char('\n'))); banner_->setVisible(true); }
    openedFp_ = snap.fingerprint;
    if(QWidget* dialog = dialogOwnerOf(owner)) attachToDialog(dialog);
    restoreGeometryState();
    if(!geometryRestored_) {
        resize(sizeHint());
        QRect anchor = owner && owner->window() ? owner->window()->frameGeometry() : QRect();
        const QScreen* screen = owner && owner->screen() ? owner->screen() : QGuiApplication::primaryScreen();
        if(screen) {
            const QRect avail = screen->availableGeometry();
            resize(qMin(width(), avail.width() - 40), qMin(height(), avail.height() - 40));
            QPoint c = anchor.isValid() ? anchor.center() : avail.center();
            QRect r(QPoint(), size());
            r.moveCenter(c);
            r.moveLeft(qBound(avail.left(), r.left(), qMax(avail.left(), avail.right() - r.width() + 1)));
            r.moveTop(qBound(avail.top(), r.top(), qMax(avail.top(), avail.bottom() - r.height() + 1)));
            move(r.topLeft());
        }
    }
}

void ExplorerMenuEditor::attachToDialog(QWidget* dialog) {
    if(!dialog || dialogOwner_ == dialog) return;
    winId();   // creates the native window: the transient parent is a property of the QWindow
    if(!windowHandle() || !dialog->windowHandle()) return;
    const bool wasVisible = isVisible();
    if(wasVisible) hide();   // a visible window re-reads its transient parent only when it is mapped again
    windowHandle()->setTransientParent(dialog->windowHandle());
    dialogOwner_ = dialog;
    if(wasVisible) {
        show();
        ExplorerWindowShape::publishTransientFor(this, dialog);
    }
    // When the dialog is dismissed the window manager hands the focus (and the stacking order) back to the main window, which would bury the
    // editor behind it: bring the editor back to the front once the dialog is gone.
    if(auto* dlg = qobject_cast<QDialog*>(dialog)) {
        connect(dlg, &QDialog::finished, this, [this, dlg] {
            if(dialogOwner_ != dlg) return;   // it belongs to another one by now
            dialogOwner_ = nullptr;
            if(windowHandle()) windowHandle()->setTransientParent(nullptr);
            ExplorerWindowShape::publishTransientFor(this, nullptr);
            for(const int delay : {0, 150, 400}) QTimer::singleShot(delay, this, [this] { if(isVisible() && !closing_) { raise(); activateWindow(); } });
        });
    }
}

ExplorerMenuEditor::~ExplorerMenuEditor() {
    closing_ = true;   // hiding below sends focus-out to the panel fields: they must not touch the (already destroyed) model
    hide();
    delete panel_;
    panel_ = nullptr;
}

QSize ExplorerMenuEditor::minimumSizeHint() const { return QDialog::minimumSizeHint().expandedTo(QSize(760, 520)); }
QSize ExplorerMenuEditor::sizeHint() const { return QDialog::sizeHint().expandedTo(QSize(940, 660)); }

void ExplorerMenuEditor::buildUi() {
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(kEdgeMargin, 1, kEdgeMargin, kEdgeMargin);
    outer->setSpacing(6);

    // title bar
    title_ = new QWidget(this);
    title_->setObjectName(QStringLiteral("menuEditorTitle"));
    auto* tl = new QHBoxLayout(title_);
    tl->setContentsMargins(6, 0, 0, 0);
    auto* titleText = new QLabel(tr("Personalizar menu de contexto"), title_);
    titleText->setObjectName(QStringLiteral("menuEditorTitleText"));
    tl->addWidget(titleText, 1);
    auto* closeBtn = new CloseButton(title_);
    closeBtn->setObjectName(QStringLiteral("menuEditorClose"));
    closeBtn->radius = radius_;
    closeBtn_ = closeBtn;
    connect(closeBtn, &QAbstractButton::clicked, this, &QDialog::reject);
    tl->addWidget(closeBtn, 0, Qt::AlignTop);
    title_->setFixedHeight(30);
    title_->installEventFilter(this);
    titleText->installEventFilter(this);
    outer->addWidget(title_);
    outer->setStretchFactor(title_, 0);

    banner_ = new QLabel(this);
    banner_->setObjectName(QStringLiteral("menuEditorBanner"));
    banner_->setWordWrap(true);
    banner_->setVisible(false);
    banner_->setAccessibleName(tr("Avisos sobre o arquivo de configuração"));
    outer->addWidget(banner_);

    splitter_ = new QSplitter(Qt::Horizontal, this);
    splitter_->setObjectName(QStringLiteral("menuEditorSplitter"));
    splitter_->setChildrenCollapsible(false);
    outer->addWidget(splitter_, 1);

    // ---- left: surfaces, buttons, tree ----
    auto* left = new QWidget;
    auto* ll = new QVBoxLayout(left);
    ll->setContentsMargins(6, 0, 4, 0);
    ll->setSpacing(6);
    surfaceTabs_ = new QTabBar(left);
    surfaceTabs_->setObjectName(QStringLiteral("menuEditorSurfaces"));
    surfaceTabs_->setAccessibleName(tr("Menu a personalizar"));
    surfaceTabs_->setExpanding(false);
    surfaceTabs_->setDrawBase(false);
    surfaceTabs_->addTab(tr("Arquivos, pastas e unidades"));
    surfaceTabs_->addTab(tr("Fundo da pasta"));
    ll->addWidget(surfaceTabs_);
    connect(surfaceTabs_, &QTabBar::currentChanged, this, [this](int i) { if(!rebuilding_) setSurface(i == 0 ? Surface::Item : Surface::Background); });

    const auto button = [&](QPushButton*& slot, const QString& text, const char* name, const QString& tip, QWidget* parent) {
        slot = new QPushButton(text, parent);
        slot->setObjectName(QString::fromLatin1(name));
        slot->setAutoDefault(false);
        slot->setToolTip(tip);
        slot->setAccessibleName(plainLabel(text));
        return slot;
    };
    auto* grid = new QGridLayout;
    grid->setSpacing(4);
    Panel& P = *panel_;
    grid->addWidget(button(P.up, tr("&Subir"), "menuEditorUp", tr("Move a entrada uma posição para cima (Alt+Cima)"), left), 0, 0);
    grid->addWidget(button(P.down, tr("&Descer"), "menuEditorDown", tr("Move a entrada uma posição para baixo (Alt+Baixo)"), left), 0, 1);
    grid->addWidget(button(P.outdent, tr("&Recuar"), "menuEditorOutdent", tr("Tira a entrada do submenu (Alt+Esquerda)"), left), 0, 2);
    grid->addWidget(button(P.indent, tr("&Avançar"), "menuEditorIndent", tr("Põe a entrada dentro do submenu anterior (Alt+Direita)"), left), 0, 3);
    grid->addWidget(button(P.add, tr("Adicionar &entrada"), "menuEditorAdd", tr("Nova entrada com comando (Ctrl+N)"), left), 1, 0, 1, 2);
    grid->addWidget(button(P.addSub, tr("Adicionar sub&menu"), "menuEditorAddSubmenu", tr("Novo submenu"), left), 1, 2, 1, 2);
    grid->addWidget(button(P.addChild, tr("Adicionar su&bentrada"), "menuEditorAddChild", tr("Nova entrada dentro do submenu selecionado"), left), 2, 0, 1, 2);
    grid->addWidget(button(P.addSep, tr("Adicionar sepa&rador"), "menuEditorAddSeparator", tr("Linha separadora"), left), 2, 2, 1, 2);
    grid->addWidget(button(P.dup, tr("D&uplicar"), "menuEditorDuplicate", tr("Cópia da entrada personalizada (Ctrl+D)"), left), 3, 0);
    grid->addWidget(button(P.remove, tr("Re&mover"), "menuEditorRemove", tr("Remove a entrada personalizada (Delete). Itens padrão não podem ser removidos."), left), 3, 1);
    grid->addWidget(button(P.undo, tr("Desfa&zer"), "menuEditorUndo", tr("Desfaz a última alteração (Ctrl+Z)"), left), 3, 2);
    grid->addWidget(button(P.redo, tr("Re&fazer"), "menuEditorRedo", tr("Refaz a alteração desfeita (Ctrl+Y)"), left), 3, 3);
    ll->addLayout(grid);

    tree_ = new ExplorerMenuTree(left);
    tree_->setObjectName(QStringLiteral("menuEditorTree"));
    tree_->setAccessibleName(tr("Entradas do menu"));
    tree_->setAccessibleDescription(tr("Lista das entradas do menu de contexto. Itens com cadeado são padrão e só podem ser reordenados."));
    tree_->setColumnCount(2);
    tree_->setHeaderLabels({tr("Entrada"), tr("Tipo")});
    tree_->header()->setStretchLastSection(false);
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    tree_->setDragEnabled(true);
    tree_->setAcceptDrops(true);
    tree_->setDropIndicatorShown(true);
    tree_->setDragDropMode(QAbstractItemView::DragDrop);
    tree_->setDefaultDropAction(Qt::MoveAction);
    tree_->setUniformRowHeights(true);
    tree_->setExpandsOnDoubleClick(false);
    tree_->setIndentation(18);
    tree_->setTextElideMode(Qt::ElideMiddle);   // long labels: the full text is the tooltip (declared to the text-fit audit)
    tree_->setIconSize(QSize(16, 16));
    ll->addWidget(tree_, 1);
    splitter_->addWidget(left);

    // ---- right: properties / preview ----
    rightTabs_ = new QTabWidget(this);
    rightTabs_->setObjectName(QStringLiteral("menuEditorRightTabs"));
    rightTabs_->setAccessibleName(tr("Propriedades e pré-visualização"));
    auto* scroll = new QScrollArea;
    scroll->setObjectName(QStringLiteral("menuEditorPropsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* page = new QWidget;
    buildPanel(page);
    scroll->setWidget(page);
    rightTabs_->addTab(scroll, tr("&Propriedades"));

    auto* pv = new QWidget;
    auto* pl = new QVBoxLayout(pv);
    pl->setContentsMargins(8, 8, 8, 8);
    auto* pf = new QFormLayout;
    pf->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    P.pvTarget = new QComboBox(pv);
    P.pvTarget->setObjectName(QStringLiteral("menuEditorPreviewTarget"));
    P.pvTarget->setAccessibleName(tr("Pré-visualizar para"));
    P.pvTarget->addItem(tr("Arquivo"), int(EMC::TargetType::File));
    P.pvTarget->addItem(tr("Pasta"), int(EMC::TargetType::Folder));
    P.pvTarget->addItem(tr("Unidade"), int(EMC::TargetType::Drive));
    P.pvTarget->addItem(tr("Fundo da pasta"), int(EMC::TargetType::Background));
    P.pvCount = new QComboBox(pv);
    P.pvCount->setObjectName(QStringLiteral("menuEditorPreviewCount"));
    P.pvCount->setAccessibleName(tr("Quantidade de itens selecionados"));
    P.pvCount->addItem(tr("Um item"), 1);
    P.pvCount->addItem(tr("Vários itens (3)"), 3);
    P.pvStyle = new QComboBox(pv);
    P.pvStyle->setObjectName(QStringLiteral("menuEditorPreviewStyle"));
    P.pvStyle->setAccessibleName(tr("Estilo do menu"));
    P.pvStyle->addItem(tr("Clássico"), true);
    P.pvStyle->addItem(tr("Moderno"), false);
    P.pvName = new QLineEdit(QStringLiteral("exemplo.txt"), pv);
    P.pvName->setObjectName(QStringLiteral("menuEditorPreviewName"));
    P.pvName->setAccessibleName(tr("Nome de exemplo"));
    P.pvName->setToolTip(tr("O tipo MIME vem da extensão do nome de exemplo."));
    auto* t1 = new QLabel(tr("&Menu de:"), pv); t1->setBuddy(P.pvTarget);
    auto* t2 = new QLabel(tr("&Seleção:"), pv); t2->setBuddy(P.pvCount);
    auto* t3 = new QLabel(tr("&Estilo:"), pv); t3->setBuddy(P.pvStyle);
    auto* t4 = new QLabel(tr("&Nome de exemplo:"), pv); t4->setBuddy(P.pvName);
    pf->addRow(t1, P.pvTarget);
    pf->addRow(t2, P.pvCount);
    pf->addRow(t3, P.pvStyle);
    pf->addRow(t4, P.pvName);
    pl->addLayout(pf);
    preview_ = new QTreeWidget(pv);
    preview_->setObjectName(QStringLiteral("menuEditorPreview"));
    preview_->setAccessibleName(tr("Menu resultante"));
    preview_->setHeaderHidden(true);
    preview_->setSelectionMode(QAbstractItemView::NoSelection);
    preview_->setFocusPolicy(Qt::TabFocus);
    preview_->setIndentation(18);
    preview_->setTextElideMode(Qt::ElideMiddle);
    preview_->setUniformRowHeights(true);
    pl->addWidget(preview_, 1);
    auto* pvNote = new QLabel(tr("A pré-visualização usa o mesmo motor do menu real e mostra o que aparece para este tipo de item."), pv);
    pvNote->setWordWrap(true);
    pvNote->setObjectName(QStringLiteral("menuEditorNote"));
    pl->addWidget(pvNote);
    rightTabs_->addTab(pv, tr("Pré-&visualização"));
    splitter_->addWidget(rightTabs_);
    splitter_->setStretchFactor(0, 5);
    splitter_->setStretchFactor(1, 6);
    splitter_->setSizes({430, 510});

    // ---- footer ----
    status_ = new QLabel(this);
    status_->setObjectName(QStringLiteral("menuEditorStatus"));
    status_->setWordWrap(true);
    status_->setAccessibleName(tr("Mensagem"));
    outer->addWidget(status_);
    auto* foot = new QHBoxLayout;
    foot->setSpacing(6);
    foot->addWidget(button(P.restore, tr("Restaurar pa&drão…"), "menuEditorRestore", tr("Volta ao menu de fábrica (pede confirmação)"), this));
    foot->addWidget(button(P.import, tr("&Importar…"), "menuEditorImport", tr("Lê um arquivo JSON. Mostra o que será importado e pede confirmação antes de qualquer mudança."), this));
    foot->addWidget(button(P.exportBtn, tr("E&xportar…"), "menuEditorExport", tr("Grava o menu em um arquivo JSON"), this));
    foot->addStretch(1);
    okButton_ = new QPushButton(tr("OK"), this);
    okButton_->setObjectName(QStringLiteral("menuEditorOk"));
    okButton_->setDefault(true);
    cancelButton_ = new QPushButton(tr("Cancelar"), this);
    cancelButton_->setObjectName(QStringLiteral("menuEditorCancel"));
    cancelButton_->setAutoDefault(false);
    applyButton_ = new QPushButton(tr("&Aplicar"), this);
    applyButton_->setObjectName(QStringLiteral("menuEditorApply"));
    applyButton_->setAutoDefault(false);
    foot->addWidget(okButton_);
    foot->addWidget(cancelButton_);
    foot->addWidget(applyButton_);
    outer->addLayout(foot);

    // ---- wiring ----
    connect(tree_, &QTreeWidget::currentItemChanged, this, [this] { if(!rebuilding_) { refreshButtons(); refreshPanel(); } });
    connect(tree_, &ExplorerMenuTree::dropRequested, this, [this](const QString& id, const QString& parent, int index) { moveEntry(id, parent, index); });
    connect(P.up, &QPushButton::clicked, this, [this] { moveUp(); });
    connect(P.down, &QPushButton::clicked, this, [this] { moveDown(); });
    connect(P.outdent, &QPushButton::clicked, this, [this] { outdent(); });
    connect(P.indent, &QPushButton::clicked, this, [this] { indent(); });
    connect(P.add, &QPushButton::clicked, this, [this] { addEntry(false); });
    connect(P.addSub, &QPushButton::clicked, this, [this] { addEntry(true); });
    connect(P.addChild, &QPushButton::clicked, this, [this] { addChildEntry(); });
    connect(P.addSep, &QPushButton::clicked, this, [this] { addSeparator(); });
    connect(P.dup, &QPushButton::clicked, this, [this] { duplicateSelected(); });
    connect(P.remove, &QPushButton::clicked, this, [this] { removeSelected(); });
    connect(P.undo, &QPushButton::clicked, this, [this] { undo(); });
    connect(P.redo, &QPushButton::clicked, this, [this] { redo(); });
    connect(P.restore, &QPushButton::clicked, this, [this] { restoreDefaults(false); });
    connect(P.import, &QPushButton::clicked, this, [this] { onImport(); });
    connect(P.exportBtn, &QPushButton::clicked, this, [this] { onExport(); });
    connect(applyButton_, &QPushButton::clicked, this, [this] { apply(); });
    connect(okButton_, &QPushButton::clicked, this, [this] { if(apply()) { applied_ = working_; close(); } });
    connect(cancelButton_, &QPushButton::clicked, this, &QDialog::reject);
    for(QComboBox* c : {P.pvTarget, P.pvCount, P.pvStyle}) connect(c, &QComboBox::currentIndexChanged, this, [this] { refreshPreview(); });
    connect(P.pvName, &QLineEdit::textChanged, this, [this] { refreshPreview(); });
    connect(P.pvTarget, &QComboBox::currentIndexChanged, this, [this] {
        const auto t = EMC::TargetType(panel_->pvTarget->currentData().toInt());
        const QString sample = t == EMC::TargetType::Folder ? tr("pasta") : t == EMC::TargetType::Drive ? tr("Disco local") : t == EMC::TargetType::Background ? tr("pasta atual") : tr("exemplo.txt");
        const QSignalBlocker b(panel_->pvName);
        panel_->pvName->setText(sample);
        panel_->pvCount->setEnabled(t != EMC::TargetType::Background);
        refreshPreview();
    });

    // keyboard
    const auto shortcut = [this](const QKeySequence& seq, std::function<void()> fn) {
        auto* a = new QAction(this);
        a->setShortcut(seq);
        a->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        connect(a, &QAction::triggered, this, [fn = std::move(fn)] { fn(); });
        addAction(a);
    };
    shortcut(QKeySequence(Qt::ALT | Qt::Key_Up), [this] { moveUp(); });
    shortcut(QKeySequence(Qt::ALT | Qt::Key_Down), [this] { moveDown(); });
    shortcut(QKeySequence(Qt::ALT | Qt::Key_Left), [this] { outdent(); });
    shortcut(QKeySequence(Qt::ALT | Qt::Key_Right), [this] { indent(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Z), [this] { undo(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_Y), [this] { redo(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Z), [this] { redo(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_N), [this] { addEntry(false); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_D), [this] { duplicateSelected(); });
    shortcut(QKeySequence(Qt::CTRL | Qt::Key_S), [this] { apply(); });
    auto* del = new QShortcut(QKeySequence(Qt::Key_Delete), tree_, nullptr, nullptr, Qt::WidgetShortcut);
    connect(del, &QShortcut::activated, this, [this] { removeSelected(); });

    setTabOrder(surfaceTabs_, P.up);
    setTabOrder(P.remove, tree_);
}

void ExplorerMenuEditor::buildPanel(QWidget* page) {
    Panel& P = *panel_;
    P.page = page;
    auto* v = new QVBoxLayout(page);
    v->setContentsMargins(8, 8, 8, 8);
    v->setSpacing(8);
    P.note = new QLabel(page);
    P.note->setObjectName(QStringLiteral("menuEditorNote"));
    P.note->setWordWrap(true);
    v->addWidget(P.note);
    // The one standard entry with an option, shown on its own row: "Editar no editor de texto" on text files only (on by default) or on every file.
    P.onlyCompatible = new QCheckBox(tr("Mostrar s&omente em arquivos compatíveis"), page);
    P.onlyCompatible->setObjectName(QStringLiteral("menuEditorEditorOnlyCompatible"));
    P.onlyCompatible->setToolTip(tr("Ligada: a entrada aparece só em arquivos de texto (texto simples, código, scripts, JSON, XML, SVG, registros, arquivos vazios…) "
                                    "e, com vários itens selecionados, só se todos os arquivos forem de texto. Desligada: aparece em todos os arquivos."));
    P.onlyCompatible->setVisible(false);
    v->addWidget(P.onlyCompatible);
    connect(P.onlyCompatible, &QCheckBox::toggled, this, [this](bool on) {
        if(loadingPanel_ || closing_) return;
        Loc l;
        const QString id = selectedId();
        if(id.isEmpty() || !locate(rootList(), id, &l)) return;
        Entry& cur = (*l.list)[l.index];
        if(cur.kind != Kind::Builtin || cur.id != QLatin1String(EMC::kEditorId) || cur.onlyCompatible == on) return;
        cur.onlyCompatible = on;
        commit();
        refreshPreview();
    });

    P.general = new QGroupBox(tr("Entrada"), page);
    auto* gf = new QFormLayout(P.general);
    gf->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    P.label = new QLineEdit(P.general);
    P.label->setObjectName(QStringLiteral("menuEditorLabel"));
    P.label->setAccessibleName(tr("Rótulo"));
    P.label->setToolTip(tr("Texto da entrada. Use & antes da letra de atalho."));
    P.icon = new QLineEdit(P.general);
    P.icon->setObjectName(QStringLiteral("menuEditorIcon"));
    P.icon->setAccessibleName(tr("Ícone"));
    P.icon->setPlaceholderText(tr("nome no tema de ícones (opcional)"));
    P.enabled = new QCheckBox(tr("&Ativada (aparece no menu)"), P.general);
    P.enabled->setObjectName(QStringLiteral("menuEditorEnabled"));
    auto* l1 = new QLabel(tr("&Rótulo:"), P.general); l1->setBuddy(P.label);
    auto* l2 = new QLabel(tr("Í&cone:"), P.general); l2->setBuddy(P.icon);
    gf->addRow(l1, P.label);
    gf->addRow(l2, P.icon);
    gf->addRow(QString(), P.enabled);
    v->addWidget(P.general);

    P.command = new QGroupBox(tr("Comando"), page);
    auto* cf = new QFormLayout(P.command);
    cf->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    P.program = new QLineEdit(P.command);
    P.program->setObjectName(QStringLiteral("menuEditorProgram"));
    P.program->setAccessibleName(tr("Programa"));
    P.program->setPlaceholderText(tr("ex.: /usr/bin/convert ou eog"));
    P.args = new QPlainTextEdit(P.command);
    P.args->setObjectName(QStringLiteral("menuEditorArgs"));
    P.args->setAccessibleName(tr("Argumentos, um por linha"));
    P.args->setPlaceholderText(tr("um argumento por linha, ex.:\n%f"));
    P.args->setTabChangesFocus(true);
    P.args->setMinimumHeight(64);
    P.args->setMaximumHeight(110);
    P.args->setToolTip(EMC::placeholderHelp() + tr("\n\nCada linha é um argumento (sem aspas, sem shell). Use \\n para uma quebra de linha e \\\\ para uma barra."));
    P.args->installEventFilter(this);
    P.hint = new QLabel(tr("Marcadores: %f %F arquivo(s) · %n %N nome(s) · %d pasta · %p pasta do item · %u %U URL(s) · %% = %"), P.command);
    P.hint->setObjectName(QStringLiteral("menuEditorNote"));
    P.hint->setWordWrap(true);
    P.hint->setToolTip(EMC::placeholderHelp());
    P.workDir = new QLineEdit(P.command);
    P.workDir->setObjectName(QStringLiteral("menuEditorWorkDir"));
    P.workDir->setAccessibleName(tr("Pasta de trabalho"));
    P.workDir->setPlaceholderText(tr("vazio = a pasta exibida; caminho absoluto, %d ou %p"));
    P.terminal = new QCheckBox(tr("Executar em &terminal"), P.command);
    P.terminal->setObjectName(QStringLiteral("menuEditorTerminal"));
    P.wait = new QCheckBox(tr("&Esperar o término e mostrar falhas"), P.command);
    P.wait->setObjectName(QStringLiteral("menuEditorWait"));
    P.wait->setToolTip(tr("Desmarcado, o programa é iniciado e solto (não bloqueia nem aparece erro de saída)."));
    P.shell = new QCheckBox(tr("Executar no &shell (perigoso)"), P.command);
    P.shell->setObjectName(QStringLiteral("menuEditorShell"));
    P.shell->setToolTip(tr("O texto do campo Programa vira um script do /bin/sh; os argumentos chegam como $1, $2… (use \"$@\"). Não monte comandos com %f dentro do script."));
    P.shellWarn = new QLabel(tr("Atenção: no modo shell o texto do programa é interpretado pelo /bin/sh. Os arquivos continuam chegando como parâmetros ($1, $@), nunca dentro do texto."), P.command);
    P.shellWarn->setObjectName(QStringLiteral("menuEditorWarning"));
    P.shellWarn->setWordWrap(true);
    P.shellWarn->setVisible(false);
    auto* c1 = new QLabel(tr("Pro&grama:"), P.command); c1->setBuddy(P.program);
    auto* c2 = new QLabel(tr("Arg&umentos:"), P.command); c2->setBuddy(P.args);
    auto* c3 = new QLabel(tr("Pasta de tra&balho:"), P.command); c3->setBuddy(P.workDir);
    cf->addRow(c1, P.program);
    cf->addRow(c2, P.args);
    cf->addRow(QString(), P.hint);
    cf->addRow(c3, P.workDir);
    cf->addRow(QString(), P.terminal);
    cf->addRow(QString(), P.wait);
    cf->addRow(QString(), P.shell);
    cf->addRow(QString(), P.shellWarn);
    v->addWidget(P.command);

    P.filter = new QGroupBox(tr("Onde aparece"), page);
    auto* ff = new QFormLayout(P.filter);
    ff->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto* typeRow = new QWidget(P.filter);
    auto* tr1 = new QHBoxLayout(typeRow);
    tr1->setContentsMargins(0, 0, 0, 0);
    P.tFile = new QCheckBox(tr("Arquivo"), typeRow);
    P.tFile->setObjectName(QStringLiteral("menuEditorTypeFile"));
    P.tFolder = new QCheckBox(tr("Pasta"), typeRow);
    P.tFolder->setObjectName(QStringLiteral("menuEditorTypeFolder"));
    P.tDrive = new QCheckBox(tr("Unidade"), typeRow);
    P.tDrive->setObjectName(QStringLiteral("menuEditorTypeDrive"));
    P.tBackground = new QCheckBox(tr("Fundo da pasta"), typeRow);
    P.tBackground->setObjectName(QStringLiteral("menuEditorTypeBackground"));
    for(QCheckBox* c : {P.tFile, P.tFolder, P.tDrive, P.tBackground}) tr1->addWidget(c);
    tr1->addStretch(1);
    P.include = new QLineEdit(P.filter);
    P.include->setObjectName(QStringLiteral("menuEditorInclude"));
    P.include->setAccessibleName(tr("Somente para (nomes e tipos MIME)"));
    P.include->setPlaceholderText(tr("ex.: *.png; *.jpg; image/*  (vazio = todos)"));
    P.include->setToolTip(tr("Padrões separados por ;. Nomes (*.png, relatorio*) ou tipos MIME (image/*, text/plain). Com vários itens selecionados, todos precisam combinar."));
    P.exclude = new QLineEdit(P.filter);
    P.exclude->setObjectName(QStringLiteral("menuEditorExclude"));
    P.exclude->setAccessibleName(tr("Nunca para (nomes e tipos MIME)"));
    P.exclude->setPlaceholderText(tr("ex.: *.tmp; application/zip"));
    P.exclude->setToolTip(tr("Se qualquer item selecionado combinar com um destes padrões, a entrada não aparece."));
    P.minSel = new QSpinBox(P.filter);
    P.minSel->setObjectName(QStringLiteral("menuEditorMin"));
    P.minSel->setAccessibleName(tr("Mínimo de itens selecionados"));
    P.minSel->setRange(0, EMC::kMaxSelectionBound);
    P.minSel->setSpecialValueText(tr("sem mínimo"));
    P.maxSel = new QSpinBox(P.filter);
    P.maxSel->setObjectName(QStringLiteral("menuEditorMax"));
    P.maxSel->setAccessibleName(tr("Máximo de itens selecionados"));
    P.maxSel->setRange(0, EMC::kMaxSelectionBound);
    P.maxSel->setSpecialValueText(tr("sem máximo"));
    auto* ctxRow = new QWidget(P.filter);
    auto* cr = new QHBoxLayout(ctxRow);
    cr->setContentsMargins(0, 0, 0, 0);
    P.classic = new QCheckBox(tr("Menu clássico"), ctxRow);
    P.classic->setObjectName(QStringLiteral("menuEditorClassic"));
    P.modern = new QCheckBox(tr("Menu moderno"), ctxRow);
    P.modern->setObjectName(QStringLiteral("menuEditorModern"));
    cr->addWidget(P.classic);
    cr->addWidget(P.modern);
    cr->addStretch(1);
    auto* f1 = new QLabel(tr("&Tipos:"), P.filter);
    auto* f2 = new QLabel(tr("&Somente para:"), P.filter); f2->setBuddy(P.include);
    auto* f3 = new QLabel(tr("&Nunca para:"), P.filter); f3->setBuddy(P.exclude);
    auto* f4 = new QLabel(tr("&Mínimo de itens:"), P.filter); f4->setBuddy(P.minSel);
    auto* f5 = new QLabel(tr("Má&ximo de itens:"), P.filter); f5->setBuddy(P.maxSel);
    auto* f6 = new QLabel(tr("Estilo do menu:"), P.filter);
    f1->setBuddy(P.tFile);
    ff->addRow(f1, typeRow);
    ff->addRow(f2, P.include);
    ff->addRow(f3, P.exclude);
    ff->addRow(f4, P.minSel);
    ff->addRow(f5, P.maxSel);
    ff->addRow(f6, ctxRow);
    v->addWidget(P.filter);

    P.error = new QLabel(page);
    P.error->setObjectName(QStringLiteral("menuEditorError"));
    P.error->setWordWrap(true);
    P.error->setAccessibleName(tr("Problemas da entrada"));
    v->addWidget(P.error);
    v->addStretch(1);

    // edits -> model
    const auto touched = [this] { if(!loadingPanel_) commitPanel(); };
    for(QLineEdit* e : {P.label, P.icon, P.program, P.workDir, P.include, P.exclude}) connect(e, &QLineEdit::editingFinished, this, touched);
    for(QCheckBox* c : {P.enabled, P.terminal, P.wait, P.shell, P.classic, P.modern, P.tFile, P.tFolder, P.tDrive, P.tBackground}) connect(c, &QCheckBox::toggled, this, touched);
    for(QSpinBox* s : {P.minSel, P.maxSel}) connect(s, &QSpinBox::editingFinished, this, touched);
    for(QSpinBox* s : {P.minSel, P.maxSel}) connect(s, &QSpinBox::valueChanged, this, touched);
    connect(P.shell, &QCheckBox::toggled, this, [this](bool on) { panel_->shellWarn->setVisible(on); });
}

// ============================================================================================================================
// theme / chrome
// ============================================================================================================================
void ExplorerMenuEditor::applyTheme() {
    dark_ = ExplorerAnimation::darkMode();
    const auto& c = ExplorerTokens::chrome(dark_);
    const QString bg = QString::fromLatin1(dark_ ? "#202020" : "#f3f3f3");
    const QString field = QString::fromLatin1(c.field), text = QString::fromLatin1(c.text), dim = QString::fromLatin1(dark_ ? c.textSecondary : "#656565");   // (w19: #6d6d6d on #f3f3f3 measured 4.49:1 on the pixels; secondary text must reach 4.5:1)
    const QString dis = QString::fromLatin1(c.textDisabled), accent = QString::fromLatin1(c.accent), border = QString::fromLatin1(c.commandDivider);
    const QString hover = QString::fromLatin1(c.cmdHover), press = QString::fromLatin1(c.cmdPressed), fieldBorder = QString::fromLatin1(dark_ ? "#5a5a5a" : "#8a8a8a");
    const QString selBg = QString::fromLatin1(dark_ ? "#0a4d7a" : "#cce8ff");
    const QString btn = QString::fromLatin1(dark_ ? "#2d2d2d" : "#fdfdfd");
    const QString inputBg = QString::fromLatin1(dark_ ? "#2b2b2b" : "#ffffff");
    const QString css = QStringLiteral(
        "QDialog#explorerMenuEditor { background:%1; color:%2; }"
        "QDialog#explorerMenuEditor QLabel { color:%2; background:transparent; }"
        "QDialog#explorerMenuEditor QLabel#menuEditorNote { color:%3; }"
        "QDialog#explorerMenuEditor QLabel#menuEditorWarning, QDialog#explorerMenuEditor QLabel#menuEditorError { color:%12; }"
        "QDialog#explorerMenuEditor QLabel#menuEditorBanner { color:%12; border:1px solid %12; border-radius:4px; padding:4px 6px; }"
        "QDialog#explorerMenuEditor QWidget#menuEditorTitle { background:transparent; }"
        "QDialog#explorerMenuEditor QLabel#menuEditorTitleText { font-weight:600; }"
        "QDialog#explorerMenuEditor QGroupBox { border:1px solid %5; border-radius:6px; margin-top:12px; padding-top:6px; color:%2; }"
        "QDialog#explorerMenuEditor QGroupBox::title { subcontrol-origin:margin; left:8px; padding:0 4px; color:%2; }"
        "QDialog#explorerMenuEditor QPushButton { background:%6; color:%2; border:1px solid %5; border-radius:4px; padding:3px 10px; min-height:20px; }"
        "QDialog#explorerMenuEditor QPushButton:hover { background:%7; }"
        "QDialog#explorerMenuEditor QPushButton:pressed { background:%8; }"
        "QDialog#explorerMenuEditor QPushButton:disabled { color:%9; background:%1; }"
        "QDialog#explorerMenuEditor QPushButton:default { border:1px solid %4; }"
        "QDialog#explorerMenuEditor QPushButton:focus { border:1px solid %4; }"
        "QDialog#explorerMenuEditor QLineEdit, QDialog#explorerMenuEditor QPlainTextEdit, QDialog#explorerMenuEditor QSpinBox, QDialog#explorerMenuEditor QComboBox {"
        "  background:%10; color:%2; border:1px solid %5; border-bottom:1px solid %11; border-radius:4px; padding:2px 4px; selection-background-color:%4; selection-color:%13; }"
        "QDialog#explorerMenuEditor QLineEdit:focus, QDialog#explorerMenuEditor QPlainTextEdit:focus, QDialog#explorerMenuEditor QSpinBox:focus, QDialog#explorerMenuEditor QComboBox:focus { border-bottom:2px solid %4; }"
        "QDialog#explorerMenuEditor QLineEdit:disabled, QDialog#explorerMenuEditor QPlainTextEdit:disabled, QDialog#explorerMenuEditor QSpinBox:disabled { color:%9; background:%1; }"
        "QDialog#explorerMenuEditor QComboBox QAbstractItemView { background:%10; color:%2; selection-background-color:%14; selection-color:%2; outline:0; }"
        "QDialog#explorerMenuEditor QTreeWidget { background:%10; color:%2; border:1px solid %5; border-radius:4px; outline:0; alternate-background-color:%1; }"
        "QDialog#explorerMenuEditor QTreeWidget::item { padding:2px 0; }"
        "QDialog#explorerMenuEditor QTreeWidget::item:selected { background:%14; color:%2; }"
        "QDialog#explorerMenuEditor QHeaderView::section { background:%1; color:%3; border:0; border-bottom:1px solid %5; padding:3px 6px; }"
        "QDialog#explorerMenuEditor QTabWidget::pane { border:1px solid %5; border-radius:4px; top:-1px; background:%1; }"
        "QDialog#explorerMenuEditor QTabBar::tab { background:transparent; color:%3; padding:5px 12px; border:0; border-bottom:2px solid transparent; margin-right:2px; min-width:0; }"
        "QDialog#explorerMenuEditor QTabBar::tab:selected { color:%2; border-bottom:2px solid %4; }"
        "QDialog#explorerMenuEditor QTabBar::tab:hover { background:%7; }"
        "QDialog#explorerMenuEditor QScrollArea, QDialog#explorerMenuEditor QScrollArea > QWidget > QWidget { background:transparent; }"
        "QDialog#explorerMenuEditor QCheckBox { color:%2; spacing:6px; }"
        "QDialog#explorerMenuEditor QCheckBox:disabled { color:%9; }"
        "QDialog#explorerMenuEditor QSplitter::handle { background:transparent; }"
        "QDialog#explorerMenuEditor QScrollBar:vertical { background:transparent; width:10px; margin:0; }"
        "QDialog#explorerMenuEditor QScrollBar::handle:vertical { background:%5; min-height:24px; border-radius:4px; }"
        "QDialog#explorerMenuEditor QScrollBar::add-line, QDialog#explorerMenuEditor QScrollBar::sub-line { height:0; }"
        "QToolTip { background:%10; color:%2; border:1px solid %5; padding:3px; }")
        .arg(bg, text, dim, accent, border, btn, hover, press, dis)
        .arg(inputBg, fieldBorder)
        .arg(QString::fromLatin1(dark_ ? "#ff8a80" : "#b3261e"), QString::fromLatin1("#ffffff"), selBg);
    Q_UNUSED(field);
    setStyleSheet(css);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, QColor(bg));
    pal.setColor(QPalette::WindowText, QColor(text));
    pal.setColor(QPalette::Base, QColor(inputBg));
    pal.setColor(QPalette::Text, QColor(text));
    pal.setColor(QPalette::Button, QColor(btn));
    pal.setColor(QPalette::ButtonText, QColor(text));
    pal.setColor(QPalette::ToolTipBase, QColor(inputBg));
    pal.setColor(QPalette::ToolTipText, QColor(text));
    pal.setColor(QPalette::PlaceholderText, QColor(dim));
    pal.setColor(QPalette::Highlight, QColor(accent));
    pal.setColor(QPalette::HighlightedText, QColor(dark_ ? "#000000" : "#ffffff"));
    setPalette(pal);
    if(surfaceTabs_) surfaceTabs_->setMinimumWidth(surfaceTabs_->sizeHint().width());   // both surfaces always visible
    if(auto* cb = static_cast<CloseButton*>(closeBtn_)) { cb->ink = QColor(text); cb->radius = radius_; cb->update(); }
    if(tree_) rebuildTree();
}

void ExplorerMenuEditor::changeEvent(QEvent* e) {
    QDialog::changeEvent(e);
    if((e->type() == QEvent::PaletteChange || e->type() == QEvent::ThemeChange) && dark_ != ExplorerAnimation::darkMode()) applyTheme();
    if(e->type() == QEvent::WindowStateChange) {
        radius_ = (chrome_ == ExplorerWindowShape::Chrome::Plain || isMaximized() || isFullScreen()) ? 0 : ExplorerWindowShape::kRadius;
        if(chrome_ == ExplorerWindowShape::Chrome::Mask) ExplorerWindowShape::applyRoundedMask(this, radius_);
        update();
    }
}

void ExplorerMenuEditor::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto& c = ExplorerTokens::chrome(dark_);
    const QRectF r(rect());
    p.fillPath(ExplorerWindowShape::roundedPath(r, radius_), palette().color(QPalette::Window));
    p.setPen(QPen(QColor(QString::fromLatin1(dark_ ? "#505050" : c.windowBorder)), 1));
    p.setBrush(Qt::NoBrush);
    p.drawPath(ExplorerWindowShape::roundedPath(r.adjusted(0.5, 0.5, -0.5, -0.5), qMax<qreal>(0, radius_ - 0.5)));
}

void ExplorerMenuEditor::resizeEvent(QResizeEvent* e) {
    QDialog::resizeEvent(e);
    if(chrome_ == ExplorerWindowShape::Chrome::Mask) ExplorerWindowShape::applyRoundedMask(this, radius_);
}

void ExplorerMenuEditor::showEvent(QShowEvent* e) {
    QDialog::showEvent(e);
    if(chrome_ == ExplorerWindowShape::Chrome::Mask) ExplorerWindowShape::applyRoundedMask(this, radius_);
}

Qt::Edges ExplorerMenuEditor::edgesAt(const QPoint& pos) const {
    Qt::Edges e;
    if(isMaximized() || isFullScreen()) return e;
    if(pos.x() < kEdgeMargin) e |= Qt::LeftEdge;
    if(pos.x() >= width() - kEdgeMargin) e |= Qt::RightEdge;
    if(pos.y() < kEdgeMargin - 2) e |= Qt::TopEdge;
    if(pos.y() >= height() - kEdgeMargin) e |= Qt::BottomEdge;
    return e;
}

void ExplorerMenuEditor::mouseMoveEvent(QMouseEvent* e) {
    const Qt::Edges edges = edgesAt(e->position().toPoint());
    const bool h = edges.testFlag(Qt::LeftEdge) || edges.testFlag(Qt::RightEdge), v = edges.testFlag(Qt::TopEdge) || edges.testFlag(Qt::BottomEdge);
    if(h && v) setCursor((edges.testFlag(Qt::TopEdge) == edges.testFlag(Qt::LeftEdge)) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
    else if(h) setCursor(Qt::SizeHorCursor);
    else if(v) setCursor(Qt::SizeVerCursor);
    else unsetCursor();
    QDialog::mouseMoveEvent(e);
}

void ExplorerMenuEditor::mousePressEvent(QMouseEvent* e) {
    if(e->button() == Qt::LeftButton && windowHandle()) {
        const Qt::Edges edges = edgesAt(e->position().toPoint());
        if(edges && windowHandle()->startSystemResize(edges)) return;
    }
    QDialog::mousePressEvent(e);
}

bool ExplorerMenuEditor::eventFilter(QObject* watched, QEvent* event) {
    if(!closing_ && panel_ && watched == panel_->args && event->type() == QEvent::FocusOut && !loadingPanel_) commitPanel();
    if(watched == title_ || (watched && watched->parent() == title_ && qobject_cast<QLabel*>(watched))) {
        if(event->type() == QEvent::MouseButtonPress && windowHandle() && static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton)
            if(windowHandle()->startSystemMove()) return true;
        if(event->type() == QEvent::MouseButtonDblClick) { setWindowState(isMaximized() ? windowState() & ~Qt::WindowMaximized : windowState() | Qt::WindowMaximized); return true; }
    }
    return QDialog::eventFilter(watched, event);
}

void ExplorerMenuEditor::saveGeometryState() {
    QSettings s(editorSettingsPath(), QSettings::IniFormat);
    s.setValue(QStringLiteral("geometry"), saveGeometry());
    s.setValue(QStringLiteral("splitter"), splitter_->saveState());
    s.setValue(QStringLiteral("surface"), surface_ == Surface::Item ? 0 : 1);
}

void ExplorerMenuEditor::restoreGeometryState() {
    QSettings s(editorSettingsPath(), QSettings::IniFormat);
    const QByteArray g = s.value(QStringLiteral("geometry")).toByteArray();
    if(!g.isEmpty() && restoreGeometry(g)) geometryRestored_ = true;
    const QByteArray sp = s.value(QStringLiteral("splitter")).toByteArray();
    if(!sp.isEmpty()) splitter_->restoreState(sp);
}

void ExplorerMenuEditor::done(int r) {
    saveGeometryState();
    QDialog::done(r);
}

void ExplorerMenuEditor::reject() {
    commitPanel();
    if(dirty() && !confirm(tr("Personalizar menu de contexto"), tr("Descartar as alterações que ainda não foram aplicadas?"))) return;
    QDialog::reject();
}

// ============================================================================================================================
// model operations
// ============================================================================================================================
bool ExplorerMenuEditor::dirty() const { return working_ != applied_; }
QString ExplorerMenuEditor::selectedId() const { auto* it = tree_ ? tree_->currentItem() : nullptr; return it ? it->data(0, kIdRole).toString() : QString(); }
bool ExplorerMenuEditor::selectEntry(const QString& id) {
    QTreeWidgetItem* it = items_.value(id);
    if(!it) return false;
    tree_->setCurrentItem(it);
    return true;
}

void ExplorerMenuEditor::setConfig(const Config& config) {
    working_ = config;
    EMC::normalize(&working_);
    history_ = {working_};
    pos_ = 0;
    rebuildTree();
}

void ExplorerMenuEditor::setSurface(Surface s) {
    commitPanel();
    surface_ = s;
    rebuilding_ = true;
    surfaceTabs_->setCurrentIndex(s == Surface::Item ? 0 : 1);
    rebuilding_ = false;
    // the preview target must belong to the surface
    Panel& P = *panel_;
    const bool bg = s == Surface::Background;
    const QSignalBlocker b(P.pvTarget);
    P.pvTarget->clear();
    if(bg) P.pvTarget->addItem(tr("Fundo da pasta"), int(EMC::TargetType::Background));
    else {
        P.pvTarget->addItem(tr("Arquivo"), int(EMC::TargetType::File));
        P.pvTarget->addItem(tr("Pasta"), int(EMC::TargetType::Folder));
        P.pvTarget->addItem(tr("Unidade"), int(EMC::TargetType::Drive));
    }
    P.pvName->setText(bg ? tr("pasta atual") : tr("exemplo.txt"));
    P.pvCount->setEnabled(!bg);
    rebuildTree();
}

void ExplorerMenuEditor::commit() {
    while(history_.size() > pos_ + 1) history_.removeLast();
    history_.push_back(working_);
    if(history_.size() > 200) history_.removeFirst();
    pos_ = history_.size() - 1;
    refreshButtons();
}

void ExplorerMenuEditor::undo() {
    commitPanel();
    if(!canUndo()) return;
    const QString keep = selectedId();
    working_ = history_.at(--pos_);
    rebuildTree(keep);
}
void ExplorerMenuEditor::redo() {
    commitPanel();
    if(!canRedo()) return;
    const QString keep = selectedId();
    working_ = history_.at(++pos_);
    rebuildTree(keep);
}

bool ExplorerMenuEditor::moveEntry(const QString& id, const QString& newParentId, int index) {
    commitPanel();
    Loc src;
    if(!locate(rootList(), id, &src)) return false;
    const Entry moving = (*src.list).at(src.index);
    if(moving.kind == Kind::Builtin && !newParentId.isEmpty()) { message(tr("Itens padrão só podem ficar no nível raiz do menu.")); return false; }
    if(newParentId == id || contains(moving, newParentId)) { message(tr("Uma entrada não pode ser movida para dentro de si mesma.")); return false; }
    int depth = 0;
    QList<Entry>* dest = listOf(rootList(), newParentId, &depth);
    if(!dest) return false;
    if(depth + heightOf(moving) > EMC::kMaxSubmenuDepth) { message(tr("Submenus aninhados demais (máximo %1 níveis).").arg(EMC::kMaxSubmenuDepth)); return false; }
    // remove first; the index refers to the list before the removal
    const bool sameList = src.list == dest;
    src.list->removeAt(src.index);
    // the destination pointer may have moved with the removal of a sibling: look it up again
    dest = listOf(rootList(), newParentId, &depth);
    if(!dest) return false;
    int at = index;
    if(sameList && src.index < at) --at;
    at = qBound(0, at, int(dest->size()));
    dest->insert(at, moving);
    commit();
    rebuildTree(id);
    return true;
}

bool ExplorerMenuEditor::moveUp() {
    const QString id = selectedId();
    Loc l;
    if(id.isEmpty() || !locate(rootList(), id, &l) || l.index == 0) return false;
    return moveEntry(id, l.parentId, l.index - 1);
}
bool ExplorerMenuEditor::moveDown() {
    const QString id = selectedId();
    Loc l;
    if(id.isEmpty() || !locate(rootList(), id, &l) || l.index + 1 >= l.list->size()) return false;
    return moveEntry(id, l.parentId, l.index + 2);
}
bool ExplorerMenuEditor::indent() {
    const QString id = selectedId();
    Loc l;
    if(id.isEmpty() || !locate(rootList(), id, &l) || l.index == 0) return false;
    const Entry& prev = l.list->at(l.index - 1);
    if(prev.kind != Kind::Submenu) return false;
    return moveEntry(id, prev.id, prev.children.size());
}
bool ExplorerMenuEditor::outdent() {
    const QString id = selectedId();
    Loc l;
    if(id.isEmpty() || !locate(rootList(), id, &l) || l.parentId.isEmpty()) return false;
    Loc parent;
    if(!locate(rootList(), l.parentId, &parent)) return false;
    return moveEntry(id, parent.parentId, parent.index + 1);
}

QString ExplorerMenuEditor::addEntry(bool submenu) {
    commitPanel();
    Entry e;
    e.kind = submenu ? Kind::Submenu : Kind::Custom;
    e.id = EMC::newCustomId();
    e.label = submenu ? tr("Novo submenu") : tr("Nova entrada");
    // after the selected entry, in the same list; at the end of the root when nothing is selected
    Loc l;
    const QString sel = selectedId();
    if(!sel.isEmpty() && locate(rootList(), sel, &l)) l.list->insert(l.index + 1, e);
    else rootList().push_back(e);
    commit();
    rebuildTree(e.id);
    panel_->label->setFocus();
    panel_->label->selectAll();
    return e.id;
}

QString ExplorerMenuEditor::addChildEntry() {
    commitPanel();
    const QString sel = selectedId();
    Loc l;
    if(sel.isEmpty() || !locate(rootList(), sel, &l)) return {};
    Entry& cur = (*l.list)[l.index];
    Entry e;
    e.kind = Kind::Custom;
    e.id = EMC::newCustomId();
    e.label = tr("Nova subentrada");
    if(cur.kind == Kind::Submenu) cur.children.push_back(e);
    else if(!l.parentId.isEmpty()) l.list->insert(l.index + 1, e);
    else return {};
    commit();
    rebuildTree(e.id);
    panel_->label->setFocus();
    panel_->label->selectAll();
    return e.id;
}

QString ExplorerMenuEditor::addSeparator() {
    commitPanel();
    Entry e;
    e.kind = Kind::Separator;
    e.id = EMC::newSeparatorId();
    Loc l;
    const QString sel = selectedId();
    if(!sel.isEmpty() && locate(rootList(), sel, &l)) l.list->insert(l.index + 1, e);
    else rootList().push_back(e);
    commit();
    rebuildTree(e.id);
    return e.id;
}

QString ExplorerMenuEditor::duplicateSelected() {
    commitPanel();
    const QString sel = selectedId();
    Loc l;
    if(sel.isEmpty() || !locate(rootList(), sel, &l)) return {};
    Entry copy = l.list->at(l.index);
    if(copy.kind == Kind::Builtin) return {};
    QSet<QString> used;
    collectUsedIds(rootList(), &used);
    renew(&copy, &used);
    if(copy.kind == Kind::Custom || copy.kind == Kind::Submenu) copy.label = tr("%1 (cópia)").arg(copy.label).left(EMC::kMaxLabel);
    l.list->insert(l.index + 1, copy);
    commit();
    rebuildTree(copy.id);
    return copy.id;
}

bool ExplorerMenuEditor::removeSelected() {
    commitPanel();
    const QString sel = selectedId();
    Loc l;
    if(sel.isEmpty() || !locate(rootList(), sel, &l)) return false;
    if(l.list->at(l.index).kind == Kind::Builtin) { message(tr("Itens padrão não podem ser removidos; só reordenados.")); return false; }
    // the next entry (or the previous one) takes the selection
    QString next;
    if(l.index + 1 < l.list->size()) next = l.list->at(l.index + 1).id;
    else if(l.index > 0) next = l.list->at(l.index - 1).id;
    else next = l.parentId;
    l.list->removeAt(l.index);
    commit();
    rebuildTree(next);
    return true;
}

void ExplorerMenuEditor::restoreDefaults(bool confirmed) {
    commitPanel();
    if(!confirmed && !confirm(tr("Restaurar padrão"), tr("Remover todas as entradas personalizadas e voltar à ordem de fábrica do menu de contexto? A alteração só vale depois de Aplicar, e pode ser desfeita antes disso."))) return;
    working_ = EMC::defaultConfig();
    commit();
    rebuildTree();
    message(tr("Menu padrão restaurado (ainda não aplicado)."), false);
}

QStringList ExplorerMenuEditor::problems() const {
    QStringList out;
    for(const auto& p : EMC::validate(working_)) out << EMC::describe(p);
    return out;
}

bool ExplorerMenuEditor::apply() {
    commitPanel();
    const QStringList bad = problems();
    if(!bad.isEmpty()) {
        message(tr("Não é possível aplicar: %1").arg(bad.first()));
        return false;
    }
    // Another window or process may have written the file since this one read it: never overwrite that silently.
    if(ExplorerMenuStore::fingerprint(ExplorerMenuStore::filePath()) != openedFp_) {
        const Conflict choice = conflictHandler() ? conflictHandler()(this) : askConflict();
        if(choice == Conflict::Cancel) { message(tr("Aplicar cancelado: o arquivo do menu foi alterado por outra janela ou programa desde que este editor o leu.")); return false; }
        if(choice == Conflict::Reload) { reloadFromDisk(); return false; }
    }
    EMC::normalize(&working_);
    QString error;
    ExplorerMenuStore::Fingerprint written;
    if(!ExplorerMenuStore::setCurrent(working_, &error, &written)) {
        message(tr("Não foi possível gravar a configuração: %1").arg(error));
        return false;
    }
    openedFp_ = written;   // the bytes this window wrote, not a second read of the file
    applied_ = working_;
    banner_->setVisible(false);
    message(tr("Aplicado. Vale já para o próximo menu de contexto de todas as janelas."), false);
    refreshButtons();
    return true;
}

ExplorerMenuEditor::Conflict ExplorerMenuEditor::askConflict() {
    QMessageBox box(QMessageBox::Warning, tr("Personalizar menu de contexto"),
                    tr("O arquivo do menu de contexto foi alterado por outra janela ou programa depois que este editor o abriu.\n\nSe você aplicar agora, essas alterações serão perdidas."),
                    QMessageBox::NoButton, this);
    auto* reload = box.addButton(tr("&Recarregar do arquivo (descarta as minhas alterações)"), QMessageBox::AcceptRole);
    auto* overwrite = box.addButton(tr("&Sobrescrever com o que está aqui"), QMessageBox::DestructiveRole);
    auto* cancel = box.addButton(tr("Cancelar"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.exec();
    if(box.clickedButton() == reload) return Conflict::Reload;
    if(box.clickedButton() == overwrite) return Conflict::Overwrite;
    return Conflict::Cancel;
}

void ExplorerMenuEditor::reloadFromDisk() {
    const ExplorerMenuStore::Snapshot snap = ExplorerMenuStore::snapshot();
    openedFp_ = snap.fingerprint;
    applied_ = snap.load.config;
    setConfig(applied_);
    applied_ = working_;   // normalised like the working copy: not "dirty"
    const QStringList warnings = ExplorerMenuStore::currentWarnings();
    banner_->setVisible(!warnings.isEmpty());
    if(!warnings.isEmpty()) banner_->setText(warnings.join(QLatin1Char('\n')));
    message(tr("Recarregado do arquivo: as alterações feitas fora deste editor foram carregadas e as suas foram descartadas."), false);
}

bool ExplorerMenuEditor::confirm(const QString& title, const QString& text) {
    if(confirmHandler()) return confirmHandler()(this, title, text);
    QMessageBox box(QMessageBox::Question, title, text, QMessageBox::Yes | QMessageBox::No, this);
    box.setDefaultButton(QMessageBox::No);
    box.button(QMessageBox::Yes)->setText(tr("Sim"));
    box.button(QMessageBox::No)->setText(tr("Não"));
    return box.exec() == QMessageBox::Yes;
}

void ExplorerMenuEditor::message(const QString& text, bool error) {
    if(!status_) return;
    status_->setText(text);
    status_->setProperty("error", error);
    status_->setStyleSheet(error ? QStringLiteral("QLabel#menuEditorStatus { color:%1; }").arg(dark_ ? QStringLiteral("#ff8a80") : QStringLiteral("#b3261e")) : QString());
    status_->setAccessibleDescription(text);
}

// ============================================================================================================================
// export / import
// ============================================================================================================================
bool ExplorerMenuEditor::exportTo(const QString& path, EMC::ExportScope scope, QString* error) {
    commitPanel();
    const QByteArray json = EMC::toJson(working_, scope);
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(json) != json.size()) {
        if(error) *error = f.errorString();
        message(tr("Não foi possível exportar: %1").arg(f.errorString()));
        return false;
    }
    f.close();
    message(tr("Exportado para %1").arg(path), false);
    return true;
}

void ExplorerMenuEditor::onExport() {
    QMessageBox box(QMessageBox::Question, tr("Exportar menu"), tr("O que exportar?"), QMessageBox::NoButton, this);
    auto* all = box.addButton(tr("Tudo (padrão + personalizadas)"), QMessageBox::AcceptRole);
    auto* custom = box.addButton(tr("Só entradas personalizadas"), QMessageBox::AcceptRole);
    box.addButton(tr("Cancelar"), QMessageBox::RejectRole);
    box.exec();
    if(box.clickedButton() != all && box.clickedButton() != custom) return;
    const QString path = ExplorerFileDialog::getSaveFileName(this, tr("Exportar menu de contexto"), QDir::homePath() + QStringLiteral("/menu-de-contexto.json"), tr("Menu de contexto (*.json);;Todos os arquivos (*)"));
    if(path.isEmpty()) return;
    exportTo(path, box.clickedButton() == all ? EMC::ExportScope::All : EMC::ExportScope::CustomOnly);
}

void ExplorerMenuEditor::onImport() {
    const QString path = ExplorerFileDialog::getOpenFileName(this, tr("Importar menu de contexto"), QDir::homePath(), tr("Menu de contexto (*.json);;Todos os arquivos (*)"));
    if(!path.isEmpty()) importFile(path);
}

ExplorerMenuImportDialog* ExplorerMenuEditor::importFile(const QString& path) {
    commitPanel();
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) { message(tr("Não foi possível ler %1: %2").arg(path, f.errorString())); return nullptr; }
    if(f.size() > EMC::kMaxFileBytes) { message(tr("%1: arquivo grande demais (máximo %2 KiB).").arg(QFileInfo(path).fileName()).arg(EMC::kMaxFileBytes / 1024)); return nullptr; }
    const QByteArray data = f.read(EMC::kMaxFileBytes + 1);
    f.close();
    const EMC::ParseResult parsed = EMC::parseJson(data);
    if(!parsed.ok()) {
        QStringList lines;
        for(const auto& p : parsed.errors) lines << EMC::describe(p);
        auto* box = new ExplorerFramedDialog(this, tr("Importação recusada"), editorDialogTheme());
        box->setObjectName(QStringLiteral("menuEditorImportErrors"));
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setPalette(palette());
        auto* v = new QVBoxLayout(box->client());
        v->setContentsMargins(12, 10, 12, 12);
        auto* head = new QLabel(tr("O arquivo %1 não foi importado: ele não passou na validação. Nada foi alterado.").arg(QFileInfo(path).fileName()), box->client());
        head->setWordWrap(true);
        v->addWidget(head);
        auto* list = new QPlainTextEdit(lines.join(QLatin1Char('\n')), box->client());
        list->setObjectName(QStringLiteral("menuEditorImportErrorList"));
        list->setReadOnly(true);
        list->setAccessibleName(tr("Erros por caminho"));
        v->addWidget(list, 1);
        auto* bb = new QDialogButtonBox(QDialogButtonBox::Close, box->client());
        connect(bb, &QDialogButtonBox::rejected, box, &QDialog::reject);
        v->addWidget(bb);
        list->setMinimumHeight(160);
        box->fitToLayout(620);
        box->setWindowModality(Qt::WindowModal);
        box->open();
        message(tr("Importação recusada: %1").arg(EMC::describe(parsed.errors.first())));
        return nullptr;
    }
    auto* dlg = new ExplorerMenuImportDialog(QFileInfo(path).fileName(), parsed, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    import_ = dlg;
    connect(dlg, &QDialog::accepted, this, [this, dlg] { importConfig(dlg->imported(), dlg->mode()); });
    dlg->setWindowModality(Qt::WindowModal);
    dlg->open();
    return dlg;
}

void ExplorerMenuEditor::importConfig(const Config& imported, EMC::ImportMode mode) {
    QStringList notes;
    working_ = EMC::importInto(working_, imported, mode, &notes);
    commit();
    rebuildTree();
    message(tr("Importado (%1 entradas personalizadas no total); ainda não aplicado.").arg(EMC::countCustom(working_)), false);
}

// ============================================================================================================================
// view refresh
// ============================================================================================================================
void ExplorerMenuEditor::rebuildTree(const QString& selectId) {
    if(!tree_) return;
    const QString keep = selectId.isEmpty() ? selectedId() : selectId;
    rebuilding_ = true;
    tree_->clear();
    items_.clear();
    const QIcon lock = lockIcon(QColor(QString::fromLatin1(ExplorerTokens::chrome(dark_).textSecondary)), devicePixelRatioF());
    std::function<void(const QList<Entry>&, QTreeWidgetItem*, int)> add = [&](const QList<Entry>& list, QTreeWidgetItem* parent, int depth) {
        for(int i = 0; i < list.size(); ++i) {
            const Entry& e = list.at(i);
            auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree_);
            item->setData(0, kIdRole, e.id);
            item->setData(0, kKindRole, int(e.kind));
            item->setText(1, kindText(e));
            Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled;
            item->setFlags(flags);
            switch(e.kind) {
            case Kind::Builtin: {
                const auto* info = EMC::builtinInfo(surface_, e.id);
                item->setText(0, info ? QCoreApplication::translate("PCManFM::ExplorerMenuEditor", info->label) : e.id);
                item->setIcon(0, lock);
                item->setToolTip(1, tr("Item padrão do menu: pode ser reordenado, não pode ser removido nem alterado."));
                break;
            }
            case Kind::Separator:
                item->setText(0, tr("──────  separador  ──────"));
                item->setForeground(0, QColor(QString::fromLatin1(ExplorerTokens::chrome(dark_).textSecondary)));
                if(EMC::isFactorySeparatorId(e.id)) item->setToolTip(1, tr("Separador padrão: pode ser movido ou removido."));
                break;
            case Kind::Custom:
            case Kind::Submenu: {
                item->setText(0, plainLabel(e.label));
                if(!e.icon.isEmpty()) item->setIcon(0, QIcon::fromTheme(e.icon));
                if(!e.enabled) item->setForeground(0, QColor(QString::fromLatin1(ExplorerTokens::chrome(dark_).textDisabled)));
                Entry own = e;
                own.children.clear();
                const auto errs = EMC::validateEntry(own, surface_, QString(), depth);
                if(!errs.isEmpty()) {
                    item->setForeground(0, QColor(QString::fromLatin1(dark_ ? "#ff8a80" : "#b3261e")));
                    item->setToolTip(1, errs.first().message);
                    item->setText(1, kindText(e) + QStringLiteral(" ⚠"));
                } else if(e.kind == Kind::Custom) item->setToolTip(1, EMC::commandLineForDisplay(e.command));
                break;
            }
            }
            item->setToolTip(0, item->text(0));            // the whole text when the row is elided
            item->setData(0, kTextFitElidableRole, true);
            items_.insert(e.id, item);
            if(e.kind == Kind::Submenu) add(e.children, item, depth + 1);
        }
    };
    add(working_.layout(surface_), nullptr, 0);
    tree_->expandAll();
    rebuilding_ = false;
    if(auto* it = items_.value(keep)) tree_->setCurrentItem(it);
    else if(tree_->topLevelItemCount() > 0) tree_->setCurrentItem(tree_->topLevelItem(0));
    refreshButtons();
    refreshPanel();
    refreshPreview();
    refreshProblems();
}

void ExplorerMenuEditor::refreshButtons() {
    if(!panel_ || !panel_->up) return;
    Panel& P = *panel_;
    const QString id = selectedId();
    Loc l;
    const bool have = !id.isEmpty() && locate(rootList(), id, &l);
    const Entry* e = have ? &l.list->at(l.index) : nullptr;
    const bool builtin = e && e->kind == Kind::Builtin;
    P.up->setEnabled(have && l.index > 0);
    P.down->setEnabled(have && l.index + 1 < l.list->size());
    P.outdent->setEnabled(have && !l.parentId.isEmpty());
    P.indent->setEnabled(have && !builtin ? (l.index > 0 && l.list->at(l.index - 1).kind == Kind::Submenu && (l.depth + 1 + heightOf(*e) <= EMC::kMaxSubmenuDepth)) : false);
    P.addChild->setEnabled(have && (e->kind == Kind::Submenu || !l.parentId.isEmpty()));
    P.dup->setEnabled(have && !builtin);
    P.remove->setEnabled(have && !builtin);
    P.remove->setToolTip(builtin ? tr("Itens padrão não podem ser removidos; só reordenados.") : tr("Remove a entrada personalizada (Delete)."));
    P.undo->setEnabled(canUndo());
    P.redo->setEnabled(canRedo());
    const bool ok = problems().isEmpty();
    applyButton_->setEnabled(dirty() && ok);
    okButton_->setEnabled(ok);
}

void ExplorerMenuEditor::refreshPanel() {
    if(!panel_ || !panel_->label) return;
    Panel& P = *panel_;
    loadingPanel_ = true;
    const QString id = selectedId();
    Loc l;
    const Entry* e = (!id.isEmpty() && locate(rootList(), id, &l)) ? &l.list->at(l.index) : nullptr;
    const bool editable = e && (e->kind == Kind::Custom || e->kind == Kind::Submenu);
    const bool isCmd = e && e->kind == Kind::Custom;
    P.general->setVisible(editable);
    P.command->setVisible(isCmd);
    P.filter->setVisible(editable);
    P.error->setVisible(editable);
    P.note->setVisible(!editable);
    const bool editorOption = e && e->kind == Kind::Builtin && surface_ == Surface::Item && e->id == QLatin1String(EMC::kEditorId);
    P.onlyCompatible->setVisible(editorOption);
    if(editorOption) P.onlyCompatible->setChecked(e->onlyCompatible);
    if(!e) P.note->setText(tr("Selecione uma entrada na lista, ou use Adicionar entrada."));
    else if(e->kind == Kind::Builtin) {
        const auto* info = EMC::builtinInfo(surface_, e->id);
        P.note->setText(tr("«%1» é um item padrão do menu de contexto. Ele pode ser movido (Subir, Descer, arrastar), mas não pode ser removido, renomeado nem alterado.")
                            .arg(info ? plainLabel(QCoreApplication::translate("PCManFM::ExplorerMenuEditor", info->label)) : e->id));
        if(editorOption) P.note->setText(P.note->text() + QLatin1Char('\n') + P.onlyCompatible->toolTip());
    } else if(e->kind == Kind::Separator) P.note->setText(tr("Separador: uma linha entre grupos de entradas. Pode ser movido, duplicado ou removido."));
    if(editable) {
        P.label->setText(e->label);
        P.icon->setText(e->icon);
        P.enabled->setChecked(e->enabled);
        P.program->setText(e->command.program);
        P.args->setPlainText(argsToText(e->command.args));
        P.workDir->setText(e->command.workDir);
        P.terminal->setChecked(e->command.inTerminal);
        P.wait->setChecked(e->command.wait);
        P.shell->setChecked(e->command.useShell);
        P.shellWarn->setVisible(e->command.useShell);
        const bool bg = surface_ == Surface::Background;
        P.tFile->setVisible(!bg); P.tFolder->setVisible(!bg); P.tDrive->setVisible(!bg); P.tBackground->setVisible(bg);
        const auto has = [&](const char* t) { return e->filter.types.contains(QString::fromLatin1(t)); };
        const bool any = e->filter.types.isEmpty();
        P.tFile->setChecked(any || has("file"));
        P.tFolder->setChecked(any || has("folder"));
        P.tDrive->setChecked(any || has("drive"));
        P.tBackground->setChecked(any || has("background"));
        P.include->setText(glue(e->filter.include));
        P.exclude->setText(glue(e->filter.exclude));
        P.minSel->setValue(e->filter.minSelected);
        P.maxSel->setValue(e->filter.maxSelected);
        P.classic->setChecked(e->filter.classic);
        P.modern->setChecked(e->filter.modern);
        Entry own = *e;
        own.children.clear();
        QStringList msgs;
        for(const auto& pr : EMC::validateEntry(own, surface_, QString(), l.depth)) msgs << pr.message;
        P.error->setText(msgs.join(QLatin1Char('\n')));
    }
    loadingPanel_ = false;
}

void ExplorerMenuEditor::commitPanel() {
    if(closing_ || loadingPanel_ || !panel_ || !panel_->label) return;
    const QString id = selectedId();
    Loc l;
    if(id.isEmpty() || !locate(rootList(), id, &l)) return;
    Entry& cur = (*l.list)[l.index];
    if(cur.kind != Kind::Custom && cur.kind != Kind::Submenu) return;
    Panel& P = *panel_;
    Entry e = cur;
    e.label = P.label->text();
    e.icon = P.icon->text().trimmed();
    e.enabled = P.enabled->isChecked();
    if(e.kind == Kind::Custom) {
        e.command.program = P.program->text();
        // Only a field the user changed is read back: the text forms are not exact for every value (a trailing empty argument, a folder
        // name ending in a space), so editing the label must not rewrite the arguments of an imported command behind the user's back.
        if(P.args->toPlainText() != argsToText(cur.command.args)) e.command.args = textToArgs(P.args->toPlainText());
        if(P.workDir->text() != cur.command.workDir) e.command.workDir = P.workDir->text().trimmed();
        e.command.inTerminal = P.terminal->isChecked();
        e.command.wait = P.wait->isChecked();
        e.command.useShell = P.shell->isChecked();
    }
    QStringList types;
    if(surface_ == Surface::Background) { if(P.tBackground->isChecked()) types << QStringLiteral("background"); }
    else {
        if(P.tFile->isChecked()) types << QStringLiteral("file");
        if(P.tFolder->isChecked()) types << QStringLiteral("folder");
        if(P.tDrive->isChecked()) types << QStringLiteral("drive");
        if(types.size() == 3) types.clear();   // all = no restriction
    }
    e.filter.types = types;
    e.filter.include = split(P.include->text());
    e.filter.exclude = split(P.exclude->text());
    e.filter.minSelected = P.minSel->value();
    e.filter.maxSelected = P.maxSel->value();
    e.filter.classic = P.classic->isChecked();
    e.filter.modern = P.modern->isChecked();
    if(surface_ == Surface::Background && types.isEmpty()) e.filter.types.clear();
    if(e == cur) return;
    cur = e;
    commit();
    // update only what changed on screen: the row, the messages, the preview
    if(auto* item = items_.value(id)) {
        const QSignalBlocker b(tree_);
        item->setText(0, plainLabel(e.label));
        item->setToolTip(0, e.label);
        item->setIcon(0, e.icon.isEmpty() ? QIcon() : QIcon::fromTheme(e.icon));
        Entry own = e;
        own.children.clear();
        const auto errs = EMC::validateEntry(own, surface_, QString(), l.depth);
        item->setForeground(0, errs.isEmpty() ? (e.enabled ? tree_->palette().color(QPalette::Text) : QColor(QString::fromLatin1(ExplorerTokens::chrome(dark_).textDisabled))) : QColor(QString::fromLatin1(dark_ ? "#ff8a80" : "#b3261e")));
        item->setToolTip(1, errs.isEmpty() ? (e.kind == Kind::Custom ? EMC::commandLineForDisplay(e.command) : QString()) : errs.first().message);
        item->setText(1, kindText(e) + (errs.isEmpty() ? QString() : QStringLiteral(" ⚠")));
        QStringList msgs;
        for(const auto& pr : errs) msgs << pr.message;
        P.error->setText(msgs.join(QLatin1Char('\n')));
    }
    refreshButtons();
    refreshPreview();
}

void ExplorerMenuEditor::refreshProblems() {
    const QStringList bad = problems();
    if(!bad.isEmpty()) message(tr("%n problema(s) a corrigir antes de aplicar. Primeiro: %1", nullptr, int(bad.size())).arg(bad.first()));
    else if(status_ && status_->property("error").toBool()) message(QString(), false);
}

void ExplorerMenuEditor::refreshPreview() {
    if(!preview_ || !panel_ || !panel_->pvTarget) return;
    Panel& P = *panel_;
    preview_->clear();
    const auto target = EMC::TargetType(P.pvTarget->currentData().toInt());
    const bool background = target == EMC::TargetType::Background;
    EMC::Context ctx;
    ctx.surface = background ? Surface::Background : Surface::Item;
    ctx.classic = P.pvStyle->currentData().toBool();
    ctx.folder = QStringLiteral("/exemplo/pasta");
    const QString sample = P.pvName->text().isEmpty() ? tr("exemplo") : P.pvName->text();
    const int count = background ? 1 : P.pvCount->currentData().toInt();
    QMimeDatabase db;
    for(int i = 0; i < count; ++i) {
        EMC::Item it;
        const int dot = sample.lastIndexOf(QLatin1Char('.'));
        const QString suffix = QStringLiteral(" %1").arg(i + 1);
        it.name = i == 0 ? sample : (dot > 0 ? QString(sample.left(dot) + suffix + sample.mid(dot)) : QString(sample + suffix));
        it.path = ctx.folder + QLatin1Char('/') + it.name;
        it.url = QStringLiteral("file://") + it.path;
        it.type = target;
        if(target == EMC::TargetType::File) {
            const QMimeType mt = db.mimeTypeForFile(it.name, QMimeDatabase::MatchExtension);
            it.mimes << mt.name() << mt.aliases() << mt.allAncestors();
        } else it.mimes << QStringLiteral("inode/directory");
        ctx.items.push_back(it);
    }
    QStringList base;
    const unsigned bit = EMC::typeBit(target);
    for(const auto& e : EMC::defaultLayout(ctx.surface)) {
        if(e.kind == Kind::Separator) { base << QString::fromLatin1(EMC::kSeparatorMarker); continue; }
        const auto* info = EMC::builtinInfo(ctx.surface, e.id);
        if(!info || !(info->types & bit)) continue;
        if(target == EMC::TargetType::File) {   // archive entries only for archives; the text editor only for what is not one
            static const QRegularExpression archive(QStringLiteral("zip|tar|compress|archive|7z|rar|gzip|bzip|xz"));
            const bool isArchive = !ctx.items.isEmpty() && archive.match(ctx.items.first().mimes.value(0)).hasMatch();
            if((e.id == QLatin1String("extractTo") || e.id == QLatin1String("extractHere")) && !isArchive) continue;
            if(e.id == QLatin1String("editor") && isArchive) continue;
            if(e.id == QLatin1String(EMC::kEditorId) && EMC::editorOnlyCompatible(working_)) {   // the same rule as the real menu, on the sample's type
                bool text = true;
                for(const EMC::Item& it : std::as_const(ctx.items)) text = text && EMC::isTextEditableMime(it.mimes.value(0).toUtf8().constData());
                if(!text) continue;
            }
        }
        base << e.id;
    }
    QStringList warnings;
    const QList<EMC::PlanNode> nodes = EMC::plan(working_, ctx, base, &warnings);
    const QIcon lock = lockIcon(QColor(QString::fromLatin1(ExplorerTokens::chrome(dark_).textSecondary)), devicePixelRatioF());
    const QColor dim(QString::fromLatin1(ExplorerTokens::chrome(dark_).textSecondary));
    std::function<void(const QList<EMC::PlanNode>&, QTreeWidgetItem*)> add = [&](const QList<EMC::PlanNode>& list, QTreeWidgetItem* parent) {
        for(const auto& n : list) {
            auto* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(preview_);
            switch(n.type) {
            case EMC::PlanNode::Type::Separator: item->setText(0, QStringLiteral("────────────────")); item->setForeground(0, dim); break;
            case EMC::PlanNode::Type::Extras: item->setText(0, tr("(outros itens do sistema)")); item->setForeground(0, dim); break;
            case EMC::PlanNode::Type::Builtin: {
                const auto* info = EMC::builtinInfo(ctx.surface, n.id);
                item->setText(0, info ? plainLabel(QCoreApplication::translate("PCManFM::ExplorerMenuEditor", info->label)) : n.id);
                item->setIcon(0, lock);
                break;
            }
            case EMC::PlanNode::Type::Custom: item->setText(0, plainLabel(n.entry.label)); if(!n.entry.icon.isEmpty()) item->setIcon(0, QIcon::fromTheme(n.entry.icon)); break;
            case EMC::PlanNode::Type::Submenu:
                item->setText(0, plainLabel(n.entry.label) + QStringLiteral("  ▸"));
                add(n.children, item);
                break;
            }
            item->setToolTip(0, item->text(0));
            item->setData(0, kTextFitElidableRole, true);
        }
    };
    add(nodes, nullptr);
    preview_->expandAll();
}

// ============================================================================================================================
// import review dialog
// ============================================================================================================================

// ---- the review of an import: the WHOLE command, never an elided one ------------------------------------------------------------
namespace {
struct ReviewMark { int start = 0, length = 0; const char* kind = ""; };

// Builds the text of the review panel and remembers what must be highlighted: characters outside ASCII (an accent is harmless, a look-alike
// letter is not), escapes (a line break, a tab, a control character shown as its escape so it cannot pass for layout) and very long lines.
struct ReviewText {
    QString text;
    QList<ReviewMark> marks;
    QList<int> sections;
    void plain(const QString& s) { text += s; }
    void literal(const QString& s, bool keepLineBreaks = false) {
        for(int i = 0; i < s.size(); ++i) {
            const QChar c = s.at(i);
            char32_t cp = c.unicode();
            int units = 1;
            if(c.isHighSurrogate() && i + 1 < s.size() && s.at(i + 1).isLowSurrogate()) { cp = QChar::surrogateToUcs4(c, s.at(i + 1)); units = 2; }
            const int start = int(text.size());
            if(cp == U'\n' && keepLineBreaks) { text += QLatin1Char('\n'); }
            else if(cp == U'\n') { text += QStringLiteral("\\n"); marks.push_back({start, 2, "escape"}); }
            else if(cp == U'\t') { text += QStringLiteral("\\t"); marks.push_back({start, 2, "escape"}); }
            else if(cp == U'\r') { text += QStringLiteral("\\r"); marks.push_back({start, 2, "escape"}); }
            else if(cp < 0x20 || (cp >= 0x7f && cp < 0xa0)) { const QString e = QStringLiteral("\\x%1").arg(quint32(cp), 2, 16, QLatin1Char('0')); text += e; marks.push_back({start, int(e.size()), "escape"}); }
            else if(QChar::category(cp) == QChar::Other_Format || QChar::category(cp) == QChar::Separator_Line || QChar::category(cp) == QChar::Separator_Paragraph) {
                const QString e = QStringLiteral("\\u{%1}").arg(quint32(cp), 4, 16, QLatin1Char('0')); text += e; marks.push_back({start, int(e.size()), "escape"});
            }
            else if(cp > 0x7f) { text += s.mid(i, units); marks.push_back({start, units, "nonascii"}); }
            else text += c;
            i += units - 1;
        }
    }
    void note(const QString& s) { const int start = int(text.size()); text += s; marks.push_back({start, int(s.size()), "long"}); text += QLatin1Char('\n'); }
};

QString yesNo(bool b) { return b ? QObject::tr("sim") : QObject::tr("não"); }

ReviewText buildReview(const QList<EMC::CommandInfo>& list) {
    ReviewText r;
    const int n = int(list.size());
    for(int i = 0; i < n; ++i) {
        const EMC::CommandInfo& c = list.at(i);
        r.sections.push_back(int(r.text.size()));
        r.plain(QStringLiteral("━━ [%1/%2]  %3\n").arg(i + 1).arg(n).arg(c.pointer));
        r.plain(QObject::tr("Entrada: «"));
        r.literal(c.label);
        r.plain(QStringLiteral("»\n"));
        if(c.command.useShell) r.plain(QObject::tr("[SHELL] o campo «Programa» é um script do shell (/bin/sh -c): ele é interpretado, não só executado.\n"));
        else if(c.interpreter) r.plain(QObject::tr("[SHELL] «%1» recebe código embutido (-c, -e...) e o interpreta como um script.\n").arg(QFileInfo(c.command.program).fileName()));
        if(c.command.useShell) { r.plain(QObject::tr("Script do shell:\n")); r.literal(c.command.program, true); r.plain(QStringLiteral("\n")); }
        else { r.plain(QObject::tr("Programa: ")); r.literal(c.command.program); r.plain(QStringLiteral("\n")); }
        r.plain(QObject::tr("Argumentos (%1):\n").arg(c.command.args.size()));
        for(int a = 0; a < c.command.args.size(); ++a) {
            const QString& arg = c.command.args.at(a);
            if(arg.size() > kLongLine) r.note(QObject::tr("   ⚠ argumento %1 tem %2 caracteres (linha longa): aparece inteiro abaixo").arg(a + 1).arg(arg.size()));
            r.plain(QStringLiteral("  %1: ").arg(a + 1, 2));
            r.literal(arg);
            r.plain(QStringLiteral("\n"));
        }
        r.plain(QObject::tr("Pasta de trabalho: "));
        if(c.command.workDir.isEmpty()) r.plain(QObject::tr("(a pasta exibida)")); else r.literal(c.command.workDir);
        r.plain(QObject::tr("\nEm terminal: %1   Esperar o fim: %2\n").arg(yesNo(c.terminal), yesNo(c.command.wait)));
        const EMC::Filter& f = c.filter;
        QStringList types = f.types;
        r.plain(QObject::tr("Aparece para: %1 · menus: %2%3 · seleção: %4\n")
                    .arg(types.isEmpty() ? QObject::tr("todos os tipos") : types.join(QStringLiteral(", ")))
                    .arg(f.classic ? QObject::tr("clássico") : QString(), f.modern ? (f.classic ? QObject::tr(", moderno") : QObject::tr("moderno")) : QString())
                    .arg(QStringLiteral("%1–%2").arg(f.minSelected > 0 ? QString::number(f.minSelected) : QStringLiteral("1"), f.maxSelected > 0 ? QString::number(f.maxSelected) : QStringLiteral("∞"))));
        if(!f.include.isEmpty()) { r.plain(QObject::tr("Só para: ")); for(int k = 0; k < f.include.size(); ++k) { if(k) r.plain(QStringLiteral(", ")); r.literal(f.include.at(k)); } r.plain(QStringLiteral("\n")); }
        if(!f.exclude.isEmpty()) { r.plain(QObject::tr("Nunca para: ")); for(int k = 0; k < f.exclude.size(); ++k) { if(k) r.plain(QStringLiteral(", ")); r.literal(f.exclude.at(k)); } r.plain(QStringLiteral("\n")); }
        r.plain(QObject::tr("Linha de comando equivalente: "));
        r.plain(c.commandLine);
        r.plain(QStringLiteral("\n\n"));
    }
    return r;
}
}  // namespace

// The colours of the editor window the import windows hang from: the framed dialog's body is the editor's own background (the editor's style sheet
// writes its text colours for that background), the strip and border are the dialog family's.
static ExplorerDialogTheme editorDialogTheme() {
    const bool dark = ExplorerAnimation::darkMode();
    ExplorerDialogTheme t = ExplorerDialogTheme::of(dark);
    t.body = QColor(QString::fromLatin1(dark ? "#202020" : "#f3f3f3"));
    t.titleBar = dark ? QColor(0x2b, 0x2b, 0x2b) : QColor(0xe9, 0xe9, 0xe9);
    return t;
}

ExplorerMenuImportDialog::ExplorerMenuImportDialog(const QString& fileName, const EMC::ParseResult& parsed, QWidget* parent)
    : ExplorerFramedDialog(parent, tr("Importar menu de contexto"), editorDialogTheme()), parsed_(parsed), commandList_(EMC::commandList(parsed.config)) {
    setObjectName(QStringLiteral("menuEditorImportReview"));
    if(parent) setPalette(parent->palette());   // a palette does not propagate to a child window; the editor's own sheet colours need its palette
    auto* v = new QVBoxLayout(client());
    v->setContentsMargins(12, 10, 12, 12);
    v->setSpacing(8);
    summary_ = new QLabel(summary(), this);
    summary_->setObjectName(QStringLiteral("menuEditorImportSummary"));
    summary_->setWordWrap(true);
    summary_->setTextFormat(Qt::PlainText);
    summary_->setText(tr("Arquivo: %1\n%2").arg(fileName, summary()));
    v->addWidget(summary_);
    if(!parsed.warnings.isEmpty()) {
        QStringList w;
        for(const auto& p : parsed.warnings) w << EMC::describe(p);
        auto* warn = new QLabel(w.join(QLatin1Char('\n')), this);
        warn->setObjectName(QStringLiteral("menuEditorImportWarnings"));
        warn->setWordWrap(true);
        warn->setTextFormat(Qt::PlainText);
        v->addWidget(warn);
    }
    if(!commandList_.isEmpty()) {
        auto* alert = new QLabel(tr("ATENÇÃO: este arquivo traz %n comando(s). Eles ficam no menu e rodam com as suas permissões quando você os acionar. Nada é executado agora, mas só importe arquivos de quem você confia. Confira a lista abaixo.", nullptr, int(commandList_.size())), this);
        alert->setObjectName(QStringLiteral("menuEditorImportAlert"));
        alert->setWordWrap(true);
        v->addWidget(alert);
        commands_ = new QTreeWidget(this);
        commands_->setObjectName(QStringLiteral("menuEditorImportCommands"));
        commands_->setAccessibleName(tr("Comandos que serão importados"));
        commands_->setRootIsDecorated(false);
        commands_->setColumnCount(3);
        commands_->setHeaderLabels({tr("Local"), tr("Entrada"), tr("Comando")});
        for(const auto& c : std::as_const(commandList_)) {
            auto* item = new QTreeWidgetItem(commands_);
            item->setText(0, c.pointer);
            item->setText(1, c.label);
            // The list is a SUMMARY (a long row is elided in the middle, as the text-fit contract of the application requires); what could hide in
            // that middle is announced at the START of the row, where it is always visible, and the panel below shows every command in FULL.
            QString line = c.commandLine;
            bool longLine = c.command.program.size() > kLongLine, nonAscii = false;
            const auto scan = [&](const QString& t) { longLine = longLine || t.size() > kLongLine; for(const QChar ch : t) nonAscii = nonAscii || ch.unicode() > 0x7f; };
            scan(c.command.program);
            for(const QString& a : c.command.args) scan(a);
            if(nonAscii) line = tr("[NÃO ASCII] ") + line;
            if(longLine) line = tr("[LINHA LONGA] ") + line;
            if(c.shell) line = tr("[SHELL] ") + line;
            item->setText(2, line);
            for(int col = 0; col < 3; ++col) { item->setToolTip(col, item->text(col)); item->setData(col, kTextFitElidableRole, true); }
            if(c.shell) { item->setForeground(2, QColor(0xb3, 0x26, 0x1e)); item->setData(0, Qt::UserRole, true); }
        }
        commands_->setTextElideMode(Qt::ElideMiddle);   // the whole text is the tooltip and, below, the panel
        commands_->header()->setSectionResizeMode(0, QHeaderView::Interactive);
        commands_->header()->setSectionResizeMode(1, QHeaderView::Interactive);
        commands_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
        commands_->setColumnWidth(0, 190);
        commands_->setColumnWidth(1, 120);
        commands_->setMinimumHeight(90);
        v->addWidget(commands_, 1);
        // The whole command of EVERY entry, wrapped, scrollable, with the characters that deserve a second look highlighted.
        auto* detailTitle = new QLabel(tr("Cada comando por inteiro (nada é abreviado; destaques: caracteres fora do ASCII, quebras de linha e escapes, linhas longas):"), this);
        detailTitle->setObjectName(QStringLiteral("menuEditorImportDetailTitle"));
        detailTitle->setWordWrap(true);
        v->addWidget(detailTitle);
        detail_ = new QPlainTextEdit(this);
        detail_->setObjectName(QStringLiteral("menuEditorImportDetail"));
        detail_->setAccessibleName(tr("Comandos por inteiro"));
        detail_->setReadOnly(true);
        detail_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
        detail_->setWordWrapMode(QTextOption::WrapAnywhere);   // a 4000-character argument has no spaces to break at
        detail_->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        detail_->setMinimumHeight(150);
        const ReviewText review = buildReview(commandList_);
        detail_->setPlainText(review.text);
        sectionStart_ = review.sections;
        {
            QList<QTextEdit::ExtraSelection> marks;
            for(const ReviewMark& m : review.marks) {
                QTextEdit::ExtraSelection sel;
                sel.cursor = QTextCursor(detail_->document());
                const QString kind = QString::fromLatin1(m.kind);
                sel.cursor.setPosition(m.start);
                if(kind == QLatin1String("long")) {
                    sel.format.setBackground(QColor(255, 150, 0, 60));
                    sel.format.setProperty(QTextFormat::FullWidthSelection, true);
                } else {
                    sel.cursor.setPosition(m.start + m.length, QTextCursor::KeepAnchor);
                    sel.format.setBackground(kind == QLatin1String("escape") ? QColor(230, 70, 60, 120) : QColor(255, 214, 10, 130));
                    if(kind == QLatin1String("escape")) sel.format.setFontWeight(QFont::Bold);
                }
                sel.format.setProperty(QTextFormat::UserProperty, kind);
                marks.push_back(sel);
            }
            detail_->setExtraSelections(marks);
        }
        v->addWidget(detail_, 2);
        connect(commands_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* it) {
            const int row = it ? commands_->indexOfTopLevelItem(it) : -1;
            if(row < 0 || row >= sectionStart_.size()) return;
            QTextCursor c(detail_->document());
            c.setPosition(sectionStart_.at(row));
            detail_->setTextCursor(c);
            detail_->verticalScrollBar()->setValue(c.blockNumber() > 0 ? detail_->verticalScrollBar()->maximum() : 0);   // park at the end, then
            detail_->setTextCursor(c);
            detail_->ensureCursorVisible();
        });
        commands_->setCurrentItem(commands_->topLevelItem(0));
        understood_ = new QCheckBox(tr("Entendo que estes comandos poderão ser executados e quero importá-los"), this);
        understood_->setObjectName(QStringLiteral("menuEditorImportUnderstood"));
        v->addWidget(understood_);
    }
    auto* modes = new QGroupBox(tr("Como importar"), this);
    auto* ml = new QVBoxLayout(modes);
    auto* r1 = new QRadioButton(tr("&Mesclar"), modes);
    r1->setObjectName(QStringLiteral("menuEditorImportMerge"));
    auto* d1 = new QLabel(tr("Acrescenta as entradas personalizadas do arquivo às que já existem. A ordem dos itens padrão fica como está."), modes);
    auto* r2 = new QRadioButton(tr("&Substituir"), modes);
    r2->setObjectName(QStringLiteral("menuEditorImportReplace"));
    auto* d2 = new QLabel(tr("Usa a ordem e as entradas do arquivo. Os itens padrão continuam no menu: nunca somem."), modes);
    for(QLabel* d : {d1, d2}) { d->setWordWrap(true); d->setContentsMargins(22, 0, 0, 0); d->setObjectName(QStringLiteral("menuEditorNote")); }
    r1->setChecked(true);
    ml->addWidget(r1);
    ml->addWidget(d1);
    ml->addWidget(r2);
    ml->addWidget(d2);
    merge_ = r1;
    replace_ = r2;
    v->addWidget(modes);
    auto* bb = new QDialogButtonBox(this);
    import_ = bb->addButton(tr("&Importar"), QDialogButtonBox::AcceptRole);
    import_->setObjectName(QStringLiteral("menuEditorImportOk"));
    auto* cancel = bb->addButton(tr("Cancelar"), QDialogButtonBox::RejectRole);
    cancel->setObjectName(QStringLiteral("menuEditorImportCancel"));
    import_->setEnabled(!needsAcknowledgement());
    cancel->setDefault(true);
    if(understood_) connect(understood_, &QCheckBox::toggled, import_, &QPushButton::setEnabled);
    connect(bb, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
    v->addWidget(bb);
    adjustToContents();
    // the dialog follows the editor's colours (it is a child of it, so the style sheet cascades)
}

void ExplorerMenuImportDialog::adjustToContents() {
    // wrapped labels: the layout only knows the height they need for a given width; the frame is as wide as the review needs (780 px) and as tall
    // as the layout asks for that width, capped to the screen (the lists then shrink to their minimum heights)
    fitToLayout(780);
}
void ExplorerMenuImportDialog::showEvent(QShowEvent* e) { adjustToContents(); ExplorerFramedDialog::showEvent(e); }

EMC::ImportMode ExplorerMenuImportDialog::mode() const { return replace_->isChecked() ? EMC::ImportMode::Replace : EMC::ImportMode::Merge; }

QString ExplorerMenuImportDialog::summary() const {
    int custom = 0, submenus = 0, separators = 0, builtins = 0;
    std::function<void(const QList<Entry>&)> walk = [&](const QList<Entry>& l) {
        for(const auto& e : l) {
            if(e.kind == Kind::Custom) ++custom;
            else if(e.kind == Kind::Submenu) ++submenus;
            else if(e.kind == Kind::Separator && !EMC::isFactorySeparatorId(e.id)) ++separators;
            else if(e.kind == Kind::Builtin) ++builtins;
            walk(e.children);
        }
    };
    walk(parsed_.config.item);
    walk(parsed_.config.background);
    int shell = 0;
    for(const auto& c : commandList_) if(c.shell) ++shell;
    QString s = tr("%1 comando(s), %2 submenu(s), %3 separador(es) próprio(s); posição de %4 item(ns) padrão.").arg(custom).arg(submenus).arg(separators).arg(builtins);
    if(shell) s += QLatin1Char('\n') + tr("%1 comando(s) usam o shell.").arg(shell);
    return s;
}

}  // namespace PCManFM
