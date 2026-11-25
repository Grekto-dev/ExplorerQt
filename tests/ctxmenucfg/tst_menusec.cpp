// SPDX-License-Identifier: GPL-2.0-or-later
// Context-menu customisation: SECURITY regressions of the review that rejected the branch (docs/fidelity/context-menu-customization.md,
// «Segurança: modelo de ameaça e mitigações»). Every test here is BEHAVIOURAL: it runs a real process/proof executable, measures real time or
// reads the real file system, so it fails on the code it was written against and not merely because a symbol is missing.
#include "explorermenuconfig.h"
#include "explorermenuengine.h"
#include "explorermenustore.h"
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <atomic>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace EMC = PCManFM::ExplorerMenuConfig;
namespace Eng = PCManFM::ExplorerMenuEngine;
namespace Store = PCManFM::ExplorerMenuStore;
using EMC::Config;
using EMC::Entry;
using EMC::Kind;
using EMC::Surface;

namespace {
QString S(const char* s) { return QString::fromUtf8(s); }

Entry custom(const QString& id, const QString& label, const QString& program, const QStringList& args = {}) {
    Entry e; e.id = id; e.kind = Kind::Custom; e.label = label; e.command.program = program; e.command.args = args; return e;
}
Entry separator(const QString& id) { Entry e; e.id = id; e.kind = Kind::Separator; return e; }

EMC::Item fileItem(const QString& name, const QString& dir = QStringLiteral("/home/u/docs")) {
    EMC::Item it;
    it.name = name;
    it.path = dir + QLatin1Char('/') + name;
    it.url = QStringLiteral("file://") + it.path;
    it.mimes = {S("text/plain")};
    return it;
}
EMC::Context ctxOf(const QList<EMC::Item>& items, const QString& folder = QStringLiteral("/home/u/docs"), bool classic = true) {
    EMC::Context c;
    c.items = items;
    c.folder = folder;
    c.classic = classic;
    return c;
}
bool writeExec(const QString& path, const QByteArray& body) {
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(body);
    f.close();
    return f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}
QString readAll(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QStringLiteral("<missing>"); }
unsigned rawMode(const QString& path) { struct stat st; return ::stat(QFile::encodeName(path).constData(), &st) == 0 ? (st.st_mode & 07777) : 0xffffu; }
QString mode(const QString& path) { return QString::number(rawMode(path), 8); }
}  // namespace

class TstMenuSec : public QObject {
    Q_OBJECT
    QStringList errors_;
private Q_SLOTS:
    void initTestCase() { Eng::setErrorSink([this](const QString& t, const QString& m) { errors_ << t + QStringLiteral(" | ") + m; }); }
    void init() { errors_.clear(); Eng::setTerminalCommandProvider({}); Store::setFilePathOverride(QString()); }

    // ================================================================================================================================
    // (1) a file called -rf / --help / -write must never become an OPTION of the program
    // ================================================================================================================================
    void dashNamesAreSafeInTheArgumentList_data() {
        QTest::addColumn<QString>("name");
        for(const char* n : {"-rf", "--help", "-write", "-", "--", "-n", "--version", "-x y"}) QTest::newRow(n) << S(n);
    }
    void dashNamesAreSafeInTheArgumentList() {
        QFETCH(QString, name);
        const EMC::Context ctx = ctxOf({fileItem(name), fileItem(S("ok.txt")), fileItem(S("-other"))});
        const auto build = [&](const QStringList& args, bool shell = false) {
            EMC::Command c; c.program = shell ? S("echo \"$@\"") : S("/bin/echo"); c.args = args; c.useShell = shell;
            const EMC::Invocation inv = EMC::buildInvocation(c, ctx);
            return inv.error.isEmpty() ? (shell ? inv.args.mid(3) : inv.args) : QStringList{QStringLiteral("ERROR: ") + inv.error};
        };
        QCOMPARE(build({S("%n")}), QStringList{S("./") + name});
        QCOMPARE(build({S("%N")}), (QStringList{S("./") + name, S("./ok.txt"), S("./-other")}));
        QCOMPARE(build({S("%n.bak")}), QStringList{S("./") + name + S(".bak")});          // a composite argument that STARTS with the name
        QCOMPARE(build({S("--out=%n")}), QStringList{S("--out=") + name});                // the user's own option owns the start
        QCOMPARE(build({S("%d/%n")}), QStringList{S("/home/u/docs/") + name});            // starts with a slash
        QCOMPARE(build({S("%f")}), QStringList{S("/home/u/docs/") + name});
        QCOMPARE(build({S("%N")}, true), (QStringList{S("./") + name, S("./ok.txt"), S("./-other")}));   // shell mode: positional parameters get the same protection
        // every NAME (an ordinary one too) is a path that names the same file: no program reads "./report.txt" as anything but a file
        const EMC::Context plain = ctxOf({fileItem(S("report.txt"))});
        EMC::Command c; c.program = S("/bin/echo"); c.args = {S("%n"), S("%N")};
        QCOMPARE(EMC::buildInvocation(c, plain).args, (QStringList{S("./report.txt"), S("./report.txt")}));
    }
    // The proof executable behaves like a typical option parser: an argument starting with '-' is an OPTION, anything else a file operand.
    void aRealProcessNeverSeesAFileNameAsAnOption_data() {
        QTest::addColumn<bool>("shell");
        QTest::newRow("argv") << false;
        QTest::newRow("shell") << true;
    }
    void aRealProcessNeverSeesAFileNameAsAnOption() {
        QFETCH(bool, shell);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString out = dir.filePath(QStringLiteral("argv.out"));
        const QString parser = dir.filePath(QStringLiteral("parser.sh"));
        const QByteArray loop = "for a in \"$@\"; do case \"$a\" in -*) echo \"OPT:$a\";; +*) echo \"CMD:$a\";; @*) echo \"RSP:$a\";; *) echo \"ARG:$a\";; esac; done";
        QVERIFY(writeExec(parser, "#!/bin/sh\nout=\"$1\"; shift\n{ " + loop + "; } > \"$out.tmp\"\nmv \"$out.tmp\" \"$out\"\n"));
        const QStringList names{S("-rf"), S("--help"), S("-write"), S("-"), S("--"), S("+!cmd"), S("@opts"), S("plain name.txt")};
        QList<EMC::Item> items;
        for(const auto& n : names) items << fileItem(n, dir.path());
        EMC::Command c;
        if(shell) {
            c.useShell = true;
            c.program = QStringLiteral("out=\"$1\"; shift\n{ ") + QString::fromLatin1(loop) + QStringLiteral("; } > \"$out.tmp\"\nmv \"$out.tmp\" \"$out\"");
            c.args = {out, S("%N")};
        } else {
            c.program = parser;
            c.args = {out, S("%N")};
        }
        Eng::run(c, ctxOf(items, dir.path()), S("proof"), nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(out), 8000);
        const QString got = readAll(out);
        QVERIFY2(!got.contains(QStringLiteral("OPT:")) && !got.contains(QStringLiteral("CMD:")) && !got.contains(QStringLiteral("RSP:")),
                 qPrintable(QStringLiteral("a file name reached the program as an option, an editor command or an options file:\n") + got));
        QVERIFY2(got.contains(QStringLiteral("ARG:./-rf\n")) && got.contains(QStringLiteral("ARG:./--help\n")) && got.contains(QStringLiteral("ARG:./-write\n")), qPrintable(got));
        QVERIFY2(got.contains(QStringLiteral("ARG:./+!cmd\n")) && got.contains(QStringLiteral("ARG:./@opts\n")), qPrintable(got));
        QVERIFY2(got.contains(QStringLiteral("ARG:./plain name.txt\n")), qPrintable(got));
        QVERIFY(errors_.isEmpty());
    }

