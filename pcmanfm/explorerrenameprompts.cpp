// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerrenameprompts.h"
#include "explorerundo.h"
#include "explorerlanguage.h"
#include "explorerdatetime.h"
#include "explorerfileicon.h"

#include "explorermessagebox.h"
#include "explorersafetext.h"
#include "explorerwindowshape.h"

#include <libfm-qt6/core/templates.h>
#include <libfm-qt6/createnewmenu.h>
#include <libfm-qt6/fileoperation.h>
#include <libfm-qt6/folderview.h>
#include <libfm-qt6/foldermenu.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/proxyfoldermodel.h>
#include <libfm-qt6/core/folder.h>
#include <libfm-qt6/core/fileinfo.h>

#include <QAbstractItemDelegate>
#include <QAbstractItemView>
#include <QHash>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <vector>
#include <QItemSelectionModel>
#include <QListView>
#include <QMouseEvent>
#include <QScrollBar>
#include <QStyle>
#include <QStyleHints>
#include <QTextDocument>
#include <libfm-qt6/folderitemdelegate.h>
#include "explorercontent.h"
#include <QAction>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QIcon>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLocale>
#include <QMimeDatabase>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QRegularExpression>
#include <QScreen>
#include <QTextCursor>
#include <QTextEdit>
#include <QWindow>

#include <fcntl.h>
#include <gio/gio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace {
// lupdate sees these literals through Tx::tr (Q_DECLARE_TR_FUNCTIONS with an explicit context).
struct Tx {
    Q_DECLARE_TR_FUNCTIONS(ExplorerRenamePrompts)
};

constexpr int kMaxNameBytes = 255;
}  // namespace

