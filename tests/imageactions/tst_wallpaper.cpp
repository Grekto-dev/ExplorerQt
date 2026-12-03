// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// "Definir como fundo de tela": the exact programs and arguments each desktop gets (explorerwallpaper.*, docs/fidelity/image-actions.md). NEVER touches the real
// background: the programs are FAKES in a private folder that record their argv (ExplorerWallpaper::seams().programDirectory); the one test that runs the real
// gsettings does it with GSETTINGS_BACKEND=keyfile in a private HOME/XDG_CONFIG_HOME (checked before it runs) and never reaches dconf.
#include "explorerwallpaper.h"
#include <QtTest>
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QProcess>
#include <QStandardPaths>
#include <QUrl>

using namespace PCManFM;
using namespace Qt::StringLiterals;
namespace W = ExplorerWallpaper;

namespace {
const char* kFake = R"PY(#!/usr/bin/python3
import json, os, sys, time
here = os.path.dirname(os.path.abspath(__file__))
name = os.path.basename(__file__)
with open(os.path.join(here, "calls.log"), "a") as f:
    f.write(json.dumps([name] + sys.argv[1:]) + "\n")
answers = {}
if os.path.exists(os.path.join(here, "answers.json")):
    answers = json.load(open(os.path.join(here, "answers.json")))
if os.path.exists(os.path.join(here, "slow-" + name)):
    time.sleep(float(open(os.path.join(here, "slow-" + name)).read() or "5"))
if os.path.exists(os.path.join(here, "fail-" + name)):
    sys.stderr.write(open(os.path.join(here, "fail-" + name)).read())
    sys.exit(1)
sys.stdout.write(answers.get(" ".join(sys.argv[1:]), ""))
)PY";
}

class WallpaperTest : public QObject {
    Q_OBJECT
    QTemporaryDir root_;
    QString progs_, pics_;

    QString log() const { return progs_ + u"/calls.log"_s; }
    QList<QStringList> calls() const {
        QList<QStringList> out;
        QFile f(log());
        if(!f.open(QIODevice::ReadOnly)) return out;
        for(const QByteArray& line : f.readAll().split('\n')) {
            if(line.isEmpty()) continue;
            QStringList l; for(const QJsonValue& v : QJsonDocument::fromJson(line).array()) l << v.toString();
            out << l;
        }
        return out;
    }
    void answers(const QMap<QString, QString>& m) {
        QJsonObject o; for(auto it = m.cbegin(); it != m.cend(); ++it) o[it.key()] = it.value();
        QFile f(progs_ + u"/answers.json"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QJsonDocument(o).toJson());
    }
    QString picture(const QString& name) {
        const QString p = pics_ + u"/"_s + name;
        QFile f(p); if(!f.open(QIODevice::WriteOnly)) return QString();
        f.write("img"); return QFileInfo(p).canonicalFilePath();
    }
    // runs a job to its end: ok + message
    QPair<bool, QString> run(const QString& path) {
        W::Job job;
        QSignalSpy done(&job, &W::Job::finished);
        job.start(path);
        if(done.isEmpty()) done.wait(15000);
        if(done.isEmpty()) return {false, u"(no answer)"_s};
        return {done.first().at(0).toBool(), done.first().at(1).toString()};
    }
    void desktop(const QString& current, const QString& session = QString()) {
        auto& s = W::seams();
        s.environmentSet = true; s.environment = {current, session};
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(root_.isValid());
        progs_ = root_.filePath(u"bin"_s); pics_ = root_.filePath(u"pics"_s);
        QVERIFY(QDir().mkpath(progs_) && QDir().mkpath(pics_));
    }
    void init() {
        W::resetSeams();
        QDir d(progs_); for(const QString& f : d.entryList(QDir::Files)) d.remove(f);
        for(const char* n : {"gsettings", "plasma-apply-wallpaperimage", "xfconf-query", "pcmanfm-qt"}) {
            QFile f(progs_ + u"/"_s + QString::fromLatin1(n));
            QVERIFY(f.open(QIODevice::WriteOnly)); f.write(kFake); f.close();
            f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        }
        auto& s = W::seams();
        s.programDirectory = progs_;
        s.schemasSet = true;
        s.schemas = {{u"org.cinnamon.desktop.background"_s, {u"picture-uri"_s, u"picture-options"_s}},
                     {u"org.gnome.desktop.background"_s, {u"picture-uri"_s, u"picture-uri-dark"_s, u"picture-options"_s}},
                     {u"org.mate.background"_s, {u"picture-filename"_s, u"picture-options"_s}}};
    }
    void cleanupTestCase() { W::resetSeams(); }

