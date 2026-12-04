// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-1 (logic core, no GUI): the table of the decisions of pcmanfm/explorerfdcore.cpp. Written BEFORE the bodies (RED: the L0 stubs return
// empty / "not implemented"); every row says WHY it expects what it expects: MEASURED (the Windows 11 VM, .state/p8/w31-ref), CHOICE (Linux rule
// decided here, docs/fidelity/file-dialog-core.md), INFERRED or SECURITY (docs/fidelity/file-dialog-design.md section 6).
#include "explorerfdcore.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

#include <atomic>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;
using namespace ExplorerFd;

namespace {

// ---- fake file system: stat / lstat / list as a table, with a log of what was touched ---------------------------------------------------
class FakeFs : public Fs {
public:
    mutable QStringList calls;
    QHash<QString, FileFacts> lst, tgt;
    QSet<QString> hang;   // paths whose answer is "inconclusive" (a folder that hangs)
    quint64 nextIno = 100;

    static FileFacts present(FileType type) {
        FileFacts f;
        f.exists = true;
        f.type = type;
        f.readable = true;
        f.writable = true;
        f.dev = 1;
        f.mtimeNs = 1000000000;
        return f;
    }
    void add(const QString& path, FileType type) {
        FileFacts f = present(type);
        f.ino = nextIno++;
        lst.insert(path, f);
    }
    void file(const QString& p) { add(p, FileType::Regular); }
    void dir(const QString& p) { add(p, FileType::Directory); }
    // kind None = dangling link
    void link(const QString& p, FileType kind) {
        FileFacts f = present(FileType::Symlink);
        f.ino = nextIno++;
        f.targetType = kind;
        f.symlinkToDirectory = kind == FileType::Directory;
        f.danglingLink = kind == FileType::None;
        lst.insert(p, f);
        tgt.remove(p);
        if(kind != FileType::None) {
            FileFacts t = present(kind);
            t.ino = nextIno++;
            tgt.insert(p, t);
        }
    }
    FileFacts lstat(const QString& path) const override {
        calls << path;
        if(hang.contains(path)) {
            FileFacts f;
            f.inconclusive = true;
            f.error = u"timeout"_s;
            return f;
        }
        return lst.value(path);
    }
    FileFacts stat(const QString& path) const override {
        FileFacts f = lstat(path);
        if(f.exists && f.type == FileType::Symlink) {
            return tgt.value(path);
        }
        return f;
    }
    Listing list(const QString&, int) const override { return Listing(); }
};

FakeFs* makeTree() {
    auto* fs = new FakeFs;
    fs->dir(u"/"_s);
    fs->dir(u"/home"_s);
    fs->dir(u"/home/u"_s);
    fs->dir(u"/home/u/docs"_s);
    fs->file(u"/home/u/docs/a.txt"_s);
    fs->file(u"/home/u/docs/relatorio.txt"_s);
    fs->dir(u"/home/u/docs/sub"_s);
    fs->file(u"/home/u/docs/sub/inner.txt"_s);
    fs->link(u"/home/u/docs/link-dir"_s, FileType::Directory);
    fs->link(u"/home/u/docs/link-file"_s, FileType::Regular);
    fs->link(u"/home/u/docs/dangling"_s, FileType::None);
    fs->link(u"/home/u/docs/link-fifo"_s, FileType::Fifo);
    fs->add(u"/home/u/docs/fifo"_s, FileType::Fifo);
    fs->add(u"/home/u/docs/tty"_s, FileType::CharDevice);
    fs->add(u"/home/u/docs/blk"_s, FileType::BlockDevice);
    fs->add(u"/home/u/docs/sock"_s, FileType::Socket);
    fs->file(u"/home/u/other.md"_s);
    return fs;
}

const QString kCwd = u"/home/u/docs"_s;
constexpr FileMode kAny = FileMode::AnyFile, kOne = FileMode::ExistingFile, kMany = FileMode::ExistingFiles, kDir = FileMode::Directory;
constexpr AcceptMode kOpen = AcceptMode::AcceptOpen, kSave = AcceptMode::AcceptSave;

QString repeated(const QString& unit, int n) {
    QString s;
    for(int i = 0; i < n; ++i) {
        s += unit;
    }
    return s;
}

const QString kNotFoundFile = u"Arquivo não encontrado.\nVerifique o nome do arquivo e tente novamente."_s;           // MEASURED (round2/C)
const QString kNotFoundPath = u"O caminho não existe.\nVerifique o caminho e tente novamente."_s;                    // MEASURED
const QString kInvalidName = u"O nome do arquivo não é válido."_s;                                                    // MEASURED
const QString kBadSyntax = u"A sintaxe do nome do arquivo, do nome do diretório ou do rótulo do volume está incorreta."_s;   // MEASURED

}  // namespace

