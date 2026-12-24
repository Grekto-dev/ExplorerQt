// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The right-click menus of This PC (one layout per kind of item, modern and classic), what their rows do, and the in-place rename of a
// volume label. Order and texts: docs/fidelity/this-computer-page.md.
#include "explorercomputerpage.h"

#include "exploreranimation.h"
#include "explorerchrome.h"
#include "explorercleanicon.h"
#include "explorercontextmenu.h"
#include "explorernavmenu.h"
#include "explorersafetext.h"
#include "explorervolumeactions.h"

#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/utilities.h>

#include <QActionGroup>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QScrollBar>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace PCManFM {
namespace {

QString localPath(const ExplorerDriveEntry& e) { return e.mounted && e.native ? QUrl(e.uri).toLocalFile() : QString(); }
bool isMountedLocal(const ExplorerDriveEntry& e) { return e.mounted && e.native && !e.uri.isEmpty(); }
// an optical drive without a disc: nothing to open
bool isEmptyDrive(const ExplorerDriveEntry& e) { return e.kind == ExplorerDriveEntry::Optical && !e.mounted && e.label.isEmpty(); }
ExplorerVolume::Facts factsOf(const ExplorerDriveEntry& e) { return ExplorerVolume::probe(e.device, localPath(e), e.system); }
QString iconNameOf(const ExplorerDriveEntry& e) {
    if(e.kind == ExplorerDriveEntry::Optical) return QStringLiteral("drive-optical");
    if(e.kind == ExplorerDriveEntry::Removable) return QStringLiteral("drive-removable-media");
    if(e.kind == ExplorerDriveEntry::Network) return QStringLiteral("folder-remote");
    return QStringLiteral("drive-harddisk");
}

// The rows of a menu of items, in the order measured on Windows 11 (docs/fidelity/this-computer-page.md). A row is shown only when it
// applies to the item; a selection of several items has its own, shorter lists (measured with two disks).
enum class Row { Sep, Open, NewTab, NewWindow, Pin, Terminal, Format, Eject, Disconnect, Copy, Shortcut, Rename, Properties };

const QList<Row> kModern{Row::Open, Row::NewTab, Row::NewWindow, Row::Format, Row::Eject, Row::Disconnect, Row::Pin, Row::Properties};
// Row::Terminal only with Shift (Windows puts "Open PowerShell window here" there, in the Shift menu alone)
const QList<Row> kClassic{Row::Open, Row::NewTab, Row::NewWindow, Row::Pin, Row::Terminal, Row::Sep, Row::Format, Row::Eject,
                          Row::Disconnect, Row::Sep, Row::Copy, Row::Sep, Row::Shortcut, Row::Rename, Row::Sep, Row::Properties};
const QList<Row> kModernMany{Row::Open, Row::NewWindow, Row::Pin};
const QList<Row> kClassicMany{Row::Open, Row::NewWindow, Row::Pin, Row::Sep, Row::Shortcut};

void showVolumeProperties(const ExplorerDriveEntry& e, const ExplorerVolume::Facts& facts, QWidget* parent) {
    auto* box = new QDialog(parent);
    box->setObjectName(QStringLiteral("explorerVolumeProperties"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    const QString name = e.label.isEmpty() ? e.name : e.label;
    box->setWindowTitle(ExplorerComputerPage::tr("Propriedades de %1").arg(explorerSafeText(name)));
    auto* layout = new QVBoxLayout(box);
    auto* form = new QFormLayout;
    const auto row = [&](const QString& title, const QString& value, const char* object) {
        if(value.isEmpty()) return;
        auto* label = new QLabel(explorerSafeText(value), box);
        label->setTextFormat(Qt::PlainText);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setObjectName(QString::fromLatin1(object));
        form->addRow(title, label);
    };
    row(ExplorerComputerPage::tr("Nome:"), name, "volumeName");
    row(ExplorerComputerPage::tr("Tipo:"), e.typeText(), "volumeType");
    row(ExplorerComputerPage::tr("Sistema de arquivos:"), facts.fsType, "volumeFs");
    row(ExplorerComputerPage::tr("Dispositivo:"), facts.device, "volumeDevice");
    row(ExplorerComputerPage::tr("Capacidade:"), facts.size > 0 ? explorerComputerSizeText(facts.size) : QString(), "volumeSize");
    row(ExplorerComputerPage::tr("Estado:"), ExplorerComputerPage::tr("Não montado"), "volumeState");
    layout->addLayout(form);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok, box);
    QObject::connect(buttons, &QDialogButtonBox::accepted, box, &QDialog::accept);
    layout->addWidget(buttons);
    box->show();
}

}  // namespace

QList<ExplorerDriveEntry> ExplorerComputerPage::menuTargets(const QString& id) const {
    QList<ExplorerDriveEntry> out;
    if(selection_.contains(id) && selection_.size() > 1) return selectedEntries();
    const int vi = indexOfEntry(id);
    if(vi >= 0) out << entries_.at(vi);
    return out;
}

int ExplorerComputerPage::indexOfEntry(const QString& id) const {
    for(int i : visible_) if(entries_.at(i).id == id) return i;
    return -1;
}

QMenu* ExplorerComputerPage::buildContextMenu(const QString& id) { return buildContextMenu(id, ExplorerContextMenu::classicEnabled()); }

QMenu* ExplorerComputerPage::buildContextMenu(const QString& id, bool classic, bool shift) {
    const QList<ExplorerDriveEntry> targets = id.isEmpty() ? QList<ExplorerDriveEntry>() : menuTargets(id);
    return targets.isEmpty() ? buildBackgroundMenu(classic) : buildItemMenu(targets, id, classic, shift);
}

QMenu* ExplorerComputerPage::buildItemMenu(const QList<ExplorerDriveEntry>& targets, const QString& clicked, bool classic, bool shift) {
    auto* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("explorerComputerMenu"));
    const bool single = targets.size() == 1;
    const ExplorerDriveEntry first = targets.first();
    QStringList ids, uris;
    for(const ExplorerDriveEntry& e : targets) { ids << e.id; if(!e.uri.isEmpty()) uris << e.uri; }
    const auto all = [&targets](auto test) { for(const ExplorerDriveEntry& e : targets) if(!test(e)) return false; return true; };
    const bool openable = all([](const ExplorerDriveEntry& e) { return !isEmptyDrive(e); });
    const bool mountedLocal = all(isMountedLocal);
    const ExplorerVolume::Facts facts = single ? factsOf(first) : ExplorerVolume::Facts();
    const bool volumeKind = first.kind == ExplorerDriveEntry::Fixed || first.kind == ExplorerDriveEntry::Removable;