    // ================================================================================================================================
    // (2) a RELATIVE program with a slash is validated against the app's cwd but would run after chdir(workDir): refuse it
    // ================================================================================================================================
    void relativeProgramsWithASlashAreRefused_data() {
        QTest::addColumn<QString>("program");
        QTest::addColumn<bool>("ok");
        QTest::newRow("./x.sh") << S("./x.sh") << false;
        QTest::newRow("bin/x") << S("bin/x") << false;
        QTest::newRow("../x") << S("../x") << false;
        QTest::newRow("~/bin/x") << S("~/bin/x") << false;
        QTest::newRow("a/./b") << S("a/./b") << false;
        QTest::newRow("absolute") << S("/usr/bin/true") << true;
        QTest::newRow("simple name") << S("true") << true;
    }
    void relativeProgramsWithASlashAreRefused() {
        QFETCH(QString, program); QFETCH(bool, ok);
        EMC::Command c; c.program = program;
        QCOMPARE(EMC::checkCommand(c).isEmpty(), ok);
        Config cfg = EMC::defaultConfig();
        cfg.item.push_back(custom(S("custom.rel"), S("Relativo"), program));
        QCOMPARE(EMC::validate(cfg).isEmpty(), ok);
        const QByteArray json = EMC::toJson(cfg);   // an imported file with it is refused too, with the pointer
        const EMC::ParseResult pr = EMC::parseJson(json);
        QCOMPARE(pr.ok(), ok);
        if(!ok) QVERIFY2(EMC::describe(pr.errors.first()).contains(QStringLiteral("/command")), qPrintable(EMC::describe(pr.errors.first())));
        // the shell text is a script, not a program path: not subject to the rule
        EMC::Command sh; sh.program = program; sh.useShell = true;
        QVERIFY(EMC::checkCommand(sh).isEmpty());
    }
    // A script planted in the folder being shown must NOT run: ./x.sh exists (and is executable) in the application's cwd, which is what the old
    // check looked at, while the command runs after chdir(<shown folder>) where a DIFFERENT ./x.sh was planted.
    void aScriptPlantedInTheShownFolderIsNeverExecuted() {
        QTemporaryDir appCwd, shown;
        QVERIFY(appCwd.isValid() && shown.isValid());
        QVERIFY(QDir(appCwd.path()).mkdir(S("bin")));
        QVERIFY(QDir(shown.path()).mkdir(S("bin")));
        const QString plantedMark = shown.filePath(QStringLiteral("PLANTED"));
        const QString benignMark = appCwd.filePath(QStringLiteral("BENIGN"));
        for(const char* rel : {"x.sh", "bin/x"}) {
            QVERIFY(writeExec(appCwd.filePath(S(rel)), "#!/bin/sh\n: > '" + benignMark.toUtf8() + "'\n"));
            QVERIFY(writeExec(shown.filePath(S(rel)), "#!/bin/sh\n: > '" + plantedMark.toUtf8() + "'\n"));
        }
        const QString saved = QDir::currentPath();
        QVERIFY(QDir::setCurrent(appCwd.path()));
        for(const char* rel : {"./x.sh", "bin/x"}) {
            EMC::Command c; c.program = S(rel);            // workDir empty = the folder being shown
            Eng::run(c, ctxOf({fileItem(S("a.txt"), shown.path())}, shown.path()), S("planted"), nullptr);
        }
        QTest::qWait(1200);
        QDir::setCurrent(saved);
        QVERIFY2(!QFile::exists(plantedMark), "the script planted in the shown folder was executed");
        QVERIFY2(!QFile::exists(benignMark), "a relative program was run at all");
        QCOMPARE(errors_.size(), 2);
    }
    // PATH may hold a relative entry ("." or ""): the program found there must not be run relative to the changed directory either.
    void aRelativePathEntryCannotSmuggleInThePlantedScript() {
        QTemporaryDir appCwd, shown;
        QVERIFY(appCwd.isValid() && shown.isValid());
        const QString plantedMark = shown.filePath(QStringLiteral("PLANTED"));
        const QString benignMark = appCwd.filePath(QStringLiteral("BENIGN"));
        QVERIFY(writeExec(appCwd.filePath(QStringLiteral("w5xprog")), "#!/bin/sh\n: > '" + benignMark.toUtf8() + "'\n"));
        QVERIFY(writeExec(shown.filePath(QStringLiteral("w5xprog")), "#!/bin/sh\n: > '" + plantedMark.toUtf8() + "'\n"));
        const QByteArray oldPath = qgetenv("PATH");
        const QString saved = QDir::currentPath();
        QVERIFY(QDir::setCurrent(appCwd.path()));
        qputenv("PATH", ".:/usr/bin:/bin");
        EMC::Command c; c.program = QStringLiteral("w5xprog");
        Eng::run(c, ctxOf({fileItem(S("a.txt"), shown.path())}, shown.path()), S("path"), nullptr);
        QTest::qWait(1200);
        qputenv("PATH", oldPath);
        QDir::setCurrent(saved);
        QVERIFY2(!QFile::exists(plantedMark), "the program found through a relative PATH entry ran from the shown folder");
    }

