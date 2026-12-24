// SPDX-License-Identifier: LGPL-2.1-or-later
// Copyright (C) 2026 Grekto
// (PCManFM-Qt's own file: its notice below is the GNU Lesser General Public License, 2.1 or any later version; the rest of the program is GPL-2.0-or-later)
/*
 * <one line to give the library's name and an idea of what it does.>
 * Copyright (C) 2014  <copyright holder> <email>
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 */

#include "launcher.h"
#include "explorerlegacymigration.h"
#include <QFileInfo>
#include <QFile>
#include <QPointer>
#include <QAction>
#include <libfm-qt6/filemenu.h>
#include <QMessageBox>
#include <QComboBox>
#include <QSignalBlocker>
#include <QEvent>
#include <algorithm>
#include <memory>
#include <atomic>
#include <QUrl>
#include <libfm-qt6/appchoosercombobox.h>
#include <libfm-qt6/pathedit.h>
#include <QLineEdit>
#include <QMetaObject>
#include <strings.h>
#include <QStringList>
#include <dlfcn.h>
#include "mainwindow.h"
#include "explorerwindowshape.h"
#include "application.h"
#include "explorerchooser.h"
#include "explorerfileprompts.h"
#include "explorerhomestore.h"
#include "explorerhomepage.h"
#include "explorerterminal.h"
#include <QCoreApplication>
#include <libfm-qt6/core/filepath.h>
#include <libfm-qt6/core/iconinfo.h>
#include <QMenu>
#include <QSet>