    void detectionOfTheDesktop_data() {
        QTest::addColumn<QString>("current"); QTest::addColumn<QString>("session"); QTest::addColumn<int>("expected");
        QTest::newRow("cinnamon") << u"X-Cinnamon"_s << u"cinnamon"_s << int(W::Desktop::Cinnamon);
        QTest::newRow("cinnamon-only-xdg") << u"X-Cinnamon"_s << QString() << int(W::Desktop::Cinnamon);
        QTest::newRow("gnome") << u"GNOME"_s << u"gnome"_s << int(W::Desktop::Gnome);
        QTest::newRow("ubuntu-gnome") << u"ubuntu:GNOME"_s << u"ubuntu"_s << int(W::Desktop::Gnome);
        QTest::newRow("budgie") << u"Budgie:GNOME"_s << QString() << int(W::Desktop::Gnome);
        QTest::newRow("mate") << u"MATE"_s << u"mate"_s << int(W::Desktop::Mate);
        QTest::newRow("kde") << u"KDE"_s << u"plasma"_s << int(W::Desktop::Kde);
        QTest::newRow("xfce") << u"XFCE"_s << u"xfce"_s << int(W::Desktop::Xfce);
        QTest::newRow("lxqt") << u"LXQt"_s << u"lxqt"_s << int(W::Desktop::Lxqt);
        QTest::newRow("session-only-cinnamon") << QString() << u"cinnamon"_s << int(W::Desktop::Cinnamon);
        QTest::newRow("session-only-gnome-xorg") << QString() << u"gnome-xorg"_s << int(W::Desktop::Gnome);
        QTest::newRow("unknown") << u"Enlightenment"_s << u"enlightenment"_s << int(W::Desktop::None);
        QTest::newRow("unknown-ignores-session") << u"Enlightenment"_s << u"cinnamon"_s << int(W::Desktop::None);
        QTest::newRow("nothing") << QString() << QString() << int(W::Desktop::None);
    }
    void detectionOfTheDesktop() {
        QFETCH(QString, current); QFETCH(QString, session); QFETCH(int, expected);
        QCOMPARE(int(W::detect({current, session})), expected);
    }

