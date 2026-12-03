// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// Wave 39 / lot B, finding #5: installedCodes() opened all ~56 pcmanfm-qt_*.qm to learn whether one language is installed. The start-up (and
// `--file-dialog`) now asks hasCatalogue() for the language in use only. The list of languages must be the old one (reference = the old algorithm,
// kept here), also with missing / zero-byte / corrupt / truncated / broken-link / folder-named catalogues; and a child process runs the real
// Application::init() in a relocated prefix with an inotify watch on the catalogue folder and lists the .qm files that were opened.
#include <QCollator>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTranslator>
#include <QtTest>

#include <fcntl.h>
#include <sys/inotify.h>
#include <unistd.h>

#include "application.h"
#include "explorerlanguage.h"

using namespace Qt::StringLiterals;
using namespace PCManFM;

namespace {
QString appQm() { return QStringLiteral(APP_QM_DIR); }

// ---- the reference: installedCodes() exactly as it was before w39 (opens every file) ------------------------------------------------------------
QStringList oldInstalledCodes(const QStringList& dirs) {
    QStringList codes;
    codes << ExplorerLanguage::englishCode();
    for(const QString& dir : dirs) {
        const QStringList files = QDir(dir).entryList(QStringList{QStringLiteral("pcmanfm-qt_*.qm")}, QDir::Files);
        for(const QString& f : files) {
            const QString code = f.mid(11, f.size() - 11 - 3);
            if(code.isEmpty() || codes.contains(code)) continue;
            QTranslator probe;
            if(!probe.load(QDir(dir).filePath(f)) || probe.isEmpty()) continue;
            codes << code;
        }
    }
    std::sort(codes.begin(), codes.end());
    return codes;
}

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
void say(const char* key, const QString& value) { QTextStream(stdout) << key << '=' << value << '\n'; }

// `--startup-child`: the real Application::init() of a relocated prefix; reports which pcmanfm-qt_*.qm were opened while it ran.
int startupChild(int argc, char** argv) {
    PCManFM::Application app(argc, argv);
    const QString share = QDir::cleanPath(QCoreApplication::applicationDirPath() + u"/../share/explorerqt/translations"_s);
    const int fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    if(fd >= 0) inotify_add_watch(fd, QFile::encodeName(share).constData(), IN_OPEN);
    const int before = ExplorerLanguage::catalogueProbesForTests();
    app.init();
    QStringList names;
    drain(fd, &names);
    names.removeAll(QString());   // the folder itself listed (QDir) is not a file opened
    QStringList qm;
    for(const QString& n : names) if(n.startsWith(u"pcmanfm-qt_"_s) && !qm.contains(n)) qm << n;
    qm.sort();
    say("inotify", fd >= 0 ? u"ok"_s : u"none"_s);
    say("opened", qm.join(u',').remove(u"pcmanfm-qt_"_s).remove(u".qm"_s));
    say("opens", QString::number(names.size()));
    say("probes", QString::number(ExplorerLanguage::catalogueProbesForTests() - before));
    say("choice", app.languageChoice());
    fflush(stdout);
    return 0;
}
}  // namespace

class TstBoot : public QObject {
    Q_OBJECT

    QTemporaryDir work_{QDir::tempPath() + u"/w39l-XXXXXX"_s};
    QString prefixExe_;
    QString share_;