namespace PCManFM {

Launcher::Launcher(PCManFM::MainWindow* mainWindow):
    Fm::FileLauncher(),
    mainWindow_(mainWindow),
    openInNewTab_(false),
    openWithDefaultFileManager_(false) {

    // p13: libfm asks askExecFile() for every executable that is not trusted; the Quick Exec choice is applied there (it needs to tell a
    // script, which runs in the terminal, from a program)
    setQuickExec(false);
}

Fm::BasicFileLauncher::ExecAction Launcher::askExecFile(const Fm::FileInfoPtr& file) {
    auto* app = static_cast<Application*>(qApp);
    const bool quick = app && app->settings().quickExec();
    const Fm::CStrPtr local = file ? file->path().localPath() : Fm::CStrPtr();
    if(!file || !local) return quick ? ExecAction::DIRECT_EXEC : Fm::FileLauncher::askExecFile(file);
    const QString fileName = QFile::decodeName(local.get());
    QStringList argv;
    QString dir = QFileInfo(fileName).absolutePath();
    if(file->isDesktopEntry()) {
        // only an entry that asks for a terminal is taken over; the others keep libfm's launch (and its box)
        GKeyFile* kf = g_key_file_new();
        const bool loaded = g_key_file_load_from_file(kf, local.get(), G_KEY_FILE_NONE, nullptr);
        // A "Link" entry (the shortcut of a disk) only names a place: opening it runs nothing, so there is nothing to ask, executable or
        // not. (Whatever that place turns out to be is judged on its own.)
        Fm::CStrPtr type{loaded ? g_key_file_get_string(kf, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_TYPE, nullptr) : nullptr};
        if(g_strcmp0(type.get(), G_KEY_FILE_DESKTOP_TYPE_LINK) == 0 && file->isShortcut()) {   // with a place to go to
            g_key_file_free(kf);
            return ExecAction::DIRECT_EXEC;
        }
        const bool terminal = loaded && g_key_file_get_boolean(kf, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_TERMINAL, nullptr);
        if(terminal) {
            Fm::CStrPtr exec{g_key_file_get_string(kf, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_EXEC, nullptr)};
            Fm::CStrPtr name{g_key_file_get_locale_string(kf, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_NAME, nullptr, nullptr)};
            Fm::CStrPtr path{g_key_file_get_string(kf, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_PATH, nullptr)};
            argv = explorerDesktopEntryArgv(QString::fromUtf8(exec ? exec.get() : ""), QString::fromUtf8(name ? name.get() : ""), fileName);
            if(path && path.get()[0] == '/') dir = QFile::decodeName(path.get());
        }
        g_key_file_free(kf);
        if(!terminal) return quick ? ExecAction::DIRECT_EXEC : Fm::FileLauncher::askExecFile(file);
        const ExecAction act = quick ? ExecAction::DIRECT_EXEC : Fm::FileLauncher::askExecFile(file);
        if(act != ExecAction::DIRECT_EXEC && act != ExecAction::EXEC_IN_TERMINAL) return act;
        if(argv.isEmpty()) return act;   // no Exec line: libfm reports it
    }
    else {
        const bool script = file->isText();   // libfm calls a text file executable only with the exec bit AND a "#!" line
        const ExecAction act = quick ? (script ? ExecAction::EXEC_IN_TERMINAL : ExecAction::DIRECT_EXEC) : Fm::FileLauncher::askExecFile(file);
        if(act == ExecAction::DIRECT_EXEC && !script) return act;   // a program: directly, as before
        if(act != ExecAction::DIRECT_EXEC && act != ExecAction::EXEC_IN_TERMINAL) return act;
        argv << fileName;   // the file itself, never through a shell
    }
    QString error;
    if(!explorerRunInTerminal(argv, dir, app ? app->settings().terminal() : QString(), &error)) {
        if(error.isEmpty()) {   // the message of "Open in Terminal" (same catalogue entry)
            error = QCoreApplication::translate("PCManFM::Application",
                                                "No terminal emulator was found on this computer. Install one, or set the terminal command in Preferences (Advanced).");
        }
        Fm::GErrorPtr err{G_IO_ERROR, G_IO_ERROR_FAILED, error};
        showError(nullptr, err, file->path(), file);
    }
    return ExecAction::CANCEL;   // started here: libfm does nothing more
}

Launcher::~Launcher() = default;

namespace {
int appChooserOverride = -1;
std::atomic<int> appChooserProbeCount{0};
std::atomic<int> pathEditForwardedCount{0};
std::atomic<int> pathEditBlockedCount{0};

// Path of the helper the *loaded* libmenu-cache will exec: it is a string compiled into the
// library ("/usr/lib/menu-cache/menu-cached" for the sysroot build), so read it from the binary.
QString readMenuCachedPathOfLoadedLibrary() {
    void* sym = dlsym(RTLD_DEFAULT, "menu_cache_lookup");
    Dl_info info;
    if(!sym || !dladdr(sym, &info) || !info.dli_fname) {
        return QString();
    }
    QFile lib(QString::fromLocal8Bit(info.dli_fname));
    if(!lib.open(QIODevice::ReadOnly)) {
        return QString();
    }
    const QByteArray data = lib.readAll();
    const QByteArray tail("/menu-cached");
    int idx = 0;
    while((idx = data.indexOf(tail, idx)) >= 0) {
        const int start = data.lastIndexOf('\0', idx) + 1;
        const int end = data.indexOf('\0', idx);
        const QByteArray candidate = data.mid(start, end < 0 ? -1 : end - start);
        if(candidate.startsWith('/') && candidate.endsWith(tail)) {
            return QString::fromLocal8Bit(candidate);
        }
        idx += tail.size();
    }
    return QString();
}

// The lookup reads the whole library: do it once (the loaded library cannot change).
QString menuCachedPathOfLoadedLibrary() {
    static const QString cached = readMenuCachedPathOfLoadedLibrary();
    return cached;
}

// D-02 (all entry points): Fm::AppChooserComboBox (Properties -> "Open with" -> "Customize")
// builds an AppChooserDialog -> AppMenuView -> menu_cache_lookup(), which g_error()s (SIGTRAP)
// when the helper is missing. libfm-qt is not patched here: when the chooser is unavailable the
// combo's own handler is detached and replaced by one that never builds the dialog.
class AppChooserGuard : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::Polish) {
            if(auto* combo = qobject_cast<Fm::AppChooserComboBox*>(watched)) {
                guard(combo);
            }
        }
        // Review 3: every Fm::PathEdit (toolbar entry, the breadcrumb's inline editor); the
        // focus-in is a second chance before PathEdit::focusInEvent reloads its completer.
        if(event->type() == QEvent::Polish || event->type() == QEvent::FocusIn) {
            if(auto* edit = qobject_cast<Fm::PathEdit*>(watched)) {
                Launcher::guardPathEdit(edit);
            }
        }
        return false;
    }
    static void guard(Fm::AppChooserComboBox* combo) {
        if(Launcher::appChooserAvailable() || combo->property("explorerChooserGuarded").toBool()) {
            return;
        }
        combo->setProperty("explorerChooserGuarded", true);
        QObject::disconnect(combo, &QComboBox::currentIndexChanged, combo, nullptr);
        auto previous = std::make_shared<int>(combo->currentIndex());
        QObject::connect(combo, &QComboBox::currentIndexChanged, combo, [combo, previous](int index) {
            if(index < 0) {
                return;
            }
            if(index == combo->count() - 1) { // "Customize"
                {
                    QSignalBlocker blocker(combo);
                    combo->setCurrentIndex(*previous);
                }
                Launcher::showChooserUnavailableMessage(combo->window());
            }
            else {
                *previous = index;
            }
        });
    }
};
}

