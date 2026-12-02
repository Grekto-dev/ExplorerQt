// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// FD-5 (CLI of the common file dialog): argv parsing, output formats, exit codes and abuse of argv, WITHOUT any GUI (the dialog is replaced by
// ExplorerFdCli::setDialogRunnerForTesting). The real process (no main window, no D-Bus, no profile) is tested in tests/test_cli.py.
#include "explorerfdcli.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest>

using namespace Qt::StringLiterals;
using namespace ExplorerFdCli;

namespace {
QStringList args(std::initializer_list<QString> list) { return QStringList(list); }
}  // namespace

class TstFdCli : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void cleanup() { setDialogRunnerForTesting(nullptr); }

    void wantsFileDialogLooksAtArgvOnlyBeforeABareDoubleDash() {
        auto run = [](std::initializer_list<const char*> v) {
            QList<QByteArray> store;
            for(const char* s : v) {
                store << QByteArray(s);
            }
            QList<char*> argv;
            for(QByteArray& b : store) {
                argv << b.data();
            }
            return wantsFileDialog(int(argv.size()), argv.data());
        };
        QVERIFY(run({"explorerqt", "--file-dialog", "open"}));
        QVERIFY(run({"explorerqt", "--file-dialog=save"}));
        QVERIFY(run({"explorerqt", "-platform", "offscreen", "--file-dialog"}));
        QVERIFY(!run({"explorerqt", "--", "--file-dialog"}));   // a file called --file-dialog, after the bare --
        QVERIFY(!run({"explorerqt", "--file-dialogx"}));
        QVERIFY(!run({"explorerqt", "--file-dialogs=open"}));
        QVERIFY(!run({"explorerqt", "/tmp"}));
        QVERIFY(!run({"explorerqt"}));
        QVERIFY(!run({"explorerqt", "-n", "--file", "--dialog"}));
    }

    void parseModesAndTheTwoSpellings() {
        struct Row { QStringList in; Mode mode; };
        const QList<Row> rows = {
            {args({u"--file-dialog"_s, u"open"_s}), Mode::Open},
            {args({u"--file-dialog=open"_s}), Mode::Open},
            {args({u"--file-dialog"_s, u"open-multiple"_s}), Mode::OpenMultiple},
            {args({u"--file-dialog=open-multiple"_s}), Mode::OpenMultiple},
            {args({u"--file-dialog"_s, u"save"_s}), Mode::Save},
            {args({u"--file-dialog"_s, u"folder"_s}), Mode::Folder},
            {args({u"--file-dialog"_s, u"open"_s, u"--multiple"_s}), Mode::OpenMultiple},
            {args({u"--file-dialog=open"_s, u"--multiple"_s}), Mode::OpenMultiple},
            {args({u"--file-dialog"_s, u"open-multiple"_s, u"--multiple"_s}), Mode::OpenMultiple},
        };
        for(int i = 0; i < rows.size(); ++i) {
            const Parsed p = parseArguments(rows[i].in);
            QVERIFY2(p.ok, qPrintable(rows[i].in.join(u' ') + u": "_s + p.error));
            QCOMPARE(p.request.mode, rows[i].mode);
        }
        // the mode comes right after --file-dialog: a mode after an option is a stray word
        QVERIFY(!parseArguments(args({u"--file-dialog"_s, u"--multiple"_s, u"open"_s})).ok);
    }

    void parseEveryOptionInBothForms() {
        const Parsed a = parseArguments(args({u"--file-dialog"_s, u"save"_s, u"--title"_s, u"Salvar relatório"_s, u"--dir"_s, u"/tmp/x y"_s, u"--name"_s, u"a b.txt"_s, u"--filter"_s,
                                              u"Texto (*.txt *.md);;Todos (*)"_s, u"--selected-filter"_s, u"Todos (*)"_s, u"--default-suffix"_s, u"txt"_s,
                                              u"--no-confirm-overwrite"_s, u"--hide-filter-details"_s, u"--accept-label"_s, u"&Gravar"_s, u"--parent-xid"_s, u"0x1a00007"_s,
                                              u"--json"_s}));
        QVERIFY2(a.ok, qPrintable(a.error));
        const Request& r = a.request;
        QCOMPARE(r.mode, Mode::Save);
        QCOMPARE(r.title, u"Salvar relatório"_s);
        QCOMPARE(r.dir, u"/tmp/x y"_s);
        QCOMPARE(r.name, u"a b.txt"_s);
        QCOMPARE(r.filter, u"Texto (*.txt *.md);;Todos (*)"_s);
        QCOMPARE(r.selectedFilter, u"Todos (*)"_s);
        QCOMPARE(r.defaultSuffix, u"txt"_s);
        QVERIFY(r.noConfirmOverwrite && r.hideFilterDetails);
        QCOMPARE(r.acceptLabel, u"&Gravar"_s);
        QCOMPARE(r.parentXid, qulonglong(0x1a00007));
        QCOMPARE(r.format, OutputFormat::Json);
        const Parsed b = parseArguments(args({u"--file-dialog=save"_s, u"--title=T"_s, u"--dir=/d"_s, u"--name=n"_s, u"--filter=F (*.f)"_s, u"--selected-filter=F (*.f)"_s,
                                              u"--default-suffix=f"_s, u"--accept-label=L"_s, u"--parent-xid=12345"_s, u"--print0"_s}));
        QVERIFY2(b.ok, qPrintable(b.error));
        QCOMPARE(b.request.title, u"T"_s);
        QCOMPARE(b.request.dir, u"/d"_s);
        QCOMPARE(b.request.filter, u"F (*.f)"_s);
        QCOMPARE(b.request.parentXid, qulonglong(12345));
        QCOMPARE(b.request.format, OutputFormat::Print0);
        QVERIFY(!b.request.noConfirmOverwrite && !b.request.hideFilterDetails);
        // defaults
        const Parsed c = parseArguments(args({u"--file-dialog"_s, u"open"_s}));
        QVERIFY(c.ok);
        QCOMPARE(c.request.format, OutputFormat::Lines);
        QVERIFY(c.request.title.isEmpty() && c.request.dir.isEmpty() && c.request.parentXid == 0);
    }

    void theRememberKeyIsParsedAndBoundedButNothingElseChanges() {
        const Parsed a = parseArguments(args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, u"com.google.Chrome"_s}));
        QVERIFY2(a.ok, qPrintable(a.error));
        QCOMPARE(a.request.rememberKey, u"com.google.Chrome"_s);
        const Parsed b = parseArguments(args({u"--file-dialog=save"_s, u"--remember-key={5d1f0e60-4f89}"_s, u"--json"_s}));
        QVERIFY2(b.ok, qPrintable(b.error));
        QCOMPARE(b.request.rememberKey, u"{5d1f0e60-4f89}"_s);
        QVERIFY(parseArguments(args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, QString(80, u'k')})).ok);
        QVERIFY(parseArguments(args({u"--file-dialog"_s, u"open"_s})).request.rememberKey.isEmpty());   // no option: nothing is remembered
        QVERIFY(usageText().contains(u"--remember-key"_s));
    }

    void aValueIsAlwaysTheNextArgumentEvenIfItLooksLikeAnOption() {
        const Parsed p = parseArguments(args({u"--file-dialog"_s, u"open"_s, u"--title"_s, u"--json"_s, u"--name"_s, u"--"_s, u"--dir"_s, u"-rf"_s}));
        QVERIFY2(p.ok, qPrintable(p.error));
        QCOMPARE(p.request.title, u"--json"_s);
        QCOMPARE(p.request.name, u"--"_s);
        QCOMPARE(p.request.dir, u"-rf"_s);
        QCOMPARE(p.request.format, OutputFormat::Lines);   // the "--json" was a title
        const Parsed q = parseArguments(args({u"--file-dialog"_s, u"open"_s, u"--name=a=b=c"_s, u"--title="_s}));
        QVERIFY(q.ok);
        QCOMPARE(q.request.name, u"a=b=c"_s);   // only the first '=' splits
        QVERIFY(q.request.title.isEmpty());
    }

    void parseRefusesAbuse() {
        auto longText = [](int n) { return QString(n, QLatin1Char('a')); };
        struct Row { QStringList in; const char* why; };
        QList<Row> rows = {
            {{}, "nothing"},
            {args({u"open"_s}), "no --file-dialog"},
            {args({u"--file-dialog"_s}), "no mode"},
            {args({u"--file-dialog"_s, u"--json"_s}), "options but no mode"},
            {args({u"--file-dialog"_s, u"opem"_s}), "unknown mode"},
            {args({u"--file-dialog"_s, u"OPEN"_s}), "mode is case sensitive"},
            {args({u"--file-dialog=bogus"_s}), "unknown mode with ="},
            {args({u"--file-dialog="_s, u"open"_s}), "empty mode"},
            {args({u"--file-dialog"_s, u"open"_s, u"save"_s}), "two modes"},
            {args({u"--file-dialog"_s, u"open"_s, u"/tmp"_s}), "stray word"},
            {args({u"--file-dialog"_s, u"open"_s, u"--"_s}), "bare --"},
            {args({u"--file-dialog"_s, u"open"_s, u"--"_s, u"x"_s}), "bare -- and a word"},
            {args({u"--file-dialog"_s, u"open"_s, u"--bogus"_s}), "unknown option"},
            {args({u"--file-dialog"_s, u"open"_s, u"-t"_s, u"x"_s}), "short option"},
            {args({u"--file-dialog"_s, u"open"_s, u"--TITLE"_s, u"x"_s}), "options are case sensitive"},
            {args({u"--file-dialog"_s, u"open"_s, u"--title"_s}), "value missing at the end"},
            {args({u"--file-dialog"_s, u"open"_s, u"--title"_s, u"a"_s, u"--title"_s, u"b"_s}), "twice"},
            {args({u"--file-dialog"_s, u"open"_s, u"--title"_s, u"a"_s, u"--title=b"_s}), "twice, other spelling"},
            {args({u"--file-dialog"_s, u"open"_s, u"--json=1"_s}), "flag with a value"},
            {args({u"--file-dialog"_s, u"open"_s, u"--multiple=yes"_s}), "flag with a value"},
            {args({u"--file-dialog"_s, u"open"_s, u"--json"_s, u"--print0"_s}), "json + print0"},
            {args({u"--file-dialog"_s, u"save"_s, u"--multiple"_s}), "multiple with save"},
            {args({u"--file-dialog"_s, u"folder"_s, u"--multiple"_s}), "multiple with folder"},
            {args({u"--file-dialog"_s, u"open"_s, u"--parent-xid"_s, u"0"_s}), "xid 0"},
            {args({u"--file-dialog"_s, u"open"_s, u"--parent-xid"_s, u"abc"_s}), "xid text"},
            {args({u"--file-dialog"_s, u"open"_s, u"--parent-xid"_s, u"-5"_s}), "xid negative"},
            {args({u"--file-dialog"_s, u"open"_s, u"--parent-xid"_s, u"4294967296"_s}), "xid beyond 32 bits"},
            {args({u"--file-dialog"_s, u"open"_s, u"--parent-xid"_s, u"1 2"_s}), "xid with a space"},
            {args({u"--file-dialog"_s, u"open"_s, u"--parent-xid"_s, u""_s}), "xid empty"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s}), "remember-key without value"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, u""_s}), "remember-key empty"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, u"-x"_s}), "remember-key starting with a dash"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, u"--json"_s}), "remember-key that looks like an option"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key=.hidden"_s}), "remember-key starting with a dot"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, u"../x"_s}), "remember-key with a slash"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, u"a b"_s}), "remember-key with a space"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, u"a\nb"_s}), "remember-key with a newline"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, u"\u00e9"_s}), "remember-key outside the list"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, QString(81, u'k')}), "remember-key too long"},
            {args({u"--file-dialog"_s, u"open"_s, u"--remember-key"_s, u"a"_s, u"--remember-key=b"_s}), "remember-key twice"},
            {args({u"--file-dialog"_s, u"save"_s, u"--default-suffix"_s, u"a/b"_s}), "suffix with a slash"},
            {args({u"--file-dialog"_s, u"save"_s, u"--default-suffix"_s, u"a\nb"_s}), "suffix with a newline"},
            {args({u"--file-dialog"_s, u"save"_s, u"--default-suffix"_s, longText(33)}), "suffix too long"},
            {args({u"--file-dialog"_s, u"open"_s, u"--title"_s, longText(1025)}), "title too long"},
            {args({u"--file-dialog"_s, u"open"_s, u"--accept-label"_s, longText(129)}), "label too long"},
            {args({u"--file-dialog"_s, u"open"_s, u"--selected-filter"_s, longText(1025)}), "selected filter too long"},
            {args({u"--file-dialog"_s, u"open"_s, u"--dir"_s, longText(4097)}), "dir too long"},
            {args({u"--file-dialog"_s, u"open"_s, u"--name"_s, longText(4097)}), "name too long"},
            {args({u"--file-dialog"_s, u"open"_s, u"--filter"_s, longText(16385)}), "filter too long"},
            {args({u"--file-dialog"_s, u"open"_s, u"--dir"_s, QString(2100, QChar(0x00e9))}), "dir: 4200 BYTES in 2100 characters"},
            {QStringList({u"--file-dialog"_s, u"open"_s, u"--title"_s, u"a"_s + QChar(0) + u"b"_s}), "NUL in a value"},
        };
        QStringList many = {u"--file-dialog"_s, u"open"_s};
        for(int i = 0; i < 70; ++i) {
            many << u"--name"_s;
        }
        rows.append({many, "70 arguments"});
        for(const Row& r : rows) {
            const Parsed p = parseArguments(r.in);
            QVERIFY2(!p.ok, r.why);
            QVERIFY2(!p.error.isEmpty() && !p.error.contains(QLatin1Char('\n')), r.why);   // one line, for stderr
        }
        QStringList many2 = {u"--file-dialog"_s, u"open"_s};
        for(int i = 0; i < 70; ++i) {
            many2 << u"--print0"_s;
        }
        QVERIFY(parseArguments(many2).error.contains(u"too many arguments"_s));   // cut off before anything is looked at
        // exactly at the limits is fine
        QVERIFY(parseArguments(QStringList({u"--file-dialog"_s, u"open"_s, u"--title"_s, longText(1024)})).ok);
        QVERIFY(parseArguments(QStringList({u"--file-dialog"_s, u"open"_s, u"--filter"_s, longText(16384)})).ok);
        QVERIFY(parseArguments(QStringList({u"--file-dialog"_s, u"open"_s, u"--dir"_s, QString(2048, QChar(0x00e9))})).ok);
        QVERIFY(parseArguments(QStringList({u"--file-dialog"_s, u"open"_s, u"--parent-xid"_s, u"4294967295"_s})).ok);
    }

    void awkwardValuesAreKeptVerbatim() {
        // names with a newline, quotes, backslashes, lone surrogates, a leading space, an emoji: data, never interpreted
        const QString nasty = u" a\nb \"q\" \\ 'x' $(rm) `y` ; | & é👨‍👩‍👧 %s"_s;
        const Parsed p = parseArguments(QStringList({u"--file-dialog"_s, u"save"_s, u"--name"_s, nasty, u"--title"_s, u"<b>x</b>&amp;"_s, u"--dir"_s, u"/tmp/--json"_s}));
        QVERIFY2(p.ok, qPrintable(p.error));
        QCOMPARE(p.request.name, nasty);
        QCOMPARE(p.request.title, u"<b>x</b>&amp;"_s);
        QCOMPARE(p.request.dir, u"/tmp/--json"_s);
    }

    void helpIsNotAnError() {
        const Parsed p = parseArguments(args({u"--file-dialog"_s, u"--help"_s}));
        QVERIFY(p.ok && p.help);
        QByteArray so, se;
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"--help"_s}), &so, &se), int(Accepted));
        QVERIFY(so.startsWith("Usage: explorerqt --file-dialog"));
        QVERIFY(se.isEmpty());
        QVERIFY(usageText().contains(u"--print0"_s) && usageText().contains(u"Exit code"_s));
        so.clear();
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"open"_s, u"--help"_s}), &so, &se), int(Accepted));   // --help wins over the rest
        QVERIFY(so.startsWith("Usage"));
    }

    void formatLinesPrint0AndJson() {
        Request rq;
        const QStringList files = {u"/tmp/a b.txt"_s, u"/tmp/açúcar.txt"_s};
        QCOMPARE(formatResult(rq, true, files, QString()), QByteArray("/tmp/a b.txt\n/tmp/a\xc3\xa7\xc3\xba" "car.txt\n"));
        QCOMPARE(formatResult(rq, false, files, QString()), QByteArray());   // cancelled: nothing
        rq.format = OutputFormat::Print0;
        QCOMPARE(formatResult(rq, true, files, QString()), QByteArray("/tmp/a b.txt\0/tmp/a\xc3\xa7\xc3\xba" "car.txt\0", 31));
        QCOMPARE(formatResult(rq, false, files, QString()), QByteArray());
        rq.format = OutputFormat::Json;
        const QByteArray j = formatResult(rq, true, files, u"Texto (*.txt)"_s);
        QVERIFY(j.endsWith("\n"));
        const QJsonObject o = QJsonDocument::fromJson(j).object();
        QCOMPARE(o.value(u"accepted"_s).toBool(), true);
        QCOMPARE(o.value(u"files"_s).toArray().size(), 2);
        QCOMPARE(o.value(u"files"_s).toArray().at(1).toString(), files.at(1));
        QCOMPARE(o.value(u"filter"_s).toString(), u"Texto (*.txt)"_s);
    }

    void jsonEscapesHostileNames() {
        Request rq;
        rq.format = OutputFormat::Json;
        const QStringList files = {u"/tmp/a\"b\\c\nd\te\u2028f\u0001g</script>.txt"_s, u"/tmp/\u202etxt.exe"_s};
        const QByteArray j = formatResult(rq, true, files, u"F \"q\""_s);
        QVERIFY(!j.contains('\t') && j.count('\n') == 1);   // one line: the only newline is the final one
        const QJsonObject o = QJsonDocument::fromJson(j).object();
        QCOMPARE(o.value(u"files"_s).toArray().at(0).toString(), files.at(0));   // round trip: nothing was lost or interpreted
        QCOMPARE(o.value(u"files"_s).toArray().at(1).toString(), files.at(1));
        QCOMPARE(o.value(u"filter"_s).toString(), u"F \"q\""_s);
        const QJsonObject c = QJsonDocument::fromJson(formatResult(rq, false, files, u"X"_s)).object();
        QCOMPARE(c.value(u"accepted"_s).toBool(), false);
        QVERIFY(c.value(u"files"_s).toArray().isEmpty());
        QCOMPARE(c.value(u"filter"_s).toString(), QString());
    }

    void exitCodesAndStreams() {
        // accepted: 0 and the paths on stdout
        setDialogRunnerForTesting([](const Request&) { Outcome o; o.accepted = true; o.files = {u"/tmp/x.txt"_s}; o.selectedFilter = u"T (*.txt)"_s; return o; });
        QByteArray so, se;
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"open"_s}), &so, &se), int(Accepted));
        QCOMPARE(so, QByteArray("/tmp/x.txt\n"));
        QVERIFY(se.isEmpty());
        so.clear();
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"open"_s, u"--json"_s}), &so, &se), int(Accepted));
        QVERIFY(QJsonDocument::fromJson(so).object().value(u"accepted"_s).toBool());
        // cancelled: 1, nothing on stdout (Lines / Print0), the JSON says so
        setDialogRunnerForTesting([](const Request&) { return Outcome(); });
        so.clear();
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"open"_s}), &so, &se), int(Cancelled));
        QVERIFY(so.isEmpty() && se.isEmpty());
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"open"_s, u"--print0"_s}), &so, &se), int(Cancelled));
        QVERIFY(so.isEmpty());
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"open"_s, u"--json"_s}), &so, &se), int(Cancelled));
        QVERIFY(!QJsonDocument::fromJson(so).object().value(u"accepted"_s).toBool(true));
        // usage error: 2, stderr one line + hint, stdout empty, the dialog never ran
        bool ran = false;
        setDialogRunnerForTesting([&ran](const Request&) { ran = true; return Outcome(); });
        so.clear();
        se.clear();
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"open"_s, u"--bogus"_s}), &so, &se), int(UsageError));
        QVERIFY(so.isEmpty());
        QVERIFY(se.startsWith("explorerqt: --file-dialog: unknown option"));
        QVERIFY(se.contains("--help"));
        QVERIFY(!ran);
        // a path with a newline cannot be sent in Lines mode
        setDialogRunnerForTesting([](const Request&) { Outcome o; o.accepted = true; o.files = {u"/tmp/a\nb"_s}; return o; });
        so.clear();
        se.clear();
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"open"_s}), &so, &se), int(UsageError));
        QVERIFY(so.isEmpty());   // nothing a script could misread as two files
        QVERIFY(se.contains("newline"));
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"open"_s, u"--print0"_s}), &so, &se), int(Accepted));
        QCOMPARE(so, QByteArray("/tmp/a\nb\0", 9));
        so.clear();
        QCOMPARE(runFileDialogCli(args({u"--file-dialog"_s, u"open"_s, u"--json"_s}), &so, &se), int(Accepted));
        QCOMPARE(QJsonDocument::fromJson(so).object().value(u"files"_s).toArray().at(0).toString(), u"/tmp/a\nb"_s);
    }

    void theRunnerReceivesTheParsedRequest() {
        Request seen;
        setDialogRunnerForTesting([&seen](const Request& r) { seen = r; return Outcome(); });
        QByteArray so, se;
        QCOMPARE(runFileDialogCli(args({u"--file-dialog=folder"_s, u"--title"_s, u"Pasta"_s, u"--dir"_s, u"/srv"_s}), &so, &se), int(Cancelled));
        QCOMPARE(seen.mode, Mode::Folder);
        QCOMPARE(seen.title, u"Pasta"_s);
        QCOMPARE(seen.dir, u"/srv"_s);
    }
};

QTEST_APPLESS_MAIN(TstFdCli)
#include "tst_fdcli.moc"
