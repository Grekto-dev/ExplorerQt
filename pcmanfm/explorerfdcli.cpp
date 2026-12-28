// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorera11yguard.h"
#include "explorerscroll.h"
#include "explorerfdcli.h"
#include "explorerdragrelease.h"
#include "explorerlibraries.h"

// FD-5: `explorerqt --file-dialog open|open-multiple|save|folder [options]` (docs/fidelity/file-dialog-design.md 4.1, docs/fidelity/file-dialog-core.md).
// The process never starts the Application: no main window, no D-Bus service, no forwarding to a primary instance, no profile / history / recent
// files. It builds a plain QApplication with the look of the app (style, dialog skin, message boxes, catalogue) and shows ONE dialog.

#include "application.h"
#include "exploreranimation.h"
#include "explorerbreadcrumb.h"
#include "explorerchrome.h"
#include "explorercolumnfilter.h"
#include "explorerappicon.h"
#include "explorerdialogchrome.h"
#include "explorerdialogskin.h"
#include "explorerfdcore.h"
#include "explorerfdmemory.h"
#include "explorerfdparts.h"
#include "explorerfiledialog.h"
#include "explorericons.h"
#include "explorericontheme.h"
#include "explorerwindowsicons.h"
#include "settings.h"
#include "explorerlanguage.h"
#include "explorermessagebox.h"
#include "explorerpopupwindow.h"
#include "explorerquickaccess.h"
#include "explorersafetext.h"
#include "explorerstyle_nav.h"
#include "explorertheme.h"

#include <libfm-qt6/core/iconinfo.h>
#include <libfm-qt6/core/thumbnailjob.h>
#include <libfm-qt6/libfmqt.h>

#include <QApplication>
#include <QBuffer>
#include <QContextMenuEvent>
#include <QMenu>
#include <QScrollBar>
#include <QSocketNotifier>

#include <memory>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QGuiApplication>
#include <QHeaderView>
#include <QIcon>
#include <QImage>
#include <QLocale>
#include <QMouseEvent>
#include <QPixmap>
#include <QScopeGuard>
#include <QSettings>
#include <QTreeView>
#include <QTimer>
#include <QTranslator>
#include <QWindow>
#include <QtGui/qguiapplication_platform.h>
#include <qpa/qplatformwindow_p.h>   // QNativeInterface::Private::QXcbWindow::setWindowType (the bundled Qt's own xcb plugin)

#include <xcb/xcb.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <time.h>
#include <unistd.h>