void Launcher::installAppChooserGuard(QObject* app) {
    app->installEventFilter(new AppChooserGuard(app));
}

QString Launcher::menuCachedHelperPath() {
    return menuCachedPathOfLoadedLibrary();
}

void Launcher::setAppChooserAvailableForTest(int state) {
    appChooserOverride = state;
}

bool Launcher::appChooserAvailable() {
    ++appChooserProbeCount;
    if(appChooserOverride >= 0) {
        return appChooserOverride == 1;
    }
    if(!dlsym(RTLD_DEFAULT, "menu_cache_lookup")) {
        return true; // libmenu-cache not in use: nothing can abort
    }
    const QString helper = menuCachedPathOfLoadedLibrary();
    if(!helper.isEmpty()) {
        return QFileInfo(helper).isExecutable();
    }
    static const QStringList candidates = {
        QStringLiteral("/usr/lib/menu-cache/menu-cached"),
        QStringLiteral("/usr/lib/x86_64-linux-gnu/menu-cache/menu-cached"),
        QStringLiteral("/usr/lib/aarch64-linux-gnu/menu-cache/menu-cached"),
        QStringLiteral("/usr/lib64/menu-cache/menu-cached"),
        QStringLiteral("/usr/libexec/menu-cache/menu-cached")};
    for(const QString& c : candidates) {
        if(QFileInfo(c).isExecutable()) {
            return true;
        }
    }
    return false;
}

void Launcher::showChooserUnavailableMessage(QWidget* parent, const QString& text) {
    auto* box = new QMessageBox(QMessageBox::Information, tr("Application chooser unavailable"),
                                !text.isEmpty() ? text
                                : tr("The application chooser is not available in this environment "
                                     "(the libmenu-cache helper \"menu-cached\" was not found)."),
                                QMessageBox::Ok, parent);
    box->setTextFormat(Qt::PlainText);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setObjectName(QStringLiteral("explorerChooserUnavailableMessage"));
    box->setWindowModality(Qt::NonModal);
    box->show();
}

namespace {

// Review 5: vfs-search.c decodes each root (g_uri_unescape_segment) and hands it to
// g_file_new_for_commandline_arg, so a root that decodes to another "search://..." is itself a
// search location whose roots are enumerated in turn. Analyse that chain recursively.
constexpr int kMaxSearchDepth = 4;

bool isSearchText(const QString& text) {
    int i = 0;
    while(i < text.size() && text.at(i).isSpace()) {
        ++i;
    }
    return text.mid(i, 7).compare(QLatin1String("search:"), Qt::CaseInsensitive) == 0;
}

// \a uri is a (decoded) search: URI. depth 0 is the outermost one.
bool searchUriReachesMenuCache(const QString& uri, int depth) {
    if(depth > kMaxSearchDepth) {
        // too deep to follow: fail closed, but only when menu-cache really is unusable
        return Launcher::menuCacheUnusable();
    }
    int start = 0;
    while(start < uri.size() && uri.at(start).isSpace()) {
        ++start;
    }
    QString rest = uri.mid(start + 7); // after "search:"
    if(rest.startsWith(QLatin1String("//"))) {
        rest.remove(0, 2);
    }
    const int query = rest.indexOf(QLatin1Char('?'));
    if(query >= 0) {
        rest.truncate(query);
    }
    const QStringList roots = rest.split(QLatin1Char(','));
    for(const QString& root : roots) {
        const QString decoded = QUrl::fromPercentEncoding(root.toUtf8());
        if(Launcher::isMenuCacheText(decoded)) {
            return true;
        }
        if(isSearchText(decoded) && searchUriReachesMenuCache(decoded, depth + 1)) {
            return true;
        }
    }
    return false;
}

} // namespace

