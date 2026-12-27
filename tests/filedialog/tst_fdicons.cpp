// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Grekto
// W31-icons: the Open / Save dialog follows the icon theme chosen in the main app, always (docs/fidelity/icon-themes.md):
//   * Windows  = Hayden where the user's verified download has the role, our redraw where it has not, Fluent only as the last resort;
//   * Fluent   = Fluent only (also with no / an invalid download).
// Two routes are proved with a SYNTHETIC Windows set (every .ico is a solid colour of the test's own making; no Windows icon anywhere): the dialog
// opened INSIDE the app ("Abrir com", the menu editor, the desktop entry dialog) and the real process `explorerqt --file-dialog ...` that the portal
// backend runs for OTHER applications, with a private HOME and a private settings.conf. The pixels of the dialog are looked at: the synthetic colour
// of a role's .ico must (not) appear in the nav pane, the address bar and the file list.
#include "application.h"
#include "explorerdialogskin.h"
#include "explorerfiledialog.h"
#include "explorericons.h"
#include "explorerwindowsicons.h"
#include "settings.h"
#include "synthetic_windows_set.h"
#include "fd_appicon_ref.h"
#include <libfm-qt6/core/folderconfig.h>
#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRandomGenerator>
#include <QScopeGuard>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>
#include <cstdio>
#include <functional>
#include <memory>

using namespace PCManFM;
using namespace Qt::StringLiterals;

static Application* g_app = nullptr;
static QString g_home;   // the private HOME of the test process AND of every child it starts

namespace {
// The roles of the Hayden table that the dialog shows at once (nav pane, address bar, list), and the one that is ours (no Hayden file: `home`).
const QStringList kHaydenInTheDialog = {u"folder"_s, u"documents"_s, u"downloads"_s, u"pictures"_s, u"music"_s, u"videos"_s, u"desktop"_s};

bool near(const QColor& a, const QColor& b, int tol) { return qAbs(a.red() - b.red()) <= tol && qAbs(a.green() - b.green()) <= tol && qAbs(a.blue() - b.blue()) <= tol; }
int countNear(const QImage& image, const QColor& c) {
    int n = 0;
    for(int y = 0; y < image.height(); ++y) for(int x = 0; x < image.width(); ++x) if(near(image.pixelColor(x, y), c, 8)) ++n;
    return n;
}
QColor colourOfRole(const QString& role) { return SyntheticWindows::colorFor(WindowsIcons::manifest().fileFor(role)); }

// What of the synthetic set is in the picture: one line per role, for the failure message.
QString report(const QImage& shot) {
    QStringList out;
    for(const QString& role : kHaydenInTheDialog) out << role + u"="_s + QString::number(countNear(shot, colourOfRole(role)));
    return out.join(u' ');
}
// The Save dialog's footer is taller, so its nav pane scrolls Videos and Desktop out of sight: it must show the first five.
bool hasEveryHaydenRole(const QImage& shot, bool save = false) {
    const int wanted = save ? 5 : int(kHaydenInTheDialog.size());
    for(int i = 0; i < wanted; ++i) if(countNear(shot, colourOfRole(kHaydenInTheDialog.at(i))) < 30) return false;
    return true;
}
// "Not drawn": a real Hayden icon paints hundreds of pixels of its colour (256 / 1024 measured); a few pixels of a Fluent glyph or of antialiased text can
// land within the tolerance of a synthetic colour by chance (16 px of "pictures" in one shard run), so absence means fewer than the 30 of presence.
bool hasNoSyntheticColour(const QImage& shot) {
    for(const QString& role : kHaydenInTheDialog) if(countNear(shot, colourOfRole(role)) >= 30) return false;
    return true;
}

// A digest of a tree (names, modes, sizes, mtimes): "nothing was written, created or deleted".
QString digest(const QString& root) {
    QCryptographicHash h(QCryptographicHash::Sha256);
    QDirIterator it(root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    QStringList lines;
    while(it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        lines << fi.filePath() + u"|"_s + QString::number(fi.size()) + u"|"_s + QString::number(fi.lastModified().toMSecsSinceEpoch()) + u"|"_s + QString::number(int(fi.permissions()));
    }
    lines.sort();
    h.addData(lines.join(u'\n').toUtf8());
    return QString::fromLatin1(h.result().toHex());
}

void writeSettings(const QString& profile, const QString& body) {
    const QString dir = g_home + u"/.config/explorerqt/"_s + profile;
    QDir().mkpath(dir);
    QFile f(dir + u"/settings.conf"_s);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(body.toUtf8());
}
}   // namespace

class FdIconsTest : public QObject {
    Q_OBJECT
    std::unique_ptr<SyntheticWindows::Set> set_;
    QString manifestFile_, fixture_;

