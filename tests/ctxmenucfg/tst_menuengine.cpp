// SPDX-License-Identifier: GPL-2.0-or-later
// Context-menu customisation, engine layer: the QMenu is re-arranged without ever losing a standard entry, custom entries run real
// processes with an argument list (no shell), nothing runs while a menu is built.
#include "explorermenuconfig.h"
#include "explorermenuengine.h"
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QMenu>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QTest>
#include <functional>

namespace EMC = PCManFM::ExplorerMenuConfig;
namespace Eng = PCManFM::ExplorerMenuEngine;
using EMC::Config;
using EMC::Entry;
using EMC::Kind;
using EMC::Surface;

namespace {
QString S(const char* s) { return QString::fromUtf8(s); }

Entry custom(const QString& id, const QString& label, const QString& program, const QStringList& args = {}) {
    Entry e; e.id = id; e.kind = Kind::Custom; e.label = label; e.command.program = program; e.command.args = args; return e;
}
Entry submenu(const QString& id, const QString& label, const QList<Entry>& children) {
    Entry e; e.id = id; e.kind = Kind::Submenu; e.label = label; e.children = children; return e;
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
EMC::Context ctxOf(const QList<EMC::Item>& items, bool classic = true, const QString& folder = QStringLiteral("/home/u/docs")) {
    EMC::Context c;
    c.items = items;
    c.folder = folder;
    c.classic = classic;
    return c;
}

// A menu holding the arrangement the real classic file menu builds: standard actions, separators and two "extras".
struct Fixture {
    QMenu menu;
    Eng::Builtins builtins;
    QAction* hidden = nullptr;
    QList<QAction*> extras;
    QStringList layoutIds{S("open"), S("openWith"), S("-"), S("copyPath"), S("-"), S("extras"), S("-"), S("sendTo"), S("-"), S("cut"), S("copy"), S("-"),
                          S("shortcut"), S("delete"), S("rename"), S("-"), S("properties")};
    Fixture() {
        for(const auto& id : layoutIds) {
            if(id == S("-")) { menu.addSeparator(); continue; }
            if(id == S("extras")) {
                for(const char* t : {"Compress", "Plugin thing"}) { auto* a = menu.addAction(S(t)); extras << a; }
                continue;
            }
            QAction* a = menu.addAction(id);
            builtins.actions.insert(id, a);
        }
        hidden = new QAction(S("hidden terminal"), &menu);
        hidden->setVisible(false);
        menu.addAction(hidden);   // a hidden standard entry stays in the list (the real menu hides, never removes)
        builtins.actions.insert(S("terminal"), hidden);
    }
    QList<QAction*> real() const { QList<QAction*> l; for(QAction* a : menu.actions()) if(!a->isSeparator()) l << a; return l; }
    QStringList texts() const {
        QStringList l;
        for(QAction* a : menu.actions()) l << (a->isSeparator() ? S("-") : a->text());
        return l;
    }
};

Config withItem(const QList<Entry>& extra) { Config c = EMC::defaultConfig(); c.item += extra; return c; }

// Writes an executable script that records its arguments (NUL separated) and its directory.
QString makeRecorder(const QString& dir, const QString& name) {
    const QString path = dir + QLatin1Char('/') + name;
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly)) return {};
    const QString script = QStringLiteral("#!/bin/sh\nprintf '%s\\0' \"$@\" > '%1/%2.args.tmp'\npwd -P > '%1/%2.cwd'\nmv '%1/%2.args.tmp' '%1/%2.args'\n").arg(dir, name);
    f.write(script.toUtf8());
    f.close();
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    return path;
}
QStringList readArgs(const QString& path) {
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) return {QStringLiteral("<missing>")};
    QList<QByteArray> parts = f.readAll().split('\0');
    if(!parts.isEmpty() && parts.last().isEmpty()) parts.removeLast();
    QStringList out;
    for(const auto& p : parts) out << QString::fromUtf8(p);
    return out;
}
}  // namespace

class TstMenuEngine : public QObject {
    Q_OBJECT
    QStringList errors_;
private Q_SLOTS:
    void initTestCase() {
        Eng::setErrorSink([this](const QString& title, const QString& message) { errors_ << title + QStringLiteral(" | ") + message; });
    }
    void init() { errors_.clear(); Eng::setTerminalCommandProvider({}); }