bool Launcher::isMenuCachePath(const Fm::FilePath& path) {
    if(!path) {
        return false;
    }
    const auto scheme = path.uriScheme();
    if(!scheme) {
        return false;
    }
    if(strcasecmp(scheme.get(), "menu") == 0) {
        return true;
    }
    // search://<root>[,<root>...]?<options>: libfm's search job enumerates every root
    // (vfs-search.c: g_file_new_for_commandline_arg + g_file_enumerate_children), so a menu: root
    // makes the whole search location a menu-cache location, also through nested search:// roots.
    if(strcasecmp(scheme.get(), "search") == 0) {
        const auto uri = path.uri();
        if(!uri) {
            return false;
        }
        return searchUriReachesMenuCache(QString::fromUtf8(uri.get()), 0);
    }
    return false;
}

bool Launcher::isMenuCacheText(const QString& text) {
    int i = 0;
    while(i < text.size() && text.at(i).isSpace()) {
        ++i;
    }
    return text.mid(i, 5).compare(QLatin1String("menu:"), Qt::CaseInsensitive) == 0;
}

void Launcher::showMenuUnavailableMessage(QWidget* parent) {
    showChooserUnavailableMessage(parent,
        tr("The Applications view is not available in this environment "
           "(the libmenu-cache helper \"menu-cached\" was not found)."));
}

bool Launcher::forwardPathEditText(Fm::PathEdit* edit, const QString& text, const char* slot) {
    ++pathEditForwardedCount;
    const bool ok = QMetaObject::invokeMethod(edit, slot, Qt::DirectConnection, Q_ARG(QString, text));
    if(!ok) {
        qWarning("explorerqt: Fm::PathEdit slot \"%s(QString)\" not found: address completion is disabled "
                 "(libfm-qt changed the slot?)", slot);
    }
    return ok;
}

int Launcher::appChooserProbeCountForTest() { return appChooserProbeCount; }
int Launcher::pathEditForwardedCountForTest() { return pathEditForwardedCount; }
int Launcher::pathEditBlockedCountForTest() { return pathEditBlockedCount; }

void Launcher::guardPathEdit(Fm::PathEdit* edit) {
    if(!edit || edit->property("explorerMenuGuarded").toBool()) {
        return;
    }
    edit->setProperty("explorerMenuGuarded", true);
    // PathEdit::onTextChanged (private slot) is what starts the completer job. Take its place:
    // forward every text but the ones that would enumerate a menu: location.
    // (connected with a pointer-to-member, so a SIGNAL/SLOT-string disconnect cannot find it; drop
    // every textChanged -> edit connection, the edit has no other one.)
    QObject::disconnect(edit, &QLineEdit::textChanged, edit, nullptr);
    QObject::connect(edit, &QLineEdit::textChanged, edit, [edit](const QString& text) {
        // cheap textual test first: the probe (dlsym + stat, first call reads libmenu-cache) must
        // not run on every key of an ordinary address
        if(isMenuCacheText(text) && menuCacheUnusable()) {
            ++pathEditBlockedCount;
            return; // would reach menu_cache_lookup_sync (abort without menu-cached)
        }
        forwardPathEditText(edit, text); // failure is reported inside
    });
    // text already there (set before the guard existed): its prefix may be loaded on focus-in
    if(isMenuCacheText(edit->text()) && menuCacheUnusable()) {
        edit->clear();
    }
}

