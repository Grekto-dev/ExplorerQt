// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// The window memory of the common dialog (ExplorerFdMemory): validation of hostile files, ONE key replaced and the others kept, two writers interleaved,
// a folder / file that is not safe, 0600, atomic replacement, and nothing but numbers and the key in the file (no folder, no file name).
// FDMEM_MUTATE=nolock | wholefile switches a protection off (no lock / the file is rewritten with only our key): the slots below must then fail (the RED of the mutations).
#include "explorerfdmemory.h"

#include <QtTest>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace Qt::Literals::StringLiterals;
using ExplorerFdMemory::Entry;

class TstFdMemory : public QObject {
    Q_OBJECT
    static QString file(const QString& dir) { return dir + u"/"_s + ExplorerFdMemory::fileName(); }
    static QByteArray slurp(const QString& path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }
    static void put(const QString& dir, const QByteArray& bytes) { QFile f(file(dir)); QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate)); f.write(bytes); }
    static Entry entry(const QString& key, int w = 981, int nav = 0, QList<int> cols = {}) { return {key, QRect(10, 20, w, 690), nav, cols}; }
    static QList<int> keysOf(const QList<Entry>& l) { QList<int> n; for(const Entry& e : l) n << e.rect.width(); return n; }

private Q_SLOTS:
    void init() {
        const QByteArray m = qgetenv("FDMEM_MUTATE");
        ExplorerFdMemory::setLockingForTesting(m != "nolock");
        ExplorerFdMemory::setReplaceWholeFileForTesting(m == "wholefile");
        ExplorerFdMemory::setBetweenReadAndWriteHookForTesting(nullptr);
    }

    void aRoundTripKeepsGeometryPaneAndColumns() {
        QTemporaryDir t; QVERIFY(t.isValid());
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"com.google.Chrome"_s, 900, 201, {238, 0, 142, 0})));
        const QList<Entry> l = ExplorerFdMemory::load(t.path());
        QCOMPARE(l.size(), 1);
        QCOMPARE(l.at(0).key, u"com.google.Chrome"_s);
        QCOMPARE(l.at(0).rect, QRect(10, 20, 900, 690));
        QCOMPARE(l.at(0).nav, 201);
        QCOMPARE(l.at(0).cols, (QList<int>{238, 0, 142, 0}));
    }

    void columnsThatAreAllAutomaticAreNotWritten() {   // a calculated width is never stored: no user change = no `cols`
        QTemporaryDir t;
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"a"_s, 981, 0, {0, 0, 0, 0})));
        QVERIFY(!slurp(file(t.path())).contains("cols"));
        QVERIFY(!slurp(file(t.path())).contains("nav"));
        QVERIFY(ExplorerFdMemory::load(t.path()).at(0).cols.isEmpty());
    }

    void theFileIsPrivateAndHoldsOnlyNumbersAndTheKey() {
        QTemporaryDir t;
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"org.mozilla.firefox"_s, 981, 180, {200, 150, 0, 0})));
        struct stat st; QVERIFY(::stat(qPrintable(file(t.path())), &st) == 0);
        QCOMPARE(int(st.st_mode & 0777), 0600);
        const QJsonDocument d = QJsonDocument::fromJson(slurp(file(t.path())));
        QVERIFY(d.isArray());
        for(const QJsonValue& v : d.array()) {
            const QJsonObject o = v.toObject();
            QCOMPARE(QStringList(o.keys()).join(u","_s), u"cols,h,key,nav,w,x,y"_s);   // nothing else: no folder, no name, no history
            for(auto it = o.begin(); it != o.end(); ++it) QVERIFY2(it.key() == u"key"_s ? it.value().isString() : (it.value().isDouble() || it.value().isArray()), qPrintable(it.key()));
            for(const QJsonValue& c : o.value(u"cols"_s).toArray()) QVERIFY(c.isDouble());
        }
        QVERIFY(!slurp(file(t.path())).contains('/'));   // no path anywhere
        QDir dir(t.path());
        QCOMPARE(dir.entryList(QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{ExplorerFdMemory::fileName()});   // no temporary left behind
    }

    void oneKeyIsReplacedAndTheOthersStay() {
        QTemporaryDir t;
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"a"_s, 801)));
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"b"_s, 802, 150, {0, 0, 0, 90})));
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"a"_s, 803)));
        const QList<Entry> l = ExplorerFdMemory::load(t.path());
        QCOMPARE(l.size(), 2);
        QCOMPARE(keysOf(l), (QList<int>{802, 803}));
        QCOMPARE(l.at(0).cols, (QList<int>{0, 0, 0, 90}));
    }

    void aLockedUpdateMergesWithAnotherProcessThatWroteBefore() {   // the classical lost update: B writes completely between A's read and A's write
        QTemporaryDir t;
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"seed"_s, 700)));
        // B finishes BEFORE A takes the lock (sequential, as with the lock): A must read B's entry and keep it
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"writerB"_s, 801, 111, {0, 123, 0, 0})));
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"writerA"_s, 802)));
        QStringList keys; for(const Entry& e : ExplorerFdMemory::load(t.path())) keys << e.key;
        QCOMPARE(keys, (QStringList{u"seed"_s, u"writerB"_s, u"writerA"_s}));
    }

    // The same, but B's whole read-merge-write happens while A is between its read and its write: only possible without the lock (the RED mutation shows it)
    void interleavedWriteWithoutTheLockWouldLoseAnUpdate() {
        if(qgetenv("FDMEM_MUTATE") != "nolock") QSKIP("shows the failure of the unlocked mutation only (FDMEM_MUTATE=nolock)");
        QTemporaryDir t;
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"seed"_s, 700)));
        bool inner = false;
        ExplorerFdMemory::setBetweenReadAndWriteHookForTesting([&] { if(inner) return; inner = true; ExplorerFdMemory::store(t.path(), entry(u"writerB"_s, 801)); });
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"writerA"_s, 802)));
        QStringList keys; for(const Entry& e : ExplorerFdMemory::load(t.path())) keys << e.key;
        QVERIFY2(keys.contains(u"writerB"_s), qPrintable(u"B's update was lost: "_s + keys.join(u","_s)));
    }

    void withTheLockTheSecondWriterWaitsForTheFirst() {   // B (a child process) starts while A is between read and write; B must come out AFTER A and keep A's key
        QTemporaryDir t;
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"seed"_s, 700)));
        pid_t pid = -1;
        ExplorerFdMemory::setBetweenReadAndWriteHookForTesting([&] {
            if(pid != -1) return;
            pid = ::fork();
            if(pid == 0) { ::_exit(ExplorerFdMemory::store(t.path(), entry(u"writerB"_s, 801)) ? 0 : 3); }
            QTest::qWait(300);   // B is now waiting for the lock A holds
        });
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"writerA"_s, 802)));
        ExplorerFdMemory::setBetweenReadAndWriteHookForTesting(nullptr);
        int status = 0; QVERIFY(pid > 0); QCOMPARE(::waitpid(pid, &status, 0), pid);
        QVERIFY(WIFEXITED(status) && WEXITSTATUS(status) == 0);
        QStringList keys; for(const Entry& e : ExplorerFdMemory::load(t.path())) keys << e.key;
        QCOMPARE(keys, (QStringList{u"seed"_s, u"writerA"_s, u"writerB"_s}));   // B read A's file after A wrote it
    }

    void hostileFilesAreIgnoredEntryByEntryWithoutBreakingTheRest() {
        QTemporaryDir t;
        QByteArray cols1000 = "[1"; for(int i = 0; i < 999; ++i) cols1000 += ",1"; cols1000 += "]";
        put(t.path(),
            "[{\"key\":\"good\",\"x\":1,\"y\":2,\"w\":800,\"h\":600,\"nav\":150,\"cols\":[200,100,90,80]},"
            "{\"key\":\"../x\",\"x\":1,\"y\":2,\"w\":800,\"h\":600},"
            "{\"key\":\"neg\",\"x\":1,\"y\":2,\"w\":-5,\"h\":600},"
            "{\"key\":\"huge\",\"x\":1,\"y\":2,\"w\":1e300,\"h\":600},"
            "{\"key\":\"str\",\"x\":\"1\",\"y\":2,\"w\":800,\"h\":600},"
            "{\"key\":5,\"x\":1,\"y\":2,\"w\":800,\"h\":600},"
            "7, null, \"s\","
            "{\"key\":\"badcols\",\"x\":1,\"y\":2,\"w\":801,\"h\":600,\"nav\":-3,\"cols\":[-1,99999999,\"a\",null]},"
            "{\"key\":\"thousand\",\"x\":1,\"y\":2,\"w\":802,\"h\":600,\"cols\":" + cols1000 + "},"
            "{\"key\":\"objcols\",\"x\":1,\"y\":2,\"w\":803,\"h\":600,\"cols\":{\"a\":1}},"
            "{\"key\":\"tinycols\",\"x\":1,\"y\":2,\"w\":804,\"h\":600,\"cols\":[3,0,0,0]},"
            "{\"key\":\"last\",\"x\":1,\"y\":2,\"w\":805,\"h\":600}]");
        const QList<Entry> l = ExplorerFdMemory::load(t.path());
        QStringList keys; for(const Entry& e : l) keys << e.key;
        QCOMPARE(keys, (QStringList{u"good"_s, u"badcols"_s, u"thousand"_s, u"objcols"_s, u"tinycols"_s, u"last"_s}));
        QCOMPARE(l.at(0).cols, (QList<int>{200, 100, 90, 80}));
        for(int i = 1; i < 5; ++i) { QVERIFY2(l.at(i).cols.isEmpty(), qPrintable(l.at(i).key)); QCOMPARE(l.at(i).nav, 0); }   // the field is dropped, the window is kept
        QCOMPARE(l.at(1).rect.width(), 801);
        // NaN / Infinity / 1e999 are not JSON (or overflow): the file may be refused as a whole, but never yields a number
        for(const char* hostile : {"[{\"key\":\"n\",\"x\":NaN,\"y\":2,\"w\":800,\"h\":600}]", "[{\"key\":\"n\",\"x\":1,\"y\":2,\"w\":1e999,\"h\":600}]", "[{\"key\":\"n\",\"x\":1,\"y\":2,\"w\":800,\"h\":600,\"cols\":[Infinity,1e999,-1e999,NaN]}]"}) {
            put(t.path(), hostile);
            for(const Entry& e : ExplorerFdMemory::load(t.path())) { QVERIFY(e.rect.width() > 0 && e.rect.width() < 100000); for(const int c : e.cols) QVERIFY(c == 0 || (c >= 40 && c <= 4000)); }
        }
        for(const char* junk : {"not json \x01\x02", "{}", "[[[[[[[", "", "null", "\"x\""}) { put(t.path(), junk); QVERIFY(ExplorerFdMemory::load(t.path()).isEmpty()); }
        put(t.path(), QByteArray(70 * 1024, ' '));   // over the size cap
        QVERIFY(ExplorerFdMemory::load(t.path()).isEmpty());
    }

    void atMost64KeysTheOldestGoes() {
        QTemporaryDir t;
        for(int i = 0; i < 70; ++i) QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"k%1"_s.arg(i), 700 + i)));
        const QList<Entry> l = ExplorerFdMemory::load(t.path());
        QCOMPARE(l.size(), 64);
        QCOMPARE(l.first().key, u"k6"_s);
        QCOMPARE(l.last().key, u"k69"_s);
        // a file with 100 entries is read up to 64 only
        QJsonArray a; for(int i = 0; i < 100; ++i) a.append(QJsonObject{{u"key"_s, u"z%1"_s.arg(i)}, {u"x"_s, 0}, {u"y"_s, 0}, {u"w"_s, 800}, {u"h"_s, 600}});
        put(t.path(), QJsonDocument(a).toJson());
        QCOMPARE(ExplorerFdMemory::load(t.path()).size(), 64);
    }

    void keysAreValidated() {
        for(const QString& k : {u"com.google.Chrome"_s, u"{abc-1}"_s, u"a:b_c-d"_s, QString(80, u'a')}) QVERIFY2(ExplorerFdMemory::validKey(k), qPrintable(k));
        for(const QString& k : {QString(), u"../x"_s, u"a b"_s, u"a\nb"_s, QString(81, u'a'), u"a/b"_s, u"é"_s, u"a\\b"_s}) QVERIFY2(!ExplorerFdMemory::validKey(k), qPrintable(k));
        QVERIFY(!ExplorerFdMemory::validCliKey(u"-x"_s));
        QVERIFY(!ExplorerFdMemory::validCliKey(u".hidden"_s));
        QVERIFY(ExplorerFdMemory::validCliKey(u"portal"_s));
        QTemporaryDir t;
        QVERIFY(!ExplorerFdMemory::store(t.path(), entry(u"../x"_s)));   // nothing is written for a bad key
        QVERIFY(!QFileInfo::exists(file(t.path())));
    }

    void aFolderThatDoesNotExistIsNotCreated() {
        QTemporaryDir t;
        const QString missing = t.path() + u"/profile-never-created"_s;
        QVERIFY(!ExplorerFdMemory::store(missing, entry(u"a"_s)));
        QVERIFY(!QFileInfo::exists(missing));
        QVERIFY(ExplorerFdMemory::load(missing).isEmpty());
        QVERIFY(!ExplorerFdMemory::store(QString(), entry(u"a"_s)));
    }

    void aFolderOthersCanWriteIsLeftAlone() {
        QTemporaryDir t;
        QVERIFY(QFile::setPermissions(t.path(), QFile::Permissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther)));
        QVERIFY(!ExplorerFdMemory::store(t.path(), entry(u"a"_s)));
        QVERIFY(!QFileInfo::exists(file(t.path())));
        QVERIFY(QFile::setPermissions(t.path(), QFile::Permissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup)));   // group write: refused too
        QVERIFY(!ExplorerFdMemory::store(t.path(), entry(u"a"_s)));
        QVERIFY(QFile::setPermissions(t.path(), QFile::Permissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)));
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"a"_s)));
    }

    void aLinkAtTheFileNameIsNeverFollowed() {
        QTemporaryDir t, victim;
        const QString target = victim.path() + u"/precious"_s;
        { QFile f(target); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("keep me"); }
        QVERIFY(QFile::link(target, file(t.path())));
        QVERIFY(!ExplorerFdMemory::store(t.path(), entry(u"a"_s)));
        QCOMPARE(slurp(target), QByteArray("keep me"));
        QVERIFY(ExplorerFdMemory::load(t.path()).isEmpty());   // not read through the link either
        QVERIFY(QFileInfo(file(t.path())).isSymLink());
        // the folder itself behind a link works (the path is only a name; the folder is what is checked)
    }

    void aFifoOrADirectoryAtTheFileNameDoesNotHangOrCrash() {
        QTemporaryDir t;
        QVERIFY(::mkfifo(qPrintable(file(t.path())), 0600) == 0);
        QVERIFY(ExplorerFdMemory::load(t.path()).isEmpty());   // O_NONBLOCK + S_ISREG: returns at once
        QVERIFY(!ExplorerFdMemory::store(t.path(), entry(u"a"_s)));
        QDir(t.path()).remove(ExplorerFdMemory::fileName());
        QVERIFY(QDir(t.path()).mkdir(ExplorerFdMemory::fileName()));
        QVERIFY(ExplorerFdMemory::load(t.path()).isEmpty());
        QVERIFY(!ExplorerFdMemory::store(t.path(), entry(u"a"_s)));
    }

    void aReadOnlyFileOrFolderMeansNoWriteAndNoCrash() {
        QTemporaryDir t;
        QVERIFY(ExplorerFdMemory::store(t.path(), entry(u"a"_s, 811)));
        QVERIFY(QFile::setPermissions(file(t.path()), QFile::ReadOwner));
        QVERIFY(!ExplorerFdMemory::store(t.path(), entry(u"a"_s, 999)));
        QCOMPARE(ExplorerFdMemory::load(t.path()).at(0).rect.width(), 811);   // still readable, unchanged
        QVERIFY(QFile::setPermissions(file(t.path()), QFile::ReadOwner | QFile::WriteOwner));
        QVERIFY(QFile::setPermissions(t.path(), QFile::ReadOwner | QFile::ExeOwner));   // the folder cannot be written
        if(::access(qPrintable(t.path()), W_OK) == 0) QSKIP("running as a user that ignores permissions");
        QVERIFY(!ExplorerFdMemory::store(t.path(), entry(u"b"_s)));
        QVERIFY(QFile::setPermissions(t.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }

};

QTEST_MAIN(TstFdMemory)
#include "tst_fdmemory.moc"
