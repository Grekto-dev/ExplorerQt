// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
#include "application.h"
#include "explorerlegacymigration.h"
#include "settings.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

using namespace Qt::StringLiterals;
using PCManFM::ExplorerLegacyMigration::Report;
using PCManFM::ExplorerLegacyMigration::Roots;

namespace {
QString g_home, g_oldConfig, g_oldTransfer, g_oldData;
QMap<QString, QByteArray> g_oldDigest;   // relative path -> sha256 + mode + mtime of EVERYTHING under the old folders, taken before the app started

void put(const QString& path, const QByteArray& data, mode_t mode) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write(data);
    f.close();
    QVERIFY(::chmod(QFile::encodeName(path).constData(), mode) == 0);
}

mode_t modeOf(const QString& path) {
    struct stat st;
    return ::stat(QFile::encodeName(path).constData(), &st) == 0 ? (st.st_mode & 07777) : mode_t(-1);
}

QMap<QString, QByteArray> digestOf(const QString& root) {
    QMap<QString, QByteArray> m;
    QDirIterator it(root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while(it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        QByteArray d = QByteArray::number(modeOf(fi.absoluteFilePath()), 8) + ' ' + QByteArray::number(fi.lastModified().toMSecsSinceEpoch());
        if(fi.isFile() && !fi.isSymLink()) { QFile f(fi.absoluteFilePath()); f.open(QIODevice::ReadOnly); d += ' ' + QCryptographicHash::hash(f.readAll(), QCryptographicHash::Sha256).toHex(); }
        m.insert(QDir(root).relativeFilePath(fi.absoluteFilePath()), d);
    }
    return m;
}

QByteArray slurp(const QString& p) { QFile f(p); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("<missing>"); }

// An old-name tree like the real one: profiles with a 0600 home.conf, the Windows icon cache, the transfer window's file.
void makeOldTree(const QString& cfg, const QString& data) {
    put(cfg + u"/win11-explorer-qt/default/settings.conf"_s, "[Behavior]\nSingleClick=true\n[Window]\nLastWindowWidth=1111\n", 0664);
    put(cfg + u"/win11-explorer-qt/visual-preview/settings.conf"_s, "[Behavior]\nSingleClick=true\n", 0664);
    put(cfg + u"/win11-explorer-qt/visual-preview/home.conf"_s, "[Home]\nPinned=/x\n", 0600);
    put(cfg + u"/win11-explorer-qt/visual-preview/context-menu-editor.conf"_s, "[Editor]\nx=1\n", 0600);
    put(cfg + u"/Grekto/win11-explorer-qt/transfer-dialog.conf"_s, "[Dialog]\nDetails=true\n", 0600);
    put(data + u"/Grekto/win11-explorer-qt/icons-windows/ico/folder.ico"_s, QByteArray(3000, '\x42'), 0644);
    put(data + u"/Grekto/win11-explorer-qt/icons-windows/manifest.json"_s, "{\"ok\":true}", 0644);
}
}  // namespace