namespace ExplorerRename {

// ================================================================== names
QString invalidCharacters() { return QStringLiteral("\\/:*?\"<>|"); }

bool containsInvalidCharacter(const QString& text) {
    const QString bad = invalidCharacters();
    for(const QChar c : text) {
        if(bad.contains(c)) return true;
    }
    return false;
}

QString withoutInvalidCharacters(const QString& text) {
    const QString bad = invalidCharacters();
    QString out;
    out.reserve(text.size());
    for(const QChar c : text) {
        if(!bad.contains(c)) out += c;
    }
    return out;
}

NameProblem nameProblem(const QByteArray& name) {
    if(name.isEmpty()) return NameProblem::Empty;
    if(name == "." || name == "..") return NameProblem::Dots;
    if(name.contains('/')) return NameProblem::Separator;
    if(name.contains('\0')) return NameProblem::Nul;
    if(name.size() > kMaxNameBytes) return NameProblem::TooLong;
    return NameProblem::None;
}

QString numberedName(const QString& base, const QString& extension, int n) {
    if(n < 2) return base + extension;
    return QStringLiteral("%1 (%2)%3").arg(base).arg(n).arg(extension);
}

QString defaultFolderName(int n) { return numberedName(Tx::tr("Nova pasta"), QString(), n); }

QString defaultTextFileName(int n) { return numberedName(Tx::tr("Novo(a) Documento de Texto"), QStringLiteral(".txt"), n); }

QString defaultBitmapFileName(int n) { return numberedName(Tx::tr("Novo(a) Imagem de bitmap"), QStringLiteral(".bmp"), n); }

QString defaultZipFileName(int n) { return numberedName(Tx::tr("Novo(a) Pasta compactada"), QStringLiteral(".zip"), n); }

QString templateBaseName(const QString& displayName) { return Tx::tr("Novo(a) %1").arg(displayName); }   // INFERRED: Windows names every template "Novo(a) <tipo>"

QByteArray newBitmapBytes() {
    // 1 x 1 white pixel, 24 bits, BI_RGB: 14-byte file header + 40-byte BITMAPINFOHEADER + one row padded to 4 bytes = 58 bytes.
    // Windows writes 0 bytes here; image viewers on Linux refuse an empty .bmp, so the new file is the smallest valid one.
    static const unsigned char bytes[] = {
        'B', 'M', 58, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0,
        40, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 24, 0, 0, 0, 0, 0, 4, 0, 0, 0, 0x13, 0x0b, 0, 0, 0x13, 0x0b, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
        0xff, 0xff, 0xff, 0};
    return QByteArray(reinterpret_cast<const char*>(bytes), int(sizeof bytes));
}

QByteArray newZipBytes() {
    // An empty ZIP archive: only the 22-byte End Of Central Directory record (what Windows writes for a new compressed folder).
    QByteArray out("PK\x05\x06", 4);
    out.append(18, '\0');
    return out;
}

QString extensionOf(const QString& name) {
    const int i = name.lastIndexOf(QLatin1Char('.'));
    if(i <= 0 || i == name.size() - 1) return QString();   // none, a dotfile, or a trailing dot
    return name.mid(i);
}

bool extensionChangeNeedsWarning(const QString& oldName, const QString& newName, bool isDir) {
    if(isDir) return false;
    const QString before = extensionOf(oldName);
    if(before.isEmpty()) return false;   // INFERRED: adding an extension to a file that had none does not ask (not measured)
    return before.compare(extensionOf(newName), Qt::CaseInsensitive) != 0;
}

QString suggestFreeName(const QString& typed, bool isDir, const std::function<bool(const QString&)>& exists) {
    const QString ext = isDir ? QString() : extensionOf(typed);
    QString base = typed.left(typed.size() - ext.size());
    static const QRegularExpression trailing(QStringLiteral("\\s\\(\\d+\\)$"));
    base.remove(trailing);
    for(int n = 2; n < 10000; ++n) {
        const QString candidate = numberedName(base, ext, n);
        if(!exists(candidate)) return candidate;
    }
    return typed;
}

// ================================================================== errors
Outcome outcomeForErrno(int err) {
    switch(err) {
    case 0: return Outcome::Ok;
    case EEXIST: case ENOTEMPTY: return Outcome::Exists;
    case EBUSY: case ETXTBSY: case EXDEV: return Outcome::InUse;
    case EACCES: case EPERM: case EROFS: return Outcome::AccessDenied;
    case ENAMETOOLONG: return Outcome::NameTooLong;
    case ENOENT: case ENOTDIR: return Outcome::NotFound;
    case ENOSPC: case EDQUOT: return Outcome::NoSpace;
    case EINVAL: return Outcome::InvalidName;
    default: return Outcome::Other;
    }
}

Outcome outcomeForGError(int domainIsGio, int code) {
    if(!domainIsGio) return Outcome::Other;
    switch(code) {
    case G_IO_ERROR_EXISTS: case G_IO_ERROR_WOULD_MERGE: case G_IO_ERROR_WOULD_RECURSE: case G_IO_ERROR_NOT_EMPTY: return Outcome::Exists;
    case G_IO_ERROR_BUSY: return Outcome::InUse;
    case G_IO_ERROR_PERMISSION_DENIED: case G_IO_ERROR_READ_ONLY: return Outcome::AccessDenied;
    case G_IO_ERROR_FILENAME_TOO_LONG: return Outcome::NameTooLong;
    case G_IO_ERROR_INVALID_FILENAME: return Outcome::InvalidName;
    case G_IO_ERROR_NOT_FOUND: case G_IO_ERROR_NOT_DIRECTORY: return Outcome::NotFound;
    case G_IO_ERROR_NO_SPACE: return Outcome::NoSpace;
    default: return Outcome::Other;
    }
}

static OpResult fromGError(GError* err) {
    OpResult r;
    if(!err) { r.outcome = Outcome::Other; return r; }
    r.outcome = outcomeForGError(err->domain == G_IO_ERROR ? 1 : 0, err->code);
    r.message = QString::fromUtf8(err->message);
    g_error_free(err);
    return r;
}

// ================================================================== file operations
bool pathExists(const Fm::FilePath& dir, const QByteArray& name) {
    const Fm::FilePath child = dir.child(name.constData());
    if(!child) return false;
    GError* err = nullptr;
    GFileInfo* info = g_file_query_info(child.gfile().get(), "standard::type", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, &err);
    if(err) g_error_free(err);
    if(!info) return false;
    g_object_unref(info);
    return true;
}

bool isRealDirectory(const Fm::FilePath& path) {
    if(!path) return false;
    GError* err = nullptr;
    GFileInfo* info = g_file_query_info(path.gfile().get(), "standard::type", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, &err);
    if(err) g_error_free(err);
    if(!info) return false;
    const bool dir = g_file_info_get_file_type(info) == G_FILE_TYPE_DIRECTORY;   // a symbolic link reports G_FILE_TYPE_SYMBOLIC_LINK here
    g_object_unref(info);
    return dir;
}

OpResult createEntry(CreateKind kind, const Fm::FilePath& dir, QString baseName, QString extension, const Fm::FilePath& templ) {
    OpResult r;
    if(kind == CreateKind::Folder && baseName.isEmpty()) baseName = Tx::tr("Nova pasta");
    if(kind == CreateKind::TextFile) {
        if(baseName.isEmpty()) baseName = Tx::tr("Novo(a) Documento de Texto");
        if(extension.isEmpty()) extension = QStringLiteral(".txt");
    }
    if(kind == CreateKind::Bitmap) {
        if(baseName.isEmpty()) baseName = Tx::tr("Novo(a) Imagem de bitmap");
        if(extension.isEmpty()) extension = QStringLiteral(".bmp");
    }
    if(kind == CreateKind::ZipFolder) {
        if(baseName.isEmpty()) baseName = Tx::tr("Novo(a) Pasta compactada");
        if(extension.isEmpty()) extension = QStringLiteral(".zip");
    }
    if(!dir) { r.outcome = Outcome::Other; return r; }
    for(int n = 1; n < 10000; ++n) {
        const QByteArray name = numberedName(baseName, extension, n).toUtf8();
        if(const NameProblem problem = nameProblem(name); problem != NameProblem::None) {   // a template's own name must not leave the folder ("a/b", "..")
            r.outcome = problem == NameProblem::TooLong ? Outcome::NameTooLong : Outcome::InvalidName;
            return r;
        }
        const Fm::FilePath child = dir.child(name.constData());
        if(!child) { r.outcome = Outcome::Other; return r; }
        GError* err = nullptr;
        bool ok = false;
        switch(kind) {
        case CreateKind::Folder:
            ok = g_file_make_directory(child.gfile().get(), nullptr, &err);
            break;
        case CreateKind::TextFile:
        case CreateKind::Bitmap:
        case CreateKind::ZipFolder:
            // g_file_create = open(O_CREAT | O_EXCL) on a local file: an existing name (a symbolic link too, even a dangling one) fails with
            // G_IO_ERROR_EXISTS and is never followed nor overwritten; the mode is 0666 minus the umask.
            if(GFileOutputStream* stream = g_file_create(child.gfile().get(), G_FILE_CREATE_NONE, nullptr, &err)) {
                const QByteArray bytes = kind == CreateKind::Bitmap ? newBitmapBytes() : kind == CreateKind::ZipFolder ? newZipBytes() : QByteArray();
                gsize written = 0;
                ok = bytes.isEmpty() || g_output_stream_write_all(G_OUTPUT_STREAM(stream), bytes.constData(), gsize(bytes.size()), &written, nullptr, &err);
                if(!g_output_stream_close(G_OUTPUT_STREAM(stream), nullptr, ok ? &err : nullptr)) ok = false;
                g_object_unref(stream);
                if(!ok) {   // a half-written file of ours (disk full...): take it away, report the error
                    g_file_delete(child.gfile().get(), nullptr, nullptr);
                    if(!err) { r.outcome = Outcome::Other; return r; }
                    return fromGError(err);
                }
            }
            break;
        case CreateKind::FromTemplate:
            // No G_FILE_COPY_OVERWRITE: an existing name fails with G_IO_ERROR_EXISTS and the next number is tried.
            ok = templ && g_file_copy(templ.gfile().get(), child.gfile().get(), G_FILE_COPY_TARGET_DEFAULT_PERMS, nullptr, nullptr, nullptr, &err);
            break;
        }
        if(ok) {
            ExplorerUndo::recordCreated(child);   // Ctrl+Z history (Novo)
            r.name = name;
            r.path = child;
            return r;
        }
        if(err && err->domain == G_IO_ERROR && err->code == G_IO_ERROR_EXISTS) {
            g_error_free(err);
            continue;
        }
        return fromGError(err);
    }
    r.outcome = Outcome::Exists;
    return r;
}

OpResult renameEntry(const Fm::FilePath& path, const QByteArray& newName) {
    OpResult r;
    const NameProblem problem = nameProblem(newName);
    if(problem != NameProblem::None) {
        r.outcome = problem == NameProblem::TooLong ? Outcome::NameTooLong : Outcome::InvalidName;
        return r;
    }
    const Fm::FilePath parent = path.parent();
    const Fm::FilePath dest = parent ? parent.child(newName.constData()) : Fm::FilePath();
    if(!dest) { r.outcome = Outcome::Other; return r; }
    if(path.isNative()) {
        const auto from = path.localPath();
        const auto to = dest.localPath();
        int rc = -1;
#ifdef RENAME_NOREPLACE
        rc = renameat2(AT_FDCWD, from.get(), AT_FDCWD, to.get(), RENAME_NOREPLACE);
#else
        errno = EINVAL;
#endif
        int err = rc == 0 ? 0 : errno;
        struct stat a, b;
        const bool sameInode = rc != 0 && lstat(from.get(), &a) == 0 && lstat(to.get(), &b) == 0 && a.st_dev == b.st_dev && a.st_ino == b.st_ino;
        const bool caseOnly = sameInode && QString::fromUtf8(path.baseName().get()).compare(QString::fromUtf8(newName), Qt::CaseInsensitive) == 0;
        if(rc != 0 && (err == EINVAL || err == ENOSYS || err == EOPNOTSUPP || (err == EEXIST && caseOnly))) {
            // A file system without RENAME_NOREPLACE: refuse an existing target ourselves (lstat, narrow race window) -- except the same
            // entry under another case, which is the case-only rename of a case-insensitive file system.
            if(caseOnly || lstat(to.get(), &b) != 0) {
                rc = ::rename(from.get(), to.get());
                err = rc == 0 ? 0 : errno;
            }
            else {
                err = EEXIST;
            }
        }
        if(rc == 0) {
            r.name = newName;
            r.path = dest;
            return r;
        }
        r.err = err;
        r.outcome = outcomeForErrno(err);
        r.message = QString::fromLocal8Bit(strerror(err));
        return r;
    }
    GError* err = nullptr;
    GFile* renamed = g_file_set_display_name(path.gfile().get(), newName.constData(), nullptr, &err);
    if(renamed) {
        g_object_unref(renamed);
        r.name = newName;
        r.path = dest;
        return r;
    }
    return fromGError(err);
}

static RenameFn gRenameOverride;
void setRenameOverrideForTests(RenameFn fn) { gRenameOverride = std::move(fn); }
static OpResult performRename(const Fm::FilePath& path, const QByteArray& name) {
    OpResult r = gRenameOverride ? gRenameOverride(path, name) : renameEntry(path, name);
    if(r.ok() && r.path) ExplorerUndo::recordRename(path, r.path);   // success path of the commit: Ctrl+Z history
    return r;
}

// ================================================================== boxes
FileFacts factsOf(const Fm::FilePath& path) {
    FileFacts f;
    if(!path) return f;
    GError* err = nullptr;
    GFileInfo* info = g_file_query_info(path.gfile().get(),
        "standard::display-name,standard::type,standard::size,standard::content-type,time::modified,time::created", G_FILE_QUERY_INFO_NONE, nullptr, &err);
    if(err) g_error_free(err);
    f.name = ExplorerSafeText::safeName(info ? QString::fromUtf8(g_file_info_get_display_name(info)) : QString::fromUtf8(path.baseName().get()));
    if(!info) return f;
    f.isDir = g_file_info_get_file_type(info) == G_FILE_TYPE_DIRECTORY;
    f.size = f.isDir ? -1 : qint64(g_file_info_get_size(info));
    if(const char* ct = g_file_info_get_content_type(info)) {
        char* desc = g_content_type_get_description(ct);
        f.type = f.isDir ? Tx::tr("Pasta de arquivos") : PCManFM::ExplorerLanguage::mimeDescription(QString::fromUtf8(ct), QString::fromUtf8(desc));
        g_free(desc);
    }
    auto when = [&](const char* attr) {
        if(!g_file_info_has_attribute(info, attr)) return QString();
        const QDateTime dt = QDateTime::fromSecsSinceEpoch(qint64(g_file_info_get_attribute_uint64(info, attr)));
        return PCManFM::explorerShortDateTime(dt);
    };
    f.modified = when("time::modified");
    f.created = when("time::created");
    if(f.created.isEmpty()) f.created = f.modified;   // INFERRED: a file system without a birth time shows the modification time
    g_object_unref(info);
    QIcon icon;
    if(const auto local = path.localPath()) {
        const QMimeType mime = QMimeDatabase().mimeTypeForFile(QString::fromLocal8Bit(local.get()), QMimeDatabase::MatchDefault);
        icon = PCManFM::ExplorerFileIcon::fromContentType(f.isDir ? QStringLiteral("inode/directory") : mime.name());   // as the file list draws it
    }
    if(!icon.isNull()) f.icon = icon.pixmap(QSize(60, 60));
    return f;
}

QString processHolding(const Fm::FilePath& path) {
    if(!path || !path.isNative()) return QString();
    const QByteArray target = QByteArray(path.localPath().get());
    if(target.isEmpty()) return QString();
    const QByteArray inside = target + '/';
    const pid_t self = getpid();
    const uid_t me = getuid();
    int pids = 0;
    const QStringList entries = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for(const QString& entry : entries) {
        bool numeric = false;
        const int pid = entry.toInt(&numeric);
        if(!numeric || pid == self || ++pids > 4000) continue;
        struct stat st;
        const QByteArray proc = "/proc/" + entry.toLatin1();
        if(stat(proc.constData(), &st) != 0 || st.st_uid != me) continue;
        auto holds = [&](const QByteArray& link, bool prefixOk) {
            char buf[4096];
            const ssize_t n = readlink(link.constData(), buf, sizeof(buf) - 1);
            if(n <= 0) return false;
            const QByteArray dest(buf, int(n));
            return dest == target || (prefixOk && dest.startsWith(inside));
        };
        bool found = holds(proc + "/cwd", true) || holds(proc + "/exe", false);
        if(!found) {
            const QStringList fds = QDir(QString::fromLatin1(proc + "/fd")).entryList(QDir::NoDotAndDotDot | QDir::System);
            int count = 0;
            for(const QString& fd : fds) {
                if(++count > 256) break;
                if(holds(proc + "/fd/" + fd.toLatin1(), false)) { found = true; break; }
            }
        }
        if(found) {
            QFile comm(QString::fromLatin1(proc + "/comm"));
            if(comm.open(QIODevice::ReadOnly)) return QString::fromLocal8Bit(comm.readAll()).trimmed();
        }
    }
    return QString();
}

static ExplorerMessageBox* newBox(QWidget* parent, ExplorerMessageBox::Profile profile, ExplorerMessageBox::Severity sev, const QString& title) {
    auto* box = new ExplorerMessageBox(parent);
    box->setProfile(profile);
    box->setSeverity(sev);
    box->setTitle(title);
    // File names (and GIO messages that quote them) fill these boxes: they are text, never HTML (an AutoText label would render "<b>x</b>" and
    // the engine's labels open links).
    box->setTextFormat(Qt::PlainText);
    return box;
}

// Yes (default, Alt+S) / No (Alt+N): explicit texts, ids = the QMessageBox ones so exec() answers QMessageBox::Yes / No.
static void yesNo(ExplorerMessageBox* box, bool escapeIsNo) {
    box->addButton(Tx::tr("&Sim"), ExplorerMessageBox::Role::Accept, QMessageBox::Yes);
    box->addButton(Tx::tr("&Não"), ExplorerMessageBox::Role::Reject, QMessageBox::No);
    box->setDefaultButton(QMessageBox::Yes);
    box->setEscapeButton(escapeIsNo ? int(QMessageBox::No) : -2);   // -2: none (M-C measured Esc doing nothing; the owner asked for Esc = No)
}

std::unique_ptr<ExplorerMessageBox> extensionChangeBox(QWidget* parent) {
    // MEASURED (M-C, 544 x 148): the same box for a changed and for a removed extension; Yes (default) / No; Esc does not close it.
    std::unique_ptr<ExplorerMessageBox> box(newBox(parent, ExplorerMessageBox::Profile::Shell, ExplorerMessageBox::Severity::Warning, Tx::tr("Renomear")));
    box->setAppearance(ExplorerMessageBox::Appearance::Light);   // measured: white body even in the dark theme
    box->setText(Tx::tr("Se a extensão de um nome de arquivo for alterada, o arquivo poderá se tornar inutilizável."));
    box->setInformativeText(Tx::tr("Tem certeza de que deseja alterá-la?"));
    yesNo(box.get(), true);   // owner's request (divergence from M-C, where Esc does nothing): Esc / X = No, the edit ends with the old name
    return box;
}

// Greedy word wrap with hard line breaks: the engine would let the instruction run up to its 480 px column, Windows' box is 352 px wide and wraps
// it at ~326 px (M-C: three lines). The engine sizes the box from the longest line.
static QString wrapped(const QString& text, qreal pointScale, int widthPx) {
    QFont f = QApplication::font();
    f.setPointSizeF(f.pointSizeF() * pointScale);
    const QFontMetrics fm(f);
    QStringList lines;
    QString line;
    for(const QString& word : text.split(QLatin1Char(' '), Qt::SkipEmptyParts)) {
        const QString trial = line.isEmpty() ? word : line + QLatin1Char(' ') + word;
        if(!line.isEmpty() && fm.horizontalAdvance(trial) > widthPx) {
            lines << line;
            line = word;
        }
        else {
            line = trial;
        }
    }
    if(!line.isEmpty()) lines << line;
    return lines.join(QLatin1Char('\n'));
}

std::unique_ptr<ExplorerMessageBox> renameExistsBox(QWidget* parent, const QString& oldName, const QString& suggested, bool isDir, bool targetIsDir) {
    // MEASURED (M-C, 352 x 191) for a file: "Renomear Arquivo", blue instruction + "Já há um arquivo com o mesmo nome neste local.", Yes (default) / No.
    // INFERRED: the folder title and the wording when the name taken is a folder.
    std::unique_ptr<ExplorerMessageBox> box(newBox(parent, ExplorerMessageBox::Profile::Shell, ExplorerMessageBox::Severity::None,
                                                   isDir ? Tx::tr("Renomear Pasta") : Tx::tr("Renomear Arquivo")));
    box->setAppearance(ExplorerMessageBox::Appearance::Light);   // measured: identical in light and dark
    box->setInstruction(true);
    box->setText(wrapped(Tx::tr("Deseja renomear \"%1\" como \"%2\"?").arg(ExplorerSafeText::safeName(oldName), ExplorerSafeText::safeName(suggested)), 4.0 / 3.0, 326));
    box->setInformativeText(targetIsDir ? Tx::tr("Já há uma pasta com o mesmo nome neste local.") : Tx::tr("Já há um arquivo com o mesmo nome neste local."));
    yesNo(box.get(), true);   // owner's request (divergence from M-C): Esc / X = No
    return box;
}

std::unique_ptr<ExplorerMessageBox> mergeFolderBox(QWidget* parent, const FileFacts& existing, const FileFacts& moving) {
    // MEASURED (M-C, 482 x 358, TaskDialog of the shell): both folders with their creation date. The engine draws ONE thumbnail: the second folder is
    // a text block under "por este?" (lacuna declared in docs/fidelity/rename-inline.md).
    std::unique_ptr<ExplorerMessageBox> box(newBox(parent, ExplorerMessageBox::Profile::Confirm, ExplorerMessageBox::Severity::Warning, Tx::tr("Confirmar substituição de pasta")));
    box->setText(Tx::tr("Este destino já contém uma pasta chamada '%1'.").arg(ExplorerSafeText::safeName(existing.name)));
    box->setInformativeText(Tx::tr("Se houver arquivos com os mesmos nomes, você será indagado se deseja substituí-los.\n\nAinda deseja mesclar esta pasta"));
    box->setDataLines({ExplorerSafeText::safeName(existing.name), Tx::tr("Data da criação: %1").arg(existing.created), Tx::tr("por este?"),
                       ExplorerSafeText::safeName(moving.name), Tx::tr("Data da criação: %1").arg(moving.created)}, existing.icon);
    yesNo(box.get(), true);   // measured: the X is enabled
    return box;
}

static void retryCancel(ExplorerMessageBox* box) {
    const int retry = box->addButton(Tx::tr("&Tentar novamente"), ExplorerMessageBox::Role::Accept, ExplorerMessageBoxSpec::kFirstNamedId);
    const int cancel = box->addButton(Tx::tr("Cancelar"), ExplorerMessageBox::Role::Reject, ExplorerMessageBoxSpec::kFirstNamedId + 1);
    box->setDefaultButton(retry);
    box->setEscapeButton(cancel);
}

std::unique_ptr<ExplorerMessageBox> inUseBox(QWidget* parent, const FileFacts& item, const QString& holder) {
    // MEASURED (M-C, 482 x 227): "Arquivo em Uso" / "Pasta em Uso", Tentar novamente (default) / Cancel (Esc), data of the item.
    // The holder's name is what Windows prints ("aberto em Windows PowerShell"); without one (not found in /proc) the wording of the folder box is used.
    std::unique_ptr<ExplorerMessageBox> box(newBox(parent, ExplorerMessageBox::Profile::Confirm, ExplorerMessageBox::Severity::Warning,
                                                   item.isDir ? Tx::tr("Pasta em Uso") : Tx::tr("Arquivo em Uso")));
    if(item.isDir) {
        box->setText(Tx::tr("A ação não pode ser concluída porque o arquivo ou a pasta está aberto em outro programa."));
        box->setInformativeText(Tx::tr("Feche o arquivo ou a pasta e tente novamente."));
        box->setDataLines({ExplorerSafeText::safeName(item.name), Tx::tr("Data da criação: %1").arg(ExplorerSafeText::safeName(item.created))}, item.icon);
    }
    else {
        box->setText(holder.isEmpty() ? Tx::tr("A ação não pode ser concluída porque o arquivo está aberto em outro programa.")
                                      : Tx::tr("A ação não pode ser concluída porque o arquivo está aberto em %1.").arg(ExplorerSafeText::safeName(holder)));
        box->setInformativeText(Tx::tr("Feche o arquivo e tente novamente."));
        box->setDataLines({ExplorerSafeText::safeName(item.name), Tx::tr("Tipo: %1").arg(ExplorerSafeText::safeName(item.type)),
                           Tx::tr("Tamanho: %1").arg(item.size == 1 ? Tx::tr("1 byte") : Tx::tr("%1 bytes").arg(QLocale().toString(item.size))),
                           Tx::tr("Data de modificação: %1").arg(ExplorerSafeText::safeName(item.modified))}, item.icon);
    }
    retryCancel(box.get());
    return box;
}

std::unique_ptr<ExplorerMessageBox> accessDeniedBox(QWidget* parent, const FileFacts& item, bool creating) {
    // MEASURED (M-D): "Acesso Negado à Pasta de Destino" / "Você precisa de permissão para executar esta ação" / name + creation date / Tentar novamente,
    // Cancel. For renaming the title is INFERRED (the measured one is the destination folder of a copy).
    std::unique_ptr<ExplorerMessageBox> box(newBox(parent, ExplorerMessageBox::Profile::Confirm, ExplorerMessageBox::Severity::Warning,
                                                   creating ? Tx::tr("Acesso Negado à Pasta de Destino")
                                                            : (item.isDir ? Tx::tr("Acesso à Pasta Negado") : Tx::tr("Acesso ao Arquivo Negado"))));
    box->setText(Tx::tr("Você precisa de permissão para executar esta ação"));
    box->setDataLines({ExplorerSafeText::safeName(item.name), Tx::tr("Data da criação: %1").arg(ExplorerSafeText::safeName(item.created))}, item.icon);
    retryCancel(box.get());
    return box;
}

std::unique_ptr<ExplorerMessageBox> failureBox(QWidget* parent, Outcome outcome, const QString& detail, bool creating) {
    // INFERRED (not measured): Windows' own wording is used where it is known, a single OK button.
    QString text;
    switch(outcome) {
    case Outcome::NameTooLong: text = Tx::tr("O nome do arquivo é muito longo."); break;
    case Outcome::NotFound: text = Tx::tr("O item não foi encontrado. Verifique o local do item e tente novamente."); break;
    case Outcome::NoSpace: text = Tx::tr("Não há espaço suficiente no disco para concluir esta operação."); break;
    default: text = detail.isEmpty() ? Tx::tr("Não foi possível concluir a operação.") : ExplorerSafeText::safeName(detail); break;
    }
    std::unique_ptr<ExplorerMessageBox> box(newBox(parent, ExplorerMessageBox::Profile::Win32, ExplorerMessageBox::Severity::Warning,
                                                   creating ? Tx::tr("Novo") : Tx::tr("Renomear")));
    box->setText(text);
    box->addButton(Tx::tr("OK"), ExplorerMessageBox::Role::Accept, QMessageBox::Ok);
    box->setDefaultButton(QMessageBox::Ok);
    box->setEscapeButton(QMessageBox::Ok);
    return box;
}

// Several items renamed in one go and the batch stopped half way: what was renamed stays, the box says which item failed and which were not tried.
std::unique_ptr<ExplorerMessageBox> partialRenameBox(QWidget* parent, int renamed, int total, const QString& failed, const QStringList& untried) {
    constexpr int kListed = 6;
    QString text = Tx::tr("Nem todos os itens foram renomeados (%1 de %2).").arg(renamed).arg(total)
                   + QStringLiteral("\n") + Tx::tr("Não foi possível renomear: %1").arg(ExplorerSafeText::safeName(failed));
    if(!untried.isEmpty()) {
        QStringList shown;
        for(int i = 0; i < untried.size() && i < kListed; ++i) shown << ExplorerSafeText::safeName(untried[i]);
        QString list = shown.join(QStringLiteral(", "));
        if(untried.size() > kListed) list += QStringLiteral(", ") + Tx::tr("e mais %1").arg(untried.size() - kListed);
        text += QStringLiteral("\n") + Tx::tr("Não foram tentados: %1").arg(list);
    }
    text += QStringLiteral("\n") + Tx::tr("Os itens já renomeados continuam com o novo nome.");
    std::unique_ptr<ExplorerMessageBox> box(newBox(parent, ExplorerMessageBox::Profile::Win32, ExplorerMessageBox::Severity::Warning, Tx::tr("Renomear")));
    box->setText(text);
    box->addButton(Tx::tr("OK"), ExplorerMessageBox::Role::Accept, QMessageBox::Ok);
    box->setDefaultButton(QMessageBox::Ok);
    box->setEscapeButton(QMessageBox::Ok);
    return box;
}

// ================================================================== balloon
static int gBalloonDurationMs = NameBalloon::kDefaultDurationMs;
void NameBalloon::setDurationMs(int ms) { gBalloonDurationMs = ms > 0 ? ms : kDefaultDurationMs; }

NameBalloon::NameBalloon(QWidget* editor)
    : QWidget(editor, Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint) {
    setObjectName(QStringLiteral("explorerNameBalloon"));
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    setFont(QApplication::font());   // the application's UI font (and its scale), not whatever the list's style sheet gave the editor
    composited_ = PCManFM::ExplorerWindowShape::compositorPresent();
    if(composited_) setAttribute(Qt::WA_TranslucentBackground);
    editor_ = editor;
    timer_.setSingleShot(true);
    connect(&timer_, &QTimer::timeout, this, &QWidget::hide);
    if(editor) editor->installEventFilter(this);
}

NameBalloon::~NameBalloon() = default;

QStringList NameBalloon::lines() const {
    return {Tx::tr("Os nomes de arquivo não podem conter nenhum dos seguintes caracteres:"),
            QStringLiteral("\\ / : * ? \" < > |")};
}

QSize NameBalloon::bodySize() const {
    const QFontMetrics fm(font());
    int w = kBodyWidth;
    for(const QString& l : lines()) w = qMax(w, fm.horizontalAdvance(l) + 24);   // textfit: the body grows with a wider font / translation
    return QSize(w, qMax(kBodyHeight, 2 * linePitch() + 16));
}

int NameBalloon::linePitch() const {
    const int h = QFontMetrics(font()).height();
    return h <= 17 ? 15 : h;   // Segoe UI's 15 px lines (46 px body) as long as the font is not taller than Selawik's 17
}

QMargins NameBalloon::margins() const {
    return composited_ ? QMargins(10, kArrow + 4, 10, 10) : QMargins(0, kArrow, 0, 0);
}

QRect NameBalloon::bodyRect() const {
    const QMargins m = margins();
    const QSize s = bodySize();
    // Window coordinates: the body sits under the arrow (below) or above it (flipped).
    const int y = above_ ? (composited_ ? 4 : 0) : m.top();
    return QRect(mapToGlobal(QPoint(m.left(), y)), s);
}

QPoint NameBalloon::arrowTip() const {
    const QRect b = bodyRect();
    return above_ ? QPoint(b.left() + kArrowX, b.bottom() + 1 + kArrow) : QPoint(b.left() + kArrowX, b.top() - kArrow);
}

void NameBalloon::place() {
    if(!editor_) return;
    const QMargins m = margins();
    const QSize body = bodySize();
    const QRect e(editor_->mapToGlobal(QPoint(0, 0)), editor_->size());
    QScreen* screen = editor_->screen() ? editor_->screen() : QGuiApplication::primaryScreen();
    const QRect avail = screen ? screen->availableGeometry() : QRect(0, 0, 4000, 4000);
    int bodyLeft = e.left() + kOffsetX;
    above_ = false;
    int bodyTop = e.bottom() + 1 + kGapBelowEditor;
    if(bodyTop + body.height() > avail.bottom() + 1) {   // no room under the editor: above it, the arrow points down
        above_ = true;
        bodyTop = e.top() - kGapBelowEditor - body.height();
    }
    bodyLeft = qBound(avail.left(), bodyLeft, qMax(avail.left(), avail.right() + 1 - body.width()));
    const int winW = m.left() + body.width() + m.right();
    const int winH = (above_ ? 0 : m.top()) + body.height() + (above_ ? kArrow + 4 : 0) + m.bottom();
    const int originY = above_ ? bodyTop - (composited_ ? 4 : 0) : bodyTop - m.top();
    setFixedSize(winW, winH);
    move(bodyLeft - m.left(), originY);
    // The arrow always points at x = editor.x + 50 (body.x + 16) unless the body had to be shifted to stay on the screen.
    if(!composited_) {
        QPainterPath p;
        const qreal x0 = m.left(), y0 = above_ ? 0 : m.top();
        p.addRoundedRect(QRectF(x0, y0, body.width(), body.height()), kRadius, kRadius);
        QPainterPath arrow;
        if(above_) arrow.addPolygon(QPolygonF({QPointF(x0 + kArrowX, y0 + body.height() - 1), QPointF(x0 + kArrowX, y0 + body.height() + kArrow), QPointF(x0 + kArrowX + kArrow, y0 + body.height() - 1)}));
        else arrow.addPolygon(QPolygonF({QPointF(x0 + kArrowX, y0 + 1), QPointF(x0 + kArrowX, y0 - kArrow), QPointF(x0 + kArrowX + kArrow, y0 + 1)}));
        setMask(QRegion((p | arrow).toFillPolygon().toPolygon()));
    }
}

void NameBalloon::showUnder(QWidget* editor) {
    if(editor) editor_ = editor;
    place();
    show();
    raise();
    timer_.start(gBalloonDurationMs);
    update();
}

bool NameBalloon::eventFilter(QObject* watched, QEvent* event) {
    if(watched == editor_) {
        switch(event->type()) {
        case QEvent::Move: case QEvent::Resize:
            if(isVisible()) place();
            break;
        case QEvent::Hide: case QEvent::Close: case QEvent::DeferredDelete:
            hide();
            break;
        default: break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void NameBalloon::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QMargins m = margins();
    const QSize body = bodySize();
    const qreal x0 = m.left(), y0 = above_ ? (composited_ ? 4 : 0) : m.top();
    const QRectF rect(x0, y0, body.width(), body.height());
    QPainterPath shape;
    shape.addRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), kRadius, kRadius);
    QPainterPath arrow;
    if(above_) {
        arrow.addPolygon(QPolygonF({QPointF(x0 + kArrowX + 0.5, rect.bottom() - 1), QPointF(x0 + kArrowX + 0.5, rect.bottom() + kArrow - 0.5), QPointF(x0 + kArrowX + kArrow, rect.bottom() - 1)}));
    }
    else {
        arrow.addPolygon(QPolygonF({QPointF(x0 + kArrowX + 0.5, rect.top() + 1), QPointF(x0 + kArrowX + 0.5, rect.top() - kArrow + 0.5), QPointF(x0 + kArrowX + kArrow, rect.top() + 1)}));
    }
    shape = shape.united(arrow);
    if(composited_) {   // ~5 px of shadow under the body (measured: #0E0E0E .. #191919 on the dark background)
        for(int i = 5; i >= 1; --i) {
            QPainterPath s = shape.translated(0, i);
            p.fillPath(s, QColor(0, 0, 0, 14));
        }
    }
    p.setPen(QPen(Qt::black, 1));
    p.setBrush(Qt::white);
    p.drawPath(shape);
    p.setPen(Qt::black);
    const QStringList text = lines();
    const int pitch = linePitch();
    const QRectF l1(x0 + 12, y0 + 9, body.width() - 24, pitch);
    p.drawText(l1, Qt::AlignLeft | Qt::AlignVCenter, text.value(0));
    const QRectF l2(x0 + 12, y0 + 9 + pitch, body.width() - 24, pitch);
    p.drawText(l2, Qt::AlignHCenter | Qt::AlignVCenter, text.value(1));
}

NameBalloon* balloonOf(QWidget* editor) { return editor ? editor->findChild<NameBalloon*>() : nullptr; }

// ================================================================== commit
namespace {
// Owner's request (docs/fidelity/rename-inline.md §9): a box of the rename that is open when the window (or the box) is minimized closes as its
// cancel answer, so the edit ends with the old name. Watches only while the box runs; nothing in between.
class MinimizeAnswers final : public QObject {
public:
    MinimizeAnswers(ExplorerMessageBox* box, QWidget* dialogParent, int cancelId) : box_(box), cancelId_(cancelId) {
        box->installEventFilter(this);
        if(dialogParent && dialogParent->window()) {
            window_ = dialogParent->window();
            window_->installEventFilter(this);
        }
    }
    ~MinimizeAnswers() override {
        if(box_) box_->removeEventFilter(this);
        if(window_) window_->removeEventFilter(this);
    }
protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(event->type() == QEvent::WindowStateChange && box_ && box_->isVisible()) {
            auto* w = qobject_cast<QWidget*>(watched);
            if(w && w->isMinimized()) box_->done(cancelId_);
        }
        return QObject::eventFilter(watched, event);
    }
private:
    QPointer<ExplorerMessageBox> box_;
    QPointer<QWidget> window_;
    int cancelId_;
};
}  // namespace

