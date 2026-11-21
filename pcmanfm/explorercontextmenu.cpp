// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorercontextmenu.h"
#include "application.h"
#include "exploreranimation.h"
#include "explorertokens.h"
#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QProxyStyle>
#include <QKeyEvent>
#include <QSet>
#include <QStandardPaths>

namespace PCManFM {
namespace ExplorerContextMenu {
namespace {

QString nativePath(const Fm::FilePath& path) {
    if(!path || !path.isNative()) return {};
    return QString::fromUtf8(path.localPath().get());
}

bool pinnedIn(Fm::Bookmarks& bookmarks, const Fm::FilePath& path) {
    const auto& items = bookmarks.items();
    return std::any_of(items.begin(), items.end(), [&](const auto& item) { return item->path() == path; });
}

// Chevron arrow for the submenu rows, 5x7 px of ink, drawn once per colour into the cache directory
// (a QSS `image:` needs a file; the colour follows the effective scheme).
QString arrowImage(const QColor& ink) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if(dir.isEmpty() || !QDir().mkpath(dir)) return {};
    const QString file = QStringLiteral("%1/ctxmenu-arrow-v2-%2.png").arg(dir, ink.name().mid(1));
    if(!QFileInfo::exists(file)) {
        QPixmap pm(9, 9);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(ink, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF{QPointF(2.5, 0.5), QPointF(6.0, 3.5), QPointF(2.5, 6.5)});
        p.end();
        pm.save(file, "PNG");
    }
    return file;
}

// Option mark of Exibir: filled dot ~7x6 px (reference rows 514-519, x950-956).
QString bulletImage(const QColor& ink) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if(dir.isEmpty() || !QDir().mkpath(dir)) return {};
    const QString file = QStringLiteral("%1/ctxmenu-bullet-v1-%2.png").arg(dir, ink.name().mid(1));
    if(!QFileInfo::exists(file)) {
        QPixmap pm(8, 8);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        p.drawEllipse(QRectF(0.5, 1.0, 7.0, 6.0));
        p.end();
        pm.save(file, "PNG");
    }
    return file;
}

void relabel(QAction* a, const QString& text, bool keepIcon = false) {
    if(!a) return;
    a->setText(text);
    if(!keepIcon) a->setIcon(QIcon());   // the reference only shows icons on Terminal (and Defender, which does not exist here)
}

QAction* makeAction(QMenu* parent, const QString& text, QObject* context, std::function<void()> fn) {
    auto* a = new QAction(text, parent);
    QObject::connect(a, &QAction::triggered, context ? context : parent, std::move(fn));
    return a;
}

void createShortcuts(QWidget* parent, const Fm::FileInfoList& files) {
    QStringList failed;
    for(const auto& file : files) {
        const QString target = nativePath(file->path());
        if(target.isEmpty()) continue;
        const QFileInfo info(target);
        const QString linkName = shortcutNameFor(info.absolutePath(), info.fileName());
        if(!QFile::link(target, info.absolutePath() + QLatin1Char('/') + linkName)) failed << info.fileName();
    }
    if(!failed.isEmpty() && parent) {
        auto* box = new QMessageBox(QMessageBox::Warning, QObject::tr("Criar atalho"),
            QObject::tr("Não foi possível criar o atalho para: %1").arg(failed.join(QStringLiteral(", "))), QMessageBox::Ok, parent);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
    }
}

QMenu* buildSendTo(QMenu* parent, const Fm::FileInfoList& files) {
    struct Target { QString label; QString dir; };
    QList<Target> targets;
    QSet<QString> seen;
    const auto add = [&](const QString& label, const QString& dir) {
        const QString clean = QDir::cleanPath(dir);
        if(clean.isEmpty() || !QFileInfo(clean).isDir() || seen.contains(clean)) return;
        seen.insert(clean);
        targets << Target{label, clean};
    };
    add(QObject::tr("Área de Trabalho"), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
    add(QObject::tr("Documentos"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    for(const auto& item : Fm::Bookmarks::globalInstance()->items()) {
        const QString dir = nativePath(item->path());
        if(!dir.isEmpty()) add(item->name(), dir);
    }
    if(targets.isEmpty()) return nullptr;   // nothing real to send to: omit the entry instead of showing an empty submenu
    auto* sub = new QMenu(parent);
    sub->setObjectName(QStringLiteral("explorerSendToMenu"));
    Fm::FilePathList sources;
    for(const auto& f : files) sources.push_back(f->path());
    for(const auto& t : targets) {
        const QString label = QString(t.label).replace(QLatin1Char('&'), QStringLiteral("&&"));
        QPointer<QMenu> guard(parent);
        sub->addAction(makeAction(sub, label, sub, [sources, dir = t.dir, guard] {
            Fm::FileOperation::copyFiles(sources, Fm::FilePath::fromLocalPath(dir.toUtf8().constData()), guard ? guard->parentWidget() : nullptr);
        }));
    }
    return sub;
}

// Replaces the content of `menu` with the given groups (separators between non-empty groups) and styles it.
void arrange(QMenu* menu, const QList<QList<QAction*>>& groups) {
    const QList<QAction*> old = menu->actions();
    for(QAction* a : old) menu->removeAction(a);
    bool first = true;
    for(const auto& group : groups) {
        QList<QAction*> visible;
        for(QAction* a : group) if(a && !a->isSeparator() && a->isVisible()) visible << a;
        if(visible.isEmpty()) continue;
        if(!first) menu->addSeparator();
        first = false;
        for(QAction* a : visible) menu->addAction(a);
    }
    for(QAction* a : old) if(a->isSeparator()) a->deleteLater();
}

// Windows draws access-key underlines only once the keyboard drives the menu (the reference has none); until then the
// underline hint is off. Keyboard use (any key press in the menu or its submenus) turns it on; mnemonics always work.
class MnemonicStyle final : public QProxyStyle {
public:
    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget, QStyleHintReturn* result) const override {
        if(hint == SH_UnderlineShortcut && !(widget && widget->property("explorerShowMnemonics").toBool())) return 0;
        return QProxyStyle::styleHint(hint, option, widget, result);
    }
};
class MnemonicReveal final : public QObject {
public:
    explicit MnemonicReveal(QObject* parent) : QObject(parent) {}
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::Show) {
            // Submenu offset (measured): the child box starts kSubmenuOverlap px inside the parent's right edge. The style-sheet
            // style ignores PM_SubMenuOverlap, so the popup is nudged here (before the first paint of a fresh map).
            if(auto* sub = qobject_cast<QMenu*>(watched); sub && sub->isWindow() && sub->menuAction()) {
                for(QObject* owner : sub->menuAction()->associatedObjects()) {
                    auto* parentMenu = qobject_cast<QMenu*>(owner);
                    if(!parentMenu || !parentMenu->isVisible() || parentMenu == sub) continue;
                    const int x = parentMenu->geometry().left() + parentMenu->width() - 1 - kSubmenuOverlap;
                    if(sub->x() > parentMenu->geometry().left() && sub->x() != x) sub->move(x, sub->y());   // not when flipped to the left side
                    break;
                }
            }
        }
        if(event->type() == QEvent::KeyPress) {
            if(auto* w = qobject_cast<QWidget*>(watched); w && !w->property("explorerShowMnemonics").toBool()) {
                w->setProperty("explorerShowMnemonics", true);
                w->update();
            }
        }
        return false;
    }
};

void applyStyle(QMenu* menu) {
    const bool dark = ExplorerAnimation::darkMode();
    menu->setObjectName(QStringLiteral("explorerClassicMenu"));
    menu->setStyleSheet(classicStyleSheet(dark));
    menu->setMinimumWidth(kMinimumWidth);
    menu->setToolTipsVisible(true);
    // Rounded outer corners need a translucent popup (reference radius 4). The drop shadow (measured: ~5 px sides, ~18 px below)
    // is NOT drawn: it would need a transparent margin that shifts Qt's popup placement (documented as a known gap).
    for(QMenu* m : menu->findChildren<QMenu*>()) {
        m->setWindowFlag(Qt::NoDropShadowWindowHint, true);
        m->setAttribute(Qt::WA_TranslucentBackground, true);
    }
    menu->setWindowFlag(Qt::NoDropShadowWindowHint, true);
    menu->setAttribute(Qt::WA_TranslucentBackground, true);
    auto* style = new MnemonicStyle;
    style->setParent(menu);
    auto* reveal = new MnemonicReveal(menu);
    QList<QMenu*> all = menu->findChildren<QMenu*>();
    all.prepend(menu);
    for(QMenu* m : all) {
        m->setStyle(style);
        m->installEventFilter(reveal);
    }
}

}  // namespace