    const auto make = [menu](const QString& text, const char* object) {
        auto* a = new QAction(text, menu);
        a->setObjectName(QString::fromLatin1(object));
        return a;
    };
    QAction* copyAction = nullptr;
    if(single && mountedLocal) {
        // "Copiar" already exists in the QObject context of every catalogue (the icon row of the file menu uses it)
        copyAction = make(QCoreApplication::translate("QObject", "Copiar"), "explorerComputerCopy");
        // pasting the root of the running system would copy the whole file system into a folder: the button stays, greyed
        copyAction->setEnabled(!facts.system);
        connect(copyAction, &QAction::triggered, this, [this, uris] { copyDrives(uris); });
    }
    QAction* renameAction = nullptr;
    if(single && volumeKind && !facts.device.isEmpty()) {
        renameAction = make(tr("&Renomear"), "explorerComputerRename");
        renameAction->setEnabled(ExplorerVolume::canRename(facts));
        connect(renameAction, &QAction::triggered, this, [this, id = first.id] {
            QTimer::singleShot(0, this, [this, id] { startRename(id); });   // after the popup has given the focus back
        });
    }

    const auto build = [&](Row row) -> QAction* {
        switch(row) {
        case Row::Sep: return nullptr;
        case Row::Open: {
            if(!openable) return nullptr;
            QAction* a = make(tr("&Abrir"), "explorerComputerOpen");
            QFont bold = a->font();
            bold.setBold(true);
            a->setFont(bold);
            // several folders: each in a window of its own, the current page stays
            connect(a, &QAction::triggered, this, [this, ids] { for(const QString& id : ids) openEntry(id, ids.size() > 1 ? OpenTarget::NewWindow : OpenTarget::Here); });
            return a;
        }
        case Row::NewTab: case Row::NewWindow: {
            if(!openable) return nullptr;
            const bool tab = row == Row::NewTab;
            QAction* a = tab ? make(tr("Abrir em nova &guia"), "explorerComputerNewTab") : make(tr("Abrir em nova jan&ela"), "explorerComputerNewWindow");
            connect(a, &QAction::triggered, this, [this, ids, tab] { for(const QString& id : ids) openEntry(id, tab ? OpenTarget::NewTab : OpenTarget::NewWindow); });
            return a;
        }
        case Row::Pin: {
            if(!mountedLocal || !togglePin) return nullptr;
            const bool pinned = isPinned && std::all_of(uris.cbegin(), uris.cend(), [this](const QString& u) { return isPinned(u); });
            QAction* a = make(pinned ? tr("&Desafixar do Acesso rápido") : tr("Fixar no &Acesso rápido"), "explorerComputerPin");
            connect(a, &QAction::triggered, this, [this, uris, pinned] {
                for(const QString& u : uris)
                    if(togglePin && (!isPinned || isPinned(u) == pinned)) togglePin(u);
            });
            return a;
        }
        case Row::Terminal: {
            if(!shift || !single || !mountedLocal || !openTerminal) return nullptr;
            QAction* a = make(tr("Abrir no &Terminal"), "explorerComputerTerminal");
            connect(a, &QAction::triggered, this, [this, uri = first.uri] { if(openTerminal) openTerminal(uri); });
            return a;
        }
        case Row::Format: {
            if(!single || !volumeKind || !ExplorerVolume::canFormat(facts)) return nullptr;
            QAction* a = make(tr("Forma&tar…"), "explorerComputerFormat");
            connect(a, &QAction::triggered, this, [this, id = first.id] { formatEntry(id); });
            return a;
        }
        case Row::Eject: {
            if(!all([](const ExplorerDriveEntry& e) { return e.canEject && !e.canDisconnect; })) return nullptr;
            QAction* a = make(tr("&Ejetar"), "explorerComputerEject");
            connect(a, &QAction::triggered, this, [this, ids] { for(const QString& id : ids) if(source_) source_->eject(id); });
            return a;
        }
        case Row::Disconnect: {
            if(!all([](const ExplorerDriveEntry& e) { return e.canDisconnect; })) return nullptr;
            QAction* a = make(tr("&Desconectar-se"), "explorerComputerEject");
            connect(a, &QAction::triggered, this, [this, ids] { for(const QString& id : ids) if(source_) source_->eject(id); });
            return a;
        }
        case Row::Copy: return copyAction;
        case Row::Shortcut: {
            if(!all([](const ExplorerDriveEntry& e) { return !e.uri.isEmpty(); })) return nullptr;
            QAction* a = make(tr("Criar atal&ho"), "explorerComputerShortcut");
            connect(a, &QAction::triggered, this, [this, ids] { createShortcuts(ids); });
            return a;
        }
        case Row::Rename: return renameAction;
        case Row::Properties: {
            const bool native = mountedLocal && showProperties;
            const bool unmounted = single && !first.mounted && !facts.device.isEmpty() && !isEmptyDrive(first);
            if(!native && !unmounted) return nullptr;
            QAction* a = make(tr("&Propriedades"), "explorerComputerProperties");
            connect(a, &QAction::triggered, this, [this, id = first.id] { propertiesOf(id); });
            return a;
        }
        }
        return nullptr;
    };