// exec() of a rename box; minimizing the window answers `cancelId`.
static int execBox(ExplorerMessageBox* box, QWidget* dialogParent, int cancelId) {
    MinimizeAnswers watch(box, dialogParent, cancelId);
    if(dialogParent && dialogParent->window() && dialogParent->window()->isMinimized()) return cancelId;   // already minimized: nobody to ask
    return box->exec();
}
static bool askYesNo(std::unique_ptr<ExplorerMessageBox> box, QWidget* dialogParent) { return execBox(box.get(), dialogParent, QMessageBox::No) == QMessageBox::Yes; }

namespace {
// Moves the content of the folder being renamed into the existing folder with the same name (through the transfer engine: its conflict dialog asks
// before anything is replaced), then removes the emptied source. g_file_delete refuses a folder that still has something in it.
void startMerge(const Fm::FilePath& source, const Fm::FilePath& target, QWidget* parent) {
    // Only REAL folders merge: enumerating a symbolic link follows it, and the content of whatever folder it points at would be moved.
    if(!isRealDirectory(source) || !isRealDirectory(target)) return;
    Fm::FilePathList children;
    GError* err = nullptr;
    GFileEnumerator* en = g_file_enumerate_children(source.gfile().get(), "standard::name", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, &err);
    if(err) g_error_free(err);
    if(en) {
        while(GFileInfo* info = g_file_enumerator_next_file(en, nullptr, nullptr)) {
            children.push_back(source.child(g_file_info_get_name(info)));
            g_object_unref(info);
        }
        g_object_unref(en);
    }
    GFile* src = G_FILE(g_object_ref(source.gfile().get()));
    auto removeSource = [src] {
        GError* e = nullptr;
        g_file_delete(src, nullptr, &e);
        if(e) g_error_free(e);
        g_object_unref(src);
    };
    if(children.empty()) {
        removeSource();
        return;
    }
    Fm::FileOperation* op = Fm::FileOperation::moveFiles(children, target, parent);
    if(op) QObject::connect(op, &Fm::FileOperation::finished, op, removeSource);
    else removeSource();
}
}  // namespace

