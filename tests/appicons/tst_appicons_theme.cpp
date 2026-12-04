// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// w49: the index.theme reader of the application-icon feature. (1) It answers what the FIRST reader (a QHash of QHash of QString, kept below as the
// reference, byte for byte) answered, on tricky files and on every theme installed in /usr/share/icons (read only). (2) It allocates almost
// nothing: the first reader made ~14 000 mallocs on hicolor at every start (docs/perf/appicons-mallocs.md).
#include "explorerappicons.h"
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QTemporaryDir>
#include <atomic>
#include <cstdlib>
#include <dlfcn.h>

using namespace PCManFM;
using namespace Qt::StringLiterals;

// ---- a malloc counter for this thread (the executable exports it: ENABLE_EXPORTS), armed only around the measured call
extern "C" {
void* __libc_malloc(size_t);
void* __libc_calloc(size_t, size_t);
void* __libc_realloc(void*, size_t);
}
namespace { thread_local long t_mallocs = 0; thread_local bool t_armed = false; }
extern "C" __attribute__((visibility("default"))) void* malloc(size_t n) { if(t_armed) ++t_mallocs; return __libc_malloc(n); }
extern "C" __attribute__((visibility("default"))) void* calloc(size_t a, size_t b) { if(t_armed) ++t_mallocs; return __libc_calloc(a, b); }
extern "C" __attribute__((visibility("default"))) void* realloc(void* p, size_t n) { if(t_armed) ++t_mallocs; return __libc_realloc(p, n); }

namespace reference {   // the first reader and the extraction around it, as they were in explorerappicons.cpp before w49
QHash<QString, QHash<QString, QString>> readIni(const QString& path) {
    QHash<QString, QHash<QString, QString>> out;
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) return out;
    QString section;
    const QByteArray data = f.readAll();
    for(const QByteArray& raw : data.split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if(line.isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
        if(line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) { section = line.mid(1, line.size() - 2); continue; }
        const int eq = line.indexOf(QLatin1Char('='));
        if(eq > 0) out[section].insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return out;
}
QStringList parse(const QString& path) {
    const auto ini = readIni(path);
    QStringList out;
    if(ini.isEmpty()) return out;
    const auto head = ini.value(QStringLiteral("Icon Theme"));
    QStringList dirNames = head.value(QStringLiteral("Directories")).split(QLatin1Char(','), Qt::SkipEmptyParts);
    dirNames << head.value(QStringLiteral("ScaledDirectories")).split(QLatin1Char(','), Qt::SkipEmptyParts);
    for(const QString& rel : dirNames) {
        const auto sec = ini.value(rel.trimmed());
        const QString context = sec.value(QStringLiteral("Context"));
        if(!(context == QLatin1String("Applications") || (context.isEmpty() && rel.contains(QLatin1String("apps"))))) continue;
        const int size = sec.value(QStringLiteral("Size")).toInt();
        const int scale = qMax(1, sec.value(QStringLiteral("Scale"), QStringLiteral("1")).toInt());
        const QString type = sec.value(QStringLiteral("Type"), QStringLiteral("Threshold"));
        const char t = type == QLatin1String("Fixed") ? 'F' : type == QLatin1String("Scalable") ? 'S' : 'T';
        const int minSize = sec.contains(QStringLiteral("MinSize")) ? sec.value(QStringLiteral("MinSize")).toInt() : size;
        const int maxSize = sec.contains(QStringLiteral("MaxSize")) ? sec.value(QStringLiteral("MaxSize")).toInt() : size;
        const int threshold = sec.contains(QStringLiteral("Threshold")) ? sec.value(QStringLiteral("Threshold")).toInt() : 2;
        out << QStringLiteral("%1|%2|%3|%4|%5|%6|%7").arg(rel.trimmed()).arg(size).arg(scale).arg(minSize).arg(maxSize).arg(threshold).arg(QChar(QLatin1Char(t)));
    }
    const QStringList parents = head.value(QStringLiteral("Inherits")).split(QLatin1Char(','), Qt::SkipEmptyParts);
    for(const QString& p : parents) out << QStringLiteral("inherits:") + p.trimmed();
    return out;
}
}   // namespace reference

class AppIconsThemeTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir_{QDir::tempPath() + u"/w49-XXXXXX"_s};