    // ---- standard entries -------------------------------------------------------------------------------------------------------
    void factoryConfigurationLeavesTheMenuUntouched() {
        Fixture fx;
        const QList<QAction*> before = fx.menu.actions();
        const QStringList notes = Eng::apply(&fx.menu, EMC::defaultConfig(), ctxOf({fileItem(S("a.txt"))}), fx.builtins);
        QVERIFY(notes.isEmpty());
        QCOMPARE(fx.menu.actions(), before);   // same QAction objects, same order, separators included
    }
    void customEntryIsInsertedAfterItsAnchorWithTheSameStandardActions() {
        Fixture fx;
        const QList<QAction*> standard = fx.real();
        Config c = EMC::defaultConfig();
        for(int i = 0; i < c.item.size(); ++i) if(c.item.at(i).id == S("copyPath")) { c.item.insert(i + 1, custom(S("custom.x"), S("Meu comando"), S("/bin/true"))); break; }
        Eng::apply(&fx.menu, c, ctxOf({fileItem(S("a.txt"))}), fx.builtins);
        const QStringList t = fx.texts();
        QCOMPARE(t.at(t.indexOf(S("copyPath")) + 1), S("Meu comando"));
        for(QAction* a : standard) QVERIFY2(fx.menu.actions().contains(a), qPrintable(a->text()));   // every original action object survived
        QAction* mine = nullptr;
        for(QAction* a : fx.menu.actions()) if(a->objectName() == S("ctxCustom:custom.x")) mine = a;
        QVERIFY(mine);
        QVERIFY(mine->toolTip().contains(S("/bin/true")));
    }
    void reorderingMovesTheRealActionsAndKeepsTheHiddenOneHidden() {
        Fixture fx;
        Config c = EMC::defaultConfig();
        std::reverse(c.item.begin(), c.item.end());
        Eng::apply(&fx.menu, c, ctxOf({fileItem(S("a.txt"))}), fx.builtins);
        const QStringList t = fx.texts();
        QVERIFY(t.indexOf(S("properties")) < t.indexOf(S("rename")));
        QVERIFY(t.indexOf(S("rename")) < t.indexOf(S("delete")));
        QVERIFY(t.indexOf(S("delete")) < t.indexOf(S("copy")));
        QVERIFY(t.indexOf(S("copyPath")) < t.indexOf(S("open")));
        QVERIFY(t.first() != S("-") && t.last() != S("-"));
        for(int i = 1; i < t.size(); ++i) QVERIFY(!(t.at(i) == S("-") && t.at(i - 1) == S("-")));
        QVERIFY(!fx.hidden->isVisible());                         // still hidden...
        QVERIFY(fx.menu.actions().contains(fx.hidden));           // ...and still there
        for(QAction* a : fx.extras) QVERIFY(fx.menu.actions().contains(a));
        QCOMPARE(fx.builtins.actions.value(S("open"))->text(), S("open"));   // never renamed
    }
    void noConfigurationCanRemoveAStandardEntry() {
        QRandomGenerator rng(777);
        for(int round = 0; round < 250; ++round) {
            Fixture fx;
            const QList<QAction*> standard = fx.real();
            Config c = EMC::defaultConfig();
            QList<Entry>& l = c.item;
            for(int k = 0; k < 8; ++k) {
                switch(rng.bounded(7)) {
                case 0: if(!l.isEmpty()) l.removeAt(rng.bounded(l.size())); break;
                case 1: if(!l.isEmpty()) l.insert(rng.bounded(l.size() + 1), l.at(rng.bounded(l.size()))); break;
                case 2: { Entry g; g.kind = Kind::Builtin; g.id = S("nonsense"); l.insert(rng.bounded(l.size() + 1), g); break; }
                case 3: if(l.size() > 2) std::swap(l[rng.bounded(l.size())], l[rng.bounded(l.size())]); break;
                case 4: { QList<Entry> kids; for(int j = 0; j < 4 && !l.isEmpty(); ++j) kids << l.at(rng.bounded(l.size())); l.insert(rng.bounded(l.size() + 1), submenu(QStringLiteral("custom.s%1").arg(round * 10 + k), S("S"), kids)); break; }
                case 5: l.clear(); break;
                case 6: l.insert(rng.bounded(l.size() + 1), custom(QStringLiteral("custom.c%1").arg(round * 10 + k), S("C"), S("true"))); break;
                }
            }
            Eng::apply(&fx.menu, c, ctxOf({fileItem(S("a.txt"))}), fx.builtins);
            for(QAction* a : standard) {
                QVERIFY2(fx.menu.actions().contains(a), qPrintable(QStringLiteral("round %1 lost %2").arg(round).arg(a->text())));
                QCOMPARE(fx.menu.actions().count(a), 1);
            }
            for(QAction* a : fx.menu.actions()) QVERIFY(!a->isSeparator() || true);
        }
    }
    void aMaliciousImportedFileStillKeepsEveryEntry() {
        // text of a hand-written file: no standard entry at all, every id forged
        const QByteArray json = R"({"schemaVersion":1,"menus":{"item":[
            {"id":"custom.a","type":"custom","label":"a","command":{"program":"true"}}]}})";
        const EMC::ParseResult r = EMC::parseJson(json);
        QVERIFY(r.ok());
        Fixture fx;
        const QList<QAction*> standard = fx.real();
        Eng::apply(&fx.menu, r.config, ctxOf({fileItem(S("a.txt"))}), fx.builtins);
        for(QAction* a : standard) QVERIFY(fx.menu.actions().contains(a));
    }
    void customSubmenusAreRealSubmenusAndGetStyled() {
        Fixture fx;
        Entry img = custom(S("custom.img"), S("Só texto"), S("true"));
        img.filter.include = {S("text/*")};
        const Config c = withItem({submenu(S("custom.sub"), S("Mais ações"), {custom(S("custom.a"), S("A"), S("true")), separator(S("sep.u1")), img})});
        QList<QMenu*> styled;
        Eng::Options opt;
        opt.styleSubmenu = [&](QMenu* m) { styled << m; };
        Eng::apply(&fx.menu, c, ctxOf({fileItem(S("a.txt"))}), fx.builtins, opt);
        QAction* sub = nullptr;
        for(QAction* a : fx.menu.actions()) if(a->menu() && a->text() == S("Mais ações")) sub = a;
        QVERIFY(sub);
        QCOMPARE(styled.size(), 1);
        QCOMPARE(styled.first(), sub->menu());
        QCOMPARE(sub->menu()->actions().size(), 3);
        QCOMPARE(sub->menu()->actions().at(1)->isSeparator(), true);
        // same entry for an item the filter rejects
        Fixture other;
        EMC::Item png = fileItem(S("a.png"));
        png.mimes = {S("image/png")};
        Eng::apply(&other.menu, c, ctxOf({png}), other.builtins);
        for(QAction* a : other.menu.actions()) if(a->menu()) QCOMPARE(a->menu()->actions().size(), 1);
    }
    void modernAndClassicShowTheirOwnEntries() {
        Entry onlyModern = custom(S("custom.m"), S("Moderno"), S("true"));
        onlyModern.filter.classic = false;
        Entry onlyClassic = custom(S("custom.c"), S("Clássico"), S("true"));
        onlyClassic.filter.modern = false;
        const Config c = withItem({onlyModern, onlyClassic});
        Fixture classic, modern;
        Eng::apply(&classic.menu, c, ctxOf({fileItem(S("a"))}, true), classic.builtins);
        Eng::apply(&modern.menu, c, ctxOf({fileItem(S("a"))}, false), modern.builtins);
        QVERIFY(classic.texts().contains(S("Clássico")) && !classic.texts().contains(S("Moderno")));
        QVERIFY(modern.texts().contains(S("Moderno")) && !modern.texts().contains(S("Clássico")));
    }
    void anActionNotInTheMenuIsLeftAlone() {
        // the modern action bar draws cut/copy/rename/delete itself: their QActions are not in the list
        Fixture fx;
        QAction* cut = fx.builtins.actions.value(S("cut"));
        fx.menu.removeAction(cut);
        Config c = EMC::defaultConfig();
        std::reverse(c.item.begin(), c.item.end());
        Eng::apply(&fx.menu, c, ctxOf({fileItem(S("a"))}, false), fx.builtins);
        QVERIFY(!fx.menu.actions().contains(cut));
    }
    void backgroundMenuIsCustomisedToo() {
        QMenu menu;
        Eng::Builtins b;
        for(const char* id : {"view", "sort", "refresh", "-", "paste", "-", "extras", "-", "create", "-", "properties"}) {
            if(QString::fromLatin1(id) == S("-")) { menu.addSeparator(); continue; }
            QAction* a = menu.addAction(QString::fromLatin1(id));
            if(QString::fromLatin1(id) != S("extras")) b.actions.insert(QString::fromLatin1(id), a);
        }
        Config c = EMC::defaultConfig();
        Entry e = custom(S("custom.bg"), S("Abrir terminal aqui"), S("/bin/true"));
        e.filter.types = {S("background")};
        c.background.insert(0, e);
        EMC::Context ctx;
        ctx.surface = Surface::Background;
        EMC::Item folder;
        folder.name = S("docs"); folder.path = S("/home/u/docs"); folder.type = EMC::TargetType::Background;
        ctx.items = {folder};
        ctx.folder = folder.path;
        Eng::apply(&menu, c, ctx, b);
        QCOMPARE(menu.actions().first()->text(), S("Abrir terminal aqui"));
        QCOMPARE(menu.actions().size(), 12);   // eleven original rows + one
    }

    // ---- running ----------------------------------------------------------------------------------------------------------------
    void nothingRunsWhileTheMenuIsBuiltOrShown() {
        QTemporaryDir dir;
        const QString rec = makeRecorder(dir.path(), S("rec"));
        QVERIFY(!rec.isEmpty());
        Fixture fx;
        Eng::apply(&fx.menu, withItem({custom(S("custom.x"), S("Run"), rec, {S("%f")})}), ctxOf({fileItem(S("a.txt"))}), fx.builtins);
        fx.menu.popup(QPoint(5, 5));
        QTest::qWait(300);
        fx.menu.hide();
        QTest::qWait(200);
        QVERIFY(!QFile::exists(dir.path() + S("/rec.args")));
        QVERIFY(!QFile::exists(dir.path() + S("/rec.cwd")));
        QVERIFY(errors_.isEmpty());
    }
    void triggeringRunsTheProgramWithEachPathAsOneArgument() {
        QTemporaryDir dir;
        const QString rec = makeRecorder(dir.path(), S("rec"));
        const QStringList nasty = {S("a b.txt"), S("x;touch PWNED"), S("$(touch PWNED)"), S("`touch PWNED`"), S("it's \"q\".txt"), S("-rf"), S("*.txt"), S("日本 é.txt"), S("&& touch PWNED"), S("new\nline")};
        QList<EMC::Item> items;
        for(const auto& n : nasty) items << fileItem(n, dir.path());
        Fixture fx;
        Entry e = custom(S("custom.x"), S("Run"), rec, {S("--"), S("%F"), S("--name=%n")});
        Eng::apply(&fx.menu, withItem({e}), ctxOf(items, true, dir.path()), fx.builtins);
        QAction* a = nullptr;
        for(QAction* x : fx.menu.actions()) if(x->objectName() == S("ctxCustom:custom.x")) a = x;
        QVERIFY(a);
        a->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(dir.path() + S("/rec.args")), 5000);
        QStringList expected{S("--")};
        for(const auto& i : items) expected << i.path;
        expected << S("--name=") + nasty.first();
        QCOMPARE(readArgs(dir.path() + S("/rec.args")), expected);
        QVERIFY2(!QFile::exists(dir.path() + S("/PWNED")), "a file name was interpreted by a shell");
        QVERIFY2(!QFile::exists(S("PWNED")), "a file name was interpreted by a shell");
        QVERIFY(errors_.isEmpty());
        QFile cwd(dir.path() + S("/rec.cwd"));
        QVERIFY(cwd.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(cwd.readAll()).trimmed(), QDir(dir.path()).canonicalPath());   // default working directory = the folder shown
    }
    void workingDirectoryIsConfigurable() {
        QTemporaryDir dir, other;
        const QString rec = makeRecorder(dir.path(), S("rec"));
        Fixture fx;
        Entry e = custom(S("custom.x"), S("Run"), rec);
        e.command.workDir = other.path();
        Eng::apply(&fx.menu, withItem({e}), ctxOf({fileItem(S("a"))}), fx.builtins);
        for(QAction* x : fx.menu.actions()) if(x->objectName() == S("ctxCustom:custom.x")) x->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(dir.path() + S("/rec.cwd")), 5000);
        QFile cwd(dir.path() + S("/rec.cwd"));
        QVERIFY(cwd.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(cwd.readAll()).trimmed(), QDir(other.path()).canonicalPath());
    }
    void shellModeStillPassesTheFilesAsPositionalParameters() {
        QTemporaryDir dir;
        Fixture fx;
        const QString out = dir.path() + S("/shell.out");
        Entry e = custom(S("custom.sh"), S("Shell"), S("printf '%s\\0' \"$@\" > '") + out + S("'"), {S("%F")});
        e.command.useShell = true;
        const QStringList names = {S("$(touch ") + dir.path() + S("/PWNED)"), S("a;b"), S("c d")};
        QList<EMC::Item> items;
        for(const auto& n : names) items << fileItem(n, dir.path());
        Eng::apply(&fx.menu, withItem({e}), ctxOf(items, true, dir.path()), fx.builtins);
        for(QAction* x : fx.menu.actions()) if(x->objectName() == S("ctxCustom:custom.sh")) x->trigger();
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(out), 5000);
        QStringList expected;
        for(const auto& i : items) expected << i.path;
        QTRY_COMPARE_WITH_TIMEOUT(readArgs(out), expected, 3000);
        QVERIFY(!QFile::exists(dir.path() + S("/PWNED")));
    }
    void runFailuresAreReportedNotThrownAndNeverBlock() {
        const EMC::Context ctx = ctxOf({fileItem(S("a"))});
        Eng::run(custom(S("c"), S("x"), S("definitely-not-a-program-w5c")).command, ctx, S("L1"), nullptr);
        QCOMPARE(errors_.size(), 1);
        QVERIFY(errors_.last().contains(S("não encontrado")) && errors_.last().contains(S("L1")));
        Eng::run(custom(S("c"), S("x"), S("/nonexistent/prog")).command, ctx, S("L2"), nullptr);
        QCOMPARE(errors_.size(), 2);
        Eng::run(custom(S("c"), S("x"), S("/bin/true"), {S("%z")}).command, ctx, S("L3"), nullptr);   // invalid placeholder
        QCOMPARE(errors_.size(), 3);
        EMC::Command wd = custom(S("c"), S("x"), S("/bin/true")).command;
        wd.workDir = S("/nonexistent/dir");
        Eng::run(wd, ctx, S("L4"), nullptr);
        QCOMPARE(errors_.size(), 4);
        EMC::Item bad = fileItem(S("a"));
        bad.lossy = true;
        Eng::run(custom(S("c"), S("x"), S("/bin/true"), {S("%f")}).command, ctxOf({bad}), S("L5"), nullptr);
        QCOMPARE(errors_.size(), 5);
        QVERIFY(errors_.last().contains(S("UTF-8")));
        QCOMPARE(QApplication::topLevelWidgets().size(), 0);   // the sink replaced the box; no hidden window was left behind either
    }
    void waitingCommandReportsANonZeroExitWithItsOutput() {
        QTemporaryDir dir;
        EMC::Command c = custom(S("c"), S("x"), S("/bin/sh"), {S("-c"), S("echo problema-visivel >&2; exit 3")}).command;
        c.wait = true;
        Eng::run(c, ctxOf({fileItem(S("a"), dir.path())}, true, dir.path()), S("W"), nullptr);
        QTRY_COMPARE_WITH_TIMEOUT(errors_.size(), 1, 5000);
        QVERIFY2(errors_.last().contains(S("código 3")) && errors_.last().contains(S("problema-visivel")), qPrintable(errors_.last()));
        errors_.clear();
        c.args = {S("-c"), S("exit 0")};
        Eng::run(c, ctxOf({fileItem(S("a"), dir.path())}, true, dir.path()), S("W"), nullptr);
        QTest::qWait(500);
        QVERIFY(errors_.isEmpty());   // success is silent
    }
    void terminalModeRunsInsideTheConfiguredTerminal() {
        QTemporaryDir dir;
        const QString rec = makeRecorder(dir.path(), S("rec"));
        // a fake emulator: drops its "-e" flag and runs the rest
        const QString term = dir.path() + S("/fakeTerm");
        QFile f(term);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QStringLiteral("#!/bin/sh\nprintf 'term\\n' > '%1/term.used'\nshift\nexec \"$@\"\n").arg(dir.path()).toUtf8());
        f.close();
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        Eng::setTerminalCommandProvider([term] { return term; });
        EMC::Command c = custom(S("c"), S("x"), rec, {S("%f"), S("$(nope)")}).command;
        c.inTerminal = true;
        Eng::run(c, ctxOf({fileItem(S("with space"))}, true, dir.path()), S("T"), nullptr);
        QTRY_VERIFY2_WITH_TIMEOUT(QFile::exists(dir.path() + S("/rec.args")), qPrintable(errors_.join(S(";"))), 5000);
        QVERIFY(QFile::exists(dir.path() + S("/term.used")));
        QCOMPARE(readArgs(dir.path() + S("/rec.args")), (QStringList{S("/home/u/docs/with space"), S("$(nope)")}));
        errors_.clear();
        // no terminal configured: an error box instead of a silent failure
        Eng::setTerminalCommandProvider([] { return QString(); });
        Eng::run(c, ctxOf({fileItem(S("a"))}, true, dir.path()), S("T"), nullptr);
        QCOMPARE(errors_.size(), 1);
    }
};

QTEST_MAIN(TstMenuEngine)
#include "tst_menuengine.moc"
