// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#pragma once
// Common file dialog (Open / Save as / Select folder), logic core WITHOUT any GUI: docs/fidelity/file-dialog-design.md, section 3.1.
//
// QtCore only (no QWidget, no QtGui, no Application, no libfm): everything that DECIDES lives here and is tested without a display
// (tests/filedialog/tst_fdcore.cpp). The widgets (explorerfiledialog / explorerfdparts / explorerfdfooter / explorerfdcli) call it.
//
// L0 scaffold (batch FD-1 fills explorerfdcore.cpp): the signatures below are FROZEN. The bodies in the .cpp are stubs that return
// empty / "not implemented" values so that a test written first fails for the right reason.
//
// Types the design document used without declaring them (Fs, Policy, FileFacts, Result, Environment, FileMode, AcceptMode) are declared
// here. FileMode / AcceptMode are the core's own enums (QFileDialog lives in QtWidgets); the numeric values equal QFileDialog's, so
// ExplorerFileDialog converts with a cast.
#include <QList>
#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <functional>

namespace ExplorerFd {

// ---- modes (values = QFileDialog::FileMode / QFileDialog::AcceptMode) --------------------------------------------------------------
enum class FileMode { AnyFile = 0, ExistingFile = 1, Directory = 2, ExistingFiles = 3 };
enum class AcceptMode { AcceptOpen = 0, AcceptSave = 1 };

// ---- environment: filled ONCE by the app, no `Application*>(qApp)` in any fd unit (phase (b) depends on it) ---------------------------
struct Environment {
    QString homeDir;                                   // expansion of "~/" (empty = QDir::homePath())
    QString storageDir;                                // profile folder where size / view mode / column widths are kept (empty = remember nothing)
    std::function<bool()> darkTheme;                   // empty = follow the palette
    std::function<QString(const QString&)> safeText;   // display-only cleaning of a hostile file name (app: PCManFM::explorerSafeText); empty = identity
    std::function<bool(const QString&)> isRemoteMount; // cached mount-table question (app: CrumbIO::isRemoteMountCached); empty = false
    bool rememberFolderViews = true;                   // p20: the app's "remember each folder's view settings"; off = the sizes of the wheel last while the dialog is open
    bool rememberLastFolderPerCaller = false;          // decision 3 of section 9: off by default
};
void setEnvironment(const Environment& env);
const Environment& environment();

// W70: the option "show thumbnails" of the app, as the dialog reads it. The provider is asked ONCE per dialog (when its parts are built): empty / false = the
// dialog does no thumbnail work at all (no loader, no request, nothing read from the cache folder). The main app and the `--file-dialog` process
// each install their own (Settings::showThumbnails() / the profile's settings.conf, read only); a process that installs none shows the icons of the types.
void setThumbnailsProvider(std::function<bool()> showThumbnails);
bool thumbnailsEnabled();

// ---- file system seam: stat / lstat / list, so tests simulate a folder that hangs, a link, a hostile name, permissions -----------------
enum class FileType { None, Regular, Directory, Symlink, Fifo, Socket, CharDevice, BlockDevice, Other };

struct FileFacts {                       // what lstat (NOFOLLOW) says; stat() fills the same struct following links
    bool exists = false;
    FileType type = FileType::None;
    bool symlinkToDirectory = false;     // type == Symlink and the target is a folder (the view draws it as a folder)
    FileType targetType = FileType::None;   // FD-1 addition: type of the target of a Symlink (None = not known / dangling, see danglingLink)
    bool danglingLink = false;           // FD-1 addition: type == Symlink and the target does not exist
    bool readable = false, writable = false;
    quint64 dev = 0, ino = 0;
    qint64 mtimeNs = 0;                  // identity for commit(): (dev, ino, mtimeNs, type)
    qint64 size = -1;
    bool inconclusive = false;           // timed out / remote: nothing was decided (never "does not exist")
    QString error;
};
bool sameIdentity(const FileFacts& a, const FileFacts& b);   // (exists, dev, ino, mtimeNs, type)

struct Listing {
    QStringList names;                   // file names (no path), real bytes decoded as the file system gives them
    bool timedOut = false, truncated = false, remote = false;
};

class Fs {
public:
    virtual ~Fs();
    virtual FileFacts lstat(const QString& path) const;               // NOFOLLOW
    virtual FileFacts stat(const QString& path) const;                // follows the last component
    virtual Listing list(const QString& dir, int limit) const;        // bounded; never called for a remote path on the GUI thread
    static const Fs& real();                                          // the real file system (statx / CrumbIO-like scan)
};

// FD-1 additions (compatible): the real Fs never blocks the caller for more than this (statx / readdir run in a detached pthread, the caller waits
// with a deadline and gets `inconclusive` / `timedOut`); a path that environment().isRemoteMount() calls remote is not even touched.
void setRealFsTimeoutMs(int ms);                              // default 1500
void setRealFsProbeHookForTesting(std::function<void()> hook);   // runs in the worker thread before the system call (tests make it sleep)

// ---- decisions as NAMED values (what the VM measurement may still change is one line here) --------------------------------------------
struct Policy {
    bool expandTilde = true;             // only "~" and "~/..." (never ~user)
    bool expandEnvVars = false;          // $VAR / %VAR%: off in phase 1
    bool allowRelative = true;           // relative to the current folder
    bool allowWildcards = true;          // "*.txt" typed + Enter sets the filter instead of an error
    bool folderTypedInOpenNavigates = true;
    bool missingFileInOpenIsAnError = true;   // ExistingFile(s): a name that does not exist is MissingFile (the footer warns)
    int maxNameBytes = 255;              // UTF-8 bytes of ONE component
    int maxPathBytes = 4096;
    int maxTypedNames = 1000;            // "a" "b" ... in ExistingFiles
};

// ---- name filters: "Text (*.txt *.md);;All (*)" --------------------------------------------------------------------------------------
struct NameFilter { QString label /*complete original*/, display /*without the details*/; QStringList patterns; };
QList<NameFilter> parseNameFilters(const QStringList& filters /*accepts ";;"*/, bool hideDetails);
bool matches(const NameFilter&, const QString& fileName);               // case-insensitive, name only (never the path)

// ---- what the user typed in "File name" ----------------------------------------------------------------------------------------------
QStringList splitTypedNames(const QString& text, bool* ok);             // "a b.txt" "c.txt" ; one word without quotes = 1 name (spaces included); unbalanced quotes -> ok=false
// FD-1 additions (compatible): the text of the field for a list of names (1 name = plain, several = each one quoted, a quote doubled: it round-trips
// through splitTypedNames), the field text for a selection (focused item FIRST, then the others in list order: measured), the names a mode takes out of
// the field (ExistingFiles: split; every other mode: the whole text is ONE name, measured), and the cap on the number of names.
QString joinTypedNames(const QStringList& names);
QString selectionFieldText(const QStringList& selectionInListOrder, int focusIndex);
QStringList typedNamesForMode(const QString& text, FileMode mode);
enum class Typed { Empty, File, ExistingFolder, MissingFile, MissingFolder, Wildcard, InvalidName, TooLong, NotAllowedHere, Remote };
struct Resolved { Typed kind = Typed::Empty; QString path /*absolute, last component NOT resolved*/; QString filterToApply; QString reason; };
Resolved resolveTyped(const QString& typed, const QString& currentDir, FileMode, AcceptMode, const Fs&, const Policy&);   // ~ and $VARS only if Policy allows
QList<Resolved> resolveTypedList(const QStringList& names, const QString& currentDir, FileMode, AcceptMode, const Fs&, const Policy&);   // TooLong (1 element) when > Policy::maxTypedNames
// Save: resolve, add the default suffix to a NEW file name, resolve again (a folder keeps its name: `Documentos` navigates, it does not become `Documentos.txt`).
Resolved resolveTypedWithSuffix(const QString& typed, const QString& currentDir, FileMode, AcceptMode, const QString& defaultSuffix, const NameFilter* current, const Fs&, const Policy&);
NameFilter filterFromWildcard(const QString& pattern);                  // a typed *.log as a filter (label = display = pattern)
QString withDefaultSuffix(const QString& name, const QString& defaultSuffix, const NameFilter* current);   // does not duplicate "x.txt"+txt; trailing '.'?
bool validComponent(const QString& name, QString* why);                 // no '/', NUL, "." "..", <= 255 UTF-8 BYTES; no control / bidi characters

// ---- overwrite (TOCTOU, section 6.2) --------------------------------------------------------------------------------------------------
enum class Overwrite { No, AskUser, Refuse /*folder / device / FIFO / socket*/ };
Overwrite overwritePolicy(const FileFacts& existing, bool confirmEnabled);   // decided by lstat; the final decision is ExplorerFd::commit()

struct Confirmation { QString path; FileFacts facts; };                 // "the user answered Yes to THIS file as it was then"
struct Result {
    enum class Status { Accepted, NeedsConfirmation, Refused, Changed /*identity changed since the question: ask again*/, Error };
    Status status = Status::Error;
    QStringList paths;                   // final paths in return order (Accepted)
    QStringList toConfirm;               // paths still to ask about (NeedsConfirmation / Changed)
    QString reason;
};
// Re-checks the identity (dev, ino, mtime ns, type) of every path right before returning; a path whose identity differs from its
// Confirmation (or has none) is asked again.
Result commit(const QStringList& finalPaths, const QList<Confirmation>& confirmed, FileMode, AcceptMode, bool confirmOverwrite, const Fs&);

QStringList orderForReturn(const QStringList& typedOrder, const QStringList& viewSelection);   // typed order wins when not empty, else the selection order; no duplicates, stable

}  // namespace ExplorerFd