    bool separator = false;
    for(Row row : single ? (classic ? kClassic : kModern) : (classic ? kClassicMany : kModernMany)) {
        if(row == Row::Sep) { separator = !menu->actions().isEmpty(); continue; }
        QAction* a = build(row);
        if(!a) continue;
        if(separator) menu->addSeparator();
        separator = false;
        menu->addAction(a);
    }

    QAction* more = nullptr;
    if(!classic) {
        more = ExplorerContextMenu::addShowMoreRow(menu, [this, clicked](const QPoint& at) { showMenu(clicked, at, true); });
    }
    // User customisation (docs/fidelity/context-menu-customization.md): order + custom entries; the standard entries stay.
    QList<std::pair<QString, QString>> items;
    for(const ExplorerDriveEntry& e : targets) items.append({e.name, e.uri});
    ExplorerContextMenu::customizeComputerMenu(menu, items, classic);
    ExplorerNavMenu::uniqueAccessKeys(menu);
    if(classic) {
        for(QAction* a : menu->actions())
            if(a->objectName() == QLatin1String("explorerComputerTerminal")) a->setIcon(ExplorerCleanIcon::cleanArt(QStringLiteral("terminal")));
        ExplorerContextMenu::applyClassicStyle(menu);
        return menu;
    }
    static const QHash<QString, QString> icons{
        {QStringLiteral("explorerComputerOpen"), QStringLiteral("open")}, {QStringLiteral("explorerComputerNewTab"), QStringLiteral("open-in-new-tab")},
        {QStringLiteral("explorerComputerNewWindow"), QStringLiteral("open-in-new-window")}, {QStringLiteral("explorerComputerPin"), QStringLiteral("pin-to-quick-access")},
        {QStringLiteral("explorerComputerEject"), QStringLiteral("eject")}, {QStringLiteral("explorerComputerProperties"), QStringLiteral("properties")},
        {QStringLiteral("explorerComputerTerminal"), QStringLiteral("terminal")}};
    for(QAction* a : menu->actions()) {
        const QString icon = icons.value(a->objectName());
        if(!icon.isEmpty()) a->setIcon(ExplorerContextMenu::modernRowIcon(icon));
        if(a->objectName() == QLatin1String("explorerComputerOpen")) a->setProperty("explorerShortcut", ExplorerContextMenu::modernShortcutText(QKeySequence(Qt::Key_Enter)));
        if(a->objectName() == QLatin1String("explorerComputerProperties")) a->setProperty("explorerShortcut", ExplorerContextMenu::modernShortcutText(QKeySequence(Qt::ALT | Qt::Key_Enter)));
    }
    Q_UNUSED(more);
    QList<ExplorerMenuRowButton> buttons;
    if(copyAction) {
        const QString label = QCoreApplication::translate("QObject", "Copiar");
        buttons << ExplorerMenuRowButton{copyAction, QStringLiteral("menuCopy"), QStringLiteral("copy"), label,
                                         label + QStringLiteral(" (") + QKeySequence(QKeySequence::Copy).toString(QKeySequence::NativeText) + QLatin1Char(')'), true};
    }
    if(renameAction) {
        const QString label = QCoreApplication::translate("QObject", "Renomear");
        buttons << ExplorerMenuRowButton{renameAction, QStringLiteral("menuRename"), QStringLiteral("rename"), label,
                                         label + QStringLiteral(" (") + QKeySequence(Qt::Key_F2).toString(QKeySequence::NativeText) + QLatin1Char(')'), true};
    }
    explorerInstallMenuIconRow(menu, buttons);
    ExplorerContextMenu::useModernListStyle(menu);
    return menu;
}