    // The in-app route: the dialog the app itself opens, with the app's current theme.
    QImage appDialog(bool save, bool dark) {
        QApplication::setPalette(ExplorerDialogSkin::paletteFor(dark));
        ExplorerFileDialog dlg(nullptr);
        dlg.setAcceptMode(save ? QFileDialog::AcceptSave : QFileDialog::AcceptOpen);
        dlg.setDirectory(fixture_);
        dlg.show();
        if(!QTest::qWaitForWindowExposed(&dlg)) return {};
        QTest::qWait(1500);   // the nav pane, the address bar and the list fill in
        return dlg.grab().toImage();
    }

    struct Child { int code = -1; QString err; QImage shot; QJsonObject state; };
    // The CLI route: the REAL process. `dataHome` = its XDG_DATA_HOME (the synthetic cache lives under it).
    Child cli(const QString& mode, const QString& profile, const QMap<QString, QString>& extraEnv = {}, const QString& dataHome = QString()) {
        Child out;
        const QString png = g_home + u"/grab-"_s + QString::number(QRandomGenerator::global()->generate(), 16) + u".png"_s;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        for(const char* k : {"EXPLORER_ICON_SET", "EXPLORERQT_LANG", "LANGUAGE"}) env.remove(QString::fromLatin1(k));
        env.insert(u"HOME"_s, g_home);
        env.insert(u"XDG_CONFIG_HOME"_s, g_home + u"/.config"_s);
        env.insert(u"XDG_DATA_HOME"_s, dataHome.isEmpty() ? g_home + u"/.local/share"_s : dataHome);
        env.insert(u"XDG_CACHE_HOME"_s, g_home + u"/.cache"_s);
        env.insert(u"EXPLORERQT_FD_TEST_ICONMANIFEST"_s, manifestFile_);
        env.insert(u"EXPLORERQT_FD_TEST_GRAB"_s, png);
        env.insert(u"EXPLORERQT_FD_TEST_GRAB_MS"_s, u"1800"_s);
        for(auto it = extraEnv.cbegin(); it != extraEnv.cend(); ++it) { if(it.value().isEmpty()) env.remove(it.key()); else env.insert(it.key(), it.value()); }
        QProcess p;
        p.setProcessEnvironment(env);
        QStringList args;
        if(!profile.isEmpty()) args << u"--profile"_s << profile;
        args << u"--file-dialog"_s << mode << u"--dir"_s << fixture_;
        p.start(QStringLiteral(EXPLORERQT_BINARY), args);
        if(!p.waitForFinished(60000)) { p.kill(); p.waitForFinished(); }
        out.code = p.exitCode();
        out.err = QString::fromLocal8Bit(p.readAllStandardError());
        out.shot = QImage(png);
        QFile j(png + u".json"_s);
        if(j.open(QIODevice::ReadOnly)) out.state = QJsonDocument::fromJson(j.readAll()).object();
        QFile::remove(png);
        QFile::remove(png + u".json"_s);
        return out;
    }

private Q_SLOTS:
    void initTestCase() {
        qunsetenv("EXPLORER_ICON_SET");
        // The synthetic set lives where the app (and the child) look for the real one: <XDG_DATA_HOME>/explorerqt/icons-windows.
        set_ = std::make_unique<SyntheticWindows::Set>(g_home + u"/.local/share/explorerqt/icons-windows"_s);
        QVERIFY(set_->ok());
        // The child process verifies against the SAME synthetic manifest: the real manifest file with the synthetic size / sha256 of every file.
        QFile real(QStringLiteral(WINDOWS_ICONS_MANIFEST_JSON));
        QVERIFY(real.open(QIODevice::ReadOnly));
        QJsonObject root = QJsonDocument::fromJson(real.readAll()).object();
        QJsonArray files = root.value(u"files"_s).toArray();
        for(int i = 0; i < files.size(); ++i) {
            QJsonObject f = files.at(i).toObject();
            const auto* e = WindowsIcons::manifest().file(f.value(u"path"_s).toString());
            QVERIFY(e);
            f.insert(u"size"_s, double(e->size));
            f.insert(u"sha256"_s, e->sha256);
            files.replace(i, f);
        }
        root.insert(u"files"_s, files);
        manifestFile_ = g_home + u"/synthetic-manifest.json"_s;
        QFile out(manifestFile_);
        QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        out.write(QJsonDocument(root).toJson());
        out.close();
        fixture_ = g_home + u"/Documents"_s;
        QDir().mkpath(fixture_ + u"/Fotos"_s);
        QDir().mkpath(fixture_ + u"/Projetos"_s);
        for(const char* n : {"Relatorio.txt", "Notas.md"}) { QFile f(fixture_ + u'/' + QString::fromLatin1(n)); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("x"); }
        g_app->setWindowsIconTheme(false);
    }
    void init() { g_app->setPreferDownloadedIcons(true); }   // the synthetic colours are what tells the downloaded layer on screen
    void cleanup() { g_app->setWindowsIconTheme(false); }

