// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfileicon.h"
#include "explorerlanguage.h"
#include "explorerproperties.h"
#include "explorerlibraries.h"
#include "explorerdatetime.h"
#include "explorericons.h"
#include "explorercleanicon.h"
#include "explorerattrdialog.h"
#include "explorerattrjob.h"
#include "explorerchooser.h"
#include "explorersafetext.h"
#include "explorerframeddialog.h"
#include "explorerfiledetails.h"
#include "explorerdetailspane.h"

#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermenu.h>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include "explorertextfit.h"
#include "explorerwindowshape.h"

#include <QBitmap>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGuiApplication>
#include <QMenu>
#include <QPainterPath>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QEvent>
#include <QFontMetrics>
#include <QHeaderView>
#include <QImageReader>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QStackedWidget>
#include <QTimer>
#include <QTreeWidget>
#include <QWindow>
#include <QFileInfo>
#include <QElapsedTimer>
#include <QDir>
#include <QSysInfo>
#include <climits>

#include <gio/gio.h>
#include <cmath>
#include <dirent.h>
#include <fcntl.h>
#include <grp.h>
#include <pwd.h>
#include <set>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/vfs.h>
#include <unistd.h>
#include <utility>

namespace PCManFM {
namespace ExplorerProps {

// =================================================================== pure helpers ===================================
QLocale defaultLocale() {
    const QLocale sys = QLocale();   // the application's default locale (the system one unless the app/test changed it)
    // C/POSIX = no language chosen: the source language, pt-BR. English (and every other language) keeps its own conventions
    // (dates, decimal separator): the texts come from the catalogue, so Portuguese dates under English labels would be a mix.
    if(sys.language() == QLocale::C) {
        return QLocale(QLocale::Portuguese, QLocale::Brazil);
    }
    return sys;
}

QString formatSize(qulonglong bytes, const QLocale& locale) {
    const QString exact = locale.toString(bytes);
    if(bytes < 1024) {
        return bytes == 1 ? QStringLiteral("1 byte") : QStringLiteral("%1 bytes").arg(exact);
    }
    static const char* units[] = {"KB", "MB", "GB", "TB", "PB"};
    double value = double(bytes);
    int unit = -1;
    while(value >= 1024.0 && unit < 4) {
        value /= 1024.0;
        ++unit;
    }
    // 3 significant digits, truncated like Explorer (1,999 KB -> 1,99 KB).
    const int decimals = value < 10 ? 2 : (value < 100 ? 1 : 0);
    double scale = 1;
    for(int i = 0; i < decimals; ++i) scale *= 10;
    const double truncated = std::floor(value * scale + 1e-9) / scale;
    return QStringLiteral("%1 %2 (%3 bytes)").arg(locale.toString(truncated, 'f', decimals), QLatin1String(units[unit]), exact);
}

QString formatDate(const QDateTime& when, const QLocale& locale) {
    // "dddd, d 'de' MMMM 'de' yyyy, HH:mm:ss" is the pt-BR long date; other locales use their own long format.
    if(locale.language() == QLocale::Portuguese) {
        return locale.toString(when, QStringLiteral("dddd, d 'de' MMMM 'de' yyyy, HH:mm:ss"));
    }
    // Windows en-US: "Thursday, November 26, 2026, 6:25:00 PM" (long date, comma, time with seconds and no zone); every non-Portuguese
    // locale builds it from its own long date and long time formats.
    QString timeFormat = locale.timeFormat(QLocale::LongFormat);
    timeFormat.remove(QRegularExpression(QStringLiteral("\\s*\\bt+\\b")));   // the zone name ("t")
    // CLDR puts a narrow no-break space (U+202F) before AM/PM; the Windows property sheet has a plain space.
    QString text = locale.toString(when.date(), QLocale::LongFormat) + QStringLiteral(", ") + locale.toString(when.time(), timeFormat);
    return text.replace(QChar(0x202F), QLatin1Char(' '));
}

QList<QList<int>> layoutTabRows(const QList<int>& widths, int available, int current) {
    QList<QList<int>> rows;
    int used = 0;
    for(int i = 0; i < widths.size(); ++i) {
        if(rows.isEmpty() || (used + widths[i] > available && !rows.last().isEmpty())) {
            rows.append(QList<int>());
            used = 0;
        }
        rows.last().append(i);
        used += widths[i];
    }
    for(int r = 0; r < rows.size(); ++r) {
        if(rows[r].contains(current)) {
            rows.move(r, rows.size() - 1);
            break;
        }
    }
    return rows;
}

StatInfo statPath(const QString& path) {
    StatInfo info;
    const QByteArray raw = QFile::encodeName(path);
    struct statx sx;
    if(statx(AT_FDCWD, raw.constData(), AT_SYMLINK_NOFOLLOW, STATX_BASIC_STATS | STATX_BTIME, &sx) != 0) {
        return info;
    }
    info.valid = true;
    info.mode = sx.stx_mode;
    info.uid = sx.stx_uid;
    info.gid = sx.stx_gid;
    info.size = sx.stx_size;
    info.disk = qulonglong(sx.stx_blocks) * 512;
    info.mtime = sx.stx_mtime.tv_sec;
    info.atime = sx.stx_atime.tv_sec;
    info.btime = (sx.stx_mask & STATX_BTIME) ? qint64(sx.stx_btime.tv_sec) : -1;
    info.isDir = S_ISDIR(sx.stx_mode);
    info.isLink = S_ISLNK(sx.stx_mode);
    return info;
}

bool isReadOnlyMode(mode_t mode) { return (mode & 0222) == 0; }

bool changeMode(const QString& path, mode_t newMode, QString* error) {
    return chmodNoFollow(path, newMode, error);   // descriptor based (O_PATH|O_NOFOLLOW): no lstat -> chmod(path) window for a swapped-in symlink
}

// The synchronous form (one path, or a tree in a test): the same walk the worker runs, minus the progress. The GUI uses it for "apenas esta
// pasta" only; a recursive request goes through AttributeRun (worker thread, progress box, cancel, report).
bool setReadOnly(const QString& path, bool readOnly, bool recursive, QString* error) {
    AttrRequest request;
    request.roots = {path};
    request.readOnly = readOnly;
    request.recursive = recursive;
    request.countFirst = false;
    const AttrReport report = applyReadOnly(request);
    if(report.failed > 0 && error && !report.failures.isEmpty()) *error = QStringLiteral("%1: %2").arg(report.failures.first().path, report.failures.first().reason);
    return report.failed == 0;
}

// ---- "Executar" ---------------------------------------------------------------------------------------------------
namespace {
// x bits to grant: one per class that can read; the owner alone when nobody can read.
mode_t execWanted(mode_t mode) {
    const mode_t readers = mode & 0444;
    return readers ? mode_t(readers >> 2) : mode_t(S_IXUSR);
}
}   // namespace

ExecState execStateOf(mode_t mode) {
    if((mode & 0111) == 0) return ExecState::Off;
    const mode_t wanted = execWanted(mode);
    return (mode & wanted) == wanted ? ExecState::On : ExecState::Mixed;
}

mode_t execApply(mode_t mode, bool allow) {
    if(!allow) return mode_t(mode & ~mode_t(0111));
    mode_t next = mode_t(mode | execWanted(mode));
    // Kernel semantics: set-user-ID acts for a class as soon as that class can execute the file (04050 runs as the owner for the group, even
    // though the owner holds no x), and set-group-ID needs the GROUP x bit (without it the bit is a legacy locking marker). The box never
    // promised to arm either: it must not hand a privilege to a class that could not run the file before. So S_ISUID is cleared when the
    // group or others GAIN x now (04644 -> 0755, 04744 -> 0755, 04754 -> 0755: running as the owner is a gain only for someone else), and
    // S_ISGID when any x is gained while the group x will be present (02644/02745 -> 0755, 02754 -> 0755: members of the group, or now
    // the owner/others, would start running with the file's group). A bit that gains nobody new (04755, 02755, 04050, 04655: only the owner
    // gets x) is left alone. Forbidding (x off) never touches them.
    const mode_t gained = mode_t(next & ~mode & 0111);
    if(gained & (S_IXGRP | S_IXOTH)) next &= ~mode_t(S_ISUID);
    if(gained && (next & S_IXGRP)) next &= ~mode_t(S_ISGID);
    return next;
}

ExecState execAggregate(const QList<ExecState>& states) {
    if(states.isEmpty()) return ExecState::Off;
    for(const ExecState state : states) {
        if(state != states.first()) return ExecState::Mixed;
    }
    return states.first();
}

ExecEligibility execEligibility(const StatInfo& st, uid_t euid, bool readOnlyFilesystem) {
    ExecEligibility out;
    if(!st.valid) out.reason = QCoreApplication::translate("PCManFM::ExplorerProperties", "Não foi possível ler as informações do item.");
    else if(st.isLink) out.reason = QCoreApplication::translate("PCManFM::ExplorerProperties", "Um link simbólico não tem permissões próprias: abra as propriedades do arquivo de destino.");
    else if(st.isDir) out.reason = QCoreApplication::translate("PCManFM::ExplorerProperties", "Pastas não são executadas como programa. Para uma pasta, a execução do sistema é o acesso a ela (Editar…).");
    else if(!S_ISREG(st.mode)) out.reason = QCoreApplication::translate("PCManFM::ExplorerProperties", "Somente arquivos comuns podem ser executados como programa.");
    else if(readOnlyFilesystem) out.reason = QCoreApplication::translate("PCManFM::ExplorerProperties", "O sistema de arquivos deste item é somente leitura.");
    else if(euid != 0 && euid != st.uid) out.reason = QCoreApplication::translate("PCManFM::ExplorerProperties", "Somente o dono ou o administrador pode alterar permissões.");
    else out.ok = true;
    return out;
}

ExecEligibility execEligibilityForPath(const QString& path) {
    const StatInfo st = statPath(path);
    bool readOnlyFs = false;
    if(st.valid && !st.isLink && !st.isDir) {
        struct statvfs vfs;
        if(statvfs(QFile::encodeName(path).constData(), &vfs) == 0) readOnlyFs = (vfs.f_flag & ST_RDONLY) != 0;
    }
    return execEligibility(st, geteuid(), readOnlyFs);
}

namespace {
QByteArray& procFdDir() { static QByteArray d = "/proc/self/fd"; return d; }
int (*&chmodFn())(const char*, mode_t) { static int (*f)(const char*, mode_t) = &::chmod; return f; }
}   // namespace
void setProcFdDirForTest(const QString& dir) { procFdDir() = dir.isEmpty() ? QByteArray("/proc/self/fd") : QFile::encodeName(dir); }
void setChmodForTest(int (*fn)(const char*, mode_t)) { chmodFn() = fn ? fn : &::chmod; }

bool setExecutable(const QString& path, bool allow, QString* error) {
    const auto fail = [&](const QString& why) {
        if(error) *error = QStringLiteral("%1: %2").arg(path, why);
        return false;
    };
    const QByteArray raw = QFile::encodeName(path);
    // O_PATH|O_NOFOLLOW: a symlink is opened as the link itself (and refused below), never its target; every later step uses this descriptor.
    const int fd = open(raw.constData(), O_PATH | O_NOFOLLOW | O_CLOEXEC);
    if(fd < 0) return fail(QString::fromLocal8Bit(strerror(errno)));
    struct stat st;
    if(fstat(fd, &st) != 0) {
        const QString why = QString::fromLocal8Bit(strerror(errno));
        close(fd);
        return fail(why);
    }
    if(S_ISLNK(st.st_mode)) { close(fd); return fail(QCoreApplication::translate("PCManFM::ExplorerProperties", "é um link simbólico; a permissão pertence ao arquivo de destino")); }
    if(!S_ISREG(st.st_mode)) { close(fd); return fail(QCoreApplication::translate("PCManFM::ExplorerProperties", "não é um arquivo comum")); }
    const mode_t next = execApply(st.st_mode & 07777, allow);
    bool ok = true;
    int err = 0;
    if(next != (st.st_mode & 07777)) {
        // chmod() on the descriptor's /proc entry acts on the inode the descriptor holds (fchmod() refuses O_PATH descriptors).
        const QByteArray viaProc = procFdDir() + "/" + QByteArray::number(fd);
        if(chmodFn()(viaProc.constData(), next) != 0) { ok = false; err = errno; }
        else {
            // Some filesystems (vfat, ntfs, a few FUSE mounts) accept chmod and keep a fixed mode: read the mode back before saying it worked.
            struct stat after;
            if(fstat(fd, &after) == 0 && (after.st_mode & 0111) != (next & 0111)) {
                close(fd);
                return fail(QCoreApplication::translate("PCManFM::ExplorerProperties", "o sistema de arquivos aceitou a mudança mas não aplicou a permissão de execução (comum em vfat, ntfs e alguns sistemas FUSE, "
                                           "que têm um modo fixo para todos os arquivos)"));
            }
        }
    }
    close(fd);
    if(ok) return true;
    if(err == ENOENT && access(procFdDir().constData(), F_OK) != 0)
        return fail(QCoreApplication::translate("PCManFM::ExplorerProperties", "não foi possível alterar a permissão: o /proc não está montado (ele é necessário para alterar o arquivo sem seguir links simbólicos)"));
    return fail(QString::fromLocal8Bit(strerror(err)));
}

bool renameEntry(const QString& path, const QString& newName, QString* newPath, QString* error) {
    if(newName.isEmpty() || newName == QLatin1String(".") || newName == QLatin1String("..") || newName.contains(QLatin1Char('/'))
       || newName.contains(QChar(0))) {
        if(error) *error = QCoreApplication::translate("PCManFM::ExplorerProperties", "O nome do arquivo não pode ser vazio nem conter “/”.");
        return false;
    }
    const QFileInfo fi(path);
    const QString target = fi.absoluteDir().filePath(newName);
    if(renameat2(AT_FDCWD, QFile::encodeName(path).constData(), AT_FDCWD, QFile::encodeName(target).constData(), RENAME_NOREPLACE) != 0) {
        if(error) {
            *error = errno == EEXIST ? QCoreApplication::translate("PCManFM::ExplorerProperties", "Já existe um item chamado “%1” nesta pasta.").arg(newName)
                                     : QCoreApplication::translate("PCManFM::ExplorerProperties", "Não foi possível renomear: %1").arg(QString::fromLocal8Bit(strerror(errno)));
        }
        return false;
    }
    if(newPath) *newPath = target;
    return true;
}

// ---- light / dark tones of Properties and of its small windows (w19). Light = the measured Win32 values the window always had (byte for byte);
// dark = the app's dark dialog tokens. A widget reads its own palette (pinned on the window), so a sub-window and a live theme change just work.
namespace PropsLook {
struct Tone {
    bool dark;
    QColor body, strip, frameBorder, page, pageBorder, tabIdle, tabBorder;
    QColor text, textDisabled, ctrlFill, ctrlFillOff, ctrlBorder, ctrlBorderOff, accent, accentInk, focusDots, listFill, listBorder, rule, mark, treeHead, linkText;
    QColor btnFill, btnBorder, btnHover, btnHoverBorder, btnPressed, btnPressedBorder, btnOffFill, btnOffText, btnOffBorder;
    QColor fieldBorder, fieldRo, selection, selectionText, rowSelect, rowSelectText, scrollTrack, scrollHandle, tipFill, tipBorder;
};
inline bool isDark(const QWidget* w) { return w && w->palette().color(QPalette::Window).lightness() < 128; }
inline Tone toneOf(bool dark) {
    Tone t;
    t.dark = dark;
    if(!dark) {
        t.body = QColor(0xf0, 0xf0, 0xf0); t.strip = QColor(0xf0, 0xf4, 0xf9); t.frameBorder = QColor(0x4a, 0x4a, 0x4a); t.page = QColor(0xf9, 0xf9, 0xf9);
        t.pageBorder = QColor(0xe5, 0xe5, 0xe5); t.tabIdle = QColor(0xf3, 0xf3, 0xf3); t.tabBorder = QColor(0xe5, 0xe5, 0xe5);
        t.text = QColor(0x1b, 0x1b, 0x1b); t.textDisabled = QColor(0x8a, 0x8a, 0x8a); t.ctrlFill = QColor(0xfd, 0xfd, 0xfd); t.ctrlFillOff = QColor(0xf0, 0xf0, 0xf0);
        t.ctrlBorder = QColor(0x33, 0x33, 0x33); t.ctrlBorderOff = QColor(0xbb, 0xbb, 0xbb); t.accent = QColor(0x00, 0x67, 0xc0); t.accentInk = Qt::white;
        t.focusDots = QColor(0x5e, 0x65, 0x70); t.listFill = Qt::white; t.listBorder = QColor(0x83, 0x83, 0x83); t.rule = QColor(0xd5, 0xd5, 0xd5); t.mark = QColor(0x8a, 0x8a, 0x8a);
        t.treeHead = QColor(0xe5, 0xe5, 0xe5); t.linkText = QColor(0x1e, 0x3a, 0x8a);
        t.btnFill = QColor(0xfd, 0xfd, 0xfd); t.btnBorder = QColor(0xd0, 0xd0, 0xd0); t.btnHover = QColor(0xe5, 0xf1, 0xfb); t.btnHoverBorder = QColor(0x00, 0x78, 0xd4);
        t.btnPressed = QColor(0xcc, 0xe4, 0xf7); t.btnPressedBorder = QColor(0x00, 0x54, 0x99); t.btnOffFill = QColor(0xf9, 0xf9, 0xf9); t.btnOffText = QColor(0xa0, 0xa0, 0xa0);
        t.btnOffBorder = QColor(0xe9, 0xe9, 0xe9);
        t.fieldBorder = QColor(0xec, 0xec, 0xec); t.fieldRo = QColor(0xf9, 0xf9, 0xf9); t.selection = QColor(0x00, 0x78, 0xd4); t.selectionText = Qt::white;
        t.rowSelect = QColor(0xcc, 0xe8, 0xff); t.rowSelectText = QColor(0x1b, 0x1b, 0x1b); t.scrollTrack = QColor(0xf0, 0xf0, 0xf0); t.scrollHandle = QColor(0xcd, 0xcd, 0xcd);
        t.tipFill = QColor(0xf9, 0xf9, 0xf9); t.tipBorder = QColor(0xe9, 0xe9, 0xe9);
    } else {
        const ExplorerDialogTheme d = ExplorerDialogTheme::of(true);
        t.body = d.body; t.strip = d.titleBar; t.frameBorder = d.border; t.page = QColor(0x32, 0x32, 0x32);
        t.pageBorder = QColor(0x44, 0x44, 0x44); t.tabIdle = QColor(0x2a, 0x2a, 0x2a); t.tabBorder = QColor(0x44, 0x44, 0x44);
        t.text = QColor(0xf5, 0xf5, 0xf5); t.textDisabled = QColor(0x9a, 0x9a, 0x9a); t.ctrlFill = QColor(0x2b, 0x2b, 0x2b); t.ctrlFillOff = QColor(0x2c, 0x2c, 0x2c);
        t.ctrlBorder = QColor(0x9b, 0x9b, 0x9b); t.ctrlBorderOff = QColor(0x5a, 0x5a, 0x5a); t.accent = d.accent; t.accentInk = QColor(0, 0, 0);
        t.focusDots = QColor(0xd0, 0xd0, 0xd0); t.listFill = QColor(0x1f, 0x1f, 0x1f); t.listBorder = QColor(0x6b, 0x6b, 0x6b); t.rule = QColor(0x4d, 0x4d, 0x4d); t.mark = QColor(0xb0, 0xb0, 0xb0);
        t.treeHead = QColor(0x44, 0x44, 0x44); t.linkText = d.link;
        t.btnFill = d.msgButtonFill; t.btnBorder = d.msgButtonBorder; t.btnHover = d.msgButtonHover; t.btnHoverBorder = d.msgButtonHoverBorder;
        t.btnPressed = d.msgButtonPressed; t.btnPressedBorder = d.msgButtonPressedBorder; t.btnOffFill = QColor(0x2c, 0x2c, 0x2c); t.btnOffText = QColor(0x8a, 0x8a, 0x8a);
        t.btnOffBorder = QColor(0x44, 0x44, 0x44);
        t.fieldBorder = QColor(0x4a, 0x4a, 0x4a); t.fieldRo = QColor(0x32, 0x32, 0x32); t.selection = QColor(0x1b, 0x5e, 0x96); t.selectionText = Qt::white;
        t.rowSelect = QColor(0x1b, 0x5e, 0x96); t.rowSelectText = Qt::white; t.scrollTrack = QColor(0x2c, 0x2c, 0x2c); t.scrollHandle = QColor(0x6a, 0x6a, 0x6a);
        t.tipFill = QColor(0x2b, 0x2b, 0x2b); t.tipBorder = QColor(0x4a, 0x4a, 0x4a);
    }
    return t;
}
inline Tone toneFor(const QWidget* w) { return toneOf(isDark(w)); }
// the light palette Properties always pinned on itself, and its dark twin
inline QPalette paletteOf(const Tone& t) {
    QPalette p;
    p.setColor(QPalette::Window, t.body); p.setColor(QPalette::Base, t.listFill); p.setColor(QPalette::Button, t.btnFill);
    for(auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) { p.setColor(role, t.text); if(t.dark) p.setColor(QPalette::Disabled, role, t.textDisabled); }
    p.setColor(QPalette::Highlight, t.selection); p.setColor(QPalette::HighlightedText, t.selectionText);
    p.setColor(QPalette::ToolTipBase, t.tipFill); p.setColor(QPalette::ToolTipText, t.text);
    if(t.dark) p.setColor(QPalette::Link, t.linkText);
    return p;
}
// Style sheet of the window and of the widgets that carry its look (the object names are the ones the window sets).
inline QString sheetOf(const Tone& t) {
    QString s = QStringLiteral(R"CSS(
QDialog#explorerProperties QLabel { color:@text@; background:transparent; }
QDialog#explorerProperties QLabel:disabled { color:@textDisabled@; }
QWidget#propsTitle { background:transparent; }
QFrame#propsPage { background:@page@; border:1px solid @pageBorder@; }
QFrame#propsPage QWidget#propsPageBody { background:@page@; }
QFrame#propsSeparator, QFrame#propsExecuteRule { background:@rule@; }
QDialog#explorerProperties QPushButton { background:@btnFill@; color:@text@; border:1px solid @btnBorder@; border-radius:3px; margin:1px; padding:0; }
QDialog#explorerProperties QPushButton:default { border-color:@btnHoverBorder@; }
QDialog#explorerProperties QPushButton:hover { background:@btnHover@; border-color:@btnHoverBorder@; }
QDialog#explorerProperties QPushButton:pressed { background:@btnPressed@; border-color:@btnPressedBorder@; }
QDialog#explorerProperties QPushButton:disabled { background:@btnOffFill@; color:@btnOffText@; border-color:@btnOffBorder@; }
QDialog#explorerProperties QLineEdit { background:@listFill@; color:@text@; border:1px solid @fieldBorder@; border-bottom:1px solid @listBorder@; border-radius:3px; padding:0 3px; selection-background-color:@selection@; selection-color:@selectionText@; }
QDialog#explorerProperties QLineEdit:read-only { background:@fieldRo@; }
QDialog#explorerProperties QListWidget, QDialog#explorerProperties QTreeWidget { background:@listFill@; color:@text@; border:1px solid @listBorder@; outline:0; }
QDialog#explorerProperties QListWidget::item:selected { background:@selection@; color:@selectionText@; }
QDialog#explorerProperties QTreeWidget::item:selected { background:@rowSelect@; color:@rowSelectText@; }
QDialog#explorerProperties QHeaderView::section { background:@listFill@; color:@text@; border:0; border-right:1px solid @treeHead@; padding:0 4px; height:23px; }
QDialog#explorerProperties QScrollBar:vertical { background:@scrollTrack@; width:10px; margin:0; }
QDialog#explorerProperties QScrollBar::handle:vertical { background:@scrollHandle@; min-height:20px; border-radius:2px; }
QDialog#explorerProperties QScrollBar::add-line, QDialog#explorerProperties QScrollBar::sub-line { height:0; }
QToolTip { background:@tipFill@; color:@text@; border:1px solid @tipBorder@; }
)CSS");
    const QPair<const char*, QColor> table[] = {
        {"text", t.text}, {"textDisabled", t.textDisabled}, {"page", t.page}, {"pageBorder", t.pageBorder}, {"rule", t.rule}, {"btnFill", t.btnFill}, {"btnBorder", t.btnBorder},
        {"btnHover", t.btnHover}, {"btnHoverBorder", t.btnHoverBorder}, {"btnPressed", t.btnPressed}, {"btnPressedBorder", t.btnPressedBorder}, {"btnOffFill", t.btnOffFill},
        {"btnOffText", t.btnOffText}, {"btnOffBorder", t.btnOffBorder}, {"listFill", t.listFill}, {"fieldBorder", t.fieldBorder}, {"listBorder", t.listBorder},
        {"selection", t.selection}, {"selectionText", t.selectionText}, {"fieldRo", t.fieldRo}, {"rowSelect", t.rowSelect}, {"rowSelectText", t.rowSelectText},
        {"treeHead", t.treeHead}, {"scrollTrack", t.scrollTrack}, {"scrollHandle", t.scrollHandle}, {"tipFill", t.tipFill}, {"tipBorder", t.tipBorder}};
    for(const auto& kv : table) s.replace(QLatin1Char('@') + QLatin1String(kv.first) + QLatin1Char('@'), kv.second.name());
    return s;
}
}  // namespace PropsLook

// "Confirmar Alterações de Atributo" (batch L8-c, M-G section 4): a Win32 dialog, 388 x 247 on the VM, light in both themes. The radio
// buttons of Windows 11 are the same classic ones as the check boxes of Properties.
namespace {
class ClassicRadio final : public QRadioButton {
public:
    using QRadioButton::QRadioButton;
    double k() const { return qMax(1.0, QFontInfo(QApplication::font()).pixelSize() / 12.0); }
    int boxSize() const { return qRound(13 * k()); }
    int textX() const { return qRound(19 * k()); }
    QSize sizeHint() const override {
        return {textX() + int(std::ceil(fontMetrics().horizontalAdvance(text()))) + 2, qMax(qRound(16 * k()), fontMetrics().height())};
    }
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    bool hitButton(const QPoint& pos) const override { return rect().contains(pos); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int bs = boxSize();
        const QRectF box(0.5, (height() - bs) / 2 + 0.5, bs - 1, bs - 1);
        const bool on = isChecked(), enabled = isEnabled();
        const PropsLook::Tone t = PropsLook::toneFor(this);
        const QColor accent = t.accent;
        p.setPen(QPen(on && enabled ? accent : (enabled ? t.ctrlBorder : t.ctrlBorderOff), 1));
        p.setBrush(enabled ? t.ctrlFill : t.ctrlFillOff);
        p.drawEllipse(box);
        if(on) {
            p.setPen(Qt::NoPen);
            p.setBrush(enabled ? accent : t.ctrlBorderOff);
            p.drawEllipse(box.center(), bs * 0.27, bs * 0.27);
        }
        p.setPen(enabled ? t.text : t.textDisabled);
        p.drawText(QRect(textX(), 0, width() - textX(), height()), Qt::AlignVCenter | Qt::AlignLeft, text());
        if(hasFocus()) {
            p.setPen(QPen(PropsLook::toneFor(this).focusDots, 1, Qt::DotLine));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(textX() - 1.5, 0.5, width() - textX() + 0.5, height() - 1));
        }
    }
};
}  // namespace

int askRecursiveAttributes(QWidget* parent, bool makeReadOnly) {
    ExplorerFramedDialog dlg(parent, QCoreApplication::translate("PCManFM::ExplorerProps::Attributes", "Confirmar Alterações de Atributo"), ExplorerFramedDialog::classicTheme());
    dlg.setObjectName(QStringLiteral("explorerPropertiesAttributes"));
    dlg.setFont(QApplication::font());
    // The dialog owns its look: the Properties window's cascading sheet only covers it when it is that window's child. Light = the measured Win32 look,
    // dark = the app's dark dialog (w19: it followed neither the scheme nor a theme change).
    dlg.followApp(QStringLiteral(
        "QDialog#explorerPropertiesAttributes QLabel { color:#1b1b1b; background:transparent; }"
        "QDialog#explorerPropertiesAttributes QPushButton { background:#fdfdfd; color:#1b1b1b; border:1px solid #d0d0d0; border-radius:3px; margin:1px; padding:0; }"
        "QDialog#explorerPropertiesAttributes QPushButton:default { border-color:#0078d4; }"
        "QDialog#explorerPropertiesAttributes QPushButton:hover { background:#e5f1fb; border-color:#0078d4; }"
        "QDialog#explorerPropertiesAttributes QPushButton:pressed { background:#cce4f7; border-color:#005499; }"),
        QStringLiteral("QPushButton { margin:1px; padding:0; }"));   // dark: the fixed 75 x 23 buttons of this dialog keep their size
    QWidget* c = dlg.client();
    const QFontMetrics fm(dlg.font());
    const int line = qMax(15, fm.height());
    const double k = qMax(1.0, QFontInfo(QApplication::font()).pixelSize() / 12.0);
    const int pad = 10;
    const int indentX = 56, radioX = 54;
    const QString what = makeReadOnly ? QCoreApplication::translate("PCManFM::ExplorerProps::Attributes", "definir como somente leitura") : QCoreApplication::translate("PCManFM::ExplorerProps::Attributes", "remover definição somente leitura");
    const QString lead = QCoreApplication::translate("PCManFM::ExplorerProps::Attributes", "Você optou por fazer as seguintes alterações de atributo:");
    const QString ask = QCoreApplication::translate("PCManFM::ExplorerProps::Attributes", "Deseja aplicar esta alteração apenas à pasta ou também a todas as subpastas e arquivos?");
    auto* onlyBtn = new ClassicRadio(QCoreApplication::translate("PCManFM::ExplorerProps::Attributes", "Aplicar as alterações apenas a esta pasta"), c);
    auto* allBtn = new ClassicRadio(QCoreApplication::translate("PCManFM::ExplorerProps::Attributes", "Aplicar as alterações a esta pasta, subpastas e arquivos"), c);
    onlyBtn->setObjectName(QStringLiteral("attrOnlyFolder"));
    allBtn->setObjectName(QStringLiteral("attrAll"));
    allBtn->setChecked(true);
    const int radioW = qMax(onlyBtn->sizeHint().width(), allBtn->sizeHint().width());
    const int clientW = qMax(386, radioX + radioW + 2 * pad);
    const int textW = clientW - 2 * pad;
    auto textHeight = [&](const QString& t, int w) { return qMax(line, fm.boundingRect(0, 0, w, 10000, Qt::TextWordWrap, t).height()); };
    auto label = [&](const QString& t, int x, int y, int w, const char* name) {
        auto* l = new QLabel(t, c);
        l->setObjectName(QString::fromLatin1(name));
        l->setWordWrap(true);
        l->setTextFormat(Qt::PlainText);
        l->setGeometry(x, y, w, textHeight(t, w));
        return l;
    };
    int y = 9;
    auto* l1 = label(lead, pad, y, textW, "attrLead");
    y += l1->height() + 11;
    auto* l2 = label(what, indentX, y, clientW - indentX - pad, "attrWhat");
    y += l2->height() + 23;
    auto* l3 = label(ask, pad, y, textW, "attrQuestion");
    y += l3->height() + 11;
    const int radioH = qMax(qRound(18 * k), allBtn->sizeHint().height());
    onlyBtn->setGeometry(radioX, y, radioW, radioH);
    y += radioH + 6;
    allBtn->setGeometry(radioX, y, radioW, radioH);
    y += radioH + 23;
    auto* ok = new QPushButton(QCoreApplication::translate("PCManFM::ExplorerProps::Attributes", "OK"), c);
    ok->setObjectName(QStringLiteral("attrOk"));
    auto* cancel = new QPushButton(QCoreApplication::translate("PCManFM::ExplorerProps::Attributes", "Cancelar"), c);
    cancel->setObjectName(QStringLiteral("attrCancel"));
    const int bw = qRound(75 * k), bh = qRound(23 * k);
    cancel->setGeometry(clientW - 14 - bw, y, bw, bh);
    ok->setGeometry(clientW - 14 - 2 * bw - 8, y, bw, bh);
    ok->setDefault(true);
    ok->setAutoDefault(true);
    dlg.setClientSize(QSize(clientW, y + bh + 13));
    QObject::connect(ok, &QPushButton::clicked, &dlg, &QDialog::accept);
    QObject::connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
    ok->setFocus();
    if(dlg.exec() != QDialog::Accepted) return 0;
    return onlyBtn->isChecked() ? 1 : 2;
}


Prompts& prompts() {
    static Prompts p = [] {
        Prompts d;
        d.confirm = [](QWidget* parent, const QString& title, const QString& text) {
            QMessageBox box(QMessageBox::Question, title, text, QMessageBox::NoButton, parent);
            auto* yes = box.addButton(QCoreApplication::translate("PCManFM::ExplorerProperties", "Sim"), QMessageBox::YesRole);
            auto* no = box.addButton(QCoreApplication::translate("PCManFM::ExplorerProperties", "Não"), QMessageBox::NoRole);
            box.setEscapeButton(no);   // Esc / X = No (never the confirmed answer); declared here, not left to the box's own detection
            box.exec();
            return box.clickedButton() == yes;
        };
        d.recursiveChoice = [](QWidget* parent, bool makeReadOnly) { return askRecursiveAttributes(parent, makeReadOnly); };
        d.error = [](QWidget* parent, const QString& text) {
            QMessageBox box(QMessageBox::Warning, QCoreApplication::translate("PCManFM::ExplorerProperties", "Propriedades"), text, QMessageBox::Ok, parent);
            // D6 `dialog-warning`: Clean art only while that set is active and has it; otherwise the style's Warning icon stays.
            // Question/Critical have no captured art. The pixmap takes the box's own device pixel ratio (physical 32 x DPR).
            if(const QIcon art = ExplorerCleanIcon::cleanArt(QStringLiteral("dialog-warning")); !art.isNull()) {
                const QPixmap pixmap = art.pixmap(QSize(32, 32), box.devicePixelRatioF());
                if(!pixmap.isNull()) box.setIconPixmap(pixmap);
            }
            box.exec();
        };
        return d;
    }();
    return p;
}

// =================================================================== recursive counter ==============================
TreeCounter::TreeCounter(QStringList roots, bool includeRoots, QObject* parent) :
    QThread(parent), roots_(std::move(roots)), includeRoots_(includeRoots) {
    qRegisterMetaType<PCManFM::ExplorerProps::Totals>();
}

TreeCounter::~TreeCounter() {
    cancel();
    wait();
}

namespace {
struct Walker {
    Totals totals;
    const std::atomic<bool>* cancel;
    std::function<void()> tick;
    std::set<std::pair<dev_t, ino_t>> seenLinks;
    bool canceled = false;