    static bool put(const QString& path, const QByteArray& bytes) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(bytes) == bytes.size();
    }
    // ---- the language fixtures ------------------------------------------------------------------------------------------------------------------
    QStringList realDirs() const { return {appQm()}; }
    // a folder of real catalogues plus every kind of bad file
    QString doctoredDir(const QString& name) {
        const QString dir = work_.filePath(name);
        QDir().mkpath(dir);
        for(const char* code : {"de", "pt_BR", "ja", "en", "arn", "fr"}) {
            const QString src = appQm() + u"/pcmanfm-qt_"_s + QLatin1String(code) + u".qm"_s;
            if(QFileInfo::exists(src)) QFile::copy(src, dir + u"/pcmanfm-qt_"_s + QLatin1String(code) + u".qm"_s);
        }
        put(dir + u"/pcmanfm-qt_zz.qm"_s, QByteArray());                                          // zero bytes
        put(dir + u"/pcmanfm-qt_yy.qm"_s, QByteArray("not a catalogue at all, just text\n"));      // corrupt
        QFile de(dir + u"/pcmanfm-qt_de.qm"_s);
        if(de.open(QIODevice::ReadOnly)) put(dir + u"/pcmanfm-qt_xx.qm"_s, de.read(40));            // truncated copy of a real one
        QDir().mkpath(dir + u"/pcmanfm-qt_dd.qm"_s);                                              // a folder with the name of a catalogue
        symlink("/nonexistent/pcmanfm-qt_none.qm", QFile::encodeName(dir + u"/pcmanfm-qt_bb.qm"_s).constData());   // broken link
        symlink("pcmanfm-qt_pt_BR.qm", QFile::encodeName(dir + u"/pcmanfm-qt_ln.qm"_s).constData());               // link to a good one
        put(dir + u"/pcmanfm-qt_.qm"_s, QByteArray("x"));                                         // no code
        put(dir + u"/pcmanfm-qt_ro.txt"_s, QByteArray("x"));                                      // not a .qm
        return dir;
    }