// NOTE: Fm::FileLauncher::launchPaths is NOT virtual, so this only protects calls made through a
// Launcher object (every pcmanfm caller does; none uses a bare Fm::FileLauncher::launchPaths: see
// docs). libfm-qt's own views call launchFiles() with already-queried FileInfos instead.
bool Launcher::launchPaths(QWidget* parent, const Fm::FilePathList& paths) {
    // "Início" (home:///) belongs to the app: open it directly, keeping the order of the list (the tabs of the last session). The runs of
    // ordinary locations in between go to libfm as before.
    const bool hasHome = std::any_of(paths.begin(), paths.end(), [](const Fm::FilePath& p) { return ExplorerHomePage::isHomePath(p); });
    if(hasHome) {
        bool ok = true;
        Fm::FilePathList run;
        const auto flush = [&] {
            if(run.empty()) return;
            if(created_) {
                mainWindow_ = qobject_cast<MainWindow*>(created_.data());
                openInNewTab_ = true;
            }
            ok = launchRealPaths(parent, run) && ok;
            run.clear();
        };
        for(const auto& path : paths) {
            if(ExplorerHomePage::isHomePath(path)) {
                flush();
                ok = openHomePath(path) && ok;
            }
            else {
                run.push_back(path);
            }
        }
        flush();
        return ok;
    }
    return launchRealPaths(parent, paths);
}

bool Launcher::openHomePath(const Fm::FilePath& path) {
    Application* app = static_cast<Application*>(qApp);
    MainWindow* window = qobject_cast<MainWindow*>(created_.data());
    if(!window) window = mainWindow_;
    if(!window) {
        window = new MainWindow(path);
        window->resize(ExplorerWindowShapeController::outerSize(window, QSize(app->settings().windowWidth(), app->settings().windowHeight())));
        if(app->settings().windowMaximized()) window->setWindowState(window->windowState() | Qt::WindowMaximized);
        created_ = window;
    }
    else if(openInNewTab_ || created_) {
        window->addTab(path);
    }
    else {
        window->chdir(path);
        openInNewTab_ = true;   // the next path of the same call is a tab
    }
    window->show();
    if(!app->underWayland()) {
        window->raise();
        window->activateWindow();
    }
    return true;
}

bool Launcher::launchRealPaths(QWidget* parent, const Fm::FilePathList& paths) {
    if(menuCacheUnusable()) {
        Fm::FilePathList allowed;
        bool dropped = false;
        for(const auto& path : paths) {
            if(isMenuCachePath(path)) {
                dropped = true;
            }
            else {
                allowed.push_back(path);
            }
        }
        if(dropped) {
            showMenuUnavailableMessage(parent ? parent : static_cast<QWidget*>(mainWindow_));
            if(allowed.empty()) {
                return false;
            }
            return Fm::FileLauncher::launchPaths(parent, allowed);
        }
    }
    return Fm::FileLauncher::launchPaths(parent, paths);
}

namespace {
// The extension the chooser names in its heading (".zzz"): shared by every file of the group, else none.
QString commonExtension(const Fm::FileInfoList& files) {
    QString ext;
    for(size_t i = 0; i < files.size(); ++i) {
        const QString e = QFileInfo(files[i]->displayName()).suffix().toLower();
        if(i == 0) ext = e;
        else if(e != ext) return QString();
    }
    return ext;
}
}  // namespace

Fm::GAppInfoPtr Launcher::chooseWithExplorerChooser(QWidget* parent, const Fm::FileInfoList& files, const QString& mimeName) {
    const auto result = ExplorerChooser::choose(parent, mimeName, commonExtension(files), ExplorerAppChooser::Mode::AlwaysOrOnce, files.size() > 1);
    if(!result.error.isEmpty()) {
        QMessageBox::warning(parent, tr("Abrir com"), result.error);
    }
    if(!result.app) {
        return Fm::GAppInfoPtr{};
    }
    return Fm::GAppInfoPtr{G_APP_INFO(g_object_ref(result.app.get())), false};
}