CommitResult commitRename(QWidget* dialogParent, const Fm::FilePath& path, bool isDir, const QString& oldName, const QString& newName,
                          Fm::FilePath* finalPath, NameProblem* problemOut) {
    // Owner's request (divergence from M-C, docs/fidelity/rename-inline.md §9): a name refused through a BOX (taken, merge declined, extension
    // change declined, too long, in use) that the user answers with No / Cancel / OK / Esc / X / minimizing ends the edit: Cancelled, the
    // item keeps its old name. Windows keeps the editor open there. A name refused with the balloon only (".", "..") keeps the editor open.
    if(problemOut) *problemOut = NameProblem::None;
    if(newName == oldName) return CommitResult::Unchanged;
    QByteArray bytes = newName.toUtf8();
    const NameProblem problem = nameProblem(bytes);
    if(problem == NameProblem::TooLong) {   // the balloon names the forbidden characters: a long name gets the box of the file system's own refusal
        execBox(failureBox(dialogParent, Outcome::NameTooLong, QString(), false).get(), dialogParent, QMessageBox::Ok);
        return CommitResult::Cancelled;
    }
    if(problem != NameProblem::None) {
        if(problemOut) *problemOut = problem;
        return problem == NameProblem::Empty ? CommitResult::Cancelled : CommitResult::KeepEditing;
    }
    if(extensionChangeNeedsWarning(oldName, newName, isDir) && !askYesNo(extensionChangeBox(dialogParent), dialogParent)) return CommitResult::Cancelled;
    const Fm::FilePath parent = path.parent();
    QString typed = newName;
    for(int attempt = 0; attempt < 8; ++attempt) {
        const OpResult r = performRename(path, bytes);
        switch(r.outcome) {
        case Outcome::Ok:
            if(finalPath) *finalPath = r.path;
            return CommitResult::Done;
        case Outcome::Exists: {
            const Fm::FilePath target = parent.child(bytes.constData());
            FileFacts existing = factsOf(target);
            // factsOf (like libfm's isDir) follows links: a link to a folder looks like a folder. Merging is for a real folder on BOTH sides (lstat, no
            // link followed); a link on either side, pending or not, only gets the taken-name box (never merged, never replaced).
            const bool sourceIsLink = !isRealDirectory(path);
            const bool existingLooksLikeAFolder = existing.isDir;                       // what the user sees: a link to a folder is a folder (the box's wording)
            const bool existingIsRealFolder = existing.isDir && isRealDirectory(target);
            existing.isDir = existingIsRealFolder;
            if(isDir && !sourceIsLink && existing.isDir) {
                FileFacts moving = factsOf(path);
                if(!askYesNo(mergeFolderBox(dialogParent, existing, moving), dialogParent)) return CommitResult::Cancelled;
                startMerge(path, target, dialogParent);
                if(finalPath) *finalPath = target;
                return CommitResult::Done;
            }
            const QString suggested = suggestFreeName(typed, isDir, [&](const QString& n) { return pathExists(parent, n.toUtf8()); });
            if(!askYesNo(renameExistsBox(dialogParent, oldName, suggested, isDir && !sourceIsLink, existingLooksLikeAFolder), dialogParent)) return CommitResult::Cancelled;
            typed = suggested;
            bytes = suggested.toUtf8();
            continue;   // never replaces: the suggestion is renamed with the same no-replace call
        }
        case Outcome::InUse: {
            const FileFacts facts = factsOf(path);
            auto box = inUseBox(dialogParent, facts, processHolding(path));
            if(execBox(box.get(), dialogParent, ExplorerMessageBoxSpec::kFirstNamedId + 1) == ExplorerMessageBoxSpec::kFirstNamedId) continue;   // Tentar novamente
            return CommitResult::Cancelled;                                       // Cancel: the old name (owner; Windows keeps the editor open)
        }
        case Outcome::AccessDenied: {
            auto box = accessDeniedBox(dialogParent, factsOf(path), false);
            if(execBox(box.get(), dialogParent, ExplorerMessageBoxSpec::kFirstNamedId + 1) == ExplorerMessageBoxSpec::kFirstNamedId) continue;
            return CommitResult::Cancelled;
        }
        case Outcome::NameTooLong:
            execBox(failureBox(dialogParent, r.outcome, r.message, false).get(), dialogParent, QMessageBox::Ok);
            return CommitResult::Cancelled;
        case Outcome::InvalidName:
            if(problemOut) *problemOut = NameProblem::Separator;
            return CommitResult::KeepEditing;
        default:
            execBox(failureBox(dialogParent, r.outcome, r.message, false).get(), dialogParent, QMessageBox::Ok);
            return CommitResult::Cancelled;
        }
    }
    return CommitResult::KeepEditing;
}

