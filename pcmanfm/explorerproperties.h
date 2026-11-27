// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Windows 11 "Propriedades" dialog (always the light Win32 look, as in the reference) with real Linux functions.
// Replaces Fm::FilePropsDialog at every entry point owned by the app; see docs/fidelity/properties-reference.md.
#ifndef PCMANFM_EXPLORERPROPERTIES_H
#define PCMANFM_EXPLORERPROPERTIES_H

#include <libfm-qt6/core/fileinfo.h>

#include <QDateTime>
#include <QList>
#include <QLocale>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QThread>
#include <atomic>
#include <functional>
#include <sys/types.h>

class QAction;
class QDialog;
class QObject;
class QWidget;
namespace Fm {
class FileMenu;
class FolderMenu;
}

namespace PCManFM {
namespace ExplorerProps {

// ---- pure helpers (unit tested) -------------------------------------------------------------------------------
// "0 bytes", "512 bytes", "64,0 KB (65.536 bytes)"; Windows keeps 3 significant digits, truncating.
QString formatSize(qulonglong bytes, const QLocale& locale);
// "sábado, 14 de novembro de 2026, 16:35:01" in the given locale.
QString formatDate(const QDateTime& when, const QLocale& locale);
// pt-BR unless the system locale is something other than C/English-US; the UI strings are Portuguese.
QLocale defaultLocale();

// Win32 multi-row tab strip: split tabs (widths) over rows of `available` px; the row that holds the current tab is
// moved to the bottom row (next to the page), rows are justified only when there is more than one.
// Returns the tab indexes per row from top to bottom.
QList<QList<int>> layoutTabRows(const QList<int>& widths, int available, int current);

struct Totals {
    qulonglong files = 0, dirs = 0, bytes = 0, disk = 0;
    bool operator==(const Totals&) const = default;
};

// Recursive size/count of local paths on its own thread. Symlinks are counted as files and never followed; hard links
// are counted once; cancel() stops it at the next entry.
class TreeCounter : public QThread {
    Q_OBJECT
public:
    // includeRoots=false: a single folder, only its contents count.
    TreeCounter(QStringList roots, bool includeRoots, QObject* parent = nullptr);
    ~TreeCounter() override;
    void cancel() { cancel_ = true; }
    bool wasCanceled() const { return canceled_; }
    Totals totals() const { return totals_; }
    // Synchronous version (tests, recursive chmod sizing); returns false when canceled.
    static bool count(const QStringList& roots, bool includeRoots, Totals* out, const std::atomic<bool>* cancel = nullptr);
Q_SIGNALS:
    void progress(PCManFM::ExplorerProps::Totals totals);
    void done(PCManFM::ExplorerProps::Totals totals, bool canceled);
protected:
    void run() override;
private:
    QStringList roots_;
    bool includeRoots_;
    std::atomic<bool> cancel_{false};
    std::atomic<bool> canceled_{false};
    Totals totals_;
};

struct StatInfo {
    bool valid = false;
    mode_t mode = 0;
    uid_t uid = 0;
    gid_t gid = 0;
    qulonglong size = 0, disk = 0;
    qint64 mtime = 0, atime = 0, btime = -1;   // btime < 0: the filesystem has no birth time (field omitted)
    bool isDir = false, isLink = false;
};
StatInfo statPath(const QString& path);

// "Somente leitura" = no write bit at all. Setting clears 0222; clearing gives the owner write back.
bool isReadOnlyMode(mode_t mode);
bool setReadOnly(const QString& path, bool readOnly, bool recursive, QString* error);
bool changeMode(const QString& path, mode_t newMode, QString* error);
// ---- "Executar" (Segurança): allow the file to run as a program --------------------------------------------------
// Semantics (one place, documented in docs/fidelity/properties-execute.md):
//   * the classes that "can read" = those with the r bit; when nobody can read, only the owner counts;
//   * Allow   = set x for every class that can read (owner, group, others); other bits (r/w, setuid/setgid/sticky) are untouched;
//   * Forbid  = clear x for owner, group and others;
//   * state   = Off when no x bit is set; On when every class that can read has x; Mixed otherwise (e.g. 0744, or x only for the owner
//               of a file the group can read). A Mixed box is a tri-state: it changes nothing until the user picks On or Off.
enum class ExecState { Off, On, Mixed };
ExecState execStateOf(mode_t mode);
mode_t execApply(mode_t mode, bool allow);
// Several items: On/Off when all agree, Mixed otherwise (an empty list is Off).
ExecState execAggregate(const QList<ExecState>& states);
// Why the option is available or not for one item. Pure: the caller supplies the effective uid and whether the filesystem is read-only.
struct ExecEligibility {
    bool ok = false;
    QString reason;   // pt-BR, shown as the tooltip of the disabled box; empty when ok
};
ExecEligibility execEligibility(const StatInfo& st, uid_t euid, bool readOnlyFilesystem);
ExecEligibility execEligibilityForPath(const QString& path);
// Applies Allow/Forbid to one regular file. Never follows a symlink (the file is opened O_PATH|O_NOFOLLOW and changed through the
// descriptor, so a link swapped in after the check cannot redirect it); only regular files. False + `error` (pt-BR, with the path) on failure.
bool setExecutable(const QString& path, bool allow, QString* error);
// Test seams of setExecutable: where /proc/self/fd lives (a system without /proc has none) and the chmod call (a filesystem such as vfat/ntfs/FUSE
// accepts chmod and keeps the old mode). Empty / null restore the real ones.
void setProcFdDirForTest(const QString& dir);
void setChmodForTest(int (*fn)(const char* path, mode_t mode));
// Renames inside the same folder without replacing an existing entry (renameat2 NOREPLACE).
bool renameEntry(const QString& path, const QString& newName, QString* newPath, QString* error);

// Prompts are routed through this table so tests can answer them; defaults use QMessageBox.
struct Prompts {
    std::function<bool(QWidget*, const QString& title, const QString& text)> confirm;
    // "Confirmar Alterações de Atributo": `makeReadOnly` = the change being confirmed (set / clear the read-only attribute).
    // 0 cancel, 1 only this folder, 2 folder + subfolders and files
    std::function<int(QWidget*, bool makeReadOnly)> recursiveChoice;
    std::function<void(QWidget*, const QString& text)> error;
};
Prompts& prompts();
// The default of Prompts::recursiveChoice: the framed Windows 11 dialog (388 x 247 on the VM, radio buttons, OK / Cancelar).
int askRecursiveAttributes(QWidget* parent, bool makeReadOnly);

}   // namespace ExplorerProps

// Entry points. The dialog is non-modal, light, objectName "explorerProperties", deleted on close.
QDialog* showExplorerProperties(const Fm::FileInfoList& files, QWidget* parent = nullptr);
QDialog* showExplorerProperties(const std::shared_ptr<const Fm::FileInfo>& file, QWidget* parent = nullptr);
// Rewires the "Propriedades" action of the libfm menus so it opens the dialog above instead of Fm::FilePropsDialog.
void explorerInterceptProperties(Fm::FileMenu* menu, QWidget* parent);
void explorerInterceptProperties(Fm::FolderMenu* menu, const std::shared_ptr<const Fm::FileInfo>& folder, QWidget* parent);

}   // namespace PCManFM

Q_DECLARE_METATYPE(PCManFM::ExplorerProps::Totals)

#endif