    // ---- inside the app (the theme is the app's own, live) -------------------------------------------------------------------------------
    void theDialogOpenedByTheAppDrawsTheWindowsThemeInBothSchemes_data() {
        QTest::addColumn<bool>("save"); QTest::addColumn<bool>("dark");
        QTest::newRow("open light") << false << false; QTest::newRow("open dark") << false << true;
        QTest::newRow("save light") << true << false; QTest::newRow("save dark") << true << true;
    }
    void theDialogOpenedByTheAppDrawsTheWindowsThemeInBothSchemes() {
        QFETCH(bool, save); QFETCH(bool, dark);
        g_app->setWindowsIconTheme(true);
        QVERIFY(ExplorerIcons::windowsSetActive());
        const QImage windows = appDialog(save, dark);
        QVERIFY(!windows.isNull());
        QVERIFY2(hasEveryHaydenRole(windows, save), qPrintable(u"Hayden pixels missing: "_s + report(windows)));   // layer 1: nav pane, address bar, list
        QVERIFY(ExplorerIcons::hasRedrawnArt(u"home"_s) && !ExplorerIcons::hasWindowsArt(u"home"_s));       // layer 2 answers where Hayden has nothing
        g_app->setWindowsIconTheme(false);
        const QImage fluent = appDialog(save, dark);
        QVERIFY(!fluent.isNull() && fluent.size() == windows.size());
        QVERIFY2(hasNoSyntheticColour(fluent), qPrintable(u"Fluent shows Hayden pixels: "_s + report(fluent)));
        QVERIFY2(fluent != windows, "the theme changed nothing in the dialog");
    }
    void aDialogThatIsAlreadyOpenFollowsTheLiveSwitchBothWays() {
        QApplication::setPalette(ExplorerDialogSkin::paletteFor(false));
        ExplorerFileDialog dlg(nullptr);
        dlg.setDirectory(fixture_);
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        QTest::qWait(1200);
        QVERIFY(hasNoSyntheticColour(dlg.grab().toImage()));
        g_app->setWindowsIconTheme(true);
        QTest::qWait(600);
        const QImage windows = dlg.grab().toImage();
        QVERIFY2(hasEveryHaydenRole(windows), qPrintable(u"after the switch: "_s + report(windows)));
        g_app->setWindowsIconTheme(false);
        QTest::qWait(600);
        const QImage back = dlg.grab().toImage();
        QVERIFY2(hasNoSyntheticColour(back), qPrintable(u"after the switch back: "_s + report(back)));
    }