// ================================================================== several items
bool batchBaseOf(const QString& focusedOldName, bool focusedIsDir, const QString& typed, QString* base) {
    QString b = typed;
    if(!focusedIsDir) {
        const QString ext = extensionOf(focusedOldName);
        if(ext.isEmpty()) {
            if(!extensionOf(typed).isEmpty()) return false;     // an extension was added to a file that had none
        }
        else {
            if(typed.size() <= ext.size() || !typed.endsWith(ext, Qt::CaseInsensitive)) return false;   // the extension was changed or removed
            b = typed.left(typed.size() - ext.size());
        }
    }
    if(base) *base = b;
    return true;
}

BatchPlan planBatchRename(const QList<BatchItem>& items, const QString& base, const std::function<bool(const QString&)>& taken) {
    BatchPlan plan;
    // 2 or more FILES with one extension (compared without case): every item is numbered
    QHash<QString, int> perExtension;
    for(const BatchItem& it : items) {
        if(it.isDir) continue;
        if(++perExtension[extensionOf(it.name).toLower()] >= 2) plan.numbered = true;
    }
    QSet<QString> planned;                       // names this batch already hands out
    QHash<QString, int> counter;                 // per extension ("/" for the folders), the last number given
    for(const BatchItem& it : items) {
        const QString ext = it.isDir ? QString() : extensionOf(it.name);
        const QString key = it.isDir ? QStringLiteral("/") : ext.toLower();
        const auto free = [&](const QString& candidate) {
            if(planned.contains(candidate)) return false;
            return candidate == it.name || !taken(candidate);          // its own current name is not in its way
        };
        QString chosen;
        if(plan.numbered) {
            for(int n = counter.value(key, 0) + 1; n < 100000; ++n) {
                const QString candidate = QStringLiteral("%1 (%2)%3").arg(base).arg(n).arg(ext);
                if(free(candidate)) { chosen = candidate; counter[key] = n; break; }
            }
        }
        else {
            for(int n = 1; n < 100000; ++n) {
                const QString candidate = numberedName(base, ext, n);
                if(free(candidate)) { chosen = candidate; break; }
            }
        }
        if(chosen.isEmpty()) chosen = it.name;                           // nothing free in 100000 tries: left alone
        planned.insert(chosen);
        plan.names << chosen;
    }
    return plan;
}

CommitResult commitRenameMany(QWidget* dialogParent, const QList<BatchEntry>& entries, const QString& base, QList<Fm::FilePath>* renamed) {
    if(renamed) renamed->clear();
    if(entries.isEmpty()) return CommitResult::Unchanged;
    const Fm::FilePath dir = entries.first().path.parent();
    // refused BEFORE anything is renamed: an empty base cancels (as the single rename), a long / invalid one is refused for the whole batch
    if(base.isEmpty()) return CommitResult::Cancelled;
    const auto taken = [&](const QString& name) { return pathExists(dir, name.toUtf8()); };
    QList<BatchItem> items;
    for(const BatchEntry& e : entries) items.append({e.name, e.isDir});
    const BatchPlan plan = planBatchRename(items, base, taken);
    for(const QString& n : plan.names) {
        const NameProblem problem = nameProblem(n.toUtf8());
        if(problem == NameProblem::TooLong) { execBox(failureBox(dialogParent, Outcome::NameTooLong, QString(), false).get(), dialogParent, QMessageBox::Ok); return CommitResult::Cancelled; }
        if(problem != NameProblem::None) return CommitResult::KeepEditing;
    }
    bool any = false;
    int done = 0;
    for(int i = 0; i < entries.size(); ++i) {
        const BatchEntry& e = entries[i];
        Fm::FilePath final;
        const CommitResult r = commitRename(dialogParent, e.path, e.isDir, e.name, plan.names[i], &final);
        if(r == CommitResult::Done) { any = true; ++done; if(renamed) renamed->append(final); }
        else if(r != CommitResult::Unchanged) {
            if(!any) return r;
            // stop here: what was renamed stays (nothing is undone) -- and the user is told which items were not
            QStringList untried;
            for(int j = i + 1; j < entries.size(); ++j) untried << entries[j].name;
            partialRenameBox(dialogParent, done, int(entries.size()), e.name, untried)->exec();
            return CommitResult::Cancelled;
        }
    }
    return any ? CommitResult::Done : CommitResult::Unchanged;
}

// ================================================================== editor filter
namespace {
// "The whole row" is only for the Details view, which shows the columns. The icon, compact and thumbnail views show column 0 only, and a selected row of
// the 8-column model makes Fm::FolderView::selectedFiles() (it reads selectedIndexes() outside Details) return the file once per column: the status
// bar said "8 itens selecionados" for the one item just created and "24" for three renamed ones, and Copy/Delete/Rotate got every file 8 times.
QItemSelectionModel::SelectionFlags rowsOnlyIn(const Fm::FolderView* view) {
    return view && view->viewMode() == Fm::FolderView::DetailedListMode ? QItemSelectionModel::Rows : QItemSelectionModel::NoUpdate;
}
class ListWatcher : public QObject {
public:
    ListWatcher(Fm::FolderView* view, const Fm::FilePath& path, bool edit) : QObject(view), view_(view), edit_(edit) {
        name_ = std::string(path.baseName().get());
        connect(&timer_, &QTimer::timeout, this, &QObject::deleteLater);
        timer_.setSingleShot(true);
        timer_.start(4000);
        if(auto* m = model()) {
            connect(m, &QAbstractItemModel::rowsInserted, this, [this] { check(); });
            connect(m, &QAbstractItemModel::modelReset, this, [this] { check(); });
            connect(m, &QAbstractItemModel::layoutChanged, this, [this] { check(); });
            connect(m, &QAbstractItemModel::dataChanged, this, [this] { check(); });
        }
        QTimer::singleShot(0, this, [this] { check(); });
    }
private:
    QAbstractItemModel* model() const { return view_ && view_->childView() ? view_->childView()->model() : nullptr; }
    void check() {
        auto* m = model();
        if(!m || !view_) { deleteLater(); return; }
        QAbstractItemView* cv = view_->childView();
        for(int row = 0; row < m->rowCount(); ++row) {
            const QModelIndex idx = m->index(row, 0);
            const auto info = idx.data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>();
            if(!info || info->name() != name_) continue;
            deleteLater();
            cv->selectionModel()->setCurrentIndex(idx, QItemSelectionModel::ClearAndSelect | rowsOnlyIn(view_));
            cv->scrollTo(idx);
            if(edit_) {
                cv->setFocus();
                cv->edit(idx);
            }
            return;
        }
    }
    QPointer<Fm::FolderView> view_;
    std::string name_;
    bool edit_;
    QTimer timer_;
};
}  // namespace

void editWhenListed(Fm::FolderView* view, const Fm::FilePath& path) {
    if(view && path) new ListWatcher(view, path, true);
}

static void selectWhenListed(Fm::FolderView* view, const Fm::FilePath& path) {
    if(view && path) new ListWatcher(view, path, false);
}

