// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Custom context-menu COMMANDS under a battery of hostile inputs, run for real: every case starts a real process (a recorder script that writes
// its argv NUL-separated, its working folder and its environment) through the real menu path (libfm file list -> customisation -> the custom
// QAction is triggered) or through the engine, and the bytes the program received are compared with the bytes expected.
#include "application.h"
#include "explorercontextmenu.h"
#include "explorermenuconfig.h"
#include "explorermenuengine.h"
#include "explorermenueditor.h"
#include "explorermenustore.h"
#include "mainwindow.h"
#include "settings.h"
#include "tabpage.h"
#include "view.h"
#include <libfm-qt6/core/folderconfig.h>
#include <libfm-qt6/filemenu.h>
#include <libfm-qt6/foldermodel.h>
#include <libfm-qt6/core/gioptrs.h>
#include <gio/gio.h>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProcess>
#include <QMenu>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <functional>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>

using namespace PCManFM;
namespace EMC = PCManFM::ExplorerMenuConfig;
namespace Eng = PCManFM::ExplorerMenuEngine;
using EMC::Entry;
using EMC::Kind;

namespace {
QString S(const char* s) { return QString::fromUtf8(s); }
QString plain(QString s) { return s.remove(QLatin1Char('&')); }
Entry custom(const QString& id, const QString& label, const QString& program, const QStringList& args = {}) {
    Entry e; e.id = id; e.kind = Kind::Custom; e.label = label; e.command.program = program; e.command.args = args; return e;
}
bool writeExec(const QString& path, const QByteArray& body, QFileDevice::Permissions perms = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner) {
    QFile f(path);
    if(!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(body);
    f.close();
    return f.setPermissions(perms);
}
QByteArray readBytes(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>"); }
QList<QByteArray> splitNul(const QByteArray& b) { QList<QByteArray> out = b.split('\0'); if(!out.isEmpty() && out.last().isEmpty()) out.removeLast(); return out; }
QByteArray uriOf(const QByteArray& path) { char* u = g_filename_to_uri(path.constData(), nullptr, nullptr); QByteArray r(u); g_free(u); return r; }
// zombie children of this process (a detached command must never leave one)
int zombieChildren() {
    int n = 0;
    DIR* d = opendir("/proc");
    if(!d) return -1;
    while(dirent* e = readdir(d)) {
        if(e->d_name[0] < '0' || e->d_name[0] > '9') continue;
        QFile st(QStringLiteral("/proc/%1/stat").arg(QString::fromLatin1(e->d_name)));
        if(!st.open(QIODevice::ReadOnly)) continue;
        const QByteArray line = st.readAll();
        const int close = line.lastIndexOf(')');
        const QList<QByteArray> f = line.mid(close + 2).split(' ');
        if(f.size() > 2 && f.at(0) == "Z" && f.at(1).toLongLong() == getpid()) ++n;
    }
    closedir(d);
    return n;
}
}  // namespace

class MenuCommandTest : public QObject {
    Q_OBJECT
    static Application* app() { return static_cast<Application*>(qApp); }
    static Settings& settings() { return app()->settings(); }
    QTemporaryDir* root_ = nullptr;
    QString files_;      // the shown folder with the hostile names
    QString out_;        // where the recorder writes
    QString recorder_;
    QString bin_;        // a PATH entry of our own (fake terminal, bare-name programs)
    QByteArray oldPath_;
    QStringList errors_;

    void store(const EMC::Config& c) { QVERIFY(ExplorerMenuStore::setCurrent(c)); }
    EMC::Config withItem(const QList<Entry>& more) { EMC::Config c = EMC::defaultConfig(); c.item += more; return c; }
    void clearRecord() { for(const char* s : {"argv", "cwd", "env", "done", "stdin"}) QFile::remove(out_ + QLatin1Char('.') + QLatin1String(s)); }
    bool recorded(int ms = 8000) {
        QElapsedTimer t; t.start();
        while(t.elapsed() < ms) { if(QFile::exists(out_ + QStringLiteral(".done"))) return true; QTest::qWait(10); }
        return false;
    }
    QList<QByteArray> argv() { return splitNul(readBytes(out_ + QStringLiteral(".argv"))); }
    QByteArray cwd() { QByteArray b = readBytes(out_ + QStringLiteral(".cwd")); if(b.endsWith('\n')) b.chop(1); return b; }

    // ---- the real file list of a menu: FileInfos queried from the real files, the real customisation, the custom QAction triggered ----
    static Fm::FileInfoPtr infoOf(const QByteArray& localPath) {
        GFile* f = g_file_new_for_path(localPath.constData());
        GFileInfo* gi = g_file_query_info(f, "standard::*,unix::*,access::*", G_FILE_QUERY_INFO_NOFOLLOW_SYMLINKS, nullptr, nullptr);
        g_object_unref(f);
        if(!gi) return {};
        const auto path = Fm::FilePath::fromLocalPath(localPath.constData());
        return std::make_shared<Fm::FileInfo>(Fm::GFileInfoPtr(gi, false), path, path.parent());
    }
    static Fm::FileInfoPtr virtualInfo(const char* uri, const char* name, bool dir = false) {
        Fm::GFileInfoPtr gi(g_file_info_new(), false);
        g_file_info_set_name(gi.get(), name);
        g_file_info_set_display_name(gi.get(), name);
        g_file_info_set_file_type(gi.get(), dir ? G_FILE_TYPE_DIRECTORY : G_FILE_TYPE_REGULAR);
        g_file_info_set_content_type(gi.get(), dir ? "inode/directory" : "text/plain");
        const auto path = Fm::FilePath::fromUri(uri);
        return std::make_shared<Fm::FileInfo>(gi, path, path.parent());
    }
    // Builds the modern file menu for `files` and triggers the custom entry `id` (false: the entry is not in that menu).
    bool triggerOn(const Fm::FileInfoList& files, const Fm::FilePath& cwd, const QString& id) {
        Fm::FileMenu menu(files, files.front(), cwd);
        ExplorerContextMenu::customizeModernFileMenu(&menu, {});
        QAction* hit = nullptr;
        std::function<void(QMenu*)> walk = [&](QMenu* m) {
            for(QAction* a : m->actions()) {
                if(a->objectName() == QStringLiteral("ctxCustom:") + id) hit = a;
                if(a->menu()) walk(a->menu());
            }
        };
        walk(&menu);
        if(!hit) return false;
        hit->trigger();
        return true;
    }
    Fm::FileInfoList realFiles(const QList<QByteArray>& names) {
        Fm::FileInfoList l;
        for(const auto& n : names) l.push_back(infoOf(QFile::encodeName(files_) + '/' + n));
        return l;
    }
    Fm::FilePath shown() const { return Fm::FilePath::fromLocalPath(QFile::encodeName(files_).constData()); }

    // The expected argv of the "all placeholders" entry for one local item.
    QList<QByteArray> expectedFor(const QByteArray& name) const {
        const QByteArray dir = QFile::encodeName(files_), path = dir + '/' + name;
        return {QFile::encodeName(recorder_), path, "./" + name, uriOf(path), "--x=" + name, dir, dir,
                "lit $HOME `id` $(id) ; & | * ? ~ \\ \" ' %", path, "./" + name, uriOf(path), "./" + name + ".bak"};
    }
    static QStringList allPlaceholders() {
        return {S("%f"), S("%n"), S("%u"), S("--x=%n"), S("%d"), S("%p"), S("lit $HOME `id` $(id) ; & | * ? ~ \\ \" ' %%"), S("%F"), S("%N"), S("%U"), S("%n.bak")};
    }
    static QString show(const QList<QByteArray>& l) { QStringList s; for(const auto& b : l) s << QString::fromLatin1(b.toPercentEncoding("/ $`;&|*?~\"'=.-_:")); return s.join(S(" | ")); }

    static QList<QByteArray> hostileNames() {
        QList<QByteArray> n{"a b.txt", "it's.txt", "say \"hi\".txt", "$HOME.txt", "`id`.txt", "$(id).txt", "a;b.txt", "a&b.txt", "a|b.txt",
                            "*.txt", "?.txt", "~", "~root.txt", "back\\slash.txt", "line\nbreak.txt", "tab\there.txt", "-rf", "--help",
                            "emoji \xF0\x9F\x98\x80 \xC3\xA7 \xE6\x97\xA5\xE6\x9C\xAC.txt"};
        n << QByteArray(251, 'x') + ".txt";                                       // 255 bytes, ASCII
        QByteArray wide; for(int i = 0; i < 63; ++i) wide += "\xF0\x9F\x98\x80"; n << wide + "abc";   // 255 bytes, 63 emoji
        return n;
    }

    static void rightClick(MainWindow& w, const QByteArray& rawName, const std::function<void(QMenu*)>& inspect) {
        auto* page = w.currentPage();
        auto* fv = page->folderView();
        auto* cv = fv->childView();
        const auto findIdx = [&]() -> QModelIndex {
            const auto* model = fv->model();
            for(int i = 0; i < model->rowCount(); ++i) {
                const auto info = model->index(i, 0).data(Fm::FolderModel::FileInfoRole).value<std::shared_ptr<const Fm::FileInfo>>();
                if(info && QByteArray(info->path().baseName().get()) == rawName) return model->index(i, 0);
            }
            return {};
        };
        QTRY_VERIFY(fv->folderInfo());
        QPoint vp;
        if(!rawName.isEmpty()) {
            QTRY_VERIFY2(findIdx().isValid(), rawName.constData());
            const auto idx = findIdx();
            cv->clearSelection();
            cv->scrollTo(idx);
            cv->setCurrentIndex(idx);
            vp = cv->visualRect(idx).center();
        } else {
            cv->clearSelection();
            vp = QPoint(cv->viewport()->width() - 6, cv->viewport()->height() - 6);
        }
        bool got = false;
        QTimer poll;
        poll.setInterval(10);
        QObject::connect(&poll, &QTimer::timeout, [&] {
            auto* m = qobject_cast<QMenu*>(QApplication::activePopupWidget());
            if(!m || !m->isVisible()) return;
            poll.stop();
            got = true;
            inspect(m);
            if(m->isVisible()) m->close();
        });
        QTimer guard;
        guard.setSingleShot(true);
        QObject::connect(&guard, &QTimer::timeout, [&] { if(auto* m = QApplication::activePopupWidget()) m->close(); });
        guard.start(8000);
        poll.start();
        const QPoint pos = cv->viewport()->mapTo(fv, vp);
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pos, fv->mapToGlobal(pos));
        QApplication::sendEvent(fv, &ev);
        QVERIFY2(got, "no popup menu appeared on right click");
    }
    static QAction* find(QMenu* m, const QString& text) {
        for(QAction* a : m->actions()) { if(plain(a->text()) == text) return a; if(a->menu()) if(QAction* x = find(a->menu(), text)) return x; }
        return nullptr;
    }

private Q_SLOTS:
    void initTestCase() {
        settings().load(QStringLiteral("ctx-cmd-test"));
        Eng::setErrorSink([this](const QString& t, const QString& m) { errors_ << t + S(" | ") + m; });
        oldPath_ = qgetenv("PATH");
    }
    void init() {
        ExplorerMenuStore::setFilePathOverride(QString());
        QFile::remove(ExplorerMenuStore::filePath());
        ExplorerMenuStore::invalidate();
        Eng::setTerminalCommandProvider({});
        qputenv("PATH", oldPath_);
        errors_.clear();
        root_ = new QTemporaryDir;
        QVERIFY(root_->isValid());
        const QString real = QDir(root_->path()).canonicalPath();
        files_ = real + S("/shown");
        bin_ = real + S("/bin");
        out_ = real + S("/out/rec");
        QVERIFY(QDir().mkpath(files_) && QDir().mkpath(bin_) && QDir().mkpath(real + S("/out")));
        recorder_ = bin_ + S("/rec.sh");
        // argv (with $0) NUL-separated, the physical working folder, the whole environment NUL-separated; ".done" last (atomic for the test)
        const QByteArray o = QFile::encodeName(out_);
        QVERIFY(writeExec(recorder_, "#!/bin/sh\no='" + o + "'\nprintf '%s\\0' \"$0\" \"$@\" > \"$o.argv.t\"\npwd -P > \"$o.cwd.t\"\nenv -0 > \"$o.env.t\"\n"
                                     "mv \"$o.argv.t\" \"$o.argv\"; mv \"$o.cwd.t\" \"$o.cwd\"; mv \"$o.env.t\" \"$o.env\"; : > \"$o.done\"\n"));
        clearRecord();
    }
    void cleanup() {
        Eng::setTerminalCommandProvider({});
        qputenv("PATH", oldPath_);
        QFile::remove(ExplorerMenuStore::filePath());
        ExplorerMenuStore::invalidate();
        delete root_; root_ = nullptr;
    }

    // ================================================================================================================================
    // (1) hostile names: every byte arrives as ONE literal argument, through the real right click and through the real file list
    // ================================================================================================================================
    void hostileNamesArriveByteForByteThroughTheRealRightClick() {
        settings().setClassicContextMenu(true);
        const QList<QByteArray> names = hostileNames();
        for(const auto& n : names) { QFile f(QFile::decodeName(QFile::encodeName(files_) + '/' + n)); QVERIFY2(f.open(QIODevice::WriteOnly), n.constData()); f.write("x"); }
        QVERIFY(QFile::link(S("a b.txt"), files_ + S("/link to a")));
        store(withItem({custom(S("custom.rec"), S("Gravar tudo"), recorder_, allPlaceholders())}));
        MainWindow w(shown());
        w.show();
        QStringList problems;
        for(const QByteArray& n : names + QList<QByteArray>{"link to a"}) {
            clearRecord();
            rightClick(w, n, [&](QMenu* m) { QAction* a = find(m, S("Gravar tudo")); if(a) a->trigger(); else problems << S("no entry for ") + QString::fromUtf8(n); });
            if(!recorded()) { problems << S("did not run for ") + QString::fromUtf8(n) + S(": ") + errors_.join(S(";")); continue; }
            const QList<QByteArray> want = expectedFor(n);   // a link: the LINK's own path is passed, never its target
            if(argv() != want) problems << S("argv differs for «%1»:\n  got  %2\n  want %3").arg(QString::fromUtf8(n), show(argv()), show(want));
            if(cwd() != QFile::encodeName(files_)) problems << S("cwd for «%1»: %2").arg(QString::fromUtf8(n), QString::fromUtf8(cwd()));
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        QVERIFY2(errors_.isEmpty(), qPrintable(errors_.join(QLatin1Char('\n'))));
        QVERIFY(!QFile::exists(S("/tmp/PWNED")));
    }
    // The environment: the command inherits the application's environment AS IS (nothing added, nothing removed) - only the shell of the
    // recorder adds PWD/SHLVL/_/OLDPWD.
    void theCommandInheritsTheApplicationEnvironmentUnchanged() {
        QFile f(files_ + S("/a.txt")); QVERIFY(f.open(QIODevice::WriteOnly)); f.close();
        qputenv("MENUCMD_MARKER", "va lue;$(x)");
        store(withItem({custom(S("custom.env"), S("Env"), recorder_)}));
        QVERIFY(triggerOn(realFiles({"a.txt"}), shown(), S("custom.env")));
        QVERIFY(recorded());
        QMap<QByteArray, QByteArray> got, want;
        for(const QByteArray& kv : splitNul(readBytes(out_ + S(".env")))) { const int eq = kv.indexOf('='); got.insert(kv.left(eq), kv.mid(eq + 1)); }
        for(char** e = environ; *e; ++e) { const QByteArray kv(*e); const int eq = kv.indexOf('='); want.insert(kv.left(eq), kv.mid(eq + 1)); }
        for(const char* k : {"PWD", "SHLVL", "_", "OLDPWD"}) { got.remove(k); want.remove(k); }
        QCOMPARE(got.value("MENUCMD_MARKER"), QByteArray("va lue;$(x)"));
        QCOMPARE(got, want);
        qunsetenv("MENUCMD_MARKER");
    }
    // A name that is not valid UTF-8 cannot travel in a QString: the command is refused with a message, never run with another name.
    void invalidUtf8NamesAreRefusedWithAMessageNeverRunWithAnotherName() {
        const QByteArray bad = "bad-\xFF\xFE-name.txt";
        { const int fd = ::open(QByteArray(QFile::encodeName(files_) + '/' + bad).constData(), O_CREAT | O_WRONLY, 0600); QVERIFY(fd >= 0); ::close(fd); }
        store(withItem({custom(S("custom.u"), S("U"), recorder_, {S("%f")}), custom(S("custom.plain"), S("P"), recorder_, {S("fixed")})}));
        QVERIFY(triggerOn(realFiles({bad}), shown(), S("custom.u")));
        QTest::qWait(300);
        QVERIFY(!QFile::exists(out_ + S(".done")));
        QVERIFY2(errors_.size() == 1 && errors_.first().contains(S("UTF-8")), qPrintable(errors_.join(QLatin1Char('\n'))));
        // an entry that does not read the item still runs (the folder itself is fine)
        errors_.clear();
        QVERIFY(triggerOn(realFiles({bad}), shown(), S("custom.plain")));
        QVERIFY(recorded());
        QCOMPARE(argv().mid(1), QList<QByteArray>{"fixed"});
    }
    // The shown folder's name is not UTF-8: the default working folder cannot be expressed; a clear message, not "folder does not exist".
    void aShownFolderWithAnInvalidUtf8NameGivesAClearMessage() {
        const QByteArray dir = QFile::encodeName(files_) + "/d-\xFF";
        QVERIFY(::mkdir(dir.constData(), 0700) == 0);
        QVERIFY(::close(::open(QByteArray(dir + "/a.txt").constData(), O_CREAT | O_WRONLY, 0600)) == 0);
        store(withItem({custom(S("custom.plain"), S("P"), recorder_, {S("fixed")})}));
        Fm::FileInfoList l; l.push_back(infoOf(dir + "/a.txt"));
        QVERIFY(triggerOn(l, Fm::FilePath::fromLocalPath(dir.constData()), S("custom.plain")));
        QTest::qWait(300);
        QVERIFY(!QFile::exists(out_ + S(".done")));
        QVERIFY2(errors_.size() == 1 && errors_.first().contains(S("UTF-8")), qPrintable(errors_.join(QLatin1Char('\n'))));
    }

    // ================================================================================================================================
    // (2) selection size: 1, 2, 1000 arrive whole and in order; a selection too large for the system's argument limit fails with a clear
    //     message (never a crash/hang); above 5000 items the custom entries are not offered at all
    // ================================================================================================================================
    void selectionsOfOneTwoAndAThousandArriveWholeAndInOrder() {
        store(withItem({custom(S("custom.many"), S("Muitos"), recorder_, {S("%F")})}));
        for(int n : {1, 2, 1000}) {
            QList<QByteArray> names;
            for(int i = 0; i < n; ++i) names << QByteArray("f ") + QByteArray::number(i).rightJustified(5, '0') + "$(x).txt";
            Fm::FileInfoList l;
            for(const auto& nm : names) l.push_back(virtualInfo(uriOf(QFile::encodeName(files_) + '/' + nm).constData(), nm.constData()));
            clearRecord();
            QVERIFY(triggerOn(l, shown(), S("custom.many")));
            QVERIFY2(recorded(), qPrintable(errors_.join(QLatin1Char('\n'))));
            QList<QByteArray> want{QFile::encodeName(recorder_)};
            for(const auto& nm : names) want << QFile::encodeName(files_) + '/' + nm;
            QCOMPARE(argv().size(), want.size());
            QVERIFY(argv() == want);
        }
    }
    void aSelectionOverTheArgumentLimitFailsWithAClearMessage() {
        // 5000 items (the most the menu offers custom entries for) with 255-byte emoji names: %U alone is ~3.8 MB, over the kernel's limit
        QByteArray wide; for(int i = 0; i < 62; ++i) wide += "\xF0\x9F\x98\x80";
        EMC::Context ctx;
        ctx.folder = files_;
        for(int i = 0; i < 5000; ++i) {
            EMC::Item it;
            it.name = QString::fromUtf8(wide + QByteArray::number(i).rightJustified(7, '0'));
            it.path = files_ + QLatin1Char('/') + it.name;
            it.url = QString::fromUtf8(uriOf(QFile::encodeName(it.path)));
            ctx.items << it;
        }
        for(bool wait : {false, true}) {
            errors_.clear();
            EMC::Command c; c.program = recorder_; c.args = {S("%F"), S("%U")}; c.wait = wait;
            QElapsedTimer t; t.start();
            Eng::run(c, ctx, S("grande"), nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(!errors_.isEmpty(), 5000);
            QVERIFY2(t.elapsed() < 5000, "the failure took too long");
            QVERIFY(!QFile::exists(out_ + S(".done")));
            QVERIFY2(errors_.first().contains(S("argumentos")) || errors_.first().contains(S("grande")), qPrintable(errors_.join(QLatin1Char('\n'))));
            qInfo("wait=%d: %s", int(wait), qPrintable(errors_.first().left(300)));
        }
        // one argument over the kernel's per-argument limit (128 KiB): a composite argument repeating %f
        errors_.clear();
        EMC::Context one; one.folder = files_;
        EMC::Item it; it.name = QString(250, QLatin1Char('y')); it.path = files_ + QLatin1Char('/') + it.name; it.url = QStringLiteral("file://") + it.path; one.items << it;
        EMC::Command c; c.program = recorder_; c.args = {QString(S("%f")).repeated(2000)};
        Eng::run(c, one, S("arg"), nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(!errors_.isEmpty(), 5000);
        QVERIFY(!QFile::exists(out_ + S(".done")));
        qInfo("one huge argument: %s", qPrintable(errors_.first().left(300)));
    }
    void twentyThousandItemsDoNotOfferTheCustomEntry() {
        store(withItem({custom(S("custom.many"), S("Muitos"), recorder_, {S("%F")})}));
        Fm::FileInfoList l;
        for(int i = 0; i < 20000; ++i) { const QByteArray nm = "n" + QByteArray::number(i); l.push_back(virtualInfo(uriOf(QFile::encodeName(files_) + '/' + nm).constData(), nm.constData())); }
        QElapsedTimer t; t.start();
        QVERIFY(!triggerOn(l, shown(), S("custom.many")));   // documented: above 5000 items only the standard entries
        QVERIFY2(t.elapsed() < 3000, qPrintable(QString::number(t.elapsed())));
    }

    // ================================================================================================================================
    // (3) surfaces and non-local items: what each placeholder becomes is predictable, never a wrong local path
    // ================================================================================================================================
    void backgroundOfTheShownFolder() {
        settings().setClassicContextMenu(false);
        EMC::Config c = EMC::defaultConfig();
        Entry e = custom(S("custom.bg"), S("Fundo"), recorder_, {S("%f"), S("%n"), S("%d"), S("%u"), S("%F")});
        c.background.insert(0, e);
        store(c);
        QVERIFY(QDir(files_).mkdir(S("sub $(x) dir")));
        const QString sub = files_ + S("/sub $(x) dir");
        MainWindow w(Fm::FilePath::fromLocalPath(QFile::encodeName(sub).constData()));
        w.show();
        rightClick(w, {}, [&](QMenu* m) { QAction* a = find(m, S("Fundo")); QVERIFY(a); a->trigger(); });
        QVERIFY2(recorded(), qPrintable(errors_.join(QLatin1Char('\n'))));
        const QByteArray d = QFile::encodeName(sub);
        QCOMPARE(argv().mid(1), (QList<QByteArray>{d, "./sub $(x) dir", d, uriOf(d), d}));
        QCOMPARE(cwd(), d);
    }
    void virtualAndRemoteItemsArePredictable_data() {
        QTest::addColumn<QByteArray>("uri");
        QTest::addColumn<QByteArray>("name");
        QTest::newRow("trash") << QByteArray("trash:///lixo%20%24(x).txt") << QByteArray("lixo $(x).txt");
        QTest::newRow("sftp") << QByteArray("sftp://user@host.invalid/home/u/r%C3%A9mote%3Bx.txt") << QByteArray("r\xC3\xA9mote;x.txt");
    }
    void virtualAndRemoteItemsArePredictable() {
        QFETCH(QByteArray, uri);
        QFETCH(QByteArray, name);
        store(withItem({custom(S("custom.u"), S("URL"), recorder_, {S("%u"), S("%U"), S("%n"), S("%N")}), custom(S("custom.f"), S("Caminho"), recorder_, {S("%f")}),
                        custom(S("custom.d"), S("Pasta"), recorder_, {S("%d")})}));
        Fm::FileInfoList l; l.push_back(virtualInfo(uri.constData(), name.constData()));
        const Fm::FilePath parent = l.front()->path().parent();
        QVERIFY(triggerOn(l, parent, S("custom.u")));
        QVERIFY2(recorded(), qPrintable(errors_.join(QLatin1Char('\n'))));
        const QByteArray realUri(l.front()->path().uri().get()), base(l.front()->path().baseName().get());
        QCOMPARE(argv().mid(1), (QList<QByteArray>{realUri, realUri, "./" + base, "./" + base}));
        // no local folder: the command runs in the HOME folder (predictable), not in whatever folder the application was started from
        QCOMPARE(cwd(), QFile::encodeName(QDir(QDir::homePath()).canonicalPath()));
        for(const char* id : {"custom.f", "custom.d"}) {
            clearRecord(); errors_.clear();
            QVERIFY(triggerOn(l, parent, S(id)));
            QTRY_VERIFY(!errors_.isEmpty());
            QVERIFY(!QFile::exists(out_ + S(".done")));
            QVERIFY2(errors_.first().contains(S("local")) || errors_.first().contains(S("desconhecida")), qPrintable(errors_.first()));
        }
    }
    void drivesAndThisPcBackground() {
        EMC::Config c = EMC::defaultConfig();
        c.item << custom(S("custom.drv"), S("Disco"), recorder_, {S("%f"), S("%u"), S("%n")});
        c.background.insert(0, custom(S("custom.pc"), S("PC"), recorder_, {S("%u"), S("%n")}));
        c.background.insert(1, custom(S("custom.pcf"), S("PCf"), recorder_, {S("%f")}));
        store(c);
        const auto trigger = [&](QMenu& m, const QString& id) { for(QAction* a : m.actions()) if(a->objectName() == QStringLiteral("ctxCustom:") + id) { a->trigger(); return true; } return false; };
        {   // a mounted drive with a local mount point
            QMenu m; m.addAction(S("Abrir"))->setObjectName(S("explorerComputerOpen"));
            ExplorerContextMenu::customizeComputerMenu(&m, S("Disco (X:)"), QString::fromUtf8(uriOf(QFile::encodeName(files_))), true);
            QVERIFY(trigger(m, S("custom.drv")));
            QVERIFY2(recorded(), qPrintable(errors_.join(QLatin1Char('\n'))));
            QCOMPARE(argv().mid(1), (QList<QByteArray>{QFile::encodeName(files_), uriOf(QFile::encodeName(files_)), "./Disco (X:)"}));
            QCOMPARE(cwd(), QFile::encodeName(files_));
        }
        {   // the background of This PC: %u = computer:///, no local path, HOME as the working folder
            clearRecord();
            QMenu m; m.addAction(S("Atualizar"))->setObjectName(S("explorerComputerRefresh"));
            ExplorerContextMenu::customizeComputerMenu(&m, QString(), QString(), false);
            QVERIFY(trigger(m, S("custom.pc")));
            QVERIFY2(recorded(), qPrintable(errors_.join(QLatin1Char('\n'))));
            QCOMPARE(argv().value(1), QByteArray("computer:///"));
            QCOMPARE(cwd(), QFile::encodeName(QDir(QDir::homePath()).canonicalPath()));
            clearRecord(); errors_.clear();
            QMenu m2; m2.addAction(S("Atualizar"))->setObjectName(S("explorerComputerRefresh"));
            ExplorerContextMenu::customizeComputerMenu(&m2, QString(), QString(), false);
            QVERIFY(trigger(m2, S("custom.pcf")));
            QTRY_VERIFY(!errors_.isEmpty());
            QVERIFY(!QFile::exists(out_ + S(".done")));
        }
    }

    // ================================================================================================================================
    // (4) filters with a mixed selection and a submenu three levels deep: the right entries appear and the deepest one runs
    // ================================================================================================================================
    void filtersAndAThreeLevelSubmenuWithAMixedSelection() {
        for(const char* n : {"a.txt", "b.png", "c.jpg"}) { QFile f(files_ + QLatin1Char('/') + S(n)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        QVERIFY(QDir(files_).mkdir(S("pasta")));
        Entry leaf = custom(S("custom.leaf"), S("Folha"), recorder_, {S("%N")});
        Entry l3; l3.id = S("custom.l3"); l3.kind = Kind::Submenu; l3.label = S("Nível 3"); l3.children = {leaf};
        Entry l2; l2.id = S("custom.l2"); l2.kind = Kind::Submenu; l2.label = S("Nível 2"); l2.children = {l3};
        Entry l1; l1.id = S("custom.l1"); l1.kind = Kind::Submenu; l1.label = S("Nível 1"); l1.children = {l2};
        Entry img = custom(S("custom.img"), S("Imagens"), recorder_); img.filter.include = {S("image/*")};
        Entry noTxt = custom(S("custom.notxt"), S("Sem txt"), recorder_); noTxt.filter.exclude = {S("*.txt")};
        Entry files = custom(S("custom.files"), S("Só arquivos"), recorder_); files.filter.types = {S("file")};
        Entry two = custom(S("custom.two"), S("2 a 3"), recorder_); two.filter.minSelected = 2; two.filter.maxSelected = 3;
        Entry modern = custom(S("custom.modern"), S("Só moderno"), recorder_); modern.filter.classic = false;
        Entry classic = custom(S("custom.classic"), S("Só clássico"), recorder_); classic.filter.modern = false;
        store(withItem({l1, img, noTxt, files, two, modern, classic}));
        const auto offered = [&](const QList<QByteArray>& names) {
            Fm::FileMenu menu(realFiles(names), realFiles(names).front(), shown());
            ExplorerContextMenu::customizeModernFileMenu(&menu, {});
            QStringList ids;
            std::function<void(QMenu*)> walk = [&](QMenu* m) { for(QAction* a : m->actions()) { const QString n = a->menu() ? a->menu()->objectName() : a->objectName(); if(n.startsWith(S("ctxCustom"))) ids << n.section(QLatin1Char(':'), 1); if(a->menu()) walk(a->menu()); } };
            walk(&menu);
            ids.sort();
            return ids.join(QLatin1Char(','));
        };
        QCOMPARE(offered({"b.png", "c.jpg"}), S("custom.files,custom.img,custom.l1,custom.l2,custom.l3,custom.leaf,custom.modern,custom.notxt,custom.two"));
        QCOMPARE(offered({"a.txt", "b.png"}), S("custom.files,custom.l1,custom.l2,custom.l3,custom.leaf,custom.modern,custom.two"));
        QCOMPARE(offered({"a.txt", "b.png", "pasta"}), S("custom.l1,custom.l2,custom.l3,custom.leaf,custom.modern,custom.two"));
        QCOMPARE(offered({"a.txt", "b.png", "c.jpg", "pasta"}), S("custom.l1,custom.l2,custom.l3,custom.leaf,custom.modern"));
        QVERIFY(triggerOn(realFiles({"a.txt", "b.png"}), shown(), S("custom.leaf")));
        QVERIFY(recorded());
        QCOMPARE(argv().mid(1), (QList<QByteArray>{"./a.txt", "./b.png"}));
    }

    // ================================================================================================================================
    // (5) program problems are reported, never hidden, never a crash
    // ================================================================================================================================
    void programProblemsAreReported_data() {
        QTest::addColumn<QString>("case_");
        for(const char* c : {"missing", "noexec", "directory", "badformat", "workdir", "notInPath"}) QTest::newRow(c) << S(c);
    }
    void programProblemsAreReported() {
        QFETCH(QString, case_);
        EMC::Command c; c.program = recorder_;
        if(case_ == S("missing")) c.program = bin_ + S("/nao-existe");
        if(case_ == S("noexec")) { c.program = bin_ + S("/semx.sh"); QVERIFY(writeExec(c.program, "#!/bin/sh\ntouch /tmp/x\n", QFileDevice::ReadOwner | QFileDevice::WriteOwner)); }
        if(case_ == S("directory")) c.program = bin_;
        if(case_ == S("badformat")) { c.program = bin_ + S("/lixo"); QVERIFY(writeExec(c.program, QByteArray("\x7f" "ELFgarbage", 11))); }
        if(case_ == S("workdir")) c.workDir = files_ + S("/nao/existe");
        if(case_ == S("notInPath")) c.program = S("programa-que-nao-existe-xyz");
        EMC::Context ctx; ctx.folder = files_;
        Eng::run(c, ctx, S("prob"), nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(!errors_.isEmpty(), 5000);
        QVERIFY(!QFile::exists(out_ + S(".done")));
        qInfo("%s: %s", qPrintable(case_), qPrintable(errors_.first()));
    }
    void aBareNameIsResolvedThroughTheAbsolutePathEntries() {
        QVERIFY(writeExec(bin_ + S("/meu-gravador"), readBytes(recorder_)));
        qputenv("PATH", QByteArray(QByteArray(".::relative/bin:") + QFile::encodeName(bin_) + ':' + oldPath_));
        EMC::Command c; c.program = S("meu-gravador"); c.args = {S("x")};
        EMC::Context ctx; ctx.folder = files_;
        Eng::run(c, ctx, S("path"), nullptr);
        QVERIFY2(recorded(), qPrintable(errors_.join(QLatin1Char('\n'))));
        QCOMPARE(argv(), (QList<QByteArray>{QFile::encodeName(bin_) + "/meu-gravador", "x"}));
    }

    // ================================================================================================================================
    // (6) waiting, output, stdin, zombies, terminal, shell
    // ================================================================================================================================
    void aWaitedSlowCommandDoesNotFreezeTheGui() {
        const QString slow = bin_ + S("/slow.sh");
        QVERIFY(writeExec(slow, "#!/bin/sh\nsleep 1.5\nexec '" + QFile::encodeName(recorder_) + "' \"$@\"\n"));
        EMC::Command c; c.program = slow; c.args = {S("a b")}; c.wait = true;
        EMC::Context ctx; ctx.folder = files_;
        QElapsedTimer beat; beat.start();
        qint64 maxGap = 0, last = 0;
        QTimer hb; hb.setInterval(10);
        connect(&hb, &QTimer::timeout, this, [&] { const qint64 now = beat.elapsed(); maxGap = qMax(maxGap, now - last); last = now; });
        hb.start();
        Eng::run(c, ctx, S("slow"), nullptr);
        QVERIFY(recorded(6000));
        QTest::qWait(200);
        hb.stop();
        qInfo("largest heartbeat gap while a waited command ran 1.5 s: %lld ms", maxGap);
        QVERIFY2(maxGap < 300, qPrintable(QString::number(maxGap)));
        QVERIFY(errors_.isEmpty());
        QCOMPARE(argv().mid(1), QList<QByteArray>{"a b"});
    }
    void aWaitedCommandThatFailsShowsItsCodeAndOutputTail() {
        const QString noisy = bin_ + S("/noisy.sh");
        // 8 MB to stdout and 8 MB to stderr (a pipe holds 64 KiB: a reader that stops reading would block the child forever)
        QVERIFY(writeExec(noisy, "#!/bin/sh\nhead -c 8000000 /dev/zero | tr '\\0' o\nhead -c 8000000 /dev/zero | tr '\\0' e >&2\necho FIM-DA-SAIDA\nexit 3\n"));
        EMC::Command c; c.program = noisy; c.wait = true;
        EMC::Context ctx; ctx.folder = files_;
        Eng::run(c, ctx, S("noisy"), nullptr);
        QTRY_VERIFY_WITH_TIMEOUT(!errors_.isEmpty(), 20000);
        QVERIFY2(errors_.first().contains(S("3")) && errors_.first().contains(S("FIM-DA-SAIDA")), qPrintable(errors_.first().right(200)));
        QVERIFY(errors_.first().size() < 4000);
    }
    void aDetachedCommandWithLotsOfOutputFinishesAndLeavesNoZombie() {
        const QString noisy = bin_ + S("/noisy2.sh");
        QVERIFY(writeExec(noisy, "#!/bin/sh\nhead -c 4000000 /dev/zero >&2\nexec '" + QFile::encodeName(recorder_) + "' \"$@\"\n"));
        const int before = zombieChildren();
        EMC::Command c; c.program = noisy; c.args = {S("z")};
        EMC::Context ctx; ctx.folder = files_;
        // stderr of the detached command is the application's stderr: point it at /dev/null for this test only (the ctest log)
        const int saved = ::dup(2); const int devnull = ::open("/dev/null", O_WRONLY); ::dup2(devnull, 2);
        Eng::run(c, ctx, S("noisy2"), nullptr);
        ::dup2(saved, 2); ::close(saved); ::close(devnull);
        QVERIFY2(recorded(10000), qPrintable(errors_.join(QLatin1Char('\n'))));
        QTest::qWait(300);
        QCOMPARE(zombieChildren(), before);
        QVERIFY(errors_.isEmpty());
    }
    // A detached command must not read the application's own standard input (a terminal the app was started from, or a pipe): it gets
    // end-of-file at once, like a waited command.
    void aDetachedCommandDoesNotReadTheApplicationsInput() {
        const QString reader = bin_ + S("/reader.sh");
        QVERIFY(writeExec(reader, "#!/bin/sh\nIFS= read -r line; printf '%s' \"$line\" > '" + QFile::encodeName(out_) + ".stdin'\nexec '" + QFile::encodeName(recorder_) + "'\n"));
        int fds[2]; QVERIFY(::pipe(fds) == 0);
        QVERIFY(::write(fds[1], "SEGREDO-DO-APP\n", 15) == 15);
        const int saved = ::dup(0); ::dup2(fds[0], 0);
        EMC::Command c; c.program = reader;
        EMC::Context ctx; ctx.folder = files_;
        Eng::run(c, ctx, S("stdin"), nullptr);
        ::dup2(saved, 0); ::close(saved); ::close(fds[0]);
        const bool ran = recorded(5000);
        ::close(fds[1]);
        QVERIFY(ran);
        QCOMPARE(readBytes(out_ + S(".stdin")), QByteArray());
    }
    void inATerminalTheCommandArrivesIntact_data() {
        QTest::addColumn<QString>("emulator");
        for(const char* e : {"xterm", "gnome-terminal", "xfce4-terminal", "konsole"}) QTest::newRow(e) << S(e);
    }
    void inATerminalTheCommandArrivesIntact() {
        QFETCH(QString, emulator);
        // A fake emulator in PATH: it drops its own options up to -e/--/-x and runs the rest as a vector (like the real ones), stdin = /dev/null
        QVERIFY(writeExec(bin_ + QLatin1Char('/') + emulator, "#!/bin/sh\nwhile [ $# -gt 0 ]; do case \"$1\" in -e|-x|--) shift; break;; *) shift;; esac; done\nexec \"$@\" < /dev/null\n"));
        qputenv("PATH", QByteArray(QFile::encodeName(bin_) + ':' + oldPath_));
        Eng::setTerminalCommandProvider([emulator] { return emulator; });
        for(const char* n : {"it's \"q\" $(id) `x`;|&.txt", "-rf", "line\nbreak"}) { QFile f(files_ + QLatin1Char('/') + S(n)); QVERIFY(f.open(QIODevice::WriteOnly)); }
        store(withItem({[&] { Entry e = custom(S("custom.t"), S("Term"), recorder_, {S("%F"), S("%N"), S("$0 \"$@\" ; exit")}); e.command.inTerminal = true; return e; }()}));
        QVERIFY(triggerOn(realFiles({"it's \"q\" $(id) `x`;|&.txt", "-rf", "line\nbreak"}), shown(), S("custom.t")));
        QVERIFY2(recorded(), qPrintable(errors_.join(QLatin1Char('\n'))));
        const QByteArray d = QFile::encodeName(files_);
        QCOMPARE(argv(), (QList<QByteArray>{QFile::encodeName(recorder_), d + "/it's \"q\" $(id) `x`;|&.txt", d + "/-rf", d + "/line\nbreak",
                                            "./it's \"q\" $(id) `x`;|&.txt", "./-rf", "./line\nbreak", "$0 \"$@\" ; exit"}));
        QCOMPARE(cwd(), d);
    }
    void shellModeGetsEveryNameAsAQuotedPositionalParameter() {
        const QList<QByteArray> names = hostileNames();
        for(const auto& n : names) { QFile f(QFile::decodeName(QFile::encodeName(files_) + '/' + n)); QVERIFY(f.open(QIODevice::WriteOnly)); }
        Entry e = custom(S("custom.sh"), S("Shell"), S("exec \"$REC\" \"$@\""), {S("%F"), S("%N")});
        e.command.useShell = true;
        qputenv("REC", QFile::encodeName(recorder_));
        store(withItem({e}));
        QVERIFY(triggerOn(realFiles(names), shown(), S("custom.sh")));
        QVERIFY2(recorded(), qPrintable(errors_.join(QLatin1Char('\n'))));
        QList<QByteArray> want{QFile::encodeName(recorder_)};
        for(const auto& n : names) want << QFile::encodeName(files_) + '/' + n;
        for(const auto& n : names) want << "./" + n;
        QVERIFY2(argv() == want, qPrintable(show(argv())));
        qunsetenv("REC");
    }

    // ================================================================================================================================
    // (7) the editor window: complex commands typed in the panel, applied, run by ANOTHER process of the same profile; export/import
    // ================================================================================================================================
    void commandsTypedInTheEditorRunIdenticallyInAnotherProcess() {
        QVERIFY(ExplorerMenuStore::setCurrent(EMC::defaultConfig()));
        QFile a(files_ + S("/it's \"x\" $(id).txt")); QVERIFY(a.open(QIODevice::WriteOnly)); a.close();
        ExplorerMenuEditor::setConfirmHandler([](QWidget*, const QString&, const QString&) { return true; });
        std::unique_ptr<ExplorerMenuEditor> ed(new ExplorerMenuEditor(nullptr));
        ed->setAttribute(Qt::WA_DeleteOnClose, false);
        ed->show();
        QVERIFY(QTest::qWaitForWindowExposed(ed.get()));
        const QString id = ed->addEntry(false);
        const auto edit = [&](const char* name, const QString& text) { auto* le = ed->findChild<QLineEdit*>(S(name)); QVERIFY2(le, name); le->setText(text); QMetaObject::invokeMethod(le, "editingFinished", Qt::DirectConnection); };
        edit("menuEditorLabel", S("Comando «complexo» com 'aspas'"));
        edit("menuEditorProgram", recorder_);
        auto* args = ed->findChild<QPlainTextEdit*>(S("menuEditorArgs"));
        QVERIFY(args);
        // typed as the user would: one argument per line, \n and \\ escapes, an empty argument in the middle
        args->setPlainText(S("--title=Meu \"título\" com 'aspas'\n%f\n\n%n.bak\na\\nb\nback\\\\slash\n$(id) `x` ; | & * ? ~\n%%d literal\n%F"));
        { QFocusEvent out(QEvent::FocusOut); QApplication::sendEvent(args, &out); }
        edit("menuEditorWorkDir", S("%p"));
        QVERIFY2(ed->problems().isEmpty(), qPrintable(ed->problems().join(QLatin1Char('\n'))));
        const QStringList wantArgs{S("--title=Meu \"título\" com 'aspas'"), S("%f"), QString(), S("%n.bak"), S("a\nb"), S("back\\slash"), S("$(id) `x` ; | & * ? ~"), S("%%d literal"), S("%F")};
        const auto* e = [&]() -> const Entry* { for(const auto& x : ed->config().item) if(x.id == id) return &x; return nullptr; }();
        QVERIFY(e);
        QCOMPARE(e->command.args, wantArgs);
        QVERIFY(ed->apply());
        // editing ANOTHER field must not rewrite the arguments (an argument list the text box cannot show exactly would change silently)
        Entry imported = *e;
        imported.command.args << QString();                       // an empty LAST argument (imported JSON can carry it: ssh-keygen -N "")
        imported.command.workDir = files_ + S("/wd ");             // kept byte for byte (a folder whose name ends with a space)
        QVERIFY(QDir(files_).mkdir(S("wd ")));
        EMC::Config cfg = ed->config();
        for(auto& x : cfg.item) if(x.id == id) x = imported;
        ed->setConfig(cfg);
        QVERIFY(ed->selectEntry(id));
        edit("menuEditorLabel", S("Outro rótulo"));
        for(const auto& x : ed->config().item) if(x.id == id) { QCOMPARE(x.command.args, imported.command.args); QCOMPARE(x.command.workDir, imported.command.workDir); }
        QVERIFY(ed->apply());
        ed.reset();
        // run here and in another process of the same profile
        const QByteArray file = QFile::encodeName(files_) + "/it's \"x\" $(id).txt";
        const QList<QByteArray> want{QFile::encodeName(recorder_), "--title=Meu \"t\xC3\xADtulo\" com 'aspas'", file, "", "./it's \"x\" $(id).txt.bak", "a\nb",
                                     "back\\slash", "$(id) `x` ; | & * ? ~", "%d literal", file, ""};
        ExplorerMenuStore::invalidate();
        QVERIFY(triggerOn(realFiles({"it's \"x\" $(id).txt"}), shown(), id));
        QVERIFY2(recorded(), qPrintable(errors_.join(QLatin1Char('\n'))));
        QVERIFY2(argv() == want, qPrintable(show(argv())));
        QCOMPARE(cwd(), QFile::encodeName(files_ + S("/wd ")));
        clearRecord();
        QProcess child;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(S("MENUCMD_CHILD_HOME"), qEnvironmentVariable("MENUCMD_ISOLATED"));
        child.setProcessEnvironment(env);
        child.setProcessChannelMode(QProcess::ForwardedChannels);
        child.start(QCoreApplication::applicationFilePath(), {S("--run-stored"), id, QFile::decodeName(file), files_});
        QVERIFY(child.waitForFinished(30000));
        QCOMPARE(child.exitCode(), 0);
        QVERIFY(recorded());
        QVERIFY2(argv() == want, qPrintable(show(argv())));
    }
    void exportImportRoundTripIsExact() {
        EMC::Config c = EMC::defaultConfig();
        Entry e = custom(EMC::newCustomId(), S("Exportar «x» 'y' \"z\""), recorder_, {S("--a=b c"), S("%F"), QString(), S("a\nb\tc"), S("日本 😀"), S("%%")});
        e.command.workDir = S("%d"); e.command.wait = true;
        e.filter.include = {S("*.jpg"), S("image/*")}; e.filter.exclude = {S("*.tmp")}; e.filter.minSelected = 1; e.filter.maxSelected = 9; e.filter.modern = false;
        Entry sub; sub.id = EMC::newCustomId(); sub.kind = Kind::Submenu; sub.label = S("Sub");
        Entry sub2; sub2.id = EMC::newCustomId(); sub2.kind = Kind::Submenu; sub2.label = S("Sub2");
        Entry sub3; sub3.id = EMC::newCustomId(); sub3.kind = Kind::Submenu; sub3.label = S("Sub3");
        Entry sh = custom(EMC::newCustomId(), S("Shell"), S("printf '%s\\n' \"$@\" | sort"), {S("%N")}); sh.command.useShell = true;
        sub3.children = {sh}; sub2.children = {sub3}; sub.children = {sub2};
        c.item << e << sub;
        QVERIFY(ExplorerMenuStore::setCurrent(c));
        std::unique_ptr<ExplorerMenuEditor> ed(new ExplorerMenuEditor(nullptr));
        ed->setAttribute(Qt::WA_DeleteOnClose, false);
        const QString path = root_->filePath(S("export.json"));
        QString err;
        QVERIFY2(ed->exportTo(path, EMC::ExportScope::All, &err), qPrintable(err));
        const QByteArray first = readBytes(path);
        const EMC::ParseResult r = EMC::parseJson(first);
        QVERIFY2(r.ok(), r.errors.isEmpty() ? "" : qPrintable(EMC::describe(r.errors.first())));
        ed->setConfig(EMC::defaultConfig());
        ed->importConfig(r.config, EMC::ImportMode::Replace);
        QCOMPARE(ed->config(), c);
        QVERIFY(ed->exportTo(path, EMC::ExportScope::All, &err));
        QCOMPARE(readBytes(path), first);
    }
    void hostileImportsAreRefusedWithAMessageAndNoCrash_data() {
        QTest::addColumn<QByteArray>("json");
        const QByteArray head = R"({"schema":"explorerqt.context-menu","schemaVersion":1,"menus":{"item":[)";
        const QByteArray tail = "]}}";
        const auto cmd = [](const QByteArray& id, const QByteArray& command) { return "{\"id\":\"" + id + "\",\"type\":\"custom\",\"label\":\"L" + id + "\",\"command\":" + command + "}"; };
        QTest::newRow("too-big") << QByteArray(int(EMC::kMaxFileBytes) + 1, ' ');
        { QByteArray many; for(int i = 0; i < 501; ++i) many += (i ? "," : "") + cmd("custom.n" + QByteArray::number(i), R"({"program":"/bin/true"})"); QTest::newRow("501-nodes") << head + many + tail; }
        QTest::newRow("arg-4097") << head + cmd("custom.a", "{\"program\":\"/bin/true\",\"args\":[\"" + QByteArray(4097, 'a') + "\"]}") + tail;
        { QByteArray a; for(int i = 0; i < 65; ++i) a += (i ? ",\"x\"" : "\"x\""); QTest::newRow("65-args") << head + cmd("custom.a", "{\"program\":\"/bin/true\",\"args\":[" + a + "]}") + tail; }
        QTest::newRow("reserved-id") << head + cmd("sep.f1", R"({"program":"/bin/true"})") + tail;
        QTest::newRow("args-not-array") << head + cmd("custom.a", R"({"program":"/bin/true","args":"x"})") + tail;
        QTest::newRow("program-number") << head + cmd("custom.a", R"({"program":5})") + tail;
        QTest::newRow("invalid-utf8") << head + cmd("custom.a", "{\"program\":\"/bin/tr\xFF\xFEue\"}") + tail;
        QTest::newRow("nul-in-arg") << head + cmd("custom.a", R"({"program":"/bin/true","args":["a\u0000b"]})") + tail;
        QTest::newRow("unknown-key") << head + cmd("custom.a", R"({"program":"/bin/true","evil":1})") + tail;
        QTest::newRow("future-version") << QByteArray(R"({"schema":"explorerqt.context-menu","schemaVersion":99,"menus":{}})");
        QTest::newRow("not-json") << QByteArray("{\"menus\": [");
        QTest::newRow("array-root") << QByteArray("[1,2,3]");
        QTest::newRow("huge-number") << head + "{\"id\":\"custom.a\",\"type\":\"custom\",\"label\":\"x\",\"command\":{\"program\":\"/bin/true\"},\"filter\":{\"minSelected\":1e300}}" + tail;
        QTest::newRow("relative-program") << head + cmd("custom.a", R"({"program":"./x.sh"})") + tail;
        QTest::newRow("placeholder-program") << head + cmd("custom.a", R"({"program":"%f"})") + tail;
        QTest::newRow("bidi-label") << head + "{\"id\":\"custom.a\",\"type\":\"custom\",\"label\":\"txt.\xE2\x80\xAE" "exe\",\"command\":{\"program\":\"/bin/true\"}}" + tail;
        QByteArray deep = R"({"id":"custom.leaf","type":"custom","label":"leaf","command":{"program":"/bin/true"}})";
        for(int i = 4; i >= 1; --i) deep = "{\"id\":\"custom.s" + QByteArray::number(i) + "\",\"type\":\"submenu\",\"label\":\"s" + QByteArray::number(i) + "\",\"children\":[" + deep + "]}";
        QTest::newRow("depth-4") << head + deep + tail;
        QByteArray nest = "1"; for(int i = 0; i < 5000; ++i) nest = "[" + nest + "]";
        QTest::newRow("json-nesting-5000") << head + "{\"id\":\"custom.a\",\"type\":\"custom\",\"label\":\"x\",\"command\":{\"program\":\"/bin/true\",\"args\":" + nest + "}}" + tail;
    }
    void hostileImportsAreRefusedWithAMessageAndNoCrash() {
        QFETCH(QByteArray, json);
        const EMC::ParseResult r = EMC::parseJson(json);
        QVERIFY2(!r.ok(), "a hostile document was accepted");
        QVERIFY(!r.errors.first().message.isEmpty());
        qInfo("%s", qPrintable(EMC::describe(r.errors.first()).left(160)));
        QVERIFY(ExplorerMenuStore::setCurrent(EMC::defaultConfig()));
        std::unique_ptr<ExplorerMenuEditor> ed(new ExplorerMenuEditor(nullptr));
        ed->setAttribute(Qt::WA_DeleteOnClose, false);
        const QString path = root_->filePath(S("hostile.json"));
        { QFile f(path); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(json); }
        const EMC::Config before = ed->config();
        QVERIFY(!ed->importFile(path));
        QCOMPARE(ed->config(), before);
        bool shown = false;
        for(QLabel* l : ed->findChildren<QLabel*>()) if(l->isVisibleTo(ed.get()) && (l->text().contains(S("grande demais")))) shown = true;   // the editor's banner
        for(QWidget* w : QApplication::topLevelWidgets()) if(w->isVisible() && w->objectName() == S("menuEditorImportErrors")) { shown = true; w->close(); }
        for(auto* d : ed->findChildren<QDialog*>(S("menuEditorImportErrors"))) { shown = shown || d->isVisible(); d->close(); }
        QVERIFY2(shown, "no visible message for a refused import");
        QVERIFY(!QFile::exists(out_ + S(".done")));
    }
};

// `--run-stored <id> <file> <folder>`: another process of the same profile runs the stored entry on <file> (the editor round trip).
static int runStored(char** argv) {
    PCManFM::Application* app = static_cast<PCManFM::Application*>(qApp);
    app->settings().load(QStringLiteral("ctx-cmd-test"));
    const QString id = QString::fromUtf8(argv[2]);
    const EMC::Config& c = ExplorerMenuStore::current();
    const Entry* e = nullptr;
    for(const auto& x : c.item) if(x.id == id) e = &x;
    if(!e) { qWarning("stored entry %s not found", argv[2]); return 3; }
    EMC::Context ctx;
    ctx.folder = QFile::decodeName(argv[4]);
    EMC::Item it;
    it.path = QFile::decodeName(argv[3]);
    it.name = QFileInfo(it.path).fileName();
    it.url = QString::fromUtf8(uriOf(argv[3]));
    ctx.items << it;
    bool failed = false;
    Eng::setErrorSink([&](const QString& t, const QString& m) { qWarning("%s: %s", qPrintable(t), qPrintable(m)); failed = true; });
    Eng::run(e->command, ctx, e->label, nullptr);
    QTest::qWait(500);
    return failed ? 4 : 0;
}

int main(int argc, char** argv) {
    QTemporaryDir isolatedDir;
    const QString childHome = qEnvironmentVariable("MENUCMD_CHILD_HOME");   // the child of the editor round trip shares the parent's profile
    const QString isolated = childHome.isEmpty() ? isolatedDir.path() : childHome;
    if(!isolatedDir.isValid()) return 2;
    qputenv("MENUCMD_ISOLATED", isolated.toUtf8());
    const auto env = [&](const char* key, const QString& suffix) {
        const auto dir = isolated + QLatin1Char('/') + suffix;
        if(!QDir().mkpath(dir)) return false;
        return qputenv(key, dir.toUtf8());
    };
    if(!env("HOME", QStringLiteral("home")) || !env("XDG_CONFIG_HOME", QStringLiteral("config")) ||
       !env("XDG_DATA_HOME", QStringLiteral("data")) || !env("XDG_CACHE_HOME", QStringLiteral("cache")) ||
       !env("XDG_STATE_HOME", QStringLiteral("state")) || !env("XDG_RUNTIME_DIR", QStringLiteral("runtime"))) return 2;
    if(!QFile::setPermissions(isolated + QStringLiteral("/runtime"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) return 2;
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray(QByteArray("unix:path=") + (isolated + QStringLiteral("/no-bus")).toUtf8()));
    qputenv("QT_QPA_PLATFORMTHEME", QByteArray());
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    // the application's own working folder is NOT the home folder: a command that inherited it would show up in the cwd checks
    if(::chdir(QFile::encodeName(isolated).constData()) != 0) return 2;
    int appArgc = 1;
    char* appArgv[] = {argv[0], nullptr};
    Application app(appArgc, appArgv);
    app.init();
    app.setQuitOnLastWindowClosed(false);
    Fm::FolderConfig::init((isolated + QStringLiteral("/folders.conf")).toUtf8().constData());
    if(argc >= 5 && qstrcmp(argv[1], "--run-stored") == 0) return runStored(argv);
    MenuCommandTest tests;
    return QTest::qExec(&tests, argc, argv);
}
#include "tst_menucmd.moc"
