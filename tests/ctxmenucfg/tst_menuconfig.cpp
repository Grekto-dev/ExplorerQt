// SPDX-License-Identifier: GPL-2.0-or-later
// Context-menu customisation, model layer: schema/validation/migration/limits, matching, command expansion, plan and persistence.
#include "explorermenuconfig.h"
#include "explorermenustore.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTest>

namespace EMC = PCManFM::ExplorerMenuConfig;
namespace Store = PCManFM::ExplorerMenuStore;
using EMC::Config;
using EMC::Entry;
using EMC::Kind;
using EMC::Surface;

namespace {
QString S(const char* s) { return QString::fromUtf8(s); }

Entry custom(const QString& id, const QString& label, const QString& program, const QStringList& args = {}) {
    Entry e;
    e.id = id;
    e.kind = Kind::Custom;
    e.label = label;
    e.command.program = program;
    e.command.args = args;
    return e;
}
Entry submenu(const QString& id, const QString& label, const QList<Entry>& children) {
    Entry e;
    e.id = id;
    e.kind = Kind::Submenu;
    e.label = label;
    e.children = children;
    return e;
}
Entry separator(const QString& id) { Entry e; e.id = id; e.kind = Kind::Separator; return e; }

EMC::Item fileItem(const QString& name, const QStringList& mimes = {}, const QString& dir = QStringLiteral("/home/u/docs")) {
    EMC::Item it;
    it.name = name;
    it.path = dir + QLatin1Char('/') + name;
    it.url = QStringLiteral("file://") + it.path;
    it.type = EMC::TargetType::File;
    it.mimes = mimes;
    return it;
}
EMC::Context ctxOf(const QList<EMC::Item>& items, bool classic = true, Surface s = Surface::Item) {
    EMC::Context c;
    c.surface = s;
    c.items = items;
    c.folder = QStringLiteral("/home/u/docs");
    c.classic = classic;
    return c;
}
QStringList ids(const QList<EMC::PlanNode>& nodes) {
    QStringList l;
    for(const auto& n : nodes) l << (n.type == EMC::PlanNode::Type::Separator ? QStringLiteral("-") : n.id);
    return l;
}
// the arrangement a classic menu has for a typical file
QStringList baseFile() {
    return {S("open"), S("openWith"), S("-"), S("copyPath"), S("-"), S("extras"), S("-"), S("sendTo"), S("-"), S("cut"), S("copy"), S("-"),
            S("shortcut"), S("delete"), S("rename"), S("-"), S("properties")};
}
QStringList allBuiltinIds(Surface s) {
    QStringList l;
    for(const auto& b : EMC::builtinCatalog()) if(b.surface == s) l << QString::fromLatin1(b.id);
    return l;
}
QStringList builtinSequence(const QList<Entry>& root) {
    QStringList l;
    for(const auto& e : root) if(e.kind == Kind::Builtin) l << e.id;
    return l;
}
Config withItem(const QList<Entry>& extra) {
    Config c = EMC::defaultConfig();
    c.item += extra;
    return c;
}
bool hasError(const EMC::ParseResult& r, const QString& pointer) {
    for(const auto& p : r.errors) if(p.pointer == pointer) return true;
    return false;
}
QString allErrors(const EMC::ParseResult& r) { QStringList l; for(const auto& p : r.errors) l << EMC::describe(p); return l.join(QLatin1Char('\n')); }
}  // namespace