namespace {
// After a batch: selects every renamed item again once the model has listed the new names (the focus on `focus`), like Windows keeps the selection.
class SelectAgain : public QObject {
public:
    SelectAgain(Fm::FolderView* view, const QList<Fm::FilePath>& paths, const Fm::FilePath& focus) : QObject(view), view_(view) {
        for(const Fm::FilePath& p : paths) names_.push_back(std::string(p.baseName().get()));
        if(focus) focusName_ = std::string(focus.baseName().get());
        connect(&timer_, &QTimer::timeout, this, &QObject::deleteLater);
        timer_.setSingleShot(true);
        timer_.start(4000);
        if(auto* m = model()) {
            connect(m, &QAbstractItemModel::rowsInserted, this, [this] { check(); });
            connect(m, &QAbstractItemModel::modelReset, this, [this] { check(); });
            connect(m, &QAbstractItemModel::layoutChanged, this, [this] { check(); });
        }
        QTimer::singleShot(0, this, [this] { check(); });
    }
private:
    QAbstractItemModel* model() const { return view_ && view_->childView() ? view_->childView()->model() : nullptr; }
    void check() {
        auto* m = model();
        if(!m || !view_) { deleteLater(); return; }
        QModelIndexList found;
        QModelIndex focus;
        for(int row = 0; row < m->rowCount(); ++row) {
            const QModelIndex idx = m->index(row, 0);
            const auto info = idx.data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>();
            if(!info) continue;
            if(std::find(names_.begin(), names_.end(), info->name()) != names_.end()) found << idx;
            if(info->name() == focusName_) focus = idx;
        }
        if(found.size() < int(names_.size())) return;          // the model has not listed them all yet
        deleteLater();
        QAbstractItemView* cv = view_->childView();
        cv->selectionModel()->clearSelection();
        for(const QModelIndex& i : found) cv->selectionModel()->select(i, QItemSelectionModel::Select | rowsOnlyIn(view_));
        if(focus.isValid()) { cv->selectionModel()->setCurrentIndex(focus, QItemSelectionModel::NoUpdate); cv->scrollTo(focus); }
    }
    QPointer<Fm::FolderView> view_;
    std::vector<std::string> names_;
    std::string focusName_;
    QTimer timer_;
};

// The selected items of the list (column 0), in the order the list shows them.
QModelIndexList selectedInListOrder(QAbstractItemView* cv) {
    QModelIndexList out;
    if(!cv || !cv->selectionModel()) return out;
    for(const QModelIndex& i : cv->selectionModel()->selectedIndexes()) if(i.column() == 0) out << i;
    std::sort(out.begin(), out.end(), [](const QModelIndex& a, const QModelIndex& b) { return a.row() < b.row(); });
    return out;
}
std::shared_ptr<const Fm::FileInfo> infoOf(const QModelIndex& i) { return i.data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>(); }
QString editNameOf(const std::shared_ptr<const Fm::FileInfo>& info) {
    QString n = QString::fromUtf8(g_file_info_get_edit_name(info->gFileInfo().get()));
    return n.isEmpty() ? QString::fromStdString(info->name()) : n;
}
}  // namespace

bool editFocusedOfSelection(Fm::FolderView* view) {
    QAbstractItemView* cv = view ? view->childView() : nullptr;
    const QModelIndexList sel = selectedInListOrder(cv);
    if(sel.size() < 2) return false;
    QModelIndex focus = cv->currentIndex().isValid() ? cv->currentIndex().siblingAtColumn(0) : QModelIndex();
    if(!sel.contains(focus)) focus = sel.first();                 // the focus rectangle is not on a selected item: the first one in the list
    cv->selectionModel()->setCurrentIndex(focus, QItemSelectionModel::NoUpdate);    // NOT setCurrentIndex(): that would drop the selection
    cv->setFocus();
    cv->scrollTo(focus);
    cv->edit(focus);
    return true;
}