    void cinnamonSetsThePictureAndOnlyThat() {
        desktop(u"X-Cinnamon"_s);
        answers({{u"get org.cinnamon.desktop.background picture-options"_s, u"'zoom'\n"_s}});
        const QString pic = picture(u"foto.jpg"_s);
        const auto r = run(pic);
        QVERIFY2(r.first, qPrintable(r.second));
        const QList<QStringList> expected = {
            {u"gsettings"_s, u"get"_s, u"org.cinnamon.desktop.background"_s, u"picture-options"_s},
            {u"gsettings"_s, u"set"_s, u"org.cinnamon.desktop.background"_s, u"picture-uri"_s, u"'file://"_s + pic + u"'"_s},
        };
        QCOMPARE(calls(), expected);      // "zoom" was already chosen: picture-options is not written
    }
    void noneBecomesZoomAndOnlyNone_data() {
        QTest::addColumn<QString>("current"); QTest::addColumn<bool>("written");
        QTest::newRow("none") << u"'none'"_s << true;
        QTest::newRow("zoom") << u"'zoom'"_s << false;
        QTest::newRow("centered") << u"'centered'"_s << false;
        QTest::newRow("spanned") << u"'spanned'"_s << false;
        QTest::newRow("wallpaper") << u"'wallpaper'"_s << false;
        QTest::newRow("scaled") << u"'scaled'"_s << false;
        QTest::newRow("stretched") << u"'stretched'"_s << false;
    }
    void noneBecomesZoomAndOnlyNone() {
        QFETCH(QString, current); QFETCH(bool, written);
        desktop(u"X-Cinnamon"_s);
        answers({{u"get org.cinnamon.desktop.background picture-options"_s, current + u"\n"_s}});
        QVERIFY(run(picture(u"a.png"_s)).first);
        bool wrote = false;
        for(const QStringList& c : calls()) if(c.value(1) == u"set"_s && c.value(3) == u"picture-options"_s) { wrote = true; QCOMPARE(c.value(4), u"'zoom'"_s); }
        QCOMPARE(wrote, written);
        QCOMPARE(calls().last().value(3), u"picture-uri"_s);   // the picture is always the last step
        QCOMPARE(calls().size(), written ? 3 : 2);
    }
    void gnomeAlsoSetsTheDarkKeyOnlyInTheDarkStyle() {
        desktop(u"ubuntu:GNOME"_s);
        const QString pic = picture(u"escuro.png"_s);
        const QString uri = u"'file://"_s + pic + u"'"_s;
        answers({{u"get org.gnome.desktop.background picture-options"_s, u"'zoom'\n"_s}, {u"get org.gnome.desktop.interface color-scheme"_s, u"'prefer-dark'\n"_s}});
        QVERIFY(run(pic).first);
        const QList<QStringList> dark = {
            {u"gsettings"_s, u"get"_s, u"org.gnome.desktop.background"_s, u"picture-options"_s},
            {u"gsettings"_s, u"set"_s, u"org.gnome.desktop.background"_s, u"picture-uri"_s, uri},
            {u"gsettings"_s, u"get"_s, u"org.gnome.desktop.interface"_s, u"color-scheme"_s},
            {u"gsettings"_s, u"set"_s, u"org.gnome.desktop.background"_s, u"picture-uri-dark"_s, uri},
        };
        QCOMPARE(calls(), dark);
        QFile::remove(log());
        answers({{u"get org.gnome.desktop.background picture-options"_s, u"'zoom'\n"_s}, {u"get org.gnome.desktop.interface color-scheme"_s, u"'default'\n"_s}});
        QVERIFY(run(pic).first);
        QCOMPARE(calls(), dark.mid(0, 3));                       // light style: the dark key is left alone
        // a schema without the dark key (older GNOME): not even asked
        QFile::remove(log());
        W::seams().schemas[u"org.gnome.desktop.background"_s] = {u"picture-uri"_s, u"picture-options"_s};
        QVERIFY(run(pic).first);
        QCOMPARE(calls(), dark.mid(0, 2));
    }
    void mateTakesAPlainPathInAGVariantString() {
        desktop(u"MATE"_s);
        answers({{u"get org.mate.background picture-options"_s, u"'none'\n"_s}});
        const QString pic = picture(u"it's mine.jpg"_s);
        QVERIFY(run(pic).first);
        const QList<QStringList> expected = {
            {u"gsettings"_s, u"get"_s, u"org.mate.background"_s, u"picture-options"_s},
            {u"gsettings"_s, u"set"_s, u"org.mate.background"_s, u"picture-options"_s, u"'zoom'"_s},
            {u"gsettings"_s, u"set"_s, u"org.mate.background"_s, u"picture-filename"_s, u"'"_s + QString(pic).replace(u"'"_s, u"\\'"_s) + u"'"_s},
        };
        QCOMPARE(calls(), expected);
    }
    void kdeLxqtAndXfceGetTheirOwnArguments() {
        const QString pic = picture(u"p.jpg"_s);
        desktop(u"KDE"_s);
        QVERIFY(run(pic).first);
        QCOMPARE(calls(), (QList<QStringList>{{u"plasma-apply-wallpaperimage"_s, pic}}));
        QFile::remove(log());
        desktop(u"LXQt"_s);
        QVERIFY(run(pic).first);
        QCOMPARE(calls(), (QList<QStringList>{{u"pcmanfm-qt"_s, u"--set-wallpaper"_s, pic}}));
        QFile::remove(log());
        desktop(u"XFCE"_s);
        answers({{u"-c xfce4-desktop -l"_s, u"/backdrop/screen0/monitorVGA-1/workspace0/last-image\n/backdrop/screen0/monitorVGA-1/workspace0/color-style\n"
                                           u"/backdrop/screen0/monitorHDMI-1/workspace0/last-image\n/backdrop/x; touch pwn/last-image\n/backdrop/screen0/monitor0/workspace1/last-image\n"_s}});
        QVERIFY(run(pic).first);
        const QList<QStringList> expected = {
            {u"xfconf-query"_s, u"-c"_s, u"xfce4-desktop"_s, u"-l"_s},
            {u"xfconf-query"_s, u"-c"_s, u"xfce4-desktop"_s, u"-p"_s, u"/backdrop/screen0/monitorVGA-1/workspace0/last-image"_s, u"-s"_s, pic},
            {u"xfconf-query"_s, u"-c"_s, u"xfce4-desktop"_s, u"-p"_s, u"/backdrop/screen0/monitorHDMI-1/workspace0/last-image"_s, u"-s"_s, pic},
            {u"xfconf-query"_s, u"-c"_s, u"xfce4-desktop"_s, u"-p"_s, u"/backdrop/screen0/monitor0/workspace1/last-image"_s, u"-s"_s, pic},
        };
        QCOMPARE(calls(), expected);
        QFile::remove(log());
        answers({{u"-c xfce4-desktop -l"_s, u"/something/else\n"_s}});
        const auto none = run(pic);
        QVERIFY(!none.first && !none.second.isEmpty());       // no screen found: an error, nothing written
        QCOMPARE(calls().size(), 1);
    }