    void account(const struct stat& st, bool isRoot, bool includeRoot) {
        if(S_ISDIR(st.st_mode)) {
            if(!isRoot || includeRoot) ++totals.dirs;
            return;
        }
        if(st.st_nlink > 1 && !seenLinks.insert({st.st_dev, st.st_ino}).second) {
            ++totals.files;   // listed, but its data is counted once
            return;
        }
        ++totals.files;
        if(S_ISREG(st.st_mode)) totals.bytes += qulonglong(st.st_size);
        totals.disk += qulonglong(st.st_blocks) * 512;
    }

    void walk(const std::string& path, bool isRoot, bool includeRoot) {
        if(cancel && cancel->load()) { canceled = true; return; }
        struct stat st;
        if(lstat(path.c_str(), &st) != 0) return;
        account(st, isRoot, includeRoot);
        if(tick) tick();
        if(!S_ISDIR(st.st_mode)) return;   // symlinks (even to folders) are never followed
        DIR* d = opendir(path.c_str());
        if(!d) return;
        while(auto* e = readdir(d)) {
            if(e->d_name[0] == '.' && (e->d_name[1] == 0 || (e->d_name[1] == '.' && e->d_name[2] == 0))) continue;
            walk(path + "/" + e->d_name, false, includeRoot);
            if(canceled) break;
        }
        closedir(d);
    }
};
}   // namespace

bool TreeCounter::count(const QStringList& roots, bool includeRoots, Totals* out, const std::atomic<bool>* cancel) {
    Walker w;
    w.cancel = cancel;
    for(const auto& root : roots) {
        w.walk(QFile::encodeName(root).toStdString(), true, includeRoots);
        if(w.canceled) break;
    }
    if(out) *out = w.totals;
    return !w.canceled;
}

void TreeCounter::run() {
    Walker w;
    w.cancel = &cancel_;
    QElapsedTimer clock;
    clock.start();
    qint64 last = 0;
    w.tick = [&] {
        if(clock.elapsed() - last >= 100) {
            last = clock.elapsed();
            Q_EMIT progress(w.totals);
        }
    };
    for(const auto& root : roots_) {
        w.walk(QFile::encodeName(root).toStdString(), true, includeRoots_);
        if(w.canceled) break;
    }
    totals_ = w.totals;
    canceled_ = w.canceled;
    Q_EMIT done(w.totals, w.canceled);
}

}   // namespace ExplorerProps