    // The default order: our drawings go before the downloaded files, in the dialog of the app (live, both ways) and in the command line one.
    void withoutTheBoxTheDialogsDrawOurDrawings() {
        g_app->setPreferDownloadedIcons(false);
        QApplication::setPalette(ExplorerDialogSkin::paletteFor(false));
        ExplorerFileDialog dlg(nullptr);
        dlg.setDirectory(fixture_);
        dlg.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dlg));
        QTest::qWait(1200);
        const QImage fluent = dlg.grab().toImage();
        g_app->setWindowsIconTheme(true);
        QTest::qWait(600);
        const QImage ours = dlg.grab().toImage();
        QVERIFY2(hasNoSyntheticColour(ours), qPrintable(u"downloaded pixels with the box off: "_s + report(ours)));
        QVERIFY2(ours != fluent, "the Windows theme changed nothing in the dialog");
        g_app->setPreferDownloadedIcons(true);
        QTest::qWait(600);
        const QImage downloaded = dlg.grab().toImage();
        QVERIFY2(hasEveryHaydenRole(downloaded), qPrintable(u"box on: "_s + report(downloaded)));
        g_app->setPreferDownloadedIcons(false);
        QTest::qWait(600);
        QVERIFY(hasNoSyntheticColour(dlg.grab().toImage()));