namespace {
// Covers the resting label of the item being renamed in the icon modes (see EditorFilter::fitIconEditor). Never takes the pointer or the focus.
class LabelCover final : public QWidget {
public:
    explicit LabelCover(QWidget* viewport) : QWidget(viewport) {
        setObjectName(QStringLiteral("explorerRenameLabelCover"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_OpaquePaintEvent);
        setFocusPolicy(Qt::NoFocus);
    }
protected:
    void paintEvent(QPaintEvent* event) override {
        QPainter p(this);
        const QWidget* vp = parentWidget();
        p.fillRect(event->rect(), vp->palette().brush(vp->backgroundRole()));
    }
};
}  // namespace

EditorFilter::EditorFilter(Fm::FolderView* view, QWidget* editor) : QObject(editor), view_(view), editor_(editor) {
    if(view_ && view_->childView()) index_ = view_->childView()->currentIndex();
    editor->setProperty("explorerRenameFilter", true);
    editor->installEventFilter(this);
    previous_ = text();
    fullWidth_ = editor->width();
    fullHeight_ = editor->height();
    fullTop_ = editor->y();
    if(auto* te = qobject_cast<QTextEdit*>(editor)) te->document()->setDocumentMargin(0);   // the box's own padding (style sheet) is the margin
    fitWidth();
    undo_.append({previous_, int(previous_.size())});
    if(auto* le = qobject_cast<QLineEdit*>(editor)) connect(le, &QLineEdit::textChanged, this, [this] { sanitize(); fitWidth(); recordUndo(); });
    else if(auto* te = qobject_cast<QTextEdit*>(editor)) connect(te, &QTextEdit::textChanged, this, [this] { sanitize(); fitWidth(); recordUndo(); });
    window_ = editor->window();
    if(window_ && window_ != editor) window_->installEventFilter(this);
}

EditorFilter::~EditorFilter() {
    if(window_) window_->removeEventFilter(this);
    delete labelCover_.data();
}

void EditorFilter::attach(Fm::FolderView* view, QObject* candidate) {
    if(!view || !candidate) return;
    // Called from the ChildAdded event, i.e. from inside the editor's QObject constructor: it is not a QLineEdit / QTextEdit YET (qobject_cast
    // fails), and the delegate has not installed itself as the editor's event filter. One turn of the event loop later both are true, and this
    // filter, installed last, is called first: it sees Enter / focus loss before the list's own handling does.
    QPointer<Fm::FolderView> v(view);
    QPointer<QObject> c(candidate);
    QTimer::singleShot(0, candidate, [v, c] {
        auto* w = qobject_cast<QWidget*>(c.data());
        if(!v || !w || !(qobject_cast<QLineEdit*>(w) || qobject_cast<QTextEdit*>(w)) || w->property("explorerRenameFilter").toBool()) return;
        new EditorFilter(v, w);
    });
}

QString EditorFilter::text() const {
    if(auto* le = qobject_cast<QLineEdit*>(editor_.data())) return le->text();
    if(auto* te = qobject_cast<QTextEdit*>(editor_.data())) return te->toPlainText();
    return QString();
}

void EditorFilter::fitWidth() {
    // MEASURED (M-C): the editor of "Nova pasta" is 96 x 20 px in a taller row, with the text starting 4 px inside the border. The growth rule is
    // INFERRED: the text plus ~34 px (4 px at the start, room to type at the end), never narrower than 96 px and never wider than the space the list
    // gave it; 20 px high (more when the font is taller), centred in the row.
    auto* le = qobject_cast<QLineEdit*>(editor_.data());
    if(!le) {
        fitIconEditor();
        return;
    }
    if(fullWidth_ <= 0 || fullHeight_ <= 0 || le->parentWidget() == nullptr) return;
    const QFontMetrics fm(le->font());
    const int want = qMin(fullWidth_, qMax(96, fm.horizontalAdvance(le->text()) + 34));
    const int high = qMin(fullHeight_, qMax(20, fm.height() + 4));
    const QRect target(le->x(), fullTop_ + (fullHeight_ - high) / 2, want, high);
    if(le->geometry() == target) return;
    fitting_ = true;
    le->setGeometry(target);
    fitting_ = false;
}

void EditorFilter::fitIconEditor() {
    // Owner's recording (Windows 11, Large icons, 125 % scale, dark): the editor of a long name is a box as wide as the item plate (131 px =
    // 105 px at 100 %) with a 1 px border, 1 px of room above/below the text, the text lines exactly where the label's lines were, and as many
    // 20 px lines as the WHOLE name needs (5 for a 68-character hash), drawn over the item below; the grid does not move. libfm gives its
    // QTextEdit the cell's room under the icon, so the end of a long name was cut. Here: the plate's x/width, the label's top, the document's
    // height (wrapped like the label: word boundary, else anywhere; one line for a short name) and never past the bottom of the
    // visible list (CHOICE, not measured: the rest scrolls inside the box). Runs on open, on every text change and when the list places it again.
    auto* te = qobject_cast<QTextEdit*>(editor_.data());
    auto* list = view_ ? qobject_cast<QListView*>(view_->childView()) : nullptr;
    if(!te || !list || list->viewMode() != QListView::IconMode || !index_.isValid() || te->parentWidget() != list->viewport()) return;
    QSize margins(3, 3);
    if(const auto* d = dynamic_cast<const Fm::FolderItemDelegate*>(list->itemDelegateForColumn(Fm::FolderModel::ColumnFileName))) margins = d->getMargins();
    const QRect plate = PCManFM::explorerCellPlateRect(list, index_);
    if(!plate.isValid()) return;
    const int labelTop = list->visualRect(index_).top() + margins.height() + list->iconSize().height() + 2;   // libfm's drawText: below the icon, +2
    // border + padding of the style sheet; from the contents margins, not the viewport (inside a Resize the viewport still has the old size)
    const QRect inner = te->contentsRect();
    const int chromeW = te->width() - inner.width(), chromeH = te->height() - inner.height();
    const int innerW = qMax(1, plate.width() - chromeW);
    QTextDocument* doc = te->document();
    if(!qFuzzyCompare(doc->textWidth(), qreal(innerW))) doc->setTextWidth(innerW);   // what QTextEdit does itself once the width is set
    const int textH = int(std::ceil(doc->size().height()));
    const int top = labelTop - 2;   // 1 px border + 1 px padding above the first line
    int high = textH + chromeH;   // exactly the lines of the name (owner: one line for "Nova pasta", not the label area of the cell)
    const int room = list->viewport()->height() - top;
    const int oneLine = QFontMetrics(te->font()).lineSpacing() + chromeH;
    const bool capped = high > room && room >= oneLine;
    if(capped) high = room;
    const QRect target(plate.left(), top, plate.width(), high);
    if(te->geometry() != target) {
        fitting_ = true;
        te->setGeometry(target);
        fitting_ = false;
    }
    te->raise();
    // Windows paints only the box while the item is renamed: the resting label (cut lines on the plate) is not drawn. libfm's delegate always
    // draws it, so a plain child of the viewport, stacked right under the box, covers the item's label room (from the box's top to the bottom
    // of the cell / plate) with the list's background. Without it a box that shrank (a long name erased down to "x") left the old lines
    // around and below it. The plate above the box (around the icon) stays. Moves with the box (scroll, layout: this runs again).
    const QRect item = list->visualRect(index_).united(plate);
    const QRect labelRoom(item.left(), top, item.width(), qMax(0, item.bottom() + 1 - top));
    if(!labelCover_) labelCover_ = new LabelCover(list->viewport());
    if(labelCover_->geometry() != labelRoom) labelCover_->setGeometry(labelRoom);
    labelCover_->stackUnder(te);
    labelCover_->setVisible(te->isVisible() && !labelRoom.isEmpty());
    if(capped) te->ensureCursorVisible();
    else if(te->verticalScrollBar()->value() != 0) te->verticalScrollBar()->setValue(0);
}

void EditorFilter::refuse() {
    if(!editor_) return;
    NameBalloon* b = balloonOf(editor_);
    if(!b) b = new NameBalloon(editor_);
    b->showUnder(editor_);
}

void EditorFilter::sanitize() {
    if(sanitizing_ || !editor_) return;
    const QString now = text();
    const QString before = previous_;
    previous_ = now;
    // Only what was INSERTED is filtered (a name that already holds one of the characters keeps it until the user removes it).
    int prefix = 0;
    while(prefix < before.size() && prefix < now.size() && before.at(prefix) == now.at(prefix)) ++prefix;
    int suffix = 0;
    while(suffix < before.size() - prefix && suffix < now.size() - prefix && before.at(before.size() - 1 - suffix) == now.at(now.size() - 1 - suffix)) ++suffix;
    const QString inserted = now.mid(prefix, now.size() - prefix - suffix);
    QString cleaned = withoutInvalidCharacters(inserted);
    const bool hadInvalid = cleaned.size() != inserted.size();
    cleaned.remove(QLatin1Char('\n')).remove(QLatin1Char('\r'));
    if(cleaned == inserted) return;
    const QString fixed = now.left(prefix) + cleaned + now.right(suffix);
    sanitizing_ = true;
    const int cursor = prefix + cleaned.size();
    if(auto* le = qobject_cast<QLineEdit*>(editor_.data())) {
        le->setText(fixed);
        le->setCursorPosition(cursor);
    }
    else if(auto* te = qobject_cast<QTextEdit*>(editor_.data())) {
        te->setPlainText(fixed);
        QTextCursor c = te->textCursor();
        c.setPosition(cursor);
        te->setTextCursor(c);
    }
    previous_ = fixed;
    sanitizing_ = false;
    if(hadInvalid) refuse();
}

void EditorFilter::closeEditor(bool focusList) {
    if(!view_ || !editor_ || !view_->childView()) return;
    closing_ = true;   // closing moves the focus to the list: the FocusOut that follows must not commit again
    QAbstractItemView* cv = view_->childView();
    QAbstractItemDelegate* d = index_.isValid() ? cv->itemDelegateForIndex(index_) : cv->itemDelegateForColumn(0);
    if(!d) d = cv->itemDelegateForColumn(0);
    if(d) Q_EMIT d->closeEditor(editor_, QAbstractItemDelegate::RevertModelCache);   // a hint other than NoHint: the list does not rename again
    if(NameBalloon* b = balloonOf(editor_)) b->hide();
    if(focusList) focusListAfterClose();
}

void EditorFilter::focusListAfterClose() {
    // After a box or a minimize the editor no longer had the focus, so the list did not take it back itself. The focus goes to the list unless
    // the user had put it somewhere else of the window (the click that ended the edit).
    QAbstractItemView* cv = view_ ? view_->childView() : nullptr;
    if(!cv) return;
    QWidget* f = QApplication::focusWidget();
    if(f && f != editor_.data() && !(editor_ && editor_->isAncestorOf(f)) && f->window() == cv->window()) return;
    cv->setFocus(Qt::OtherFocusReason);
}

void EditorFilter::cancelEdit() {
    if(closing_ || !editor_) return;
    closeEditor(true);
}

// ---- text undo --------------------------------------------------------------------------------------------------------------------------------
EditorFilter::UndoKey EditorFilter::undoKeyOf(const QKeyEvent* ke) {
    const Qt::KeyboardModifiers mods = ke->modifiers() & ~Qt::KeypadModifier;
    if(mods == Qt::ControlModifier && ke->key() == Qt::Key_Z) return UndoKey::Undo;
    if(mods == Qt::ControlModifier && ke->key() == Qt::Key_Y) return UndoKey::Redo;
    if(mods == (Qt::ControlModifier | Qt::ShiftModifier) && ke->key() == Qt::Key_Z) return UndoKey::Redo;
    if(ke->matches(QKeySequence::Undo)) return UndoKey::Undo;
    if(ke->matches(QKeySequence::Redo)) return UndoKey::Redo;
    return UndoKey::None;
}

void EditorFilter::recordUndo() {
    if(sanitizing_ || applyingUndo_ || !editor_) return;
    const QString now = text();
    const QString& before = undo_.isEmpty() ? now : undo_[undoAt_].text;
    if(undo_.isEmpty()) { undo_.append({now, int(now.size())}); undoAt_ = 0; return; }
    if(now == before) return;
    int prefix = 0;
    while(prefix < before.size() && prefix < now.size() && before.at(prefix) == now.at(prefix)) ++prefix;
    int suffix = 0;
    while(suffix < before.size() - prefix && suffix < now.size() - prefix && before.at(before.size() - 1 - suffix) == now.at(now.size() - 1 - suffix)) ++suffix;
    const int removed = int(before.size()) - prefix - suffix;
    const QString inserted = now.mid(prefix, now.size() - prefix - suffix);
    // One keystroke typed (also over a selection) or erased: it joins the run at the top of the history when it continues it (as Windows' and
    // Qt's own edits group a typed word); anything else (paste, cut, drop, a space) is a step of its own.
    const bool typed = inserted.size() == 1 && !inserted.at(0).isSpace();
    const bool erased = inserted.isEmpty() && removed == 1;
    const bool atTop = undoAt_ == undo_.size() - 1 && undoAt_ > 0;
    const bool joins = atTop && ((typed && removed == 0 && run_ == RunKind::Typing && prefix == runAt_)
                                 || (erased && run_ == RunKind::Erasing && (prefix == runAt_ || prefix + 1 == runAt_)));
    const UndoState state{now, prefix + int(inserted.size())};
    if(joins) {
        undo_[undoAt_] = state;
    }
    else {
        while(undo_.size() > undoAt_ + 1) undo_.removeLast();   // a new change drops what could be redone
        undo_.append(state);
        if(undo_.size() > 200) undo_.removeAt(1);                // bounded; the first state (the name the editor opened with) always stays
        undoAt_ = int(undo_.size()) - 1;
    }
    run_ = typed ? RunKind::Typing : (erased ? RunKind::Erasing : RunKind::None);
    runAt_ = typed ? prefix + 1 : prefix;
}

void EditorFilter::stepUndo(int delta) {
    const int target = undoAt_ + delta;
    if(!editor_ || target < 0 || target >= undo_.size()) return;   // past the first / last state: nothing (the editor stays open)
    const QString from = text();
    const QString to = undo_[target].text;
    // the caret goes where the text changed (the end of what comes back on undo / is put again on redo)
    int prefix = 0;
    while(prefix < from.size() && prefix < to.size() && from.at(prefix) == to.at(prefix)) ++prefix;
    int suffix = 0;
    while(suffix < from.size() - prefix && suffix < to.size() - prefix && from.at(from.size() - 1 - suffix) == to.at(to.size() - 1 - suffix)) ++suffix;
    const int cursor = int(to.size()) - suffix;
    applyingUndo_ = true;
    sanitizing_ = true;   // the text of the history was accepted once: it is not filtered again (an old name may hold ':' on Linux)
    if(auto* le = qobject_cast<QLineEdit*>(editor_.data())) {
        le->setText(to);
        le->setCursorPosition(cursor);
    }
    else if(auto* te = qobject_cast<QTextEdit*>(editor_.data())) {
        te->setPlainText(to);
        QTextCursor c = te->textCursor();
        c.setPosition(qBound(0, cursor, int(to.size())));
        te->setTextCursor(c);
    }
    sanitizing_ = false;
    applyingUndo_ = false;
    previous_ = to;
    undoAt_ = target;
    run_ = RunKind::None;
    fitWidth();
}

bool EditorFilter::commit() {
    if(busy_ || closing_ || !view_ || !editor_) return false;
    QAbstractItemView* cv = view_->childView();
    QModelIndex idx = index_.isValid() ? QModelIndex(index_) : cv->currentIndex();
    const auto info = idx.isValid() ? idx.data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>() : nullptr;
    if(!info) {
        closeEditor();
        return true;
    }
    // The name the editor was filled with: the same "edit name" the list used (it handles invalid encodings).
    QString oldName = QString::fromUtf8(g_file_info_get_edit_name(info->gFileInfo().get()));
    if(oldName.isEmpty()) oldName = QString::fromStdString(info->name());
    const QString newName = text();
    // F2 on a multiple selection: the editor of the focused item renames all the selected ones (see commitRenameMany)
    if(newName != oldName) {
        const QModelIndexList sel = selectedInListOrder(cv);
        QString base;
        if(sel.size() > 1 && sel.contains(idx.siblingAtColumn(0)) && batchBaseOf(oldName, info->isDir(), newName, &base)) {
            QList<BatchEntry> entries;
            bool sameFolder = true;
            const int start = sel.indexOf(idx.siblingAtColumn(0));
            for(int k = 0; k < sel.size(); ++k) {                      // circular from the focused item
                const auto in = infoOf(sel[(start + k) % sel.size()]);
                if(!in || !in->path().isNative() || in->path().parent() != info->path().parent()) { sameFolder = false; break; }
                entries.append({in->path(), editNameOf(in), in->isDir()});
            }
            if(sameFolder) {
                busy_ = true;
                QList<Fm::FilePath> renamed;
                QPointer<QWidget> guardMany(editor_);
                const CommitResult many = commitRenameMany(view_->window(), entries, base, &renamed);
                if(!guardMany) return true;   // the editor (and this filter, its child) went away inside the box/job: touch nothing of ours
                busy_ = false;
                if(many == CommitResult::KeepEditing) { editor_->setFocus(); return false; }
                closeEditor(many == CommitResult::Cancelled);
                if(!renamed.isEmpty()) {
                    Q_EMIT view_->inlineRenamed(oldName, newName);
                    new SelectAgain(view_, renamed, renamed.first());
                }
                return true;
            }
        }
    }
    busy_ = true;
    Fm::FilePath finalPath;
    NameProblem problem = NameProblem::None;
    QPointer<QWidget> guard(editor_);
    const CommitResult result = commitRename(view_->window(), info->path(), info->isDir(), oldName, newName, &finalPath, &problem);
    if(!guard) return true;   // the editor (and this filter, its child) went away inside the box/job: touch nothing of ours
    busy_ = false;
    switch(result) {
    case CommitResult::Unchanged:
        closeEditor();
        return true;
    case CommitResult::Cancelled:   // a refused name whose box was dismissed (or an empty name): the old name stays, the list has the focus
        closeEditor(true);
        return true;
    case CommitResult::Done:
        Q_EMIT view_->inlineRenamed(oldName, newName);
        closeEditor();
        selectWhenListed(view_, finalPath);
        return true;
    case CommitResult::KeepEditing:
        if(problem != NameProblem::None) refuse();
        editor_->setFocus();
        return false;
    }
    return true;
}

bool EditorFilter::eventFilter(QObject* watched, QEvent* event) {
    if(watched == window_.data() && watched != editor_.data()) {
        // Owner: minimizing the window while the name is edited ends the edit with the old name (a box of ours that is open answers its
        // cancel button itself, see execBox, and the commit then ends the edit).
        if(event->type() == QEvent::WindowStateChange && window_->isMinimized() && !busy_) cancelEdit();
        return QObject::eventFilter(watched, event);
    }
    if(watched != editor_.data()) return QObject::eventFilter(watched, event);
    switch(event->type()) {
    case QEvent::ShortcutOverride: {
        // Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z belong to the text while the editor has the focus: the window's shortcuts (undo of file operations)
        // must not fire.
        auto* ke = static_cast<QKeyEvent*>(event);
        if(undoKeyOf(ke) != UndoKey::None) {
            ke->accept();
            return true;
        }
        break;
    }
    case QEvent::KeyPress: {
        auto* ke = static_cast<QKeyEvent*>(event);
        if(busy_) return true;
        if(const UndoKey u = undoKeyOf(ke); u != UndoKey::None) {
            stepUndo(u == UndoKey::Undo ? -1 : 1);
            return true;
        }
        if(ke->key() == Qt::Key_Escape) closing_ = true;   // the list drops the edit; the focus change that follows must not commit it
        if((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && !(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            commit();
            return true;
        }
        if(!(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) && !ke->text().isEmpty() && containsInvalidCharacter(ke->text())) {
            refuse();   // the character is NOT inserted (measured: "a" "/" "b" gives "ab")
            return true;
        }
        break;
    }
    case QEvent::Show:
        if(qobject_cast<QTextEdit*>(editor_.data())) fitWidth();   // the icon-mode cover appears with the box
        break;
    case QEvent::Hide:
        if(labelCover_) labelCover_->hide();   // closing: the label is back at once (the editor itself is deleted later)
        break;
    case QEvent::Move: case QEvent::Resize:
        if(!fitting_ && editor_) {   // the list placed the editor again (scroll, layout): that width is the column's
            fullWidth_ = editor_->width();
            fullHeight_ = editor_->height();
            fullTop_ = editor_->y();
            fitWidth();
        }
        break;
    case QEvent::FocusOut: {
        if(busy_ || closing_) return true;   // a box of ours is up / the editor is leaving: the list must not commit behind our back
        if(editor_->window() && editor_->window()->isMinimized()) {   // the window went away by minimizing: the old name (owner)
            cancelEdit();
            return true;
        }
        auto* fe = static_cast<QFocusEvent*>(event);
        if(fe->reason() == Qt::PopupFocusReason) break;
        QWidget* focus = QApplication::focusWidget();
        for(QWidget* w = focus; w; w = w->parentWidget()) {
            if(w == editor_.data()) return false;
        }
        if(QApplication::activeModalWidget() && !QApplication::activeModalWidget()->isAncestorOf(editor_)) break;   // as the list's own rule
        if(editor_->isVisible()) {
            commit();
            return true;
        }
        break;
    }
    default: break;
    }
    return QObject::eventFilter(watched, event);
}

// ================================================================== slow click
namespace {
class SlowClickState : public QObject {
public:
    explicit SlowClickState(QAbstractItemView* child) : QObject(child) {
        timer.setSingleShot(true);
    }
    QTimer timer;                  // runs only from an eligible click to the end of the double-click interval
    QPersistentModelIndex armed;   // the item of the eligible press / click
    QPoint pressPos;
    bool pressed = false;
};

SlowClickState* slowClickStateOf(QAbstractItemView* child, bool create) {
    auto* s = dynamic_cast<SlowClickState*>(child->property("explorerSlowClick").value<QObject*>());
    if(!s && create) {
        s = new SlowClickState(child);
        child->setProperty("explorerSlowClick", QVariant::fromValue<QObject*>(s));
    }
    return s;
}

// `index` is the only selected item (one row) and the current one. Walks the selection ranges and stops at the first that is not that row, so a
// large selection costs one or two ranges.
bool onlySelectedAndCurrent(QAbstractItemView* child, const QModelIndex& index) {
    QItemSelectionModel* sm = child->selectionModel();
    if(!sm || !index.isValid() || child->currentIndex().siblingAtColumn(0) != index.siblingAtColumn(0) || !sm->isSelected(index.siblingAtColumn(0))) return false;
    const QItemSelection sel = sm->selection();
    for(const QItemSelectionRange& r : sel) {
        if(r.top() != index.row() || r.bottom() != index.row() || r.parent() != index.parent()) return false;
    }
    return !sel.isEmpty();
}
}

bool slowClickOnLabel(QAbstractItemView* child, const QModelIndex& index, const QPoint& pos) {
    if(!child || !index.isValid()) return false;
    if(auto* list = qobject_cast<QListView*>(child); list && list->viewMode() == QListView::IconMode) {
        QSize margins(3, 3);
        if(const auto* d = dynamic_cast<const Fm::FolderItemDelegate*>(list->itemDelegateForColumn(Fm::FolderModel::ColumnFileName))) margins = d->getMargins();
        const int labelTop = list->visualRect(index).top() + margins.height() + list->iconSize().height() + 2;
        return PCManFM::explorerCellPlateRect(list, index).contains(pos) && pos.y() >= labelTop;
    }
    // list / small icons / details: the name cell, past the icon (and the 2 + 4 px around it)
    const QRect cell = child->visualRect(index.siblingAtColumn(0));
    if(!cell.contains(pos)) return false;
    const int iconEnd = child->iconSize().width() + 6;
    return child->layoutDirection() == Qt::RightToLeft ? pos.x() <= cell.right() - iconEnd : pos.x() >= cell.left() + iconEnd;
}

void trackSlowClick(Fm::FolderView* view, QAbstractItemView* child, QEvent* event) {
    if(!view || !child) return;
    const QEvent::Type type = event->type();
    if(type != QEvent::MouseButtonPress && type != QEvent::MouseButtonRelease && type != QEvent::MouseButtonDblClick && type != QEvent::MouseMove) return;
    auto* me = static_cast<QMouseEvent*>(event);
    if(type == QEvent::MouseMove && me->buttons() == Qt::NoButton) return;   // hover: nothing to do, no lookup
    SlowClickState* s = slowClickStateOf(child, type == QEvent::MouseButtonPress);
    if(!s) return;
    const QPoint pos = me->position().toPoint();
    switch(type) {
    case QEvent::MouseButtonPress: {
        s->timer.stop();   // any new press (a second click, another item) ends a pending slow click
        s->pressed = false;
        s->armed = QPersistentModelIndex();
        if(me->button() != Qt::LeftButton || me->modifiers() != Qt::NoModifier) return;
        // the list has the focus (not an open editor, not another pane) in the active window: a click that activates the window does not rename
        if(!child->window()->isActiveWindow() || !child->hasFocus()) return;
        if(child->style()->styleHint(QStyle::SH_ItemView_ActivateItemOnSingleClick, nullptr, child)) return;   // single-click activation opens it
        const QModelIndex hit = PCManFM::explorerItemAt(child, pos).siblingAtColumn(0);
        if(!hit.isValid() || !onlySelectedAndCurrent(child, hit) || !slowClickOnLabel(child, hit, pos)) return;
        if(!(hit.flags() & Qt::ItemIsEditable)) return;
        s->armed = hit;
        s->pressPos = pos;
        s->pressed = true;
        return;
    }
    case QEvent::MouseMove:
        if(s->pressed && (pos - s->pressPos).manhattanLength() >= QApplication::startDragDistance()) {   // a drag, not a click
            s->pressed = false;
            s->armed = QPersistentModelIndex();
        }
        return;
    case QEvent::MouseButtonDblClick:
        s->timer.stop();   // a double click opens the item (libfm), never renames it
        s->pressed = false;
        s->armed = QPersistentModelIndex();
        return;
    case QEvent::MouseButtonRelease: {
        if(!s->pressed || me->button() != Qt::LeftButton) return;
        s->pressed = false;
        if(!s->armed.isValid() || PCManFM::explorerItemAt(child, pos).siblingAtColumn(0) != QModelIndex(s->armed)) { s->armed = QPersistentModelIndex(); return; }
        QPointer<Fm::FolderView> v(view);
        QPointer<QAbstractItemView> c(child);
        s->timer.disconnect();
        QObject::connect(&s->timer, &QTimer::timeout, s, [v, c, s] {
            const QModelIndex idx = s->armed;
            s->armed = QPersistentModelIndex();
            if(!v || !c || !idx.isValid() || !c->hasFocus()) return;   // an editor (or another widget) took the focus meanwhile
            if(!c->window()->isActiveWindow() || !onlySelectedAndCurrent(c, idx)) return;   // the selection or the focus moved meanwhile
            c->scrollTo(idx);
            c->edit(idx);   // the same editor as F2 / Rename (EditorFilter is attached by View)
        });
        s->timer.start(QGuiApplication::styleHints()->mouseDoubleClickInterval());
        return;
    }
    default: return;
    }
}

// ================================================================== entry points
bool createAndEdit(Fm::FolderView* view, CreateKind kind, const Fm::FilePath& dir, const QString& baseName, const QString& extension, const Fm::FilePath& templ) {
    QWidget* parent = view ? view->window() : nullptr;
    for(;;) {
        const OpResult r = createEntry(kind, dir, baseName, extension, templ);
        if(!r.ok()) {
            // "Acesso Negado à Pasta de Destino" (measured box): Tentar novamente tries again; anything else is told once.
            if(r.outcome == Outcome::AccessDenied) {
                FileFacts facts = factsOf(dir);
                if(accessDeniedBox(parent, facts, true)->exec() == ExplorerMessageBoxSpec::kFirstNamedId) continue;
            }
            else {
                failureBox(parent, r.outcome, r.message, true)->exec();
            }
            return false;
        }
        // like libfm: reload a folder that is shown without a file monitor
        if(auto folder = Fm::Folder::findByPath(dir)) {
            if(folder->isValid() && folder->isLoaded() && !folder->hasFileMonitor()) folder->reload();
        }
        if(view && view->path() == dir) editWhenListed(view, r.path);
        return true;
    }
}

}  // namespace ExplorerRename