    QString write(const QString& name, const QByteArray& text) {
        const QString path = dir_.path() + u'/' + name;
        QFile f(path);
        if(!f.open(QIODevice::WriteOnly)) return {};
        f.write(text);
        return path;
    }
    // a theme shaped like hicolor: many directories, a few of them applications, one section per directory
    static QByteArray bigTheme(int dirs, bool crlf = false) {
        QByteArray t = "[Icon Theme]\nName=Big\nComment=a theme\nInherits=Adwaita, hicolor\nDirectories=";
        for(int i = 0; i < dirs; ++i) t += (i ? "," : "") + QByteArray("d") + QByteArray::number(i) + (i % 7 == 0 ? "/apps" : "/mimetypes");
        t += "\nScaledDirectories=d0/apps@2\n\n";
        for(int i = 0; i < dirs; ++i) {
            t += "[d" + QByteArray::number(i) + (i % 7 == 0 ? "/apps]\n" : "/mimetypes]\n");
            t += "Size=" + QByteArray::number(16 + i) + "\nContext=" + (i % 7 == 0 ? "Applications" : "MimeTypes") + "\nType=" + (i % 3 ? "Scalable" : "Fixed") + "\nMinSize=8\nMaxSize=512\n\n";
        }
        t += "[d0/apps@2]\nSize=16\nScale=2\nContext=Applications\nType=Fixed\n";
        if(crlf) t.replace("\n", "\r\n");
        return t;
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY(dir_.isValid()); }

    void sameAnswersOnTrickyFiles_data() {
        QTest::addColumn<QByteArray>("text");
        QTest::newRow("plain") << QByteArray("[Icon Theme]\nDirectories=48x48/apps,scalable/apps\nInherits=a,b\n[48x48/apps]\nSize=48\nContext=Applications\n[scalable/apps]\nSize=48\nType=Scalable\nMinSize=1\nMaxSize=512\nContext=Applications\n");
        QTest::newRow("crlf and spaces") << QByteArray("[Icon Theme]\r\n  Directories = 48x48/apps , scalable/apps \r\n Inherits = a , b \r\n[48x48/apps]\r\n Size = 48 \r\nContext = Applications\r\n[ scalable/apps ]\r\nSize=1\r\n");
        QTest::newRow("comments") << QByteArray("# top\n[Icon Theme]\n# Directories=nope\nDirectories=x/apps\n#[x/apps]\n[x/apps]\n#Size=1\nSize=24\n");
        QTest::newRow("no context, apps in the name") << QByteArray("[Icon Theme]\nDirectories=16/apps,16/mimetypes,16/other\n[16/apps]\nSize=16\n[16/mimetypes]\nSize=16\n[16/other]\nSize=16\nContext=Applications\n");
        QTest::newRow("missing section") << QByteArray("[Icon Theme]\nDirectories=ghost/apps,real/apps\n[real/apps]\nSize=32\nContext=Applications\n");
        QTest::newRow("section twice, key twice") << QByteArray("[Icon Theme]\nDirectories=a/apps\n[a/apps]\nSize=16\nContext=Applications\n[Other]\nSize=99\n[a/apps]\nSize=32\nSize=64\nType=Fixed\n");
        QTest::newRow("scale, thresholds, empty values") << QByteArray("[Icon Theme]\nDirectories=a/apps,b/apps\nScaledDirectories=c/apps\n[a/apps]\nSize=16\nScale=\nMinSize=\nMaxSize=\nThreshold=\nContext=Applications\n[b/apps]\nSize=16\nScale=3\nThreshold=7\nContext=Applications\nType=Threshold\n[c/apps]\nSize=16\nScale=2\nContext=Applications\nType=scalable\n");
        QTest::newRow("numbers") << QByteArray("[Icon Theme]\nDirectories=a/apps,b/apps,c/apps,d/apps,e/apps\n[a/apps]\nSize=+24\nContext=Applications\n[b/apps]\nSize=24px\nContext=Applications\n[c/apps]\nSize= 24 \nContext=Applications\n[d/apps]\nSize=99999999999\nContext=Applications\n[e/apps]\nSize=-5\nScale=-2\nContext=Applications\n");
        QTest::newRow("keys before the first header, bogus lines") << QByteArray("Directories=zzz/apps\n[Icon Theme\nDirectories=a/apps\n]=\n[x=y]\nSize=1\n=novalue\nnoequals\n[Icon Theme]\nDirectories=a/apps,,b/apps,\n[a/apps]\nSize=16\nContext=Applications\n");
        QTest::newRow("no trailing newline") << QByteArray("[Icon Theme]\nDirectories=a/apps\n[a/apps]\nSize=16\nContext=Applications");
        QTest::newRow("only comments") << QByteArray("# nothing\n\n[Header only]\n");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("utf-8 names") << QByteArray("[Icon Theme]\nDirectories=ícones/apps\nInherits=tëma\n[ícones/apps]\nSize=16\nContext=Applications\n");
        QTest::newRow("big, lf") << bigTheme(120);
        QTest::newRow("big, crlf") << bigTheme(120, true);
    }
    void sameAnswersOnTrickyFiles() {
        QFETCH(QByteArray, text);
        const QString path = write(u"index.theme"_s, text);
        QVERIFY(!path.isEmpty());
        QCOMPARE(ExplorerAppIcons::parseIndexThemeForTests(path), reference::parse(path));
    }
    void aMissingFileIsNothing() {
        const QString path = dir_.path() + u"/nope/index.theme"_s;
        QCOMPARE(ExplorerAppIcons::parseIndexThemeForTests(path), QStringList());
        QCOMPARE(reference::parse(path), QStringList());
    }

