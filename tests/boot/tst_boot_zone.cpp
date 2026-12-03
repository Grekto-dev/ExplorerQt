// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 39 / lot B, finding #4: QTimeZone::systemTimeZoneId() builds Qt's zone database on its first call: ~540 syscalls over /usr/share/zoneinfo at
// every start. The app now reads the zone the way Qt's own reader does (explorerSystemTimeZoneId): the id must be IDENTICAL to Qt's in every setup
// (link, link chain, copied file with and without /etc/timezone, /etc/TZ, $TZ in all its forms, exotic zones, UTC, nothing at all), and the walk must
// not happen. The proof of the walk is real, not a counter alone: a child process in its own mount namespace (`unshare -Urm`, no root) sees a private
// /etc and a private /usr/share/zoneinfo with an inotify watch on it, so an open/readdir of the folder is SEEN, whatever code does it.
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>
#include <QTimeZone>
#include <QtTest>

#include <fcntl.h>
#include <sys/inotify.h>
#include <sys/mount.h>
#include <unistd.h>

#include "explorerdatetime.h"

using namespace Qt::StringLiterals;
using namespace PCManFM;

namespace {
// ---- child modes (run before any QApplication of the test harness) ---------------------------------------------------------------------------
// Counts the inotify events waiting on `fd`; names (when not null) collects the file names of the events.
int drain(int fd, QStringList* names = nullptr) {
    if(fd < 0) return -1;
    int count = 0;
    alignas(inotify_event) char buf[8192];
    for(;;) {
        const ssize_t n = read(fd, buf, sizeof buf);
        if(n <= 0) break;
        for(const char* p = buf; p < buf + n;) {
            const auto* ev = reinterpret_cast<const inotify_event*>(p);
            ++count;
            if(names) names->push_back(ev->len ? QString::fromUtf8(ev->name) : QString());
            p += sizeof(inotify_event) + ev->len;
        }
    }
    return count;
}
// What a WALK of the folder looks like among the events of the watch on it: the folder itself opened or listed (events without a name) or more
// than a handful of distinct entries touched. libc reading the ONE file of the zone it formats dates with (a link into zoneinfo/UTC) is not a walk.
int walkScore(int fd) {
    QStringList names;
    if(drain(fd, &names) < 0) return -1;
    int score = 0;
    for(const QString& n : names) if(n.isEmpty()) ++score;
    QSet<QString> distinct(names.begin(), names.end());
    if(distinct.size() > 4) score += int(distinct.size());
    return score;
}

void say(const char* key, const QString& value) { QTextStream(stdout) << key << '=' << value << '\n'; }

// `--zone-child <root> [switch]`: runs inside `unshare -Urm`. <root>/etc becomes /etc and <root>/zoneinfo becomes /usr/share/zoneinfo (what the
// parent built for the scenario), then the date cache, the new reader and Qt's own are asked in that order, counting what touched zoneinfo.
int zoneChild(int argc, char** argv) {
    const QByteArray root = argv[2];
    if(mount(QByteArray(root + "/etc").constData(), "/etc", nullptr, MS_BIND | MS_REC, nullptr) != 0) { perror("bind /etc"); return 3; }
    if(mount(QByteArray(root + "/zoneinfo").constData(), "/usr/share/zoneinfo", nullptr, MS_BIND | MS_REC, nullptr) != 0) { perror("bind zoneinfo"); return 3; }
    QCoreApplication app(argc, argv);
    const int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if(fd >= 0) inotify_add_watch(fd, "/usr/share/zoneinfo", IN_OPEN | IN_ACCESS);
    const qint64 secs = 1796128800;   // 2026-12-01 12:40 UTC
    explorerDateCacheClearForTests();
    const QString text1 = explorerDateTextCached(secs);          // what the list columns call
    say("dateEvents", QString::number(walkScore(fd)));
    const QByteArray mine = explorerSystemTimeZoneId();
    say("mineEvents", QString::number(walkScore(fd)));
    say("mine", QString::fromUtf8(mine));
    say("fallbacks", QString::number(explorerQtZoneBackendCallsForTests()));
    const QByteArray qt = QTimeZone::systemTimeZoneId();         // Qt's reader (builds the zone database: the control of the detector)
    say("qtEvents", QString::number(walkScore(fd)));
    say("qt", QString::fromUtf8(qt));
    say("text1", text1);
    if(argc > 3 && QByteArray(argv[3]) == "switch") {
        // the zone changes under the running app (timedatectl): another link, atomically renamed over the old one
        const QByteArray other = argv[4];
        const QByteArray tmp = "/etc/localtime.new";
        unlink(tmp.constData());
        if(symlink(other.constData(), tmp.constData()) != 0 || rename(tmp.constData(), "/etc/localtime") != 0) { perror("switch"); return 4; }
        QThread::msleep(1150);   // the cache looks at the zone once a second
        say("mine2", QString::fromUtf8(explorerSystemTimeZoneId()));
        say("text2", explorerDateTextCached(secs));
    }
    fflush(stdout);
    return 0;
}

}  // namespace