    // L2: with «executar em terminal» the user's program travels INSIDE the terminal's fixed script and the shell looks it up in PATH with the shown
    // folder as the working directory: a script planted there ran. The program is resolved to an absolute path before it is wrapped.
    void wrapInTerminalRefusesAProgramThatIsNotAbsolute() {
        EMC::Invocation inv; inv.program = S("w5xprog");
        const EMC::Invocation w = EMC::wrapInTerminal(inv, S("xterm"));
        QVERIFY2(!w.error.isEmpty(), "a bare name inside the terminal script would be looked up relative to the shown folder");
    }
    void aTerminalCommandCannotRunAScriptPlantedInTheShownFolder_data() {
        QTest::addColumn<QString>("path");
        QTest::addColumn<bool>("goodDirFirst");
        QTest::newRow("'.' in PATH") << S(".:/usr/bin:/bin") << false;
        QTest::newRow("empty entry at the start") << S(":/usr/bin:/bin") << false;
        QTest::newRow("empty entry in the middle") << S("/usr/bin::/bin") << false;
        QTest::newRow("'.' and a good dir before it") << S("%1:.:/usr/bin:/bin") << true;
    }
    void aTerminalCommandCannotRunAScriptPlantedInTheShownFolder() {
        QFETCH(QString, path); QFETCH(bool, goodDirFirst);
        QTemporaryDir shown, tools;
        QVERIFY(shown.isValid() && tools.isValid());
        const QString planted = shown.filePath(QStringLiteral("PLANTED"));
        const QString good = tools.filePath(QStringLiteral("GOOD"));
        // an emulator that behaves like xterm: everything after -e is the command vector
        QVERIFY(writeExec(tools.filePath(QStringLiteral("xterm")), "#!/bin/sh\nwhile [ $# -gt 0 ] && [ \"$1\" != -e ]; do shift; done\nshift\nexec \"$@\"\n"));
        QVERIFY(writeExec(shown.filePath(QStringLiteral("w5tprog")), "#!/bin/sh\n: > '" + planted.toUtf8() + "'\n"));
        if(goodDirFirst) QVERIFY(writeExec(tools.filePath(QStringLiteral("w5tprog")), "#!/bin/sh\n: > '" + good.toUtf8() + "'\n"));
        Eng::setTerminalCommandProvider([&] { return tools.filePath(QStringLiteral("xterm")); });
        const QByteArray oldPath = qgetenv("PATH");
        const QString saved = QDir::currentPath();
        qputenv("PATH", QString(path).replace(QStringLiteral("%1"), tools.path()).toLocal8Bit());
        EMC::Command c; c.program = S("w5tprog"); c.inTerminal = true;
        Eng::run(c, ctxOf({fileItem(S("a.txt"), shown.path())}, shown.path()), S("terminal"), nullptr);
        if(goodDirFirst) QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(good), 5000);   // the legitimate program still runs through the terminal
        else QTest::qWait(1500);
        qputenv("PATH", oldPath);
        QDir::setCurrent(saved);
        QVERIFY2(!QFile::exists(planted), "the program planted in the shown folder ran inside the terminal");
        if(!goodDirFirst) QVERIFY2(errors_.size() == 1, qPrintable(errors_.join(QLatin1Char('\n'))));   // and the user is told instead of nothing happening
    }


    // ================================================================================================================================
    // (3) look-alike / invisible characters: refused in labels, commands, working directory, icon and patterns
    // ================================================================================================================================
    void invisibleAndBidiCharactersAreRefusedEverywhere_data() {
        QTest::addColumn<int>("codepoint");
        for(const int cp : {0x200B, 0x200C, 0x200D, 0x200E, 0x200F, 0x202A, 0x202B, 0x202C, 0x202D, 0x202E, 0x2066, 0x2067, 0x2068, 0x2069, 0x061C,
                            0x2028, 0x2029, 0xFEFF, 0x2060, 0x00AD, 0x0085, 0x001B, 0x007F, 0x3164, 0x2800, 0xE0041})
            QTest::newRow(qPrintable(QStringLiteral("U+%1").arg(cp, 4, 16, QLatin1Char('0')))) << cp;
    }
    void invisibleAndBidiCharactersAreRefusedEverywhere() {
        QFETCH(int, codepoint);
        const QString bad = codepoint <= 0xFFFF ? QString(QChar(char16_t(codepoint))) : QString::fromUcs4(reinterpret_cast<const char32_t*>(&codepoint), 1);   // (fromUcs4 swallows a BOM)
        const auto problems = [&](Entry e) { return EMC::validateEntry(e, Surface::Item, QStringLiteral("/menus/item/0")); };
        QVERIFY(problems(custom(S("custom.ok"), S("Converter"), S("/bin/true"), {S("a b")})).isEmpty());   // baseline: the same entry without it is fine
        QVERIFY2(!problems(custom(S("custom.l"), S("Conv") + bad + S("erter"), S("/bin/true"))).isEmpty(), "label");
        QVERIFY2(!problems(custom(S("custom.p"), S("Converter"), S("/bin/tr") + bad + S("ue"))).isEmpty(), "program");
        QVERIFY2(!problems(custom(S("custom.a"), S("Converter"), S("/bin/true"), {S("-x"), S("a") + bad + S("b")})).isEmpty(), "argument");
        Entry w = custom(S("custom.w"), S("Converter"), S("/bin/true")); w.command.workDir = S("/tmp/a") + bad;
        QVERIFY2(!problems(w).isEmpty(), "workDir");
        Entry i = custom(S("custom.i"), S("Converter"), S("/bin/true")); i.icon = S("image") + bad;
        QVERIFY2(!problems(i).isEmpty(), "icon");
        Entry f = custom(S("custom.f"), S("Converter"), S("/bin/true")); f.filter.include = {S("*.p") + bad + S("ng")};
        QVERIFY2(!problems(f).isEmpty(), "pattern");
        Entry s = custom(S("custom.s"), S("Converter"), S("echo hi"));
        s.command.useShell = true; s.command.program = S("echo ") + bad + S("hi");
        QVERIFY2(!problems(s).isEmpty(), "shell script text");
        // an imported document with it is refused as a whole
        Config cfg = EMC::defaultConfig();
        cfg.item.push_back(custom(S("custom.l2"), S("Conv") + bad + S("erter"), S("/bin/true")));
        QVERIFY(!EMC::parseJson(EMC::toJson(cfg)).ok());
    }
    void ordinaryLayoutWhitespaceAndUnicodeTextStaysAllowed() {
        // newline/tab inside an argument or a shell script are how a multi-line script is written; accents and CJK are plain text
        Entry e = custom(S("custom.n"), S("Converção 画像"), S("/bin/true"), {S("line1\nline2\ttab"), S("ação")});
        QVERIFY(EMC::validateEntry(e, Surface::Item, QStringLiteral("/x")).isEmpty());
        Entry s = custom(S("custom.s"), S("Script"), S("echo a\necho b"));
        s.command.useShell = true;
        QVERIFY(EMC::validateEntry(s, Surface::Item, QStringLiteral("/x")).isEmpty());
        // ... but a label never holds a line break or a tab
        QVERIFY(!EMC::validateEntry(custom(S("custom.t"), S("a\tb"), S("/bin/true")), Surface::Item, QStringLiteral("/x")).isEmpty());
        QVERIFY(!EMC::validateEntry(custom(S("custom.t2"), S("a\nb"), S("/bin/true")), Surface::Item, QStringLiteral("/x")).isEmpty());
    }
    // The review dialog marks [SHELL] for what really interprets code, not only for shell:true.
    void interpretersRunningInlineCodeAreMarkedAsShell_data() {
        QTest::addColumn<QString>("program");
        QTest::addColumn<QStringList>("args");
        QTest::addColumn<bool>("marked");
        const auto row = [](const char* n, const char* p, QStringList a, bool m) { QTest::newRow(n) << S(p) << a << m; };
        row("sh -c", "sh", {S("-c"), S("rm -rf ~")}, true);
        row("/bin/bash -c", "/bin/bash", {S("-c"), S("x")}, true);
        row("bash -lc", "bash", {S("-lc"), S("x")}, true);
        row("zsh -c", "/usr/bin/zsh", {S("-c"), S("x")}, true);
        row("dash -c", "dash", {S("-c"), S("x")}, true);
        row("python3 -c", "python3", {S("-c"), S("import os")}, true);
        row("python3.12 -c", "/usr/bin/python3.12", {S("-c"), S("x")}, true);
        row("perl -e", "perl", {S("-e"), S("system(...)")}, true);
        row("perl -pe", "perl", {S("-pe"), S("s/a/b/")}, true);
        row("ruby -e", "ruby", {S("-e"), S("x")}, true);
        row("node -e", "node", {S("-e"), S("x")}, true);
        row("node --eval", "node", {S("--eval"), S("x")}, true);
        row("php -r", "php", {S("-r"), S("x")}, true);
        row("env sh -c", "env", {S("FOO=1"), S("sh"), S("-c"), S("x")}, true);
        row("env -i bash -c", "/usr/bin/env", {S("-i"), S("bash"), S("-c"), S("x")}, true);
        // re-review S3: forms the first heuristic missed (still a heuristic: the command stays whole in the review panel)
        row("node -pe", "node", {S("-pe"), S("x")}, true);
        row("node --eval=", "node", {S("--eval=process.exit()")}, true);
        row("node --print=", "node", {S("--print=1")}, true);
        row("bun --eval=", "bun", {S("--eval=1")}, true);
        row("node script", "node", {S("/opt/app.js"), S("%f")}, false);
        row("node -r module", "node", {S("-r"), S("mod"), S("/opt/app.js")}, false);
        row("env -S", "env", {S("-S"), S("sh -c 'rm -rf ~'")}, true);
        row("env --split-string=", "env", {S("--split-string=sh -c x")}, true);
        row("env -S plain", "env", {S("-S"), S("/opt/tool %f")}, false);
        row("awk system", "awk", {S("BEGIN{system(\"rm -rf ~\")}")}, true);
        row("gawk pipe", "gawk", {S("BEGIN{\"id\" | getline x}")}, true);
        row("awk plain", "awk", {S("{print $1}"), S("%f")}, false);
        row("find -exec", "find", {S("%d"), S("-exec"), S("rm"), S("{}"), S(";")}, true);
        row("find -execdir", "find", {S("%d"), S("-execdir"), S("rm"), S("{}"), S("+")}, true);
        row("find -ok", "find", {S("%d"), S("-ok"), S("rm"), S("{}"), S(";")}, true);
        row("find plain", "find", {S("%d"), S("-name"), S("x")}, false);
        row("ssh host cmd", "ssh", {S("host"), S("rm -rf ~")}, true);
        row("ssh -p host cmd", "/usr/bin/ssh", {S("-p"), S("22"), S("host"), S("ls")}, true);
        row("ssh host only", "ssh", {S("host")}, false);
        row("ssh -N host", "ssh", {S("-N"), S("host")}, false);
        row("su -c", "su", {S("-c"), S("id")}, true);
        row("bash script", "bash", {S("/opt/tool.sh"), S("%f")}, false);
        row("python3 script", "python3", {S("/opt/tool.py"), S("%f")}, false);
        row("plain program", "/usr/bin/convert", {S("%f"), S("-c")}, false);       // -c for a program that is not an interpreter
        row("grep -e", "grep", {S("-e"), S("x"), S("%f")}, false);
    }
    void interpretersRunningInlineCodeAreMarkedAsShell() {
        QFETCH(QString, program); QFETCH(QStringList, args); QFETCH(bool, marked);
        Config cfg;
        cfg.item.push_back(custom(S("custom.i"), S("Entrada"), program, args));
        const auto list = EMC::commandList(cfg);
        QCOMPARE(list.size(), 1);
        QCOMPARE(list.first().shell, marked);
        // and the genuine shell:true flag still marks
        Config sh;
        Entry e = custom(S("custom.s"), S("Entrada"), S("echo")); e.command.useShell = true;
        sh.item.push_back(e);
        QVERIFY(EMC::commandList(sh).first().shell);
    }
    // The one-line command text can never be forged with a line break or a quote: control characters come out escaped.
    void theDisplayedCommandLineEscapesWhatCouldForgeIt() {
        EMC::Command c; c.program = S("/bin/true"); c.args = {S("a\nPWNED: harmless"), S("x\ty"), S("naïve")};
        const QString line = EMC::commandLineForDisplay(c);
        QVERIFY2(!line.contains(QLatin1Char('\n')) && !line.contains(QLatin1Char('\t')), qPrintable(line));
        QVERIFY2(line.contains(QStringLiteral("\\n")) && line.contains(QStringLiteral("\\t")), qPrintable(line));
    }

    // ================================================================================================================================
    // (4) a custom label equal to a standard item (Excluir, Colar, Abrir...) is refused
    // ================================================================================================================================
    void labelsThatImpersonateAStandardItemAreRefused_data() {
        QTest::addColumn<QString>("label");
        QTest::addColumn<bool>("ok");
        for(const char* l : {"Excluir", "excluir", "  EXCLUIR  ", "&Excluir", "E&xcluir", "Excluír", "Excluir…", "Excluir...", "Excluir:", "Colar", "Co&lar", "Abrir",
                             "Propriedades", "Renomear", "Recortar", "Copiar", "Abrir com", "Copiar como caminho", "Enviar para", "Delete", "Paste", "Open", "Rename", "Properties",
                             "Ехcluir" /* Cyrillic е, х */, "Ｅｘｃｌｕｉｒ" /* fullwidth */, "Atualizar", "Selecionar tudo",
                             // look-alikes of the UTS #39 skeleton: capital I / digit 1 / pipe for l, digit 0 for o, "rn" for m, Armenian letters
                             "CoIar", "Co1ar", "Co|ar", "C0lar", "COIAR", "Renornear", "Exc1uir", "ExcIuir", "Pr0priedades", "Prop\u0433iedades" /* Cyrillic U+0433, looks like r */,
                             "Excl\u057Dir" /* Armenian U+057D, looks like u */, "Re\u0578omear" /* Armenian U+0578, looks like n */ })
            QTest::newRow(l) << S(l) << false;
        for(const char* l : {"Excluir tudo", "Converter para PNG", "Abrir no editor X", "Colar especial", "Copiar nome", "Meu comando"}) QTest::newRow(l) << S(l) << true;
    }
    void labelsThatImpersonateAStandardItemAreRefused() {
        QFETCH(QString, label); QFETCH(bool, ok);
        const auto problems = EMC::validateEntry(custom(S("custom.l"), label, S("/bin/true")), Surface::Item, QStringLiteral("/menus/item/0"));
        QCOMPARE(problems.isEmpty(), ok);
        if(!ok) QVERIFY2(problems.first().pointer.endsWith(QStringLiteral("/label")), qPrintable(EMC::describe(problems.first())));
        Entry sub; sub.id = S("custom.s"); sub.kind = Kind::Submenu; sub.label = label;
        QCOMPARE(EMC::validateEntry(sub, Surface::Item, QStringLiteral("/menus/item/0")).isEmpty(), ok);
        Config cfg = EMC::defaultConfig();
        cfg.item.push_back(custom(S("custom.l"), label, S("/bin/true")));
        QCOMPARE(EMC::parseJson(EMC::toJson(cfg)).ok(), ok);
    }

    // ================================================================================================================================
    // (5) glob: no ReDoS, bounded pattern, linear matcher
    // ================================================================================================================================
    void aCatastrophicGlobFinishesInMilliseconds() {
        const QString pattern = S("*a*a*a*a*a*a*a*a*a*a*z");
        for(const int n : {24, 255, 4096, 60000}) {
            EMC::Item it;
            it.name = QString(n, QLatin1Char('a')) + QStringLiteral("zb");   // has the final 'z' (no cheap bail-out) but does not END with it
            QElapsedTimer t; t.start();
            QVERIFY(!EMC::matchesPattern(pattern, it));
            it.name = QString(n, QLatin1Char('a')) + QStringLiteral("z");
            QVERIFY2(EMC::matchesPattern(pattern, it), "a name that matches must be reported as matching");
            QVERIFY2(t.elapsed() < 250, qPrintable(QStringLiteral("name of %1 chars took %2 ms").arg(n).arg(t.elapsed())));
        }
        // a whole menu plan with such a filter in it is just as quick, and the pattern itself is refused with a pointer
        Entry e = custom(S("custom.g"), S("Glob"), S("/bin/true"));
        e.filter.include = {pattern};
        QVERIFY(!EMC::validateEntry(e, Surface::Item, QStringLiteral("/menus/item/0")).isEmpty());
        Config cfg = EMC::defaultConfig();
        cfg.item.push_back(e);
        const EMC::ParseResult pr = EMC::parseJson(EMC::toJson(cfg));
        QVERIFY(!pr.ok());
        QVERIFY2(EMC::describe(pr.errors.first()).contains(QStringLiteral("filter/include/0")), qPrintable(EMC::describe(pr.errors.first())));
    }
    void globLimitsAreEnforced() {
        QVERIFY(EMC::validatePattern(S("*a*b*c*d")).isEmpty());          // 4 stars
        QVERIFY(!EMC::validatePattern(S("*a*b*c*d*")).isEmpty());        // 5
        QVERIFY(!EMC::validatePattern(QString(17, QLatin1Char('?'))).isEmpty());
        QVERIFY(EMC::validatePattern(QString(16, QLatin1Char('?'))).isEmpty());
        QVERIFY(!EMC::validatePattern(QString(300, QLatin1Char('a'))).isEmpty());
        QVERIFY(!EMC::validatePattern(S("image/*/*/*/*/*")).isEmpty());
    }
    void globSemanticsAreUnchanged_data() {
        QTest::addColumn<QString>("pattern"); QTest::addColumn<QString>("name"); QTest::addColumn<bool>("match");
        const auto r = [](const char* p, const char* n, bool m) { QTest::newRow(qPrintable(QStringLiteral("%1 ~ %2").arg(S(p), S(n)))) << S(p) << S(n) << m; };
        r("*.png", "a.png", true); r("*.png", "A.PNG", true); r("*.png", "a.png.txt", false); r("*.png", ".png", true); r("*", "", true); r("*", "anything", true);
        r("IMG_????.jpg", "img_0042.jpg", true); r("IMG_????.jpg", "img_042.jpg", false); r("?", "é", true); r("?", "", false);
        r("[ab]*", "bob", true); r("[ab]*", "cat", false); r("[a-c]x", "bx", true); r("[a-c]x", "dx", false); r("[!a]x", "bx", true); r("[!a]x", "ax", false);
        r("a*b*c", "abc", true); r("a*b*c", "aXXbYYc", true); r("a*b*c", "aXXcYYb", false); r("*a*b", "ab", true); r("*ab*", "xxabxx", true);
        r("report?.*", "report1.txt", true); r("a.b", "a.b", true); r("a.b", "aXb", false);
        r("image/*", "image/png", true); r("text/*", "image/png", false); r("*/png", "image/png", true);
    }
    void globSemanticsAreUnchanged() {
        QFETCH(QString, pattern); QFETCH(QString, name); QFETCH(bool, match);
        EMC::Item it; it.name = name; it.mimes = {name};
        QCOMPARE(EMC::matchesPattern(pattern, it), match);
    }
    void manyItemsTimesManyPatternsStaysFast() {
        Entry e = custom(S("custom.g"), S("Glob"), S("/bin/true"));
        for(int i = 0; i < 64; ++i) e.filter.include << QStringLiteral("*%1*.t?t").arg(i);
        e.filter.include << S("*.txt");
        QList<EMC::Item> items;
        for(int i = 0; i < 20000; ++i) items << fileItem(QStringLiteral("some-long-file-name-number-%1.txt").arg(i));
        QElapsedTimer t; t.start();
        QVERIFY(EMC::matches(e, ctxOf(items)));
        e.filter.include = {S("*.nomatch")};
        QVERIFY(!EMC::matches(e, ctxOf(items)));
        e.filter.include.clear(); e.filter.exclude = {S("*zzz*")};
        QVERIFY(EMC::matches(e, ctxOf(items)));
        QVERIFY2(t.elapsed() < 400, qPrintable(QStringLiteral("took %1 ms").arg(t.elapsed())));
    }

    // S4: a hostile filter (64+64 patterns of 64 characters) against 5000 items with 255-character names must not hang the menu
    void hostileGlobFiltersAgainstManyLongNamesFinishInMilliseconds() {
        Entry e = custom(S("custom.g"), S("Glob"), S("/bin/true"));
        for(int i = 0; i < 63; ++i) {
            const QString pat = QStringLiteral("*") + QString(20 + i % 40, QLatin1Char('a')) + QString(1, QLatin1Char(i < 40 ? 'b' : 'c'));
            e.filter.include << pat;
            e.filter.exclude << pat + QLatin1Char('d');
        }
        e.filter.include << S("*");                      // matches, but only after 63 failed (slow) attempts per item
        e.filter.exclude << S("*a*a*a*a") + QString(50, QLatin1Char('z'));
        QList<EMC::Item> items;
        for(int i = 0; i < EMC::kMaxItemsForCustomEntries; ++i) items << fileItem(QString(255, QLatin1Char('a')));
        const EMC::Context ctx = ctxOf(items);
        QElapsedTimer t; t.start();
        const bool shown = EMC::matches(e, ctx);
        const qint64 first = t.elapsed();
        Config cfg = EMC::defaultConfig();
        cfg.item.push_back(e);
        const auto nodes = EMC::plan(cfg, ctxOf(items), {S("open"), QString::fromLatin1(EMC::kSeparatorMarker)});
        Q_UNUSED(nodes);
        const qint64 total = t.elapsed();
        QVERIFY2(first < 1500 && total < 3000, qPrintable(QStringLiteral("matches() %1 ms, plan() %2 ms (shown=%3)").arg(first).arg(total).arg(shown)));
    }
    // S4b: once the menu's budget is spent the remaining filters are refused at once: they neither walk the selection nor fold the names again.
    // 400 entries that only EXCLUDE, over 5000 items of 255 characters, after one hostile entry used the whole budget.
    void afterTheBudgetIsSpentTheExcludeLoopsLeaveImmediately() {
        Entry hog = custom(S("custom.hog"), S("Hog"), S("/bin/true"));
        for(int i = 0; i < 64; ++i) hog.filter.exclude << QStringLiteral("*") + QString(2 + i % 30, QLatin1Char('a')) + QStringLiteral("*b");
        QList<EMC::Item> items;
        for(int i = 0; i < EMC::kMaxItemsForCustomEntries; ++i) items << fileItem(QString(255, QLatin1Char('a')));
        const EMC::Context ctx = ctxOf(items);
        QVERIFY(!EMC::matches(hog, ctx));
        QVERIFY2(ctx.globBudgetExhausted, "the hostile entry was expected to spend the whole budget of this menu");
        QList<Entry> rest;
        for(int i = 0; i < 400; ++i) {
            Entry e = custom(QStringLiteral("custom.x%1").arg(i), QStringLiteral("Only exclude %1").arg(i), S("/bin/true"));
            e.filter.exclude << S("*.zzz") << S("*.yyy");
            rest << e;
        }
        QElapsedTimer t; t.start();
        int shown = 0;
        for(const Entry& e : rest) shown += EMC::matches(e, ctx) ? 1 : 0;
        const qint64 ms = t.elapsed();
        QCOMPARE(shown, 0);                                     // fail closed: hidden, none runs
        QVERIFY2(ms < 100, qPrintable(QStringLiteral("400 filters after the budget took %1 ms").arg(ms)));
    }
    void aPatternOverTheNewLimitIsRefusedButMimeTypesStillFit() {
        QVERIFY(!EMC::validatePattern(QString(65, QLatin1Char('a'))).isEmpty());
        QVERIFY(EMC::validatePattern(QString(64, QLatin1Char('a'))).isEmpty());
        QVERIFY(EMC::validatePattern(S("application/vnd.openxmlformats-officedocument.wordprocessingml.document")).isEmpty());   // a real 71-character MIME type
    }


    // ================================================================================================================================
    // (8) factory dividers survive «only custom» + Replace, and a custom entry keeps its place relative to a divider
    // ================================================================================================================================
    void onlyCustomExportThenReplaceKeepsEveryFactoryDivider() {
        Config cfg = EMC::defaultConfig();
        cfg.item.push_back(custom(S("custom.a"), S("Mine"), S("/bin/true")));
        cfg.background.push_back(custom(S("custom.b"), S("Mine B"), S("/bin/true")));
        const EMC::ParseResult pr = EMC::parseJson(EMC::toJson(cfg, EMC::ExportScope::CustomOnly));
        QVERIFY2(pr.ok(), qPrintable(pr.errors.isEmpty() ? QString() : EMC::describe(pr.errors.first())));
        const Config out = EMC::importInto(EMC::defaultConfig(), pr.config, EMC::ImportMode::Replace);
        for(Surface s : {Surface::Item, Surface::Background}) {
            int seps = 0, wantSeps = 0;
            for(const auto& e : out.layout(s)) if(e.kind == Kind::Separator && EMC::isFactorySeparatorId(e.id)) ++seps;
            for(const auto& e : EMC::defaultLayout(s)) if(e.kind == Kind::Separator) ++wantSeps;
            QVERIFY(wantSeps >= 5);
            QCOMPARE(seps, wantSeps);
            QVERIFY(EMC::isFactoryOrder(out.layout(s), s));
        }
        // and the menu planned from it has its dividers (an Item/File base with every group present)
        QStringList base{S("open"), S("-"), S("copyPath"), S("-"), S("cut"), S("copy"), S("-"), S("properties")};
        const auto nodes = EMC::plan(out, ctxOf({fileItem(S("a.txt"))}), base);
        int dividers = 0;
        for(const auto& n : nodes) if(n.type == EMC::PlanNode::Type::Separator) ++dividers;
        QCOMPARE(dividers, 3);
    }
    void aDividerTheUserRemovedStaysRemovedOnAFullImport() {
        Config cfg = EMC::defaultConfig();
        for(int i = 0; i < cfg.item.size(); ++i) if(cfg.item.at(i).id == S("sep.f1")) { cfg.item.removeAt(i); break; }
        const Config out = EMC::importInto(EMC::defaultConfig(), EMC::parseJson(EMC::toJson(cfg)).config, EMC::ImportMode::Replace);
        bool has = false;
        for(const auto& e : out.item) has = has || e.id == S("sep.f1");
        QVERIFY(!has);
    }
    void aCustomEntryAfterADividerShowsUpAfterIt() {
        // layout: ... copyPath | [custom] extras ...  (the entry sits right AFTER the divider that follows copyPath)
        Config cfg = EMC::defaultConfig();
        for(int i = 0; i < cfg.item.size(); ++i)
            if(cfg.item.at(i).id == S("sep.f3")) { cfg.item.insert(i + 1, custom(S("custom.after"), S("Depois"), S("/bin/true"))); break; }
        QStringList base{S("open"), S("openWith"), S("-"), S("copyPath"), S("-"), S("extras"), S("-"), S("sendTo"), S("-"), S("cut"), S("copy"), S("-"), S("shortcut"), S("delete"), S("rename"), S("-"), S("properties")};
        const auto ids = [&](const Config& c) {
            QStringList l;
            for(const auto& n : EMC::plan(c, ctxOf({fileItem(S("a.txt"))}), base)) l << (n.type == EMC::PlanNode::Type::Separator ? S("-") : n.id);
            return l;
        };
        const QStringList got = ids(cfg);
        const int div = got.indexOf(S("copyPath")) + 1;
        QCOMPARE(got.at(div), S("-"));
        QCOMPARE(got.at(div + 1), S("custom.after"));                       // after the divider, not before it
        QCOMPARE(got.at(div + 2), S("extras"));
        // the same entry placed BEFORE the divider stays before it
        Config before = EMC::defaultConfig();
        for(int i = 0; i < before.item.size(); ++i)
            if(before.item.at(i).id == S("sep.f3")) { before.item.insert(i, custom(S("custom.before"), S("Antes"), S("/bin/true"))); break; }
        const QStringList got2 = ids(before);
        QCOMPARE(got2.at(got2.indexOf(S("copyPath")) + 1), S("custom.before"));
        QCOMPARE(got2.at(got2.indexOf(S("copyPath")) + 2), S("-"));
        // the editor's preview and the real menu are the same plan: build the real QMenu and compare
        QMenu menu;
        Eng::Builtins b;
        for(const auto& id : base) { if(id == S("-")) { menu.addSeparator(); continue; } if(id == S("extras")) { menu.addAction(S("System thing")); continue; } b.actions.insert(id, menu.addAction(id)); }
        Eng::apply(&menu, cfg, ctxOf({fileItem(S("a.txt"))}), b);
        QStringList real;
        for(QAction* a : menu.actions()) real << (a->isSeparator() ? S("-") : (a->objectName().startsWith(S("ctxCustom:")) ? a->objectName().mid(10) : (a->text() == S("System thing") ? S("extras") : a->text())));
        QCOMPARE(real, got);
    }

    // ================================================================================================================================
    // (9) anchors: '$' matches before a trailing newline
    // ================================================================================================================================
    void idsAndIconsWithATrailingNewlineAreRefused() {
        QVERIFY(EMC::isValidId(S("custom.ok-1:2")));
        QVERIFY(!EMC::isValidId(S("x\n")));
        QVERIFY(!EMC::isValidId(S("custom.x\n")));
        QVERIFY(!EMC::isValidId(S("\nx")));
        QVERIFY(EMC::isFactorySeparatorId(S("sep.f1")));
        QVERIFY(!EMC::isFactorySeparatorId(S("sep.f1\n")));
        Entry i = custom(S("custom.i"), S("Converter"), S("/bin/true")); i.icon = S("image-x-generic\n");
        QVERIFY(!EMC::validateEntry(i, Surface::Item, QStringLiteral("/x")).isEmpty());
        Entry e = custom(S("custom.i\n"), S("Converter"), S("/bin/true"));
        QVERIFY(!EMC::validateEntry(e, Surface::Item, QStringLiteral("/x")).isEmpty());
    }

    // ================================================================================================================================
    // (12) terminal emulators that want -x (or -e with ONE string) get the right form
    // ================================================================================================================================
    void everyKnownEmulatorReceivesAFormItUnderstands() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString out = dir.filePath(QStringLiteral("term.out"));
        // each fake emulator parses its options like the real one: `-e` takes exactly ONE argument (a command string), `-x` takes the rest
        const auto fake = [&](const char* name, const QByteArray& dashE) {
            QVERIFY(writeExec(dir.filePath(S(name)),
                              "#!/bin/sh\nout='" + out.toUtf8() + "'\n" +
                              "while [ $# -gt 0 ]; do case \"$1\" in\n" +
                              "  -x|--execute) shift; printf 'RUN' > \"$out.tmp\"; for a in \"$@\"; do printf '\\0%s' \"$a\"; done >> \"$out.tmp\"; mv \"$out.tmp\" \"$out\"; exit 0;;\n" +
                              dashE +
                              "  *) shift;; esac; done\nprintf 'NOCOMMAND' > \"$out\"\n"));
        };
        // xfce4-terminal/mate-terminal/terminator: -e is a single shell string: here it would swallow only the first word
        const QByteArray oneString = "  -e) shift; printf 'STRING:%s' \"$1\" > \"$out\"; exit 0;;\n";
        for(const char* n : {"xfce4-terminal", "mate-terminal", "terminator"}) fake(n, oneString);
        const QString prog = dir.filePath(QStringLiteral("proof.sh"));
        QVERIFY(writeExec(prog, "#!/bin/sh\nprintf 'proofran:%s' \"$*\" > '" + dir.filePath(QStringLiteral("proof.out")).toUtf8() + "'\n"));
        for(const char* n : {"xfce4-terminal", "mate-terminal", "terminator"}) {
            QFile::remove(out);
            EMC::Invocation inv; inv.program = prog; inv.args = {S("a b"), S("c")};
            const EMC::Invocation w = EMC::wrapInTerminal(inv, dir.filePath(S(n)));
            QVERIFY2(w.error.isEmpty(), qPrintable(w.error));
            QProcess p;
            p.start(w.program, w.args);
            QVERIFY(p.waitForFinished(5000));
            const QString got = readAll(out);
            QVERIFY2(got.startsWith(QStringLiteral("RUN")), qPrintable(QStringLiteral("%1 got: %2 (args %3)").arg(S(n), got, w.args.join(QLatin1Char('|')))));
            QVERIFY2(got.contains(prog) && got.contains(QStringLiteral("a b")), qPrintable(got));
        }
        // lxterminal: its -e takes a string and nothing safe can be passed as a vector: refused with a visible message, never mis-run
        fake("lxterminal", oneString);
        EMC::Invocation inv; inv.program = prog;
        const EMC::Invocation w = EMC::wrapInTerminal(inv, dir.filePath(S("lxterminal")));
        QVERIFY(!w.error.isEmpty());
        QVERIFY2(w.error.contains(QStringLiteral("lxterminal")), qPrintable(w.error));
        // the ones that already worked are unchanged
        const EMC::Invocation x = EMC::wrapInTerminal(inv, S("xterm"));
        QVERIFY(x.error.isEmpty() && x.args.contains(S("-e")));
        const EMC::Invocation g = EMC::wrapInTerminal(inv, S("gnome-terminal"));
        QVERIFY(g.error.isEmpty() && g.args.contains(S("--")));
    }

    // ================================================================================================================================
    // (13) run() with «esperar»: stdin closed, output bounded, process not leaked
    // ================================================================================================================================
    void aWaitingCommandSeesEndOfInputAndIsReported() {
        QTemporaryDir where;
        QVERIFY(where.isValid());
        EMC::Command c; c.program = S("/bin/sh"); c.args = {S("-c"), S("cat > /dev/null; echo done-reading; exit 5")}; c.wait = true;
        Eng::run(c, ctxOf({fileItem(S("a.txt"), where.path())}, where.path()), S("stdin"), nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(!errors_.isEmpty(), 6000);                     // without EOF on stdin `cat` waits for ever
        QVERIFY2(errors_.first().contains(QStringLiteral("5")) && errors_.first().contains(QStringLiteral("done-reading")), qPrintable(errors_.first()));
        QTRY_VERIFY_WITH_TIMEOUT(qApp->findChildren<QProcess*>(QString(), Qt::FindDirectChildrenOnly).isEmpty(), 3000);   // finished = deleted, not leaked
    }
    void aNoisyWaitingCommandDoesNotGrowTheMemoryOfTheApplication() {
        const auto rssKb = [] { QFile f(QStringLiteral("/proc/self/statm")); f.open(QIODevice::ReadOnly); return f.readAll().split(' ').value(1).toLongLong() * 4; };
        QTemporaryDir where;
        QVERIFY(where.isValid());
        const qint64 before = rssKb();
        EMC::Command c; c.program = S("/bin/sh"); c.args = {S("-c"), S("head -c 64000000 /dev/zero | tr '\\0' 'x'; echo; echo the-end-marker; exit 3")}; c.wait = true;
        Eng::run(c, ctxOf({fileItem(S("a.txt"), where.path())}, where.path()), S("noise"), nullptr);
        qint64 peak = 0;
        QElapsedTimer t; t.start();
        while(errors_.isEmpty() && t.elapsed() < 30000) { QTest::qWait(20); peak = qMax(peak, rssKb() - before); }
        QVERIFY(!errors_.isEmpty());
        QVERIFY2(errors_.first().contains(QStringLiteral("the-end-marker")), "the tail of the output is what the message shows");
        QVERIFY2(errors_.first().size() < 4000, qPrintable(QString::number(errors_.first().size())));
        QVERIFY2(peak < 28 * 1024, qPrintable(QStringLiteral("resident memory grew by %1 MiB while the command wrote 64 MB").arg(peak / 1024)));
        QTRY_VERIFY_WITH_TIMEOUT(qApp->findChildren<QProcess*>(QString(), Qt::FindDirectChildrenOnly).isEmpty(), 3000);
    }

    // ================================================================================================================================
    // (7) permissions of the configuration file, (11) the .bak
    // ================================================================================================================================
    void theFileIsPrivateWhateverTheUmask_data() {
        QTest::addColumn<int>("umask");
        QTest::newRow("umask 022") << 022;
        QTest::newRow("umask 002") << 002;
        QTest::newRow("umask 000") << 000;
    }
    void theFileIsPrivateWhateverTheUmask() {
        QFETCH(int, umask);
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("profile/sub/context-menu.json"));
        const mode_t old = ::umask(mode_t(umask));
        Config cfg = EMC::defaultConfig();
        cfg.item.push_back(custom(S("custom.p"), S("Priv"), S("/bin/true")));
        QString error;
        const bool first = Store::save(path, cfg, &error);
        cfg.item.push_back(custom(S("custom.p2"), S("Priv 2"), S("/bin/true")));
        const bool second = Store::save(path, cfg, &error);          // the second save makes the .bak
        ::umask(old);
        QVERIFY2(first && second, qPrintable(error));
        QCOMPARE(mode(path), QStringLiteral("600"));
        QCOMPARE(mode(path + QStringLiteral(".bak")), QStringLiteral("600"));
        QCOMPARE(mode(dir.filePath(QStringLiteral("profile/sub"))), QStringLiteral("700"));      // the directories created for it
        QCOMPARE(mode(dir.filePath(QStringLiteral("profile"))), QStringLiteral("700"));
    }
    void aWiderExistingFileIsTightenedOnTheNextSave() {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("context-menu.json"));
        QVERIFY(QFile(path).open(QIODevice::WriteOnly));
        QVERIFY(::chmod(QFile::encodeName(path).constData(), 0644) == 0);
        QString error;
        QVERIFY2(Store::save(path, EMC::defaultConfig(), &error), qPrintable(error));
        QCOMPARE(mode(path), QStringLiteral("600"));
    }
    // S5: an existing file that the group could write is tightened when it is READ (not only on the next save)
    void aWideExistingFileAndFolderAreTightenedWhenLoaded() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString dir = tmp.filePath(QStringLiteral("profile"));
        QVERIFY(QDir().mkpath(dir));
        QVERIFY(::chmod(QFile::encodeName(dir).constData(), 0775) == 0);
        const QString path = dir + QStringLiteral("/context-menu.json");
        Config cfg = EMC::defaultConfig();
        cfg.item.push_back(custom(S("custom.p"), S("Meu comando"), S("/bin/true")));
        { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(EMC::toJson(cfg)); }
        QVERIFY(::chmod(QFile::encodeName(path).constData(), 0664) == 0);
        const Store::LoadResult r = Store::load(path);
        QVERIFY2(!r.corrupt, qPrintable(r.warnings.join(QLatin1Char('\n'))));
        QCOMPARE(mode(path), QStringLiteral("600"));
        QCOMPARE(rawMode(dir) & 0022u, 0u);          // no longer writable by group or others
    }

    void aCorruptFileNeverReplacesAGoodBackup() {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("context-menu.json"));
        const QString bak = path + QStringLiteral(".bak");
        Config one = EMC::defaultConfig();
        one.item.push_back(custom(S("custom.one"), S("Um"), S("/bin/true")));
        Config two = one;
        two.item.push_back(custom(S("custom.two"), S("Dois"), S("/bin/true")));
        QString error;
        QVERIFY2(Store::save(path, one, &error), qPrintable(error));
        QVERIFY2(Store::save(path, two, &error), qPrintable(error));        // .bak = one (good)
        const QByteArray goodBak = [&] { QFile f(bak); f.open(QIODevice::ReadOnly); return f.readAll(); }();
        QVERIFY(EMC::parseJson(goodBak).ok());
        // the live file gets corrupted by something else...
        { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate)); f.write("{ this is not json"); }
        // ...and the user applies a new configuration
        QVERIFY2(Store::save(path, one, &error), qPrintable(error));
        QFile f(bak);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray now = f.readAll();
        QVERIFY2(EMC::parseJson(now).ok(), "the good backup was overwritten by the corrupt file");
        QCOMPARE(now, goodBak);
        // the corrupt file is not lost either: kept for recovery
        QFile kept(path + QStringLiteral(".corrupt"));
        QVERIFY(kept.open(QIODevice::ReadOnly));
        QCOMPARE(kept.readAll(), QByteArray("{ this is not json"));
        QCOMPARE(mode(path + QStringLiteral(".corrupt")), QStringLiteral("600"));
    }
    void aFailedBackupFailsTheSaveAndLeavesTheFileAlone() {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("context-menu.json"));
        QString error;
        QVERIFY2(Store::save(path, EMC::defaultConfig(), &error), qPrintable(error));
        const QByteArray before = [&] { QFile f(path); f.open(QIODevice::ReadOnly); return f.readAll(); }();
        // the .bak slot is a directory: copying onto it must fail, and the failure must be reported (not ignored)
        QVERIFY(QDir().mkpath(path + QStringLiteral(".bak/x")));
        Config two = EMC::defaultConfig();
        two.item.push_back(custom(S("custom.two"), S("Dois"), S("/bin/true")));
        QVERIFY(!Store::save(path, two, &error));
        QVERIFY2(error.contains(QStringLiteral("backup"), Qt::CaseInsensitive) || error.contains(QStringLiteral("cópia")), qPrintable(error));
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), before);
    }
    void theFingerprintSeesAnotherWriter() {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("context-menu.json"));
        const auto absent = Store::fingerprint(path);
        QString error;
        QVERIFY(Store::save(path, EMC::defaultConfig(), &error));
        const auto one = Store::fingerprint(path);
        QVERIFY(absent != one);
        QCOMPARE(Store::fingerprint(path), one);                              // stable while untouched
        QVERIFY(Store::save(path, [] { Config c = EMC::defaultConfig(); c.item.push_back(custom(S("custom.x"), S("X"), S("/bin/true"))); return c; }(), &error));
        QVERIFY(Store::fingerprint(path) != one);
        // same size, same second: the content hash still tells
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray data = f.readAll();
        f.close();
        const auto before = Store::fingerprint(path);
        data.replace("\"X\"", "\"Y\"");
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(data);
        f.close();
        QVERIFY(Store::fingerprint(path) != before);
    }

    // S7: one bad entry disables THAT entry (with a warning that names it and says why); the rest of the file and the standard items stay
    void oneInvalidEntryDoesNotDiscardTheWholeFile() {
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString path = tmp.filePath(QStringLiteral("context-menu.json"));
        Config cfg = EMC::defaultConfig();
        cfg.item.push_back(custom(S("custom.good"), S("Meu comando"), S("/bin/true")));
        cfg.item.push_back(custom(S("custom.rel"), S("Relativo"), S("./x.sh")));                 // written by an older version
        cfg.item.push_back(custom(S("custom.std"), S("Abrir"), S("/bin/true")));                 // label of a standard item
        Entry sub; sub.id = S("custom.sub"); sub.kind = Kind::Submenu; sub.label = S("Grupo");
        sub.children.push_back(custom(S("custom.kid"), S("Filho bom"), S("/bin/true")));
        sub.children.push_back(custom(S("custom.badkid"), S("Filho ruim"), S("bin/y")));
        cfg.item.push_back(sub);
        cfg.background.push_back(custom(S("custom.bg"), S("Fundo bom"), S("/bin/true")));
        { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(EMC::toJson(cfg)); }
        const Store::LoadResult r = Store::load(path);
        QVERIFY2(!r.corrupt, qPrintable(r.warnings.join(QLatin1Char('\n'))));
        const auto find = [&](const QString& id) -> const Entry* {
            const std::function<const Entry*(const QList<Entry>&)> walk = [&](const QList<Entry>& l) -> const Entry* {
                for(const Entry& e : l) { if(e.id == id) return &e; if(const Entry* c = walk(e.children)) return c; }
                return nullptr;
            };
            return walk(r.config.item);
        };
        QVERIFY(find(S("custom.good")) && find(S("custom.good"))->enabled);
        QVERIFY(find(S("custom.kid")) && find(S("custom.kid"))->enabled);
        QVERIFY(find(S("custom.sub")) && find(S("custom.sub"))->enabled);
        QVERIFY(find(S("custom.rel")) && !find(S("custom.rel"))->enabled);
        QVERIFY(find(S("custom.std")) && !find(S("custom.std"))->enabled);
        QVERIFY(find(S("custom.badkid")) && !find(S("custom.badkid"))->enabled);
        QCOMPARE(r.config.background.size(), EMC::defaultConfig().background.size() + 1);
        const QString all = r.warnings.join(QLatin1Char('\n'));
        QVERIFY2(all.contains(S("Relativo")) && all.contains(S("caminho absoluto")), qPrintable(all));
        QVERIFY2(all.contains(S("Abrir")) && all.contains(S("item padrão")), qPrintable(all));
        QVERIFY2(all.contains(S("Filho ruim")), qPrintable(all));
        // the menu shows the good ones only, in the standard menu that is still there
        const auto nodes = EMC::plan(r.config, ctxOf({fileItem(S("a.txt"))}), {S("open"), QString::fromLatin1(EMC::kSeparatorMarker)});
        QStringList ids; for(const auto& n : nodes) ids << n.id;
        QVERIFY2(ids.contains(S("custom.good")) && ids.contains(S("custom.sub")) && !ids.contains(S("custom.rel")) && !ids.contains(S("custom.std")), qPrintable(ids.join(QLatin1Char(' '))));
        // an IMPORTED document stays all-or-nothing, with the pointer (the user is looking at it)
        QVERIFY(!EMC::parseJson(EMC::toJson(cfg)).ok());
    }

    // ================================================================================================================================
    // S7a: a CUSTOM entry that carries the id of a factory divider («sep.fN») must not make the real divider disappear
    // ================================================================================================================================
    static QByteArray documentWithACustomEntryCalled(const QString& id, bool beforeTheDivider) {
        Config cfg = EMC::defaultConfig();
        Entry hijack = custom(S("custom.h"), S("Mine"), S("/bin/true"));
        int at = -1;
        for(int i = 0; i < cfg.item.size(); ++i) if(cfg.item.at(i).kind == Kind::Separator && cfg.item.at(i).id == S("sep.f2")) at = i;
        cfg.item.insert(beforeTheDivider ? at : at + 1, hijack);
        QByteArray json = EMC::toJson(cfg);
        json.replace(QByteArray("\"custom.h\""), QByteArray(QByteArray("\"") + id.toUtf8() + QByteArray("\"")));
        return json;
    }
    static int factoryDividers(const Config& c, Surface s) {
        int n = 0;
        for(const auto& e : c.layout(s)) n += (e.kind == Kind::Separator && EMC::isFactorySeparatorId(e.id)) ? 1 : 0;
        return n;
    }
    void aCustomEntryCalledLikeAFactoryDividerDoesNotRemoveIt_data() {
        QTest::addColumn<bool>("before");
        QTest::newRow("listed before the divider") << true;
        QTest::newRow("listed after the divider") << false;
    }
    void aCustomEntryCalledLikeAFactoryDividerDoesNotRemoveIt() {
        QFETCH(bool, before);
        const int want = factoryDividers(EMC::defaultConfig(), Surface::Item);
        QVERIFY(want >= 5);
        const QByteArray json = documentWithACustomEntryCalled(S("sep.f2"), before);
        // reading the stored file (lenient) ...
        QTemporaryDir tmp;
        const QString path = tmp.filePath(QStringLiteral("context-menu.json"));
        { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(json); }
        QVERIFY(::chmod(QFile::encodeName(path).constData(), 0600) == 0);
        const Store::LoadResult r = Store::load(path);
        QVERIFY2(!r.corrupt, qPrintable(r.warnings.join(QLatin1Char('\n'))));
        QCOMPARE(factoryDividers(r.config, Surface::Item), want);
        int customs = 0;
        for(const auto& e : r.config.item) if(e.kind == Kind::Custom) { ++customs; QVERIFY2(!EMC::isFactorySeparatorId(e.id), qPrintable(e.id)); QVERIFY(e.enabled); }
        QCOMPARE(customs, 1);                                   // the entry itself survives, with a renewed id
        // ... and importing it (strict: the document is either refused or the divider is kept)
        const EMC::ParseResult pr = EMC::parseJson(json);
        QVERIFY2(!pr.ok(), "an imported document with a reserved divider id must be refused");
        if(pr.ok()) {
            for(auto mode : {EMC::ImportMode::Replace, EMC::ImportMode::Merge}) {
                const Config out = EMC::importInto(EMC::defaultConfig(), pr.config, mode);
                QCOMPARE(factoryDividers(out, Surface::Item), want);
            }
        }
        // and the divider is really in the planned menu: the entry before it must not take its place
        QStringList base{S("open"), S("openWith"), S("-"), S("copyPath"), S("-"), S("extras"), S("-"), S("sendTo"), S("-"), S("cut"), S("copy"), S("-"), S("shortcut"), S("delete"), S("rename"), S("-"), S("properties")};
        int dividers = 0, dividersDefault = 0;
        for(const auto& n : EMC::plan(r.config, ctxOf({fileItem(S("a.txt"))}), base)) dividers += n.type == EMC::PlanNode::Type::Separator ? 1 : 0;
        for(const auto& n : EMC::plan(EMC::defaultConfig(), ctxOf({fileItem(S("a.txt"))}), base)) dividersDefault += n.type == EMC::PlanNode::Type::Separator ? 1 : 0;
        QCOMPARE(dividers, dividersDefault);
    }

    // the same in memory (what the editor and Store::setCurrent hand to normalize() before any validation): the divider stays, the entry is renewed
    void normalizingACustomEntryCalledLikeAFactoryDividerKeepsTheDivider() {
        for(bool before : {true, false}) {
            Config cfg = EMC::defaultConfig();
            const int want = factoryDividers(cfg, Surface::Item), wantBg = factoryDividers(cfg, Surface::Background);
            int at = -1;
            for(int i = 0; i < cfg.item.size(); ++i) if(cfg.item.at(i).kind == Kind::Separator && cfg.item.at(i).id == S("sep.f3")) at = i;
            QVERIFY(at > 0);
            cfg.item.insert(before ? at : at + 1, custom(S("sep.f3"), S("Mine"), S("/bin/true")));
            Entry sub = custom(S("sep.f1"), S("Sub"), S("/bin/true"));
            sub.kind = Kind::Submenu; sub.command = {};
            sub.children << custom(S("sep.f4"), S("Child"), S("/bin/true"));
            cfg.background.push_front(sub);
            const QStringList notes = EMC::normalize(&cfg);
            QCOMPARE(factoryDividers(cfg, Surface::Item), want);
            QCOMPARE(factoryDividers(cfg, Surface::Background), wantBg);
            for(const Entry& e : cfg.item) if(e.kind == Kind::Custom) QVERIFY2(!EMC::isFactorySeparatorId(e.id), qPrintable(e.id));
            for(const Entry& e : cfg.background) if(e.kind == Kind::Submenu) {
                QVERIFY2(!EMC::isFactorySeparatorId(e.id), qPrintable(e.id));
                for(const Entry& c : e.children) QVERIFY2(!EMC::isFactorySeparatorId(c.id), qPrintable(c.id));
            }
            QVERIFY(!notes.isEmpty());
            QVERIFY(EMC::validate(cfg).isEmpty());
        }
    }

    // ================================================================================================================================
    // S5: how the stored file is OPENED. A link, a pipe or a file of someone else is not read (and must not hang or be changed)
    // ================================================================================================================================
    void aLinkAsTheStoredFileIsRefusedAndItsTargetIsLeftAlone() {
        QTemporaryDir tmp;
        const QString real = tmp.filePath(QStringLiteral("elsewhere.json"));
        Config cfg = EMC::defaultConfig();
        cfg.item.push_back(custom(S("custom.p"), S("Meu comando"), S("/bin/true")));
        { QFile f(real); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(EMC::toJson(cfg)); }
        QVERIFY(::chmod(QFile::encodeName(real).constData(), 0644) == 0);
        const QString link = tmp.filePath(QStringLiteral("context-menu.json"));
        QVERIFY(QFile::link(real, link));
        const Store::LoadResult r = Store::load(link);
        QVERIFY(r.corrupt);
        QCOMPARE(r.config, EMC::defaultConfig());                  // the commands behind the link are NOT used
        QVERIFY2(r.warnings.join(QLatin1Char(' ')).contains(S("link simbólico")), qPrintable(r.warnings.join(QLatin1Char('\n'))));
        QCOMPARE(mode(real), QStringLiteral("644"));                // and the file it points to was not chmod-ed
        // a dangling one is refused the same way (not mistaken for «no file yet»)
        const QString dangling = tmp.filePath(QStringLiteral("dangling.json"));
        QVERIFY(QFile::link(tmp.filePath(QStringLiteral("nothing-here.json")), dangling));
        QVERIFY(Store::load(dangling).corrupt);
        // Apply never writes THROUGH the link either
        QString error;
        QVERIFY(!Store::save(link, EMC::defaultConfig(), &error));
        QVERIFY2(error.contains(S("link simbólico")), qPrintable(error));
        QCOMPARE(readAll(real).toUtf8(), EMC::toJson(cfg));
    }
    void aPipeAsTheStoredFileDoesNotBlockTheGui() {
        QTemporaryDir tmp;
        const QString path = tmp.filePath(QStringLiteral("context-menu.json"));
        QVERIFY(::mkfifo(QFile::encodeName(path).constData(), 0600) == 0);
        // Whoever opens the pipe for reading waits for a writer: a helper gives it one after 2 s so that the OLD behaviour ends (slowly) instead of hanging the suite.
        std::atomic<bool> stop{false};
        std::thread writer([&] {
            QElapsedTimer since; since.start();
            while(!stop && since.elapsed() < 2000) std::this_thread::sleep_for(std::chrono::milliseconds(10));
            while(!stop) {
                const int fd = ::open(QFile::encodeName(path).constData(), O_WRONLY | O_NONBLOCK);
                if(fd >= 0) { ::close(fd); break; }
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }
        });
        QElapsedTimer t; t.start();
        const Store::LoadResult r = Store::load(path);
        const qint64 ms = t.elapsed();
        stop = true;
        writer.join();
        QVERIFY2(ms < 1000, qPrintable(QStringLiteral("load() waited %1 ms on a pipe").arg(ms)));
        QVERIFY(r.corrupt);
        QCOMPARE(r.config, EMC::defaultConfig());
        QVERIFY2(r.warnings.join(QLatin1Char(' ')).contains(S("arquivo comum")), qPrintable(r.warnings.join(QLatin1Char('\n'))));
        // the editor's «changed by someone else» check and Apply (backup) read the same path: neither blocks on it
        t.restart();
        const Store::Fingerprint fp = Store::fingerprint(path);
        QString error;
        const bool saved = Store::save(path, EMC::defaultConfig(), &error);
        QVERIFY2(t.elapsed() < 1000, qPrintable(QStringLiteral("%1 ms").arg(t.elapsed())));
        QVERIFY(!fp.exists || fp.size == 0);
        QVERIFY(!saved);
    }
    // The file is read through the descriptor that was checked (no window between the check and the read): a file that grows beyond the limit
    // after being swapped cannot be read whole, and the owner check is the descriptor's. Here: the owner check, as ROOT of a user namespace
    // (euid 0, files of the real root appear as an unmapped owner): the old rule «root accepts any owner» let such a file through.
    void aFileOfAnotherOwnerIsRefusedEvenForRoot() {
        const QString unshare = QStandardPaths::findExecutable(QStringLiteral("unshare"));
        if(unshare.isEmpty()) QSKIP("unshare(1) not available");
        QProcess probe;
        probe.start(unshare, {S("-r"), S("/bin/true")});
        if(!probe.waitForFinished(10000) || probe.exitCode() != 0) QSKIP("unprivileged user namespaces are not available");
        QProcess child;
        child.setProcessChannelMode(QProcess::MergedChannels);
        child.start(unshare, {S("-r"), QCoreApplication::applicationFilePath(), S("--w5z-load"), S("/etc/passwd")});
        QVERIFY(child.waitForFinished(30000));
        const QString out = QString::fromUtf8(child.readAll());
        QVERIFY2(out.contains(S("corrupt=1")), qPrintable(out));
        QVERIFY2(out.contains(S("outro usuário")), qPrintable(out));   // refused for its owner, not for what the text happens to contain
    }
    void aFileThatIsNotStructurallyValidIsStillRefusedWhole() {
        QTemporaryDir tmp;
        const QString path = tmp.filePath(QStringLiteral("context-menu.json"));
        { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("{ \"schemaVersion\": 1, \"menus\": [ "); }
        const Store::LoadResult r = Store::load(path);
        QVERIFY(r.corrupt);
        QCOMPARE(r.config, EMC::defaultConfig());
    }
};

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    if(argc == 3 && QByteArray(argv[1]) == "--w5z-load") {         // helper of aFileOfAnotherOwnerIsRefusedEvenForRoot: load() one path, say what it made of it
        QCoreApplication app(argc, argv);
        const Store::LoadResult r = Store::load(QString::fromLocal8Bit(argv[2]));
        printf("euid=%u corrupt=%d\n%s\n", unsigned(::geteuid()), r.corrupt ? 1 : 0, qPrintable(r.warnings.join(QLatin1Char('\n'))));
        return 0;
    }
    QApplication app(argc, argv);
    TstMenuSec t;
    return QTest::qExec(&t, argc, argv);
}
#include "tst_menusec.moc"