QMenu* ExplorerComputerPage::buildBackgroundMenu(bool classic) {
    auto* menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("explorerComputerMenu"));
    QMenu* view = menu->addMenu(tr("E&xibir"));
    view->setObjectName(QStringLiteral("explorerComputerView"));
    if(fillViewMenu) fillViewMenu(view);
    else {
        auto* group = new QActionGroup(view);
        static const struct { const char* id; const char* label; } rows[] = {
            {"xl", QT_TR_NOOP("Ícones extra grandes")}, {"l", QT_TR_NOOP("Ícones grandes")}, {"m", QT_TR_NOOP("Ícones médios")}, {"s", QT_TR_NOOP("Ícones pequenos")},
            {"list", QT_TR_NOOP("Lista")}, {"details", QT_TR_NOOP("Detalhes")}, {"tiles", QT_TR_NOOP("Blocos")}, {"content", QT_TR_NOOP("Conteúdo")}};
        for(const auto& r : rows) {
            QAction* a = view->addAction(tr(r.label));
            a->setCheckable(true);
            a->setActionGroup(group);
            a->setChecked(QByteArray(r.id) == currentModeId());
            const QByteArray mid = r.id;
            connect(a, &QAction::triggered, this, [this, mid] { setModeId(mid); });
        }
    }
    QMenu* sort = menu->addMenu(tr("&Classificar por"));
    sort->setObjectName(QStringLiteral("explorerComputerSort"));
    {
        auto* keys = new QActionGroup(sort);
        const struct { Sort s; const char* label; } rows[] = {{Sort::Name, QT_TR_NOOP("Nome")}, {Sort::Type, QT_TR_NOOP("Tipo")}, {Sort::TotalSize, QT_TR_NOOP("Tamanho Total")}, {Sort::FreeSpace, QT_TR_NOOP("Espaço livre")}};
        for(const auto& r : rows) {
            QAction* a = sort->addAction(tr(r.label));
            a->setCheckable(true);
            a->setActionGroup(keys);
            a->setChecked(sort_ == r.s);
            const Sort s = r.s;
            connect(a, &QAction::triggered, this, [this, s] { setSort(s, order_); });
        }
        sort->addSeparator();
        auto* dirs = new QActionGroup(sort);
        QAction* asc = sort->addAction(tr("Crescente"));   // wording NOT measured (the submenu was not captured)
        QAction* desc = sort->addAction(tr("Decrescente"));
        for(QAction* a : {asc, desc}) { a->setCheckable(true); a->setActionGroup(dirs); }
        asc->setChecked(order_ == Qt::AscendingOrder);
        desc->setChecked(order_ == Qt::DescendingOrder);
        connect(asc, &QAction::triggered, this, [this] { setSort(sort_, Qt::AscendingOrder); });
        connect(desc, &QAction::triggered, this, [this] { setSort(sort_, Qt::DescendingOrder); });
    }
    QMenu* group = menu->addMenu(tr("&Agrupar por"));
    group->setObjectName(QStringLiteral("explorerComputerGroup"));
    {
        auto* g = new QActionGroup(group);
        QAction* type = group->addAction(tr("Tipo"));
        QAction* none = group->addAction(tr("(Nenhum)"));   // wording NOT measured
        for(QAction* a : {type, none}) { a->setCheckable(true); a->setActionGroup(g); }
        type->setChecked(grouped_);
        none->setChecked(!grouped_);
        connect(type, &QAction::triggered, this, [this] { setGrouped(true); });
        connect(none, &QAction::triggered, this, [this] { setGrouped(false); });
    }
    QAction* refreshAction = menu->addAction(tr("Atuali&zar"));
    refreshAction->setObjectName(QStringLiteral("explorerComputerRefresh"));
    connect(refreshAction, &QAction::triggered, this, [this] { refresh(); });
    menu->addSeparator();
    QAction* paste = menu->addAction(tr("C&olar"));
    paste->setObjectName(QStringLiteral("explorerComputerPaste"));
    paste->setEnabled(false);   // measured: disabled
    menu->addSeparator();
    QAction* net = menu->addAction(tr("Adicionar u&m local de rede"));
    net->setObjectName(QStringLiteral("explorerComputerAddNetwork"));
    connect(net, &QAction::triggered, this, [this] { if(addNetworkLocation) addNetworkLocation(); });
    ExplorerContextMenu::customizeComputerMenu(menu, {}, classic);
    ExplorerNavMenu::uniqueAccessKeys(menu);
    if(classic) ExplorerContextMenu::applyClassicStyle(menu);
    else ExplorerAnimation::styleContextMenu(menu);
    return menu;
}