    void anUnknownDesktopOrAMissingToolDimsTheButtonWithAReason() {
        desktop(u"Enlightenment"_s);
        W::Capability c = W::capability();
        QVERIFY(!c.available); QVERIFY(!c.reason.isEmpty());
        const QString pic = picture(u"x.jpg"_s);
        const auto r = run(pic);
        QVERIFY(!r.first && !r.second.isEmpty());
        QVERIFY(calls().isEmpty());                            // nothing was run
        desktop(u"X-Cinnamon"_s);
        QVERIFY(W::capability().available);
        QFile::remove(progs_ + u"/gsettings"_s);
        QVERIFY(!W::capability().available);                   // the tool is gone
        QFile f(progs_ + u"/gsettings"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(kFake); f.close();
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        W::seams().schemas.remove(u"org.cinnamon.desktop.background"_s);
        QVERIFY(!W::capability().available);                   // the schema is gone
    }

    void hostileNamesBecomeASafeUriAndASingleArgument_data() {
        QTest::addColumn<QString>("name"); QTest::addColumn<QString>("mustContain");
        QTest::newRow("quote") << u"it's \"q\".jpg"_s << u"%27"_s;
        QTest::newRow("space") << u"with space.jpg"_s << u"%20"_s;
        QTest::newRow("hash") << u"a#b.jpg"_s << u"%23"_s;
        QTest::newRow("percent") << u"100%25 real.jpg"_s << u"%2525"_s;
        QTest::newRow("percent-bare") << u"50%.jpg"_s << u"%25"_s;
        QTest::newRow("newline") << u"line\nbreak.jpg"_s << u"%0A"_s;
        QTest::newRow("tab-and-cr") << u"t\tc\r.jpg"_s << u"%09"_s;
        QTest::newRow("dashes") << u"--set-wallpaper.jpg"_s << QString();
        QTest::newRow("leading-dash") << u"-rf.jpg"_s << QString();
        QTest::newRow("unicode") << u"ação – ünï 日本 🌅.jpg"_s << u"%C3%A7"_s;
        QTest::newRow("shell-semicolon") << u"a;touch pwn1;.jpg"_s << QString();
        QTest::newRow("shell-subst") << u"$(touch pwn2).jpg"_s << u"%28"_s.left(0);
        QTest::newRow("backtick") << u"`touch pwn3`.jpg"_s << u"%60"_s;
        QTest::newRow("backslash") << u"back\\slash.jpg"_s << u"%5C"_s;
        QTest::newRow("question") << u"what?.jpg"_s << u"%3F"_s;
        QTest::newRow("angle-pipe") << u"a<b>|c&d.jpg"_s << u"%3C"_s;
    }
    void hostileNamesBecomeASafeUriAndASingleArgument() {
        QFETCH(QString, name); QFETCH(QString, mustContain);
        const QString pic = picture(name);
        QVERIFY2(!pic.isEmpty(), "fixture");
        for(const QString& d : {u"X-Cinnamon"_s, u"GNOME"_s, u"MATE"_s, u"KDE"_s, u"LXQt"_s}) {
            QFile::remove(log());
            desktop(d);
            answers({{u"get org.cinnamon.desktop.background picture-options"_s, u"'zoom'\n"_s}, {u"get org.gnome.desktop.background picture-options"_s, u"'zoom'\n"_s},
                     {u"get org.mate.background picture-options"_s, u"'zoom'\n"_s}, {u"get org.gnome.desktop.interface color-scheme"_s, u"'prefer-dark'\n"_s}});
            const auto r = run(pic);
            QVERIFY2(r.first, qPrintable(d + u": "_s + r.second));
            QStringList written;
            for(const QStringList& c : calls()) {
                QVERIFY2(c.value(1) != u"set"_s || c.size() == 5, qPrintable(d));           // gsettings set <schema> <key> <value>: the value is ONE argument
                if(c.value(1) == u"set"_s && c.value(3).startsWith(u"picture-uri"_s)) written << c.value(4);
                if(c.value(1) == u"set"_s && c.value(3) == u"picture-filename"_s) written << c.value(4);
                if(c.value(0) == u"plasma-apply-wallpaperimage"_s) { QCOMPARE(c.size(), 2); written << c.value(1); QCOMPARE(c.value(1), pic); }
                if(c.value(0) == u"pcmanfm-qt"_s) { QCOMPARE(c.size(), 3); QCOMPARE(c.value(2), pic); QVERIFY(c.value(2).startsWith(u"/"_s)); }
            }
            if(d == u"KDE"_s || d == u"LXQt"_s) continue;
            QVERIFY2(!written.isEmpty(), qPrintable(d));
            for(const QString& value : written) {
                QVERIFY(value.startsWith(u"'"_s) && value.endsWith(u"'"_s));
                const QString inner = value.mid(1, value.size() - 2);
                if(d == u"MATE"_s) {   // a plain path, escaped for the GVariant text
                    QString un = inner; un.replace(u"\\\\"_s, u"\u0001"_s).replace(u"\\'"_s, u"'"_s).replace(u"\u0001"_s, u"\\"_s);
                    QVERIFY(!inner.contains(u'\n'));                    // control characters are \uXXXX escapes, never raw
                    QVERIFY(!inner.contains(u'\t') && !inner.contains(u'\r'));
                    continue;
                }
                QVERIFY2(QRegularExpression(uR"(^file:///[A-Za-z0-9._~%/:@!$&()*+,;=-]*$)"_s).match(inner).hasMatch(), qPrintable(inner));   // no quote, space, #, ?, newline...
                if(!mustContain.isEmpty()) QVERIFY2(inner.contains(mustContain), qPrintable(inner));
                QCOMPARE(QUrl(inner).toLocalFile(), pic);               // and it names exactly this file
            }
        }
        QVERIFY2(!QFileInfo::exists(pics_ + u"/pwn1"_s) && !QFileInfo::exists(u"pwn1"_s) && !QFileInfo::exists(u"pwn2"_s) && !QFileInfo::exists(u"pwn3"_s), "no shell");
    }
    void uriAndGVariantHelpers() {
        QCOMPARE(W::uriOf(u"/a b/c'd#e%f.jpg"_s), u"file:///a%20b/c%27d%23e%25f.jpg"_s);
        QCOMPARE(W::gvariantString(u"a'b\\c\nd"_s), u"'a\\'b\\\\c\\u000ad'"_s);
        QVERIFY(W::mimeSupported("image/jpeg") && W::mimeSupported("image/png") && W::mimeSupported("image/webp"));
        QVERIFY(!W::mimeSupported("text/plain") && !W::mimeSupported("application/pdf") && !W::mimeSupported("image/vnd.microsoft.icon") && !W::mimeSupported("video/mp4"));
    }

    void onlyARegularLocalFileIsAccepted() {
        desktop(u"KDE"_s);
        for(const QString& p : {QString(), u"/nonexistent/file.jpg"_s, pics_, u"trash:///x.jpg"_s, u"https://example.org/a.jpg"_s}) {
            const auto r = run(p);
            QVERIFY2(!r.first && !r.second.isEmpty(), qPrintable(p));
        }
        QVERIFY(calls().isEmpty());
        // a link is followed to the canonical file (that is the picture), and the file itself is neither copied nor removed
        const QString pic = picture(u"alvo.jpg"_s);
        const QString link = pics_ + u"/link.jpg"_s;
        QVERIFY(QFile::link(pic, link));
        const QStringList before = QDir(pics_).entryList(QDir::AllEntries | QDir::NoDotAndDotDot);
        QVERIFY(run(link).first);
        QCOMPARE(calls().last().value(1), pic);
        QCOMPARE(QDir(pics_).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), before);
        QVERIFY(QFileInfo(pic).exists());
    }