class TstMenuConfig : public QObject {
    Q_OBJECT
private Q_SLOTS:
    void initTestCase() {
        // private HOME/XDG before anything asks QStandardPaths
        static QTemporaryDir home(QDir::tempPath() + QStringLiteral("/w5c-cfg-XXXXXX"));
        QVERIFY(home.isValid());
        qputenv("HOME", home.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", (home.path() + QStringLiteral("/config")).toUtf8());
        qputenv("XDG_CACHE_HOME", (home.path() + QStringLiteral("/cache")).toUtf8());
        qputenv("XDG_DATA_HOME", (home.path() + QStringLiteral("/data")).toUtf8());
    }

    // ---- catalogue / defaults -------------------------------------------------------------------------------------------------
    void defaultConfigIsValidAndComplete() {
        const Config c = EMC::defaultConfig();
        QVERIFY2(EMC::validate(c).isEmpty(), qPrintable(EMC::describe(EMC::validate(c).value(0))));
        for(Surface s : {Surface::Item, Surface::Background}) {
            QStringList have = builtinSequence(c.layout(s));
            QCOMPARE(have, allBuiltinIds(s));   // catalogue order == factory order
            QVERIFY(EMC::isFactoryOrder(c.layout(s), s));
        }
        QCOMPARE(EMC::countCustom(c), 0);
    }
    void builtinIdsAreUniquePerSurfaceAndNeverLookCustom() {
        for(Surface s : {Surface::Item, Surface::Background}) {
            const QStringList l = allBuiltinIds(s);
            QCOMPARE(QSet<QString>(l.begin(), l.end()).size(), l.size());
            for(const auto& id : l) QVERIFY(EMC::isValidId(id) && !id.startsWith(QStringLiteral("custom.")) && !EMC::isFactorySeparatorId(id));
        }
    }

    // ---- JSON ------------------------------------------------------------------------------------------------------------------
    void jsonRoundTripKeepsEverything() {
        Entry a = custom(S("custom.a"), S("Converter para &PNG ✓ 日本語"), S("/usr/bin/convert"), {S("%f"), S("--name=%n"), S("a b"), S("é\"'$(x);")});
        a.icon = S("image-x-generic");
        a.command.workDir = S("%d");
        a.command.inTerminal = true;
        a.command.wait = true;
        a.filter.types = {S("file")};
        a.filter.include = {S("*.jpg"), S("image/*")};
        a.filter.exclude = {S("*.png")};
        a.filter.minSelected = 1;
        a.filter.maxSelected = 20;
        a.filter.modern = false;
        Entry sh = custom(S("custom.sh"), S("Shell"), S("echo \"$1\" | wc -c"), {S("%f")});
        sh.command.useShell = true;
        sh.enabled = false;
        Entry sub = submenu(S("custom.sub"), S("Mais"), {a, separator(S("sep.u1")), submenu(S("custom.sub2"), S("Dentro"), {sh})});
        Config c = withItem({sub});
        c.background.insert(2, custom(S("custom.bg"), S("Fundo"), S("true")));
        const QByteArray json = EMC::toJson(c);
        const EMC::ParseResult r = EMC::parseJson(json);
        QVERIFY2(r.ok(), qPrintable(allErrors(r)));
        QVERIFY(r.config == c);
        QCOMPARE(EMC::toJson(r.config), json);   // stable serialisation
        QVERIFY(!r.migrated);
    }
    void defaultConfigRoundTrips() {
        const EMC::ParseResult r = EMC::parseJson(EMC::toJson(EMC::defaultConfig()));
        QVERIFY2(r.ok(), qPrintable(allErrors(r)));
        QVERIFY(r.config == EMC::defaultConfig());
    }
    // ---- "Editar no editor de texto": the option "only on compatible files" (built-in "editor", key onlyCompatibleFiles) ---------------------------
    void editorOptionIsOnByDefaultAndInOldFilesWithoutTheKey() {
        QVERIFY(EMC::editorOnlyCompatible(EMC::defaultConfig()));
        const QByteArray factory = EMC::toJson(EMC::defaultConfig());
        QVERIFY2(!factory.contains("onlyCompatibleFiles"), "the default value is never written: files stay what older versions wrote");
        // a file of an older version (no key at all) and one whose layout lacks the entry: both mean ON
        const EMC::ParseResult r = EMC::parseJson(factory, true);
        QVERIFY2(r.ok(), qPrintable(allErrors(r)));
        QVERIFY(EMC::editorOnlyCompatible(r.config));
        Config noEditor = EMC::defaultConfig();
        noEditor.item.removeIf([](const Entry& e) { return e.kind == Kind::Builtin && e.id == S("editor"); });
        QVERIFY(EMC::editorOnlyCompatible(noEditor));
        EMC::normalize(&noEditor);
        QVERIFY(EMC::editorOnlyCompatible(noEditor));
        // the same through the store: a context-menu.json written before the option existed
        QTemporaryDir dir;
        const QString file = dir.filePath(S("context-menu.json"));
        { QFile f(file); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(factory); }
        Store::setFilePathOverride(file);
        Store::invalidate();
        QVERIFY(EMC::editorOnlyCompatible(Store::current()));
        QVERIFY(Store::currentWarnings().isEmpty());
        Store::setFilePathOverride(QString());
        Store::invalidate();
    }
    void editorOptionOffRoundTripsAndPersists() {
        Config c = EMC::defaultConfig();
        EMC::setEditorOnlyCompatible(&c, false);
        QVERIFY(!EMC::editorOnlyCompatible(c));
        QVERIFY(c != EMC::defaultConfig());                  // the editor sees a change (Apply enabled, Restore defaults turns it back on)
        QVERIFY2(!EMC::changesMenu(c, Surface::Item), "the option alone must not send every right click through the customisation engine");
        const QByteArray json = EMC::toJson(c);
        QVERIFY(json.contains("\"onlyCompatibleFiles\": false"));
        const EMC::ParseResult r = EMC::parseJson(json);
        QVERIFY2(r.ok(), qPrintable(allErrors(r)));
        QVERIFY(r.config == c);
        QVERIFY(!EMC::editorOnlyCompatible(r.config));
        EMC::setEditorOnlyCompatible(&c, true);
        QVERIFY(c == EMC::defaultConfig());
        // written by the store and read back by a fresh cache (what another window/process sees)
        QTemporaryDir dir;
        Store::setFilePathOverride(dir.filePath(S("context-menu.json")));
        Store::invalidate();
        QVERIFY(EMC::editorOnlyCompatible(Store::current()));
        Config off = EMC::defaultConfig();
        EMC::setEditorOnlyCompatible(&off, false);
        QString err;
        QVERIFY2(Store::setCurrent(off, &err), qPrintable(err));
        Store::invalidate();
        QVERIFY(!EMC::editorOnlyCompatible(Store::current()));
        QVERIFY(Store::isCustomized());
        QVERIFY(Store::setCurrent(EMC::defaultConfig(), &err));
        Store::invalidate();
        QVERIFY(EMC::editorOnlyCompatible(Store::current()));
        Store::setFilePathOverride(QString());
        Store::invalidate();
    }
    void editorOptionBelongsToTheEditorEntryAlone() {
        // the key on another standard entry is an unknown key (strict schema); a wrong value type is an error
        QByteArray json = EMC::toJson(EMC::defaultConfig());
        QByteArray other = json;
        other.replace("\"id\": \"copyPath\",", "\"id\": \"copyPath\", \"onlyCompatibleFiles\": false,");
        QVERIFY(other != json);
        QVERIFY(!EMC::parseJson(other).ok());
        QByteArray wrongType = json;
        wrongType.replace("\"id\": \"editor\",", "\"id\": \"editor\", \"onlyCompatibleFiles\": \"no\",");
        QVERIFY(wrongType != json);
        QVERIFY(!EMC::parseJson(wrongType).ok());
        // normalize keeps the flag on the editor only
        Config c = EMC::defaultConfig();
        for(Entry& e : c.item) if(e.kind == Kind::Builtin) e.onlyCompatible = false;
        EMC::normalize(&c);
        for(const Entry& e : c.item) if(e.kind == Kind::Builtin) QCOMPARE(e.onlyCompatible, e.id != S("editor"));
    }
    void textEditableMimeRule_data() {
        QTest::addColumn<QString>("mime"); QTest::addColumn<bool>("text");
        for(const char* m : {"text/plain", "application/json", "application/xml", "image/svg+xml", "application/x-shellscript", "application/x-desktop", "text/x-python",
                             "text/x-csrc", "application/javascript", "application/toml", "application/yaml", "application/x-subrip", "text/x-log", "text/x-makefile",
                             "text/markdown", "text/csv", "text/html", "application/x-zerosize"})
            QTest::newRow(m) << S(m) << true;
        for(const char* m : {"image/jpeg", "image/png", "audio/mpeg", "video/mp4", "application/pdf", "application/vnd.openxmlformats-officedocument.wordprocessingml.document",
                             "application/vnd.oasis.opendocument.text", "application/zip", "application/x-compressed-tar", "application/x-executable",
                             "application/x-pie-executable", "application/x-sharedlib", "application/octet-stream", "inode/directory", ""})
            QTest::newRow(m[0] ? m : "(empty)") << S(m) << false;
    }
    void textEditableMimeRule() {
        QFETCH(QString, mime); QFETCH(bool, text);
        QCOMPARE(EMC::isTextEditableMime(mime.toUtf8().constData()), text);
    }
    void customOnlyExportLeavesStandardEntriesOut() {
        Config c = withItem({custom(S("custom.a"), S("A"), S("true"))});
        const QByteArray json = EMC::toJson(c, EMC::ExportScope::CustomOnly);
        QVERIFY(!json.contains("\"builtin\""));
        QVERIFY(!json.contains("sep.f"));
        const EMC::ParseResult r = EMC::parseJson(json);
        QVERIFY2(r.ok(), qPrintable(allErrors(r)));
        QCOMPARE(EMC::countCustom(r.config), 1);
    }
    void malformedJsonIsReportedNotThrown() {
        for(const char* bad : {"", "{", "nope", "[1,2]", "{\"schemaVersion\":1,\"menus\":", "\xff\xfe"}) {
            const EMC::ParseResult r = EMC::parseJson(QByteArray(bad));
            QVERIFY2(!r.ok(), bad);
            QVERIFY(!r.errors.isEmpty());
        }
    }
    void oversizedFileIsRefusedBeforeParsing() {
        QByteArray big("{\"schemaVersion\":1,\"menus\":{\"item\":[]},\"x\":\"");
        big += QByteArray(int(EMC::kMaxFileBytes), 'a') + "\"}";
        const EMC::ParseResult r = EMC::parseJson(big);
        QVERIFY(!r.ok());
        QVERIFY(r.errors.first().message.contains(QStringLiteral("grande demais")));
    }
    void futureVersionIsRejectedWithItsNumber() {
        const EMC::ParseResult r = EMC::parseJson("{\"schemaVersion\":2,\"menus\":{}}");
        QVERIFY(!r.ok());
        QCOMPARE(r.fileVersion, 2);
        QVERIFY(hasError(r, S("/schemaVersion")));
        QVERIFY(r.errors.first().message.contains(QStringLiteral("futura")));
        QVERIFY(!EMC::parseJson("{\"schemaVersion\":-1,\"menus\":{}}").ok());
        QVERIFY(!EMC::parseJson("{\"schemaVersion\":1.5,\"menus\":{}}").ok());
        QVERIFY(!EMC::parseJson("{\"schemaVersion\":\"1\",\"menus\":{}}").ok());
    }
    void draftVersionZeroIsMigrated() {
        const QByteArray v0 = R"({"schemaVersion":0,"menu":{"item":[
            {"id":"custom.x","type":"custom","label":"X","command":{"program":"true"},"filter":{"selection":{"min":2,"max":5}}},
            {"id":"custom.s","type":"submenu","label":"S","children":[{"id":"custom.y","type":"custom","label":"Y","command":{"program":"true"},"filter":{"selection":{"min":1}}}]}]}})";
        const EMC::ParseResult r = EMC::parseJson(v0);
        QVERIFY2(r.ok(), qPrintable(allErrors(r)));
        QVERIFY(r.migrated);
        QCOMPARE(r.fileVersion, 0);
        QCOMPARE(r.config.item.at(0).filter.minSelected, 2);
        QCOMPARE(r.config.item.at(0).filter.maxSelected, 5);
        QCOMPARE(r.config.item.at(1).children.at(0).filter.minSelected, 1);
        QCOMPARE(r.config.schemaVersion, EMC::kSchemaVersion);
        // no version at all = the same draft, with a warning
        const EMC::ParseResult r2 = EMC::parseJson(R"({"menu":{"item":[]}})");
        QVERIFY2(r2.ok(), qPrintable(allErrors(r2)));
        QVERIFY(r2.migrated);
        QVERIFY(!r2.warnings.isEmpty());
    }
    void unknownKeysAndTypesAreErrorsWithPointers() {
        const EMC::ParseResult r = EMC::parseJson(R"({"schemaVersion":1,"extra":1,"menus":{"item":[
            {"id":"custom.a","type":"custom","label":"A","command":{"program":"true","args":["ok",3],"bogus":true},"filter":{"types":["file"],"contexts":["classic","retro"],"minSelected":-1}},
            {"id":"custom.b","type":"wizard"},
            {"id":"custom.c","type":"custom","label":5,"command":{"program":"true"}},
            {"id":"open","type":"builtin","label":"x"}]}})");
        QVERIFY(!r.ok());
        QVERIFY2(hasError(r, S("/extra")), qPrintable(allErrors(r)));
        QVERIFY2(hasError(r, S("/menus/item/0/command/bogus")), qPrintable(allErrors(r)));
        QVERIFY2(hasError(r, S("/menus/item/0/command/args/1")), qPrintable(allErrors(r)));
        QVERIFY2(hasError(r, S("/menus/item/0/filter/contexts/1")), qPrintable(allErrors(r)));
        QVERIFY2(hasError(r, S("/menus/item/0/filter/minSelected")), qPrintable(allErrors(r)));
        QVERIFY2(hasError(r, S("/menus/item/1/type")), qPrintable(allErrors(r)));
        QVERIFY2(hasError(r, S("/menus/item/2/label")), qPrintable(allErrors(r)));
        QVERIFY2(hasError(r, S("/menus/item/3/label")), qPrintable(allErrors(r)));
    }
    void pointersEscapeSlashesAndTildes() {
        const EMC::ParseResult r = EMC::parseJson(R"({"schemaVersion":1,"menus":{"item":[],"a/b~c":[]}})");
        QVERIFY(hasError(r, S("/menus/a~1b~0c")));
    }
    void semanticErrorsCarryTheEntryPointer() {
        Config c = withItem({custom(S("custom.a"), S(""), S("")), custom(S("custom.a"), S("dup"), S("true")),
                             custom(S("open"), S("reserved"), S("true")), custom(S("bad id!"), S("x"), S("true"))});
        const auto errors = EMC::validate(c);
        QStringList pointers;
        for(const auto& e : errors) pointers << e.pointer;
        const int base = EMC::defaultLayout(Surface::Item).size();
        QVERIFY2(pointers.contains(QStringLiteral("/menus/item/%1/label").arg(base)), qPrintable(pointers.join(S(" "))));
        QVERIFY(pointers.contains(QStringLiteral("/menus/item/%1/command").arg(base)));
        QVERIFY(pointers.contains(QStringLiteral("/menus/item/%1/id").arg(base + 1)));   // duplicate id
        QVERIFY(pointers.contains(QStringLiteral("/menus/item/%1/id").arg(base + 2)));   // reserved to a standard entry
        QVERIFY(pointers.contains(QStringLiteral("/menus/item/%1/id").arg(base + 3)));   // invalid characters
    }
    void builtinRulesAreEnforcedByTheSchema() {
        Config c = EMC::defaultConfig();
        Entry ghost; ghost.kind = Kind::Builtin; ghost.id = S("teleport");
        c.item.push_back(ghost);
        QVERIFY(!EMC::validate(c).isEmpty());
        Config d = EMC::defaultConfig();
        d.item.push_back(d.item.first());   // "open" twice
        QVERIFY(!EMC::validate(d).isEmpty());
        Config n = EMC::defaultConfig();
        Entry inner; inner.kind = Kind::Builtin; inner.id = S("copy");
        n.item.push_back(submenu(S("custom.s"), S("S"), {inner}));
        const auto errors = EMC::validate(n);
        QVERIFY(!errors.isEmpty());
        QVERIFY(errors.last().message.contains(QStringLiteral("raiz")) || errors.first().message.contains(QStringLiteral("raiz")));
        // a standard entry of the other surface is unknown here
        Config w = EMC::defaultConfig();
        Entry foreign; foreign.kind = Kind::Builtin; foreign.id = S("selectAll");
        w.item.push_back(foreign);
        QVERIFY(!EMC::validate(w).isEmpty());
    }
    void submenuDepthIsLimited() {
        Entry deepest = custom(S("custom.leaf"), S("leaf"), S("true"));
        QList<Entry> chain{deepest};
        for(int level = EMC::kMaxSubmenuDepth; level >= 1; --level) chain = {submenu(QStringLiteral("custom.s%1").arg(level), S("s"), chain)};
        QVERIFY2(EMC::validate(withItem(chain)).isEmpty(), "exactly the maximum depth must be accepted");
        QList<Entry> tooDeep{deepest};
        for(int level = EMC::kMaxSubmenuDepth + 1; level >= 1; --level) tooDeep = {submenu(QStringLiteral("custom.s%1").arg(level), S("s"), tooDeep)};
        QVERIFY(!EMC::validate(withItem(tooDeep)).isEmpty());
        // the same through the JSON parser (pointer of the offending submenu)
        const EMC::ParseResult r = EMC::parseJson(EMC::toJson(withItem(tooDeep)));
        QVERIFY(!r.ok());
        bool pointsDeep = false;
        for(const auto& p : r.errors) pointsDeep = pointsDeep || p.pointer.count(QStringLiteral("/children")) >= EMC::kMaxSubmenuDepth;
        QVERIFY2(pointsDeep, qPrintable(allErrors(r)));
    }
    void entryCountIsLimited() {
        QList<Entry> many;
        for(int i = 0; i < EMC::kMaxEntries; ++i) many << custom(QStringLiteral("custom.%1").arg(i), S("x"), S("true"));
        const EMC::ParseResult r = EMC::parseJson(EMC::toJson(withItem(many)));
        QVERIFY(!r.ok());
    }
    void unicodeSurvivesAndControlCharsAreRefused() {
        Entry e = custom(S("custom.u"), S("Ação ☃ 日本語 עברית 😀"), S("/bin/true"), {S("ñ"), S("😀 %f")});
        const EMC::ParseResult r = EMC::parseJson(EMC::toJson(withItem({e})));
        QVERIFY2(r.ok(), qPrintable(allErrors(r)));
        QCOMPARE(r.config.item.last().label, e.label);
        QCOMPARE(r.config.item.last().command.args, e.command.args);
        Entry bad = custom(S("custom.c"), S("a\nb"), S("true"));
        QVERIFY(!EMC::validate(withItem({bad})).isEmpty());
        Entry nul = custom(S("custom.n"), S("ok"), S("tr\0ue"));
        nul.command.program = QString::fromUtf8("tr\0ue", 5);
        QVERIFY(!EMC::validate(withItem({nul})).isEmpty());
    }
    void labelLengthIsLimited() {
        Entry e = custom(S("custom.l"), QString(EMC::kMaxLabel + 1, QLatin1Char('x')), S("true"));
        QVERIFY(!EMC::validate(withItem({e})).isEmpty());
        e.label = QString(EMC::kMaxLabel, QLatin1Char('x'));
        QVERIFY(EMC::validate(withItem({e})).isEmpty());
    }
    void importNeverExecutesAnything() {
        // Parsing a document full of commands has no side effect: the program below would create the proof file if it ran.
        QTemporaryDir dir;
        const QString proof = dir.path() + QStringLiteral("/proof");
        const QByteArray json = QByteArray(R"({"schemaVersion":1,"menus":{"item":[{"id":"custom.x","type":"custom","label":"x","command":{"program":"/bin/sh","shell":true,"args":["%f"]}}]}})");
        Entry e = custom(S("custom.p"), S("p"), S("/usr/bin/touch"), {proof});
        const EMC::ParseResult r = EMC::parseJson(EMC::toJson(withItem({e})) + QByteArray());
        QVERIFY(r.ok());
        QVERIFY(EMC::parseJson(json).ok());
        QVERIFY(!QFile::exists(proof));
    }

    // ---- commands & placeholders -----------------------------------------------------------------------------------------------
    void placeholderValidation() {
        const auto bad = [](const QStringList& args, const QString& program = QStringLiteral("p")) { EMC::Command c; c.program = program; c.args = args; return EMC::checkCommand(c); };
        QVERIFY(bad({S("%f"), S("%F"), S("--x=%n"), S("%d/%p"), S("%u"), S("%U"), S("%N"), S("100%%")}).isEmpty());
        QVERIFY(!bad({S("%x")}).isEmpty());
        QVERIFY(!bad({S("50%")}).isEmpty());
        QVERIFY(!bad({S("a%F")}).isEmpty());            // multi placeholders must be a whole argument
        QVERIFY(!bad({S("%F%F")}).isEmpty());
        QVERIFY(!bad({S("--files=%U")}).isEmpty());
        QVERIFY(!bad({}, S("%f")).isEmpty());           // the executable can never come from a selection
        QVERIFY(!bad({}, S("")).isEmpty());
        QVERIFY(!bad({}, S("   ")).isEmpty());
        QVERIFY(bad({}, S("/opt/100%%/run")).isEmpty());
        QStringList many;
        for(int i = 0; i <= EMC::kMaxArgs; ++i) many << S("x");
        QVERIFY(!bad(many).isEmpty());
        QVERIFY(!bad({QString(EMC::kMaxArgLength + 1, QLatin1Char('a'))}).isEmpty());
        EMC::Command wd;
        wd.program = S("p");
        for(const char* ok : {"/tmp", "%d", "%p/sub", "%d/x"}) { wd.workDir = S(ok); QVERIFY2(EMC::checkCommand(wd).isEmpty(), ok); }
        for(const char* nope : {"relative/dir", "%f", "%F", "~"}) { wd.workDir = S(nope); QVERIFY2(!EMC::checkCommand(wd).isEmpty(), nope); }
        // shell mode: the script text is free text ('%' means nothing there), the arguments are still checked
        EMC::Command sh;
        sh.program = S("printf '%s\\n' \"$@\"");
        sh.useShell = true;
        sh.args = {S("%f")};
        QVERIFY(EMC::checkCommand(sh).isEmpty());
        sh.args = {S("%z")};
        QVERIFY(!EMC::checkCommand(sh).isEmpty());
        QVERIFY(EMC::placeholderHelp().contains(QStringLiteral("%F")));
    }
    void commandsAreExpandedAsSeparateArgumentsNeverShellText() {
        const QStringList nasty = {S("a b"), S("x;rm -rf ~"), S("$(touch /tmp/x)"), S("`id`"), S("it's \"q\""), S("-rf"), S("*.txt"), S("é ü 日本"), S("--"),
                                   S("line\nbreak"), S("&& echo"), S("| cat"), S(">out"), S("~"), S("$HOME"), S("")};
        QList<EMC::Item> items;
        for(const auto& n : nasty) { if(n.isEmpty()) continue; items << fileItem(n); }
        EMC::Command c;
        c.program = S("/bin/prog");
        c.args = {S("--first=%f"), S("%F"), S("--name"), S("%n"), S("%N"), S("--dir"), S("%d"), S("%p"), S("%u"), S("%U"), S("100%%"), S("literal;$(not run)")};
        const EMC::Invocation inv = EMC::buildInvocation(c, ctxOf(items));
        QVERIFY2(inv.error.isEmpty(), qPrintable(inv.error));
        QCOMPARE(inv.program, S("/bin/prog"));
        QVERIFY(!inv.shell);
        const int n = items.size();
        // 1 + n + 2 + 1... : each file is exactly one argument
        QCOMPARE(inv.args.size(), 3 * n + 9);
        QCOMPARE(inv.args.at(0), S("--first=/home/u/docs/") + nasty.at(0));
        for(int i = 0; i < n; ++i) QCOMPARE(inv.args.at(1 + i), items.at(i).path);
        QCOMPARE(inv.args.at(1 + n), S("--name"));
        QCOMPARE(inv.args.at(2 + n), S("./") + nasty.at(0));   // every name travels as ./name
        // a name travels as ./name (never as an option, an editor command or an options file): the name still identifies the same file
        for(int i = 0; i < n; ++i) QCOMPARE(inv.args.at(3 + n + i), items.at(i).name.contains(QLatin1Char('/')) ? items.at(i).name : S("./") + items.at(i).name);   // (a real base name never has a slash)
        QCOMPARE(inv.args.at(3 + 2 * n), S("--dir"));
        QCOMPARE(inv.args.at(4 + 2 * n), S("/home/u/docs"));
        QCOMPARE(inv.args.at(5 + 2 * n), S("/home/u/docs"));   // parent of the first item
        QCOMPARE(inv.args.at(6 + 2 * n), items.at(0).url);
        QCOMPARE(inv.args.at(7 + 3 * n), S("100%"));
        QCOMPARE(inv.args.last(), S("literal;$(not run)"));
    }
    void workingDirectoryDefaultsToTheShownFolder() {
        EMC::Command c;
        c.program = S("/bin/true");
        QCOMPARE(EMC::buildInvocation(c, ctxOf({fileItem(S("a"))})).workDir, S("/home/u/docs"));
        c.workDir = S("%p/sub");
        QCOMPARE(EMC::buildInvocation(c, ctxOf({fileItem(S("a"))})).workDir, S("/home/u/docs/sub"));
        c.workDir = S("/var/tmp");
        QCOMPARE(EMC::buildInvocation(c, ctxOf({fileItem(S("a"))})).workDir, S("/var/tmp"));
    }
    void shellModeKeepsTheArgumentsAsPositionalParameters() {
        EMC::Command c;
        c.program = S("printf '%s\\n' \"$@\"");
        c.useShell = true;
        c.args = {S("%F")};
        const EMC::Invocation inv = EMC::buildInvocation(c, ctxOf({fileItem(S("a;b")), fileItem(S("$(id)"))}));
        QVERIFY(inv.error.isEmpty());
        QVERIFY(inv.shell);
        QCOMPARE(inv.program, S("/bin/sh"));
        QCOMPARE(inv.args.mid(0, 3), (QStringList{S("-c"), c.program, S("sh")}));
        QCOMPARE(inv.args.mid(3), (QStringList{S("/home/u/docs/a;b"), S("/home/u/docs/$(id)")}));
        QVERIFY(EMC::commandLineForDisplay(c).startsWith(QStringLiteral("/bin/sh -c")));
    }
    void unsafeOrUnavailableInputsRefuseToRun() {
        EMC::Command c;
        c.program = S("/bin/true");
        c.args = {S("%f")};
        EMC::Item lossy = fileItem(S("bad\xEF\xBF\xBD"));
        QVERIFY(!EMC::buildInvocation(c, ctxOf({lossy})).error.isEmpty());   // replacement char = the real name was not UTF-8
        EMC::Item flagged = fileItem(S("fine"));
        flagged.lossy = true;
        QVERIFY(!EMC::buildInvocation(c, ctxOf({flagged})).error.isEmpty());
        c.args = {S("%n")};   // %n of a lossy item is equally unfaithful
        QVERIFY(!EMC::buildInvocation(c, ctxOf({flagged})).error.isEmpty());
        c.args = {S("--ok")};   // not reading the item: nothing to refuse
        QVERIFY(EMC::buildInvocation(c, ctxOf({flagged})).error.isEmpty());
        EMC::Item remote = fileItem(S("r"));
        remote.path.clear();
        c.args = {S("%f")};
        QVERIFY(!EMC::buildInvocation(c, ctxOf({remote})).error.isEmpty());
        c.args = {S("%u")};
        QVERIFY(EMC::buildInvocation(c, ctxOf({remote})).error.isEmpty());
        c.args = {S("%f")};
        QVERIFY(!EMC::buildInvocation(c, ctxOf({})).error.isEmpty());
        EMC::Command invalid;
        QVERIFY(!EMC::buildInvocation(invalid, ctxOf({fileItem(S("a"))})).error.isEmpty());
    }
    void terminalWrapperIsAFixedScriptAroundTheCommand() {
        EMC::Invocation inv;
        inv.program = S("/bin/prog");
        inv.args = {S("a b"), S("$(x)")};
        const EMC::Invocation x = EMC::wrapInTerminal(inv, S("xterm -hold"));
        QCOMPARE(x.program, S("xterm"));
        QCOMPARE(x.args.mid(0, 4), (QStringList{S("-hold"), S("-e"), S("/bin/sh"), S("-c")}));
        QVERIFY(x.args.at(4).contains(QStringLiteral("\"$0\" \"$@\"")));
        QVERIFY(!x.args.at(4).contains(QStringLiteral("prog")));         // no user text inside the script
        QCOMPARE(x.args.mid(5), (QStringList{S("/bin/prog"), S("a b"), S("$(x)")}));
        QCOMPARE(EMC::wrapInTerminal(inv, S("/usr/bin/gnome-terminal")).args.first(), S("--"));
        QVERIFY(!EMC::wrapInTerminal(inv, S("  ")).error.isEmpty());
        EMC::Invocation failed;
        failed.error = S("x");
        QCOMPARE(EMC::wrapInTerminal(failed, S("xterm")).error, S("x"));
    }

    // ---- matching --------------------------------------------------------------------------------------------------------------
    void filtersByTypeMimeGlobAndSelection() {
        Entry e = custom(S("custom.e"), S("E"), S("true"));
        EMC::Item png = fileItem(S("Foto.PNG"), {S("image/png"), S("application/octet-stream")});
        EMC::Item txt = fileItem(S("nota.txt"), {S("text/plain")});
        EMC::Item dir; dir.name = S("pasta"); dir.path = S("/home/u/pasta"); dir.type = EMC::TargetType::Folder; dir.mimes = {S("inode/directory")};
        EMC::Item drive; drive.name = S("USB"); drive.type = EMC::TargetType::Drive;
        QVERIFY(EMC::matches(e, ctxOf({png})));                       // empty filter = everywhere on this surface
        QVERIFY(EMC::matches(e, ctxOf({dir})));
        QVERIFY(EMC::matches(e, ctxOf({drive})));
        QVERIFY(!EMC::matches(e, ctxOf({}, true)));                   // nothing selected on the item surface
        QVERIFY(!EMC::matches(e, ctxOf({dir}, true, Surface::Background)));   // type background only
        e.filter.types = {S("file")};
        QVERIFY(EMC::matches(e, ctxOf({png, txt})));
        QVERIFY(!EMC::matches(e, ctxOf({png, dir})));                 // EVERY selected item must be of an accepted type
        e.filter.types = {S("folder"), S("drive")};
        QVERIFY(EMC::matches(e, ctxOf({dir})) && EMC::matches(e, ctxOf({drive})) && !EMC::matches(e, ctxOf({png})));
        e.filter.types.clear();
        e.filter.include = {S("*.png"), S("*.jpg")};
        QVERIFY(EMC::matches(e, ctxOf({png})));                       // case-insensitive
        QVERIFY(!EMC::matches(e, ctxOf({png, txt})));                 // every item must match the include list
        e.filter.include = {S("image/*")};
        QVERIFY(EMC::matches(e, ctxOf({png})) && !EMC::matches(e, ctxOf({txt})));
        e.filter.include = {S("text/plain"), S("image/png")};
        QVERIFY(EMC::matches(e, ctxOf({png, txt})));
        e.filter.include = {S("application/*")};                      // an ancestor MIME also counts
        QVERIFY(EMC::matches(e, ctxOf({png})));
        e.filter.include.clear();
        e.filter.exclude = {S("*.txt")};
        QVERIFY(EMC::matches(e, ctxOf({png})) && !EMC::matches(e, ctxOf({png, txt})));   // ANY excluded item hides it
        e.filter.exclude = {S("text/*")};
        QVERIFY(!EMC::matches(e, ctxOf({txt})));
        e.filter.exclude.clear();
        e.filter.minSelected = 2;
        QVERIFY(!EMC::matches(e, ctxOf({png})) && EMC::matches(e, ctxOf({png, txt})));
        e.filter.minSelected = 0;
        e.filter.maxSelected = 1;
        QVERIFY(EMC::matches(e, ctxOf({png})) && !EMC::matches(e, ctxOf({png, txt})));
    }
    void filtersFollowTheMenuStyleAndEnabledFlag() {
        Entry e = custom(S("custom.e"), S("E"), S("true"));
        e.filter.modern = false;
        QVERIFY(EMC::matches(e, ctxOf({fileItem(S("a"))}, true)));
        QVERIFY(!EMC::matches(e, ctxOf({fileItem(S("a"))}, false)));
        e.filter.modern = true;
        e.filter.classic = false;
        QVERIFY(!EMC::matches(e, ctxOf({fileItem(S("a"))}, true)));
        e.filter.classic = true;
        e.enabled = false;
        QVERIFY(!EMC::matches(e, ctxOf({fileItem(S("a"))})));
        QVERIFY(EMC::matches(EMC::defaultLayout(Surface::Item).first(), ctxOf({})));   // standard entries are never filtered
    }
    void backgroundMenuActsOnTheFolder() {
        EMC::Item folder;
        folder.name = S("docs");
        folder.path = S("/home/u/docs");
        folder.type = EMC::TargetType::Background;
        folder.mimes = {S("inode/directory")};
        Entry e = custom(S("custom.e"), S("E"), S("true"), {S("%f")});
        e.filter.types = {S("background")};
        e.filter.include = {S("docs")};
        const EMC::Context ctx = ctxOf({folder}, true, Surface::Background);
        QVERIFY(EMC::matches(e, ctx));
        QCOMPARE(ctx.count(), 0);
        e.filter.minSelected = 1;
        QVERIFY(!EMC::matches(e, ctx));   // a background click selects nothing
        QCOMPARE(EMC::buildInvocation(e.command, ctx).args, (QStringList{S("/home/u/docs")}));
    }
    void invalidPatternsAreRejected() {
        QVERIFY(EMC::validatePattern(S("*.png")).isEmpty());
        QVERIFY(EMC::validatePattern(S("image/*")).isEmpty());
        QVERIFY(EMC::validatePattern(S("application/vnd.oasis+xml")).isEmpty());
        QVERIFY(!EMC::validatePattern(S("")).isEmpty());
        QVERIFY(!EMC::validatePattern(S("a/b/c")).isEmpty());
        QVERIFY(!EMC::validatePattern(S("image/ png")).isEmpty());
        QVERIFY(!EMC::validatePattern(QString(EMC::kMaxPatternLength + 1, QLatin1Char('a'))).isEmpty());
        Entry e = custom(S("custom.p"), S("P"), S("true"));
        e.filter.include = {S("*.png"), S("bad/")};
        QVERIFY(EMC::validate(withItem({e})).last().pointer.endsWith(S("filter/include/1")));
        e.filter.include.clear();
        e.filter.minSelected = 5;
        e.filter.maxSelected = 2;
        QVERIFY(!EMC::validate(withItem({e})).isEmpty());
        e.filter.minSelected = 0;
        e.filter.maxSelected = 0;
        e.filter.types = {S("background")};   // not a type of the item menu
        QVERIFY(!EMC::validate(withItem({e})).isEmpty());
        e.filter.types = {S("starship")};
        QVERIFY(!EMC::validate(withItem({e})).isEmpty());
        e.filter.types.clear();
        e.filter.classic = e.filter.modern = false;
        QVERIFY(!EMC::validate(withItem({e})).isEmpty());
    }

    // ---- normalisation: standard entries never go away --------------------------------------------------------------------------
    void normalizeReinsertsMissingStandardEntriesAtTheirFactoryPlace() {
        Config c = EMC::defaultConfig();
        c.item.removeIf([](const Entry& e) { return e.kind == Kind::Builtin && (e.id == S("copy") || e.id == S("properties") || e.id == S("open")); });
        const QStringList notes = EMC::normalize(&c);
        QCOMPARE(notes.size(), 1);   // one summary note, not one per entry
        QVERIFY(notes.first().contains(QStringLiteral("3 itens padrão")));
        QCOMPARE(builtinSequence(c.item), allBuiltinIds(Surface::Item));
        QVERIFY(EMC::isFactoryOrder(c.item, Surface::Item));   // the factory separators were never touched
        QVERIFY(EMC::validate(c).isEmpty());
        QVERIFY(notes.first().contains(QStringLiteral("reinseridos")));
    }
    void normalizeDropsDuplicatesNestedAndUnknownButKeepsEverythingElse() {
        Config c = EMC::defaultConfig();
        Entry dup; dup.kind = Kind::Builtin; dup.id = S("cut");
        Entry ghost; ghost.kind = Kind::Builtin; ghost.id = S("ghost");
        Entry nested; nested.kind = Kind::Builtin; nested.id = S("rename");
        c.item.push_back(dup);
        c.item.push_back(ghost);
        c.item.push_back(submenu(S("custom.s"), S("S"), {nested, custom(S("custom.k"), S("K"), S("true"))}));
        EMC::normalize(&c);
        QCOMPARE(builtinSequence(c.item), allBuiltinIds(Surface::Item));
        QCOMPARE(c.item.last().children.size(), 1);   // the nested standard entry went back to the root
        QVERIFY(EMC::validate(c).isEmpty());
    }
    void normalizeRenewsCollidingCustomIds() {
        Config c = withItem({custom(S("custom.a"), S("A"), S("true")), custom(S("custom.a"), S("B"), S("true")), custom(S("copy"), S("C"), S("true"))});
        EMC::normalize(&c);
        QSet<QString> seen;
        for(const auto& e : c.item) { QVERIFY(!seen.contains(e.id)); seen.insert(e.id); }
        QVERIFY(EMC::validate(c).isEmpty());
    }
    void emptyConfigBecomesTheFactoryMenu() {
        Config c;
        EMC::normalize(&c);
        QVERIFY(c == EMC::defaultConfig() || (builtinSequence(c.item) == allBuiltinIds(Surface::Item) && builtinSequence(c.background) == allBuiltinIds(Surface::Background)));
        Config d = EMC::defaultConfig();
        d.item.clear();
        d.background.clear();
        EMC::normalize(&d);
        QCOMPARE(builtinSequence(d.item), allBuiltinIds(Surface::Item));
    }
    void reorderedStandardEntriesStayReordered() {
        Config c = EMC::defaultConfig();
        std::reverse(c.item.begin(), c.item.end());
        const QStringList before = builtinSequence(c.item);
        EMC::normalize(&c);
        QCOMPARE(builtinSequence(c.item), before);
        QVERIFY(!EMC::isFactoryOrder(c.item, Surface::Item));
    }

    // ---- import / export -------------------------------------------------------------------------------------------------------
    void mergeAppendsCustomEntriesAndKeepsTheCurrentOrder() {
        Config current = EMC::defaultConfig();
        std::swap(current.item[0], current.item[2]);   // user order: openNewWindow ... open (a standard entry moved)
        current.item.push_back(custom(S("custom.mine"), S("Mine"), S("true")));
        Config incoming = withItem({custom(S("custom.mine"), S("Theirs"), S("true")), submenu(S("custom.sub"), S("Sub"), {custom(S("custom.mine2"), S("Deep"), S("true"))})});
        std::reverse(incoming.item.begin(), incoming.item.begin() + 5);   // its order of standard entries must be ignored
        QStringList notes;
        const Config merged = EMC::importInto(current, incoming, EMC::ImportMode::Merge, &notes);
        QCOMPARE(builtinSequence(merged.item), builtinSequence(current.item));
        QCOMPARE(EMC::countCustom(merged), 4);
        QSet<QString> ids;
        for(const auto& e : merged.item) { if(e.kind == Kind::Builtin || EMC::isFactorySeparatorId(e.id)) continue; QVERIFY(!ids.contains(e.id)); ids.insert(e.id); }
        QVERIFY(EMC::validate(merged).isEmpty());
        QCOMPARE(merged.item.at(merged.item.size() - 2).label, S("Theirs"));
    }
    void replaceTakesTheImportedOrderAndStillKeepsEveryStandardEntry() {
        Config incoming = EMC::defaultConfig();
        std::reverse(incoming.item.begin(), incoming.item.end());
        incoming.item.removeIf([](const Entry& e) { return e.kind == Kind::Builtin && e.id == S("delete"); });   // "delete" the standard entry
        incoming.item.push_back(custom(S("custom.n"), S("N"), S("true")));
        QStringList notes;
        const Config out = EMC::importInto(EMC::defaultConfig(), incoming, EMC::ImportMode::Replace, &notes);
        const QStringList got = builtinSequence(out.item);
        const QStringList all = allBuiltinIds(Surface::Item);
        QCOMPARE(QSet<QString>(got.begin(), got.end()), QSet<QString>(all.begin(), all.end()));
        QCOMPARE(got.size(), all.size());
        QVERIFY(got.indexOf(S("properties")) < got.indexOf(S("open")));   // the imported (reversed) order won
        QVERIFY(!notes.isEmpty());   // the repair is reported
        QCOMPARE(EMC::countCustom(out), 1);
    }
    void importSummaryListsEveryCommandIncludingShellOnes() {
        Entry sh = custom(S("custom.sh"), S("Perigo"), S("rm -rf \"$1\""), {S("%f")});
        sh.command.useShell = true;
        Entry term = custom(S("custom.t"), S("Term"), S("htop"));
        term.command.inTerminal = true;
        Config c = withItem({sh, submenu(S("custom.s"), S("S"), {term})});
        c.background.push_back(custom(S("custom.b"), S("B"), S("/usr/bin/xdg-open"), {S("%d")}));
        const auto list = EMC::commandList(c);
        QCOMPARE(list.size(), 3);
        QVERIFY(list.at(0).shell && !list.at(0).terminal);
        QVERIFY(list.at(1).terminal);
        QVERIFY(list.at(1).pointer.contains(QStringLiteral("/children/")));
        QVERIFY(list.at(2).pointer.startsWith(QStringLiteral("/menus/background")));
        QVERIFY(list.at(0).commandLine.contains(QStringLiteral("rm -rf")));
        QVERIFY(list.at(2).commandLine.contains(QStringLiteral("xdg-open")));
        // warnings carry the dangerous ones at parse time
        const EMC::ParseResult r = EMC::parseJson(EMC::toJson(c));
        QVERIFY(r.ok());
        bool shellWarned = false;
        for(const auto& w : r.warnings) shellWarned = shellWarned || w.pointer.endsWith(QStringLiteral("/shell"));
        QVERIFY(shellWarned);
    }

    // ---- plan --------------------------------------------------------------------------------------------------------------------
    void factoryConfigKeepsTheBaseArrangementExactly() {
        QCOMPARE(ids(EMC::plan(EMC::defaultConfig(), ctxOf({fileItem(S("a"))}), baseFile())), baseFile());
    }
    void factoryOrderInsertsCustomEntriesAfterTheirAnchor() {
        Config c = EMC::defaultConfig();
        const int at = [&] { for(int i = 0; i < c.item.size(); ++i) if(c.item.at(i).id == S("copyPath")) return i + 1; return -1; }();
        c.item.insert(at, custom(S("custom.x"), S("X"), S("true")));
        c.item.insert(at + 1, separator(S("sep.u1")));
        c.item.insert(at + 2, custom(S("custom.y"), S("Y"), S("true")));
        const QStringList out = ids(EMC::plan(c, ctxOf({fileItem(S("a"))}), baseFile()));
        // the base keeps its own shape; X, a user separator and Y follow copyPath
        QCOMPARE(out.mid(0, 7), (QStringList{S("open"), S("openWith"), S("-"), S("copyPath"), S("custom.x"), S("-"), S("custom.y")}));
        QCOMPARE(out.mid(7), baseFile().mid(4));
    }
    void anchorFallsBackToTheNearestPresentPredecessor() {
        Config c = EMC::defaultConfig();
        // the entry follows "terminal" in the layout, but "terminal" is not in this menu: it goes after the nearest earlier entry that is ("open")
        for(int i = 0; i < c.item.size(); ++i) if(c.item.at(i).id == S("terminal")) { c.item.insert(i + 1, custom(S("custom.z"), S("Z"), S("true"))); break; }
        const QStringList out = ids(EMC::plan(c, ctxOf({fileItem(S("a"))}), baseFile()));
        QCOMPARE(out.mid(0, 3), (QStringList{S("open"), S("custom.z"), S("openWith")}));
        // nothing precedes it at all: it leads the menu
        Config d = EMC::defaultConfig();
        d.item.insert(0, custom(S("custom.first"), S("F"), S("true")));
        QCOMPARE(ids(EMC::plan(d, ctxOf({fileItem(S("a"))}), baseFile())).first(), S("custom.first"));
    }
    void userOrderOverridesTheBaseAndSkipsAbsentEntries() {
        Config c = EMC::defaultConfig();
        std::reverse(c.item.begin(), c.item.end());
        const QStringList out = ids(EMC::plan(c, ctxOf({fileItem(S("a"))}), baseFile()));
        QStringList builtinsOut;
        for(const auto& id : out) if(id != S("-")) builtinsOut << id;
        QStringList expected = baseFile();
        expected.removeAll(S("-"));
        std::sort(expected.begin(), expected.end());
        QStringList got = builtinsOut;
        std::sort(got.begin(), got.end());
        QCOMPARE(got, expected);   // exactly the entries of the base: all present, none invented
        QCOMPARE(builtinsOut.first(), S("properties"));
        QCOMPARE(builtinsOut.last(), S("open"));
        QVERIFY(out.first() != S("-") && out.last() != S("-"));
    }
    void separatorsAreCollapsed() {
        Config c = EMC::defaultConfig();
        std::reverse(c.item.begin(), c.item.end());
        c.item.insert(0, separator(S("sep.u1")));
        c.item.insert(1, separator(S("sep.u2")));
        c.item.push_back(separator(S("sep.u3")));
        const QStringList out = ids(EMC::plan(c, ctxOf({fileItem(S("a"))}), {S("open"), S("-"), S("-"), S("properties")}));
        QCOMPARE(out, (QStringList{S("properties"), S("-"), S("open")}));
    }
    void customSubmenuFilteringAndEmptySubmenuDisappears() {
        Entry img = custom(S("custom.img"), S("Img"), S("true"));
        img.filter.include = {S("image/*")};
        Entry any = custom(S("custom.any"), S("Any"), S("true"));
        Entry sub = submenu(S("custom.sub"), S("Sub"), {img, separator(S("sep.u9")), any});
        Entry onlyImg = submenu(S("custom.only"), S("OnlyImg"), {img});
        const Config c = withItem({sub, onlyImg});
        const auto png = fileItem(S("a.png"), {S("image/png")});
        const auto txt = fileItem(S("a.txt"), {S("text/plain")});
        const auto forPng = EMC::plan(c, ctxOf({png}), baseFile());
        const auto forTxt = EMC::plan(c, ctxOf({txt}), baseFile());
        const auto subOf = [](const QList<EMC::PlanNode>& l, const QString& id) -> const EMC::PlanNode* { for(const auto& n : l) if(n.id == id) return &n; return nullptr; };
        QVERIFY(subOf(forPng, S("custom.sub")) && subOf(forPng, S("custom.sub"))->children.size() == 3);
        QVERIFY(subOf(forPng, S("custom.only")));
        QVERIFY(subOf(forTxt, S("custom.sub")));
        QCOMPARE(ids(subOf(forTxt, S("custom.sub"))->children), (QStringList{S("custom.any")}));   // separator trimmed with the hidden item
        QVERIFY(!subOf(forTxt, S("custom.only")));                                                   // nothing to show: the submenu is not shown
    }
    void aBrokenConfigStillYieldsEveryPresentStandardEntry() {
        // "malicious" documents built by hand: missing, duplicated, nested, unknown standard entries and a hostile order
        QRandomGenerator rng(12345);
        const QStringList present = baseFile();
        QStringList mustHave = present;
        mustHave.removeAll(S("-"));
        for(int round = 0; round < 300; ++round) {
            Config c = EMC::defaultConfig();
            QList<Entry>& l = c.item;
            for(int k = 0; k < 6; ++k) {
                switch(rng.bounded(7)) {
                case 0: if(!l.isEmpty()) l.removeAt(rng.bounded(l.size())); break;
                case 1: if(!l.isEmpty()) l.insert(rng.bounded(l.size() + 1), l.at(rng.bounded(l.size()))); break;
                case 2: { Entry g; g.kind = Kind::Builtin; g.id = S("bogus"); l.insert(rng.bounded(l.size() + 1), g); break; }
                case 3: if(l.size() > 2) std::swap(l[rng.bounded(l.size())], l[rng.bounded(l.size())]); break;
                case 4: { QList<Entry> kids; for(int j = 0; j < 3 && !l.isEmpty(); ++j) kids << l.at(rng.bounded(l.size())); l.insert(rng.bounded(l.size() + 1), submenu(QStringLiteral("custom.s%1").arg(round * 10 + k), S("S"), kids)); break; }
                case 5: l.clear(); break;
                case 6: l.insert(rng.bounded(l.size() + 1), custom(QStringLiteral("custom.c%1").arg(round * 10 + k), S("C"), S("true"))); break;
                }
            }
            QStringList warnings;
            const QStringList out = ids(EMC::plan(c, ctxOf({fileItem(S("a"))}), present, &warnings));
            QStringList got;
            for(const auto& id : out) if(id != S("-") && !id.startsWith(QStringLiteral("custom."))) got << id;
            QStringList want = mustHave;
            std::sort(got.begin(), got.end());
            std::sort(want.begin(), want.end());
            QCOMPARE(got, want);
        }
    }

    // ---- persistence -----------------------------------------------------------------------------------------------------------
    void storeWritesAtomicallyAndKeepsABackup() {
        QTemporaryDir dir;
        const QString path = dir.path() + QStringLiteral("/sub/context-menu.json");
        const Config first = withItem({custom(S("custom.a"), S("A"), S("true"))});
        QString error;
        QVERIFY2(Store::save(path, first, &error), qPrintable(error));
        QVERIFY(!QFile::exists(path + QStringLiteral(".bak")));
        const Config second = withItem({custom(S("custom.b"), S("B"), S("true"))});
        QVERIFY2(Store::save(path, second, &error), qPrintable(error));
        QVERIFY(QFile::exists(path + QStringLiteral(".bak")));
        QCOMPARE(QDir(dir.path() + QStringLiteral("/sub")).entryList(QDir::Files).size(), 2);   // no temp file left behind
        const auto bak = Store::load(path + QStringLiteral(".bak"));
        QVERIFY(bak.config == first);
        const auto now = Store::load(path);
        QVERIFY(!now.corrupt && now.config == second);
    }
    void storeRefusesToWriteAnInvalidConfigAndLeavesTheFileAlone() {
        QTemporaryDir dir;
        const QString path = dir.path() + QStringLiteral("/m.json");
        QVERIFY(Store::save(path, EMC::defaultConfig()));
        const QByteArray before = [&] { QFile f(path); f.open(QIODevice::ReadOnly); return f.readAll(); }();
        QString error;
        QVERIFY(!Store::save(path, withItem({custom(S("custom.a"), S(""), S(""))}), &error));
        QVERIFY(!error.isEmpty());
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QCOMPARE(f.readAll(), before);
    }
    void aCorruptFileFallsBackToTheFactoryMenuAndWarns() {
        QTemporaryDir dir;
        const QString path = dir.path() + QStringLiteral("/m.json");
        for(const QByteArray& junk : {QByteArray("{ not json"), QByteArray(), QByteArray("[]"), QByteArray("{\"schemaVersion\":9,\"menus\":{}}"),
                                      QByteArray("{\"schemaVersion\":1,\"menus\":{\"item\":[{\"id\":\"x\"}]}}"), QByteArray(4 << 20, 'x')}) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write(junk);
            f.close();
            const auto r = Store::load(path);
            QVERIFY(r.corrupt);
            QVERIFY(r.config == EMC::defaultConfig());
            QVERIFY(!r.warnings.isEmpty());
            QVERIFY(r.warnings.first().contains(path));
        }
        QVERIFY(!Store::load(dir.path() + QStringLiteral("/missing.json")).exists);
        QVERIFY(Store::load(dir.path() + QStringLiteral("/missing.json")).config == EMC::defaultConfig());
    }
    void aValidFileMissingStandardEntriesIsRepairedOnLoad() {
        QTemporaryDir dir;
        const QString path = dir.path() + QStringLiteral("/m.json");
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"schemaVersion":1,"menus":{"item":[{"id":"custom.a","type":"custom","label":"A","command":{"program":"true"}}]}})");
        f.close();
        const auto r = Store::load(path);
        QVERIFY(!r.corrupt);
        QCOMPARE(builtinSequence(r.config.item), allBuiltinIds(Surface::Item));
        QCOMPARE(builtinSequence(r.config.background), allBuiltinIds(Surface::Background));
        QCOMPARE(EMC::countCustom(r.config), 1);
        QVERIFY(!r.warnings.isEmpty());
    }
    void currentFollowsTheFileAndSetCurrentUpdatesIt() {
        QTemporaryDir dir;
        const QString path = dir.path() + QStringLiteral("/m.json");
        Store::setFilePathOverride(path);
        QVERIFY(!Store::isCustomized());
        QString error;
        QVERIFY2(Store::setCurrent(withItem({custom(S("custom.a"), S("A"), S("true"))}), &error), qPrintable(error));
        QVERIFY(Store::isCustomized());
        QCOMPARE(EMC::countCustom(Store::current()), 1);
        // another process rewrites the file: the next read sees it
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(EMC::toJson(EMC::defaultConfig()) + "\n\n\n");
        f.close();
        QVERIFY(!Store::isCustomized());
        // and a broken edit is survived
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("garbage");
        f.close();
        QVERIFY(Store::current() == EMC::defaultConfig());
        QVERIFY(Store::currentFileCorrupt());
        QVERIFY(!Store::currentWarnings().isEmpty());
        // setCurrent normalises what it is given
        Config thin;
        thin.item.push_back(custom(S("custom.t"), S("T"), S("true")));
        QVERIFY(Store::setCurrent(thin, &error));
        QCOMPARE(builtinSequence(Store::current().item), allBuiltinIds(Surface::Item));
        Store::setFilePathOverride(QString());
    }
};

QTEST_GUILESS_MAIN(TstMenuConfig)
#include "tst_menuconfig.moc"