    void sameAnswersOnTheInstalledThemes() {
        int checked = 0, withDirs = 0;
        const auto themes = QDir(u"/usr/share/icons"_s).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for(const QString& t : themes) {
            const QString path = u"/usr/share/icons/"_s + t + u"/index.theme"_s;
            if(!QFileInfo::exists(path)) continue;
            const QStringList want = reference::parse(path);
            QCOMPARE(ExplorerAppIcons::parseIndexThemeForTests(path), want);
            ++checked;
            if(want.size() > 1) ++withDirs;
        }
        if(!checked) QSKIP("no theme under /usr/share/icons");
        qInfo() << "themes compared:" << checked << "with application directories:" << withDirs;
    }

    // The point of the change: the reader makes a handful of allocations (the file, the section list, the strings of the application directories), the first
    // reader made one or more per line. The reference is measured too, so the test can only pass when the counter works.
    void readingATheme_allocatesAlmostNothing() {
        const QString path = write(u"big.theme"_s, bigTheme(120));
        QVERIFY(!path.isEmpty());
        (void)ExplorerAppIcons::parseIndexThemeForTests(path);   // warm: one-time static state of Qt (locale, codecs)
        (void)reference::parse(path);
        t_mallocs = 0; t_armed = true;
        const QStringList now = ExplorerAppIcons::parseIndexThemeForTests(path);
        t_armed = false;
        const long mine = t_mallocs;
        t_mallocs = 0; t_armed = true;
        const QStringList first = reference::parse(path);
        t_armed = false;
        const long old = t_mallocs;
        qInfo() << "mallocs for a 120-directory theme: now" << mine << " first reader" << old;
        QCOMPARE(now, first);
        QVERIFY2(old > 2000, "the counter does not see the first reader's allocations");
        QVERIFY2(mine < 400, qPrintable(u"%1 mallocs"_s.arg(mine)));
        QVERIFY2(mine * 8 < old, qPrintable(u"now %1, first reader %2"_s.arg(mine).arg(old)));
    }
};

QTEST_MAIN(AppIconsThemeTest)
#include "tst_appicons_theme.moc"
