// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorercontextmenu.h"
#include "application.h"
#include "exploreranimation.h"
#include "explorertokens.h"
#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/mimetype.h>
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
#include <QStorageInfo>
#include <gio/gio.h>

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

// `destDir` empty = next to the item (Criar atalho); otherwise the shortcut goes into destDir (Enviar para > Área de Trabalho).
void createShortcuts(QWidget* parent, const Fm::FileInfoList& files, const QString& destDir = QString()) {
    QStringList failed;
    for(const auto& file : files) {
        const QString target = nativePath(file->path());
        if(target.isEmpty()) continue;
        const QFileInfo info(target);
        const QString dir = destDir.isEmpty() ? info.absolutePath() : destDir;
        const QString linkName = shortcutNameFor(dir, info.fileName());
        if(!QFile::link(target, dir + QLatin1Char('/') + linkName)) failed << info.fileName();
    }
    if(!failed.isEmpty() && parent) {
        auto* box = new QMessageBox(QMessageBox::Warning, QObject::tr("Criar atalho"),
            QObject::tr("Não foi possível criar o atalho para: %1").arg(failed.join(QStringLiteral(", "))), QMessageBox::Ok, parent);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
    }
}

bool archiverCanCreate() {
    auto* archiver = Fm::Archiver::defaultArchiver();
    return archiver && archiver->canCreateArchive();
}