bool classicEnabled() {
    auto* app = qobject_cast<Application*>(QCoreApplication::instance());
    return app && app->settings().classicContextMenu();
}

Palette palette(bool dark) {
    // Measured on .state/p5/classic-ctx-20261121 (Windows 11 26300, 96 dpi): see docs/fidelity/context-menu-reference.md.
    if(dark) return {"#2c2c2c", "#3e3e3e", "#3e3e3e", "#353535", "#ffffff", "#797979"};
    return {"#f9f9f9", "#e5e5e5", "#e5e5e5", "#f0f0f0", "#000000", "#9f9f9f"};
}

QString classicStyleSheet(bool dark) {
    const Palette c = palette(dark);
    const QString ink = QString::fromLatin1(c.ink);
    const QString arrow = arrowImage(QColor(ink));
    const QString bullet = bulletImage(QColor(ink));
    QString css = QStringLiteral(
        "QMenu { background:%1; color:%2; border:1px solid %3; border-radius:%12px; padding:%7px 0; icon-size:16px; }"
        "QMenu::item { height:%8px; padding:0 %9px 0 %10px; margin:0 %14px; border:0; border-radius:%12px; background:transparent; }"
        "QMenu::icon { padding-left:%11px; }"
        "QMenu::item:selected { background:%4; color:%2; }"
        "QMenu::item:disabled { color:%5; background:transparent; }"
        "QMenu::separator { height:1px; background:%6; margin:3px %13px 3px %13px; }")
        .arg(QString::fromLatin1(c.bg), ink, QString::fromLatin1(c.border), QString::fromLatin1(c.hover), QString::fromLatin1(c.disabled), QString::fromLatin1(c.sep))
        .arg(kVerticalPadding).arg(kItemHeight).arg(kTextOffset - kHoverInset).arg(kTextOffset - kHoverInset).arg(kIconOffset - kHoverInset)
        .arg(kCornerRadius).arg(kSeparatorInset).arg(kHoverInset);
    if(!arrow.isEmpty()) {
        css += QStringLiteral("QMenu::right-arrow { image:url(%1); width:9px; height:9px; margin-right:%2px; }").arg(arrow).arg(11 - kHoverInset);
    }
    if(!bullet.isEmpty()) {
        css += QStringLiteral("QMenu::indicator { width:8px; height:8px; left:%2px; }"
                              "QMenu::indicator:non-exclusive:checked, QMenu::indicator:exclusive:checked { image:url(%1); }"
                              "QMenu::indicator:exclusive:unchecked { image:none; }").arg(bullet).arg(kBulletOffset - 1 - kHoverInset);
    }
    return css;
}