// =================================================================== dialog =========================================
namespace {
using namespace ExplorerProps;

// Reference (96 dpi) measurements; every one of them is multiplied by the dialog's scale `s_` (font pixel size / 12).
constexpr int kRefWidth = 363, kRefHeight = 498, kRefTitleH = 31, kRefRadius = 8;

QString ownerName(uid_t uid) {
    if(const passwd* pw = getpwuid(uid)) return QString::fromLocal8Bit(pw->pw_name);
    return QString::number(uid);
}
QString groupName(gid_t gid) {
    if(const group* gr = getgrgid(gid)) return QString::fromLocal8Bit(gr->gr_name);
    return QString::number(gid);
}

// The property sheet is laid out in Windows' 96 dpi pixels; a larger system font scales it the way Win32 dialog units do.
double fontScale() { return qMax(1.0, QFontInfo(QApplication::font()).pixelSize() / 12.0); }

// Lines a text needs in a column of `width` px (word wrap), measured with the metrics the label paints with.
int linesFor(const QFontMetricsF& fm, const QString& text, double width) {
    if(text.isEmpty()) return 1;
    int lines = 0;
    for(const QString& part : text.split(QLatin1Char('\n'))) {
        const QRectF r = fm.boundingRect(QRectF(0, 0, qMax(1.0, width), 1e6), Qt::TextWordWrap | Qt::AlignLeft, part.isEmpty() ? QStringLiteral(" ") : part);
        lines += qMax(1, qRound(r.height() / fm.lineSpacing()));
    }
    return lines;
}

// A one-line value that may be longer than its column (paths, application names). It is painted with a middle ellipsis; the full
// text is the label's text(), its tooltip, and what "Copiar" (context menu, Ctrl+C) puts on the clipboard.
class ElidedLabel final : public QLabel, public TextFitProvider {
    Q_DECLARE_TR_FUNCTIONS(PCManFM::ExplorerProperties)
public:
    explicit ElidedLabel(QWidget* parent) : QLabel(parent) {
        setTextFormat(Qt::PlainText);   // paths and names: never HTML
        setFocusPolicy(Qt::ClickFocus);
        setContextMenuPolicy(Qt::CustomContextMenu);
        connect(this, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
            QMenu menu(this);
            menu.addAction(tr("Copiar"), this, [this] { copyFull(); });
            menu.exec(mapToGlobal(pos));
        });
    }
    void setValue(const QString& value) {
        const QString text = explorerSafeText(value);   // a name or a path is attacker-controlled: no bidi / control character reaches the label
        setText(text);
        setToolTip(text);
        update();
    }
    void copyFull() const { QGuiApplication::clipboard()->setText(text()); }
    // Measured with the metrics the text is painted (and audited) with: the device-aware ones. Qt lays the two halves of a middle elision
    // out apart, so the joined result can come out a few px wider than asked (kerning at the join; about 1 name in 10000 at a fractional
    // DPR, which made the text-fit sweep fail now and then depending on the random name of its temporary directory): shrink until it fits.
    QString elided() const {
        const QFontMetricsF fm(font(), this);
        const qreal room = contentsRect().width();
        QString shown = fm.elidedText(text(), Qt::ElideMiddle, room);
        for(qreal ask = room - 1; ask > 0 && fm.horizontalAdvance(shown) > room; ask -= 1) shown = fm.elidedText(text(), Qt::ElideMiddle, ask);
        return shown;
    }
    QList<TextFitCell> textFitCells() const override {
        const QString shown = elided();
        return {{shown, QRectF(contentsRect()), false, shown != text() ? text() : QString()}};
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        style()->drawItemText(&p, contentsRect(), int(alignment()), palette(), isEnabled(), elided(), foregroundRole());
    }
    void keyPressEvent(QKeyEvent* e) override {
        if(e->matches(QKeySequence::Copy)) copyFull(); else QLabel::keyPressEvent(e);
    }
};

// ---- window chrome ------------------------------------------------------------------------------------------------------------
// Properties is an independent top-level window (not a child of the file manager) drawn without the window manager's frame, so the
// Windows 11 look (30 px title bar, radius 8) is ours. How the rounded corners are produced depends on what the display can do:
//  * Translucent: a compositor is PROVEN (_NET_WM_CM_S0 has an owner; the platform always composes: Wayland, offscreen) -> ARGB window, anti-aliased corners.
//  * Mask:        X11 without a compositor -> opaque window shaped with a region (jagged, but no black corners).
//  * Plain:       EXPLORER_PROPS_CHROME=plain (square corners, for comparison/diagnosis).
using ExplorerWindowShape::Chrome;   // the mechanism (compositor proof, mask, _GTK_FRAME_EXTENTS) is shared with the main window: explorerwindowshape.h

Chrome chromeMode() {
    return ExplorerWindowShape::chromeFromName(qgetenv("EXPLORER_PROPS_CHROME"), ExplorerWindowShape::automaticChrome());
}

using ExplorerWindowShape::roundedPath;

