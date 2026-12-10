// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * ExplorerQt: the search of the address-row box ("Search in <folder>"): the current folder AND every sub-folder, by name and by the text
 * inside documents (plain text, PDF, Office/OpenDocument, RTF, EPUB), results ranked by relevance. See docs/fidelity/search.md.
 *
 * Widget-free and libfm-free (QtCore only) so it is tested on its own. No index, no daemon, no file monitor: one search = two detached
 * threads that end with it (nothing runs at rest):
 *  - the NAME thread walks the tree (openat/fdopendir, d_type, fstatat(AT_SYMLINK_NOFOLLOW) only for folders and matches): it never follows a
 *    symbolic link, never enters another file system (st_dev of the searched folder), never descends into hidden folders unless hidden items
 *    are shown, and checks a cancel flag at every entry. nice 10, best-effort I/O class at its lowest level (the user waits for it).
 *  - the CONTENT thread reads the files the name thread queued, one at a time (at most one external extractor process at a time), nice 19
 *    and the idle I/O class. Per-file limits (size, text kept, pages, a timeout per extractor); binary files are skipped. A search whose
 *    root is on a remote or FUSE file system (CIFS, NFS, rclone, sshfs...) searches NAMES only.
 * Matching ignores case and accents (NFD, combining marks dropped, Unicode case folding); punctuation separates words; several words must all
 * be found (AND), as in Explorer.
 */
#ifndef PCMANFM_EXPLORERSEARCH_H
#define PCMANFM_EXPLORERSEARCH_H

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <atomic>
#include <functional>
#include <memory>
#include <vector>