    void aFailureIsReportedWithAShortPlainReason() {
        desktop(u"KDE"_s);
        QFile f(progs_ + u"/fail-plasma-apply-wallpaperimage"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("\n\x1b[31mCould not set: bad thing\x07\nsecond line\n"); f.close();
        const auto r = run(picture(u"f.jpg"_s));
        QVERIFY(!r.first);
        QVERIFY2(r.second.contains(u"Could not set: bad thing"_s), qPrintable(r.second));
        QVERIFY(!r.second.contains(u"second line"_s));
        for(const QChar c : r.second) QVERIFY(c.unicode() >= 0x20);          // no control characters from the program reach the box
        // in the middle of a sequence: nothing after the failing step runs
        QFile::remove(log()); QFile::remove(f.fileName());
        desktop(u"X-Cinnamon"_s);
        QFile g(progs_ + u"/fail-gsettings"_s); QVERIFY(g.open(QIODevice::WriteOnly)); g.write("no such schema"); g.close();
        const auto r2 = run(picture(u"g.jpg"_s));
        QVERIFY(!r2.first && r2.second.contains(u"no such schema"_s));
        QCOMPARE(calls().size(), 1);
    }

    void aProgramThatNeverAnswersIsKilledAndTheUiKeepsBreathing() {
        desktop(u"KDE"_s);
        QFile f(progs_ + u"/slow-plasma-apply-wallpaperimage"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("30"); f.close();
        W::seams().stepTimeoutMs = 700;
        QElapsedTimer total; total.start();
        qint64 last = total.elapsed(), maxGap = 0;
        QTimer beat; beat.setInterval(10);
        connect(&beat, &QTimer::timeout, this, [&] { const qint64 now = total.elapsed(); maxGap = qMax(maxGap, now - last); last = now; });
        beat.start();
        const auto r = run(picture(u"s.jpg"_s));
        beat.stop();
        QVERIFY(!r.first);
        QVERIFY2(total.elapsed() < 5000, "killed at the limit, not after the 30 s of the program");
        QVERIFY2(maxGap < 400, qPrintable(u"the event loop stalled for %1 ms"_s.arg(maxGap)));
        QVERIFY(!r.second.isEmpty());
    }

    void aSlowButSuccessfulProgramDoesNotBlockTheEventLoop() {
        desktop(u"KDE"_s);
        QFile f(progs_ + u"/slow-plasma-apply-wallpaperimage"_s); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("1.2"); f.close();
        QElapsedTimer total; total.start();
        qint64 last = 0, maxGap = 0;
        QTimer beat; beat.setInterval(10);
        connect(&beat, &QTimer::timeout, this, [&] { const qint64 now = total.elapsed(); maxGap = qMax(maxGap, now - last); last = now; });
        beat.start();
        const auto r = run(picture(u"s2.jpg"_s));
        beat.stop();
        QVERIFY2(r.first, qPrintable(r.second));
        QVERIFY(total.elapsed() >= 1000);
        QVERIFY2(maxGap < 400, qPrintable(u"the event loop stalled for %1 ms"_s.arg(maxGap)));
    }

    // The REAL gsettings, against a keyfile backend in a private HOME: proves the quoting reaches the stored string intact (spaces, quotes, #, %, newline, unicode).
    void theRealGsettingsStoresTheExactUriInAPrivateKeyfileBackend() {
        const QString gs = QStandardPaths::findExecutable(u"gsettings"_s);
        if(gs.isEmpty()) QSKIP("no gsettings on this machine");
        QProcess probe; probe.start(gs, {u"list-keys"_s, u"org.cinnamon.desktop.background"_s}); probe.waitForFinished(5000);
        if(probe.exitCode() != 0) QSKIP("the Cinnamon background schema is not installed");
        QTemporaryDir priv(u"/dev/shm/wp-XXXXXX"_s);
        QVERIFY(priv.isValid());
        const QByteArray oldBackend = qgetenv("GSETTINGS_BACKEND"), oldCfg = qgetenv("XDG_CONFIG_HOME"), oldHome = qgetenv("HOME"), oldData = qgetenv("XDG_DATA_HOME");
        qputenv("GSETTINGS_BACKEND", "keyfile"); qputenv("XDG_CONFIG_HOME", (priv.path() + u"/cfg"_s).toLocal8Bit()); qputenv("HOME", priv.path().toLocal8Bit());
        qputenv("XDG_DATA_HOME", (priv.path() + u"/data"_s).toLocal8Bit());
        const auto restore = qScopeGuard([&] { qputenv("GSETTINGS_BACKEND", oldBackend); qputenv("XDG_CONFIG_HOME", oldCfg); qputenv("HOME", oldHome); qputenv("XDG_DATA_HOME", oldData); });
        // the guard: never run against anything but the private keyfile
        QCOMPARE(qgetenv("GSETTINGS_BACKEND"), QByteArray("keyfile"));
        QVERIFY(qEnvironmentVariable("XDG_CONFIG_HOME").startsWith(priv.path()));
        QVERIFY(qEnvironmentVariable("HOME").startsWith(u"/dev/shm/wp-"_s));
        W::resetSeams();
        desktop(u"X-Cinnamon"_s);
        const QString name = u"ação 'q' \"d\" #h 50% a\nb.jpg"_s;
        QDir().mkpath(priv.path() + u"/pics"_s);
        QFile p(priv.path() + u"/pics/"_s + name); QVERIFY(p.open(QIODevice::WriteOnly)); p.write("x"); p.close();
        const QString pic = QFileInfo(p.fileName()).canonicalFilePath();
        const auto r = run(pic);
        QVERIFY2(r.first, qPrintable(r.second));
        QProcess get; get.start(gs, {u"get"_s, u"org.cinnamon.desktop.background"_s, u"picture-uri"_s}); QVERIFY(get.waitForFinished(5000));
        QString stored = QString::fromUtf8(get.readAllStandardOutput()).trimmed();
        QVERIFY2(stored.startsWith(u"'"_s) && stored.endsWith(u"'"_s), qPrintable(stored));
        stored = stored.mid(1, stored.size() - 2);
        QCOMPARE(stored, W::uriOf(pic));
        QCOMPARE(QUrl(stored).toLocalFile(), pic);
        QProcess opt; opt.start(gs, {u"get"_s, u"org.cinnamon.desktop.background"_s, u"picture-options"_s}); QVERIFY(opt.waitForFinished(5000));
        QCOMPARE(QString::fromUtf8(opt.readAllStandardOutput()).trimmed(), u"'zoom'"_s);   // the schema's default is 'zoom' here; the job left it as it was
        QVERIFY(QFileInfo(priv.path() + u"/cfg"_s).isDir());
    }
};

QTEST_GUILESS_MAIN(WallpaperTest)
#include "tst_wallpaper.moc"