        writeSettings(u"default"_s, u"[Appearance]\nIconTheme=windows\n"_s);
        const Child c = cli(u"open"_s, QString());
        QVERIFY2(!c.shot.isNull() && hasNoSyntheticColour(c.shot), qPrintable(c.err + report(c.shot)));
        QCOMPARE(c.state.value(u"windowsActive"_s).toBool(), true);
    }

    // ---- `explorerqt --file-dialog` (the real process, private HOME, private settings.conf) --------------------------------------------------
    void theCommandLineDialogDrawsTheWindowsThemeWhenTheProfileChoseIt_data() {
        QTest::addColumn<QString>("mode");
        QTest::newRow("open") << u"open"_s; QTest::newRow("save") << u"save"_s; QTest::newRow("folder") << u"folder"_s;
    }
    void theCommandLineDialogDrawsTheWindowsThemeWhenTheProfileChoseIt() {
        QFETCH(QString, mode);
        writeSettings(u"default"_s, u"[Appearance]\nIconTheme=windows\nPreferDownloadedIcons=true\n"_s);
        const Child c = cli(mode, QString());
        QCOMPARE(c.code, 1);   // cancelled by the hook
        QVERIFY2(!c.shot.isNull(), qPrintable(c.err));
        QVERIFY2(hasEveryHaydenRole(c.shot, mode == u"save"_s), qPrintable(u"Hayden pixels missing in the CLI dialog: "_s + report(c.shot)));
        QCOMPARE(c.state.value(u"windowsActive"_s).toBool(), true);
        QCOMPARE(c.state.value(u"themeName"_s).toString(), WindowsIcons::themeName());                  // file views: the generated Hayden theme ...
        QVERIFY(c.state.value(u"fallbackThemeName"_s).toString().startsWith(u"win11-redrawn"_s));       // ... then our redraw (not Fluent)
    }
    void theCommandLineDialogIsFluentWhenTheProfileSaysFluentOrNothing() {
        for(const QString& body : {u"[Appearance]\nIconTheme=fluent\n"_s, u"[UI]\nLanguage=en\n"_s, u"[Appearance]\nIconSet=clean\n"_s, u"[Appearance]\nIconTheme=bogus\n"_s}) {
            writeSettings(u"default"_s, body);
            const Child c = cli(u"open"_s, QString());
            QCOMPARE(c.code, 1);
            QVERIFY2(!c.shot.isNull(), qPrintable(c.err));
            QVERIFY2(hasNoSyntheticColour(c.shot), qPrintable(body + u": "_s + report(c.shot)));
            QCOMPARE(c.state.value(u"windowsActive"_s).toBool(), false);
            QVERIFY(c.state.value(u"fallbackThemeName"_s).toString().startsWith(u"win11-fluent"_s));
        }
        QFile::remove(g_home + u"/.config/explorerqt/default/settings.conf"_s);   // no profile at all: Fluent, like the app
        const Child none = cli(u"open"_s, QString());
        QVERIFY2(!none.shot.isNull() && hasNoSyntheticColour(none.shot), qPrintable(none.err));
        QCOMPARE(none.state.value(u"windowsActive"_s).toBool(), false);
    }
    // The icon theme changed in the app while the dialog of another program is open: its pane follows, both ways.
    void anOpenCommandLineDialogFollowsTheIconTheme() {
        const QString file = g_home + u"/.config/explorerqt/default/settings.conf"_s;
        for(const bool toWindows : {true, false}) {
            writeSettings(u"default"_s, toWindows ? u"[Appearance]\nIconTheme=fluent\n"_s : u"[Appearance]\nIconTheme=windows\nPreferDownloadedIcons=true\n"_s);
            writeSettings(u"next"_s, toWindows ? u"[Appearance]\nIconTheme=windows\nPreferDownloadedIcons=true\n"_s : u"[Appearance]\nIconTheme=fluent\n"_s);
            bool switched = false;
            QTimer::singleShot(2500, this, [&] { switched = ::rename(QFile::encodeName(g_home + u"/.config/explorerqt/next/settings.conf"_s).constData(), QFile::encodeName(file).constData()) == 0; });
            QEventLoop loop;   // cli() waits without an event loop: it runs in a thread
            Child c;
            std::unique_ptr<QThread> thread(QThread::create([&] { c = cli(u"open"_s, QString(), {{u"EXPLORERQT_FD_TEST_GRAB_MS"_s, u"6000"_s}}); }));
            connect(thread.get(), &QThread::finished, &loop, &QEventLoop::quit);
            thread->start();
            loop.exec();
            thread->wait();
            QVERIFY(switched);
            QCOMPARE(c.state.value(u"windowsActive"_s).toBool(), toWindows);
            QVERIFY2(!c.shot.isNull() && (toWindows ? hasEveryHaydenRole(c.shot) : hasNoSyntheticColour(c.shot)), qPrintable(c.err + report(c.shot)));
        }
    }
    void theProfileOfTheCommandLineIsTheOneRead() {
        writeSettings(u"default"_s, u"[Appearance]\nIconTheme=fluent\n"_s);
        writeSettings(u"visual-preview"_s, u"[Appearance]\nIconTheme=windows\nPreferDownloadedIcons=true\n"_s);
        const Child named = cli(u"open"_s, u"visual-preview"_s);
        QVERIFY2(!named.shot.isNull() && hasEveryHaydenRole(named.shot), qPrintable(named.err + report(named.shot)));
        const Child def = cli(u"open"_s, QString());   // no --profile: the default profile, which says Fluent
        QVERIFY2(!def.shot.isNull() && hasNoSyntheticColour(def.shot), qPrintable(def.err));
        const Child unsafe = cli(u"open"_s, u"../visual-preview"_s);   // an unsafe name is the default profile, as in the app
        QVERIFY2(!unsafe.shot.isNull() && hasNoSyntheticColour(unsafe.shot), qPrintable(unsafe.err));
    }
    // The same `[Appearance]` section holds the light / dark choice ([Appearance] Theme): the dialog of another application follows it too.
    void theCommandLineDialogFollowsTheSavedLightOrDarkChoiceToo() {
        const auto meanLuma = [](const QImage& shot) {
            double sum = 0; int n = 0;
            for(int y = 0; y < shot.height(); y += 3) for(int x = 0; x < shot.width(); x += 3) { sum += shot.pixelColor(x, y).lightnessF(); ++n; }
            return sum / n;
        };
        for(const QString& theme : {u"dark"_s, u"light"_s, u"system"_s}) {
            writeSettings(u"default"_s, u"[Appearance]\nIconTheme=windows\nPreferDownloadedIcons=true\nTheme="_s + theme + u"\n"_s);
            const Child c = cli(u"open"_s, QString());
            QVERIFY2(!c.shot.isNull() && hasEveryHaydenRole(c.shot), qPrintable(theme + u": "_s + c.err + report(c.shot)));
            QCOMPARE(c.state.value(u"dark"_s).toBool(), theme == u"dark"_s);
            if(theme == u"dark"_s) QVERIFY2(meanLuma(c.shot) < 0.45, qPrintable(QString::number(meanLuma(c.shot))));
            else QVERIFY2(meanLuma(c.shot) > 0.8, qPrintable(theme + u" "_s + QString::number(meanLuma(c.shot))));
        }
        writeSettings(u"default"_s, u"[Appearance]\nIconTheme=fluent\nTheme=dark\n"_s);   // the two choices are independent
        const Child dark = cli(u"open"_s, QString());
        QVERIFY2(!dark.shot.isNull() && hasNoSyntheticColour(dark.shot) && dark.state.value(u"dark"_s).toBool(), qPrintable(dark.err));
    }
    // w62: the dialog another program gets (`explorerqt --file-dialog`, the portal backend runs the same process) has the application's icon on the window
    // (QWidget::windowIcon, QWindow::icon: _NET_WM_ICON) and on the glyph of the title, not the generic window nor the folder of the icon theme.
    void theCommandLineDialogCarriesTheAppIconOnTheWindowAndTheTitle() {
        for(const QString& mode : {u"open"_s, u"save"_s}) {
            writeSettings(u"default"_s, u"[Appearance]\nIconTheme=fluent\n"_s);
            const Child c = cli(mode, QString());
            QVERIFY2(!c.shot.isNull(), qPrintable(c.err));
            QStringList problems;
            const auto image = [&](const QString& key) { return QImage::fromData(QByteArray::fromBase64(c.state.value(key).toString().toLatin1()), "PNG"); };
            for(const int edge : {16, 32, 48, 256}) {
                for(const QString& what : {u"windowIcon"_s, u"qwindowIcon"_s}) {
                    const QString key = what + QString::number(edge);
                    const double diff = FdAppIconRef::meanDifference(image(key), FdAppIconRef::packaged(QSize(edge, edge)));
                    if(!(diff < 1.5)) problems << u"%1 %2: mean difference %3"_s.arg(mode, key).arg(diff);
                }
            }
            const double title = FdAppIconRef::meanDifference(image(u"titleIcon16"_s), FdAppIconRef::packaged(QSize(16, 16)));
            if(!(title < 1.5)) problems << u"%1 titleIcon16: mean difference %2"_s.arg(mode).arg(title);
            QVERIFY2(problems.isEmpty(), qPrintable(problems.join(QLatin1Char('\n'))));
        }
    }
    void theEnvironmentVariableBeatsTheSavedChoiceLikeInTheApp() {
        writeSettings(u"default"_s, u"[Appearance]\nIconTheme=windows\nPreferDownloadedIcons=true\n"_s);
        const Child fluent = cli(u"open"_s, QString(), {{u"EXPLORER_ICON_SET"_s, u"fluent"_s}});
        QVERIFY2(!fluent.shot.isNull() && hasNoSyntheticColour(fluent.shot), qPrintable(fluent.err));
        QCOMPARE(fluent.state.value(u"windowsActive"_s).toBool(), false);
        writeSettings(u"default"_s, u"[Appearance]\nIconTheme=fluent\nPreferDownloadedIcons=true\n"_s);
        const Child windows = cli(u"open"_s, QString(), {{u"EXPLORER_ICON_SET"_s, u"windows"_s}});
        QVERIFY2(!windows.shot.isNull() && hasEveryHaydenRole(windows.shot), qPrintable(windows.err + report(windows.shot)));
    }
    void anInvalidOrAbsentOrStaleCacheIsFluentAndTheCommandLineNeverTouchesIt() {
        writeSettings(u"default"_s, u"[Appearance]\nIconTheme=windows\nPreferDownloadedIcons=true\n"_s);
        const QString source = g_home + u"/.local/share/explorerqt/icons-windows"_s;
        struct Case { const char* name; std::function<void(const QString&)> damage; };
        const QList<Case> cases = {
            {"a file whose sha256 differs", [](const QString& root) { QDir d(root + u"/ico"_s); const QStringList names = d.entryList(QDir::Files, QDir::Name); QFile f(d.filePath(names.first())); f.open(QIODevice::ReadWrite); f.seek(f.size() - 1); const QByteArray b = f.read(1); f.seek(f.size() - 1); f.write(QByteArray(1, char(b.at(0) ^ 1))); }},
            {"a file missing", [](const QString& root) { QDir d(root + u"/ico"_s); QFile::remove(d.filePath(d.entryList(QDir::Files, QDir::Name).first())); }},
            {"a stale generated theme", [](const QString& root) { QFile::remove(root + u"/STATE.json"_s); }},
        };
        for(const Case& cs : cases) {
            QTemporaryDir data;
            QVERIFY(data.isValid());
            const QString root = data.path() + u"/explorerqt/icons-windows"_s;
            QDir().mkpath(data.path() + u"/explorerqt"_s);
            QProcess cp;
            cp.start(u"cp"_s, {u"-a"_s, source, root});
            QVERIFY(cp.waitForFinished(20000) && cp.exitCode() == 0);
            cs.damage(root);
            const QString before = digest(data.path()), cacheBefore = digest(g_home + u"/.cache"_s);
            const Child c = cli(u"open"_s, QString(), {}, data.path());
            QCOMPARE(c.code, 1);
            QVERIFY2(!c.shot.isNull() && hasNoSyntheticColour(c.shot), cs.name);   // Fluent, never a half Windows theme
            QCOMPARE(c.state.value(u"windowsActive"_s).toBool(), false);
            QVERIFY2(digest(data.path()) == before, cs.name);                       // nothing deleted, regenerated or created in the data dir ...
            QVERIFY2(digest(g_home + u"/.cache"_s) == cacheBefore, cs.name);        // ... and no verification stamp written
        }
    }
    void aGoodCacheIsOnlyReadByTheCommandLine() {
        writeSettings(u"default"_s, u"[Appearance]\nIconTheme=windows\nPreferDownloadedIcons=true\n"_s);
        const QString data = g_home + u"/.local/share"_s, cache = g_home + u"/.cache"_s, config = g_home + u"/.config"_s;
        const QString d0 = digest(data), c0 = digest(cache), g0 = digest(config);
        const Child c = cli(u"open"_s, QString());
        QVERIFY2(!c.shot.isNull() && hasEveryHaydenRole(c.shot), qPrintable(c.err));
        QCOMPARE(digest(data), d0);       // no theme regenerated, no ico touched
        QCOMPARE(digest(cache), c0);      // the app's verification stamp is the app's: the dialog process does not write it
        QCOMPARE(digest(config), g0);
    }

    void cleanupTestCase() { set_.reset(); }
};