// libfm-qt fills the "Abrir com" submenu from g_app_info_get_all_for_type(), which misses applications whose .desktop file sits in a
// folder without a current mimeinfo.cache (a hand-made ~/.local/share/applications entry: ExplorerChooser::unindexedAppsForType). They are
// added above the divider of "Outros aplicativos", for a selection of one MIME type, and open the files like libfm's own rows.
static void addUnindexedOpenWithApps(Fm::FileMenu* menu, QWidget* parent) {
    QAction* openWith = menu->openWithAction();
    QMenu* sub = menu->openWithMenuAction() ? menu->openWithMenuAction()->menu() : nullptr;
    if(!openWith || !sub) {
        return;
    }
    const Fm::FileInfoList targets = menu->files();
    QString mime;
    for(const auto& f : targets) {
        if(!f->mimeType() || f->isDir()) {
            return;
        }
        const QString m = QString::fromUtf8(f->mimeType()->name());
        if(!mime.isEmpty() && m != mime) {
            return;   // several types: libfm keeps only the common rows; the unindexed lookup is per type
        }
        mime = m;
    }
    const auto extra = ExplorerChooser::unindexedAppsForType(mime);
    if(extra.isEmpty()) {
        return;
    }
    QSet<QString> listed;
    for(QAction* a : sub->actions()) {
        listed.insert(QString(a->text()).remove(QLatin1Char('&')));
    }
    const QList<QAction*> rows = sub->actions();
    const qsizetype at = rows.indexOf(openWith);
    QAction* before = at > 0 && rows.at(at - 1)->isSeparator() ? rows.at(at - 1) : openWith;
    QPointer<QWidget> owner(parent);
    for(const auto& app : extra) {
        const QString name = QString::fromUtf8(g_app_info_get_name(app.get()));
        if(name.isEmpty() || listed.contains(name)) {
            continue;
        }
        listed.insert(name);
        QIcon icon;
        if(GIcon* gicon = g_app_info_get_icon(app.get())) {
            icon = Fm::IconInfo::fromGIcon(gicon)->qicon();
        }
        auto* row = new QAction(icon, name, sub);
        row->setObjectName(QStringLiteral("explorerOpenWithUnindexed"));
        row->setProperty("explorerDesktopId", QString::fromUtf8(g_app_info_get_id(app.get())));
        const Fm::FilePathList paths = targets.paths();
        QObject::connect(row, &QAction::triggered, row, [owner, app, paths] {
            Launcher(nullptr).launchWithApp(owner.data(), app.get(), paths);
        });
        sub->insertAction(before, row);
    }
}

void Launcher::guardFileMenu(Fm::FileMenu* menu, QWidget* parent) {
    if(!menu) {
        return;
    }
    // "Excluir" / "Mover para a Lixeira" of every FileMenu (views, desktop, side pane tree) asks with the app's box, not libfm's (explorerfileprompts.*)
    ExplorerFilePrompts::interceptFileMenu(menu, parent);
    // "Other Applications": libfm-qt's own entry opens its AppChooserDialog (a libmenu-cache view that aborts without the helper, English text, no
    // frame of this app). Take its place with the Windows 11 chooser (explorerchooser.*); the application list is GIO's, no menu-cache involved.
    if(QAction* openWith = menu->openWithAction()) {
        QObject::disconnect(openWith, SIGNAL(triggered(bool)), menu, nullptr);
        const Fm::FileInfoList targets = menu->files();
        QPointer<QWidget> owner(parent);
        QObject::connect(openWith, &QAction::triggered, openWith, [owner, targets] {
            QString mime;
            bool same = !targets.empty();
            for(const auto& f : targets) {
                const QString m = f->mimeType() ? QString::fromUtf8(f->mimeType()->name()) : QString();
                if(mime.isEmpty()) mime = m;
                else if(m != mime) same = false;
            }
            if(auto app = chooseWithExplorerChooser(owner.data(), targets, same ? mime : QString())) {
                Launcher(nullptr).launchWithApp(owner.data(), app.get(), targets.paths());
            }
        });
        addUnindexedOpenWithApps(menu, parent);
    }
}