namespace ExplorerFdCli {

namespace {

constexpr int kMaxArguments = 64;
constexpr int kMaxTitle = 1024, kMaxLabel = 128, kMaxSuffix = 32, kMaxSelectedFilter = 1024;
constexpr int kMaxDirBytes = 4096, kMaxNameBytes = 4096, kMaxFilterBytes = 16384;

DialogRunner& runnerHook() {
    static DialogRunner r;
    return r;
}

struct Option {
    const char* name;
    bool takesValue;
};
const Option kOptions[] = {
    {"--title", true},         {"--dir", true},          {"--name", true},        {"--filter", true},    {"--selected-filter", true},
    {"--default-suffix", true}, {"--accept-label", true}, {"--parent-xid", true}, {"--remember-key", true}, {"--no-confirm-overwrite", false},
    {"--hide-filter-details", false}, {"--print0", false}, {"--json", false},     {"--multiple", false}, {"--help", false},
};

bool isMode(const QString& s, Mode* mode) {
    if(s == QLatin1String("open")) {
        *mode = Mode::Open;
    }
    else if(s == QLatin1String("open-multiple")) {
        *mode = Mode::OpenMultiple;
    }
    else if(s == QLatin1String("save")) {
        *mode = Mode::Save;
    }
    else if(s == QLatin1String("folder")) {
        *mode = Mode::Folder;
    }
    else {
        return false;
    }
    return true;
}

Parsed fail(const QString& message) {
    Parsed p;
    p.ok = false;
    p.error = message;
    return p;
}

bool hasControl(const QString& s) {
    for(const QChar c : s) {
        if(c.unicode() < 0x20 || c.unicode() == 0x7f) {
            return true;
        }
    }
    return false;
}

QString quotedForMessage(const QString& s) {   // an argument shown in an error: short, one line, no control characters
    QString t = s.left(60);
    for(QChar& c : t) {
        if(c.unicode() < 0x20 || c.unicode() == 0x7f) {
            c = QLatin1Char('?');
        }
    }
    return QLatin1Char('"') + t + (s.size() > 60 ? QStringLiteral("...\"") : QStringLiteral("\""));
}

}  // namespace

QString usageText() {
    return QStringLiteral(
        "Usage: explorerqt --file-dialog open|open-multiple|save|folder [options]\n"
        "\n"
        "  --title T               window title\n"
        "  --dir D                 folder to start in\n"
        "  --name N                suggested / selected file name\n"
        "  --filter F              name filters, e.g. \"Text (*.txt *.md);;All (*)\"\n"
        "  --selected-filter F     the filter selected at the start (one of the --filter texts)\n"
        "  --default-suffix S      extension added to a new file name that has none (save)\n"
        "  --no-confirm-overwrite  do not ask before replacing an existing file (save)\n"
        "  --hide-filter-details   show \"Text\" instead of \"Text (*.txt *.md)\"\n"
        "  --accept-label L        text of the accept button\n"
        "  --parent-xid N          X11 window the dialog is transient for (decimal or 0x...)\n"
        "  --remember-key K        remember the window size, the pane and the column widths under K (letters, digits, -_.{}:)\n"
        "  --multiple              several files (same as the mode open-multiple)\n"
        "  --print0                one path per NUL instead of per line\n"
        "  --json                  {\"accepted\":true,\"files\":[...],\"filter\":\"...\"}\n"
        "  --help                  this text\n"
        "\n"
        "Options also take the form --opt=value. Output: one path per line (--print0, --json: see above).\n"
        "Exit code: 0 chosen, 1 cancelled, 2 usage error. Nothing is written (no history or recent files), except what the user pins or\n"
        "unpins on the navigation pane and, with --remember-key, the window memory (no folders, no file names): it goes to\n"
        "file-dialog-windows.json of the profile, when that profile folder exists.\n");
}

Parsed parseArguments(const QStringList& args) {
    if(args.isEmpty()) {
        return fail(QStringLiteral("--file-dialog expected"));
    }
    if(args.size() > kMaxArguments) {
        return fail(QStringLiteral("too many arguments (the limit is %1)").arg(kMaxArguments));
    }
    for(const QString& a : args) {
        if(a.contains(QChar(0))) {
            return fail(QStringLiteral("an argument contains a NUL"));
        }
    }
    Parsed out;
    Request& rq = out.request;
    Mode mode = Mode::Open;
    bool haveMode = false, multiple = false, help = false, haveJson = false, havePrint0 = false;
    QStringList seen;
    int i = 0;
    const QString first = args.at(0);
    if(first == QLatin1String("--file-dialog")) {
        i = 1;
        if(i < args.size() && !args.at(i).startsWith(QLatin1Char('-'))) {
            if(!isMode(args.at(i), &mode)) {
                return fail(QStringLiteral("unknown mode %1 (open, open-multiple, save, folder)").arg(quotedForMessage(args.at(i))));
            }
            haveMode = true;
            ++i;
        }
    }
    else if(first.startsWith(QLatin1String("--file-dialog="))) {
        if(!isMode(first.mid(14), &mode)) {
            return fail(QStringLiteral("unknown mode %1 (open, open-multiple, save, folder)").arg(quotedForMessage(first.mid(14))));
        }
        haveMode = true;
        i = 1;
    }
    else {
        return fail(QStringLiteral("--file-dialog expected"));
    }

    for(; i < args.size(); ++i) {
        const QString arg = args.at(i);
        if(arg == QLatin1String("--")) {
            return fail(QStringLiteral("unexpected \"--\": the options take their values after the option name"));
        }
        if(!arg.startsWith(QLatin1String("--"))) {
            return fail(QStringLiteral("unexpected argument %1").arg(quotedForMessage(arg)));
        }
        const int eq = arg.indexOf(QLatin1Char('='));
        const QString name = eq < 0 ? arg : arg.left(eq);
        const Option* opt = nullptr;
        for(const Option& o : kOptions) {
            if(name == QLatin1String(o.name)) {
                opt = &o;
                break;
            }
        }
        if(!opt) {
            return fail(QStringLiteral("unknown option %1").arg(quotedForMessage(name)));
        }
        if(seen.contains(name)) {
            return fail(QStringLiteral("%1 given twice").arg(name));
        }
        seen << name;
        QString value;
        if(opt->takesValue) {
            if(eq >= 0) {
                value = arg.mid(eq + 1);
            }
            else if(i + 1 < args.size()) {
                value = args.at(++i);   // ALWAYS the next argument, even if it looks like an option
            }
            else {
                return fail(QStringLiteral("%1 needs a value").arg(name));
            }
        }
        else if(eq >= 0) {
            return fail(QStringLiteral("%1 takes no value").arg(name));
        }

        auto tooLong = [&](int limit, bool bytes) {
            return bytes ? value.toUtf8().size() > limit : value.size() > limit;
        };
        if(name == QLatin1String("--title")) {
            if(tooLong(kMaxTitle, false)) {
                return fail(QStringLiteral("--title is longer than %1 characters").arg(kMaxTitle));
            }
            rq.title = value;
        }
        else if(name == QLatin1String("--dir")) {
            if(tooLong(kMaxDirBytes, true)) {
                return fail(QStringLiteral("--dir is longer than %1 bytes").arg(kMaxDirBytes));
            }
            rq.dir = value;
        }
        else if(name == QLatin1String("--name")) {
            if(tooLong(kMaxNameBytes, true)) {
                return fail(QStringLiteral("--name is longer than %1 bytes").arg(kMaxNameBytes));
            }
            rq.name = value;
        }
        else if(name == QLatin1String("--filter")) {
            if(tooLong(kMaxFilterBytes, true)) {
                return fail(QStringLiteral("--filter is longer than %1 bytes").arg(kMaxFilterBytes));
            }
            rq.filter = value;
        }
        else if(name == QLatin1String("--selected-filter")) {
            if(tooLong(kMaxSelectedFilter, false)) {
                return fail(QStringLiteral("--selected-filter is longer than %1 characters").arg(kMaxSelectedFilter));
            }
            rq.selectedFilter = value;
        }
        else if(name == QLatin1String("--default-suffix")) {
            if(tooLong(kMaxSuffix, false) || value.contains(QLatin1Char('/')) || hasControl(value)) {
                return fail(QStringLiteral("--default-suffix must be a short extension without '/' or control characters"));
            }
            rq.defaultSuffix = value;
        }
        else if(name == QLatin1String("--accept-label")) {
            if(tooLong(kMaxLabel, false)) {
                return fail(QStringLiteral("--accept-label is longer than %1 characters").arg(kMaxLabel));
            }
            rq.acceptLabel = value;
        }
        else if(name == QLatin1String("--parent-xid")) {
            bool ok = false;
            const qulonglong xid = value.toULongLong(&ok, 0);   // decimal, 0x hex or 0 octal
            if(!ok || xid == 0 || xid > 0xFFFFFFFFull) {
                return fail(QStringLiteral("--parent-xid must be a window id between 1 and 4294967295"));
            }
            rq.parentXid = xid;
        }
        else if(name == QLatin1String("--remember-key")) {
            if(!ExplorerFdMemory::validCliKey(value)) {
                return fail(QStringLiteral("--remember-key must be 1..%1 letters, digits or -_.{}: and not start with '-' or '.'").arg(ExplorerFdMemory::kMaxKey));
            }
            rq.rememberKey = value;
        }
        else if(name == QLatin1String("--no-confirm-overwrite")) {
            rq.noConfirmOverwrite = true;
        }
        else if(name == QLatin1String("--hide-filter-details")) {
            rq.hideFilterDetails = true;
        }
        else if(name == QLatin1String("--print0")) {
            havePrint0 = true;
        }
        else if(name == QLatin1String("--json")) {
            haveJson = true;
        }
        else if(name == QLatin1String("--multiple")) {
            multiple = true;
        }
        else if(name == QLatin1String("--help")) {
            help = true;
        }
    }
    if(help) {
        out.ok = true;
        out.help = true;
        out.error = usageText();
        return out;
    }
    if(!haveMode) {
        return fail(QStringLiteral("a mode is required: open, open-multiple, save or folder"));
    }
    if(haveJson && havePrint0) {
        return fail(QStringLiteral("--json and --print0 cannot be used together"));
    }
    if(multiple) {
        if(mode == Mode::Open) {
            mode = Mode::OpenMultiple;
        }
        else if(mode != Mode::OpenMultiple) {
            return fail(QStringLiteral("--multiple only goes with open"));
        }
    }
    rq.mode = mode;
    rq.format = haveJson ? OutputFormat::Json : (havePrint0 ? OutputFormat::Print0 : OutputFormat::Lines);
    out.ok = true;
    return out;
}

bool wantsFileDialog(int argc, char** argv) {
    for(int i = 1; i < argc; ++i) {
        if(std::strcmp(argv[i], "--") == 0) {
            return false;
        }
        if(std::strcmp(argv[i], "--file-dialog") == 0 || std::strncmp(argv[i], "--file-dialog=", 14) == 0) {
            return true;
        }
    }
    return false;
}

bool linesModeCanCarry(const QStringList& files) {
    for(const QString& f : files) {
        if(f.contains(QLatin1Char('\n')) || f.contains(QLatin1Char('\r'))) {
            return false;
        }
    }
    return true;
}

QByteArray formatResult(const Request& request, bool accepted, const QStringList& files, const QString& selectedFilter) {
    if(request.format == OutputFormat::Json) {
        QJsonArray arr;
        if(accepted) {
            for(const QString& f : files) {
                arr.append(f);
            }
        }
        QJsonObject o;
        o.insert(QStringLiteral("accepted"), accepted);
        o.insert(QStringLiteral("files"), arr);
        o.insert(QStringLiteral("filter"), accepted ? selectedFilter : QString());
        return QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n';
    }
    if(!accepted) {
        return QByteArray();
    }
    if(request.format == OutputFormat::Lines && !linesModeCanCarry(files)) {
        return QByteArray();
    }
    const char sep = request.format == OutputFormat::Print0 ? '\0' : '\n';
    QByteArray out;
    for(const QString& f : files) {
        out += QFile::encodeName(f);
        out += sep;
    }
    return out;
}

void setDialogRunnerForTesting(DialogRunner runner) { runnerHook() = std::move(runner); }

namespace {

// ---- The dialog on the CALLER's taskbar button (docs/fidelity/file-dialog-taskbar.md)
// On Windows the common dialog lives in the caller's process, so the taskbar files it under the caller's button. Here it is another process: with
// `--parent-xid` (what the portal backend passes for an `x11:<hex>` parent) the window takes over the caller's TASKBAR identity, never its process:
//   WM_TRANSIENT_FOR = the caller's window   stays over it; Cinnamon's get_window_app() answers the app of the transient parent
//   _NET_WM_WINDOW_TYPE = NORMAL first        Muffin/Metacity force skip-taskbar on a DIALOG that has a transient parent (it would vanish from the bar)
//   WM_CLASS, _GTK_APPLICATION_ID, _KDE_NET_WM_DESKTOP_FILE   the caller's (or none): the tracker's own window -> app table reads them before anything
//                                             else, and Qt writes "explorerqt" into the last two by itself
//   _NET_WM_ICON (and the title glyph)        the caller's picture, as the Windows common dialog shows the application's icon
// _NET_WM_PID, WM_CLIENT_MACHINE and the client leader stay this process's own: a "force quit" of the window must never reach the caller.
// No parent, a parent that is not a window, or not X11 (Wayland): nothing changes.
struct CallerIdentity {
    bool exists = false;
    QByteArray wmClass;          // raw WM_CLASS ("instance\0class\0"); empty: the caller has none and the dialog keeps its own
    QByteArray gtkAppId;         // _GTK_APPLICATION_ID (empty = delete ours)
    QByteArray kdeDesktopFile;   // _KDE_NET_WM_DESKTOP_FILE (empty = delete ours)
    QIcon icon;
};

xcb_connection_t* x11Connection() {
    auto* x11 = qApp ? qApp->nativeInterface<QNativeInterface::QX11Application>() : nullptr;
    return x11 ? x11->connection() : nullptr;
}

xcb_atom_t x11Atom(xcb_connection_t* c, const char* name) {
    xcb_intern_atom_reply_t* r = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, uint16_t(strlen(name)), name), nullptr);
    const xcb_atom_t a = r ? r->atom : xcb_atom_t(XCB_ATOM_NONE);
    free(r);
    return a;
}