// Win32-style check box: 13x13 box, tri-state square, text right of it. Painted by hand so no platform style (dark) leaks in.
class ClassicCheck final : public QCheckBox {
public:
    using QCheckBox::QCheckBox;
    double k() const { return fontScale(); }
    int boxSize() const { return qRound(13 * k()); }
    int textX() const { return qRound(19 * k()); }
    // A long caption may wrap inside `width` px instead of growing the box (the "Executar" option): sizeHint() is then the wrapped size and the
    // box sits on the first line. 0 = the original single line.
    void setWrapWidth(int width) { wrapWidth_ = width; updateGeometry(); }
    // device-aware height (QFontMetricsF is 24.5 px where the integer metrics say 24 at a 150 % font): rounded UP, like the dialog's lineH()
    int firstLineHeight() const { return qMax(qRound(16 * k()), int(std::ceil(QFontMetricsF(font(), this).height()))); }
    QSize sizeHint() const override {
        if(wrapWidth_ > 0) {
            const QRectF need = QFontMetricsF(font(), this).boundingRect(QRectF(0, 0, qMax(1, wrapWidth_ - textX() - 2), 100000), Qt::TextWordWrap | Qt::AlignLeft, text());
            const int lines = qMax(1, int(std::ceil(need.height() / QFontMetricsF(font(), this).lineSpacing() - 0.01)));
            return {qMin(wrapWidth_, textX() + int(std::ceil(need.width())) + 2), firstLineHeight() + (lines - 1) * int(std::ceil(QFontMetricsF(font(), this).lineSpacing()))};
        }
        return {textX() + int(std::ceil(fontMetrics().horizontalAdvance(text()))) + 2, qMax(qRound(16 * k()), fontMetrics().height())};
    }
    QSize minimumSizeHint() const override { return sizeHint(); }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int bs = boxSize();
        const int boxArea = wrapWidth_ > 0 ? firstLineHeight() : height();   // wrapped: the box is centred on the first line
        const QRectF box(0.5, (boxArea - bs) / 2 + 0.5, bs - 1, bs - 1);   // integer centring: the same pixels as the reference painter
        // D5 `checkbox-unchecked` / `checkbox-checked` (13x13, same art in both schemes) while the clean set is active and has them.
        // PartiallyChecked and disabled boxes have no captured art: they keep the painter.
        const QIcon art = ExplorerCleanIcon::checkboxArt(this);
        if(!art.isNull()) {
            art.paint(&p, QRect(0, (boxArea - bs) / 2, bs, bs));
        } else {
            const bool on = checkState() != Qt::Unchecked;
            const PropsLook::Tone t = PropsLook::toneFor(this);
            const QColor accent = t.accent;
            p.setPen(QPen(on ? accent : (isEnabled() ? t.ctrlBorder : t.ctrlBorderOff), 1));
            p.setBrush(on ? accent : (isEnabled() ? t.ctrlFill : t.ctrlFillOff));
            p.drawRoundedRect(box, 2.5 * k(), 2.5 * k());
            p.setPen(QPen(t.accentInk, 1.5 * k(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            if(checkState() == Qt::Checked) {
                p.drawPolyline(QPolygonF({box.center() + QPointF(-3.2, 0.2) * k(), box.center() + QPointF(-1, 2.6) * k(), box.center() + QPointF(3.4, -2.6) * k()}));
            } else if(checkState() == Qt::PartiallyChecked) {
                p.drawLine(box.center() + QPointF(-3, 0) * k(), box.center() + QPointF(3, 0) * k());
            }
        }
        p.setPen(isEnabled() ? PropsLook::toneFor(this).text : PropsLook::toneFor(this).textDisabled);
        if(wrapWidth_ > 0) p.drawText(QRect(textX(), (firstLineHeight() - fontMetrics().height()) / 2, width() - textX(), height()), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap, text());
        else p.drawText(QRect(textX(), 0, width() - textX(), height()), Qt::AlignVCenter | Qt::AlignLeft, text());
        if(hasFocus()) {
            p.setPen(QPen(PropsLook::toneFor(this).focusDots, 1, Qt::DotLine));
            p.setBrush(Qt::NoBrush);
            p.drawRect(QRectF(textX() - 1.5, 0.5, width() - textX() + 0.5, height() - 1));
        }
    }
private:
    int wrapWidth_ = 0;
};

class CloseButton final : public QAbstractButton {
public:
    explicit CloseButton(QWidget* parent, double scale, qreal cornerRadius) : QAbstractButton(parent), k_(scale), radius_(cornerRadius) {
        setFixedSize(qRound(46 * scale), qRound(30 * scale));
        setFocusPolicy(Qt::NoFocus);
        setMouseTracking(true);
    }
protected:
    void enterEvent(QEnterEvent*) override { update(); }
    void leaveEvent(QEvent*) override { update(); }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool hot = underMouse();
        if(hot) {   // the hover fill follows the window's rounded top-right corner
            QPainterPath path;
            const qreal w = width(), h = height(), r = radius_;
            path.moveTo(0, 0);
            if(r > 0) { path.lineTo(w - r, 0); path.arcTo(QRectF(w - 2 * r, 0, 2 * r, 2 * r), 90, -90); } else path.lineTo(w, 0);
            path.lineTo(w, h);
            path.lineTo(0, h);
            path.closeSubpath();
            p.fillPath(path, QColor(0xc4, 0x2b, 0x1c));
        }
        p.setPen(QPen(hot ? Qt::white : PropsLook::toneFor(this).text, 1));
        const QPointF c(width() / 2.0, height() / 2.0);
        p.drawLine(c + QPointF(-5, -5) * k_, c + QPointF(5, 5) * k_);
        p.drawLine(c + QPointF(-5, 5) * k_, c + QPointF(5, -5) * k_);
    }
private:
    double k_;
    qreal radius_;
};

// The tab strip. Reproduces TCS_MULTILINE: rows of tabs, the row that owns the active tab sits right above the page.
class TabStrip final : public QWidget, public TextFitProvider {
public:
    explicit TabStrip(QWidget* parent) : QWidget(parent) { setObjectName(QStringLiteral("propsTabs")); setMouseTracking(true); }
    int rowH() const { return qMax(18, qRound(18 * fontScale())); }
    int addTab(const QString& label) { labels_ << label; relayout(); return labels_.size() - 1; }
    int current() const { return current_; }
    void setCurrent(int index) { if(index != current_ && index >= 0 && index < labels_.size()) { current_ = index; relayout(); changed(index); } }
    int rowCount() const { return rows_.size(); }
    QList<QList<int>> rows() const { return rows_; }
    QRect tabRect(int index) const { return rects_.value(index); }
    QList<TextFitCell> textFitCells() const override {
        QList<TextFitCell> cells;
        for(int i = 0; i < labels_.size(); ++i) cells.append({labels_[i], QRectF(rects_.value(i).adjusted(0, 0, 0, -1)), false, {}});
        return cells;
    }
    QList<int> tabWidths() const {
        QList<int> w;
        for(const auto& l : labels_) w << int(std::ceil(fontMetrics().horizontalAdvance(l))) + qRound(18 * fontScale());
        return w;
    }
    std::function<void(int)> changed = [](int) {};
    void relayout() {
        rows_ = layoutTabRows(tabWidths(), width(), current_);
        rects_.assign(labels_.size(), QRect());
        const auto widths = tabWidths();
        const int kRowH = rowH();
        for(int r = 0; r < rows_.size(); ++r) {
            int sum = 0;
            for(int i : rows_[r]) sum += widths[i];
            const int extra = rows_.size() > 1 ? width() - sum : 0;   // justified only in multi-row mode
            int x = 0, left = extra;
            for(int n = 0; n < rows_[r].size(); ++n) {
                const int i = rows_[r][n];
                int w = widths[i];
                if(extra > 0) { const int add = n == rows_[r].size() - 1 ? left : extra / rows_[r].size(); w += add; left -= add; }
                rects_[i] = QRect(x, r * kRowH, w, kRowH + 1);
                x += w;
            }
        }
        setFixedHeight(rows_.size() * kRowH + 1);
        update();
    }
protected:
    void resizeEvent(QResizeEvent*) override { relayout(); }
    void mousePressEvent(QMouseEvent* e) override {
        for(int i = 0; i < rects_.size(); ++i) if(rects_[i].contains(e->pos())) { setCurrent(i); setFocus(); return; }
    }
    void keyPressEvent(QKeyEvent* e) override {
        if(e->key() == Qt::Key_Right || e->key() == Qt::Key_Left) setCurrent((current_ + (e->key() == Qt::Key_Right ? 1 : labels_.size() - 1)) % labels_.size());
        else QWidget::keyPressEvent(e);
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const PropsLook::Tone t = PropsLook::toneFor(this);
        const QColor border = t.tabBorder;
        for(int i = 0; i < labels_.size(); ++i) {
            if(i == current_) continue;
            const QRect r = rects_[i];
            p.setPen(border);
            p.setBrush(t.tabIdle);
            p.drawRect(r.adjusted(0, 0, -1, -1));
            p.setPen(t.text);
            p.drawText(r.adjusted(0, 0, 0, -1), Qt::AlignCenter, labels_[i]);
        }
        if(current_ >= 0) {   // active tab: page colour, no bottom edge, 1px wider on each side like Win32
            QRect r = rects_[current_].adjusted(-1, -1, 1, 0);
            r.setTop(std::max(0, r.top()));
            p.setPen(border);
            p.setBrush(t.page);
            p.drawRect(r.adjusted(0, 0, -1, -1));
            p.setPen(t.page);
            p.drawLine(r.left() + 1, r.bottom(), r.right() - 1, r.bottom());
            p.setPen(t.text);
            p.drawText(r.adjusted(0, 0, 0, -1), Qt::AlignCenter, labels_[current_]);
            if(hasFocus()) {
                p.setPen(QPen(t.focusDots, 1, Qt::DotLine));
                p.setBrush(Qt::NoBrush);
                p.drawRect(r.adjusted(4, 3, -5, -4));
            }
        }
    }
private:
    QStringList labels_;
    QList<QRect> rects_;
    QList<QList<int>> rows_;
    int current_ = 0;
};

// Draws Permitir/Negar marks for the Security page.
class PermissionView final : public QWidget, public TextFitProvider {
public:
    explicit PermissionView(QWidget* parent) : QWidget(parent) { setObjectName(QStringLiteral("propsPermissions")); }
    struct Row { QString label; bool allowed; };
    double k() const { return fontScale(); }
    int rowH() const { return qMax(qRound(18 * k()), fontMetrics().height() + 2); }
    int totalHeight() const { return 3 + 3 * rowH() + 3; }
    void setRows(QList<Row> rows) {
        rows_ = std::move(rows);
        QString marks;   // testable mirror of what is painted: "110" = Leitura and Gravação allowed, Execução denied
        for(const Row& r : std::as_const(rows_)) marks += r.allowed ? QLatin1Char('1') : QLatin1Char('0');
        setProperty("allowedRows", marks);
        update();
    }
    const QList<Row>& rows() const { return rows_; }
    QList<TextFitCell> textFitCells() const override {
        QList<TextFitCell> cells;
        for(int i = 0; i < rows_.size(); ++i) cells.append({rows_[i].label, labelRect(i), false, {}});
        return cells;
    }
    // Where the marks sit (centres, reference 211 / 274), shared by the labels "Permitir"/"Negar" above.
    int allowX() const { return qRound(211 * k()); }
    int denyX() const { return qRound(274 * k()); }
protected:
    QRectF labelRect(int i) const { return QRectF(qRound(10 * k()), 3 + i * rowH(), allowX() - qRound(10 * k()) - qRound(8 * k()), rowH()); }   // w29: 8 (was 14) px before the mark column: "Auf Ordner zugreifen (Ausführen)"
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        const PropsLook::Tone t = PropsLook::toneFor(this);
        p.fillRect(rect(), t.listFill);
        p.setPen(t.listBorder);
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.setRenderHint(QPainter::Antialiasing);
        for(int i = 0; i < rows_.size(); ++i) {
            const int y = 3 + i * rowH();
            p.setPen(t.text);
            p.drawText(labelRect(i), Qt::AlignVCenter, rows_[i].label);
            const int markX = rows_[i].allowed ? allowX() : denyX();
            p.setPen(QPen(t.mark, 1.6 * k(), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const double cy = y + rowH() / 2.0;
            p.drawPolyline(QPolygonF({QPointF(markX - 5 * k(), cy), QPointF(markX - 2 * k(), cy + 3 * k()), QPointF(markX + 4 * k(), cy - 4 * k())}));
        }
    }
private:
    QList<Row> rows_;
};

// Win32 buttons are 75x23 boxes drawn as a 73x21 rounded rectangle: the 1px margin is part of the widget (reference).
QFont propsFont() {
    QFont f = QApplication::font();
    f.setPixelSize(qMax(12, QFontInfo(QApplication::font()).pixelSize()));
    return f;
}

QString kindText(const Fm::FileInfo& fi) {
    if(fi.isDir()) return QCoreApplication::translate("PCManFM::ExplorerProperties", "Pasta de arquivos");
    QString desc = fi.mimeType() ? ExplorerLanguage::mimeDescription(QString::fromUtf8(fi.mimeType()->name()), QString::fromUtf8(fi.mimeType()->desc())) : QString();
    if(desc.isEmpty()) desc = QCoreApplication::translate("PCManFM::ExplorerProperties", "Arquivo");
    const QString suffix = QFileInfo(fi.displayName()).suffix();
    return explorerSafeText(suffix.isEmpty() ? desc : QStringLiteral("%1 (.%2)").arg(desc, suffix.toLower()));   // the suffix comes from the file name
}

class PropertiesDialog final : public QDialog {
    Q_DECLARE_TR_FUNCTIONS(PCManFM::ExplorerProperties)
public:
    PropertiesDialog(const Fm::FileInfoList& files, QWidget* owner) :
        // A top-level window of its own: no parent, so the window manager lists it, moves it independently of the file manager's
        // window and does not keep it glued above it (non-modal; several can be open at once).
        QDialog(nullptr, Qt::Window | Qt::FramelessWindowHint), files_(files), locale_(defaultLocale()), owner_(owner) {
        setObjectName(QStringLiteral("explorerProperties"));
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_AlwaysShowToolTips);
        setWindowModality(Qt::NonModal);
        s_ = fontScale();
        setFont(propsFont());
        chrome_ = chromeMode();
        if(chrome_ == Chrome::Translucent) {
            setAttribute(Qt::WA_TranslucentBackground);
            setAutoFillBackground(false);
        }
        // w19: the window follows the application's light / dark scheme (it was the Win32 light look in a dark app too): the palette and the sheet are
        // pinned on this widget tree only and refreshed when the application's palette changes.
        applyLook();
        QObject::connect(ExplorerLibraries::instance(), &ExplorerLibraries::changed, this, [this] { updateTitle(); });

        for(const auto& f : files_) {
            paths_ << (f->isNative() ? QString::fromUtf8(f->path().localPath().get()) : QString());
        }
        single_ = files_.size() == 1;
        local_ = !paths_.contains(QString());
        // With a compositor the window manager draws no shadow for an ARGB window: the margin around the visible frame is ours.
        m_ = shadowMargin();
        measureColumns();
        fh_ = qMin(S(kRefHeight), maxFrameHeight());   // a big system font must not make the window taller than the screen (the page scrolls instead)
        setFixedSize(w_ + 2 * m_, fh_ + 2 * m_);
        frame_ = new QWidget(this);   // the visible window; everything below is positioned inside it
        frame_->setObjectName(QStringLiteral("propsFrame"));
        frame_->setGeometry(m_, m_, w_, fh_);
        buildTitle();
        buildTabs();
        buildFooter();
        loadGeneral();
        refreshFileIcons();
        fitHeight();
        placeInitially();
    }
    ~PropertiesDialog() override {
        if(detailsRun_) detailsRun_->cancel();   // no result is delivered to a dialog that is going away
        stopCounter();
    }
    bool inApplyLook_ = false;

protected:
    bool event(QEvent* event) override {
        if(event->type() == QEvent::ThemeChange) refreshFileIcons();
        // (applied one turn later: Qt resolves every widget's palette against the new application palette AFTER this event, which would undo a setPalette made in it)
        if(event->type() == QEvent::ApplicationPaletteChange && !inApplyLook_) QTimer::singleShot(0, this, [this] { applyLook(); });
        return QDialog::event(event);
    }
    void resizeEvent(QResizeEvent* e) override {
        QDialog::resizeEvent(e);
        updateShape();
    }
    void showEvent(QShowEvent* e) override {
        QDialog::showEvent(e);
        updateShape();
        publishFrameExtents();
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const PropsLook::Tone tone = PropsLook::toneFor(this);
        const qreal r = radius();
        const QRectF fr(m_, m_, w_, fh_);
        for(int i = m_; i >= 1; --i) {   // soft shadow: 1px rings, fading out, a little lower than the window like Windows' DWM shadow
            const qreal t = 1.0 - i / (m_ + 1.0);
            p.setPen(QPen(QColor(0, 0, 0, int(58 * t * t)), 1));
            p.setBrush(Qt::NoBrush);
            p.drawPath(roundedPath(fr.adjusted(-i, -i + m_ / 4.0, i, i + m_ / 4.0), r + i));
        }
        p.setClipPath(roundedPath(fr, r));
        p.fillRect(fr, tone.body);
        p.fillRect(QRectF(m_ + 1, m_ + 1, w_ - 2, S(kRefTitleH) - 1), tone.strip);   // title bar, under the rounded corners
        p.setClipping(false);
        p.setPen(QPen(tone.frameBorder, 1));
        p.setBrush(Qt::NoBrush);
        p.drawPath(roundedPath(fr.adjusted(0.5, 0.5, -0.5, -0.5), qMax<qreal>(0, r - 0.5)));
    }
    bool eventFilter(QObject* watched, QEvent* event) override {
        if(watched == title_ && event->type() == QEvent::MouseButtonPress && windowHandle() &&
           static_cast<QMouseEvent*>(event)->button() == Qt::LeftButton) {
            if(windowHandle()->startSystemMove()) return true;
        }
        return QDialog::eventFilter(watched, event);
    }
    void accept() override {
        if(attrRun_) return;   // the recursive attribute run is still going: its box is modal over this window
        closeAfter_ = true;
        if(!dirty() || applyChanges()) {
            closeAfter_ = false;
            QDialog::accept();
        } else if(!attrRun_) {
            closeAfter_ = false;
        }   // else: pending; attributesFinished() closes the window when everything succeeded
    }
    void done(int r) override {
        stopCounter();
        QDialog::done(r);
    }

private:
    // ------------------------------------------------------------------ scale / metrics
    int S(double v) const { return qRound(v * s_); }
    QRect S(QRect r) const { return QRect(S(r.x()), S(r.y()), S(r.width()), S(r.height())); }
    qreal radius() const { return chrome_ == Chrome::Plain ? 0 : S(kRefRadius); }
    int lineH() const { return int(std::ceil(QFontMetricsF(font(), this).height())); }
    // Width of `text` laid out on one line / lines it needs in `width` px, with this dialog's own font.
    double advance(const QString& text) const { return QFontMetricsF(font(), this).horizontalAdvance(text); }
    int lines(const QString& text, double width) const { return linesFor(QFontMetricsF(font(), this), text, width); }

