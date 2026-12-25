// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorercontextmenu.h"
#include "explorerbounded.h"
#include "explorerbreadcrumb.h"
#include "explorerlibraries.h"
#include "explorerundo.h"
#include "application.h"
#include "exploreranimation.h"
#include "explorericons.h"
#include "explorercleanicon.h"
#include "explorertokens.h"
#include "explorermenuengine.h"
#include "explorermenustore.h"
#include "explorerimagerotate.h"
#include "explorerwallpaper.h"
#include "explorerpopupmotion.h"
#include "explorerpopupwindow.h"
#include "explorerzip.h"
#include "explorerfileactions.h"
#include "explorerhomestore.h"
#include "explorermenurules.h"
#include <QMimeData>
#include <algorithm>
#include <sys/stat.h>
#include <QElapsedTimer>
#include <QCursor>
#include <memory>
#include <optional>
#include <QMimeDatabase>
#include <QUrl>
#include <libfm-qt6/core/bookmarks.h>
#include <libfm-qt6/core/archiver.h>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/mimetype.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/utilities.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QWidgetAction>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPointer>
#include <QProxyStyle>
#include <QStyleOption>
#include <QKeyEvent>
#include <QSet>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QGuiApplication>
#include <QWindow>
#include <cmath>
#include <cstdlib>
#include <QScreen>
#include <xcb/xcb.h>
#include <gio/gio.h>