QString windowsQuotedPaths(const QStringList& paths) {
    QStringList quoted;
    for(const auto& p : paths) quoted << QLatin1Char('"') + p + QLatin1Char('"');
    return quoted.join(QLatin1Char('\n'));
}

QString shortcutNameFor(const QString& dir, const QString& baseName) {
    const QString first = QObject::tr("%1 - Atalho").arg(baseName);
    QString name = first;
    for(int n = 2; QFileInfo::exists(dir + QLatin1Char('/') + name) || QFileInfo(dir + QLatin1Char('/') + name).isSymLink(); ++n)
        name = QObject::tr("%1 (%2)").arg(first).arg(n);
    return name;
}

void styleClassicFileMenu(Fm::FileMenu* menu, const FileMenuParts& parts, bool terminalConfigured) {
    if(!menu || menu->property("explorerClassicStyled").toBool()) return;
    menu->setProperty("explorerClassicStyled", true);

    const auto files = menu->files();
    const bool trash = menu->allTrash();
    bool allDirs = !files.empty(), allNative = !files.empty();
    for(const auto& f : files) {
        if(!f->isDir()) allDirs = false;
        if(!f->path() || !f->path().isNative()) allNative = false;
    }

    // Everything libfm/View put in the menu that the classic layout does not name goes to the "extras" group.
    const QSet<QAction*> named{menu->openAction(), menu->openWithMenuAction(), menu->createAction(), menu->cutAction(), menu->copyAction(),
                               menu->pasteAction(), menu->deleteAction(), menu->unTrashAction(), menu->renameAction(), menu->propertiesAction(),
                               parts.newTab, parts.newWindow, parts.terminal};
    QList<QAction*> extras;
    for(QAction* a : menu->actions())
        if(!a->isSeparator() && !named.contains(a)) extras << a;

    // Labels: Windows pt-BR wording, mnemonics chosen so the common ones are unique.
    if(auto* open = menu->openAction()) {
        relabel(open, QObject::tr("&Abrir"));
        QFont bold = open->font();
        bold.setBold(true);
        open->setFont(bold);
    }
    relabel(menu->openWithMenuAction(), QObject::tr("Abrir co&m"));
    relabel(parts.newTab, QObject::tr("Abrir em nova &guia"));
    relabel(parts.newWindow, QObject::tr("Abrir em nova &janela"));
    relabel(parts.terminal, QObject::tr("Abrir no &Terminal"), true);
    if(parts.terminal) parts.terminal->setVisible(terminalConfigured);
    relabel(menu->cutAction(), QObject::tr("Rec&ortar"));
    relabel(menu->copyAction(), QObject::tr("Cop&iar"));
    relabel(menu->pasteAction(), QObject::tr("Co&lar"));
    relabel(menu->deleteAction(), QObject::tr("E&xcluir"));
    relabel(menu->unTrashAction(), QObject::tr("&Restaurar"));
    relabel(menu->renameAction(), QObject::tr("Re&nomear"));
    relabel(menu->propertiesAction(), QObject::tr("Pro&priedades"));
    relabel(menu->createAction(), QObject::tr("N&ovo"));
    for(QAction* a : extras) a->setIcon(QIcon());

    // New entries, each bound to a real operation.
    QAction* pin = nullptr;
    if(allDirs && allNative && !trash) {
        const Fm::FilePath first = files.front()->path();
        const bool pinned = pinnedIn(*Fm::Bookmarks::globalInstance(), first);
        pin = makeAction(menu, pinned ? QObject::tr("&Desafixar do Acesso rápido") : QObject::tr("&Fixar no Acesso rápido"), menu, [files] {
            auto bookmarks = Fm::Bookmarks::globalInstance();
            for(const auto& f : files) {
                const auto& path = f->path();
                std::shared_ptr<const Fm::BookmarkItem> existing;
                for(const auto& item : bookmarks->items()) if(item->path() == path) existing = item;
                if(existing) bookmarks->remove(existing);
                else bookmarks->insert(path, QString::fromUtf8(path.baseName().get()).replace(QLatin1Char('\n'), QLatin1Char(' ')), -1);
            }
        });
        pin->setObjectName(QStringLiteral("explorerClassicPin"));
        if(files.size() != 1) pin->setText(QObject::tr("&Fixar no Acesso rápido"));
    }
    QAction* copyPath = nullptr;
    if(!trash && allNative) {
        copyPath = makeAction(menu, QObject::tr("Copiar como &caminho"), menu, [files] {
            QStringList paths;
            for(const auto& f : files) paths << nativePath(f->path());
            QApplication::clipboard()->setText(windowsQuotedPaths(paths), QClipboard::Clipboard);
        });
        copyPath->setObjectName(QStringLiteral("explorerClassicCopyPath"));
    }
    QAction* sendTo = nullptr;
    if(!trash && allNative) {
        if(QMenu* sub = buildSendTo(menu, files)) {
            sendTo = new QAction(QObject::tr("En&viar para"), menu);
            sendTo->setObjectName(QStringLiteral("explorerClassicSendTo"));
            sendTo->setMenu(sub);
        }
    }
    QAction* shortcut = nullptr;
    if(!trash && allNative) {
        shortcut = makeAction(menu, QObject::tr("Criar atal&ho"), menu, [files, menu] { createShortcuts(menu->parentWidget(), files); });
        shortcut->setObjectName(QStringLiteral("explorerClassicShortcut"));
        bool writable = true;
        for(const auto& f : files) writable = writable && QFileInfo(QFileInfo(nativePath(f->path())).absolutePath()).isWritable();
        shortcut->setEnabled(writable);
    }

    arrange(menu, {
        {menu->openAction(), parts.newTab, parts.newWindow, pin, parts.terminal, menu->openWithMenuAction()},
        {copyPath},
        extras,
        {sendTo, menu->createAction()},
        {menu->cutAction(), menu->copyAction(), menu->pasteAction()},
        {menu->unTrashAction(), shortcut, menu->deleteAction(), menu->renameAction()},
        {menu->propertiesAction()}});
    applyStyle(menu);   // last: the submenus (Abrir com, Enviar para, Novo) exist now and get the same style
}