// One property of a window of another client, at most `maxBytes` (an icon list of a hostile caller cannot make us read megabytes).
QByteArray x11Property(xcb_connection_t* c, xcb_window_t w, xcb_atom_t property, uint32_t maxBytes, uint8_t* format = nullptr) {
    if(property == XCB_ATOM_NONE) return {};
    xcb_get_property_reply_t* r = xcb_get_property_reply(c, xcb_get_property(c, 0, w, property, XCB_GET_PROPERTY_TYPE_ANY, 0, maxBytes / 4), nullptr);
    QByteArray out;
    if(r && r->type != XCB_ATOM_NONE && r->bytes_after == 0) {
        const int bytes = xcb_get_property_value_length(r);
        if(format) *format = r->format;
        out = QByteArray(static_cast<const char*>(xcb_get_property_value(r)), bytes);
    }
    free(r);
    return out;
}

// _NET_WM_ICON = {width, height, width*height ARGB} repeated; every size the caller gives, each one bounded.
QIcon iconFromNetWmIcon(const QByteArray& raw) {
    QIcon icon;
    const auto* v = reinterpret_cast<const quint32*>(raw.constData());
    const qsizetype n = raw.size() / 4;
    qsizetype i = 0;
    while(i + 2 <= n) {
        const quint32 w = v[i], h = v[i + 1];
        if(w == 0 || h == 0 || w > 1024 || h > 1024 || qsizetype(w) * qsizetype(h) > n - i - 2) break;
        QImage img(int(w), int(h), QImage::Format_ARGB32);
        for(quint32 y = 0; y < h; ++y) memcpy(img.scanLine(int(y)), v + i + 2 + qsizetype(y) * w, size_t(w) * 4);
        icon.addPixmap(QPixmap::fromImage(img));
        i += 2 + qsizetype(w) * qsizetype(h);
    }
    return icon;
}

CallerIdentity readCaller(quint32 xid) {
    CallerIdentity id;
    xcb_connection_t* c = x11Connection();
    if(!c || xid == 0) return id;
    // a window of the display that is not the root (an id no client owns answers an error: nothing is borrowed, no transient for a ghost)
    xcb_get_window_attributes_reply_t* attrs = xcb_get_window_attributes_reply(c, xcb_get_window_attributes(c, xid), nullptr);
    const bool isWindow = attrs != nullptr;
    free(attrs);
    if(!isWindow) return id;
    for(xcb_screen_iterator_t s = xcb_setup_roots_iterator(xcb_get_setup(c)); s.rem; xcb_screen_next(&s)) {
        if(s.data->root == xid) return id;
    }
    id.exists = true;
    id.wmClass = x11Property(c, xid, XCB_ATOM_WM_CLASS, 1024);
    if(id.wmClass.count('\0') < 2 || id.wmClass.startsWith('\0')) id.wmClass.clear();   // "instance\0class\0" or nothing
    id.gtkAppId = x11Property(c, xid, x11Atom(c, "_GTK_APPLICATION_ID"), 1024);
    id.kdeDesktopFile = x11Property(c, xid, x11Atom(c, "_KDE_NET_WM_DESKTOP_FILE"), 1024);
    uint8_t format = 0;
    const QByteArray icon = x11Property(c, xid, x11Atom(c, "_NET_WM_ICON"), 4u << 20, &format);
    if(format == 32) id.icon = iconFromNetWmIcon(icon);
    return id;
}

// Writes the caller's identity on the dialog's native window. Run at every Show: Qt sends it before the window is mapped and after any re-creation
// of the native window (which rewrites WM_CLASS, the type and the desktop-file ids with this process's own).
class CallerTaskbarIdentity : public QObject {
public:
    CallerTaskbarIdentity(QWidget* dialog, CallerIdentity identity): QObject(dialog), m_dialog(dialog), m_id(std::move(identity)) {
        dialog->installEventFilter(this);
    }
    void apply() {
        QWindow* handle = m_dialog->windowHandle();
        xcb_connection_t* c = x11Connection();
        if(!handle || !handle->handle() || !c) return;
        if(auto* xw = handle->nativeInterface<QNativeInterface::Private::QXcbWindow>()) {
            xw->setWindowType(QNativeInterface::Private::QXcbWindow::Normal);   // NORMAL is put FIRST; Qt keeps DIALOG after it (other managers)
        }
        const auto w = xcb_window_t(handle->winId());
        if(!m_id.wmClass.isEmpty()) {
            xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, uint32_t(m_id.wmClass.size()), m_id.wmClass.constData());
        }
        const xcb_atom_t utf8 = x11Atom(c, "UTF8_STRING");
        const auto setOrDelete = [&](const char* name, const QByteArray& value) {
            const xcb_atom_t a = x11Atom(c, name);
            if(a == XCB_ATOM_NONE) return;
            if(value.isEmpty()) xcb_delete_property(c, w, a);
            else xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, a, utf8, 8, uint32_t(value.size()), value.constData());
        };
        setOrDelete("_GTK_APPLICATION_ID", m_id.gtkAppId);
        setOrDelete("_KDE_NET_WM_DESKTOP_FILE", m_id.kdeDesktopFile);
        xcb_flush(c);
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == m_dialog && event->type() == QEvent::Show) apply();
        return false;
    }