    // 12 px (reference radius 8 + blur) around the window when a compositor will blend it; none for the mask / plain / offscreen-without-request cases.
    int shadowMargin() const {
        const QByteArray forced = qgetenv("EXPLORER_PROPS_SHADOW");
        if(forced == "0") return 0;
        if(chrome_ != Chrome::Translucent) return 0;
        if(forced == "1" || QGuiApplication::platformName() == QLatin1String("xcb")) return S(12);
        return 0;
    }
    void publishFrameExtents() { if(m_ > 0) ExplorerWindowShape::publishFrameExtents(this, m_, m_, m_, m_); }

    // y (in `parent` coordinates) moved down to the next position that lands on a whole device pixel (at DPR 1.5 every other logical pixel).
    int snapToDevicePixels(QWidget* parent, int y) const {
        const qreal dpr = devicePixelRatioF();
        int step = 1;
        while(step < 8 && qAbs(step * dpr - std::round(step * dpr)) > 1e-3) ++step;
        const int base = parent->mapTo(this, QPoint(0, 0)).y();
        int absolute = base + y;
        absolute = ((absolute + step - 1) / step) * step;
        return absolute - base;
    }

    void updateShape() { if(chrome_ == Chrome::Mask) ExplorerWindowShape::applyRoundedMask(this, radius()); }

    // Columns: caption column as wide as the widest WHOLE caption of the language and font (every caption on one line; only a caption wider
    // than S(150) wraps, at its longest word at the least), the dialog grows by what the column took from the values; dialog wide enough for
    // the longest date the General tab will show.
    void measureColumns() {
        capW_ = S(70);
        int widestCaption = 0, widestWord = 0;
        for(const QString& caption : {tr("Tipo de arquivo:"), tr("Abre com:"), tr("Tamanho em disco:"), tr("Modificado em:"),
                                      tr("Acessado em:"), tr("Criado em:"), tr("Atributos:"), tr("Contém:"), tr("Tipo:"), tr("Local:"), tr("Tamanho:")}) {
            widestCaption = qMax(widestCaption, int(std::ceil(advance(caption))) + 2);
            for(const QString& word : caption.split(QLatin1Char(' '))) widestWord = qMax(widestWord, int(std::ceil(advance(word))) + 2);
        }
        capW_ = qMax(capW_, qMin(widestCaption, qMax(S(150), widestWord)));
        valueX_ = qMax(S(87), S(15) + capW_ + S(2));
        w_ = S(kRefWidth) + (valueX_ - S(87));   // the values keep the reference room (245 px at 100 %)
        if(single_ && local_) {
            const StatInfo st = statPath(paths_.front());
            double widest = 0;
            for(const qint64 when : {st.btime, st.mtime, st.atime}) {
                if(when >= 0) widest = qMax(widest, advance(formatDate(QDateTime::fromSecsSinceEpoch(when), locale_)));
            }
            // the window grows (up to 40 %) instead of cutting or wrapping the date; the reference width is the minimum
            const double need = valueX_ + widest + S(31);
            w_ = qMax(w_, qMin(int(std::ceil(need)) + 1, S(kRefWidth) * 14 / 10));
        }
        w_ = qMin(w_, maxFrameWidth());   // never wider than the usable screen: values wrap/elide (declared) instead
    }
    // The usable area of the screen the window opens on (the same screen placeInitially() uses). Invalid when there is no screen at all.
    QRect usableArea() const {
        // EXPLORER_PROPS_SCREEN=WxH pretends the usable area is that big (diagnostics and tests, like EXPLORER_PROPS_CHROME).
        const QByteArray forced = qgetenv("EXPLORER_PROPS_SCREEN");
        if(const int x = forced.indexOf('x'); x > 0) {
            const int w = forced.left(x).toInt(), h = forced.mid(x + 1).toInt();
            if(w > 0 && h > 0) return QRect(0, 0, w, h);
        }
        const QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
        if(!screen && owner_) screen = owner_->screen();
        if(!screen) screen = QGuiApplication::primaryScreen();
        return screen ? screen->availableGeometry() : QRect();
    }
    int maxFrameWidth() const { const QRect a = usableArea(); return a.isValid() ? qMax(S(240), a.width() - 2 * m_) : INT_MAX; }
    int maxFrameHeight() const { const QRect a = usableArea(); return a.isValid() ? qMax(S(260), a.height() - 2 * m_) : INT_MAX; }
    int pageW() const { return w_ - S(16); }          // tab strip / page frame width (reference 347)
    int rightEdge() const { return w_ - S(31); }       // right edge of values/separators inside the page (reference 332)
    int bodyRight() const { return pageW() - 2 - S(13); }   // same edge, in page-body coordinates (reference 332)

    // ------------------------------------------------------------------ frame
    void buildTitle() {
        title_ = new QWidget(frame_);
        title_->setObjectName(QStringLiteral("propsTitle"));
        title_->setGeometry(1, 1, w_ - 2, S(kRefTitleH) - 1);
        title_->installEventFilter(this);
        icon_ = new QLabel(title_);
        icon_->setGeometry(S(9), S(7), S(16), S(16));
        auto* close = new CloseButton(title_, s_, qMax<qreal>(0, radius() - 1));
        close->move(title_->width() - close->width(), 0);
        close->setObjectName(QStringLiteral("propsClose"));
        close->setToolTip(tr("Fechar"));
        close->setAccessibleName(tr("Fechar"));
        connect(close, &QAbstractButton::clicked, this, &QDialog::reject);
        auto* text = new ElidedLabel(title_);
        text->setObjectName(QStringLiteral("propsTitleText"));
        text->setGeometry(S(29), 0, close->x() - S(29) - S(4), S(30));
        text->setAttribute(Qt::WA_TransparentForMouseEvents);
        titleText_ = text;
    }

    void applyLook() {
        inApplyLook_ = true;
        const PropsLook::Tone t = PropsLook::toneOf(ExplorerDialogTheme::paletteIsDark());
        // sheet first, palette second: a new sheet re-polishes the widget and restores the palette it saved before the old sheet, undoing a setPalette made earlier
        setStyleSheet(PropsLook::sheetOf(t));
        setPalette(PropsLook::paletteOf(t));
        for(auto* tree : findChildren<QTreeWidget*>())
            for(int i = 0; i < tree->topLevelItemCount(); ++i) tree->topLevelItem(i)->setForeground(0, t.linkText);
        inApplyLook_ = false;
        update();
        for(auto* w : findChildren<QWidget*>()) w->update();
    }

    void refreshFileIcons() {
        if(!icon_ || !iconLabel_ || files_.empty()) return;
        const auto& info = files_.front()->icon();
        const QIcon icon = info ? ExplorerFileIcon::fromInfo(info) : QIcon();
        icon_->setPixmap(icon.pixmap(S(16), S(16)));
        iconLabel_->setPixmap(icon.pixmap(S(32), S(32)));
        if(!icon.isNull()) setWindowIcon(icon);   // its own icon in the window list / Alt+Tab
    }

    void updateTitle() {
        QString name;
        if(single_) name = files_.front()->displayName();
        else name = tr("%1 itens").arg(files_.size());
        if(single_ && !currentName_.isEmpty()) name = currentName_;
        // a folder that is a library with a name of the user's own is titled with it; the Name field keeps the name on disk
        if(single_ && local_ && files_.front()->isDir()) {
            for(int i = 0; i < ExplorerLibraries::kCount; ++i) {
                const auto id = ExplorerLibraries::Id(i);
                const QString own = ExplorerLibraries::customName(id);
                if(!own.isEmpty() && ExplorerLibraries::path(id) == paths_.front()) { name = own; break; }
            }
        }
        const QString text = explorerSafeText(tr("Propriedades de %1").arg(name));
        setWindowTitle(text);
        static_cast<ElidedLabel*>(titleText_)->setValue(text);
    }

    // Each page is a body inside a scroll area: the body is as tall as its content needs, the area as tall as the window leaves room for.
    // When the window is not capped by the screen both are the same size and nothing scrolls.
    QWidget* addPage(const QString& label) {
        auto* area = new QScrollArea(pageFrame_);
        area->setObjectName(QStringLiteral("propsPageScroll"));
        area->setFrameShape(QFrame::NoFrame);
        area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);   // sizeBodies() turns it on when the content overflows
        area->viewport()->setAutoFillBackground(false);
        auto* body = new QWidget;
        body->setObjectName(QStringLiteral("propsPageBody"));
        body->resize(pageFrame_->width() - 2, pageFrame_->height() - 2);
        area->setWidget(body);
        area->setGeometry(1, 1, pageFrame_->width() - 2, pageFrame_->height() - 2);
        area->viewport()->setGeometry(0, 0, area->width(), area->height());   // (a frame-less area still starts with the 1 px frame offset until its first layout: positions measured now must be final)
        area->setVisible(strip_->rowCount() == 0 || pages_.isEmpty());
        pages_ << body;
        scrolls_ << area;
        strip_->addTab(label);
        return body;
    }

    void buildTabs() {
        strip_ = new TabStrip(frame_);
        strip_->setGeometry(S(7), S(40), pageW(), strip_->rowH() + 1);
        // page frame sits right under the strip: top edge shared with the tab row border
        pageFrame_ = new QFrame(frame_);
        pageFrame_->setObjectName(QStringLiteral("propsPage"));
        pageFrame_->setFrameShape(QFrame::NoFrame);
        pageFrame_->setGeometry(S(7), S(58), pageW(), S(461 - 58));
        general_ = addPage(tr("Geral"));
        buildGeneral(general_);
        if(local_) {
            // One item: owner/group/others + "Executar". Several: only "Executar" (a tri-state over the selection); the per-class editor is per item.
            security_ = addPage(tr("Segurança"));
            buildSecurity(security_);
            bool anyDir = false;
            for(const auto& f : files_) anyDir = anyDir || f->isDir();
            if(!anyDir) {   // measured: a multi-selection of files has Geral + Detalhes too; folders have no Detalhes tab
                details_ = addPage(tr("Detalhes"));
                buildDetails(details_);
            }
        }
        layoutPageFrame();
        strip_->raise();
        strip_->changed = [this](int index) {
            for(int i = 0; i < scrolls_.size(); ++i) scrolls_[i]->setVisible(i == index);
        };
        strip_->setFocusPolicy(Qt::StrongFocus);
        strip_->setFocus();
    }