int main(int argc, char** argv) {
    QTemporaryDir config;
    if(!config.isValid()) return 2;
    g_home = config.path() + QStringLiteral("/h");
    for(const char* d : {"", "/.config", "/.local/share", "/.cache", "/.state", "/Desktop", "/Documents", "/Downloads", "/Music", "/Pictures", "/Videos"}) QDir().mkpath(g_home + QString::fromLatin1(d));
    qputenv("QT_QPA_PLATFORMTHEME", "");
    qunsetenv("EXPLORER_ICON_SET");
    qunsetenv("GTK_THEME");
    qunsetenv("QT_STYLE_OVERRIDE");
    qputenv("DBUS_SESSION_BUS_ADDRESS", QByteArray("unix:path=").append((config.path() + QStringLiteral("/no-session-bus")).toUtf8()));
    qputenv("HOME", g_home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (g_home + QStringLiteral("/.config")).toUtf8());
    qputenv("XDG_DATA_HOME", (g_home + QStringLiteral("/.local/share")).toUtf8());
    qputenv("XDG_CACHE_HOME", (g_home + QStringLiteral("/.cache")).toUtf8());
    qputenv("XDG_STATE_HOME", (g_home + QStringLiteral("/.state")).toUtf8());
    QByteArray a0 = argv[0], a1 = "-p", a2 = "w31-icons";
    char* appArgv[] = {a0.data(), a1.data(), a2.data(), nullptr};
    int appArgc = 3;
    Application app(appArgc, appArgv);
    g_app = &app;
    app.init();
    app.settings().load(QStringLiteral("w31-icons"));
    Fm::FolderConfig::init((config.path() + QStringLiteral("/folders.conf")).toUtf8().constData());
    app.setQuitOnLastWindowClosed(false);
    FdIconsTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_fdicons.moc"