class TstBoot : public QObject {
    Q_OBJECT

    QTemporaryDir work_{QDir::tempPath() + u"/w39z-XXXXXX"_s};
    bool haveUnshare_ = false;

    // ---- the zone scenarios ----------------------------------------------------------------------------------------------------------------------
    static bool put(const QString& path, const QByteArray& bytes) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(bytes) == bytes.size();
    }
    // script lines: "link <name> <target>" | "copy <name> <zone>" | "write <name> <text>" (\n allowed as the two characters backslash-n)
    bool buildEtc(const QString& etc, const QString& script) {
        QDir().mkpath(etc);
        for(const QString& line : script.split(u';', Qt::SkipEmptyParts)) {
            const QStringList w = line.trimmed().split(u' ');
            if(w.size() < 3) return false;
            const QString path = etc + u'/' + w.at(1);
            const QString rest = line.trimmed().section(u' ', 2);
            if(w.at(0) == u"link") {
                QDir().mkpath(QFileInfo(path).absolutePath());
                if(symlink(QFile::encodeName(rest).constData(), QFile::encodeName(path).constData()) != 0) return false;
            } else if(w.at(0) == u"copy") {
                QByteArray data;
                QFile in(u"/usr/share/zoneinfo/"_s + rest);
                if(!in.open(QIODevice::ReadOnly)) return false;
                data = in.readAll();
                if(!put(path, data)) return false;
            } else if(w.at(0) == u"write") {
                QByteArray text = rest.toUtf8();
                text.replace("\\n", "\n");
                if(!put(path, text)) return false;
            } else {
                return false;
            }
        }
        return true;
    }
    struct ZoneRun { QMap<QString, QString> v; bool ok = false; QString err; };
    ZoneRun runZoneChild(const QString& script, const QStringList& env, const QStringList& extraArgs = {}) {
        ZoneRun r;
        static int serial = 0;
        const QString root = work_.filePath(u"z%1"_s.arg(++serial));
        if(!buildEtc(root + u"/etc"_s, script)) { r.err = u"cannot build the scenario"_s; return r; }
        // the few zones the scenarios use (copied with their data: the symlinks of the host are followed)
        for(const char* z : {"Asia/Tokyo", "America/Sao_Paulo", "Europe/Berlin", "UTC", "Etc/GMT+3", "EST5EDT", "zone.tab", "tzdata.zi", "iso3166.tab"}) {   // + the tables Qt reads when it builds its zone list
            const QString dst = root + u"/zoneinfo/"_s + QLatin1String(z);
            QDir().mkpath(QFileInfo(dst).absolutePath());
            QFile::copy(u"/usr/share/zoneinfo/"_s + QLatin1String(z), dst);
        }
        QProcess child;
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        for(const char* k : {"TZ", "TZDIR"}) e.remove(QLatin1String(k));
        for(const QString& kv : env) e.insert(kv.section(u'=', 0, 0), kv.section(u'=', 1));
        child.setProcessEnvironment(e);
        child.start(u"unshare"_s, QStringList{u"-Urm"_s, QCoreApplication::applicationFilePath(), u"--zone-child"_s, root} + extraArgs);
        if(!child.waitForFinished(120000)) { child.kill(); r.err = u"timeout"_s; return r; }
        const QString out = QString::fromUtf8(child.readAllStandardOutput());
        r.err = QString::fromUtf8(child.readAllStandardError());
        if(child.exitCode() != 0) { r.err += u" (exit %1)"_s.arg(child.exitCode()); return r; }
        for(const QString& l : out.split(u'\n', Qt::SkipEmptyParts)) r.v.insert(l.section(u'=', 0, 0), l.section(u'=', 1));
        r.ok = true;
        return r;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(work_.isValid());
        QProcess probe;
        probe.start(u"unshare"_s, {u"-Urm"_s, u"true"_s});
        haveUnshare_ = probe.waitForFinished(10000) && probe.exitCode() == 0;
    }

    // ================= finding #4: the time zone =============================================================================================
    void theZoneIdIsQtsOwnForTheEnvironmentOfTheRealSystem_data() {
        QTest::addColumn<QString>("tz");
        QTest::addColumn<bool>("set");
        QTest::newRow("unset") << QString() << false;
        QTest::newRow("name") << u"Asia/Tokyo"_s << true;
        QTest::newRow("colon name") << u":America/Sao_Paulo"_s << true;
        QTest::newRow("colon localtime") << u":/etc/localtime"_s << true;
        QTest::newRow("UTC") << u"UTC"_s << true;
        QTest::newRow("exotic posix") << u"<-03>3"_s << true;
        QTest::newRow("EST5EDT") << u"EST5EDT"_s << true;
        QTest::newRow("not a zone") << u"Foo/Bar"_s << true;
        QTest::newRow("empty") << QString() << true;
        QTest::newRow("only a colon") << u":"_s << true;
    }
    void theZoneIdIsQtsOwnForTheEnvironmentOfTheRealSystem() {
        QFETCH(QString, tz);
        QFETCH(bool, set);
        const bool had = qEnvironmentVariableIsSet("TZ");
        const QByteArray old = qgetenv("TZ");
        auto restore = qScopeGuard([&] { if(had) qputenv("TZ", old); else qunsetenv("TZ"); });
        if(set) qputenv("TZ", tz.toUtf8()); else qunsetenv("TZ");
        QCOMPARE(explorerSystemTimeZoneId(), QTimeZone::systemTimeZoneId());
    }
    void theRealSystemZoneIsReadWithoutAskingQt() {
        const bool had = qEnvironmentVariableIsSet("TZ");
        const QByteArray old = qgetenv("TZ");
        auto restore = qScopeGuard([&] { if(had) qputenv("TZ", old); else qunsetenv("TZ"); });
        qunsetenv("TZ");
        if(explorerSystemTimeZoneIdFrom(u"/etc"_s).isEmpty()) QSKIP("this system names its zone neither by /etc/localtime nor /etc/timezone: Qt's own walk is the answer here");
        const qint64 before = explorerQtZoneBackendCallsForTests();
        explorerDateCacheClearForTests();
        (void)explorerDateTextCached(1700000000);
        QCOMPARE(explorerQtZoneBackendCallsForTests(), before);                  // the date cache did not ask Qt's zone database
        QCOMPARE(explorerSystemTimeZoneId(), QTimeZone::systemTimeZoneId());   // and it is the same id
        QCOMPARE(explorerQtZoneBackendCallsForTests(), before);
    }
    void aZoneChangedUnderTheAppIsSeenAtOnce() {
        // the files are read on every call: no stale id, whatever replaced them (a link repointed, a file rewritten, a new file)
        QTemporaryDir d{work_.filePath(u"chg-XXXXXX"_s)};
        QVERIFY(d.isValid());
        const QString etc = d.path();
        const bool had = qEnvironmentVariableIsSet("TZ");
        const QByteArray old = qgetenv("TZ");
        auto restore = qScopeGuard([&] { if(had) qputenv("TZ", old); else qunsetenv("TZ"); });
        qunsetenv("TZ");
        qunsetenv("TZDIR");
        QVERIFY(explorerSystemTimeZoneIdFrom(etc).isEmpty());                     // nothing names a zone: the caller asks Qt
        QVERIFY(symlink("/usr/share/zoneinfo/Asia/Tokyo", QFile::encodeName(etc + u"/localtime"_s).constData()) == 0);
        QCOMPARE(explorerSystemTimeZoneIdFrom(etc), QByteArray("Asia/Tokyo"));
        QVERIFY(QFile::remove(etc + u"/localtime"_s));
        QVERIFY(symlink("/usr/share/zoneinfo/America/Sao_Paulo", QFile::encodeName(etc + u"/localtime"_s).constData()) == 0);
        QCOMPARE(explorerSystemTimeZoneIdFrom(etc), QByteArray("America/Sao_Paulo"));
        QVERIFY(QFile::remove(etc + u"/localtime"_s));                             // a copy, named by /etc/timezone (with the trailing newline)
        QVERIFY(put(etc + u"/localtime"_s, QByteArray("TZif...")));
        QVERIFY(put(etc + u"/timezone"_s, QByteArray("Europe/Berlin\n")));
        QCOMPARE(explorerSystemTimeZoneIdFrom(etc), QByteArray("Europe/Berlin"));
        QVERIFY(put(etc + u"/TZ"_s, QByteArray("EST5EDT")));                       // /etc/TZ comes before /etc/timezone (Qt's order)
        QCOMPARE(explorerSystemTimeZoneIdFrom(etc), QByteArray("EST5EDT"));
        QVERIFY(QFile::remove(etc + u"/localtime"_s));                             // a link wins over both files
        QVERIFY(symlink("/x/zoneinfo/Etc/GMT+3", QFile::encodeName(etc + u"/localtime"_s).constData()) == 0);
        QCOMPARE(explorerSystemTimeZoneIdFrom(etc), QByteArray("Etc/GMT+3"));
        qputenv("TZ", "UTC");                                                       // $TZ beats everything
        QCOMPARE(explorerSystemTimeZoneIdFrom(etc), QByteArray("UTC"));
        qputenv("TZ", ":America/Sao_Paulo");
        QCOMPARE(explorerSystemTimeZoneIdFrom(etc), QByteArray("America/Sao_Paulo"));
        qputenv("TZ", ":/etc/localtime");                                           // "the default zone": read from the link
        QCOMPARE(explorerSystemTimeZoneIdFrom(etc), QByteArray("Etc/GMT+3"));
    }

    void zoneScenariosEqualQtAndDoNotWalkZoneinfo_data() {
        QTest::addColumn<QString>("script");
        QTest::addColumn<QStringList>("env");
        QTest::addColumn<QString>("expected");   // "" = only "equal to Qt"
        QTest::addColumn<bool>("fast");          // true: named by $TZ / a link / a file: no walk; false: Qt's own comparison of files (one fallback call)
        const QString tokyo = u"/usr/share/zoneinfo/Asia/Tokyo"_s;
        QTest::newRow("absolute link") << u"link localtime "_s + tokyo << QStringList() << u"Asia/Tokyo"_s << true;
        QTest::newRow("relative link") << u"link localtime ../usr/share/zoneinfo/Asia/Tokyo"_s << QStringList() << u"Asia/Tokyo"_s << true;
        QTest::newRow("chain of links") << u"link current /usr/share/zoneinfo/Europe/Berlin;link localtime /etc/current"_s << QStringList() << u"Europe/Berlin"_s << true;
        QTest::newRow("link wins over /etc/timezone") << u"link localtime "_s + tokyo + u";write timezone Europe/Berlin\\n"_s << QStringList() << u"Asia/Tokyo"_s << true;
        QTest::newRow("copy + /etc/timezone") << u"copy localtime America/Sao_Paulo;write timezone America/Sao_Paulo\\n"_s << QStringList() << u"America/Sao_Paulo"_s << true;
        QTest::newRow("only /etc/timezone") << u"write timezone Europe/Berlin\\n"_s << QStringList() << u"Europe/Berlin"_s << true;
        QTest::newRow("only /etc/TZ") << u"write TZ EST5EDT"_s << QStringList() << u"EST5EDT"_s << true;
        QTest::newRow("exotic Etc/GMT+3") << u"link localtime /usr/share/zoneinfo/Etc/GMT+3"_s << QStringList() << u"Etc/GMT+3"_s << true;
        QTest::newRow("UTC link") << u"link localtime /usr/share/zoneinfo/UTC"_s << QStringList() << u"UTC"_s << true;
        QTest::newRow("link to a name that does not exist") << u"link localtime /nowhere/zoneinfo/Mars/Base"_s << QStringList() << u"Mars/Base"_s << true;
        QTest::newRow("TZ name") << u"link localtime "_s + tokyo << QStringList{u"TZ=Europe/Berlin"_s} << u"Europe/Berlin"_s << true;
        QTest::newRow("TZ :name") << u"link localtime "_s + tokyo << QStringList{u"TZ=:America/Sao_Paulo"_s} << u"America/Sao_Paulo"_s << true;
        QTest::newRow("TZ :/etc/localtime") << u"link localtime "_s + tokyo << QStringList{u"TZ=:/etc/localtime"_s} << u"Asia/Tokyo"_s << true;
        QTest::newRow("TZ UTC") << u"link localtime "_s + tokyo << QStringList{u"TZ=UTC"_s} << u"UTC"_s << true;
        QTest::newRow("TZ exotic posix") << u"link localtime "_s + tokyo << QStringList{u"TZ=<-03>3"_s} << u"<-03>3"_s << true;
        QTest::newRow("TZ not a zone") << u"link localtime "_s + tokyo << QStringList{u"TZ=Foo/Bar"_s} << u"Foo/Bar"_s << true;
        QTest::newRow("TZDIR") << u"link localtime /usr/share/zoneinfo/Europe/Berlin"_s << QStringList{u"TZDIR=/usr/share/zoneinfo"_s} << u"Europe/Berlin"_s << true;
        // nothing names the zone: Qt compares /etc/localtime with the zoneinfo files itself: the answer is Qt's, by one call
        QTest::newRow("copy without /etc/timezone") << u"copy localtime Asia/Tokyo"_s << QStringList() << QString() << false;
        QTest::newRow("no file at all") << QString(u"write unrelated x"_s) << QStringList() << QString() << false;
        QTest::newRow("blank /etc/timezone") << u"write timezone   \\n"_s << QStringList() << QString() << false;
    }
    void zoneScenariosEqualQtAndDoNotWalkZoneinfo() {
        if(!haveUnshare_) QSKIP("no private user + mount namespace here (unshare -Urm): the zoneinfo walk cannot be observed");
        if(!QFileInfo(u"/usr/share/zoneinfo/Asia/Tokyo"_s).exists()) QSKIP("no zoneinfo on this system");
        QFETCH(QString, script);
        QFETCH(QStringList, env);
        QFETCH(QString, expected);
        QFETCH(bool, fast);
        const ZoneRun r = runZoneChild(script, env);
        QVERIFY2(r.ok, qPrintable(r.err));
        QCOMPARE(r.v.value(u"mine"_s), r.v.value(u"qt"_s));                               // IDENTICAL to QTimeZone::systemTimeZoneId()
        if(!expected.isEmpty()) QCOMPARE(r.v.value(u"mine"_s), expected);
        const bool detector = r.v.value(u"qtEvents"_s).toInt() >= 0;   // -1: inotify is not available here (limit reached): only the counter is checked
        if(fast) {
            if(detector) {
                // the control: the same detector does see Qt's own call walk the folder (else a green run below would prove nothing)
                QVERIFY2(r.v.value(u"qtEvents"_s).toInt() > 0, "the inotify detector saw nothing even for Qt's own walk");
                QCOMPARE(r.v.value(u"dateEvents"_s).toInt(), 0);   // explorerDateTextCached(): no zoneinfo open / readdir
                QCOMPARE(r.v.value(u"mineEvents"_s).toInt(), 0);   // explorerSystemTimeZoneId(): none
            }
            QCOMPARE(r.v.value(u"fallbacks"_s).toInt(), 0);
        } else {
            QVERIFY2(r.v.value(u"fallbacks"_s).toInt() >= 1, "the cheap reading cannot name this zone: Qt must be asked");
        }
    }
    void aZoneChangedWhileTheAppRunsReachesTheDatesWithinASecond() {
        if(!haveUnshare_) QSKIP("no private user + mount namespace here (unshare -Urm)");
        if(!QFileInfo(u"/usr/share/zoneinfo/Asia/Tokyo"_s).exists()) QSKIP("no zoneinfo on this system");
        const ZoneRun r = runZoneChild(u"link localtime /usr/share/zoneinfo/Asia/Tokyo"_s, {}, {u"switch"_s, u"/usr/share/zoneinfo/America/Sao_Paulo"_s});
        QVERIFY2(r.ok, qPrintable(r.err));
        QCOMPARE(r.v.value(u"mine"_s), u"Asia/Tokyo"_s);
        QCOMPARE(r.v.value(u"mine2"_s), u"America/Sao_Paulo"_s);                          // the new id at once
        QCOMPARE(r.v.value(u"text1"_s), u"01/12/2026 21:40"_s);        // C locale = pt-BR format: 12:40 UTC is 21:40 in Tokyo ...
        QCOMPARE(r.v.value(u"text2"_s), u"01/12/2026 09:40"_s);                           // ... and 09:40 in Sao Paulo once the zone changed
    }

};

int main(int argc, char** argv) {
    // child of the scenarios: no QApplication of the harness; the parent builds its /etc and zoneinfo
    if(argc >= 3 && qstrcmp(argv[1], "--zone-child") == 0) return zoneChild(argc, argv);
    QCoreApplication app(argc, argv);
    TstBoot test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_boot_zone.moc"