    // strip height depends on the rows of tabs; the page frame fills what is left above the footer
    void layoutPageFrame() {
        strip_->setGeometry(S(7), S(40), pageW(), strip_->height());
        const int top = S(40) + strip_->height() - 1;
        pageFrame_->setGeometry(S(7), top, pageW(), footerTop() - S(7) - top);
        for(auto* area : scrolls_) area->setGeometry(1, 1, pageFrame_->width() - 2, pageFrame_->height() - 2);
        sizeBodies();
        if(details_) {
            if(auto* tree = details_->findChild<QTreeWidget*>(QStringLiteral("propsDetails"))) tree->setGeometry(S(8), S(8), pageW() - 2 - S(15), details_->height() - S(16));
        }
    }
    int footerTop() const { return fh_ - S(kRefHeight - 468); }
    // Body height = what its content needs (General/Security know theirs), never less than the area: the excess scrolls.
    void sizeBodies() {
        const int w = pageFrame_->width() - 2, h = pageFrame_->height() - 2;
        for(int i = 0; i < pages_.size(); ++i) {
            QWidget* body = pages_[i];
            const int need = body == general_ ? generalBottom_ : body == security_ ? securityBottom_ : 0;
            body->resize(w, qMax(h, need));
            // The bar exists only while the content really overflows: an "as needed" bar left over from a transient state (the page is laid out
            // before the window has grown to fit it) would take 10 px of the page and move the content for good.
            scrolls_[i]->setVerticalScrollBarPolicy(need > h ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
        }
    }
    // True when the window was kept inside the screen and a page therefore scrolls (tests, diagnostics).
    bool pageScrolls() const {
        for(auto* area : scrolls_) if(area->verticalScrollBar()->maximum() > 0) return true;
        return false;
    }

    QPushButton* footerButton(const QString& text, int x, const QString& name) {
        auto* b = new QPushButton(text, frame_);
        b->setObjectName(name);
        b->setGeometry(x, footerTop(), S(75), S(23));
        b->setAutoDefault(false);
        footer_ << b;
        return b;
    }

    void buildFooter() {
        const int apply = w_ - S(82);
        ok_ = footerButton(QStringLiteral("OK"), apply - 2 * S(81), QStringLiteral("propsOk"));
        auto* cancel = footerButton(tr("Cancelar"), apply - S(81), QStringLiteral("propsCancel"));
        apply_ = footerButton(tr("Aplicar"), apply, QStringLiteral("propsApply"));
        ok_->setDefault(true);
        // w29: a language whose "Aplicar" / "Cancelar" is wider than the reference 75 px (German "Übernehmen") grows the three buttons together, from the right edge.
        int width = S(75);
        for(QPushButton* b : {ok_, cancel, apply_}) width = qMax(width, b->sizeHint().width());
        int right = apply + S(75);
        for(QPushButton* b : {apply_, cancel, ok_}) {
            b->setGeometry(right - width, b->y(), width, b->height());
            right -= width + S(6);
        }
        apply_->setEnabled(false);
        connect(ok_, &QPushButton::clicked, this, &QDialog::accept);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        connect(apply_, &QPushButton::clicked, this, [this] { applyChanges(); });
    }

    // The General page can need more room than the reference (two-line captions, wider fonts): grow the window downwards.
    void fitHeight() {
        const int innerNeeded = qMax(generalBottom_, securityBottom_);
        const int available = pageFrame_->height() - 2;
        if(innerNeeded > available) {
            // Grow downwards, but never past the usable screen: beyond that the page scrolls (declared reduction, nothing is cut).
            const int next = qMax(fh_, qMin(fh_ + innerNeeded - available, maxFrameHeight()));
            if(next != fh_) {
                fh_ = next;
                setFixedSize(w_ + 2 * m_, fh_ + 2 * m_);
                frame_->resize(w_, fh_);
                for(auto* b : footer_) b->move(b->x(), footerTop());
            }
            layoutPageFrame();
        }
        else sizeBodies();
    }

    void placeInitially() {
        if(files_.empty()) return;
        QPoint at = QCursor::pos() - QPoint(w_ / 2, 40);   // top-left of the visible frame
        const QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
        if(!screen && owner_) screen = owner_->screen();
        if(!screen) screen = QGuiApplication::primaryScreen();
        if(screen) {
            const QRect area = screen->availableGeometry();
            at.setX(qBound(area.left(), at.x(), qMax(area.left(), area.right() - w_ + 1)));
            at.setY(qBound(area.top(), at.y(), qMax(area.top(), area.bottom() - fh_ + 1)));
        }
        move(at - QPoint(m_, m_));
    }

    // ------------------------------------------------------------------ General
    // A "caption: value" row. `refCenter` is the vertical centre in reference pixels and `refLines` the caption lines the reference has;
    // reflowGeneral() moves everything below when the text here needs more lines than the reference.
    struct GRow {
        enum Kind { Row, Separator, Attributes } kind = Row;
        QLabel *cap = nullptr, *val = nullptr;
        QWidget* button = nullptr;       // "Alterar…" beside the value
        QWidget *a = nullptr, *b = nullptr;   // Attributes: the two check boxes
        int refCenter = 0, refLines = 1;
        int valueRight = 0;              // right edge of the value (px), 0 = rightEdge()
        bool secondaryOnSameRow = false;
    };

    QLabel* captionLabel(QWidget* page, const QString& text) {
        auto* l = new QLabel(page);
        l->setTextFormat(Qt::PlainText);
        l->setText(text);
        l->setWordWrap(true);
        return l;
    }
    QLabel* valueLabel(QWidget* page, const QString& name, bool elide) {
        QLabel* l = elide ? static_cast<QLabel*>(new ElidedLabel(page)) : new QLabel(page);
        l->setTextFormat(Qt::PlainText);   // values show names, paths and application names: text, never HTML
        if(!elide) {
            l->setWordWrap(true);
            l->setTextInteractionFlags(Qt::TextSelectableByMouse);
        }
        l->setObjectName(name);
        return l;
    }
    QLabel* row(QWidget* page, const QString& caption, const QString& name, int refCenter, int refLines = 1, bool elide = false, int valueRight = 0) {
        GRow r;
        r.cap = captionLabel(page, caption);
        r.val = valueLabel(page, name, elide);
        r.refCenter = refCenter;
        r.refLines = refLines;
        r.valueRight = valueRight;
        grid_.push_back(r);
        return r.val;
    }
    QFrame* separator(QWidget* page, int refY) {
        auto* line = new QFrame(page);
        line->setObjectName(QStringLiteral("propsSeparator"));
        GRow r;
        r.kind = GRow::Separator;
        r.a = line;
        r.refCenter = refY;
        grid_.push_back(r);
        return line;
    }
    void setValue(QLabel* l, const QString& text) {
        if(auto* e = dynamic_cast<ElidedLabel*>(l)) e->setValue(text); else l->setText(explorerSafeText(text));
        reflowGeneral();
    }

    void reflowGeneral() {
        if(grid_.empty()) return;
        int shift = 0;
        const int lh = lineH();
        for(auto& r : grid_) {
            if(r.kind == GRow::Separator) {
                r.a->setGeometry(S(15), S(r.refCenter) + shift, rightEdge() - S(15), 1);
                continue;
            }
            if(r.kind == GRow::Attributes) {
                const int y = S(r.refCenter) + shift;
                const int box = snapToDevicePixels(r.a->parentWidget(), y - S(8));   // check boxes are 1px art: keep them on whole device pixels
                // the reference row: caption "Atributos:" at y-8; "Somente leitura" beside it; "Oculto" on the same row (files) or below
                r.cap->setGeometry(S(15), y - S(8), capW_, qMax(lh, lines(r.cap->text(), capW_) * lh));
                r.a->setGeometry(valueX_, box, qMin(rightEdge() - valueX_, static_cast<QWidget*>(r.a)->sizeHint().width()), qMax(S(16), lh));
                const int hiddenW = r.b->sizeHint().width();
                if(r.secondaryOnSameRow) {
                    const int x = qMax(valueX_ + r.a->width() + S(12), S(204));
                    r.b->setGeometry(x, box, hiddenW, qMax(S(16), lh));
                } else {
                    r.b->setGeometry(valueX_, box + qMax(S(20), lh + S(4)), hiddenW, qMax(S(16), lh));
                }
                generalBottom_ = qMax(r.b->geometry().bottom(), r.a->geometry().bottom()) + S(12);
                continue;
            }
            const int right = r.valueRight ? r.valueRight : rightEdge();
            const int valueW = right - valueX_;
            const int capLines = lines(r.cap->text(), capW_);
            const bool elided = dynamic_cast<ElidedLabel*>(r.val) != nullptr;
            const int valLines = elided ? 1 : lines(r.val->text(), valueW);
            const int h = qMax(capLines, valLines) * lh;
            const int refH = r.refLines * S(16);
            const int extra = h - refH;
            const int center = S(r.refCenter) + shift + extra / 2;
            r.cap->setGeometry(S(15), center - capLines * lh / 2, capW_, capLines * lh);
            r.val->setGeometry(valueX_, center - valLines * lh / 2, valueW, valLines * lh);
            if(r.button) r.button->move(r.button->x(), center - r.button->height() / 2);
            shift += extra;
        }
        fitHeightLater();
    }
    void fitHeightLater() {
        if(pageFrame_) fitHeight();
    }

    void buildGeneral(QWidget* page) {
        iconLabel_ = new QLabel(page);
        iconLabel_->setGeometry(S(15), S(11), S(32), S(32));
        iconLabel_->setObjectName(QStringLiteral("propsIcon"));
        nameEdit_ = new QLineEdit(page);
        nameEdit_->setObjectName(QStringLiteral("propsName"));
        const int nameX = qMax(S(88), valueX_ + S(1));
        nameEdit_->setGeometry(nameX, S(19), rightEdge() - nameX, S(23));
        separator(page, 54);
        const bool isDir = single_ && files_.front()->isDir();
        type_ = row(page, isDir || !single_ ? tr("Tipo:") : tr("Tipo de arquivo:"), QStringLiteral("propsType"), 72, single_ && !isDir ? 2 : 1);
        int y = 98;
        if(single_ && !isDir) {   // "Abre com:" with its Alterar… button
            change_ = new QPushButton(tr("Alterar…"), page);
            change_->setObjectName(QStringLiteral("propsChange"));
            change_->setGeometry(S(246) + (w_ - S(kRefWidth)), S(84), S(75), S(23));
            change_->setAutoDefault(false);
            connect(change_, &QPushButton::clicked, this, &PropertiesDialog::changeOpensWith);
            opens_ = row(page, tr("Abre com:"), QStringLiteral("propsOpensWith"), 98, 1, true, change_->x() - S(9));
            grid_.back().button = change_;
            y = 122;
        }
        const int top = y;
        location_ = row(page, tr("Local:"), QStringLiteral("propsLocation"), top, 1, true);
        size_ = row(page, tr("Tamanho:"), QStringLiteral("propsSize"), top + 27);
        disk_ = row(page, tr("Tamanho em disco:"), QStringLiteral("propsDisk"), top + 55, 2);
        int next = top + 80;
        if(!single_ || isDir) {
            contains_ = row(page, tr("Contém:"), QStringLiteral("propsContains"), next);
            next += 20;
        }
        sepDates_ = next;
        auto* firstSep = separator(page, next);
        next += 19;
        const StatInfo st = single_ && local_ ? statPath(paths_.front()) : StatInfo();
        // pitch measured in the reference: Criado -> Modificado (two-line caption) 31 px, -> Acessado 27 px
        auto dateRow = [&](const QString& caption, const QString& name, qint64 when, int advance, int refLines = 1) {
            if(when < 0) return;   // the filesystem does not have this timestamp: omit instead of inventing it
            auto* v = row(page, caption, name, next, refLines);
            v->setText(formatDate(QDateTime::fromSecsSinceEpoch(when), locale_));
            next += advance;
        };
        if(st.valid) {
            dateRow(tr("Criado em:"), QStringLiteral("propsCreated"), st.btime, isDir ? 20 : 30);
            if(!isDir) {
                dateRow(tr("Modificado em:"), QStringLiteral("propsModified"), st.mtime, 31, 2);
                dateRow(tr("Acessado em:"), QStringLiteral("propsAccessed"), st.atime, 20);
            }
        }
        const int dateEnd = next;
        if(dateEnd == sepDates_ + 19) {   // no date at all: drop the empty block and its separator
            firstSep->hide();
            next = sepDates_;
        }
        separator(page, next);
        attrY_ = next + 18;
        GRow attrs;
        attrs.kind = GRow::Attributes;
        attrs.cap = captionLabel(page, tr("Atributos:"));
        readOnly_ = new ClassicCheck(tr("Somente leitura"), page);
        readOnly_->setObjectName(QStringLiteral("propsReadOnly"));
        hidden_ = new ClassicCheck(tr("Oculto"), page);
        hidden_->setObjectName(QStringLiteral("propsHidden"));
        attrs.a = readOnly_;
        attrs.b = hidden_;
        attrs.refCenter = attrY_;
        attrs.secondaryOnSameRow = single_ && !isDir;   // files: same row as in the reference
        grid_.push_back(attrs);
        // Linux has no hidden attribute; the app has no ".hidden"/rename-to-dot function either, so it only mirrors the state.
        hidden_->setEnabled(false);
        hidden_->setToolTip(tr("No Linux, ocultar um item é uma questão do nome (iniciar com ponto). Renomeie o item para alterar."));
        connect(nameEdit_, &QLineEdit::textChanged, this, [this] { updateDirty(); });
        connect(readOnly_, &QCheckBox::stateChanged, this, [this] { updateDirty(); });
        reflowGeneral();
    }

    void loadGeneral() {
        const bool isDir = single_ && files_.front()->isDir();
        if(single_) {
            const auto& fi = files_.front();
            currentName_ = fi->displayName();
            nameEdit_->setText(currentName_);
            nameEdit_->setReadOnly(!local_);
            type_->setText(kindText(*fi));
            const QString parent = local_ ? QFileInfo(paths_.front()).absolutePath() : QString::fromUtf8(fi->dirPath().displayName().get());
            setValue(location_, parent);
            hidden_->setChecked(fi->isHidden() || currentName_.startsWith(QLatin1Char('.')));
            if(opens_) {
                updateOpensWith();
            }
        } else {
            QStringList names;
            for(const auto& f : files_) names << explorerSafeText(f->displayName());
            // A long list is elided in the middle; the tooltip (one name per line) carries all of it.
            const QString all = names.join(QStringLiteral(", "));
            const QString shown = QFontMetricsF(nameEdit_->font(), nameEdit_).elidedText(all, Qt::ElideMiddle, nameEdit_->width() - S(12));
            nameEdit_->setText(shown);
            nameEdit_->setReadOnly(true);
            nameEdit_->setToolTip(names.join(QLatin1Char('\n')));
            if(shown != all) nameEdit_->setProperty("textFitFullText", names.join(QLatin1Char('\n')));
            QString mime = files_.front()->mimeType() ? QString::fromUtf8(files_.front()->mimeType()->name()) : QString();
            bool same = true, sameDir = true;
            const QString firstParent = local_ ? QFileInfo(paths_.front()).absolutePath() : QString();
            for(int i = 0; i < files_.size(); ++i) {
                if((files_[i]->mimeType() ? QString::fromUtf8(files_[i]->mimeType()->name()) : QString()) != mime || files_[i]->isDir() != files_.front()->isDir()) same = false;
                if(local_ && QFileInfo(paths_[i]).absolutePath() != firstParent) sameDir = false;
            }
            type_->setText(same ? tr("Todos de tipo %1").arg(kindText(*files_.front())) : tr("Vários tipos"));
            setValue(location_, local_ ? (sameDir ? tr("Todos em %1").arg(firstParent) : tr("Vários locais")) : QString());
        }
        // sizes
        if(single_ && !isDir) {
            const StatInfo st = local_ ? statPath(paths_.front()) : StatInfo();
            qulonglong bytes = local_ ? st.size : files_.front()->size();
            size_->setText(formatSize(bytes, locale_));
            disk_->setText(local_ ? formatSize(st.disk, locale_) : QString());
        } else if(local_) {
            size_->setText(tr("Calculando…"));
            disk_->setText(tr("Calculando…"));
            if(contains_) contains_->setText(tr("Calculando…"));
            counter_ = new TreeCounter(paths_, !single_, this);
            connect(counter_, &TreeCounter::progress, this, [this](Totals t) { showTotals(t, false); });
            connect(counter_, &TreeCounter::done, this, [this](Totals t, bool canceled) { if(!canceled) showTotals(t, true); });
            counter_->start();
        }
        // attributes
        if(local_) {
            int ro = 0;
            for(const auto& p : paths_) ro += isReadOnlyMode(statPath(p).mode) ? 1 : 0;
            initialReadOnly_ = ro == 0 ? Qt::Unchecked : (ro == paths_.size() ? Qt::Checked : Qt::PartiallyChecked);
            readOnly_->setTristate(initialReadOnly_ == Qt::PartiallyChecked);
            readOnly_->setCheckState(initialReadOnly_);
        } else {
            readOnly_->setEnabled(false);
            readOnly_->setToolTip(tr("Atributos só podem ser alterados em itens locais."));
        }
        updateTitle();
        dirtyReset();
        reflowGeneral();
    }

    void showTotals(const Totals& t, bool final) {
        if(single_ && !files_.front()->isDir()) return;
        size_->setText(formatSize(t.bytes, locale_));
        disk_->setText(formatSize(t.disk, locale_));
        if(contains_) {
            // pt-BR is the source language, so the singular and the plural are two strings (no %n: its source form would read "1 Arquivos")
            const QString files = (t.files == 1 ? tr("%1 Arquivo") : tr("%1 Arquivos")).arg(locale_.toString(t.files));
            const QString dirs = (t.dirs == 1 ? tr("%1 Pasta") : tr("%1 Pastas")).arg(locale_.toString(t.dirs));
            contains_->setText(QStringLiteral("%1, %2").arg(files, dirs));
        }
        reflowGeneral();
        Q_UNUSED(final);
    }

    void stopCounter() {
        if(counter_) {
            counter_->cancel();
            counter_->wait();
            counter_->disconnect(this);
            delete counter_;
            counter_ = nullptr;
        }
    }

    // ------------------------------------------------------------------ Open with (GIO)
    QString mimeName() const { return files_.front()->mimeType() ? QString::fromUtf8(files_.front()->mimeType()->name()) : QString(); }
    void updateOpensWith() {
        GAppInfo* app = g_app_info_get_default_for_type(mimeName().toUtf8().constData(), FALSE);
        setValue(opens_, app ? QString::fromUtf8(g_app_info_get_display_name(app)) : tr("(nenhum aplicativo)"));
        if(app) g_object_unref(app);
    }
    void changeOpensWith() {
        // The Windows 11 chooser (explorerchooser.*): "Selecione um aplicativo padrão para arquivos .zzz", "Definir padrão".
        const QString extension = QFileInfo(files_.front()->displayName()).suffix().toLower();
        const auto result = ExplorerChooser::choose(this, mimeName(), extension, ExplorerAppChooser::Mode::SetDefault);
        if(!result.error.isEmpty()) prompts().error(this, result.error);
        if(result.app) updateOpensWith();
    }

    // ------------------------------------------------------------------ Security
    QLabel* plainLabel(QWidget* page, const QString& text, QRect refRect, const QString& name = {}) {
        auto* l = new QLabel(page);
        l->setTextFormat(Qt::PlainText);
        l->setText(text);
        QRect g = S(refRect);
        if(refRect.height() <= 16) g.setHeight(qMax(g.height(), lineH()));   // single-line rows grow with the font
        l->setGeometry(g);
        l->setWordWrap(true);
        if(!name.isEmpty()) l->setObjectName(name);
        return l;
    }
    // grows a wrapped label to the lines it needs; returns the extra height (the rows below move down by it)
    int growToText(QLabel* l, int minLines = 1) {
        const int need = qMax(minLines, lines(l->text(), l->width())) * lineH();
        const int extra = qMax(0, need - l->height());
        if(extra) l->resize(l->width(), need);
        return extra;
    }

    // "Executar": caption + rule + one check box (object names propsExecuteCaption / propsExecuteRule / propsExecute). Returns the bottom.
    int buildExecuteGroup(QWidget* page, int top) {
        auto* caption = plainLabel(page, tr("Executar"), QRect(12, 0, 60, 16), QStringLiteral("propsExecuteCaption"));
        const int capW = int(std::ceil(advance(tr("Executar")))) + S(4);
        caption->setWordWrap(false);
        caption->setGeometry(S(12), top, capW, lineH());
        auto* rule = new QFrame(page);
        rule->setObjectName(QStringLiteral("propsExecuteRule"));
        const int ruleX = S(12) + capW + S(4);
        rule->setGeometry(ruleX, top + lineH() / 2, qMax(S(10), bodyRight() - ruleX), 1);
        exec_ = new ClassicCheck(tr("Permitir execução do arquivo como um programa"), page);
        exec_->setObjectName(QStringLiteral("propsExecute"));
        const int x = S(12) + S(8), width = bodyRight() - x;
        static_cast<ClassicCheck*>(exec_)->setWrapWidth(width);
        const QSize need = exec_->sizeHint();
        exec_->setGeometry(x, top + lineH() + S(6), width, need.height());
        refreshExecute();
        connect(exec_, &QCheckBox::stateChanged, this, [this] { updateDirty(); });
        return exec_->geometry().bottom() + 1;
    }

    // Re-reads the real mode of every item and shows it: enabled only when at least one item can be changed (regular file, not a link, ours or
    // root, writable filesystem); the state is the aggregate over THOSE items; the tooltip says what the box does or why it is off.
    void refreshExecute() {
        if(!exec_) return;
        QList<ExecState> states;
        execPaths_.clear();
        QStringList reasons;
        int ignored = 0;
        for(const QString& path : std::as_const(paths_)) {
            const ExecEligibility eligibility = execEligibilityForPath(path);
            if(!eligibility.ok) {
                ++ignored;
                if(!reasons.contains(eligibility.reason)) reasons << eligibility.reason;
                continue;
            }
            execPaths_ << path;
            states << execStateOf(statPath(path).mode);
        }
        const ExecState aggregate = execAggregate(states);
        const Qt::CheckState shown = aggregate == ExecState::On ? Qt::Checked : aggregate == ExecState::Mixed ? Qt::PartiallyChecked : Qt::Unchecked;
        QSignalBlocker block(exec_);
        exec_->setTristate(shown == Qt::PartiallyChecked);
        exec_->setCheckState(shown);
        execInitial_ = shown;
        const bool usable = !execPaths_.isEmpty();
        exec_->setEnabled(usable);
        QString tip;
        if(!usable) tip = reasons.size() == 1 ? reasons.first() : tr("Nenhum dos itens selecionados permite alterar a execução como programa.");
        else {
            tip = tr("Marcado: o dono, o grupo e os outros que podem ler o arquivo também poderão executá-lo. Desmarcado: ninguém poderá executá-lo.");
            if(shown == Qt::PartiallyChecked) tip += tr("\nOs itens têm estados diferentes: nada muda até você marcar ou desmarcar.");
            if(ignored) tip += tr("\n%1 de %2 itens não serão alterados (%3)").arg(ignored).arg(paths_.size()).arg(reasons.join(QStringLiteral("; ")));
        }
        exec_->setToolTip(tip);
        block.unblock();
        // the mode just (re)read is also what the per-class view and the "Editar…" dialog start from
        if(single_ && classes_ && perms_) {
            const StatInfo now = statPath(paths_.front());
            if(now.valid) { securityMode_ = now.mode; refreshPermissions(); }
        }
        updateDirty();
    }

    bool applyExecute() {
        if(!exec_ || !exec_->isEnabled()) return true;
        const Qt::CheckState state = exec_->checkState();
        if(state == execInitial_ || state == Qt::PartiallyChecked) return true;
        QStringList errors;
        for(const QString& path : std::as_const(execPaths_)) {
            QString err;
            if(!setExecutable(path, state == Qt::Checked, &err)) errors << err;
        }
        refreshExecute();   // what is really on disk now (after a partial failure: Mixed), never what the box wished
        if(!errors.isEmpty()) {
            prompts().error(this, errors.join(QLatin1Char('\n')));
            return false;
        }
        return true;
    }

    void buildSecurityMultiple(QWidget* page) {
        auto* note = plainLabel(page, tr("Vários itens selecionados: as permissões de dono, grupo e outros são editadas em um item por vez. "
                                                     "A opção abaixo vale para todos os arquivos comuns da seleção."),
                                QRect(12, 9, 320, 48), QStringLiteral("propsPermissionsNote"));
        note->setGeometry(S(12), S(9), bodyRight() - S(12), S(48));
        growToText(note, 3);
        securityBottom_ = buildExecuteGroup(page, note->geometry().bottom() + S(14)) + S(10);
    }

    void buildSecurity(QWidget* page) {
        if(!single_) { buildSecurityMultiple(page); return; }
        const StatInfo st = statPath(paths_.front());
        securityMode_ = st.mode;
        int dy = 0;
        const int captionW = qMax(S(100), int(std::ceil(advance(tr("Nome do objeto:")))) + S(4));
        plainLabel(page, tr("Nome do objeto:"), QRect(12, 9, 100, 16))->setFixedWidth(captionW);
        auto* object = new ElidedLabel(page);
        object->setObjectName(QStringLiteral("propsObjectName"));
        object->setGeometry(S(12) + captionW, S(9), bodyRight() - (S(12) + captionW), qMax(S(16), lineH()));
        object->setValue(paths_.front());
        plainLabel(page, tr("Nomes de grupo ou de usuário:"), QRect(12, 40, 300, 16));
        classes_ = new QListWidget(page);
        classes_->setObjectName(QStringLiteral("propsClasses"));
        classes_->setGeometry(S(13), S(58), bodyRight() - S(13), S(88));
        classes_->setIconSize({S(16), S(16)});
        classes_->setTextElideMode(Qt::ElideMiddle);
        const QIcon users = QIcon::fromTheme(QStringLiteral("system-users"), QIcon::fromTheme(QStringLiteral("user-info")));
        for(const auto& text : {tr("%1 (Dono)").arg(ownerName(st.uid)), tr("%1 (Grupo)").arg(groupName(st.gid)), tr("Outros")}) {
            auto* item = new QListWidgetItem(users, text, classes_);
            item->setSizeHint({0, qMax(S(17), lineH() + 1)});
            item->setToolTip(text);
            item->setData(kTextFitElidableRole, true);
        }
        edit_ = new QPushButton(tr("Editar…"), page);
        edit_->setObjectName(QStringLiteral("propsEditPermissions"));
        const int editWidth = qMax(S(75), edit_->sizeHint().width());   // w29: "Bearbeiten…" is wider than the reference button
        edit_->setGeometry(bodyRight() - editWidth, S(148), editWidth, S(23));
        edit_->setAutoDefault(false);
        auto* hint = plainLabel(page, tr("Para alterar permissões, clique em Editar."), QRect(12, 151, 0, 16));
        hint->setGeometry(S(12), S(151), edit_->x() - S(12) - S(6), S(16));
        const int hintExtra = growToText(hint);
        dy += hintExtra;
        edit_->move(edit_->x(), edit_->y() + hintExtra / 2);
        const bool mayEdit = geteuid() == 0 || geteuid() == st.uid;
        edit_->setEnabled(mayEdit);
        if(!mayEdit) edit_->setToolTip(tr("Somente o dono ou o administrador pode alterar permissões."));
        connect(edit_, &QPushButton::clicked, this, &PropertiesDialog::editPermissions);
        // "Permissões para <nome>": two lines (the name may be long and wrap)
        permFor_ = plainLabel(page, {}, QRect(12, 178, 170, 32), QStringLiteral("propsPermissionsFor"));
        int nameLines = 2;
        for(int i = 0; i < classes_->count(); ++i) nameLines = qMax(nameLines, lines(tr("Permissões para\n%1").arg(classes_->item(i)->text()), permFor_->width()));
        permFor_->setGeometry(S(12), S(178) + dy, permFor_->width(), nameLines * lineH());
        const int forExtra = permFor_->height() - S(32);
        const int headY = permFor_->y() + permFor_->height() - lineH() - S(4);
        perms_ = new PermissionView(page);
        const int permsTop = permFor_->y() + permFor_->height() - S(2);
        perms_->setGeometry(S(13), permsTop, bodyRight() - S(13), perms_->totalHeight());
        auto* allow = plainLabel(page, tr("Permitir"), QRect(0, 0, 60, 16));
        auto* deny = plainLabel(page, tr("Negar"), QRect(0, 0, 60, 16));
        allow->setGeometry(S(13) + perms_->allowX() - int(advance(tr("Permitir"))) / 2, headY, int(std::ceil(advance(tr("Permitir")))) + S(2), lineH());
        deny->setGeometry(S(13) + perms_->denyX() - int(advance(tr("Negar"))) / 2, headY, int(std::ceil(advance(tr("Negar")))) + S(2), lineH());
        Q_UNUSED(forExtra);
        auto* note = plainLabel(page, tr("As permissões acima são os bits de acesso do sistema de arquivos (dono, grupo e outros). “Negar” indica bit ausente."),
                                QRect(12, 280, 320, 48), QStringLiteral("propsPermissionsNote"));
        note->setGeometry(S(12), perms_->y() + perms_->height() + S(12), bodyRight() - S(12), S(48));
        growToText(note, 3);
        securityBottom_ = buildExecuteGroup(page, note->geometry().bottom() + S(14)) + S(10);
        connect(classes_, &QListWidget::currentRowChanged, this, [this](int) { refreshPermissions(); });
        classes_->setCurrentRow(0);
    }

    void refreshPermissions() {
        const int cls = classes_->currentRow();
        if(cls < 0) return;
        const int shift = (2 - cls) * 3;   // 0=dono(rwx<<6) 1=grupo(<<3) 2=outros
        const bool dir = files_.front()->isDir();
        const mode_t m = securityMode_;
        const QString name = classes_->currentItem()->text();
        permFor_->setText(tr("Permissões para\n%1").arg(name));
        perms_->setRows({{tr("Leitura"), bool((m >> shift) & 4)},
                         {tr("Gravação"), bool((m >> shift) & 2)},
                         {dir ? tr("Acessar a pasta (execução)") : tr("Execução"), bool((m >> shift) & 1)}});
    }

    void editPermissions() {
        // "Permissões para <nome>" (M-G): a Windows 11 frame (title, X, shadow, drag) like every other window of Properties.
        ExplorerFramedDialog dlg(this, tr("Permissões para %1").arg(QFileInfo(paths_.front()).fileName()), ExplorerFramedDialog::classicTheme());
        dlg.setObjectName(QStringLiteral("explorerPropertiesPermissions"));
        dlg.followApp(QString(), QStringLiteral("QPushButton { margin:1px; padding:0; }"));   // light: the palette alone (classic); dark: the app's dark dialog, buttons keep the fixed 75 x 23
        dlg.setFont(font());
        QWidget* body = dlg.client();
        const QStringList names{tr("Dono"), tr("Grupo"), tr("Outros")};
        const QStringList bits{tr("Leitura"), tr("Gravação"), tr("Execução")};
        int nameW = 0, boxW = 0;
        for(const auto& n : names) nameW = qMax(nameW, int(std::ceil(advance(n))) + S(4));
        ClassicCheck* box[3][3];
        for(int c = 0; c < 3; ++c) {
            for(int b = 0; b < 3; ++b) {
                box[c][b] = new ClassicCheck(bits[b], body);
                box[c][b]->setObjectName(QStringLiteral("perm_%1_%2").arg(c).arg(b));
                box[c][b]->setChecked((securityMode_ >> ((2 - c) * 3)) & (4 >> b));
                boxW = qMax(boxW, box[c][b]->sizeHint().width() + S(8));
            }
        }
        const int left = S(12), rowStep = qMax(S(40), lineH() + S(24));
        const int width = left + nameW + S(8) + 3 * boxW + S(12);
        const int buttonsY = S(12) + 2 * rowStep + qMax(S(16), lineH()) + S(34);
        const int clientW = qMax(S(300), width);
        dlg.setClientSize(QSize(clientW, buttonsY + S(23) + S(11)));
        for(int c = 0; c < 3; ++c) {
            auto* l = new QLabel(names[c], body);
            l->setGeometry(left, S(12) + c * rowStep, nameW, qMax(S(16), lineH()));
            for(int b = 0; b < 3; ++b) {
                box[c][b]->setGeometry(left + nameW + S(8) + b * boxW, S(12) + c * rowStep, boxW - S(2), qMax(S(16), lineH()));
            }
        }
        auto* ok = new QPushButton(QStringLiteral("OK"), body);
        ok->setObjectName(QStringLiteral("permOk"));
        ok->setGeometry(clientW - S(161), buttonsY, S(75), S(23));
        ok->setDefault(true);
        auto* cancel = new QPushButton(tr("Cancelar"), body);
        cancel->setObjectName(QStringLiteral("permCancel"));
        cancel->setGeometry(clientW - S(80), buttonsY, S(75), S(23));
        connect(ok, &QPushButton::clicked, &dlg, &QDialog::accept);
        connect(cancel, &QPushButton::clicked, &dlg, &QDialog::reject);
        ok->setFocus();
        if(dlg.exec() != QDialog::Accepted) return;
        mode_t mode = securityMode_ & ~mode_t(0777);
        for(int c = 0; c < 3; ++c) for(int b = 0; b < 3; ++b) if(box[c][b]->isChecked()) mode |= mode_t((4 >> b) << ((2 - c) * 3));
        if(mode == securityMode_) return;
        if(!prompts().confirm(this, tr("Alterar permissões"),
                              tr("Alterar as permissões de “%1” de %2 para %3?").arg(QFileInfo(paths_.front()).fileName(),
                                  QString::number(securityMode_ & 0777, 8), QString::number(mode & 0777, 8)))) return;
        QString err;
        if(!changeMode(paths_.front(), mode, &err)) {
            prompts().error(this, err);
            return;
        }
        securityMode_ = statPath(paths_.front()).mode;
        refreshPermissions();
        refreshExecute();   // the mode just changed under the "Executar" box: show the real state (a pending, unapplied choice is dropped)
    }

    // ------------------------------------------------------------------ Details
    // The rows Windows 11 lists for the type (ExplorerFileDetails::profile, measured on the VM): the File group comes from stat right
    // away, the type rows (image size, EXIF, audio/video streams, document metadata...) from one worker thread; the tab opens at once and
    // the values arrive later. Several files: the rows they all have, "(diversos valores)" where they differ.
    void buildDetails(QWidget* page) {
        namespace FD = ExplorerFileDetails;
        auto* tree = new QTreeWidget(page);
        tree->setObjectName(QStringLiteral("propsDetails"));
        tree->setGeometry(S(8), S(8), pageW() - 2 - S(15), page->height() - S(16));
        tree->setColumnCount(2);
        tree->setHeaderLabels({tr("Propriedade"), tr("Valor")});
        tree->setRootIsDecorated(false);
        tree->setIndentation(0);
        tree->setUniformRowHeights(true);
        tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
        tree->header()->setStretchLastSection(true);
        tree->header()->setSectionsMovable(false);
        tree->setTextElideMode(Qt::ElideMiddle);
        tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        // Dates use the short numeric format here (the long one has its own room on the General tab).
        auto shortDate = [&](qint64 when) { return explorerShortDateTime(QDateTime::fromSecsSinceEpoch(when), locale_); };
        QList<FD::Kind> kinds;
        QList<FD::Values> fileValues;
        for(int i = 0; i < files_.size(); ++i) {
            const auto& fi = files_[i];
            kinds << FD::kindFor(fi->displayName());
            const StatInfo st = statPath(paths_[i]);
            FD::Values v;
            v.insert(QStringLiteral("ItemNameDisplay"), fi->displayName());
            v.insert(QStringLiteral("ItemType"), kindText(*fi));
            v.insert(QStringLiteral("ItemTypeText"), kindText(*fi));
            v.insert(QStringLiteral("ItemFolderPathDisplay"), QFileInfo(paths_[i]).absolutePath());
            if(st.btime >= 0) { v.insert(QStringLiteral("DateCreated"), shortDate(st.btime)); v.insert(QStringLiteral("DateCreated@t"), QString::number(st.btime)); }
            v.insert(QStringLiteral("DateModified"), shortDate(st.mtime));
            v.insert(QStringLiteral("DateModified@t"), QString::number(st.mtime));
            v.insert(QStringLiteral("Size"), ExplorerDetails::formatSize(st.size, locale_));   // the Details format: "366 KB", no byte count
            v.insert(QStringLiteral("Size@bytes"), QString::number(st.size));
            v.insert(QStringLiteral("FileAttributes"), FD::windowsAttributes(isReadOnlyMode(st.mode), fi->displayName().startsWith(QLatin1Char('.'))));
            v.insert(QStringLiteral("FileOwner"), ownerName(st.uid));
            v.insert(QStringLiteral("ComputerName"), tr("%1 (este computador)").arg(QSysInfo::machineHostName()));
            fileValues << v;
        }
        FD::Values values = FD::merge(fileValues);
        if(values.contains(QStringLiteral("Size@sum"))) values.insert(QStringLiteral("Size"), ExplorerDetails::formatSize(values.take(QStringLiteral("Size@sum")).toULongLong(), locale_));
        const QList<FD::Line> lines = single_ ? FD::profile(kinds.front()) : FD::commonProfile(kinds);
        QTreeWidgetItem* g = nullptr;
        QStringList labels;
        for(const auto& line : lines) {
            if(line.group) {
                g = new QTreeWidgetItem(tree, QStringList{line.label()});
                g->setFlags(Qt::ItemIsEnabled);
                g->setForeground(0, PropsLook::toneFor(this).linkText);
                g->setFont(0, tree->font());
                g->setSizeHint(0, {0, qMax(S(22), lineH() + S(5))});
                g->setExpanded(true);
                labels << line.label();
                continue;
            }
            if(!g) continue;
            auto* it = new QTreeWidgetItem(g, QStringList{line.label(), QString()});
            it->setData(0, Qt::UserRole, line.key);
            it->setData(0, Qt::UserRole + 1, line.hideIfEmpty);
            it->setSizeHint(0, {0, qMax(S(18), lineH() + 2)});
            it->setToolTip(0, line.label());
            it->setData(0, kTextFitElidableRole, true);   // long labels ("Motivo da classificação de controle dos pais") are cut like in Windows
            it->setData(1, kTextFitElidableRole, true);
            labels << line.label();
        }
        applyDetailValues(tree, values);
        int col0 = S(135);
        for(const auto& l : labels) col0 = qMax(col0, int(std::ceil(advance(l))) + S(14));
        col0 = qMin(col0, S(150));   // Windows keeps the first column narrow and cuts the longer names
        col0 = qMax(col0, int(std::ceil(advance(tr("Propriedade")))) + S(14));
        tree->setColumnWidth(0, col0);
        // the type rows: one worker for the dialog, only for local files on a local filesystem (a network mount gets the File rows only)
        QList<QByteArray> work;
        QList<FD::Kind> workKinds;
        bool remote = false;
        for(int i = 0; i < paths_.size(); ++i) {
            remote = remote || onNetworkFilesystem(paths_[i]);
            work << QFile::encodeName(paths_[i]);
            workKinds << kinds[i];
        }
        bool needed = false;
        for(auto k : kinds) needed = needed || (k != FD::Kind::Generic && k != FD::Kind::Program && k != FD::Kind::Zip);
        if(needed && !remote && work.size() <= 64) {
            tree->setProperty("explorerDetailsPending", true);
            QPointer<QTreeWidget> guard(tree);
            detailsRun_ = FD::Run::start(work, workKinds, tree, [this, guard, fileValues](const QList<FD::Values>& results) {
                if(!guard) return;
                QList<FD::Values> all;
                for(int i = 0; i < fileValues.size(); ++i) {
                    FD::Values v = fileValues[i];
                    const FD::Values r = results.value(i);
                    for(auto it = r.cbegin(); it != r.cend(); ++it) v.insert(it.key(), it.value());
                    all << v;
                }
                FD::Values merged = FD::merge(all);
                if(merged.contains(QStringLiteral("Size@sum"))) merged.insert(QStringLiteral("Size"), ExplorerDetails::formatSize(merged.take(QStringLiteral("Size@sum")).toULongLong(), locale_));
                applyDetailValues(guard, merged);
                guard->setProperty("explorerDetailsPending", false);
            });
        }
        // Copy: Ctrl+C copies the selected rows with the FULL values (what is painted may be elided in the middle)
        auto* copy = new QShortcut(QKeySequence::Copy, tree);
        copy->setContext(Qt::WidgetShortcut);
        connect(copy, &QShortcut::activated, tree, [tree] {
            QStringList out;
            for(auto* it : tree->selectedItems()) out << (it->childCount() ? it->text(0) : it->text(0) + QLatin1Char('\t') + it->text(1));
            QGuiApplication::clipboard()->setText(out.join(QLatin1Char('\n')));
        });
    }
    // Fills the value column from `values` (keys of ExplorerFileDetails); a "*" row is shown only with a value, a group only with a visible row.
    void applyDetailValues(QTreeWidget* tree, const ExplorerFileDetails::Values& values) {
        for(int i = 0; i < tree->topLevelItemCount(); ++i) {
            auto* g = tree->topLevelItem(i);
            bool any = false;
            for(int j = 0; j < g->childCount(); ++j) {
                auto* it = g->child(j);
                const QString key = it->data(0, Qt::UserRole).toString();
                QString value = values.value(key);
                if(key == QLatin1String("Rating")) {
                    const int stars = values.value(QStringLiteral("Rating@stars")).toInt();
                    value = QString(stars, QChar(0x2605)) + QString(5 - stars, QChar(0x2606));   // Windows paints five (empty) stars
                }
                value = explorerSafeText(value);   // names, paths and tags: no bidi / control characters
                it->setText(1, value);
                it->setToolTip(1, value);   // the full value, for the ones that are elided in the middle
                const bool hide = it->data(0, Qt::UserRole + 1).toBool() && value.isEmpty();
                it->setHidden(hide);
                any = any || !hide;
            }
            g->setHidden(!any);
        }
    }
    static bool onNetworkFilesystem(const QString& path) {
        struct statfs sf {};
        if(::statfs(QFile::encodeName(path).constData(), &sf) != 0) return true;   // unknown: do not read it
        switch(static_cast<unsigned long>(sf.f_type)) {
        case 0xFF534D42UL: case 0xFE534D42UL: case 0x517BUL: case 0x6969UL: case 0x65735546UL: case 0x564C: case 0x01021997UL:   // cifs, smb2, smb, nfs, fuse, ncp, v9fs
            return true;
        default:
            return false;
        }
    }

    // ------------------------------------------------------------------ dirty / apply
    bool dirty() const { return dirty_; }
    void dirtyReset() { dirty_ = false; apply_->setEnabled(false); }
    void updateDirty() {
        if(!nameEdit_ || !readOnly_ || !apply_) return;
        const bool nameChanged = single_ && local_ && nameEdit_->text() != currentName_;
        const bool attrChanged = local_ && readOnly_->checkState() != initialReadOnly_ && readOnly_->checkState() != Qt::PartiallyChecked;
        const bool execChanged = local_ && exec_ && exec_->isEnabled() && exec_->checkState() != execInitial_ && exec_->checkState() != Qt::PartiallyChecked;
        dirty_ = nameChanged || attrChanged || execChanged;
        apply_->setEnabled(dirty_);
    }

    bool applyChanges() {
        if(!local_) return true;
        if(attrRun_) return false;
        // 1. attributes
        const auto state = readOnly_->checkState();
        if(state != initialReadOnly_ && state != Qt::PartiallyChecked) {
            bool recursive = false;
            bool anyDir = false;
            for(const auto& p : paths_) anyDir = anyDir || statPath(p).isDir;
            if(anyDir) {
                const int choice = prompts().recursiveChoice(this, state == Qt::Checked);
                if(choice == 0) return false;   // canceled: nothing is touched
                recursive = choice == 2;
            }
            if(recursive) {   // worker thread + progress box; the rest of the apply continues in attributesFinished()
                AttrRequest request;
                request.roots = paths_;
                request.readOnly = state == Qt::Checked;
                request.recursive = true;
                attrRun_ = AttributeRun::start(this, request);
                connect(attrRun_.data(), &AttributeRun::finished, this, [this, state](AttrReport report) { attributesFinished(report, state); });
                return false;
            }
            QString err;
            bool ok = true;
            for(const auto& p : paths_) ok = setReadOnly(p, state == Qt::Checked, recursive, &err) && ok;
            if(!ok) {
                prompts().error(this, err);
                return false;
            }
            initialReadOnly_ = state;
            readOnly_->setTristate(false);
        }
        return applyRest();
    }

    // Called when the recursive run was dismissed. No rollback exists: after a cancellation or a failure the window shows what is on disk now.
    void attributesFinished(const AttrReport& report, Qt::CheckState state) {
        attrRun_.clear();
        if(report.partial()) {
            closeAfter_ = false;
            int ro = 0;
            for(const auto& p : paths_) ro += isReadOnlyMode(statPath(p).mode) ? 1 : 0;
            initialReadOnly_ = ro == 0 ? Qt::Unchecked : (ro == paths_.size() ? Qt::Checked : Qt::PartiallyChecked);
            readOnly_->setTristate(initialReadOnly_ == Qt::PartiallyChecked);
            readOnly_->setCheckState(initialReadOnly_);
            updateDirty();
            return;
        }
        initialReadOnly_ = state;
        readOnly_->setTristate(false);
        const bool close = closeAfter_;
        closeAfter_ = false;
        if(applyRest() && close) QDialog::accept();
    }

    // Stages 2 and 3 of the apply: "Executar" and the rename.
    bool applyRest() {
        // 2. "Executar" (regular files only; refreshes its own state, reports every failure)
        if(!applyExecute()) return false;
        // 3. rename (single item)
        if(single_ && nameEdit_->text() != currentName_) {
            QString newPath, err;
            if(!renameEntry(paths_.front(), nameEdit_->text(), &newPath, &err)) {
                prompts().error(this, err);
                return false;
            }
            paths_[0] = newPath;
            currentName_ = nameEdit_->text();
            refreshExecute();   // the box now acts on the new path
            if(security_) {
                if(auto* obj = dynamic_cast<ElidedLabel*>(security_->findChild<QLabel*>(QStringLiteral("propsObjectName")))) obj->setValue(newPath);
            }
            updateTitle();
        }
        dirtyReset();
        return true;
    }

    Fm::FileInfoList files_;
    QStringList paths_;
    QLocale locale_;
    QPointer<QWidget> owner_;
    Chrome chrome_ = Chrome::Plain;
    double s_ = 1.0;
    int w_ = 363, fh_ = 498, m_ = 0, capW_ = 70, valueX_ = 87;
    QWidget* frame_ = nullptr;
    int generalBottom_ = 0, securityBottom_ = 0;
    std::vector<GRow> grid_;
    QList<QPushButton*> footer_;
    bool single_ = true, local_ = true, dirty_ = false;
    QString currentName_;
    Qt::CheckState initialReadOnly_ = Qt::Unchecked;
    mode_t securityMode_ = 0;
    int sepDates_ = 0, attrY_ = 0;
    QWidget *title_ = nullptr, *general_ = nullptr, *security_ = nullptr, *details_ = nullptr;
    QLabel *icon_ = nullptr, *titleText_ = nullptr, *iconLabel_ = nullptr, *type_ = nullptr, *location_ = nullptr, *size_ = nullptr, *disk_ = nullptr,
           *contains_ = nullptr, *opens_ = nullptr, *permFor_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QCheckBox *readOnly_ = nullptr, *hidden_ = nullptr, *exec_ = nullptr;
    Qt::CheckState execInitial_ = Qt::Unchecked;
    QStringList execPaths_;   // the items "Executar" applies to (regular files we may chmod)
    QPushButton *ok_ = nullptr, *apply_ = nullptr, *change_ = nullptr, *edit_ = nullptr;
    TabStrip* strip_ = nullptr;
    QFrame* pageFrame_ = nullptr;
    QList<QWidget*> pages_;          // the page bodies (what buildGeneral/buildSecurity/buildDetails fill)
    QList<QScrollArea*> scrolls_;    // their scroll areas, parallel to pages_
    QListWidget* classes_ = nullptr;
    PermissionView* perms_ = nullptr;
    TreeCounter* counter_ = nullptr;
    QPointer<AttributeRun> attrRun_;   // the recursive "Somente leitura" in flight (worker + box); never dereferenced after this window died
    bool closeAfter_ = false;          // OK was pressed: close once the recursive run succeeded
    std::shared_ptr<ExplorerFileDetails::Run> detailsRun_;   // the Details values in flight (cancelled with the dialog)
};
}   // namespace