private Q_SLOTS:
    void initTestCase() {
        QVERIFY(work_.isValid());
        // the relocated prefix of the start-up child: bin/ (a copy of this binary) + share/explorerqt/translations with the real catalogues
        const QString prefix = work_.filePath(u"prefix"_s);
        share_ = prefix + u"/share/explorerqt/translations"_s;
        QVERIFY(QDir().mkpath(share_));
        QVERIFY(QDir().mkpath(prefix + u"/bin"_s));
        const QStringList qms = QDir(appQm()).entryList({u"pcmanfm-qt_*.qm"_s}, QDir::Files);
        QVERIFY2(qms.size() >= 50, qPrintable(u"only %1 catalogues in %2"_s.arg(qms.size()).arg(appQm())));
        for(const QString& f : qms) QVERIFY(QFile::copy(appQm() + u'/' + f, share_ + u'/' + f));
        prefixExe_ = prefix + u"/bin/tst_boot_lang"_s;
        QVERIFY(QFile::copy(QCoreApplication::applicationFilePath(), prefixExe_));
        QFile::setPermissions(prefixExe_, QFile::permissions(QCoreApplication::applicationFilePath()));
    }

    // ================= finding #5: the catalogues =============================================================================================
    void theListOfInstalledLanguagesIsTheOldOneForTheRealCatalogues() {
        const QStringList now = ExplorerLanguage::installedCodes(realDirs());
        const QStringList then = oldInstalledCodes(realDirs());
        QCOMPARE(now, then);
        QVERIFY2(now.size() >= 50, qPrintable(now.join(u' ')));
        QVERIFY(now.contains(u"en"_s) && now.contains(u"pt_BR"_s) && now.contains(u"de"_s));
        // the combo of the Preferences page: the same codes in the same order with the same names
        const QList<ExplorerLanguage::Choice> choices = ExplorerLanguage::installedChoices(realDirs());
        QList<ExplorerLanguage::Choice> reference;
        for(const QString& code : then) if(code != u"en"_s) reference.push_back({code, ExplorerLanguage::nativeName(code)});
        QCollator collator{QLocale(u"en"_s)};
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(reference.begin(), reference.end(), [&](const ExplorerLanguage::Choice& a, const ExplorerLanguage::Choice& b) {
            const int c = collator.compare(a.name, b.name);
            return c != 0 ? c < 0 : a.code < b.code;
        });
        reference.prepend({u"en"_s, ExplorerLanguage::nativeName(u"en"_s)});
        QCOMPARE(choices.size(), reference.size());
        for(int i = 0; i < choices.size(); ++i) {
            QCOMPARE(choices.at(i).code, reference.at(i).code);
            QCOMPARE(choices.at(i).name, reference.at(i).name);
        }
        QCOMPARE(choices.first().code, u"en"_s);
    }
    void hasCatalogueAnswersLikeTheListForEveryCodeAndFolder() {
        const QString doctored = doctoredDir(u"doctored"_s);
        const QString second = work_.filePath(u"second"_s);   // a good "de" behind a corrupt one, and a folder that does not exist
        QDir().mkpath(second);
        QFile::copy(appQm() + u"/pcmanfm-qt_de.qm"_s, second + u"/pcmanfm-qt_de.qm"_s);
        QFile::copy(appQm() + u"/pcmanfm-qt_yy.qm"_s, second + u"/pcmanfm-qt_yy.qm"_s);
        QFile::remove(doctored + u"/pcmanfm-qt_de.qm"_s);
        put(doctored + u"/pcmanfm-qt_de.qm"_s, QByteArray("corrupt first\n"));
        const QList<QStringList> configs{realDirs(), {doctored}, {doctored, second}, {second, doctored}, {work_.filePath(u"missing"_s)}, {}, {doctored, work_.filePath(u"missing"_s), appQm()}};
        QStringList codes{u"en"_s, u"de"_s, u"pt_BR"_s, u"pt"_s, u"ja"_s, u"fr"_s, u"arn"_s, u"zz"_s, u"yy"_s, u"xx"_s, u"dd"_s, u"bb"_s, u"ln"_s, QString(), u"ro"_s, u"de_DE"_s,
                          u"none"_s, u"system"_s, u"*"_s, u"../x"_s, u"C"_s, u"EN"_s, u"pt_br"_s};
        codes += ExplorerLanguage::installedCodes(realDirs());
        for(const QStringList& dirs : configs) {
            const QStringList list = ExplorerLanguage::installedCodes(dirs);
            QCOMPARE(list, oldInstalledCodes(dirs));
            for(const QString& code : codes) {
                QVERIFY2(ExplorerLanguage::hasCatalogue(dirs, code) == list.contains(code),
                         qPrintable(u"code '%1' in %2 -> %3 but the list says %4"_s.arg(code, dirs.join(u'|')).arg(ExplorerLanguage::hasCatalogue(dirs, code)).arg(list.contains(code))));
            }
        }
        // what the bad files do: nothing hangs, the language just is not offered; "ln" (a link to a good file) and the second folder's "de" are
        const QStringList list = ExplorerLanguage::installedCodes({doctored, second});
        for(const QString& bad : {u"zz"_s, u"yy"_s, u"xx"_s, u"dd"_s, u"bb"_s}) QVERIFY2(!list.contains(bad), qPrintable(bad));
        QVERIFY(list.contains(u"ln"_s));
        QVERIFY(list.contains(u"de"_s));                                               // the corrupt "de" of the first folder is skipped, the good one of the second counts
        QVERIFY(!ExplorerLanguage::installedCodes({doctored}).contains(u"de"_s));
        QVERIFY(!ExplorerLanguage::hasCatalogue({doctored}, u"de"_s));
        QVERIFY(ExplorerLanguage::hasCatalogue({doctored, second}, u"de"_s));
        QVERIFY(!ExplorerLanguage::hasCatalogue(realDirs(), u"arn"_s));                // the empty catalogue is not a language
    }
    void askingForOneLanguageOpensOnlyItsFile() {
        const int base = ExplorerLanguage::catalogueProbesForTests();
        QVERIFY(ExplorerLanguage::hasCatalogue(realDirs(), u"en"_s));
        QCOMPARE(ExplorerLanguage::catalogueProbesForTests(), base);                    // English needs no file
        QVERIFY(!ExplorerLanguage::hasCatalogue(realDirs(), u"zz"_s));
        QVERIFY(!ExplorerLanguage::hasCatalogue(realDirs(), QString()));
        QVERIFY(!ExplorerLanguage::hasCatalogue(realDirs(), u"de_ZZ"_s));
        QCOMPARE(ExplorerLanguage::catalogueProbesForTests(), base);                    // no such file: nothing opened
        QVERIFY(ExplorerLanguage::hasCatalogue(realDirs(), u"pt_BR"_s));
        QCOMPARE(ExplorerLanguage::catalogueProbesForTests(), base + 1);                // one file for one question
        (void)ExplorerLanguage::installedCodes(realDirs());                              // the Preferences page still looks at every file (on demand)
        QVERIFY2(ExplorerLanguage::catalogueProbesForTests() >= base + 1 + 50, qPrintable(QString::number(ExplorerLanguage::catalogueProbesForTests() - base)));
    }

    void theStartUpOpensOnlyTheCataloguesOfTheLanguageInUse_data() {
        QTest::addColumn<QString>("lang");      // EXPLORERQT_LANG ("" = unset: English)
        QTest::addColumn<QString>("lcAll");
        QTest::addColumn<QString>("opened");    // the pcmanfm-qt_<code>.qm that were opened, sorted, comma separated
        QTest::newRow("English (the default)") << QString() << u"pt_BR.UTF-8"_s << u"en"_s;
        QTest::newRow("German") << u"de"_s << u"pt_BR.UTF-8"_s << u"de,en"_s;                    // its own + the English base
        QTest::newRow("Brazilian Portuguese") << u"pt_BR"_s << u"C.UTF-8"_s << u"pt_BR"_s;       // the source language: no English base
        QTest::newRow("desktop language") << u"system"_s << u"ja_JP.UTF-8"_s << u"en,ja"_s;      // nothing is asked about it
        QTest::newRow("saved language without a catalogue") << u"zz"_s << u"de_DE.UTF-8"_s << u"en"_s;
        QTest::newRow("a region with the language's catalogue") << u"de_DE"_s << u"C.UTF-8"_s << u"de,en"_s;
        QTest::newRow("catalogue nobody translated") << u"arn"_s << u"C.UTF-8"_s << u"arn,en"_s;   // probed (empty = not a language), then English
    }
    void theStartUpOpensOnlyTheCataloguesOfTheLanguageInUse() {
        QFETCH(QString, lang);
        QFETCH(QString, lcAll);
        QFETCH(QString, opened);
        QTemporaryDir home{work_.filePath(u"home-XXXXXX"_s)};
        QVERIFY(home.isValid());
        QProcess child;
        QProcessEnvironment e = QProcessEnvironment::systemEnvironment();
        for(const char* k : {"EXPLORERQT_LANG", "LANG", "LC_ALL", "LC_MESSAGES", "LANGUAGE"}) e.remove(QLatin1String(k));
        e.insert(u"HOME"_s, home.path());
        e.insert(u"XDG_CONFIG_HOME"_s, home.filePath(u".config"_s));
        e.insert(u"XDG_DATA_HOME"_s, home.filePath(u".local/share"_s));
        e.insert(u"XDG_CACHE_HOME"_s, home.filePath(u".cache"_s));
        e.insert(u"QT_QPA_PLATFORM"_s, u"offscreen"_s);
        e.insert(u"LC_ALL"_s, lcAll);
        if(!lang.isEmpty()) e.insert(u"EXPLORERQT_LANG"_s, lang);
        child.setProcessEnvironment(e);
        child.start(prefixExe_, {u"--startup-child"_s, u"--profile"_s, u"boottest"_s});
        QVERIFY2(child.waitForFinished(90000), "the start-up child timed out");
        const QString out = QString::fromUtf8(child.readAllStandardOutput());
        const QString err = QString::fromUtf8(child.readAllStandardError());
        QMap<QString, QString> v;
        for(const QString& l : out.split(u'\n', Qt::SkipEmptyParts)) v.insert(l.section(u'=', 0, 0), l.section(u'=', 1));
        QVERIFY2(child.exitCode() == 0 && v.contains(u"probes"_s), qPrintable(out + err));
        // at most the file of the language (and of its base language) is probed, never the ~56
        QVERIFY2(v.value(u"probes"_s).toInt() <= 2, qPrintable(u"probes: "_s + v.value(u"probes"_s)));
        if(v.value(u"inotify"_s) == u"ok"_s) {
            QCOMPARE(v.value(u"opened"_s), opened);
            QVERIFY2(v.value(u"opens"_s).toInt() <= 4, qPrintable(u"opens: "_s + v.value(u"opens"_s)));
        } else {
            qWarning("inotify is not available here (limit reached?): only the probe counter was checked");
        }
    }
};


int main(int argc, char** argv) {
    // child of the start-up test: the real Application in a relocated prefix; the parent passes HOME, XDG_* and the language
    if(argc >= 2 && qstrcmp(argv[1], "--startup-child") == 0) return startupChild(argc, argv);
    QCoreApplication app(argc, argv);
    TstBoot test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_boot_lang.moc"