Fm::GAppInfoPtr Launcher::chooseApp(const Fm::FileInfoList& fileInfos, const char* mimeType, Fm::GErrorPtr& /*err*/) {
    // Double click on a file nothing is associated with: the same chooser as "Abrir com" ("Sempre" / "Só uma vez"). Not libfm-qt's
    // AppChooserDialog, so the libmenu-cache helper is no longer needed here.
    return chooseWithExplorerChooser(mainWindow_, fileInfos, mimeType ? QString::fromUtf8(mimeType) : QString());
}

bool Launcher::openFolder(GAppLaunchContext* ctx, const Fm::FileInfoList& folderInfos, Fm::GErrorPtr& /*err*/) {
    auto fi = folderInfos[0];
    Application* app = static_cast<Application*>(qApp);
    MainWindow* mainWindow = mainWindow_;
    Fm::FilePath path = fi->path();
    if(!mainWindow) {
        // Launch folders with the default file manager if:
        //   1. There is no main window (i.e., folders are on desktop),
        //   2. The folders are not supposed to be opened in new tabs, and
        //   3. The default file manager exists and is not this application (explorerqt.desktop, or the entry of the former name).
        if(openWithDefaultFileManager_ && !openInNewTab_) {
            auto defaultApp = Fm::GAppInfoPtr{g_app_info_get_default_for_type("inode/directory", FALSE), false};
            if(defaultApp != nullptr
               && !ExplorerLegacyMigration::isOwnDesktopId(g_app_info_get_id(defaultApp.get()))) {
                for(const auto & folder : folderInfos) {
                    Fm::FileLauncher::launchWithDefaultApp(folder, ctx);
                }
                return true;
            }
        }
        mainWindow = new MainWindow(std::move(path));
        created_ = mainWindow;
        mainWindow->resize(ExplorerWindowShapeController::outerSize(mainWindow, QSize(app->settings().windowWidth(), app->settings().windowHeight())));

        if(app->settings().windowMaximized()) {
            mainWindow->setWindowState(mainWindow->windowState() | Qt::WindowMaximized);
        }
    }
    else {
        if(openInNewTab_) {
            mainWindow->addTab(std::move(path));
        }
        else {
            mainWindow->chdir(std::move(path));
        }
    }

    for(size_t i = 1; i < folderInfos.size(); ++i) {
        fi = folderInfos[i];
        path = fi->path();
        mainWindow->addTab(std::move(path));
    }
    mainWindow->show();
    if(!app->underWayland()) {
        mainWindow->raise();
        mainWindow->activateWindow();
    }
    openInNewTab_ = false;
    return true;
}

void Launcher::launchedFiles(const Fm::FileInfoList& files) const {
    Application* app = static_cast<Application*>(qApp);
    for(const auto& file : files) {   // Home > Recent (a no-op while the privacy switch is off)
        if(!file->isDir()) ExplorerHomeStore::instance()->recordFileOpened(QString::fromUtf8(file->path().uri().get()));
    }
    if(app->settings().getRecentFilesNumber() > 0) {
        for(const auto& file : files) {
            if(file->isNative() && !file->isDir()) {
                app->settings().addRecentFile(QString::fromUtf8(file->path().localPath().get()));
            }
        }
    }
}
void Launcher::launchedPaths(const Fm::FilePathList& paths) const {
    Application* app = static_cast<Application*>(qApp);
    for(const auto& path : paths) {   // Home > Recent: native files only (no stat of a remote path)
        if(path.isNative() && !QFileInfo(QString::fromUtf8(path.localPath().get())).isDir()) ExplorerHomeStore::instance()->recordFileOpened(QString::fromUtf8(path.uri().get()));
    }
    if(app->settings().getRecentFilesNumber() > 0) {
        for(const auto& path : paths) {
            if(path.isNative()) {
                auto pathStr = QString::fromUtf8(path.localPath().get());
                if(!QFileInfo(pathStr).isDir()) { // this is fast because the path is native
                    app->settings().addRecentFile(pathStr);
                }
            }
        }
    }
}

} //namespace PCManFM