void styleClassicFolderMenu(Fm::FolderMenu* menu, const FolderMenuParts& parts, bool terminalConfigured) {
    if(!menu || menu->property("explorerClassicStyled").toBool()) return;
    menu->setProperty("explorerClassicStyled", true);
    QAction* terminal = parts.terminal;
    const QSet<QAction*> named{menu->createAction(), menu->pasteAction(), menu->selectAllAction(), menu->sortAction(), menu->showHiddenAction(),
                               menu->propertiesAction(), terminal};
    QList<QAction*> extras;
    for(QAction* a : menu->actions())
        if(!a->isSeparator() && !named.contains(a)) extras << a;
    relabel(menu->sortAction(), QObject::tr("&Classificar por"));
    relabel(menu->showHiddenAction(), QObject::tr("Mostrar arquivos o&cultos"));
    relabel(menu->selectAllAction(), QObject::tr("Selecionar &tudo"));
    relabel(menu->pasteAction(), QObject::tr("Co&lar"));
    relabel(terminal, QObject::tr("Abrir no &Terminal"), true);
    if(terminal) terminal->setVisible(terminalConfigured);
    relabel(menu->createAction(), QObject::tr("N&ovo"));
    relabel(menu->propertiesAction(), QObject::tr("Pro&priedades"));
    for(QAction* a : extras) a->setIcon(QIcon());

    // Exibir ▸ (real Visualizar modes) and Atualizar: new entries bound to the existing window actions.
    QAction* view = nullptr;
    if(parts.fillViewMenu) {
        auto* sub = new QMenu(menu);
        sub->setObjectName(QStringLiteral("explorerViewMenu"));
        parts.fillViewMenu(sub);
        if(sub->isEmpty()) delete sub;
        else {
            view = new QAction(QObject::tr("E&xibir"), menu);
            view->setObjectName(QStringLiteral("explorerClassicView"));
            view->setMenu(sub);
        }
    }
    QAction* refresh = nullptr;
    if(parts.refresh) {
        refresh = makeAction(menu, QObject::tr("&Atualizar"), menu, parts.refresh);
        refresh->setObjectName(QStringLiteral("explorerClassicRefresh"));
    }
    // Reference order: Exibir, Classificar por, [Agrupar por*], Atualizar | [Personalizar*] | Colar, Abrir no Terminal | [Conceder acesso*] |
    // Novo | Propriedades. (*) omitted: kWindowsOnlyOmitted. Selecionar tudo / Mostrar ocultos / libfm extras keep a group of their own
    // where "Conceder acesso a" sits in the reference, so no real function is lost.
    arrange(menu, {
        {view, menu->sortAction(), refresh},
        {menu->pasteAction(), terminal},
        {menu->selectAllAction(), menu->showHiddenAction()},
        extras,
        {menu->createAction()},
        {menu->propertiesAction()}});
    applyStyle(menu);
}

}  // namespace ExplorerContextMenu
}  // namespace PCManFM