private:
    QWidget* m_dialog;
    CallerIdentity m_id;
};

// `--parent-xid` on X11: transient for the caller's window + the caller's taskbar identity. False (nothing done) when the id is not a window.
bool adoptCaller(QWidget* dialog, quint32 xid) {
    if(QGuiApplication::platformName() != QLatin1String("xcb")) return false;
    CallerIdentity caller = readCaller(xid);
    if(!caller.exists) return false;
    QWindow* foreign = QWindow::fromWinId(WId(xid));   // transient for a window of ANOTHER process (lives as long as this one-dialog process)
    if(!foreign) return false;
    if(!caller.icon.isNull()) dialog->setWindowIcon(caller.icon);   // before the first show: the title glyph and _NET_WM_ICON follow it
    dialog->winId();
    if(QWindow* handle = dialog->windowHandle()) handle->setTransientParent(foreign);
    new CallerTaskbarIdentity(dialog, std::move(caller));
    return true;
}

// The environment of the core, filled by the process (no Application here): section 3.2 of the design.
// `memoryDir`: where the window memory of --remember-key goes (the profile's folder; empty = nothing is remembered).
// W70: the thumbnail options of the profile, like the main window has them ([Thumbnail] of the same settings.conf: ShowThumbnails, MaxThumbnailFileSize,
// MaxExternalThumbnailFileSize, ThumbnailLocalFilesOnly, CacheEnabled). Read only (nothing is created; a fifo / a folder is never opened). ShowThumbnails is true when the
// file or the key is missing, as in the app. The size limits and "local files only" are the ones Fm::ThumbnailJob applies, so this process and the main
// window read the same pictures under the same rules.
void installFdThumbnails(const QStringList& profileArgs) {
    bool show = true;
    const QString file = PCManFM::Settings::profileDir(PCManFM::ExplorerLanguage::profileFromArguments(profileArgs), true) + QStringLiteral("/settings.conf");
    if(QFileInfo(file).isFile()) {
        QSettings settings(file, QSettings::IniFormat);
        settings.beginGroup(QStringLiteral("Thumbnail"));
        show = settings.value(QStringLiteral("ShowThumbnails"), true).toBool();
        Fm::ThumbnailJob::setMaxThumbnailFileSize(settings.value(QStringLiteral("MaxThumbnailFileSize"), 4096).toInt());
        Fm::ThumbnailJob::setMaxExternalThumbnailFileSize(settings.value(QStringLiteral("MaxExternalThumbnailFileSize"), -1).toInt());
        Fm::ThumbnailJob::setLocalFilesOnly(settings.value(QStringLiteral("ThumbnailLocalFilesOnly"), true).toBool());
        // w78: CacheEnabled=false = this process neither reads nor writes ~/.cache/thumbnails (thumbnails for the session only)
        Fm::ThumbnailJob::setDiskCacheEnabled(settings.value(QStringLiteral("CacheEnabled"), true).toBool());
    }
    ExplorerFd::setThumbnailsProvider([show] { return show; });
}

// Light / dark and the icon theme changed in the app while the dialog is open: the same steps as in the app, nothing is saved.
// [FolderView] DarkFilterMark of the profile (off when there is no file).
void applyFdDarkFilterMark(const QStringList& profileArgs) {
    const QString file = PCManFM::Settings::profileDir(PCManFM::ExplorerLanguage::profileFromArguments(profileArgs), true) + QStringLiteral("/settings.conf");
    PCManFM::explorerSetDarkFilterMark(QFileInfo(file).isFile() && PCManFM::Settings::readDarkFilterMark(QSettings(file, QSettings::IniFormat)));
}

// The wheel, as in the app (the built-in rule when there is no file).
void applyFdWheelScroll(const QStringList& profileArgs) {
    const QString file = PCManFM::Settings::profileDir(PCManFM::ExplorerLanguage::profileFromArguments(profileArgs), true) + QStringLiteral("/settings.conf");
    if(QFileInfo(file).isFile()) PCManFM::ExplorerScroll::setChoice(PCManFM::Settings::readWheelScroll(QSettings(file, QSettings::IniFormat)));
}

void followLook(const QStringList& profileArgs) {
    using namespace PCManFM;
    QObject::connect(ExplorerQuickAccess::instance(), &ExplorerQuickAccess::settingsFileChanged, qApp,
                     [profileArgs, theme = ExplorerTheme::savedForDialog(profileArgs), windows = ExplorerIconTheme::savedWindowsChoice(profileArgs)]() mutable {
        applyFdDarkFilterMark(profileArgs);
        applyFdWheelScroll(profileArgs);
        if(const ThemePreference now = ExplorerTheme::savedForDialog(profileArgs); now != theme) {
            theme = now;
            ExplorerTheme::apply(theme);
        }
        if(const bool now = ExplorerIconTheme::savedWindowsChoice(profileArgs); now != windows) {
            windows = now;
            ExplorerIconTheme::applyForDialog(profileArgs);
            Fm::IconInfo::updateQIcons();
            const auto tops = QApplication::topLevelWidgets();
            for(QWidget* top : tops) {
                QEvent event(QEvent::ThemeChange);
                QCoreApplication::sendEvent(top, &event);
                const auto children = top->findChildren<QWidget*>();
                for(QWidget* child : children) child->update();
                top->update();
            }
            Q_EMIT ExplorerIconTheme::instance()->changed();
        }
    });
}

void installFdEnvironment(const QString& memoryDir = QString(), bool rememberFolderViews = true) {
    ExplorerFd::Environment env;
    env.homeDir = QDir::homePath();
    env.storageDir = memoryDir;
    env.rememberFolderViews = rememberFolderViews;
    env.safeText = [](const QString& s) { return PCManFM::explorerSafeText(s); };
    env.isRemoteMount = [](const QString& path) { return PCManFM::CrumbIO::isRemoteMountCached(QFile::encodeName(path)); };
    env.rememberLastFolderPerCaller = false;   // decision 3 of section 9: the last folder is never remembered (the memory holds geometry, and the size of the icons of the folders where the wheel changed it)
    ExplorerFd::setEnvironment(env);
}