// Order and labels of the Windows "Enviar para" submenu (measured: dark-folder-hover-sendto.png): Área de Trabalho (criar atalho),
// [Destinatário de email, Dispositivo Bluetooth: omitted], Documentos, Pasta compactada, unidades. Bookmarks (our addition) come last.
QMenu* buildSendTo(QMenu* parent, const Fm::FileInfoList& files, bool* hasCompress) {
    struct Target { QString label; QString dir; bool shortcut = false; };
    QList<Target> targets;
    QSet<QString> seen;
    const auto add = [&](const QString& label, const QString& dir, bool shortcut = false) {
        const QString clean = QDir::cleanPath(dir);
        if(clean.isEmpty() || !QFileInfo(clean).isDir() || seen.contains(clean)) return;
        seen.insert(clean);
        targets << Target{label, clean, shortcut};
    };
    add(QObject::tr("Área de Trabalho (criar atalho)"), QStandardPaths::writableLocation(QStandardPaths::DesktopLocation), true);
    add(QObject::tr("Documentos"), QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    const bool compress = archiverCanCreate();
    if(hasCompress) *hasCompress = compress;
    auto* sub = new QMenu(parent);
    sub->setObjectName(QStringLiteral("explorerSendToMenu"));
    Fm::FilePathList sources;
    for(const auto& f : files) sources.push_back(f->path());
    QPointer<QMenu> guard(parent);
    const auto addTarget = [&](const Target& t) {
        const QString label = QString(t.label).replace(QLatin1Char('&'), QStringLiteral("&&"));
        if(t.shortcut)
            sub->addAction(makeAction(sub, label, sub, [files, dir = t.dir, guard] { createShortcuts(guard ? guard->parentWidget() : nullptr, files, dir); }));
        else
            sub->addAction(makeAction(sub, label, sub, [sources, dir = t.dir, guard] {
                Fm::FileOperation::copyFiles(sources, Fm::FilePath::fromLocalPath(dir.toUtf8().constData()), guard ? guard->parentWidget() : nullptr);
            }));
    };
    for(const auto& t : targets) addTarget(t);
    // "Pasta compactada": the system archiver's own create-archive command (libfm Archiver), same as the libfm "Compress" entry.
    if(compress) {
        auto* a = makeAction(sub, QObject::tr("Pasta compactada"), sub, [sources] {
            if(auto* archiver = Fm::Archiver::defaultArchiver()) archiver->createArchive(nullptr, sources);
        });
        a->setObjectName(QStringLiteral("explorerSendToCompress"));
        // after Documentos (reference order), i.e. right after the XDG targets
        QAction* before = nullptr;
        const auto acts = sub->actions();
        if(acts.size() > targets.size()) before = acts.at(targets.size());
        sub->insertAction(before, a);
    }
    // Mounted removable/network volumes (reference: "unidade de rede"/CD): real mount points under /media, /run/media, /mnt.
    for(const QStorageInfo& v : QStorageInfo::mountedVolumes()) {
        const QString root = v.rootPath();
        if(!v.isValid() || !v.isReady() || v.isReadOnly()) continue;
        if(!(root.startsWith(QStringLiteral("/media/")) || root.startsWith(QStringLiteral("/run/media/")) || root.startsWith(QStringLiteral("/mnt/")))) continue;
        if(seen.contains(QDir::cleanPath(root))) continue;
        seen.insert(QDir::cleanPath(root));
        const QString name = v.displayName().isEmpty() ? QFileInfo(root).fileName() : v.displayName();
        addTarget(Target{name, root, false});
    }
    for(const auto& item : Fm::Bookmarks::globalInstance()->items()) {
        const QString dir = nativePath(item->path());
        if(!dir.isEmpty() && !seen.contains(QDir::cleanPath(dir)) && QFileInfo(dir).isDir()) { seen.insert(QDir::cleanPath(dir)); addTarget(Target{item->name(), dir, false}); }
    }
    if(sub->isEmpty()) { delete sub; return nullptr; }   // nothing real to send to: omit the entry instead of showing an empty submenu
    return sub;
}

// Default text editor (g_app_info default for text/plain), for "Editar no editor de texto". Null when none is configured.
QString defaultTextEditorName() {
    GAppInfo* app = g_app_info_get_default_for_type("text/plain", FALSE);
    if(!app) return {};
    const QString name = QString::fromUtf8(g_app_info_get_name(app));
    g_object_unref(app);
    return name.isEmpty() ? QStringLiteral("?") : name;
}

bool launchInTextEditor(const QStringList& paths) {
    GAppInfo* app = g_app_info_get_default_for_type("text/plain", FALSE);
    if(!app) return false;
    GList* list = nullptr;
    for(const auto& p : paths) list = g_list_append(list, g_file_new_for_path(p.toUtf8().constData()));
    const bool ok = g_app_info_launch(app, list, nullptr, nullptr);
    g_list_free_full(list, g_object_unref);
    g_object_unref(app);
    return ok;
}

bool isArchiveMime(const Fm::FileInfoPtr& f) {
    auto* archiver = Fm::Archiver::defaultArchiver();
    return archiver && f->mimeType() && archiver->isMimeTypeSupported(f->mimeType()->name());
}

// libfm adds its archiver entries with these (untranslated) labels, from tr() in Fm::FileMenu.
QSet<QString> libfmTexts(const char* source) {
    return {QString::fromUtf8(source), QCoreApplication::translate("Fm::FileMenu", source)};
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
    Fm::FileInfoList dirs, plainFiles;   // native folders; native non-folder non-archive files (text-editor candidates)
    for(const auto& f : files) {
        if(!f->isDir()) allDirs = false;
        if(!f->path() || !f->path().isNative()) allNative = false;
        else if(f->isDir()) dirs.push_back(f);
        else if(!isArchiveMime(f)) plainFiles.push_back(f);
    }
    const bool mixed = !allDirs && !dirs.empty();
    bool sameMime = !files.empty(), allImages = !files.empty();
    for(const auto& f : files) {
        const char* name = f->mimeType() ? f->mimeType()->name() : "";
        if(!f->mimeType() || !files.front()->mimeType() || qstrcmp(name, files.front()->mimeType()->name()) != 0 || f->isDir() != files.front()->isDir()) sameMime = false;
        if(!f->mimeType() || !g_content_type_is_a(name, "image/*")) allImages = false;
    }

    // libfm's archiver entries, recognised by their label (source or translated): moved to the "Extrair Tudo…" slot / Enviar para.
    const QSet<QString> extractToTexts = libfmTexts("Extract to..."), extractHereTexts = libfmTexts("Extract Here"), compressTexts = libfmTexts("Compress");
    QAction* extractTo = nullptr; QAction* extractHere = nullptr; QAction* compress = nullptr;
    for(QAction* a : menu->actions()) {
        if(a->isSeparator()) continue;
        if(!extractTo && extractToTexts.contains(a->text())) extractTo = a;
        else if(!extractHere && extractHereTexts.contains(a->text())) extractHere = a;
        else if(!compress && compressTexts.contains(a->text())) compress = a;
    }

    // Everything libfm/View put in the menu that the classic layout does not name goes to the "extras" group.
    const QSet<QAction*> named{menu->openAction(), menu->openWithMenuAction(), menu->createAction(), menu->cutAction(), menu->copyAction(),
                               menu->pasteAction(), menu->deleteAction(), menu->unTrashAction(), menu->renameAction(), menu->propertiesAction(),
                               parts.newTab, parts.newWindow, parts.terminal, extractTo, extractHere, compress};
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
    relabel(extractTo, QObject::tr("Extrair T&udo…"));
    relabel(extractHere, QObject::tr("Extrair a&qui"));
    relabel(menu->cutAction(), QObject::tr("Rec&ortar"));
    relabel(menu->copyAction(), QObject::tr("Cop&iar"));
    relabel(menu->pasteAction(), QObject::tr("Co&lar"));
    relabel(menu->deleteAction(), QObject::tr("E&xcluir"));
    relabel(menu->unTrashAction(), QObject::tr("&Restaurar"));
    relabel(menu->renameAction(), QObject::tr("Re&nomear"));
    relabel(menu->propertiesAction(), QObject::tr("Pro&priedades"));
    relabel(menu->createAction(), QObject::tr("N&ovo"));
    for(QAction* a : extras) a->setIcon(QIcon());

    // New entries, each bound to a real operation. Folders inside a mixed selection act on the folders only (reference: multi.png).
    QAction* newWindow = parts.newWindow;
    QAction* terminal = parts.terminal;
    if(mixed && !trash) {
        newWindow = makeAction(menu, QObject::tr("Abrir em nova &janela"), menu, [dirs] {
            if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) app->openFolders(dirs);
        });
        newWindow->setObjectName(QStringLiteral("explorerClassicNewWindow"));
        if(terminalConfigured) {
            terminal = makeAction(menu, QObject::tr("Abrir no &Terminal"), menu, [dirs] {
                if(auto* app = qobject_cast<Application*>(QCoreApplication::instance()))
                    for(const auto& d : dirs) app->openFolderInTerminal(d->path());
            });
            terminal->setIcon(QIcon::fromTheme(QStringLiteral("utilities-terminal")));
            terminal->setObjectName(QStringLiteral("explorerClassicTerminal"));
        }
    }
    QAction* pin = nullptr;
    if(!dirs.empty() && !trash && (allDirs || mixed)) {
        const Fm::FilePath first = dirs.front()->path();
        const bool pinned = pinnedIn(*Fm::Bookmarks::globalInstance(), first);
        pin = makeAction(menu, pinned && dirs.size() == 1 ? QObject::tr("&Desafixar do Acesso rápido") : QObject::tr("&Fixar no Acesso rápido"), menu, [dirs] {
            auto bookmarks = Fm::Bookmarks::globalInstance();
            for(const auto& f : dirs) {
                const auto& path = f->path();
                std::shared_ptr<const Fm::BookmarkItem> existing;
                for(const auto& item : bookmarks->items()) if(item->path() == path) existing = item;
                if(existing) bookmarks->remove(existing);
                else bookmarks->insert(path, QString::fromUtf8(path.baseName().get()).replace(QLatin1Char('\n'), QLatin1Char(' ')), -1);
            }
        });
        pin->setObjectName(QStringLiteral("explorerClassicPin"));
    }
    // "Editar no Bloco de Notas" -> the default text editor, only when one is really configured (reference: txt, jpg, mp3, multi; not zip).
    QAction* editor = nullptr;
    if(!trash && !plainFiles.empty() && !defaultTextEditorName().isEmpty()) {
        QStringList paths;
        for(const auto& f : plainFiles) paths << nativePath(f->path());
        editor = makeAction(menu, QObject::tr("Editar no editor de &texto"), menu, [paths] { launchInTextEditor(paths); });
        editor->setIcon(QIcon::fromTheme(QStringLiteral("accessories-text-editor")));
        editor->setObjectName(QStringLiteral("explorerClassicEditor"));
        editor->setToolTip(QObject::tr("Abre no editor de texto padrão: %1").arg(defaultTextEditorName()));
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
    bool compressMoved = false;
    if(!trash && allNative) {
        if(QMenu* sub = buildSendTo(menu, files, &compressMoved)) {
            sendTo = new QAction(QObject::tr("En&viar para"), menu);
            sendTo->setObjectName(QStringLiteral("explorerClassicSendTo"));
            sendTo->setMenu(sub);
        }
    }
    if(compress && !compressMoved) extras << compress;   // no archiver "create" support in the submenu: keep libfm's own entry
    else if(compress) compress->setVisible(false);       // lives in Enviar para > Pasta compactada now
    QAction* shortcut = nullptr;
    if(!trash && allNative) {
        shortcut = makeAction(menu, QObject::tr("Criar atal&ho"), menu, [files, menu] { createShortcuts(menu->parentWidget(), files); });
        shortcut->setObjectName(QStringLiteral("explorerClassicShortcut"));
        bool writable = true;
        for(const auto& f : files) writable = writable && QFileInfo(QFileInfo(nativePath(f->path())).absolutePath()).isWritable();
        shortcut->setEnabled(writable);
    }

    // Reference order per type (docs/fidelity/context-menu-reference.md): [Abrir, nova guia, nova janela, Fixar, Editar, Terminal, (Abrir com)]
    // For archives "Abrir com" moves down next to "Extrair Tudo…" (zip reference). Windows-only entries are omitted (kWindowsOnlyOmitted).
    // Mixed types (folders + files, or several MIME types): the reference shows no "Abrir com" (multi-all.png).
    QAction* openWith = sameMime ? menu->openWithMenuAction() : nullptr;
    if(!sameMime && menu->openWithMenuAction()) menu->openWithMenuAction()->setVisible(false);
    const bool archiveSlot = extractTo || extractHere;
    QList<QAction*> top{menu->openAction(), parts.newTab, newWindow, pin, editor, terminal};
    if(!archiveSlot && !allImages) top << openWith;
    QList<QList<QAction*>> groups{top};
    if(archiveSlot) groups << QList<QAction*>{extractTo, extractHere, openWith};
    else if(allImages) groups << QList<QAction*>{openWith};   // jpg reference: Abrir com closes the [Transmitir, Defender, Abrir com] group, apart from Abrir
    groups << QList<QAction*>{copyPath} << extras << QList<QAction*>{sendTo, menu->createAction()}
           << QList<QAction*>{menu->cutAction(), menu->copyAction(), menu->pasteAction()}
           << QList<QAction*>{menu->unTrashAction(), shortcut, menu->deleteAction(), menu->renameAction()}
           << QList<QAction*>{menu->propertiesAction()};
    arrange(menu, groups);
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
