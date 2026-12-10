// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * ExplorerQt: recursive search by name and content (see explorersearch.h and docs/fidelity/search.md).
 */
#include "explorersearch.h"
#include "explorerfoldersize.h"   // explorerFsKindOfFd / explorerLowerThreadPriority: the same rules as the folder size walk

#include <QDir>
#include <QFile>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QWaitCondition>
#include <private/qzipreader_p.h>

#include <dirent.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cstring>
#include <deque>
#include <list>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>

extern char** environ;

namespace PCManFM {
namespace ExplorerSearch {

namespace {
qint64 monotonicNs() {
    timespec ts{};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    return qint64(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}
std::atomic<int> g_threads{0};
std::atomic<qint64> g_lastCancelLatencyNs{-1};
std::atomic<int> g_entryDelayUs{0};

inline bool asciiAlnum(char16_t u) { return (u >= u'a' && u <= u'z') || (u >= u'0' && u <= u'9') || (u >= u'A' && u <= u'Z'); }
}

// ---- matching ------------------------------------------------------------------------------------------------------------------------
QString fold(QStringView text) {
    bool ascii = true;
    for(QChar c : text) if(c.unicode() >= 0x80) { ascii = false; break; }
    QString src;
    if(ascii) src = text.toString();
    else src = text.toString().normalized(QString::NormalizationForm_D).toCaseFolded();
    QString out(src.size() * 2, Qt::Uninitialized);   // "ß" -> "ss" is the only growth
    QChar* o = out.data();
    const QChar* s = src.constData();
    const qsizetype n = src.size();
    qsizetype w = 0;
    bool space = true;   // no leading space
    for(qsizetype i = 0; i < n; ++i) {
        const char16_t u = s[i].unicode();
        if(u < 0x80) {
            if(asciiAlnum(u)) { o[w++] = QChar(u >= u'A' && u <= u'Z' ? char16_t(u + 32) : u); space = false; }
            else if(!space) { o[w++] = QLatin1Char(' '); space = true; }
            continue;
        }
        const QChar c = s[i];
        if(u == 0xDF) { o[w++] = QLatin1Char('s'); o[w++] = QLatin1Char('s'); space = false; continue; }   // simple case folding keeps "ß"
        if(c.isHighSurrogate() || c.isLowSurrogate()) { o[w++] = c; space = false; continue; }   // other planes: kept as they are
        switch(c.category()) {
        case QChar::Mark_NonSpacing: case QChar::Mark_SpacingCombining: case QChar::Mark_Enclosing: continue;   // the accents
        default: break;
        }
        if(c.isLetterOrNumber()) { o[w++] = c; space = false; }
        else if(!space) { o[w++] = QLatin1Char(' '); space = true; }
    }
    if(w > 0 && o[w - 1] == QLatin1Char(' ')) --w;
    out.truncate(w);
    return out;
}

Query parseQuery(const QString& typed) {
    Query q;
    const QString f = fold(typed);
    for(const QString& t : f.split(QLatin1Char(' '), Qt::SkipEmptyParts)) if(!q.terms.contains(t)) q.terms.append(t);
    q.phrase = q.terms.join(QLatin1Char(' '));
    for(const QString& t : q.terms) for(QChar c : t) if(c.unicode() >= 0x80) q.asciiTerms = false;
    return q;
}

namespace {
// `needle` at `pos` of `hay` bounded by spaces or the ends (whole words)
bool boundedAt(const QString& hay, qsizetype pos, qsizetype len) {
    return (pos == 0 || hay.at(pos - 1) == QLatin1Char(' ')) && (pos + len == hay.size() || hay.at(pos + len) == QLatin1Char(' '));
}
bool hasWholeWords(const QString& hay, const QString& needle) {
    if(needle.isEmpty()) return false;
    for(qsizetype p = hay.indexOf(needle); p >= 0; p = hay.indexOf(needle, p + 1)) if(boundedAt(hay, p, needle.size())) return true;
    return false;
}
QString stripExtension(const QString& name) {
    const qsizetype dot = name.lastIndexOf(QLatin1Char('.'));
    return dot > 0 ? name.left(dot) : name;
}
}

Tier nameTier(const Query& q, const QString& fileName, bool isDir) {
    if(q.isEmpty()) return NoMatch;
    const QString f = fold(fileName);
    for(const QString& t : q.terms) if(!f.contains(t)) return NoMatch;
    if(f == q.phrase || (!isDir && fold(stripExtension(fileName)) == q.phrase)) return ExactName;
    const int base = isDir ? int(FolderStarts) : int(FileStarts);
    if(f.startsWith(q.phrase)) return Tier(base);
    if(hasWholeWords(f, q.phrase)) return Tier(base + 1);
    return Tier(base + 2);
}

Tier contentTier(const Query& q, const QString& text, const QString& foldedName) {
    if(q.isEmpty()) return NoMatch;
    bool all = true;
    for(const QString& t : q.terms) if(!text.contains(t) && !foldedName.contains(t)) { all = false; break; }
    if(!all) return NoMatch;
    if(hasWholeWords(text, q.phrase)) return ContentPhrase;
    // every word inside one window: walk the occurrences of the first word (bounded: a very common word stops after 4096 tries)
    bool inText = true;
    for(const QString& t : q.terms) if(!text.contains(t)) { inText = false; break; }
    if(inText) {
        if(q.terms.size() == 1) return ContentAll;   // one word, not as a whole word
        int tries = 0;
        for(qsizetype p = text.indexOf(q.terms.first()); p >= 0 && tries < 4096; p = text.indexOf(q.terms.first(), p + 1), ++tries) {
            const qsizetype from = std::max<qsizetype>(0, p - kNearWindow);
            const QStringView window = QStringView(text).mid(from, std::min<qsizetype>(text.size() - from, 2 * kNearWindow + q.terms.first().size()));
            bool near = true;
            for(int i = 1; i < q.terms.size() && near; ++i) near = window.contains(q.terms.at(i));
            if(near) return ContentNear;
        }
    }
    return ContentAll;
}

quint64 sortKey(Tier tier, int depth, quint64 sequence) {
    const quint64 d = quint64(std::clamp(depth, 0, 255));
    return (quint64(tier) << 60) | (d << 52) | std::min<quint64>(sequence, (quint64(1) << 52) - 1);
}

// ---- extraction ----------------------------------------------------------------------------------------------------------------------
Extractor extractorFor(const QByteArray& fileName) {
    const qsizetype dot = fileName.lastIndexOf('.');
    if(dot <= 0 || dot == fileName.size() - 1) return Extractor::Sniff;   // README, Makefile, ".bashrc"
    const QByteArray ext = fileName.mid(dot + 1).toLower();
    static const QSet<QByteArray> text = {
        "txt", "text", "md", "markdown", "rst", "org", "csv", "tsv", "json", "xml", "html", "htm", "xhtml", "css", "js", "mjs", "ts", "tsx",
        "jsx", "py", "c", "h", "cc", "cpp", "cxx", "hpp", "hh", "java", "kt", "cs", "go", "rs", "rb", "pl", "pm", "php", "sh", "bash", "zsh",
        "fish", "ps1", "bat", "cmd", "lua", "sql", "yaml", "yml", "toml", "ini", "conf", "cfg", "log", "tex", "bib", "srt", "vtt", "sub",
        "svg", "desktop", "properties", "gradle", "cmake", "mk", "diff", "patch", "po", "ts", "qml", "swift", "dart", "scala", "r", "m",
        "vue", "svelte", "nfo", "asc", "eml", "ics", "vcf", "list", "lst", "rtx", "adoc"};
    static const QSet<QByteArray> office = {"docx", "docm", "dotx", "xlsx", "xlsm", "pptx", "pptm", "odt", "ods", "odp", "odg", "ott", "epub"};
    static const QSet<QByteArray> binary = {
        "jpg", "jpeg", "png", "gif", "bmp", "webp", "tif", "tiff", "ico", "heic", "avif", "psd", "xcf", "raw", "cr2", "nef", "mp3", "flac",
        "ogg", "opus", "wav", "m4a", "aac", "wma", "mp4", "mkv", "avi", "mov", "webm", "wmv", "flv", "m4v", "zip", "gz", "bz2", "xz", "zst",
        "7z", "rar", "tar", "tgz", "iso", "img", "dmg", "deb", "rpm", "apk", "appimage", "exe", "dll", "so", "o", "a", "bin", "class", "jar",
        "pyc", "woff", "woff2", "ttf", "otf", "db", "sqlite", "doc", "xls", "ppt", "qcow2", "vdi", "vmdk", "pack", "idx", "lock", "dat"};
    if(text.contains(ext)) return Extractor::Text;
    if(ext == "pdf") return Extractor::Pdf;
    if(ext == "rtf") return Extractor::Rtf;
    if(office.contains(ext)) return Extractor::Office;
    if(binary.contains(ext)) return Extractor::None;
    return Extractor::Sniff;
}

bool looksBinary(const QByteArray& head) {
    if(head.startsWith("\xFF\xFE") || head.startsWith("\xFE\xFF")) return false;   // UTF-16 text has NULs
    return head.contains('\0');
}

namespace {
const char16_t kCp1252[32] = {0x20AC, 0x81, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x8D, 0x17D, 0x8F,
                              0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x9D, 0x17E, 0x178};
QChar cp1252(uchar b) { return b >= 0x80 && b < 0xA0 ? QChar(kCp1252[b - 0x80]) : QChar(char16_t(b)); }
QString fromCp1252(const char* p, qsizetype n) {
    QString s(n, Qt::Uninitialized);
    for(qsizetype i = 0; i < n; ++i) s[i] = cp1252(uchar(p[i]));
    return s;
}
}

QString decodeText(const QByteArray& bytes) {
    if(bytes.startsWith("\xEF\xBB\xBF")) return QString::fromUtf8(bytes.constData() + 3, bytes.size() - 3);
    if(bytes.startsWith("\xFF\xFE")) { QStringDecoder d(QStringDecoder::Utf16LE); return d(bytes.mid(2)); }
    if(bytes.startsWith("\xFE\xFF")) { QStringDecoder d(QStringDecoder::Utf16BE); return d(bytes.mid(2)); }
    QStringDecoder utf8(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
    QString s = utf8(bytes);
    if(!utf8.hasError()) return s;
    // a cut in the middle of a multi-byte sequence at the end of a capped read is still UTF-8
    if(bytes.size() > 4) {
        QStringDecoder again(QStringDecoder::Utf8, QStringDecoder::Flag::Stateless);
        qsizetype cut = bytes.size();
        while(cut > bytes.size() - 4 && (uchar(bytes.at(cut - 1)) & 0xC0) == 0x80) --cut;
        if(cut > 0 && uchar(bytes.at(cut - 1)) >= 0xC0) --cut;
        QString t = again(QByteArrayView(bytes.constData(), cut));
        if(!again.hasError()) return t;
    }
    return fromCp1252(bytes.constData(), bytes.size());
}

QString markupToText(const QByteArray& xml) {
    QString out;
    out.reserve(xml.size() / 3);
    const char* p = xml.constData();
    const qsizetype n = xml.size();
    QByteArray textRun;
    const auto flush = [&] { if(!textRun.isEmpty()) { out += QString::fromUtf8(textRun); textRun.clear(); } };
    for(qsizetype i = 0; i < n; ++i) {
        const char c = p[i];
        if(c == '<') {
            const char* end = static_cast<const char*>(std::memchr(p + i, '>', size_t(n - i)));
            if(!end) break;
            qsizetype j = i + 1;
            if(j < n && p[j] == '/') ++j;
            qsizetype k = j;
            while(k < end - p && p[k] != ' ' && p[k] != '/' && p[k] != '>' && p[k] != '\t' && p[k] != '\n') ++k;
            QByteArray tag(p + j, k - j);
            const qsizetype colon = tag.indexOf(':');
            if(colon >= 0) tag = tag.mid(colon + 1);
            tag = tag.toLower();
            static const QSet<QByteArray> blocks = {"p", "br", "tab", "div", "li", "td", "th", "tr", "h1", "h2", "h3", "h4", "h5", "h6", "si",
                                                    "row", "c", "cell", "title", "s", "line-break", "tc", "h", "list-item", "table-cell", "t"};
            // "t" (a run of xlsx/pptx/docx text) is NOT a separator inside docx (w:t splits words across runs): only for the closing of a cell (si/c)
            if(blocks.contains(tag) && tag != "t") { textRun.append(' '); }
            if((tag == "script" || tag == "style") && p[i + 1] != '/') {   // HTML: their text is code, not words
                const QByteArray close = "</" + tag;
                const qsizetype at = xml.indexOf(close, end - p);
                i = at < 0 ? n : at - 1;
                continue;
            }
            i = end - p;
            continue;
        }
        if(c == '&') {
            const qsizetype semi = xml.indexOf(';', i);
            if(semi > i && semi - i <= 10) {
                const QByteArray ent = xml.mid(i + 1, semi - i - 1);
                uint code = 0;
                if(ent.startsWith("#x") || ent.startsWith("#X")) code = ent.mid(2).toUInt(nullptr, 16);
                else if(ent.startsWith('#')) code = ent.mid(1).toUInt();
                else if(ent == "amp") code = '&';
                else if(ent == "lt") code = '<';
                else if(ent == "gt") code = '>';
                else if(ent == "quot") code = '"';
                else if(ent == "apos") code = '\'';
                else code = ' ';   // nbsp, eacute...: a separator is safer than a wrong letter
                if(code > 0 && code < 0x110000) {
                    flush();
                    out += QString::fromUcs4(reinterpret_cast<const char32_t*>(&code), 1);
                }
                i = semi;
                continue;
            }
        }
        textRun.append(c);
    }
    flush();
    return out;
}

QString rtfToText(const QByteArray& r) {
    QString out;
    std::vector<std::pair<bool, int>> stack;   // (skip, uc) per group
    bool skip = false;
    int uc = 1, pendingSkip = 0;
    const qsizetype n = r.size();
    for(qsizetype i = 0; i < n; ++i) {
        const char c = r.at(i);
        if(c == '{') { stack.push_back({skip, uc}); continue; }
        if(c == '}') { if(!stack.empty()) { skip = stack.back().first; uc = stack.back().second; stack.pop_back(); } continue; }
        if(c == '\\' && i + 1 < n) {
            const char nx = r.at(i + 1);
            if(std::isalpha(uchar(nx))) {
                qsizetype j = i + 1;
                while(j < n && std::isalpha(uchar(r.at(j)))) ++j;
                const QByteArray word = r.mid(i + 1, j - i - 1);
                bool hasParam = false;
                int param = 0;
                qsizetype k = j;
                if(k < n && (r.at(k) == '-' || std::isdigit(uchar(r.at(k))))) {
                    ++k;
                    while(k < n && std::isdigit(uchar(r.at(k)))) ++k;
                    param = r.mid(j, k - j).toInt();
                    hasParam = true;
                }
                if(k < n && r.at(k) == ' ') ++k;
                i = k - 1;
                static const QSet<QByteArray> destinations = {"fonttbl", "colortbl", "stylesheet", "info", "pict", "object", "header", "footer",
                    "headerl", "headerr", "footerl", "footerr", "themedata", "datastore", "xmlnstbl", "listtable", "listoverridetable", "generator",
                    "rsidtbl", "latentstyles", "colorschememapping", "fldinst", "bkmkstart", "bkmkend", "filetbl", "revtbl", "pgdsctbl"};
                if(destinations.contains(word)) skip = true;
                else if(word == "par" || word == "line" || word == "tab" || word == "cell" || word == "row" || word == "sect" || word == "page") {
                    if(!skip) out += QLatin1Char(' ');
                }
                else if(word == "uc" && hasParam) uc = param;
                else if(word == "u" && hasParam) {
                    if(!skip) out += QChar(char16_t(param < 0 ? param + 65536 : param));
                    pendingSkip = uc;
                }
                continue;
            }
            if(nx == '\'' && i + 3 < n) {
                bool ok = false;
                const uint b = r.mid(i + 2, 2).toUInt(&ok, 16);
                i += 3;
                if(pendingSkip > 0) { --pendingSkip; continue; }
                if(ok && !skip) out += cp1252(uchar(b));
                continue;
            }
            if(nx == '*') { skip = true; ++i; continue; }
            ++i;
            if(!skip && (nx == '\\' || nx == '{' || nx == '}')) out += QLatin1Char(nx);
            else if(!skip && nx == '~') out += QLatin1Char(' ');
            continue;
        }
        if(c == '\r' || c == '\n') continue;
        if(pendingSkip > 0) { --pendingSkip; continue; }
        if(!skip) out += cp1252(uchar(c));
    }
    return out;
}

namespace {
QMutex g_pdfMutex;
QString g_pdfProgram;
bool g_pdfResolved = false;
}
QString pdfToTextProgram() {
    QMutexLocker lock(&g_pdfMutex);
    if(!g_pdfResolved) { g_pdfProgram = QStandardPaths::findExecutable(QStringLiteral("pdftotext")); g_pdfResolved = true; }
    return g_pdfProgram;
}
void setPdfToTextProgram(const QString& path) {
    QMutexLocker lock(&g_pdfMutex);
    g_pdfProgram = path;
    g_pdfResolved = true;
}

namespace {
QMutex g_childMutex;   // a cancel never kills a pid that was already reaped (and may be reused)

Extracted runPdfToText(const QByteArray& path, const Limits& limits, const std::atomic<bool>& cancel, std::atomic<int>* childPid) {
    Extracted r;
    const QByteArray program = QFile::encodeName(pdfToTextProgram());
    if(program.isEmpty()) { r.status = Extracted::NoTool; return r; }
    int fds[2];
    if(::pipe2(fds, O_CLOEXEC) != 0) return r;
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    const QByteArray pages = QByteArray::number(limits.pdfMaxPages);
    // argv, no shell; the path is absolute (it never starts with '-')
    const char* argv[] = {program.constData(), "-q", "-l", pages.constData(), "-enc", "UTF-8", path.constData(), "-", nullptr};
    pid_t pid = -1;
    const int err = ::posix_spawn(&pid, program.constData(), &fa, nullptr, const_cast<char* const*>(argv), environ);
    posix_spawn_file_actions_destroy(&fa);
    ::close(fds[1]);
    if(err != 0) { ::close(fds[0]); r.status = Extracted::NoTool; return r; }
    if(childPid) childPid->store(pid);
    QByteArray bytes;
    const qint64 deadline = monotonicNs() + qint64(limits.timeoutMs) * 1000000LL;
    bool killed = false;
    char buf[65536];
    for(;;) {
        if(cancel.load(std::memory_order_relaxed)) { r.status = Extracted::Cancelled; killed = true; break; }
        if(monotonicNs() > deadline) { r.status = Extracted::TimedOut; killed = true; break; }
        pollfd pfd{fds[0], POLLIN, 0};
        const int pr = ::poll(&pfd, 1, 20);   // 20 ms slices: a cancel is seen within them (and cancel() kills the child at once anyway)
        if(pr < 0 && errno != EINTR) break;
        if(pr <= 0) continue;
        const ssize_t got = ::read(fds[0], buf, sizeof buf);
        if(got <= 0) break;   // EOF: the extractor is done
        bytes.append(buf, got);
        if(bytes.size() >= limits.maxTextBytes) { killed = true; r.status = Extracted::Ok; break; }   // enough text: the rest is not read
    }
    ::close(fds[0]);
    {
        QMutexLocker lock(&g_childMutex);
        if(childPid) childPid->store(0);
        if(killed) ::kill(pid, SIGKILL);
    }
    int status = 0;
    while(::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if(r.status == Extracted::Cancelled || r.status == Extracted::TimedOut) return r;
    if(!killed && !(WIFEXITED(status) && WEXITSTATUS(status) == 0) && bytes.isEmpty()) { r.status = Extracted::Failed; return r; }
    r.status = Extracted::Ok;
    r.text = QString::fromUtf8(bytes.left(limits.maxTextBytes));
    return r;
}

Extracted readZip(const QByteArray& path, const QByteArray& ext, const Limits& limits, const std::atomic<bool>& cancel) {
    Extracted r;
    QZipReader zip(QFile::decodeName(path), QIODevice::ReadOnly);
    if(zip.status() != QZipReader::NoError) { r.status = Extracted::Failed; return r; }
    const auto entries = zip.fileInfoList();
    QStringList parts;
    for(const auto& e : entries) {
        if(!e.isFile) continue;
        const QString& n = e.filePath;
        bool want = false;
        if(ext.startsWith("doc") || ext == "dotx") want = n == QLatin1String("word/document.xml") || n == QLatin1String("word/footnotes.xml");
        else if(ext.startsWith("xls")) want = n == QLatin1String("xl/sharedStrings.xml");
        else if(ext.startsWith("ppt")) want = n.startsWith(QLatin1String("ppt/slides/slide")) && n.endsWith(QLatin1String(".xml"));
        else if(ext == "epub") want = n.endsWith(QLatin1String(".xhtml")) || n.endsWith(QLatin1String(".html")) || n.endsWith(QLatin1String(".htm"));
        else want = n == QLatin1String("content.xml");   // OpenDocument
        if(want) parts.append(n);
    }
    if(ext.startsWith("ppt")) std::sort(parts.begin(), parts.end(), [](const QString& a, const QString& b) { return a.size() != b.size() ? a.size() < b.size() : a < b; });
    QString text;
    for(const QString& name : parts) {
        if(cancel.load(std::memory_order_relaxed)) { r.status = Extracted::Cancelled; return r; }
        qint64 size = 0;
        for(const auto& e : entries) if(e.filePath == name) size = e.size;
        if(size > limits.maxZipEntryBytes) continue;   // a part this big (or a lie in the directory) is not inflated
        text += markupToText(zip.fileData(name));
        text += QLatin1Char(' ');
        if(text.size() >= limits.maxTextBytes) { text.truncate(limits.maxTextBytes); break; }
    }
    r.status = parts.isEmpty() ? Extracted::Failed : Extracted::Ok;
    r.text = text;
    return r;
}
}

Extracted extractText(const QByteArray& path, Extractor kind, const Limits& limits, const std::atomic<bool>& cancel, std::atomic<int>* childPid) {
    Extracted r;
    if(kind == Extractor::None) { r.status = Extracted::Binary; return r; }
    // O_NONBLOCK + a regular-file check: a FIFO or a device is never read
    const int fd = ::open(path.constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC | O_NOCTTY);
    if(fd < 0) { r.status = Extracted::Unreadable; return r; }
    struct stat st {};
    if(::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) { ::close(fd); r.status = Extracted::Unreadable; return r; }
    const qint64 size = st.st_size;
    if((kind == Extractor::Pdf && size > limits.maxPdfBytes) || (kind == Extractor::Office && size > limits.maxZipBytes) ||
       (kind == Extractor::Sniff && size > limits.maxSniffFileBytes)) {
        ::close(fd);
        r.status = Extracted::TooBig;
        return r;
    }
    if(kind == Extractor::Pdf || kind == Extractor::Office) {
        char magic[4] = {};
        const bool zip = ::pread(fd, magic, 4, 0) == 4 && std::memcmp(magic, "PK\x03\x04", 4) == 0;
        ::close(fd);
        if(kind == Extractor::Office && !zip) { r.status = Extracted::Failed; return r; }   // not a ZIP (a renamed file): QZipReader is not even opened
        if(kind == Extractor::Pdf) return runPdfToText(path, limits, cancel, childPid);
        const qsizetype slash = path.lastIndexOf('/');
        const QByteArray name = path.mid(slash + 1);
        return readZip(path, name.mid(name.lastIndexOf('.') + 1).toLower(), limits, cancel);
    }
    // plain text / RTF / sniffed: the head of the file, in 256 KiB chunks (a cancel is seen between them)
    QByteArray bytes;
    const qint64 want = std::min<qint64>(size, limits.maxTextBytes);
    bytes.resize(want);
    qint64 got = 0;
    while(got < want) {
        if(cancel.load(std::memory_order_relaxed)) { ::close(fd); r.status = Extracted::Cancelled; return r; }
        const ssize_t n = ::read(fd, bytes.data() + got, size_t(std::min<qint64>(want - got, 256 * 1024)));
        if(n < 0 && errno == EINTR) continue;
        if(n <= 0) break;
        got += n;
    }
    ::close(fd);
    bytes.truncate(got);
    if(looksBinary(bytes.left(8192))) { r.status = Extracted::Binary; return r; }
    r.status = Extracted::Ok;
    if(kind == Extractor::Rtf || bytes.startsWith("{\\rtf")) r.text = rtfToText(bytes);
    else {
        const QByteArray ext = path.mid(path.lastIndexOf('.') + 1).toLower();
        const bool markup = ext == "html" || ext == "htm" || ext == "xhtml" || ext == "xml" || ext == "svg";
        r.text = markup ? markupToText(decodeText(bytes).toUtf8()) : decodeText(bytes);   // tags are not words
    }
    return r;
}

// ---- the text cache ------------------------------------------------------------------------------------------------------------------
namespace TextCache {
namespace {
constexpr char kMagic[8] = {'E', 'Q', 'S', 'T', 'X', 'T', '0', '1'};
struct Header {
    char magic[8];
    quint64 dev, ino;
    qint64 size, mtimeNs;
    quint32 payload;   // bytes of qCompress data that follow
    quint32 reserved;
};
QMutex g_mutex;
qint64 g_tally = -1;   // bytes in the folder (-1 = not counted yet in this process)
QByteArray entryName(const Key& k) { return QByteArray::number(quint64(k.dev), 16) + '-' + QByteArray::number(quint64(k.ino), 16) + ".txz"; }

// opens (creating with 0700 when asked) the cache folder; refuses a symbolic link or a folder that is not the user's
int openDir(const QByteArray& dir, bool create) {
    if(dir.isEmpty()) return -1;
    if(create) {
        QDir().mkpath(QFile::decodeName(dir));
        ::chmod(dir.constData(), 0700);
    }
    const int fd = ::open(dir.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    if(fd < 0) return -1;
    struct stat st {};
    if(::fstat(fd, &st) != 0 || st.st_uid != ::geteuid() || (st.st_mode & 077) != 0) { ::close(fd); return -1; }
    return fd;
}

qint64 countBytes(int dfd) {
    const int fd = ::openat(dfd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR* d = fd >= 0 ? ::fdopendir(fd) : nullptr;
    if(!d) { if(fd >= 0) ::close(fd); return 0; }
    qint64 total = 0;
    while(const dirent* e = ::readdir(d)) {
        struct stat st {};
        if(e->d_name[0] != '.' && ::fstatat(dfd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(st.st_mode)) total += st.st_blocks * 512;
    }
    ::closedir(d);
    return total;
}

// LRU by the modification time of the entry (a hit touches it): the oldest go until the folder is under 90 % of the limit
void evict(int dfd, qint64 maxBytes) {
    const int fd = ::openat(dfd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR* d = fd >= 0 ? ::fdopendir(fd) : nullptr;
    if(!d) { if(fd >= 0) ::close(fd); return; }
    struct Item { qint64 mtime; qint64 bytes; std::string name; };
    std::vector<Item> items;
    qint64 total = 0;
    while(const dirent* e = ::readdir(d)) {
        struct stat st {};
        if(e->d_name[0] == '.' || ::fstatat(dfd, e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0 || !S_ISREG(st.st_mode)) continue;
        items.push_back({qint64(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec, qint64(st.st_blocks) * 512, e->d_name});
        total += qint64(st.st_blocks) * 512;
    }
    ::closedir(d);
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.mtime < b.mtime; });
    for(const Item& it : items) {
        if(total <= maxBytes * 9 / 10) break;
        if(::unlinkat(dfd, it.name.c_str(), 0) == 0) total -= it.bytes;
    }
    g_tally = total;
}
}

bool lookup(const QByteArray& dir, const Key& key, QString* folded) {
    QMutexLocker lock(&g_mutex);
    const int dfd = openDir(dir, false);
    if(dfd < 0) return false;
    const QByteArray name = entryName(key);
    const int fd = ::openat(dfd, name.constData(), O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC);
    bool ok = false;
    if(fd >= 0) {
        struct stat st {};
        Header h {};
        if(::fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size >= qint64(sizeof h) && st.st_size < (512LL << 20) &&
           ::read(fd, &h, sizeof h) == ssize_t(sizeof h) && std::memcmp(h.magic, kMagic, 8) == 0) {
            if(h.dev == key.dev && h.ino == key.ino && h.size == key.size && h.mtimeNs == key.mtimeNs && qint64(h.payload) == st.st_size - qint64(sizeof h)) {
                QByteArray data(qsizetype(h.payload), Qt::Uninitialized);
                qint64 got = 0;
                while(got < h.payload) {
                    const ssize_t n = ::read(fd, data.data() + got, size_t(h.payload - got));
                    if(n <= 0) break;
                    got += n;
                }
                if(got == h.payload) {
                    const QByteArray raw = qUncompress(data);
                    if(!raw.isEmpty() || h.payload == 0) {
                        *folded = QString::fromUtf8(raw);
                        ok = true;
                        ::futimens(fd, nullptr);   // LRU: used now
                    }
                }
            }
        }
        ::close(fd);
        if(!ok) ::unlinkat(dfd, name.constData(), 0);   // stale (the file changed) or damaged: dropped
    }
    ::close(dfd);
    return ok;
}

bool store(const QByteArray& dir, const Key& key, const QString& folded, qint64 maxBytes) {
    QMutexLocker lock(&g_mutex);
    const int dfd = openDir(dir, true);
    if(dfd < 0) return false;
    if(g_tally < 0) g_tally = countBytes(dfd);
    const QByteArray payload = qCompress(folded.toUtf8(), 6);
    Header h {};
    std::memcpy(h.magic, kMagic, 8);
    h.dev = key.dev; h.ino = key.ino; h.size = key.size; h.mtimeNs = key.mtimeNs; h.payload = quint32(payload.size());
    const QByteArray name = entryName(key);
    const QByteArray tmp = ".tmp-" + QByteArray::number(qint64(::getpid())) + '-' + QByteArray::number(qint64(::syscall(SYS_gettid))) + '-' + name;
    const int fd = ::openat(dfd, tmp.constData(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0600);
    bool ok = fd >= 0;
    if(ok) {
        ok = ::write(fd, &h, sizeof h) == ssize_t(sizeof h) && ::write(fd, payload.constData(), size_t(payload.size())) == ssize_t(payload.size());
        ::close(fd);
        ok = ok && ::renameat(dfd, tmp.constData(), dfd, name.constData()) == 0;   // atomic: a reader sees the old entry or the new one
        if(!ok) ::unlinkat(dfd, tmp.constData(), 0);
    }
    if(ok) {
        g_tally += qint64(sizeof h) + payload.size() + 4096;
        if(g_tally > maxBytes) evict(dfd, maxBytes);
    }
    ::close(dfd);
    return ok;
}

qint64 sizeBytes(const QByteArray& dir) {
    QMutexLocker lock(&g_mutex);
    const int dfd = openDir(dir, false);
    if(dfd < 0) return 0;
    const qint64 n = countBytes(dfd);
    ::close(dfd);
    return n;
}

int clear(const QByteArray& dir) {
    QMutexLocker lock(&g_mutex);
    const int dfd = openDir(dir, false);
    if(dfd < 0) return 0;
    const int fd = ::openat(dfd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    DIR* d = fd >= 0 ? ::fdopendir(fd) : nullptr;
    int removed = 0;
    if(d) {
        std::vector<std::string> names;
        while(const dirent* e = ::readdir(d)) {
            struct stat st {};
            const std::string n = e->d_name;
            if(n == "." || n == "..") continue;
            // only our own entries (regular files named like ours), never through a link, never a folder
            const bool ours = (n.size() > 4 && n.compare(n.size() - 4, 4, ".txz") == 0) || n.rfind(".tmp-", 0) == 0;
            if(ours && ::fstatat(dfd, n.c_str(), &st, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(st.st_mode)) names.push_back(n);
        }
        ::closedir(d);
        for(const std::string& n : names) if(::unlinkat(dfd, n.c_str(), 0) == 0) ++removed;
    }
    else if(fd >= 0) ::close(fd);
    ::close(dfd);
    g_tally = 0;
    // Nothing of ours is left: the folder goes too (owner: "disabled + applied = the cache is deleted"). rmdir only removes an EMPTY folder
    // and never follows a link (openDir refused a link above), so someone else's file in it keeps it; the next store creates it again.
    ::rmdir(dir.constData());
    return removed;
}

QByteArray defaultDir() {
    QByteArray base = qgetenv("XDG_CACHE_HOME");
    if(base.isEmpty() || !base.startsWith('/')) base = QFile::encodeName(QDir::homePath()) + "/.cache";
    return base + "/explorerqt/search";
}
} // namespace TextCache

// ---- tree snapshots (memory, this session) -------------------------------------------------------------------------------------------
namespace {
struct SnapEntry { std::string name; bool isDir; };
struct SnapDir { qint64 mtimeNs = 0; quint64 ino = 0; std::vector<SnapEntry> entries; };
using Tree = std::map<std::string, SnapDir>;   // key: path relative to the root ("" = the root itself); parents sort before children
struct Snapshot { QByteArray root; bool hidden; quint64 dev; std::shared_ptr<const Tree> tree; qint64 entries; };
QMutex g_snapMutex;
std::list<Snapshot> g_snaps;   // most recent first
constexpr int kMaxSnapshots = 10;
constexpr qint64 kMaxSnapshotEntries = 600000;   // all snapshots together (~60 bytes each)

std::shared_ptr<const Tree> findSnapshot(const QByteArray& root, bool hidden, quint64 dev) {
    QMutexLocker lock(&g_snapMutex);
    for(auto it = g_snaps.begin(); it != g_snaps.end(); ++it) {
        if(it->root == root && it->hidden == hidden && it->dev == dev) {
            g_snaps.splice(g_snaps.begin(), g_snaps, it);
            return g_snaps.front().tree;
        }
    }
    return nullptr;
}
void keepSnapshot(const QByteArray& root, bool hidden, quint64 dev, std::shared_ptr<const Tree> tree, qint64 entries) {
    QMutexLocker lock(&g_snapMutex);
    for(auto it = g_snaps.begin(); it != g_snaps.end();) it = it->root == root && it->hidden == hidden ? g_snaps.erase(it) : std::next(it);
    g_snaps.push_front({root, hidden, dev, std::move(tree), entries});
    qint64 total = 0;
    int count = 0;
    for(auto it = g_snaps.begin(); it != g_snaps.end();) {
        total += it->entries;
        if(++count > kMaxSnapshots || (count > 1 && total > kMaxSnapshotEntries)) it = g_snaps.erase(it);
        else ++it;
    }
}
}

QList<QByteArray> recentRoots() {
    QMutexLocker lock(&g_snapMutex);
    QList<QByteArray> roots;
    for(const Snapshot& s : g_snaps) roots.append(s.root);
    return roots;
}
void forgetSnapshots() {
    QMutexLocker lock(&g_snapMutex);
    g_snaps.clear();
}

// ---- the job -------------------------------------------------------------------------------------------------------------------------
class Job {
public:
    QByteArray root;
    Query query;
    Options options;
    Decorate decorate;
    Notify notify;
    dev_t rootDev = 0;
    std::atomic<bool> cancelled{false};
    std::atomic<int> childPid{0};
    std::atomic<qint64> cancelAt{0};
    std::atomic<int> alive{0};
    std::atomic<quint64> sequence{0};
    QMutex mutex;
    QWaitCondition wake;   // the content thread waits here for work
    std::vector<Result> results;
    bool notified = false;
    Stats stats;
    QList<long> tids;
    struct Work { std::string path; quint16 depth; Extractor kind; };
    std::deque<Work> queue;
    bool namesDone = false;
    std::unordered_set<std::string> mountPoints;   // below the root, from /proc/self/mountinfo
    std::shared_ptr<const Tree> previous;   // the snapshot this search starts from (nullptr = a fresh walk)
    std::shared_ptr<Tree> next = std::make_shared<Tree>();
    qint64 nextEntries = 0;
    qint64 lastPostNs = 0;

    void post(Result&& r, bool force = false) {
        bool call = false;
        {
            QMutexLocker lock(&mutex);
            if(!r.path.isEmpty()) results.push_back(std::move(r));
            const qint64 now = monotonicNs();
            // the first result at once, then at most every 100 ms (each take() re-arms; the end always notifies)
            if(!notified && (force || lastPostNs == 0 || now - lastPostNs >= 100000000LL || results.size() == 1)) { notified = true; call = true; lastPostNs = now; }
        }
        if(call && notify && !cancelled.load()) notify();
    }
    void flush() { post(Result{}, true); }
    void threadLeft() {
        if(alive.fetch_sub(1) == 1) {
            const qint64 at = cancelAt.load();
            if(at > 0) g_lastCancelLatencyNs.store(monotonicNs() - at);
        }
        g_threads.fetch_sub(1);
    }
};

namespace {
qint64 mtimeNsOf(const struct stat& st) { return qint64(st.st_mtim.tv_sec) * 1000000000LL + st.st_mtim.tv_nsec; }

// one entry seen by the name walk: a match goes out, a file with text goes to the content queue
void consider(Job& job, const std::string& rel, const char* name, bool isDir, int depth) {
    if(job.query.isEmpty()) {   // warming: content only
        if(!isDir && job.options.content) {
            const Extractor k = extractorFor(QByteArray(name));
            if(k == Extractor::Pdf || k == Extractor::Office || k == Extractor::Rtf) {
                QMutexLocker lock(&job.mutex);
                job.queue.push_back({rel, quint16(std::min(depth, 65535)), k});
                ++job.stats.contentQueued;
                job.wake.wakeOne();
            }
        }
        return;
    }
    // ASCII names and ASCII terms: a case-insensitive byte search first (the fold of the name is made only for candidates)
    const size_t len = std::strlen(name);
    bool asciiName = true;
    for(size_t i = 0; i < len; ++i) if(uchar(name[i]) >= 0x80) { asciiName = false; break; }
    bool candidate = true;
    if(asciiName) {
        if(!job.query.asciiTerms) candidate = false;
        else for(const QString& t : job.query.terms) {
            const QByteArray tl = t.toLatin1();
            if(!::strcasestr(name, tl.constData())) { candidate = false; break; }
        }
    }
    Tier tier = NoMatch;
    if(candidate) tier = nameTier(job.query, QString::fromUtf8(name, qsizetype(len)), isDir);
    const QByteArray path = job.root + (rel.empty() ? QByteArray() : QByteArray("/") + QByteArray(rel.data(), qsizetype(rel.size())));
    if(tier != NoMatch) {
        Result r;
        r.path = path;
        r.key = sortKey(tier, depth, job.sequence.fetch_add(1, std::memory_order_relaxed));
        r.isDir = isDir;
        if(job.decorate) r.info = job.decorate(path, isDir);
        job.post(std::move(r));
        return;
    }
    if(isDir || !job.options.content) return;
    const Extractor k = extractorFor(QByteArray(name, qsizetype(len)));
    if(k == Extractor::None) return;
    QMutexLocker lock(&job.mutex);
    job.queue.push_back({rel, quint16(std::min(depth, 65535)), k});
    ++job.stats.contentQueued;
    job.wake.wakeOne();
}

bool hiddenName(const char* n) { return n[0] == '.'; }

// another file system is never entered; a mount point is known from the mount table read at the start, so it is not even opened (opening
// the mount point of a server that stopped answering would block the walk)
bool isMountPoint(const Job& job, const std::string& rel) {
    if(job.mountPoints.empty()) return false;
    const QByteArray path = job.root + '/' + QByteArray(rel.data(), qsizetype(rel.size()));
    return job.mountPoints.count(std::string(path.constData(), size_t(path.size()))) > 0;
}

// reads one folder (opened as `fd`, owned) into the next snapshot; returns its sub-folders
bool readFolder(Job& job, int fd, const std::string& rel, std::vector<SnapEntry>& out, qint64* mtimeNs, quint64* ino) {
    struct stat st {};
    if(::fstat(fd, &st) != 0 || st.st_dev != job.rootDev) { ::close(fd); return false; }
    *mtimeNs = mtimeNsOf(st);
    *ino = quint64(st.st_ino);
    DIR* d = ::fdopendir(fd);
    if(!d) { ::close(fd); return false; }
    int counter = 0;
    while(const dirent* e = ::readdir(d)) {
        if(job.cancelled.load(std::memory_order_relaxed)) { ::closedir(d); return false; }
        const char* name = e->d_name;
        if(name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0))) continue;
        if(!job.options.showHidden && hiddenName(name)) continue;
        bool isDir = e->d_type == DT_DIR;
        if(e->d_type == DT_UNKNOWN) {
            struct stat est {};
            if(::fstatat(::dirfd(d), name, &est, AT_SYMLINK_NOFOLLOW) != 0) continue;
            isDir = S_ISDIR(est.st_mode);
        }
        out.push_back({name, isDir});
        if((++counter & 63) == 0) {
            if(const int us = g_entryDelayUs.load(std::memory_order_relaxed)) ::usleep(useconds_t(us));
        }
    }
    ::closedir(d);
    (void)rel;
    return true;
}

int openRel(Job& job, const std::string& rel) {
    const QByteArray path = rel.empty() ? (job.root.isEmpty() ? QByteArray("/") : job.root) : job.root + '/' + QByteArray(rel.data(), qsizetype(rel.size()));
    return ::open(path.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
}

int depthOf(const std::string& rel) { return rel.empty() ? 1 : int(std::count(rel.begin(), rel.end(), '/')) + 2; }
std::string join(const std::string& rel, const std::string& name) { return rel.empty() ? name : rel + '/' + name; }

// a fresh walk below `rel` (already known to be a folder of the root's file system), depth-first, recording the next snapshot
void walk(Job& job, const std::string& startRel) {
    std::vector<std::string> pending{startRel};
    while(!pending.empty() && !job.cancelled.load(std::memory_order_relaxed)) {
        const std::string rel = std::move(pending.back());
        pending.pop_back();
        const int fd = openRel(job, rel);
        if(fd < 0) { QMutexLocker l(&job.mutex); ++job.stats.unreadable; continue; }
        SnapDir dir;
        if(!readFolder(job, fd, rel, dir.entries, &dir.mtimeNs, &dir.ino)) {
            QMutexLocker l(&job.mutex);
            ++job.stats.otherDevice;
            continue;
        }
        const int depth = depthOf(rel);
        for(const SnapEntry& e : dir.entries) {
            if(job.cancelled.load(std::memory_order_relaxed)) return;
            const std::string child = join(rel, e.name);
            consider(job, child, e.name.c_str(), e.isDir, depth);
            if(e.isDir && !isMountPoint(job, child)) pending.push_back(child);
        }
        {
            QMutexLocker l(&job.mutex);
            job.stats.entries += dir.entries.size();
        }
        job.nextEntries += qint64(dir.entries.size());
        (*job.next)[rel] = std::move(dir);
    }
}

void goneSubtree(Job& job, const Tree& old, const std::string& rel, std::unordered_set<std::string>& removed) {
    // the folder and everything the snapshot had below it
    const QByteArray base = job.root + '/' + QByteArray(rel.data(), qsizetype(rel.size()));
    Result r;
    r.path = base;
    r.gone = true;
    job.post(std::move(r));
    const std::string prefix = rel + '/';
    for(auto it = old.lower_bound(rel); it != old.end() && (it->first == rel || it->first.compare(0, prefix.size(), prefix) == 0); ++it) {
        removed.insert(it->first);
        for(const SnapEntry& e : it->second.entries) {
            Result g;
            g.path = job.root + '/' + QByteArray(join(it->first, e.name).c_str());
            g.gone = true;
            job.post(std::move(g));
        }
    }
}

// a search that starts from a snapshot: every name of the old tree is judged at once (results in the first milliseconds), then every folder
// is checked with one fstat; only the folders whose mtime/inode changed are read again (new names judged, vanished ones reported "gone").
void revalidate(Job& job, const Tree& old) {
    for(const auto& [rel, dir] : old) {
        if(job.cancelled.load(std::memory_order_relaxed)) return;
        const int depth = depthOf(rel);
        for(const SnapEntry& e : dir.entries) consider(job, join(rel, e.name), e.name.c_str(), e.isDir, depth);
        QMutexLocker l(&job.mutex);
        job.stats.entries += dir.entries.size();
    }
    job.flush();
    std::unordered_set<std::string> removed;
    for(const auto& [rel, dir] : old) {
        if(job.cancelled.load(std::memory_order_relaxed)) return;
        if(removed.count(rel)) continue;
        const int fd = openRel(job, rel);
        struct stat st {};
        if(fd < 0 || ::fstat(fd, &st) != 0 || !S_ISDIR(st.st_mode) || st.st_dev != job.rootDev) {
            if(fd >= 0) ::close(fd);
            if(!rel.empty()) goneSubtree(job, old, rel, removed);
            continue;
        }
        if(mtimeNsOf(st) == dir.mtimeNs && quint64(st.st_ino) == dir.ino) {
            ::close(fd);
            (*job.next)[rel] = dir;   // unchanged folder: its names are known
            job.nextEntries += qint64(dir.entries.size());
            continue;
        }
        SnapDir now;
        if(!readFolder(job, fd, rel, now.entries, &now.mtimeNs, &now.ino)) continue;
        std::unordered_map<std::string, bool> before;
        for(const SnapEntry& e : dir.entries) before.emplace(e.name, e.isDir);
        std::unordered_set<std::string> seen;
        const int depth = depthOf(rel);
        for(const SnapEntry& e : now.entries) {
            seen.insert(e.name);
            auto it = before.find(e.name);
            if(it != before.end() && it->second == e.isDir) continue;   // already judged from the snapshot
            const std::string child = join(rel, e.name);
            if(it != before.end() && it->second) goneSubtree(job, old, child, removed);   // was a folder, is a file now
            consider(job, child, e.name.c_str(), e.isDir, depth);
            if(e.isDir && !isMountPoint(job, child)) walk(job, child);   // a new folder: walked as in a fresh search
        }
        for(const SnapEntry& e : dir.entries) {
            if(seen.count(e.name)) continue;
            const std::string child = join(rel, e.name);
            if(e.isDir) goneSubtree(job, old, child, removed);
            else {
                Result g;
                g.path = job.root + '/' + QByteArray(child.c_str());
                g.gone = true;
                job.post(std::move(g));
            }
        }
        job.nextEntries += qint64(now.entries.size());
        (*job.next)[rel] = std::move(now);
    }
}

void* namesMain(void* arg) {
    auto job = *static_cast<std::shared_ptr<Job>*>(arg);
    delete static_cast<std::shared_ptr<Job>*>(arg);
    {
        QMutexLocker l(&job->mutex);
        job->tids.append(long(::syscall(SYS_gettid)));
    }
    explorerLowerThreadPriority(10, ExplorerIoClass::BestEffortLowest);
    if(job->previous) revalidate(*job, *job->previous);
    else walk(*job, std::string());
    if(!job->cancelled.load()) keepSnapshot(job->root, job->options.showHidden, quint64(job->rootDev), job->next, job->nextEntries);
    job->next.reset();
    {
        QMutexLocker l(&job->mutex);
        job->namesDone = true;
        job->stats.namesDone = true;
        job->wake.wakeAll();
    }
    job->flush();
    job->threadLeft();
    return nullptr;
}

void* contentMain(void* arg) {
    auto job = *static_cast<std::shared_ptr<Job>*>(arg);
    delete static_cast<std::shared_ptr<Job>*>(arg);
    {
        QMutexLocker l(&job->mutex);
        job->tids.append(long(::syscall(SYS_gettid)));
    }
    explorerLowerThreadPriority(19, ExplorerIoClass::Idle);
    for(;;) {
        Job::Work w;
        {
            QMutexLocker l(&job->mutex);
            while(job->queue.empty() && !job->namesDone && !job->cancelled.load()) job->wake.wait(&job->mutex);
            if(job->cancelled.load() || job->queue.empty()) break;
            w = std::move(job->queue.front());
            job->queue.pop_front();
        }
        const QByteArray path = job->root + '/' + QByteArray(w.path.c_str());
        struct stat st {};
        if(::lstat(path.constData(), &st) != 0 || !S_ISREG(st.st_mode) || st.st_dev != job->rootDev) continue;
        const TextCache::Key key{quint64(st.st_dev), quint64(st.st_ino), qint64(st.st_size), mtimeNsOf(st)};
        // plain text is read directly (measured: reading it costs less than the cache's read + inflate); extracted text is cached
        const bool cacheable = !job->options.cacheDir.isEmpty() && (w.kind == Extractor::Pdf || w.kind == Extractor::Office || w.kind == Extractor::Rtf);
        QString folded;
        bool have = cacheable && TextCache::lookup(job->options.cacheDir, key, &folded);
        if(have) { QMutexLocker l(&job->mutex); ++job->stats.cacheHits; }
        if(!have) {
            const Extracted ex = extractText(path, w.kind, job->options.limits, job->cancelled, &job->childPid);
            if(ex.status == Extracted::Cancelled) break;
            if(ex.status == Extracted::TimedOut) { QMutexLocker l(&job->mutex); ++job->stats.contentTimedOut; continue; }
            if(ex.status == Extracted::NoTool) { QMutexLocker l(&job->mutex); ++job->stats.pdfWithoutTool; ++job->stats.contentSkipped; continue; }
            if(ex.status != Extracted::Ok) { QMutexLocker l(&job->mutex); ++job->stats.contentSkipped; continue; }
            folded = fold(ex.text);
            {
                QMutexLocker l(&job->mutex);
                ++job->stats.contentRead;
            }
            if(cacheable && !job->cancelled.load()) TextCache::store(job->options.cacheDir, key, folded, job->options.cacheMaxBytes);
        }
        if(job->query.isEmpty()) continue;   // warming: the cache was the point
        const qsizetype slash = w.path.rfind('/') == std::string::npos ? -1 : qsizetype(w.path.rfind('/'));
        const QString foldedName = fold(QString::fromUtf8(w.path.c_str() + slash + 1));
        const Tier tier = contentTier(job->query, folded, foldedName);
        if(tier == NoMatch) continue;
        Result r;
        r.path = path;
        r.key = sortKey(tier, w.depth, job->sequence.fetch_add(1, std::memory_order_relaxed));
        if(job->decorate) r.info = job->decorate(path, false);
        job->post(std::move(r));
    }
    {
        QMutexLocker l(&job->mutex);
        job->stats.contentDone = true;
    }
    job->flush();
    job->threadLeft();
    return nullptr;
}

bool spawn(void* (*fn)(void*), const std::shared_ptr<Job>& job) {
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&attr, 512 * 1024);
    auto* arg = new std::shared_ptr<Job>(job);
    job->alive.fetch_add(1);
    g_threads.fetch_add(1);
    pthread_t th;
    const bool ok = ::pthread_create(&th, &attr, fn, arg) == 0;
    pthread_attr_destroy(&attr);
    if(!ok) { delete arg; job->alive.fetch_sub(1); g_threads.fetch_sub(1); }
    return ok;
}
}

std::shared_ptr<Job> start(const QByteArray& root, const Query& query, const Options& options, Decorate decorate, Notify notify) {
    auto job = std::make_shared<Job>();
    job->root = root;
    while(job->root.size() > 1 && job->root.endsWith('/')) job->root.chop(1);
    job->query = query;
    job->options = options;
    job->decorate = std::move(decorate);
    job->notify = std::move(notify);
    struct stat st {};
    if(root.isEmpty() || ::stat(job->root.constData(), &st) != 0 || !S_ISDIR(st.st_mode)) {
        job->stats.namesDone = job->stats.contentDone = true;
        return job;
    }
    job->rootDev = st.st_dev;
    {
        const int fd = ::open(job->root.constData(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NONBLOCK | O_NOCTTY);
        if(fd >= 0) {
            if(explorerFsKindOfFd(fd) != ExplorerFsKind::Local) job->options.content = false;   // remote/FUSE: names only (also checked by the caller)
            ::close(fd);
        }
        QFile mi(QStringLiteral("/proc/self/mountinfo"));   // kernel memory: never waits on a mount
        if(mi.open(QIODevice::ReadOnly)) {
            const QByteArray prefix = job->root == "/" ? QByteArray("/") : job->root + '/';
            for(const QByteArray& line : mi.readAll().split('\n')) {
                const QList<QByteArray> f = line.split(' ');
                if(f.size() < 5) continue;
                QByteArray mp;
                const QByteArray& raw = f.at(4);
                for(qsizetype i = 0; i < raw.size(); ++i) {
                    if(raw[i] == '\\' && i + 3 < raw.size()) { mp.append(char(raw.mid(i + 1, 3).toInt(nullptr, 8))); i += 3; }
                    else mp.append(raw[i]);
                }
                if(mp.startsWith(prefix) && mp.size() > prefix.size()) job->mountPoints.insert(std::string(mp.constData(), size_t(mp.size())));
            }
        }
    }
    if(job->root == "/") job->root.clear();   // children are "<root>/<name>": "/" would give "//name"
    if(options.useSnapshot) job->previous = findSnapshot(job->root, options.showHidden, quint64(st.st_dev));
    const bool names = spawn(namesMain, job);
    const bool content = spawn(contentMain, job);
    if(!names) { QMutexLocker l(&job->mutex); job->stats.namesDone = true; job->namesDone = true; job->wake.wakeAll(); }
    if(!content) { QMutexLocker l(&job->mutex); job->stats.contentDone = true; }
    return job;
}

std::vector<Result> take(const std::shared_ptr<Job>& job) {
    std::vector<Result> out;
    if(!job) return out;
    QMutexLocker l(&job->mutex);
    out.swap(job->results);
    job->notified = false;
    return out;
}

Stats stats(const std::shared_ptr<Job>& job) {
    if(!job) { Stats s; s.namesDone = s.contentDone = true; return s; }
    QMutexLocker l(&job->mutex);
    Stats s = job->stats;
    s.contentPending = job->queue.size();
    return s;
}

void cancel(const std::shared_ptr<Job>& job) {
    if(!job || job->cancelled.exchange(true)) return;
    job->cancelAt.store(monotonicNs());
    {
        QMutexLocker lock(&g_childMutex);
        if(const int pid = job->childPid.load()) ::kill(pid, SIGKILL);   // the extractor stops now, not at its next output
    }
    QMutexLocker l(&job->mutex);
    job->queue.clear();
    job->wake.wakeAll();
}

#ifdef EXPLORER_TEST_HOOKS
int runningThreadsForTests() { return g_threads.load(); }
qint64 lastCancelLatencyNsForTests() { return g_lastCancelLatencyNs.load(); }
QList<long> threadIdsForTests(const std::shared_ptr<Job>& job) {
    QMutexLocker l(&job->mutex);
    return job->tids;
}
void setEntryDelayUsForTests(int us) { g_entryDelayUs.store(us); }
#endif

} // namespace ExplorerSearch
} // namespace PCManFM