Outcome runRealDialog(const Request& rq) {
    ExplorerFileDialog dlg(nullptr, rq.title, rq.dir, rq.filter);
    switch(rq.mode) {
    case Mode::Open:
        dlg.setFileMode(QFileDialog::ExistingFile);
        dlg.setAcceptMode(QFileDialog::AcceptOpen);
        break;
    case Mode::OpenMultiple:
        dlg.setFileMode(QFileDialog::ExistingFiles);
        dlg.setAcceptMode(QFileDialog::AcceptOpen);
        break;
    case Mode::Save:
        dlg.setFileMode(QFileDialog::AnyFile);
        dlg.setAcceptMode(QFileDialog::AcceptSave);
        break;
    case Mode::Folder:
        dlg.setFileMode(QFileDialog::Directory);
        dlg.setAcceptMode(QFileDialog::AcceptOpen);
        dlg.setOption(QFileDialog::ShowDirsOnly, true);
        break;
    }
    dlg.setRememberKey(rq.rememberKey);   // empty = nothing is remembered; the storage folder is only set when a key came
    dlg.setOption(QFileDialog::DontConfirmOverwrite, rq.noConfirmOverwrite);
    dlg.setOption(QFileDialog::HideNameFilterDetails, rq.hideFilterDetails);
    if(!rq.dir.isEmpty()) {
        dlg.setDirectory(rq.dir);
    }
    if(!rq.selectedFilter.isEmpty()) {
        dlg.selectNameFilter(rq.selectedFilter);
    }
    if(!rq.defaultSuffix.isEmpty()) {
        dlg.setDefaultSuffix(rq.defaultSuffix);
    }
    if(!rq.acceptLabel.isEmpty()) {
        dlg.setLabelText(QFileDialog::Accept, rq.acceptLabel);
    }
    if(!rq.name.isEmpty() && rq.mode != Mode::Folder) {
        dlg.selectFile(rq.name);
    }
    if(rq.parentXid != 0) {
        // the caller's window: the dialog stays over it and is listed on the taskbar under the caller's button (adoptCaller, above)
        adoptCaller(&dlg, quint32(rq.parentXid));
    }
    const auto written = qScopeGuard([] { PCManFM::ExplorerQuickAccess::flush(); });   // a folder pinned here that still waits for its turn to be written
    Outcome o;
#ifdef EXPLORER_TEST_HOOKS
    // Test builds only: EXPLORERQT_FD_TEST_DRAGS=(or @<file> holding) {"cols":[dx0,dx1,dx2,dx3],"nav":dx,"report":"<file.json>","wait_ms":N} shows the REAL dialog, writes what it
    // opened with (size, pane, the four column widths, the widths the user gave) to the report, drags the column dividers / the pane divider by the given
    // dx (real press / move / release events sent to the header and to the divider's catch area), reports again, and closes it like a Cancel (which remembers).
    if(const QByteArray drags = qgetenv("EXPLORERQT_FD_TEST_DRAGS"); !drags.isEmpty()) {
        QByteArray text = drags;   // "@<file>": the plan is read from that file at each launch (a backend started once serves several dialogs)
        if(text.startsWith('@')) { QFile plan(QFile::decodeName(text.mid(1))); text = plan.open(QIODevice::ReadOnly) ? plan.readAll() : QByteArray(); }
        const QJsonObject cfg = QJsonDocument::fromJson(text).object();
        dlg.show();
        const auto pause = [](int ms) { QEventLoop w; QTimer::singleShot(ms, &w, &QEventLoop::quit); w.exec(); };
        pause(cfg.value(QStringLiteral("wait_ms")).toInt(1500));
        auto* tree = qobject_cast<QTreeView*>(dlg.parts()->view()->childView());
        const auto snapshot = [&] {
            QJsonObject o;
            o.insert(QStringLiteral("w"), dlg.visibleSize().width());
            o.insert(QStringLiteral("h"), dlg.visibleSize().height());
            o.insert(QStringLiteral("nav"), dlg.parts()->navPane()->width());
            QJsonArray cols, user;
            if(tree) for(int v = 0; v < 4; ++v) cols.append(tree->header()->sectionSize(tree->header()->logicalIndex(v)));
            for(const int w : dlg.parts()->view()->userColumnWidths()) user.append(w);
            o.insert(QStringLiteral("cols"), cols);
            o.insert(QStringLiteral("user"), user);
            return o;
        };
        const auto drag = [&](QWidget* w, QPoint from, int dx) {
            // the pointer is a GLOBAL position: the widget under it may move while it is dragged (the pane divider moves with the pane)
            const QPoint start = w->mapToGlobal(from);
            const auto send = [&](QEvent::Type t, int along, Qt::MouseButtons buttons) {
                const QPoint global = start + QPoint(along, 0), local = w->mapFromGlobal(global);
                QMouseEvent ev(t, QPointF(local), QPointF(global), t == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, buttons, Qt::NoModifier);
                QCoreApplication::sendEvent(w, &ev);
            };
            send(QEvent::MouseButtonPress, 0, Qt::LeftButton);
            for(int i = 1; i <= 6; ++i) { send(QEvent::MouseMove, dx * i / 6, Qt::LeftButton); QCoreApplication::processEvents(); }
            send(QEvent::MouseButtonRelease, dx, Qt::NoButton);
            QCoreApplication::processEvents();
        };
        QJsonObject report;
        report.insert(QStringLiteral("opened"), snapshot());
        const QJsonArray cols = cfg.value(QStringLiteral("cols")).toArray();
        for(int v = 0; tree && v < cols.size() && v < 4; ++v) {
            const int dx = cols.at(v).toInt();
            if(dx == 0) continue;
            QHeaderView* h = tree->header();
            const int logical = h->logicalIndex(v);
            drag(h->viewport(), QPoint(h->sectionViewportPosition(logical) + h->sectionSize(logical) - 1, h->height() / 2), dx);
        }
        if(const int dx = cfg.value(QStringLiteral("nav")).toInt()) {
            QWidget* grip = dlg.parts()->navGrip();
            drag(grip, QPoint(grip->width() / 2, grip->height() / 2), dx);
        }
        pause(700);   // the debounce of the column change fires and the window settles
        report.insert(QStringLiteral("final"), snapshot());
        if(const QString path = cfg.value(QStringLiteral("report")).toString(); !path.isEmpty()) {
            QFile f(path);
            if(f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(QJsonDocument(report).toJson(QJsonDocument::Compact));
        }
        dlg.reject();   // a Cancel remembers too
        return o;
    }
    // Test builds only: EXPLORERQT_FD_TEST_NAV=1 shows the REAL dialog and answers the commands that come on stdin, one JSON object per line, with one line
    // on stdout each ("NAV {...}"): {"do":"snap"} the rows of the pane; "menu" / "trigger" (row, item) the real context menu of a row ("" = the empty area);
    // "click" (row) a real click; "grab" (file) a picture of the pane; "quit".
    if(qEnvironmentVariableIsSet("EXPLORERQT_FD_TEST_NAV")) {
        dlg.show();
        QEventLoop loop;
        const auto pause = [](int ms) { QEventLoop w; QTimer::singleShot(ms, &w, &QEventLoop::quit); w.exec(); };
        const auto rowOf = [](QTreeView* tree, const QString& text) {
            std::function<QModelIndex(const QModelIndex&)> find = [&](const QModelIndex& parent) {
                for(int r = 0; r < tree->model()->rowCount(parent); ++r) {
                    const QModelIndex i = tree->model()->index(r, 0, parent);
                    if(i.data().toString() == text) return i;
                    if(const QModelIndex c = find(i); c.isValid()) return c;
                }
                return QModelIndex();
            };
            return find(QModelIndex());
        };
        const auto serve = [&](const QJsonObject& rq) {
            QJsonObject answer;
            QTreeView* tree = dlg.parts()->navTree();
            const QString what = rq.value(QStringLiteral("do")).toString(), row = rq.value(QStringLiteral("row")).toString();
            if(what == QLatin1String("quit") || !tree) { loop.quit(); return; }
            QPoint at(60, tree->viewport()->height() - 3);
            if(!row.isEmpty()) {
                const QModelIndex i = rowOf(tree, row);
                answer.insert(QStringLiteral("found"), i.isValid());
                if(i.isValid()) { tree->expand(i.parent()); tree->scrollTo(i); const QRect r = tree->visualRect(i); at = QPoint(60, r.bottom() - 15); }
            }
            if(what == QLatin1String("menu") || what == QLatin1String("trigger")) {
                QContextMenuEvent ev(QContextMenuEvent::Mouse, at, tree->viewport()->mapToGlobal(at));
                QCoreApplication::sendEvent(tree->viewport(), &ev);
                pause(60);
                QJsonArray items;
                const auto tops = QApplication::topLevelWidgets();
                for(QWidget* w : tops) {
                    auto* menu = qobject_cast<QMenu*>(w);
                    if(!menu || !menu->isVisible()) continue;
                    QAction* hit = nullptr;
                    for(QAction* a : menu->actions()) {
                        const QString text = a->text().remove(QLatin1Char('&'));
                        items.append(a->isSeparator() ? QStringLiteral("-") : text);
                        if(what == QLatin1String("trigger") && a->isEnabled() && text == rq.value(QStringLiteral("item")).toString()) hit = a;
                    }
                    if(hit) hit->trigger();
                    answer.insert(QStringLiteral("triggered"), hit != nullptr);
                    menu->close();
                }
                answer.insert(QStringLiteral("menu"), items);
            }
            else if(what == QLatin1String("click")) {
                for(const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                    QMouseEvent ev(type, QPointF(at), QPointF(tree->viewport()->mapToGlobal(at)), Qt::LeftButton, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
                    QCoreApplication::sendEvent(tree->viewport(), &ev);
                }
                pause(200);
            }
            else if(what == QLatin1String("grab")) answer.insert(QStringLiteral("saved"), dlg.parts()->navPane()->grab().save(rq.value(QStringLiteral("file")).toString()));
            answer.insert(QStringLiteral("directory"), dlg.parts()->directory());
            answer.insert(QStringLiteral("scroll"), tree->verticalScrollBar()->value());
            answer.insert(QStringLiteral("rows"), PCManFM::explorerNavSnapshotForTests(tree));
            const QByteArray line = "NAV " + QJsonDocument(answer).toJson(QJsonDocument::Compact) + '\n';
            std::fwrite(line.constData(), 1, size_t(line.size()), stdout);
            std::fflush(stdout);
        };
        do pause(50); while(dlg.inputShielded());   // a click made earlier is refused on purpose
        QByteArray input;
        QSocketNotifier commands(0, QSocketNotifier::Read);
        QObject::connect(&commands, &QSocketNotifier::activated, &dlg, [&] {
            char bytes[4096];
            const ssize_t n = ::read(0, bytes, sizeof bytes);
            if(n <= 0) { loop.quit(); return; }
            input += QByteArray(bytes, n);
            for(qsizetype end; (end = input.indexOf('\n')) >= 0;) {
                const QJsonObject rq = QJsonDocument::fromJson(input.left(end)).object();
                input.remove(0, end + 1);
                serve(rq);
            }
        });
        loop.exec();
        return o;
    }
    // Test builds only: EXPLORERQT_FD_TEST_GRAB=<file.png> shows the REAL dialog, waits EXPLORERQT_FD_TEST_GRAB_MS (default 1500) for the lists to fill,
    // writes a picture of it plus <file.png>.json (icon theme state in this process) and exits as if cancelled: the icon tests look at the pixels.
    if(const QByteArray grab = qgetenv("EXPLORERQT_FD_TEST_GRAB"); !grab.isEmpty()) {
        if(const int ms = qEnvironmentVariableIntValue("EXPLORERQT_FD_TEST_STUCK_MS")) ExplorerFdParts::setThumbnailStuckMsForTests(ms);   // the hung-thumbnailer test cannot wait 15 s
        dlg.show();
        QEventLoop wait;
        QTimer::singleShot(qMax(100, qEnvironmentVariableIntValue("EXPLORERQT_FD_TEST_GRAB_MS") ? qEnvironmentVariableIntValue("EXPLORERQT_FD_TEST_GRAB_MS") : 1500), &wait, &QEventLoop::quit);
        wait.exec();
        const QString png = QFile::decodeName(grab);
        dlg.grab().save(png, "PNG");
        QJsonObject state;
        {   // W70: what the thumbnail loader of this dialog did (the test compares it with the pictures on the grab)
            const auto st = dlg.parts()->thumbnailStatsForTests();
            state.insert(QStringLiteral("thumbsActive"), st.active);
            state.insert(QStringLiteral("thumbsStarted"), st.started);
            state.insert(QStringLiteral("thumbsLoaded"), st.loaded);
            state.insert(QStringLiteral("thumbsAbandoned"), st.abandoned);
        }
        state.insert(QStringLiteral("nav"), PCManFM::explorerNavSnapshotForTests(dlg.parts()->navTree()));
        state.insert(QStringLiteral("windowsActive"), PCManFM::ExplorerIcons::windowsSetActive());
        state.insert(QStringLiteral("iconSet"), PCManFM::ExplorerIcons::iconSetName());
        state.insert(QStringLiteral("dark"), PCManFM::ExplorerAnimation::darkMode());
        state.insert(QStringLiteral("themeName"), QIcon::themeName());
        state.insert(QStringLiteral("fallbackThemeName"), QIcon::fallbackThemeName());
        // The icons of the window: what the window manager gets (QWidget::windowIcon, QWindow::icon) and the glyph the title draws (the app's own icon).
        for(const int edge : {16, 32, 48, 256}) {
            const auto png = [edge](const QIcon& icon) {
                QByteArray bytes;
                QBuffer buffer(&bytes);
                buffer.open(QIODevice::WriteOnly);
                icon.pixmap(QSize(edge, edge), 1.0).save(&buffer, "PNG");
                return QString::fromLatin1(bytes.toBase64());
            };
            state.insert(QStringLiteral("windowIcon%1").arg(edge), png(dlg.windowIcon()));
            if(dlg.windowHandle()) state.insert(QStringLiteral("qwindowIcon%1").arg(edge), png(dlg.windowHandle()->icon()));
            if(const auto* chrome = ExplorerDialogSkin::chromeOf(&dlg); chrome && edge == 16) state.insert(QStringLiteral("titleIcon16"), png(chrome->titleIcon()));
        }
        QFile f(png + QStringLiteral(".json"));
        if(f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(QJsonDocument(state).toJson(QJsonDocument::Compact));
        return o;
    }
#endif
    if(dlg.exec() == QDialog::Accepted) {
        o.accepted = true;
        o.files = dlg.selectedFiles();
        o.selectedFilter = dlg.selectedNameFilter();
    }
    return o;
}

#ifdef EXPLORER_TEST_HOOKS
// Test builds only (EXPLORER_TEST_HOOKS): EXPLORERQT_FD_TEST_SCRIPT = {"action":"accept","files":[...],"filter":"..."} | {"action":"cancel"} |
// {"action":"wait","ms":N} answers WITHOUT creating any GUI; EXPLORERQT_FD_TEST_DUMP=<file> receives the parsed request as JSON.
bool scriptedOutcome(const Request& rq, Outcome* out, bool* handled) {
    *handled = false;
    const QByteArray script = qgetenv("EXPLORERQT_FD_TEST_SCRIPT");
    if(script.isEmpty()) {
        return false;
    }
    const QByteArray dumpPath = qgetenv("EXPLORERQT_FD_TEST_DUMP");
    if(!dumpPath.isEmpty()) {
        QJsonObject o;
        o.insert(QStringLiteral("mode"), int(rq.mode));
        o.insert(QStringLiteral("title"), rq.title);
        o.insert(QStringLiteral("dir"), rq.dir);
        o.insert(QStringLiteral("name"), rq.name);
        o.insert(QStringLiteral("filter"), rq.filter);
        o.insert(QStringLiteral("selectedFilter"), rq.selectedFilter);
        o.insert(QStringLiteral("defaultSuffix"), rq.defaultSuffix);
        o.insert(QStringLiteral("acceptLabel"), rq.acceptLabel);
        o.insert(QStringLiteral("noConfirmOverwrite"), rq.noConfirmOverwrite);
        o.insert(QStringLiteral("hideFilterDetails"), rq.hideFilterDetails);
        o.insert(QStringLiteral("parentXid"), QString::number(rq.parentXid));
        o.insert(QStringLiteral("format"), int(rq.format));
        QFile f(QFile::decodeName(dumpPath));
        if(f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
        }
    }
    const QJsonObject s = QJsonDocument::fromJson(script).object();
    const QString action = s.value(QStringLiteral("action")).toString();
    if(action == QLatin1String("wait")) {
        const int ms = s.value(QStringLiteral("ms")).toInt(2000);
        struct timespec ts = {ms / 1000, long(ms % 1000) * 1000000L};
        nanosleep(&ts, nullptr);
    }
    out->accepted = action == QLatin1String("accept");
    if(out->accepted) {
        for(const QJsonValue& v : s.value(QStringLiteral("files")).toArray()) {
            out->files << v.toString();
        }
        out->selectedFilter = s.value(QStringLiteral("filter")).toString();
    }
    *handled = true;
    return true;
}
#endif

void put(QByteArray* sink, FILE* stream, const QByteArray& bytes) {
    if(sink) {
        sink->append(bytes);
    }
    else if(!bytes.isEmpty()) {
        std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stream);
        std::fflush(stream);
    }
}

int finish(const Request& rq, const Outcome& o, QByteArray* so, QByteArray* se) {
    if(o.accepted && rq.format == OutputFormat::Lines && !linesModeCanCarry(o.files)) {
        put(se, stderr, QByteArrayLiteral("explorerqt: --file-dialog: a chosen path contains a newline; use --print0 or --json\n"));
        return UsageError;
    }
    put(so, stdout, formatResult(rq, o.accepted, o.files, o.selectedFilter));
    return o.accepted ? Accepted : Cancelled;
}

bool isHelp(const Parsed& p) { return p.ok && p.help; }

int reportUsage(const Parsed& p, QByteArray* so, QByteArray* se) {
    if(isHelp(p)) {
        put(so, stdout, p.error.toUtf8());
        return Accepted;
    }
    put(se, stderr, QByteArrayLiteral("explorerqt: --file-dialog: ") + p.error.toUtf8() + QByteArrayLiteral("\nTry: explorerqt --file-dialog --help\n"));
    return UsageError;
}

}  // namespace

int runFileDialogCli(const QStringList& args, QByteArray* stdoutBytes, QByteArray* stderrBytes) {
    const Parsed p = parseArguments(args);
    if(!p.ok || isHelp(p)) {
        return reportUsage(p, stdoutBytes, stderrBytes);
    }
    if(!ExplorerFd::environment().safeText) {
        installFdEnvironment();   // inside an existing QApplication whose owner did not fill it
    }
    Outcome o;
    if(runnerHook()) {
        o = runnerHook()(p.request);
    }
    else {
        o = runRealDialog(p.request);
    }
    return finish(p.request, o, stdoutBytes, stderrBytes);
}

int runFileDialogCli(const QStringList& args) { return runFileDialogCli(args, nullptr, nullptr); }

int runFileDialogCli(int& argc, char** argv) {
    QStringList args;
    for(int i = 1; i < argc; ++i) {
        args << QString::fromLocal8Bit(argv[i]);
    }
    // from the first `--file-dialog` on (anything before it, such as an option of the Qt platform, is not ours)
    int start = 0;
    while(start < args.size() && args.at(start) != QLatin1String("--file-dialog") && !args.at(start).startsWith(QLatin1String("--file-dialog="))) {
        ++start;
    }
    const QStringList ours = args.mid(start);
    const Parsed p = parseArguments(ours);   // before ANY Qt object: a usage error never opens a display
    if(!p.ok || isHelp(p)) {
        return reportUsage(p, nullptr, nullptr);
    }
#ifdef EXPLORER_TEST_HOOKS
    {
        Outcome scripted;
        bool handled = false;
        scriptedOutcome(p.request, &scripted, &handled);
        if(handled) {
            return finish(p.request, scripted, nullptr, nullptr);
        }
    }
#endif
    QApplication app(argc, argv);
    explorerInstallAccessibilityGuard(&app);   // see explorera11yguard.h
    // The icon of the application on the window the other program gets (_NET_WM_ICON) and, through it, on the title glyph: the main app sets it in
    // Application's constructor, this bare QApplication would leave the window manager's generic picture.
    QGuiApplication::setWindowIcon(PCManFM::ExplorerAppIcon::icon());
    QCoreApplication::setApplicationName(QStringLiteral("explorerqt"));
    QCoreApplication::setOrganizationName(QString());
    QGuiApplication::setApplicationDisplayName(QStringLiteral("ExplorerQt"));
    QApplication::setStyle(new PCManFM::ProxyStyle());
    PCManFM::explorerInstallFonts();   // the font of the app, as in the dialogs the app itself opens
    ExplorerMessageBoxFilter::install(&app);
    ExplorerDialogSkin::install(&app);
    PCManFM::ExplorerDnd::installReleaseGuard(&app);   // (files can be dragged out of this dialog too)
    PCManFM::ExplorerPopupWindow::install();   // menus of the chooser are whole on a second monitor too
    ExplorerMessageBoxFilter::setYesNoEscapeIsNo(true);
    // Language, like the app (the portal backend runs this process: a pt-BR user must not see English): EXPLORERQT_LANG, else the language saved in the
    // settings.conf of the default profile / of `--profile NAME` (read only, nothing is created), else the desktop's locale. A language without a
    // catalogue (and C/POSIX) is English, never a half-translated mix.
    QStringList profileArgs{QStringLiteral("explorerqt")};
    profileArgs << args.mid(0, start);
    // The navigation pane is the one of this profile: its libraries, its unpinned places; what is pinned or unpinned here is kept there.
    PCManFM::ExplorerLibraries::setProfile(PCManFM::ExplorerLanguage::profileFromArguments(profileArgs));
    const QString choice = PCManFM::ExplorerLanguage::effectiveForDialog(profileArgs);
    QString locale = PCManFM::ExplorerLanguage::localeName(choice);
    QStringList dirs = PCManFM::Application::translationDirs();
#ifdef EXPLORER_TEST_HOOKS
    if(const QByteArray qmDir = qgetenv("EXPLORERQT_FD_TEST_QMDIR"); !qmDir.isEmpty()) dirs.prepend(QFile::decodeName(qmDir));   // a build tree has no share/explorerqt/translations
#endif
    // w39: only the catalogues named for the language in use are opened (not all ~56 of them)
    if(locale.isEmpty() || (!PCManFM::ExplorerLanguage::hasCatalogue(dirs, locale) && !PCManFM::ExplorerLanguage::hasCatalogue(dirs, locale.section(QLatin1Char('_'), 0, 0)))) {
        locale = PCManFM::ExplorerLanguage::englishCode();
    }
    QLocale::setDefault(QLocale(locale));   // dates and numbers follow the chosen language, as in the main window
    PCManFM::ExplorerLanguage::applyMessagesLocale(choice, locale);   // GIO / libc messages too
    QGuiApplication::setLayoutDirection(PCManFM::ExplorerLanguage::isRightToLeft(locale) ? Qt::RightToLeft : Qt::LeftToRight);
    // Every locale that is neither Portuguese nor English gets the English catalogue as the base (the dialog's own strings are pt-BR in the source), the
    // locale's own entries win where they exist: the same safety net as the main window (Application::installLanguage).
    QTranslator fallback, translator;
    if(!PCManFM::Application::usesSourceLanguageOrEnglish(locale) && PCManFM::Application::loadCatalogue(fallback, QStringLiteral("pcmanfm-qt"), QStringLiteral("en"), dirs)) {
        app.installTranslator(&fallback);
    }
    // The catalogue is loaded for pt* too: the dialog's own strings are pt-BR in the source (no entry: they stay), but the list texts (columns, "File folder",
    // "Text Document") are English in the source and have their pt_BR entries (the main window loads it the same way).
    if(PCManFM::Application::loadCatalogue(translator, QStringLiteral("pcmanfm-qt"), locale, dirs)) {
        app.installTranslator(&translator);
    }
#ifdef EXPLORER_TEST_HOOKS
    // Test builds only: EXPLORERQT_FD_TEST_LANGDUMP=<file> writes what the process resolved (language, locale, the real dialog's title and a few labels)
    // and exits, without showing anything: the language tests need no display.
    if(const QByteArray dump = qgetenv("EXPLORERQT_FD_TEST_LANGDUMP"); !dump.isEmpty()) {
        installFdEnvironment();
        ExplorerFileDialog probe(nullptr, p.request.title, p.request.dir, p.request.filter);
        probe.setAcceptMode(p.request.mode == Mode::Save ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
        QJsonObject o;
        o.insert(QStringLiteral("choice"), choice);
        o.insert(QStringLiteral("locale"), locale);
        o.insert(QStringLiteral("qlocale"), QLocale().name());
        o.insert(QStringLiteral("messages"), PCManFM::ExplorerLanguage::messagesLocale());
        o.insert(QStringLiteral("glibMessage"), QString::fromUtf8(g_dgettext("glib20", "Error opening directory '%s': %s")));   // GIO's own catalogue
        o.insert(QStringLiteral("libcMessage"), QString::fromLocal8Bit(std::strerror(EACCES)));                                  // libc's
        o.insert(QStringLiteral("title"), probe.windowTitle());
        o.insert(QStringLiteral("videos"), QCoreApplication::translate("PCManFM::ExplorerNav", "Vídeos"));
        QFile f(QFile::decodeName(dump));
        if(f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
        f.close();
        if(const int ms = qEnvironmentVariableIntValue("EXPLORERQT_FD_TEST_LANGWAIT_MS"); ms > 0) {   // lets a test look at the process (bus name, sockets) while it is alive
            struct timespec ts = {ms / 1000, long(ms % 1000) * 1000000L};
            nanosleep(&ts, nullptr);
        }
        return Cancelled;
    }
#endif
    // Light / dark, like the app ([Appearance] Theme of the same profile; "system" leaves Qt in charge), before the icons: they pick their scheme from it.
    PCManFM::ExplorerTheme::apply(PCManFM::ExplorerTheme::savedForDialog(profileArgs));
    // Icons, like the app: the theme chosen there ([Appearance] IconTheme of the same profile; Windows = Hayden where the user's verified download has
    // the role, our redraw where not, Fluent last). Read only, never downloads: an invalid / absent cache is Fluent.
#ifdef EXPLORER_TEST_HOOKS
    // Test builds only: EXPLORERQT_FD_TEST_ICONMANIFEST=<manifest.json> replaces the compiled-in manifest (the tests' SYNTHETIC icons have other hashes);
    // every file is still verified against it.
    if(const QByteArray mf = qgetenv("EXPLORERQT_FD_TEST_ICONMANIFEST"); !mf.isEmpty()) {
        QFile file(QFile::decodeName(mf));
        if(file.open(QIODevice::ReadOnly)) {
            const PCManFM::WindowsIcons::Manifest m = PCManFM::WindowsIcons::parseManifest(file.readAll());
            if(m.valid()) PCManFM::WindowsIcons::setManifestForTest(m);
        }
    }
#endif
    {
        QString iconWhy;
        const bool windowsIcons = PCManFM::ExplorerIconTheme::applyForDialog(profileArgs, &iconWhy);
        Q_UNUSED(windowsIcons);
    }
    followLook(profileArgs);
    applyFdDarkFilterMark(profileArgs);
    // The window memory of --remember-key lives in the folder of the profile the dialog already reads (`--profile NAME`, default `default`). The path is only
    // NAMED here: nothing is created (ExplorerFdMemory writes only into a folder that exists and is safe).
    const QString profile = PCManFM::ExplorerLanguage::profileFromArguments(profileArgs);
    const QString conf = PCManFM::Settings::profileDir(profile, true) + QStringLiteral("/settings.conf");
    const bool rememberViews = !QFileInfo(conf).isFile() || QSettings(conf, QSettings::IniFormat).value(QStringLiteral("FolderView/RememberViews"), true).toBool();
    applyFdWheelScroll(profileArgs);
    installFdEnvironment(p.request.rememberKey.isEmpty() ? QString() : PCManFM::Settings::profileDir(profile, false), rememberViews);
    // The parts of the dialog (Fm::FolderView / PathBar / places) need libfm-qt initialised in THIS process (the main window gets it from
    // PCManFM::Application): its icon theme, MIME data, translator and the GIO glue. Created only when a real window will be shown.
    std::unique_ptr<Fm::LibFmQt> libFmQt;
    if(!runnerHook()) {
        libFmQt = std::make_unique<Fm::LibFmQt>();
        installFdThumbnails(profileArgs);   // after libfm is up: the limits go into its config too
    }
    Outcome o;
    if(runnerHook()) {
        o = runnerHook()(p.request);
    }
    else {
        o = runRealDialog(p.request);
    }
    return finish(p.request, o, nullptr, nullptr);
}

}  // namespace ExplorerFdCli