QDialog* showExplorerProperties(const Fm::FileInfoList& files, QWidget* parent) {
    if(files.empty()) return nullptr;
    auto* dialog = new PropertiesDialog(files, parent ? parent->window() : nullptr);
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
    return dialog;
}

QDialog* showExplorerProperties(const std::shared_ptr<const Fm::FileInfo>& file, QWidget* parent) {
    Fm::FileInfoList list;
    list.push_back(file);
    return showExplorerProperties(list, parent);
}

void explorerInterceptProperties(Fm::FileMenu* menu, QWidget* parent) {
    if(!menu || !menu->propertiesAction()) return;
    QAction* action = menu->propertiesAction();
    QObject::disconnect(action, &QAction::triggered, menu, nullptr);   // drop Fm::FileMenu::onFilePropertiesTriggered
    const auto files = menu->files();
    QPointer<QWidget> owner(parent);
    QObject::connect(action, &QAction::triggered, action, [files, owner] { showExplorerProperties(files, owner); });
}

void explorerInterceptProperties(Fm::FolderMenu* menu, const std::shared_ptr<const Fm::FileInfo>& folder, QWidget* parent) {
    if(!menu || !menu->propertiesAction() || !folder) return;
    QAction* action = menu->propertiesAction();
    QObject::disconnect(action, &QAction::triggered, menu, nullptr);
    QPointer<QWidget> owner(parent);
    QObject::connect(action, &QAction::triggered, action, [folder, owner] { showExplorerProperties(folder, owner); });
}

}   // namespace PCManFM