class LegacyMigrationTest : public QObject {
    Q_OBJECT
private Q_SLOTS:
    // ---- the real application started with an old profile in a private HOME
    void theApplicationOpensWithTheOldSettingsAndCache() {
        auto* app = static_cast<PCManFM::Application*>(qApp);
        const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME"), data = qEnvironmentVariable("XDG_DATA_HOME");
        QCOMPARE(app->settings().profileDir(u"visual-preview"_s), cfg + u"/explorerqt/visual-preview"_s);
        QVERIFY(QFileInfo(cfg + u"/explorerqt/visual-preview"_s).isDir());
        // `--profile visual-preview` reads the migrated values
        QVERIFY(app->settings().load(u"visual-preview"_s));
        QVERIFY(app->settings().singleClick());
        QVERIFY(app->settings().load(u"default"_s));
        QCOMPARE(QSettings(app->settings().profileDir(u"default"_s) + u"/settings.conf"_s, QSettings::IniFormat).value(u"Window/LastWindowWidth"_s).toInt(), 1111);
        // the files keep their bits: home.conf and the editor file are private (0600)
        QCOMPARE(modeOf(cfg + u"/explorerqt/visual-preview/home.conf"_s), mode_t(0600));
        QCOMPARE(modeOf(cfg + u"/explorerqt/visual-preview/context-menu-editor.conf"_s), mode_t(0600));
        QCOMPARE(modeOf(cfg + u"/explorerqt/default/settings.conf"_s), mode_t(0664));
        QCOMPARE(slurp(cfg + u"/explorerqt/visual-preview/home.conf"_s), QByteArray("[Home]\nPinned=/x\n"));
        // the transfer window's file came from the organisation folder
        QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation), cfg + u"/explorerqt"_s);
        QCOMPARE(slurp(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + u"/transfer-dialog.conf"_s), QByteArray("[Dialog]\nDetails=true\n"));
        // the downloaded Windows icon cache is where the new app looks for it
        QCOMPARE(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation), data + u"/explorerqt"_s);
        QCOMPARE(slurp(data + u"/explorerqt/icons-windows/ico/folder.ico"_s), QByteArray(3000, '\x42'));
        QCOMPARE(modeOf(data + u"/explorerqt/icons-windows/ico/folder.ico"_s), mode_t(0644));
        // nothing was left half done
        QVERIFY(QDir(cfg).entryList({u"*.migrating-*"_s}, QDir::AllEntries | QDir::Hidden).isEmpty());
        QVERIFY(QDir(data).entryList({u"*.migrating-*"_s}, QDir::AllEntries | QDir::Hidden).isEmpty());
    }

    void theOldFoldersAreUntouched() {
        const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME"), data = qEnvironmentVariable("XDG_DATA_HOME");
        QMap<QString, QByteArray> nowAll;
        for(const QString& root : {cfg + u"/win11-explorer-qt"_s, cfg + u"/Grekto"_s, data + u"/Grekto"_s}) {
            const auto d = digestOf(root);
            for(auto it = d.cbegin(); it != d.cend(); ++it) nowAll.insert(QDir(qEnvironmentVariable("HOME")).relativeFilePath(root) + u"/"_s + it.key(), it.value());
        }
        QCOMPARE(nowAll, g_oldDigest);   // same files, same modes, same mtimes, same bytes: copied, never moved
    }

    // ---- the pure function, on private roots
    void idempotentAndNeverOverwrites() {
        QTemporaryDir t;
        QVERIFY(t.isValid());
        const QString cfg = t.filePath(u"c"_s), data = t.filePath(u"d"_s);
        makeOldTree(cfg, data);
        const Roots roots{cfg, data};
        Report r = PCManFM::ExplorerLegacyMigration::migrate(roots);
        QVERIFY(r.configCopied);
        QVERIFY(r.dataCopied);
        QVERIFY(r.files >= 7);
        QVERIFY2(r.skipped.isEmpty(), qPrintable(r.skipped.join(u"; "_s)));
        // the user edits the new copy; a second run must not bring the old content back
        put(cfg + u"/explorerqt/default/settings.conf"_s, "[Behavior]\nSingleClick=false\n", 0664);
        QFile::remove(cfg + u"/explorerqt/visual-preview/home.conf"_s);
        r = PCManFM::ExplorerLegacyMigration::migrate(roots);
        QVERIFY(!r.configCopied && !r.dataCopied);
        QCOMPARE(r.files, 0);
        QCOMPARE(slurp(cfg + u"/explorerqt/default/settings.conf"_s), QByteArray("[Behavior]\nSingleClick=false\n"));
        QVERIFY(!QFileInfo::exists(cfg + u"/explorerqt/visual-preview/home.conf"_s));
    }

    void anExistingNewFolderBlocksTheCopy() {
        QTemporaryDir t;
        QVERIFY(t.isValid());
        const QString cfg = t.filePath(u"c"_s), data = t.filePath(u"d"_s);
        makeOldTree(cfg, data);
        put(cfg + u"/explorerqt/default/settings.conf"_s, "[mine]\n", 0600);
        put(data + u"/explorerqt/keep"_s, "mine", 0600);
        const Report r = PCManFM::ExplorerLegacyMigration::migrate({cfg, data});
        QVERIFY(!r.configCopied && !r.dataCopied);
        QCOMPARE(slurp(cfg + u"/explorerqt/default/settings.conf"_s), QByteArray("[mine]\n"));
        QVERIFY(!QFileInfo::exists(cfg + u"/explorerqt/visual-preview"_s));
        QVERIFY(!QFileInfo::exists(data + u"/explorerqt/icons-windows"_s));
    }

    void nothingOldMeansNothingCreated() {
        QTemporaryDir t;
        QVERIFY(t.isValid());
        const Report r = PCManFM::ExplorerLegacyMigration::migrate({t.filePath(u"c"_s), t.filePath(u"d"_s)});
        QVERIFY(!r.configCopied && !r.dataCopied);
        QVERIFY(!QFileInfo::exists(t.filePath(u"c"_s)));
        QVERIFY(!QFileInfo::exists(t.filePath(u"d"_s)));
    }

    void symlinksAreNotFollowedAndABigTreeStaysWhereItIs() {
        QTemporaryDir t;
        QVERIFY(t.isValid());
        const QString cfg = t.filePath(u"c"_s), data = t.filePath(u"d"_s);
        put(cfg + u"/win11-explorer-qt/default/settings.conf"_s, "[a]\n", 0600);
        put(t.filePath(u"secret"_s), "do not copy me", 0600);
        QVERIFY(QFile::link(t.filePath(u"secret"_s), cfg + u"/win11-explorer-qt/default/link.conf"_s));
        QVERIFY(QFile::link(t.path(), cfg + u"/win11-explorer-qt/default/dirlink"_s));
        put(cfg + u"/win11-explorer-qt/default/big.bin"_s, QByteArray(5000, 'x'), 0600);
        const Report r = PCManFM::ExplorerLegacyMigration::migrate({cfg, data}, /*maxBytes=*/1000);
        QVERIFY(r.configCopied);
        QVERIFY(QFileInfo::exists(cfg + u"/explorerqt/default/settings.conf"_s));
        QVERIFY(!QFileInfo::exists(cfg + u"/explorerqt/default/link.conf"_s));
        QVERIFY(!QFileInfo::exists(cfg + u"/explorerqt/default/dirlink"_s));
        QVERIFY(!QFileInfo::exists(cfg + u"/explorerqt/default/big.bin"_s));
        QVERIFY(r.skipped.size() >= 3);
        QVERIFY(QFileInfo::exists(cfg + u"/win11-explorer-qt/default/big.bin"_s));
    }

    // NAME-5: the entry of the former name is this application too (a folder opened from the desktop is not handed to "another file manager").
    void theFormerDesktopIdIsThisApplicationToo() {
        using PCManFM::ExplorerLegacyMigration::isOwnDesktopId;
        QVERIFY(isOwnDesktopId("explorerqt.desktop"));
        QVERIFY(isOwnDesktopId("win11-explorer-qt.desktop"));
        QVERIFY(!isOwnDesktopId(nullptr));
        QVERIFY(!isOwnDesktopId(""));
        QVERIFY(!isOwnDesktopId("explorerqt"));
        QVERIFY(!isOwnDesktopId("explorerqt.desktop.bak"));
        QVERIFY(!isOwnDesktopId("org.example.Files.desktop"));
        QVERIFY(!isOwnDesktopId("xexplorerqt.desktop"));
    }

    // NAME-1: the temporary folder is made exclusively with an unpredictable name: a link planted at the old, predictable name is never used
    // and what it points to is never touched (QDir::removeRecursively() on such a link empties the TARGET).
    void aLinkPlantedAtTheTemporaryNameIsNeverFollowedOrEmptied() {
        QTemporaryDir t;
        QVERIFY(t.isValid());
        const QString cfg = t.filePath(u"c"_s), data = t.filePath(u"d"_s), victim = t.filePath(u"victim"_s);
        put(cfg + u"/win11-explorer-qt/default/settings.conf"_s, "[a]\nx=1\n", 0600);
        put(victim + u"/keep.txt"_s, "the owner's file", 0600);
        put(victim + u"/deeper/keep2.txt"_s, "more", 0600);
        const auto planted = [&](const QString& dest) { return dest + u".migrating-"_s + QString::number(::getpid()); };
        QDir().mkpath(cfg);
        QVERIFY(QFile::link(victim, planted(cfg + u"/explorerqt"_s)));
        QVERIFY(QFile::link(victim, planted(cfg + u"/explorerqt"_s) + u"x"_s));
        const auto before = digestOf(victim);
        const Report r = PCManFM::ExplorerLegacyMigration::migrate({cfg, data});
        QVERIFY(r.configCopied);
        QCOMPARE(slurp(cfg + u"/explorerqt/default/settings.conf"_s), QByteArray("[a]\nx=1\n"));
        QCOMPARE(digestOf(victim), before);                                       // nothing of the target was removed or changed
        QCOMPARE(slurp(victim + u"/keep.txt"_s), QByteArray("the owner's file"));
        QVERIFY(QFileInfo(planted(cfg + u"/explorerqt"_s)).isSymLink());          // the planted link itself is left alone
        QVERIFY(!QFileInfo::exists(victim + u"/default"_s));                      // and nothing was copied through it
        // no temporary folder is left behind by the migration itself
        const QStringList left = QDir(cfg).entryList({u"explorerqt.migrating-*"_s}, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System);
        QCOMPARE(left.size(), 2);                                                  // (only the two planted links)
    }

    // NAME-2: a dotfiles manager keeps ~/.config/<app> as a link: the root is followed once; links inside the tree are not.
    void aLinkedRootFolderIsFollowedOnceAndSaid() {
        QTemporaryDir t;
        QVERIFY(t.isValid());
        const QString cfg = t.filePath(u"c"_s), data = t.filePath(u"d"_s), real = t.filePath(u"dotfiles/app"_s);
        put(real + u"/default/settings.conf"_s, "[a]\nx=2\n", 0640);
        put(real + u"/visual-preview/home.conf"_s, "[h]\n", 0600);
        put(t.filePath(u"secret"_s), "do not copy me", 0600);
        QVERIFY(QFile::link(t.filePath(u"secret"_s), real + u"/default/inner-link.conf"_s));
        QVERIFY(QFile::link(t.path(), real + u"/inner-dirlink"_s));
        QDir().mkpath(cfg);
        QVERIFY(QFile::link(real, cfg + u"/win11-explorer-qt"_s));
        const auto before = digestOf(real);
        const Report r = PCManFM::ExplorerLegacyMigration::migrate({cfg, data});
        QVERIFY(r.configCopied);
        QCOMPARE(slurp(cfg + u"/explorerqt/default/settings.conf"_s), QByteArray("[a]\nx=2\n"));
        QCOMPARE(modeOf(cfg + u"/explorerqt/default/settings.conf"_s), mode_t(0640));
        QCOMPARE(modeOf(cfg + u"/explorerqt/visual-preview/home.conf"_s), mode_t(0600));
        QVERIFY(!QFileInfo::exists(cfg + u"/explorerqt/default/inner-link.conf"_s));   // links INSIDE the tree stay unfollowed
        QVERIFY(!QFileInfo::exists(cfg + u"/explorerqt/inner-dirlink"_s));
        QVERIFY(r.skipped.join(u'\n').contains(u"inner-link.conf"_s));
        QVERIFY2(r.notes.join(u'\n').contains(u"followed once"_s), qPrintable(r.notes.join(u'\n')));
        QVERIFY(!QFileInfo(cfg + u"/explorerqt"_s).isSymLink());                        // the new folder is a real folder, not a link to the dotfiles
        QCOMPARE(digestOf(real), before);                                               // the old tree is untouched
    }
    void aLinkedRootThatIsNotAFolderIsLeftAloneAndSaid() {
        QTemporaryDir t;
        QVERIFY(t.isValid());
        const QString cfg = t.filePath(u"c"_s), data = t.filePath(u"d"_s);
        put(t.filePath(u"afile"_s), "x", 0600);
        QDir().mkpath(cfg);
        QVERIFY(QFile::link(t.filePath(u"afile"_s), cfg + u"/win11-explorer-qt"_s));
        QDir().mkpath(data);
        QVERIFY(QFile::link(t.filePath(u"nowhere"_s), data + u"/win11-explorer-qt"_s));
        Report r = PCManFM::ExplorerLegacyMigration::migrate({cfg, data});
        QVERIFY(!r.configCopied);
        QVERIFY(!QFileInfo::exists(cfg + u"/explorerqt"_s));
        QVERIFY2(r.skipped.join(u'\n').contains(u"not to a folder"_s), qPrintable(r.skipped.join(u'\n')));
    }

    // Low findings of the review: the permission bits are copied without setuid / setgid / sticky; a name that is not UTF-8 is copied and said.
    void specialModeBitsAreNotCarriedOver() {
        QTemporaryDir t;
        QVERIFY(t.isValid());
        const QString cfg = t.filePath(u"c"_s), data = t.filePath(u"d"_s);
        put(cfg + u"/win11-explorer-qt/default/tool"_s, "#!/bin/sh\n", 04755);
        put(cfg + u"/win11-explorer-qt/default/grp"_s, "x", 02750);
        QVERIFY(::chmod(QFile::encodeName(cfg + u"/win11-explorer-qt/default"_s).constData(), 03775) == 0);
        QCOMPARE(modeOf(cfg + u"/win11-explorer-qt/default/tool"_s), mode_t(04755));      // (the fixture really has the bits)
        const Report r = PCManFM::ExplorerLegacyMigration::migrate({cfg, data});
        QVERIFY(r.configCopied);
        QCOMPARE(modeOf(cfg + u"/explorerqt/default/tool"_s), mode_t(0755));
        QCOMPARE(modeOf(cfg + u"/explorerqt/default/grp"_s), mode_t(0750));
        QCOMPARE(modeOf(cfg + u"/explorerqt/default"_s), mode_t(0775));
    }
    void aNameThatIsNotUtf8IsCopiedAndSaid() {
        QTemporaryDir t;
        QVERIFY(t.isValid());
        const QString cfg = t.filePath(u"c"_s), data = t.filePath(u"d"_s);
        put(cfg + u"/win11-explorer-qt/default/settings.conf"_s, "[a]\n", 0600);
        const QByteArray rawDir = QFile::encodeName(cfg + u"/win11-explorer-qt/default"_s);
        const QByteArray bad = rawDir + "/bad\xff\xfe.conf";
        const int fd = ::open(bad.constData(), O_WRONLY | O_CREAT | O_EXCL, 0600);
        if(fd < 0) QSKIP("this file system does not take a name that is not UTF-8");
        QCOMPARE(::write(fd, "latin", 5), ssize_t(5));
        ::close(fd);
        const Report r = PCManFM::ExplorerLegacyMigration::migrate({cfg, data});
        QVERIFY(r.configCopied);
        struct stat st;
        const QByteArray copied = QFile::encodeName(cfg + u"/explorerqt/default"_s) + "/bad\xff\xfe.conf";
        QVERIFY(::stat(copied.constData(), &st) == 0 && st.st_size == 5);
        QVERIFY2(r.notes.join(u'\n').contains(u"not valid UTF-8"_s), qPrintable(r.notes.join(u'\n')));
    }
    // NAME-2 (log): what the migration did and skipped is written to the log (the Report used to be thrown away).
    void theReportIsWrittenToTheLog() {
        static QStringList lines;
        lines.clear();
        const QtMessageHandler previous = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext&, const QString& msg) {
            lines << (type == QtWarningMsg ? u"W "_s : u"I "_s) + msg;
        });
        Report r;
        r.configCopied = true; r.files = 7; r.bytes = 1234; r.failed = 1;
        r.skipped << u"/x/link: symbolic link"_s << u"/x/big: over the copy budget"_s;
        r.notes << u"/x/old: symbolic link to /dot (followed once, as the root of the old folder)"_s;
        PCManFM::ExplorerLegacyMigration::logReport(r);
        qInstallMessageHandler(previous);
        const QString all = lines.join(u'\n');
        QVERIFY2(all.contains(u"I ExplorerQt: copied the folders of the former name"_s) && all.contains(u"7 file(s), 1234 byte(s), 2 skipped"_s), qPrintable(all));
        QVERIFY2(all.contains(u"W ExplorerQt: legacy migration: /x/link: symbolic link"_s), qPrintable(all));
        QVERIFY2(all.contains(u"/x/big: over the copy budget"_s), qPrintable(all));
        QVERIFY2(all.contains(u"I ExplorerQt: legacy migration: /x/old: symbolic link to /dot"_s), qPrintable(all));
        QVERIFY2(all.contains(u"1 failure(s)"_s), qPrintable(all));
        lines.clear();
        qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& msg) { lines << msg; });
        PCManFM::ExplorerLegacyMigration::logReport(Report());                        // nothing happened: nothing is said
        qInstallMessageHandler(previous);
        QVERIFY(lines.isEmpty());
    }

    void theCopyIsFastForTheRealSizes() {
        QTemporaryDir t;
        QVERIFY(t.isValid());
        const QString cfg = t.filePath(u"c"_s), data = t.filePath(u"d"_s);
        makeOldTree(cfg, data);
        for(int i = 0; i < 60; ++i) put(data + u"/Grekto/win11-explorer-qt/icons-windows/ico/f%1.ico"_s.arg(i), QByteArray(60000, 'i'), 0644);   // ~3.6 MB, like the real cache
        QElapsedTimer timer;
        timer.start();
        const Report r = PCManFM::ExplorerLegacyMigration::migrate({cfg, data});
        QVERIFY(r.dataCopied);
        QVERIFY2(timer.elapsed() < 500, qPrintable(QString::number(timer.elapsed())));   // the GUI is not held up
    }
};