void ExplorerComputerPage::showMenu(const QString& id, const QPoint& globalPos, bool classic, bool shift) {
    QMenu* menu = buildContextMenu(id, classic, shift);
    menu->setAttribute(Qt::WA_DeleteOnClose, true);
    if(menuExec_) { menuExec_(menu, globalPos); }
    else menu->popup(globalPos);
}

void ExplorerComputerPage::showMenuFor(int itemIndex, const QPoint& globalPos, bool shift) {
    // Shift+right click opens the classic menu directly (as on Windows)
    showMenu(itemIndex >= 0 ? entries_.at(items_.at(itemIndex).entry).id : QString(), globalPos, shift || ExplorerContextMenu::classicEnabled(), shift);
}

// ---------------------------------------------------------------------------------------------------------------------
// actions

void ExplorerComputerPage::copyDrives(const QStringList& uris) {
    Fm::FilePathList paths;
    for(const QString& uri : uris) paths.push_back(Fm::FilePath::fromUri(uri.toUtf8().constData()));
    if(!paths.empty()) Fm::copyFilesToClipboard(paths);
}

void ExplorerComputerPage::createShortcuts(const QStringList& ids) {
    QStringList failed;
    for(const QString& id : ids) {
        const int i = indexOfEntry(id);
        if(i < 0) continue;
        const ExplorerDriveEntry e = entries_.at(i);
        QString error;
        if(ExplorerVolume::createDesktopShortcut(e.name, e.uri, iconNameOf(e), &error).isEmpty())
            failed << explorerSafeText(e.name) + QStringLiteral(": ") + error;
    }
    if(!failed.isEmpty()) Q_EMIT errorOccurred(tr("Não foi possível criar o atalho.") + QLatin1Char('\n') + failed.join(QLatin1Char('\n')));
}

void ExplorerComputerPage::formatEntry(const QString& id) {
    const int i = indexOfEntry(id);
    if(i < 0) return;
    // asked again now: the menu may be old
    if(!ExplorerVolume::openFormatTool(factsOf(entries_.at(i)))) Q_EMIT errorOccurred(tr("Não foi possível abrir a ferramenta de discos."));
}

