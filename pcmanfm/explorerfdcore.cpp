// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "explorerfdcore.h"
#include "explorersafetext.h"

// FD-1: the logic core of the common file dialog, QtCore only (no QWidget / QtGui / Application / libfm): docs/fidelity/file-dialog-design.md 3.1
// and docs/fidelity/file-dialog-core.md (every rule: MEASURED on the Windows 11 VM x CHOICE for Linux).
//
// pcmanfm-core is compiled -fno-exceptions: no try/catch, no std::thread (a failed std::thread throws inside libstdc++); the bounded system calls
// run in detached pthreads (section 6.5: nothing on the GUI thread may block on a hung folder).

#include <QRegularExpression>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QUrl>
#include <QWaitCondition>

#include <atomic>
#include <cerrno>
#include <cstring>
#include <memory>

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>

namespace ExplorerFd {

namespace {

// ---------------------------------------------------------------------------------------------------------------------------------------
// messages: the SOURCE language of the dialogs is Portuguese (pt-BR); the texts of the Windows dialog are the MEASURED ones (round2/C-mensagens-salvar).
// One function per text so lupdate sees a literal at every call site (a translate() call of the ExplorerFileDialog context with the sentence).
// ---------------------------------------------------------------------------------------------------------------------------------------
QString msgInvalidName() { return QCoreApplication::translate("ExplorerFileDialog", "O nome do arquivo não é válido."); }
QString msgBadSyntax() {
    return QCoreApplication::translate("ExplorerFileDialog", "A sintaxe do nome do arquivo, do nome do diretório ou do rótulo do volume está incorreta.");
}
QString msgNotFoundFile() {
    return QCoreApplication::translate("ExplorerFileDialog", "Arquivo não encontrado.") + QLatin1Char('\n')
           + QCoreApplication::translate("ExplorerFileDialog", "Verifique o nome do arquivo e tente novamente.");
}
QString msgNotFoundPath() {
    return QCoreApplication::translate("ExplorerFileDialog", "O caminho não existe.") + QLatin1Char('\n')
           + QCoreApplication::translate("ExplorerFileDialog", "Verifique o caminho e tente novamente.");
}
QString msgRemoteUnsupported() {
    return QCoreApplication::translate("ExplorerFileDialog", "Locais de rede ainda não são aceitos neste diálogo.");
}
QString msgCannotVerify() {
    return QCoreApplication::translate("ExplorerFileDialog", "Não foi possível verificar este local a tempo.");
}
QString msgSpecialFile() {
    return QCoreApplication::translate("ExplorerFileDialog", "Este tipo de item (pipe, soquete ou dispositivo) não pode ser escolhido aqui.");
}
QString msgChooseFolder() { return QCoreApplication::translate("ExplorerFileDialog", "Selecione uma pasta, não um arquivo."); }
QString msgNoWildcardForFolder() {
    return QCoreApplication::translate("ExplorerFileDialog", "Curingas não são aceitos ao selecionar uma pasta.");
}
QString msgFullPathNeeded() { return QCoreApplication::translate("ExplorerFileDialog", "Digite o caminho completo."); }
QString msgIsAFolder() { return QCoreApplication::translate("ExplorerFileDialog", "Este nome é de uma pasta."); }
QString msgDanglingLink() {
    return QCoreApplication::translate("ExplorerFileDialog", "Este link aponta para um destino que não existe.");
}
QString msgFolderWithThatName() { return QCoreApplication::translate("ExplorerFileDialog", "Já existe uma pasta com este nome."); }
QString msgTooManyNames() { return QCoreApplication::translate("ExplorerFileDialog", "Há nomes demais."); }
QString msgNothingChosen() { return QCoreApplication::translate("ExplorerFileDialog", "Nada foi escolhido."); }
QString msgCannotReplace() { return QCoreApplication::translate("ExplorerFileDialog", "Este item não pode ser substituído."); }
QString msgNotAFile() { return QCoreApplication::translate("ExplorerFileDialog", "Este item não é um arquivo que possa ser aberto."); }
QString msgChanged() { return QCoreApplication::translate("ExplorerFileDialog", "O arquivo mudou depois da pergunta."); }
QString msgAllFiles() { return QCoreApplication::translate("ExplorerFileDialog", "Todos os arquivos"); }

Environment& mutableEnvironment() {
    static Environment env;
    return env;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// text helpers
// ---------------------------------------------------------------------------------------------------------------------------------------
QString trimSpaces(const QString& s) {   // only U+0020: a tab or a newline is a control character, refused later
    int b = 0, e = s.size();
    while(b < e && s.at(b) == QLatin1Char(' ')) {
        ++b;
    }
    while(e > b && s.at(e - 1) == QLatin1Char(' ')) {
        --e;
    }
    return s.mid(b, e - b);
}

// Hostile characters of a file name (section 6.1): the ONE rule of explorersafetext.cpp (controls, format characters, line / paragraph separators,
// surrogates without a pair; ZWNJ / ZWJ allowed). '/' is NOT looked at here.
bool hasHostileChar(const QString& s) {
    return PCManFM::explorerHasUnsafeText(s);
}

enum class Component { Ok, Invalid, TooLong };

Component checkComponent(const QString& name, int maxBytes) {
    if(name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..")) {
        return Component::Invalid;
    }
    if(name.contains(QLatin1Char('/')) || hasHostileChar(name)) {
        return Component::Invalid;
    }
    if(name.toUtf8().size() > maxBytes) {
        return Component::TooLong;
    }
    return Component::Ok;
}

bool isLetter(QChar c) { return (c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('A') && c <= QLatin1Char('Z')); }
bool isDigit(QChar c) { return c >= QLatin1Char('0') && c <= QLatin1Char('9'); }
bool isSchemeChar(QChar c) { return isLetter(c) || isDigit(c) || c == QLatin1Char('+') || c == QLatin1Char('.') || c == QLatin1Char('-'); }

// "scheme://": a scheme is a letter followed by letters, digits, + . - ; without the two slashes it is just a file name ("a:b", "c:\x")
QString schemeOf(const QString& t) {
    if(t.isEmpty() || !isLetter(t.at(0))) {
        return QString();
    }
    int i = 1;
    while(i < t.size() && isSchemeChar(t.at(i))) {
        ++i;
    }
    if(t.mid(i, 3) == QLatin1String("://")) {
        return t.left(i).toLower();
    }
    return QString();
}

bool isVarStart(QChar c) { return isLetter(c) || c == QLatin1Char('_'); }
bool isVarChar(QChar c) { return isVarStart(c) || isDigit(c); }

bool lookupVar(const QString& name, QString* value) {
    if(name.isEmpty() || !isVarStart(name.at(0))) {
        return false;
    }
    for(const QChar c : name) {
        if(!isVarChar(c)) {
            return false;
        }
    }
    const QByteArray key = name.toUtf8();
    if(!qEnvironmentVariableIsSet(key.constData())) {
        return false;
    }
    *value = qEnvironmentVariable(key.constData());
    return true;
}

// $NAME, ${NAME} and %NAME%; an unset variable stays as typed. Only used when Policy::expandEnvVars is on.
QString expandVariables(const QString& s) {
    QString out;
    const int n = s.size();
    int i = 0;
    while(i < n) {
        const QChar c = s.at(i);
        QString value;
        if(c == QLatin1Char('$') && i + 1 < n) {
            if(s.at(i + 1) == QLatin1Char('{')) {
                const int e = s.indexOf(QLatin1Char('}'), i + 2);
                if(e > 0 && lookupVar(s.mid(i + 2, e - i - 2), &value)) {
                    out += value;
                    i = e + 1;
                    continue;
                }
            }
            else if(isVarStart(s.at(i + 1))) {
                int j = i + 1;
                while(j < n && isVarChar(s.at(j))) {
                    ++j;
                }
                if(lookupVar(s.mid(i + 1, j - i - 1), &value)) {
                    out += value;
                    i = j;
                    continue;
                }
            }
        }
        else if(c == QLatin1Char('%')) {
            const int e = s.indexOf(QLatin1Char('%'), i + 1);
            if(e > i + 1 && lookupVar(s.mid(i + 1, e - i - 1), &value)) {
                out += value;
                i = e + 1;
                continue;
            }
        }
        out += c;
        ++i;
    }
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// glob (name filters): * ? [abc] [a-z] [!a-z] [^a-z]; both sides case folded; no backtracking explosion (one star position is enough)
// ---------------------------------------------------------------------------------------------------------------------------------------
// returns -1 when the class is not closed (the "[" is then a literal), else 1 / 0 for match / no match; *advance = characters of the class
int matchClass(const QString& p, int start, QChar ch, int* advance) {
    int i = start + 1;
    bool negate = false;
    if(i < p.size() && (p.at(i) == QLatin1Char('!') || p.at(i) == QLatin1Char('^'))) {
        negate = true;
        ++i;
    }
    const int first = i;
    bool matched = false;
    for(;; ++i) {
        if(i >= p.size()) {
            return -1;
        }
        if(p.at(i) == QLatin1Char(']') && i > first) {
            break;
        }
        const QChar lo = p.at(i);
        QChar hi = lo;
        if(i + 2 < p.size() && p.at(i + 1) == QLatin1Char('-') && p.at(i + 2) != QLatin1Char(']')) {
            hi = p.at(i + 2);
            i += 2;
        }
        if(ch >= lo && ch <= hi) {
            matched = true;
        }
    }
    *advance = i - start + 1;
    return (matched != negate) ? 1 : 0;
}

bool globMatch(const QString& p, const QString& s) {
    int pi = 0, si = 0, starP = -1, starS = 0;
    const int pn = p.size(), sn = s.size();
    while(si < sn) {
        bool advanced = false;
        if(pi < pn) {
            const QChar c = p.at(pi);
            if(c == QLatin1Char('*')) {
                starP = pi++;
                starS = si;
                continue;
            }
            if(c == QLatin1Char('?')) {
                ++pi;
                ++si;
                advanced = true;
            }
            else if(c == QLatin1Char('[')) {
                int adv = 0;
                const int r = matchClass(p, pi, s.at(si), &adv);
                if(r == 1) {
                    pi += adv;
                    ++si;
                    advanced = true;
                }
                else if(r == -1 && s.at(si) == QLatin1Char('[')) {
                    ++pi;
                    ++si;
                    advanced = true;
                }
            }
            else if(c == s.at(si)) {
                ++pi;
                ++si;
                advanced = true;
            }
        }
        if(advanced) {
            continue;
        }
        if(starP >= 0) {
            pi = starP + 1;
            si = ++starS;
            continue;
        }
        return false;
    }
    while(pi < pn && p.at(pi) == QLatin1Char('*')) {
        ++pi;
    }
    return pi == pn;
}

QStringList splitPatterns(const QString& s) {
    QStringList out;
    QString cur;
    auto flush = [&]() {
        if(!cur.isEmpty()) {
            out << (cur == QLatin1String("*.*") ? QStringLiteral("*") : cur);   // CHOICE: "*.*" is the Windows "all files"
            cur.clear();
        }
    };
    for(const QChar c : s) {
        if(c.isSpace() || c == QLatin1Char(';')) {
            flush();
        }
        else {
            cur += c;
        }
    }
    flush();
    return out;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// the real file system: statx in a detached pthread with a deadline
// ---------------------------------------------------------------------------------------------------------------------------------------
std::atomic<int>& realTimeoutMs() {
    static std::atomic<int> ms{1500};
    return ms;
}
QMutex& hookMutex() {
    static QMutex m;
    return m;
}
std::function<void()>& probeHook() {
    static std::function<void()> h;
    return h;
}

// Workers that have not finished (a hung folder keeps one in uninterruptible sleep): past this many the real Fs answers "inconclusive" at once
// instead of piling up threads (an Enter held down on a dead mount must not exhaust the process).
constexpr int kMaxOutstandingWorkers = 32;
std::atomic<int>& outstandingWorkers() {
    static std::atomic<int> n{0};
    return n;
}

template <class R>
struct Shared {
    QMutex mutex;
    QWaitCondition cond;
    bool done = false;
    R value;
};

template <class R>
struct WorkerArgs {
    std::shared_ptr<Shared<R>> shared;
    std::function<R()> work;
    std::function<void()> hook;
};

template <class R>
void* workerMain(void* raw) {
    std::unique_ptr<WorkerArgs<R>> args(static_cast<WorkerArgs<R>*>(raw));
    if(args->hook) {
        args->hook();
    }
    R result = args->work();
    {
        QMutexLocker lock(&args->shared->mutex);
        args->shared->value = std::move(result);
        args->shared->done = true;
        args->shared->cond.wakeAll();
    }
    outstandingWorkers().fetch_sub(1);
    return nullptr;
}

// Runs `work` in a detached thread and waits at most `timeoutMs`; false = deadline passed (the worker is left to finish alone, it only touches the
// shared state it co-owns) or no thread could be created. Never runs `work` on the caller's thread.
template <class R>
bool runBounded(std::function<R()> work, int timeoutMs, R* out) {
    if(outstandingWorkers().fetch_add(1) >= kMaxOutstandingWorkers) {
        outstandingWorkers().fetch_sub(1);
        return false;
    }
    auto shared = std::make_shared<Shared<R>>();
    auto* args = new WorkerArgs<R>{shared, std::move(work), std::function<void()>()};
    {
        QMutexLocker lock(&hookMutex());
        args->hook = probeHook();
    }
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&attr, 512 * 1024);
    pthread_t tid;
    const int rc = pthread_create(&tid, &attr, &workerMain<R>, args);
    pthread_attr_destroy(&attr);
    if(rc != 0) {
        delete args;
        outstandingWorkers().fetch_sub(1);
        return false;
    }
    QMutexLocker lock(&shared->mutex);
    QDeadlineTimer deadline(timeoutMs);
    while(!shared->done) {
        if(!shared->cond.wait(&shared->mutex, deadline)) {
            break;
        }
    }
    if(!shared->done) {
        return false;
    }
    *out = std::move(shared->value);
    return true;
}

FileType typeOfMode(mode_t m) {
    switch(m & S_IFMT) {
    case S_IFREG: return FileType::Regular;
    case S_IFDIR: return FileType::Directory;
    case S_IFLNK: return FileType::Symlink;
    case S_IFIFO: return FileType::Fifo;
    case S_IFSOCK: return FileType::Socket;
    case S_IFCHR: return FileType::CharDevice;
    case S_IFBLK: return FileType::BlockDevice;
    default: return FileType::Other;
    }
}

// errno that means "the answer is: it is not there" (as opposed to "I could not find out")
bool errnoMeansAbsent(int e) {
    return e == ENOENT || e == ENOTDIR || e == EACCES || e == ELOOP || e == ENAMETOOLONG || e == EPERM || e == EINVAL;
}

FileFacts statxFacts(const QByteArray& path, bool follow) {
    FileFacts f;
    struct statx sx;
    std::memset(&sx, 0, sizeof(sx));
    const int flags = AT_STATX_SYNC_AS_STAT | (follow ? 0 : AT_SYMLINK_NOFOLLOW);
    if(::statx(AT_FDCWD, path.constData(), flags, STATX_TYPE | STATX_MODE | STATX_INO | STATX_MTIME | STATX_SIZE, &sx) != 0) {
        const int e = errno;
        f.exists = false;
        f.error = QString::fromLocal8Bit(std::strerror(e));
        f.inconclusive = !errnoMeansAbsent(e);
        return f;
    }
    f.exists = true;
    f.type = typeOfMode(sx.stx_mode);
    f.dev = (quint64(sx.stx_dev_major) << 32) | quint64(sx.stx_dev_minor);
    f.ino = sx.stx_ino;
    f.mtimeNs = qint64(sx.stx_mtime.tv_sec) * 1000000000LL + qint64(sx.stx_mtime.tv_nsec);
    f.size = qint64(sx.stx_size);
    if(f.type != FileType::Symlink) {
        f.readable = ::access(path.constData(), R_OK) == 0;
        f.writable = ::access(path.constData(), W_OK) == 0;
    }
    return f;
}

FileFacts realLstat(const QByteArray& path) {
    FileFacts f = statxFacts(path, false);
    if(f.exists && f.type == FileType::Symlink) {
        const FileFacts t = statxFacts(path, true);
        if(t.exists) {
            f.targetType = t.type;
            f.symlinkToDirectory = t.type == FileType::Directory;
        }
        else if(t.inconclusive) {
            f.inconclusive = true;
            f.error = t.error;
        }
        else {
            f.danglingLink = true;
        }
    }
    return f;
}

bool isRemote(const QString& path) {
    const auto& fn = environment().isRemoteMount;
    return fn && fn(path);
}

FileFacts remoteFacts(const QString& why) {
    FileFacts f;
    f.inconclusive = true;
    f.error = why;
    return f;
}

}  // namespace

void setEnvironment(const Environment& env) { mutableEnvironment() = env; }
const Environment& environment() { return mutableEnvironment(); }

namespace {
std::function<bool()>& thumbnailsProvider() {
    static std::function<bool()> provider;
    return provider;
}
}  // namespace
void setThumbnailsProvider(std::function<bool()> showThumbnails) { thumbnailsProvider() = std::move(showThumbnails); }
bool thumbnailsEnabled() { return thumbnailsProvider() && thumbnailsProvider()(); }

void setRealFsTimeoutMs(int ms) { realTimeoutMs() = ms > 0 ? ms : 1500; }
void setRealFsProbeHookForTesting(std::function<void()> hook) {
    QMutexLocker lock(&hookMutex());
    probeHook() = std::move(hook);
}

bool sameIdentity(const FileFacts& a, const FileFacts& b) {
    if(a.inconclusive || b.inconclusive) {
        return false;
    }
    if(a.exists != b.exists) {
        return false;
    }
    if(!a.exists) {
        return true;
    }
    return a.dev == b.dev && a.ino == b.ino && a.mtimeNs == b.mtimeNs && a.type == b.type;
}

Fs::~Fs() = default;

FileFacts Fs::lstat(const QString& path) const {
    if(path.isEmpty() || path.contains(QChar(0))) {
        FileFacts f;
        f.error = QStringLiteral("invalid path");
        return f;
    }
    if(isRemote(path)) {
        return remoteFacts(QStringLiteral("remote"));
    }
    const QByteArray raw = QFile::encodeName(path);
    FileFacts out;
    if(!runBounded<FileFacts>([raw]() { return realLstat(raw); }, realTimeoutMs(), &out)) {
        return remoteFacts(QStringLiteral("timeout"));
    }
    return out;
}

FileFacts Fs::stat(const QString& path) const {
    if(path.isEmpty() || path.contains(QChar(0))) {
        FileFacts f;
        f.error = QStringLiteral("invalid path");
        return f;
    }
    if(isRemote(path)) {
        return remoteFacts(QStringLiteral("remote"));
    }
    const QByteArray raw = QFile::encodeName(path);
    FileFacts out;
    if(!runBounded<FileFacts>([raw]() { return statxFacts(raw, true); }, realTimeoutMs(), &out)) {
        return remoteFacts(QStringLiteral("timeout"));
    }
    return out;
}

Listing Fs::list(const QString& dir, int limit) const {
    Listing l;
    if(dir.isEmpty() || dir.contains(QChar(0))) {
        return l;
    }
    if(isRemote(dir)) {
        l.remote = true;
        return l;
    }
    const QByteArray raw = QFile::encodeName(dir);
    Listing out;
    if(!runBounded<Listing>(
           [raw, limit]() {
               Listing r;
               DIR* d = ::opendir(raw.constData());
               if(!d) {
                   return r;
               }
               for(;;) {
                   const struct dirent* e = ::readdir(d);
                   if(!e) {
                       break;
                   }
                   const char* name = e->d_name;
                   if(std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0) {
                       continue;
                   }
                   if(limit >= 0 && r.names.size() >= limit) {
                       r.truncated = true;
                       break;
                   }
                   r.names << QFile::decodeName(QByteArray(name));
               }
               ::closedir(d);
               return r;
           },
           realTimeoutMs(), &out)) {
        l.timedOut = true;
        return l;
    }
    return out;
}

const Fs& Fs::real() {
    static const Fs fs;
    return fs;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// filters
// ---------------------------------------------------------------------------------------------------------------------------------------
// GTK (and so browsers through the portal) turns `*.svg` into the case-insensitive glob `*.[sS][vV][gG]`. Shown as typed, that is noise:
// every class of exactly the two cases of one letter is shown as the lower-case letter. Any other class (`[ch]`, `[a-z]`, `[!x]`) stays.
static QString readablePattern(const QString& pattern) {
    if(!pattern.contains(QLatin1Char('['))) return pattern;
    QString out;
    out.reserve(pattern.size());
    for(qsizetype i = 0; i < pattern.size(); ++i) {
        if(pattern.at(i) == QLatin1Char('[') && i + 3 < pattern.size() && pattern.at(i + 3) == QLatin1Char(']')) {
            const QChar a = pattern.at(i + 1), b = pattern.at(i + 2);
            if(a != b && a.isLetter() && b.isLetter() && a.toLower() == b.toLower() && a.toUpper() == b.toUpper()) {
                out += a.toLower();
                i += 3;
                continue;
            }
        }
        out += pattern.at(i);
    }
    return out;
}

// What the Type combo shows. The label the caller gave is never changed (selectedNameFilter returns it, the portal maps it back to the
// app's own filter); only its readable form is shown: case-variant classes in lower case, and no "(details)" that repeat the name
// (`*.svg (*.[sS][vV][gG])` -> `*.svg`). Labels that need neither keep the caller's exact text.
static QString filterDisplay(const QString& label, const QString& text, const QString& inner, bool hasParens, bool hideDetails) {
    if(!hasParens || text.isEmpty()) {
        return hasParens ? label : readablePattern(label);   // the label is the patterns themselves
    }
    if(hideDetails) return text;
    const QString details = readablePattern(inner.trimmed());
    QStringList nameWords;
    for(const QString& w : text.split(QRegularExpression(QStringLiteral("[\\s;,]+")), Qt::SkipEmptyParts)) nameWords << w.toCaseFolded();
    const QStringList shown = splitPatterns(details);
    bool repeated = !shown.isEmpty();
    for(const QString& p : shown) {
        if(!nameWords.contains(p.toCaseFolded())) {
            repeated = false;
            break;
        }
    }
    if(repeated) return text;
    if(details == inner.trimmed()) return label;
    return text + QStringLiteral(" (") + details + QLatin1Char(')');
}

QList<NameFilter> parseNameFilters(const QStringList& filters, bool hideDetails) {
    QList<NameFilter> out;
    for(const QString& entry : filters) {
        const QStringList pieces = entry.split(QStringLiteral(";;"));
        for(const QString& piece : pieces) {
            const QString t = piece.trimmed();
            if(t.isEmpty()) {
                continue;
            }
            NameFilter f;
            f.label = t;
            QString inner = t;
            QString text;
            bool hasParens = false;
            if(t.endsWith(QLatin1Char(')'))) {
                const int open = t.lastIndexOf(QLatin1Char('('));
                if(open >= 0) {
                    hasParens = true;
                    inner = t.mid(open + 1, t.size() - open - 2);
                    text = t.left(open).trimmed();
                }
            }
            f.patterns = splitPatterns(inner);
            if(f.patterns.isEmpty()) {
                f.patterns << QStringLiteral("*");
            }
            f.display = filterDisplay(t, text, inner, hasParens, hideDetails);
            out << f;
        }
    }
    if(out.isEmpty()) {
        NameFilter f;
        f.display = msgAllFiles();
        f.label = f.display + QStringLiteral(" (*)");
        f.patterns << QStringLiteral("*");
        out << f;
    }
    return out;
}

bool matches(const NameFilter& filter, const QString& fileName) {
    const QString name = fileName.mid(fileName.lastIndexOf(QLatin1Char('/')) + 1).toCaseFolded();
    if(name.isEmpty()) {
        return false;
    }
    for(const QString& pattern : filter.patterns) {
        if(pattern.isEmpty() || pattern.contains(QLatin1Char('/'))) {
            continue;
        }
        if(globMatch(pattern.toCaseFolded(), name)) {
            return true;
        }
    }
    return false;
}

NameFilter filterFromWildcard(const QString& pattern) {
    NameFilter f;
    f.label = pattern;
    f.display = pattern;
    f.patterns << pattern;
    return f;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// typed names
// ---------------------------------------------------------------------------------------------------------------------------------------
QStringList splitTypedNames(const QString& text, bool* ok) {
    constexpr int kMaxNames = 10000;
    if(ok) {
        *ok = true;
    }
    QStringList out;
    const QString t = trimSpaces(text);
    if(t.isEmpty()) {
        return out;
    }
    auto fail = [&]() {
        if(ok) {
            *ok = false;
        }
        return QStringList();
    };
    if(!t.contains(QLatin1Char('"'))) {
        out << t;   // one name, spaces included
        return out;
    }
    const int n = t.size();
    int i = 0;
    while(i < n) {
        while(i < n && t.at(i) == QLatin1Char(' ')) {
            ++i;
        }
        if(i >= n) {
            break;
        }
        if(t.at(i) != QLatin1Char('"')) {
            return fail();   // with quotes present every name must be quoted
        }
        ++i;
        QString cur;
        bool closed = false;
        while(i < n) {
            if(t.at(i) == QLatin1Char('"')) {
                if(i + 1 < n && t.at(i + 1) == QLatin1Char('"')) {
                    cur += QLatin1Char('"');   // a doubled quote is a quote
                    i += 2;
                    continue;
                }
                closed = true;
                ++i;
                break;
            }
            cur += t.at(i++);
        }
        if(!closed || (i < n && t.at(i) != QLatin1Char(' '))) {
            return fail();
        }
        if(!cur.isEmpty()) {
            out << cur;
            if(out.size() > kMaxNames) {
                return fail();
            }
        }
    }
    return out;
}

namespace {
QString quoted(const QString& name) {
    QString q = name;
    q.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    return QLatin1Char('"') + q + QLatin1Char('"');
}
}  // namespace

QString joinTypedNames(const QStringList& names) {
    QStringList real;
    for(const QString& n : names) {
        if(!n.isEmpty()) {
            real << n;
        }
    }
    if(real.isEmpty()) {
        return QString();
    }
    if(real.size() == 1) {
        const QString& n = real.first();
        const bool plain = !n.contains(QLatin1Char('"')) && !n.startsWith(QLatin1Char(' ')) && !n.endsWith(QLatin1Char(' '));
        return plain ? n : quoted(n);
    }
    QStringList parts;
    for(const QString& n : real) {
        parts << quoted(n);
    }
    return parts.join(QLatin1Char(' '));
}

QString selectionFieldText(const QStringList& selectionInListOrder, int focusIndex) {
    if(selectionInListOrder.isEmpty()) {
        return QString();
    }
    QStringList ordered;
    if(focusIndex >= 0 && focusIndex < selectionInListOrder.size()) {
        ordered << selectionInListOrder.at(focusIndex);   // MEASURED: the field starts with the item that has the focus
        for(int i = 0; i < selectionInListOrder.size(); ++i) {
            if(i != focusIndex) {
                ordered << selectionInListOrder.at(i);
            }
        }
    }
    else {
        ordered = selectionInListOrder;
    }
    return joinTypedNames(ordered);
}

QStringList typedNamesForMode(const QString& text, FileMode mode) {
    const QString t = trimSpaces(text);
    if(t.isEmpty()) {
        return QStringList();
    }
    bool ok = false;
    const QStringList names = splitTypedNames(t, &ok);
    if(mode == FileMode::ExistingFiles) {
        return ok ? names : QStringList({t});
    }
    if(ok && names.size() <= 1) {
        return names;
    }
    return QStringList({t});   // MEASURED: without multi-selection `"a.txt" "b.txt"` is ONE name
}

bool validComponent(const QString& name, QString* why) {
    if(why) {
        why->clear();
    }
    const Component c = checkComponent(name, 255);
    if(c == Component::Ok) {
        return true;
    }
    if(why) {
        *why = c == Component::TooLong ? msgBadSyntax() : msgInvalidName();
    }
    return false;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// default suffix
// ---------------------------------------------------------------------------------------------------------------------------------------
QString withDefaultSuffix(const QString& name, const QString& defaultSuffix, const NameFilter* current) {
    Q_UNUSED(current);   // INCERTO: the measurement did not show any effect of the selected filter on the extension
    QString suffix = defaultSuffix;
    if(suffix.startsWith(QLatin1Char('.'))) {
        suffix.remove(0, 1);
    }
    if(suffix.isEmpty() || suffix.contains(QLatin1Char('/')) || hasHostileChar(suffix)) {
        return name;
    }
    if(name.isEmpty() || name.endsWith(QLatin1Char('/'))) {
        return name;
    }
    const QString last = name.mid(name.lastIndexOf(QLatin1Char('/')) + 1);
    if(last == QLatin1String(".") || last == QLatin1String("..")) {
        return name;
    }
    const int dot = last.lastIndexOf(QLatin1Char('.'));
    const bool hasExtension = dot >= 0 && dot < last.size() - 1;   // MEASURED: `...` has none, `con.txt` has one
    if(hasExtension) {
        return name;
    }
    return name + QLatin1Char('.') + suffix;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// resolveTyped
// ---------------------------------------------------------------------------------------------------------------------------------------
namespace {

Resolved make(Typed kind, const QString& path = QString(), const QString& reason = QString(), const QString& filter = QString()) {
    Resolved r;
    r.kind = kind;
    r.path = path;
    r.reason = reason;
    r.filterToApply = filter;
    return r;
}

Resolved cannotVerify() { return make(Typed::Remote, QString(), msgCannotVerify()); }

// what a path IS once its last link is followed (for the decision only: the returned path is never resolved)
struct Effective {
    bool inconclusive = false;
    bool exists = false;
    bool dangling = false;
    FileType type = FileType::None;
};

Effective effectiveOf(const FileFacts& lf, const QString& path, const Fs& fs) {
    Effective e;
    if(lf.inconclusive) {
        e.inconclusive = true;
        return e;
    }
    if(!lf.exists) {
        return e;
    }
    e.exists = true;
    if(lf.type != FileType::Symlink) {
        e.type = lf.type;
        return e;
    }
    if(lf.danglingLink) {
        e.dangling = true;
        return e;
    }
    if(lf.targetType != FileType::None) {
        e.type = lf.targetType;
        return e;
    }
    if(lf.symlinkToDirectory) {
        e.type = FileType::Directory;
        return e;
    }
    const FileFacts tf = fs.stat(path);   // an Fs that did not say where the link goes
    if(tf.inconclusive) {
        e.inconclusive = true;
    }
    else if(!tf.exists) {
        e.dangling = true;
    }
    else {
        e.type = tf.type;
    }
    return e;
}

bool isSpecial(FileType t) {
    return t == FileType::Fifo || t == FileType::Socket || t == FileType::CharDevice || t == FileType::BlockDevice || t == FileType::Other;
}

QString parentOf(const QString& clean) {
    const int slash = clean.lastIndexOf(QLatin1Char('/'));
    return slash <= 0 ? QStringLiteral("/") : clean.left(slash);
}

// Lexical normalisation of an ABSOLUTE path: "//", "." and ".." are resolved on the text (".." above the root stays at the root); no link is followed.
QString normalizeAbsolute(const QString& path) {
    QStringList stack;
    for(const QString& part : path.split(QLatin1Char('/'), Qt::SkipEmptyParts)) {
        if(part == QLatin1String(".")) {
            continue;
        }
        if(part == QLatin1String("..")) {
            if(!stack.isEmpty()) {
                stack.removeLast();
            }
            continue;
        }
        stack << part;
    }
    return QLatin1Char('/') + stack.join(QLatin1Char('/'));
}

bool hasWild(const QString& s) { return s.contains(QLatin1Char('*')) || s.contains(QLatin1Char('?')); }

}  // namespace

Resolved resolveTyped(const QString& typed, const QString& currentDir, FileMode mode, AcceptMode accept, const Fs& fs, const Policy& policy) {
    QString t = trimSpaces(typed);
    if(t.isEmpty()) {
        return make(Typed::Empty);
    }
    if(hasHostileChar(t)) {
        return make(Typed::InvalidName, QString(), msgInvalidName());
    }

    // ---- remote / URL: never probed (section 6.5, 6.8) -------------------------------------------------------------------------------
    if(t.startsWith(QLatin1String("//")) && !t.startsWith(QLatin1String("///"))) {
        return make(Typed::Remote, QString(), msgRemoteUnsupported());   // a UNC-like //host/share
    }
    const QString scheme = schemeOf(t);
    if(!scheme.isEmpty()) {
        if(scheme != QLatin1String("file")) {
            return make(Typed::Remote, QString(), msgRemoteUnsupported());
        }
        const QUrl url(t, QUrl::TolerantMode);
        if(!url.isValid() || url.hasQuery() || url.hasFragment()) {
            return make(Typed::InvalidName, QString(), msgInvalidName());
        }
        const QString host = url.host();
        if(!host.isEmpty() && host.compare(QLatin1String("localhost"), Qt::CaseInsensitive) != 0) {
            return make(Typed::Remote, QString(), msgRemoteUnsupported());   // file://other/x: not an implicit network access
        }
        t = url.path(QUrl::FullyDecoded);
        if(t.isEmpty() || hasHostileChar(t)) {
            return make(Typed::InvalidName, QString(), msgInvalidName());
        }
    }
    else {
        // ---- expansion: only what the Policy allows --------------------------------------------------------------------------------
        if(policy.expandTilde && (t == QLatin1String("~") || t.startsWith(QLatin1String("~/")))) {
            QString home = environment().homeDir;
            if(home.isEmpty()) {
                home = QDir::homePath();
            }
            if(!home.isEmpty()) {
                t = home + t.mid(1);
            }
        }
        if(policy.expandEnvVars) {
            t = expandVariables(t);
            if(hasHostileChar(t)) {
                return make(Typed::InvalidName, QString(), msgInvalidName());
            }
            if(t.isEmpty()) {
                return make(Typed::Empty);
            }
        }
    }
    if(t.toUtf8().size() > policy.maxPathBytes) {
        return make(Typed::TooLong, QString(), msgBadSyntax());
    }

    // ---- absolute, lexically normalised (the last component is NOT resolved) -------------------------------------------------------------
    const bool endsWithSlash = t.endsWith(QLatin1Char('/')) && t.size() > 1;
    QString absolute;
    if(t.startsWith(QLatin1Char('/'))) {
        absolute = t;
    }
    else {
        if(!policy.allowRelative || currentDir.isEmpty() || !currentDir.startsWith(QLatin1Char('/'))) {
            return make(Typed::NotAllowedHere, QString(), msgFullPathNeeded());
        }
        absolute = currentDir + QLatin1Char('/') + t;
    }
    const QString clean = normalizeAbsolute(absolute);
    if(clean.toUtf8().size() > policy.maxPathBytes) {
        return make(Typed::TooLong, QString(), msgBadSyntax());
    }

    // ---- components: length of each one, the last one fully; wildcards ---------------------------------------------------------------------
    const QStringList parts = clean.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    const QString last = parts.isEmpty() ? QString() : parts.last();
    for(const QString& part : parts) {
        if(part.toUtf8().size() > policy.maxNameBytes) {
            return make(Typed::TooLong, QString(), msgBadSyntax());
        }
    }
    bool isWildcard = false;
    if(policy.allowWildcards) {
        for(int i = 0; i + 1 < parts.size(); ++i) {
            if(hasWild(parts.at(i))) {
                return make(Typed::InvalidName, QString(), msgInvalidName());   // a wildcard in a FOLDER part
            }
        }
        isWildcard = !endsWithSlash && hasWild(last);
    }
    if(!last.isEmpty() && !isWildcard) {
        const Component c = checkComponent(last, policy.maxNameBytes);
        if(c == Component::TooLong) {
            return make(Typed::TooLong, QString(), msgBadSyntax());
        }
        if(c == Component::Invalid) {
            return make(Typed::InvalidName, QString(), msgInvalidName());
        }
    }

    if(isWildcard) {
        if(mode == FileMode::Directory) {
            return make(Typed::NotAllowedHere, QString(), msgNoWildcardForFolder());
        }
        const QString dir = parentOf(clean);
        if(isRemote(dir)) {
            return make(Typed::Remote, QString(), msgRemoteUnsupported());
        }
        const FileFacts df = fs.stat(dir);
        if(df.inconclusive) {
            return cannotVerify();
        }
        if(!df.exists || df.type != FileType::Directory) {
            return make(Typed::MissingFolder, dir, msgNotFoundPath());
        }
        return make(Typed::Wildcard, dir, QString(), last);
    }

    if(isRemote(clean)) {
        return make(Typed::Remote, QString(), msgRemoteUnsupported());
    }

    // ---- the file system (bounded: the real Fs never blocks) -------------------------------------------------------------------------------
    const FileFacts lf = fs.lstat(clean);
    const Effective eff = effectiveOf(lf, clean, fs);
    if(eff.inconclusive) {
        return cannotVerify();
    }
    const bool wantsExisting = mode == FileMode::ExistingFile || mode == FileMode::ExistingFiles;
    if(eff.exists) {
        if(eff.dangling) {
            if(accept == AcceptMode::AcceptSave) {
                return make(Typed::NotAllowedHere, clean, msgDanglingLink());   // writing through it would create the target elsewhere
            }
            return make(Typed::MissingFile, clean, msgNotFoundFile());
        }
        if(eff.type == FileType::Directory) {
            if(mode != FileMode::Directory && accept == AcceptMode::AcceptOpen && !policy.folderTypedInOpenNavigates) {
                return make(Typed::NotAllowedHere, clean, msgIsAFolder());
            }
            return make(Typed::ExistingFolder, clean);
        }
        if(isSpecial(eff.type)) {
            return make(Typed::NotAllowedHere, clean, msgSpecialFile());
        }
        if(mode == FileMode::Directory) {
            return make(Typed::NotAllowedHere, clean, msgChooseFolder());
        }
        if(endsWithSlash) {
            return make(Typed::MissingFolder, clean, msgNotFoundPath());
        }
        return make(Typed::File, clean);
    }
    // it does not exist: is it the folder that is missing, or only the file?
    const FileFacts pf = fs.stat(parentOf(clean));
    if(pf.inconclusive) {
        return cannotVerify();
    }
    if(!pf.exists || pf.type != FileType::Directory || mode == FileMode::Directory || endsWithSlash) {
        return make(Typed::MissingFolder, clean, msgNotFoundPath());
    }
    if(accept == AcceptMode::AcceptOpen && wantsExisting && policy.missingFileInOpenIsAnError) {
        return make(Typed::MissingFile, clean, msgNotFoundFile());
    }
    return make(Typed::File, clean);
}

QList<Resolved> resolveTypedList(const QStringList& names, const QString& currentDir, FileMode mode, AcceptMode accept, const Fs& fs, const Policy& policy) {
    QList<Resolved> out;
    if(names.size() > policy.maxTypedNames) {
        out << make(Typed::TooLong, QString(), msgTooManyNames());
        return out;
    }
    for(const QString& n : names) {
        out << resolveTyped(n, currentDir, mode, accept, fs, policy);
    }
    return out;
}

Resolved resolveTypedWithSuffix(const QString& typed, const QString& currentDir, FileMode mode, AcceptMode accept, const QString& defaultSuffix, const NameFilter* current,
                                const Fs& fs, const Policy& policy) {
    const Resolved first = resolveTyped(typed, currentDir, mode, accept, fs, policy);
    if(accept != AcceptMode::AcceptSave || first.kind != Typed::File) {
        return first;   // a folder navigates, a wildcard filters, an error stays an error: only a FILE name gets the suffix
    }
    const QString name = trimSpaces(typed);
    const QString suffixed = withDefaultSuffix(name, defaultSuffix, current);
    if(suffixed == name) {
        return first;
    }
    const Resolved second = resolveTyped(suffixed, currentDir, mode, accept, fs, policy);
    if(second.kind == Typed::ExistingFolder) {
        return make(Typed::NotAllowedHere, second.path, msgFolderWithThatName());
    }
    return second;
}

// ---------------------------------------------------------------------------------------------------------------------------------------
// overwrite + commit
// ---------------------------------------------------------------------------------------------------------------------------------------
Overwrite overwritePolicy(const FileFacts& f, bool confirmEnabled) {
    if(f.inconclusive) {
        return Overwrite::Refuse;   // nothing was decided: never "go ahead"
    }
    if(!f.exists) {
        return Overwrite::No;
    }
    const Overwrite replaceable = confirmEnabled ? Overwrite::AskUser : Overwrite::No;
    switch(f.type) {
    case FileType::Regular:
        return replaceable;   // MEASURED: a read-only file asks the same question
    case FileType::Symlink:
        if(f.danglingLink || f.symlinkToDirectory) {
            return Overwrite::Refuse;
        }
        if(f.targetType == FileType::None || f.targetType == FileType::Regular) {
            return replaceable;
        }
        return Overwrite::Refuse;
    default:
        return Overwrite::Refuse;   // folder, FIFO, socket, device
    }
}

Result commit(const QStringList& finalPaths, const QList<Confirmation>& confirmed, FileMode mode, AcceptMode accept, bool confirmOverwrite, const Fs& fs) {
    Result r;
    r.status = Result::Status::Error;
    if(finalPaths.isEmpty()) {
        r.reason = msgNothingChosen();
        return r;
    }
    for(const QString& p : finalPaths) {
        if(p.isEmpty() || !p.startsWith(QLatin1Char('/'))) {
            r.reason = msgNothingChosen();
            return r;
        }
    }
    QStringList order;   // the paths that need a question, in the caller's order
    bool anyChanged = false;
    QString refusal;
    for(const QString& p : finalPaths) {
        const FileFacts now = fs.lstat(p);
        const Effective eff = effectiveOf(now, p, fs);
        if(eff.inconclusive) {
            r.reason = msgCannotVerify();
            return r;
        }
        if(mode == FileMode::Directory) {
            if(!eff.exists || eff.dangling || eff.type != FileType::Directory) {
                refusal = msgChooseFolder();
            }
            continue;
        }
        if(accept == AcceptMode::AcceptOpen) {
            const bool mustExist = mode == FileMode::ExistingFile || mode == FileMode::ExistingFiles;
            if(!eff.exists) {
                if(mustExist) {
                    refusal = msgNotFoundFile();
                }
            }
            else if(eff.dangling) {
                refusal = msgDanglingLink();
            }
            else if(eff.type != FileType::Regular) {
                refusal = msgNotAFile();
            }
            continue;
        }
        // Save: the file is going to be written by the caller
        if(!now.exists) {
            continue;
        }
        const Overwrite ow = overwritePolicy(now, confirmOverwrite);
        if(ow == Overwrite::Refuse) {
            refusal = msgCannotReplace();
            continue;
        }
        if(ow == Overwrite::No) {
            continue;
        }
        const Confirmation* answer = nullptr;
        for(const Confirmation& c : confirmed) {
            if(c.path == p) {
                answer = &c;
                break;
            }
        }
        if(!answer) {
            order << p;
        }
        else if(!sameIdentity(answer->facts, now)) {   // SECURITY (section 6.2): the user said Yes to ANOTHER file / another state
            order << p;
            anyChanged = true;
        }
    }
    if(!refusal.isEmpty()) {
        r.status = Result::Status::Refused;
        r.reason = refusal;
        return r;
    }
    if(!order.isEmpty()) {
        r.toConfirm = order;
        r.status = anyChanged ? Result::Status::Changed : Result::Status::NeedsConfirmation;
        r.reason = anyChanged ? msgChanged() : QString();
        return r;
    }
    r.status = Result::Status::Accepted;
    r.paths = finalPaths;
    return r;
}

QStringList orderForReturn(const QStringList& typedOrder, const QStringList& viewSelection) {
    auto clean = [](const QStringList& in) {
        QStringList out;
        for(const QString& s : in) {
            if(!s.isEmpty() && !out.contains(s)) {
                out << s;
            }
        }
        return out;
    };
    const QStringList typed = clean(typedOrder);
    return typed.isEmpty() ? clean(viewSelection) : typed;
}

}  // namespace ExplorerFd