namespace PCManFM {
namespace ExplorerSearch {

// ---- matching ------------------------------------------------------------------------------------------------------------------------
// Lower-case, accent-free form used for every comparison: NFD, combining marks dropped, case folded, every character that is not a letter or
// a digit becomes ONE space, no leading/trailing space ("Relatório_Anual-2024.PDF" -> "relatorio anual 2024 pdf").
QString fold(QStringView text);

struct Query {
    QStringList terms;   // folded words, in typed order, without duplicates
    QString phrase;      // the folded words joined by one space
    bool asciiTerms = true;
    bool isEmpty() const { return terms.isEmpty(); }
};
Query parseQuery(const QString& typed);

// Relevance, best first (docs/fidelity/search.md has the table). Inside a tier: shallower first, then the most recently modified.
enum Tier : quint8 {
    ExactName = 0,      // the name (with or without its extension) IS the query; folders before files
    FolderStarts,       // a folder whose name begins with the query
    FolderWord,         // a folder whose name has the query as whole word(s)
    FolderContains,     // a folder whose name holds every word (anywhere, any order)
    FileStarts,
    FileWord,
    FileContains,
    ContentPhrase,      // the text holds the query as whole word(s) in that order
    ContentNear,        // every word within kNearWindow characters of each other
    ContentAll,         // every word somewhere in the text (or some in the name, the rest in the text)
    NoMatch = 15
};
constexpr int kNearWindow = 80;
Tier nameTier(const Query& q, const QString& fileName, bool isDir);
// `foldedText` = fold(text of the file); `foldedName` = fold(file name) (words found in the name count for the AND)
Tier contentTier(const Query& q, const QString& foldedText, const QString& foldedName);
// One integer per result: comparing two keys gives the relevance order: tier, then depth (nearer the searched folder first), then the order
// in which the search found them (folder by folder). The arrival order, not the date, is the last rule ON PURPOSE: a late result then
// always lands at the END of its (tier, depth) block, so a batch is inserted at a handful of places and never moves the rows already shown
// (with a date tie-break every result went to a random place: 100 000 results cost 3x the GUI CPU and stalled it 250 ms, see search.md).
quint64 sortKey(Tier tier, int depth, quint64 sequence);
inline Tier tierOfKey(quint64 key) { return Tier(key >> 60); }

// ---- text extraction -----------------------------------------------------------------------------------------------------------------
enum class Extractor : quint8 { None, Text, Sniff, Pdf, Office, Rtf };
// By suffix only (no I/O): Text for known text suffixes, Sniff for names without a suffix or an unknown one (read and checked for NUL bytes),
// None for known binary types (pictures, audio, video, archives, executables...)
Extractor extractorFor(const QByteArray& fileName);

struct Limits {
    qint64 maxTextBytes = 4LL << 20;         // text kept per file (and bytes read of a plain-text file)
    qint64 maxSniffFileBytes = 8LL << 20;    // a file without a known text suffix is looked at only below this size
    qint64 maxPdfBytes = 256LL << 20;
    qint64 maxZipBytes = 256LL << 20;        // .docx/.xlsx/.pptx/.odt/.ods/.odp/.epub
    qint64 maxZipEntryBytes = 32LL << 20;    // one XML part, uncompressed
    int pdfMaxPages = 200;
    int timeoutMs = 5000;                    // one extractor (pdftotext) for one file
};

struct Extracted {
    enum Status { Ok, Binary, TooBig, Unreadable, Failed, TimedOut, Cancelled, NoTool };
    Status status = Failed;
    QString text;
};
// The decoded text of one file. `cancel` is checked between chunks; `childPid` (optional) holds the pid of a running extractor so a cancel
// from another thread can kill it at once.
Extracted extractText(const QByteArray& path, Extractor kind, const Limits& limits, const std::atomic<bool>& cancel,
                      std::atomic<int>* childPid = nullptr);
QString decodeText(const QByteArray& bytes);     // BOMs (UTF-8/16), valid UTF-8, otherwise Windows-1252
bool looksBinary(const QByteArray& head);        // NUL bytes (outside a UTF-16 BOM)
QString markupToText(const QByteArray& xml);     // XML/HTML: tags dropped (block tags -> a space), entities decoded
QString rtfToText(const QByteArray& rtf);
// The pdftotext program (poppler-utils) found on PATH at first use; empty = PDFs are searched by name only
QString pdfToTextProgram();
void setPdfToTextProgram(const QString& path);   // tests / a fake slow extractor

// ---- one search ----------------------------------------------------------------------------------------------------------------------
struct Options {
    bool showHidden = false;   // hidden items (".name") are found, and hidden folders entered, only when the view shows hidden items
    bool content = true;       // false = names only (a remote/FUSE root, or no extractor wanted)
    bool useSnapshot = true;   // start from the tree remembered by an earlier search of the same folder (then revalidate it)
    QByteArray cacheDir;       // the text cache (TextCache::defaultDir()); empty = nothing is cached
    qint64 cacheMaxBytes = 256LL << 20;
    Limits limits;
};

struct Result {
    QByteArray path;                      // absolute, as on disk
    quint64 key = 0;                      // sortKey(): smaller = more relevant
    bool isDir = false;
    bool gone = false;                    // a search that started from a snapshot found that this path no longer exists
    std::shared_ptr<const void> info;     // what the Decorate callback made of it (the app: an Fm::FileInfo), built in the worker thread
};

// Called in a worker thread for every result before it is handed over (may block on I/O: it never runs on the GUI thread)
using Decorate = std::function<std::shared_ptr<const void>(const QByteArray& path, bool isDir)>;
// Called in a worker thread when results (or the end) wait to be taken; called again only after take(). Must not block.
using Notify = std::function<void()>;

struct Stats {
    quint64 entries = 0;          // names looked at
    quint64 contentQueued = 0, contentRead = 0, contentSkipped = 0, contentTimedOut = 0, cacheHits = 0, contentPending = 0;
    quint64 otherDevice = 0, unreadable = 0;
    quint64 pdfWithoutTool = 0;   // PDFs whose text could not be read because pdftotext is not installed
    bool namesDone = false, contentDone = false;
    bool finished() const { return namesDone && contentDone; }
};

class Job;
// Starts the search of `root` (an absolute local path). Never blocks.
std::shared_ptr<Job> start(const QByteArray& root, const Query& query, const Options& options, Decorate decorate, Notify notify);
std::vector<Result> take(const std::shared_ptr<Job>& job);   // the results found since the last call (re-arms Notify)
Stats stats(const std::shared_ptr<Job>& job);
// Stops both threads (the running extractor is killed); returns at once. The threads leave at their next entry/chunk.
void cancel(const std::shared_ptr<Job>& job);

// ---- the text cache: the folded text of documents already read (PDF, Office, OpenDocument, EPUB, RTF) ---------------------------------
// One file per document in $XDG_CACHE_HOME/explorerqt/search (0700, entries 0600), named by (device, inode) and holding (size, mtime ns) in
// its header: a document that changed misses and is read again (its old entry is dropped). qCompress'ed UTF-8; written to a temporary name
// and renamed (atomic); a damaged entry is a miss. The folder never grows past the limit: least recently used entries go first (a hit
// touches the entry's mtime).
namespace TextCache {
struct Key { quint64 dev = 0, ino = 0; qint64 size = 0, mtimeNs = 0; };
bool lookup(const QByteArray& dir, const Key& key, QString* folded);
bool store(const QByteArray& dir, const Key& key, const QString& folded, qint64 maxBytes);
qint64 sizeBytes(const QByteArray& dir);
int clear(const QByteArray& dir);   // removes only its own entries (regular files *.txz / .tmp-*), never through a link, then the folder
                                    // itself when that left it empty; returns how many entries
QByteArray defaultDir();            // $XDG_CACHE_HOME/explorerqt/search
}

// ---- tree snapshots: the folders an earlier search of the same root listed (memory only, this session, 10 roots at most) ---------------
QList<QByteArray> recentRoots();    // most recent first (what idle warming revalidates)
void forgetSnapshots();

#ifdef EXPLORER_TEST_HOOKS
int runningThreadsForTests();                         // search threads alive in the process
qint64 lastCancelLatencyNsForTests();                 // cancel() -> the last of the job's threads left
QList<long> threadIdsForTests(const std::shared_ptr<Job>& job);
void setEntryDelayUsForTests(int us);                 // the name walk sleeps this long every 64 entries (a slow disk)
#endif

} // namespace ExplorerSearch
} // namespace PCManFM

#endif