class TstFdCore : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void init() { setEnvironment(Environment()); }
    void cleanup() {
        setEnvironment(Environment());
        setRealFsTimeoutMs(1500);
        setRealFsProbeHookForTesting(nullptr);
    }

    // ======================================================================== filters
    void filtersParseLabelAndPatterns() {
        const auto f = parseNameFilters({u"Texto (*.txt *.md);;Todos (*)"_s}, false);
        QCOMPARE(f.size(), 2);
        QCOMPARE(f[0].label, u"Texto (*.txt *.md)"_s);
        QCOMPARE(f[0].display, u"Texto (*.txt *.md)"_s);
        QCOMPARE(f[0].patterns, QStringList({u"*.txt"_s, u"*.md"_s}));
        QCOMPARE(f[1].label, u"Todos (*)"_s);
        QCOMPARE(f[1].patterns, QStringList({u"*"_s}));
    }
    void filtersHideDetailsShowsOnlyTheText() {
        const auto f = parseNameFilters({u"Texto (*.txt *.md)"_s, u"Todos (*)"_s}, true);
        QCOMPARE(f.size(), 2);
        QCOMPARE(f[0].display, u"Texto"_s);
        QCOMPARE(f[0].label, u"Texto (*.txt *.md)"_s);   // the complete original text is what selectedFilter returns
        QCOMPARE(f[1].display, u"Todos"_s);
    }
    void filtersAcceptSeparatorsInsideOneEntryAndAcrossEntries() {
        const auto f = parseNameFilters({u"A (*.a);;B (*.b)"_s, u"C (*.c)"_s}, false);
        QCOMPARE(f.size(), 3);
        QCOMPARE(f[2].label, u"C (*.c)"_s);
        QCOMPARE(parseNameFilters({u";;A (*.a);;;;"_s}, false).size(), 1);   // empty pieces are dropped
    }
    void filtersToleratesSpaceBeforeTheClosingParenthesis() {
        // desktopentrydialog.cpp: "Images (*.png *.xpm *.svg *.svgz )"
        const auto f = parseNameFilters({u"Images (*.png *.xpm *.svg *.svgz )"_s}, false);
        QCOMPARE(f.size(), 1);
        QCOMPARE(f[0].patterns, QStringList({u"*.png"_s, u"*.xpm"_s, u"*.svg"_s, u"*.svgz"_s}));
    }
    void filtersSemicolonSeparatesPatternsToo() {
        // MEASURED: the Windows combo shows "Imagens (*.png;*.jpg)"
        const auto f = parseNameFilters({u"Imagens (*.png;*.jpg)"_s}, false);
        QCOMPARE(f[0].patterns, QStringList({u"*.png"_s, u"*.jpg"_s}));
        const auto g = parseNameFilters({u"X (*.a; *.b ;*.c  *.d)"_s}, false);
        QCOMPARE(g[0].patterns, QStringList({u"*.a"_s, u"*.b"_s, u"*.c"_s, u"*.d"_s}));
    }
    void filtersUseTheLastParenthesisGroup() {
        const auto f = parseNameFilters({u"Doc (v2) (*.doc)"_s}, true);
        QCOMPARE(f[0].patterns, QStringList({u"*.doc"_s}));
        QCOMPARE(f[0].display, u"Doc (v2)"_s);
    }
    void filtersWithoutParenthesesAreThePatternsThemselves() {
        const auto f = parseNameFilters({u"*.txt *.md"_s}, false);
        QCOMPARE(f.size(), 1);
        QCOMPARE(f[0].patterns, QStringList({u"*.txt"_s, u"*.md"_s}));
        QCOMPARE(f[0].display, u"*.txt *.md"_s);
    }
    void filtersEmptyMeansAllFiles() {
        for(const QStringList& in : {QStringList(), QStringList({QString()}), QStringList({u" ;; "_s}), QStringList({u"Nada ()"_s})}) {
            const auto f = parseNameFilters(in, false);
            QCOMPARE(f.size(), 1);
            QCOMPARE(f[0].patterns, QStringList({u"*"_s}));
        }
        QCOMPARE(parseNameFilters(QStringList(), false)[0].label, u"Todos os arquivos (*)"_s);
        QCOMPARE(parseNameFilters(QStringList(), true)[0].display, u"Todos os arquivos"_s);
    }
    void filtersStarDotStarMeansEverythingLikeWindows() {
        // CHOICE: "Todos os arquivos (*.*)" is the Windows label (MEASURED in extras); there it lists files without extension too.
        const auto f = parseNameFilters({u"Todos os arquivos (*.*)"_s}, false);
        QCOMPARE(f[0].patterns, QStringList({u"*"_s}));
        QVERIFY(matches(f[0], u"sem-extensao"_s));
    }
    void matchesIsCaseInsensitiveAndOnlyLooksAtTheName() {
        const auto f = parseNameFilters({u"T (*.txt)"_s}, false)[0];
        QVERIFY(matches(f, u"a.txt"_s));
        QVERIFY(matches(f, u"A.TXT"_s));
        QVERIFY(matches(f, u".txt"_s));
        QVERIFY(matches(f, u"a b.Txt"_s));
        QVERIFY(!matches(f, u"a.txt.bak"_s));
        QVERIFY(!matches(f, u"txt"_s));
        QVERIFY(!matches(f, QString()));
        QVERIFY(!matches(f, u"dir.txt/inner"_s));   // never the path: the last component decides
        QVERIFY(matches(f, u"dir/inner.txt"_s));
    }
    void matchesGlobSyntax() {
        NameFilter f;
        f.patterns = {u"a?c.*"_s, u"[xyz]1"_s, u"[!a-c]2"_s, u"é*"_s};
        QVERIFY(matches(f, u"abc.txt"_s));
        QVERIFY(!matches(f, u"ac.txt"_s));
        QVERIFY(matches(f, u"y1"_s));
        QVERIFY(!matches(f, u"a1"_s));
        QVERIFY(matches(f, u"d2"_s));
        QVERIFY(!matches(f, u"b2"_s));
        QVERIFY(matches(f, u"É-casa"_s));   // case folding is Unicode, not ASCII only
        NameFilter open;
        open.patterns = {u"[abc"_s};   // an unterminated class is literal text
        QVERIFY(matches(open, u"[abc"_s));
        QVERIFY(!matches(open, u"a"_s));
        NameFilter none;
        QVERIFY(!matches(none, u"a"_s));   // no patterns: nothing matches (parseNameFilters never produces it)
    }
    void matchesStaysFastWithPathologicalPatterns() {
        NameFilter f;
        f.patterns = {u"*a*a*a*a*a*a*a*a*a*a*a*a*b"_s};
        const QString name = repeated(u"a"_s, 250);
        QElapsedTimer t;
        t.start();
        QVERIFY(!matches(f, name));
        QVERIFY2(t.elapsed() < 500, qPrintable(QString::number(t.elapsed())));
    }
    void wildcardAsAFilter() {
        const NameFilter f = filterFromWildcard(u"*.log"_s);
        QCOMPARE(f.patterns, QStringList({u"*.log"_s}));
        QCOMPARE(f.label, u"*.log"_s);
        QVERIFY(matches(f, u"b.LOG"_s));
        QVERIFY(!matches(f, u"b.txt"_s));
    }

    // ======================================================================== typed names
    void splitTable() {
        struct Row { QString in; bool ok; QStringList out; const char* why; };
        const QList<Row> rows = {
            {QString(), true, {}, "empty"},
            {u"   "_s, true, {}, "only spaces: nothing (MEDIDO: nothing happens)"},
            {u"a.txt"_s, true, {u"a.txt"_s}, "one name"},
            {u"  a.txt  "_s, true, {u"a.txt"_s}, "edge spaces trimmed"},
            {u"a b.txt"_s, true, {u"a b.txt"_s}, "one word without quotes = ONE name, spaces included"},
            {u"\"a.txt\""_s, true, {u"a.txt"_s}, "quoted"},
            {u"\"a b.txt\" \"c.txt\""_s, true, {u"a b.txt"_s, u"c.txt"_s}, "two names, one with a space"},
            {u"\"apresentacao.pptx\" \"a.txt\" \"açúcar e café.txt\""_s, true,
             {u"apresentacao.pptx"_s, u"a.txt"_s, u"açúcar e café.txt"_s}, "MEDIDO: what the field shows with 3 selected"},
            {u"\"a\"   \"b\""_s, true, {u"a"_s, u"b"_s}, "several spaces between"},
            {u"\"a\"\"b\""_s, true, {u"a\"b"_s}, "ESCOLHA: a doubled quote inside quotes is a quote (a Linux name may hold one)"},
            {u"\"\""_s, true, {}, "an empty quoted name is dropped"},
            {u"\"\" \"a\""_s, true, {u"a"_s}, "idem next to a real name"},
            {u"\"a"_s, false, {}, "unbalanced"},
            {u"a\""_s, false, {}, "a lone quote after text"},
            {u"a\"b"_s, false, {}, "quote in the middle of an unquoted word"},
            {u"\"a\" b"_s, false, {}, "ESCOLHA: with quotes present, text outside quotes is ambiguous"},
            {u"\"a\"b"_s, false, {}, "text glued to a quote"},
            {u"\"a b"_s, false, {}, "unbalanced with a space"},
            {u"\"a\" \"b"_s, false, {}, "second one unbalanced"},
        };
        for(const Row& r : rows) {
            bool ok = !r.ok;
            const QStringList got = splitTypedNames(r.in, &ok);
            QVERIFY2(ok == r.ok, r.why);
            QVERIFY2(got == r.out, r.why);
        }
        QVERIFY(splitTypedNames(u"a"_s, nullptr) == QStringList({u"a"_s}));   // ok may be null
    }
    void splitCapsAbsurdInput() {
        QString big;
        for(int i = 0; i < 20000; ++i) {
            big += u"\"a\" "_s;
        }
        bool ok = true;
        splitTypedNames(big, &ok);
        QVERIFY(!ok);
    }
    void joinAndSelectionFieldText() {
        QCOMPARE(joinTypedNames({}), QString());
        QCOMPARE(joinTypedNames({u"a.txt"_s}), u"a.txt"_s);
        QCOMPARE(joinTypedNames({u"a.txt"_s, u"b c.txt"_s}), u"\"a.txt\" \"b c.txt\""_s);
        // a single name with a quote or a leading space must survive the round trip
        for(const QStringList& names : {QStringList({u"a\"b"_s}), QStringList({u" x"_s}), QStringList({u"a\"b"_s, u"c"_s}), QStringList({u"\"q\""_s, u"z"_s}),
                                        QStringList({u"x y"_s})}) {
            bool ok = false;
            const QStringList back = splitTypedNames(joinTypedNames(names), &ok);
            QVERIFY2(ok, qPrintable(joinTypedNames(names)));
            QCOMPARE(back, names);
        }
        // MEASURED (extras): the focused item first, the others in list order, every name quoted
        const QStringList list = {u"a.txt"_s, u"açúcar e café.txt"_s, u"apresentacao.pptx"_s};
        QCOMPARE(selectionFieldText(list, 2), u"\"apresentacao.pptx\" \"a.txt\" \"açúcar e café.txt\""_s);
        QCOMPARE(selectionFieldText(list, 0), u"\"a.txt\" \"açúcar e café.txt\" \"apresentacao.pptx\""_s);
        QCOMPARE(selectionFieldText({u"só.txt"_s}, 0), u"só.txt"_s);   // one item: no quotes (MEASURED: the Pasta field shows the bare name)
        QCOMPARE(selectionFieldText(list, 7), selectionFieldText(list, 0));   // a focus out of range = no focus item
        QCOMPARE(selectionFieldText({}, 0), QString());
    }
    void typedNamesForModeTakesTheWholeTextAsOneNameExceptInMultiOpen() {
        // MEASURED (C-mensagens-salvar2): `"a.txt" "b.txt"` in a dialog WITHOUT multi-selection is ONE name (the whole text)
        QCOMPARE(typedNamesForMode(u"\"a.txt\" \"b.txt\""_s, kOne), QStringList({u"\"a.txt\" \"b.txt\""_s}));
        QCOMPARE(typedNamesForMode(u"\"a.txt\" \"b.txt\""_s, kAny), QStringList({u"\"a.txt\" \"b.txt\""_s}));
        QCOMPARE(typedNamesForMode(u"\"a.txt\" \"b.txt\""_s, kMany), QStringList({u"a.txt"_s, u"b.txt"_s}));
        QCOMPARE(typedNamesForMode(u"a b.txt"_s, kMany), QStringList({u"a b.txt"_s}));
        QCOMPARE(typedNamesForMode(u"\"a.txt\""_s, kOne), QStringList({u"a.txt"_s}));   // one quoted name: the quotes go (CHOICE)
        QCOMPARE(typedNamesForMode(u"  "_s, kMany), QStringList());
        QCOMPARE(typedNamesForMode(u"\"a"_s, kMany), QStringList({u"\"a"_s}));   // unbalanced: the text as it is (resolveTyped decides)
    }

    // ======================================================================== validComponent
    void validComponentTable() {
        QString why;
        const QStringList good = {u"a.txt"_s, u"a b.txt"_s, u".bashrc"_s, u"é.txt"_s, u"日本語.txt"_s, u"a<b"_s, u"a>b"_s, u"a:b"_s, u"a\"b"_s, u"a|b"_s,
                                  u"a?b"_s, u"a*b"_s, u"a\\b"_s, u"CON"_s, u"prn"_s, u"..."_s, u"nome."_s, u"x "_s, u"~"_s, u"-rf"_s,
                                  u"👨\u200d👩\u200d👧.txt"_s, repeated(u"a"_s, 255), repeated(u"é"_s, 127) + u"a"_s};
        for(const QString& n : good) {
            why.clear();
            QVERIFY2(validComponent(n, &why), qPrintable(u"should be valid: "_s + n.left(40)));
            QVERIFY(why.isEmpty());
        }
        struct Bad { QString name; const char* why; };
        const QList<Bad> bad = {
            {QString(), "empty"}, {u"."_s, "dot"}, {u".."_s, "dotdot"}, {u"a/b"_s, "slash"}, {u"/"_s, "slash only"},
            {u"a"_s + QChar(0) + u"b"_s, "NUL"},
            {u"a\x01"_s, "control"}, {u"a\nb"_s, "newline"}, {u"a\tb"_s, "tab"}, {u"a\x7f"_s, "DEL"}, {u"a\u0085"_s, "C1 control NEL"},
            {u"a\u202e" u"txt.exe"_s, "RLO (bidi)"}, {u"a\u2066" u"b"_s, "LRI"}, {u"a\u2069"_s, "PDI"}, {u"a\u200e"_s, "LRM"}, {u"a\u061c"_s, "ALM"},
            {u"a\u200b"_s, "zero width space (format)"}, {u"a\ufeff"_s, "BOM"}, {u"a\u2028"_s, "line separator"}, {u"a\u2029"_s, "paragraph separator"},
            {repeated(u"a"_s, 256), "256 bytes"}, {repeated(u"é"_s, 128), "128 x 2 bytes = 256"},
            {u"a"_s + QChar(0xD800) + u"b"_s, "lone high surrogate (cannot be written in UTF-8)"},
            {u"a"_s + QChar(0xDC00), "lone low surrogate"},
        };
        for(const Bad& b : bad) {
            why.clear();
            QVERIFY2(!validComponent(b.name, &why), b.why);
            QVERIFY2(!why.isEmpty(), b.why);
        }
        QVERIFY(!validComponent(u"a/b"_s, nullptr));   // why may be null
        QVERIFY(validComponent(u"ok"_s, nullptr));
    }

    // ======================================================================== resolveTyped
    void resolveBasicsAbsoluteRelativeAndEmpty() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        QCOMPARE(resolveTyped(QString(), kCwd, kOne, kOpen, *fs, p).kind, Typed::Empty);
        QCOMPARE(resolveTyped(u"   "_s, kCwd, kOne, kOpen, *fs, p).kind, Typed::Empty);   // MEASURED: nothing happens
        auto r = resolveTyped(u"a.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);   // relative to the current folder
        r = resolveTyped(u"/home/u/other.md"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/other.md"_s);
        r = resolveTyped(u"sub/inner.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/docs/sub/inner.txt"_s);
        r = resolveTyped(u"  a.txt "_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);   // edge spaces are not part of the name
        r = resolveTyped(u"a.txt"_s, kCwd + u"/"_s, kOne, kOpen, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);   // trailing slash of the current folder
    }
    void resolveRejectsRelativeWhenPolicySaysNoAndABadCurrentFolder() {
        QScopedPointer<FakeFs> fs(makeTree());
        Policy p;
        p.allowRelative = false;
        QCOMPARE(resolveTyped(u"a.txt"_s, kCwd, kOne, kOpen, *fs, p).kind, Typed::NotAllowedHere);
        QCOMPARE(resolveTyped(u"/home/u/docs/a.txt"_s, kCwd, kOne, kOpen, *fs, p).kind, Typed::File);
        const Policy q;
        QCOMPARE(resolveTyped(u"a.txt"_s, QString(), kOne, kOpen, *fs, q).kind, Typed::NotAllowedHere);   // no folder to be relative to
        QCOMPARE(resolveTyped(u"a.txt"_s, u"docs"_s, kOne, kOpen, *fs, q).kind, Typed::NotAllowedHere);   // a relative current folder
    }
    void resolveFolderNavigatesInOpenAndSave() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        for(AcceptMode am : {kOpen, kSave}) {   // MEASURED: `Documentos` typed + Enter navigates in Open and in Save
            const FileMode fm = am == kOpen ? kOne : kAny;
            auto r = resolveTyped(u"sub"_s, kCwd, fm, am, *fs, p);
            QCOMPARE(r.kind, Typed::ExistingFolder);
            QCOMPARE(r.path, u"/home/u/docs/sub"_s);
            r = resolveTyped(u"sub/"_s, kCwd, fm, am, *fs, p);
            QCOMPARE(r.kind, Typed::ExistingFolder);
            QCOMPARE(r.path, u"/home/u/docs/sub"_s);
            r = resolveTyped(u"/home/u"_s, kCwd, fm, am, *fs, p);
            QCOMPARE(r.kind, Typed::ExistingFolder);
        }
        Policy off;
        off.folderTypedInOpenNavigates = false;
        QCOMPARE(resolveTyped(u"sub"_s, kCwd, kOne, kOpen, *fs, off).kind, Typed::NotAllowedHere);
        QCOMPARE(resolveTyped(u"sub"_s, kCwd, kAny, kSave, *fs, off).kind, Typed::ExistingFolder);   // the policy is about Open
    }
    void resolveDotDotAndLexicalNormalisation() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        auto r = resolveTyped(u".."_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::ExistingFolder);
        QCOMPARE(r.path, u"/home/u"_s);
        r = resolveTyped(u"../docs/./a.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);
        r = resolveTyped(u"../../../../.."_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::ExistingFolder);
        QCOMPARE(r.path, u"/"_s);   // never above the root
        r = resolveTyped(u"."_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.path, kCwd);
        r = resolveTyped(u"/home//u///docs/a.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);
        // CHOICE: `..` is LEXICAL (what the breadcrumb shows): link-dir/.. is the parent of the LINK, not of its target
        r = resolveTyped(u"link-dir/../a.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);
    }
    void resolveTildeOnlyAsHomeSlash() {
        QScopedPointer<FakeFs> fs(makeTree());
        Environment env;
        env.homeDir = u"/home/u"_s;
        setEnvironment(env);
        const Policy p;
        auto r = resolveTyped(u"~"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::ExistingFolder);
        QCOMPARE(r.path, u"/home/u"_s);
        r = resolveTyped(u"~/other.md"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/other.md"_s);
        r = resolveTyped(u"~/"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.path, u"/home/u"_s);
        // ~user is NOT expanded (section 6.8): a relative name that does not exist
        r = resolveTyped(u"~root/x"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::MissingFolder);
        QCOMPARE(r.path, u"/home/u/docs/~root/x"_s);
        r = resolveTyped(u"~x"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::MissingFile);
        QCOMPARE(r.path, u"/home/u/docs/~x"_s);
        Policy off;
        off.expandTilde = false;
        r = resolveTyped(u"~/other.md"_s, kCwd, kOne, kOpen, *fs, off);
        QCOMPARE(r.kind, Typed::MissingFolder);   // literal "~" folder inside the current folder
        QCOMPARE(r.path, u"/home/u/docs/~/other.md"_s);
    }
    void resolveTildeUsesTheQtHomeWhenTheEnvironmentHasNone() {
        QScopedPointer<FakeFs> fs(makeTree());
        const auto r = resolveTyped(u"~/x"_s, kCwd, kAny, kSave, *fs, Policy());
        QVERIFY(r.path.startsWith(QDir::homePath()));
        QVERIFY(r.path.endsWith(u"/x"_s));
    }
    void resolveEnvironmentVariablesOnlyWhenThePolicyAllows() {
        QScopedPointer<FakeFs> fs(makeTree());
        qputenv("FDCORE_TEST_DIR", "/home/u/docs");
        qunsetenv("FDCORE_TEST_NOPE");
        auto r = resolveTyped(u"$FDCORE_TEST_DIR/a.txt"_s, kCwd, kOne, kOpen, *fs, Policy());
        QCOMPARE(r.kind, Typed::MissingFolder);   // default: a literal folder "$FDCORE_TEST_DIR" (section 6.8: off in phase 1)
        QCOMPARE(r.path, u"/home/u/docs/$FDCORE_TEST_DIR/a.txt"_s);
        Policy on;
        on.expandEnvVars = true;
        r = resolveTyped(u"$FDCORE_TEST_DIR/a.txt"_s, kCwd, kOne, kOpen, *fs, on);
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);
        r = resolveTyped(u"${FDCORE_TEST_DIR}/a.txt"_s, kCwd, kOne, kOpen, *fs, on);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);
        r = resolveTyped(u"%FDCORE_TEST_DIR%/a.txt"_s, kCwd, kOne, kOpen, *fs, on);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);
        r = resolveTyped(u"$FDCORE_TEST_NOPE/a.txt"_s, kCwd, kOne, kOpen, *fs, on);
        QCOMPARE(r.path, u"/home/u/docs/$FDCORE_TEST_NOPE/a.txt"_s);   // an unset variable stays literal
        // the value of a variable is data: a value with a control character is refused, never used
        qputenv("FDCORE_TEST_BAD", "x\ny");
        r = resolveTyped(u"$FDCORE_TEST_BAD"_s, kCwd, kAny, kSave, *fs, on);
        QCOMPARE(r.kind, Typed::InvalidName);
        qunsetenv("FDCORE_TEST_DIR");
        qunsetenv("FDCORE_TEST_BAD");
    }
    void resolveWildcardsBecomeFilters() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        for(AcceptMode am : {kOpen, kSave}) {
            const FileMode fm = am == kOpen ? kOne : kAny;
            auto r = resolveTyped(u"*.txt"_s, kCwd, fm, am, *fs, p);
            QCOMPARE(r.kind, Typed::Wildcard);
            QCOMPARE(r.filterToApply, u"*.txt"_s);
            QCOMPARE(r.path, kCwd);   // the folder the filter applies to
            r = resolveTyped(u"a?c"_s, kCwd, fm, am, *fs, p);   // MEASURED: `a?b` and `a*b` filter the list, no message
            QCOMPARE(r.kind, Typed::Wildcard);
        }
        auto r = resolveTyped(u"/home/u/*.md"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::Wildcard);
        QCOMPARE(r.path, u"/home/u"_s);   // CHOICE: typing a folder + wildcard navigates there and filters
        QCOMPARE(r.filterToApply, u"*.md"_s);
        r = resolveTyped(u"sub/*.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/sub"_s);
        r = resolveTyped(u"/nodir/*.md"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::MissingFolder);
        r = resolveTyped(u"*/x.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::InvalidName);   // a wildcard in a FOLDER part
        r = resolveTyped(u"*.txt"_s, kCwd, kDir, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::NotAllowedHere);   // CHOICE: the folder chooser has nothing to filter
        r = resolveTyped(u"*"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::Wildcard);
        Policy off;
        off.allowWildcards = false;
        r = resolveTyped(u"a*b"_s, kCwd, kAny, kSave, *fs, off);
        QCOMPARE(r.kind, Typed::File);   // a Linux file name may hold * and ?
        QCOMPARE(r.path, u"/home/u/docs/a*b"_s);
    }
    void resolveMissingFileVersusMissingFolderUsesTheMeasuredMessages() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        auto r = resolveTyped(u"naoexiste.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::MissingFile);   // MEASURED: parent exists, file does not
        QCOMPARE(r.path, u"/home/u/docs/naoexiste.txt"_s);
        QCOMPARE(r.reason, kNotFoundFile);
        r = resolveTyped(u"naoexiste/sub"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::MissingFolder);   // MEASURED: the parent does not exist
        QCOMPARE(r.reason, kNotFoundPath);
        r = resolveTyped(u"naoexiste/sub.txt"_s, kCwd, kAny, kSave, *fs, p);
        QCOMPARE(r.kind, Typed::MissingFolder);   // MEASURED (`x\y.txt` in Save)
        QCOMPARE(r.reason, kNotFoundPath);
        r = resolveTyped(u"a.txt/x"_s, kCwd, kOne, kOpen, *fs, p);   // a FILE used as a folder
        QCOMPARE(r.kind, Typed::MissingFolder);
        r = resolveTyped(u"a.txt/"_s, kCwd, kOne, kOpen, *fs, p);   // trailing slash: must be a folder
        QCOMPARE(r.kind, Typed::MissingFolder);
        r = resolveTyped(u"nada/"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::MissingFolder);
        // the typed text is data: a quote is a legal character on Linux, the name is looked up as typed
        r = resolveTyped(u"\"a.txt\""_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::MissingFile);
    }
    void resolveMissingFileDependsOnTheMode() {
        QScopedPointer<FakeFs> fs(makeTree());
        Policy p;
        QCOMPARE(resolveTyped(u"novo.txt"_s, kCwd, kAny, kOpen, *fs, p).kind, Typed::File);    // AnyFile Open: a name that does not exist is allowed
        QCOMPARE(resolveTyped(u"novo.txt"_s, kCwd, kAny, kSave, *fs, p).kind, Typed::File);    // Save: a new file
        QCOMPARE(resolveTyped(u"novo.txt"_s, kCwd, kOne, kOpen, *fs, p).kind, Typed::MissingFile);
        QCOMPARE(resolveTyped(u"novo.txt"_s, kCwd, kMany, kOpen, *fs, p).kind, Typed::MissingFile);
        p.missingFileInOpenIsAnError = false;
        QCOMPARE(resolveTyped(u"novo.txt"_s, kCwd, kOne, kOpen, *fs, p).kind, Typed::File);
        // Save and a missing PARENT is always an error
        QCOMPARE(resolveTyped(u"zz/novo.txt"_s, kCwd, kAny, kSave, *fs, p).kind, Typed::MissingFolder);
    }
    void resolveSaveExistingFileIsAFileTheFooterConfirms() {
        QScopedPointer<FakeFs> fs(makeTree());
        const auto r = resolveTyped(u"relatorio.txt"_s, kCwd, kAny, kSave, *fs, Policy());
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/docs/relatorio.txt"_s);
    }
    void resolveLinuxNamesThatWindowsRefusesAreValidHere() {
        // CHOICE (docs/fidelity/file-dialog-core.md): the Windows messages for these names do not apply to Linux file names.
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        for(const QString& n : {u"a<b"_s, u"a>b"_s, u"a\"b"_s, u"a|b"_s, u"a:b"_s, u"CON"_s, u"prn"_s, u"..."_s, u"nome."_s, u"a\\b.txt"_s, u"x y"_s}) {
            const auto r = resolveTyped(n, kCwd, kAny, kSave, *fs, p);
            QVERIFY2(r.kind == Typed::File, qPrintable(n));
            QCOMPARE(r.path, kCwd + u"/"_s + n);
        }
    }
    void resolveInvalidNamesNeverTouchTheFileSystem() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        const QList<QString> bad = {u"a"_s + QChar(0) + u"b"_s, u"a\x01"_s, u"a\nb"_s, u"a\u202e" u"txt"_s, u"a\u2066" u"b"_s, u"sub/a\x07"_s, u"a\x7f/b"_s,
                                    u"a"_s + QChar(0xD800)};
        for(const QString& n : bad) {
            const auto r = resolveTyped(n, kCwd, kAny, kSave, *fs, p);
            QVERIFY2(r.kind == Typed::InvalidName, qPrintable(QString::number(int(r.kind))));
            QCOMPARE(r.reason, kInvalidName);
        }
        QVERIFY2(fs->calls.isEmpty(), qPrintable(fs->calls.join(u',')));   // SECURITY: rejected before any system call
    }
    void resolveTooLongNeverTouchesTheFileSystem() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        auto r = resolveTyped(repeated(u"a"_s, 256) + u".txt"_s, kCwd, kAny, kSave, *fs, p);
        QCOMPARE(r.kind, Typed::TooLong);   // MEASURED: 256 x a + .txt
        QCOMPARE(r.reason, kBadSyntax);
        r = resolveTyped(repeated(u"é"_s, 128), kCwd, kAny, kSave, *fs, p);   // 256 BYTES, 128 characters
        QCOMPARE(r.kind, Typed::TooLong);
        r = resolveTyped(u"sub/"_s + repeated(u"a"_s, 300), kCwd, kAny, kSave, *fs, p);
        QCOMPARE(r.kind, Typed::TooLong);
        r = resolveTyped(repeated(u"a"_s, 300) + u"/x"_s, kCwd, kAny, kSave, *fs, p);   // a folder component too
        QCOMPARE(r.kind, Typed::TooLong);
        QString deep;
        for(int i = 0; i < 700; ++i) {
            deep += u"abcdef/"_s;   // 4900 bytes
        }
        r = resolveTyped(deep + u"x"_s, kCwd, kAny, kSave, *fs, p);
        QCOMPARE(r.kind, Typed::TooLong);   // > maxPathBytes
        QVERIFY(fs->calls.isEmpty());
        r = resolveTyped(repeated(u"a"_s, 255), kCwd, kAny, kSave, *fs, p);
        QCOMPARE(r.kind, Typed::File);   // 255 is the limit, accepted
        Policy tight;
        tight.maxNameBytes = 10;
        QCOMPARE(resolveTyped(u"abcdefghijk"_s, kCwd, kAny, kSave, *fs, tight).kind, Typed::TooLong);
        QCOMPARE(resolveTyped(u"abcdefghij"_s, kCwd, kAny, kSave, *fs, tight).kind, Typed::File);
    }
    void resolveLinksKeepTheirOwnPath() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        auto r = resolveTyped(u"link-dir"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::ExistingFolder);   // a link to a folder is a folder (the view draws it so)
        QCOMPARE(r.path, u"/home/u/docs/link-dir"_s);   // SECURITY: the last component is NEVER resolved
        r = resolveTyped(u"link-file"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/docs/link-file"_s);
        r = resolveTyped(u"link-file"_s, kCwd, kAny, kSave, *fs, p);
        QCOMPARE(r.kind, Typed::File);   // overwritePolicy / commit decide whether it may be replaced
    }
    void resolveDanglingLinkAndSpecialFilesAreNotAllowed() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        QCOMPARE(resolveTyped(u"dangling"_s, kCwd, kOne, kOpen, *fs, p).kind, Typed::MissingFile);   // nothing to open
        QCOMPARE(resolveTyped(u"dangling"_s, kCwd, kAny, kSave, *fs, p).kind, Typed::NotAllowedHere);   // writing would CREATE the target
        for(const QString& n : {u"fifo"_s, u"tty"_s, u"blk"_s, u"sock"_s, u"link-fifo"_s}) {
            QVERIFY2(resolveTyped(n, kCwd, kOne, kOpen, *fs, p).kind == Typed::NotAllowedHere, qPrintable(n));   // opening a FIFO blocks the reader
            QVERIFY2(resolveTyped(n, kCwd, kAny, kSave, *fs, p).kind == Typed::NotAllowedHere, qPrintable(n));
            QVERIFY2(resolveTyped(n, kCwd, kMany, kOpen, *fs, p).kind == Typed::NotAllowedHere, qPrintable(n));
        }
        QVERIFY(!resolveTyped(u"fifo"_s, kCwd, kOne, kOpen, *fs, p).reason.isEmpty());
    }
    void resolveFolderMode() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        auto r = resolveTyped(u"sub"_s, kCwd, kDir, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::ExistingFolder);
        QCOMPARE(r.path, u"/home/u/docs/sub"_s);
        r = resolveTyped(u"a.txt"_s, kCwd, kDir, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::NotAllowedHere);   // a file where a folder is wanted
        r = resolveTyped(u"nada"_s, kCwd, kDir, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::MissingFolder);
        QCOMPARE(r.reason, kNotFoundPath);
        r = resolveTyped(u"link-dir"_s, kCwd, kDir, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::ExistingFolder);
        QCOMPARE(resolveTyped(u"link-file"_s, kCwd, kDir, kOpen, *fs, p).kind, Typed::NotAllowedHere);
    }
    void resolveRemoteAndUrls() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        for(const QString& n : {u"sftp://host/x"_s, u"smb://srv/share"_s, u"https://example.org/x"_s, u"ftp://a/b"_s, u"file://otherhost/etc/passwd"_s,
                                u"//host/share/x"_s, u"trash:///a"_s, u"x-y+z.1://q"_s}) {
            const auto r = resolveTyped(n, kCwd, kAny, kOpen, *fs, p);
            QVERIFY2(r.kind == Typed::Remote, qPrintable(n));
            QVERIFY2(!r.reason.isEmpty(), qPrintable(n));
        }
        QVERIFY2(fs->calls.isEmpty(), qPrintable(fs->calls.join(u',')));   // SECURITY: nothing remote is probed from the GUI thread
        // file:// with an empty host or localhost is a LOCAL path, percent-decoded
        auto r = resolveTyped(u"file:///home/u/docs/a.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);
        r = resolveTyped(u"file://localhost/home/u/docs/a.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);
        r = resolveTyped(u"file:///home/u/docs/relat%6Frio.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/relatorio.txt"_s);
        r = resolveTyped(u"file:///home/u/docs/%2e%2e/other.md"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.path, u"/home/u/other.md"_s);
        r = resolveTyped(u"file:///home/u/docs/a%00.txt"_s, kCwd, kOne, kOpen, *fs, p);
        QCOMPARE(r.kind, Typed::InvalidName);   // an encoded NUL is still a NUL
        // not a scheme: a Linux name that holds a colon, or a drive-like thing
        QCOMPARE(resolveTyped(u"a:b"_s, kCwd, kAny, kSave, *fs, p).kind, Typed::File);
        QCOMPARE(resolveTyped(u"c:\\x"_s, kCwd, kAny, kSave, *fs, p).kind, Typed::File);   // "c:" without "//": a plain name
        QCOMPARE(resolveTyped(u"a://"_s, kCwd, kAny, kSave, *fs, p).kind, Typed::Remote);
    }
    void resolveRemoteMountComesFromTheEnvironmentWithoutTouchingTheFileSystem() {
        QScopedPointer<FakeFs> fs(makeTree());
        Environment env;
        env.isRemoteMount = [](const QString& path) { return path == u"/mnt/net"_s || path.startsWith(u"/mnt/net/"_s); };
        setEnvironment(env);
        for(const QString& n : {u"/mnt/net/x.txt"_s, u"/mnt/net"_s, u"/mnt/net/a/../b"_s, u"/mnt/net/*.txt"_s}) {
            const auto r = resolveTyped(n, kCwd, kAny, kOpen, *fs, Policy());
            QVERIFY2(r.kind == Typed::Remote, qPrintable(n));
        }
        QCOMPARE(resolveTyped(u"x"_s, u"/mnt/net/dir"_s, kAny, kOpen, *fs, Policy()).kind, Typed::Remote);   // the CURRENT folder is remote
        QVERIFY2(fs->calls.isEmpty(), qPrintable(fs->calls.join(u',')));
        QCOMPARE(resolveTyped(u"a.txt"_s, kCwd, kOne, kOpen, *fs, Policy()).kind, Typed::File);   // a local one is not affected
    }
    void resolveInconclusiveIsNeverReportedAsMissing() {
        QScopedPointer<FakeFs> fs(makeTree());
        fs->hang.insert(u"/home/u/docs/slow.txt"_s);
        auto r = resolveTyped(u"slow.txt"_s, kCwd, kAny, kSave, *fs, Policy());
        QCOMPARE(r.kind, Typed::Remote);   // "verifying...": nothing was decided
        r = resolveTyped(u"slow.txt"_s, kCwd, kOne, kOpen, *fs, Policy());
        QCOMPARE(r.kind, Typed::Remote);
        fs->hang.insert(u"/home/u/docs"_s);   // the PARENT hangs
        r = resolveTyped(u"other.txt"_s, kCwd, kAny, kSave, *fs, Policy());
        QCOMPARE(r.kind, Typed::Remote);
    }
    void resolveListLimitsTheNumberOfNames() {
        QScopedPointer<FakeFs> fs(makeTree());
        Policy p;
        p.maxTypedNames = 3;
        auto l = resolveTypedList({u"a.txt"_s, u"relatorio.txt"_s}, kCwd, kMany, kOpen, *fs, p);
        QCOMPARE(l.size(), 2);
        QCOMPARE(l[0].path, u"/home/u/docs/a.txt"_s);
        QCOMPARE(l[1].path, u"/home/u/docs/relatorio.txt"_s);
        l = resolveTypedList({u"a.txt"_s, u"b"_s, u"c"_s, u"d"_s}, kCwd, kMany, kOpen, *fs, p);
        QCOMPARE(l.size(), 1);
        QCOMPARE(l[0].kind, Typed::TooLong);
        QVERIFY(resolveTypedList({}, kCwd, kMany, kOpen, *fs, p).isEmpty());
    }
    void resolveWithSuffixAddsTheSuffixOnlyToANewFileName() {
        QScopedPointer<FakeFs> fs(makeTree());
        const Policy p;
        auto r = resolveTypedWithSuffix(u"novo-sem-ext"_s, kCwd, kAny, kSave, u"txt"_s, nullptr, *fs, p);
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/docs/novo-sem-ext.txt"_s);   // MEASURED (save-light)
        r = resolveTypedWithSuffix(u"sub"_s, kCwd, kAny, kSave, u"txt"_s, nullptr, *fs, p);
        QCOMPARE(r.kind, Typed::ExistingFolder);   // MEASURED: `Documentos` navigates, it does not become Documentos.txt
        QCOMPARE(r.path, u"/home/u/docs/sub"_s);
        r = resolveTypedWithSuffix(u"relatorio"_s, kCwd, kAny, kSave, u"txt"_s, nullptr, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/relatorio.txt"_s);   // the file that EXISTS after the suffix: the footer will confirm it
        r = resolveTypedWithSuffix(u"a"_s, kCwd, kAny, kSave, u"txt"_s, nullptr, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/a.txt"_s);
        r = resolveTypedWithSuffix(u"x.md"_s, kCwd, kAny, kSave, u"txt"_s, nullptr, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/x.md"_s);
        r = resolveTypedWithSuffix(u"CON"_s, kCwd, kAny, kSave, u"txt"_s, nullptr, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/CON.txt"_s);
        // Open never adds a suffix
        r = resolveTypedWithSuffix(u"a"_s, kCwd, kAny, kOpen, u"txt"_s, nullptr, *fs, p);
        QCOMPARE(r.path, u"/home/u/docs/a"_s);
        // a name that becomes a folder once the suffix is added must not navigate into it
        fs->dir(u"/home/u/docs/pasta.txt"_s);
        r = resolveTypedWithSuffix(u"pasta"_s, kCwd, kAny, kSave, u"txt"_s, nullptr, *fs, p);
        QCOMPARE(r.kind, Typed::NotAllowedHere);
        // the suffix can push the name over the limit
        r = resolveTypedWithSuffix(repeated(u"a"_s, 253), kCwd, kAny, kSave, u"txt"_s, nullptr, *fs, p);
        QCOMPARE(r.kind, Typed::TooLong);
        // wildcards and empty are passed through
        QCOMPARE(resolveTypedWithSuffix(u"*.log"_s, kCwd, kAny, kSave, u"txt"_s, nullptr, *fs, p).kind, Typed::Wildcard);
        QCOMPARE(resolveTypedWithSuffix(QString(), kCwd, kAny, kSave, u"txt"_s, nullptr, *fs, p).kind, Typed::Empty);
        // no suffix: same as resolveTyped
        QCOMPARE(resolveTypedWithSuffix(u"a"_s, kCwd, kAny, kSave, QString(), nullptr, *fs, p).path, u"/home/u/docs/a"_s);
    }

    // ======================================================================== withDefaultSuffix
    void defaultSuffixTable() {
        struct Row { QString name, suffix, want; const char* why; };
        const QList<Row> rows = {
            {u"novo-sem-ext"_s, u"txt"_s, u"novo-sem-ext.txt"_s, "MEDIDO: no extension -> added"},
            {u"CON"_s, u"txt"_s, u"CON.txt"_s, "MEDIDO"},
            {u"..."_s, u"txt"_s, u"....txt"_s, "MEDIDO: `...` + txt -> `....txt` (plain concatenation)"},
            {u"con.txt"_s, u"txt"_s, u"con.txt"_s, "MEDIDO: has it"},
            {u"a.txt"_s, u"txt"_s, u"a.txt"_s, "never duplicated"},
            {u"A.TXT"_s, u"txt"_s, u"A.TXT"_s, "case does not matter"},
            {u"a.md"_s, u"txt"_s, u"a.md"_s, "INFERIDO (known Windows rule, not measured here): another extension is kept"},
            {u".bashrc"_s, u"txt"_s, u".bashrc"_s, "ESCOLHA: a leading-dot name has the extension 'bashrc'"},
            {u"a.tar.gz"_s, u"txt"_s, u"a.tar.gz"_s, "has one"},
            {u"nome."_s, u"txt"_s, u"nome..txt"_s, "INFERIDO: concatenation, like `...`"},
            {u"x/"_s, u"txt"_s, u"x/"_s, "a folder"},
            {u"dir/name"_s, u"txt"_s, u"dir/name.txt"_s, "the LAST component decides"},
            {u"a.d/b"_s, u"txt"_s, u"a.d/b.txt"_s, "a dot in a folder is not an extension"},
            {u"a"_s, QString(), u"a"_s, "no suffix"},
            {u"a"_s, u"."_s, u"a"_s, "only a dot is no suffix"},
            {u"a"_s, u".txt"_s, u"a.txt"_s, "one leading dot is stripped"},
            {u"a"_s, u"tar.gz"_s, u"a.tar.gz"_s, "compound"},
            {u"a"_s, u"t/x"_s, u"a"_s, "SEGURANÇA: a suffix with a slash is ignored"},
            {u"a"_s, u"t\nx"_s, u"a"_s, "SEGURANÇA: a suffix with a control character is ignored"},
            {u"a"_s, u"t\u202e" u"x"_s, u"a"_s, "SEGURANÇA: bidi"},
            {QString(), u"txt"_s, QString(), "empty name stays empty"},
            {u"é"_s, u"ÉX"_s, u"é.ÉX"_s, "non ASCII"},
        };
        for(const Row& r : rows) {
            QVERIFY2(withDefaultSuffix(r.name, r.suffix, nullptr) == r.want, r.why);
        }
        const NameFilter f = filterFromWildcard(u"*.md"_s);
        QCOMPARE(withDefaultSuffix(u"a"_s, u"txt"_s, &f), u"a.txt"_s);   // the filter does not change the extension (INCERTO: not measured)
        QCOMPARE(withDefaultSuffix(u"a"_s, QString(), &f), u"a"_s);
    }

    // ======================================================================== overwritePolicy
    void overwriteTable() {
        FileFacts none;
        QCOMPARE(overwritePolicy(none, true), Overwrite::No);   // nothing there
        QCOMPARE(overwritePolicy(none, false), Overwrite::No);
        FileFacts f = FakeFs::present(FileType::Regular);
        QCOMPARE(overwritePolicy(f, true), Overwrite::AskUser);   // MEASURED: `X já existe. Deseja substituí-lo?`
        QCOMPARE(overwritePolicy(f, false), Overwrite::No);   // DontConfirmOverwrite
        f.writable = false;
        QCOMPARE(overwritePolicy(f, true), Overwrite::AskUser);   // MEASURED: read-only file asks the same question, no extra warning
        for(FileType t : {FileType::Directory, FileType::Fifo, FileType::Socket, FileType::CharDevice, FileType::BlockDevice, FileType::Other}) {
            FileFacts s = FakeFs::present(t);
            QCOMPARE(overwritePolicy(s, true), Overwrite::Refuse);
            QCOMPARE(overwritePolicy(s, false), Overwrite::Refuse);   // confirmation off does not make a folder replaceable
        }
        FileFacts toFile = FakeFs::present(FileType::Symlink);
        toFile.targetType = FileType::Regular;
        QCOMPARE(overwritePolicy(toFile, true), Overwrite::AskUser);
        QCOMPARE(overwritePolicy(toFile, false), Overwrite::No);
        FileFacts toDir = toFile;
        toDir.targetType = FileType::Directory;
        toDir.symlinkToDirectory = true;
        QCOMPARE(overwritePolicy(toDir, true), Overwrite::Refuse);
        FileFacts toDirOldStyle = FakeFs::present(FileType::Symlink);   // a fake that only sets symlinkToDirectory
        toDirOldStyle.symlinkToDirectory = true;
        QCOMPARE(overwritePolicy(toDirOldStyle, true), Overwrite::Refuse);
        FileFacts toFifo = toFile;
        toFifo.targetType = FileType::Fifo;
        QCOMPARE(overwritePolicy(toFifo, true), Overwrite::Refuse);
        FileFacts dangling = FakeFs::present(FileType::Symlink);
        dangling.danglingLink = true;
        QCOMPARE(overwritePolicy(dangling, true), Overwrite::Refuse);   // SECURITY: writing through it would create the target elsewhere
        QCOMPARE(overwritePolicy(dangling, false), Overwrite::Refuse);
        FileFacts unknown = FakeFs::present(FileType::Regular);
        unknown.inconclusive = true;
        QCOMPARE(overwritePolicy(unknown, false), Overwrite::Refuse);   // nothing was decided: never "go ahead"
    }
    void overwriteCaseDifferenceIsAnotherFileOnLinux() {
        // MEASURED on Windows: RELATORIO.TXT asks about relatorio.txt. CHOICE on Linux: another file, no question.
        QScopedPointer<FakeFs> fs(makeTree());
        const auto r = resolveTyped(u"RELATORIO.TXT"_s, kCwd, kAny, kSave, *fs, Policy());
        QCOMPARE(r.kind, Typed::File);
        QCOMPARE(r.path, u"/home/u/docs/RELATORIO.TXT"_s);
        QCOMPARE(overwritePolicy(fs->lstat(r.path), true), Overwrite::No);
        QCOMPARE(overwritePolicy(fs->lstat(u"/home/u/docs/relatorio.txt"_s), true), Overwrite::AskUser);
    }
    void sameIdentityTable() {
        const FileFacts a = FakeFs::present(FileType::Regular);
        FileFacts b = a;
        QVERIFY(sameIdentity(a, b));
        b.size = 99;
        QVERIFY(sameIdentity(a, b));   // size is not part of the identity
        b = a;
        b.ino++;
        QVERIFY(!sameIdentity(a, b));
        b = a;
        b.dev++;
        QVERIFY(!sameIdentity(a, b));
        b = a;
        b.mtimeNs += 1;
        QVERIFY(!sameIdentity(a, b));   // one nanosecond
        b = a;
        b.type = FileType::Symlink;
        QVERIFY(!sameIdentity(a, b));
        b = a;
        b.exists = false;
        QVERIFY(!sameIdentity(a, b));
        QVERIFY(sameIdentity(FileFacts(), FileFacts()));   // both absent
        FileFacts inc = a;
        inc.inconclusive = true;
        QVERIFY(!sameIdentity(a, inc));
        QVERIFY(!sameIdentity(inc, inc));
    }

    // ======================================================================== commit (fake file system)
    void commitAcceptsNewFilesAndKeepsTheOrder() {
        QScopedPointer<FakeFs> fs(makeTree());
        const QStringList p = {u"/home/u/docs/zz.txt"_s, u"/home/u/docs/aa.txt"_s};
        const Result r = commit(p, {}, kAny, kSave, true, *fs);
        QCOMPARE(r.status, Result::Status::Accepted);
        QCOMPARE(r.paths, p);
        QVERIFY(r.toConfirm.isEmpty());
    }
    void commitAsksForAnExistingFileAndAcceptsOnlyTheSameIdentity() {
        QScopedPointer<FakeFs> fs(makeTree());
        const QString path = u"/home/u/docs/relatorio.txt"_s;
        Result r = commit({path}, {}, kAny, kSave, true, *fs);
        QCOMPARE(r.status, Result::Status::NeedsConfirmation);
        QCOMPARE(r.toConfirm, QStringList({path}));
        QVERIFY(r.paths.isEmpty());
        const Confirmation yes{path, fs->lstat(path)};
        r = commit({path}, {yes}, kAny, kSave, true, *fs);
        QCOMPARE(r.status, Result::Status::Accepted);
        QCOMPARE(r.paths, QStringList({path}));
        // the confirmation answers THAT file: another path's confirmation does not count
        r = commit({path}, {Confirmation{u"/home/u/docs/a.txt"_s, fs->lstat(u"/home/u/docs/a.txt"_s)}}, kAny, kSave, true, *fs);
        QCOMPARE(r.status, Result::Status::NeedsConfirmation);
        // confirmation switched off
        r = commit({path}, {}, kAny, kSave, false, *fs);
        QCOMPARE(r.status, Result::Status::Accepted);
    }
    void commitRechecksTheIdentityAfterTheQuestion() {
        // SECURITY (TOCTOU, section 6.2): the user said Yes to the file as it was; anything that changed it since asks again.
        struct Change { const char* what; std::function<void(FakeFs&, const QString&)> mutate; Result::Status want; };
        const QList<Change> changes = {
            {"replaced by another file (inode)", [](FakeFs& f, const QString& p) { f.lst[p].ino += 1; }, Result::Status::Changed},
            {"other device", [](FakeFs& f, const QString& p) { f.lst[p].dev += 1; }, Result::Status::Changed},
            {"modified (mtime ns)", [](FakeFs& f, const QString& p) { f.lst[p].mtimeNs += 1; }, Result::Status::Changed},
            {"turned into a symlink to a file", [](FakeFs& f, const QString& p) { f.link(p, FileType::Regular); }, Result::Status::Changed},
            {"turned into a symlink to a folder", [](FakeFs& f, const QString& p) { f.link(p, FileType::Directory); }, Result::Status::Refused},
            {"turned into a folder", [](FakeFs& f, const QString& p) { f.dir(p); }, Result::Status::Refused},
            {"turned into a FIFO", [](FakeFs& f, const QString& p) { f.add(p, FileType::Fifo); }, Result::Status::Refused},
            {"deleted meanwhile (a new file is then created by the caller)", [](FakeFs& f, const QString& p) { f.lst.remove(p); }, Result::Status::Accepted},
        };
        for(const Change& c : changes) {
            QScopedPointer<FakeFs> fs(makeTree());
            const QString path = u"/home/u/docs/relatorio.txt"_s;
            const Confirmation yes{path, fs->lstat(path)};
            c.mutate(*fs, path);
            const Result r = commit({path}, {yes}, kAny, kSave, true, *fs);
            QVERIFY2(r.status == c.want, c.what);
            if(c.want == Result::Status::Changed) {
                QCOMPARE(r.toConfirm, QStringList({path}));
                QVERIFY(r.paths.isEmpty());
            }
            if(c.want == Result::Status::Refused) {
                QVERIFY(r.paths.isEmpty());
                QVERIFY(!r.reason.isEmpty());
            }
        }
    }
    void commitRefusesWhatMayNotBeReplaced() {
        QScopedPointer<FakeFs> fs(makeTree());
        for(const QString& n : {u"sub"_s, u"fifo"_s, u"tty"_s, u"sock"_s, u"link-dir"_s, u"dangling"_s, u"link-fifo"_s}) {
            const QString path = kCwd + u"/"_s + n;
            for(bool confirm : {true, false}) {
                const Result r = commit({path}, {Confirmation{path, fs->lstat(path)}}, kAny, kSave, confirm, *fs);
                QVERIFY2(r.status == Result::Status::Refused, qPrintable(n));
                QVERIFY(r.paths.isEmpty());
            }
        }
        // one bad path refuses the whole answer: nothing partial is returned
        const Result r = commit({u"/home/u/docs/new.txt"_s, u"/home/u/docs/sub"_s}, {}, kAny, kSave, true, *fs);
        QCOMPARE(r.status, Result::Status::Refused);
        QVERIFY(r.paths.isEmpty());
    }
    void commitOpenModes() {
        QScopedPointer<FakeFs> fs(makeTree());
        QCOMPARE(commit({u"/home/u/docs/a.txt"_s}, {}, kOne, kOpen, true, *fs).status, Result::Status::Accepted);   // no overwrite question when opening
        QCOMPARE(commit({u"/home/u/docs/link-file"_s}, {}, kOne, kOpen, true, *fs).status, Result::Status::Accepted);
        QCOMPARE(commit({u"/home/u/docs/gone.txt"_s}, {}, kOne, kOpen, true, *fs).status, Result::Status::Refused);   // vanished meanwhile
        QCOMPARE(commit({u"/home/u/docs/gone.txt"_s}, {}, kAny, kOpen, true, *fs).status, Result::Status::Accepted);   // AnyFile may name a new file
        QCOMPARE(commit({u"/home/u/docs/sub"_s}, {}, kOne, kOpen, true, *fs).status, Result::Status::Refused);   // a folder is not a file
        QCOMPARE(commit({u"/home/u/docs/fifo"_s}, {}, kOne, kOpen, true, *fs).status, Result::Status::Refused);
        QCOMPARE(commit({u"/home/u/docs/dangling"_s}, {}, kOne, kOpen, true, *fs).status, Result::Status::Refused);
        QCOMPARE(commit({u"/home/u/docs/a.txt"_s, u"/home/u/docs/gone.txt"_s}, {}, kMany, kOpen, true, *fs).status, Result::Status::Refused);
        const Result many = commit({u"/home/u/docs/relatorio.txt"_s, u"/home/u/docs/a.txt"_s}, {}, kMany, kOpen, true, *fs);
        QCOMPARE(many.status, Result::Status::Accepted);
        QCOMPARE(many.paths, QStringList({u"/home/u/docs/relatorio.txt"_s, u"/home/u/docs/a.txt"_s}));
        // folder chooser
        QCOMPARE(commit({u"/home/u/docs/sub"_s}, {}, kDir, kOpen, true, *fs).status, Result::Status::Accepted);
        QCOMPARE(commit({u"/home/u/docs/link-dir"_s}, {}, kDir, kOpen, true, *fs).status, Result::Status::Accepted);
        QCOMPARE(commit({u"/home/u/docs/a.txt"_s}, {}, kDir, kOpen, true, *fs).status, Result::Status::Refused);
        QCOMPARE(commit({u"/home/u/docs/gone"_s}, {}, kDir, kOpen, true, *fs).status, Result::Status::Refused);
    }
    void commitNeverAnswersOnInconclusiveFacts() {
        QScopedPointer<FakeFs> fs(makeTree());
        fs->hang.insert(u"/home/u/docs/slow.txt"_s);
        for(auto m : {kAny, kOne}) {
            for(auto a : {kOpen, kSave}) {
                const Result r = commit({u"/home/u/docs/slow.txt"_s}, {}, m, a, false, *fs);
                QCOMPARE(r.status, Result::Status::Error);
                QVERIFY(r.paths.isEmpty());
            }
        }
        QCOMPARE(commit({}, {}, kAny, kSave, true, *fs).status, Result::Status::Error);   // nothing chosen
        QCOMPARE(commit({QString()}, {}, kAny, kSave, true, *fs).status, Result::Status::Error);
        QCOMPARE(commit({u"relativo.txt"_s}, {}, kAny, kSave, true, *fs).status, Result::Status::Error);   // only absolute paths are final
    }
    void commitMixedConfirmationsAndChanges() {
        QScopedPointer<FakeFs> fs(makeTree());
        const QString a = u"/home/u/docs/a.txt"_s, b = u"/home/u/docs/relatorio.txt"_s, c = u"/home/u/docs/new.txt"_s;
        const Confirmation ca{a, fs->lstat(a)}, cb{b, fs->lstat(b)};
        fs->lst[b].mtimeNs += 5;   // b changed after the question, a did not, c is new
        Result r = commit({c, a, b}, {ca, cb}, kAny, kSave, true, *fs);
        QCOMPARE(r.status, Result::Status::Changed);
        QCOMPARE(r.toConfirm, QStringList({b}));
        QVERIFY(r.paths.isEmpty());
        // a path asked about for the first time and one changed: both come back, status Changed
        QScopedPointer<FakeFs> fs2(makeTree());
        const Confirmation cb2{b, fs2->lstat(b)};
        fs2->lst[b].ino += 1;
        r = commit({a, b}, {cb2}, kAny, kSave, true, *fs2);
        QCOMPARE(r.status, Result::Status::Changed);
        QCOMPARE(r.toConfirm, QStringList({a, b}));
    }
    void commitKeepsTheCallersOrder() {
        QScopedPointer<FakeFs> fs(makeTree());
        const QStringList in = {u"/home/u/docs/zz"_s, u"/home/u/docs/aa"_s, u"/home/u/docs/mm"_s};
        QCOMPARE(commit(in, {}, kAny, kSave, true, *fs).paths, in);
    }

    // ======================================================================== orderForReturn
    void orderForReturnTable() {
        const QStringList typed = {u"b"_s, u"a"_s}, sel = {u"a"_s, u"b"_s, u"c"_s};
        QCOMPARE(orderForReturn(typed, sel), typed);   // what the user typed wins
        QCOMPARE(orderForReturn({}, sel), sel);   // else the selection in list order
        QCOMPARE(orderForReturn({u"a"_s, u"b"_s, u"a"_s, u"b"_s}, sel), QStringList({u"a"_s, u"b"_s}));   // no duplicates, first occurrence kept
        QCOMPARE(orderForReturn({}, {u"x"_s, u"x"_s, u"y"_s}), QStringList({u"x"_s, u"y"_s}));
        QCOMPARE(orderForReturn({}, {}), QStringList());
        QCOMPARE(orderForReturn({u"A"_s, u"a"_s}, {}), QStringList({u"A"_s, u"a"_s}));   // Linux: case differs = another file
        QCOMPARE(orderForReturn({QString(), u"a"_s}, {}), QStringList({u"a"_s}));   // empty entries never
    }

    // ======================================================================== real file system
    void realFsFactsAndLinks() {
        QTemporaryDir td;
        QVERIFY(td.isValid());
        const QString root = QFileInfo(td.path()).canonicalFilePath();
        auto put = [&](const QString& n, const char* body) {
            QFile f(root + u"/"_s + n);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(body);
        };
        put(u"f.txt"_s, "hello");
        QVERIFY(QDir(root).mkdir(u"d"_s));
        QVERIFY(QFile::link(root + u"/f.txt"_s, root + u"/lf"_s));
        QVERIFY(QFile::link(root + u"/d"_s, root + u"/ld"_s));
        QVERIFY(QFile::link(root + u"/gone"_s, root + u"/dangling"_s));
        QCOMPARE(::mkfifo(qPrintable(root + u"/fifo"_s), 0600), 0);
        QVERIFY(QFile::link(root + u"/fifo"_s, root + u"/lfifo"_s));
        const Fs& fs = Fs::real();
        auto f = fs.lstat(root + u"/f.txt"_s);
        QVERIFY(f.exists && !f.inconclusive);
        QCOMPARE(f.type, FileType::Regular);
        QCOMPARE(f.size, qint64(5));
        QVERIFY(f.readable && f.writable);
        QVERIFY(f.ino != 0 && f.mtimeNs != 0);
        QCOMPARE(fs.lstat(root + u"/d"_s).type, FileType::Directory);
        auto l = fs.lstat(root + u"/lf"_s);
        QCOMPARE(l.type, FileType::Symlink);
        QCOMPARE(l.targetType, FileType::Regular);
        QVERIFY(!l.symlinkToDirectory && !l.danglingLink);
        QCOMPARE(fs.stat(root + u"/lf"_s).type, FileType::Regular);
        l = fs.lstat(root + u"/ld"_s);
        QVERIFY(l.symlinkToDirectory);
        QCOMPARE(l.targetType, FileType::Directory);
        QCOMPARE(fs.stat(root + u"/ld"_s).type, FileType::Directory);
        l = fs.lstat(root + u"/dangling"_s);
        QCOMPARE(l.type, FileType::Symlink);
        QVERIFY(l.exists && l.danglingLink);
        QVERIFY(!fs.stat(root + u"/dangling"_s).exists);
        QCOMPARE(fs.lstat(root + u"/fifo"_s).type, FileType::Fifo);
        QCOMPARE(fs.lstat(root + u"/lfifo"_s).targetType, FileType::Fifo);
        QCOMPARE(fs.lstat(u"/dev/null"_s).type, FileType::CharDevice);
        auto m = fs.lstat(root + u"/nada"_s);
        QVERIFY(!m.exists && !m.inconclusive);   // ENOENT is an answer
        m = fs.lstat(root + u"/f.txt/x"_s);
        QVERIFY(!m.exists && !m.inconclusive);   // ENOTDIR too
        // resolveTyped on the real thing
        const Policy p;
        QCOMPARE(resolveTyped(u"f.txt"_s, root, kOne, kOpen, fs, p).kind, Typed::File);
        QCOMPARE(resolveTyped(u"ld"_s, root, kOne, kOpen, fs, p).path, root + u"/ld"_s);
        QCOMPARE(resolveTyped(u"fifo"_s, root, kOne, kOpen, fs, p).kind, Typed::NotAllowedHere);
        QCOMPARE(resolveTyped(u"/dev/null"_s, root, kOne, kOpen, fs, p).kind, Typed::NotAllowedHere);
        QCOMPARE(resolveTyped(u"dangling"_s, root, kAny, kSave, fs, p).kind, Typed::NotAllowedHere);
        QCOMPARE(resolveTyped(u"nada"_s, root, kOne, kOpen, fs, p).kind, Typed::MissingFile);
        QCOMPARE(resolveTyped(u"nada/x"_s, root, kOne, kOpen, fs, p).kind, Typed::MissingFolder);
        QCOMPARE(resolveTyped(u"a:b"_s, root, kAny, kSave, fs, p).kind, Typed::File);
        // a name with a quote, a space and accents really can be created and is found again
        put(u"a \"q\" é.txt"_s, "x");
        QCOMPARE(resolveTyped(u"a \"q\" é.txt"_s, root, kOne, kOpen, fs, p).kind, Typed::File);
    }
    void realCommitDetectsAFileSwappedAfterTheQuestion() {
        QTemporaryDir td;
        QVERIFY(td.isValid());
        const QString root = QFileInfo(td.path()).canonicalFilePath();
        const QString path = root + u"/report.txt"_s;
        auto write = [](const QString& p, const char* body) {
            QFile f(p);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(body);
        };
        write(path, "one");
        const Fs& fs = Fs::real();
        const Confirmation yes{path, fs.lstat(path)};
        QCOMPARE(commit({path}, {yes}, kAny, kSave, true, fs).status, Result::Status::Accepted);   // nothing changed
        // 1) another file takes the name (the original is renamed aside, so the inode is not reused)
        QVERIFY(QFile::rename(path, root + u"/report.old"_s));
        write(path, "two");
        Result r = commit({path}, {yes}, kAny, kSave, true, fs);
        QCOMPARE(r.status, Result::Status::Changed);
        QCOMPARE(r.toConfirm, QStringList({path}));
        // 2) a symlink takes the name (the classic /tmp attack): type and inode differ
        const Confirmation yes2{path, fs.lstat(path)};
        QVERIFY(QFile::remove(path));
        write(root + u"/victim.txt"_s, "precious");
        QVERIFY(QFile::link(root + u"/victim.txt"_s, path));
        r = commit({path}, {yes2}, kAny, kSave, true, fs);
        QCOMPARE(r.status, Result::Status::Changed);
        QVERIFY(r.paths.isEmpty());
        // 3) same name, content touched later: the mtime (ns) tells
        QVERIFY(QFile::remove(path));
        write(path, "three");
        const Confirmation yes3{path, fs.lstat(path)};
        struct timespec ts[2] = {{0, UTIME_OMIT}, {time_t(yes3.facts.mtimeNs / 1000000000 + 5), 123}};
        QCOMPARE(::utimensat(AT_FDCWD, qPrintable(path), ts, AT_SYMLINK_NOFOLLOW), 0);
        QCOMPARE(commit({path}, {yes3}, kAny, kSave, true, fs).status, Result::Status::Changed);
        // 4) turned into a folder after the question
        const Confirmation yes4{path, fs.lstat(path)};
        QVERIFY(QFile::remove(path));
        QVERIFY(QDir(root).mkdir(u"report.txt"_s));
        QCOMPARE(commit({path}, {yes4}, kAny, kSave, true, fs).status, Result::Status::Refused);
    }
    void realFsDoesNotTouchARemoteMountAndNeverBlocksTheCaller() {
        Environment env;
        env.isRemoteMount = [](const QString& p) { return p.startsWith(u"/mnt/net"_s); };
        setEnvironment(env);
        std::atomic<int> probes{0};
        setRealFsProbeHookForTesting([&probes]() { probes++; });
        auto f = Fs::real().lstat(u"/mnt/net/x"_s);
        QVERIFY(f.inconclusive && !f.exists);
        QCOMPARE(probes.load(), 0);   // not even a worker thread
        auto l = Fs::real().list(u"/mnt/net"_s, 100);
        QVERIFY(l.remote);
        QVERIFY(l.names.isEmpty());
        QCOMPARE(probes.load(), 0);
        setRealFsProbeHookForTesting(nullptr);
        // a local path whose system call hangs: the caller gets `inconclusive` after the deadline, not after the hang
        setEnvironment(Environment());
        setRealFsTimeoutMs(200);
        setRealFsProbeHookForTesting([]() { QThread::msleep(1500); });
        QElapsedTimer t;
        t.start();
        f = Fs::real().lstat(u"/tmp"_s);
        const qint64 ms = t.elapsed();
        QVERIFY2(f.inconclusive && !f.exists, "hung call must be inconclusive");
        QVERIFY2(ms >= 150 && ms < 1200, qPrintable(QString::number(ms)));
        t.restart();
        l = Fs::real().list(u"/tmp"_s, 10);
        QVERIFY(l.timedOut);
        QVERIFY2(t.elapsed() < 1200, qPrintable(QString::number(t.elapsed())));
        t.restart();
        const auto r = resolveTyped(u"/tmp/x"_s, u"/tmp"_s, kAny, kSave, Fs::real(), Policy());
        QCOMPARE(r.kind, Typed::Remote);   // "verifying", never "does not exist"
        QVERIFY(t.elapsed() < 1200);
        QThread::msleep(1600);   // let the detached workers end before the next slot
    }
    void realFsDoesNotPileUpThreadsOnAHungFolder() {
        // SECURITY: Enter held down on a dead mount = many calls whose system call never returns: the number of workers is capped
        setEnvironment(Environment());
        setRealFsTimeoutMs(20);
        std::atomic<int> probes{0};
        setRealFsProbeHookForTesting([&probes]() {
            probes++;
            QThread::msleep(1200);
        });
        QElapsedTimer t;
        t.start();
        int inconclusive = 0;
        for(int i = 0; i < 80; ++i) {
            const FileFacts f = Fs::real().lstat(u"/tmp"_s);
            inconclusive += f.inconclusive ? 1 : 0;
        }
        QCOMPARE(inconclusive, 80);   // every one of them said "I could not find out"
        QVERIFY2(probes.load() <= 32, qPrintable(QString::number(probes.load())));   // and no more than 32 threads were ever started
        QVERIFY2(t.elapsed() < 2000, qPrintable(QString::number(t.elapsed())));
        QThread::msleep(1500);   // the workers end
        setRealFsProbeHookForTesting(nullptr);
        setRealFsTimeoutMs(1500);
        QVERIFY(!Fs::real().lstat(u"/tmp"_s).inconclusive);   // and the cap is released
    }
    void realFsListIsBoundedAndSane() {
        QTemporaryDir td;
        QVERIFY(td.isValid());
        for(int i = 0; i < 25; ++i) {
            QFile f(td.path() + u"/f%1"_s.arg(i));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        auto l = Fs::real().list(td.path(), 100);
        QCOMPARE(l.names.size(), 25);
        QVERIFY(!l.truncated && !l.timedOut && !l.remote);
        QVERIFY(l.names.contains(u"f7"_s) && !l.names.contains(u"."_s) && !l.names.contains(u".."_s));
        l = Fs::real().list(td.path(), 10);
        QCOMPARE(l.names.size(), 10);
        QVERIFY(l.truncated);
        l = Fs::real().list(td.path() + u"/nada"_s, 10);
        QVERIFY(l.names.isEmpty() && !l.timedOut);
    }
};

QTEST_APPLESS_MAIN(TstFdCore)
#include "tst_fdcore.moc"