int main(int argc, char** argv) {
    QTemporaryDir home;
    if(!home.isValid()) return 2;
    g_home = home.path();
    for(const char* name : {"cfg", "cache", "data", "runtime"}) if(!QDir(home.path()).mkdir(QString::fromLatin1(name))) return 2;
    const QString runtime = home.filePath(u"runtime"_s);
    QFile::setPermissions(runtime, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("HOME", home.path().toUtf8());
    qputenv("XDG_CONFIG_HOME", home.filePath(u"cfg"_s).toUtf8());
    qputenv("XDG_CACHE_HOME", home.filePath(u"cache"_s).toUtf8());
    qputenv("XDG_DATA_HOME", home.filePath(u"data"_s).toUtf8());
    qputenv("XDG_RUNTIME_DIR", runtime.toUtf8());
    qputenv("LC_ALL", "C.UTF-8");
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("LANGUAGE");
    makeOldTree(home.filePath(u"cfg"_s), home.filePath(u"data"_s));
    // The digest of the old folders BEFORE the app starts (modes + mtimes + bytes).
    for(const QString& root : {home.filePath(u"cfg/win11-explorer-qt"_s), home.filePath(u"cfg/Grekto"_s), home.filePath(u"data/Grekto"_s)}) {
        const auto d = digestOf(root);
        for(auto it = d.cbegin(); it != d.cend(); ++it) g_oldDigest.insert(QDir(home.path()).relativeFilePath(root) + u"/"_s + it.key(), it.value());
    }
    PCManFM::Application app(argc, argv);   // its constructor does the first-run copy
    app.setQuitOnLastWindowClosed(false);
    LegacyMigrationTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_legacymigration.moc"