namespace PCManFM {
namespace ExplorerContextMenu {

bool clipboardHasFiles() {
    const QClipboard* cb = QApplication::clipboard();
    const QMimeData* data = cb ? cb->mimeData() : nullptr;
    return data && data->hasUrls();
}

namespace {
namespace Rules = ExplorerMenuRules;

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

// Option mark of View: filled dot ~7x6 px (reference rows 514-519, x950-956).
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

// The connection's context is the ACTION, never the menu: QMenu::removeAction() (the arrangement of the list, the customisation engine) runs
// action->disconnect(menu), which would take away every connection whose receiver is the menu and leave the row dead.
QAction* makeAction(QMenu* parent, const QString& text, std::function<void()> fn) {
    auto* a = new QAction(text, parent);
    QObject::connect(a, &QAction::triggered, a, std::move(fn));
    return a;
}

// `destDir` empty = next to the item (Create shortcut); otherwise the shortcut goes into destDir (Send to > Desktop).
void createShortcuts(QWidget* parent, const Fm::FileInfoList& files, const QString& destDir = QString()) {
    QStringList targets;
    for(const auto& file : files)
        if(const QString target = nativePath(file->path()); !target.isEmpty()) targets << target;
    const auto make = [targets, destDir] {   // the failed names
        QStringList failed;
        for(const QString& target : targets) {
            const QFileInfo info(target);
            const QString dir = destDir.isEmpty() ? info.absolutePath() : destDir;
            const QString linkName = shortcutNameFor(dir, info.fileName());
            if(!QFile::link(target, dir + QLatin1Char('/') + linkName)) failed << info.fileName();
        }
        return failed;
    };
    const auto report = [](const QPointer<QWidget>& over, const QStringList& failed) {
        if(failed.isEmpty() || !over) return;
        auto* box = new QMessageBox(QMessageBox::Warning, QObject::tr("Criar atalho"),
            QObject::tr("Não foi possível criar o atalho para: %1").arg(failed.join(QStringLiteral(", "))), QMessageBox::Ok, over);
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->open();
    };
    const QPointer<QWidget> over(parent);
    // into a library the user chose (or a remote folder) every look and the link itself are made off the GUI thread
    if(!destDir.isEmpty() && explorerMayHang(destDir)
       && explorerRunDetached([make, report, over] {
              const QStringList failed = make();
              if(!failed.isEmpty()) QMetaObject::invokeMethod(qApp, [report, over, failed] { report(over, failed); }, Qt::QueuedConnection);
          }))
        return;
    report(over, make());
}


bool shortcutFitsBeside(const Fm::FileInfoList& files) {
    QSet<QString> dirs;
    for(const auto& f : files) dirs.insert(QFileInfo(nativePath(f->path())).absolutePath());
    return std::all_of(dirs.begin(), dirs.end(), [](const QString& dir) { return QFileInfo(dir).isWritable(); });
}
// Windows, where a shortcut cannot be made beside the item (read-only media, the Home page): asks, and puts it on the Desktop.
void offerShortcutOnDesktop(QWidget* parent, const Fm::FileInfoList& files) {
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    auto* box = new QMessageBox(QMessageBox::Question, QObject::tr("Criar atalho"), QObject::tr("Não é possível criar um atalho aqui. Deseja colocar o atalho na área de trabalho?"),
                                QMessageBox::Yes | QMessageBox::No, parent ? parent->window() : nullptr);
    box->setObjectName(QStringLiteral("explorerShortcutOnDesktop"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    const QPointer<QWidget> owner(parent);
    QObject::connect(box, &QMessageBox::finished, box, [owner, files, desktop](int answer) { if(answer == QMessageBox::Yes) createShortcuts(owner, files, desktop); });
    box->open();
}

// A submenu whose rows are made when it is about to open (QMenu::aboutToShow), not when the parent menu is built: a right click builds the menu,
// a hover opens one submenu at most. `fillLazyMenus` runs the pending ones by hand (tests, and a caller that wants to read the rows).
class LazyFill final : public QObject {
public:
    LazyFill(QMenu* menu, std::function<void(QMenu*)> fill) : QObject(menu), menu_(menu), fill_(std::move(fill)) {
        setObjectName(QStringLiteral("explorerLazyFill"));
        connect(menu, &QMenu::aboutToShow, this, [this] { run(); });
    }
    void run() { if(done_) return; done_ = true; fill_(menu_); }
    static QList<LazyFill*> of(const QMenu* menu) { QList<LazyFill*> out; for(QObject* c : menu->children()) if(auto* f = dynamic_cast<LazyFill*>(c)) out << f; return out; }   // no Q_OBJECT: findChildren cannot be used
    static int pending(const QMenu* menu) { int n = 0; for(const auto* f : of(menu)) if(!f->done_) ++n; return n; }
private:
    QMenu* menu_;
    std::function<void(QMenu*)> fill_;
    bool done_ = false;
};

int g_mountScans = 0;   // mount tables read by Send to (the cost test: none per right click, one per opening of the submenu)

struct SendVolume { QString root, name; };
// The writable volumes under /media, /run/media and /mnt, from the kernel's mount table. Only a volume on a local disk is asked for its
// name (statfs): a remote or user-space mount is listed by its path without being touched, as a server that stopped answering would hang
// the menu (QStorageInfo::mountedVolumes() asks every mount of the system).
QList<SendVolume> sendVolumes() {
    QFile f(QStringLiteral("/proc/self/mountinfo"));
    if(!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray text = f.readAll();
    const CrumbIO::MountTable table = CrumbIO::MountTable::parse(text);
    const auto unescape = [](const QByteArray& in) {   // \040 and friends
        QByteArray out;
        for(int i = 0; i < in.size(); ++i) {
            bool ok = false;
            const int value = in[i] == '\\' && i + 3 < in.size() ? in.mid(i + 1, 3).toInt(&ok, 8) : 0;
            if(ok) { out.append(char(value)); i += 3; }
            else out.append(in[i]);
        }
        return out;
    };
    QList<SendVolume> out;
    QSet<QString> done;
    for(const QByteArray& line : text.split('\n')) {
        const QList<QByteArray> fields = line.split(' ');
        const int dash = fields.indexOf("-");
        if(fields.size() < 7 || dash < 6 || dash + 3 >= fields.size()) continue;
        const QByteArray point = unescape(fields.at(4)), type = fields.at(dash + 1);
        const QString root = QString::fromUtf8(point);
        if(!(root.startsWith(QStringLiteral("/media/")) || root.startsWith(QStringLiteral("/run/media/")) || root.startsWith(QStringLiteral("/mnt/")))) continue;
        if(type == "autofs" || done.contains(root) || fields.at(5).split(',').contains("ro") || fields.at(dash + 3).split(',').contains("ro")) continue;
        done.insert(root);
        QString name = root;
        if(!table.isRemote(point) && !table.isRemote(point.left(point.lastIndexOf('/')))) {
            const QStorageInfo info(root);
            if(!info.isValid() || !info.isReady()) continue;
            name = info.displayName().isEmpty() ? QFileInfo(root).fileName() : info.displayName();
        }
        out.append({root, name});
    }
    return out;
}

// Order and labels of the Windows "Enviar para" submenu (measured: dark-folder-hover-sendto.png): Desktop (criar atalho),
// [Mail recipient, Bluetooth device: omitted], Documents, Compressed folder, drives. Bookmarks (our addition) come last.
void fillSendToMenu(QMenu* sub, const std::function<QWidget*()>& dialogParent, const Fm::FileInfoList& files, bool compress) {
    struct Target { QString label; QString dir; bool shortcut = false; };
    QList<Target> targets;
    QSet<QString> seen;
    // chosen: a library folder the user picked, listed without being looked at (it may sit on a mount that does not answer)
    const auto add = [&](const QString& label, const QString& dir, bool shortcut = false, bool chosen = false) {
        const QString clean = QDir::cleanPath(dir);
        if(clean.isEmpty() || (!chosen && !QFileInfo(clean).isDir()) || seen.contains(clean)) return;
        seen.insert(clean);
        targets << Target{label, clean, shortcut};
    };
    add(QObject::tr("Área de Trabalho (criar atalho)"), ExplorerLibraries::path(ExplorerLibraries::Desktop), true, ExplorerLibraries::isCustomPath(ExplorerLibraries::Desktop));
    add(QObject::tr("Documentos"), ExplorerLibraries::path(ExplorerLibraries::Documents), false, ExplorerLibraries::isCustomPath(ExplorerLibraries::Documents));
    Fm::FilePathList sources;
    for(const auto& f : files) sources.push_back(f->path());
    const auto addTarget = [&](const Target& t) {
        const QString label = QString(t.label).replace(QLatin1Char('&'), QStringLiteral("&&"));
        if(t.shortcut)
            sub->addAction(makeAction(sub, label, [files, dir = t.dir, dialogParent] { createShortcuts(dialogParent(), files, dir); }));
        else
            sub->addAction(makeAction(sub, label, [sources, dir = t.dir, dialogParent] {
                const auto dest = Fm::FilePath::fromLocalPath(dir.toUtf8().constData());
                ExplorerUndo::watch(Fm::FileOperation::copyFiles(sources, dest, dialogParent()), sources, dest);
            }));
    };
    for(const auto& t : targets) addTarget(t);
    // "Pasta compactada": "<first item>.zip" beside the items, made by the app itself (ExplorerZip: the system zip tool), like Windows; it does
    // not depend on the archiver chosen in Preferences (file-roller by default, often not installed: the entry used to do nothing at all).
    if(compress && !files.empty()) {
        auto* a = makeAction(sub, QObject::tr("Pasta compactada"), [files, dialogParent] {
            ExplorerZip::compress(dialogParent(), files.front()->path().parent(), files);
        });
        a->setObjectName(QStringLiteral("explorerSendToCompress"));
        // after Documentos (reference order), i.e. right after the XDG targets
        QAction* before = nullptr;
        const auto acts = sub->actions();
        if(acts.size() > targets.size()) before = acts.at(targets.size());
        sub->insertAction(before, a);
    }
    // Mounted removable/network volumes (reference: "unidade de rede"/CD): real mount points under /media, /run/media, /mnt.
    ++g_mountScans;
    for(const SendVolume& v : sendVolumes()) {
        if(seen.contains(v.root)) continue;
        seen.insert(v.root);
        addTarget(Target{v.name, v.root, false});
    }
    const auto bookmarks = Fm::Bookmarks::globalInstance();   // keep the instance alive for the loop (items() is a reference into it)
    for(const auto& item : bookmarks->items()) {
        const QString dir = nativePath(item->path());
        if(!dir.isEmpty() && !seen.contains(QDir::cleanPath(dir)) && (ExplorerLibraries::isChosenFolder(dir) || QFileInfo(dir).isDir())) { seen.insert(QDir::cleanPath(dir)); addTarget(Target{item->name(), dir, false}); }
    }
}

// `lazy`: the rows are made when the submenu opens (the Windows 11 list builds one of these per right click and nobody opens it most of the time);
// then the entry is offered when the cheap check says there is a destination (hasSendToTargets) or the archiver can create archives.
QMenu* buildSendToImpl(QWidget* parent, const std::function<QWidget*()>& dialogParent, const Fm::FileInfoList& files, bool* hasCompress, bool lazy = false) {
    const bool compress = !files.empty();   // the app's own zip (ExplorerZip): no archiver needed
    if(hasCompress) *hasCompress = compress;
    if(lazy && !compress && !hasSendToTargets()) return nullptr;
    auto* sub = new QMenu(parent);
    sub->setObjectName(QStringLiteral("explorerSendToMenu"));
    if(lazy) {
        new LazyFill(sub, [dialogParent, files, compress](QMenu* m) { fillSendToMenu(m, dialogParent, files, compress); });
        return sub;
    }
    fillSendToMenu(sub, dialogParent, files, compress);
    if(sub->isEmpty()) { delete sub; return nullptr; }   // nothing real to send to: omit the entry instead of showing an empty submenu
    return sub;
}
// The classic layout and the navigation pane: the dialogs of a Send to action belong to the menu's parent, as long as that menu lives.
QMenu* buildSendTo(QMenu* parent, const Fm::FileInfoList& files, bool* hasCompress, bool lazy = false) {
    QPointer<QMenu> guard(parent);
    return buildSendToImpl(parent, [guard]() -> QWidget* { return guard ? guard->parentWidget() : nullptr; }, files, hasCompress, lazy);
}

// Default text editor (g_app_info default for text/plain), for "Editar no editor de texto". Null when none is configured.
// Asking GIO parses the editor's .desktop file every time; the answer only changes when the application databases or mimeapps.list change
// (GAppInfoMonitor), so it is kept until then. One count per process for the cost test.
int g_editorLookups = 0;
#ifdef EXPLORER_TEST_HOOKS
// Test builds only: a mutation run switches a cache off to prove the budget test notices it. The shipped binary never reads these variables: it is a
// MACRO so that, without the hooks, the variable's name is not even a string literal of the object (a function with an ignored argument keeps it at -O0).
#define EXPLORER_CACHE_OFF_FOR_TESTS(variable) qEnvironmentVariableIsSet(variable)
#else
#define EXPLORER_CACHE_OFF_FOR_TESTS(variable) false
#endif
QString defaultTextEditorName() {
    static QString name;
    static bool valid = false;
    static bool watching = false;
    if(!watching) {
        watching = true;
        g_signal_connect(g_app_info_monitor_get(), "changed", G_CALLBACK(+[](GAppInfoMonitor*, gpointer) { valid = false; }), nullptr);
    }
    if(valid && !EXPLORER_CACHE_OFF_FOR_TESTS("EXPLORER_NO_EDITOR_CACHE")) return name;
    ++g_editorLookups;
    GAppInfo* app = g_app_info_get_default_for_type("text/plain", FALSE);
    if(!app) name = QString();
    else {
        name = QString::fromUtf8(g_app_info_get_name(app));
        g_object_unref(app);
        if(name.isEmpty()) name = QStringLiteral("?");
    }
    valid = true;
    return name;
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

// "Editar no editor de texto" on these files (native, not folders, not archives)? With the entry's option "only on compatible files" (on by default,
// context-menu.json) every file must be text (EMC::isTextEditableMime on the type libfm already has: nothing is read or stat'ed); a selection that
// mixes text with an image or a binary gets no entry. Folders never count (the entry opens the files only). The menu configuration is consulted
// only when a non-text file is there, so a text file costs no lookup at all. Off: every file, as before the option existed.
bool editorFitsFiles(const Fm::FileInfoList& files) {
    const Fm::MimeType* known = nullptr;   // a selection of one type asks GIO once
    for(const auto& f : files) {
        const auto& mt = f->mimeType();
        if(mt && mt.get() == known) continue;
        if(!mt || !ExplorerMenuConfig::isTextEditableMime(mt->name())) return !ExplorerMenuConfig::editorOnlyCompatible(ExplorerMenuStore::current());
        known = mt.get();
    }
    return true;
}

bool isArchiveMime(const Fm::FileInfoPtr& f) {
    auto* archiver = Fm::Archiver::defaultArchiver();
    return archiver && f->mimeType() && archiver->isMimeTypeSupported(f->mimeType()->name());
}

// libfm adds its archiver entries with these (untranslated) labels, from tr() in Fm::FileMenu.
QSet<QString> libfmTexts(const char* source) {
    return {QString::fromUtf8(source), QCoreApplication::translate("Fm::FileMenu", source)};
}

// ---- context-menu customisation glue (explorermenuconfig.h / explorermenuengine.h) -----------------------------------------------
namespace EMC = ExplorerMenuConfig;

QString faithfulUtf8(const char* bytes, bool* lossy) {
    const QByteArray raw(bytes ? bytes : "");
    const QString s = QString::fromUtf8(raw);
    if(s.toUtf8() != raw) *lossy = true;
    return s;
}

CustomizationStats& stats() { static CustomizationStats s; return s; }

// `mimes`: the selection's MIME types are only needed when a filter asks for them; each distinct type is expanded (aliases + ancestors) once
// per menu, not once per file.
EMC::Item itemFor(const Fm::FileInfoPtr& f, bool withMimes, QHash<QString, QStringList>* mimeCache) {
    ++stats().itemsBuilt;
    EMC::Item it;
    bool lossy = false;
    it.name = faithfulUtf8(f->path().baseName().get(), &lossy);
    if(f->path() && f->path().isNative()) it.path = faithfulUtf8(f->path().localPath().get(), &lossy);
    it.url = faithfulUtf8(f->path().uri().get(), &lossy);
    it.lossy = lossy;
    it.type = f->isDir() ? EMC::TargetType::Folder : EMC::TargetType::File;
    if(withMimes && f->mimeType()) {
        const QString mime = QString::fromUtf8(f->mimeType()->name());
        auto cached = mimeCache->constFind(mime);
        if(cached == mimeCache->constEnd()) {
            QStringList all{mime};
            ++stats().mimeLookups;
            const QMimeType mt = QMimeDatabase().mimeTypeForName(mime);
            if(mt.isValid()) { all << mt.aliases(); all << mt.allAncestors(); }
            cached = mimeCache->insert(mime, all);
        }
        it.mimes = cached.value();
    }
    return it;
}

void customizeMenu(QMenu* menu, const QHash<QString, QAction*>& actions, EMC::Context ctx, bool classic) {
    if(!EMC::changesMenu(ExplorerMenuStore::current(), ctx.surface)) return;   // the factory configuration: the menu stays as it was built
    ctx.classic = classic;
    ExplorerMenuEngine::Builtins builtins;
    for(auto it = actions.begin(); it != actions.end(); ++it) if(it.value()) builtins.actions.insert(it.key(), it.value());
    ExplorerMenuEngine::Options options;
    if(!classic) options.styleSubmenu = [](QMenu* sub) { ExplorerAnimation::styleContextMenu(sub); };   // the classic style adopts the submenus itself (applyStyle)
    ExplorerMenuEngine::apply(menu, ctx, builtins, options);
}

void customizeFileMenu(Fm::FileMenu* menu, const QHash<QString, QAction*>& actions, bool classic) {
    QElapsedTimer timer;
    timer.start();
    // The factory configuration changes nothing: do not even look at the selection (a right click on thousands of files must cost nothing).
    const EMC::Config& config = ExplorerMenuStore::current();
    if(!EMC::changesMenu(config, EMC::Surface::Item)) { ++stats().menusSkipped; return; }
    ++stats().menusCustomized;
    EMC::Context ctx;
    ctx.surface = EMC::Surface::Item;
    const Fm::FileInfoList& files = menu->files();
    if(files.size() <= size_t(EMC::kMaxItemsForCustomEntries)) {
        const bool withMimes = EMC::filtersByMime(config, EMC::Surface::Item);
        QHash<QString, QStringList> mimeCache;
        ctx.items.reserve(qsizetype(files.size()));
        for(const auto& f : files) ctx.items.push_back(itemFor(f, withMimes, &mimeCache));
    } else {
        // Too many files to evaluate a filter for each of them without freezing the menu: the standard entries still follow the configured
        // order, the custom entries (which depend on every file) are left out for this selection.
        ++stats().menusSkipped;
    }
    ctx.folder = nativePath(menu->cwd());
    customizeMenu(menu, actions, ctx, classic);
    stats().micros += timer.nsecsElapsed() / 1000;
}

void customizeFolderMenu(Fm::FolderMenu* menu, const QHash<QString, QAction*>& actions, const Fm::FilePath& folder, bool classic) {
    if(!EMC::changesMenu(ExplorerMenuStore::current(), EMC::Surface::Background)) { ++stats().menusSkipped; return; }
    EMC::Context ctx;
    ctx.surface = EMC::Surface::Background;
    EMC::Item it;
    bool lossy = false;
    it.type = EMC::TargetType::Background;
    it.name = faithfulUtf8(folder.baseName().get(), &lossy);
    if(folder && folder.isNative()) it.path = faithfulUtf8(folder.localPath().get(), &lossy);
    it.url = faithfulUtf8(folder.uri().get(), &lossy);
    it.lossy = lossy;
    it.mimes << QStringLiteral("inode/directory");
    ctx.items.push_back(it);
    ctx.folder = it.path;
    customizeMenu(menu, actions, ctx, classic);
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

// QMenu::removeAction() runs action->disconnect(menu): libfm's FileMenu / FolderMenu wire their own rows to slots of the MENU, so a row that was
// taken out and put back (arrange(), the customisation engine) comes back with nothing behind it (Open, Cut, Copy, Paste, Restore, Extract,
// Select all, Show hidden files did nothing). This gives each of those rows its slot again. Only rows that ARE in the list are touched, and the
// connection is unique, so a row that kept (or got elsewhere) its connection is not triggered twice. Rename, Delete and Properties are wired to
// the application's own receivers by View, not to the menu: they are not here.
void rewireLibfmRows(QMenu* menu) {
    const auto give = [menu](QAction* a, const char* slot) {
        if(a && menu->actions().contains(a) && !a->property("explorerOwnHandler").toBool()) QObject::connect(a, SIGNAL(triggered(bool)), menu, slot, Qt::UniqueConnection);
    };
    const auto named = [menu](const char* name) { return menu->findChild<QAction*>(QString::fromLatin1(name), Qt::FindDirectChildrenOnly); };
    if(auto* files = qobject_cast<Fm::FileMenu*>(menu)) {
        give(files->openAction(), SLOT(onOpenTriggered()));
        give(files->cutAction(), SLOT(onCutTriggered()));
        give(files->copyAction(), SLOT(onCopyTriggered()));
        give(files->pasteAction(), SLOT(onPasteTriggered()));
        give(files->unTrashAction(), SLOT(onUnTrashTriggered()));
        give(named("explorerLibfmExtractTo"), SLOT(onExtract()));
        give(named("explorerLibfmExtractHere"), SLOT(onExtractHere()));
        give(named("explorerLibfmCompress"), SLOT(onCompress()));
    }
    else if(auto* folder = qobject_cast<Fm::FolderMenu*>(menu)) {
        give(folder->pasteAction(), SLOT(onPasteActionTriggered()));
        give(folder->selectAllAction(), SLOT(onSelectAllActionTriggered()));
        give(folder->showHiddenAction(), SLOT(onShowHiddenActionTriggered(bool)));
    }
}

// Windows draws access-key underlines only once the keyboard drives the menu (the reference has none); until then the
// underline hint is off. Keyboard use (any key press in the menu or its submenus) turns it on; mnemonics always work.
class MnemonicStyle final : public QProxyStyle {
public:
    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget, QStyleHintReturn* result) const override {
        if(hint == SH_UnderlineShortcut && !(widget && widget->property("explorerShowMnemonics").toBool())) return 0;
        if(hint == SH_Menu_SubMenuPopupDelay) return ExplorerAnimationPolicy::kSubmenuDelayMs;   // MenuShowDelay of the reference
        return QProxyStyle::styleHint(hint, option, widget, result);
    }
};
class MnemonicReveal final : public QObject {
public:
    explicit MnemonicReveal(QObject* parent) : QObject(parent) {}
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::Show) {
            // Submenu placement (measured): the child box starts kSubmenuOverlap px inside the parent's right edge, and its top is
            // 3 px above the parent row (5 px for option submenus such as View, whose first row lines up with the parent row).
            // The style-sheet style ignores PM_SubMenuOverlap and Qt aligns first rows, so the popup is nudged here.
            if(auto* sub = qobject_cast<QMenu*>(watched); sub && sub->isWindow() && sub->menuAction()) {
                for(QObject* owner : sub->menuAction()->associatedObjects()) {
                    auto* parentMenu = qobject_cast<QMenu*>(owner);
                    if(!parentMenu || !parentMenu->isVisible() || parentMenu == sub) continue;
                    const QRect row = parentMenu->actionGeometry(sub->menuAction());
                    const int rowTop = parentMenu->geometry().top() + row.top();
                    bool options = false;
                    for(QAction* a : sub->actions()) options = options || a->isCheckable();
                    const int wantedY = rowTop - (options ? kSubmenuTopOptions : kSubmenuTopOffset);
                    const int qtY = rowTop - (1 + kVerticalPadding);   // where Qt puts it: first row beside the parent row
                    const bool flippedLeft = sub->x() <= parentMenu->geometry().left();
                    const int x = flippedLeft ? sub->x() : parentMenu->geometry().left() + parentMenu->width() - 1 - kSubmenuOverlap;
                    const int y = qAbs(sub->y() - qtY) <= 1 ? wantedY : sub->y();   // untouched when Qt moved it to fit the screen
                    if(x != sub->x() || y != sub->y()) {
                        // Qt has already marked the popup visible when Show arrives, so QWidget::move() goes straight to QWindow::setPosition(),
                        // which sends the native window the new position with the size the QWindow still has (100 x 30 for a submenu never
                        // shown before: QMenu creates its window before it knows its rows). On X11 that strip was what the compositor showed
                        // first (a one-row submenu for up to 1-2 s on a slow machine) since the 0.3.1 menus no longer fade in. place() gives
                        // the native window the whole rectangle in one request (and keeps the box whole on a second monitor).
                        ExplorerPopupWindow::place(sub, QRect(QPoint(x, y), sub->size()));
                    }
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

// True when translucent top-levels really composite: always off X11; on X11 only with a compositing manager (selection _NET_WM_CM_Sn).
// Without one, ARGB windows paint black where they should be transparent, so the corners/shadow are skipped (opaque square popup).
bool compositingAvailable() {
    static int cached = -1;
    if(qEnvironmentVariableIsSet("EXPLORER_CTXMENU_FORCE_COMPOSITING")) return qEnvironmentVariableIntValue("EXPLORER_CTXMENU_FORCE_COMPOSITING") != 0;
    if(cached >= 0) return cached != 0;
    cached = 1;
    if(QGuiApplication::platformName() == QLatin1String("xcb")) {
        cached = 0;
        if(auto* x11 = qApp->nativeInterface<QNativeInterface::QX11Application>()) {
            if(xcb_connection_t* conn = x11->connection()) {
                const QByteArray name = "_NET_WM_CM_S" + QByteArray::number(0);
                auto atom = xcb_intern_atom_reply(conn, xcb_intern_atom(conn, 0, name.size(), name.constData()), nullptr);
                if(atom) {
                    auto owner = xcb_get_selection_owner_reply(conn, xcb_get_selection_owner(conn, atom->atom), nullptr);
                    cached = owner && owner->owner != XCB_NONE ? 1 : 0;
                    free(owner);
                    free(atom);
                }
            }
        }
    }
    return cached != 0;
}

// Piecewise-linear profiles of the shadow (alpha of black), measured against window-dark.png vs dark-folder-stable.png:
// below the box 10.1% -> 0 over 18 px; at the sides 3.2% -> 0 over ~9 px; none above.
double profileAt(const double (*table)[2], int n, double d) {
    if(d <= table[0][0]) return table[0][1];
    for(int i = 1; i < n; ++i)
        if(d <= table[i][0]) return table[i - 1][1] + (table[i][1] - table[i - 1][1]) * (d - table[i - 1][0]) / (table[i][0] - table[i - 1][0]);
    return 0.0;
}
const double kBottomProfile[][2] = {{0, .101}, {2, .097}, {4, .086}, {6, .070}, {8, .054}, {10, .035}, {12, .024}, {14, .012}, {16, .004}, {18, 0}};
const double kSideProfile[][2] = {{0, .032}, {2, .025}, {4, .011}, {6, .009}, {8, .003}, {10, 0}};

// The shadow is a separate translucent window sitting behind the popup (mapped in aboutToShow, i.e. before the popup, so the X server
// stacks it below), sized to the popup plus the margins. The popup itself keeps its geometry, so Qt's anchoring does not move.
class MenuShadow final : public QWidget {
public:
    explicit MenuShadow(QMenu* owner) : QWidget(nullptr, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowTransparentForInput | Qt::NoDropShadowWindowHint), owner_(owner) {
        setObjectName(QStringLiteral("explorerMenuShadow"));
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setProperty("owner", QVariant::fromValue<QObject*>(owner));
    }
    QMenu* owner() const { return owner_; }
    void follow() {   // visible popup rectangle -> our geometry (menu box inside, margins around)
        if(!owner_) return;
        const QRect box = owner_->geometry();
        const QRect want(box.left() - kShadowSide, box.top() - kShadowTop, box.width() + 2 * kShadowSide, box.height() + kShadowTop + kShadowBottom);
        if(geometry() != want) setGeometry(want);
    }
    static QImage render(const QSize& size, const QRect& box) {
        QImage img(size, QImage::Format_ARGB32_Premultiplied);
        img.fill(Qt::transparent);
        for(int y = 0; y < size.height(); ++y) {
            auto* line = reinterpret_cast<QRgb*>(img.scanLine(y));
            for(int x = 0; x < size.width(); ++x) {
                const int ox = qMax(qMax(box.left() - x, x - box.right()), 0);
                const int oy = y < box.top() ? box.top() - y : (y > box.bottom() ? y - box.bottom() : 0);
                double a;
                if(!ox && !oy) a = kSideProfile[0][1] * 2;   // under the popup: only visible through its rounded corners
                else if(y > box.bottom()) a = profileAt(kBottomProfile, 10, std::hypot(ox, oy));
                else a = profileAt(kSideProfile, 6, std::hypot(ox, oy));
                if(y > box.bottom() && ox > 0) a = qMin(a, profileAt(kSideProfile, 6, ox) + profileAt(kBottomProfile, 10, oy) * 0.5);
                line[x] = qPremultiply(qRgba(0, 0, 0, qBound(0, int(a * 255.0 + 0.5), 255)));
            }
        }
        return img;
    }
protected:
    void paintEvent(QPaintEvent*) override {
        const QRect box(kShadowSide, kShadowTop, width() - 2 * kShadowSide, height() - kShadowTop - kShadowBottom);
        if(cache_.size() != size()) cache_ = render(size(), box);
        QPainter p(this);
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.drawImage(0, 0, cache_);
    }
private:
    QPointer<QMenu> owner_;
    QImage cache_;
};

class ShadowController final : public QObject {
public:
    explicit ShadowController(QMenu* menu) : QObject(menu), menu_(menu), menuObject_(menu) {
        menu->installEventFilter(this);
        // aboutToShow runs inside popup(), before the popup window is mapped: mapping the shadow first stacks it underneath.
        connect(menu, &QMenu::aboutToShow, this, [this] {
            if(!shadow_) {
                shadow_ = new MenuShadow(menu_);
                menu_->setProperty("explorerPopupCompanion", QVariant::fromValue<QObject*>(shadow_.data()));   // the shadow fades with the menu
            }
            shadow_->setGeometry(QRect(menu_->pos(), QSize(1, 1)));
            shadow_->show();
        });
        connect(menu, &QObject::destroyed, this, [this] { delete shadow_; });
    }
    ~ShadowController() override { delete shadow_; }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        // Compared as QObject*: ~QWidget sends Hide through this filter after ~QMenu has run, when QPointer<QMenu> -> QMenu* would be a downcast of
        // a plain QWidget (UBSan vptr). Only Show/Move/Resize (a live menu) need the QMenu.
        if(watched == menuObject_.data() && shadow_) {
            switch(event->type()) {
            case QEvent::Show: case QEvent::Move: case QEvent::Resize: {
                shadow_->follow();
                auto* live = qobject_cast<QMenu*>(watched);
                if(live && !shadow_->isVisible() && live->isVisible()) shadow_->show();
                break;
            }
            case QEvent::Hide: case QEvent::Close: shadow_->hide(); break;
            default: break;
            }
        }
        return false;
    }
private:
    QPointer<QMenu> menu_;
    QPointer<QObject> menuObject_;
    QPointer<MenuShadow> shadow_;
};

// Width of the column Qt's style-sheet style reserves before the text of every row (measured, Qt 6.8: icon rows +20 = icon-size 16 + 4,
// check-mark rows +8 = indicator width; icon and mark rows together +20).
int textColumnShift(const QMenu* menu) {
    bool icons = false, marks = false;
    for(const QAction* a : menu->actions()) {
        if(a->isSeparator() || !a->isVisible()) continue;
        icons = icons || !a->icon().isNull();
        marks = marks || a->isCheckable();
    }
    return icons ? kIconSize + 4 : (marks ? kIndicatorSize : 0);
}

// Everything a classic menu or submenu needs, once per QMenu (idempotent): translucent popup + shadow, the width/text-column fit at every
// popup, the mnemonic style and the submenu placement filter. Also adopts the submenus that exist at that moment AND, at every popup, the ones
// created after the style was applied (libfm builds "Novo" in its own aboutToShow, a submenu can be attached later): `root` owns the
// shared style/filter objects.
void adoptMenu(QMenu* root, QMenu* m);

// The shared helpers hang off the root menu (no Q_OBJECT: found by dynamic type among its direct children).
template<class T> T* sharedChild(QMenu* root) {
    for(QObject* c : root->children()) if(auto* t = dynamic_cast<T*>(c)) return t;
    return nullptr;
}

void adoptSubmenus(QMenu* root, QMenu* m) {
    QList<QMenu*> subs = m->findChildren<QMenu*>();
    for(const QAction* a : m->actions()) if(QMenu* sub = a->menu()) if(!subs.contains(sub)) subs << sub;
    for(QMenu* sub : std::as_const(subs)) if(sub != m) adoptMenu(root, sub);
}

void adoptMenu(QMenu* root, QMenu* m) {
    if(!m->property("explorerAdopted").toBool()) {
        m->setProperty("explorerAdopted", true);
        m->setWindowFlag(Qt::NoDropShadowWindowHint, true);
        if(compositingAvailable()) {
            // Rounded outer corners and the drop shadow need real compositing (see compositingAvailable()); without it the popup is opaque and square.
            m->setAttribute(Qt::WA_TranslucentBackground, true);
            if(!m->property("explorerShadow").toBool()) { m->setProperty("explorerShadow", true); new ShadowController(m); }
        }
        // Width follows the content (see classicMenuWidth): recomputed on every popup, after libfm filled lazy submenus (New) in its own aboutToShow.
        QPointer<QMenu> rootGuard(root);
        QObject::connect(m, &QMenu::aboutToShow, m, [m, rootGuard] {
            // Submenus created since the last popup join the style now (their own aboutToShow runs when they open).
            if(rootGuard) adoptSubmenus(rootGuard, m);
            // Qt puts an icon/check column in front of the text of EVERY row as soon as one row has an icon or a mark; Windows does not
            // (the 36 px margin is always there). Take that column out of the item padding so the text stays at its measured origin.
            const bool dark = ExplorerAnimation::darkMode();
            const int shift = textColumnShift(m);
            if(!m->property("explorerShift").isValid() || m->property("explorerShift").toInt() != shift || m->property("explorerShiftDark").toBool() != dark) {
                m->setProperty("explorerShift", shift);
                m->setProperty("explorerShiftDark", dark);
                m->setStyleSheet(classicStyleSheet(dark, shift));
            }
            m->setMinimumWidth(classicMenuWidth(m));
        });
        if(auto* style = sharedChild<MnemonicStyle>(root)) m->setStyle(style);
        if(auto* reveal = sharedChild<MnemonicReveal>(root)) m->installEventFilter(reveal);
        ExplorerPopupMotion::attach(m, ExplorerPopupMotion::Kind::ContextMenu);   // the root and its cascades open at once
    }
    adoptSubmenus(root, m);
}

void applyStyle(QMenu* menu) {
    const bool dark = ExplorerAnimation::darkMode();
    menu->setObjectName(QStringLiteral("explorerClassicMenu"));
    menu->setStyleSheet(classicStyleSheet(dark));
    menu->setToolTipsVisible(true);
    // A second applyStyle on the same menu (theme change, re-arranged rows) resets the style sheet above to the base one: forget the
    // text-column shift of every menu of the tree so that the next popup applies it again (a stale "explorerShift" used to skip it).
    QList<QMenu*> tree = menu->findChildren<QMenu*>();
    tree.prepend(menu);
    for(QMenu* m : std::as_const(tree)) m->setProperty("explorerShift", QVariant());
    if(!sharedChild<MnemonicStyle>(menu)) {
        auto* style = new MnemonicStyle;
        style->setParent(menu);
        new MnemonicReveal(menu);
    }
    adoptMenu(menu, menu);
}

}  // namespace

int classicMenuWidth(const QMenu* menu) {
    int widest = 0;
    for(const QAction* a : menu->actions()) {
        if(a->isSeparator() || !a->isVisible()) continue;
        QString text = a->text();
        const int tab = text.indexOf(QLatin1Char('\t'));
        if(tab >= 0) text.truncate(tab);                          // accelerator column: Qt's natural width covers it
        text.replace(QLatin1String("&&"), QLatin1String("\x01"));
        text.remove(QLatin1Char('&'));
        widest = qMax(widest, QFontMetrics(a->font().resolve(menu->font())).horizontalAdvance(text));
    }
    return classicMenuWidthFor(widest);
}

void applyClassicStyle(QMenu* menu) { applyStyle(menu); }

bool popupCompositingAvailable() { return compositingAvailable(); }

QMenu* buildSendToMenu(QMenu* parent, const Fm::FileInfoList& files) { return buildSendTo(parent, files, nullptr); }

bool hasSendToTargets() {
    // The same sources as buildSendTo(), without building anything: this runs on every right click of a file.
    for(const auto id : {ExplorerLibraries::Desktop, ExplorerLibraries::Documents}) {
        const QString dir = ExplorerLibraries::path(id);
        if(ExplorerLibraries::isCustomPath(id) || (!dir.isEmpty() && QFileInfo(dir).isDir())) return true;
    }
    const auto bookmarks = Fm::Bookmarks::globalInstance();   // keep the instance alive: items() is a reference into it (the shared_ptr may be the only owner)
    for(const auto& item : bookmarks->items()) {
        const QString dir = nativePath(item->path());
        if(!dir.isEmpty() && (ExplorerLibraries::isChosenFolder(dir) || QFileInfo(dir).isDir())) return true;
    }
    return false;
}

void popupSendToMenu(QWidget* owner, const Fm::FileInfoList& files, const QPoint& globalAnchor, bool upward) {
    QPointer<QWidget> keep(owner);
    QMenu* sub = buildSendToImpl(owner, [keep]() -> QWidget* { return keep.data(); }, files, nullptr);
    if(!sub) return;   // the destinations went away between the right click and the press
    sub->setAttribute(Qt::WA_DeleteOnClose);
    ExplorerAnimation::styleContextMenu(sub);   // the Share row of a context menu opens it: as instant as that menu
    sub->popup(upward ? globalAnchor - QPoint(0, sub->sizeHint().height()) : globalAnchor);
}

void styleFileMenuImpl(Fm::FileMenu* menu, const FileMenuParts& parts, bool terminalConfigured, const ModernListHooks& hooks, bool modern);

bool classicEnabled() {
    auto* app = qobject_cast<Application*>(QCoreApplication::instance());
    // Asked at every popup: a choice another running process saved since this one read the file counts at once (Settings::refreshClassicContextMenu).
    return app && app->settings().refreshClassicContextMenu();
}

Palette palette(bool dark) {
    // Measured on .state/p5/classic-ctx-20261121 (Windows 11 26300, 96 dpi): see docs/fidelity/context-menu-reference.md.
    if(dark) return {"#2c2c2c", "#3e3e3e", "#3e3e3e", "#353535", "#ffffff", "#797979"};
    return {"#f9f9f9", "#e5e5e5", "#e5e5e5", "#f0f0f0", "#000000", "#9f9f9f"};
}

QString classicStyleSheet(bool dark, int textColumnShift) {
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
        .arg(kVerticalPadding).arg(kItemHeight).arg(kTextOffset - kHoverInset).arg(kTextOffset - kHoverInset - textColumnShift).arg(kIconOffset - kHoverInset + kIconInkCorrection)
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

namespace {
// ---- the list of the Windows 11 menus (docs/fidelity/context-menu-modern-list.md) -----------------------------------------------------------
// The file menu's actions are built once for both layouts: the classic one (arranged by styleFileMenuImpl exactly as before) and the Windows 11
// list (arranged below from the same objects: Windows rows without a Linux equivalent are omitted, never drawn dead).
// The actions a menu can offer, by the name the table of explorermenurules.cpp gives them. No entry = no such action for this target.
using Rows = QHash<QString, QList<QAction*>>;
void put(Rows& rows, const char* name, QAction* a) { if(a) rows[QString::fromLatin1(name)] << a; }
QList<QList<QAction*>> layoutOf(const Rows& rows, const QList<QStringList>& rule) {
    QList<QList<QAction*>> groups;
    for(const QStringList& names : rule) {
        QList<QAction*> group;
        for(const QString& name : names) group << rows.value(name);
        groups << group;
    }
    return groups;
}

// Base style of the modern list menus: no access-key underline until the keyboard drives the menu (as MnemonicStyle).
class ModernMenuStyle final : public QProxyStyle {
public:
    int styleHint(StyleHint hint, const QStyleOption* option, const QWidget* widget, QStyleHintReturn* result) const override {
        if(hint == SH_UnderlineShortcut && !(widget && widget->property("explorerShowMnemonics").toBool())) return 0;
        if(hint == SH_Menu_SubMenuPopupDelay) return ExplorerAnimationPolicy::kSubmenuDelayMs;   // MenuShowDelay of the reference
        return QProxyStyle::styleHint(hint, option, widget, result);
    }
};

// The shortcut column of the reference: 12 px text in its own colour (#cfcfcf / #5f5f5f dark / light), ink ends 17 px from the right edge,
// 77 px after the label. A style sheet cannot give the accelerator its own size or colour (and the style sheet style never asks the base style to
// draw a menu row), so the rows carry their shortcut in the "explorerShortcut" property and this transparent layer paints it over the menu.
constexpr int kShortcutPx = 12, kShortcutGap = 41, kShortcutRight = 17, kLabelX = 43, kLabelPx = 14;
class ShortcutOverlay final : public QWidget {
public:
    explicit ShortcutOverlay(QMenu* menu) : QWidget(menu), menu_(menu) {
        setObjectName(QStringLiteral("explorerShortcutOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        menu->installEventFilter(this);
        setGeometry(menu->rect());
    }
    // the width the list needs, by COLUMNS as Windows lays it out: label at x 43, the widest LABEL of the menu (a row without a shortcut counts too),
    // an air gap, the widest SHORTCUT, 17 px to the edge (+ 1 border). Measured on the reference: folder 307, background 277, mixed 317, Recycle Bin item 315,
    // jpg 409 (the widest label decides, not the row that has the shortcut).
    static int neededWidth(const QMenu* menu) {
        const QList<QAction*> rows = menu->actions();
        // the metrics are only built when a row has a shortcut at all (a menu of rows without one never asks the font engine)
        bool any = false;
        for(const QAction* a : rows) if(a->isVisible() && !a->property("explorerShortcut").toString().isEmpty()) { any = true; break; }
        if(!any) return 0;
        QFont lf = menu->font(); lf.setPixelSize(kLabelPx);
        QFont kf = menu->font(); kf.setPixelSize(kShortcutPx);
        const QFontMetrics label(lf), key(kf);
        int widestLabel = 0, widestKey = 0;
        for(const QAction* a : rows) {
            if(!a->isVisible() || a->isSeparator() || qobject_cast<const QWidgetAction*>(a)) continue;
            QString text = a->text(); text.remove(QLatin1Char('&'));
            widestLabel = qMax(widestLabel, label.horizontalAdvance(text));
            widestKey = qMax(widestKey, key.horizontalAdvance(a->property("explorerShortcut").toString()));
        }
        return kLabelX + widestLabel + kShortcutGap + widestKey + kShortcutRight + 1;
    }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == menu_ && (event->type() == QEvent::Resize || event->type() == QEvent::Show)) { setGeometry(menu_->rect()); raise(); show(); }
        return false;
    }
    void paintEvent(QPaintEvent*) override {
        const ExplorerTokens::ContextMenu& c = ExplorerTokens::contextMenu(ExplorerAnimation::darkMode());
        QPainter p(this);
        QFont f = menu_->font(); f.setPixelSize(kShortcutPx);
        p.setFont(f);
        for(QAction* a : menu_->actions()) {
            const QString sc = a->property("explorerShortcut").toString();
            if(sc.isEmpty() || !a->isVisible() || a->isSeparator()) continue;
            const QRect cell = menu_->actionGeometry(a);
            p.setPen(QColor(QLatin1String(a->isEnabled() ? c.shortcut : c.disabled)));
            // mirrored (Arabic, Hebrew): the shortcut sits at the LEFT edge, with the same 17 px of air (AlignRight is the trailing side: the left one there)
            const bool rtl = layoutDirection() == Qt::RightToLeft;
            p.drawText(QRect(rtl ? kShortcutRight : 0, cell.top(), width() - kShortcutRight, cell.height()), Qt::AlignRight | Qt::AlignVCenter | Qt::TextSingleLine, sc);
        }
    }
private:
    QPointer<QMenu> menu_;
};

// "Mostrar mais opções" also answers to Shift+F10 while the modern menu is open (Windows: the key opens the classic menu of the same target).
class ShowMoreKeys final : public QObject {
public:
    ShowMoreKeys(QMenu* menu, QAction* action) : QObject(menu), action_(action) { menu->installEventFilter(this); }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::KeyPress) {
            auto* ke = static_cast<QKeyEvent*>(event);
            if(ke->key() == Qt::Key_F10 && (ke->modifiers() & Qt::ShiftModifier) && action_ && action_->isEnabled()) {
                if(auto* m = qobject_cast<QMenu*>(watched)) { m->close(); action_->trigger(); return true; }
            }
        }
        return QObject::eventFilter(watched, event);
    }
private:
    QPointer<QAction> action_;
};

// Row = label (with its access key, shown only while Alt is held), the 16 px icon and, after a tab, the shortcut QMenu draws at the right.
void decorate(QAction* a, const char* icon, const QKeySequence& keys = QKeySequence()) {
    if(!a) return;
    const QString text = a->text().section(QLatin1Char('\t'), 0, 0);
    a->setText(text);
    a->setProperty("explorerShortcut", keys.isEmpty() ? QString() : modernShortcutText(keys));
    a->setIcon(modernRowIcon(QString::fromLatin1(icon)));
}

void useModernStyle(QMenu* menu) {
    auto* style = new ModernMenuStyle;
    style->setParent(menu);   // QMenu does not own a style: it lives and dies with the menu
    menu->setStyle(style);
    ExplorerPopupMotion::attach(menu, ExplorerPopupMotion::Kind::ContextMenu);
    auto* overlay = new ShortcutOverlay(menu);
    // the menu is as wide as its widest row with a shortcut needs (never narrower than what the rest asks for)
    QObject::connect(menu, &QMenu::aboutToShow, overlay, [menu] { menu->setMinimumWidth(qMax(menu->minimumWidth(), ShortcutOverlay::neededWidth(menu))); });
}

QAction* showMoreRow(QMenu* menu, const ModernListHooks& hooks) {
    if(!hooks.showMore) return nullptr;
    auto* a = new QAction(QObject::tr("Mostrar mais opções"), menu);
    a->setObjectName(QStringLiteral("explorerShowMoreOptions"));
    a->setIcon(modernRowIcon(QStringLiteral("show-more-options")));
    auto where = std::make_shared<QPoint>(QCursor::pos());
    QObject::connect(menu, &QMenu::aboutToShow, a, [where] { *where = QCursor::pos(); });   // the point the menu was opened at (the classic one opens there too)
    QObject::connect(a, &QAction::triggered, a, [hooks_ = hooks.showMore, where] { hooks_(*where); });
    new ShowMoreKeys(menu, a);
    return a;
}

// "Compactar para ▸": Arquivo ZIP (the zip tool of the system, as the command bar does) and "Opções adicionais…" (the archiver's own dialog,
// offered only when the configured archiver is installed: its PATH lookup runs when the submenu opens, not per right click).
QAction* compressRow(QMenu* menu, const Fm::FileInfoList& files, const ModernListHooks& hooks) {
    auto* archiver = Fm::Archiver::defaultArchiver();
    if(!hooks.compressToZip && !(archiver && archiver->canCreateArchive())) return nullptr;
    auto* sub = new QMenu(menu);
    sub->setObjectName(QStringLiteral("explorerCompressMenu"));
    new LazyFill(sub, [files, hooks](QMenu* m) {   // the two rows are made when the submenu opens
        const bool more = ExplorerZip::archiverCanCreate();
        if(hooks.compressToZip) {
            auto* zip = m->addAction(QObject::tr("Arquivo ZIP"));
            zip->setObjectName(QStringLiteral("explorerCompressZip"));
            QObject::connect(zip, &QAction::triggered, zip, hooks.compressToZip);
        }
        if(more) {
            Fm::FilePathList sources;
            for(const auto& f : files) sources.push_back(f->path());
            auto* extra = m->addAction(QObject::tr("Opções adicionais…"));
            extra->setObjectName(QStringLiteral("explorerCompressMore"));
            QPointer<QMenu> owner(m);
            QObject::connect(extra, &QAction::triggered, extra, [sources, owner] { ExplorerZip::runArchiverCreate(owner ? owner->parentWidget() : nullptr, sources); });
        }
    });
    auto* a = new QAction(QObject::tr("Compactar para…"), menu);
    a->setObjectName(QStringLiteral("explorerCompressTo"));
    a->setMenu(sub);
    a->setIcon(modernRowIcon(QStringLiteral("compress-to-zip")));
    return a;
}

// The icon and the shortcut of each row of the modern list (the text comes from the action).
void decorateModernRows(const Rows& rows, bool one) {
    using Key = QKeySequence;
    // Ctrl+Shift+C is the window's "Copy full path", which exists for ONE selected item: with several the key does nothing, so the row does not show it
    const Key copyPath = one ? Key(Qt::CTRL | Qt::SHIFT | Qt::Key_C) : Key();
    const struct { const char* row; const char* icon; Key keys; } looks[] = {
        {"open", "open", Key(Qt::Key_Enter)}, {"openWithDefault", "open-with", Key(Qt::Key_Enter)}, {"openWith", "open-with", {}}, {"mount", "drive-optical", {}},
        {"location", "open-file-location", {}}, {"targetLocation", "open-file-location", {}}, {"newTab", "open-in-new-tab", {}}, {"newWindow", "open-in-new-window", {}},
        {"sendTo", "share", {}}, {"extractTo", "extract-all", {}}, {"wallpaper", "set-as-wallpaper", {}}, {"rotateRight", "rotate-right", {}}, {"rotateLeft", "rotate-left", {}},
        {"favorite", "add-to-favorites", {}}, {"copyPath", "copy-as-path", copyPath}, {"properties", "properties", Key(Qt::ALT | Qt::Key_Enter)},
        {"editor", "text-document", {}}, {"terminal", "terminal", {}}, {"restore", "recycle-restore-selected", {}}, {"remove", "close", {}}};
    for(const auto& l : looks) for(QAction* a : rows.value(QString::fromLatin1(l.row))) decorate(a, l.icon, l.keys);
    for(QAction* a : rows.value(QStringLiteral("pin"))) decorate(a, a->text().contains(QLatin1String("safixar")) ? "unpin" : "pin-to-quick-access");
}
}  // namespace

namespace {
// The engine knows the standard entries by id and puts everything else (the rows only the modern list has: Send to, Compress to, Copy as path, the
// editor, the pictures' rows, the bridge) into ONE "other items" slot. The modern layout keeps those rows where Windows has them: the engine sees
// the standard entries only, and each other row goes back right after the standard entry it followed (with the separator it had before it).
template<class Run> void withForeignRowsKept(QMenu* menu, const QHash<QString, QAction*>& builtins, EMC::Surface surface, Run&& run) {
    if(!EMC::changesMenu(ExplorerMenuStore::current(), surface)) { run(); return; }   // factory configuration: nothing to do, nothing to look at
    QSet<QAction*> known;
    for(QAction* a : builtins) if(a) known.insert(a);
    struct Tok { QAction* row; bool sepBefore; QAction* anchor; bool sepAfter = false; };
    QList<Tok> foreign;
    QAction* last = nullptr; bool sep = false;
    for(QAction* a : menu->actions()) {
        if(a->isSeparator()) { sep = true; continue; }
        if(sep && !foreign.isEmpty() && foreign.last().anchor == last) foreign.last().sepAfter = true;
        if(known.contains(a)) { last = a; sep = false; continue; }
        foreign << Tok{a, sep, last}; sep = false;
    }
    for(const Tok& t : std::as_const(foreign)) menu->removeAction(t.row);
    run();
    QHash<QAction*, QAction*> lastPut;   // anchor -> the row put after it last
    for(const Tok& t : std::as_const(foreign)) {
        const QList<QAction*> acts = menu->actions();
        QAction* after = lastPut.contains(t.anchor) ? lastPut.value(t.anchor) : t.anchor;
        int i = after ? int(acts.indexOf(after)) : -1;
        // the entries the user put right after the anchor stay there: the kept rows go after them
        if(i >= 0 && !lastPut.contains(t.anchor)) while(i + 1 < acts.size() && !acts.at(i + 1)->isSeparator() && !known.contains(acts.at(i + 1))) ++i;
        QAction* next = after ? (i >= 0 && i + 1 < acts.size() ? acts.at(i + 1) : nullptr) : (acts.isEmpty() ? nullptr : acts.first());
        if(t.sepBefore) { auto* s = new QAction(menu); s->setSeparator(true); menu->insertAction(next, s); }
        menu->insertAction(next, t.row);
        if(t.sepAfter && next && !next->isSeparator()) { auto* s = new QAction(menu); s->setSeparator(true); menu->insertAction(next, s); }   // the group ends where it ended
        lastPut.insert(t.anchor, t.row);
    }
}
}  // namespace

static int g_iconMisses = 0;   // icon files read: one per (set, scheme, name) per process (the cost test)
QIcon modernRowIcon(const QString& name) {
    // Where the active icon set has the role (Fluent, or the user's Windows set) its art; where it has none, the project's own redrawn art, in the
    // scheme in effect. One QIcon per (set, scheme, name): the menu is built at every right click, the file is parsed once.
    static QHash<QString, QIcon> cache;
    const bool dark = ExplorerAnimation::darkMode();
    const QString key = ExplorerIcons::iconSetName() + (dark ? QLatin1String("/d/") : QLatin1String("/l/")) + name;
    if(const auto it = cache.constFind(key); it != cache.constEnd()) return it.value();
    ++g_iconMisses;
    // "properties": Windows draws a wrench where Fluent has an info circle, so the redrawn art (measured wrench) goes first
    QIcon icon = name == QLatin1String("properties") && !ExplorerIcons::redrawnArtPath(name, dark).isEmpty() ? QIcon() : ExplorerIcons::icon(name);
    if(icon.isNull() || icon.pixmap(16, 16).isNull()) {   // a role the active set has no art for (the theme answers with an empty icon): the project's own redrawing
        const QString path = ExplorerIcons::redrawnArtPath(name, dark);
        if(!path.isEmpty()) icon = QIcon(path);
    }
    if(!icon.isNull() && !EXPLORER_CACHE_OFF_FOR_TESTS("EXPLORER_NO_ICON_CACHE")) cache.insert(key, icon);
    return icon;
}

QString modernShortcutText(const QKeySequence& keys) { return keys.toString(QKeySequence::NativeText); }

QString modernChevronImage(const QColor& ink) {
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if(dir.isEmpty() || !QDir().mkpath(dir)) return {};
    const QString file = QStringLiteral("%1/ctxmenu-chevron-v1-%2.png").arg(dir, ink.name().mid(1));
    if(!QFileInfo::exists(file)) {   // measured: 6 x 10 px of ink (x 314..319, y 11..20 of a 32 px cell)
        QPixmap pm(8, 10);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(ink, 1.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.drawPolyline(QPolygonF{QPointF(1.5, 0.5), QPointF(6.0, 5.0), QPointF(1.5, 9.5)});
        p.end();
        pm.save(file, "PNG");
    }
    return file;
}

QString modernBulletImage(const QColor& ink) { return bulletImage(ink); }

void useModernListStyle(QMenu* menu) { useModernStyle(menu); }

QAction* addShowMoreRow(QMenu* menu, std::function<void(const QPoint&)> open) {
    ModernListHooks hooks;
    hooks.showMore = std::move(open);
    QAction* more = showMoreRow(menu, hooks);
    if(more) { menu->addSeparator(); menu->addAction(more); }
    return more;
}


void styleModernFileList(Fm::FileMenu* menu, const FileMenuParts& parts, bool terminalConfigured, const ModernListHooks& hooks) {
    styleFileMenuImpl(menu, parts, terminalConfigured, hooks, true);
}

void styleModernFolderList(Fm::FolderMenu* menu, const FolderMenuParts& parts, bool terminalConfigured, const Fm::FilePath& folder, const ModernListHooks& hooks) {
    if(!menu || menu->property("explorerModernListStyled").toBool()) return;
    menu->setProperty("explorerModernListStyled", true);
    QAction* terminal = parts.terminal;
    const QSet<QAction*> named{menu->createAction(), menu->pasteAction(), menu->selectAllAction(), menu->sortAction(), menu->showHiddenAction(),
                               menu->propertiesAction(), terminal};
    QList<QAction*> extras;
    for(QAction* a : menu->actions())
        if(!a->isSeparator() && !named.contains(a)) extras << a;
    relabel(menu->sortAction(), QObject::tr("&Classificar por"), true);
    relabel(terminal, QObject::tr("Abrir no &Terminal"), true);
    if(terminal) terminal->setVisible(terminalConfigured);
    relabel(menu->createAction(), QObject::tr("N&ovo"), true);
    relabel(menu->propertiesAction(), QObject::tr("Pro&priedades"), true);
    QAction* view = nullptr;
    const auto fillView = parts.fillViewMenu ? parts.fillViewMenu : hooks.fillViewMenu;
    if(fillView) {   // the View modes are listed when the submenu opens
        auto* sub = new QMenu(menu);
        sub->setObjectName(QStringLiteral("explorerViewMenu"));
        new LazyFill(sub, fillView);
        view = new QAction(QObject::tr("E&xibir"), menu); view->setObjectName(QStringLiteral("explorerModernView")); view->setMenu(sub);
    }
    decorate(view, "view-small-icons"); decorate(menu->sortAction(), "sort"); decorate(menu->createAction(), "new");
    decorate(menu->propertiesAction(), "properties", QKeySequence(Qt::ALT | Qt::Key_Enter)); decorate(terminal, "terminal");
    // the Lixeira keeps its own entry (libfm's "Esvaziar Lixeira", rewired by the app); the other libfm extras are behind "Mostrar mais opções"
    const bool trash = folder && folder.hasUriScheme("trash");
    QList<QAction*> trashRows;
    if(trash) for(QAction* a : extras) { a->setIcon(modernRowIcon(QStringLiteral("recycle-empty"))); trashRows << a; }
    QAction* more = showMoreRow(menu, hooks);
    useModernStyle(menu);
    QAction* undoRow = trash ? nullptr : ExplorerUndo::undoAction(menu, folder);   // measured: after the Sort/Group group, before Novo
    QAction* redoRow = trash ? nullptr : ExplorerUndo::redoAction(menu, folder);
    Rows rows;
    put(rows, "view", view); put(rows, "sort", menu->sortAction()); put(rows, "undo", undoRow); put(rows, "redo", redoRow);
    if(menu->createAction() && menu->createAction()->isEnabled()) put(rows, "create", menu->createAction());   // measured: not there on read-only media
    put(rows, "properties", menu->propertiesAction()); put(rows, "terminal", terminal); put(rows, "more", more);
    rows[QStringLiteral("extras")] = trashRows;
    arrange(menu, layoutOf(rows, Rules::rows(parts.place, Rules::Kind::Background, Rules::Look::Modern, parts.extended)));
    rewireLibfmRows(menu);
}

void styleFileMenuImpl(Fm::FileMenu* menu, const FileMenuParts& parts, bool terminalConfigured, const ModernListHooks& hooks, bool modern) {
    if(!menu || menu->property(modern ? "explorerModernListStyled" : "explorerClassicStyled").toBool()) return;
    menu->setProperty(modern ? "explorerModernListStyled" : "explorerClassicStyled", true);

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

    // libfm's archiver entries, recognised by their label (source or translated): moved to the "Extrair Tudo…" slot / Send to.
    const QSet<QString> extractToTexts = libfmTexts("Extract to..."), extractHereTexts = libfmTexts("Extract Here"), compressTexts = libfmTexts("Compress");
    QAction* extractTo = nullptr; QAction* extractHere = nullptr; QAction* compress = nullptr;
    for(QAction* a : menu->actions()) {
        if(a->isSeparator()) continue;
        if(!extractTo && extractToTexts.contains(a->text())) extractTo = a;
        else if(!extractHere && extractHereTexts.contains(a->text())) extractHere = a;
        else if(!compress && compressTexts.contains(a->text())) compress = a;
    }

    if(extractTo) extractTo->setObjectName(QStringLiteral("explorerLibfmExtractTo"));   // rewireLibfmRows() finds them by name (their text is changed below)
    if(extractHere) extractHere->setObjectName(QStringLiteral("explorerLibfmExtractHere"));
    if(compress) compress->setObjectName(QStringLiteral("explorerLibfmCompress"));

    // Everything libfm/View put in the menu that the classic layout does not name goes to the "extras" group.
    const QSet<QAction*> named{menu->openAction(), menu->openWithMenuAction(), menu->createAction(), menu->cutAction(), menu->copyAction(),
                               menu->pasteAction(), menu->deleteAction(), menu->unTrashAction(), menu->renameAction(), menu->propertiesAction(),
                               parts.newTab, parts.newWindow, parts.terminal, parts.openLocation, parts.targetLocation, extractTo, extractHere, compress};
    QList<QAction*> extras;
    for(QAction* a : menu->actions())
        if(!a->isSeparator() && !named.contains(a)) extras << a;

    Rules::Facts facts;
    facts.trash = trash;
    facts.archive = extractTo || extractHere;
    const Fm::MimeType* known = nullptr;   // a selection of one type is looked at once
    for(const auto& f : files) {
        if(f->isDir()) { ++facts.folders; continue; }
        ++facts.files;
        const auto& mt = f->mimeType();
        if(known && mt.get() == known) continue;
        const QString name = mt ? QString::fromUtf8(mt->name()) : QString();
        if(!facts.mimes.contains(name)) facts.mimes << name;
        known = mt.get();
    }
    if(files.size() == 1) {
        facts.link = files.front()->isSymlink();
        facts.runnable = files.front()->mode() & (S_IXUSR | S_IXGRP | S_IXOTH);
        // libfm lists every program of the type in "Abrir com ▸", then its own "other applications" row: nothing before it = no program opens the file
        const QMenu* with = menu->openWithMenuAction() ? menu->openWithMenuAction()->menu() : nullptr;
        facts.associated = !with || with->actions().isEmpty() || !(with->actions().first()->isSeparator() || with->actions().first() == menu->openWithAction());
    }
    const Rules::Kind kind = Rules::kindOf(facts);
    const bool pictures = kind == Rules::Kind::Picture || kind == Rules::Kind::Pictures;

    // Labels: Windows pt-BR wording, mnemonics chosen so the common ones are unique.
    if(auto* open = menu->openAction()) {
        // no program for this type: "Abrir com" is the default row and opens the chooser, which is what a double click does
        menu->setProperty("explorerOpensChooser", kind == Rules::Kind::Unassociated);
        relabel(open, kind == Rules::Kind::Unassociated ? QObject::tr("Abrir co&m") : QObject::tr("&Abrir"));
        if(QAction* main = trash ? menu->propertiesAction() : open; main && !modern) {   // the classic menu bolds what a double click does (in the Recycle Bin: Properties)
            QFont bold = main->font();
            bold.setBold(true);
            main->setFont(bold);
        }
    }
    relabel(menu->openWithMenuAction(), QObject::tr("Abrir co&m"));
    relabel(parts.newTab, QObject::tr("Abrir em nova &guia"));
    relabel(parts.newWindow, QObject::tr("Abrir em nova &janela"));
    relabel(parts.terminal, QObject::tr("Abrir no &Terminal"), true);
    if(parts.terminal) parts.terminal->setVisible(terminalConfigured);
    relabel(extractTo, QObject::tr("Extrair T&udo…"));
    relabel(extractHere, QObject::tr("Extrair a&qui"));
    relabel(menu->cutAction(), QObject::tr("R&ecortar"));
    relabel(menu->copyAction(), QObject::tr("Cop&iar"));
    relabel(menu->pasteAction(), QObject::tr("Co&lar"));
    relabel(menu->deleteAction(), QObject::tr("E&xcluir"));
    relabel(menu->unTrashAction(), QObject::tr("&Restaurar"));
    relabel(menu->renameAction(), QObject::tr("Re&nomear"));
    relabel(menu->propertiesAction(), QObject::tr("Pro&priedades"));
    relabel(menu->createAction(), QObject::tr("N&ovo"));
    if(!modern) {
        const QSet<QString> trustOne = libfmTexts("Trust this executable"), trustMany = libfmTexts("Trust selected executables");
        for(QAction* a : extras) {
            a->setIcon(QIcon());
            if(trustOne.contains(a->text())) a->setText(QObject::tr("Confiar neste executável"));
            else if(trustMany.contains(a->text())) a->setText(QObject::tr("Confiar nos executáveis selecionados"));
        }
    }

    // New entries, each bound to a real operation. Folders inside a mixed selection act on the folders only (reference: multi.png).
    QAction* newWindow = parts.newWindow;
    QAction* terminal = parts.terminal;
    if(mixed && !trash) {
        newWindow = makeAction(menu, QObject::tr("Abrir em nova &janela"), [dirs] {
            if(auto* app = qobject_cast<Application*>(QCoreApplication::instance())) app->openFolders(dirs);
        });
        newWindow->setObjectName(QStringLiteral("explorerClassicNewWindow"));
        if(terminalConfigured) {
            terminal = makeAction(menu, QObject::tr("Abrir no &Terminal"), [dirs] {
                if(auto* app = qobject_cast<Application*>(QCoreApplication::instance()))
                    for(const auto& d : dirs) app->openFolderInTerminal(d->path());
            });
            // D6: the Terminal is the one icon the classic menu keeps; it takes the clean `terminal` art when that set is active.
            {
                const QIcon art = ExplorerCleanIcon::cleanArt(QStringLiteral("terminal"));
                terminal->setIcon(art.isNull() ? QIcon::fromTheme(QStringLiteral("utilities-terminal")) : art);
            }
            terminal->setObjectName(QStringLiteral("explorerClassicTerminal"));
        }
    }
    QAction* pin = parts.pin;
    if(!pin && !dirs.empty() && !trash && (allDirs || mixed)) {
        const Fm::FilePath first = dirs.front()->path();
        const bool pinned = pinnedIn(*Fm::Bookmarks::globalInstance(), first) || ExplorerLibraries::isMovedHere(nativePath(first));
        pin = makeAction(menu, pinned && dirs.size() == 1 ? QObject::tr("De&safixar do Acesso rápido") : QObject::tr("&Fixar no Acesso rápido"), [dirs] {
            auto bookmarks = Fm::Bookmarks::globalInstance();
            for(const auto& f : dirs) {
                const auto& path = f->path();
                std::vector<std::shared_ptr<const Fm::BookmarkItem>> existing;   // every duplicate goes, not just the last one
                for(const auto& item : bookmarks->items()) if(item->path() == path) existing.push_back(item);
                const bool library = ExplorerLibraries::unpinMovedHere(nativePath(path));
                if(!existing.empty()) for(const auto& item : existing) bookmarks->remove(item);
                else if(!library && !ExplorerLibraries::showMovedHere(nativePath(path))) bookmarks->insert(path, QString::fromUtf8(path.baseName().get()).replace(QLatin1Char('\n'), QLatin1Char(' ')), -1);
            }
            // libfm-qt writes the file from a 0 ms timer and reloads it from a GFileMonitor callback: a file event of an earlier write
            // that arrives between this edit and its deferred save reloads the stale file and silently undoes the edit (proved by logging
            // Bookmarks::changed). Save synchronously so memory and file agree before any pending event is processed.
            QMetaObject::invokeMethod(bookmarks.get(), "save", Qt::DirectConnection);
        });
        pin->setObjectName(QStringLiteral("explorerClassicPin"));
    }
    // "Editar no Bloco de Notas" -> the default text editor, only when one is really configured (reference: txt, jpg, mp3, multi; not zip). The
    // Windows offers it on a photo too; here it is shown only on text files unless the user switched the entry's option off (editorFitsFiles).
    QAction* editor = nullptr;
    if(!trash && !plainFiles.empty() && !defaultTextEditorName().isEmpty() && editorFitsFiles(plainFiles)) {
        QStringList paths;
        for(const auto& f : plainFiles) paths << nativePath(f->path());
        editor = makeAction(menu, QObject::tr("Editar no e&ditor de texto"), [paths] { launchInTextEditor(paths); });
        editor->setIcon(QIcon::fromTheme(QStringLiteral("accessories-text-editor")));
        editor->setObjectName(QStringLiteral("explorerClassicEditor"));
        editor->setToolTip(QObject::tr("Abre no editor de texto padrão: %1").arg(defaultTextEditorName()));
    }
    QAction* copyPath = nullptr;
    if(!trash && allNative) {
        copyPath = makeAction(menu, QObject::tr("Copiar como &caminho"), [files] {
            QStringList paths;
            for(const auto& f : files) paths << nativePath(f->path());
            QApplication::clipboard()->setText(windowsQuotedPaths(paths), QClipboard::Clipboard);
        });
        copyPath->setObjectName(QStringLiteral("explorerClassicCopyPath"));
    }
    QAction* sendTo = nullptr;
    bool compressMoved = false;
    if(!trash && allNative) {
        // Lazy in both layouts: the rows (a statfs() of every mount, a network share is a round trip on the GUI thread) are made when the
        // submenu opens. The classic menu keeps its rule (entry only with a destination): when the cheap check finds none, build it now.
        QMenu* sub = buildSendTo(menu, files, &compressMoved, true);
        if(!sub && !modern) sub = buildSendTo(menu, files, &compressMoved, false);
        if(sub) {
            sendTo = new QAction(QObject::tr("En&viar para"), menu);
            sendTo->setObjectName(QStringLiteral("explorerClassicSendTo"));
            sendTo->setMenu(sub);
            // Qt places a submenu from its rows BEFORE the submenu's own aboutToShow: fill it when its row is highlighted (mouse or keys), so the
            // measured placement (box top 3 px above the row, MnemonicReveal) sees the same rows as when they were built with the menu.
            QObject::connect(sendTo, &QAction::hovered, sub, [sub] { fillLazyMenus(sub); });
        }
    }
    if(compress && !compressMoved && ExplorerZip::archiverCanCreate()) extras << compress;   // no Send to (not local): libfm's own entry, if the archiver is installed
    else if(compress) compress->setVisible(false);       // lives in Send to > Compressed folder now
    QAction* shortcut = nullptr;
    if(!trash && allNative) {
        const bool here = parts.place != Rules::Place::Home;   // a tile or a recent file of Home is not in a folder the user is looking at
        shortcut = makeAction(menu, QObject::tr("Criar atal&ho"), [files, menu, here] {
            if(here && shortcutFitsBeside(files)) createShortcuts(menu->parentWidget(), files);
            else offerShortcutOnDesktop(menu->parentWidget(), files);
        });
        shortcut->setObjectName(QStringLiteral("explorerClassicShortcut"));
    }

    // "Adicionar aos Favoritos": the Favorites list of the Home page (files only, as on Windows)
    QAction* favorite = parts.favorite;
    if(!favorite && !trash && allNative && dirs.empty()) {
        QStringList uris;
        for(const auto& f : files) uris << QString::fromUtf8(f->path().uri().get());
        const auto* store = ExplorerHomeStore::instance();
        const bool all = std::all_of(uris.begin(), uris.end(), [store](const QString& u) { return store->isFavorite(u); });
        favorite = makeAction(menu, all ? QObject::tr("Remover dos &Favoritos") : QObject::tr("Adicionar aos &Favoritos"), [uris, all] {
            for(const QString& u : uris) { if(all) ExplorerHomeStore::instance()->removeFavorite(u); else ExplorerHomeStore::instance()->addFavorite(u); }
        });
        favorite->setObjectName(QStringLiteral("explorerFavorite"));
    }

    Rows rows;
    const auto row = [&](const char* id, const char* name, bool on, const std::function<void()>& fn, const QString& label) {
        if(!on || !fn) return;
        QAction* a = makeAction(menu, label, fn);
        a->setObjectName(QString::fromLatin1(name));
        put(rows, id, a);
    };
    if(pictures) {   // the three image rows exist only where the operation does
        QList<QByteArray> mimes;
        for(const auto& file : files) if(file->mimeType() && !file->isSymlink()) mimes << QByteArray(file->mimeType()->name());
        const bool rotatable = ExplorerImageRotate::anySupported(mimes);
        const bool wallpaper = files.size() == 1 && allNative && ExplorerWallpaper::mimeSupported(facts.mimes.first().toUtf8()) && ExplorerWallpaper::capabilityCached().available;
        row("wallpaper", "explorerModernWallpaper", wallpaper, hooks.setAsBackground, QObject::tr("Definir como fundo da área de trabalho"));
        row("rotateRight", "explorerModernRotateRight", rotatable, hooks.rotateRight, QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Girar para a direita"));
        row("rotateLeft", "explorerModernRotateLeft", rotatable, hooks.rotateLeft, QCoreApplication::translate("PCManFM::ExplorerCommandBar", "Girar para a esquerda"));
    }
    const QPointer<QWidget> owner(menu->parentWidget());
    if(kind == Rules::Kind::DiskImage && allNative) {
        const QString image = nativePath(files.front()->path());
        row("mount", "explorerMountImage", ExplorerFileActions::canMountImages(), [image, owner] { ExplorerFileActions::mountImage(owner, image); }, QObject::tr("&Montar"));
    }
    if(kind == Rules::Kind::Font && allNative) {
        const Fm::FilePath font = files.front()->path();
        row("installFont", "explorerInstallFont", ExplorerFileActions::canInstallFont(font), [font, owner] { ExplorerFileActions::installFont(owner, font); }, QObject::tr("&Instalar"));
    }
    put(rows, "open", menu->openAction()); put(rows, "openWithDefault", menu->openAction()); put(rows, "openWith", menu->openWithMenuAction());
    put(rows, "location", parts.openLocation); if(!parts.openLocation) put(rows, "targetLocation", parts.targetLocation);
    put(rows, "remove", parts.remove); put(rows, "newTab", parts.newTab); put(rows, "newWindow", newWindow); put(rows, "pin", pin); put(rows, "editor", editor); put(rows, "terminal", terminal);
    put(rows, "favorite", favorite); put(rows, "extractTo", extractTo); put(rows, "extractHere", extractHere); put(rows, "copyPath", copyPath);
    put(rows, "create", menu->createAction()); put(rows, "paste", menu->pasteAction());
    QAction* cut = menu->cutAction();
    if(!cut && trash && menu->deleteAction()) cut = makeAction(menu, QObject::tr("R&ecortar"), [files] { Fm::cutFilesToClipboard(files.paths()); });   // libfm has no Cut in the Recycle Bin
    // measured on read-only media: what cannot be done to the item is not in the menu, never grey
    for(const auto& [id, a] : {std::pair{"cut", cut}, {"copy", menu->copyAction()}, {"delete", menu->deleteAction()}, {"rename", menu->renameAction()}}) if(a && a->isEnabled()) put(rows, id, a);
    put(rows, "restore", menu->unTrashAction()); put(rows, "shortcut", shortcut);
    put(rows, "properties", menu->propertiesAction());
    const Rules::Place place = trash ? Rules::Place::Trash : parts.place;
    const auto& rule = Rules::rows(place, kind, modern ? Rules::Look::Modern : Rules::Look::Classic, parts.extended);

    if(modern) {   // the Windows 11 list (Windows' "Compartilhar com ▸" is offered for files only; its real destinations here are the "Enviar para ▸" ones)
        put(rows, "sendTo", sendTo);
        if(allNative && !files.empty()) if(QAction* c = compressRow(menu, files, hooks)) put(rows, "compress", c);
        put(rows, "more", showMoreRow(menu, hooks));
        if(kind == Rules::Kind::Unassociated) rows.remove(QStringLiteral("open"));   // one action, one look
        else rows.remove(QStringLiteral("openWithDefault"));
        decorateModernRows(rows, files.size() == 1);
        arrange(menu, layoutOf(rows, rule));
        useModernStyle(menu);
        rewireLibfmRows(menu);
        return;
    }
    if(QAction* paste = menu->pasteAction(); paste && paste->isVisible() && !trash) paste->setVisible(clipboardHasFiles());   // measured: not there with nothing to paste
    put(rows, "sendTo", sendTo);
    rows[QStringLiteral("extras")] = extras;
    arrange(menu, layoutOf(rows, rule));
    // User customisation (order + custom entries); standard entries stay. Before the style so custom submenus are adopted too.
    // (the engine only places entries that are in the menu: a row the table leaves out does not come back through the user's order)
    const QHash<QString, QAction*> ids = {{QStringLiteral("open"), menu->openAction()}, {QStringLiteral("openNewTab"), parts.newTab}, {QStringLiteral("openNewWindow"), newWindow},
                             {QStringLiteral("pin"), pin}, {QStringLiteral("editor"), editor}, {QStringLiteral("terminal"), terminal},
                             {QStringLiteral("openWith"), menu->openWithMenuAction()}, {QStringLiteral("extractTo"), extractTo},
                             {QStringLiteral("extractHere"), extractHere}, {QStringLiteral("copyPath"), copyPath}, {QStringLiteral("sendTo"), sendTo},
                             {QStringLiteral("create"), menu->createAction()}, {QStringLiteral("cut"), menu->cutAction()}, {QStringLiteral("copy"), menu->copyAction()},
                             {QStringLiteral("paste"), menu->pasteAction()}, {QStringLiteral("unTrash"), menu->unTrashAction()}, {QStringLiteral("shortcut"), shortcut},
                             {QStringLiteral("delete"), menu->deleteAction()}, {QStringLiteral("rename"), menu->renameAction()},
                             {QStringLiteral("properties"), menu->propertiesAction()}};
    // The rows the customisation has no name for (favourites, picture rows, mount, install, target) stay beside the entry they followed; the system's
    // own extra rows keep going to the user's "Outros itens do sistema" slot.
    QHash<QString, QAction*> handled = ids;
    for(qsizetype i = 0; i < extras.size(); ++i) handled.insert(QStringLiteral("extra/%1").arg(i), extras.at(i));
    withForeignRowsKept(menu, handled, EMC::Surface::Item, [&] { customizeFileMenu(menu, ids, true); });
    applyStyle(menu);   // last: the submenus (Open with, Send to, New) exist now and get the same style
    rewireLibfmRows(menu);
}

void styleClassicFileMenu(Fm::FileMenu* menu, const FileMenuParts& parts, bool terminalConfigured, const ModernListHooks& hooks) {
    styleFileMenuImpl(menu, parts, terminalConfigured, hooks, false);
}

void styleClassicFolderMenu(Fm::FolderMenu* menu, const FolderMenuParts& parts, bool terminalConfigured, const Fm::FilePath& folder) {
    if(!menu || menu->property("explorerClassicStyled").toBool()) return;
    menu->setProperty("explorerClassicStyled", true);
    QAction* terminal = parts.terminal;
    const QSet<QAction*> named{menu->createAction(), menu->pasteAction(), menu->selectAllAction(), menu->sortAction(), menu->showHiddenAction(),
                               menu->propertiesAction(), terminal};
    QList<QAction*> extras;
    for(QAction* a : menu->actions())
        if(!a->isSeparator() && !named.contains(a)) extras << a;
    relabel(menu->sortAction(), QObject::tr("&Classificar por"));
    relabel(menu->showHiddenAction(), QObject::tr("Mostrar arq&uivos ocultos"));
    relabel(menu->selectAllAction(), QObject::tr("&Selecionar tudo"));
    relabel(menu->pasteAction(), QObject::tr("Co&lar"));
    relabel(terminal, QObject::tr("Abrir no &Terminal"), true);
    if(terminal) terminal->setVisible(terminalConfigured);
    relabel(menu->createAction(), QObject::tr("N&ovo"));
    relabel(menu->propertiesAction(), QObject::tr("Pro&priedades"));
    for(QAction* a : extras) a->setIcon(a->objectName() == QLatin1String("explorerEmptyTrash") ? modernRowIcon(QStringLiteral("recycle-empty")) : QIcon());   // measured: with the Terminal, the one picture

    // View ▸ (real View modes) and Refresh: new entries bound to the existing window actions.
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
        refresh = makeAction(menu, QObject::tr("&Atualizar"), parts.refresh);
        refresh->setObjectName(QStringLiteral("explorerClassicRefresh"));
    }
    QAction* paste = menu->pasteAction();
    if(!menu->pasteAction()) {   // libfm makes none in the Recycle Bin / in results: Windows shows it there, grey
        paste = makeAction(menu, QObject::tr("Co&lar"), [] {});
        paste->setEnabled(false);
    }
    else paste->setEnabled(parts.place == Rules::Place::Folder && paste->isEnabled() && clipboardHasFiles());   // measured: always there, grey with nothing to paste
    Rows rows;
    put(rows, "view", view); put(rows, "sort", menu->sortAction()); put(rows, "refresh", refresh); put(rows, "paste", paste);
    put(rows, "undo", ExplorerUndo::undoAction(menu, folder)); put(rows, "redo", ExplorerUndo::redoAction(menu, folder)); put(rows, "terminal", terminal);
    put(rows, "selectAll", menu->selectAllAction()); put(rows, "showHidden", menu->showHiddenAction());
    if(menu->createAction() && menu->createAction()->isEnabled()) put(rows, "create", menu->createAction());   // measured: not there on read-only media
    put(rows, "properties", menu->propertiesAction());
    rows[QStringLiteral("extras")] = extras;
    arrange(menu, layoutOf(rows, Rules::rows(parts.place, Rules::Kind::Background, Rules::Look::Classic, parts.extended)));
    customizeFolderMenu(menu, {{QStringLiteral("view"), view}, {QStringLiteral("sort"), menu->sortAction()}, {QStringLiteral("refresh"), refresh},
                               {QStringLiteral("paste"), menu->pasteAction()}, {QStringLiteral("terminal"), terminal},
                               {QStringLiteral("selectAll"), menu->selectAllAction()}, {QStringLiteral("showHidden"), menu->showHiddenAction()},
                               {QStringLiteral("create"), menu->createAction()}, {QStringLiteral("properties"), menu->propertiesAction()}}, folder, true);
    applyStyle(menu);
    rewireLibfmRows(menu);
}

void relabelFolderMenu(Fm::FolderMenu* menu) {
    if(!menu) return;
    const auto text = [](QAction* a, const QString& label) { if(a) a->setText(label); };   // the icon (paste, select all) stays
    text(menu->createAction(), QObject::tr("N&ovo"));
    text(menu->pasteAction(), QObject::tr("Co&lar"));
    text(menu->selectAllAction(), QObject::tr("&Selecionar tudo"));
    text(menu->sortAction(), QObject::tr("&Classificar por"));
    text(menu->showHiddenAction(), QObject::tr("Mostrar arq&uivos ocultos"));
    text(menu->propertiesAction(), QObject::tr("Pro&priedades"));
    // the sort submenu: libfm label -> Windows label (marked for lupdate; the app string is translated when it is used)
    struct Item { const char* libfm; const char* app; };
    static const Item items[] = {
        {"By File Name", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Nome")},
        {"By Modification Time", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Data de modificação")},
        {"By Creation Time", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Data de criação")},
        {"By Deletion Time", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Data de exclusão")},
        {"By File Size", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Tamanho")},
        {"By File Type", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Tipo")},
        {"By File Owner", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Proprietário")},
        {"By File Group", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Grupo")},
        {"Ascending", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Crescente")},
        {"Descending", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Decrescente")},
        {"Folder First", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Pastas primeiro")},
        {"Hidden Last", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Ocultos por último")},
        {"Case Sensitive", QT_TRANSLATE_NOOP("PCManFM::ExplorerContextMenu", "Diferenciar maiúsculas e minúsculas")},
    };
    QMenu* sort = menu->sortAction() ? menu->sortAction()->menu() : nullptr;
    if(!sort) return;
    for(QAction* a : sort->actions()) {
        if(a->isSeparator() || a->menu()) continue;
        for(const Item& item : items) {
            if(a->text() == QLatin1String(item.libfm) || a->text() == QCoreApplication::translate("Fm::FolderMenu", item.libfm)) {
                a->setText(QCoreApplication::translate("PCManFM::ExplorerContextMenu", item.app));
                break;
            }
        }
    }
}

namespace {
// A configured order or a custom entry may land after the bridge: "Mostrar mais opções" is always the last row, in a group of its own.
void keepShowMoreLast(QMenu* menu) {
    QAction* more = menu->findChild<QAction*>(QStringLiteral("explorerShowMoreOptions"), Qt::FindDirectChildrenOnly);
    if(!more || !menu->actions().contains(more)) return;
    const QList<QAction*> acts = menu->actions();
    if(acts.size() >= 2 && acts.last() == more && acts.at(acts.size() - 2)->isSeparator()) return;
    menu->removeAction(more);
    while(!menu->actions().isEmpty() && menu->actions().last()->isSeparator()) menu->removeAction(menu->actions().last());
    menu->addSeparator();
    menu->addAction(more);
}
}  // namespace

void customizeComputerMenu(QMenu* menu, const QString& driveName, const QString& driveUri, bool drive) {
    QList<std::pair<QString, QString>> drives;
    if(drive) drives.append({driveName, driveUri});
    customizeComputerMenu(menu, drives, classicEnabled());
}

void customizeComputerMenu(QMenu* menu, const QList<std::pair<QString, QString>>& drives, bool classic) {
    if(!menu || menu->property("explorerCustomized").toBool()) return;
    menu->setProperty("explorerCustomized", true);
    static const QHash<QString, QString> names = {
        {QStringLiteral("explorerComputerOpen"), QStringLiteral("open")}, {QStringLiteral("explorerComputerNewTab"), QStringLiteral("openNewTab")},
        {QStringLiteral("explorerComputerNewWindow"), QStringLiteral("openNewWindow")}, {QStringLiteral("explorerComputerPin"), QStringLiteral("pin")},
        {QStringLiteral("explorerComputerEject"), QStringLiteral("eject")}, {QStringLiteral("explorerComputerProperties"), QStringLiteral("properties")},
        {QStringLiteral("explorerComputerTerminal"), QStringLiteral("terminal")}, {QStringLiteral("explorerComputerCopy"), QStringLiteral("copy")},
        {QStringLiteral("explorerComputerShortcut"), QStringLiteral("shortcut")}, {QStringLiteral("explorerComputerRename"), QStringLiteral("rename")},
        {QStringLiteral("explorerComputerView"), QStringLiteral("view")}, {QStringLiteral("explorerComputerSort"), QStringLiteral("sort")},
        {QStringLiteral("explorerComputerGroup"), QStringLiteral("group")}, {QStringLiteral("explorerComputerRefresh"), QStringLiteral("refresh")},
        {QStringLiteral("explorerComputerPaste"), QStringLiteral("paste")}, {QStringLiteral("explorerComputerAddNetwork"), QStringLiteral("addNetwork")}};
    QHash<QString, QAction*> actions;
    for(QAction* a : menu->actions()) {
        const QString key = a->menu() ? a->menu()->objectName() : a->objectName();
        if(names.contains(key)) actions.insert(names.value(key), a);
    }
    EMC::Context ctx;
    ctx.surface = drives.isEmpty() ? EMC::Surface::Background : EMC::Surface::Item;
    for(const auto& [name, uri] : drives) {
        EMC::Item it;
        it.type = EMC::TargetType::Drive;
        it.name = name;
        it.url = uri;
        it.path = uri.startsWith(QLatin1String("file:")) ? QUrl(uri).toLocalFile() : QString();
        it.mimes << QStringLiteral("inode/directory");
        ctx.items.push_back(it);
    }
    if(drives.isEmpty()) {
        EMC::Item it;
        it.type = EMC::TargetType::Background;
        it.name = QObject::tr("Este Computador");
        it.url = QStringLiteral("computer:///");
        ctx.items.push_back(it);
    }
    ctx.folder = ctx.items.first().path;
    // the rows the engine does not know ("Formatar", "Mostrar mais opções") stay beside the standard entry they followed
    withForeignRowsKept(menu, actions, ctx.surface, [&] { customizeMenu(menu, actions, ctx, classic); });
    keepShowMoreLast(menu);
}

void customizeModernFileMenu(Fm::FileMenu* menu, const FileMenuParts& parts) {
    if(!menu || menu->property("explorerCustomized").toBool()) return;
    menu->setProperty("explorerCustomized", true);
    if(!EMC::changesMenu(ExplorerMenuStore::current(), EMC::Surface::Item)) { ++stats().menusSkipped; return; }   // the factory configuration: the list stays as built (no tables to make)
    const QHash<QString, QAction*> modernIds{{QStringLiteral("open"), menu->openAction()}, {QStringLiteral("openNewTab"), parts.newTab}, {QStringLiteral("openNewWindow"), parts.newWindow},
                             {QStringLiteral("terminal"), parts.terminal}, {QStringLiteral("openWith"), menu->openWithMenuAction()},
                             {QStringLiteral("create"), menu->createAction()}, {QStringLiteral("cut"), menu->cutAction()}, {QStringLiteral("copy"), menu->copyAction()},
                             {QStringLiteral("paste"), menu->pasteAction()}, {QStringLiteral("unTrash"), menu->unTrashAction()}, {QStringLiteral("delete"), menu->deleteAction()},
                             {QStringLiteral("rename"), menu->renameAction()}, {QStringLiteral("properties"), menu->propertiesAction()}};
    withForeignRowsKept(menu, modernIds, EMC::Surface::Item, [&] { customizeFileMenu(menu, modernIds, false); });   // one table of the standard entries, not two
    keepShowMoreLast(menu);
    rewireLibfmRows(menu);   // the engine took the rows out and put them back
}

void customizeModernFolderMenu(Fm::FolderMenu* menu, const FolderMenuParts& parts, const Fm::FilePath& folder) {
    if(!menu || menu->property("explorerCustomized").toBool()) return;
    menu->setProperty("explorerCustomized", true);
    if(!EMC::changesMenu(ExplorerMenuStore::current(), EMC::Surface::Background)) { ++stats().menusSkipped; return; }
    const QHash<QString, QAction*> modernIds{{QStringLiteral("sort"), menu->sortAction()}, {QStringLiteral("paste"), menu->pasteAction()}, {QStringLiteral("terminal"), parts.terminal},
                               {QStringLiteral("selectAll"), menu->selectAllAction()}, {QStringLiteral("showHidden"), menu->showHiddenAction()},
                               {QStringLiteral("create"), menu->createAction()}, {QStringLiteral("properties"), menu->propertiesAction()}};
    withForeignRowsKept(menu, modernIds, EMC::Surface::Background, [&] { customizeFolderMenu(menu, modernIds, folder, false); });
    keepShowMoreLast(menu);
    rewireLibfmRows(menu);
}

void arrangeByRule(QMenu* menu, const QHash<QString, QAction*>& actions, Rules::Place place, Rules::Kind kind, bool classic, bool extended) {
    Rows rows;
    for(auto it = actions.begin(); it != actions.end(); ++it) if(it.value()) rows[it.key()] << it.value();
    arrange(menu, layoutOf(rows, Rules::rows(place, kind, classic ? Rules::Look::Classic : Rules::Look::Modern, extended)));
}

CustomizationStats customizationStats() { return stats(); }
void resetCustomizationStats() { stats() = CustomizationStats(); }

void fillLazyMenus(QMenu* menu) {
    if(!menu) return;
    for(auto* fill : LazyFill::of(menu)) fill->run();
    for(QAction* a : menu->actions()) if(a->menu()) fillLazyMenus(a->menu());
}

int lazyMenusPending(QMenu* menu) {
    int n = 0;
    if(!menu) return n;
    n += LazyFill::pending(menu);
    for(QAction* a : menu->actions()) if(a->menu()) n += lazyMenusPending(a->menu());
    return n;
}

CostCounters costCounters() { return {g_iconMisses, g_editorLookups, ExplorerWallpaper::capabilityComputations(), g_mountScans}; }

}  // namespace ExplorerContextMenu
}  // namespace PCManFM