void ExplorerComputerPage::propertiesOf(const QString& id) {
    const int i = indexOfEntry(id);
    if(i < 0) return;
    const ExplorerDriveEntry e = entries_.at(i);
    if(isMountedLocal(e)) {
        if(showProperties) showProperties(e.uri);
    }
    else if(!e.mounted) {
        const ExplorerVolume::Facts facts = factsOf(e);
        if(!facts.device.isEmpty() && !isEmptyDrive(e)) showVolumeProperties(e, facts, window());
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// rename in place (the label of the volume, like the Explorer's editor on the name line)

bool ExplorerComputerPage::startRename(const QString& id) {
    finishRename(false);
    const int i = indexOfEntry(id);
    if(i < 0) return false;
    const ExplorerDriveEntry& e = entries_.at(i);
    if(e.kind != ExplorerDriveEntry::Fixed && e.kind != ExplorerDriveEntry::Removable) return false;
    const ExplorerVolume::Facts facts = factsOf(e);
    if(!ExplorerVolume::canRename(facts)) return false;
    auto* editor = new QLineEdit(viewport());
    editor->setObjectName(QStringLiteral("explorerComputerRenameEditor"));
    editor->setFont(textFont());
    editor->setMaxLength(ExplorerVolume::labelLimit(facts.fsType));
    editor->setText(facts.label);
    editor->selectAll();
    editor->installEventFilter(this);
    editor_ = editor;
    editingId_ = id;
    editingLabel_ = facts.label;
    placeRenameEditor();
    editor->show();
    editor->setFocus(Qt::OtherFocusReason);
    return true;
}

void ExplorerComputerPage::placeRenameEditor() {
    if(!editor_) return;
    const QRect text = textRect(editingId_);
    if(!text.isValid()) { finishRename(false); return; }
    const int height = editor_->sizeHint().height();
    editor_->setGeometry(text.x() - 3, text.center().y() - height / 2, qMax(text.width() + 6, 120), height);
}

void ExplorerComputerPage::finishRename(bool commit) {
    if(!editor_) return;
    QLineEdit* editor = editor_;
    editor_ = nullptr;   // first: hiding the editor sends another focus-out
    const QString text = editor->text().trimmed(), id = editingId_;
    const bool hadFocus = editor->hasFocus();
    editor->removeEventFilter(this);
    editor->hide();
    editor->deleteLater();
    editingId_.clear();
    if(hadFocus) setFocus(Qt::OtherFocusReason);
    if(!commit || text == editingLabel_) return;
    const int i = indexOfEntry(id);
    if(i < 0) return;
    const ExplorerVolume::Facts facts = factsOf(entries_.at(i));
    ExplorerVolume::rename(facts, text, this, [this](bool ok, const QString& error) {
        if(ok) { if(source_) source_->refresh(); return; }
        if(!error.isEmpty()) Q_EMIT errorOccurred(tr("Não foi possível renomear o volume.") + QLatin1Char('\n') + explorerSafeText(error));
    });
}

// The window binds F2, Ctrl+C and Alt+Enter to actions of the file list (which has no rows here): on This PC those keys are the page's.
bool ExplorerComputerPage::event(QEvent* event) {
    if(event->type() == QEvent::ShortcutOverride) {
        const auto* key = static_cast<QKeyEvent*>(event);
        const Qt::KeyboardModifiers mods = key->modifiers() & ~Qt::KeypadModifier;
        if((key->key() == Qt::Key_F2 && mods == Qt::NoModifier) || (key->key() == Qt::Key_C && mods == Qt::ControlModifier)
           || ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && mods == Qt::AltModifier)) {
            event->accept();
            return true;
        }
    }
    return QAbstractScrollArea::event(event);
}

bool ExplorerComputerPage::eventFilter(QObject* watched, QEvent* event) {
    if(editor_ && watched == editor_) {
        if(event->type() == QEvent::KeyPress || event->type() == QEvent::ShortcutOverride) {
            const int key = static_cast<QKeyEvent*>(event)->key();
            if(key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Escape) {
                // consumed here: Enter must not open the drive, Esc must not clear the selection
                if(event->type() == QEvent::KeyPress) finishRename(key != Qt::Key_Escape);
                event->accept();
                return true;
            }
        }
        else if(event->type() == QEvent::FocusOut) {
            const Qt::FocusReason reason = static_cast<QFocusEvent*>(event)->reason();
            if(reason != Qt::PopupFocusReason && reason != Qt::ActiveWindowFocusReason) finishRename(true);
        }
    }
    return QAbstractScrollArea::eventFilter(watched, event);
}

}  // namespace PCManFM
